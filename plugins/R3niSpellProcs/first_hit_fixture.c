/* Native callback fixture for executing the production Win64 entry points on Linux. */
#include <stdint.h>
#include <string.h>
#define WIN __attribute__((ms_abi))
typedef struct {void *game;unsigned owner,skill;uint8_t manual,pad[3];unsigned token,stat;void *prev;} Scope;
typedef int WIN (*Skill)(void*,void*,int,int,int,int,int);
typedef void WIN (*Remember)(void*,void*,Scope*);
typedef void WIN (*Report)(void*,void*,void*,void*);
typedef int WIN (*Hit)(void*,void*,void*,int);
typedef int WIN (*Update)(void*,void*);
static Skill skill;static Remember remember;static Report report;static Hit hit;static Update update;
static Scope *scope;
static uint32_t hero[128], monster[128], target[128], missiles[4][128], damage[32], game[128];
static unsigned slot,mode,count,native_reports,native_skills,triggered;
static int expect_pay,expect_item,expect_effect;
static int manual_scope;
static void * WIN get_tls(unsigned id){return scope;}
static int WIN set_tls(unsigned id,void *s){scope=s;return 1;}
static size_t WIN query(void *p,char *result,size_t size){
    memcpy(result,&p,8);uint64_t span=4096; memcpy(result+24,&span,8);
    *(unsigned*)(result+32)=4096;*(unsigned*)(result+36)=4;return 48;
}
static void* WIN get_target(void *g,void *u){return target;}
static int WIN native_skill(void *g,uint32_t *unit,int id,int level,int pay,int item,int effect){
    if(g!=game || !scope || pay!=expect_pay || item!=expect_item || effect!=expect_effect || level!=12)return -1;
    manual_scope=scope->manual && scope->token;
    native_skills++;
    if(unit==hero)remember(g,missiles[slot],scope);
    return id;
}
static int WIN native_update(void *g,void *m){return hit(g,m,target,0);}
static int WIN native_hit(void *g,void *m,void *t,int expire){report(g,hero,t,damage);return 1;}
static void WIN native_report(void *g,void *u,void *t,void *d){if(g==game&&u==hero&&t==target&&d==damage)native_reports++;}
static int WIN native_effect(void*g,int e,void*u,void*t,void*d,uint64_t key,int a,int b,void**c){
    if(!scope || scope->stat!=304 || key!=((304ull<<32)|123) || g!=game || u!=hero || t!=target || e!=6)return -1;
    count++;
    if(mode){
        unsigned saved=slot;slot=3;
        expect_pay=0;expect_item=expect_effect=1;
        if(skill(g,u,48,12,0,1,1)==48 && !manual_scope)triggered++;
        update(g,missiles[slot]);slot=saved;
    }
    return mode;
}
static void assign(char *base,unsigned rva,void* fn){memcpy(base+rva,&fn,sizeof(fn));}
static uint64_t stats[2]={(304ull<<32)|123,10};
static char statlist[192];
int integration(char *base){
    skill=(Skill)(base+0x2430);remember=(Remember)(base+0x1a50);report=(Report)(base+0x3c80);
    hit=(Hit)(base+0x3a10);update=(Update)(base+0x37d0);
    *(unsigned*)(base+0xc050)=1; *(unsigned*)(base+0xc000)=1;
    assign(base,0xb248,get_tls);assign(base,0xb250,set_tls);assign(base,0xb260,query);
    assign(base,0xc098,get_target);assign(base,0xc060,native_skill);assign(base,0xc070,native_update);
    assign(base,0xc078,native_hit);assign(base,0xc080,native_report);assign(base,0xc0b0,native_effect);
    assign(base,0xc048,(char*)native_effect-0x3d1460);assign((char*)hero,0x88,statlist);
    assign(statlist,0x30,stats);*(uint64_t*)(statlist+0x38)=1;
    hero[2]=1;monster[0]=target[0]=1;target[2]=22;
    for(unsigned i=0;i<4;i++){missiles[i][0]=3;missiles[i][1]=69;missiles[i][2]=100+i;}
    // Existing enemy casts (ranged, melee and utility) must reach the native handler every time.
    const int ids[]={47,0,40};const int classes[]={815,1779};
    for(unsigned c=0;c<2;c++)for(unsigned j=0;j<3;j++){
        monster[1]=classes[c];expect_pay=1;
        if(skill(game,monster,ids[j],12,1,0,0)!=ids[j]||manual_scope)return 1;
    }
    for(slot=0;slot<3;slot++){hero[0x12c/4]=100+slot;if(skill(game,hero,51,12,1,0,0)!=51 ||!manual_scope)return 2;}
    damage[1]=0;
    for(unsigned i=0;i<10;i++)update(game,missiles[0]);
    if(count)return 3;
    damage[1]=1;mode=0;
    for(unsigned i=0;i<117;i++)update(game,missiles[0]);
    if(count!=1)return 4;
    mode=1;
    for(unsigned i=0;i<67;i++)update(game,missiles[2]);
    if(count!=2 || triggered!=1)return 5;
    return (native_reports==195 && native_skills==10 && !scope)?0:6;
}
