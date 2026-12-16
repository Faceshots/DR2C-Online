#pragma once
#include <cstring>
#include <cstdint>

namespace road_bench {
inline bool enabled(const char *value){return value && std::strcmp(value,"1")==0;}
inline bool road_state(int value){return value==0x4d1364 || value==0x4d1374;}

// Isolated clients load sequentially. Start the admission budget when the
// launcher observes every Steam-ready marker. Only live Ready peers count.
struct Admission {
    enum State { Waiting, Ready, Failed };
    uint64_t opened, signalled=0;
    State state=Waiting;
    State poll(uint64_t now,bool all_booted,int wanted,int participants,bool title){
        if(state!=Waiting)return state;
        if(wanted<2||wanted>4||now<opened)return state=Failed;
        if(!signalled){
            if(now-opened>180000)return state=Failed;
            if(!all_booted)return Waiting;
            signalled=now;
        }
        if(now-signalled>35000)return state=Failed;
        if(now-opened>=16000&&title&&participants==wanted)state=Ready;
        return state;
    }
};

// The button driver owns an opted-in summary. Never let the road driver
// submit the same one-choice ballot while its text is still appearing.
inline bool summary_driver(const char *setting,int choices,const char *title){
    return setting && choices==1 && title && !std::strcmp(title,"MISSION SUMMARY");
}

enum class SplitExit { Off, Indoor, Sewer, Garage };
inline SplitExit split_exit(const char *value){
    if(enabled(value))return SplitExit::Indoor;
    if(value&&!std::strcmp(value,"sewer"))return SplitExit::Sewer;
    if(value&&!std::strcmp(value,"garage"))return SplitExit::Garage;
    return SplitExit::Off;
}
// Only the first question differs between the three native exit routes.
inline int exit_pick(SplitExit route,const char *title){
    if(route==SplitExit::Off||!title)return -1;
    if(!std::strcmp(title,"OH NO!"))return 1;
    if(route==SplitExit::Indoor)return !std::strcmp(title,"LEAVING")?1:-1;
    return !std::strcmp(title,"The Way Out")?(route==SplitExit::Sewer?0:1):-1;
}

struct Route {
    bool finished=false, picked=false, submitted=false;
    bool ready(bool shared_host,bool in_location,bool peer_ready,bool blocked){
        if(!shared_host){*this={};return false;}
        if(in_location)finished=true;
        return !finished && peer_ready && !blocked;
    }
    bool equipment(int screen,int parent)const{
        return picked && !submitted && screen==0x4d14fc && road_state(parent);
    }
};
}
