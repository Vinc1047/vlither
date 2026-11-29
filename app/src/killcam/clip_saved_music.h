#ifndef CLIP_SAVED_MUSIC_H
#define CLIP_SAVED_MUSIC_H
#include <stdbool.h>
#include <stddef.h>
typedef struct {char path[260],name[128];} clip_saved_song;
bool clip_saved_music_start(const char* source,const char* title);
bool clip_saved_music_busy(void);
bool clip_saved_music_result(unsigned* seen,bool* okay);
int clip_saved_music_list(clip_saved_song* songs,int capacity);
void clip_saved_music_destroy(void);
// PCM extraction shared by the background worker and regression checks.
bool clip_saved_music_write(const char* source,const char* target);
#endif
