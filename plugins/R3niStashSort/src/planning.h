#pragma once
#include "move_schedule.h"
#include "slot_assignment.h"
#include "local_compaction.h"
namespace Planning {
struct Result {Packing::Plan layout;MoveSchedule::Schedule moves;int alternatives,passes,localPasses;};
struct Alternatives {MoveSchedule::Schedule moves;Packing::Position positions[Packing::MaxItems];int attempts;};
inline bool reachable(const Packing::Item* items,const Packing::Position* target,int n,int w,int h,void* data) noexcept {
    auto& q=*static_cast<Alternatives*>(data);
    if(q.attempts>=8)return false;++q.attempts;
    Packing::Position assigned[Packing::MaxItems];for(int i=0;i<n;++i)assigned[i]=target[i];
    SlotAssignment::match(items,assigned,n);
    auto moves=MoveSchedule::build(items,assigned,n,w,h,1000);
    if(!moves.valid)return false;q.moves=moves;for(int i=0;i<n;++i)q.positions[i]=assigned[i];return true;
}
inline Result geometric(const Packing::Item* items,int n,int w,int h) noexcept {
    Result result{};result.layout=Packing::pack(items,n,w,h);
    if(!result.layout.valid)return result;
    SlotAssignment::match(items,result.layout.positions,n);
    result.moves=MoveSchedule::build(items,result.layout.positions,n,w,h);
    if(result.moves.valid)return result;
    // The geometrically best packing can be unreachable without a spare page.
    // Try other improved packings; accept a candidate only with a complete
    // safe schedule, rather than refusing after just the first arrangement.
    Alternatives options{};auto alternative=Packing::pack(items,n,w,h,reachable,&options);
    result.alternatives=options.attempts;
    if(options.moves.valid){result.layout=alternative;for(int i=0;i<n;++i)result.layout.positions[i]=options.positions[i];result.moves=options.moves;}
    return result;
}
inline Result build(const Packing::Item* items,int n,int w,int h) noexcept {
    Result result{};Packing::Item current[Packing::MaxItems];
    if(n<0||n>Packing::MaxItems||(!items&&n))return result;
    for(int i=0;i<n;++i){current[i]=items[i];result.layout.positions[i]={items[i].x,items[i].y};}
    if(!Packing::validate(items,result.layout.positions,n,w,h))return result;
    result.layout.valid=true;result.layout.score=Packing::score(items,result.layout.positions,n,w,h);result.moves.valid=true;
    for(int pass=0;pass<4;++pass){auto next=geometric(current,n,w,h);result.alternatives+=next.alternatives;
        if(!next.layout.valid)break;
        if(next.moves.valid&&!next.moves.count)break;
        if(!next.moves.valid){
            for(int i=0;i<n;++i)next.layout.positions[i]={current[i].x,current[i].y};
            next.moves=LocalCompaction::compact(current,next.layout.positions,n,w,h);
            next.layout.score=Packing::score(current,next.layout.positions,n,w,h);
            if(next.moves.count)++result.localPasses;
        }
        if(!next.moves.valid||!next.moves.count||!Packing::better(next.layout.score,result.layout.score))break;
        if(result.moves.count+next.moves.count>MoveSchedule::MaxSteps)break;
        for(int k=0;k<next.moves.count;++k)result.moves.steps[result.moves.count++]=next.moves.steps[k];
        result.moves.temporary+=next.moves.temporary;result.moves.strategy=next.moves.strategy;
        result.layout=next.layout;++result.passes;
        for(int i=0;i<n;++i){current[i].x=result.layout.positions[i].x;current[i].y=result.layout.positions[i].y;}
    }
    return result;
}

}
