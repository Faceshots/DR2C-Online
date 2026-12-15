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
