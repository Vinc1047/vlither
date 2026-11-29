// The Clip Repository's player: an MP4 the game fetched (killcam/clip_upload.c), played with its sound. Windows only
// (Media Foundation decodes it); elsewhere nothing opens. The picture is decoded on a thread of its own and kept on a
// texture; the sound is decoded whole when it opens (a clip is a minute at most) and played through the sound card.
#ifndef CLIP_VIEWER_H
#define CLIP_VIEWER_H
#include <stdbool.h>
#include "../rendering/texture.h"

typedef struct clip_viewer clip_viewer;

// Starts reading the file; NULL when it cannot be. It plays once it is ready.
clip_viewer* clip_viewer_open(const char* path);
// The same without sound (a preview). Also reads the Kill Cam's own clips (Motion JPEG AVIs).
clip_viewer* clip_viewer_open_muted(const char* path);
void clip_viewer_close(tcontext* ctx, clip_viewer* v);
// Once a frame, before drawing: the frame due goes onto the texture. 1 ready, 0 still opening, -1 failed.
int clip_viewer_update(tcontext* ctx, clip_viewer* v);
// The texture (NULL until ready) and the picture's size.
texture* clip_viewer_texture(const clip_viewer* v, int* w, int* h);
double clip_viewer_duration(const clip_viewer* v);
double clip_viewer_position(const clip_viewer* v);
bool clip_viewer_playing(const clip_viewer* v);
void clip_viewer_play(clip_viewer* v, bool play);
void clip_viewer_seek(clip_viewer* v, double seconds);
// Dragging the playhead: the picture follows silently; the end of the drag plays on from there (if it was playing).
void clip_viewer_scrub(clip_viewer* v, double seconds);
void clip_viewer_scrub_end(clip_viewer* v);
// 0 to 1.
void clip_viewer_volume(clip_viewer* v, float volume);
// "--clip-view-test <mp4>": plays a file for two seconds without a window and prints what it got. 0 when it played.
int clip_viewer_test(const char* path);
#endif
