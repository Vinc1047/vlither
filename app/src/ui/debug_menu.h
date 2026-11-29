// Debug Menu: opened with the "(!) Debug Menu" button in the main menu's lower
// right corner. Its Stats History draws the account's counters (deaths, kills,
// BattleDome results, scores) over up to 30 days, from a file the game keeps on
// this computer, so a counter that goes wrong can be seen and dated.
#ifndef UI_DEBUG_MENU_H
#define UI_DEBUG_MENU_H
#include "../user.h"
// Once per frame: notes the counters down when they change.
void debug_stats_tick(tenv* env);
// The main menu: the button, and the window it opens.
void ui_debug_menu(tenv* env);
#endif
