#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "party.h"
#include "mission_wire.h"
#include "vote.h"

namespace drnet {
constexpr uint32_t Magic = 0x4f325244;
constexpr uint16_t Version = 23;
constexpr const char *VersionText = "23";
constexpr size_t HeaderBytes = 32, UnreliableHeaderBytes = 36, FingerprintBytes = 32, MaxPacketBytes = 704;
// Closed set of fixed game records. No file, URL, path, script or blob message.
enum class Type : uint8_t { Challenge=1, Hello=2, Ready=3, Ping=4, Pong=5, Pick=6, SeatUpdate=7, Activity=8, Award=9, Collect=10, MissionFrame, MissionTiles, MissionActors, MissionInput, MissionEnd, Appearance, Resident, MenuCommand, MenuState, CrewEntry, VoteOpen, VoteText, VotePick, VoteMarks, VoteClose, LobbyRules, StatGain, LivingSeats, ReturnLobby, RoadPause, Recovery, VoteRoll, PlayerMotion, MissionTileCol, MissionActorRemovals };
enum class Phase { AwaitChallenge, AwaitHello, AwaitReady, Ready, Closed };
enum class UnreliableStatus : uint8_t { Accepted, Stale, Invalid };
struct Packet { Type type; uint32_t seq; uint8_t nonce[16]; const uint8_t *body; size_t size; bool unreliable=false; uint64_t useq=0; };
inline uint32_t rd32(const uint8_t *b){return uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;}
inline void wr32(uint8_t *b,uint32_t v){for(int i=0;i<4;i++)b[i]=uint8_t(v>>(i*8));}
inline uint64_t rd64(const uint8_t *b){return uint64_t(rd32(b))|(uint64_t(rd32(b+4))<<32);}
inline void wr64(uint8_t *b,uint64_t v){wr32(b,uint32_t(v));wr32(b+4,uint32_t(v>>32));}
namespace recovery_wire {
enum Record:uint8_t {Policy,Hold,Continue,Skip,Barrier,Applied,Run,SceneCheck,SceneOK,SceneMismatch};
inline bool valid(bool receiver_is_host,const uint8_t *body,size_t size){
    if(!body||size!=5)return false;
    auto op=body[0];auto value=rd32(body+1);
    if(receiver_is_host)return (op==Skip||op==Applied||op==SceneOK||op==SceneMismatch)&&value;
    if(op==Policy)return !value||(value>=120&&value<=300);
    if(op==Run)return true;
    return (op==Hold||op==Continue||op==Barrier||op==SceneCheck)&&value;
}
inline bool expired(uint64_t start,unsigned seconds,uint64_t now){
    return start&&seconds&&now>=start&&now-start>=uint64_t(seconds)*1000;
}
}
inline bool type_valid(Type t){return t>=Type::Challenge&&t<=Type::MissionActorRemovals;}
inline size_t body_bytes(Type t){
    switch(t){
    case Type::MissionActorRemovals:return sizeof(drmission::ActorRemovals);
    case Type::MissionTileCol:return sizeof(drmission::TileCol);
    case Type::PlayerMotion:return sizeof(drmission::PlayerMotion);
    case Type::MissionFrame:return sizeof(drmission::Frame);
    case Type::MissionTiles:return sizeof(drmission::TileRow);
    case Type::MissionActors:return sizeof(drmission::Actors);
    case Type::MissionInput:return sizeof(drmission::Input);
    case Type::MenuCommand:return sizeof(drmission::MenuCommand);
    case Type::MenuState:return sizeof(drmission::MenuState);
    case Type::MissionEnd:return 4;
    case Type::Appearance:return 1+sizeof(Character);
    case Type::Resident:return 10+sizeof(Character);
    case Type::VoteOpen:return sizeof(drvote::Open);
    case Type::VoteText:return sizeof(drvote::Text);
    case Type::VotePick:return sizeof(drvote::Pick);
    case Type::RoadPause:case Type::ReturnLobby:case Type::LivingSeats:return 1;
    case Type::Recovery:case Type::StatGain:return 5;
    case Type::VoteRoll:return sizeof(drvote::Roll);
    case Type::VoteClose:return 4;
    case Type::CrewEntry:return sizeof(drmission::CrewEntry);
    case Type::LobbyRules:return sizeof(drvote::Rules);
    case Type::VoteMarks:return sizeof(drvote::Marks);
    case Type::Pick:case Type::Collect:return sizeof(Character);case Type::SeatUpdate:return SeatBytes;case Type::Activity:return 1;case Type::Award:return 2;case Type::Ping:case Type::Pong:return 8;default:return FingerprintBytes;}
}
inline bool decode(const void *data,size_t bytes,Packet &out){
    if(!data||bytes<HeaderBytes||bytes>MaxPacketBytes)return false;
    auto b=static_cast<const uint8_t *>(data);
    if(rd32(b)!=Magic||b[4]!=Version||b[7]!=0)return false;
    Type t=Type(b[6]);if(!type_valid(t))return false;
    if(b[5]==1){
        if(t!=Type::PlayerMotion||bytes<UnreliableHeaderBytes)return false;
        size_t n=rd32(b+8);if(n!=bytes-UnreliableHeaderBytes||n!=body_bytes(t))return false;
        out={t,0,{},b+UnreliableHeaderBytes,n,true,rd64(b+12)};memcpy(out.nonce,b+20,16);
        return out.useq!=0;
    }
    if(b[5]!=0)return false;
    size_t n=rd32(b+8);if(n!=bytes-HeaderBytes)return false;
    if(n!=body_bytes(t))return false;
    out={t,rd32(b+12),{},b+HeaderBytes,n,false,0};memcpy(out.nonce,b+16,16);
    return out.seq!=0;
}
inline size_t encode(uint8_t *dst,Type type,uint32_t seq,const uint8_t nonce[16],const void *body,size_t size){
    if(!dst||!nonce||!body||!seq||!type_valid(type)||size>((MaxPacketBytes-HeaderBytes)))return 0;
    if(size!=body_bytes(type))return 0;
    memset(dst,0,HeaderBytes);wr32(dst,Magic);dst[4]=Version;dst[6]=uint8_t(type);
    wr32(dst+8,uint32_t(size));wr32(dst+12,seq);memcpy(dst+16,nonce,16);memcpy(dst+32,body,size);return HeaderBytes+size;
}
inline size_t encode_unreliable(uint8_t *dst,Type type,uint64_t useq,const uint8_t domain_nonce[16],const void *body,size_t size){
    if(!dst||!domain_nonce||!body||!useq||type!=Type::PlayerMotion||size>((MaxPacketBytes-UnreliableHeaderBytes)))return 0;
    if(size!=body_bytes(type))return 0;
    memset(dst,0,UnreliableHeaderBytes);wr32(dst,Magic);dst[4]=Version;dst[5]=1;dst[6]=uint8_t(type);
    wr32(dst+8,uint32_t(size));wr64(dst+12,useq);memcpy(dst+20,domain_nonce,16);memcpy(dst+UnreliableHeaderBytes,body,size);
    return UnreliableHeaderBytes+size;
}
struct Session {
    bool host=false;Phase phase=Phase::Closed;uint32_t tx=0,rx=0;uint64_t utx=0,urx=0;uint8_t nonce[16]={};
    uint8_t fingerprint[FingerprintBytes]={};
    static void derive_unreliable_nonce(const uint8_t base[16],bool host_to_guest,uint8_t out[16]){
        static constexpr uint8_t H2G[16]={0x55,0x4d,0x48,0x32,0x47,0xa5,0x5a,0xc3,0x3c,0x96,0x69,0x0f,0xf0,0x1e,0xe1,0x7b};
        static constexpr uint8_t G2H[16]={0x55,0x4d,0x47,0x32,0x48,0x5a,0xa5,0x3c,0xc3,0x69,0x96,0xf0,0x0f,0xe1,0x1e,0x84};
        const uint8_t *mask=host_to_guest?H2G:G2H;
        for(int i=0;i<16;i++)out[i]=uint8_t(base[i]^mask[i]);
    }
    void begin(bool is_host,const uint8_t fp[32],const uint8_t seed[16]){
        host=is_host;phase=host?Phase::AwaitHello:Phase::AwaitChallenge;tx=rx=0;utx=urx=0;
        memcpy(fingerprint,fp,32);memset(nonce,0,16);if(host)memcpy(nonce,seed,16);
    }
    UnreliableStatus accept_unreliable(const Packet &p){
        if(!p.unreliable||phase!=Phase::Ready||host||p.type!=Type::PlayerMotion||!p.useq||urx==UINT64_MAX)
            return UnreliableStatus::Invalid;
        uint8_t expected[16];derive_unreliable_nonce(nonce,true,expected);
        if(memcmp(p.nonce,expected,16))return UnreliableStatus::Invalid;
        if(p.useq<=urx)return UnreliableStatus::Stale;
        urx=p.useq;return UnreliableStatus::Accepted;
    }
    // Called only after the Steam transport has authenticated and authorized
    // its peer. No SteamID, player slot, command or path is accepted in packets.
    bool accept(const Packet &p){
        if(p.unreliable)return accept_unreliable(p)==UnreliableStatus::Accepted;
        if(p.type==Type::Recovery&&!recovery_wire::valid(host,p.body,p.size))return false;
        if(phase==Phase::Closed||rx==UINT32_MAX||p.seq!=rx+1)return false;
        if(phase==Phase::AwaitChallenge){
            if(p.type!=Type::Challenge||memcmp(p.body,fingerprint,32))return false;
            uint8_t bits=0;for(uint8_t v:p.nonce)bits|=v;if(!bits)return false;
            memcpy(nonce,p.nonce,16);phase=Phase::AwaitReady;
        }else{
            if(memcmp(p.nonce,nonce,16))return false;
            if(phase==Phase::AwaitHello){
                if(p.type!=Type::Hello||memcmp(p.body,fingerprint,32))return false;
                phase=Phase::Ready;
            }else if(phase==Phase::AwaitReady){
                if(p.type!=Type::Ready||memcmp(p.body,fingerprint,32))return false;
                phase=Phase::Ready;
            }else if(p.type!=Type::Ping&&p.type!=Type::Pong&&p.type!=Type::Recovery&&p.type!=Type::RoadPause){
                if(host ? (p.type!=Type::Pick&&p.type!=Type::MissionInput&&p.type!=Type::VotePick&&p.type!=Type::MenuCommand&&p.type!=Type::ReturnLobby) :
                   (p.type!=Type::SeatUpdate&&p.type!=Type::Activity&&p.type!=Type::Award&&p.type!=Type::Collect&&
                    p.type!=Type::MissionActorRemovals&&p.type!=Type::MissionTileCol&&p.type!=Type::MissionFrame&&p.type!=Type::MissionTiles&&p.type!=Type::MissionActors&&p.type!=Type::MissionEnd&&
                    p.type!=Type::Appearance&&p.type!=Type::Resident&&p.type!=Type::CrewEntry&&p.type!=Type::VoteOpen&&p.type!=Type::VoteText&&p.type!=Type::MenuState&&p.type!=Type::VoteRoll&&p.type!=Type::VoteMarks&&p.type!=Type::VoteClose&&p.type!=Type::LobbyRules&&p.type!=Type::StatGain&&p.type!=Type::LivingSeats))return false;
            }
        }
        rx=p.seq;return true;
    }
};
inline bool individual_steam_id(uint64_t id){
    return uint32_t(id)!=0 && (id>>56)==1 && ((id>>52)&15)==1 && ((id>>32)&0xfffff)==1;
}
struct Access {
    uint64_t ids[16]={};size_t count=0;
    bool contains(uint64_t id)const{for(size_t i=0;i<count;i++)if(ids[i]==id)return true;return false;}
    bool parse(const char *text){
        Access draft;
        if(!draft.parse_impl(text)){count=0;return false;}
        *this=draft;return true;
    }
private:
    bool parse_impl(const char *text){
        count=0;if(!text)return false;const char *p=text;
        while(*p){
            while(*p==' '||*p=='\t')p++;if(!*p)break;
            uint64_t v=0;size_t digits=0;
            while(*p>='0'&&*p<='9'){
                uint32_t d=uint32_t(*p++-'0');if(v>(UINT64_MAX-d)/10)return false;v=v*10+d;digits++;
            }
            if(!digits||!individual_steam_id(v)||contains(v)||count==16)return false;
            ids[count++]=v;while(*p==' '||*p=='\t')p++;
            if(*p&&*p!=',')return false;if(*p==','){p++;while(*p==' '||*p=='\t')p++;if(!*p)return false;}
        }
        return true;
    }
};
inline bool authorized(const Access &a,uint64_t self,uint64_t peer,bool authenticated,bool member,bool friend_peer){
    return authenticated&&individual_steam_id(peer)&&peer!=self&&member&&friend_peer&&a.contains(peer);
}
enum class RateResult : uint8_t { Accept, Drop, Kick };
struct Rate {
    static constexpr uint32_t Capacity=180, RefillMs=15; // ~66.7 pkt/s sustained (>2x legit ~30/s), 180-token (6s) lag-clump burst.
    uint64_t at=0,flood_since=0;
    uint32_t tokens=Capacity,dropped=0,control_excess=0;
    RateResult check(Type type,uint64_t now){
        if(now<at)return RateResult::Kick;
        if(!at)at=now;
        const uint64_t add=(now-at)/RefillMs;
        if(add){
            const uint64_t total=uint64_t(tokens)+add;
            tokens=total>Capacity?Capacity:uint32_t(total);
            at+=add*RefillMs;
            if(tokens>=30){flood_since=0;dropped=0;control_excess=0;}
        }
        if(tokens){tokens--;return RateResult::Accept;}
        if(!flood_since)flood_since=now;
        ++dropped;
        if(type!=Type::MissionInput)++control_excess;
        if(now-flood_since>=3000||dropped>400||control_excess>32)
            return RateResult::Kick;
        return type==Type::MissionInput?RateResult::Drop:RateResult::Accept;
    }
    RateResult check_malformed_unreliable(uint64_t now){
        if(now<at)return RateResult::Kick;
        if(!flood_since)flood_since=now;
        ++dropped;++control_excess;
        if(now-flood_since>=3000||control_excess>32)return RateResult::Kick;
        return RateResult::Drop;
    }
    bool take(uint64_t now){return check(Type::MissionInput,now)==RateResult::Accept;}
};
}
