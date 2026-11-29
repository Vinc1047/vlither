#ifndef BENCHMARK_STATS_H
#define BENCHMARK_STATS_H
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define BENCHMARK_FRAMES 120000
#define BENCHMARK_SECONDS 30.0
// Frame time average is time weighted: an arithmetic mean of instantaneous FPS is biased.
typedef struct benchmark_stats {double seconds;unsigned frames,count;float times[BENCHMARK_FRAMES];float minimum,maximum,low;} benchmark_stats;
static inline void benchmark_stats_add(benchmark_stats* s,double seconds){if(!isfinite(seconds)||seconds<=0||seconds>1)return;s->seconds+=seconds;s->frames++;float fps=1.f/seconds;if(!s->minimum||fps<s->minimum)s->minimum=fps;if(fps>s->maximum)s->maximum=fps;if(s->count<BENCHMARK_FRAMES)s->times[s->count++]=(float)seconds;}
static inline float benchmark_stats_fps(const benchmark_stats* s){return s->seconds>0?(float)(s->frames/s->seconds):0;}
static int benchmark_stats_desc(const void* a,const void* b){float x=*(const float*)a,y=*(const float*)b;return x<y?1:x>y?-1:0;}
static inline void benchmark_stats_finish(benchmark_stats* s){if(!s->count)return;qsort(s->times,s->count,sizeof(float),benchmark_stats_desc);unsigned count=(s->count+99)/100;double slow=0;for(unsigned i=0;i<count;i++)slow+=s->times[i];s->low=slow>0?(float)(count/slow):0;}
#endif
