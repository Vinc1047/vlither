/*
 * File:   app/src/killcam/killcam.h
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - Kill Cam and My Clips; clips are listed per signed-in account (killcam_clip_owner_set)
 */
// Kill Cam: while the player is in a game the finished frames are copied off
// the GPU at a reduced size and rate, compressed on a background thread and
// kept for a few seconds. A kill turns the seconds around it into a clip on
// disk; after the game the clips are offered for saving.
#ifndef KILLCAM_H
#define KILLCAM_H

#define CLIP_FOLDER "app/res/user/clips"
#include <thermite.h>

const char* killcam_recording_nick(const tenv* env);
const char* killcam_recording_skin(const tenv* env);
void killcam_init(tenv* env);
void killcam_destroy(tenv* env);
// Once per frame, inside the ImGui frame: watches for kills and the end of a
// game, and draws the Kill Cam window, Clips this Session and the toast.
void killcam_update(tenv* env);
// The player's snake died: a moment for the timeline of the clips that hold it.
void killcam_note_death(void);
// While a game is being recorded with Record Laser or Record Crosshair off:
// that one must be drawn after the recorder has taken its copy of the frame,
// so that it reaches the screen and not the clip.
bool killcam_keeps_out_laser(void);
bool killcam_keeps_out_crosshair(void);
// Save That in this game, for the hotkey list: how often it was used and how
// often it may be (0: as often as wanted). False when the account has none
// (it is not verified).
bool killcam_save_that_allowance(int* used, int* limit);
// Settings: the button that opens the Kill Cam window.
void killcam_settings_button(tenv* env, float width);
// The main menu's My Clips button, shown while Kill Cam is on or a clip is
// saved. Returns whether it was drawn.
bool killcam_menu_button(tenv* env, float width);
// My Clips is per account: a clip saved now (path or file name in the clips folder) belongs to the account signed in.
void killcam_clip_owner_set(const char* path);
#endif
