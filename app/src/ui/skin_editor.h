#ifndef UI_SKIN_EDITOR_H
#define UI_SKIN_EDITOR_H
#include <thermite.h>
#include <stddef.h>
void ui_skin_editor_init(tenv* env);
void ui_skin_editor_destroy(tenv* env);
void ui_skin_editor(tenv* env);
void ui_skin_editor_remember_used(tenv* env);
// Adds a skin seen in a game to My Skins: its colour groups in order when it is a
// custom skin (length > 0), else the default skin. 1 added, 0 it was there already, -1 the list is full.
int ui_skin_editor_add_saved(tenv* env,const char* name,const unsigned char* groups,int length,int default_skin,int accessory);
void ui_skin_editor_saved_picker(tenv* env,char* name,size_t name_cap,char* code,size_t code_cap);
int ui_skin_editor_saved_count(void);
int ui_skin_editor_recent_count(void);
bool ui_skin_editor_skin_entry(tenv* env,bool recent,int i,char* name,size_t name_cap,char* code,size_t code_cap,int* accessory);
// The saved (My Skins) and recent skins as plain entries, read and replaced whole by the per-account sync
// (social_ui client_data_ui.inc, 2026-11-23). custom: code is the skin; else default_skin. accessory 255: none.
typedef struct skin_sync_entry { char name[32]; char code[257]; bool custom; unsigned char default_skin, accessory; long long created_at; } skin_sync_entry;
int ui_skin_editor_sync_get(bool recent,skin_sync_entry* out,int max);
void ui_skin_editor_sync_set(bool recent,const skin_sync_entry* in,int count);
bool ui_skin_editor_saved_picker_ex(tenv* env,char* name,size_t name_cap,char* code,size_t code_cap,int* default_skin,int* accessory);
#endif
