#pragma once
#include "packing.h"
namespace SlotAssignment {
// Packing is about shapes. Items of equal dimensions can occupy one another's
// proposed slots without changing the packing score. Assign those slots with
// minimum movement instead of forcing an arbitrary handle-sorted permutation.
inline void match(const Packing::Item* items,Packing::Position* positions,int n) noexcept {
    bool grouped[Packing::MaxItems]{};
    for(int first=0;first<n;++first){
        if(grouped[first])continue;
        int index[Packing::MaxItems],count=0;
        Packing::Position slots[Packing::MaxItems];
        for(int i=first;i<n;++i)if(items[i].w==items[first].w&&items[i].h==items[first].h){
            grouped[i]=true;index[count]=i;slots[count++]=positions[i];
        }
        if(count<2)continue;
        // Hungarian minimum-cost matching. Exact existing positions take
        // priority over distance: avoid unnecessary swaps in a crowded page.
        int u[Packing::MaxItems+1]{},v[Packing::MaxItems+1]{},p[Packing::MaxItems+1]{},way[Packing::MaxItems+1]{};
        for(int a=1;a<=count;++a){
            p[0]=a;int col=0;int distance[Packing::MaxItems+1];bool used[Packing::MaxItems+1]{};
            for(int j=1;j<=count;++j)distance[j]=0x3fffffff;
            do {
                used[col]=true;int row=p[col],delta=0x3fffffff,next=0;const auto& item=items[index[row-1]];
                for(int j=1;j<=count;++j)if(!used[j]){
                    int dx=item.x-slots[j-1].x;if(dx<0)dx=-dx;
                    int dy=item.y-slots[j-1].y;if(dy<0)dy=-dy;
                    int cost=(dx||dy?100000:0)+(dx+dy)*100+dy;
                    int reduced=cost-u[row]-v[j];
                    if(reduced<distance[j]){distance[j]=reduced;way[j]=col;}
                    if(distance[j]<delta){delta=distance[j];next=j;}
                }
                for(int j=0;j<=count;++j){if(used[j]){u[p[j]]+=delta;v[j]-=delta;}else if(j)distance[j]-=delta;}
                col=next;
            }while(p[col]);
            do {int previous=way[col];p[col]=p[previous];col=previous;}while(col);
        }
        for(int j=1;j<=count;++j)positions[index[p[j]-1]]=slots[j-1];
    }
}
}
