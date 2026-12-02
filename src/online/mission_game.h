// Built for the verified 32-bit UVULA executable. Only the host runs the
// mission. The guest state has no save, AI, RNG, region scripts or map loader.
#include <cmath>
#include "walk_prediction.h"
#include "remote_interpolation.h"
namespace mission {
using namespace drmission;
static bool installed,active;
static bool switch_requested;
static Character appearance[4];
struct Resident {uint32_t epoch,generation;Character look;};
static Resident residents[Capacity+1];
static bool pet_valid(unsigned bank,unsigned body){
    return bank>=1&&bank<=2&&body<unsigned(FN(0x489bb0,int,int)(bank));
}
static uint32_t epoch,frame,life[Capacity+1];
static int character[4];
static bool roster_started;
static int remote_living=-1;
static uint8_t *survivor[4];
static int polling_seat;
namespace panel {
static bool opened;
static MenuState view{};
static void reset();
static bool freeze();
static void refresh();
static bool native_menu();
static void refresh_menu();
static bool background;
static int world_buttons(int mode){return background?0:FN(0x4794d0,int,int)(mode);}
static int world_start(int who){return background?0:FN(0x4751a0,int,int)(who);}
static int world_key(int key){return background?0:FN(0x477a90,int,int)(key);}
static void swap_buttons(void*,void*);
static void options_return(int original);
static void open_menu(int);
static bool in_mission(){return state()==0x4d1400||native_menu();}
static bool receive(Peer&,const drnet::Packet&);
static bool key(int);
static bool install();
static int focus();
static void popup(int);
}
static uint64_t sent_at,sent_at_us,input_at;
static Receiver replica;
static Scene outbound;
static PlayerMotion visible_motion;
static WalkPrediction walk_prediction;
static RemoteInterpolation remote_interpolation;
static RemotePlayerInterp remote_player_interp;
static bool prediction_enabled=true,remote_interp_enabled=true;
static int direction_of(int v){return (v>0)-(v<0);}
struct MotionAnchor { Actor players[4]; PlayerMotion previous; uint64_t last_sent_us=0; };
static MotionAnchor anchors[4];
static uint64_t last_motion_us;
static unsigned movement_hz=60,scene_hz=20;
static Input last_input;
static uint8_t latched_buttons,prev_raw_buttons;
static int pending_weapon_steps;
struct PredictedAttack {
    uint8_t next_seq=0,pending_wire_seq=0,active_seq=0,last_started_seq=0,last_acked_seq=0;
    bool ranged=false;
    uint32_t epoch=0;
    uint8_t room=255;
    uint64_t started_ms=0,cooldown_until_ms=0;
};
static PredictedAttack predicted_attack;
static unsigned predicted_swings_started,predicted_swings_confirmed,predicted_swings_cancelled;
static uint64_t edge_refill;
static unsigned edge_credit=5;
static uint64_t last_motion_rx_us,motion_bucket_sec[5];
static uint32_t motion_bucket_max_ms[5];
static uint64_t scene_rate_start_ms;
static unsigned scene_rate_accum,measured_scene_hz;

static uint64_t monotonic_us(){
    static LARGE_INTEGER freq{};
    if(!freq.QuadPart)QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now{};
    if(freq.QuadPart&&QueryPerformanceCounter(&now)){
        return uint64_t(now.QuadPart/freq.QuadPart)*1000000ull+
               uint64_t(now.QuadPart%freq.QuadPart)*1000000ull/uint64_t(freq.QuadPart);
    }
    return GetTickCount64()*1000ull;
}
static uint64_t monotonic_ms(){return monotonic_us()/1000ull;}
static void reset_net_telemetry(){
    last_motion_rx_us=0;memset(motion_bucket_sec,0,sizeof(motion_bucket_sec));
    memset(motion_bucket_max_ms,0,sizeof(motion_bucket_max_ms));
    scene_rate_start_ms=0;scene_rate_accum=0;measured_scene_hz=0;
}
static void record_motion_arrival(uint64_t now_us){
    if(last_motion_rx_us&&now_us>=last_motion_rx_us){
        const uint32_t gap_ms=uint32_t(std::min<uint64_t>((now_us-last_motion_rx_us)/1000ull,9999ull));
        const uint64_t sec=now_us/1000000ull;
        const size_t idx=size_t(sec%5ull);
        if(motion_bucket_sec[idx]!=sec){motion_bucket_sec[idx]=sec;motion_bucket_max_ms[idx]=gap_ms;}
        else if(gap_ms>motion_bucket_max_ms[idx])motion_bucket_max_ms[idx]=gap_ms;
    }
    last_motion_rx_us=now_us;
}
static uint32_t max_motion_gap_5s_ms(uint64_t now_us){
    const uint64_t sec=now_us/1000000ull;
    uint32_t best=0;
    for(int i=0;i<5;i++){
        if(motion_bucket_sec[i]&&sec>=motion_bucket_sec[i]&&sec-motion_bucket_sec[i]<5)
            best=std::max(best,motion_bucket_max_ms[i]);
    }
    if(last_motion_rx_us&&now_us>last_motion_rx_us){
        const uint64_t live_ms=(now_us-last_motion_rx_us)/1000ull;
        if(live_ms<5000ull)best=std::max(best,uint32_t(live_ms));
    }
    return best;
}
static void record_scene_rate(uint64_t now_ms){
    if(!scene_rate_start_ms){scene_rate_start_ms=now_ms;scene_rate_accum=1;return;}
    ++scene_rate_accum;
    const uint64_t el=now_ms-scene_rate_start_ms;
    if(el>=1000){
        measured_scene_hz=unsigned((scene_rate_accum*1000ull+el/2)/el);
        scene_rate_start_ms=now_ms;scene_rate_accum=0;
    }
}

static bool input_due(const Input &v,bool urgent,uint64_t now){
    if(now-edge_refill>=150){
        edge_credit=unsigned(std::min<uint64_t>(5,edge_credit+(now-edge_refill)/150));
        edge_refill=now-(now-edge_refill)%150;
    }
    if(v.epoch==last_input.epoch&&now-input_at<55){
        if(!urgent||!edge_credit)return false;
        --edge_credit;
    }
    last_input=v;input_at=now;return true;
}
struct PublishedTiles {uint8_t room;int16_t left,top;TileRow rows[Rows];};
static PublishedTiles published_tiles[4];
struct PublishedActors {uint32_t epoch;uint8_t room;uint16_t count;Actor values[Capacity];};
static PublishedActors published_actors[4];
static uint16_t delta_removed[Capacity];
static Actor delta_upserted[Capacity];
static TileRow current_tiles[Rows];
static int sprites(){return FN(0x406960,int,void)();}
static uint16_t actor_equipped_weapon(uint8_t *t){
    if(!t||field(t,0x200))return 0;
    int w=FN(0x45fe70,int,void*)(t);
    return (w>0&&w<weapon_limit&&w<=1025)?uint16_t(w):0;
}
static bool weapon_is_ranged_def(uint16_t wid){
    if(!wid||wid>=unsigned(weapon_limit))return false;
    auto *wdef=FN(0x4be5e0,const uint8_t*,int)(wid);
    return wdef&&*(const uintptr_t*)(wdef+0x1bc)==0x4bf6a0u;
}
static unsigned weapon_cooldown_ms(uint16_t wid){
    if(!wid||wid>=unsigned(weapon_limit))return 250u;
    auto *wdef=FN(0x4be5e0,const uint8_t*,int)(wid);
    if(!wdef)return 250u;
    float f=*(const float*)(wdef+0xd4);
    return std::isfinite(f)?unsigned(std::clamp<int>(int(f*16.67f+0.5f),180,900)):250u;
}
static uint16_t encode_actor_aim(uint8_t *t){
    float deg=*(float*)(t+0x158);
    if(!std::isfinite(deg))return 0;
    int tenths=int(std::lround(deg*10.f));
    return uint16_t(1+((tenths%3600)+3600)%3600);
}
static uint8_t host_survivor_attack_bits(uint8_t *t,int seat){
    if(!t)return 0;
    auto *c=FN(0x45c500,uint8_t*,void*)(t);
    bool alive=c&&*(int*)(c+320)>0&&!t[0x64];
    bool ranged=FN(0x460890,int,void*)(t)!=0;
    bool has_ammo=!ranged||field(t,0x200)||FN(0x45ffa0,int,void*)(t)>0;
    bool swinging=*(int*)(t+0x22c)>0;
    bool can_atk=alive&&!field(t,0x54)&&!field(t,0x25e)&&!swinging&&has_ammo;
    uint8_t bits=uint8_t((can_atk?1u:0u)|(swinging?2u:0u)|(ranged?8u:0u));
    if(seat>0&&seat<4&&peers[seat-1].last_attack_ack&&peers[seat-1].last_attack_accepted)bits|=4u;
    return bits;
}
static uint8_t *thing(int id){return (uint8_t*)0x9632e0+id*0x304;}
static int seat_of(uint8_t *t){
    for(int i=0;i<4;i++)if(survivor[i]==t)return i;
    return -1;
}
static int vote_buttons(int);
static bool alive_on_team(int id);
// Store the chosen player identity against the campaign character, so changing
// seats or switching controlled bodies cannot transfer another NPC's orders.
static uint64_t follow_player[256];
static void clear_followers(){memset(follow_player,0,sizeof(follow_player));}
static bool field_npc(int id){
    return alive_on_team(id)&&std::find(character,character+4,id)==character+4;
}
static int follow_seat(int id){
    int first=-1;
    for(int i=0;i<4;i++){
        if(!seats[i].id||!survivor[i]||(i&&peers[i-1].session.phase!=drnet::Phase::Ready))continue;
        if(first<0)first=i;
        if(seats[i].id==follow_player[id])return i;
    }
    return first;
}
static uint8_t *new_actor(int kind){
    auto t=FN(0x452710,uint8_t*,int)(kind);
    if(t){unsigned id=field(t,0);if(id&&id<=Capacity&&!++life[id])++life[id];}
    return t;
}
static int input_poll(int pad,int mode,float *axes){
    if(!polling_seat){
        if(active&&hosting&&(panel::opened||!survivor[0])){axes[0]=axes[1]=0;return 0;}
        return FN(0x44c9e0,int,int,int,float*)(pad,mode,axes);
    }
    auto &p=peers[polling_seat-1];
    Input v{};
    if(p.connection&&p.input.epoch==epoch&&GetTickCount64()-p.input_at<350){
        v=p.input;v.buttons=uint8_t((v.buttons|p.latch.active_buttons)&7);
        p.applied_direction=p.direction_sequence;
    }
    axes[0]=v.x/127.f;axes[1]=v.y/127.f;
    return v.buttons;
}
template<class Action> static int with_owner(uint8_t *t,Action action){
    if(!active||!hosting||!t)return action();
    int seat=seat_of(t);
    if(seat<0&&t[2]==1){
        int id=*(int*)(t+0x148);
        if(field_npc(id)){
            seat=follow_seat(id);
            if(seat>=0)field(t,0x2d4)=field(survivor[seat],0); // native .ai.followid
        }
    }
    // Off-camera zombies must see the survivor occupying their own room.
    if(t[2]==2&&survivor[0]&&survivor[0][4]!=t[4]){
        for(int i=1;i<4;i++)if(survivor[i]&&survivor[i][4]==t[4]){seat=i;break;}
    }
    if(seat<1||!seats[seat].id||!survivor[seat])return action();
    auto &leader=*(uint8_t**)0x9e20e8;
    auto &view=*(int*)0x9d6294, &pad=*(int*)0x9e223c;
    auto oldLeader=leader;int oldView=view,oldPad=pad;
    float camera[9];memcpy(camera,(void*)0xa10340,sizeof(camera));
    auto owner=survivor[seat];leader=owner;pad=0;view=owner[4];
    memcpy((void*)0xa10340,owner+0x2c,2*sizeof(float));
    int previousSeat=polling_seat;polling_seat=seat;
    int result=action();
    polling_seat=previousSeat;leader=oldLeader;view=oldView;pad=oldPad;
    memcpy((void*)0xa10340,camera,sizeof(camera));
    return result;
}
// A native CYOA choice executes after the interaction returns. Keep its
// initiating survivor for the lifetime of this dialogue, including result pages.
static int dialogue_seat=-1,dialogue_character;
static uint32_t dialogue_epoch;
static void open_dialogue(uint8_t *target,uint8_t *hero){
    with_owner(hero,[&]{FN(0x4555a0,void,uint8_t*,uint8_t*)(target,hero);return 0;});
    dialogue_seat=seat_of(hero);dialogue_epoch=epoch;
    dialogue_character=*(int*)(hero+0x148);
}
static void dialogue_choice(void *handler){
    auto execute=[&]{FN(0x48fa50,void,void*)(handler);return 0;};
    if(!hosting||!active||dialogue_epoch!=epoch||dialogue_seat<1||dialogue_seat>=4){execute();return;}
    auto hero=survivor[dialogue_seat];
    if(!hero||!seats[dialogue_seat].id||*(int*)(hero+0x148)!=dialogue_character)return;
    int previous=FN(0x47d2e0,int,int)(hero[4]);
    with_owner(hero,execute);
    FN(0x47d2e0,int,int)(previous);
}
// The engine dispatches expired thing timers separately from actor updates.
static int thing_timer(uint8_t *t,uint8_t *other,int event,void *handler,int flags){
    auto execute=[&]{return FN(0x4525f0,int,uint8_t*,uint8_t*,int,void*,int)(t,other,event,handler,flags);};
    if(!t||t[2]!=2)return execute();
    return with_owner(t,[&]{
        int result=execute();
        return result;
    });
}
static int actor_event(uint8_t *t,int event,void *other){
    return with_owner(t,[&]{return FN(0x4468a0,int,uint8_t*,int,void*)(t,event,other);});
}
static uint8_t *dialogue_target(uint8_t *hero){
    auto target=FN(0x45b9b0,uint8_t*,uint8_t*,int)(hero,8);
    if(target&&target[4]==hero[4])return target;
    // The local player has a native interaction cursor. Find a guest's
    // nearby resident using the same game-owned distance and activity checks.
    float nearest=16.f*16.f;
    target=nullptr;
    for(int id=1;id<=Capacity;id++){
        auto npc=thing(id);
        if(field(npc,0)!=id||npc[2]!=1||npc[4]!=hero[4]||seat_of(npc)>=0||!*(void**)(npc+0x94))continue;
        float dx=*(float*)(npc+0x2c)-*(float*)(hero+0x2c),dy=*(float*)(npc+0x30)-*(float*)(hero+0x30);
        float distance=dx*dx+dy*dy;
        bool touching=distance<=100.f&&
            int(*(float*)(npc+0x2c)/16)==int(*(float*)(hero+0x2c)/16)&&
            int(*(float*)(npc+0x30)/16)==int(*(float*)(hero+0x30)/16);
        if(distance<=nearest&&(touching||FN(0x45b800,int,void*,void*,int,int)(hero,npc,8,0))){
            target=npc;nearest=distance;
        }
    }
    return target;
}
static void read_human_input(uint8_t *t){
    int seat=active&&hosting?seat_of(t):-1;
    if(seat<1||!seats[seat].id){FN(0x45ea80,void,uint8_t*)(t);return;}
    // Human input can take the follower-AI branch even inside a player
    // update. Supply the same bounded intent fields consumed by human_update.
    auto &p=peers[seat-1];Input v{};
    if(!(panel::view.opened&(1u<<seat))&&p.input.epoch==epoch&&GetTickCount64()-p.input_at<350){
        v=p.input;
        v.buttons=p.latch.poll_tick_buttons();
        if(uint8_t aseq=p.latch.consume_attack_seq()){
            if(v.buttons&1){
                p.eval_attack_seq=aseq;p.eval_prev_258=field(t,0x258);p.eval_prev_22c=*(int*)(t+0x22c);
            }else{
                p.last_attack_ack=aseq;p.last_attack_accepted=false;
            }
        }
        p.applied_direction=p.direction_sequence;
    }else{
        p.latch.active_buttons=0;p.latch.latched_presses=0;
        if(uint8_t aseq=p.latch.consume_attack_seq()){
            p.last_attack_ack=aseq;p.last_attack_accepted=false;
        }
    }
    memcpy(t+0x174,t+0x16c,8);memcpy(t+0x264,t+0x260,4);
    *(uint32_t*)(t+0x260)=v.buttons;
    float x=v.x/127.f,y=v.y/127.f,mag=std::sqrt(x*x+y*y);
    if(mag>1){x/=mag;y/=mag;}
    *(float*)(t+0x16c)=x;*(float*)(t+0x170)=y;t[0x90]=0;
    if(x||y)*(float*)(t+0x158)=FN(0x41d4e0,float,float,float)(x,y);
    // Native Use is bit 4. The current target contributes its eligible flags
    // during human_update, and the native handler consumes exactly one item.
    const auto pressed=v.buttons&~*(uint32_t*)(t+0x264);
    const bool interact=(pressed&4)!=0;
    if(interact){
        *(uint32_t*)(t+0x270)=0x8000a1feu;
        *(uint32_t*)(t+0x274)=*(uint32_t*)0x530320;
        if(auto target=dialogue_target(t)){
            *(uint32_t*)(t+0x270)=0;
            open_dialogue(target,t);
            return;
        }
    }
    if(pressed&2){int flag=field(t,0x200)?0x4000:1;
        FN(0x45e770,int,uint8_t*,int,int)(t,flag,0);*(int*)(t+0x270)=flag;}
    if((x||y)&&!t[0x64]){
        // Only consider the tile in touching distance in the direction of
        // travel. The host resolves its link, door state and destination.
        const int tx=int(std::floor((*(float*)(t+0x2c)+x*10)/16)),
                  ty=int(std::floor((*(float*)(t+0x30)+y*10)/16));
        int old=FN(0x47d2e0,int,int)(t[4]);
        if(tx>=0&&ty>=0&&tx<FN(0x47d580,int,void)()&&ty<FN(0x47d590,int,void)()){
            auto tile=FN(0x47d730,uint8_t*,int,int)(tx,ty);
            if(tile[0]==15||tile[0]==16){
                auto dir=(float*)0x4d6e60+2*(tile[0xfb]&3);
                if(dir[0]*x+dir[1]*y>.5f){
                    if(tile[0]==16&&tile[0xe8]==1){
                        if(interact){*(uint32_t*)(t+0x270)=0;
                            FN(0x4683e0,int,uint8_t*,void*,int,int)(t,tile,tx,ty);}
                    }else if(tile[0]==15||int8_t(tile[0xe8])<=0){
                        with_owner(t,[&]{return FN(0x454b20,int,uint8_t*,void*,int,int)(t,tile,tx,ty);});
                    }
                }
            }
        }
        FN(0x47d2e0,int,int)(old);
    }
}
static int follow_link(uint8_t *t,void *tile,int x,int y){
    return with_owner(t,[&]{return FN(0x454b20,int,uint8_t*,void*,int,int)(t,tile,x,y);});
}
static void (*native_mission_render)();
static void draw_net_debug_overlay();
static void host_mission_render(){
    if(native_mission_render)native_mission_render();
    if(net_debug_overlay&&lobby_id){
        uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,96);
        draw_net_debug_overlay();
        memcpy((void*)0x4d10c0,turtle,96);
        FN(0x47c7d0,void,void)();
    }
}
static bool hook_sites(){
    struct Call {uintptr_t address,original,replacement;uint8_t opcode=0xe8;};
    Call calls[]={
        {0x433068,0x47ad50,(uintptr_t)text_size::wrap},{0x433089,0x47ad50,(uintptr_t)text_size::wrap},
        {0x432b00,0x47ad50,(uintptr_t)text_size::wrap},{0x432d29,0x47ad50,(uintptr_t)text_size::wrap},
        {0x474b31,0x4038b0,(uintptr_t)text_size::label},{0x474b76,0x4038b0,(uintptr_t)text_size::label,0xe9},
        {0x41bf58,0x403630,(uintptr_t)text_size::span},{0x41c0b7,0x4038b0,(uintptr_t)text_size::label},
        {0x4571eb,0x4525f0,(uintptr_t)thing_timer},
        {0x456bda,0x4468a0,(uintptr_t)actor_event},{0x456da6,0x4468a0,(uintptr_t)actor_event},
        {0x45ed74,0x44c9e0,(uintptr_t)input_poll},
        {0x46716a,0x45ea80,(uintptr_t)read_human_input},
        {0x457518,0x4794d0,(uintptr_t)panel::world_buttons},{0x457543,0x4751a0,(uintptr_t)panel::world_start},
        {0x4b032f,0x478490,(uintptr_t)panel::options_return},
        {0x457553,0x477a90,(uintptr_t)panel::world_key},{0x4b0b57,0x4b0350,(uintptr_t)panel::swap_buttons},
        {0x4575b0,0x4051b0,(uintptr_t)panel::focus},{0x457563,0x48ae20,(uintptr_t)panel::popup},
        {0x4b8457,0x454b20,(uintptr_t)follow_link,0xe9},{0x45519d,0x454b20,(uintptr_t)follow_link},
        {0x4339a2,0x48fa50,(uintptr_t)dialogue_choice},
        {0x4338b9,0x4794d0,(uintptr_t)vote_buttons},{0x433903,0x4794d0,(uintptr_t)vote_buttons},
        {0x45c48b,0x452710,(uintptr_t)new_actor},{0x4c35f8,0x452710,(uintptr_t)new_actor}
    };
    DWORD protections[sizeof(calls)/sizeof(*calls)]{};
    for(auto c:calls){
        int32_t displacement;memcpy(&displacement,(void*)(c.address+1),4);
        if(*(uint8_t*)c.address!=c.opcode||c.address+5+displacement!=c.original)return false;
    }
    unsigned locked=0;
    for(auto c:calls){
        if(!VirtualProtect((void*)c.address,5,PAGE_EXECUTE_READWRITE,&protections[locked]))break;
        ++locked;
    }
    bool ok=locked==sizeof(calls)/sizeof(*calls)&&panel::install();
    if(ok)for(auto c:calls){
        uint32_t displacement=c.replacement-c.address-5;
        memcpy((void*)(c.address+1),&displacement,4);
        FlushInstructionCache(GetCurrentProcess(),(void*)c.address,5);
    }
    while(locked){--locked;DWORD old;VirtualProtect((void*)calls[locked].address,5,protections[locked],&old);}
    if(ok&&!native_mission_render){
        auto entry=(void(**)())(0x4d1400+8);
        DWORD old;
        if(VirtualProtect(entry,4,PAGE_READWRITE,&old)){
            native_mission_render=*entry;*entry=host_mission_render;
            DWORD tmp;VirtualProtect(entry,4,old,&tmp);
        }
    }
    return ok;
}
static int16_t coordinate(uint8_t *t,int offset){
    float v;memcpy(&v,t+offset,4);
    return std::isfinite(v)?int16_t(std::clamp(v*4.f,-32768.f,32767.f)):0;
}
static int road_team[8];
static CrewEntry crew[8];
static uint64_t next_crew;
static bool crew_dirty,road_names_dirty;
static uint8_t *crew_body(int id);
static void read_team(){
    memcpy(road_team,(void*)0x9e2250,4*sizeof(int));
    eval_local("dr-online-riders");
    for(int i=7;i>=4;i--)road_team[i]=FN(0x425560,int,void*)((void*)0xa3fb20);
}
static bool alive_on_team(int id){
    auto team=road_team;
    return id>0&&id<=255&&std::find(team,team+8,id)!=team+8&&
        (!active||std::find(team,team+4,id)!=team+4||(FN(0x428ae0,uint8_t*,int)(id)[16]==1&&crew_body(id)))&&
        *(int*)(FN(0x428ae0,uint8_t*,int)(id)+320)>0;
}
#include "crew_game.h"
static void find_survivors(){
    memset(survivor,0,sizeof(survivor));
    for(int id=1;id<=Capacity;id++){
        auto t=thing(id);
        if(field(t,0)!=id||t[2]!=1)continue;
        int ch=*(int*)(t+0x148);
        for(int i=0;i<4;i++)if(ch&&ch==character[i]&&seats[i].id&&alive_on_team(ch))survivor[i]=t;
    }
}
static void assign_living(){
    auto team=road_team;
    for(int i=0;i<4;i++)if(!seats[i].id||!alive_on_team(character[i])){
        if(i&&character[i]){
            auto &p=peers[i-1];p.latch.reset();p.input={};p.input_at=0;
        }
        character[i]=0;
    }
    // Reserve all surviving owners before assigning any vacant seat.
    for(int i=0;i<4;i++)if(!character[i]&&seats[i].id){
        for(int k=0;k<8;k++){
            int id=team[(i+k)%8];
            if(alive_on_team(id)&&std::find(character,character+4,id)==character+4){
                character[i]=id;roster_started=true;break;
            }
        }
    }
}
static void reconcile_team(bool entering){
    assign_living();find_survivors();
    for(int id=1;id<256;id++)if(follow_player[id]&&!field_npc(id))follow_player[id]=0;
    if(entering)roster_started=true;
    auto &local=*(uint8_t**)0x9e20e8;
    if(!survivor[0]){
        for(int i=1;i<4;i++)if(survivor[i]){
            auto watch=survivor[i];local=watch;*(int*)0x9e2238=character[i];
            if(*(int*)0x9d6294!=watch[4])FN(0x4548f0,void,int)(watch[4]);
            memcpy((void*)0xa10340,watch+0x2c,8);break;
        }
        return;
    }
    if(local==survivor[0])return;
    if(!local||local[2]!=1||seat_of(local)>0||!alive_on_team(*(int*)(local+0x148))){
        // A native pause-menu selection cannot take another connected seat.
        local=survivor[0];*(int*)0x9e2238=character[0];
        FN(0x4548f0,void,int)(local[4]);memcpy((void*)0xa10340,local+0x2c,8);
    }else if(seat_of(local)<0){
        int id=*(int*)(local+0x148);
        character[0]=id;survivor[0]=local;
    }
}
static int collect(){
    int n=0,limit=sprites();
    for(int id=1;id<=Capacity;id++){
        auto t=thing(id);
        if(field(t,0)!=id||t[4]>=200)continue;
        Actor a{};a.id=id;a.generation=life[id]?life[id]:1;a.room=t[4];
        a.x=coordinate(t,0x2c);a.y=coordinate(t,0x30);a.z=coordinate(t,0x34);
        a.facing=t[8]!=0;
        if(t[2]==1){
            int seat=seat_of(t);int ch=*(int*)(t+0x148);if(ch<1||ch>255)continue;
            auto c=FN(0x428ae0,uint8_t*,int)(ch);
            a.kind=seat>=0?1:4;a.seat=seat>=0?seat:0;a.step=std::min<unsigned>(2,t[0x152]);
            a.weapon=actor_equipped_weapon(t);
            a.aim_angle=encode_actor_aim(t);
            a.swing_ticks=*(int*)(t+0x22c)>0?uint8_t(std::clamp(*(int*)(t+0x22c),0,15)):0;
            if(field(c,0x96)){
                unsigned bank=field(c,0x96),body=field(c,0xbc);
                if(!pet_valid(bank,body))continue;
                a.upper=bank;a.visual=body;
            }else if(seat<0){
                auto look=describe(c);if(!look.name[0]||!engine_valid(look))continue;
                auto &r=residents[id];
                if(r.epoch!=epoch||r.generation!=a.generation||memcmp(&look,&r.look,sizeof(look))){
                    r={epoch,a.generation,look};
                    uint8_t wire[10+sizeof(Character)];drnet::wr32(wire,epoch);drnet::wr32(wire+4,a.generation);
                    memcpy(wire+8,&a.id,2);memcpy(wire+10,&look,sizeof(look));
                    broadcast(Type::Resident,wire,sizeof(wire));
                }
            }
        }else if(t[2]==2){
            a.kind=2;a.visual=field(t,0x14c);a.upper=t[0x14e];a.step=t[0x153]&1;a.pose=t[0x23a]&3;
        }else{
            a.kind=3;a.visual=field(t,0xd8)&0x3fff;
            if(!a.visual||a.visual>=limit)continue;
        }
        outbound.actors[n++]=a;
    }
    return n;
}
static void anchor_players(int seat,const Frame &h,int count){
    auto &a=anchors[seat];
    const uint64_t prev_sent_us=a.last_sent_us;
    uint8_t prev_ack[4]{},prev_state[4]{};
    const bool same_scene=(a.previous.epoch==h.epoch&&a.previous.room==h.room);
    if(same_scene){
        memcpy(prev_ack,a.previous.attack_ack,sizeof(prev_ack));
        memcpy(prev_state,a.previous.attack_state,sizeof(prev_state));
    }
    a={};a.last_sent_us=same_scene?prev_sent_us:0;
    a.previous.epoch=h.epoch;a.previous.frame=h.number;a.previous.room=h.room;a.previous.input_ack=h.input_ack;
    for(int i=0;i<count;i++){
        const Actor &v=outbound.actors[i];
        if(v.kind!=1||v.room!=h.room)continue;
        a.players[v.seat]=v;a.previous.mask|=uint8_t(1u<<v.seat);
        a.previous.positions[v.seat]={v.x,v.y,v.z};
        a.previous.anim[v.seat]=uint8_t((v.facing&1u)|(std::min<unsigned>(2,v.step)<<1));
        a.previous.weapon[v.seat]=v.weapon;
        // Preserve last sent attack_ack/attack_state (not carried in Frame/Actors) so send_positions()
        // always detects changes that happen on a publish() tick and delivers them immediately!
        a.previous.attack_ack[v.seat]=prev_ack[v.seat];
        a.previous.attack_state[v.seat]=prev_state[v.seat];
    }
}
static void send_positions(){
    const uint64_t now_us=monotonic_us();
    for(int seat=1;seat<4;seat++){
        auto &p=peers[seat-1];auto &a=anchors[seat];
        if(p.session.phase!=drnet::Phase::Ready||!p.has_view||a.previous.frame!=frame||p.mission_epoch!=epoch)continue;
        PlayerMotion m=a.previous;m.mask=0;memset(m.anim,0,sizeof(m.anim));
        memset(m.weapon,0,sizeof(m.weapon));memset(m.attack_ack,0,sizeof(m.attack_ack));memset(m.attack_state,0,sizeof(m.attack_state));
        m.input_ack=p.applied_direction;
        for(int i=0;i<4;i++){
            auto t=survivor[i];const auto &v=a.players[i];
            if(!v.id||!t||t!=thing(v.id)||field(t,0)!=v.id||t[4]!=m.room||
               (life[v.id]?life[v.id]:1)!=v.generation)continue;
            m.mask|=uint8_t(1u<<i);
            m.positions[i]={coordinate(t,0x2c),coordinate(t,0x30),coordinate(t,0x34)};
            m.anim[i]=uint8_t((t[8]!=0?1u:0u)|(std::min<unsigned>(2,t[0x152])<<1));
            m.weapon[i]=actor_equipped_weapon(t);
            if(i>0)m.attack_ack[i]=peers[i-1].last_attack_ack;
            m.attack_state[i]=host_survivor_attack_bits(t,i);
        }
        const bool changed=memcmp(&m,&a.previous,sizeof(m))!=0;
        const bool heartbeat=now_us>=a.last_sent_us+250000ull; // ~4 Hz idle heartbeat so a lost final stop never drifts
        if(!m.mask||(!changed&&!heartbeat))continue;
        SteamNetConnectionRealTimeStatus_t status{};
        SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
        if(sockets&&(sockets->GetConnectionRealTimeStatus(p.connection,&status,2,lanes)!=k_EResultOK||
                     lanes[0].m_usecQueueTime>=100000))continue;
        if(send_unreliable_motion(p,m)){a.previous=m;a.last_sent_us=now_us;}
        else close_connection(p,"Player position send failed");
    }
}
static Actor display_actor(const Actor &a){
    Actor v=a;
    if(a.kind==1&&visible_motion.frame>=replica.shown.header.number&&visible_motion.epoch==replica.shown.header.epoch&&
       visible_motion.room==a.room&&(visible_motion.mask&(1u<<a.seat))){
        const auto &p=visible_motion.positions[a.seat];v.x=p.x;v.y=p.y;v.z=p.z;
        v.facing=visible_motion.anim[a.seat]&1u;v.step=visible_motion.anim[a.seat]>>1;
        v.weapon=visible_motion.weapon[a.seat];
        if(visible_motion.attack_state[a.seat]&2u)v.swing_ticks=std::max<uint8_t>(v.swing_ticks,8);
        else v.swing_ticks=0;
    }
    return v;
}
static bool end_view(Peer &p){
    if(!p.has_view)return true;
    int seat=int(&p-peers)+1;
    if(seat>=1&&seat<4)published_actors[seat]={};
    p.has_view=false;p.latch.reset();p.input={};p.input_at=0;
    p.eval_attack_seq=0;p.last_attack_ack=0;p.pending_attack_ticks=0;p.last_attack_accepted=false;
    return send_packet(p,Type::MissionEnd,&p.mission_epoch,sizeof(p.mission_epoch));
}
static bool publish(Peer &p,int seat,int n){
    int watch=seat;
    if(!survivor[seat]){for(watch=0;watch<4&&!survivor[watch];++watch){}}
    if(watch==4||!n)return end_view(p);
    auto hero=survivor[watch];
    const int old=FN(0x47d2e0,int,int)(hero[4]);
    const int width=FN(0x47d580,int,void)(),height=FN(0x47d590,int,void)();
    // Keep the window inside the map wherever possible. A room smaller than
    // the window is sent once, even as its occupants move or enter by car.
    const int left=std::clamp(int(std::floor(*(float*)(hero+0x2c)/16))-Columns/2,0,std::max(0,std::min(512,width)-Columns));
    const int top=std::clamp(int(std::floor(*(float*)(hero+0x30)/16))-Rows/2,0,std::max(0,std::min(512,height)-Rows));
    Frame h{epoch,frame,int16_t(left),int16_t(top),uint16_t(n),hero[4],uint8_t(watch),uint8_t(watch!=seat),
            uint16_t(std::clamp(width,1,512)),uint16_t(std::clamp(height,1,512))};
    h.input_ack=p.applied_direction;
    set_clock(h,*(int*)0x9e20fc,*(int*)0x9d62b8,*(int*)0xa1164c||*(int*)0x9d6394);
    auto &last=published_tiles[seat];
    const bool keyframe=!p.has_view||p.mission_epoch!=epoch||last.room!=h.room;
    if(!keyframe&&(h.left!=last.left||h.top!=last.top))
        shift_tiles(last.rows,h.left-last.left,h.top-last.top,UnknownTileSprite);
    h.changed_rows=0;h.changed_cols=0;
    auto base=*(uint8_t**)0x86ca3c;
    auto tileAtlas=**(uint8_t***)0x4d14b0;
    int tileBase=int(((uintptr_t)tileAtlas-(uintptr_t)base)/32),limit=sprites();
    uint64_t diff[Rows]{};
    uint64_t row_mask=0,col_mask=0;
    for(int y=0;y<Rows;y++){
        TileRow &r=current_tiles[y];r={};r.number=frame;r.row=uint8_t(y);
        for(int x=0;x<Columns;x++)if(left+x>=0&&left+x<width&&top+y>=0&&top+y<height){
            auto tile=FN(0x47d730,uint8_t*,int,int)(left+x,top+y);
            if(FN(0x4b9360,int,const uint8_t*,int)(tile,6))r.solid|=uint64_t(1)<<x;
            for(int layer=0;layer<5;layer++){
                auto data=tile+10*layer;int index=int16_t(field(data,2));
                int sprite=tileBase+index+data[4];
                if(index>0&&sprite>0&&sprite<limit)r.sprite[x][layer]=sprite;
            }
        }
        if(!keyframe){
            uint64_t row_diff=r.solid^last.rows[y].solid;
            for(int x=0;x<Columns;x++){
                if(memcmp(last.rows[y].sprite[x],r.sprite[x],sizeof(r.sprite[x])))
                    row_diff|=uint64_t(1)<<x;
            }
            diff[y]=row_diff;
            if(row_diff){row_mask|=uint64_t(1)<<y;col_mask|=row_diff;}
        }
    }
    FN(0x47d2e0,int,int)(old);
    if(keyframe){
        h.changed_rows=AllRows;h.changed_cols=0;
    }else if(row_mask){
        uint64_t hybrid_rows=0,hybrid_cols=0;
        for(int y=0;y<Rows;y++){
            if(__builtin_popcountll(diff[y])>4)hybrid_rows|=uint64_t(1)<<y;
            else hybrid_cols|=diff[y];
        }
        const int n_rows=__builtin_popcountll(row_mask);
        const int n_cols=__builtin_popcountll(col_mask);
        const int n_hybrid=__builtin_popcountll(hybrid_rows)+__builtin_popcountll(hybrid_cols);
        if(n_rows<=n_cols&&n_rows<=n_hybrid){h.changed_rows=row_mask;h.changed_cols=0;}
        else if(n_cols<=n_hybrid){h.changed_rows=0;h.changed_cols=col_mask;}
        else{h.changed_rows=hybrid_rows;h.changed_cols=hybrid_cols;}
    }
    // Mirror the exact row-then-column application order performed by Receiver.
    for(int y=0;y<Rows;y++)if(h.changed_rows&(uint64_t(1)<<y))last.rows[y]=current_tiles[y];
    for(int x=0;x<Columns;x++)if(h.changed_cols&(uint64_t(1)<<x)){
        const uint64_t bit=uint64_t(1)<<x;
        for(int y=0;y<Rows;y++){
            memcpy(last.rows[y].sprite[x],current_tiles[y].sprite[x],sizeof(current_tiles[y].sprite[x]));
            if(current_tiles[y].solid&bit)last.rows[y].solid|=bit;
            else last.rows[y].solid&=~bit;
        }
    }
    auto &pa=published_actors[seat];
    const bool actor_keyframe=keyframe||p.repairing_scene||pa.epoch!=epoch||pa.room!=h.room||!pa.count;
    unsigned rem_n=0,ups_n=0;
    if(actor_keyframe){
        h.actor_delta=0;h.removed_count=0;h.upserted_count=0;
    }else{
        unsigned pi=0,ci=0;
        while(pi<pa.count||ci<unsigned(n)){
            if(pi<pa.count&&(ci>=unsigned(n)||pa.values[pi].id<outbound.actors[ci].id)){
                delta_removed[rem_n++]=pa.values[pi++].id;
            }else if(ci<unsigned(n)&&(pi>=pa.count||outbound.actors[ci].id<pa.values[pi].id)){
                delta_upserted[ups_n++]=outbound.actors[ci++];
            }else{
                if(memcmp(&pa.values[pi],&outbound.actors[ci],sizeof(Actor))!=0)
                    delta_upserted[ups_n++]=outbound.actors[ci];
                ++pi;++ci;
            }
        }
        h.actor_delta=1;h.removed_count=uint16_t(rem_n);h.upserted_count=uint16_t(ups_n);
    }
    bool ok=send_packet(p,Type::MissionFrame,&h,sizeof(h));
    for(int y=0;y<Rows&&ok;y++)if(h.changed_rows&(uint64_t(1)<<y))
        ok=send_packet(p,Type::MissionTiles,&last.rows[y],sizeof(TileRow));
    for(int x=0;x<Columns&&ok;x++)if(h.changed_cols&(uint64_t(1)<<x)){
        TileCol c{};c.number=frame;c.col=uint8_t(x);
        const uint64_t bit=uint64_t(1)<<x;
        for(int y=0;y<Rows;y++){
            memcpy(c.sprite[y],last.rows[y].sprite[x],sizeof(c.sprite[y]));
            if(last.rows[y].solid&bit)c.solid|=uint64_t(1)<<y;
        }
        ok=send_packet(p,Type::MissionTileCol,&c,sizeof(TileCol));
    }
    last.room=h.room;last.left=h.left;last.top=h.top;p.mission_epoch=epoch;p.has_view=true;
    if(h.actor_delta){
        for(unsigned i=0;i<rem_n&&ok;i+=RemovalBatch){
            ActorRemovals rem{};rem.number=frame;rem.count=uint8_t(std::min<unsigned>(rem_n-i,RemovalBatch));
            memcpy(rem.ids,delta_removed+i,sizeof(uint16_t)*rem.count);
            ok=send_packet(p,Type::MissionActorRemovals,&rem,sizeof(rem));
        }
        for(unsigned i=0;i<ups_n&&ok;i+=Batch){
            Actors a{};a.number=frame;a.count=uint8_t(std::min<unsigned>(ups_n-i,Batch));
            memcpy(a.values,delta_upserted+i,sizeof(Actor)*a.count);
            ok=send_packet(p,Type::MissionActors,&a,sizeof(a));
        }
    }else{
        for(int i=0;i<n&&ok;i+=Batch){
            Actors a{};a.number=frame;a.count=uint8_t(std::min(n-i,Batch));
            memcpy(a.values,outbound.actors+i,sizeof(Actor)*a.count);
            ok=send_packet(p,Type::MissionActors,&a,sizeof(a));
        }
    }
    if(ok){
        pa.epoch=epoch;pa.room=h.room;pa.count=uint16_t(n);
        memcpy(pa.values,outbound.actors,sizeof(Actor)*n);
        anchor_players(seat,h,n);
    }
    return ok&&(!available||check_scene(p,h,last.rows,outbound.actors));
}

static void set_position(double x,double y,double scale){
    FN(0x409ca0,void,double,double)(x,y);FN(0x409ce0,void,double)(scale);
    FN(0x409c60,void,double)(0);FN(0x409d20,void,float,float,float,float)(1,1,1,1);
}
static void draw_sprite(int id,int flip){
    if(id<=0||id>=sprites())return;
    auto sprite=*(uint8_t**)0x86ca3c+32*id;
    if(*(void**)(sprite+0x1c))FN(0x47c460,void,void*,int,int)(sprite,flip,0);
}
static unsigned rendered_frames,rendered_tiles,rendered_zombies;
constexpr int CacheFirstSlot=220,CacheSlots=16;
struct HumanCacheKey {
    uint32_t epoch=0,generation=0;
    uint16_t actor_id=0,visual=0,weapon=0;
    uint8_t room=255,kind=0,seat=255,upper=0;
    Character look{};
};
struct HumanCacheEntry { bool valid=false; uint64_t used=0; HumanCacheKey key{}; };
static HumanCacheEntry char_cache[CacheSlots];
static uint8_t saved_cache_slots[CacheSlots][0x2e0];
static bool cache_slots_saved,char_cache_enabled=true;
static uint64_t char_cache_hits,char_cache_misses,char_cache_tick;
static void invalidate_char_cache(){for(auto &e:char_cache)e={};}
static void restore_char_cache(){
    invalidate_char_cache();
    if(!cache_slots_saved)return;
    for(int i=0;i<CacheSlots;i++)memcpy(FN(0x428ae0,uint8_t*,int)(CacheFirstSlot+i),saved_cache_slots[i],0x2e0);
    cache_slots_saved=false;
}
static int acquire_human_cache_slot(const HumanCacheKey &key){
    if(!cache_slots_saved){
        for(int i=0;i<CacheSlots;i++)memcpy(saved_cache_slots[i],FN(0x428ae0,uint8_t*,int)(CacheFirstSlot+i),0x2e0);
        cache_slots_saved=true;
    }
    int idx=-1;
    for(int i=0;i<CacheSlots;i++)if(char_cache[i].valid&&char_cache[i].key.actor_id==key.actor_id){idx=i;break;}
    if(idx<0){
        for(int i=0;i<CacheSlots;i++)if(!char_cache[i].valid){idx=i;break;}
    }
    if(idx<0){
        idx=0;
        for(int i=1;i<CacheSlots;i++)if(char_cache[i].used<char_cache[idx].used)idx=i;
    }
    auto &e=char_cache[idx];
    if(e.valid&&!memcmp(&e.key,&key,sizeof(key))){
        e.used=++char_cache_tick;++char_cache_hits;
        return CacheFirstSlot+idx;
    }
    auto ch=FN(0x428ae0,uint8_t*,int)(CacheFirstSlot+idx);
    memset(ch,0,0x2e0);
    if(key.upper){field(ch,0x96)=key.upper;field(ch,0xbc)=key.visual;}
    else apply_character(ch,key.look,false);
    for(int off=268;off<=280;off+=4)*(float*)(ch+off)=1.f;
    *(int*)(ch+320)=6;ch[684]=1;*(int*)(ch+692)=key.weapon;
    e.valid=true;e.used=++char_cache_tick;e.key=key;++char_cache_misses;
    return CacheFirstSlot+idx;
}
// Clock glyphs and placement from SicksSens3/death-road-together a697232.
// Only validated time fields cross the network. The guest builds its own glyph string.
static void draw_clock(const Frame &frame){
    if(frame.clock_minute==HiddenClock)return;
    const int hour=frame.clock_minute/60;
    char text[24];
    int length=snprintf(text,sizeof(text),"%d:%02d%c",hour%12?hour%12:12,frame.clock_minute%60/5*5,hour<12?'A':'P');
    if(frame.clock_day)snprintf(text+length,sizeof(text)-length," L%u",unsigned(frame.clock_day));
    for(char *c=text;*c;++c){
        switch(*c){
            case 'A': *c=char(0xce);break;
            case 'P': *c=char(0xcf);break;
            case 'L': *c=char(0xd6);break;
            case ' ': *c=char(0xc1);break;
            case ':': *c=char((*(int*)0x7cba40&0x40)?0xc1:0xcd);break;
            default: *c=char(uint8_t(*c)-0x6d);break;
        }
    }
    const float scale=*(float*)0x4d14ac;
    set_position(0,0,scale);
    float width=FN(0x4039f0,float,void*,const char*)((void*)0xa3fb04,text);
    FN(0x409c70,void,double,double)(int(width)/scale*.5+8.,11.);
    FN(0x409d20,void,float,float,float,float)(.6f,.2f,.2f,1.f);
    FN(0x474b80,void,const char*,int)(text,1);
}
static void draw_net_debug_overlay(){
    // Numbers-only network telemetry (toggled with F9). Never display IP/relay
    // addresses, POP IDs, connection descriptions, Steam names, or SteamIDs.
    SteamNetConnectionRealTimeStatus_t status{};
    SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
    bool have_status=false;
    uint32_t total_soft_drops=0;
    if(hosting){
        for(const auto &p:peers)total_soft_drops+=p.soft_dropped_inputs;
        for(const auto &p:peers)if(p.connection&&p.session.phase==drnet::Phase::Ready&&sockets){
            if(sockets->GetConnectionRealTimeStatus(p.connection,&status,2,lanes)==k_EResultOK){have_status=true;break;}
        }
    }else if(peers[0].connection&&sockets){
        have_status=sockets->GetConnectionRealTimeStatus(peers[0].connection,&status,2,lanes)==k_EResultOK;
    }
    const uint64_t now_us=monotonic_us();
    const int ping=have_status?status.m_nPing:0;
    const int ql=have_status&&status.m_flConnectionQualityLocal>=0.f?int(status.m_flConnectionQualityLocal*100.f+.5f):-1;
    const int qr=have_status&&status.m_flConnectionQualityRemote>=0.f?int(status.m_flConnectionQualityRemote*100.f+.5f):-1;
    const int64_t max_q_us=have_status?std::max<int64_t>(lanes[0].m_usecQueueTime,lanes[1].m_usecQueueTime):0;
    const double qms=double(max_q_us)/1000.0;
    const int out_bps=have_status?int(status.m_flOutBytesPerSec+.5f):0;
    const int in_bps=have_status?int(status.m_flInBytesPerSec+.5f):0;
    const int pend_r=have_status?std::max(status.m_cbPendingReliable,lanes[0].m_cbPendingReliable+lanes[1].m_cbPendingReliable):0;
    const int pend_u=have_status?std::max(status.m_cbPendingUnreliable,lanes[0].m_cbPendingUnreliable+lanes[1].m_cbPendingUnreliable):0;
    const uint32_t mgap=max_motion_gap_5s_ms(now_us);
    const unsigned sc_hz=measured_scene_hz;
    const uint32_t idly=uint32_t(remote_interp_enabled?remote_interpolation.current_delay_ms():0);
    char lines[3][96];
    snprintf(lines[0],sizeof(lines[0]),"PING:%dMS Q:%d/%d%% QT:%.1fMS",ping,ql,qr,qms);
    snprintf(lines[1],sizeof(lines[1]),"IO:%d/%d B/S PR:%d PU:%d",out_bps,in_bps,pend_r,pend_u);
    snprintf(lines[2],sizeof(lines[2]),"MG5S:%uMS SC:%uHZ ID:%uMS DR:%u",mgap,sc_hz,idly,total_soft_drops);
    const float native=*(float*)0x4d14ac;
    const float scale=std::max(1.f,native*.75f);
    for(int i=0;i<3;i++){
        set_position(8.f*native,(24.f+i*9.f)*native,scale);
        FN(0x409d20,void,float,float,float,float)(.85f,1.f,.85f,1.f);
        FN(0x474b80,void,const char*,int)(lines[i],0);
    }
}
static void spectator_hud(bool paused){
    const float w=FN(0x404e00,float,void)();
    const float native=*(float*)0x4d14ac,ui=native*text_size::scales[text_size::level];
    set_position(w*.5f-30.f*ui,16.f*ui,native);
    FN(0x474b80,void,const char*,int)("SPECTATING",0);
    if(paused){
        set_position(w*.5f-33.f*ui,27.f*ui,native);
        float red=.75f+.25f*std::cos(float(GetTickCount64()%1200)*.005236f);
        FN(0x409d20,void,float,float,float,float)(red,.09f,.09f,1.f);
        FN(0x474b80,void,const char*,int)("GAME PAUSED",0);
    }
}
// The replica projects increasing world Y down the screen. Pan is expressed
// in that projection, so a downward screen delta aims toward increasing world Y.
static float pan_x,pan_y;
static int pan_room=-1;
static uint32_t pan_epoch;
static uint64_t pan_time;
static float replica_scale(float w,float h){
    // The native mission renderer reads global_scale after adjusting the local window layout.
    return std::max(*(float*)0x4d14ac,std::max(w/((Columns-2)*16),h/((Rows-2)*16)));
}
static float replica_bound_pan(float target,float actor,float half,int start,int tiles,int room){
    // Only clip where the snapshot ends before the actual map does.
    // Beyond a real map boundary the renderer can show its black background.
    float low=start>0?std::min(0.f,start*16.f+half-actor):-32.f;
    float high=start+tiles<room?std::max(0.f,(start+tiles)*16.f-half-actor):32.f;
    return std::clamp(target,low,high);
}
static void replica_pan(const Actor &hero,float w,float h,float scale){
    const auto &frame=replica.shown.header;
    uint64_t now=GetTickCount64();
    if(pan_room!=hero.room||pan_epoch!=frame.epoch||frame.spectator||!(dr_mouse_settings()&2)){
        pan_room=hero.room;pan_epoch=frame.epoch;pan_time=now;pan_x=pan_y=0;
    }
    float x,y,gx=0,gy=0;
    if(!frame.spectator&&(dr_mouse_settings()&2)&&dr_pointer(&x,&y)){
        gx=32.f*dr_mouse_edge(x,w);gy=32.f*dr_mouse_edge(y,h);
    }
    float ease=1.f-std::exp(-float(std::min<uint64_t>(now-pan_time,64))/85.f);pan_time=now;
    pan_x=replica_bound_pan(pan_x+(gx-pan_x)*ease,hero.x*.25f,w*.5f/scale,frame.left,Columns,frame.room_columns);
    pan_y=replica_bound_pan(pan_y+(gy-pan_y)*ease,hero.y*.25f,h*.5f/scale,frame.top,Rows,frame.room_rows);
}
static uint16_t pointer_angle(){
    float x,y;
    if(!(dr_mouse_settings()&1)||!dr_pointer(&x,&y))return 0;
    float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)(),scale=replica_scale(w,h);
    float dx=(x-w*.5f)/scale+pan_x,dy=(y-h*.5f)/scale+pan_y;
    if(dx*dx+dy*dy<4.f)return 0;
    int tenths=int(std::lround(FN(0x41d4e0,float,float,float)(dx,dy)*10));
    return uint16_t(1+(tenths+3600)%3600);
}
static void render(){
    // A native mission updates global_scale through main_update_with_buttons.
    // The guest owns a separate state and must service live window resizes too.
    FN(0x472330,int,void)();
    // A replica owns its entire viewport, including the space outside the room.
    // The previous native state may have left dialogue buttons in either buffer.
    glPushAttrib(GL_COLOR_BUFFER_BIT|GL_SCISSOR_BIT);
    glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    glPopAttrib();
    const auto &s=replica.shown;if(!s.header.number)return;
    const Actor *hero=nullptr;
    for(int i=0;i<s.header.count;i++)if(s.actors[i].kind==1&&s.actors[i].seat==s.header.seat)hero=&s.actors[i];
    if(!hero)return;
    const Actor raw_camera=display_actor(*hero);
    const auto &header=s.header;
    const uint32_t ack=visible_motion.frame>=header.number&&visible_motion.epoch==header.epoch?
        visible_motion.input_ack:header.input_ack;
    const uint64_t now_ms=monotonic_ms();
    const bool walking=prediction_enabled&&!hold_since&&!peers[0].repairing_scene&&!panel::opened&&!panel::freeze()&&!vote_showing();
    const Actor camera=walk_prediction.draw(raw_camera,s,ack,walking,now_ms);
    const bool interp_active=remote_interp_enabled&&!hold_since&&!peers[0].repairing_scene&&!panel::freeze()&&!vote_showing();
    if(interp_active)remote_interpolation.commit(s,now_ms);
    else remote_interpolation.reset();
    hero=&camera;
    const float w=FN(0x404e00,float,void)(),h=FN(0x404e20,float,void)();
    const float scale=replica_scale(w,h);
    replica_pan(*hero,w,h,scale);
    const float ox=w*.5f-(hero->x*.25f+pan_x)*scale,oy=h*.5f-(hero->y*.25f+pan_y)*scale;
    uint8_t turtle[96];memcpy(turtle,(void*)0x4d10c0,96);
    // Submit only visible terrain plus a margin for tile artwork at the edge.
    const float span=16.f*scale;
    const int x0=std::clamp(int(std::floor(-ox/span))-s.header.left-2,0,Columns);
    const int x1=std::clamp(int(std::ceil((w-ox)/span))-s.header.left+2,0,Columns);
    const int y0=std::clamp(int(std::floor(-oy/span))-s.header.top-2,0,Rows);
    const int y1=std::clamp(int(std::ceil((h-oy)/span))-s.header.top+2,0,Rows);
    unsigned tiles=0,zombies=0;
    for(int layer=0;layer<5;layer++){
        for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)if(auto id=s.tiles[y].sprite[x][layer]){
            set_position(ox+((x+s.header.left)*16+8)*scale,oy+((y+s.header.top)*16+8)*scale,scale);
            draw_sprite(id,0);++tiles;
        }
        if(layer!=3)continue;
        for(int i=0;i<s.header.count;i++){
            const auto &raw=s.actors[i];if(raw.room!=hero->room)continue;
            const auto a=raw.id==hero->id?camera:(raw.kind==1?remote_player_interp.draw(display_actor(raw),s.header.epoch,interp_active,now_ms):remote_interpolation.draw(raw,s,interp_active,now_ms));
            set_position(ox+a.x*.25f*scale,oy+(a.y-a.z)*.25f*scale,scale);
            if(a.kind==3){draw_sprite(a.visual,a.facing);continue;}
            // Construct only local renderer inputs. Never deserialize native structures.
            alignas(4) uint8_t model[0x304]{};
            field(model,0)=601;model[8]=a.facing;model[0x152]=a.step;
            if(a.kind==2){
                field(model,0x14c)=a.visual;model[0x14e]=a.upper;model[0x153]=a.step;
                model[0x23a]=a.pose;FN(0x4c17f0,void,void*,int)(model,0);++zombies;
            }else{
                // Death Road Together waits for the look matching this use of the actor slot.
                const auto &look=residents[a.id];
                if(!appearance_ready(s.header.epoch,a,look.epoch,look.generation))continue;
                const uint16_t eff_weapon=(!a.upper&&a.weapon&&a.weapon<unsigned(weapon_limit))?a.weapon:0;
                model[0x23a]=eff_weapon?0:11;
                if(eff_weapon){
                    uint16_t aim_enc=a.aim_angle;
                    if(raw.id==hero->id&&!s.header.spectator){
                        if(uint16_t local_aim=pointer_angle())aim_enc=local_aim;
                    }
                    float deg=aim_enc?(aim_enc-1)*.1f:(a.facing?180.f:0.f);
                    if(deg>180.f)deg-=360.f;
                    *(float*)(model+0x158)=deg;*(float*)(model+0x15c)=deg;*(float*)(model+0x164)=deg;
                    float swing_progress=0.f;bool swing_ranged=false;
                    if(raw.id==hero->id&&!s.header.spectator){
                        if(predicted_attack.active_seq&&predicted_attack.epoch==s.header.epoch&&predicted_attack.room==a.room&&now_ms>=predicted_attack.started_ms){
                            const uint64_t el=now_ms-predicted_attack.started_ms;
                            if(el<220){swing_progress=float(el)/220.f;swing_ranged=predicted_attack.ranged;}
                            else predicted_attack.active_seq=0;
                        }
                    }else if(a.swing_ticks>0){
                        swing_progress=float(16-std::min<int>(15,a.swing_ticks))/15.f;
                        swing_ranged=weapon_is_ranged_def(eff_weapon);
                    }
                    if(swing_progress>0.f){
                        if(!swing_ranged){
                            model[0x208]=1;
                            const float arc=std::sin(swing_progress*3.14159265f);
                            *(float*)(model+0x218)=(a.facing?-95.f:95.f)*arc;
                            *(float*)(model+0x21c)=4.f*arc;
                        }else{
                            const float kick=1.f-swing_progress;
                            *(float*)(model+0x21c)=-3.5f*kick;
                            *(float*)(model+0x218)=(a.facing?10.f:-10.f)*kick;
                        }
                    }
                }
                if(char_cache_enabled){
                    HumanCacheKey key{};
                    key.epoch=s.header.epoch;key.generation=a.generation;
                    key.actor_id=a.id;key.visual=a.visual;key.weapon=eff_weapon;
                    key.room=a.room;key.kind=a.kind;key.seat=a.seat;key.upper=a.upper;
                    if(!a.upper)key.look=a.kind==4?look.look:(appearance[a.seat].name[0]?appearance[a.seat]:seats[a.seat].character);
                    *(int*)(model+0x148)=acquire_human_cache_slot(key);
                    FN(0x461a10,void,void*,int)(model,0);
                }else{
                    auto ch=FN(0x428ae0,uint8_t*,int)(255);
                    uint8_t original[0x2e0];memcpy(original,ch,sizeof(original));memset(ch,0,sizeof(original));
                    if(a.upper){field(ch,0x96)=a.upper;field(ch,0xbc)=a.visual;}
                    else if(a.kind==4)apply_character(ch,look.look,false);
                    else apply_character(ch,appearance[a.seat].name[0]?appearance[a.seat]:seats[a.seat].character,false);
                    for(int off=268;off<=280;off+=4)*(float*)(ch+off)=1;
                    *(int*)(ch+320)=6;ch[684]=1;*(int*)(ch+692)=eff_weapon;
                    *(int*)(model+0x148)=255;
                    FN(0x461a10,void,void*,int)(model,0);memcpy(ch,original,sizeof(original));
                }
            }
        }
    }
    draw_clock(s.header);
    if(s.header.spectator)spectator_hud(panel::freeze()||vote_showing());
    if(net_debug_overlay)draw_net_debug_overlay();
    memcpy((void*)0x4d10c0,turtle,96);
    FN(0x47c7d0,void,void)();++rendered_frames;rendered_tiles=tiles;rendered_zombies=zombies;

}
static void guest_update(){
    FN(0x4affe0,void,void)();
}
static void (*guest_state[])()={nullptr,guest_update,render,nullptr};
static bool replica_control(){
    return !hosting&&party_active&&replica.shown.header.number&&!replica.shown.header.spectator&&
           !panel::opened&&!vote_showing()&&state()==(int)(uintptr_t)guest_state;
}
static bool local_weapon_control(){
    return (!lobby_id||(hosting&&active&&survivor[0]&&!panel::opened&&!vote_showing()&&!run_ending))&&
           state()==0x4d1400;
}
static void cycle_weapon(uint8_t *actor,int steps){
    if(!actor||!steps||!actor[2]||field(actor,0x54)||FN(0x45c800,int,const void*)(actor)<=0)return;
    auto ch=FN(0x45c500,uint8_t*,void*)(actor);
    int slots=ch?FN(0x429b50,int,const void*)(ch):0;
    if(slots<2||slots>3||actor[0x1a0]>=slots)return;
    int target=(actor[0x1a0]+steps%slots+slots)%slots;
    if(target==actor[0x1a0])return;
    int previous=FN(0x47d2e0,int,int)(actor[4]);
    with_owner(actor,[&]{
        FN(0x463440,void,void*,int)(actor,target);
        if(!FN(0x429b80,int,const void*,int)(ch,target)){
            char label[32];snprintf(label,sizeof(label),"Empty slot %d/%d",target+1,slots);
            FN(0x44f9a0,void,void*,const char*,int)(actor,label,0);
        }
        return 0;
    });
    FN(0x47d2e0,int,int)(previous);
}
static void apply_pending_weapon(Peer &p,int seat,uint64_t now_ms){
    if(!p.latch.pending_weapon_steps||panel::freeze()||!survivor[seat]||*(int*)(survivor[seat]+0x148)!=character[seat])return;
    if(p.last_weapon_at&&now_ms<p.last_weapon_at+80)return;
    const int steps=p.latch.pending_weapon_steps;
    p.latch.pending_weapon_steps=0;p.last_weapon_at=now_ms;
    cycle_weapon(survivor[seat],steps);
}
static void clear_view(){
    restore_char_cache();
    walk_prediction={};remote_interpolation.reset();remote_player_interp.reset();visible_motion={};last_input={};
    reset_net_telemetry();
    latched_buttons=0;prev_raw_buttons=0;pending_weapon_steps=0;
    predicted_attack={};predicted_swings_started=predicted_swings_confirmed=predicted_swings_cancelled=0;
    input_at=0;sent_at_us=0;last_motion_us=0;edge_credit=5;edge_refill=GetTickCount64();
    pan_x=pan_y=0;pan_room=-1;dr_clear_mouse_buttons();
    bool exit_replica=game_mode&&!hosting&&
        (state()==(int)(uintptr_t)guest_state||panel::native_menu());
    panel::reset();
    if(exit_replica){FN(0x474760,void,void)();FN(0x474780,void,int)(0x4d147c);}
    memset(&replica,0,sizeof(replica));
}
}
static const char *road_crew_name(int i){return i>=0&&i<8&&mission::crew[i].id?(const char*)mission::crew[i].look:"";}
static unsigned living_seats(){
    using namespace mission;
    if(!roster_started)return 15;
    unsigned mask=0;
    for(int i=0;i<4;i++)if(seats[i].id&&alive_on_team(character[i]))mask|=1u<<i;
    return mask;
}
static void activate_resumed_run();
static bool resume_pending;
static int saved_characters_by_seat[4];
static void seat_tick(){
    if(resume_pending)activate_resumed_run();
    using namespace mission;
    if(!party_active){
        roster_started=false;remote_living=-1;
        for(auto &p:peers)p.last_living=-1;
        return;
    }
    if(!hosting&&road_names_dirty){refresh_road_roster(false);road_names_dirty=false;}
    if(hosting){read_team();if(!active&&(in_shared_run||town_session))publish_crew();}
    // Road events can happen before the first scavenging mission. Start
    // checking seats as soon as the native starting party has been recruited.
    if(hosting&&in_shared_run&&!roster_started){
        for(int id:character)if(alive_on_team(id)){roster_started=true;break;}
    }
    if(hosting&&roster_started){
        assign_living();
        int mask=living_seats();
        for(auto &p:peers)if(p.session.phase==drnet::Phase::Ready&&mask!=p.last_living){
            uint8_t wire=uint8_t(mask);if(send_packet(p,Type::LivingSeats,&wire,1))p.last_living=mask;
        }
    }
}
static bool mission_install(){return mission::installed=mission::hook_sites();}
static void mission_character(int seat,int id){
    if(seat>=0&&seat<4)mission::character[seat]=id;
}
// These comments travel only with the host's native save. The unmodified
// loader ignores them; old saves fall back to the saved team's roster order.
static const char *saved_owner(int seat){
    static char line[64];
    if(!hosting||!party_active||!in_shared_run||seat<0||seat>=4||!seats[seat].id)return "";
    snprintf(line,sizeof(line),"// dr2c-seat %llu %d",(unsigned long long)seats[seat].id,mission::character[seat]);
    return line;
}
static void resume_saved_run(const char *save){
    using namespace mission;
    if(!hosting||!lobby_id||party_active||!save)return;
    // The loader owns the VM call stack. Read its borrowed string here and
    // activate the session from the next main-thread tick after it returns.
    memset(saved_characters_by_seat,0,sizeof(saved_characters_by_seat));
    for(const char *line=save;line&&*line;){
        unsigned long long owner=0;int id=0,end=0;
        if(!strncmp(line,"// dr2c-seat ",13)&&sscanf(line+13,"%20llu %3d%n",&owner,&id,&end)==2&&
           strchr("\r\n",line[13+end])&&id>0&&id<=255){
            for(int i=0;i<4;i++)if(owner&&seats[i].id==owner)saved_characters_by_seat[i]=id;
        }
        line=strchr(line,'\n');if(line)++line;
    }
    resume_pending=true;
}
static void activate_resumed_run(){
    using namespace mission;
    resume_pending=false;
    if(!hosting||!lobby_id||party_active)return;
    read_team();
    if(std::none_of(road_team,road_team+8,alive_on_team)){joinable(true);return;}
    memset(character,0,sizeof(character));
    for(int i=0;i<4;i++){
        int id=saved_characters_by_seat[i];
        if(alive_on_team(id)&&std::find(character,character+4,id)==character+4)character[i]=id;
    }
    assign_living();roster_started=true;
    for(int i=0;i<4;i++)if(seats[i].id){
        seats[i].character={};
        if(character[i]){
            const auto loaded=describe(FN(0x428ae0,uint8_t*,int)(character[i]));
            if(engine_valid(loaded))seats[i].character=loaded;
        }
    }
    party_active=in_shared_run=true;
    push_roster();eval_local("dr-sample-unlocks");
    uint8_t activity=2;broadcast(Type::Activity,&activity,1);
}
static bool mission_owned(int id){
    if(!hosting||!mission::active||!id)return false;
    for(int i=1;i<4;i++)if(seats[i].id&&mission::character[i]==id)return true;
    return false;
}
static void mission_reset(){
    resume_pending=false;
    mission::active=false;mission::clear_view();
    memset(mission::crew,0,sizeof(mission::crew));mission::next_crew=0;
    for(auto &p:peers)memset(p.last_crew,0,sizeof(p.last_crew));
    memset(mission::character,0,sizeof(mission::character));
    memset(mission::survivor,0,sizeof(mission::survivor));
    memset(mission::appearance,0,sizeof(mission::appearance));
    memset(mission::residents,0,sizeof(mission::residents));
    memset(mission::published_actors,0,sizeof(mission::published_actors));
    mission::switch_requested=false;mission::roster_started=false;mission::remote_living=-1;
}
static void cycle_survivor(int seat){
    using namespace mission;
    auto team=road_team;int start=0;
    for(int i=0;i<8;i++)if(team[i]==character[seat])start=i;
    for(int step=1;step<=8;step++){
        int id=team[(start+step)%8];if(!id)continue;
        bool taken=false;for(int i=0;i<4;i++)if(seats[i].id&&character[i]==id)taken=true;
        if(taken)continue;
        for(int n=1;n<=Capacity;n++){
            auto t=thing(n);
            if(field(t,0)!=n||t[2]!=1||*(int*)(t+0x148)!=id)continue;
            auto ch=FN(0x428ae0,uint8_t*,int)(id);
            if(*(int*)(ch+320)<=0)continue;
            if(!pet_valid(field(ch,0x96),field(ch,0xbc))){
                auto look=describe(ch);if(!look.name[0]||!engine_valid(look))continue;
            }
            character[seat]=id;find_survivors();
            if(!seat){
                *(uint8_t**)0x9e20e8=t;*(int*)0x9e2238=id;
                FN(0x4548f0,void,int)(t[4]);
                memcpy((void*)0xa10340,t+0x2c,2*sizeof(float));
            }
            return;
        }
    }
}
static bool mission_cycle_key(){
    using namespace mission;
    if(vote_showing()||!lobby_id)return false;
    if(hosting&&active&&state()==0x4d1400){if(survivor[0])cycle_survivor(0);return true;}
    if(!hosting&&state()==(int)(uintptr_t)guest_state){switch_requested=true;return true;}
    return false;
}
template<typename T> static T mission_value(const drnet::Packet &p){T v;memcpy(&v,p.body,sizeof(v));return v;}
static bool mission_receive(Peer &p,const drnet::Packet &packet,bool soft_dropped){
    using namespace mission;
    if(!game_mode||!installed)return false;
    if(packet.type==Type::LivingSeats){
        if(hosting||packet.body[0]>15||!party_active)return false;
        remote_living=packet.body[0];return true;
    }
    if(packet.type==Type::MenuCommand||packet.type==Type::MenuState)return panel::receive(p,packet);
    if(packet.type==Type::MissionInput){
        auto v=mission_value<Input>(packet);
        if(!hosting||!valid_input(v)||(v.aim&&!dr_mouse_enabled())||(v.weapon_steps&&!dr_wheel_available())||!p.mission_epoch||v.epoch>p.mission_epoch)return false;
        if(active&&alive_on_team(character[1+(&p-peers)])&&p.has_view&&v.epoch==epoch&&!vote_showing()&&panel::in_mission()&&!(panel::view.opened&(1u<<(1+(&p-peers))))){
            int seat=int(&p-peers)+1;
            const uint64_t now_ms=monotonic_ms();
            const bool had_edge=p.latch.receive(v,soft_dropped,packet.seq,p.direction_sequence);
            if(v.attack_seq)p.pending_attack_ticks=0;
            p.input=p.latch.input;
            if(p.latch.consume_tab()&&(!p.last_switch_at||now_ms>=p.last_switch_at+250)){
                p.last_switch_at=now_ms;
                cycle_survivor(seat);
            }
            if(p.latch.pending_weapon_steps&&!panel::freeze())
                apply_pending_weapon(p,seat,now_ms);
            if(!soft_dropped||had_edge)p.input_at=GetTickCount64();
        }else if(v.attack_seq){
            p.last_attack_ack=v.attack_seq;p.last_attack_accepted=false;
        }
        return true;
    }
    if(hosting||!party_active||(!guest_on_road&&!town_session))return false;
    if(packet.type==Type::Resident){
        Resident r{};r.epoch=drnet::rd32(packet.body);r.generation=drnet::rd32(packet.body+4);
        uint16_t id;memcpy(&id,packet.body+8,2);memcpy(&r.look,packet.body+10,sizeof(r.look));
        if(!id||id>Capacity||!r.epoch||r.epoch<p.mission_epoch||!r.generation||
           !r.look.name[0]||!engine_valid(r.look))return false;
        residents[id]=r;invalidate_char_cache();return true;
    }
    if(packet.type==Type::CrewEntry)return receive_crew(mission_value<CrewEntry>(packet));
    if(packet.type==Type::Appearance){
        unsigned seat=packet.body[0];Character look{};
        memcpy(&look,packet.body+1,sizeof(look));
        if(seat>=4||!seats[seat].id||!look.name[0]||!drnet::valid_character(look)||!engine_valid(look))return false;
        appearance[seat]=look;invalidate_char_cache();return true;
    }
    if(packet.type==Type::MissionEnd){
        if(mission_value<uint32_t>(packet)!=p.mission_epoch)return false;
        clear_view();return true;
    }
    if(packet.type==Type::PlayerMotion){
        auto m=mission_value<PlayerMotion>(packet);
        if(!valid_motion_wire(m)||m.input_ack>p.session.tx)return false;
        for(int i=0;i<4;i++)if(m.weapon[i]&&m.weapon[i]>=unsigned(weapon_limit))return false;
        if(!motion_applicable(m,replica))return true; // Drop stale epoch/room/frame motion harmlessly.
        visible_motion=m;
        const uint64_t now_us=monotonic_us();
        record_motion_arrival(now_us);
        const uint64_t now_ms=now_us/1000ull;
        const unsigned my_seat=replica.shown.header.seat;
        if(!replica.shown.header.spectator&&my_seat<4&&(m.mask&(1u<<my_seat))){
            const uint8_t ack=m.attack_ack[my_seat];
            if(ack&&ack!=predicted_attack.last_acked_seq){
                predicted_attack.last_acked_seq=ack;
                const bool accepted=(m.attack_state[my_seat]&4u)!=0;
                if(!accepted){
                    if(predicted_attack.active_seq==ack||predicted_attack.last_started_seq==ack){
                        predicted_attack.active_seq=0;predicted_attack.started_ms=0;predicted_attack.cooldown_until_ms=0;
                        ++predicted_swings_cancelled;
                    }
                }else{
                    ++predicted_swings_confirmed;
                }
            }
        }
        for(unsigned s=0;s<4;s++)if((m.mask&(1u<<s))&&s!=replica.shown.header.seat)
            remote_player_interp.push(m.epoch,m.room,s,m.positions[s].x,m.positions[s].y,m.positions[s].z,now_ms);
        return true;
    }
    auto finish_replica_commit=[&](uint32_t previous_epoch){
        if(replica.pending)return;
        const uint64_t now_ms=monotonic_ms();
        record_scene_rate(now_ms);
        const auto &sh=replica.shown;
        if(visible_motion.epoch!=sh.header.epoch||visible_motion.room!=sh.header.room||visible_motion.frame<sh.header.number){
            for(int i=0;i<sh.header.count;i++){
                const auto &act=sh.actors[i];
                if(act.kind==1&&act.room==sh.header.room&&act.seat!=sh.header.seat)
                    remote_player_interp.push(sh.header.epoch,sh.header.room,act.seat,act.x,act.y,act.z,now_ms);
            }
        }
        // Native title/road effects can still be active when the first complete
        // scene takes over. Stop those voices once, preserving local music and volume.
        if(sh.header.epoch!=previous_epoch){
            FN(0x409160,int,const void*)(nullptr);
        }
    };
    if(packet.type==Type::MissionFrame){
        auto h=mission_value<Frame>(packet);
        if(!replica.shown.header.number)refresh_road_roster(true);
        if(!h.epoch||(p.mission_epoch&&h.epoch<p.mission_epoch))return false;
        const auto previous_epoch=replica.shown.header.epoch;
        const bool room_or_epoch_changed=(h.epoch!=replica.shown.header.epoch||h.room!=replica.shown.header.room);
        if(h.input_ack>p.session.tx||!replica.begin(h,local_slot()))return false;
        if(room_or_epoch_changed)invalidate_char_cache();
        p.mission_epoch=h.epoch;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionTiles){
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.tile(mission_value<TileRow>(packet),sprites()))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionTileCol){
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.col(mission_value<TileCol>(packet),sprites()))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionActorRemovals){
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.removals(mission_value<ActorRemovals>(packet)))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    if(packet.type==Type::MissionActors){
        auto a=mission_value<Actors>(packet);if(a.count>Batch)return false;
        for(int i=0;i<a.count;i++){
            auto &v=a.values[i];
            if((v.kind==1||v.kind==4)&&v.upper&&!pet_valid(v.upper,v.visual))return false;
            if(v.weapon&&v.weapon>=unsigned(weapon_limit))return false;
        }
        const auto previous_epoch=replica.shown.header.epoch;
        if(!replica.actors(a,sprites()))return false;
        finish_replica_commit(previous_epoch);
        return true;
    }
    return false;
}
static void mission_tick(){
    using namespace mission;
    if(dr_wheel_available()&&at_title())dr_migrate_weapon_bindings();
    bool local_raid=dr_wheel_available()&&local_weapon_control()&&dr_local_mouse_raid();
    if(local_raid||replica_control()){
        dr_poll_weapon_keys();
        if(local_raid)cycle_weapon(lobby_id?survivor[0]:FN(0x45bdf0,uint8_t*,int)(0),dr_take_weapon_steps());
    }else dr_clear_mouse_buttons();
    if(!installed||!lobby_id||run_ending||vote_showing())return;
    uint64_t now=GetTickCount64();
    if(hosting){
        if(active)panel::refresh_menu();
        bool running=party_active&&(in_shared_run||town_session)&&panel::in_mission();
        if(!running){
            if(active&&(!party_active||at_title()||*(uint8_t*)0x9e20e4!=1)){
                for(auto &p:peers)if(p.connection&&!end_view(p))close_connection(p,"Mission end send failed");
                active=false;panel::reset();
            }
            return;
        }
        bool entering=!active;
        if(entering){active=true;if(!++epoch)++epoch;sent_at=0;sent_at_us=0;last_motion_us=0;memset(appearance,0,sizeof(appearance));memset(published_actors,0,sizeof(published_actors));}
        reconcile_team(entering);
        panel::refresh();
        bool frozen=panel::freeze();
        if(frozen&&std::none_of(peers,peers+3,[](const Peer &p){return p.session.phase==drnet::Phase::Ready&&!p.has_view;}))return;
        if(!frozen&&panel::native_menu()){
            panel::background=true;
            FN(0x457500,void,void)();
            panel::background=false;
            if(!panel::native_menu())return;
        }
        // Finalize host attack evaluations from the previous native human_update tick.
        for(int i=0;i<3;i++){
            if(peers[i].eval_attack_seq){
                uint8_t *t=survivor[i+1];
                const bool accepted=t&&field(t,0)&&!t[0x64]&&!field(t,0x25e)&&!field(t,0x54)&&*(int*)(t+0x22c)>=13&&
                                    *(int*)(t+0x22c)>=peers[i].eval_prev_22c;
                peers[i].last_attack_ack=peers[i].eval_attack_seq;
                peers[i].last_attack_accepted=accepted;
                peers[i].eval_attack_seq=0;peers[i].pending_attack_ticks=0;
            }else if(peers[i].latch.pending_attack_seq&&!frozen){
                if(++peers[i].pending_attack_ticks>=2){
                    peers[i].last_attack_ack=peers[i].latch.consume_attack_seq();
                    peers[i].last_attack_accepted=false;
                    peers[i].pending_attack_ticks=0;
                }
            }
        }
        // Pace full/delta scenes at 20 Hz via QPC (automatically relaxing to 10 Hz under
        // Steam send-queue congestion) and send 60 Hz player poses between scenes.
        const uint64_t now_us=monotonic_us();
        if(!frozen){
            const uint64_t now_ms=now_us/1000ull;
            for(int i=0;i<3;i++)if(peers[i].session.phase==drnet::Phase::Ready&&peers[i].has_view&&!(panel::view.opened&(1u<<(i+1))))
                apply_pending_weapon(peers[i],i+1,now_ms);
        }
        unsigned target_scene_hz=std::clamp(scene_hz,10u,20u);
        if(sockets&&target_scene_hz>10){
            for(int i=0;i<3;i++)if(peers[i].session.phase==drnet::Phase::Ready&&peers[i].connection){
                SteamNetConnectionRealTimeStatus_t status{};
                SteamNetConnectionRealTimeLaneStatus_t lanes[2]{};
                if(sockets->GetConnectionRealTimeStatus(peers[i].connection,&status,2,lanes)==k_EResultOK&&
                   lanes[1].m_usecQueueTime>=100000){target_scene_hz=10;break;}
            }
        }
        const uint64_t scene_gap_us=1000000ull/target_scene_hz-1500ull;
        const unsigned hz=std::clamp(movement_hz,20u,60u);
        const uint64_t min_gap_us=hz>=60?14500ull:(1000000ull/hz-1500ull);
        const bool motion_due=!last_motion_us||now_us>=last_motion_us+min_gap_us;
        if(sent_at_us&&now_us<sent_at_us+scene_gap_us){
            if(motion_due&&!frozen){last_motion_us=now_us;send_positions();}
            return;
        }
        sent_at_us=now_us;last_motion_us=now_us;record_scene_rate(now_us/1000ull);
        sent_at=now;++frame;int count=collect();
        for(int i=0;i<4;i++)if(survivor[i]){
            auto look=describe(FN(0x428ae0,uint8_t*,int)(character[i]));
            if(look.name[0]&&engine_valid(look)&&memcmp(&look,&appearance[i],sizeof(look))){
                uint8_t wire[sizeof(look)+1];wire[0]=uint8_t(i);memcpy(wire+1,&look,sizeof(look));
                broadcast(Type::Appearance,wire,sizeof(wire));appearance[i]=look;
            }
        }
        for(int i=1;i<4;i++)if(peers[i-1].session.phase==drnet::Phase::Ready&&
            !publish(peers[i-1],i,count))close_connection(peers[i-1],"Mission send failed");
    }else if(replica.shown.header.number&&party_active&&(guest_on_road||town_session)){
        panel::refresh_menu();
        if(!panel::native_menu()&&state()!=(int)(uintptr_t)guest_state)FN(0x474780,void,void*)(guest_state);
        if(replica.shown.header.spectator){switch_requested=false;return;}
        float axes[2]{};
        int buttons=FN(0x44c9e0,int,int,int,float*)(0,2,axes);
        Input v{replica.shown.header.epoch,int8_t(std::clamp(axes[0],-1.f,1.f)*127),
            int8_t(std::clamp(axes[1],-1.f,1.f)*127),uint8_t(buttons&7)};
        if(replica_control()){
            v.aim=pointer_angle();v.buttons|=uint8_t(dr_replica_mouse_buttons()&7);
            pending_weapon_steps=std::clamp(pending_weapon_steps+dr_take_weapon_steps(),-5,5);
        }
        if(panel::opened||vote_showing()){
            v.x=v.y=0;v.buttons=0;v.aim=0;v.weapon_steps=0;v.attack_seq=0;
            latched_buttons=0;prev_raw_buttons=0;pending_weapon_steps=0;
            predicted_attack.pending_wire_seq=0;predicted_attack.active_seq=0;
        }else{
            const uint8_t pressed=uint8_t(v.buttons&~prev_raw_buttons);
            latched_buttons|=pressed;prev_raw_buttons=v.buttons;
            v.buttons|=latched_buttons;
            if((pressed&1)&&replica_control()){
                predicted_attack.next_seq=uint8_t((predicted_attack.next_seq%255u)+1u);
                predicted_attack.pending_wire_seq=predicted_attack.next_seq;
                const auto &sh=replica.shown;
                const Actor *hero=nullptr;
                for(int i=0;i<sh.header.count;i++)
                    if(sh.actors[i].kind==1&&sh.actors[i].seat==sh.header.seat){hero=&sh.actors[i];break;}
                const uint64_t now_ms=monotonic_ms();
                if(hero&&!hold_since&&!peers[0].repairing_scene&&!panel::freeze()&&now_ms>=predicted_attack.cooldown_until_ms){
                    const bool fresh_pm=visible_motion.epoch==sh.header.epoch&&visible_motion.room==hero->room&&
                                        (visible_motion.mask&(1u<<hero->seat));
                    const bool can_atk=!fresh_pm||((visible_motion.attack_state[hero->seat]&1u)!=0);
                    if(can_atk){
                        const uint16_t wid=fresh_pm?visible_motion.weapon[hero->seat]:hero->weapon;
                        const bool is_ranged=fresh_pm?((visible_motion.attack_state[hero->seat]&8u)!=0):weapon_is_ranged_def(wid);
                        predicted_attack.active_seq=predicted_attack.next_seq;
                        predicted_attack.last_started_seq=predicted_attack.next_seq;
                        predicted_attack.started_ms=now_ms;
                        predicted_attack.cooldown_until_ms=now_ms+weapon_cooldown_ms(wid);
                        predicted_attack.ranged=is_ranged;
                        predicted_attack.epoch=sh.header.epoch;
                        predicted_attack.room=hero->room;
                        ++predicted_swings_started;
                        if(is_ranged)eval_local("sfx{ crunch 650 filt! 0.45 q! 0.55 scale! 0.85 pitch! }");
                        else eval_local("sfx{ ruffle 0.55 scale! 0.85 pitch! }");
                        FN(0x4affe0,void,void)();
                    }
                }
            }
        }
        if(prediction_enabled&&replica_control())walk_prediction.set_held(v);
        else walk_prediction.set_held({});
        const bool dir_changed=v.epoch!=last_input.epoch||direction_of(v.x)!=direction_of(last_input.x)||direction_of(v.y)!=direction_of(last_input.y);
        const bool action_changed=v.buttons!=last_input.buttons||pending_weapon_steps!=0||switch_requested||predicted_attack.pending_wire_seq!=0;
        int aim_delta=std::abs(int(v.aim)-int(last_input.aim));
        if(aim_delta>1800)aim_delta=3600-aim_delta;
        const bool aim_changed=v.aim!=last_input.aim&&((!v.aim||!last_input.aim)||(aim_delta>=40&&now-input_at>=34));
        if(!input_due(v,dir_changed||action_changed||aim_changed,now))return;
        v.weapon_steps=int8_t(pending_weapon_steps);pending_weapon_steps=0;
        v.attack_seq=predicted_attack.pending_wire_seq;predicted_attack.pending_wire_seq=0;
        latched_buttons=0;
        if(switch_requested){v.buttons|=8;switch_requested=false;}
        if(!send_packet(peers[0],Type::MissionInput,&v,sizeof(v)))leave();
        else if(dir_changed&&prediction_enabled&&replica_control())walk_prediction.start(v,peers[0].session.tx,monotonic_ms());
    }else if(!party_active&&replica.shown.header.number)clear_view();
}

extern "C" int dr_remote_mouse_angle(uint8_t *actor,float *angle){
    using namespace mission;
    if(!active||!hosting)return -1;
    if(!actor||!actor[2]||field(actor,0x54)||vote_showing())return 0;
    int seat=seat_of(actor);
    if(seat<0||(panel::view.opened&(1u<<seat)))return 0;
    if(!seat)return panel::opened?0:-1;
    const auto &p=peers[seat-1];
    if(!p.connection||!p.has_view||p.input.epoch!=epoch||!p.input.aim||
       GetTickCount64()-p.input_at>=350)return 0;
    *angle=(p.input.aim-1)*.1f;
    if(*angle>180.f)*angle-=360.f;
    return 1;
}
