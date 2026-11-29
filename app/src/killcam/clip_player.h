// The game's own player for Kill Cam clips: the picture, play in either
// direction, the speed, and a timeline that marks the clip's moments (a kill,
// the death) so they can be jumped to. Parts of a clip can be cut out and its
// picture cropped; the result is saved as a clip of its own. Frames are read
// and decoded on a thread of their own, and so is the saving.
#ifndef CLIP_PLAYER_H
#define CLIP_PLAYER_H
#include "../user.h"

// Opens a clip. owner names the window that asked: that one draws the player.
void clip_player_open(const char* path, const char* title, int owner);
void clip_player_close(void);
// The clip was renamed, or (to NULL) deleted, while it may be playing.
void clip_player_moved(const char* from, const char* to);
// Inside the owner's window, every frame: the player, on top of it, while it is open.
void clip_player_window(int owner);
// Once per frame, before anything is drawn: the frame to show goes to the GPU.
void clip_player_flush(tenv* env);
// Whether the signed-in account is verified: an edit saved by one that is not carries a mark.
void clip_player_set_verified(bool verified);
// True once after an edited clip was saved into the clips folder: the list of clips has grown.
bool clip_player_take_saved(void);
// The file of the edit saved last ("clips/...", "" for none), and whether the player is open.
const char* clip_player_saved_target(void);
bool clip_player_is_open(void);
// Library management without opening or modifying a clip.
void clip_player_music_library(void);
void clip_player_music_library_stop(void);
void clip_player_destroy(tenv* env);
#endif
