#include <stdint.h>
#include <stddef.h>

typedef struct Scope {
    void *game;
    uint32_t owner, skill;
    uint8_t manual, padding[3];
    uint32_t ticket, stat;
    struct Scope *previous;
} Scope;
_Static_assert(offsetof(Scope, ticket)==20 && offsetof(Scope, previous)==32,"0.3.11 scope ABI");

enum { Slots=65536, Actors=256, SpellHit=304 };
typedef struct {
    void *game, *player;
    uint32_t guid, nativeCast, skill, ticket, generation;
} Actor;
static Actor actors[Actors];
uint32_t tickets[Slots];
static uint32_t serial;
uint32_t generation;
extern char cache_lock;
extern void enter_lock(void *), leave_lock(void *);
extern int is_spell(void *, int, char *);
extern char *core_base;

static uint32_t bind_cast(Scope *s, void *player) {
    if (!player || !s->game || !s->manual) return 0;
    uint32_t id=*(uint32_t*)((char*)player+0x12c);
    if (id==UINT32_MAX) return 0;
    uint32_t start=((uintptr_t)s->game/16 + s->owner) % Actors, answer=0;
    enter_lock(&cache_lock);
    for (unsigned i=0;i<Actors;i++) {
        Actor *a=&actors[(start+i)%Actors];
        if (a->generation==generation && a->game &&
            (a->game!=s->game || a->player!=player || a->guid!=s->owner)) continue;
        if (!a->game || a->generation!=generation || a->nativeCast!=id || a->skill!=s->skill) {
            uint32_t next=++serial;
            if (!next) next=++serial;
            *a=(Actor){s->game,player,s->owner,id,s->skill,next,generation};
            __atomic_store_n(&tickets[next%Slots],next,__ATOMIC_RELEASE);
        }
        answer=a->ticket;
        break;
    }
    leave_lock(&cache_lock);
    return answer;
}
void root_scope(Scope *s,void *player) {
    char repeating=0;
    s->ticket=0;
    if (s->manual && (is_spell(s->game,s->skill,&repeating)&255))
        s->ticket=bind_cast(s,player);
}
void missile_scope(Scope *s,void *player) {
    Scope *parent=s->previous;
    s->ticket=0;
    if (!s->manual) return;
    if (parent) {
        if (parent->manual && !parent->stat && parent->game==s->game &&
            parent->owner==s->owner && parent->skill==s->skill)
            s->ticket=parent->ticket;
        return;
    }
    // Only the existing DirectSpellOrigin path can mark this root manual.
    s->ticket=bind_cast(s,player);
}
typedef struct { uint64_t key; int32_t value, padding; } Stat;
typedef struct { const Stat *rows; size_t count; } Stats;
typedef int (*Effect)(void*,int,void*,void*,void*,uint64_t,int,int,void**);
void roll_affixes(void *game,int event,void *owner,void *target) {
    char *list=*(char**)((char*)owner+0x88);
    if (!list) return;
    Stats stats=*(Stats*)(list+(*(int32_t*)(list+0x1c)<0 ? 0xa8:0x30));
    if (!stats.rows || stats.count>65536) return;
    // Snapshot the keys before an effect can modify the owner's stat list.
    uint64_t keys[64];
    size_t count=0;
    size_t lo=0, hi=stats.count;
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if ((stats.rows[mid].key>>32)<SpellHit) lo=mid+1;
        else hi=mid;
    }
    for (size_t i=lo;i<stats.count && count<64;i++) {
        if ((stats.rows[i].key>>32)!=SpellHit) break;
        if (stats.rows[i].value>0) keys[count++]=stats.rows[i].key;
    }
    Effect effect=(Effect)(core_base+0x3d1460);
    for (size_t i=0;i<count;i++) effect(game,event,owner,target,0,keys[i],0,0,0);
}
