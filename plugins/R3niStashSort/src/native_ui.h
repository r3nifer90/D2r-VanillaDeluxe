#pragma once
#include "platform.h"
#include <cstdint>
#include <cstddef>
namespace NativeUI {
enum class Result {Found,Empty,UnsupportedCore,BindingsUnavailable,BankNotFound,SpecialTab,InvalidGrid,ReadFailure};
struct Selection {uint32_t runtimeId;int tab,x,y;};
struct GridSnapshot {int tab;uint32_t cells[16*13];};
struct Point {int32_t x,y;};
// Read-only bridge for the user's supplied D2RCore. No game offsets, hooks,
// synthetic clicks or writes are used. The instruction contracts below come
// from that Core's WidgetService and ActivateInventoryGridWidget implementation.
inline uintptr_t core=0;
#ifdef STASH_SORT_TEST
inline bool (*reader)(uintptr_t,void*,size_t)=nullptr;
inline bool memory(uintptr_t p,void* out,size_t n) noexcept {return reader&&reader(p,out,n);}
inline bool executable(uintptr_t p) noexcept {return p!=0;}
#else
inline bool memory(uintptr_t p,void* out,size_t n) noexcept {
    SIZE_T got=0;return p&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(p),out,n,&got)&&got==n;
}
inline bool executable(uintptr_t p) noexcept {
    MEMORY_BASIC_INFORMATION m{};if(!p||!VirtualQuery(reinterpret_cast<const void*>(p),&m,sizeof m)||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
    return (m.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))!=0;
}
#endif
template<class T>inline bool read(uintptr_t p,T& out) noexcept {return memory(p,&out,sizeof out);}
inline bool bytes(uintptr_t at,const uint8_t* expected,size_t n) noexcept {
    uint8_t actual[40]{};if(n>sizeof actual||!memory(at,actual,n))return false;
    for(size_t i=0;i<n;++i)if(actual[i]!=expected[i])return false;return true;
}
inline bool contract() noexcept {
    if(!core)return false;
    uint16_t mz=0;uint32_t peOff=0,pe=0,stamp=0,image=0;
    if(!read(core,mz)||mz!=0x5a4d||!read(core+0x3c,peOff)||peOff>0x1000||!read(core+peOff,pe)||pe!=0x4550||
       !read(core+peOff+8,stamp)||stamp!=0x6ab37824||!read(core+peOff+0x50,image)||image!=0x12e0000)return false;
    // WidgetService::findPanel: root pointer binding and native panel lookup.
    constexpr uint8_t root[]={0x48,0x8b,0x05,0x55,0xc6,0x26,0x00,0x48,0x8b,0x08};
    constexpr uint8_t panel[]={0xff,0x15,0x66,0xdf,0x26,0x00};
    // WidgetService::findWidget: native child-name lookup.
    constexpr uint8_t child[]={0xff,0x15,0xca,0xc5,0x26,0x00};
    // ActivateInventoryGridWidget: pure cell lookup, before any activation.
    constexpr uint8_t cell[]={0xff,0x15,0xa4,0x98,0xef,0xff};
    return bytes(core+0x495554,root,sizeof root)&&bytes(core+0x49556c,panel,sizeof panel)&&
        bytes(core+0x496c80,child,sizeof child)&&bytes(core+0x8150be,cell,sizeof cell);
}
inline bool bound(uintptr_t instruction,int length,int displacementOffset,uintptr_t& value) noexcept {
    int32_t displacement=0;if(!read(core+instruction+displacementOffset,displacement))return false;
    uintptr_t slot=core+instruction+length+displacement;
    return read(slot,value)&&value;
}
using Find=void*(__cdecl*)(void*,const char*);
using At=void*(__cdecl*)(void*,const Point*);
// Separated from address discovery so native selection can be verified against
// fake widgets and multiple pages with the exact same code as the shipping DLL.
inline Result selectFrom(void* root,Find findPanel,Find findChild,At at,Selection& out,GridSnapshot* snapshot=nullptr) noexcept {
    if(!root||!findPanel||!findChild||!at)return Result::BindingsUnavailable;
    void* bank=nullptr;
    const char* names[]={"BankExpansionLayout","BankOriginalLayoutHD","Bank"};
    for(const char* name:names){char key[128]{};for(int i=0;name[i]&&i<127;++i)key[i]=name[i];bank=findPanel(root,key);if(bank)break;}
    if(!bank)return Result::BankNotFound;
    void* tabs=findChild(bank,"BankTabs");int32_t tab=-1;
    if(!tabs||!read(reinterpret_cast<uintptr_t>(tabs)+0x16c4,tab))return Result::ReadFailure;
    if(tab!=0&&tab!=1)return Result::SpecialTab;
    void* basic=findChild(bank,"basicstash_container");
    if(!basic)return Result::BankNotFound;
    void* grid=findChild(basic,"grid");
    int32_t w=0,h=0;
    if(!grid||!read(reinterpret_cast<uintptr_t>(grid)+0x628,w)||!read(reinterpret_cast<uintptr_t>(grid)+0x62c,h))return Result::ReadFailure;
    if(w!=16||h!=13)return Result::InvalidGrid;
    if(snapshot){snapshot->tab=tab;for(auto& id:snapshot->cells)id=0;}
    bool found=false;
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){Point cell{x,y};void* item=at(grid,&cell);if(!item)continue;
        uint32_t type=0,id=0;
        if(!read(reinterpret_cast<uintptr_t>(item),type)||type!=4||!read(reinterpret_cast<uintptr_t>(item)+8,id))return Result::ReadFailure;
        if(!found){out={id,tab,x,y};found=true;}
        if(!snapshot)return Result::Found;
        snapshot->cells[y*w+x]=id;
    }
    return found?Result::Found:Result::Empty;
}
inline Result select(Selection& out,GridSnapshot* snapshot=nullptr) noexcept {
    if(!contract())return Result::UnsupportedCore;
    uintptr_t rootVariable=0,root=0,panel=0,child=0,cell=0;
    if(!bound(0x495554,7,3,rootVariable)||!read(rootVariable,root)||!root||
       !bound(0x49556c,6,2,panel)||!bound(0x496c80,6,2,child)||!bound(0x8150be,6,2,cell)||
       !executable(panel)||!executable(child)||!executable(cell))return Result::BindingsUnavailable;
    return selectFrom(reinterpret_cast<void*>(root),reinterpret_cast<Find>(panel),reinterpret_cast<Find>(child),reinterpret_cast<At>(cell),out,snapshot);
}
}
