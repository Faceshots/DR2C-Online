#pragma once
#include <stdint.h>
#include <string.h>
namespace drvote {
constexpr int DefaultSeconds=15;
enum Mode:uint8_t {Timed,Host,First};
struct Ballot {
    uint32_t id=0;uint64_t deadline=0;uint8_t count=0,members=0,mode=Timed;
    int8_t picks[4]{-1,-1,-1,-1};int first=-1,first_seat=-1;
    bool pick(int seat,unsigned choice){
        if(seat<0||seat>=4||!(members&(1<<seat))||choice>=count||(mode==Host&&seat!=0))return false;
        picks[seat]=choice;if(first<0){first=choice;first_seat=seat;}return true;
    }
    int result(uint64_t now)const{
        if(!members)return 0;
        if(mode==Host)return (members&1)?picks[0]:-1;
        if(mode==First){
            if(first_seat>=0&&(members&(1<<first_seat)))return first;
            for(int i=0;i<4;i++)if((members&(1<<i))&&picks[i]>=0)return picks[i];
            return -1;
        }
        int tally[8]{};
        for(int i=0;i<4;i++)if(members&(1<<i)){
            if(picks[i]<0){if(now<deadline)return -1;}
            else ++tally[picks[i]];
        }
        if(now<deadline){
            int voters=0;
            for(int i=0;i<4;i++)if(members&(1<<i))++voters;
            for(int i=0;i<count;i++)if(tally[i]==voters)return i;
            return -1;
        }
        int best=(members&1)&&picks[0]>=0?picks[0]:0;
        for(int i=0;i<count;i++)if(tally[i]>tally[best])best=i;
        return best;
    }
};
#pragma pack(push,1)
// Only settings that govern shared gameplay belong in this record.
constexpr unsigned MaxFeatureRules=16;
struct Rules {
    uint8_t mode,seconds,flags,car,season;
    uint8_t count=0;
    int16_t values[MaxFeatureRules]{};
    bool matches(unsigned expected,const int *low,const int *high) const {
        if(count!=expected||count>MaxFeatureRules)return false;
        for(unsigned i=0;i<count;i++)if(values[i]<low[i]||values[i]>high[i])return false;
        for(unsigned i=count;i<MaxFeatureRules;i++)if(values[i])return false;
        return true;
    }
    bool valid() const {
        return count<=MaxFeatureRules && mode<=First && seconds>=5 && seconds<=60 && flags<64 && car>=1 && car<=30 && season<=6;
    }
};
static_assert(sizeof(Rules)==6+2*MaxFeatureRules);
struct Open {uint32_t id;uint8_t count,mode,seconds,lines,members;char title[40];};
struct Text {uint32_t id;uint8_t index;char text[200];};
struct Pick {uint32_t id;uint8_t choice;};
struct Marks {uint32_t id;int8_t picks[4];};
#pragma pack(pop)
template<unsigned N> inline bool plain(const char (&s)[N]){
    bool end=false;
    for(auto c:s){if(!c){end=true;continue;}if(end||(c!='\n'&&(c<32||c>126)))return false;}
    return end;
}
}
