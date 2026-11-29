#ifndef FOOD_SHAPE_EDITOR_H
#define FOOD_SHAPE_EDITOR_H

#include "../user.h"

// The window in which the player draws their own food shape (the Custom food shader).
// Opens the custom-shape library; each drawing is edited from its own row.
void food_shape_editor_request(void);
void food_shape_editor_popup(void);
// The saved shape, drawn `side` pixels a side with its corner at `at`.
void food_shape_editor_draw_saved(ImDrawList* draw, ImVec2 at, float side, ImU32 color);
// The same for the Scared Face, the drawing that comes with the game.
void food_shape_editor_draw_face(ImDrawList* draw, ImVec2 at, float side, ImU32 color);

#endif
