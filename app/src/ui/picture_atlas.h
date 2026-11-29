// Small pictures the interface draws from pixels it holds in memory (avatars,
// clan icons and banners, stream and clip thumbnails) kept on the GPU in one
// shared texture, so each is drawn as a single textured quad instead of one
// rectangle per pixel.
#ifndef PICTURE_ATLAS_H
#define PICTURE_ATLAS_H
#include "../user.h"

// Draws w x h RGBA pixels scaled into min..max on draw; rounding rounds the
// corners (half the width makes a circle). Returns false when the picture is
// not on the GPU: it was only now queued (it will be there next frame), or it
// does not fit. The caller then draws it the old way.
bool picture_atlas_draw(ImDrawList* draw, const uint32_t* pixels, int w, int h, ImVec2 min, ImVec2 max, float rounding);
// Immutable pictures may retain their hash. Initialize to zero and clear it whenever the pixels change.
bool picture_atlas_draw_cached(ImDrawList* draw,const uint32_t* pixels,int w,int h,ImVec2 min,ImVec2 max,float rounding,uint64_t* cached_hash);
// The same picture on any four corners (top left, top right, bottom right, bottom left of the picture),
// tinted with color: for one that is turned, such as a snake's tag.
bool picture_atlas_draw_quad(ImDrawList* draw, const uint32_t* pixels, int w, int h, ImVec2 top_left, ImVec2 top_right, ImVec2 bottom_right, ImVec2 bottom_left, ImU32 color);
// Once per frame, before anything is drawn: uploads the pictures queued since the last call.
void picture_atlas_flush(tenv* env);
void picture_atlas_destroy(tenv* env);
#endif
