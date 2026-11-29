#ifndef UI_OVERLAY_H
#define UI_OVERLAY_H

#include <thermite.h>

void ui_overlay(tenv* env);
bool ui_overlay_top10_anchor(float* x,float* y);
// The minimap and the top ten without the rest of the overlay (Hide UI, at its second press).
void ui_overlay_minimap_only(tenv* env);
// The Assist laser alone (Hide UI leaves it on).
void ui_overlay_laser(tenv* env);
// The Assist laser of this frame when it was left for after the recorder's copy
// (Record Laser off): its two ends, colour and thickness, handed over once.
bool ui_overlay_take_laser(float from[2], float to[2], unsigned* color, float* thickness);

#endif