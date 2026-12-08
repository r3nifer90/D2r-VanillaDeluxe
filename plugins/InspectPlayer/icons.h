#pragma once
#include <cstdio>
#ifndef _WIN32
using InspectWide=uint16_t;
extern "C" unsigned GetModuleFileNameW(void*,InspectWide*,unsigned);
extern "C" FILE* _wfopen(const InspectWide*,const InspectWide*);
#else
using InspectWide=wchar_t;
#endif
namespace icons {
struct Picture {unsigned w,h;unsigned pixel[256*256];};
static Picture image[10];
struct Entry{char key[96],path[160];};
static Entry entries[4608];static unsigned used;static bool loaded;
inline FILE* open(const char* rel){
 InspectWide path[1400];unsigned n=GetModuleFileNameW(nullptr,path,1024);if(!n||n>=1024)return nullptr;
 while(n&&path[n-1]!=92&&path[n-1]!='/')--n;
 for(const char* s:{"mods/VanillaDeluxe/",rel})while(*s){if(n+1>=1400)return nullptr;path[n++]=(unsigned char)*s++;}
 path[n]=0;static const InspectWide mode[]={'r','b',0};return _wfopen(path,mode);
}
inline void init(){
 if(loaded)return;loaded=true;auto f=open("d2rloader/plugins/r3ni-inspect-icons.tsv");if(!f)return;
 char buf[300];while(used<4608&&fgets(buf,sizeof buf,f)){
  unsigned i=0;while(buf[i]&&buf[i]!='\t')++i;if(buf[i]!='\t'||i>=96)continue;
  unsigned j=i+1;while(buf[j]&&buf[j]!='\r'&&buf[j]!='\n')++j;if(j<=i+1||j-i-1>=160)continue;
  auto& e=entries[used++];memcpy(e.key,buf,i);memcpy(e.path,buf+i+1,j-i-1);
 }fclose(f);
}
inline const char* find(const char* key){
 for(unsigned i=0;i<used;++i)if(!strcmp(entries[i].key,key))return entries[i].path;return nullptr;
}
inline const char* byName(const char* text){
 char key[96];unsigned n=0;
 for(;*text;++text){unsigned c=(unsigned char)*text;if(c=='('||c=='[')break;
  if(c>='A'&&c<='Z')c+='a'-'A';if((c>='a'&&c<='z')||(c>='0'&&c<='9')){
   if(n==95)return nullptr;key[n++]=char(c);}
 }key[n]=0;return n?find(key):nullptr;
}
inline bool load(unsigned slot,const char* path){
 auto& pic=image[slot];pic.w=pic.h=0;if(!path)return false;
 char file[280]="VanillaDeluxe.mpq/data/hd/global/ui/items/";size_t n=strlen(file),p=strlen(path);
 if(n+p+15>=sizeof file)return false;memcpy(file+n,path,p);memcpy(file+n+p,".lowend.sprite",15);
 FILE* f=open(file);if(!f)return false;unsigned header[10]{};
 bool ok=fread(header,1,40,f)==40&&header[0]==0x31417053&&header[5]==1&&header[9]==4&&header[2]>0&&header[2]<=256&&header[3]>0&&header[3]<=256;
 if(ok){unsigned count=header[2]*header[3];ok=header[8]==4*count&&fread(pic.pixel,4,count,f)==count;
  if(ok){pic.w=header[2];pic.h=header[3];
   for(unsigned i=0;i<count;++i){auto v=pic.pixel[i];unsigned a=v>>24;
    auto blend=[a](unsigned channel,unsigned background){return ((channel&255)*a+background*(255-a))/255;};
    pic.pixel[i]=(blend(v,22)<<16)|(blend(v>>8,20)<<8)|blend(v>>16,17);}
  }
 }fclose(f);return ok;
}
}
