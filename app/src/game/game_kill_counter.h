#ifndef VLITHER_GAME_KILL_COUNTER_H
#define VLITHER_GAME_KILL_COUNTER_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {unsigned raw,absolute_kills;int kills,short_kills;uint64_t heard;bool absolute_mode,finished;} game_kill_counter;
static inline void game_kills_start(game_kill_counter* k,uint64_t now){*k=(game_kill_counter){.heard=now};}
// Prefer the id-addressed absolute protocol once seen. Compact compatibility
// notifications must not be added on top of that same snake's cumulative count.
static inline bool game_kills_absolute(game_kill_counter* k,unsigned raw,uint64_t now){
 if(k->finished)return false;
 bool first=!k->absolute_mode;k->absolute_mode=true;
 if(raw<=k->raw)return false;
 unsigned delta=raw-k->raw;uint64_t elapsed=now>=k->heard?now-k->heard:0;
 unsigned allowed=3+(unsigned)(elapsed/250);if(allowed>20)allowed=20;
 k->raw=raw;k->heard=now;
 if(delta>allowed){if(first)k->absolute_kills=(unsigned)k->short_kills;return false;}
 if(delta>5000u-k->absolute_kills)return false;
 k->absolute_kills+=delta;int prior=k->kills;
 k->kills=(int)k->absolute_kills>k->short_kills?(int)k->absolute_kills:k->short_kills;
 return k->kills>prior;
}
static inline bool game_kills_one(game_kill_counter* k,uint64_t now){
 if(k->finished||k->absolute_mode||k->short_kills>=5000)return false;
 k->short_kills++;k->kills=k->short_kills;k->heard=now;return true;
}
#endif
