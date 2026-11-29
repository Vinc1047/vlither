#ifndef CLIP_DELETE_CONFIRM_H
#define CLIP_DELETE_CONFIRM_H
#include <stdbool.h>
// Call every frame outside row ID scopes. True only on confirmation or an active 30-minute opt-out.
bool ui_clip_delete_confirm(const char* id,bool requested,const char* description);

bool ui_clip_delete_confirm_required(const char* id,bool requested,const char* description);

#endif
