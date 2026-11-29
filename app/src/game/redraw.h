#ifndef REDRAW_H
#define REDRAW_H

#include <thermite.h>

void redraw(tenv* env);
// Screen pixels the followed snake is drawn below the middle of the screen (Pepe Run's game preview), 0 normally.
extern float redraw_camera_offset_y;
// Race hints, for the settings: the lead (in widths) a swipe needs between two small snakes at the usual speed
// side by side, apart widths between their middles, NAN for none up to three widths.
struct user_settings;
float race_hint_lead_needed(const struct user_settings* usrs, float apart);

#endif