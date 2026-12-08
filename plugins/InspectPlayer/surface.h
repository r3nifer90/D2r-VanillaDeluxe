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
#ifndef _WIN32
using HDC=void*; using HGDIOBJ=void*; using HBRUSH=void*; using COLORREF=unsigned;
struct SIZE {int cx,cy;};
extern "C" HDC GetDC(Window),CreateCompatibleDC(HDC);
extern "C" int ReleaseDC(Window,HDC),DeleteDC(HDC),DeleteObject(HGDIOBJ),SetBkMode(HDC,int);
extern "C" HGDIOBJ CreateCompatibleBitmap(HDC,int,int),SelectObject(HDC,HGDIOBJ),GetStockObject(int);
extern "C" unsigned SetDCBrushColor(HDC,unsigned),SetTextColor(HDC,unsigned);
extern "C" int FillRect(HDC,const WinRect*,HBRUSH),TextOutW(HDC,int,int,const uint16_t*,int);
extern "C" HGDIOBJ CreateFontA(int,int,int,int,int,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,const char*);
extern "C" int UpdateLayeredWindow(Window,HDC,const WinPoint*,const SIZE*,HDC,const WinPoint*,unsigned,void*,unsigned);
#endif
#ifndef _WIN32
extern "C" int StretchDIBits(HDC,int,int,int,int,int,int,int,int,const void*,const void*,unsigned,unsigned);
#endif
namespace surface {
struct Paint {int x,y,w,h;unsigned rgb,n;char text[768];};
static Paint ops[256];static unsigned count;static int left,top,right,bottom;
static Window window;static bool collecting;
inline void begin(){collecting=true;count=0;left=top=100000;right=bottom=0;}
inline unsigned rgb(D2RL::Overlay::Color c){return unsigned(c.red*255)|(unsigned(c.green*255)<<8)|(unsigned(c.blue*255)<<16);}
inline Paint* reserve(int x,int y,int w,int h,unsigned color){
 if(count==256||w<=0||h<=0)return nullptr;
 auto& op=ops[count++];op.x=x;op.y=y;op.w=w;op.h=h;op.rgb=color;op.n=0;
 if(x<left)left=x;if(y<top)top=y;if(x+w>right)right=x+w;if(y+h>bottom)bottom=y+h;
 return &op;
}
inline void add(float x,float y,const char* s,unsigned n,float size,D2RL::Overlay::Color c){
 if(!n)return;auto op=reserve(int(x),int(y),int(size*.82f*n)+4,int(size),rgb(c));if(!op)return;
 op->n=n<sizeof(op->text)?n:sizeof(op->text)-1;memcpy(op->text,s,op->n);
}
inline void picture(int x,int y,int w,int h,unsigned slot){auto p=reserve(x,y,w,h,slot);if(p)p->n=~0u;}
inline void hide(){if(window)ShowWindow(window,0);}
inline bool finish(Window parent,int width,int height){
 collecting=false;if(!parent||!count){hide();return true;}
 if(right>width)right=width;if(bottom>height)bottom=height;
 SIZE sz{right-left,bottom-top};if(sz.cx<=0||sz.cy<=0){hide();return false;}
 if(!window)window=CreateWindowExA(0x80000|0x08000000|0x80|0x20,"STATIC","",0x80000000u|0x08000000u,0,0,0,0,parent,nullptr,nullptr,nullptr);
 WinPoint dest{left,top},src{};if(!window||!ClientToScreen(parent,&dest)){hide();return false;}
 auto screen=GetDC(nullptr);auto dc=CreateCompatibleDC(screen);auto bm=CreateCompatibleBitmap(screen,sz.cx,sz.cy);
 bool drawn=false;
 if(dc&&bm){
 auto old=SelectObject(dc,bm);auto brush=(HBRUSH)GetStockObject(18);WinRect area{0,0,sz.cx,sz.cy};
 constexpr unsigned key=0xff00ff;SetDCBrushColor(dc,key);FillRect(dc,&area,brush);SetBkMode(dc,1);
 for(unsigned i=0;i<count;++i){auto& p=ops[i];int x=p.x-left,y=p.y-top;
  if(p.n==~0u){auto& pic=icons::image[p.rgb];
#ifdef _WIN32
   BITMAPINFO dib{};auto& hdr=dib.bmiHeader;hdr.biSize=40;hdr.biWidth=pic.w;hdr.biHeight=-int(pic.h);hdr.biPlanes=1;hdr.biBitCount=32;
#else
   unsigned dib[11]={40,pic.w,0u-pic.h,0x200001};
#endif
   StretchDIBits(dc,x,y,p.w,p.h,0,0,pic.w,pic.h,pic.pixel,&dib,0,0xcc0020);continue;
  }
  if(!p.n){WinRect rect{x,y,x+p.w,y+p.h};SetDCBrushColor(dc,p.rgb);FillRect(dc,&rect,brush);continue;}
#ifdef _WIN32
  wchar_t wide[768];
#else
  uint16_t wide[768];
#endif
  int n=MultiByteToWideChar(65001,0,p.text,p.n,wide,768);
  auto font=CreateFontA(-p.h,0,0,0,500,0,0,0,1,0,0,4,0,"Georgia");
  auto prev=font?SelectObject(dc,font):nullptr;SetTextColor(dc,p.rgb);TextOutW(dc,x,y,wide,n);
  if(font){SelectObject(dc,prev);DeleteObject(font);}
 }
 if(UpdateLayeredWindow(window,screen,&dest,&sz,dc,&src,key,nullptr,1)){
  drawn=SetWindowPos(window,(Window)(intptr_t)-1,0,0,0,0,0x53)!=0;
 }
 if(!drawn)hide();
 SelectObject(dc,old);
 }
 if(bm)DeleteObject(bm);if(dc)DeleteDC(dc);if(screen)ReleaseDC(nullptr,screen);return drawn;
}
inline void close(){hide();if(window)PostMessageA(window,0x10,0,0);window={};}
}
