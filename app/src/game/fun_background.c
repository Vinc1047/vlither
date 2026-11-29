#include "fun_background.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../thermite/src/external/stb/stb_image_write.h"

#define N FUN_VILLAGE_SIZE
#define PI2_VILLAGE 6.2831853f

static unsigned char image[N * N * 4];
static bool painted;
static unsigned seed;

static int chance(int below) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 10) % (unsigned)below); }

// Everything wraps round the edges, which is what lets the picture repeat without a seam.
static void put(int x, int y, int r, int g, int b) {
  unsigned char* pixel = image + (((y % N + N) % N) * N + ((x % N + N) % N)) * 4;
  pixel[0] = (unsigned char)r; pixel[1] = (unsigned char)g; pixel[2] = (unsigned char)b; pixel[3] = 255;
}
static void box(int x0, int y0, int x1, int y1, int r, int g, int b) {
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) put(x, y, r, g, b);
}
static void disc(float cx, float cy, float radius, int r, int g, int b) {
  for (int y = (int)floorf(cy - radius); y <= (int)ceilf(cy + radius); y++)
    for (int x = (int)floorf(cx - radius); x <= (int)ceilf(cx + radius); x++)
      if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= radius * radius) put(x, y, r, g, b);
}
static void stroke(float x0, float y0, float x1, float y1, float radius, int r, int g, int b) {
  int steps = (int)(fabsf(x1 - x0) + fabsf(y1 - y0)) + 1;
  for (int i = 0; i <= steps; i++) disc(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, radius, r, g, b);
}
// A roof: a triangle with its point up.
static void roof(int cx, int top, int half, int height, int r, int g, int b) {
  for (int y = 0; y <= height; y++) { int w = half * y / height; box(cx - w, top + y, cx + w, top + y, r, g, b); }
}

static void house(int cx, int cy, int kind) {
  int half = 20 + kind % 3 * 4, tall = 24 + kind % 2 * 6;
  static const int roofs[4][3] = {{66, 32, 30}, {38, 50, 64}, {60, 48, 26}, {44, 58, 40}};
  const int* tile = roofs[kind % 4];
  box(cx - half, cy - tall, cx + half, cy, 50, 41, 34);
  box(cx - half, cy - 2, cx + half, cy, 36, 30, 25);
  roof(cx, cy - tall - 20, half + 7, 20, tile[0], tile[1], tile[2]);
  box(cx + half - 10, cy - tall - 20, cx + half - 5, cy - tall - 8, 40, 33, 28);
  // A door, and a window with the light on: somebody is home.
  box(cx - 5, cy - 15, cx + 3, cy - 1, 26, 20, 16);
  box(cx + 8, cy - tall + 6, cx + 16, cy - tall + 14, 84, 72, 32);
  box(cx + 12, cy - tall + 6, cx + 12, cy - tall + 14, 44, 37, 22);
  if (half > 22) box(cx - 17, cy - tall + 6, cx - 10, cy - tall + 14, 84, 72, 32);
}
static void tree(int cx, int cy) {
  box(cx - 2, cy - 12, cx + 2, cy, 40, 30, 22);
  disc(cx, cy - 20, 13, 24, 50, 32);
  disc(cx - 4, cy - 24, 6, 30, 60, 38);
}
// One of the little foods: round, with eyes; frightened ones throw their arms up and have seen something.
static void little_food(int cx, int cy, int kind, bool frightened) {
  static const int colors[5][3] = {{72, 40, 42}, {40, 60, 72}, {68, 62, 32}, {44, 68, 46}, {64, 44, 70}};
  const int* c = colors[kind % 5];
  if (frightened) {
    stroke(cx - 6, cy - 2, cx - 11, cy - 10, 1.2f, c[0], c[1], c[2]);
    stroke(cx + 6, cy - 2, cx + 11, cy - 10, 1.2f, c[0], c[1], c[2]);
    box(cx - 1, cy - 22, cx, cy - 15, 92, 80, 38);
    box(cx - 1, cy - 13, cx, cy - 12, 92, 80, 38);
  }
  disc(cx, cy, 7, c[0], c[1], c[2]);
  disc(cx - 2.5f, cy - 1.5f, 1.6f, 96, 96, 96);
  disc(cx + 2.5f, cy - 1.5f, 1.6f, 96, 96, 96);
  disc(cx - 2.5f, cy - 1.5f, .8f, 10, 10, 12);
  disc(cx + 2.5f, cy - 1.5f, .8f, 10, 10, 12);
  if (frightened) disc(cx, cy + 3, 1.5f, 14, 10, 12);
}
static void fence(int x0, int y, int posts) {
  box(x0, y - 6, x0 + posts * 8, y - 5, 46, 38, 30);
  for (int i = 0; i <= posts; i++) box(x0 + i * 8, y - 10, x0 + i * 8 + 1, y, 46, 38, 30);
}
// "No snakes": a board on a post, a snake's wiggle on it, crossed out.
static void sign(int cx, int cy) {
  box(cx - 1, cy - 14, cx + 1, cy, 44, 36, 28);
  box(cx - 13, cy - 34, cx + 13, cy - 14, 58, 50, 38);
  for (int i = -8; i <= 8; i++) disc(cx + i, cy - 24 + sinf(i * .8f) * 3, 1.3f, 26, 50, 32);
  stroke(cx - 10, cy - 31, cx + 10, cy - 17, 1.1f, 96, 32, 30);
}

static void paint(void) {
  // The ground, with a grain so faint that it only keeps it from being flat.
  seed = 20261012u;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) { int grain = chance(3); put(x, y, 15 + grain, 19 + grain, 24 + grain); }
  // Lanes between the homes, one across and one down, each a whole number of bends long so that it meets
  // itself at the edges.
  for (int i = 0; i < N; i++) {
    disc(i, 300 + sinf(i * PI2_VILLAGE / N * 2) * 46, 9, 25, 27, 30);
    disc(690 + sinf(i * PI2_VILLAGE / N * 3) * 38, i, 8, 25, 27, 30);
  }
  // The homes, their trees and fences, and those who live there going about their evening.
  static const int homes[11][2] = {{120, 190}, {300, 150}, {470, 230}, {860, 170}, {160, 470}, {420, 520}, {880, 500}, {110, 900}, {330, 940}, {560, 880}, {900, 930}};
  for (int i = 0; i < 11; i++) {
    house(homes[i][0], homes[i][1], i);
    if (i % 2) tree(homes[i][0] + 52, homes[i][1] + 4);
    if (i % 3 == 0) fence(homes[i][0] - 70, homes[i][1] + 6, 5);
    if (i % 4 != 2) little_food(homes[i][0] - 40 + chance(20), homes[i][1] + 14 + chance(10), i, false);
  }
  static const int trees[9][2] = {{600, 120}, {640, 150}, {760, 420}, {250, 330}, {60, 620}, {520, 400}, {960, 330}, {720, 960}, {40, 80}};
  for (int i = 0; i < 9; i++) tree(trees[i][0], trees[i][1]);
  sign(600, 560);
  sign(210, 620);
  // The snake: a long body across the whole village, through a fence and a house that was in its way.
  // It also meets itself at the edges, so it has no end: there is always more of it coming.
  fence(360, 742, 4);
  for (int i = 0; i < N; i++) {
    float y = 720 + sinf(i * PI2_VILLAGE / N * 2) * 54;
    bool band = (i / 22) % 2;
    disc(i, y, 23, band ? 20 : 24, band ? 42 : 50, band ? 28 : 33);
  }
  for (int i = 0; i < N; i += 3) disc(i, 720 + sinf(i * PI2_VILLAGE / N * 2) * 54 - 9, 5, 30, 58, 38);
  // What is left of the house: boards and a roof tile or two, and its fence posts knocked flat.
  for (int i = 0; i < 16; i++) {
    int x = 770 + chance(120), y = 640 + chance(46);
    stroke(x, y, x + chance(16) - 8, y + chance(10) - 5, 1.6f, 50 + chance(14), 38 + chance(8), 30);
  }
  roof(815, 640, 22, 12, 66, 32, 30);
  stroke(436, 752, 450, 760, 1.2f, 46, 38, 30);
  stroke(412, 754, 424, 764, 1.2f, 46, 38, 30);
  // And everyone near it, running for home.
  static const int running[9][2] = {{250, 640}, {300, 800}, {470, 640}, {540, 810}, {690, 620}, {730, 820}, {930, 650}, {960, 800}, {120, 800}};
  for (int i = 0; i < 9; i++) little_food(running[i][0], running[i][1], i + 2, true);
  painted = true;
}

const unsigned char* fun_village_pixels(void) {
  if (!painted) paint();
  return image;
}

static void write_to_file(void* file, void* data, int size) { fwrite(data, 1, (size_t)size, file); }

bool fun_village_ensure(void) {
  static bool written;
  if (written) return true;
  FILE* file = fopen(FUN_VILLAGE_FILE, "wb");
  if (!file) return false;
  bool done = stbi_write_png_to_func(write_to_file, file, N, N, 4, fun_village_pixels(), N * 4) && !ferror(file);
  written = !fclose(file) && done;
  return written;
}
