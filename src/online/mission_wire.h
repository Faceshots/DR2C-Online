#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include <algorithm>
#include "party.h"

// UVULA uses a 600-entry thing pool. A complete snapshot replaces the
// previous one, including removals. No native addresses cross this boundary.
namespace drmission {
// At the native 2x scale, 63 rows cover a 1920-pixel portrait window
// with a tile of margin on each side of the vertical viewport.
constexpr int Columns=63, Rows=63, Capacity=599, Batch=8, RemovalBatch=64;
static_assert(Rows<64);
constexpr uint64_t AllRows=(uint64_t(1)<<Rows)-1;
#pragma pack(push,1)
constexpr uint16_t HiddenClock=24*60;
struct Frame {
    uint32_t epoch, number;
    int16_t left, top;
    uint16_t count;
    uint8_t room, seat, spectator;
    uint16_t room_columns,room_rows;
    uint64_t changed_rows=AllRows;
    uint64_t changed_cols=0;
    uint16_t clock_minute=HiddenClock,clock_day=0;
    uint32_t input_ack=0;
    uint8_t actor_delta=0; // 0 = full actor list (count actors), 1 = delta (removed_count removals + upserted_count upserts -> count total)
    uint16_t removed_count=0,upserted_count=0;
};
inline void set_clock(Frame &frame,int seconds,int day,bool hidden){
    frame.clock_minute=(hidden||seconds<=0)?HiddenClock:uint16_t((seconds/60)%HiddenClock);
    frame.clock_day=frame.clock_minute!=HiddenClock&&day>0&&day<=9999?uint16_t(day):0;
}
struct TileRow { uint32_t number; uint8_t row; uint16_t sprite[Columns][5]; uint64_t solid=0; };
struct TileCol { uint32_t number; uint8_t col; uint16_t sprite[Rows][5]; uint64_t solid=0; };
struct Actor {
    uint16_t id;
    uint32_t generation;
    int16_t x,y,z; // quarter pixels
    uint8_t room, kind, seat, facing;
    uint16_t visual; // prop sprite id, or zombie head and lower body indices
    uint8_t upper, step, pose;
    uint16_t weapon=0, aim_angle=0; // 0 = unarmed/default; aim_angle 1..3600 tenths of a degree
    uint8_t swing_ticks=0; // 0..15 host swing/recoil countdown
};
inline bool appearance_ready(uint32_t epoch,const Actor &actor,uint32_t look_epoch,uint32_t look_generation){
    return actor.kind!=4||actor.upper||(epoch==look_epoch&&actor.generation==look_generation);
}
struct Actors { uint32_t number; uint8_t count; Actor values[Batch]; };
struct ActorRemovals { uint32_t number; uint8_t count; uint16_t ids[RemovalBatch]; };
// A seat is bound to the actor in this exact committed scene.
// anim[seat]: bit 0 = facing (0/1), bits 1..2 = walk step (0..2), upper bits 0.
// attack_state[seat]: bit 0 = can_attack, bit 1 = swinging, bit 2 = last_attack_accepted, bit 3 = ranged_attack.
struct Position { int16_t x,y,z; };
struct PlayerMotion {
    uint32_t epoch,frame; uint8_t room,mask;
    Position positions[4]; uint8_t anim[4]={}; uint32_t input_ack=0;
    uint16_t weapon[4]={}; uint8_t attack_ack[4]={}; uint8_t attack_state[4]={};
};
struct Input { uint32_t epoch; int8_t x,y; uint8_t buttons; uint16_t aim=0; int8_t weapon_steps=0; uint8_t attack_seq=0; }; // 0 uses native aiming; 1..3600 encode tenths of a degree.
enum MenuAction:uint8_t {OpenMenu=1,CloseMenu,SwapGear};
struct MenuCommand {uint32_t epoch,revision;uint8_t action,target,from,to,target_id=0;};
// One local roster position, including independent gear/status data for NPCs.
struct CrewEntry {
    uint32_t revision;
    uint8_t slot,id,owner,fielded,pet,pet_body,health,slots,bound;
    uint8_t look[offsetof(drnet::Character,rare)];
    int8_t stats[13];
    uint16_t weapons[3],stacks[3],carried[8];
};
static_assert(sizeof(CrewEntry)<=224);
struct MenuState {
    uint32_t epoch,revision;uint8_t deployed,opened,nearby[4],slots[4],notice[4],health[4];
    uint16_t weapons[4][3];
    uint16_t supplies[7],carried[4][8],stacks[4][3];
    uint8_t bound[4];
    int8_t stats[4][13];
};
#pragma pack(pop)
static_assert(sizeof(PlayerMotion)==58);
static_assert(sizeof(TileRow)<=672 && sizeof(TileCol)<=672 && sizeof(Actors)<=224 && sizeof(ActorRemovals)<=224);
static_assert(sizeof(MenuState)<=224);
constexpr uint16_t UnknownTileSprite=0xffffu;
inline void shift_tiles(TileRow rows[Rows],int dx,int dy,uint16_t fill_sprite=0){
    if(!dx&&!dy)return;
    TileRow next[Rows]{};
    const bool wipe=dx<=-Columns||dx>=Columns||dy<=-Rows||dy>=Rows;
    for(int y=0;y<Rows;y++){
        next[y].row=uint8_t(y);
        const int sy=wipe?-1:(y+dy);
        for(int x=0;x<Columns;x++){
            const int sx=wipe?-1:(x+dx);
            if(sy>=0&&sy<Rows&&sx>=0&&sx<Columns){
                memcpy(next[y].sprite[x],rows[sy].sprite[sx],sizeof(next[y].sprite[x]));
                if(rows[sy].solid&(uint64_t(1)<<sx))next[y].solid|=uint64_t(1)<<x;
            }else if(fill_sprite){
                next[y].sprite[x][0]=fill_sprite;
            }
        }
    }
    memcpy(rows,next,sizeof(next));
}
struct Scene { Frame header{}; TileRow tiles[Rows]{}; Actor actors[Capacity]{}; };
struct Receiver {
    Scene staging{},shown{};
    uint64_t remaining_rows=0,remaining_cols=0;
    unsigned removed_recv=0,upserted_recv=0,expected_upserts=0,recipient=0;
    uint16_t removed_ids[Capacity]{};
    Actor upserted_actors[Capacity]{};
    bool pending=false;
    bool try_finish_commit(){
        if(remaining_rows||remaining_cols||removed_recv<staging.header.removed_count||upserted_recv<expected_upserts)return true;
        if(staging.header.actor_delta==0){
            if(upserted_recv!=staging.header.count)return false;
            memcpy(staging.actors,upserted_actors,sizeof(Actor)*upserted_recv);
        }else{
            unsigned bi=0,ri=0,ui=0,out=0;
            const unsigned base_n=shown.header.count;
            while(bi<base_n||ui<upserted_recv){
                if(bi<base_n&&ri<removed_recv&&shown.actors[bi].id==removed_ids[ri]){
                    if(ui<upserted_recv&&upserted_actors[ui].id==removed_ids[ri])return false; // Cannot both remove and upsert same id.
                    ++bi;++ri;continue;
                }
                if(ri<removed_recv&&(bi>=base_n||removed_ids[ri]<shown.actors[bi].id))return false; // Forged removal of non-existent id.
                if(out>=Capacity)return false;
                if(bi<base_n&&(ui>=upserted_recv||shown.actors[bi].id<upserted_actors[ui].id)){
                    staging.actors[out++]=shown.actors[bi++];
                }else if(bi<base_n&&shown.actors[bi].id==upserted_actors[ui].id){
                    staging.actors[out++]=upserted_actors[ui++];++bi;
                }else{
                    staging.actors[out++]=upserted_actors[ui++];
                }
            }
            if(ri!=removed_recv||out!=staging.header.count)return false;
        }
        unsigned seatMask=0;
        for(unsigned i=0;i<staging.header.count;i++){
            const auto &v=staging.actors[i];
            if(i&&v.id<=staging.actors[i-1].id)return false;
            if(v.kind==1){
                if(v.seat>3||(seatMask&(1u<<v.seat)))return false;
                seatMask|=1u<<v.seat;
                if(v.seat==staging.header.seat&&v.room!=staging.header.room)return false;
            }
        }
        if((staging.header.spectator&&(seatMask&(1u<<recipient)))||!(seatMask&(1u<<staging.header.seat)))return false;
        shown=staging;pending=false;return true;
    }
    bool begin(Frame f,unsigned seat){
        if(pending||!f.epoch||!f.number||f.number<=shown.header.number||f.seat>3||f.spectator>1||(f.seat!=seat)!=bool(f.spectator)||
           !seat||seat>3||!f.room_columns||!f.room_rows||f.room_columns>512||f.room_rows>512||f.room>=200||!f.count||f.count>Capacity||
           f.clock_minute>HiddenClock||f.clock_day>9999||(f.clock_minute==HiddenClock&&f.clock_day)||f.actor_delta>1)return false;
        bool new_room=!shown.header.number||shown.header.epoch!=f.epoch||shown.header.room!=f.room;
        if(!new_room&&(f.room_columns!=shown.header.room_columns||f.room_rows!=shown.header.room_rows))return false;
        if(new_room&&f.actor_delta!=0)return false;
        if(f.actor_delta==0){
            if(f.removed_count||f.upserted_count)return false;
        }else{
            if(f.removed_count>shown.header.count||f.upserted_count>f.count||f.upserted_count>Capacity)return false;
        }
        const int room_cols=int(new_room?f.room_columns:shown.header.room_columns);
        const int room_rows=int(new_room?f.room_rows:shown.header.room_rows);
        if(f.left<0||f.top<0||f.left>std::max(0,room_cols-Columns)||f.top>std::max(0,room_rows-Rows))return false;
        if((f.changed_rows&~AllRows)||(f.changed_cols&~AllRows)||(new_room&&(f.changed_rows!=AllRows||f.changed_cols!=0)))return false;
        // Staging starts identical to the last committed tile window. Shift in place
        // when the camera window scrolls within the same room before applying delta rows/cols.
        if(!new_room&&(f.left!=shown.header.left||f.top!=shown.header.top))
            shift_tiles(staging.tiles,f.left-shown.header.left,f.top-shown.header.top,0);
        recipient=seat;staging.header=f;remaining_rows=f.changed_rows;remaining_cols=f.changed_cols;
        removed_recv=0;upserted_recv=0;expected_upserts=f.actor_delta?f.upserted_count:f.count;
        pending=true;
        return try_finish_commit();
    }
    bool tile(const TileRow &r,int sprites){
        if(!pending||r.number!=staging.header.number||r.row>=Rows||(r.solid&~AllRows))return false;
        uint64_t bit=uint64_t(1)<<r.row;
        if(!(remaining_rows&bit)||(remaining_rows&(bit-1)))return false;
        for(auto &cell:r.sprite)for(auto id:cell)if(id>=sprites)return false;
        staging.tiles[r.row]=r;remaining_rows^=bit;
        return try_finish_commit();
    }
    bool col(const TileCol &c,int sprites){
        if(!pending||remaining_rows||c.number!=staging.header.number||c.col>=Columns||(c.solid&~AllRows))return false;
        uint64_t bit=uint64_t(1)<<c.col;
        if(!(remaining_cols&bit)||(remaining_cols&(bit-1)))return false;
        for(auto &cell:c.sprite)for(auto id:cell)if(id>=sprites)return false;
        for(int y=0;y<Rows;y++){
            memcpy(staging.tiles[y].sprite[c.col],c.sprite[y],sizeof(c.sprite[y]));
            if(c.solid&(uint64_t(1)<<y))staging.tiles[y].solid|=bit;
            else staging.tiles[y].solid&=~bit;
        }
        remaining_cols^=bit;
        return try_finish_commit();
    }
    bool removals(const ActorRemovals &rem){
        if(!pending||remaining_rows||remaining_cols||staging.header.actor_delta!=1||upserted_recv||
           rem.number!=staging.header.number||!rem.count||rem.count>RemovalBatch||
           removed_recv+rem.count>staging.header.removed_count)return false;
        for(int i=0;i<rem.count;i++){
            const uint16_t id=rem.ids[i];
            if(!id||id>Capacity||(removed_recv&&id<=removed_ids[removed_recv-1]))return false;
            removed_ids[removed_recv++]=id;
        }
        return try_finish_commit();
    }
    bool actors(const Actors &a,int sprites){
        if(!pending||remaining_rows||remaining_cols||removed_recv<staging.header.removed_count||
           a.number!=staging.header.number||!a.count||a.count>Batch||upserted_recv+a.count>expected_upserts)return false;
        for(int i=0;i<a.count;i++){
            const auto &v=a.values[i];
            if(!v.id||v.id>Capacity||!v.generation||(upserted_recv&&v.id<=upserted_actors[upserted_recv-1].id)||
               v.room>=200||!v.kind||v.kind>4||v.facing>1||v.weapon>1025||v.aim_angle>3600||v.swing_ticks>15)return false;
            if(v.kind==1){
                if(v.seat>3||v.step>2)return false;
                if(v.seat==staging.header.seat&&v.room!=staging.header.room)return false;
            }else if(v.kind==2){
                if(v.step>1||v.pose>3||v.weapon||v.aim_angle||v.swing_ticks)return false;
            }else if(v.kind==3&&(!v.visual||v.visual>=sprites||v.weapon||v.aim_angle||v.swing_ticks))return false;
            if((v.kind==1||v.kind==4)&&(v.upper>2||v.step>2))return false;
            upserted_actors[upserted_recv++]=v;
        }
        return try_finish_commit();
    }
};
inline bool tile_solid(const Scene &scene,int qx,int qy){
    if(qx<0||qy<0)return true;
    const int tx=qx>>6,ty=qy>>6;
    if(tx>=scene.header.room_columns||ty>=scene.header.room_rows)return true;
    const int rx=tx-scene.header.left,ry=ty-scene.header.top;
    if(rx<0||rx>=Columns||ry<0||ry>=Rows)return true;
    return (scene.tiles[ry].solid&(uint64_t(1)<<rx))!=0;
}
inline bool valid_motion_wire(const PlayerMotion &m){
    if(!m.epoch||!m.frame||m.room>=200||!m.mask||(m.mask&~15))return false;
    for(int i=0;i<4;i++){
        if(m.mask&(1u<<i)){
            if((m.anim[i]&~7u)||(m.anim[i]>>1)>2)return false;
            if(m.weapon[i]>1025||(m.attack_state[i]&~15u)||(!m.attack_ack[i]&&(m.attack_state[i]&4u)))return false;
        }else if(m.anim[i]||m.weapon[i]||m.attack_ack[i]||m.attack_state[i])return false;
    }
    return true;
}
inline bool motion_applicable(const PlayerMotion &m,const Receiver &r){
    const auto &s=r.shown;
    if(!s.header.number||m.epoch!=s.header.epoch||m.room!=s.header.room||m.frame<s.header.number)return false;
    unsigned present=0;
    for(int i=0;i<s.header.count;i++){
        const auto &a=s.actors[i];
        if(a.kind==1&&a.room==m.room)present|=1u<<a.seat;
    }
    return (m.mask&present)!=0;
}
inline bool valid_motion(const PlayerMotion &m,const Receiver &r){
    if(!valid_motion_wire(m)||!motion_applicable(m,r))return false;
    const auto &s=r.shown;
    unsigned remaining=m.mask;
    for(int i=0;i<s.header.count&&remaining;i++){
        const auto &a=s.actors[i];
        if(a.kind==1&&a.room==m.room)remaining&=~(1u<<a.seat);
    }
    return remaining==0;
}
inline bool valid_input(const Input &v){return v.epoch&&v.x!=-128&&v.y!=-128&&(v.buttons&~15)==0&&v.aim<=3600&&v.weapon_steps>=-5&&v.weapon_steps<=5;}
struct HostInputLatch {
    Input input{};
    uint8_t last_wire_buttons=0,latched_presses=0,active_buttons=0,pending_attack_seq=0;
    bool tab_latched=false;
    int pending_weapon_steps=0;
    void reset(){*this={};}
    bool receive(const Input &v,bool soft_dropped,uint32_t seq,uint32_t &direction_sequence){
        if(v.epoch!=input.epoch){
            last_wire_buttons=0;latched_presses=0;active_buttons=0;pending_attack_seq=0;tab_latched=false;
            if(soft_dropped){input={};input.epoch=v.epoch;}
        }
        const uint8_t btns=uint8_t(v.buttons&15);
        const uint8_t rising=uint8_t(btns&~last_wire_buttons);
        last_wire_buttons=btns;
        latched_presses|=uint8_t(rising&7);
        if((rising&1)&&v.attack_seq)pending_attack_seq=v.attack_seq;
        if(rising&8)tab_latched=true;
        if(v.weapon_steps)
            pending_weapon_steps=std::clamp(pending_weapon_steps+int(v.weapon_steps),-12,12);
        if(soft_dropped){
            input.buttons&=uint8_t(btns&7);
            return (rising&15)!=0||v.weapon_steps!=0;
        }
        const auto dir=[](int a){return (a>0)-(a<0);};
        if(v.epoch!=input.epoch||dir(v.x)!=dir(input.x)||dir(v.y)!=dir(input.y))
            direction_sequence=seq;
        Input clean=v;clean.buttons=uint8_t(btns&7);clean.weapon_steps=0;clean.attack_seq=0;
        input=clean;
        return true;
    }
    uint8_t poll_tick_buttons(){
        const uint8_t effective=uint8_t((input.buttons|latched_presses)&7);
        active_buttons=effective;latched_presses=0;
        return effective;
    }
    uint8_t consume_attack_seq(){
        const uint8_t s=pending_attack_seq;pending_attack_seq=0;return s;
    }
    bool consume_tab(){
        const bool v=tab_latched;tab_latched=false;return v;
    }
};
inline bool valid_menu_command(const MenuCommand &v){
    if(!v.epoch)return false;
    if(v.action==SwapGear)return v.revision&&v.target<12&&bool(v.target_id)==(v.target>=4)&&v.from<3&&v.to<3;
    return (v.action==OpenMenu||v.action==CloseMenu)&&!v.revision&&!v.target&&!v.target_id&&!v.from&&!v.to;
}
}
