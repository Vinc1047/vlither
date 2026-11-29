#ifndef FOOD_COLORS_H
#define FOOD_COLORS_H
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

#define FOOD_COLOR_LIMIT 32
#define FOOD_COLOR_RANGE_SIGNATURE 0x46435231
typedef struct food_color_range {
  bool enabled, random;
  int count;
  float colors[FOOD_COLOR_LIMIT][3];
} food_color_range;

static inline void food_color_range_default(food_color_range* range) {
  *range = (food_color_range){.random = true, .count = 3,
      .colors = {{1, .3f, .15f}, {1, .85f, .2f}, {.2f, .7f, 1}}};
}
static inline void food_color_range_validate(food_color_range* range) {
  if (range->count < 1 || range->count > FOOD_COLOR_LIMIT) { food_color_range_default(range); return; }
  for (int i = 0; i < range->count; i++) for (int c = 0; c < 3; c++) {
    float v = range->colors[i][c];
    range->colors[i][c] = !isfinite(v) ? 1 : v < 0 ? 0 : v > 1 ? 1 : v;
  }
}
// A stable random choice for this food's identity, independent of render order,
// visibility and animation frames. No new random draw on each frame.
static inline unsigned food_color_index(uint32_t id, unsigned count) {
  id ^= id >> 16; id *= 0x7feb352d; id ^= id >> 15; id *= 0x846ca68b; id ^= id >> 16;
  return id % count;
}
// cycles is the shared flash phase / 2 pi. One complete flash moves one list
// entry forward; smoothstep keeps both the colour and its slope continuous.
static inline bool food_color_sample(const food_color_range* range, uint32_t id, double cycles, float out[3]) {
  if (!range->enabled || range->count < 1 || range->count > FOOD_COLOR_LIMIT) return false;
  int first, next; float blend = 0;
  if (range->random) first = next = (int)food_color_index(id, (unsigned)range->count);
  else {
    if (!isfinite(cycles) || cycles < 0) cycles = 0;
    double whole = floor(cycles);
    first = (int)fmod(whole, range->count); next = (first + 1) % range->count;
    blend = (float)(cycles - whole); blend = blend * blend * (3 - 2 * blend);
  }
  for (int c = 0; c < 3; c++) out[c] = range->colors[first][c] + (range->colors[next][c] - range->colors[first][c]) * blend;
  return true;
}
#endif
