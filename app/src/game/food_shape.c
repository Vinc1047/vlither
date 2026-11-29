#include "food_shape.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <external/stb/stb_image.h>
#include "../../../thermite/src/external/stb/stb_image_write.h"

#ifdef _WIN32
#include <windows.h>
#endif

#define N FOOD_SHAPE_SIZE

static unsigned revision = 1;

// Nothing dark: food is drawn by adding its light to what is behind it, where black is nothing at all.
const unsigned char food_shape_palette[FOOD_SHAPE_COLORS][3] = {
    {0, 0, 0}, {255, 255, 255}, {255, 255, 255}, {255, 70, 70}, {255, 150, 50}, {255, 225, 60},
    {90, 230, 100}, {70, 220, 255}, {90, 130, 255}, {235, 100, 255}};

unsigned food_shape_revision(void) { return revision; }

void food_shape_dot(unsigned char* cells, int x, int y, int size, unsigned char value) {
  if (size < 1) size = 1;
  // An even size is centred between cells.
  float half = size * 0.5f, cx = x + (size % 2 ? 0.5f : 0), cy = y + (size % 2 ? 0.5f : 0);
  for (int py = y - size; py <= y + size; py++)
    for (int px = x - size; px <= x + size; px++) {
      if (px < 0 || py < 0 || px >= N || py >= N) continue;
      float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
      if (dx * dx + dy * dy <= half * half) cells[py * N + px] = value;
    }
}

void food_shape_line(unsigned char* cells, int x0, int y0, int x1, int y1, int size, unsigned char value) {
  int dx = abs(x1 - x0), dy = abs(y1 - y0), steps = dx > dy ? dx : dy;
  for (int i = 0; i <= steps; i++) {
    float t = steps ? (float)i / steps : 0;
    food_shape_dot(cells, (int)lroundf(x0 + (x1 - x0) * t), (int)lroundf(y0 + (y1 - y0) * t), size, value);
  }
}

void food_shape_circle(unsigned char* cells, int cx, int cy, float radius, int size, unsigned char value) {
  int steps = (int)(radius * 6.2831853f * 2) + 8;
  for (int i = 0; i < steps; i++) {
    float a = 6.2831853f * i / steps;
    food_shape_dot(cells, (int)lroundf(cx + cosf(a) * radius), (int)lroundf(cy + sinf(a) * radius), size, value);
  }
}

void food_shape_rectangle(unsigned char* cells, int x0, int y0, int x1, int y1, int size, unsigned char value) {
  food_shape_line(cells, x0, y0, x1, y0, size, value);
  food_shape_line(cells, x1, y0, x1, y1, size, value);
  food_shape_line(cells, x1, y1, x0, y1, size, value);
  food_shape_line(cells, x0, y1, x0, y0, size, value);
}

void food_shape_fill(unsigned char* cells, int x, int y, unsigned char value) {
  if (x < 0 || y < 0 || x >= N || y >= N) return;
  static int waiting[N * N];
  unsigned char from = cells[y * N + x], to = from == value ? 0 : value;
  if (from == to) return;
  int count = 0;
  cells[y * N + x] = to;
  waiting[count++] = y * N + x;
  while (count) {
    int at = waiting[--count], ax = at % N, ay = at / N;
    // Each cell is changed as it is put on the list, so it is put there once.
    if (ax > 0 && cells[at - 1] == from) { cells[at - 1] = to; waiting[count++] = at - 1; }
    if (ax < N - 1 && cells[at + 1] == from) { cells[at + 1] = to; waiting[count++] = at + 1; }
    if (ay > 0 && cells[at - N] == from) { cells[at - N] = to; waiting[count++] = at - N; }
    if (ay < N - 1 && cells[at + N] == from) { cells[at + N] = to; waiting[count++] = at + N; }
  }
}

void food_shape_default(unsigned char* cells) {
  memset(cells, 0, N * N);
  food_shape_circle(cells, N / 2, N / 2, N * 0.36f, 12, 1);
  food_shape_dot(cells, N / 2, N / 2, 34, 1);
}

bool food_shape_load(unsigned char* cells) {
  int w = 0, h = 0, c = 0;
  stbi_uc* data = stbi_load(FOOD_SHAPE_FILE, &w, &h, &c, 4);
  if (!data || w != N || h != N) {
    if (data) stbi_image_free(data);
    food_shape_default(cells);
    return false;
  }
  for (int i = 0; i < N * N; i++) {
    const stbi_uc* pixel = data + i * 4;
    cells[i] = 0;
    if (pixel[3] >= 128) cells[i] = FOOD_SHAPE_FOOD_COLOR;
    else if (pixel[0] >= 40 || pixel[1] >= 40 || pixel[2] >= 40) {
      // A fixed colour: the palette's nearest.
      int best = 0;
      for (int c = FOOD_SHAPE_FOOD_COLOR + 1; c < FOOD_SHAPE_COLORS; c++) {
        int dr = pixel[0] - food_shape_palette[c][0], dg = pixel[1] - food_shape_palette[c][1], db = pixel[2] - food_shape_palette[c][2];
        int distance = dr * dr + dg * dg + db * db;
        if (c == FOOD_SHAPE_FOOD_COLOR + 1 || distance < best) { best = distance; cells[i] = (unsigned char)c; }
      }
    }
  }
  stbi_image_free(data);
  return true;
}

// The image writer is built without files of its own (see killcam/clip_writer.c).
static void write_to_file(void* file, void* data, int size) { fwrite(data, 1, (size_t)size, file); }

static bool write_image(const char* path, const unsigned char* cells) {
  static unsigned char image[N * N * 4];
  // What the shader adds up: red, green and blue are the light of the fixed colours, and alpha is how much
  // of the food's own colour is added to it. Both stay right when the image is made smaller for far-off
  // food. The outermost cells stay empty, as the shape is drawn up to the edge of its square and no further.
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      unsigned char* pixel = image + (y * N + x) * 4;
      bool edge = x == 0 || y == 0 || x == N - 1 || y == N - 1;
      unsigned char value = edge || cells[y * N + x] >= FOOD_SHAPE_COLORS ? 0 : cells[y * N + x];
      bool fixed = value > FOOD_SHAPE_FOOD_COLOR;
      for (int c = 0; c < 3; c++) pixel[c] = fixed ? food_shape_palette[value][c] : 0;
      pixel[3] = value == FOOD_SHAPE_FOOD_COLOR ? 255 : 0;
    }
  FILE* file = fopen(path, "wb");
  if (!file) return false;
  bool written = stbi_write_png_to_func(write_to_file, file, N, N, 4, image, N * 4) && !ferror(file);
  return !fclose(file) && written;
}

bool food_shape_save(const unsigned char* cells) {
  if (!write_image(FOOD_SHAPE_FILE, cells)) return false;
  if (!++revision) revision = 1;
  return true;
}

// Something small and round that has seen what is coming: wide eyes looking up, worried brows, a wobbling
// mouth and a tear. Its body is in the food's own colour; what is dark on it is left empty.
void food_shape_face(unsigned char* cells) {
  const unsigned char body = FOOD_SHAPE_FOOD_COLOR, white = 2, tear = 7;
  memset(cells, 0, N * N);
  food_shape_dot(cells, 64, 66, 112, body);
  for (int side = -1; side <= 1; side += 2) {
    int x = 64 + side * 21;
    food_shape_dot(cells, x, 60, 36, white);
    // The pupils, turned up and inwards, each with a glint.
    food_shape_dot(cells, x - side * 3, 56, 19, 0);
    food_shape_dot(cells, x - side * 3 - 4, 51, 6, white);
    // The brows: highest in the middle of the face.
    food_shape_line(cells, 64 + side * 12, 29, 64 + side * 40, 40, 6, 0);
  }
  for (int k = 0; k < 4; k++) food_shape_line(cells, 50 + k * 7, k % 2 ? 91 : 96, 57 + k * 7, k % 2 ? 96 : 91, 5, 0);
  food_shape_dot(cells, 26, 84, 11, tear);
  food_shape_line(cells, 26, 84, 28, 74, 5, tear);
}

bool food_shape_face_ensure(void) {
  // Written anew once every time the game runs, so that it is the face of this version.
  static bool written;
  if (written) return true;
  static unsigned char cells[N * N];
  food_shape_face(cells);
  written = write_image(FOOD_FACE_FILE, cells);
  return written;
}

bool food_shape_ensure(void) {return food_shape_library_ensure();}

#include "food_shape_library.inc"
