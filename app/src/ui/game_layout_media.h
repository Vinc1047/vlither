#ifndef GAME_LAYOUT_MEDIA_H
#define GAME_LAYOUT_MEDIA_H

#include "../user.h"
#include "../game/game_layout.h"

// The native picker returns 1 on import, 0 on cancel, and -1 for an unreadable file.
int ui_layout_media_import(tenv* env, int slot, uint64_t* asset);
ImVec2 ui_layout_media_size(tenv* env, int slot, uint64_t asset);
bool ui_layout_media_draw(tenv* env, ImDrawList* draw, int slot, uint64_t asset, ImVec2 at, ImVec2 size);
void ui_layout_media_live(tenv* env, const game_layout* layout);
void ui_layout_media_shutdown(tenv* env);

#endif
