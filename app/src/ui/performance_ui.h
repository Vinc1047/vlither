#ifndef UI_PERFORMANCE_UI_H
#define UI_PERFORMANCE_UI_H
#include "../user.h"
// Call once per frame. playing: the player's snake is alive in a game; now: the
// frame's time in seconds; bottleneck: what holds the frame rate back (see
// vlither_bottleneck). A game that ends is added to the performance history.
void performance_tick(bool playing, double now, int bottleneck);
// The main menu's "System Bottleneck" label, under the version, and the window
// it opens with the average FPS of the last games.
void ui_performance_label(tenv* env);
#endif
