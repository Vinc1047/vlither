#ifndef VLITHER_MOTION_CLOCK_H
#define VLITHER_MOTION_CLOCK_H
#include <math.h>
#include "snake.h"
#include "snake.h"
// Slither's smoothing queues contain samples every 8 ms, not every display frame.
static inline float motion_phase(double elapsed_ticks) { return (float)(elapsed_ticks-floor(elapsed_ticks)); }
static inline float motion_sample(const float* values,int next,int count,float phase) {
  int after=(next+1)%count;
  return values[next]+(values[after]-values[next])*phase;
}
// A correction starts at the current fractional tick. Both samples around
// that instant must cancel the whole position change to keep the head still.
static inline float motion_correction_weight(const float* curve, int count, int sample, float phase) {
  if (sample <= 1) return curve[0];
  return motion_sample(curve, sample - 1, count, 1 - phase);
}

static inline void motion_head_tick(snake* head, int steps, float phase) {
  if (head->ftg < 0) return;
  while (steps-- > 0 && head->ftg > 0) {
    head->fxs[head->fpos] = head->fys[head->fpos] = head->fchls[head->fpos] = 0;
    head->fpos = (head->fpos + 1) % GD_EEZ;
    head->ftg--;
  }
  if (head->ftg == 0) {
    head->fx = head->fy = head->fchl = 0;
    head->ftg = -1;
    return;
  }
  head->fx = motion_sample(head->fxs, head->fpos, GD_EEZ, phase);
  head->fy = motion_sample(head->fys, head->fpos, GD_EEZ, phase);
  head->fchl = motion_sample(head->fchls, head->fpos, GD_EEZ, phase);
}
#endif
