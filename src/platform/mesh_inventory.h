#pragma once
#include <vector>
namespace island::inventory {
inline bool requested,ids,omit,profilePasses;
inline unsigned current;
inline bool hideTraffic=false;
// Diagnostic signatures observed on the LA Overpass02 route only.
// Match both opaque and translucent sublists by first material and length.
inline bool vehicle(unsigned material, unsigned n, bool late){
    switch(material){
    case 3375519124u: return n==22 && late==0;
    case 1765667807u: return n==37 && late==0;
    case 377111085u: return n==35 && late==0;
    case 3872687683u: return n==11 && late==1;
    case 4094889396u: return n==32 && late==0;
    case 1082676913u: return n==31 && late==0;
    case 1754388173u: return n==26 && late==0;
    case 1082244607u: return n==23 && late==0;
    case 1318143020u: return n==10 && late==1;
    case 3430870680u: return n==6 && late==1;
    case 3816664852u: return n==8 && late==1;
    case 242093974u: return n==8 && late==1;
    case 2165442945u: return n==16 && late==1;
    case 2694784256u: return n==7 && late==0;
    case 3744035387u: return n==14 && late==1;
    case 509251782u: return n==12 && late==1;
    case 2210014961u: return n==6 && late==0;
    case 357730077u: return n==11 && late==1;
    case 488674499u: return n==10 && late==1;
    case 2205500180u: return n==3 && late==0;
    case 983198026u: return n==9 && late==1;
    case 3728598781u: return n==8 && late==1;
    case 2416613941u: return n==3 && late==0;
    default: return false;
    }
}
inline bool traceRoute=false;
inline unsigned traceLeg=0;
inline unsigned staticLimit;
struct Item {unsigned draws{},missing{},pixels{};bool queued{};};
inline std::vector<Item> items;
void start(unsigned n);
void tag();
void read();
}
