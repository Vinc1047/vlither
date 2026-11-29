#ifndef TOUCH_CONTROLS_H
#define TOUCH_CONTROLS_H
// The Android client's in-game touch controls (apk-implementation/pc-port/android_touch.c): a joystick or the finger
// steers (through the cursor, as the mouse does on PC), a boost button or a second finger boosts, and two fingers
// or the zoom buttons zoom. Nothing on PC.
#ifdef __ANDROID__
#include <stdbool.h>
struct tenv;
// Each frame of a game, from ui_overlay: playing while the player's own snake is alive. Draws the controls.
void touch_controls_frame(struct tenv* env, bool playing);
// Whether a finger boosts the snake now.
bool touch_controls_boost(void);
// The zoom the fingers asked for since the last call, as a factor (1 for none).
float touch_controls_take_zoom(void);
// The Menu button that stands where the PC lists its hotkeys (at y in the game's window), with Restart, Quit and
// the hotkeys' switches; Back opens it too. Gives where the next thing goes below it.
float touch_controls_menu(struct tenv* env, float y);
#else
#define touch_controls_frame(env, playing) ((void)0)
#define touch_controls_boost() false
#define touch_controls_take_zoom() 1.0f
#endif
#endif
