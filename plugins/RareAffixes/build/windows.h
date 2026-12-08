#pragma once
#include <cstddef>
#include <cstdint>
#define __declspec(x)
#define __fastcall
#define WINAPI
using DWORD=uint32_t;using BOOL=int;using LONG=int32_t;
using HMODULE=void*;using HINSTANCE=void*;using LPVOID=void*;
struct MEMORY_BASIC_INFORMATION {void* BaseAddress;void* AllocationBase;DWORD AllocationProtect;DWORD alignment;size_t RegionSize;DWORD State,Protect,Type,padding;};
constexpr DWORD MEM_COMMIT=0x1000,PAGE_GUARD=0x100,PAGE_NOACCESS=1,PAGE_EXECUTE_READWRITE=0x40,TLS_OUT_OF_INDEXES=~0U;
constexpr BOOL TRUE=1;
extern "C" {
DWORD GetLastError(),TlsAlloc();void SetLastError(DWORD);void* TlsGetValue(DWORD);BOOL TlsSetValue(DWORD,void*),TlsFree(DWORD);
HMODULE GetModuleHandleW(const wchar_t*);void* GetProcAddress(HMODULE,const char*);
size_t VirtualQuery(void*,MEMORY_BASIC_INFORMATION*,size_t); BOOL VirtualProtect(void*,size_t,DWORD,DWORD*),FlushInstructionCache(void*,void*,size_t);void* GetCurrentProcess();
}
inline LONG InterlockedCompareExchange(volatile LONG*p,LONG a,LONG b){return __sync_val_compare_and_swap(p,b,a);}
inline LONG InterlockedExchange(volatile LONG*p,LONG a){return __atomic_exchange_n(p,a,__ATOMIC_SEQ_CST);}
