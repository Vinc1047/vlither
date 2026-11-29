#ifndef AI_DEV_TOOLS_H
#define AI_DEV_TOOLS_H
#include "../user.h"
// Set VLITHER_AI_DEV_TOOLS=0 at compilation to remove the developer workbench.
#ifndef VLITHER_AI_DEV_TOOLS
#ifdef TDEBUG
#define VLITHER_AI_DEV_TOOLS 1
#else
#define VLITHER_AI_DEV_TOOLS 0
#endif
#endif
#if VLITHER_AI_DEV_TOOLS
void ai_dev_panel(tenv* env);
bool ai_dev_has_new(void);
void ai_dev_clear_new(void);
void ai_dev_message(const char* text);
void ai_dev_tick(void);
#else
static inline void ai_dev_panel(tenv* env){(void)env;}
static inline bool ai_dev_has_new(void){return false;}
static inline void ai_dev_clear_new(void){}
static inline void ai_dev_tick(void){}
#endif
#endif
