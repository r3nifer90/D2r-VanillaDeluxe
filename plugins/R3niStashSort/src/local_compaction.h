#pragma once
#include "move_schedule.h"
namespace LocalCompaction {
constexpr int Beam=24,Depth=8;
struct State {
    Packing::Position positions[Packing::MaxItems];
    MoveSchedule::Step path[Depth];int count;
    Packing::Score score;int rank;uint64_t hash;
};
inline void copy(State& to,const State& from,int n) noexcept {
    for(int i=0;i<n;++i)to.positions[i]=from.positions[i];
    for(int i=0;i<from.count;++i)to.path[i]=from.path[i];
    to.count=from.count;to.score=from.score;to.rank=from.rank;to.hash=from.hash;
}
inline uint64_t hash(const Packing::Item* items,const Packing::Position* p,int n) noexcept {
    uint64_t out=0;
    for(int i=0;i<n;++i){uint64_t v=static_cast<uint64_t>(p[i].x+16*p[i].y+256*items[i].w+4096*items[i].h)+0x9e3779b97f4a7c15ull;
        v=(v^(v>>30))*0xbf58476d1ce4e5b9ull;v=(v^(v>>27))*0x94d049bb133111ebull;out+=v^(v>>31);
    }return out;
}
inline int rank(const Packing::Item* items,const Packing::Position* p,int n,int w,int h,Packing::Score score) noexcept {
    Packing::Grid g{};g.w=w;g.h=h;for(int i=0;i<n;++i)g.put(p[i].x,p[i].y,items[i].w,items[i].h);
    int adjacent=0;for(int y=0;y<h;++y)for(int x=0;x<w;++x)if(!(g.rows[y]&(1u<<x))){
        if(x+1<w&&!(g.rows[y]&(1u<<(x+1))))++adjacent;
        if(y+1<h&&!(g.rows[y+1]&(1u<<x)))++adjacent;
    }
    return score.freeRectangle*1000000+adjacent*1000-score.moment;
}
// Search ONLY genuinely legal same-page moves. Intermediate layouts can be
// worse, allowing small slides to join scattered holes. Publish a path only
// when the final official packing score strictly improves the starting state.
inline int improve(const Packing::Item* items,const Packing::Position* initial,int n,int w,int h,MoveSchedule::Step* path,int limit) noexcept {
    State current[Beam],next[Beam];int currentCount=1;
    auto baseline=Packing::score(items,initial,n,w,h);
    for(int i=0;i<n;++i)current[0].positions[i]=initial[i];
    uint64_t seen[Beam*(Depth+1)]{};int seenCount=1;seen[0]=hash(items,initial,n);
    current[0].count=0;current[0].score=baseline;current[0].rank=0;current[0].hash=seen[0];
    for(int depth=0;depth<Depth&&depth<limit;++depth){int nextCount=0,order[Beam];
        for(int state=0;state<currentCount;++state){auto& source=current[state];
            for(int i=0;i<n;++i){Packing::Grid occupancy{};occupancy.w=w;occupancy.h=h;
                for(int j=0;j<n;++j)if(j!=i)occupancy.put(source.positions[j].x,source.positions[j].y,items[j].w,items[j].h);
                auto from=source.positions[i];
                for(int y=0;y<=h-items[i].h;++y)for(int x=0;x<=w-items[i].w;++x){Packing::Position to{x,y};
                    if(MoveSchedule::same(from,to)||!occupancy.fits(x,y,items[i].w,items[i].h))continue;
                    source.positions[i]=to;uint64_t signature=hash(items,source.positions,n);bool duplicate=false;
                    for(int j=0;j<seenCount&&!duplicate;++j)duplicate=seen[j]==signature;
                    for(int j=0;j<nextCount&&!duplicate;++j)duplicate=next[j].hash==signature;
                    if(!duplicate){auto score=Packing::score(items,source.positions,n,w,h);
                        int priority=rank(items,source.positions,n,w,h,score);int at=nextCount;
                        while(at&&priority>next[order[at-1]].rank)--at;
                        if(at<Beam){int slot=nextCount<Beam?nextCount++:order[Beam-1];
                            for(int j=nextCount-1;j>at;--j)order[j]=order[j-1];order[at]=slot;
                            copy(next[slot],source,n);next[slot].positions[i]=to;next[slot].hash=signature;next[slot].score=score;next[slot].rank=priority;
                            next[slot].path[depth]={i,from,to,true};next[slot].count=depth+1;
                        }
                    }
                    source.positions[i]=from;
                }
            }
        }
        if(!nextCount)return 0;
        int best=-1;auto bestScore=baseline;
        for(int i=0;i<nextCount;++i){int slot=order[i];if(Packing::better(next[slot].score,bestScore)){best=slot;bestScore=next[slot].score;}}
        if(best>=0){for(int k=0;k<next[best].count;++k)path[k]=next[best].path[k];return next[best].count;}
        currentCount=nextCount;for(int i=0;i<nextCount;++i){copy(current[i],next[order[i]],n);seen[seenCount++]=current[i].hash;}
    }
    return 0;
}
inline MoveSchedule::Schedule compact(const Packing::Item* items,Packing::Position* p,int n,int w,int h) noexcept {
    MoveSchedule::Schedule out{};out.strategy=3;
    if(!Packing::validate(items,p,n,w,h))return out;
    int freeCells=w*h;for(int i=0;i<n;++i)freeCells-=items[i].w*items[i].h;
    // In very dense pages, stop once almost all free cells are consolidated.
    // Exhaustively searching the final one/two scattered cells is expensive
    // and produces little value. This bound also makes repeated Sort stable.
    int nearCapacity=freeCells>0&&freeCells<=16?freeCells-(freeCells>=10?2:1):0;
    for(int round=0;round<64&&out.count<MoveSchedule::MaxSteps;++round){MoveSchedule::Step path[Depth];
        if(nearCapacity&&Packing::score(items,p,n,w,h).freeRectangle>=nearCapacity)break;
        int count=improve(items,p,n,w,h,path,MoveSchedule::MaxSteps-out.count);
        if(!count)break;
        for(int k=0;k<count;++k){const auto& step=path[k];
            if(!MoveSchedule::same(p[step.item],step.from)||!MoveSchedule::vacant(items,p,n,step.item,step.to,w,h))return out;
            out.steps[out.count++]=step;p[step.item]=step.to;++out.temporary;
        }
    }
    out.valid=true;return out;
}
}
