#pragma once
// An owned, non-activating Windows surface; all windows use the system STATIC class.
// No window procedure in the DLL is retained by Windows after unload.
#ifdef _WIN32
using Window=HWND;
#else
using Window=void*;
extern "C" Window CreateWindowExA(unsigned,const char*,const char*,unsigned,int,int,int,int,Window,void*,void*,void*);
extern "C" int SetLayeredWindowAttributes(Window,unsigned,unsigned char,unsigned);
extern "C" int SetWindowPos(Window,Window,int,int,int,int,unsigned),ShowWindow(Window,int),ClientToScreen(Window,WinPoint*),SetWindowTextW(Window,const uint16_t*);
extern "C" int MultiByteToWideChar(unsigned,unsigned,const char*,int,uint16_t*,int);
extern "C" int PostMessageA(Window,unsigned,uintptr_t,intptr_t);
extern "C" int CreateTimerQueueTimer(void**,void*,void(*)(void*,unsigned char),void*,unsigned,unsigned,unsigned);
extern "C" int DeleteTimerQueueTimer(void*,void*,void*);
#endif
namespace surface {
struct Text {int x,y,w,h;char value[768];unsigned n;};
constexpr unsigned limit=156;
static Text labels[limit];static unsigned count,oldCount;
static Window window,children[limit];
static int left,top,right,bottom;
static bool collecting;
inline void begin(){collecting=true;count=0;left=top=100000;right=bottom=0;}
inline void bounds(int x,int y,int w,int h){
 if(x<left)left=x;if(y<top)top=y;if(x+w>right)right=x+w;if(y+h>bottom)bottom=y+h;
}
inline void add(float x,float y,const char* s,unsigned n,float size){
 if(!n||count==limit)return;
 auto& t=labels[count++];t.x=int(x);t.y=int(y);t.n=n<sizeof(t.value)?n:sizeof(t.value)-1;
 memcpy(t.value,s,t.n);t.value[t.n]=0;t.w=int(size*.78f*t.n)+15;t.h=int(size*1.35f)+3;
 bounds(t.x,t.y,t.w,t.h);
}
inline void hide(){if(window)ShowWindow(window,0);}
inline void finish(Window parent,int width,int height){
 collecting=false;if(!parent||!count){hide();return;}
 if(right>width)right=width;if(bottom>height)bottom=height;
 if(right<=left||bottom<=top){hide();return;}
 if(!window){window=CreateWindowExA(0x80000|0x08000000|0x80|0x20,"STATIC","",0x80000000u|0x08000000u|4,0,0,0,0,parent,nullptr,nullptr,nullptr);
 if(window)SetLayeredWindowAttributes(window,0,255,2);}
 if(!window)return;
 WinPoint origin{left,top};if(!ClientToScreen(parent,&origin)){hide();return;}
 SetWindowPos(window,(Window)(intptr_t)-1,origin.x,origin.y,right-left,bottom-top,0x10|0x40);
 for(unsigned i=0;i<count;++i){
  auto& t=labels[i];auto& child=children[i];
  if(!child)child=CreateWindowExA(0,"STATIC","",0x40000000u|0x08000000u|0x80|0xC,0,0,0,0,window,nullptr,nullptr,nullptr);
  if(!child)continue;
#ifdef _WIN32
  wchar_t wide[769];
#else
  uint16_t wide[769];
#endif
  int n=MultiByteToWideChar(65001,0,t.value,t.n,wide,768);wide[n]=0;
  SetWindowTextW(child,wide);SetWindowPos(child,nullptr,t.x-left,t.y-top,t.w,t.h,0x4|0x10|0x40);
 }
 for(unsigned i=count;i<oldCount;++i)if(children[i])ShowWindow(children[i],0);
 oldCount=count;
}
inline void close(){hide();if(window)PostMessageA(window,0x10,0,0);window={};oldCount=0;memset(children,0,sizeof children);}
}
