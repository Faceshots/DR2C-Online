#pragma once
#include "mission_wire.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace drmission {
// Local presentation only. Blends remote non-player actors (zombies, AI followers,
// projectiles/props) smoothly across a 3-pose history buffer with an adaptive
// playout delay (~1.5x scene_interval + measured_jitter, clamped to [60, 180] ms).
// Preserves exact facing, step, pose, ownership and despawn timing; never extrapolates.
struct RemoteInterpolation {
    struct Pose { int16_t x=0,y=0,z=0; uint64_t at=0; };
    struct Entry {
        uint32_t generation=0;
        uint8_t room=0,kind=0,count=0;
        Pose poses[3]{};
    };
    Entry entries[Capacity+1]{};
    uint32_t epoch=0,last_frame=0;
    uint8_t room=255,seat=255,spectator=255;
    uint64_t last_commit_at=0,scene_interval_ms=50,scene_jitter_ms=0;

    void reset(){
        memset(entries,0,sizeof(entries));
        epoch=0;last_frame=0;room=255;seat=255;spectator=255;
        last_commit_at=0;scene_interval_ms=50;scene_jitter_ms=0;
    }

    uint32_t current_delay_ms()const{
        const uint64_t target=(scene_interval_ms*3+1)/2+scene_jitter_ms;
        return uint32_t(std::clamp<uint64_t>(target,60,180));
    }

    void commit(const Scene &scene,uint64_t now){
        const Frame &h=scene.header;
        if(!h.number)return;
        if(h.number==last_frame&&h.epoch==epoch&&h.room==room&&h.seat==seat&&h.spectator==spectator)return;
        const bool discontinuous=!last_frame||h.epoch!=epoch||h.room!=room||h.seat!=seat||
                                 h.spectator!=spectator||now<last_commit_at||
                                 (last_commit_at&&now-last_commit_at>350);
        if(discontinuous){
            memset(entries,0,sizeof(entries));
            scene_interval_ms=50;scene_jitter_ms=0;
        }else if(last_commit_at&&now>last_commit_at){
            const uint64_t dt=std::clamp<uint64_t>(now-last_commit_at,20,200);
            const uint64_t diff=dt>scene_interval_ms?dt-scene_interval_ms:scene_interval_ms-dt;
            scene_jitter_ms=(scene_jitter_ms*3+diff+2)/4;
            scene_interval_ms=(scene_interval_ms*7+dt*3+5)/10;
        }
        bool seen[Capacity+1]{};
        for(int i=0;i<h.count;i++){
            const Actor &a=scene.actors[i];
            if(a.kind==1||!a.id||a.id>Capacity||a.room!=h.room)continue;
            seen[a.id]=true;
            auto &e=entries[a.id];
            if(!discontinuous&&e.count>0&&e.generation==a.generation&&e.room==a.room&&e.kind==a.kind){
                const Pose &last=e.poses[e.count-1];
                if(std::abs(a.x-last.x)<=128&&std::abs(a.y-last.y)<=128&&std::abs(a.z-last.z)<=128){
                    if(e.count<3){
                        e.poses[e.count++]={a.x,a.y,a.z,now};
                    }else{
                        e.poses[0]=e.poses[1];
                        e.poses[1]=e.poses[2];
                        e.poses[2]={a.x,a.y,a.z,now};
                    }
                    continue;
                }
            }
            e={};
            e.generation=a.generation;e.room=a.room;e.kind=a.kind;e.count=1;
            e.poses[0]={a.x,a.y,a.z,now};
        }
        // Clear despawned or absent slots immediately so future ID reuse starts clean.
        for(int id=1;id<=Capacity;id++)if(!seen[id])entries[id]={};
        epoch=h.epoch;last_frame=h.number;room=h.room;seat=h.seat;spectator=h.spectator;
        last_commit_at=now;
    }

    Actor draw(const Actor &raw,const Scene &scene,bool enabled,uint64_t now){
        if(!enabled){if(last_frame)reset();return raw;}
        commit(scene,now);
        if(raw.kind==1||!raw.id||raw.id>Capacity)return raw;
        const auto &e=entries[raw.id];
        if(e.count<2||e.generation!=raw.generation||e.room!=raw.room||e.kind!=raw.kind)return raw;
        const uint64_t delay=current_delay_ms();
        const uint64_t render_at=now>delay?now-delay:0;
        Actor shown=raw;
        if(render_at<=e.poses[0].at){
            shown.x=e.poses[0].x;shown.y=e.poses[0].y;shown.z=e.poses[0].z;
            return shown;
        }
        const Pose &newest=e.poses[e.count-1];
        if(render_at>=newest.at){
            shown.x=newest.x;shown.y=newest.y;shown.z=newest.z;
            return shown;
        }
        for(unsigned k=0;k+1<e.count;k++){
            const Pose &a=e.poses[k],&b=e.poses[k+1];
            if(render_at>=a.at&&render_at<=b.at){
                const uint64_t span=b.at>a.at?b.at-a.at:1;
                const float alpha=std::clamp(float(render_at-a.at)/float(span),0.f,1.f);
                shown.x=int16_t(std::lround(a.x+(b.x-a.x)*alpha));
                shown.y=int16_t(std::lround(a.y+(b.y-a.y)*alpha));
                shown.z=int16_t(std::lround(a.z+(b.z-a.z)*alpha));
                return shown;
            }
        }
        return raw;
    }
};

// Lightweight 4-seat smoother for remote teammates fed by 60 Hz unreliable PlayerMotion.
struct RemotePlayerInterp {
    struct Slot {
        uint32_t epoch=0;
        uint8_t room=255;
        int16_t prev_x=0,prev_y=0,prev_z=0;
        int16_t curr_x=0,curr_y=0,curr_z=0;
        uint64_t prev_at=0,curr_at=0;
        bool valid=false,has_prev=false;
    };
    Slot slots[4]{};
    void reset(){memset(slots,0,sizeof(slots));for(auto &s:slots)s.room=255;}
    void push(uint32_t epoch,uint8_t room,unsigned seat,int16_t x,int16_t y,int16_t z,uint64_t now){
        if(seat>=4)return;
        auto &s=slots[seat];
        if(s.valid&&s.epoch==epoch&&s.room==room&&now>=s.curr_at&&now-s.curr_at<=200&&
           std::abs(x-s.curr_x)<=128&&std::abs(y-s.curr_y)<=128&&std::abs(z-s.curr_z)<=128){
            if(x==s.curr_x&&y==s.curr_y&&z==s.curr_z){s.curr_at=now;return;}
            s.prev_x=s.curr_x;s.prev_y=s.curr_y;s.prev_z=s.curr_z;s.prev_at=s.curr_at;
            s.curr_x=x;s.curr_y=y;s.curr_z=z;s.curr_at=now;s.has_prev=true;
        }else{
            s={epoch,room,x,y,z,x,y,z,now,now,true,false};
        }
    }
    Actor draw(const Actor &raw,uint32_t epoch,bool enabled,uint64_t now)const{
        if(!enabled||raw.kind!=1||raw.seat>=4)return raw;
        const auto &s=slots[raw.seat];
        if(!s.valid||!s.has_prev||s.epoch!=epoch||s.room!=raw.room)return raw;
        const uint64_t span_ms=std::clamp<uint64_t>(s.curr_at>s.prev_at?s.curr_at-s.prev_at:18,16,60);
        const float elapsed=now>=s.curr_at?float(now-s.curr_at):0.f;
        const float alpha=std::clamp(elapsed/float(span_ms),0.f,1.f);
        Actor out=raw;
        out.x=int16_t(std::lround(s.prev_x+(s.curr_x-s.prev_x)*alpha));
        out.y=int16_t(std::lround(s.prev_y+(s.curr_y-s.prev_y)*alpha));
        out.z=int16_t(std::lround(s.prev_z+(s.curr_z-s.prev_z)*alpha));
        return out;
    }
};
}
