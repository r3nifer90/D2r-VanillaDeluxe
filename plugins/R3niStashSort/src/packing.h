#pragma once
#include <cstdint>
namespace Packing {
constexpr int MaxItems=256, MaxSide=16;
struct Item {uint64_t id; int w,h,x,y;};
struct Position {int x,y;};
struct Score {int freeRectangle; int moment; int extent;};
struct Plan {Position positions[MaxItems]; Score score; bool valid;};
struct Grid {
    uint32_t rows[MaxSide]{}; int w,h;
    bool fits(int x,int y,int iw,int ih) const noexcept {
        if(x<0||y<0||iw<1||ih<1||x+iw>w||y+ih>h)return false;
        const uint32_t mask=((1u<<iw)-1)<<x;
        for(int j=y;j<y+ih;++j)if(rows[j]&mask)return false;
        return true;
    }
    void put(int x,int y,int iw,int ih) noexcept {
        const uint32_t mask=((1u<<iw)-1)<<x;
        for(int j=y;j<y+ih;++j)rows[j]|=mask;
    }
};
inline bool better(Score a,Score b) noexcept {
    if(a.freeRectangle!=b.freeRectangle)return a.freeRectangle>b.freeRectangle;
    if(a.moment!=b.moment)return a.moment<b.moment;
    return a.extent<b.extent;
}
inline Score score(const Item* items,const Position* p,int n,int w,int h) noexcept {
    Grid g{};g.w=w;g.h=h;int moment=0,bottom=0,right=0;
    for(int i=0;i<n;++i){g.put(p[i].x,p[i].y,items[i].w,items[i].h);
        moment+=(p[i].y*w+p[i].x)*items[i].w*items[i].h;
        if(p[i].y+items[i].h>bottom)bottom=p[i].y+items[i].h;
        if(p[i].x+items[i].w>right)right=p[i].x+items[i].w;
    }
    int largest=0;
    for(int top=0;top<h;++top){uint32_t occupied=0;
        for(int b=top;b<h;++b){occupied|=g.rows[b];int run=0;
            for(int x=0;x<w;++x){run=(occupied&(1u<<x))?0:run+1;int area=run*(b-top+1);if(area>largest)largest=area;}
        }
    }
    return {largest,moment,bottom*w+right};
}
inline bool validate(const Item* items,const Position* p,int n,int w,int h) noexcept {
    if(n<0||n>MaxItems||w<1||w>MaxSide||h<1||h>MaxSide||(!items&&n)||(!p&&n))return false;
    Grid g{};g.w=w;g.h=h;
    for(int i=0;i<n;++i){if(!items[i].id||!g.fits(p[i].x,p[i].y,items[i].w,items[i].h))return false;
        for(int j=0;j<i;++j)if(items[j].id==items[i].id)return false;
        g.put(p[i].x,p[i].y,items[i].w,items[i].h);
    }return true;
}
inline int key(const Item& a,int mode) noexcept {
    switch(mode){case 0:return a.h*100+a.w;case 1:return a.w*a.h*100+a.h*10+a.w;
    case 2:return a.w*100+a.h;case 3:return (a.w+a.h)*100+a.h;
    case 4:return a.h*100-a.w;default:return a.w*a.h*100+a.w*10+a.h;}
}
using Accept=bool(*)(const Item*,const Position*,int,int,int,void*) noexcept;
inline Plan pack(const Item* items,int n,int w,int h,Accept accept=nullptr,void* data=nullptr) noexcept {
    Plan best{};
    if(n<0||n>MaxItems||(!items&&n))return best;
    for(int i=0;i<n;++i)best.positions[i]={items[i].x,items[i].y};
    if(!validate(items,best.positions,n,w,h))return best;
    best.valid=true;best.score=score(items,best.positions,n,w,h);
    if(n==0)return best;
    int freeCells=w*h;for(int i=0;i<n;++i)freeCells-=items[i].w*items[i].h;
    // Reserve each feasible bottom-right rectangle, plus an unconstrained pass.
    // Several stable item orders and both scan directions avoid one-order bias.
    // Only strictly better layouts replace the original; repeated sorts settle.
    int orders[6][MaxItems]{};
    for(int mode=0;mode<6;++mode){for(int i=0;i<n;++i)orders[mode][i]=i;
        for(int i=1;i<n;++i){int a=orders[mode][i],j=i;
            while(j){int b=orders[mode][j-1];int ka=key(items[a],mode),kb=key(items[b],mode);
                if(ka<kb||(ka==kb&&items[a].id>=items[b].id))break;
                orders[mode][j]=b;--j;
            }orders[mode][j]=a;
        }
    }
    // Largest holes first; once a size cannot beat the current result it is skipped.
    for(int pass=0;pass<=freeCells;++pass){
        int area=pass?freeCells-pass+1:0;
        if(pass&&area<best.score.freeRectangle)break;
        for(int rh=0;rh<=h;++rh){
            int rw=0;if(!area){if(rh)continue;}else{if(!rh||area%rh)continue;rw=area/rh;if(rw>w)continue;}
            for(int mode=0;mode<6;++mode)for(int axis=0;axis<2;++axis){
                Grid g{};g.w=w;g.h=h;if(rw)g.put(w-rw,h-rh,rw,rh);
                Position candidate[MaxItems]{};bool success=true;
                for(int k=0;k<n;++k){int i=orders[mode][k];bool placed=false;
                    for(int a=0;a<(axis?w:h)&&!placed;++a)for(int b=0;b<(axis?h:w);++b){
                        int x=axis?a:b,y=axis?b:a;
                        if(g.fits(x,y,items[i].w,items[i].h)){candidate[i]={x,y};g.put(x,y,items[i].w,items[i].h);placed=true;break;}
                    }if(!placed){success=false;break;}
                }
                if(success){Score s=score(items,candidate,n,w,h);
                    if(better(s,best.score)&&(!accept||accept(items,candidate,n,w,h,data))){best.score=s;for(int i=0;i<n;++i)best.positions[i]=candidate[i];}
                }
            }
        }
    }
    return best;
}
}
