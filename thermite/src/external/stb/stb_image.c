#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "stb_gif_frames.h"
// A GIF read a frame at a time (stb_image's own loader puts every frame in memory at once): only the frame shown and
// the two before it (a frame may be drawn over the one two back) are kept.
struct stbi_gif_reader {
  stbi__context s;
  stbi__gif g;
  stbi_uc *one_back, *two_back;
  int frames;
};
stbi_gif_reader* stbi_gif_open(const unsigned char* bytes, int len) {
  stbi_gif_reader* r = (stbi_gif_reader*)calloc(1, sizeof(stbi_gif_reader));
  if (!r) return NULL;
  stbi__start_mem(&r->s, bytes, len);
  if (!stbi__gif_test(&r->s)) { free(r); return NULL; }
  return r;
}
const unsigned char* stbi_gif_next(stbi_gif_reader* r, int* w, int* h, int* delay) {
  int comp = 0;
  stbi_uc* u = stbi__gif_load_next(&r->s, &r->g, &comp, 4, r->frames >= 2 ? r->two_back : NULL);
  if (!u || u == (stbi_uc*)&r->s) return NULL;
  size_t stride = (size_t)r->g.w * r->g.h * 4;
  if (!r->one_back) {
    r->one_back = (stbi_uc*)malloc(stride);
    r->two_back = (stbi_uc*)malloc(stride);
    if (!r->one_back || !r->two_back) return NULL;
  }
  stbi_uc* t = r->two_back;
  r->two_back = r->one_back;
  r->one_back = t;
  memcpy(r->one_back, u, stride);
  r->frames++;
  *w = r->g.w;
  *h = r->g.h;
  *delay = r->g.delay;
  return u;
}
void stbi_gif_close(stbi_gif_reader* r) {
  if (!r) return;
  STBI_FREE(r->g.out);
  STBI_FREE(r->g.history);
  STBI_FREE(r->g.background);
  free(r->one_back);
  free(r->two_back);
  free(r);
}
