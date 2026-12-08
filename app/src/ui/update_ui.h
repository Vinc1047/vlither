/*
 * File:   app/src/ui/update_ui.h
 * Author: Vinc1047
 * Added:  before 2026-12-05
 * Last Edited by: Vinc1047 [2026-12-05]
 *
 * Notes:
 *  - update prompt, changelog and developer notice
 */
#ifndef UI_UPDATE_UI_H
#define UI_UPDATE_UI_H
#include "../user.h"
// The update prompt and download progress; call once per frame.
void ui_update(tenv* env);
// Whether another version is published and not yet downloaded.
bool ui_update_available(void);
// Offers a postponed update again.
void ui_update_prompt(void);
// Whether there is a changelog to read, and showing it again.
bool ui_changelog_exists(void);
void ui_changelog_open(void);
// One of the modals above was up last frame (Social's main menu popups wait for it).
bool ui_update_modal_up(void);
#endif
