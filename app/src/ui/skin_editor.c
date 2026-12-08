#include "../game/touch_controls.h"
#include "../native_dialog.h"
#include "../external/mongoose.h"
#include "../localization.h"
#include "skin_editor.h"
#include "tour.h"
#include "social_ui.h"
#include "settings.h"
#ifndef igButton
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#endif

#include <string.h>
#include <stdio.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <commdlg.h>
#define SKIN_DIALOG_PATH_MAX MAX_PATH
#else
#define SKIN_DIALOG_PATH_MAX 1024
#endif

#include "../user.h"
#include "popup_utils.h"
#include "skin_selection.h"
#include "skin_preview.h"
#include "setting_preview.h"
#include "../game/preview_world.h"
#include "../imgui_setup.h"

int skin_code_filter(ImGuiInputTextCallbackData* data) {
  if(data->EventChar>='A'&&data->EventChar<='Z')data->EventChar+='a'-'A';
  return !((data->EventChar >= 'a' && data->EventChar <= 'z') ||
           (data->EventChar == '-') || (data->EventChar == ',') ||
           (data->EventChar >= '0' && data->EventChar <= '9'));
}

#define MAX_SAVED_SKINS 256
#define SAVED_SKIN_NAME_LEN 31
#define SAVED_SKINS_FILE "app/res/user/saved_skins.dat"

typedef struct saved_skin {
  char name[SAVED_SKIN_NAME_LEN + 1];
  char skin_code[MAX_SKIN_CODE_LEN + 1];
  bool custom_skin;
  uint8_t default_skin;
  uint8_t accessory;
  time_t created_at;
} saved_skin;

typedef struct legacy_saved_skin {
  char name[SAVED_SKIN_NAME_LEN + 1];
  char skin_code[MAX_SKIN_CODE_LEN + 1];
  bool custom_skin;
  uint8_t default_skin;
  uint8_t accessory;
} legacy_saved_skin;

static saved_skin saved_skins[MAX_SAVED_SKINS];
static int saved_skin_count = 0;

static void write_saved_skins(void);
static void load_saved_skins(void) {
  FILE* f = fopen(SAVED_SKINS_FILE, "rb");
  if (f == NULL) return;
  fread(&saved_skin_count, sizeof(saved_skin_count), 1, f);
  if (saved_skin_count < 0 || saved_skin_count > MAX_SAVED_SKINS) {
    saved_skin_count = 0;
    fclose(f);
    return;
  }
  fseek(f, 0, SEEK_END);
  long file_size = ftell(f);
  fseek(f, sizeof(saved_skin_count), SEEK_SET);
  if (file_size == (long)(sizeof(saved_skin_count) +
                          saved_skin_count * sizeof(legacy_saved_skin))) {
    legacy_saved_skin legacy[MAX_SAVED_SKINS] = {0};
    fread(legacy, sizeof(legacy[0]), saved_skin_count, f);
    for (int i = 0; i < saved_skin_count; i++) {
      memcpy(&saved_skins[i], &legacy[i], sizeof(legacy[i]));
      saved_skins[i].created_at = 0;
    }
    fclose(f);
    write_saved_skins();
    return;
  }
  fread(saved_skins, sizeof(saved_skins[0]), saved_skin_count, f);
  fclose(f);
}

static void write_saved_skins(void) {
  FILE* f = fopen(SAVED_SKINS_FILE, "wb");
  if (f == NULL) return;
  fwrite(&saved_skin_count, sizeof(saved_skin_count), 1, f);
  fwrite(saved_skins, sizeof(saved_skins[0]), saved_skin_count, f);
  fclose(f);
}

static bool choose_skin_text_file(char* path, size_t size, bool save) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  OPENFILENAMEW dialog = {0};
  wchar_t selected[1024]={0},filter[512]={0},skin_type[180],all_type[180];
  LocalizeNativeText("TEXT_SKIN_FILE_TYPE",skin_type,180);LocalizeNativeText("TEXT_ALL_FILE_TYPE",all_type,180);
  size_t index=0;wcscpy(filter+index,skin_type);index+=wcslen(skin_type)+1;wcscpy(filter+index,save?L"*.txt":L"*.txt;*.ntlmod");index+=save?6:15;wcscpy(filter+index,all_type);index+=wcslen(all_type)+1;wcscpy(filter+index,L"*.*");
  path[0] = '\0';
  dialog.lStructSize = sizeof(dialog);
  dialog.lpstrFile = selected;
  dialog.nMaxFile = 1024;
  dialog.lpstrFilter = filter;
  dialog.lpstrDefExt = L"txt";
  // OFN_NOCHANGEDIR: the dialog must not move the working directory, or every
  // later file under app/res (the saved skins included) is written nowhere.
  dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
  bool ok=save?native_save_file(&dialog)!=0:native_open_file(&dialog)!=0;
  if(!ok)return false;
#ifdef __ANDROID__
  return WideCharToMultiByte(CP_UTF8,0,selected,-1,path,(int)size,NULL,NULL)>0;
#else
  /* Keep existing narrow file-I/O paths in the same Windows code page. */
  BOOL substituted=false;int copied=GetACP()==CP_UTF8?WideCharToMultiByte(CP_UTF8,0,selected,-1,path,(int)size,NULL,NULL):WideCharToMultiByte(CP_ACP,WC_NO_BEST_FIT_CHARS,selected,-1,path,(int)size,NULL,&substituted);
  return copied>0&&!substituted;
#endif
#else
  (void)path; (void)size; (void)save;
  return false;
#endif
}

static bool export_saved_skins(const char* path) {
  FILE* f = fopen(path, "w");
  if (f == NULL) return false;
  fprintf(f, "# Vlither Extended saved skins\n");
  for (int i = 0; i < saved_skin_count; i++)
    fprintf(f, "%s\t%s\t%d\t%u\t%u\t%lld\n", saved_skins[i].name,
            saved_skins[i].skin_code, saved_skins[i].custom_skin,
            saved_skins[i].default_skin, saved_skins[i].accessory,
            (long long)saved_skins[i].created_at);
  bool ok = !ferror(f);
  return fclose(f) == 0 && ok;
}

static int import_saved_skins(const char* path) {
  FILE* f = fopen(path, "r");
  if (f == NULL) return 0;
  char line[512];
  bool changed = false;
  int new_skins = 0;
  while (fgets(line, sizeof(line), f) != NULL) {
    saved_skin imported = {0};
    unsigned int skin = 0, accessory = 0;
    long long created = 0;
    int custom = 0;
    if (line[0] == '#') continue;
    char* code = strchr(line, '\t');
    char* values = code ? strchr(code + 1, '\t') : NULL;
    if (!values || code == line || code - line > SAVED_SKIN_NAME_LEN ||
        values - code - 1 > MAX_SKIN_CODE_LEN ||
        sscanf(values + 1, "%d\t%u\t%u\t%lld", &custom, &skin, &accessory, &created) != 4 ||
        (custom && values == code + 1)) continue;
    // Defaults can have an empty code, so keep both tabs when reading the row.
    memcpy(imported.name, line, code - line);
    memcpy(imported.skin_code, code + 1, values - code - 1);
    imported.custom_skin = custom != 0;
    imported.default_skin = (uint8_t)skin;
    imported.accessory = (uint8_t)accessory;
    imported.created_at = created != 0 ? (time_t)created : time(NULL);
    int slot = saved_skin_count;
    bool identical = false;
    for (int i = 0; i < saved_skin_count; i++) {
      if (strcmp(saved_skins[i].name, imported.name) != 0) continue;
      if (strcmp(saved_skins[i].skin_code, imported.skin_code) == 0) {
        identical = true;
        break;
      }
      slot = i;
    }
    if (identical) continue;
    if (slot < MAX_SAVED_SKINS) {
      saved_skins[slot] = imported;
      if (slot == saved_skin_count) {
        saved_skin_count++;
        new_skins++;
      }
      changed = true;
    }
  }
  fclose(f);
  if (changed) write_saved_skins();
  return new_skins;
}

// A skin export of the NTL Mod: Base64 of a URL-encoded JSON array with one
// {"s":"<8 header numbers>,<count>,<colour>,<count>,<colour>...","c":<cosmetic>}
// per skin. The colour numbers are the game's own, so each run becomes that
// many letters of the skin code. Skins already saved are skipped.
static int import_ntl_skins(const game_data* gdata, const char* path) {
  FILE* f = fopen(path, "rb");
  if (f == NULL) return 0;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (size <= 0 || size > 4 * 1024 * 1024) { fclose(f); return 0; }
  char *raw = malloc(size + 1), *decoded = malloc(size + 1), *json = malloc(size + 1);
  int new_skins = 0;
  if (raw && decoded && json) {
    size_t length = fread(raw, 1, size, f);
    while (length > 0 && (unsigned char)raw[length - 1] <= ' ') length--;
    size_t bytes = mg_base64_decode(raw, length, decoded, size + 1);
    int json_length = bytes > 0 ? mg_url_decode(decoded, bytes, json, size + 1, 0) : -1;
    struct mg_str list = mg_str_n(json, json_length > 0 ? json_length : 0), item;
    size_t next = 0;
    int number = 0;
    while (saved_skin_count < MAX_SAVED_SKINS && (next = mg_json_next(list, next, NULL, &item)) > 0) {
      number++;
      char* runs = mg_json_get_str(item, "$.s");
      if (runs == NULL) continue;
      saved_skin imported = {.custom_skin = true, .accessory = NO_ACCESSORY, .created_at = time(NULL)};
      size_t code_length = 0;
      bool valid = true;
      long count = 0;
      int index = 0;
      for (char* at = runs; valid && *at;) {
        char* end;
        long value = strtol(at, &end, 10);
        if (end == at) { valid = false; break; }
        // The first eight numbers are a header; then (count, colour) pairs.
        if (index >= 8) {
          if ((index & 1) == 0) count = value;
          else if (value < 0 || value >= NUM_COLOR_GROUPS || count < 1) valid = false;
          else for (long k = 0; k < count && code_length < MAX_SKIN_CODE_LEN; k++) imported.skin_code[code_length++] = gdata->ntl_cg_map[value];
        }
        index++;
        at = end;
        if (*at == ',') at++;
      }
      mg_free(runs);
      if (!valid || index < 10 || (index & 1) || code_length == 0) continue;
      long cosmetic = mg_json_get_long(item, "$.c", -1);
      if (cosmetic >= 0 && cosmetic < NUM_ACCESSORIES) imported.accessory = (uint8_t)cosmetic;
      bool saved = false;
      for (int i = 0; i < saved_skin_count; i++)
        if (saved_skins[i].custom_skin && strcmp(saved_skins[i].skin_code, imported.skin_code) == 0) saved = true;
      if (saved) continue;
      snprintf(imported.name, sizeof(imported.name), "NTL Skin %d", number);
      saved_skins[saved_skin_count++] = imported;
      new_skins++;
    }
  }
  fclose(f);
  free(raw);free(decoded);free(json);
  if (new_skins) write_saved_skins();
  return new_skins;
}

void ui_skin_editor_init(tenv* env) { load_saved_skins(); }

int ui_skin_editor_add_saved(tenv* env,const char* name,const unsigned char* groups,int length,int default_skin,int accessory) {
  game_data* gdata = &((tuser_data*)env->usr)->gdata;
  saved_skin added = {0};
  for (int i = 0; i < length && i < MAX_SKIN_CODE_LEN; i++)
    if (groups[i] < NUM_COLOR_GROUPS && gdata->ntl_cg_map[groups[i]]) added.skin_code[strlen(added.skin_code)] = gdata->ntl_cg_map[groups[i]];
  added.custom_skin = added.skin_code[0] != '\0';
  added.default_skin = (uint8_t)default_skin;
  added.accessory = accessory >= 0 && accessory < NUM_ACCESSORIES ? (uint8_t)accessory : 0;
  added.created_at = time(NULL);
  snprintf(added.name, sizeof(added.name), "%s", name);
  // The saved skins travel as tab separated lines: nothing in a name may break one.
  for (char* c = added.name; *c; c++)
    if ((unsigned char)*c < 32) *c = ' ';
  for (int i = 0; i < saved_skin_count; i++) {
    const saved_skin* held = &saved_skins[i];
    if (held->custom_skin == added.custom_skin && held->accessory == added.accessory &&
        (added.custom_skin ? !strcmp(held->skin_code, added.skin_code) : held->default_skin == added.default_skin))
      return 0;
  }
  if (saved_skin_count >= MAX_SAVED_SKINS) return -1;
  saved_skins[saved_skin_count++] = added;
  write_saved_skins();
  return 1;
}
// The saved skins as one table, shared by every My Skins window. A row
// highlights and is clicked as a whole; the skin in use stays marked.
// Returns the clicked row, or -1.
static void saved_skins_popup_size(void) {
  ImVec2 work = igGetMainViewport()->WorkSize;
  ImVec2 limit = {fmaxf(1, work.x - 16), fmaxf(1, work.y - 16)};
  igSetNextWindowSize((ImVec2){fminf(1100, limit.x), fminf(560, limit.y)}, ImGuiCond_Appearing);
  igSetNextWindowSizeConstraints((ImVec2){fminf(900, limit.x), fminf(400, limit.y)}, limit, NULL, NULL);
}

static int saved_skins_table(tenv* env,float height,bool current_custom,const char* current_code,int current_default){
  int picked=-1;const float row_height=46,font=igGetFontSize(),text_offset=(row_height-font)*.5f;
  if(!saved_skin_count){
    ui_social_begin_child("saved_skins_empty",(ImVec2){0,height},ImGuiChildFlags_Borders,0);
    ImVec2 room,size;igGetContentRegionAvail(&room);const char* empty=LocalizeText("TEXT_NO_SAVED_SKINS_335F181E");igCalcTextSize(&size,empty,NULL,false,-1);
    igSetCursorPos((ImVec2){igGetCursorPosX()+(room.x-size.x)*.5f,igGetCursorPosY()+(room.y-size.y)*.5f});igTextDisabled("%s",empty);
    igEndChild();return -1;
  }
  igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){10,0});
  igPushStyleColor_Vec4(ImGuiCol_HeaderHovered,(ImVec4){.30f,.56f,.96f,.20f});
  igPushStyleColor_Vec4(ImGuiCol_HeaderActive,(ImVec4){.30f,.56f,.96f,.34f});
  igPushStyleColor_Vec4(ImGuiCol_Header,(ImVec4){.24f,.78f,.45f,.16f});
  if(igBeginTable("saved_skins_table",5,ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollY|ImGuiTableFlags_BordersOuter|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_PadOuterX,(ImVec2){0,height},0)){
    igTableSetupScrollFreeze(0,1);
    igTableSetupColumn(LocalizeText("TEXT_PREVIEW_324B134F"),ImGuiTableColumnFlags_WidthFixed,350,0);
    igTableSetupColumn(LocalizeText("TEXT_NAME_DCD1D522"),ImGuiTableColumnFlags_WidthFixed,170,0);
    igTableSetupColumn(LocalizeText("TEXT_SKIN_CODE_EA2F5EFC"),ImGuiTableColumnFlags_WidthStretch,0,0);
    igTableSetupColumn(LocalizeText("TEXT_DATE_CREATED_FFB2623A"),ImGuiTableColumnFlags_WidthFixed,140,0);
    igTableSetupColumn(LocalizeText("TEXT_ACTION_64CFF131"),ImGuiTableColumnFlags_WidthFixed,76,0);
    igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){10,6});igTableHeadersRow();igPopStyleVar(1);
    for(int i=0;i<saved_skin_count;i++){
      const saved_skin* skin=&saved_skins[i];
      bool current=skin->custom_skin==current_custom&&(skin->custom_skin?current_code&&!strcmp(skin->skin_code,current_code):skin->default_skin==current_default);
      igPushID_Int(i);igTableNextRow(0,row_height);igTableSetColumnIndex(0);
      ImVec2 start;igGetCursorScreenPos(&start);
      // One selectable under the whole row; the Delete button stays clickable on top of it.
      if(igSelectable_Bool("##row",current,ImGuiSelectableFlags_SpanAllColumns|ImGuiSelectableFlags_AllowOverlap,(ImVec2){0,row_height}))picked=i;
      if(current)ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){start.x-10,start.y+4},(ImVec2){start.x-7,start.y+row_height-4},0xff73c73d,2,0);
      igSetCursorScreenPos((ImVec2){start.x,start.y+(row_height-34)*.5f});
      ui_social_skin_preview_accessory(env,skin->skin_code,skin->custom_skin?-1:skin->default_skin,skin->accessory,2);
      igSetCursorScreenPos((ImVec2){start.x,start.y+row_height});igDummy((ImVec2){0,0});
      const char* code=skin->custom_skin?skin->skin_code:"-";
      char date[32];snprintf(date,sizeof(date),"%s",LocalizeText("TEXT_LEGACY_LABEL"));
      if(skin->created_at){struct tm* created=localtime(&skin->created_at);if(created)strftime(date,sizeof(date),"%Y-%m-%d %H:%M",created);}
      const char* cells[3]={skin->name,code,date};
      for(int column=0;column<3;column++){
        igTableSetColumnIndex(column+1);ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);at.y+=text_offset;
        // Long names and codes end in an ellipsis instead of being cut mid-letter.
        if(column)igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.62f,.66f,.74f,1});
        igRenderTextEllipsis(igGetWindowDrawList(),at,(ImVec2){at.x+room.x,at.y+font},at.x+room.x,cells[column],NULL,NULL);
        if(column)igPopStyleColor(1);
      }
      igTableSetColumnIndex(4);igSetCursorPosY(igGetCursorPosY()+(row_height-igGetFrameHeight())*.5f);
      igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.55f,.16f,.16f,.55f});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.80f,.20f,.20f,.90f});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.95f,.25f,.25f,1});
      bool removed=igButton(LocalizeLabel("TEXT_DELETE_E2D0A549"),(ImVec2){-1,0});
      igPopStyleColor(3);igPopID();
      if(removed){
        memmove(&saved_skins[i],&saved_skins[i+1],(saved_skin_count-i-1)*sizeof(saved_skins[0]));
        saved_skin_count--;memset(&saved_skins[saved_skin_count],0,sizeof(saved_skins[0]));write_saved_skins();picked=-1;break;
      }
    }
    igEndTable();
  }
  igPopStyleColor(3);igPopStyleVar(1);
  return picked;
}
bool ui_skin_editor_saved_picker_ex(tenv* env,char* name,size_t name_cap,char* code,size_t code_cap,int* default_skin,int* accessory){
  bool changed=false;
  ImGuiViewport* viewport=igGetMainViewport();
  saved_skins_popup_size();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(igBeginPopupModal(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),NULL,0)){
    igTextDisabled("%s",LocalizeText("TEXT_RECORDING_SKIN_PICK_HINT"));igSpacing();
    int picked=saved_skins_table(env,-igGetFrameHeightWithSpacing()-4,true,code,-1);
    if(picked>=0){
      const saved_skin* skin=&saved_skins[picked];snprintf(name,name_cap,"%s",skin->name);
      if(default_skin)*default_skin=skin->custom_skin?-1:skin->default_skin;
      if(accessory)*accessory=skin->accessory;
      changed=true;
      if(skin->custom_skin)snprintf(code,code_cap,"%s",skin->skin_code);
      else {game_data* d=&env->usr->gdata;int length=d->default_skins[skin->default_skin][0];size_t n=0;for(int j=0;j<length&&n+1<code_cap;j++){int c=d->default_skins[skin->default_skin][j+1];if(c>=0&&c<NUM_COLOR_GROUPS)code[n++]=d->ntl_cg_map[c];}code[n]=0;}
      igCloseCurrentPopup();
    }
    igSpacing();if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){100,0}))igCloseCurrentPopup();
    igEndPopup();
  }
  return changed;
}
void ui_skin_editor_saved_picker(tenv* env,char* name,size_t name_cap,char* code,size_t code_cap){ui_skin_editor_saved_picker_ex(env,name,name_cap,code,code_cap,NULL,NULL);}

#include "skin_history.inc"

int ui_skin_editor_sync_get(bool recent,skin_sync_entry* out,int max){
  if(recent)recent_skins_load();const saved_skin* list=recent?recent_skins:saved_skins;int count=recent?recent_skin_count:saved_skin_count,n=0;
  for(int i=0;i<count&&n<max;i++){skin_sync_entry* e=&out[n++];memset(e,0,sizeof(*e));snprintf(e->name,sizeof(e->name),"%s",list[i].name);snprintf(e->code,sizeof(e->code),"%s",list[i].skin_code);
    e->custom=list[i].custom_skin;e->default_skin=list[i].default_skin;e->accessory=list[i].accessory;e->created_at=(long long)list[i].created_at;}
  return n;
}
void ui_skin_editor_sync_set(bool recent,const skin_sync_entry* in,int count){
  if(recent)recent_skins_load(); // read first, so a later load does not add the file's to these
  saved_skin* list=recent?recent_skins:saved_skins;int cap=recent?10:MAX_SAVED_SKINS;if(count>cap)count=cap;if(count<0)count=0;
  for(int i=0;i<count;i++){saved_skin* v=&list[i];memset(v,0,sizeof(*v));snprintf(v->name,sizeof(v->name),"%s",in[i].name);snprintf(v->skin_code,sizeof(v->skin_code),"%s",in[i].code);
    v->custom_skin=in[i].custom;v->default_skin=in[i].default_skin<NUM_DEFAULT_SKINS?in[i].default_skin:0;v->accessory=in[i].accessory<=NO_ACCESSORY?in[i].accessory:NO_ACCESSORY;v->created_at=(time_t)in[i].created_at;}
  if(recent){recent_skin_count=count;recent_skins_write();}else{saved_skin_count=count;write_saved_skins();}
}
// The player's saved and recent skins for the chat's Share Skin (social_ui share_cards_ui.inc, 2026-11-23): how many,
// and one's name, code (a default skin as its colours' code) and accessory (-1 none).
int ui_skin_editor_saved_count(void){return saved_skin_count;}
int ui_skin_editor_recent_count(void){recent_skins_load();return recent_skin_count;}
static void skin_entry_code(tenv* env,const saved_skin* skin,char* code,size_t code_cap){
  if(!code_cap)return;if(skin->custom_skin){snprintf(code,code_cap,"%s",skin->skin_code);return;}
  game_data* d=&env->usr->gdata;size_t n=0;
  if(skin->default_skin<NUM_DEFAULT_SKINS){int length=d->default_skins[skin->default_skin][0];for(int j=0;j<length&&n+1<code_cap;j++){int c=d->default_skins[skin->default_skin][j+1];if(c>=0&&c<NUM_COLOR_GROUPS)code[n++]=d->ntl_cg_map[c];}}
  code[n]=0;
}
bool ui_skin_editor_skin_entry(tenv* env,bool recent,int i,char* name,size_t name_cap,char* code,size_t code_cap,int* accessory){
  const saved_skin* skin=NULL;
  if(recent){recent_skins_load();if(i>=0&&i<recent_skin_count)skin=&recent_skins[i];}else if(i>=0&&i<saved_skin_count)skin=&saved_skins[i];
  if(!skin)return false;
  if(name&&name_cap){if(skin->name[0])snprintf(name,name_cap,"%s",skin->name);else snprintf(name,name_cap,LocalizeText("TEXT_SHARE_SKIN_RECENT_N"),i+1);}
  skin_entry_code(env,skin,code,code_cap);if(accessory)*accessory=skin->accessory<NUM_ACCESSORIES?skin->accessory:-1;
  return code_cap&&code[0];
}
#include "skin_editor_modern.inc"

void ui_skin_editor(tenv* env) {
  ImGuiStyle theme_style=ui_social_theme_begin();ui_social_theme_background();
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  ImGuiStyle* style = igGetStyle();
  static int last_imported_skin_count = -1;
  static char submit_name[64],submit_code[MAX_SKIN_CODE_LEN+1];static bool submit_entered;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;

  igPushFont(usr->imgui_data.regular_font[usrs->ui_font_size],
             usr->imgui_data.regular_font[usrs->ui_font_size]->LegacySize);

  usr->r->global.bg_opacity = 0;
  usr->r->global.bd_opacity = 0;
  usr->r->global.minimap_opacity = 0;

  float frame_height = igGetFrameHeight();
  float scale = 48;
  float action_stack_offset = (frame_height + style->ItemSpacing.y) * 4;
  float layout_row = frame_height + style->ItemSpacing.y;
  float submit_row = 2*layout_row;
  // The large preview sits this much lower, so its top is not cut off by the window edge.
  const float preview_drop = 14;

  vec2 tot_size = {style->ItemSpacing.x * 6 + 7 * scale,
                   style->ItemSpacing.y * 5 + 6 * scale};
  float palette_y = ctx->size[1] * 0.5f - tot_size[1] * 0.5f +
                    layout_row * 2.0f;

  float sk_w = scale + (8 * (scale / 48)) * ((MAX_SKIN_CODE_LEN / 2.0f) - 1);

  // The classic layout can no longer be chosen (its switch is gone): a saved choice of it is not read any more.
  editor_classic=false;editor_layout_loaded=true;
  if(editor_classic){
  setting_preview_close(env);
  igSetCursorPosX(ctx->size[0] * 0.5 - sk_w * 0.5f);
  igSetCursorPosY((ctx->size[1] * 0.5 - tot_size[1] * 0.5f) -
                  ((style->ItemSpacing.y + frame_height) * 6 + scale +
                   style->ItemSpacing.y) - submit_row + preview_drop);

  igSetCursorPosY(fmaxf(4,igGetCursorPosY()-scale-12));
  ui_social_begin_child("##classic_skin_preview",(ImVec2){sk_w,scale*2+24},0,ImGuiWindowFlags_NoScrollbar);editor_preview(env,false);igEndChild();

  igSetCursorPosX(ctx->size[0] * 0.5 - tot_size[0] * 0.5f);
  igSetCursorPosY((ctx->size[1] * 0.5 - tot_size[1] * 0.5f) -
                  ((style->ItemSpacing.y + frame_height) * 5) - submit_row);
  bool skin_code_field_active = false;
  if (usrs->custom_skin) {
    igSetNextItemWidth(tot_size[0] - 2 * (frame_height + style->ItemSpacing.x));
    igInputTextWithHint("##ss", LocalizeText("TEXT_SKIN_CODE_0FD91BA5"), usrs->skin_code,
                        MAX_SKIN_CODE_LEN + 1,
                        ImGuiInputTextFlags_CallbackCharFilter |
                            ImGuiInputTextFlags_EnterReturnsTrue,
                        skin_code_filter, NULL);
    skin_code_field_active = igIsItemActive();
    igSameLine(0, -1);
    igPushStyleVarX(ImGuiStyleVar_FramePadding, 0);
    int skin_code_len = strlen(usrs->skin_code);
    if (ui_social_icon_button("##remove_segment",0xea38, (ImVec2){frame_height, frame_height}) &&
        skin_code_len > 0) {
      usrs->skin_code[strlen(usrs->skin_code) - 1] = 0;
    }
    igSameLine(0, -1);
    if (ui_social_icon_button("##clear_skin",0xe9ac, (ImVec2){frame_height, frame_height})) {
      usrs->skin_code[0] = 0;
    }
    igPopStyleVar(1);
  } else {
    // Under the preview and as wide as it: the leftmost position is the first default skin, the rightmost the last.
    ImVec2 buttons_at;igGetCursorPos(&buttons_at);
    // Slim and at the bottom of its row, clear of the preview above.
    igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){style->FramePadding.x, 2});
    igSetCursorPos((ImVec2){ctx->size[0] * 0.5f - sk_w * 0.5f, buttons_at.y - style->ItemSpacing.y - igGetFrameHeight()});
    int skin_number = usrs->default_skin + 1;
    igSetNextItemWidth(sk_w);
    if (igSliderInt("##default_skin", &skin_number, 1, NUM_DEFAULT_SKINS, "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput))
      usrs->default_skin = skin_number - 1;
    igPopStyleVar(1);
    if (igIsItemHovered(0) || igIsItemActive()) igSetTooltip("%d/%d", usrs->default_skin + 1, NUM_DEFAULT_SKINS);
    igSetCursorPos(buttons_at);
    if (ui_social_icon_button("##previous_default_skin",0xea38,
                 (ImVec2){tot_size[0] / 2 - style->ItemSpacing.x / 2, 0}))
      usrs->default_skin =
          (usrs->default_skin + (NUM_DEFAULT_SKINS - 1)) % NUM_DEFAULT_SKINS;
    igSameLine(0, -1);
    if (ui_social_icon_button("##next_default_skin",0xea34,
                 (ImVec2){tot_size[0] / 2 - style->ItemSpacing.x / 2, 0}))
      usrs->default_skin = (usrs->default_skin + 1) % NUM_DEFAULT_SKINS;
  }
  if (usrs->custom_skin && !skin_code_field_active &&
      !igIsPopupOpen_Str(NULL, ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)) {
    ImGuiIO* io=igGetIO_Nil();
    for(int i=0;i<io->InputQueueCharacters.Size;i++){
      ImGuiInputTextCallbackData key={.EventChar=io->InputQueueCharacters.Data[i]};
      size_t n=strlen(usrs->skin_code);
      if(!skin_code_filter(&key)&&n<MAX_SKIN_CODE_LEN){usrs->skin_code[n]=(char)key.EventChar;usrs->skin_code[n+1]=0;}
    }
  }

  igSetCursorPosX(ctx->size[0] * 0.5 - tot_size[0] * 0.5f);
  float action_x = ctx->size[0] * 0.5f - tot_size[0] * 0.5f;
  float action_y = (ctx->size[1] * 0.5f - tot_size[1] * 0.5f) -
                   layout_row * 4.0f - submit_row;
  float half_action_width = (tot_size[0] - style->ItemSpacing.x) * 0.5f;

  igSetCursorPosX(action_x);
  igSetCursorPosY(action_y);
  if (igButton(usrs->custom_skin ? LocalizeLabel("TEXT_DEFAULT_3C856685") : LocalizeLabel("TEXT_CUSTOM_C932506A"),
               (ImVec2){tot_size[0], 0}))
    usrs->custom_skin = !usrs->custom_skin;

  igSetCursorPosX(action_x);
  bool my_skins=igButton(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),(ImVec2){tot_size[0],0});
  ui_social_my_skins_icon(env,LocalizeText("TEXT_MY_SKINS_C2D0926B"),saved_skin_count);
  if(my_skins)igOpenPopup_Str(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),0);
  igSetCursorPosX(action_x);ui_social_repository_button(env,tot_size[0]);
  // The player's custom snake tags: the picture on a rope behind the head, picked here like the rest of the look.
  igSetCursorPosX(action_x);ui_social_tag_picker_button(env,tot_size[0]);
  if (usrs->custom_skin) {

    bool blank_custom_skin = usrs->custom_skin && usrs->skin_code[0] == '\0';
    igSetCursorPosX(action_x);
    igBeginDisabled(usrs->skin_code[0]=='\0');
    if(igButton(LocalizeLabel("TEXT_SUBMIT_SKIN_06962D94"),(ImVec2){tot_size[0],0})) {
      submit_name[0]='\0';
      snprintf(submit_code,sizeof(submit_code),"%s",usrs->skin_code);
      igOpenPopup_Str(LocalizeLabel("TEXT_SUBMIT_SKIN_06962D94"),ImGuiPopupFlags_None);
    }
    ui_social_repository_icon(env,LocalizeText("TEXT_SUBMIT_SKIN_06962D94"),true);
    if(!ui_settings_seen("SKIN_SUBMIT_COSMETICS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-4,lo.y+2,hi.y-lo.y-4,"SKIN_SUBMIT_COSMETICS");}
    igEndDisabled();
    // Save and Delete carry a faint green and red tint of the usual button grey.
    igSetCursorPosX(action_x);
    igBeginDisabled(blank_custom_skin);
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0.20f, 0.31f, 0.21f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0.24f, 0.40f, 0.26f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0.17f, 0.26f, 0.18f, 1});
    if (igButton(LocalizeLabel("TEXT_SAVE_SKIN_2DE976CD"), (ImVec2){half_action_width, 0}))
      igOpenPopup_Str(LocalizeLabel("TEXT_SAVE_SKIN_2DE976CD"), ImGuiPopupFlags_None);
    igPopStyleColor(3);
    igEndDisabled();
    igSameLine(0, -1);
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0.34f, 0.20f, 0.20f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0.44f, 0.24f, 0.24f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0.28f, 0.17f, 0.17f, 1});
    if (igButton(LocalizeLabel("TEXT_DELETE_SKIN_F264147B"), (ImVec2){half_action_width, 0})) {
      usrs->skin_code[0] = '\0';
      usrs->custom_skin = true;
      usrs->accessory = NO_ACCESSORY;
    }
    igPopStyleColor(3);
  }

  igSetCursorPosX(action_x);
  if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){tot_size[0], 0}))
    gdata->curr_screen = TITLE_SCREEN;
  igSetCursorPosX(action_x);
  if (igButton(LocalizeLabel("TEXT_OK_565339BC"), (ImVec2){tot_size[0], 0})) {
    ui_skin_editor_remember_used(env);save_user_settings(usrs);
    gdata->curr_screen = TITLE_SCREEN;
  }

  }else{
    int requests=skin_editor_modern(env);
    if(requests&1)igOpenPopup_Str(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),0);
    if(requests&2)igOpenPopup_Str(LocalizeLabel("TEXT_SAVE_SKIN_2DE976CD"),0);
    if(requests&4){submit_name[0]=0;snprintf(submit_code,sizeof(submit_code),"%s",usrs->skin_code);igOpenPopup_Str(LocalizeLabel("TEXT_SUBMIT_SKIN_06962D94"),0);}
  }

  recent_skins_confirmation(env);
  saved_skins_popup_size();
  igSetNextWindowPos((ImVec2){ctx->size[0] * 0.5f, ctx->size[1] * 0.5f},
                     ImGuiCond_Appearing, (ImVec2){0.5f, 0.5f});
  if (igBeginPopupModal(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"), NULL, ImGuiWindowFlags_None)) {
    ui_dismiss_popup_outside();
    igTextDisabled("%s",LocalizeText("TEXT_SELECT_A_SAVED_SKIN_TO_LOAD_IT_9F210FA7"));
    igSpacing();
    int load_skin=saved_skins_table(env,-igGetFrameHeightWithSpacing()-4,usrs->custom_skin,usrs->skin_code,usrs->default_skin);
    if(load_skin>=0){
      strcpy(usrs->skin_code,saved_skins[load_skin].skin_code);usrs->custom_skin=saved_skins[load_skin].custom_skin;usrs->default_skin=saved_skins[load_skin].default_skin;usrs->accessory=saved_skins[load_skin].accessory;ui_social_notify(LocalizeText("TEXT_SKIN_LOADED_6D99778B"),false);igCloseCurrentPopup();
    }
    igSpacing();
    if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){100, 0})) igCloseCurrentPopup();
    igSameLine(0, -1);
    // Import carries a download icon and Export an upload one; the buttons are as wide as their text needs.
    char import_label[128], export_label[128];
    snprintf(import_label, sizeof(import_label), "\ue960  %s###TEXT_IMPORT_SKINS_2019A5E8", LocalizeText("TEXT_IMPORT_SKINS_2019A5E8"));
    snprintf(export_label, sizeof(export_label), "\ue961  %s###TEXT_EXPORT_SKINS_E9860E21", LocalizeText("TEXT_EXPORT_SKINS_E9860E21"));
    ImVec2 import_size, export_size;
    igCalcTextSize(&import_size, import_label, NULL, true, -1);igCalcTextSize(&export_size, export_label, NULL, true, -1);
    float transfer_width = fmaxf(120, fmaxf(import_size.x, export_size.x) + igGetStyle()->FramePadding.x * 2);
    bool import_skins = igButton(import_label, (ImVec2){transfer_width, 0});
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_IMPORT_SKINS_TOOLTIP"));
    if (import_skins) {
      char path[SKIN_DIALOG_PATH_MAX] = {0};
      if (choose_skin_text_file(path, sizeof(path), false)) {
        size_t path_length = strlen(path);
        bool ntl = path_length > 7 && (strcmp(path + path_length - 7, ".ntlmod") == 0 || strcmp(path + path_length - 7, ".NTLMOD") == 0);
        int new_skins = ntl ? import_ntl_skins(gdata, path) : import_saved_skins(path);
        last_imported_skin_count = new_skins;
        igOpenPopup_Str(LocalizeLabel("TEXT_SKIN_IMPORT_RESULT_E78C3D05"), ImGuiPopupFlags_None);
      }
    }
    igSameLine(0, -1);
    if (igButton(export_label, (ImVec2){transfer_width, 0})) {
      if (saved_skin_count == 0) {
        igOpenPopup_Str(LocalizeLabel("TEXT_SKIN_EXPORT_ERROR_19C20577"), ImGuiPopupFlags_None);
      } else {
#ifdef __ANDROID__
        const char* path = "app/res/user/skin-export.tmp";
        int result = export_saved_skins(path) ? native_export_document(path, "vlither-skins.txt") : -1;
        remove(path);
        if (result < 0) ui_social_notify(LocalizeText("TEXT_SKIN_EXPORT_ERROR_19C20577"), true);
#else
        char path[SKIN_DIALOG_PATH_MAX] = {0};
        if (choose_skin_text_file(path, sizeof(path), true) && !export_saved_skins(path))
          ui_social_notify(LocalizeText("TEXT_SKIN_EXPORT_ERROR_19C20577"), true);
#endif
      }
    }
    igSameLine(0, -1);
    igSetCursorPosX(igGetWindowWidth() - style->WindowPadding.x - 110);
    // Red like the Delete button of each row.
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.55f,.16f,.16f,.55f});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.80f,.20f,.20f,.90f});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.95f,.25f,.25f,1});
    bool delete_all = igButton(LocalizeLabel("TEXT_DELETE_ALL_EF85AFA1"), (ImVec2){110, 0});
    igPopStyleColor(3);
    if (delete_all)
      igOpenPopup_Str(LocalizeLabel("TEXT_CONFIRM_DELETE_ALL_SKINS_C539E7DB"), ImGuiPopupFlags_None);

  if (ui_glow_popup_begin(LocalizeLabel("TEXT_SKIN_EXPORT_ERROR_19C20577"), 0)) {
    ui_dismiss_popup_outside();
    ui_glow_popup_text(LocalizeText("TEXT_THERE_ARE_NO_SAVED_SKINS_TO_EXPORT_A10D2379"), (ImVec4){.9f, .94f, 1, 1});
    if (ui_glow_popup_buttons(GLOW_KEY("TEXT_OK_565339BC"), 0, true, NULL, NULL)) igCloseCurrentPopup();
    ui_glow_popup_end();
  }

  if (ui_glow_popup_begin(LocalizeLabel("TEXT_SKIN_IMPORT_RESULT_E78C3D05"), 0)) {
    ui_dismiss_popup_outside();
    char imported[160];
    snprintf(imported, sizeof(imported), LocalizeText("TEXT_IMPORTED_NEW_SKIN_C813C030"), last_imported_skin_count,
             last_imported_skin_count == 1 ? "" : "s");
    ui_glow_popup_text(imported, (ImVec4){.4f, 1, .5f, 1});
    if (ui_glow_popup_buttons(GLOW_KEY("TEXT_OK_565339BC"), 0, true, NULL, NULL)) igCloseCurrentPopup();
    ui_glow_popup_end();
  }

  if (ui_glow_popup_begin(LocalizeLabel("TEXT_CONFIRM_DELETE_ALL_SKINS_C539E7DB"), 0)) {
    ui_dismiss_popup_outside();
    ui_glow_popup_text(LocalizeText("TEXT_DELETE_EVERY_SAVED_SKIN_THIS_CANNOT_BE_UNDONE_571ED1F0"), (ImVec4){1, .3f, .3f, 1});
    int pressed = ui_glow_popup_buttons(GLOW_KEY("TEXT_DELETE_ALL_EF85AFA1"), 2, true, GLOW_KEY("TEXT_CANCEL_19766ED6"));
    if (pressed == 1) {
      saved_skin_count = 0;
      memset(saved_skins, 0, sizeof(saved_skins));
      write_saved_skins();
      igCloseCurrentPopup();
    }
    if (pressed == 2) igCloseCurrentPopup();
    ui_glow_popup_end();
  }

    igEndPopup();
  }

  if (igBeginPopupModal(LocalizeLabel("TEXT_SAVE_SKIN_2DE976CD"), NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
    ui_dismiss_popup_outside();
    static char skin_name[SAVED_SKIN_NAME_LEN + 1] = {0};
    const float save_width = 460;
    igTextDisabled("%s", LocalizeText("TEXT_SAVE_SKIN_HINT"));igSpacing();
    // The skin being saved, centred in its own panel.
    igPushStyleColor_Vec4(ImGuiCol_ChildBg, (ImVec4){.11f, .14f, .17f, 1});
    ui_social_begin_child("save_skin_preview", (ImVec2){save_width, 34 + 2 * style->WindowPadding.y}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
    {ImVec2 room;igGetContentRegionAvail(&room);float snake = fminf(room.x, 30 + 8 * 39.f);
      igSetCursorPosX(igGetCursorPosX() + (room.x - snake) * .5f);
      ui_social_skin_preview_accessory(env,usrs->skin_code,usrs->custom_skin?-1:usrs->default_skin,usrs->accessory,2);}
    igEndChild();igPopStyleColor(1);igSpacing();
    igSetNextItemWidth(save_width);if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
    bool save_entered = igInputTextWithHint("##saved_skin_name", LocalizeText("TEXT_SKIN_NAME_3D5086F1"), skin_name,
                        sizeof(skin_name), ImGuiInputTextFlags_EnterReturnsTrue, NULL,
                        NULL);
    bool blank_custom_skin = usrs->custom_skin && usrs->skin_code[0] == '\0';
    bool save_named = strspn(skin_name, " \t") != strlen(skin_name), save_replaces = false;
    for (int i = 0; i < saved_skin_count; i++)
      if (strcmp(saved_skins[i].name, skin_name) == 0) save_replaces = true;
    bool save_full = !save_replaces && saved_skin_count >= MAX_SAVED_SKINS;
    // One status line that is always there, so the popup keeps its size.
    if (save_full) igTextColored((ImVec4){1, .3f, .3f, 1}, LocalizeText("TEXT_SAVE_SKIN_FULL"), MAX_SAVED_SKINS);
    else if (save_named && save_replaces) igTextColored((ImVec4){1, .6f, .2f, 1}, "%s", LocalizeText("TEXT_SAVE_SKIN_REPLACES"));
    else igTextColored((ImVec4){1, .3f, .3f, save_named ? 0 : 1}, "%s", LocalizeText("TEXT_SKIN_NAME_THIS_IS_A_REQUIRED_FIELD_286C7C76"));
    igSpacing();
    bool save_ready = save_named && !blank_custom_skin && !save_full;
    igBeginDisabled(!save_ready);
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0.20f, 0.31f, 0.21f, 1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0.24f, 0.40f, 0.26f, 1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0.17f, 0.26f, 0.18f, 1});
    bool save_clicked = igButton(LocalizeLabel("TEXT_SAVE_1509F561"), (ImVec2){(save_width - style->ItemSpacing.x) * .5f, 0});
    igPopStyleColor(3);igEndDisabled();
    if ((save_clicked || save_entered) && save_ready) {
      int slot = saved_skin_count;
      for (int i = 0; i < saved_skin_count; i++)
        if (strcmp(saved_skins[i].name, skin_name) == 0) slot = i;
      if (slot < MAX_SAVED_SKINS) {
        strncpy(saved_skins[slot].name, skin_name, SAVED_SKIN_NAME_LEN);
        saved_skins[slot].name[SAVED_SKIN_NAME_LEN] = '\0';
        strcpy(saved_skins[slot].skin_code, usrs->skin_code);
        saved_skins[slot].custom_skin = usrs->custom_skin;
        saved_skins[slot].default_skin = usrs->default_skin;
        saved_skins[slot].accessory = usrs->accessory;
        if (slot == saved_skin_count) {
          saved_skins[slot].created_at = time(NULL);
          saved_skin_count++;
        }
        write_saved_skins();
      }
      skin_name[0] = '\0';
      igCloseCurrentPopup();
    }
    igSameLine(0, -1);
    if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){(save_width - style->ItemSpacing.x) * .5f, 0})) igCloseCurrentPopup();
    igEndPopup();
  }

  igSetNextWindowPos((ImVec2){ctx->size[0]*.5f,ctx->size[1]*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(igBeginPopupModal(LocalizeLabel("TEXT_SUBMIT_SKIN_06962D94"),NULL,ImGuiWindowFlags_AlwaysAutoResize)) {
    ui_dismiss_popup_outside();
    // Submit Skin (redesigned 2026-11-16): a heading, the skin large in its own panel as it will be shown in the
    // repository (with the cosmetics chosen below), its code, the name with a counter, the cosmetics, and the
    // two buttons centred.
    static bool include_accessory,include_tag;
    const float width=560,spacing=style->ItemSpacing.x;
    social_id worn_tag;int worn_ntl;bool tag_blocked;ui_social_worn_tag_for_skin(&worn_tag,&worn_ntl,&tag_blocked);
    bool has_accessory=usrs->accessory<NUM_ACCESSORIES,has_tag=worn_tag||worn_ntl>=0;
    if(!has_accessory)include_accessory=false;
    if(!has_tag)include_tag=false;
    {ImVec2 size;const char* title=LocalizeText("TEXT_SUBMIT_SKIN_06962D94");ImFont* bold=usr->imgui_data.regular_font_bold[usrs->ui_font_size];
      if(bold)igPushFont(bold,igGetFontSize()*1.3f);igCalcTextSize(&size,title,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+(width-size.x)*.5f);igTextColored((ImVec4){.55f,.85f,1,1},"%s",title);if(bold)igPopFont();
      const char* hint=LocalizeText("TEXT_SUBMIT_THIS_SKIN_TO_THE_COMMUNITY_REPOSITORY_851C526B");igCalcTextSize(&size,hint,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(width-size.x)*.5f));igTextDisabled("%s",hint);}
    igSpacing();
    bool with_tag=include_tag&&has_tag;
    float preview_height=with_tag?96:64;
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.08f,.11f,.14f,1});
    ui_social_begin_child("submit_skin_preview",(ImVec2){width,preview_height+2*style->WindowPadding.y+igGetTextLineHeightWithSpacing()+6},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);
    {ImVec2 room,size,at;igGetContentRegionAvail(&room);float left=igGetCursorPosX(),snake=fminf(room.x,30+8*59.f);
      igSetCursorPosX(left+(room.x-snake)*.5f);igSetCursorPosY(igGetCursorPosY()+(with_tag?0:(preview_height-34)*.5f));
      ui_social_skin_preview_cosmetics(env,submit_code,include_accessory?usrs->accessory:-1,with_tag?worn_tag:0,with_tag?worn_ntl:-1,3);
      igSetCursorPosY(style->WindowPadding.y+preview_height+6);
      igCalcTextSize(&size,submit_code,NULL,false,-1);float code_width=fminf(size.x,room.x);igSetCursorPosX(left+(room.x-code_width)*.5f);igGetCursorScreenPos(&at);
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.62f,.66f,.74f,1});igRenderTextEllipsis(igGetWindowDrawList(),at,(ImVec2){at.x+code_width,at.y+igGetFontSize()},at.x+code_width,submit_code,NULL,NULL);igPopStyleColor(1);
      igDummy((ImVec2){code_width,igGetFontSize()});if(igIsItemHovered(0))igSetTooltip("%s",submit_code);}
    igEndChild();igPopStyleColor(1);igSpacing();
    // The name, with how much of it is used.
    // The name, with how much of it is used. A missing name shows the error icon beside it (its reason as a
    // tooltip), in a place kept for it, so nothing moves while typing.
    bool named=strspn(submit_name," \t")!=strlen(submit_name);
    {char counter[24];snprintf(counter,sizeof(counter),"%d / 63",(int)strlen(submit_name));ImVec2 size;igCalcTextSize(&size,counter,NULL,false,-1);float icon=igGetFontSize();
      igSetNextItemWidth(width-size.x-icon-spacing*2);if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
      submit_entered=igInputTextWithHint("##submit_skin_name",LocalizeText("TEXT_SKIN_NAME_3D5086F1"),submit_name,sizeof(submit_name),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
      igSameLine(0,spacing);igAlignTextToFramePadding();
      if(named)igDummy((ImVec2){icon,icon});else ui_social_error_icon(LocalizeText("TEXT_SKIN_NAME_THIS_IS_A_REQUIRED_FIELD_286C7C76"));
      igSameLine(0,spacing);igTextDisabled("%s",counter);}
    igSpacing();
    // Cosmetics: one New bubble for the group (also on the Submit Skin button), cleared by clicking it or a box.
    igSeparatorText(LocalizeText("TEXT_SKIN_COSMETICS"));
    if(!ui_settings_seen("SKIN_SUBMIT_COSMETICS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(lo.x+width-ui_settings_new_bubble_width()-4,lo.y,hi.y-lo.y,"SKIN_SUBMIT_COSMETICS");}
    igBeginDisabled(!has_accessory);
    if(igCheckbox(LocalizeText("TEXT_SKIN_INCLUDE_ACCESSORY"),&include_accessory))ui_settings_mark_seen("SKIN_SUBMIT_COSMETICS");
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(has_accessory?"TEXT_SKIN_INCLUDE_ACCESSORY_HINT":"TEXT_SKIN_NO_ACCESSORY"));
    igSameLine(0,spacing*4);
    igBeginDisabled(!has_tag);
    if(igCheckbox(LocalizeText("TEXT_SKIN_INCLUDE_TAG"),&include_tag))ui_settings_mark_seen("SKIN_SUBMIT_COSMETICS");
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(has_tag?"TEXT_SKIN_INCLUDE_TAG_HINT":tag_blocked?"TEXT_SKIN_TAG_NOT_PUBLIC":"TEXT_SKIN_NO_TAG"));
    if(tag_blocked)igTextColored((ImVec4){1,.7f,.3f,1},"%s",LocalizeText("TEXT_SKIN_TAG_NOT_PUBLIC"));
    igSpacing();igSeparator();igSpacing();
    bool ready=named&&submit_code[0];
    float button=(width-spacing)*.5f;
    igBeginDisabled(!ready);
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0.20f,0.31f,0.21f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){0.24f,0.40f,0.26f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){0.17f,0.26f,0.18f,1});
    bool submit=igButton(LocalizeLabel("TEXT_SUBMIT_155F816C"),(ImVec2){button,0});
    igPopStyleColor(3);igEndDisabled();
    if((submit||(submit_entered&&ready)) && ui_social_submit_skin(submit_name,submit_code,include_accessory?usrs->accessory:-1,with_tag?worn_tag:0,with_tag?worn_ntl:-1)) {
      submit_name[0]=submit_code[0]='\0';igCloseCurrentPopup();
    }
    igSameLine(0,-1);
    if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){button,0}))igCloseCurrentPopup();
    igEndPopup();
  }

  if (editor_classic && usrs->custom_skin) {
    igSetCursorPosX(ctx->size[0] * 0.5 - tot_size[0] * 0.5f);
    igSetCursorPosY(palette_y);
    float cx = igGetCursorPosX();
    float cy = igGetCursorPosY();

    int skin_code_len = strlen(usrs->skin_code);

    for (int i = 0; i < 6; i++) {
      for (int j = 0; j < 7; j++) {
        igSetCursorPosY(cy + style->ItemSpacing.y * i + scale * i);
        igSetCursorPosX(cx + style->ItemSpacing.x * j + scale * j);
        float ncx = igGetCursorPosX();
        float ncy = igGetCursorPosY();

        bp_renderer_push(usr->r->bpr,
                         &(bp_instance){{ncx - scale * 0.25f,
                                         ncy - scale * 0.25f, scale * 1.5f},
                                        gdata->SHADOW_UV,
                                        {0, 0, 0, 0.2f}});
      }
    }

    igSetCursorPosX(ctx->size[0] * 0.5 - tot_size[0] * 0.5f);
    igSetCursorPosY(palette_y);
    cx = igGetCursorPosX();
    cy = igGetCursorPosY();

    int cg_id = 0;
    for (int i = 0; i < 6; i++) {
      for (int j = 0; j < 7; j++) {
        bool is_disabled =
            (cg_id == 36 || cg_id == 38 || cg_id == 40 || cg_id == 41 ||
             !(skin_code_len < MAX_SKIN_CODE_LEN));

        igSetCursorPosY(cy + style->ItemSpacing.y * i + scale * i);
        igSetCursorPosX(cx + style->ItemSpacing.x * j + scale * j);
        float ncx = igGetCursorPosX();
        float ncy = igGetCursorPosY();
        bool ct = gdata->cg_colors_ct[cg_id];

        float a = 0.8f * (1.0f - 0.5f * is_disabled);
        igBeginDisabled(is_disabled);
        char label[2] = {gdata->ntl_cg_map[cg_id], 0};
        igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, scale / 2);
        igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){ct, ct, ct, 1});
        igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0, 0, 0, 0});
        igPushStyleColor_Vec4(ImGuiCol_Border, (ImVec4){0, 0, 0, 0});
        igPushStyleColor_Vec4(ImGuiCol_BorderShadow, (ImVec4){0, 0, 0, 0});
        igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0, 0, 0, 0});
        igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0, 0, 0, 0});
        igPushID_Int(cg_id);
        bool pressed = igButton(label, (ImVec2){scale, scale});
        igPopID();
        igPopStyleVar(1);
        igPopStyleColor(6);
        igEndDisabled();
        if (pressed) {
          if (strlen(usrs->skin_code) < MAX_SKIN_CODE_LEN) {
            size_t length=strlen(usrs->skin_code);
            usrs->skin_code[length] = gdata->ntl_cg_map[cg_id];
            usrs->skin_code[length+1] = 0;
          }
        }
        bool active = igIsItemActive();
        bool hovered = igIsItemHovered(ImGuiHoveredFlags_None);

        if (hovered) a = 1;
        if (active) a = 0.6f;

        bp_renderer_push(usr->r->bpr, &(bp_instance){{ncx, ncy, scale},
                                                     gdata->cg_uvs[cg_id],
                                                     {1, 1, 1, a}});
        cg_id++;
      }
    }
    igSetCursorPosX(ctx->size[0] * 0.5 - tot_size[0] * 0.5f);
    igSetCursorPosY(palette_y + (scale + style->ItemSpacing.y) * 6);
    cx = igGetCursorPosX();
    cy = igGetCursorPosY();
    int aid = 0;
    for (int i = 0; i < 5; i++) {
      for (int j = 0; j < 7; j++) {
        if (aid > NUM_ACCESSORIES) break;
        bool is_no_accessory = aid == NUM_ACCESSORIES;

        igSetCursorPosY(cy + style->ItemSpacing.y * i + scale * i);
        igSetCursorPosX(cx + style->ItemSpacing.x * j + scale * j);
        float ncx = igGetCursorPosX();
        float ncy = igGetCursorPosY();
        float a = 0.8f;

        char label[4] = {0};
        sprintf(label, LocalizeText("TEXT_A_CBB53F58"), aid);
        igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, 0.5f, 0.5f, 1});
        if (!is_no_accessory) {
          igPushStyleVar_Float(ImGuiStyleVar_FrameRounding, scale / 2);
          igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){0, 0, 0, 0});
          igPushStyleColor_Vec4(ImGuiCol_Border, (ImVec4){0, 0, 0, 0});
          igPushStyleColor_Vec4(ImGuiCol_BorderShadow, (ImVec4){0, 0, 0, 0});
          igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){0, 0, 0, 0});
          igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){0, 0, 0, 0});
        }
        igPushID_Str(label);
        bool pressed = (is_no_accessory ? ui_social_icon_button("##no_accessory",0xea0f,(ImVec2){scale,scale}) : igButton("",(ImVec2){scale,scale}));
        igPopID();
        if (!is_no_accessory) igPopStyleVar(1);
        igPopStyleColor(is_no_accessory ? 1 : 6);
        if (pressed) {
          usrs->accessory = is_no_accessory ? NO_ACCESSORY : aid;
        }
        // A green ring marks the cosmetic in use.
        if (is_no_accessory ? usrs->accessory >= NUM_ACCESSORIES : usrs->accessory == aid) {
          ImVec2 item_min, item_max;igGetItemRectMin(&item_min);igGetItemRectMax(&item_max);
          ImDrawList* marks = igGetWindowDrawList();
          if (is_no_accessory)
            ImDrawList_AddRect(marks, (ImVec2){item_min.x - 2, item_min.y - 2}, (ImVec2){item_max.x + 2, item_max.y + 2}, 0xff73e05a, style->FrameRounding + 2, 0, 2.5f);
          else
            ImDrawList_AddCircle(marks, (ImVec2){(item_min.x + item_max.x) * 0.5f, (item_min.y + item_max.y) * 0.5f}, scale * 0.5f + 2, 0xff73e05a, 40, 2.5f);
        }
        bool active = igIsItemActive();
        bool hovered = igIsItemHovered(ImGuiHoveredFlags_None);

        if (hovered) a = 1;
        if (active) a = 0;

        if (!is_no_accessory)
          bp_renderer_push(
              usr->r->bpr,
              &(bp_instance){
                  {ncx, ncy, scale}, gdata->accessories[aid].uv, {1, 1, 1, a}});
        aid++;
      }
    }
  }

  // Cancel and OK, centred at the bottom (where the layout switch was); the modern layout is the only one now.
  {const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6"),*ok=LocalizeLabel("TEXT_OK_565339BC");ImVec2 a,b;igCalcTextSize(&a,cancel,NULL,true,-1);igCalcTextSize(&b,ok,NULL,true,-1);
    float width=fmaxf(120,fmaxf(a.x,b.x)+32),gap=igGetStyle()->ItemSpacing.x;
    igSetCursorPos((ImVec2){(ctx->size[0]-width*2-gap)*.5f,ctx->size[1]-igGetFrameHeight()-12});
    if(igButton(cancel,(ImVec2){width,0}))gdata->curr_screen=TITLE_SCREEN;
    igSameLine(0,gap);
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.38f,.66f,1});
    if(igButton(ok,(ImVec2){width,0})){ui_skin_editor_remember_used(env);save_user_settings(usrs);gdata->curr_screen=TITLE_SCREEN;}
    igPopStyleColor(1);}
  igPopFont();
  ui_social_theme_end(theme_style);
}

void ui_skin_editor_destroy(tenv* env) {if(editor_atlas)igImplVulkan_RemoveTexture(editor_atlas);editor_atlas=VK_NULL_HANDLE;}
