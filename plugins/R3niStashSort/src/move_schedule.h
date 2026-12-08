#pragma once
#include "packing.h"
namespace MoveSchedule {
constexpr int MaxSteps=Packing::MaxItems*4;
struct Step {int item;Packing::Position from,to;bool temporary;};
struct Schedule {Step steps[MaxSteps];int count,temporary,strategy;bool valid;};
inline bool same(Packing::Position a,Packing::Position b) noexcept {return a.x==b.x&&a.y==b.y;}
inline bool overlap(Packing::Position a,int aw,int ah,Packing::Position b,int bw,int bh) noexcept {
    return a.x<b.x+bw&&b.x<a.x+aw&&a.y<b.y+bh&&b.y<a.y+ah;
}
// A destination must be vacant in BOTH the current server grid and the
// client's ordered remove/add stream. Exclude only the moving item itself.
inline bool vacant(const Packing::Item* items,const Packing::Position* current,int n,int i,Packing::Position to,int w,int h) noexcept {
    if(to.x<0||to.y<0||to.x+items[i].w>w||to.y+items[i].h>h)return false;
    for(int j=0;j<n;++j)if(j!=i&&overlap(to,items[i].w,items[i].h,current[j],items[j].w,items[j].h))return false;
    return true;
}
inline Schedule greedy(const Packing::Item* items,const Packing::Position* target,int n,int w,int h) noexcept {
    Schedule out{};Packing::Position current[Packing::MaxItems]{};bool buffered[Packing::MaxItems]{};
    if(n<0||n>Packing::MaxItems||(!items&&n)||(!target&&n))return out;
    for(int i=0;i<n;++i)current[i]={items[i].x,items[i].y};
    if(!Packing::validate(items,current,n,w,h)||!Packing::validate(items,target,n,w,h))return out;
    for(;;){
        bool pending=false;int next=-1;
        for(int i=0;i<n;++i)if(!same(current[i],target[i])){
            pending=true;if(vacant(items,current,n,i,target[i],w,h)){next=i;break;}
        }
        if(!pending){out.valid=true;return out;}
        if(out.count>=MaxSteps)return out;
        Packing::Position to{};bool temporary=false;
        if(next>=0)to=target[next];
        else {
            // Break a dependency cycle using a real vacant rectangle on this
            // page. Prefer cells outside all pending final destinations.
            // Each item is buffered at most once, bounding the whole plan.
            int best=0x7fffffff;
            for(int i=0;i<n;++i)if(!buffered[i]&&!same(current[i],target[i])){
                bool blocker=false;
                for(int j=0;j<n;++j)if(j!=i&&!same(current[j],target[j])&&overlap(current[i],items[i].w,items[i].h,target[j],items[j].w,items[j].h)){blocker=true;break;}
                if(!blocker)continue;
                for(int y=h-items[i].h;y>=0;--y)for(int x=w-items[i].w;x>=0;--x){
                    Packing::Position candidate{x,y};
                    if(same(candidate,current[i])||!vacant(items,current,n,i,candidate,w,h))continue;
                    int conflicts=0;
                    for(int j=0;j<n;++j)if(j!=i&&!same(current[j],target[j])&&overlap(candidate,items[i].w,items[i].h,target[j],items[j].w,items[j].h))++conflicts;
                    const int cost=conflicts*10000+items[i].w*items[i].h;
                    if(cost<best){best=cost;next=i;to=candidate;}
                }
            }
            // No complete safe schedule: reject BEFORE the first real move.
            if(next<0)return out;
            temporary=true;buffered[next]=true;++out.temporary;
        }
        out.steps[out.count++]={next,current[next],to,temporary};current[next]=to;
    }
}

// A failed one-item buffer heuristic does not imply insufficient real space.
// Clear all blockers of one chosen goal as a group. Every successful phase
// permanently finishes at least one item; already finished goals stay fixed.
struct Search {
    const Packing::Item* items;const Packing::Position* target;int n,w,h,mode,nodes;
    Packing::Position current[Packing::MaxItems];Schedule out{};
    bool add(int i,Packing::Position to) noexcept {
        if(out.count>=MaxSteps||same(current[i],to)||!vacant(items,current,n,i,to,w,h))return false;
        bool temporary=!same(to,target[i]);
        out.steps[out.count++]={i,current[i],to,temporary};out.temporary+=temporary;current[i]=to;return true;
    }
    struct Candidate {Packing::Position to;int cost;};
    bool clearGoal(int goal,int depth=0) noexcept {
        if(--nodes<0||depth>16)return false;
        if(vacant(items,current,n,goal,target[goal],w,h))return add(goal,target[goal]);
        // Largest blockers first, but try other blocker orders when necessary.
        int order[Packing::MaxItems],count=0;
        for(int i=0;i<n;++i)if(i!=goal&&overlap(current[i],items[i].w,items[i].h,target[goal],items[goal].w,items[goal].h)){
            int k=count++;while(k&&items[order[k-1]].w*items[order[k-1]].h<items[i].w*items[i].h){order[k]=order[k-1];--k;}order[k]=i;
        }
        for(int b=0;b<count&&nodes>=0;++b){int i=order[b];Candidate best[8]{};int choices=0;
            Packing::Grid occupancy{};occupancy.w=w;occupancy.h=h;
            for(int j=0;j<n;++j)if(j!=i)occupancy.put(current[j].x,current[j].y,items[j].w,items[j].h);
            // Keep bounded alternatives, so one unfortunate parking position
            // can be undone during PREFLIGHT, without moving real items.
            for(int y=0;y<=h-items[i].h;++y)for(int x=0;x<=w-items[i].w;++x){
                Packing::Position to{x,y};
                if(same(to,current[i])||overlap(to,items[i].w,items[i].h,target[goal],items[goal].w,items[goal].h)||!occupancy.fits(x,y,items[i].w,items[i].h))continue;
                int conflicts=0;
                for(int j=0;j<n;++j)if(j!=i&&!same(current[j],target[j])&&overlap(to,items[i].w,items[i].h,target[j],items[j].w,items[j].h))++conflicts;
                int edge=mode?y*w+x:(h-y)*w+(w-x);
                int cost=same(to,target[i])?-100000:conflicts*1000+edge;
                int k=choices;while(k&&best[k-1].cost>cost)--k;
                if(k>=8)continue;
                if(choices<8)++choices;
                for(int j=choices-1;j>k;--j)best[j]=best[j-1];best[k]={to,cost};
            }
            for(int k=0;k<choices&&nodes>=0;++k){
                auto old=current[i];int oldCount=out.count,oldTemporary=out.temporary;
                if(add(i,best[k].to)&&clearGoal(goal,depth+1))return true;
                current[i]=old;out.count=oldCount;out.temporary=oldTemporary;
            }
        }
        return false;
    }
    bool solve() noexcept {
        for(;;){
            bool pending=false,progress=false;
            // Settle every immediately reachable target first.
            for(int i=0;i<n;++i)if(!same(current[i],target[i])){
                pending=true;if(vacant(items,current,n,i,target[i],w,h)){if(!add(i,target[i]))return false;progress=true;}
            }
            if(!pending)return true;
            if(progress)continue;
            int order[Packing::MaxItems],count=0;
            for(int i=0;i<n;++i)if(!same(current[i],target[i])){
                int k=count++;int priority=items[i].w*items[i].h;
                while(k&&items[order[k-1]].w*items[order[k-1]].h<priority){order[k]=order[k-1];--k;}order[k]=i;
            }
            for(int k=0;k<count&&nodes>=0;++k)if(clearGoal(order[k])){progress=true;break;}
            if(!progress)return false;
        }
    }
};
inline Schedule build(const Packing::Item* items,const Packing::Position* target,int n,int w,int h,int nodeBudget=6000) noexcept {
    auto fast=greedy(items,target,n,w,h);if(fast.valid)return fast;
    if(n<0||n>Packing::MaxItems||(!items&&n)||(!target&&n))return fast;
    Packing::Position initial[Packing::MaxItems];for(int i=0;i<n;++i)initial[i]={items[i].x,items[i].y};
    if(!Packing::validate(items,initial,n,w,h)||!Packing::validate(items,target,n,w,h))return fast;
    for(int mode=0;mode<2;++mode){
        Search search{};search.items=items;search.target=target;search.n=n;search.w=w;search.h=h;search.mode=mode;search.nodes=nodeBudget;
        for(int i=0;i<n;++i)search.current[i]=initial[i];
        if(search.solve()){search.out.valid=true;search.out.strategy=mode+1;return search.out;}
    }
    return fast;
}
}
