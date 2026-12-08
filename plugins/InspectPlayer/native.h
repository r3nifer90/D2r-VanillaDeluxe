#pragma once
#include <cstdint>
#include <cstring>
#ifndef _WIN32
extern "C" int ReadProcessMemory(void*,const void*,void*,size_t,size_t*);
#endif
namespace native {
using Ptr=uintptr_t;
static Ptr base;
struct Unit {unsigned type,row,id,mode;};
struct Target {Ptr ptr;Unit unit;};
struct Point {float x,y;};
inline bool bytes(Ptr p,void* out,size_t n){
 size_t done=0;
 return p>=65536 && p<0x800000000000ULL-n && ReadProcessMemory((void*)(intptr_t)-1,(const void*)p,out,n,&done)&&done==n;
}
template<class T> bool read(Ptr p,T& out){return bytes(p,&out,sizeof out);}
template<class Fn> Fn fn(unsigned rva){return reinterpret_cast<Fn>(base+rva);}
inline bool compatible(){
 struct Signature{unsigned rva;unsigned char value[8];};
 static constexpr Signature signatures[]={
{0xce500,{0x48,0x63,0xc1,0x48,0x8d,0x0d,0x96,0xc8}},
{0xce508,{0x95,0x02,0x0f,0xb6,0x04,0x08,0xc3,0xcc}},
{0x7e65a0,{0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x65, 0x48}},
{0x7e7ce0,{0x40, 0x53, 0x57, 0x48, 0x81, 0xec, 0x98, 0x0}},
{0x2bd480,{0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41}},
{0x12063c0,{0x48, 0x83, 0xec, 0x28, 0x65, 0x48, 0x8b, 0x4}},
{0x9a480,{0x48, 0x89, 0x5c, 0x24, 0x8, 0x57, 0x48, 0x83}},
{0x8b2d0,{0x8b, 0x5, 0x2e, 0x84, 0x99, 0x2, 0xc3, 0xcc}},
{0x427ae0,{0x80, 0x3d, 0x59, 0xef, 0x67, 0x2, 0x0, 0x74}},
 };
 for(auto& sig:signatures){unsigned char v[8];if(!bytes(base+sig.rva,v,8)||memcmp(v,sig.value,8))return false;}return true;
}
inline Ptr viewer(){
 unsigned index=fn<unsigned(*)()>(0x8b2d0)();
 return index<8?fn<Ptr(*)(unsigned)>(0x9a480)(index):0;
}
inline bool eligible(const Target& t,Ptr local){
 return t.ptr && t.ptr!=local && ((t.unit.type==0)||(t.unit.type==1&&(t.unit.row==417||t.unit.row==418||t.unit.row==357)));
}
template<class F> void chain(unsigned type,unsigned bucket,Ptr p,F test){
 for(unsigned steps=0;p&&steps<128;++steps){
  Target t{p,{}};if(!read(p,t.unit)||t.unit.type!=type||(t.unit.id&127)!=bucket||test(t))break;
  Ptr next{};if(!read(p+0x158,next)||next==p)break;p=next;
 }
}
template<class F> void visit(unsigned type,unsigned bucket,F test){
 Ptr p{};if(read(base+0x2a23910+type*1024+8*bucket,p))chain(type,bucket,p,test);
}
template<class F> void allies(Ptr local,F callback){
 Ptr heads[2][128];
 if(!read(base+0x2a23910,heads))return;
 for(unsigned type=0;type<2;++type)for(unsigned b=0;b<128;++b)
  if(heads[type][b])chain(type,b,heads[type][b],[&](Target t){if(eligible(t,local))callback(t);return false;});
}
inline Target find(unsigned type,unsigned id){
 Target result{};visit(type,id&127,[&](Target t){if(t.unit.id!=id)return false;result=t;return true;});return result;
}
inline bool world(void* renderer,Point screen,Point& result){
 uint64_t packed;memcpy(&packed,&screen,8);
 return fn<bool(*)(void*,float*,float*,uint64_t)>(0x7e7ce0)(renderer,&result.x,&result.y,packed);
}
inline Target select(Ptr local,Point mouse,float w,float h){
 struct Hover{uint8_t active,locked,pad[2];unsigned type,id,extra;} hover{};
 if(read(base+0x2a41630,hover)&&hover.active&&hover.type<=1){
  auto target=find(hover.type,hover.id);if(eligible(target,local))return target;
 }
 auto renderer=fn<void*(*)()>(0x7e65a0)();Point center{w/2,h/2},o{},x{},y{};
 if(!renderer||!world(renderer,center,o)||!world(renderer,{center.x+64,center.y},x)||!world(renderer,{center.x,center.y+64},y))return {};
 x={x.x-o.x,x.y-o.y};y={y.x-o.x,y.y-o.y};
 float det=x.x*y.y-x.y*y.x;if(!(det>0.00001f||det<-0.00001f))return {};
 float best=2.f;Target result{};const float scale=h/1080.f;
 allies(local,[&](Target t){
  Ptr path{};unsigned pos[2];if(!read(t.ptr+0x38,path)||!read(path,pos))return;
  Point d{pos[0]/65536.f-o.x,pos[1]/65536.f-o.y};
  float dx=(center.x+64*(d.x*y.y-d.y*y.x)/det-mouse.x)/(36*scale);
  float dy=(center.y+64*(x.x*d.y-x.y*d.x)/det-36*scale-mouse.y)/(54*scale);
  float score=dx*dx+dy*dy;if(score<=1&&score<best){result=t;best=score;}
 });return result;
}
constexpr unsigned slotCount=10,capacity=32768;
struct Item {char text[capacity];unsigned baseRowPlusOne;};
struct Gear {Item slot[slotCount];};
inline void describe(Ptr local,Ptr item,Item& result){
 struct String{char* text;uint64_t count,capacity;char small[16];} s{};
 struct Option{uint64_t value;uint8_t has;uint8_t pad[7];} extra{};
 using Build=String*(*)(String*,Ptr,Ptr,Ptr,int,uint8_t,uint8_t,void*,Option*);
 fn<Build>(0x2bd480)(&s,local,local,item,0,1,0,nullptr,&extra);
 if(s.count&&s.count<capacity&&bytes((Ptr)s.text,result.text,s.count))result.text[s.count]=0;
 if(s.text&&!(s.capacity>>63)){
  void* a=fn<void*(*)()>(0x12063c0)();auto table=*reinterpret_cast<void(***)(void*,void*)>(a);table[4](a,s.text);
 }
}
inline bool capture(Ptr local,Ptr unit,Gear& out){
 for(auto& item:out.slot){item.text[0]=0;item.baseRowPlusOne=0;}
 struct Header{unsigned signature,pad;Ptr owner,first,last;};
 Ptr inv{};Header h{};if(!read(unit+0x90,inv)||!read(inv,h)||h.signature!=0x1020304||h.owner!=unit)return false;
 Ptr p=h.first;
 for(unsigned n=0;p&&n<1024;++n){
  Unit u{};Ptr data{},parent{},next{};uint8_t slot{};
  if(!read(p,u)||u.type!=4||!read(p+16,data)||!read(data+0xa0,parent)||parent!=inv||!read(data+0x54,slot)||!read(data+0xb0,next))return false;
  if(u.mode==1&&slot>=1&&slot<=slotCount){auto& item=out.slot[slot-1];item.baseRowPlusOne=u.row+1;describe(local,p,item);}
  if(p==h.last)return true;if(p==next)return false;p=next;
 }return !p;
}
}
