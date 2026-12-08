/*
 * File:   app/src/game/touch_controls.h
 * Author: Vinc1047
 * Added:  2026-11-28
 * Last Edited by: Vinc1047 [2026-12-02]
 *
 * Notes:
 *  - the Android side is apk-implementation/pc-port/android_touch.c (controls) and android_glfw.c (devices)
 *  - on PC everything here is a macro: a keyboard and a mouse are always there, nothing is drawn
 */
#ifndef TOUCH_CONTROLS_H
#define TOUCH_CONTROLS_H
// The Android client's in-game touch controls: a joystick or the finger steers (through the cursor, as the mouse
// does on PC), a boost button or a second finger boosts, and two fingers or the zoom buttons zoom.
#include <stdbool.h>
struct tenv;
#ifdef __ANDROID__
// Each frame of a game: playing while the player's own snake is alive. Draws the controls.
void touch_controls_frame(struct tenv* env, bool playing);
void touch_controls_draw(struct tenv* env);
// Whether a finger boosts the snake now.
bool touch_controls_boost(void);
// The zoom the fingers asked for since the last call, as a factor (1 for none).
float touch_controls_take_zoom(void);
// The Menu button that stands where the PC lists its hotkeys (at y in the game's window), with Restart, Quit and
// the hotkeys' switches; Back opens it too. Gives where the next thing goes below it.
float touch_controls_menu(struct tenv* env, float y);
// Whether a hardware keyboard / a mouse (or touchpad) is attached. Hotkeys and mouse-button settings need them.
bool touch_controls_keyboard(void);
bool touch_controls_mouse(void);
// Where the laser and the crosshair point while touch steers: a little ahead of the snake, or under the finger
// in finger steering. False (at left as it was) while a mouse is used or outside a game.
bool touch_controls_aim(struct tenv* env, float at[2]);
// The current editor surface consumes drags immediately. Pinch-enabled surfaces get wheel events.
void touch_controls_canvas(bool pinch);
// Customize Positions (Settings -> General -> Mobile): drag the controls where they suit.
void touch_controls_edit_open(struct tenv* env);
void touch_controls_editor(struct tenv* env);
void touch_controls_shape_editor(struct tenv* env, bool open);
#else
#define touch_controls_canvas(pinch) ((void)0)
#define touch_controls_frame(env, playing) ((void)0)
#define touch_controls_draw(env) ((void)0)
#define touch_controls_boost() false
#define touch_controls_take_zoom() 1.0f
#define touch_controls_keyboard() true
#define touch_controls_mouse() true
#define touch_controls_aim(env, at) ((void)(env), (void)(at), false)
#endif
#endif
