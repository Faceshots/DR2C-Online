#include "../src/online/protocol.h"
#include "../src/online/content.h"
#include "../src/online/walk_prediction.h"
#include "../src/online/remote_interpolation.h"
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
using namespace drnet;
static int checks;
#define CHECK(x) do{checks++;if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
// Deterministic presentation replay. The input and host poses are identical in both modes.
static int walking_replay(){
    using namespace drmission;
    puts("scenario mode first_draw_ms peak_error_world_px final_error_world_px backsteps");
    const char *names[]={"walk","walk_100ms_rtt","solid_wall","dynamic_block"};
    for(int scenario=0;scenario<4;scenario++)for(int enabled:{0,1}){
        Scene scene{};scene.header.epoch=1;scene.header.number=1;scene.header.room_columns=scene.header.room_rows=16;
        if(scenario==2)scene.tiles[2].solid=uint64_t(1)<<3; // Solid wall at x=[192..255], y=[128..191]
        Actor raw{};raw.id=3;raw.kind=1;raw.generation=1;raw.seat=1;
        raw.x=int16_t(scenario==2?191:160);raw.y=160;
        const int start_x=raw.x;
        WalkPrediction preview{};
        preview.draw(raw,scene,0,enabled,980);
        preview.start(Input{1,127,0,0},4,1000);
        int first=-1,peak=0,last=0,prev_x=start_x,backsteps=0;bool nudged=false;
        const int ack_ms=scenario==1?112:32;
        const int move_ms=scenario==1?160:64;
        for(int ms=0;ms<=384;ms+=16){
            if((scenario==0||scenario==1)&&ms>=move_ms)raw.x=int16_t(start_x+2*(1+(ms-move_ms)/16));
            auto shown=preview.draw(raw,scene,ms>=ack_ms?4:0,enabled,1000+ms);
            if(first<0&&shown.x!=start_x)first=ms;
            if(shown.x>prev_x)nudged=true;
            if(nudged&&shown.x<prev_x&&raw.x-start_x<=8)backsteps++;
            prev_x=shown.x;
            last=std::abs(shown.x-raw.x);peak=std::max(peak,last);
        }
        printf("%s %s %d %.2f %.2f %d\n",names[scenario],enabled?"on":"off",first,peak*.25,last*.25,backsteps);
        if(scenario==2){CHECK(first==-1&&peak==0&&last==0&&backsteps==0);}
        else if(scenario==3){CHECK(first==(enabled?0:-1)&&peak<=8&&last==0);}
        else{CHECK(first==(enabled?0:move_ms)&&peak<=8&&last==0&&backsteps==0);}
    }
    return 0;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--walk-replay"))return walking_replay();
    // The preview is bounded in quarter pixels, respects solid tiles, and never changes host state.
    {
        using namespace drmission;
        Scene s{};s.header.number=12;s.header.epoch=5;s.header.room=2;s.header.room_rows=s.header.room_columns=12;
        Actor raw{};raw.kind=1;raw.room=2;raw.seat=1;raw.id=7;raw.generation=1;raw.x=100;raw.y=200;
        Input right{5,127,0,0};
        WalkPrediction walk{};
        walk.draw(raw,s,0,true,900);
        walk.start(right,6,910);
        CHECK(walk.draw(raw,s,5,true,910).x>raw.x);
        const auto active=walk;
        // Blocked by non-tile obstacle after ack: stays bounded <= 8 qpx and settles back cleanly.
        for(int t=911;t<1160;t++){
            const auto shown=walk.draw(raw,s,6,true,t);
            CHECK(shown.x>=100&&shown.x<=108&&shown.y==200);
        }
        CHECK(!walk.command&&raw.x==100);
        // Moving survivor catches up past 2 px: hands off seamlessly with zero backstep.
        walk=active;auto moved=raw;moved.x+=8;
        CHECK(walk.draw(moved,s,6,true,945).x==moved.x);
        // High-RTT walk (120 ms ack, 160 ms host motion, plus a 1-qpx pre-ack coast at 32 ms):
        // no premature fade or backstep before host motion catches up.
        walk=active;int last_x=100;
        for(int ms=16;ms<=320;ms+=16){
            auto host=raw;
            if(ms>=160)host.x=int16_t(100+2*(1+(ms-160)/16));
            else if(ms>=32)host.x=101;
            auto shown=walk.draw(host,s,ms>=136?6:5,true,910+ms);
            CHECK(shown.x>=last_x&&shown.x-host.x<=8);
            last_x=shown.x;
        }
        // Unacknowledged hard cap holds through normal draw frames, then settles back.
        walk=active;
        for(int t=926;t<1100;t+=16)walk.draw(raw,s,5,true,t);
        CHECK(walk.draw(raw,s,5,true,1100).x>100);
        for(int t=1116;t<1220;t+=16)walk.draw(raw,s,5,true,t);
        CHECK(walk.draw(raw,s,5,true,1220).x==100);
        // Key release immediately stops start lead.
        walk=active;walk.start(Input{5,0,0,0},7,912);CHECK(walk.draw(raw,s,0,true,915).x==100);
        // Opposite reversal while coasting is suppressed.
        walk=active;auto coasting=raw;coasting.x+=4;
        walk.draw(coasting,s,6,true,945);
        walk.start(Input{5,-127,0,0},8,950);
        CHECK(walk.draw(coasting,s,6,true,956).x==coasting.x&&!walk.command);
        // Solid tile wall clamping: flush against wall yields 0 nudge; approaching stops at edge; diagonal slides.
        {
            Scene walled=s;walled.tiles[3].solid=uint64_t(1)<<3; // tx=3, ty=3 => x=[192..255], y=[192..255]
            Actor flush=raw;flush.x=191;flush.y=200;
            WalkPrediction w{};w.draw(flush,walled,0,true,1000);
            w.start(Input{5,127,0,0},10,1010);
            CHECK(w.draw(flush,walled,10,true,1040).x==191);
            Actor near=raw;near.x=188;near.y=200;
            w={};w.draw(near,walled,0,true,1000);
            w.start(Input{5,127,0,0},11,1010);
            CHECK(w.draw(near,walled,11,true,1080).x==191);
            w={};w.draw(flush,walled,0,true,1000);
            w.start(Input{5,127,127,0},12,1010);
            auto diag=w.draw(flush,walled,12,true,1060);
            CHECK(diag.x==191&&diag.y>200&&diag.y<=208);
            // Walking inside an overhang tile already occupied by raw still predicts locally
            // while still stopping before an adjacent solid tile boundary.
            walled.tiles[3].solid|=uint64_t(1)<<2;
            Actor overhang=raw;overhang.x=156;overhang.y=200;
            w={};w.draw(overhang,walled,0,true,1000);
            w.start(Input{5,127,0,0},13,1010);
            CHECK(w.draw(overhang,walled,13,true,1060).x>156);
            w={};w.draw(flush,walled,0,true,1000);
            w.start(Input{5,127,0,0},14,1010);
            CHECK(w.draw(flush,walled,14,true,1060).x==191);
        }
        // Continuous 60 Hz jitter continuation: bridges brief packet delay while holding key, stops on release.
        {
            WalkPrediction j{};Actor a=raw;
            j.set_held(right);
            j.draw(a,s,0,true,1000);
            a.x+=3;j.draw(a,s,0,true,1016);
            a.x+=3;j.draw(a,s,0,true,1032);
            // Packet delayed to t=1064: draw at t=1060 smoothly advances without exceeding 6 qpx.
            auto bridged=j.draw(a,s,0,true,1060);
            CHECK(bridged.x>a.x&&bridged.x<=a.x+6);
            // Releasing key immediately stops continuation.
            j.set_held(Input{5,0,0,0});
            CHECK(j.draw(a,s,0,true,1062).x==a.x);
        }
        for(int discontinuity=0;discontinuity<8;discontinuity++){
            walk=active;auto actor=raw;auto scene=s;
            bool enabled=true;uint64_t now=928;
            switch(discontinuity){
            case 0:actor.id++;break;
            case 1:actor.generation++;break;
            case 2:actor.room++;scene.header.room++;break;
            case 3:actor.seat++;break;
            case 4:scene.header.epoch++;break;
            case 5:scene.header.spectator=1;break;
            case 6:actor.x+=150;break;
            case 7:enabled=false;break;
            }
            CHECK(walk.draw(actor,scene,0,enabled,now).x==actor.x&&!walk.command);
        }
        for(int x:{-127,0,127})for(int y:{-127,0,127}){
            walk={};walk.draw(raw,s,0,true,1000);
            walk.start(Input{5,int8_t(x),int8_t(y),0},9,1010);
            const auto shown=walk.draw(raw,s,0,true,1060);
            CHECK(std::hypot(shown.x-raw.x,shown.y-raw.y)<=8);
        }
    }
    {
        using namespace drmission;
        Receiver r{};
        r.shown.header.epoch=2;r.shown.header.number=17;r.shown.header.room=4;r.shown.header.count=2;
        auto &player=r.shown.actors[0];player.kind=1;player.room=4;player.seat=1;
        auto &other=r.shown.actors[1];other.kind=1;other.room=3;other.seat=0;
        PlayerMotion m{2,17,4,2,{},{}};
        CHECK(valid_motion(m,r));
        // Unreliable PlayerMotion stays applicable while a newer scene is pending or m.frame > shown.header.number (same epoch/room).
        r.pending=true;CHECK(valid_motion(m,r));r.pending=false;
        m.frame=18;CHECK(valid_motion(m,r));m.frame=17;
        m.anim[1]=uint8_t(1|(2<<1));CHECK(valid_motion(m,r));
        m.anim[1]=uint8_t(0|(3<<1));CHECK(!valid_motion(m,r)); // invalid step 3
        m.anim[1]=8;CHECK(!valid_motion(m,r)); // invalid upper bit
        m.anim[1]=1;m.anim[0]=1;CHECK(!valid_motion(m,r)); // unmasked seat must have anim 0
        m.anim[0]=0;m.anim[1]=0;
        for(unsigned mask=0;mask<=255;mask++){m.mask=uint8_t(mask);CHECK(valid_motion(m,r)==(mask==2));}
        m.mask=2;m.epoch--;CHECK(!valid_motion(m,r));m.epoch++;
        m.frame--;CHECK(!valid_motion(m,r));m.frame++;
        m.room--;CHECK(!valid_motion(m,r));m.room++;
        player.kind=2;CHECK(!valid_motion(m,r));
        r.shown.header.count=4;
        for(int i=0;i<4;i++){
            auto &a=r.shown.actors[i];a.kind=1;a.room=m.room;a.seat=uint8_t(i);
        }
        for(unsigned mask=1;mask<16;mask++){m.mask=uint8_t(mask);CHECK(valid_motion(m,r));}
        m.mask=2;
        m.weapon[1]=1025;CHECK(valid_motion(m,r));
        m.weapon[1]=1026;CHECK(!valid_motion(m,r));m.weapon[1]=0;
        m.weapon[0]=5;CHECK(!valid_motion(m,r));m.weapon[0]=0; // unmasked weapon rejected
        m.attack_ack[1]=7;m.attack_state[1]=15;CHECK(valid_motion(m,r));
        m.attack_state[1]=16;CHECK(!valid_motion(m,r)); // upper bit rejected
        m.attack_ack[1]=0;m.attack_state[1]=4;CHECK(!valid_motion(m,r)); // accepted bit requires non-zero ack
        m.attack_state[1]=1;CHECK(valid_motion(m,r));
        m.attack_state[0]=1;CHECK(!valid_motion(m,r));m.attack_state[0]=0;
        m.attack_ack[0]=1;CHECK(!valid_motion(m,r));m.attack_ack[0]=0;
        CHECK(UnreliableHeaderBytes+sizeof(m)==94&&UnreliableHeaderBytes+sizeof(m)<1100);
    }
    // Step 4: Unreliable PlayerMotion 64-bit counter, replay/out-of-order rejection, domain-separated nonce, and malformed flood kick.
    {
        uint8_t ubuf[MaxPacketBytes]{},h2g[16]{},g2h[16]{};
        uint8_t fp[32]{1,2,3,4},seed[16]{9,8,7,6,5,4,3,2,1,10,11,12,13,14,15,16};
        Session::derive_unreliable_nonce(seed,true,h2g);
        Session::derive_unreliable_nonce(seed,false,g2h);
        CHECK(memcmp(h2g,seed,16)!=0&&memcmp(g2h,seed,16)!=0&&memcmp(h2g,g2h,16)!=0);
        Session guest{},host{};
        guest.begin(false,fp,seed);guest.phase=Phase::Ready;memcpy(guest.nonce,seed,16);
        host.begin(true,fp,seed);host.phase=Phase::Ready;memcpy(host.nonce,seed,16);
        drmission::PlayerMotion pm{1,10,2,2,{},{}};
        Packet up{};
        // Only PlayerMotion can be encoded unreliable; reliable nonce must NEVER be accepted as unreliable.
        CHECK(encode_unreliable(ubuf,Type::MissionInput,1,h2g,&pm,sizeof(pm))==0);
        size_t bad_nonce_n=encode_unreliable(ubuf,Type::PlayerMotion,1,seed,&pm,sizeof(pm));
        CHECK(bad_nonce_n==94&&decode(ubuf,bad_nonce_n,up)&&up.unreliable);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Invalid);
        // Reverse direction nonce also rejected.
        size_t rev_n=encode_unreliable(ubuf,Type::PlayerMotion,1,g2h,&pm,sizeof(pm));
        CHECK(rev_n==94&&decode(ubuf,rev_n,up)&&guest.accept_unreliable(up)==UnreliableStatus::Invalid);
        // Valid 64-bit monotonic counter accepted; host must reject unreliable from guest.
        size_t n1=encode_unreliable(ubuf,Type::PlayerMotion,100,h2g,&pm,sizeof(pm));
        CHECK(n1==94&&decode(ubuf,n1,up)&&up.useq==100);
        CHECK(host.accept_unreliable(up)==UnreliableStatus::Invalid);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx==100);
        // Replay (same counter 100) and out-of-order older (99) are Stale (not Accepted!).
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Stale);
        size_t n0=encode_unreliable(ubuf,Type::PlayerMotion,99,h2g,&pm,sizeof(pm));
        CHECK(n0==94&&decode(ubuf,n0,up)&&guest.accept_unreliable(up)==UnreliableStatus::Stale);
        // Large 64-bit counter (> 32-bit) works cleanly.
        uint64_t big=(uint64_t(5)<<32)|77ull;
        size_t n2=encode_unreliable(ubuf,Type::PlayerMotion,big,h2g,&pm,sizeof(pm));
        CHECK(n2==94&&decode(ubuf,n2,up)&&up.useq==big);
        CHECK(guest.accept_unreliable(up)==UnreliableStatus::Accepted&&guest.urx==big);
        // Reliable PlayerMotion is rejected on reliable stream (strict separation).
        size_t rel_pm=encode(ubuf,Type::PlayerMotion,1,seed,&pm,sizeof(pm));
        CHECK(rel_pm==90&&decode(ubuf,rel_pm,up)&&!up.unreliable&&!guest.accept(up));
        // Sustained malformed unreliable flood triggers 1005 kick via Rate::check_malformed_unreliable.
        Rate mr{};bool mkicked=false;
        for(int i=0;i<40;i++){if(mr.check_malformed_unreliable(1000+i*10)==RateResult::Kick){mkicked=true;break;}}
        CHECK(mkicked);
    }
    // Remote-actor display interpolation: 3-pose adaptive playout buffer [60, 180] ms,
    // smooth bridging through late scenes, zero extrapolation, instant despawn/reuse/discontinuity reset.
    {
        using namespace drmission;
        RemoteInterpolation interp{};
        Scene s{};s.header.epoch=1;s.header.number=10;s.header.room=2;s.header.seat=1;s.header.count=2;
        s.actors[0]={1,1,100,100,0,2,1,1,0,0,0,0,0}; // player
        s.actors[1]={9,5,200,300,0,2,2,0,1,12,1,1,2}; // zombie
        CHECK(interp.draw(s.actors[1],s,true,1000).x==200);
        CHECK(interp.current_delay_ms()==75); // 1.5x 50ms + 0 jitter
        // Scene 11 at +50 ms (1050): zombie moved +20 qpx in x, +8 qpx in z.
        s.header.number=11;s.actors[1].x=220;s.actors[1].z=8;s.actors[1].facing=0;s.actors[1].step=0;
        auto mid0=interp.draw(s.actors[1],s,true,1050); // render_at=975 <= 1000 -> 200
        auto mid1=interp.draw(s.actors[1],s,true,1090); // render_at=1015 -> 206
        // Scene 12 at +50 ms (1100): zombie moved to 240, z=16.
        s.header.number=12;s.actors[1].x=240;s.actors[1].z=16;
        interp.commit(s,1100);
        auto mid2=interp.draw(s.actors[1],s,true,1110); // render_at=1035 -> 214
        // Even if scene 13 is 25 ms late (doesn't arrive by 1165), the 3-pose buffer smoothly bridges!
        auto bridge1=interp.draw(s.actors[1],s,true,1140); // render_at=1065 -> 226
        auto bridge2=interp.draw(s.actors[1],s,true,1165); // render_at=1090 -> 236
        auto end=interp.draw(s.actors[1],s,true,1175);     // render_at=1100 -> 240
        auto held=interp.draw(s.actors[1],s,true,1220);    // never extrapolates past 240
        CHECK(mid0.x==200&&mid1.x>200&&mid1.x<mid2.x&&mid2.x<220);
        CHECK(bridge1.x>220&&bridge1.x<bridge2.x&&bridge2.x<240&&end.x==240&&held.x==240);
        CHECK(mid1.z>0&&mid1.z<8&&bridge1.z>8&&bridge1.z<16&&end.z==16&&mid1.facing==0&&mid1.step==0&&mid1.pose==2);
        // Adaptive delay increases cleanly under 10 Hz / jittery arrivals and clamps to [60, 180] ms.
        uint64_t t=1220;
        for(int k=0;k<8;k++){
            t+=(k%2==0)?140:80;
            s.header.number++;s.actors[1].x=int16_t(240+(k+1)*10);
            interp.commit(s,t);
        }
        CHECK(interp.current_delay_ms()>=110&&interp.current_delay_ms()<=180);
        // Very slow 200 ms intervals never push delay above 180 ms.
        for(int k=0;k<10;k++){t+=200;s.header.number++;s.actors[1].x+=4;interp.commit(s,t);}
        CHECK(interp.current_delay_ms()==180);
        // Player actor is never modified by RemoteInterpolation.
        CHECK(interp.draw(s.actors[0],s,true,t+16).x==100);
        // Reused ID with incremented generation starts cleanly with zero blend error.
        s.header.number++;s.actors[1].generation=6;s.actors[1].x=224;
        CHECK(interp.draw(s.actors[1],s,true,t+50).x==224);
        // Despawn clears entry immediately so later reuse at same ID starts clean.
        s.header.number++;s.header.count=1;interp.commit(s,t+100);
        CHECK(!interp.entries[9].generation);
        // Teleport > 128 qpx does not blend across the room.
        s.header.number++;s.header.count=2;s.actors[1].generation=7;s.actors[1].x=220;
        interp.draw(s.actors[1],s,true,t+150);
        s.header.number++;s.actors[1].x=400;
        CHECK(interp.draw(s.actors[1],s,true,t+200).x==400);
        // Room change resets history cleanly.
        s.header.number++;s.header.room=3;s.actors[0].room=3;s.actors[1].room=3;s.actors[1].x=410;
        CHECK(interp.draw(s.actors[1],s,true,t+250).x==410);
        // Long gap (> 350 ms) resets history cleanly.
        s.header.number++;s.actors[1].x=420;
        CHECK(interp.draw(s.actors[1],s,true,t+650).x==420);
        // Disabled immediately returns raw.
        s.header.number++;s.actors[1].x=430;
        CHECK(interp.draw(s.actors[1],s,false,t+700).x==430);
    }
    for(unsigned seconds=120;seconds<=300;seconds+=30){
        const uint64_t start=29000,end=start+1000*seconds;
        CHECK(!recovery_wire::expired(start,seconds,end-1));
        CHECK(recovery_wire::expired(start,seconds,end));
        CHECK(recovery_wire::expired(start,seconds,end+1));
        CHECK(!recovery_wire::expired(start,0,end+1));
    }
    for(unsigned op=0;op<256;op++){
        uint8_t wire[5]={uint8_t(op)};
        for(auto value:{0u,1u,119u,120u,300u,301u,UINT32_MAX}){
            wr32(wire+1,value);
            CHECK(recovery_wire::valid(true,wire,5)==((op==3||op==5||op==8||op==9)&&value!=0));
            CHECK(recovery_wire::valid(false,wire,5)==(op==6||(op==0&&(!value||(value>=120&&value<=300)))||((op==1||op==2||op==4||op==7)&&value)));
            CHECK(!recovery_wire::valid(true,wire,4));
        }
    }
    Access a;CHECK(a.parse(""));CHECK(!a.contains(76561198000000001ull));
    CHECK(a.parse("76561198000000001, 76561198000000002"));CHECK(a.count==2);
    CHECK(authorized(a,76561198000000009ull,76561198000000001ull,true,true,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000001ull,false,true,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000001ull,true,false,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000001ull,true,true,false));
    CHECK(!authorized(a,76561198000000001ull,76561198000000001ull,true,true,true));
    CHECK(!authorized(a,76561198000000009ull,76561198000000003ull,true,true,true));
    for(auto s:{"1","0","-1","76561198000000001x","18446744073709551616","76561198000000001,","76561198000000001,76561198000000001"})CHECK(!a.parse(s));
    uint8_t fp[32]={1,3,5},seed[16]={4,2,1},buf[MaxPacketBytes];Session h,c;h.begin(true,fp,seed);c.begin(false,fp,seed);Packet p;
    size_t n=encode(buf,Type::Challenge,++h.tx,h.nonce,fp,32);CHECK(n==64);CHECK(decode(buf,n,p));CHECK(c.accept(p));
    CHECK(!c.accept(p)); // replay
    n=encode(buf,Type::Hello,++c.tx,c.nonce,fp,32);CHECK(decode(buf,n,p));CHECK(h.accept(p));
    n=encode(buf,Type::Ready,++h.tx,h.nonce,fp,32);CHECK(decode(buf,n,p));CHECK(c.accept(p));CHECK(c.phase==Phase::Ready);
    uint8_t stamp[8]={7};n=encode(buf,Type::Ping,++c.tx,c.nonce,stamp,8);CHECK(decode(buf,n,p));CHECK(h.accept(p));
    CHECK(!h.accept(p));buf[16]^=1;wr32(buf+12,h.rx+1);CHECK(decode(buf,n,p));CHECK(!h.accept(p));
    c.begin(false,fp,seed);n=encode(buf,Type::Challenge,1,seed,fp,32);buf[32]^=1;CHECK(decode(buf,n,p));CHECK(!c.accept(p));
    for(size_t size=0;size<64;size++)CHECK(!decode(buf,size,p));
    CHECK(!decode(buf,MaxPacketBytes+1,p));n=encode(buf,Type::Challenge,1,seed,fp,32);buf[7]=1;CHECK(!decode(buf,n,p));buf[7]=0;buf[6]=250;CHECK(!decode(buf,n,p));
    n=encode(buf,Type::Ping,1,seed,stamp,8);wr32(buf+8,0xffffffff);CHECK(!decode(buf,n,p));
    CHECK(!encode(buf,Type::Hello,0,seed,fp,32));
    Character pick{};strcpy(pick.name,"Buddy");
    CHECK(valid_character(pick));
    for(int i=0;i<3;i++){
        Session host,guest;uint8_t key[16]={uint8_t(i+1)};
        host.begin(true,fp,key);guest.begin(false,fp,key);
        auto deliver=[&](Session &from,Session &to,Type t,const void *body,size_t len){
            size_t bytes=encode(buf,t,++from.tx,from.nonce,body,len);return bytes&&decode(buf,bytes,p)&&to.accept(p);
        };
        CHECK(deliver(host,guest,Type::Challenge,fp,32));CHECK(deliver(guest,host,Type::Hello,fp,32));CHECK(deliver(host,guest,Type::Ready,fp,32));
        CHECK(deliver(guest,host,Type::Pick,&pick,sizeof(pick)));
        uint8_t wire[SeatBytes];Seat slot{76561198000000010ull+unsigned(i),pick},copy{};
        write_seat(wire,i+1,slot);CHECK(deliver(host,guest,Type::SeatUpdate,wire,sizeof(wire)));
        CHECK(read_seat(p.body,copy));CHECK(copy.id==slot.id);CHECK(!strcmp(copy.character.name,"Buddy"));
        CHECK(!deliver(guest,host,Type::SeatUpdate,wire,sizeof(wire)));guest.tx--;
        uint8_t award[2]={1,2};CHECK(!deliver(guest,host,Type::Award,award,2));guest.tx--;
        CHECK(deliver(host,guest,Type::Award,award,2));
        CHECK(!deliver(guest,host,Type::Collect,&pick,sizeof(pick)));guest.tx--;
        CHECK(deliver(host,guest,Type::Collect,&pick,sizeof(pick)));
        uint8_t town=1;CHECK(deliver(host,guest,Type::Activity,&town,1));
        CHECK(!deliver(guest,host,Type::Activity,&town,1));guest.tx--;
        CHECK(deliver(guest,host,Type::ReturnLobby,&town,1));
        CHECK(!deliver(host,guest,Type::ReturnLobby,&town,1));
        wire[0]=4;CHECK(!read_seat(wire,copy));
    }
    Character bad=pick;memset(bad.name,'x',40);CHECK(!valid_character(bad));bad=pick;bad.name[0]=34;CHECK(!valid_character(bad));
    bad=pick;bad.name[0]=0;CHECK(!valid_character(bad));bad=pick;bad.slots=9;CHECK(!valid_character(bad));
    // Every bit of the pack ID is checked in BOTH directions, including Ready.
    for(int bit=0;bit<256;bit++){
        uint8_t other[32];memcpy(other,fp,32);other[bit/8]^=uint8_t(1u<<(bit%8));
        for(Type type:{Type::Challenge,Type::Hello,Type::Ready}){
            Session receiver;receiver.begin(type==Type::Hello,fp,seed);
            if(type==Type::Ready){receiver.phase=Phase::AwaitReady;memcpy(receiver.nonce,seed,16);}
            n=encode(buf,type,1,seed,other,32);CHECK(decode(buf,n,p));
            const auto phase=receiver.phase;CHECK(!receiver.accept(p));CHECK(receiver.rx==0&&receiver.phase==phase);
        }
    }
    // No file/blob/URL extension can be smuggled in through an unknown type,
    // appended bytes, a different protocol or a pre-handshake game record.
    for(int type=0;type<256;type++)if(!type_valid(Type(type))){
        n=encode(buf,Type::Ping,1,seed,stamp,8);buf[6]=uint8_t(type);CHECK(!decode(buf,n,p));
    }
    n=encode(buf,Type::Pick,1,seed,&pick,sizeof(pick));buf[n]=0;CHECK(!decode(buf,n+1,p));
    buf[4]=2;CHECK(!decode(buf,n,p));
    for(bool host:{false,true}){
        Session before;before.begin(host,fp,seed);
        n=encode(buf,Type::Pick,1,seed,&pick,sizeof(pick));CHECK(decode(buf,n,p));CHECK(!before.accept(p));
    }
    uint8_t catalog[ContentBytes]={};memcpy(catalog,"DRAC0002",8);
    for(int i=0;i<14;i++)catalog[8+2*i]=3;
    catalog[8+2*(7+4)]=0;
    catalog[36]=27;catalog[38]=24;
    catalog[41]=7;catalog[42]=4;catalog[297]=7;
    ContentCatalog content;CHECK(!content.appearance(pick));CHECK(content.load(catalog,sizeof(catalog)));
    CHECK(content.appearance(pick));
    bad=pick;bad.specialHead=1;CHECK(content.appearance(bad));
    bad.headLarge=1;CHECK(content.appearance(bad));bad.specialHead=2;CHECK(!content.appearance(bad));
    bad=pick;bad.specialHead=2;CHECK(!content.appearance(bad));
    bad.specialHead=255;CHECK(!content.appearance(bad));
    bad=pick;bad.specialBody=2;CHECK(content.appearance(bad));bad.specialBody=3;CHECK(!content.appearance(bad));
    bad=pick;bad.special=3;CHECK(!content.appearance(bad));bad.special=1;CHECK(content.appearance(bad));
    bad=pick;bad.headLarge=2;CHECK(!content.appearance(bad));
    for(size_t size=0;size<ContentBytes;size++)CHECK(!content.load(catalog,size));
    CHECK(!content.load(catalog,ContentBytes+1));CHECK(content.load(catalog,sizeof(catalog)));
    catalog[0]^=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[0]^=1;
    catalog[40]=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[40]=0;
    catalog[296]=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[296]=0;
    catalog[44]=8;CHECK(!content.load(catalog,sizeof(catalog)));CHECK(!content.appearance(pick));catalog[44]=0;
    catalog[9]=2;CHECK(!content.load(catalog,sizeof(catalog)));catalog[9]=0;
    catalog[36]=0;CHECK(!content.load(catalog,sizeof(catalog)));catalog[36]=27;
    catalog[8+2*(7+4)]=1;CHECK(!content.load(catalog,sizeof(catalog)));catalog[8+2*(7+4)]=0;
    CHECK(content.load(catalog,sizeof(catalog)));
    bad=pick;bad.parts[0]=3;CHECK(!content.appearance(bad));
    bad=pick;bad.skin=27;CHECK(!content.appearance(bad));
    bad=pick;bad.hair=24;CHECK(!content.appearance(bad));
    for(unsigned part=0;part<7;part++){
        CHECK(part_in_pack(part,0,3));CHECK(part_in_pack(part,2,3));
        CHECK(part_in_pack(part,3,3)==(part>0&&part<5));
        CHECK(!part_in_pack(part,4,3));CHECK(!part_in_pack(part,256,3));
        CHECK(!part_in_pack(part,0,-1));
    }
    CHECK(part_in_pack(4,0,0));CHECK(!part_in_pack(0,0,0));CHECK(!part_in_pack(5,0,0));
    // Two-stage host flood guard: absorbs 6s lag clumps (180 burst), soft-drops transient
    // MissionInput bursts without kicking, and kicks only on sustained >=3s or runaway floods.
    {
        Rate r;
        CHECK(r.check(Type::MissionInput,1000)==RateResult::Accept);
        CHECK(r.check(Type::MissionInput,999)==RateResult::Kick); // monotonic violation
        r={};
        for(int i=0;i<180;i++)CHECK(r.check(Type::MissionInput,1000)==RateResult::Accept);
        // Transient burst of 40 extra MissionInputs in the same clump drops cleanly without kicking.
        for(int i=0;i<40;i++)CHECK(r.check(Type::MissionInput,1000)==RateResult::Drop);
        // Rare control message during transient burst is still accepted.
        CHECK(r.check(Type::Ping,1000)==RateResult::Accept);
        // Resuming normal ~30 pkt/s refills above threshold and clears flood state.
        for(int step=1;step<=40;step++){
            CHECK(r.check(Type::MissionInput,1000+step*35)==RateResult::Accept);
        }
        CHECK(r.flood_since==0&&r.dropped==0);
        // Sustained 100 pkt/s flood (> 66.7/s limit) kicks once overflow persists >= 3000 ms.
        r={};
        bool saw_drop=false,saw_kick=false;uint64_t kick_at=0;
        for(uint64_t t=1000;t<=10000&&!saw_kick;t+=10){
            auto res=r.check(Type::MissionInput,t);
            if(res==RateResult::Drop)saw_drop=true;
            if(res==RateResult::Kick){saw_kick=true;kick_at=t;}
        }
        CHECK(saw_drop&&saw_kick&&kick_at>=4000);
        // Runaway bot (> 400 excess packets in one frame) is kicked immediately.
        r={};
        for(int i=0;i<180;i++)CHECK(r.check(Type::MissionInput,2000)==RateResult::Accept);
        for(int i=0;i<400;i++)CHECK(r.check(Type::MissionInput,2000)==RateResult::Drop);
        CHECK(r.check(Type::MissionInput,2000)==RateResult::Kick);
    }
    // Deterministic malformed-input corpus; parser must never read outside it.
    uint32_t rng=83;for(int t=0;t<100000;t++){for(auto &b:buf){rng=rng*1664525+1013904223;b=uint8_t(rng>>24);}decode(buf,size_t(t%(MaxPacketBytes+1)),p);}
    // Exercise body parsing too: random noise almost always fails at Magic.
    // These packets have valid headers and exact lengths, but hostile payloads.
    unsigned semantic_rejections=0;
    for(int t=0;t<10000;t++){
        uint8_t body[MaxPacketBytes-HeaderBytes];
        for(auto &b:body){rng=rng*1664525+1013904223;b=uint8_t(rng>>24);}
        Type type=Type(1+t%10);size_t bytes=body_bytes(type);
        n=encode(buf,type,1,seed,body,bytes);CHECK(n!=0);CHECK(decode(buf,n,p));
        if(type==Type::Pick||type==Type::Collect){
            Character fuzz{};memcpy(&fuzz,p.body,sizeof(fuzz));
            if(!valid_character(fuzz))semantic_rejections++;
        }else if(type==Type::SeatUpdate){
            Seat fuzz{};if(!read_seat(p.body,fuzz))semantic_rejections++;
        }
    }
    CHECK(semantic_rejections==3000);
    {
        using namespace drmission;
        Receiver r;Frame f{1,1,0,0,2,1,1,0,24,32};TileRow row{};row.number=1;
        Frame clock=f;
        set_clock(clock,86460,7,false);CHECK(clock.clock_minute==1&&clock.clock_day==7);
        set_clock(clock,46800,10000,false);CHECK(clock.clock_minute==780&&!clock.clock_day);
        set_clock(clock,60,9,true);CHECK(clock.clock_minute==HiddenClock&&!clock.clock_day);
        set_clock(clock,0,9,false);CHECK(clock.clock_minute==HiddenClock&&!clock.clock_day);
        clock.clock_day=1;CHECK(!r.begin(clock,1));
        clock.clock_minute=1441;CHECK(!r.begin(clock,1));
        clock.clock_minute=1439;clock.clock_day=10000;CHECK(!r.begin(clock,1));
        Actor npc{};npc.kind=4;npc.generation=3;
        CHECK(!appearance_ready(2,npc,2,1));CHECK(!appearance_ready(2,npc,1,3));
        CHECK(appearance_ready(2,npc,2,3));npc.upper=1;CHECK(appearance_ready(2,npc,0,0));
        auto bad_room=f;bad_room.room_columns=0;CHECK(!r.begin(bad_room,1));
        bad_room=f;bad_room.room_rows=513;CHECK(!r.begin(bad_room,1));
        CHECK(!r.begin(f,2));CHECK(r.begin(f,1));CHECK(!r.begin(f,1));
        row.sprite[0][0]=33;CHECK(!r.tile(row,33));row.sprite[0][0]=32;
        row.solid=uint64_t(1)<<Rows;CHECK(!r.tile(row,33));row.solid=uint64_t(1)<<2;
        for(int y=0;y<Rows;y++){row.row=y;CHECK(r.tile(row,33));}
        Actors batch{};batch.number=1;batch.count=2;
        batch.values[0]={1,1,10,20,0,0,1,0,0,0,0,0,0};
        batch.values[1]={2,1,30,40,0,1,1,1,1,0,0,0,0};
        CHECK(r.actors(batch,33));CHECK(r.shown.header.number==1);
        // Actor weapon / aim_angle / swing_ticks bounds checks
        {
            Frame bf=f;bf.number=2;bf.changed_rows=0;bf.count=2;
            Actors ba=batch;ba.number=2;
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].weapon=1026;CHECK(!tmp.actors(ba,33));}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].weapon=5;ba.values[0].aim_angle=3601;CHECK(!tmp.actors(ba,33));}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].aim_angle=900;ba.values[0].swing_ticks=16;CHECK(!tmp.actors(ba,33));}
            {Receiver tmp=r;CHECK(tmp.begin(bf,1));ba.values[0].swing_ticks=15;CHECK(tmp.actors(ba,33));}
            // Non-human actors (zombies/props) must have 0 weapon/aim/swing_ticks.
            bf.count=3;Actors bz=batch;bz.number=2;bz.count=3;
            bz.values[2]={3,1,50,60,0,1,2,0,0,1,0,0,0,5,0,0};
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].weapon=0;bz.values[2].swing_ticks=1;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(!tmp2.actors(bz,33));}
            bz.values[2].swing_ticks=0;
            {Receiver tmp2=r;CHECK(tmp2.begin(bf,1));CHECK(tmp2.actors(bz,33));}
        }
        CHECK(!r.begin(f,1));f.number=2;
        f.changed_rows=uint64_t(1)<<Rows;CHECK(!r.begin(f,1));
        f.changed_rows=0;auto moved=f;moved.room=2;CHECK(!r.begin(moved,1));
        CHECK(r.begin(f,1));row.number=2;CHECK(!r.tile(row,33));
        batch.number=2;CHECK(r.actors(batch,33));CHECK(r.shown.tiles[0].sprite[0][0]==32);
        f.number=3;f.changed_rows=8;CHECK(r.begin(f,1));
        row.number=3;row.row=4;CHECK(!r.tile(row,33));
        batch.number=3;CHECK(!r.actors(batch,33));CHECK(r.shown.header.number==2);
        row.row=3;row.sprite[0][0]=7;CHECK(r.tile(row,33));CHECK(!r.tile(row,33));
        CHECK(r.actors(batch,33));CHECK(r.shown.header.number==3);
        CHECK(r.shown.tiles[3].sprite[0][0]==7&&r.shown.tiles[0].sprite[0][0]==32);
        // Tight Frame room bounds & held room-size invariant:
        // Current room is 24x32 (< 63x63), so any non-zero left/top or mid-room resize must be rejected.
        {
            Frame bad=f;bad.number=4;bad.changed_rows=0;
            bad.left=-1;CHECK(!r.begin(bad,1));
            bad.left=-Columns;CHECK(!r.begin(bad,1));
            bad.left=1;CHECK(!r.begin(bad,1));
            bad.left=0;bad.top=-1;CHECK(!r.begin(bad,1));
            bad.top=1;CHECK(!r.begin(bad,1));
            bad.top=0;bad.room_columns=100;CHECK(!r.begin(bad,1)); // mid-room resize without new_room rejected
            bad.room_columns=24;bad.room_rows=100;CHECK(!r.begin(bad,1));
        }
        // Raw shift_tiles extreme jump safety (±500, INT_MIN/INT_MAX) and UnknownTileSprite sentinel.
        {
            TileRow grid[Rows]{};
            grid[10].sprite[20][0]=19;grid[10].solid=uint64_t(1)<<20;
            shift_tiles(grid,500,-500,UnknownTileSprite);
            for(int y=0;y<Rows;y++){
                CHECK(grid[y].row==y&&grid[y].solid==0);
                for(int x=0;x<Columns;x++)CHECK(grid[y].sprite[x][0]==UnknownTileSprite);
            }
            shift_tiles(grid,INT32_MIN,INT32_MAX,0);
            for(int y=0;y<Rows;y++)for(int x=0;x<Columns;x++)CHECK(grid[y].sprite[x][0]==0);
        }
        // Enter a 512x512 room (new_room requires AllRows and changed_cols==0) and verify
        // out-of-room anchors (> 512-63 = 449) fail, then test jump matrix:
        // (0,0), (+1,0), (-1,0), (0,+1), (0,-1), (+1,+1), (-8,+5), (+62,0), (-62,0),
        // (0,+62), (+63,0), (+449,+449), (-449,-449), including all-zero floor regions
        // to prove UnknownTileSprite prevents silent holes and guest == host after every jump.
        {
            auto world_cell=[](int wx,int wy,uint16_t out[5],bool &solid){
                memset(out,0,sizeof(uint16_t)*5);
                // Leave region x in [70..80] intentionally all-zero empty floor to verify UnknownTileSprite!
                if(wx<70||wx>80){
                    out[0]=uint16_t(1+(wx*7+wy*13)%31);
                    out[2]=uint16_t((wx+wy)%5==0?14:0);
                }
                solid=((wx*3+wy*5)%11)==0;
            };
            TileRow host_rows[Rows]{},cur_rows[Rows]{};
            auto build_window=[&](int left,int top,uint32_t num){
                for(int y=0;y<Rows;y++){
                    cur_rows[y]={};cur_rows[y].number=num;cur_rows[y].row=uint8_t(y);
                    for(int x=0;x<Columns;x++){
                        bool sol=false;world_cell(left+x,top+y,cur_rows[y].sprite[x],sol);
                        if(sol)cur_rows[y].solid|=uint64_t(1)<<x;
                    }
                }
            };
            f.number=4;f.room=5;f.room_columns=512;f.room_rows=512;f.left=0;f.top=0;
            f.changed_rows=AllRows;f.changed_cols=1;CHECK(!r.begin(f,1)); // new_room rejects changed_cols
            f.changed_cols=0;
            Frame over=f;over.left=450;CHECK(!r.begin(over,1));
            over=f;over.top=450;CHECK(!r.begin(over,1));
            CHECK(r.begin(f,1));
            build_window(0,0,4);
            for(int y=0;y<Rows;y++){host_rows[y]=cur_rows[y];CHECK(r.tile(host_rows[y],33));}
            batch.number=4;batch.values[0].room=5;batch.values[1].room=5;
            CHECK(r.actors(batch,33));
            CHECK(!memcmp(r.shown.tiles,host_rows,sizeof(host_rows)));

            // Check ordering & bit-63 guards on TileCol explicitly on a (+1,+1) step first.
            {
                Frame step=f;step.number=5;step.left=1;step.top=1;
                step.changed_rows=uint64_t(1)<<(Rows-1);step.changed_cols=uint64_t(1)<<(Columns-1);
                Receiver tmp=r;CHECK(tmp.begin(step,1));
                TileCol col{};col.number=5;col.col=Columns-1;col.solid=uint64_t(1)<<2;
                CHECK(!tmp.col(col,33)); // rows must arrive before columns
                TileRow erow{};erow.number=5;erow.row=Rows-1;CHECK(tmp.tile(erow,33));
                Actors ab=batch;ab.number=5;CHECK(!tmp.actors(ab,33)); // cols must arrive before actors
                col.solid=uint64_t(1)<<Rows;CHECK(!tmp.col(col,33)); // bit 63 invalid
            }

            const int jumps[][2]={
                {0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1},{18,0},{-8,5},
                {62,0},{-62,0},{0,62},{0,-62},{63,0},{-63,0},{449,449},{-449,-449}
            };
            int cur_left=0,cur_top=0;uint32_t seq_num=5;
            for(auto &j:jumps){
                int next_left=std::clamp(cur_left+j[0],0,512-Columns);
                int next_top=std::clamp(cur_top+j[1],0,512-Rows);
                //Ensure exact requested jump is exercised from valid starting point when large.
                if(j[0]==-62&&cur_left<62){cur_left=100;next_left=38;}
                if(j[1]==-62&&cur_top<62){cur_top=100;next_top=38;}
                if(j[0]==-63&&cur_left<63){cur_left=100;next_left=37;}
                if(cur_left!=r.shown.header.left||cur_top!=r.shown.header.top){
                    f.number=seq_num++;f.left=int16_t(cur_left);f.top=int16_t(cur_top);
                    shift_tiles(host_rows,cur_left-r.shown.header.left,cur_top-r.shown.header.top,UnknownTileSprite);
                    build_window(cur_left,cur_top,f.number);
                    f.changed_rows=AllRows;f.changed_cols=0;
                    CHECK(r.begin(f,1));
                    for(int y=0;y<Rows;y++){host_rows[y]=cur_rows[y];CHECK(r.tile(host_rows[y],33));}
                    batch.number=f.number;CHECK(r.actors(batch,33));
                }
                const int dx=next_left-cur_left,dy=next_top-cur_top;
                shift_tiles(host_rows,dx,dy,UnknownTileSprite);
                build_window(next_left,next_top,seq_num);
                uint64_t diff[Rows]{},row_mask=0,col_mask=0,h_rows=0,h_cols=0;
                for(int y=0;y<Rows;y++){
                    uint64_t rd=cur_rows[y].solid^host_rows[y].solid;
                    for(int x=0;x<Columns;x++)
                        if(memcmp(host_rows[y].sprite[x],cur_rows[y].sprite[x],sizeof(cur_rows[y].sprite[x])))
                            rd|=uint64_t(1)<<x;
                    diff[y]=rd;
                    if(rd){row_mask|=uint64_t(1)<<y;col_mask|=rd;}
                    if(__builtin_popcountll(rd)>4)h_rows|=uint64_t(1)<<y;
                    else h_cols|=rd;
                }
                f.number=seq_num++;f.left=int16_t(next_left);f.top=int16_t(next_top);
                int nr=__builtin_popcountll(row_mask),nc=__builtin_popcountll(col_mask);
                int nh=__builtin_popcountll(h_rows)+__builtin_popcountll(h_cols);
                if(!row_mask){f.changed_rows=0;f.changed_cols=0;}
                else if(nr<=nc&&nr<=nh){f.changed_rows=row_mask;f.changed_cols=0;}
                else if(nc<=nh){f.changed_rows=0;f.changed_cols=col_mask;}
                else{f.changed_rows=h_rows;f.changed_cols=h_cols;}
                CHECK(r.begin(f,1));
                for(int y=0;y<Rows;y++)if(f.changed_rows&(uint64_t(1)<<y)){
                    host_rows[y]=cur_rows[y];CHECK(r.tile(host_rows[y],33));
                }
                for(int x=0;x<Columns;x++)if(f.changed_cols&(uint64_t(1)<<x)){
                    const uint64_t bit=uint64_t(1)<<x;
                    TileCol c{};c.number=f.number;c.col=uint8_t(x);
                    for(int y=0;y<Rows;y++){
                        memcpy(host_rows[y].sprite[x],cur_rows[y].sprite[x],sizeof(c.sprite[y]));
                        if(cur_rows[y].solid&bit){host_rows[y].solid|=bit;c.solid|=uint64_t(1)<<y;}
                        else host_rows[y].solid&=~bit;
                        memcpy(c.sprite[y],host_rows[y].sprite[x],sizeof(c.sprite[y]));
                    }
                    CHECK(r.col(c,33));
                }
                batch.number=f.number;CHECK(r.actors(batch,33));
                for(int y=0;y<Rows;y++){
                    CHECK(r.shown.tiles[y].solid==host_rows[y].solid);
                    CHECK(!memcmp(r.shown.tiles[y].sprite,host_rows[y].sprite,sizeof(host_rows[y].sprite)));
                }
                cur_left=next_left;cur_top=next_top;
            }
        }
        CHECK(valid_input({1,-127,127,8}));CHECK(!valid_input({0,0,0,1}));
        CHECK(valid_input({1,0,0,1,3600}));CHECK(!valid_input({1,0,0,1,3601}));
        CHECK(valid_input({1,0,0,0,0,-5}));CHECK(valid_input({1,0,0,0,0,5}));
        CHECK(!valid_input({1,0,0,0,0,-6}));CHECK(!valid_input({1,0,0,0,0,6}));
        CHECK(!valid_input({1,-128,5,0}));CHECK(!valid_input({1,1,1,16}));
        {
            // Step 1: Soft-dropped MissionInputs preserve rising edges & wheel steps while dropping movement/aim.
            drnet::Rate rate{};
            HostInputLatch latch{};
            uint32_t dir_seq=0,seq=1;
            const uint64_t t0=50000;
            unsigned accepted=0,dropped=0;
            // Send 300 packets in one burst (> 180 token burst).
            // Packets 1..180 accepted (with movement x=127, aim=900).
            // Packets 181..300 soft-dropped (carry different x=-127, aim=1800 which MUST be dropped,
            // plus Attack/Special/Use/Tab taps and 3 wheel notches inside 200..260!).
            for(int i=0;i<300;i++){
                Input in{1,i<180?int8_t(127):int8_t(-127),0,0,uint16_t(i<180?900:1800),0};
                if(i==210)in.buttons=1; // Attack press in dropped tail
                if(i==211)in.buttons=0; // Attack release in dropped tail
                if(i==215)in.buttons=2; // Special press in dropped tail
                if(i==216)in.buttons=0; // Special release in dropped tail
                if(i==220)in.buttons=4; // Use press in dropped tail
                if(i==221)in.buttons=0; // Use release in dropped tail
                if(i==225)in.buttons=8; // Tab press in dropped tail
                if(i==226)in.buttons=0;
                if(i==230||i==235||i==240)in.weapon_steps=1; // 3 wheel notches in dropped tail
                auto rr=rate.check(Type::MissionInput,t0);
                CHECK(rr!=drnet::RateResult::Kick);
                if(rr==drnet::RateResult::Accept){++accepted;latch.receive(in,false,seq++,dir_seq);}
                else{++dropped;latch.receive(in,true,seq++,dir_seq);}
            }
            CHECK(accepted==180&&dropped==120);
            // Movement and aim from dropped packets were NOT applied (still x=127, aim=900 from #180).
            CHECK(latch.input.x==127&&latch.input.aim==900);
            // Each tap in the dropped tail fires once on first poll, never twice on second poll!
            CHECK(latch.poll_tick_buttons()==7);
            CHECK(latch.poll_tick_buttons()==0);
            CHECK(latch.consume_tab());
            CHECK(!latch.consume_tab());
            CHECK(latch.pending_weapon_steps==3);
            // Clamping prevents modified client from overflowing pending_weapon_steps.
            for(int i=0;i<20;i++)latch.receive({1,0,0,0,0,5},true,seq++,dir_seq);
            CHECK(latch.pending_weapon_steps==12);
            for(int i=0;i<20;i++)latch.receive({1,0,0,0,0,-5},true,seq++,dir_seq);
            CHECK(latch.pending_weapon_steps==-12);
            // Flood bot continuing past 400 excess still gets kicked with 1005.
            bool kicked=false;
            for(int i=0;i<350&&!kicked;i++)if(rate.check(Type::MissionInput,t0)==drnet::RateResult::Kick)kicked=true;
            CHECK(kicked);

            // Cross-boundary 1: Press in dropped packet + release in accepted packet -> fires once (and preserves attack_seq).
            latch.reset();
            latch.receive({1,0,0,1,0,0,42},true,1,dir_seq);
            latch.receive({1,0,0,0,0,0,0},false,2,dir_seq);
            CHECK(latch.poll_tick_buttons()==1&&latch.consume_attack_seq()==42);
            CHECK(latch.poll_tick_buttons()==0&&latch.consume_attack_seq()==0);
            // Cross-boundary 1b (split across ticks): Press in dropped, tick polls, then release in accepted.
            latch.reset();
            latch.receive({1,0,0,1,0,0},true,1,dir_seq);
            CHECK(latch.poll_tick_buttons()==1);
            latch.receive({1,0,0,0,0,0},false,2,dir_seq);
            CHECK(latch.poll_tick_buttons()==0);
            // Cross-boundary 2: Press in accepted packet + release in dropped packet (same batch) -> fires once, never sticks!
            latch.reset();
            latch.receive({1,0,0,2,0,0},false,1,dir_seq);
            latch.receive({1,0,0,0,0,0},true,2,dir_seq);
            CHECK(latch.poll_tick_buttons()==2);
            CHECK(latch.poll_tick_buttons()==0);
            // Cross-boundary 2b (split across ticks): Press in accepted, tick polls, then release in dropped -> tick 2 is 0!
            latch.reset();
            latch.receive({1,0,0,4,0,0},false,1,dir_seq);
            CHECK(latch.poll_tick_buttons()==4);
            latch.receive({1,0,0,0,0,0},true,2,dir_seq);
            CHECK(latch.poll_tick_buttons()==0);
        }
        CHECK(valid_menu_command({1,0,OpenMenu,0,0,0}));
        CHECK(valid_menu_command({1,0,CloseMenu,0,0,0}));
        CHECK(valid_menu_command({31,77,SwapGear,3,2,2}));
        CHECK(!valid_menu_command({1,0,SwapGear,1,0,0}));
        CHECK(!valid_menu_command({1,1,SwapGear,4,0,0}));
        CHECK(valid_menu_command({1,1,SwapGear,11,0,0,25}));
        CHECK(!valid_menu_command({1,1,SwapGear,12,0,0,25}));
        CHECK(!valid_menu_command({1,1,SwapGear,1,3,0}));
        CHECK(!valid_menu_command({1,1,SwapGear,1,0,3}));
        CHECK(!valid_menu_command({1,1,OpenMenu,0,0,0}));
        CHECK(!valid_menu_command({0,0,OpenMenu,0,0,0}));
        // Step 7a: Actor-delta protocol (MissionActorRemovals + upserted MissionActors).
        {
            Receiver dr{};
            Frame kf{1,1,0,0,4,1,1,0,24,32,AllRows,0};
            // New room / keyframe must reject actor_delta == 1 and non-zero removed/upserted counts.
            {Frame bad=kf;bad.actor_delta=1;Receiver t;CHECK(!t.begin(bad,1));}
            {Frame bad=kf;bad.removed_count=1;Receiver t;CHECK(!t.begin(bad,1));}
            {Frame bad=kf;bad.upserted_count=1;Receiver t;CHECK(!t.begin(bad,1));}
            CHECK(dr.begin(kf,1));
            TileRow r0{};r0.number=1;
            for(int y=0;y<Rows;y++){r0.row=uint8_t(y);CHECK(dr.tile(r0,33));}
            Actors ka{};ka.number=1;ka.count=4;
            ka.values[0]={1,1,10,20,0,1,1,0,0,0,0,0,0}; // host seat 0
            ka.values[1]={2,1,30,40,0,1,1,1,0,0,0,0,0}; // guest seat 1
            ka.values[2]={10,1,50,60,0,1,2,0,0,1,0,0,0}; // zombie 10
            ka.values[3]={20,1,70,80,0,1,3,0,0,5,0,0,0}; // prop 20
            CHECK(dr.actors(ka,33)&&!dr.pending&&dr.shown.header.count==4);

            // 1) Zero-change delta frame commits immediately in begin() with zero follow-up packets.
            Frame dz=kf;dz.number=2;dz.changed_rows=0;dz.actor_delta=1;dz.removed_count=0;dz.upserted_count=0;
            CHECK(dr.begin(dz,1)&&!dr.pending&&dr.shown.header.number==2&&dr.shown.header.count==4);
            CHECK(dr.shown.actors[2].id==10&&dr.shown.actors[3].id==20);

            // 2) Delta with 1 removal (id=10), 1 modify (id=2 x=35), 1 insert (id=15) -> count still 4!
            Frame d3=dz;d3.number=3;d3.count=4;d3.removed_count=1;d3.upserted_count=2;
            CHECK(dr.begin(d3,1)&&dr.pending);
            ActorRemovals rm{};rm.number=3;rm.count=1;rm.ids[0]=10;
            // Cannot send upserts before removals complete!
            Actors ua{};ua.number=3;ua.count=2;
            ua.values[0]=ka.values[1];ua.values[0].x=35;
            ua.values[1]={15,2,90,95,0,1,2,0,0,2,0,0,0};
            {Receiver tmp=dr;CHECK(!tmp.actors(ua,33));}
            CHECK(dr.removals(rm)&&dr.pending);
            CHECK(dr.actors(ua,33)&&!dr.pending&&dr.shown.header.number==3&&dr.shown.header.count==4);
            CHECK(dr.shown.actors[0].id==1&&dr.shown.actors[1].id==2&&dr.shown.actors[1].x==35);
            CHECK(dr.shown.actors[2].id==15&&dr.shown.actors[3].id==20);

            // 3) Removal-only delta commits right inside removals() with zero MissionActors packets.
            Frame d4=d3;d4.number=4;d4.count=3;d4.removed_count=1;d4.upserted_count=0;
            CHECK(dr.begin(d4,1)&&dr.pending);
            ActorRemovals rm4{};rm4.number=4;rm4.count=1;rm4.ids[0]=20;
            CHECK(dr.removals(rm4)&&!dr.pending&&dr.shown.header.number==4&&dr.shown.header.count==3);
            CHECK(dr.shown.actors[0].id==1&&dr.shown.actors[1].id==2&&dr.shown.actors[2].id==15);

            // 4) Hostile/malformed delta checks:
            // Forged removal of non-existent id (99) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=2;bad.removed_count=1;bad.upserted_count=0;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=1;brm.ids[0]=99;
                CHECK(!tmp.removals(brm));
            }
            // Forged removal of non-existent id (5, strictly less than existing id 15) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=2;bad.removed_count=1;bad.upserted_count=0;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=1;brm.ids[0]=5;
                CHECK(!tmp.removals(brm));
            }
            // Removing AND upserting the same id (15) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=3;bad.removed_count=1;bad.upserted_count=1;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=1;brm.ids[0]=15;CHECK(tmp.removals(brm));
                Actors ba{};ba.number=5;ba.count=1;ba.values[0]={15,3,90,95,0,1,2,0,0,2,0,0,0};
                CHECK(!tmp.actors(ba,33));
            }
            // Unsorted removal ids must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=1;bad.removed_count=2;bad.upserted_count=0;
                CHECK(tmp.begin(bad,1));
                ActorRemovals brm{};brm.number=5;brm.count=2;brm.ids[0]=15;brm.ids[1]=2;
                CHECK(!tmp.removals(brm));
            }
            // Count mismatch (says count=5 when merge yields 3) must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=5;bad.removed_count=0;bad.upserted_count=0;
                CHECK(!tmp.begin(bad,1));
            }
            // Upsert introducing duplicate seat 1 on another id must be rejected!
            {
                Receiver tmp=dr;Frame bad=d4;bad.number=5;bad.count=4;bad.removed_count=0;bad.upserted_count=1;
                CHECK(tmp.begin(bad,1));
                Actors ba{};ba.number=5;ba.count=1;ba.values[0]={25,1,30,40,0,1,1,1,0,0,0,0,0};
                CHECK(!tmp.actors(ba,33));
            }
        }
        for(auto t:{Type::MissionTileCol,Type::MissionActorRemovals,Type::MissionFrame,Type::MissionTiles,Type::MissionActors,Type::MissionInput,Type::MissionEnd,
                    Type::Appearance,Type::Resident,Type::CrewEntry,Type::MenuCommand,Type::MenuState,Type::VoteOpen,Type::VoteText,Type::VotePick,Type::VoteMarks,Type::VoteRoll,Type::VoteClose,Type::LobbyRules,Type::StatGain,Type::LivingSeats}){
            uint8_t body[MaxPacketBytes]{};size_t n=encode(buf,t,1,seed,body,body_bytes(t));CHECK(n&&decode(buf,n,p));
            for(bool host:{false,true}){
                Session s;s.begin(host,fp,seed);s.phase=Phase::Ready;memcpy(s.nonce,seed,16);
                CHECK(s.accept(p)==(host==(t==Type::MissionInput||t==Type::VotePick||t==Type::MenuCommand)));
            }
        }
    }
    {
        using namespace drvote;
        Rules rules{First,60,63,30,6}; CHECK(rules.valid());
        int lo[]={4,0},hi[]={8,1};
        rules.count=2;rules.values[0]=8;rules.values[1]=1;CHECK(rules.matches(2,lo,hi));
        rules.values[0]=3;CHECK(!rules.matches(2,lo,hi));rules.values[0]=4;
        rules.values[2]=1;CHECK(!rules.matches(2,lo,hi));rules.values[2]=0;
        CHECK(!rules.matches(1,lo,hi));rules.count=17;CHECK(!rules.valid());
        for(int i=0;i<256;i++){
            rules={uint8_t(i),10,0,1,0}; CHECK(rules.valid()==(i<=First));
            rules={Timed,uint8_t(i),0,1,0}; CHECK(rules.valid()==(i>=5&&i<=60));
            rules={Timed,10,uint8_t(i),1,0}; CHECK(rules.valid()==(i<64));
            rules={Timed,10,0,uint8_t(i),0}; CHECK(rules.valid()==(i>=1&&i<=30));
            rules={Timed,10,0,1,uint8_t(i)}; CHECK(rules.valid()==(i<=6));
        }
        Open o{5,3,Timed,15,1,7,"Vote"};Marks marks{5,{1,2,-1,-1}};
        Roll r{5,{0,15,17},2,0};CHECK(valid_roll(r,o,marks));
        r.id=4;CHECK(!valid_roll(r,o,marks));r.id=5;
        r.rolls[1]=21;CHECK(!valid_roll(r,o,marks));r.rolls[1]=15;
        r.elapsed_ms=RollDuration;CHECK(valid_roll(r,o,marks));
        r.elapsed_ms++;CHECK(!valid_roll(r,o,marks));r.elapsed_ms=0;
        r.winner=0;CHECK(!valid_roll(r,o,marks));r.winner=1;CHECK(!valid_roll(r,o,marks));r.winner=2;
        marks.picks[2]=1;CHECK(!valid_roll(r,o,marks));marks.picks[2]=-1;
        o.mode=Host;CHECK(!valid_roll(r,o,marks));o.mode=First;CHECK(!valid_roll(r,o,marks));
        uint8_t rolls[8];int samples[]={7,15,15,3,9},k=0;
        CHECK(roll_off(11,rolls,[&]{return samples[k++];})==3&&k==5&&rolls[2]==0);
        Ballot empty;empty.count=3;empty.members=3;CHECK(empty.result(100)==0);
        Ballot b;b.members=7;b.count=3;b.deadline=10000;
        CHECK(!b.pick(3,0));CHECK(!b.pick(0,3));CHECK(b.result(9999)==-1);
        CHECK(b.pick(0,2)&&b.pick(1,1));CHECK(b.result(10000)==Ballot::Tie&&b.tie_mask()==6);CHECK(b.pick(2,1));CHECK(b.result(100)==-1);CHECK(b.result(10000)==1);
        CHECK(b.pick(1,2)&&b.pick(2,2)&&b.result(100)==2);
        b.mode=Host;CHECK(!b.pick(1,2));CHECK(b.result(0)==2);
        b.mode=First;CHECK(b.result(0)==2);
        Ballot four;four.members=15;four.count=2;four.deadline=10000;
        for(int seat:{0,1,3})CHECK(four.pick(seat,1));
        CHECK(four.picks[2]==-1&&four.result(100)==-1);
        CHECK(four.pick(2,1)&&four.result(100)==1);
        char badText[]={'a',0,'b',0};CHECK(!plain(badText));CHECK(plain("Food\nfound"));CHECK(!plain("bad\ttext"));
    }
    printf("PASS: %d protocol/access/content/mission/vote checks; 100000 malformed packets; 10000 structured hostile payloads\n",checks);return 0;
}
