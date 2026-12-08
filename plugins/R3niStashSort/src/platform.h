#pragma once
#ifdef STASH_SORT_TEST
#include <cstdint>
#define __cdecl
using LONG=int32_t; using LONG64=int64_t;
inline uint64_t testClock=1000;
inline uint64_t GetTickCount64(){return testClock;}
inline LONG InterlockedCompareExchange(volatile LONG* p,LONG v,LONG expected){__atomic_compare_exchange_n(p,&expected,v,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);return expected;}
inline LONG InterlockedExchange(volatile LONG* p,LONG v){return __atomic_exchange_n(p,v,__ATOMIC_SEQ_CST);}
inline LONG64 InterlockedCompareExchange64(volatile LONG64* p,LONG64 v,LONG64 expected){__atomic_compare_exchange_n(p,&expected,v,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);return expected;}
inline LONG64 InterlockedExchange64(volatile LONG64* p,LONG64 v){return __atomic_exchange_n(p,v,__ATOMIC_SEQ_CST);}
inline LONG64 InterlockedIncrement64(volatile LONG64* p){return __atomic_add_fetch(p,1,__ATOMIC_SEQ_CST);}
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#endif
