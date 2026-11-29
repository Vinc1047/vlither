#ifndef VLITHER_LEAVE_PROFILE_H
#define VLITHER_LEAVE_PROFILE_H
#include <stdint.h>
#if defined(_WIN32) && !defined(VLITHER_OBSERVER_ROUTES)
void leave_profile_begin(const char* reason);
void leave_profile_stage(const char* name,uint64_t started);
// Stutter tracing: a frame of 40 ms or more writes "hitch" with its slow stages to connect.log.
void hitch_frame_check(double frame_ms,double events_ms);
#else
static inline void leave_profile_begin(const char* reason){(void)reason;}
static inline void leave_profile_stage(const char* name,uint64_t started){(void)name;(void)started;}
static inline void hitch_frame_check(double frame_ms,double events_ms){(void)frame_ms;(void)events_ms;}
#endif
#endif
