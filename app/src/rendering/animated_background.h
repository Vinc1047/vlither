// A background that moves: a GIF, or an MP4 (Windows, through Media Foundation), read from the background's file,
// its frames put on a texture of its own as their time comes, over and over.
#ifndef ANIMATED_BACKGROUND_H
#define ANIMATED_BACKGROUND_H

#include <stdbool.h>
#include "texture.h"

typedef struct animated_background animated_background;

// Whether the file is a GIF or an MP4 (told by its first bytes, whatever its name).
bool animated_background_file(const char* path);
// Starts one: NULL when the file cannot be read. *tex is its texture, which the caller keeps and destroys like any
// other (after animated_background_close).
animated_background* animated_background_open(tcontext* ctx, const char* path, texture** tex);
// Once a frame, before what is drawn with it: the frame due now onto its texture.
void animated_background_update(tcontext* ctx, animated_background* a);
// Stops it; its texture stays (the caller destroys it).
void animated_background_close(tcontext* ctx, animated_background* a);

// A texture of w x h that frames are put on by hand (the Clip Repository's player), black at first. Closed with
// animated_background_close; its texture is the caller's, as above.
animated_background* animated_texture_create(tcontext* ctx, int w, int h, texture** tex);
void animated_texture_upload(tcontext* ctx, animated_background* a, const uint8_t* rgba);

#endif
