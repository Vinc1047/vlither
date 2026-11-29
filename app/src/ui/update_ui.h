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
#endif
