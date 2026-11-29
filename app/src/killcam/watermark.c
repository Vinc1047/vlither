// Compressing every recorded frame is the Kill Cam's whole cost, so this file
// is optimised even in debug builds, where it would otherwise run three times slower.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O3")
#endif
#include "watermark.h"

#include <stdlib.h>

#include "watermark_data.h"

// The text scaled to the picture, kept between frames of the same size.
static uint8_t* scaled;
static int scaled_width, scaled_height, picture_width, picture_height;

// Coverage of the text at a point of the stored bitmap, smoothed between pixels.
static float coverage(float x, float y) {
  if (x < 0 || y < 0 || x > WATERMARK_WIDTH - 1 || y > WATERMARK_HEIGHT - 1) return 0;
  int x0 = (int)x, y0 = (int)y;
  int x1 = x0 + 1 < WATERMARK_WIDTH ? x0 + 1 : x0, y1 = y0 + 1 < WATERMARK_HEIGHT ? y0 + 1 : y0;
  float fx = x - x0, fy = y - y0;
  float top = watermark_pixels[y0 * WATERMARK_WIDTH + x0] * (1 - fx) + watermark_pixels[y0 * WATERMARK_WIDTH + x1] * fx;
  float bottom = watermark_pixels[y1 * WATERMARK_WIDTH + x0] * (1 - fx) + watermark_pixels[y1 * WATERMARK_WIDTH + x1] * fx;
  return top * (1 - fy) + bottom * fy;
}

static void prepare(int width, int height) {
  if (scaled && picture_width == width && picture_height == height) return;
  free(scaled);
  scaled = NULL;
  picture_width = width;
  picture_height = height;
  scaled_width = (int)(width * .45f);
  scaled_height = (int)((float)scaled_width * WATERMARK_HEIGHT / WATERMARK_WIDTH + .5f);
  if (scaled_width < 8 || scaled_height < 2) return;
  scaled = malloc((size_t)scaled_width * scaled_height);
  if (!scaled) return;
  float step = (float)WATERMARK_WIDTH / scaled_width;
  for (int y = 0; y < scaled_height; y++)
    for (int x = 0; x < scaled_width; x++) {
      // Shrinking by more than two would skip pixels: average four samples then.
      float value = step > 2 ? (coverage((x + .25f) * step, (y + .25f) * step) + coverage((x + .75f) * step, (y + .25f) * step) +
                                coverage((x + .25f) * step, (y + .75f) * step) + coverage((x + .75f) * step, (y + .75f) * step)) * .25f
                             : coverage((x + .5f) * step - .5f, (y + .5f) * step - .5f);
      scaled[y * scaled_width + x] = (uint8_t)(value + .5f);
    }
}

void watermark_apply(uint8_t* rgba, int width, int height) {
  prepare(width, height);
  if (!scaled) return;
  // Inside the lower left quarter, clear of the corner itself.
  int left = (int)(width * .04f), top = (int)(height * .90f) - scaled_height;
  int shadow = scaled_height / 14 > 1 ? scaled_height / 14 : 1;
  if (top < 0 || left + scaled_width + shadow > width || top + scaled_height + shadow > height) return;
  // 70% transparent: at most 30% of the text's colour reaches the picture.
  // A dark copy, offset down and right, keeps white text readable on bright ground.
  for (int pass = 0; pass < 2; pass++) {
    int offset = pass ? 0 : shadow, colour = pass ? 255 : 0;
    for (int y = 0; y < scaled_height; y++) {
      uint8_t* row = rgba + ((size_t)(top + y + offset) * width + left + offset) * 4;
      const uint8_t* mask = scaled + (size_t)y * scaled_width;
      for (int x = 0; x < scaled_width; x++) {
        int amount = mask[x] * 77 / 255;  // 77 of 255 is 30%
        if (!amount) continue;
        uint8_t* p = row + x * 4;
        p[0] = (uint8_t)((p[0] * (255 - amount) + colour * amount) / 255);
        p[1] = (uint8_t)((p[1] * (255 - amount) + colour * amount) / 255);
        p[2] = (uint8_t)((p[2] * (255 - amount) + colour * amount) / 255);
      }
    }
  }
}

#include "edit_mark_data.h"

void watermark_apply_edit(uint8_t* rgba, int width, int height) {
  static uint8_t* mark;
  static int mark_width, mark_height, for_width, for_height;
  if (!mark || for_width != width || for_height != height) {
    free(mark);
    mark = NULL;
    for_width = width;
    for_height = height;
    mark_width = (int)(width * .20f);
    if (mark_width < 90) mark_width = width < 96 ? width - 6 : 90;  // never too small to read
    mark_height = (int)((float)mark_width * EDIT_MARK_HEIGHT / EDIT_MARK_WIDTH + .5f);
    if (mark_width < 8 || mark_height < 2) return;
    mark = malloc((size_t)mark_width * mark_height);
    if (!mark) return;
    float step = (float)EDIT_MARK_WIDTH / mark_width;
    for (int y = 0; y < mark_height; y++)
      for (int x = 0; x < mark_width; x++) {
        // The average of the stored pixels this one covers.
        int x0 = (int)(x * step), x1 = (int)((x + 1) * step), y0 = (int)(y * step), y1 = (int)((y + 1) * step), sum = 0, count = 0;
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        for (int sy = y0; sy < y1 && sy < EDIT_MARK_HEIGHT; sy++)
          for (int sx = x0; sx < x1 && sx < EDIT_MARK_WIDTH; sx++) sum += edit_mark_pixels[sy * EDIT_MARK_WIDTH + sx], count++;
        mark[y * mark_width + x] = (uint8_t)(count ? sum / count : 0);
      }
  }
  if (!mark) return;
  int left = (width - mark_width) / 2, top = (height - mark_height) / 2;
  if (left < 0 || top < 0 || left + mark_width + 1 > width || top + mark_height + 1 > height) return;
  // A dark copy one pixel down and right, then the white one: readable on any ground, at 14% and 10%.
  for (int pass = 0; pass < 2; pass++) {
    int offset = pass ? 0 : 1, colour = pass ? 255 : 0, strength = pass ? 36 : 26;
    for (int y = 0; y < mark_height; y++) {
      uint8_t* row = rgba + ((size_t)(top + y + offset) * width + left + offset) * 4;
      const uint8_t* mask = mark + (size_t)y * mark_width;
      for (int x = 0; x < mark_width; x++) {
        int amount = mask[x] * strength / 255;
        if (!amount) continue;
        uint8_t* p = row + x * 4;
        p[0] = (uint8_t)((p[0] * (255 - amount) + colour * amount) / 255);
        p[1] = (uint8_t)((p[1] * (255 - amount) + colour * amount) / 255);
        p[2] = (uint8_t)((p[2] * (255 - amount) + colour * amount) / 255);
      }
    }
  }
}
