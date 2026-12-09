#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <sys/mman.h>
#include <vector>
#include <cstdlib>
using B=unsigned char;
#define MS __attribute__((ms_abi))
static B* image;
static B table[0x1800], unit[512], player[512], record[0x500], game[512];static int calls, idx=0, mode=3;
static MS int indexOf(void* u){assert(u==unit);return idx;}
static MS int which(void* u){assert(u==unit);return 3;}
static MS int zero(void*){return 0;}
static MS int one(void*){return 1;}
static MS void* tables(int bank){assert(bank==3);return table;}
static MS void* lookup(unsigned bank,int id){assert(bank==3&&id==idx);return record;}
static MS int property(unsigned char bank,int kind,void*,void* it,void*,int,int,int,void* p,int,int flags,void*) {
 assert(bank==3&&it==unit&&kind==mode&&flags==0x40);
 assert((unsigned char*)p==record+0x98+16*calls);++calls;return 0;
}
static void jump(uintptr_t r,void* f){B stub[]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};memcpy(stub+2,&f,8);memcpy(image+r,stub,sizeof stub);}
int main(int argc,char**argv){
 assert(argc==2);FILE* file=fopen(argv[1],"rb");assert(file);fseek(file,0,SEEK_END);size_t n=ftell(file);rewind(file);
 image=(B*)mmap(nullptr,n+0x2000,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(image!=MAP_FAILED&&fread(image+0x1000,1,n,file)==n);fclose(file);
 jump(0x34a0e0,(void*)which);jump(0x36ce70,(void*)indexOf);jump(0x300a90,(void*)tables);
 jump(0x36d4d0,(void*)zero);jump(0x194270,(void*)lookup);jump(0x3730d0,(void*)zero);jump(0x3d5060,(void*)property);
 auto* pointer=record;memcpy(table+0x13c8,&pointer,8);table[0x13d0]=1;
 using Fn=void(MS*)(int,void*,void*,const void*,int,int);
 ((Fn)(image+0x3d3670))(3,nullptr,unit,nullptr,0,0);assert(calls==12);
 calls=0;mode=4;((Fn)(image+0x3d3670))(4,nullptr,unit,nullptr,0,0);assert(calls==2);
 calls=0;jump(0x3730d0,(void*)one);((Fn)(image+0x3d3670))(4,nullptr,unit,nullptr,0,0);assert(calls==19);
 puts("Native 95032 unique property routing: 12 descriptors. Native set routing: two legacy and 19 modern descriptors.");
}
