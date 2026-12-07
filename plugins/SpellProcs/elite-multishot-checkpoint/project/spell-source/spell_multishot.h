#pragma once
#include "elite_multishot.h"
// Native93847 CreateMissileEx: flags+0, owner+8, origin+10, target+18,
// missile+20, spawnXY+24/+28, aimXY+2c/+30, skill+3c, level+40.
// Proven from the supplied paged native code capture. A stack-local copy
// goes to the original constructor, preserving velocity/damage/skill state.
namespace Multishot {
inline bool Position(void* unit,int32_t& x,int32_t& y) noexcept {
 uintptr_t path=0;uint16_t a=0,b=0;
 if(!SP::Read(unit,0x38,path)||!path||!SP::Read(reinterpret_cast<void*>(path),2,a)||!SP::Read(reinterpret_cast<void*>(path),6,b))return false;
 x=a;y=b;return x>0&&y>0;
}
inline bool Allowed(int32_t skill,int32_t missile) noexcept {
 switch(skill){
 case 36:return missile==58;case 39:return missile==59;case 45:return missile==91;
 case 47:return missile==62;case 55:return missile==96;case 84:return missile==192;
 case 101:return missile==55||missile==755;case 245:return missile==478;case 395:return missile==697;
 default:return false;
 }
}
struct Plan {
 alignas(16) uint8_t saved[0xa0]={};bool enabled=false;uint32_t reason=1,ownerType=99,ownerClass=0;int32_t obsSkill=-1,obsMissile=-1,obsLevel=0;int32_t x=0,y=0,dx=0,dy=0;
 explicit Plan(void* params) noexcept {
  SP::PreserveError preserve;
  for(auto* scope=SP::Current();scope;scope=scope->previous)if(scope->tripled)return;
  if(!params||!SP::Readable(reinterpret_cast<uintptr_t>(params),sizeof(saved)))return;
  memcpy(saved,params,sizeof(saved));void* owner=nullptr;void* origin=nullptr;void* target=nullptr;uint32_t flags=0;int32_t sid=0,mid=0,level=0,ax=0,ay=0;
  memcpy(&owner,saved+8,8);memcpy(&origin,saved+0x10,8);memcpy(&target,saved+0x18,8);memcpy(&flags,saved,4);memcpy(&sid,saved+0x3c,4);memcpy(&level,saved+0x40,4);memcpy(&mid,saved+0x20,4);
  obsSkill=sid;obsMissile=mid;obsLevel=level;
  // Observe a mismatched projectile for known skills without scanning all missiles.
  switch(sid){case 36:case 39:case 45:case 47:case 55:case 84:case 101:case 245:case 395:break;default:
   // Diagnostic only: record unlisted missiles from a verified elite cast scope.
   for(auto* scope=SP::Current();scope;scope=scope->previous)if(scope->traceOwner&&scope->traceOwner==owner){ownerType=1;ownerClass=scope->traceClass;break;}
   reason=2;return;}
  uint32_t type=99,classId=0;
  const bool readOwner=SP::Read(owner,0,type)&&SP::Read(owner,4,classId);ownerType=type;ownerClass=classId;
  if(level<1||level>255||!Allowed(sid,mid)){reason=2;return;}
  const bool elite=readOwner&&EliteMultishot::Eligible(type,classId);
  const bool player=SP::Player(owner)&&EndgameSets::getStat&&EndgameSets::getStat(owner,459,0)>0;
  if(!elite&&!player){reason=3;return;}
  // Descendants of missiles are never new roots. Hit clouds/trails/explosions
  // also fail the exact skill/missile pair whitelist above.
  if(origin){uint32_t type=99;if(!SP::Read(origin,0,type)||type==3){reason=4;return;}}
  if(flags&1){memcpy(&x,saved+0x24,4);memcpy(&y,saved+0x28,4);}else if(!Position(origin?origin:owner,x,y)){reason=5;return;}
  memcpy(&ax,saved+0x2c,4);memcpy(&ay,saved+0x30,4);
  if(target&&target!=owner){if(!Position(target,ax,ay)){reason=6;return;}dx=ax-x;dy=ay-y;}
  else if(flags&2){dx=ax;dy=ay;}
  else if(flags&0x20){dx=ax-x;dy=ay-y;}
  else {reason=7;return;}
  if(x<1||x>65535||y<1||y>65535||dx<-65535||dx>65535||dy<-65535||dy>65535||(!dx&&!dy)){reason=8;return;}
  enabled=true;reason=0;
 }
 bool Side(uint8_t* out,int side) const noexcept {
  if(!enabled)return false;memcpy(out,saved,sizeof(saved));
  // Keep existing player and verified Bone Spear spread. Trial wider
  // elite single-projectile spread to distinguish overlapping visuals.
  const bool wider=EliteMultishot::Eligible(ownerType,ownerClass)&&obsSkill!=84;
  const int scaleAngle=wider?2:5;
  int32_t a=scaleAngle*dx-side*dy,b=scaleAngle*dy+side*dx;
  int32_t aa=a<0?-a:a,bb=b<0?-b:b,scale=aa>bb?aa:bb;if(!scale)return false;
  a=static_cast<int32_t>((static_cast<int64_t>(a)*64)/scale);b=static_cast<int32_t>((static_cast<int64_t>(b)*64)/scale);
  uint32_t flags=0;memcpy(&flags,out,4);flags=(flags|3u)&~0x20u;
  void* target=nullptr;memcpy(out,&flags,4);memcpy(out+0x18,&target,8);memcpy(out+0x24,&x,4);memcpy(out+0x28,&y,4);memcpy(out+0x2c,&a,4);memcpy(out+0x30,&b,4);
  return true;
 }
};
}
