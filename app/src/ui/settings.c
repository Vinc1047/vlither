/*
 * File:   app/src/ui/settings.c
 * Original author: for-loop9
 * Modified by: Vinc1047
 * Added:  2026-01-25
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - settings page and the New bubble keys (VIP_LEVELS is a child of REWARDS_VIP_TAB)
 *  - fresh installs see no New bubbles: "#fresh <build>" in settings-seen.cfg, see seen_fill_fresh
 */
#include "../game/redraw.h"
#include "../game/loop.h"
#include "../native_dialog.h"
#include "../imgui_setup.h"
#include "../launcher/launcher.h"
#include "../killcam/killcam.h"
#include "../localization.h"
#include "settings.h"
#include "settings_path.h"
#include "tour.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <external/stb/stb_image.h>
#include "../../../thermite/src/external/stb/stb_image_write.h"

#include "viewport.h"
#include "social_ui.h"
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#include "food_shape_editor.h"
#include "setting_preview.h"
#include "settings_benchmark.h"
#include "../game/settings_cost.h"
#include "../rendering/fd_renderer.h"
#include "../social/social_service.h"
#include "../user.h"
#include "popup_utils.h"
#include "../game/settings_presets.h"
#include "../game/touch_controls.h"
#ifdef __ANDROID__
#include "android_port.h"
#endif
#include "game_layout_editor.h"
#include "../rendering/animated_background.h"
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#endif

static ImTextureRef hotkey_mouse_image;
static texture* hotkey_mouse_texture;
#include "hotkey_mouse_asset.h"
void ui_settings_init(tenv* env) {
  int width=0,height=0;
  unsigned char* pixels=hotkey_mouse_pixels("app/res/textures/hotkey-mouse.png",&width,&height);
  if(pixels){hotkey_mouse_texture=create_texture_from_pixels(env->ctx,pixels,width,height);stbi_image_free(pixels);}
  if(hotkey_mouse_texture)hotkey_mouse_image=(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)igImplVulkan_AddTexture(env->usr->r->linear_sampler,hotkey_mouse_texture->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)};
}

// A companion to ImGui's color-picker popup, with the exact same outer size.
// Draw the border shader's radial color/alpha profile over a small game grid.
static void border_color_preview(tenv* env,const float color[3]) {
  user_settings* settings=&env->usr->usrs;
  igPushID_Str("##border color");
  bool open=igIsPopupOpen_Str("picker",0);
  ImGuiID id=igGetID_Str("picker");
  igPopID();
  if(!open)return;
  char name[40];snprintf(name,sizeof(name),"##Popup_%08x",id);
  ImGuiWindow* picker=igFindWindowByName(name);
  if(!picker||picker->Size.x<=0||picker->Size.y<=0)return;
  ImGuiViewport* viewport=igGetMainViewport();
  ImVec2 size=picker->Size,pos=picker->Pos;
  float gap=10;
  if(pos.x-size.x-gap<viewport->WorkPos.x+10){
    pos.x=viewport->WorkPos.x+10+size.x+gap;
    igSetWindowPos_Str(name,pos,ImGuiCond_Always);
  }
  // Foreground drawing keeps the companion above its parent settings window,
  // without stealing focus or intercepting the picker's mouse input.
  ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(viewport);
  ImVec2 outer={pos.x-size.x-gap,pos.y},pad=igGetStyle()->WindowPadding;
  ImDrawList_AddRectFilled(draw,outer,(ImVec2){outer.x+size.x,outer.y+size.y},igGetColorU32_Col(ImGuiCol_PopupBg,1),4,0);
  ImDrawList_AddRect(draw,outer,(ImVec2){outer.x+size.x,outer.y+size.y},igGetColorU32_Col(ImGuiCol_Border,1),4,0,1);
  ImVec2 at={outer.x+pad.x,outer.y+pad.y},room={size.x-pad.x*2,size.y-pad.y*2},end={at.x+room.x,at.y+room.y};
  ImDrawList_PushClipRect(draw,at,end,true);
  ImVec4 clear={0,0,0,1};if(!settings->game_default_background&&settings->custom_game_background){clear.x=settings->game_background[0];clear.y=settings->game_background[1];clear.z=settings->game_background[2];}
  ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32(clear),0,0);
  static texture* image;static animated_background* animation;static VkDescriptorSet image_set;static unsigned revision=~0u;static bool wanted;
  if(revision!=settings->game_background_revision||wanted!=(!settings->game_default_background&&settings->game_background_image)){
    vkDeviceWaitIdle(env->ctx->device);
    if(image_set)igImplVulkan_RemoveTexture(image_set);image_set=0;
    if(animation)animated_background_close(env->ctx,animation);animation=NULL;
    if(image)destroy_texture(env->ctx,image);image=NULL;
    revision=settings->game_background_revision;wanted=!settings->game_default_background&&settings->game_background_image;
    if(wanted){if(animated_background_file("app/res/user/game-background.image"))animation=animated_background_open(env->ctx,"app/res/user/game-background.image",&image);else image=create_menu_background_texture(env->ctx,"app/res/user/game-background.image");}
  }
  if(animation)image=animated_background_update(env->ctx,animation);
  bool custom_image=!settings->game_default_background&&image!=NULL;texture* background=custom_image?image:env->usr->r->bg_tex;
  int mode_index=settings->hotkeys[HOTKEY_ASSIST].active?1:0;gameplay_mode* mode=&settings->modes[mode_index];
  bool visible=mode->show_background&&(custom_image||settings->game_default_background||!settings->custom_game_background);
  if(visible&&background){
    if(!image_set)image_set=igImplVulkan_AddTexture(env->usr->r->linear_sampler,background->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    float scale=fmaxf(.01f,mode->bg_scale*(custom_image?settings->game_background_scale:1));
    const float* segment=mode_index?settings->assist_segment_color:settings->normal_segment_color;
    ImVec4 tint={custom_image?1:segment[0],custom_image?1:segment[1],custom_image?1:segment[2],1};
    ImDrawList_AddImage(draw,(ImTextureRef){NULL,(ImTextureID)image_set},at,end,(ImVec2){0,0},(ImVec2){room.x/(background->size[0]*scale),room.y/(background->size[1]*scale)},igColorConvertFloat4ToU32(tint));
  }
    float radius=fmaxf(room.x,room.y)*1.8f;
    ImVec2 center={at.x+room.x*.57f-radius,at.y+room.y*.5f};
    // bd.slang: a two-pixel soft edge, an 11.5-unit band, and 80% opacity.
    for(float y=at.y;y<end.y;y+=2){
      float run=at.x;ImU32 previous=0;
      for(float x=at.x;x<end.x;x+=2){
        float dx=x+1-center.x,dy=y+1-center.y,d=sqrtf(dx*dx+dy*dy);
        float inner=fminf(1,fmaxf(0,(radius+2-d)/2));inner=1-inner*inner*(3-2*inner);
        float outer=fminf(1,fmaxf(0,(radius+13.5f-d)/2));outer=1-outer*outer*(3-2*outer);
        float band=inner-outer,alpha=.8f*(outer*.7f+band*.4f);
        float brightness=.8f*(.2f+band);
        ImVec4 tint={color[0]*brightness,color[1]*brightness,color[2]*brightness,alpha};
        ImU32 pixel=alpha>0?igColorConvertFloat4ToU32(tint):0;
        if(pixel!=previous){
          if(previous)ImDrawList_AddRectFilled(draw,(ImVec2){run,y},(ImVec2){x,fminf(y+2,end.y)},previous,0,0);
          previous=pixel;run=x;
        }
      }
      if(previous)ImDrawList_AddRectFilled(draw,(ImVec2){run,y},(ImVec2){end.x,fminf(y+2,end.y)},previous,0,0);
    }
    ImDrawList_PopClipRect(draw);
}


// Settings the player has never clicked carry a red "New" bubble after their
// label. Which ones were clicked is kept in a file of its own, one name per
// line, so it survives settings resets and new settings start out as new.
// Fresh installs (user_settings.c writes "#fresh" first) see no bubbles at all: every key this build
// registers is marked seen up front, and while the client is still the build it was installed with no
// bubble is drawn (a keyed one is marked seen instead). Later builds bubble only what they add.
// setting_seen itself stays strict: tours and one-time notices keep their keys here too.
#define SEEN_FILE SETTINGS_SEEN_FILE
#define SEEN_MAX 4096
static char seen_settings[SEEN_MAX][64];
static int seen_count=-1;
static char seen_fresh[64]; // the build a fresh install started on, "" for players from before (or once updated)
static bool seen_fresh_pending;
static void seen_load(void);
static bool seen_known(const char* key){
  seen_load();
  for(int i=0;i<seen_count;i++)if(!strcmp(seen_settings[i],key))return true;
  return false;
}
static void seen_add(const char* key,FILE* f){
  if(seen_count>=SEEN_MAX||strlen(key)>=64||seen_known(key))return;
  strcpy(seen_settings[seen_count++],key);if(f)fprintf(f,"%s\n",key);
}
static const char* seen_build(void);
static void seen_fill_fresh(void);
static void seen_load(void){
  if(seen_count>=0)return;
  seen_count=0;FILE* f=fopen(SEEN_FILE,"r");
  if(f){char line[80];while(seen_count<SEEN_MAX&&fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n")]=0;
    if(!strcmp(line,"#fresh"))seen_fresh_pending=true;
    else if(!strncmp(line,"#fresh ",7))snprintf(seen_fresh,sizeof(seen_fresh),"%s",line+7);
    else if(line[0]&&line[0]!='#'&&strlen(line)<64)strcpy(seen_settings[seen_count++],line);}fclose(f);}
  if(seen_fresh_pending)seen_fill_fresh();
  else if(seen_fresh[0]&&strcmp(seen_fresh,seen_build()))seen_fresh[0]=0;
}
static bool setting_seen(const char* key){return seen_known(key);}
static void setting_mark_seen(const char* key){
  if(seen_known(key))return;
  FILE* f=fopen(SEEN_FILE,"a");seen_add(key,f);if(f)fclose(f);
}
// Still the build of a fresh install: no New bubble is drawn.
static bool seen_grace(void){seen_load();return seen_fresh[0]!=0;}
// A setting's label. The row it starts (the label and the control beside it,
// across the panel) counts as the setting: a click anywhere on it clears the bubble.
// Only settings this client added carry the bubble; the stock ones never do.
// The settings page: General and its kinds of setting, the two gameplay modes and theirs, and Hotkeys.
enum { PAGE_GENERAL, PAGE_NORMAL, PAGE_ASSIST, PAGE_HOTKEYS, PAGE_GAMEPLAY, PAGES };
enum { GENERAL_ALL, GENERAL_LANGUAGE, GENERAL_INTERFACE, GENERAL_DISPLAY, GENERAL_BACKGROUNDS, GENERAL_CONTROLS, GENERAL_ADVANCED, GENERAL_PRESETS, GENERAL_SOCIAL_THEME, GENERAL_SINGLEPLAYER, GENERAL_MOBILE, GENERAL_KINDS };
enum { MODE_ALL, MODE_DISPLAY, MODE_RENDER, MODE_BOOST, MODE_FOOD, MODE_FUN, MODE_KINDS };
// Each with where it is on the page, so the sidebar can show the bubble on the way there. page is PAGE_NORMAL
// for a mode's setting (it is in both), and -1 for a key no label is shown under any more.
// Every newly introduced setting must be registered here with the same stable key as its label.
// New feature actions (such as preset benchmarks) also need a visible New bubble and a seen action.
static const struct { const char* key; int page, kind; } added[]={
 {"SETTINGS_BACK_BUTTON",-1,0},
#ifdef __ANDROID__
 {"TEXT_SETTINGS_KIND_MOBILE",PAGE_GENERAL,GENERAL_MOBILE},
#ifdef __ANDROID__
 {"TEXT_MOBILE_REFRESH_RATE",PAGE_GENERAL,GENERAL_MOBILE},{"TEXT_MOBILE_SOCIAL_BUTTON_SCALE",PAGE_GENERAL,GENERAL_MOBILE},
#endif
 {"TOUCH_ZOOM_INDEPENDENT",PAGE_GENERAL,GENERAL_MOBILE},{"TEXT_TOUCH_BUTTON_SHAPES",PAGE_GENERAL,GENERAL_MOBILE},
#endif
 // Staff requests and warnings (staff_requests_ui.inc): the user menu's Send request and Issue warning, and the Admin
 // window's Warnings and Staff requests pages with their bubble on the Admin button.
 {"STAFF_SEND_REQUEST_NEW",-1,0},{"STAFF_ISSUE_WARNING_NEW",-1,0},{"STAFF_ADMIN_PAGES",-1,0},{"STAFF_ADMIN_WARNINGS",-1,0},{"STAFF_ADMIN_REQUESTS",-1,0},
 // Chat gifts and the Rewards page (gifts_ui.inc): the gift box beside a chat's input; Quests, Inventory and VIP, new tabs;
 // the store's timed VIP, added to it; the quest points reward of the admins' notifications.
 // Message replies (social_ui.c): the reply arrow on chat messages.
 {"CHAT_REPLY",-1,0},
 // Vlither Social in Private Chat (social_ui.c draw_private_conversations): its card, the Private Chat tab leads there.
 {"CHAT_ASSISTANT",-1,0},
 // Message reactions (social_ui.c): the add-reaction smiley on chat messages.
 {"CHAT_REACTIONS",-1,0},
 // Message translation (social_ui.c): the translate button left of the smiley on chat messages.
 {"CHAT_TRANSLATE",-1,0},{"SYSTEM_NOTICE_TRANSLATE",-1,0},{"BOARD_NOTICE_TRANSLATE",-1,0},{"ANNOUNCEMENT_TRANSLATE",-1,0},
 // Editing a message (social_ui.c): Edit in its menu, for an hour after sending it; the dots of the newest one lead there.
 {"CHAT_EDIT",-1,0},
 // Chat effects (chat_effects_ui.inc): Message effects and Reduce motion on My Profile → Region & Language, one bubble;
 // the VIP Send with effect button beside a chat's input.
 {"TEXT_CHAT_EFFECTS",-1,0},{"CHAT_SEND_EFFECT",-1,0},
 // Chat censoring (chat_censor_ui.inc): Censor bad words on My Profile → Region & Language.
 {"TEXT_CHAT_CENSOR",-1,0},
 // Reward animations (reward_fx.inc): on My Profile → Region & Language, below Censor bad words.
 {"TEXT_REWARD_ANIMATIONS",-1,0},
 // The chat bridge (social_ui.c Privacy page): Show my Global messages on Discord.
 {"TEXT_PRIVACY_DISCORD_BRIDGE",-1,0},
 // Hide my game client (social_ui.c Privacy page), added later.
 {"TEXT_PRIVACY_HIDE_GAME_CLIENT",-1,0},
 // Show me in public winner lists and leaderboards (social_ui.c Privacy page), added later with Recent Winners.
 {"TEXT_PRIVACY_SHOW_WINNERS",-1,0},{"WEB_PRIVACY_HIDE_CLAN_BADGES",-1,0},{"CLAN_ACHIEVEMENTS",-1,0},
 // Synchronization configuration (sync_config_ui.inc, 2026-12-06): a button added later to My Settings -> Account & Security.
 {"ACCOUNT_SYNC_CONFIG",-1,0},
 // Discord account popup (account_links_ui.inc, 2026-12-06): a button added later to My Settings -> Account & Security.
 {"ACCOUNT_DISCORD_LINK",-1,0},
 // Staff Inspection (account_links_ui.inc, 2026-12-06): a new window behind one button on profiles, admins only.
 {"STAFF_INSPECTION",-1,0},
 // Accept as exact (reserved_ui.inc, 2026-12-06): added later to the extra snake name requests.
 {"IDENTIFIER_ACCEPT_EXACT",-1,0},
 // Edit... (reserved_ui.inc, 2026-12-07): added later to the extra snake name requests, name + Match Entirety only.
 {"IDENTIFIER_EDIT",-1,0},
 // The moderator list of sent notices (announcement_ui.inc): grouped by date, with these controls added to it.
 {"CLAN_EMOJIS",-1,0},{"CLAN_DISCORD_BRIDGE",-1,0},{"CHAT_STICKERS",-1,0},{"CHAT_STICKER_FAVORITES",-1,0},{"CHAT_STICKER_EXPLORE",-1,0},{"CLAN_LEVELS",-1,0},{"CLAN_MEMBER_CARD",-1,0},{"CLAN_CARDS_VISIT",-1,0},{"CLAN_CLAIMABLE_CARDS",-1,0},{"CLAN_PUBLIC_CARDS",-1,0},{"CLAN_CLAIMABLE_MEMBERS",-1,0},{"CLAN_XP_GRAPH",-1,0},{"CLAN_STATS_TIER_LIST",-1,0},{"REACTION_CLAN_EMOJIS",-1,0},
 // The clan emoji editor (clan_emoji_editor.inc, 2026-11-21), added to the Emojis section later.
 {"CLAN_EMOJI_EDITOR",-1,0},
 // The minimap marker image editor (clan_emoji_editor.inc, 2026-11-21), added to Gameplay → Team → Configure marker later.
 {"CLAN_MARKER_IMAGE_EDITOR",-1,0},{"MINIMAP_EMOJI_PICKER",-1,0},
 {"ANNOUNCE_GROUPING",-1,0},{"ANNOUNCE_ONLY_OPEN",-1,0},{"ANNOUNCE_JUMP",-1,0},{"ANNOUNCE_COLLAPSE_ALL",-1,0},
 // The Welcome back popup's game list (social_ui.c draw_away_popup), added to the popup later.
 {"AWAY_GAME_LIST",-1,0},
 // Notice removals (negative amounts) and their Round to zero checkbox, added to the notice form later.
 {"ANNOUNCE_ROUND_ZERO",-1,0},
 {"ANNOUNCE_UNDO",-1,0},{"ANNOUNCE_VIP_ITEMS",-1,0},{"ANNOUNCE_VIP7_ITEM",-1,0},{"ANNOUNCE_VIP30_ITEM",-1,0},{"ANNOUNCE_VIP_PERMANENT_ITEM",-1,0},
 {"TEXT_GAME_LAYOUT_EDITOR",PAGE_GENERAL,GENERAL_INTERFACE},{"TEXT_LAYOUT_PLACE_ITEMS",PAGE_GENERAL,GENERAL_INTERFACE},{"TEXT_LAYOUT_VISIBILITY",PAGE_GENERAL,GENERAL_INTERFACE},{"LAYOUT_EDITOR_BACK",PAGE_GENERAL,GENERAL_INTERFACE},{"LAYOUT_CURRENT_CLAN",PAGE_GENERAL,GENERAL_INTERFACE},
 {"LAYOUT_ITEM_EDITOR",PAGE_GENERAL,GENERAL_INTERFACE},{"LAYOUT_EDGE_RESIZE",PAGE_GENERAL,GENERAL_INTERFACE},{"TEXT_LAYOUT_IMPORT_IMAGE",PAGE_GENERAL,GENERAL_INTERFACE},
 {"TEXT_LAYOUT_SHARE",-1,0},{"TEXT_LAYOUT_CARD_SAVE",-1,0},
 {"CHAT_GIFT_BUTTON",-1,0},{"CHAT_PLUS_MENU",-1,0},{"CHAT_IMAGES",-1,0},
 // The next feature set (2026-11-23): + menu rows, the party's Share, the marker size, the editor's zoom, the accounts.
 {"CHAT_SEND_AS_STAFF",-1,0},{"PARTY_SHARE",-1,0},{"CHAT_SHARE_CONFIG",-1,0},{"CHAT_SHARE_SKIN",-1,0},{"MINIMAP_ICON_SIZE",-1,0},{"SKIN_PREVIEW_ZOOM",-1,0},{"ACCOUNT_SWITCHER",-1,0},
 // The chat picker (chat_picker_ui.inc, 2026-11-21): the smiley's window, its search and its GIF / Stickers tabs; voice
 // messages (chat_voice_ui.inc), a row of the + menu.
 {"CHAT_EMOJI_PICKER",-1,0},{"CHAT_EMOJI_SEARCH",-1,0},{"CHAT_PICKER_TABS",-1,0},{"CHAT_VOICE",-1,0},{"REWARDS_QUESTS_TAB",-1,0},{"REWARDS_INVENTORY_TAB",-1,0},{"REWARDS_VIP_TAB",-1,0},{"REWARDS_STORE_VIP_TIMED",-1,0},{"PROFILE_DECORATION",-1,0},{"PROFILE_DECORATION_PACKS",-1,0},{"APPEARANCE_DECORATIONS",-1,0},{"PROFILE_SNAKEATAR",-1,0},{"ANNOUNCE_DECORATIONS",-1,0},{"DECORATION_STUDIO",-1,0},{"DECORATION_PACKLESS",-1,0},{"CLAN_DECORATIONS",-1,0},{"STORE_CHESTS",-1,0},{"INVENTORY_CHESTS",-1,0},{"INVENTORY_RECYCLE",-1,0},{"INVENTORY_MARKET",-1,0},{"REWARDS_TOP_UP_TAB",-1,0},{"VIP_LEVELS",-1,0},{"TEXT_ANNOUNCE_QUEST_POINTS",-1,0},
 {"STORE_CHEST_LIMIT_RESET",-1,0},
 // Recent Winners on the chest pages and Choice crates in the inventory (chests_ui.inc), added later.
 {"STORE_CHEST_WINNERS",-1,0},{"CHOICE_CRATES",-1,0},{"TOP_UP_BOARD",-1,0},
 // Snake Tags (snake_tags_ui.inc): several tags of the player's own, and slots to buy for them.
 {"TAG_SLOTS",-1,0},
 // The weekly quests' day runs (gifts_ui.inc, 2026-11-22): signing in, chatting and playing on 7 days in a row.
 {"QUEST_LOGIN_DAYS",-1,0},{"QUEST_CHAT_DAYS",-1,0},{"QUEST_PLAY_DAYS",-1,0},{"QUEST_DAILY_SIX",-1,0},{"QUEST_DAILY_BAR",-1,0},{"QUEST_WEEKLY_BAR",-1,0},{"QUEST_ACH_SCALES",-1,0},{"VIP_STORE_PASS",-1,0},
 // The Rewards Center (rewards_center.inc, 2026-11-22): the full-screen window behind My Profile's Rewards button; its tabs came with it.
 {"REWARDS_CENTER",-1,0},
 // Create a Party (party_invites_ui.inc): the button under the Top 10; its window, settings and invitations are covered by it.
 {"social.music_rooms",-1,0},{"social.music_rooms.track_details",-1,0},{"social.music_rooms.chat_actions",-1,0},
 {"social.music_rooms.chat_stickers",-1,0},{"social.music_rooms.chat_shortcut",-1,0},{"social.music_rooms.developers_choice",-1,0},{"social.music_rooms.chat_media",-1,0},{"social.music_rooms.play_now",-1,0},{"social.music_rooms.add_music",-1,0},{"social.music_rooms.previous_track",-1,0},
 {"social.music_rooms.selected_songs",-1,0},{"social.music_rooms.discover",-1,0},
 {"social.music_rooms.room_menu",-1,0},
 // Music room invitations (2026-12-06): Invite in a room, and Share music room in the chats' + menu.
 {"social.music_rooms.invite",-1,0},{"MUSIC_ROOM_SHARE",-1,0},
 {"PARTY_CREATE",-1,0},{"PARTY_CHAT",-1,0},
 // The full-screen clan page (clan_fullscreen.inc, 2026-11-22), for everyone now: the View button on the clan page.
 {"CLAN_FULLSCREEN_VIEW",-1,0},
 {"TEXT_HOTKEY_PICKER_TITLE",PAGE_HOTKEYS,0},{"TEXT_HOTKEY_WHEEL",PAGE_HOTKEYS,0},{"TEXT_CONFIGURE_GAME_ACTIONS",PAGE_HOTKEYS,0},{"TEXT_HOTKEY_CONFIRM_SELECTION",PAGE_HOTKEYS,0},
 {"TEXT_GAME_DEFAULT_BACKGROUND",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"TEXT_BETA_TESTERS",-1,0},{"TEXT_REGION_REQUESTS",-1,0},{"TEXT_CLAN_TRIGGER_TAGS",-1,0},{"TEXT_TOP_CLANS_ASSIGN",-1,0},{"CLAN_TAG_STANDALONE",-1,0},{"TEXT_RENAME_DISPLAY_NAME",-1,0},{"TEXT_LINK_PERMISSION",-1,0},{"TEXT_EDITOR_SNAKE_TAGS",-1,0},{"TEXT_TAG_TAB_SAVED",-1,0},{"DEV_UNCLAIMED_PROFILES",-1,0},{"RESERVED_STATIC_NAME",-1,0},{"TEXT_CLIP_CREATOR_HEART",-1,0},{"CLIP_COMMENT_STICKERS",-1,0},{"CLIP_COMMENT_REPLY",-1,0},{"CLIP_COMMENT_REACTIONS",-1,0},{"CLIP_COMMENT_TRANSLATE",-1,0},{"TEXT_CLIP_MULTI_SELECT",-1,0},{"TEXT_CLIP_BATTLEDOME_TAB",-1,0},{"TEXT_CLIP_ACK_ALL_NEW",-1,0},{"TEXT_REGIONAL_CHAT",-1,0},{"TEXT_TOP_CLANS_ALL_TIME",-1,0},{"CLAN_LEAGUES",-1,0},{"TEXT_CLAIM_CLAN_ART",-1,0},
 {"TEXT_STEERING_ADJUSTMENT",PAGE_GENERAL,GENERAL_CONTROLS},
 {"TEXT_SHOW_SNAKE_TAGS",PAGE_NORMAL,MODE_DISPLAY},
 {"TEXT_MAP_CENTER_CIRCLE",PAGE_GENERAL,GENERAL_DISPLAY},
 {"TEXT_SOCIAL_ENDPOINT",-1,0},
 {"TEXT_HIDE_FOOD",PAGE_NORMAL,MODE_FOOD},{"TEXT_DEBUG_MOBILE_HEADER",-1,0},{"TEXT_DEBUG_EXPERIMENTAL_CONNECT",-1,0},{"TEXT_DEBUG_PEPE_ART",-1,0},{"TEXT_PEPE_WORKBENCH",-1,0},
 {"PEPE_WB_JUMP",-1,0},{"PEPE_WB_GRAVITY",-1,0},{"PEPE_WB_START_SPEED",-1,0},{"PEPE_WB_TOP_SPEED",-1,0},{"PEPE_WB_ACCELERATION",-1,0},{"PEPE_WB_TRAMPOLINE_SPEED",-1,0},{"PEPE_WB_TRAMPOLINE_PACE",-1,0},{"PEPE_WB_TRAMPOLINE_FLOAT",-1,0},{"PEPE_WB_JET_THRUST",-1,0},{"PEPE_WB_JET_CLIMB",-1,0},{"PEPE_WB_JET_FUEL",-1,0},{"PEPE_WB_OXYGEN",-1,0},{"PEPE_WB_ROCKET_SECONDS",-1,0},{"PEPE_WB_ROCKET_SPEED",-1,0},{"PEPE_WB_DUCK_SPEED",-1,0},{"PEPE_WB_DUCK_SECONDS",-1,0},{"PEPE_WB_JOE_SPEED",-1,0},{"PEPE_WB_CHEER_FIRST",-1,0},{"PEPE_WB_CHEER_EVERY",-1,0},{"PEPE_WB_CHEER_SPACING",-1,0},{"PEPE_WB_SCENE_DISTANCE",-1,0},{"PEPE_WB_VEHICLE_SPEED",-1,0},{"PEPE_WB_TRUCK_SPEED",-1,0},{"PEPE_WB_AIR_GAP",-1,0},{"PEPE_WB_CHECKPOINT_FIRST",-1,0},{"PEPE_WB_CHECKPOINT_GROWTH",-1,0},{"PEPE_WB_CHECKPOINT_COINS",-1,0},{"PEPE_WB_CHECKPOINT_COINS_GROWTH",-1,0},{"PEPE_WB_PRICE_SCALE",-1,0},

 {"AI_DEV_EXIT",-1,0},{"AI_DEV_REQUEST_ACCESS",-1,0},{"AI_DEV_DOWNLOAD_PAUSE",-1,0},{"AI_DEV_DOWNLOAD_RESUME",-1,0},{"AI_DEV_DOWNLOAD_STOP",-1,0},
 {"AI_DEV_OPEN",-1,0},{"AI_DEV_REFRESH",-1,0},
 {"AI_DEV_OBSERVERS",-1,0},
 {"AI_DEV_START",-1,0},
 {"AI_DEV_STOP",-1,0},
 {"AI_DEV_DOWNLOAD",-1,0},
 {"AI_DEV_CLEAR",-1,0},
 {"AI_DEV_SERVER",-1,0},{"AI_DEV_BATCH_LIMIT",-1,0},
 {"AI_DEV_BATCH_SECONDS",-1,0},
 {"AI_DEV_BATCH_START",-1,0},
 {"AI_DEV_BATCH_PAUSE",-1,0},
 {"AI_DEV_BATCH_RESUME",-1,0},
 {"WEB_BATTLE_REPLAY_PLAY",-1,0},{"WEB_BATTLE_REPLAY_TIMELINE",-1,0},{"WEB_BATTLE_REPLAY_OPEN",-1,0},
 {"WEB_BATTLE_REPLAY_FOCUS",-1,0},
 {"WEB_BATTLE_REPLAY_SPEED",-1,0},
 {"WEB_BATTLE_REPLAY_FOOD",-1,0},
 {"WEB_BATTLE_REPLAY_RADIUS",-1,0},
 {"WEB_BATTLE_REPLAY_SELECTION",-1,0},
 {"WEB_BATTLE_REPLAY_EXPORT",-1,0},
 {"TEXT_CLAN_CUSTOM_GOAL",-1,0},{"TEXT_PARTNER_PROGRAM",-1,0},{"TEXT_PARTNER_WEEKLY_PLAY",-1,0},{"PARTNER_PROGRAM_SHORTCUT",-1,0},{"TEXT_PARTNER_CLAIM_ALL",-1,0},{"TEXT_PARTNER_DISCORD_CLAIM_ALL",-1,0},{"TEXT_PARTNER_PURCHASE_CONFIRM",-1,0},{"TEXT_PARTNER_REFRESH",-1,0},{"TEXT_PARTNER_CLAIM",-1,0},{"TEXT_PARTNER_DISCORD_REWARDS",-1,0},{"TEXT_PARTNER_EULA_ACCEPT",-1,0},{"TEXT_PARTNER_LINK",-1,0},{"TEXT_PARTNER_ENTER_CODE",-1,0},{"TEXT_PARTNER_CONTRACT",-1,0},{"TEXT_PARTNER_OPEN_PAGE",-1,0},{"TEXT_PARTNER_SPECTATOR",-1,0},{"TEXT_PARTNER_STATS",-1,0},{"TEXT_PARTNER_STREAMING",-1,0},{"TEXT_PARTNER_REVIEW",-1,0},{"TEXT_PLAY_MODE",-1,0},{"TEXT_PLAY_SINGLEPLAYER",-1,0},{"TEXT_PLAY_PEPE_RUN",-1,0},{"SINGLEPLAYER_CONFIGURE",PAGE_GENERAL,GENERAL_SINGLEPLAYER},{"SINGLEPLAYER_LIMIT_516",PAGE_GENERAL,GENERAL_SINGLEPLAYER},{"TEXT_SINGLEPLAYER_BOTS",PAGE_GENERAL,GENERAL_SINGLEPLAYER},{"TEXT_SINGLEPLAYER_SMARTNESS",PAGE_GENERAL,GENERAL_SINGLEPLAYER},{"TEXT_SINGLEPLAYER_SKIP_SETUP",PAGE_GENERAL,GENERAL_SINGLEPLAYER},{"TEXT_HOTKEY_REVERSE_STEERING",PAGE_HOTKEYS,0},{"HUD_VISIBILITY_CYCLE",PAGE_HOTKEYS,0},{"INCOGNITO_FOOD_CYCLE",PAGE_HOTKEYS,0},{"TEXT_DEBUG_AI_TRAINING",-1,0},{"TEXT_PLAY_AI",-1,0},{"TEXT_AI_TRAIN_NOW",-1,0},{"TEXT_STREAMERS",-1,0},{"STREAMERS_LIVE_SHORTCUT",-1,0},{"TITLE_CLAN_SHORTCUT",-1,0},{"TITLE_CLIPS_SHORTCUT",-1,0},{"TEXT_STREAMER_RADAR",-1,0},{"STREAMER_RADAR_CHANGE",-1,0},{"STREAMER_RADAR_AUTO_DETECT",-1,0},{"STREAMER_RADAR_SOURCE",-1,0},{"STREAMER_RADAR_STREAM",-1,0},{"STREAMER_RADAR_URL",-1,0},{"STREAMER_RADAR_POSITION",-1,0},{"STREAMER_RADAR_SIZE",-1,0},{"STREAMER_RADAR_START",-1,0},{"STREAMER_RADAR_DOT",-1,0},{"STREAMER_RADAR_ARROW",-1,0},{"STREAMER_RADAR_ARROW_SIZE",-1,0},{"STREAMER_RADAR_SHORTCUT",-1,0},{"STREAMER_RADAR_SOUND",-1,0},{"HELP_GUIDED_TOURS",-1,0},{"CONFIG_REPOSITORY",-1,0},{"CONFIG_REPO_READ_MORE",-1,0},{"CONFIG_REPO_EDIT_DETAILS",-1,0},{"CONFIG_REPO_SHARE",-1,0},
 {"SPINE_COLOR",PAGE_NORMAL,MODE_RENDER},{"TEXT_SOCIAL_EDGE_SPACE",PAGE_GENERAL,GENERAL_SOCIAL_THEME},
  {"TEXT_LANGUAGE",PAGE_GENERAL,GENERAL_LANGUAGE},{"TEXT_KILLCAM_TITLE",PAGE_GENERAL,GENERAL_ADVANCED},{"TEXT_MAIN_MENU_BACKGROUND_LABEL",PAGE_GENERAL,GENERAL_BACKGROUNDS},
  {"TEXT_GAME_BACKGROUND_LABEL",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"TEXT_TOP_TEN_TITLE_LABEL",PAGE_GENERAL,GENERAL_INTERFACE},
  {"TEXT_SKIN_TRANSPARENCY_387BABB1",PAGE_NORMAL,MODE_RENDER},{"TEXT_TRANSPARENCY_MODE_A34072F6",PAGE_NORMAL,MODE_RENDER},
  {"TEXT_FOOD_SHADER_487392FD",-1,0},{"TEXT_HEAD_MARKER_1C233112",PAGE_HOTKEYS,0},{"TEXT_CHATS_EF5B4049",PAGE_HOTKEYS,0},
  {"TEXT_RESOLUTION_SCALE_F3931361",PAGE_GENERAL,GENERAL_DISPLAY},{"TEXT_BOT_DETECTION_F21FF454",PAGE_GENERAL,GENERAL_ADVANCED},
  {"TEXT_ENTER_BOT_IN_CHAT_2BBB5B31",PAGE_GENERAL,GENERAL_ADVANCED},{"TEXT_UNIFORM_NICK_COLOR_2F58D823",PAGE_GENERAL,GENERAL_INTERFACE},
  {"TEXT_UI_UPDATE_RATE_9F3DCFEC",PAGE_GENERAL,GENERAL_INTERFACE},{"TEXT_HOTKEY_SAVE_THAT",PAGE_HOTKEYS,0},
  {"TEXT_INTERACTION",PAGE_HOTKEYS,0},{"INTERACTION_STICKERS",PAGE_GENERAL,GENERAL_INTERFACE},{"TEXT_HOTKEY_CLAN_SIGNALS",PAGE_HOTKEYS,0},{"SIGNAL_MENU_STYLE",PAGE_GENERAL,GENERAL_CONTROLS},{"TEXT_PERF_GRAPH",PAGE_GENERAL,GENERAL_INTERFACE},{"TEXT_HOTKEY_RECORDING",PAGE_HOTKEYS,0},
  {"TEXT_DISABLE_ZOOM",PAGE_GENERAL,GENERAL_DISPLAY},{"TEXT_UI_FONT",PAGE_GENERAL,GENERAL_INTERFACE},{"TEXT_REVERSE_STEERING",PAGE_GENERAL,GENERAL_CONTROLS},
  {"TEXT_HEAD_MARKER_STYLE",-1,0},{"HEAD_MARKER_DANGER",PAGE_GENERAL,GENERAL_ADVANCED},{"TEXT_CLASSIC_MINIMAP",PAGE_GENERAL,GENERAL_INTERFACE},
  {"TEXT_ALWAYS_SHOW_HOTKEYS",PAGE_GENERAL,GENERAL_INTERFACE},
  {"TEXT_FOOD_COLOR_RANGE",PAGE_NORMAL,MODE_FOOD},{"TEXT_FOOD_SHADER_ROTATION",PAGE_NORMAL,MODE_FOOD},{"PRESET_BENCHMARK",PAGE_GENERAL,GENERAL_PRESETS},
#ifndef __ANDROID__
  {"TEXT_SETTINGS_FPS_BUDGET",PAGE_GENERAL,GENERAL_ALL},
#endif
  // A setting that had its bubble clicked away and has gained options since: a key of its own for those
  // (see setting_label_mode_as), so the bubble is back until it is clicked again.
  {"FOOD_SHADER_CUSTOM",PAGE_NORMAL,MODE_FOOD},{"BOOST_EFFECT_NEON",PAGE_NORMAL,MODE_BOOST},{"TEXT_FOOD_BRIGHTNESS",PAGE_NORMAL,MODE_FOOD},{"TEXT_FOOD_NEON",PAGE_NORMAL,MODE_FOOD},
  {"TEXT_SNAKE_MOUTH",PAGE_NORMAL,MODE_FUN},{"TEXT_SNAKE_EMOTIONS",PAGE_NORMAL,MODE_FUN},{"TEXT_FOOD_VILLAGE",PAGE_NORMAL,MODE_FUN},
  {"TEXT_CUSTOM_CURSOR",PAGE_GENERAL,GENERAL_CONTROLS},{"TEXT_CURSOR_COLOR",PAGE_GENERAL,GENERAL_CONTROLS},{"TEXT_GORE",PAGE_NORMAL,MODE_FUN},{"TEXT_SNAKE_LIMBS",PAGE_NORMAL,MODE_FUN},{"TEXT_HIGH_VISIBILITY",PAGE_NORMAL,MODE_RENDER},{"TEXT_CLASSIC_LOOK",PAGE_NORMAL,MODE_RENDER},{"TEXT_SMOOTH_SKIN",PAGE_NORMAL,MODE_RENDER},
  {"TEXT_FOOD_OPACITY",PAGE_NORMAL,MODE_FOOD},{"TEXT_BOOST_PULSE_INTERVAL",PAGE_NORMAL,MODE_BOOST},{"TEXT_BOOST_SEGMENT_COLORS",PAGE_NORMAL,MODE_BOOST},{"TEXT_FOOD_FLICKER_INTERVAL",PAGE_NORMAL,MODE_FOOD},{"BACKGROUND_ANIMATED_MENU",-1,0},{"BACKGROUND_EFFECTS_MENU",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"SOCIAL_THEME_FX_GRID_MODE_CURSOR",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_THEME_FX_GRID_MODE_RANDOM",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"BACKGROUND_FX_MENU_GRID_MODE_CURSOR",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU_GRID_MODE_RANDOM",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_GRID_MODE_CURSOR",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_GRID_MODE_RANDOM",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"SOCIAL_THEME_FX_GRID",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_THEME_FX_NETWORK",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_THEME_FX_NETWORK_REACH",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_THEME_FX_NETWORK_COUNT",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"BACKGROUND_EFFECTS_MENU_NETWORK",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU_NETWORK",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU_NETWORK_REACH",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU_NETWORK_COUNT",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"SOCIAL_THEME_FX_GRID_MODE",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_THEME_FX_GRID_COLOR",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_THEME_FX_GRID_AREA",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"BACKGROUND_FX_MENU_GRID",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU_GRID_MODE",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU_GRID_COLOR",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_FX_MENU_GRID_AREA",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_GRID",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_GRID_MODE",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_GRID_COLOR",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_GRID_AREA",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"SOCIAL_THEME_FX",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_THEME_FX_BLOB",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"BACKGROUND_FX_MENU_BLOB",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_BLOB",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"SOCIAL_THEME_FX_GALAXY",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"BACKGROUND_FX_MENU_GALAXY",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_GALAXY",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"SOCIAL_THEME_FX_SMOKE",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"BACKGROUND_FX_MENU_SMOKE",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_EFFECTS_MENU_SMOKE",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_GAME_GALAXY_ROW",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_GAME_PROCEDURAL_ROW",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_GAME_INTERACTIVE_ROW",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_GAME_GALAXY_INTERACTIVE",PAGE_GENERAL,GENERAL_BACKGROUNDS},{ "BACKGROUND_GAME_GALAXY_QUALITY",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_GAME_GALAXY_PROCEDURAL",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_GAME_GALAXY",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_GAME_GALAXY_STARS",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"BACKGROUND_ANIMATED_GAME",PAGE_GENERAL,GENERAL_BACKGROUNDS},{"SOCIAL_SPECIAL_AUTO",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_HEMISPHERE",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_CATEGORY",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_MOTION",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_DECORATIONS",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_SPEED",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_THEME_1",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_THEME_2",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_THEME_3",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_THEME_4",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_THEME_5",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_THEME_6",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_THEME_7",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_0",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_1",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_2",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_3",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_4",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_5",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_6",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_7",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_8",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_9",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_10",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_11",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_12",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_ENTITY_13",PAGE_GENERAL,GENERAL_SOCIAL_THEME},{"SOCIAL_SPECIAL_HOLIDAY",PAGE_GENERAL,GENERAL_SOCIAL_THEME}};
static bool setting_is_new(const char* key){
  // A mode's settings are keyed "<name>#<mode>".
  size_t length=strcspn(key,"#");
  for(size_t i=0;i<sizeof(added)/sizeof(added[0]);i++)if(strlen(added[i].key)==length&&!strncmp(added[i].key,key,length))return true;
  return false;
}
// Whether a setting on this page (and of this kind, or of any for 0) is new and has not been clicked yet.
static bool settings_section_new(int page,int kind){
  // Gameplay shows both modes.
  if(page==PAGE_GAMEPLAY)return settings_section_new(PAGE_NORMAL,kind)||settings_section_new(PAGE_ASSIST,kind);
  int listed=page==PAGE_ASSIST?PAGE_NORMAL:page;
  for(size_t i=0;i<sizeof(added)/sizeof(added[0]);i++){
    if(added[i].page<0||added[i].page!=listed||(kind&&added[i].kind!=kind))continue;
    char key[64];
    if(listed==PAGE_NORMAL)snprintf(key,sizeof(key),"%.56s#%d",added[i].key,page-PAGE_NORMAL);else snprintf(key,sizeof(key),"%.60s",added[i].key);
    if(!setting_seen(key))return true;
  }
  return false;
}
bool ui_settings_seen(const char* key){return setting_seen(key);}
void ui_settings_mark_seen(const char* key){setting_mark_seen(key);}
// The red "New" pill, drawn with its left edge at x and centred on a line starting at y and line pixels tall. Returns its width.
// A bubble's children: what it leads to, which go with it when the bubble itself is clicked.
static const struct { const char* parent; const char* child; } bubble_children[]={
 {"TEXT_SETTINGS_KIND_MOBILE","TEXT_MOBILE_REFRESH_RATE"},{"TEXT_SETTINGS_KIND_MOBILE","TEXT_MOBILE_SOCIAL_BUTTON_SCALE"},{"TEXT_SETTINGS_KIND_MOBILE","TOUCH_ZOOM_INDEPENDENT"},{"TEXT_SETTINGS_KIND_MOBILE","TEXT_TOUCH_BUTTON_SHAPES"},
 {"CONFIG_REPOSITORY","CONFIG_REPO_READ_MORE"},{"CONFIG_REPOSITORY","CONFIG_REPO_EDIT_DETAILS"},{"CONFIG_REPOSITORY","CONFIG_REPO_SHARE"},
 {"social.music_rooms","social.music_rooms.track_details"},{"social.music_rooms","social.music_rooms.chat_actions"},
 {"social.music_rooms","social.music_rooms.chat_stickers"},{"social.music_rooms","social.music_rooms.chat_shortcut"},
 {"social.music_rooms","social.music_rooms.developers_choice"},{"social.music_rooms","social.music_rooms.chat_media"},{"social.music_rooms","social.music_rooms.play_now"},{"social.music_rooms","social.music_rooms.add_music"},{"social.music_rooms","social.music_rooms.previous_track"},
 {"social.music_rooms.add_music","social.music_rooms.developers_choice"},
 {"social.music_rooms.add_music","social.music_rooms.selected_songs"},{"social.music_rooms.add_music","social.music_rooms.discover"},
 {"social.music_rooms","social.music_rooms.room_menu"},
 {"social.music_rooms","social.music_rooms.invite"},
 // The weekly quests' day runs (2026-11-22), added to the Quests tab later.
 {"REWARDS_QUESTS_TAB","QUEST_LOGIN_DAYS"},{"REWARDS_QUESTS_TAB","QUEST_CHAT_DAYS"},{"REWARDS_QUESTS_TAB","QUEST_PLAY_DAYS"},
 // Six dailies with Claim, the daily points bar and achievement Scales (2026-12-07); the VIP Store's level pass.
 {"REWARDS_QUESTS_TAB","QUEST_DAILY_SIX"},{"REWARDS_QUESTS_TAB","QUEST_DAILY_BAR"},{"REWARDS_QUESTS_TAB","QUEST_WEEKLY_BAR"},{"REWARDS_QUESTS_TAB","QUEST_ACH_SCALES"},{"REWARDS_VIP_TAB","VIP_STORE_PASS"},
 {"ANNOUNCE_VIP_ITEMS","ANNOUNCE_VIP7_ITEM"},{"ANNOUNCE_VIP_ITEMS","ANNOUNCE_VIP30_ITEM"},{"ANNOUNCE_VIP_ITEMS","ANNOUNCE_VIP_PERMANENT_ITEM"},
 {"ANNOUNCE_GROUPING","ANNOUNCE_ONLY_OPEN"},{"ANNOUNCE_GROUPING","ANNOUNCE_JUMP"},{"ANNOUNCE_GROUPING","ANNOUNCE_COLLAPSE_ALL"},
 // Allow Standalone on clan tags (2026-11-16), added to the clan trigger tags later.
 {"TEXT_CLAN_TRIGGER_TAGS","CLAN_TAG_STANDALONE"},
 // Sticker favorites (2026-11-16), added to stickers later: the star and the picker's Favorites tab.
 // The chat input's + menu (2026-11-21) holds these; Images came with it.
 {"TEXT_GAME_LAYOUT_EDITOR","LAYOUT_ITEM_EDITOR"},{"LAYOUT_ITEM_EDITOR","LAYOUT_EDGE_RESIZE"},{"LAYOUT_ITEM_EDITOR","TEXT_LAYOUT_IMPORT_IMAGE"},
 {"TEXT_GAME_LAYOUT_EDITOR","LAYOUT_EDITOR_BACK"},{"TEXT_GAME_LAYOUT_EDITOR","LAYOUT_CURRENT_CLAN"},{"TEXT_GAME_LAYOUT_EDITOR","TEXT_LAYOUT_PLACE_ITEMS"},{"TEXT_LAYOUT_PLACE_ITEMS","TEXT_LAYOUT_VISIBILITY"},
 {"CHAT_PLUS_MENU","TEXT_LAYOUT_SHARE"},{"TEXT_LAYOUT_SHARE","TEXT_LAYOUT_CARD_SAVE"},
 {"CHAT_PLUS_MENU","CHAT_IMAGES"},{"CHAT_PLUS_MENU","CHAT_STICKERS"},{"CHAT_PLUS_MENU","CHAT_GIFT_BUTTON"},{"CHAT_PLUS_MENU","CHAT_SEND_EFFECT"},{"CHAT_PLUS_MENU","CHAT_VOICE"},
 // The chat picker (2026-11-21): its search and bottom tabs were added to the emoji window; stickers moved into it.
 {"CHAT_EMOJI_PICKER","CHAT_EMOJI_SEARCH"},{"CHAT_EMOJI_PICKER","CHAT_PICKER_TABS"},{"CHAT_EMOJI_PICKER","CHAT_STICKERS"},
 // The clan Level section's 7-day XP graph (2026-11-21), added to it later: opened by clicking the XP bar.
 {"CLAN_LEVELS","CLAN_XP_GRAPH"},
 // The claimable accounts on clan Members (2026-11-29), added to the member list later.
 {"CLAN_MEMBER_CARD","CLAN_CLAIMABLE_MEMBERS"},
 // The clan emoji editor (2026-11-21), added to the Emojis section later: opened by Choose picture.
 {"CLAN_EMOJIS","CLAN_EMOJI_EDITOR"},
 {"CHAT_STICKERS","CHAT_STICKER_FAVORITES"},{"CHAT_STICKERS","CHAT_STICKER_EXPLORE"},
 // Static Name on the unclaimed account editor (2026-11-28): reached through the Admin button and its Reserved page.
 {"STAFF_ADMIN_PAGES","RESERVED_STATIC_NAME"},
 {"STAFF_ADMIN_PAGES","STAFF_ADMIN_WARNINGS"},{"STAFF_ADMIN_PAGES","DECORATION_STUDIO"},{"DECORATION_STUDIO","DECORATION_PACKLESS"},{"PROFILE_DECORATION","PROFILE_DECORATION_PACKS"},{"STORE_CHESTS","INVENTORY_CHESTS"},{"STORE_CHESTS","STORE_CHEST_LIMIT_RESET"},{"STORE_CHESTS","STORE_CHEST_WINNERS"},{"REWARDS_TOP_UP_TAB","TOP_UP_BOARD"},{"REWARDS_INVENTORY_TAB","CHOICE_CRATES"},{"REWARDS_INVENTORY_TAB","INVENTORY_RECYCLE"},{"REWARDS_INVENTORY_TAB","INVENTORY_MARKET"},{"REWARDS_VIP_TAB","VIP_LEVELS"},{"STAFF_ADMIN_PAGES","STAFF_ADMIN_REQUESTS"},
 {"TEXT_HOTKEY_PICKER_TITLE","TEXT_HOTKEY_WHEEL"},{"TEXT_HOTKEY_PICKER_TITLE","TEXT_HOTKEY_CONFIRM_SELECTION"},
 {"KILLCAM_MY_CLIPS","TEXT_CLIP_BATTLEDOME_TAB"},{"KILLCAM_MY_CLIPS","TEXT_CLIP_ACK_ALL_NEW"},{"KILLCAM_MY_CLIPS","TEXT_CLIP_MULTI_SELECT"},{"KILLCAM_MY_CLIPS","TEXT_CLIP_CREATOR_HEART"},{"KILLCAM_MY_CLIPS","CLIP_COMMENT_STICKERS"},
 // Reply threads, reactions and translate on Clip Repository comments (2026-12-08).
 {"KILLCAM_MY_CLIPS","CLIP_COMMENT_REPLY"},{"KILLCAM_MY_CLIPS","CLIP_COMMENT_REACTIONS"},{"KILLCAM_MY_CLIPS","CLIP_COMMENT_TRANSLATE"},
 {"TEXT_PARTNER_PROGRAM","PARTNER_PROGRAM_SHORTCUT"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_CLAIM_ALL"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_WEEKLY_PLAY"},{"TEXT_PARTNER_OPEN_PAGE","TEXT_PARTNER_WEEKLY_PLAY"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_DISCORD_CLAIM_ALL"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_PURCHASE_CONFIRM"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_REFRESH"},{"TEXT_PARTNER_CONTRACT","TEXT_PARTNER_REFRESH"},{"TEXT_PARTNER_CLAIM","TEXT_PARTNER_CLAIM_ALL"},{"TEXT_PARTNER_DISCORD_REWARDS","TEXT_PARTNER_DISCORD_CLAIM_ALL"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_CLAIM"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_DISCORD_REWARDS"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_EULA_ACCEPT"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_LINK"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_ENTER_CODE"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_CONTRACT"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_OPEN_PAGE"},{"TEXT_PARTNER_OPEN_PAGE","TEXT_PARTNER_SPECTATOR"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_STATS"},{"TEXT_PARTNER_PROGRAM","TEXT_PARTNER_STREAMING"},
 {"TEXT_DEBUG_MENU","TEXT_SOCIAL_ENDPOINT"},{"TEXT_DEBUG_EXPERIMENTS","TEXT_SOCIAL_ENDPOINT"},
{"TEXT_PEPE_WORKBENCH","PEPE_WB_JUMP"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_GRAVITY"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_START_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_TOP_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_ACCELERATION"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_TRAMPOLINE_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_TRAMPOLINE_PACE"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_TRAMPOLINE_FLOAT"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_JET_THRUST"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_JET_CLIMB"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_JET_FUEL"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_OXYGEN"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_ROCKET_SECONDS"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_ROCKET_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_DUCK_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_DUCK_SECONDS"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_JOE_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_CHEER_FIRST"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_CHEER_EVERY"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_CHEER_SPACING"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_SCENE_DISTANCE"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_VEHICLE_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_TRUCK_SPEED"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_AIR_GAP"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_CHECKPOINT_FIRST"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_CHECKPOINT_GROWTH"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_CHECKPOINT_COINS"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_CHECKPOINT_COINS_GROWTH"},{"TEXT_PEPE_WORKBENCH","PEPE_WB_PRICE_SCALE"},
{"SERVER_WORLD_VIEW","SERVER_WORLD_FAVORITE"},{"SERVER_WORLD_VIEW","SERVER_WORLD_PLAY"},{"SERVER_WORLD_VIEW","SERVER_WORLD_SEARCH"},{"TEXT_STREAMERS","TEXT_STREAMER_RADAR"},{"TEXT_STREAMER_RADAR","STREAMER_RADAR_CHANGE"},{"TEXT_STREAMER_RADAR","STREAMER_RADAR_AUTO_DETECT"},{"TEXT_STREAMERS","STREAMERS_LIVE_SHORTCUT"},{"TEXT_STREAMER_RADAR","STREAMER_RADAR_START"},{"STREAMER_RADAR_START","STREAMER_RADAR_SHORTCUT"},{"STREAMER_RADAR_START","STREAMER_RADAR_SOUND"},{"TEXT_STREAMER_RADAR","STREAMER_RADAR_POSITION"},{"TEXT_STREAMER_RADAR","STREAMER_RADAR_DOT"},{"TEXT_STREAMER_RADAR","STREAMER_RADAR_ARROW"},{"STREAMER_RADAR_ARROW","STREAMER_RADAR_ARROW_SIZE"},{"STREAMER_RADAR_POSITION","STREAMER_RADAR_SIZE"},{"TEXT_STREAMER_RADAR","STREAMER_RADAR_SOURCE"},{"STREAMER_RADAR_SOURCE","STREAMER_RADAR_STREAM"},{"STREAMER_RADAR_SOURCE","STREAMER_RADAR_URL"},
{"SOCIAL_THEME_FX_GRID_MODE","SOCIAL_THEME_FX_GRID_MODE_CURSOR"},{"SOCIAL_THEME_FX_GRID_MODE","SOCIAL_THEME_FX_GRID_MODE_RANDOM"},{"BACKGROUND_FX_MENU_GRID_MODE","BACKGROUND_FX_MENU_GRID_MODE_CURSOR"},{"BACKGROUND_FX_MENU_GRID_MODE","BACKGROUND_FX_MENU_GRID_MODE_RANDOM"},{"BACKGROUND_EFFECTS_MENU_GRID_MODE","BACKGROUND_EFFECTS_MENU_GRID_MODE_CURSOR"},{"BACKGROUND_EFFECTS_MENU_GRID_MODE","BACKGROUND_EFFECTS_MENU_GRID_MODE_RANDOM"},
  {"SOCIAL_THEME_FX","SOCIAL_THEME_FX_NETWORK"},{"SOCIAL_THEME_FX_NETWORK","SOCIAL_THEME_FX_NETWORK_REACH"},{"SOCIAL_THEME_FX_NETWORK","SOCIAL_THEME_FX_NETWORK_COUNT"},
  {"BACKGROUND_EFFECTS_MENU","BACKGROUND_EFFECTS_MENU_NETWORK"},{"BACKGROUND_EFFECTS_MENU_NETWORK","BACKGROUND_FX_MENU_NETWORK"},{"BACKGROUND_FX_MENU","BACKGROUND_FX_MENU_NETWORK"},{"BACKGROUND_FX_MENU_NETWORK","BACKGROUND_FX_MENU_NETWORK_REACH"},{"BACKGROUND_FX_MENU_NETWORK","BACKGROUND_FX_MENU_NETWORK_COUNT"},
  {"SOCIAL_THEME_FX","SOCIAL_THEME_FX_GRID"},{"SOCIAL_THEME_FX_GRID","SOCIAL_THEME_FX_GRID_MODE"},{"SOCIAL_THEME_FX_GRID","SOCIAL_THEME_FX_GRID_COLOR"},{"SOCIAL_THEME_FX_GRID","SOCIAL_THEME_FX_GRID_AREA"},{"BACKGROUND_FX_MENU","BACKGROUND_FX_MENU_GRID"},{"BACKGROUND_FX_MENU_GRID","BACKGROUND_FX_MENU_GRID_MODE"},{"BACKGROUND_FX_MENU_GRID","BACKGROUND_FX_MENU_GRID_COLOR"},{"BACKGROUND_FX_MENU_GRID","BACKGROUND_FX_MENU_GRID_AREA"},{"BACKGROUND_EFFECTS_MENU","BACKGROUND_EFFECTS_MENU_GRID"},{"BACKGROUND_EFFECTS_MENU_GRID","BACKGROUND_EFFECTS_MENU_GRID_MODE"},{"BACKGROUND_EFFECTS_MENU_GRID","BACKGROUND_EFFECTS_MENU_GRID_COLOR"},{"BACKGROUND_EFFECTS_MENU_GRID","BACKGROUND_EFFECTS_MENU_GRID_AREA"},
  {"BACKGROUND_EFFECTS_MENU","BACKGROUND_FX_MENU"},{"BACKGROUND_EFFECTS_MENU","BACKGROUND_EFFECTS_MENU_BLOB"},{"BACKGROUND_EFFECTS_MENU_BLOB","BACKGROUND_FX_MENU_BLOB"},
  {"BACKGROUND_FX_MENU","BACKGROUND_FX_MENU_BLOB"},{"SOCIAL_THEME_FX","SOCIAL_THEME_FX_BLOB"},
  {"BACKGROUND_EFFECTS_MENU","BACKGROUND_EFFECTS_MENU_GALAXY"},{"BACKGROUND_EFFECTS_MENU_GALAXY","BACKGROUND_FX_MENU_GALAXY"},{"BACKGROUND_FX_MENU","BACKGROUND_FX_MENU_GALAXY"},{"SOCIAL_THEME_FX","SOCIAL_THEME_FX_GALAXY"},
  {"BACKGROUND_ANIMATED_GAME","TEXT_GAME_DEFAULT_BACKGROUND"},{"BACKGROUND_ANIMATED_GAME","BACKGROUND_GAME_GALAXY_ROW"},{"BACKGROUND_GAME_GALAXY_ROW","BACKGROUND_GAME_GALAXY"},{"BACKGROUND_GAME_GALAXY","BACKGROUND_GAME_GALAXY_STARS"},
  {"BACKGROUND_ANIMATED_GAME","BACKGROUND_GAME_PROCEDURAL_ROW"},{"BACKGROUND_GAME_PROCEDURAL_ROW","BACKGROUND_GAME_GALAXY_PROCEDURAL"},{"BACKGROUND_GAME_GALAXY_ROW","BACKGROUND_GAME_PROCEDURAL_ROW"},{"BACKGROUND_GAME_GALAXY","BACKGROUND_GAME_GALAXY_PROCEDURAL"},
  {"BACKGROUND_ANIMATED_GAME","BACKGROUND_GAME_INTERACTIVE_ROW"},{"BACKGROUND_GAME_PROCEDURAL_ROW","BACKGROUND_GAME_INTERACTIVE_ROW"},{"BACKGROUND_GAME_INTERACTIVE_ROW","BACKGROUND_GAME_GALAXY_INTERACTIVE"},{ "BACKGROUND_GAME_GALAXY_INTERACTIVE","BACKGROUND_GAME_GALAXY_QUALITY"},{"BACKGROUND_GAME_GALAXY_PROCEDURAL","BACKGROUND_GAME_GALAXY_INTERACTIVE"},
  {"BACKGROUND_EFFECTS_MENU","BACKGROUND_EFFECTS_MENU_SMOKE"},{"BACKGROUND_EFFECTS_MENU_SMOKE","BACKGROUND_FX_MENU_SMOKE"},{"BACKGROUND_FX_MENU","BACKGROUND_FX_MENU_SMOKE"},{"BACKGROUND_FX_MENU_GALAXY","BACKGROUND_FX_MENU_SMOKE"},{"SOCIAL_THEME_FX","SOCIAL_THEME_FX_SMOKE"},{"SOCIAL_THEME_FX_GALAXY","SOCIAL_THEME_FX_SMOKE"},
  {"SINGLEPLAYER_CONFIGURE","SINGLEPLAYER_LIMIT_516"},{"SINGLEPLAYER_CONFIGURE","TEXT_SINGLEPLAYER_BOTS"},{"SINGLEPLAYER_CONFIGURE","TEXT_SINGLEPLAYER_SMARTNESS"},{"SINGLEPLAYER_CONFIGURE","TEXT_SINGLEPLAYER_SKIP_SETUP"},
  {"TEXT_PLAY_MODE","TEXT_PLAY_SINGLEPLAYER"},{"TEXT_PLAY_MODE","TEXT_PLAY_PEPE_RUN"},{"TEXT_PLAY_MODE","TEXT_PLAY_AI"},{"LAYOUT_PICKER","LAYOUT_CLASSIC"},{"LAYOUT_PICKER","LAYOUT_NTL"},{"AI_DEV_OPEN","AI_DEV_EXIT"},
{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_AUTO"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_HEMISPHERE"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_MOTION"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_DECORATIONS"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_SPEED"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_THEME_1"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_THEME_2"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_THEME_3"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_THEME_4"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_THEME_5"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_THEME_6"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_THEME_7"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_0"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_1"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_2"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_3"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_4"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_5"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_6"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_7"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_8"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_9"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_10"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_11"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_12"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_ENTITY_13"},{"SOCIAL_SPECIAL_CATEGORY","SOCIAL_SPECIAL_HOLIDAY"},};
// Bubble keys outside added[] and bubble_children; a fresh install marks them seen with the rest.
// Not for one-time notices or tours (CHESTS_NOTICE, TOUR_*): new players must still get those.
static const char* const unlisted_bubbles[]={
 "BACKGROUND_GAME_GALAXY_QUALITY","FLAG_DISPUTE","KILLCAM_SAVE_THAT","PRESET_NTL","PRESET_SLITHER_LOL","RECORDING_CAPTURE_CURSOR",
 "SETTINGS_COPY_ARROWS","SETTINGS_COPY_MODE","SKIN_SUBMIT_COSMETICS","TEXT_AI_KEEP_ASK","TEXT_AI_KEEP_DEFAULT_STYLE","TEXT_AI_KEEP_DONT_ASK",
 "BOARD_PEPE_RUNNER",
};
// What this build counts as "now": its version and a hash of every key it registers, so a release
// that only adds keys (mobile keeps APP_VERSION) still ends a fresh install's grace.
static const char* seen_build(void){
  static char build[64];if(build[0])return build;
  unsigned h=2166136261u;
  #define SEEN_HASH(text) for(const char* c=(text);*c;c++)h=(h^(unsigned char)*c)*16777619u
  for(size_t i=0;i<sizeof(added)/sizeof(added[0]);i++)SEEN_HASH(added[i].key);
  for(size_t i=0;i<sizeof(bubble_children)/sizeof(bubble_children[0]);i++){SEEN_HASH(bubble_children[i].parent);SEEN_HASH(bubble_children[i].child);}
  for(size_t i=0;i<sizeof(unlisted_bubbles)/sizeof(unlisted_bubbles[0]);i++)SEEN_HASH(unlisted_bubbles[i]);
  #undef SEEN_HASH
  snprintf(build,sizeof(build),"%s-%08x",APP_VERSION,h);return build;
}
// The first read after a fresh install: everything registered goes in as seen, the file gets the build.
static void seen_fill_fresh(void){
  seen_fresh_pending=false;snprintf(seen_fresh,sizeof(seen_fresh),"%s",seen_build());
  FILE* f=fopen(SEEN_FILE,"w");if(!f)return;
  fprintf(f,"#fresh %s\n",seen_fresh);
  for(int i=0;i<seen_count;i++)fprintf(f,"%s\n",seen_settings[i]);
  char key[64];
  for(size_t i=0;i<sizeof(added)/sizeof(added[0]);i++){
    if(added[i].page==PAGE_NORMAL){for(int m=0;m<2;m++){snprintf(key,sizeof(key),"%.56s#%d",added[i].key,m);seen_add(key,f);}}
    else seen_add(added[i].key,f);
  }
  for(size_t i=0;i<sizeof(bubble_children)/sizeof(bubble_children[0]);i++){seen_add(bubble_children[i].parent,f);seen_add(bubble_children[i].child,f);}
  for(size_t i=0;i<sizeof(unlisted_bubbles)/sizeof(unlisted_bubbles[0]);i++)seen_add(unlisted_bubbles[i],f);
  fclose(f);
}
void ui_settings_clear_bubble(const char* key){
  setting_mark_seen(key);
  for(size_t i=0;i<sizeof(bubble_children)/sizeof(bubble_children[0]);i++)if(!strcmp(bubble_children[i].parent,key))ui_settings_clear_bubble(bubble_children[i].child);
}
// Everything new on a page (and of a kind of setting, or of any for 0), when its bubble in the sidebar is clicked.
static void settings_section_clear(int page,int kind){
  if(page==PAGE_GAMEPLAY){settings_section_clear(PAGE_NORMAL,kind);settings_section_clear(PAGE_ASSIST,kind);return;}
  int listed=page==PAGE_ASSIST?PAGE_NORMAL:page;
  for(size_t i=0;i<sizeof(added)/sizeof(added[0]);i++){
    if(added[i].page<0||added[i].page!=listed||(kind&&added[i].kind!=kind))continue;
    char key[64];
    if(listed==PAGE_NORMAL)snprintf(key,sizeof(key),"%.56s#%d",added[i].key,page-PAGE_NORMAL);else snprintf(key,sizeof(key),"%.60s",added[i].key);
    ui_settings_clear_bubble(key);
  }
}
static bool bubble_clicked;
bool ui_settings_new_bubble_clicked(void){return bubble_clicked;}
// Any setting on a settings page not clicked yet: the main menu's Settings button shows the way to it (2026-11-23).
bool ui_settings_any_new(void){
  if(seen_grace())return false;
  static int frame=-100;static bool any;if(igGetFrameCount()-frame<15&&igGetFrameCount()>=frame)return any; // looked up a few times a second
  frame=igGetFrameCount();any=false;for(int p=0;p<PAGES&&!any;p++)if(p!=PAGE_GAMEPLAY&&(p!=PAGE_HOTKEYS||touch_controls_keyboard())&&settings_section_new(p,0))any=true;return any;
}
float ui_settings_new_bubble(float x,float y,float line){
  bubble_clicked=false;
  if(seen_grace())return 0;
  const char* badge=LocalizeText("TEXT_NEW_BADGE");float font=igGetFontSize();
  igPushFont(igGetFont(),font*.72f);
  ImVec2 badge_size;igCalcTextSize(&badge_size,badge,NULL,false,-1);
  float width=badge_size.x+18,height=badge_size.y+2,top=y+(line-height)*.5f;
  ImDrawList* draw=igGetWindowDrawList();
  ImVec2 clip_min,clip_max;ImDrawList_GetClipRectMin(&clip_min,draw);ImDrawList_GetClipRectMax(&clip_max,draw);
  // Offscreen settings stay offscreen; clamping them would stack every unseen
  // badge at the bottom of a scrolling page. Only keep intersecting pills inside.
  if(top>=clip_max.y||top+height<=clip_min.y||clip_max.x-clip_min.x<width+4||clip_max.y-clip_min.y<height+4){igPopFont();return width;}
  x=fmaxf(clip_min.x+2,fminf(x,clip_max.x-width-2));
  top=fmaxf(clip_min.y+2,fminf(top,clip_max.y-height-2));
  bubble_clicked=igIsMouseClicked_Bool(0,false)&&igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&igIsMouseHoveringRect((ImVec2){x,top},(ImVec2){x+width,top+height},true);
  ImDrawList_AddRectFilled(draw,(ImVec2){x,top},(ImVec2){x+width,top+height},igColorConvertFloat4ToU32((ImVec4){.9f,.15f,.2f,1}),height*.5f,0);
  ImDrawList_AddText_Vec2(draw,(ImVec2){x+9,top+1},0xffffffff,badge,NULL);
  igPopFont();return width;
}
float ui_settings_new_bubble_for(float x,float y,float line,const char* key){
  if(seen_grace()){setting_mark_seen(key);return 0;}
  float width=ui_settings_new_bubble(x,y,line);
  if(bubble_clicked)ui_settings_clear_bubble(key);
  return width;
}
static bool font_restart_requested;
// The settings search: what is typed, and the label a result led to, lit for a moment and scrolled to once.
static char settings_search[64];
static char found_text[160];
static double found_until;
static bool found_scroll;
// A settings path opened from a chat (ui_settings_show_path): when it was opened and until when the page it leads to
// (its sidebar item and its title) stays lit. path_glow draws that light around [min,max]: a ring that grows out
// once, then a pulsing yellow outline and glow that fade out in the last second.
static double path_lit_from, path_lit_until;
static void path_glow(ImDrawList* draw, ImVec2 min, ImVec2 max) {
  double now = igGetTime(); if (now >= path_lit_until) return;
  float t = (float)(now - path_lit_from), fade = fminf(1, (float)(path_lit_until - now)), pulse = .55f + .45f * sinf(t * 7);
  if (t < .7f) { float grow = t / .7f * 14; ImDrawList_AddRect(draw, (ImVec2){min.x - grow, min.y - grow}, (ImVec2){max.x + grow, max.y + grow}, igColorConvertFloat4ToU32((ImVec4){1, .85f, .3f, (1 - t / .7f) * .9f}), 8 + grow, 0, 2.5f); }
  ImDrawList_AddRectFilled(draw, (ImVec2){min.x - 3, min.y - 3}, (ImVec2){max.x + 3, max.y + 3}, igColorConvertFloat4ToU32((ImVec4){1, .85f, .3f, .16f * pulse * fade}), 8, 0);
  ImDrawList_AddRect(draw, (ImVec2){min.x - 3, min.y - 3}, (ImVec2){max.x + 3, max.y + 3}, igColorConvertFloat4ToU32((ImVec4){1, .85f, .3f, pulse * fade}), 8, 0, 2);
}
static bool reverse_steering_requested;
static bool head_marker_features_requested;
// The developer feature (SOCIAL_DEV_FEATURE_*) whose lock was clicked, and the one its window is about.
static int developer_lock_requested;
static int developer_lock_feature;
// The gameplay mode (1 Normal, 2 Assist) whose Snake Mouth button was clicked, and the one its window is about.
static int mouth_requested;
static int mouth_mode;
// The same for Snake Emotions.
static int emotions_requested;
static int emotions_mode;
// And for Gore and Snake Limbs.
static int gore_requested, gore_mode, limbs_requested, limbs_mode;
static int food_colors_requested, food_colors_mode;
// The font picked in the list and not confirmed yet; index -1 is the client's own.
static char font_picked[96];
static int font_picked_index=-1;
// The Snake Mouth window's picture: a head seen from above with the mouth as the game draws it (see mouth()
// in bp.slang and redraw.c), eating, chewing and resting in turn at the chosen pace and size.
static void mouth_preview(int shape,float chew_speed,float scale,float forward,float sideways,bool shown){
  const float height=170,unit=4.6f;
  ImVec2 room;igGetContentRegionAvail(&room);const float width=room.x;
  ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){width,height});
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+width,at.y+height},0xffd2785a,8,0);
  igPushClipRect(at,(ImVec2){at.x+width,at.y+height},true);
  // The head's middle; the snake is heading right.
  ImVec2 head={at.x+width*.56f,at.y+height*.5f};
  for(int i=5;i>=1;i--)ImDrawList_AddCircleFilled(draw,(ImVec2){head.x-i*unit*9,head.y+i*i*unit*.5f},unit*14.5f,i%2?0xff2a8cf0:0xff3098f5,48);
  ImDrawList_AddCircleFilled(draw,head,unit*14.5f,0xff38a4fa,48);
  for(int side=-1;side<=1;side+=2){
    ImVec2 eye={head.x+unit*6,head.y+side*unit*6.5f};
    ImDrawList_AddCircleFilled(draw,eye,unit*6,0xffffffff,32);
    ImDrawList_AddCircleFilled(draw,(ImVec2){eye.x+unit*1.5f,eye.y},unit*3.5f,0xff000000,32);
  }
  if(shown){
    // A second and a half of eating, the chews (a quarter of a second each at the usual pace), a rest.
    float chew=.24f/chew_speed,eating=1.5f,chewing=chew*2.5f,rest=1.4f;
    float t=fmodf((float)igGetTime(),eating+chewing+rest),open=t<eating?1:t<eating+chewing?.5f+.5f*cosf(PI2*(t-eating)/chew):0;
    head.y+=unit*sideways;
    float r=3.8f*scale*unit,back=head.x+unit*(6+4.7f+forward),half=r*.8f,depth=half*1.05f*(.16f+.84f*open);
    ImVec2 points[26];
    for(int i=0;i<=24;i++){float a=PI*(i/24.0f-.5f);points[i]=(ImVec2){back+cosf(a)*depth,head.y+sinf(a)*half};}
    ImDrawList_AddConvexPolyFilled(draw,points,25,0xff1a125c);
    if(open>.15f){
      // The tongue: its own round, kept inside the mouth.
      float tx=back+depth*1.05f,tr=depth*.62f,th=half*.6f;int count=0;
      for(int i=0;i<24;i++){
        float a=PI2*i/24,x=tx+cosf(a)*tr,y=head.y+sinf(a)*th,ex=(x-back)/depth,ey=(y-head.y)/half,length=sqrtf(ex*ex+ey*ey);
        if(length>1){x=back+ex/length*depth;y=head.y+ey/length*half;}
        if(x<back)x=back;
        points[count++]=(ImVec2){x,y};
      }
      float alpha=fminf(1,(open-.15f)/.45f);
      ImDrawList_AddConvexPolyFilled(draw,points,count,igColorConvertFloat4ToU32((ImVec4){.96f,.42f,.52f,alpha}));
    }
    // The teeth of the other shapes, as bp.slang has them: u from the flat side to the front, v across.
    const ImU32 tooth=0xffebf7f7;
#define MOUTH_AT(u,v) ((ImVec2){back+(u)*depth,head.y+(v)*half})
    if(shape==MOUTH_GAP){
      for(int k=0;k<4;k++){if(k==1)continue;float from=-.62f+.31f*(k+.07f),to=-.62f+.31f*(k+.93f);ImDrawList_AddRectFilled(draw,MOUTH_AT(0,from),MOUTH_AT(.34f,to),tooth,0,0);}
    }else if(shape==MOUTH_RAZOR){
      for(int k=0;k<5;k++){float v=-.9f+.36f*(k+.5f);ImDrawList_AddTriangleFilled(draw,MOUTH_AT(0,v-.18f),MOUTH_AT(0,v+.18f),MOUTH_AT(.46f,v),tooth);}
      // The lower ones stand on the round front, between the upper ones.
      for(int k=1;k<5;k++){float v=-.9f+.36f*k,a=sqrtf(1-(v-.18f)*(v-.18f)),b=sqrtf(1-(v+.18f)*(v+.18f)),tip=sqrtf(1-v*v)*.58f;ImDrawList_AddTriangleFilled(draw,MOUTH_AT(a,v-.18f),MOUTH_AT(b,v+.18f),MOUTH_AT(tip,v),tooth);}
    }else if(shape==MOUTH_FANGS){
      for(int side=-1;side<=1;side+=2){float v=side*.42f;ImDrawList_AddTriangleFilled(draw,MOUTH_AT(0,v-.2f),MOUTH_AT(0,v+.2f),MOUTH_AT(.66f,v),tooth);}
    }
#undef MOUTH_AT
  }
  igPopClipRect();
}
// The Snake Emotions window's picture: the same head with its eyebrows as the game draws them (see eyebrow()
// in bp.slang and redraw.c), going through the emotions that are ticked, a moment each.
static const char* const emotion_names[EMOTIONS]={"TEXT_EMOTION_HAPPY","TEXT_EMOTION_ANGRY","TEXT_EMOTION_SCARED","TEXT_EMOTION_SAD","TEXT_EMOTION_SMUG","TEXT_EMOTION_PROUD","TEXT_EMOTION_DETERMINED"};
static void emotions_preview(int mask,float forward,float thickness,bool shown){
  const float height=170,unit=4.6f;
  ImVec2 room;igGetContentRegionAvail(&room);const float width=room.x;
  ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){width,height});
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+width,at.y+height},0xffd2785a,8,0);
  igPushClipRect(at,(ImVec2){at.x+width,at.y+height},true);
  ImVec2 head={at.x+width*.56f,at.y+height*.5f};
  for(int i=5;i>=1;i--)ImDrawList_AddCircleFilled(draw,(ImVec2){head.x-i*unit*9,head.y+i*i*unit*.5f},unit*14.5f,i%2?0xff2a8cf0:0xff3098f5,48);
  ImDrawList_AddCircleFilled(draw,head,unit*14.5f,0xff38a4fa,48);
  for(int side=-1;side<=1;side+=2){
    ImVec2 eye={head.x+unit*6,head.y+side*unit*6.5f};
    ImDrawList_AddCircleFilled(draw,eye,unit*6,0xffffffff,32);
    ImDrawList_AddCircleFilled(draw,(ImVec2){eye.x+unit*1.5f,eye.y},unit*3.5f,0xff000000,32);
  }
  if(shown){
    // Calm first, then each ticked emotion; the brows move from one to the next as they do in a game.
    static const float looks[EMOTIONS+1][4]={{0,0,0,0},{0,.7f,1,0},{1,0,0,0},{-.8f,1,.5f,0},{-1,.15f,-.3f,0},{.35f,.45f,.4f,1},{.2f,1,.6f,0},{.55f,.1f,0,0}};
    int order[EMOTIONS+1],count=0;order[count++]=0;
    for(int e=0;e<EMOTIONS;e++)if(mask&1<<e)order[count++]=e+1;
    const float each=1.7f;float t=fmodf((float)igGetTime(),each*count);
    int now=order[(int)(t/each)],before=order[((int)(t/each)+count-1)%count];
    float blend=fminf(1,fmodf(t,each)/.25f);
    float slant=looks[before][0]+(looks[now][0]-looks[before][0])*blend,lift=looks[before][1]+(looks[now][1]-looks[before][1])*blend,arch=looks[before][2]+(looks[now][2]-looks[before][2])*blend,skew=looks[before][3]+(looks[now][3]-looks[before][3])*blend;
    float r=5.6f*unit;
    for(int side=-1;side<=1;side+=2){
      float side_lift=fmaxf(0,lift+side*skew*.55f),side_slant=slant*(1-side*skew*.9f),ahead=-.6f+forward-2.6f*side_lift+2.8f*fmaxf(side_slant,0),turn=side_slant*.5f;
      // Along the brow (heading right, the snake's right is down) and across it.
      float bx=-sinf(turn),by=side*cosf(turn),nx=-by,ny=bx;
      ImVec2 centre={head.x+unit*ahead,head.y+side*unit*6.5f},points[13];
      for(int k=0;k<=12;k++){
        float qx=(k/6.0f-1)*.68f,qy=-side*arch*.38f*(qx*qx-.4f);
        points[k]=(ImVec2){centre.x+(bx*qx+nx*qy)*r,centre.y+(by*qx+ny*qy)*r};
      }
      ImDrawList_AddPolyline(draw,points,13,0xff0f1421,0,r*.4f*thickness);
      ImDrawList_AddCircleFilled(draw,points[0],r*.2f*thickness,0xff0f1421,16);ImDrawList_AddCircleFilled(draw,points[12],r*.2f*thickness,0xff0f1421,16);
    }
    const char* name=LocalizeText(now?emotion_names[now-1]:"TEXT_EMOTION_CALM");
    ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+12,at.y+8},0xffffffff,name,NULL);
  }
  igPopClipRect();
}
static float new_bubble_width(void) { return ui_settings_new_bubble_width(); }
// New settings out of sight on the page shown (counted as their labels are laid out): how many below and above, and
// how far down the nearest of each is, for the hint that leads to them.
static int new_below,new_above;static float new_below_y,new_above_y;
static void setting_label_keyed(const char* key,const char* text){
  ImVec2 at,window,size;igGetCursorScreenPos(&at);igGetWindowPos(&window);igGetWindowSize(&size);float line=igGetFrameHeight();
  // The setting a search result led to: its row lit in yellow, pulsing and fading out; once (on Gameplay its label
  // is there twice), and scrolled to the first time.
  static int lit_frame;
  if(found_until>igGetTime()&&!strcmp(text,found_text)&&lit_frame!=igGetFrameCount()){
    lit_frame=igGetFrameCount();
    float left=(float)(found_until-igGetTime()),alpha=(.22f+.12f*sinf((float)igGetTime()*7))*fminf(1,left/.6f);
    ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){window.x,at.y-2},(ImVec2){window.x+size.x,at.y+line+2},igColorConvertFloat4ToU32((ImVec4){1,.85f,.3f,alpha}),4,0);
    if(found_scroll){igSetScrollHereY(.35f);found_scroll=false;}
  }
  igTextUnformatted(text,NULL);
  if(!setting_is_new(key)||setting_seen(key))return;
  if(igIsMouseClicked_Bool(0,false)&&igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&igIsMouseHoveringRect((ImVec2){window.x,at.y},(ImVec2){window.x+size.x,at.y+line},false)){if(igIsMouseHoveringRect((ImVec2){at.x-new_bubble_width()-6,at.y},(ImVec2){at.x-6,at.y+line},false))ui_settings_clear_bubble(key);else if(strcmp(key,"TEXT_INTERACTION")&&strcmp(key,"INTERACTION_STICKERS")&&strcmp(key,"TEXT_STEERING_ADJUSTMENT")&&strcmp(key,"TEXT_CONFIGURE_GAME_ACTIONS")&&strcmp(key,"TEXT_GAME_LAYOUT_EDITOR")&&strcmp(key,"TEXT_LAYOUT_PLACE_ITEMS")&&strcmp(key,"TEXT_LAYOUT_VISIBILITY")&&strcmp(key,"LAYOUT_EDITOR_BACK")&&strcmp(key,"LAYOUT_ITEM_EDITOR")&&strcmp(key,"TEXT_LAYOUT_IMPORT_IMAGE")&&strcmp(key,"LAYOUT_EDGE_RESIZE")&&strcmp(key,"LAYOUT_CURRENT_CLAN")&&strcmp(key,"TOUCH_ZOOM_INDEPENDENT")&&strcmp(key,"TEXT_TOUCH_BUTTON_SHAPES"))setting_mark_seen(key);return;}
  // Wide and low: a pill no taller than the label, in the room kept before it (setting_cell), so the label stays put.
  ui_settings_new_bubble(at.x-new_bubble_width()-6,at.y,line);
  float scroll=igGetScrollY();
  if(at.y>window.y+size.y-line){if(!new_below||at.y-window.y+scroll<new_below_y)new_below_y=at.y-window.y+scroll;new_below++;}
  else if(at.y+line<window.y){if(!new_above||at.y-window.y+scroll>new_above_y)new_above_y=at.y-window.y+scroll;new_above++;}
}
// Over the page, when new settings are out of sight: a pill in the middle, bobbing towards them, that scrolls there.
static void new_settings_hint(void){
  if(!new_below&&!new_above)return;
  bool down=new_below>0;ImVec2 window,size;igGetWindowPos(&window);igGetWindowSize(&size);
  char text[96];snprintf(text,sizeof(text),LocalizeText(down?"TEXT_SETTINGS_NEW_BELOW":"TEXT_SETTINGS_NEW_ABOVE"),down?new_below:new_above);
  ImVec2 text_size;igCalcTextSize(&text_size,text,NULL,false,-1);
  float bob=sinf((float)igGetTime()*4)*6*(down?1:-1),arrow=text_size.y*.55f,width=text_size.x+arrow+34,height=text_size.y+14;
  // Centred across the page, at its bottom (towards the new settings below) or its top (above).
  ImVec2 low={window.x+(size.x-width)*.5f,(down?window.y+size.y-height-18:window.y+18)+bob},high={low.x+width,low.y+height};
  bool hovered=igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&igIsMouseHoveringRect(low,high,false);
  ImDrawList* draw=igGetWindowDrawList();
  for(int ring=3;ring>=1;ring--)ImDrawList_AddRectFilled(draw,(ImVec2){low.x-ring*3,low.y-ring*3},(ImVec2){high.x+ring*3,high.y+ring*3},igColorConvertFloat4ToU32((ImVec4){.9f,.15f,.2f,.07f}),height*.5f+ring*3,0);
  ImDrawList_AddRectFilled(draw,low,high,igColorConvertFloat4ToU32(hovered?(ImVec4){.95f,.2f,.25f,1}:(ImVec4){.85f,.13f,.18f,.95f}),height*.5f,0);
  float ax=low.x+14+arrow*.5f,ay=(low.y+high.y)*.5f;
  if(down)ImDrawList_AddTriangleFilled(draw,(ImVec2){ax-arrow*.5f,ay-arrow*.3f},(ImVec2){ax+arrow*.5f,ay-arrow*.3f},(ImVec2){ax,ay+arrow*.4f},0xffffffff);
  else ImDrawList_AddTriangleFilled(draw,(ImVec2){ax-arrow*.5f,ay+arrow*.3f},(ImVec2){ax+arrow*.5f,ay+arrow*.3f},(ImVec2){ax,ay-arrow*.4f},0xffffffff);
  ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+arrow+22,low.y+7},0xffffffff,text,NULL);
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);if(igIsMouseClicked_Bool(0,false))igSetScrollY_Float(fmaxf(0,(down?new_below_y:new_above_y)-size.y*.35f));}
}
static void setting_label(const char* id){setting_label_keyed(id,LocalizeText(id));}
// Normal Mode and Assist Mode hold the same settings; each mode's is its own.
// A mode's setting whose label opens its preview (ui/setting_preview.c): lit, with a hand, under the mouse.
// key_name is what its bubble is kept under, which is its text's id unless the bubble returned for new options.
// mode: 0 Normal, 1 Assist, -1 for a setting that is not a mode's (its key is then its text's id alone).
static void setting_label_preview(const char* key_name,const char* id,int mode){
  char key[64];if(mode<0)snprintf(key,sizeof(key),"%.60s",key_name);else snprintf(key,sizeof(key),"%.56s#%d",key_name,mode);
  const char* text=LocalizeText(id);
  ImVec2 at,size;igGetCursorScreenPos(&at);igCalcTextSize(&size,text,NULL,false,-1);
  float top=at.y+igGetStyle()->FramePadding.y;
  bool hot=igIsWindowHovered(0)&&igIsMouseHoveringRect((ImVec2){at.x,top},(ImVec2){at.x+size.x,top+size.y+2},true);
  if(hot)igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.55f,.82f,1,1});
  setting_label_keyed(key,text);
  if(hot)igPopStyleColor(1);
  if(hot){
    igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_SETTING_PREVIEW_CLICK"));
    if(igIsMouseClicked_Bool(0,false))setting_preview_open(id,mode);
  }
}
// The same under another key than its text's: for a setting whose bubble returns with new options.
static void setting_label_mode_as(const char* key_name,const char* id,int mode){char key[64];snprintf(key,sizeof(key),"%.56s#%d",key_name,mode);setting_label_keyed(key,LocalizeText(id));}
static void setting_label_mode(const char* id,int mode){char key[64];snprintf(key,sizeof(key),"%.56s#%d",id,mode);setting_label_keyed(key,LocalizeText(id));}

#include "background_fx.h"
#include "background_editor.inc"
#include "cursor_editor.inc"
#include "steering_adjustment_ui.inc"
// The popup behind a Change background button: an image or a colour, or back
// to the default. scale, for the game background only, is how large the image
// is drawn before it repeats; image_warning is shown while the image is in use.
// aspect: the shape of the picture's part used (the window's for the main menu), 0 for the picture's own.
// fx, for the main menu only: the colour effect over the colour or the image.
static void background_popup(const char* id,const char* title,const char* image_path,float* color,bool* custom,bool* image,unsigned* revision,float* scale,const char* image_warning,float aspect,background_fx* fx,background_blob* blob,background_galaxy* galaxy,background_smoke* smoke,background_game_galaxy* game_galaxy) {
  // A fixed size: left to fit itself it ran off a short screen, whose scrollbar made the preview smaller, the window
  // shorter, the scrollbar go and the preview larger again, over and over.
  ImGuiViewport* background_view=igGetMainViewport();
  ImVec2 background_size={fminf(1000,background_view->WorkSize.x-40),fminf(860,background_view->WorkSize.y-40)};
  igSetNextWindowSize(background_size,ImGuiCond_Always);
  igSetNextWindowPos((ImVec2){background_view->WorkPos.x+background_view->WorkSize.x*.5f,background_view->WorkPos.y+background_view->WorkSize.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
  if(igBeginPopup(id,0)) {
    static bool image_error;
    ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,title,NULL,false,-1);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igText("%s",title);

    // The preview, pinned above what scrolls so that it stays in sight while anything is changed.
    {ImVec4 base={color[0],color[1],color[2],1};float pinned=fminf(330,background_size.y*.4f);
     igGetContentRegionAvail(&room);
     if(ui_social_begin_child("##background_preview",(ImVec2){room.x,pinned},ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
       // The game's: how it looks in a game (the editor shows its own while it is open).
       if(scale){if(!(photo.image&&!strcmp(photo.path,image_path)))game_preview_draw(false,pinned);}
       else if(fx){igPushID_Ptr(fx);background_fx_pad(fx,blob,galaxy,smoke,aspect,pinned-igGetTextLineHeightWithSpacing()-igGetStyle()->ItemSpacing.y,base,NULL,NULL);igPopID();}
     }
     igEndChild();}
    // Below it two columns, each scrolling by itself, their scrollbars always there so that nothing moves when one is
    // needed; the buttons stay at the bottom.
    igGetContentRegionAvail(&room);
    float background_gap=igGetStyle()->ItemSpacing.x,background_buttons=igGetFrameHeight()+igGetStyle()->ItemSpacing.y*2+1,background_column=(room.x-background_gap)*.5f,background_rows=fmaxf(120,room.y-background_buttons);
    ui_social_begin_child("##background_left",(ImVec2){background_column,background_rows},ImGuiChildFlags_None,ImGuiWindowFlags_AlwaysVerticalScrollbar);

    if(scale){
      bool* use_default=&photo_env->usr->usrs.game_default_background;
      if(igCheckbox(LocalizeLabel("TEXT_GAME_DEFAULT_BACKGROUND"),use_default)){
        if(*use_default){*custom=false;*image=false;if(game_galaxy)game_galaxy->enabled=false;}
        setting_mark_seen("TEXT_GAME_DEFAULT_BACKGROUND");
      }
      if(!setting_seen("TEXT_GAME_DEFAULT_BACKGROUND")){igSameLine(0,8);ImVec2 at;igGetCursorScreenPos(&at);float width=ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),"TEXT_GAME_DEFAULT_BACKGROUND");igDummy((ImVec2){width,igGetFrameHeight()});}
    }
    igSeparatorText(LocalizeText("TEXT_BACKGROUND_IMAGE_SECTION"));
    if(igCheckbox(LocalizeLabel("TEXT_USE_IMAGE_INSTEAD_OF_COLOR"),image)&&scale&&*image)photo_env->usr->usrs.game_default_background=false;
    // A picture opens in the photo editor; the pen beside it opens the one in use there again.
    // A GIF or an MP4 is used whole and moves: the pen is for pictures only.
    // A GIF over 25 MB: a warning of the memory it takes (all its frames are kept, made smaller to fit).
    static int gif_megabytes[2];
    {static unsigned checked[2]={~0u,~0u};static bool animated[2];int slot=scale?1:0;
     if(checked[slot]!=*revision){checked[slot]=*revision;animated[slot]=animated_background_file(image_path);gif_megabytes[slot]=0;
      FILE* f=animated[slot]?fopen(image_path,"rb"):NULL;
      if(f){char head[4]={0};if(fread(head,1,4,f)==4&&!memcmp(head,"GIF8",4)){fseek(f,0,SEEK_END);gif_megabytes[slot]=(int)(ftell(f)>>20);}fclose(f);}}
     float pen=igGetFrameHeight()*1.3f;igGetContentRegionAvail(&room);
     if(igButton(LocalizeLabel("TEXT_SELECT_BACKGROUND_IMAGE"),(ImVec2){room.x-pen-igGetStyle()->ItemSpacing.x,0})){int result=photo_choose(image_path,aspect,image,revision);if(result){image_error=result<0;if(scale&&result>0)photo_env->usr->usrs.game_default_background=false;}}
     if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_BACKGROUND_ANIMATED_HINT"));
     igSameLine(0,-1);igBeginDisabled(!*image||animated[slot]);
     if(ui_social_icon_button("##background_pen",0xe905,(ImVec2){pen,igGetFrameHeight()}))image_error=!photo_edit(image_path,aspect,image,revision);
     igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(*image&&animated[slot]?"TEXT_PHOTO_ANIMATED_WHOLE":"TEXT_PHOTO_EDIT_CURRENT"));}
    if(image_error)igTextColored((ImVec4){1,.3f,.3f,1},"%s",LocalizeText("TEXT_MENU_IMAGE_ERROR"));
    if(*image&&gif_megabytes[scale?1:0]>25){igPushTextWrapPos(0);igTextColored((ImVec4){1,.75f,.25f,1},LocalizeText("TEXT_BACKGROUND_GIF_RAM"),gif_megabytes[scale?1:0]);igPopTextWrapPos();}
    if(image_warning&&*image){igGetContentRegionAvail(&room);igCalcTextSize(&size,image_warning,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igTextColored((ImVec4){1,.3f,.3f,1},"%s",image_warning);}
    if(scale) {
      igBeginDisabled(!*image);
      igAlignTextToFramePadding();igText("%s",LocalizeText("TEXT_BACKGROUND_IMAGE_SCALE"));igSameLine(0,-1);igSetNextItemWidth(-1);
      igSliderFloat("##background_image_scale",scale,.25f,20,"%.2fx",ImGuiSliderFlags_AlwaysClamp|ImGuiSliderFlags_Logarithmic);
      igEndDisabled();
    }

    igSeparatorText(LocalizeText("TEXT_BACKGROUND_COLOR_SECTION"));
    igAlignTextToFramePadding();igText("%s",LocalizeText("TEXT_MENU_BACKGROUND_COLOR"));igSameLine(0,-1);igSetNextItemWidth(-1);
    if(igColorEdit3("##background_color",color,0)){*custom=true;if(scale)photo_env->usr->usrs.game_default_background=false;}
    if(fx){igSpacing();background_fx_editor(fx,blob,galaxy,smoke,aspect,(ImVec4){color[0],color[1],color[2],1},NULL,NULL,"BACKGROUND_FX_MENU",BACKGROUND_FX_PART_MAIN);}
    igEndChild();
    igSameLine(0,background_gap);
    ui_social_begin_child("##background_right",(ImVec2){background_column,background_rows},ImGuiChildFlags_None,ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if(game_galaxy){bool was_enabled=game_galaxy->enabled;background_game_galaxy_editor(game_galaxy);if(!was_enabled&&game_galaxy->enabled)photo_env->usr->usrs.game_default_background=false;}
    if(fx)background_fx_editor(fx,blob,galaxy,smoke,aspect,(ImVec4){color[0],color[1],color[2],1},NULL,NULL,"BACKGROUND_FX_MENU",BACKGROUND_FX_PART_SHAPE);
    igEndChild();

    igSeparator();
    igGetContentRegionAvail(&room);float half=(room.x-igGetStyle()->ItemSpacing.x)*.5f;
    if(igButton(LocalizeLabel("TEXT_MENU_BACKGROUND_RESET"),(ImVec2){half,0})){*custom=false;*image=false;if(scale)*scale=4;if(fx){color[0]=25/255.f;color[1]=31/255.f;color[2]=38/255.f;*custom=true;background_fx_menu_default(fx);}if(blob)background_blob_menu_default(blob);if(galaxy)background_galaxy_default(galaxy);if(smoke)background_smoke_default(smoke);if(scale)photo_env->usr->usrs.game_default_background=true;if(game_galaxy){background_game_galaxy_default(game_galaxy);color[0]=81/255.f;color[1]=106/255.f;color[2]=131/255.f;*custom=true;}}
    igSameLine(0,-1);
    if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){half,0}))igCloseCurrentPopup();
    if(!strcmp(photo.path,image_path))photo_editor_popup();
    igEndPopup();
  } else if(scale)game_preview_release_saved();
  igPopStyleVar(2);
}

// The sizes of the interface from the smallest up, for UI font size and UI Render Scale (two
// controls for the one setting). They were added to font_size over time, so this order is not theirs.
#define UI_SIZES 8
static const font_size ui_sizes[UI_SIZES] = {FONT_SIZE_NANOSCOPIC, FONT_SIZE_MICROSCOPIC, FONT_SIZE_VERY_SMALL, FONT_SIZE_SMALL, FONT_SIZE_REGULAR, FONT_SIZE_LARGE, FONT_SIZE_VERY_LARGE, FONT_SIZE_IM_BLIND};
static const char* const ui_size_names[UI_SIZES] = {"TEXT_NANOSCOPIC", "TEXT_MICROSCOPIC", "TEXT_VERY_SMALL", "TEXT_SMALL_5263293F", "TEXT_REGULAR_B455784A", "TEXT_LARGE_AB80540D", "TEXT_VERY_LARGE", "TEXT_IM_BLIND"};
static int ui_size_position(font_size size) {
  for (int k = 0; k < UI_SIZES; k++) if (ui_sizes[k] == size) return k;
  return 3;
}
// UI Render Scale: the same setting as a slider, with the size's name printed in grey at its centre.
static void ui_render_scale_slider(user_settings* usrs) {
  int chosen = ui_size_position(usrs->ui_font_size);
  igSetNextItemWidth(-1);
  if (igSliderInt("##ui_render_scale", &chosen, 0, UI_SIZES - 1, "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) usrs->ui_font_size = ui_sizes[chosen];
  ImVec2 min, max, size;igGetItemRectMin(&min);igGetItemRectMax(&max);
  const char* name = LocalizeText(ui_size_names[chosen]);
  igCalcTextSize(&size, name, NULL, false, -1);
  ImDrawList_AddText_Vec2(igGetWindowDrawList(), (ImVec2){roundf((min.x + max.x - size.x) * .5f), roundf((min.y + max.y - size.y) * .5f)}, igColorConvertFloat4ToU32((ImVec4){.65f, .7f, .75f, 1}), name, NULL);
}

// The page shown, and the kind of setting shown on General and on the modes: one choice for both modes, so
// going from Normal to Assist keeps it.
static int settings_page = PAGE_GENERAL, general_kind, mode_kind;
static const char* const general_kind_names[GENERAL_KINDS] = {"TEXT_SETTINGS_KIND_ALL", "TEXT_SETTINGS_KIND_LANGUAGE", "TEXT_SETTINGS_KIND_INTERFACE", "TEXT_SETTINGS_KIND_DISPLAY_ZOOM",
                                                              "TEXT_SETTINGS_KIND_BACKGROUNDS", "TEXT_SETTINGS_KIND_CONTROLS", "TEXT_SETTINGS_KIND_ADVANCED", "TEXT_SETTINGS_KIND_PRESETS", "TEXT_SOCIAL_THEME", "TEXT_PLAY_SINGLEPLAYER", "TEXT_SETTINGS_KIND_MOBILE"};
static const char* const mode_kind_names[MODE_KINDS] = {"TEXT_SETTINGS_KIND_ALL", "TEXT_SETTINGS_KIND_DISPLAY", "TEXT_SETTINGS_KIND_RENDER",
                                                        "TEXT_SETTINGS_KIND_BOOST", "TEXT_SETTINGS_KIND_FOOD", "TEXT_COSMETIC_FUN"};
static const char* const mode_names[2] = {"TEXT_SETTINGS_MODE_NORMAL", "TEXT_SETTINGS_MODE_ASSIST"};
// A settings path someone posted (settings_path.h) uses these pages and kinds by number.
_Static_assert(SETTINGS_PATH_GENERAL == PAGE_GENERAL && SETTINGS_PATH_NORMAL == PAGE_NORMAL && SETTINGS_PATH_ASSIST == PAGE_ASSIST && SETTINGS_PATH_HOTKEYS == PAGE_HOTKEYS && SETTINGS_PATH_GAMEPLAY == PAGE_GAMEPLAY, "settings_path.h pages");
_Static_assert(GENERAL_KINDS == 11 && MODE_KINDS == 6, "settings_path.h kinds");
void ui_settings_show_path(int page, int kind) {
  if (page < 0 || page >= PAGES) return;
  settings_page = page; settings_search[0] = 0;
  path_lit_from = igGetTime(); path_lit_until = path_lit_from + 3;
  if (page == PAGE_GENERAL) general_kind = kind >= 0 && kind < GENERAL_KINDS ? kind : GENERAL_ALL;
  else if (page != PAGE_HOTKEYS) mode_kind = kind >= 0 && kind < MODE_KINDS ? kind : MODE_ALL;
}
// Asked for with the Copy from button: the kind of setting (MODE_ALL for all) and the mode it is copied from.
static bool copy_requested;
static int copy_kind, copy_from;

// The width of the red "New" pill, to place it before it is drawn.
float ui_settings_new_bubble_width(void) {
  ImVec2 size; igCalcTextSize(&size, LocalizeText("TEXT_NEW_BADGE"), NULL, false, -1);
  return size.x * .72f + 18;
}


#include "singleplayer_config.inc"

// The columns of a page's rows: a label and its control, and on Gameplay the same for Assist with the copy
// arrows between the two.
static void settings_columns(bool both) {
  igTableSetupColumn("##label", ImGuiTableColumnFlags_WidthStretch, .9f, 0);
  igTableSetupColumn("##control", ImGuiTableColumnFlags_WidthStretch, 1.1f, 0);
  if (!both) return;
  igTableSetupColumn("##copy", ImGuiTableColumnFlags_WidthFixed, igGetFrameHeight() * 3.2f + igGetStyle()->ItemSpacing.x + 16, 0);
  igTableSetupColumn("##assist_label", ImGuiTableColumnFlags_WidthStretch, .9f, 0);
  igTableSetupColumn("##assist_control", ImGuiTableColumnFlags_WidthStretch, 1.1f, 0);
}
// A kind of setting on its page: alone when it is the kind chosen, under its heading when All is. True when it
// is shown, with the table of its rows begun; settings_kind_end closes it.
static bool settings_kind(int kind, int shown, const char* heading, bool both) {
  if (shown && shown != kind) return false;
  if (!shown) igSeparatorText(LocalizeText(heading));
  igPushID_Int(kind);
  if (!igBeginTable("##settings_rows", both ? 5 : 2, ImGuiTableFlags_None, (ImVec2){0, 0}, 0)) { igPopID(); return false; }
  settings_columns(both);
  return true;
}
static void settings_kind_end(void) { igEndTable(); igPopID(); }

#include "settings_presets_ui.inc"
// A label's cell, ready for its text.
static void setting_cell(int column) {
  igTableSetColumnIndex(column);
  // The label's left edge leaves room for the "New" pill drawn before it.
  igSetCursorPosX(igGetCursorPosX() + igGetStyle()->WindowPadding.x + new_bubble_width() + 4);
  igAlignTextToFramePadding();
}
// A setting's row: the label's cell first; then setting_control for the control's.
static void setting_row(void) { igTableNextRow(ImGuiTableRowFlags_None, 0); setting_cell(0); }
static void setting_control(void) { igTableSetColumnIndex(1); }

// The gameplay modes' settings, in the order they are listed, kind by kind. Each is drawn for one mode (i: 0
// Normal, 1 Assist) as its label and its control, and can be copied from one mode into the other.
enum { MS_CROSSHAIR, MS_BACKGROUND, MS_BG_SCALE, MS_ACCESSORIES, MS_SNAKE_TAGS, MS_SHADOWS, MS_DEATH_EFFECT, MS_NAMES_OUTLINE,
       MS_RENDER_MODE, MS_CLASSIC_LOOK, MS_SMOOTH_SKIN, MS_HIGH_VISIBILITY, MS_SEPARATION, MS_SEGMENT_COLOR, MS_SPINE, MS_SKIN_TRANSPARENCY, MS_TRANSPARENCY_MODE,
       MS_BOOST, MS_BOOST_STRENGTH, MS_BOOST_PULSE, MS_BOOST_COLORS,
       MS_FOOD_SHADER, MS_HIDE_FOOD, MS_FOOD_ROTATION, MS_FOOD_SCALE, MS_FOOD_OPACITY, MS_FOOD_BRIGHTNESS, MS_FOOD_FLOAT, MS_FOOD_FLICKER, MS_FOOD_FLICKER_INTERVAL, MS_FOOD_NEON, MS_FOOD_CONST_SCALE, MS_FOOD_COLOR, MS_FOOD_COLOR_RANGE,
       MS_MOUTH, MS_EMOTIONS, MS_LIMBS, MS_GORE, MS_VILLAGE, MODE_SETTINGS };
static int mode_setting_kind(int s) {
  return s < MS_RENDER_MODE ? MODE_DISPLAY : s < MS_BOOST ? MODE_RENDER : s < MS_FOOD_SHADER ? MODE_BOOST : s < MS_MOUTH ? MODE_FOOD : MODE_FUN;
}
// Each one's label: the key its bubble is kept under, its text, and whether a click on it shows its preview.
static const struct { const char* key; const char* text; bool preview; } mode_setting_labels[MODE_SETTINGS] = {
  {"TEXT_SHOW_CROSSHAIR_8298D97C", "TEXT_SHOW_CROSSHAIR_8298D97C", false}, {"TEXT_SHOW_BACKGROUND_44EE257A", "TEXT_SHOW_BACKGROUND_44EE257A", false},
  {"TEXT_BACKGROUND_SCALE_7487B99A", "TEXT_BACKGROUND_SCALE_7487B99A", false}, {"TEXT_SHOW_ACCESSORIES_F2A3EA68", "TEXT_SHOW_ACCESSORIES_F2A3EA68", false},
  {"TEXT_SHOW_SNAKE_TAGS", "TEXT_SHOW_SNAKE_TAGS", false},
  {"TEXT_SHOW_SHADOWS_22B3B1BB", "TEXT_SHOW_SHADOWS_22B3B1BB", true}, {"TEXT_DEATH_EFFECT_B6E19D4C", "TEXT_DEATH_EFFECT_B6E19D4C", false},
  {"TEXT_OUTLINE_PLAYER_NAMES_0AF22944", "TEXT_OUTLINE_PLAYER_NAMES_0AF22944", false},
  {"TEXT_RENDER_MODE_9E79ABE7", "TEXT_RENDER_MODE_9E79ABE7", false}, {"TEXT_CLASSIC_LOOK", "TEXT_CLASSIC_LOOK", true},
  {"TEXT_SMOOTH_SKIN", "TEXT_SMOOTH_SKIN", true},
  {"TEXT_HIGH_VISIBILITY", "TEXT_HIGH_VISIBILITY", true},
  {"TEXT_SEGMENT_SEPARATION_091C2CC4", "TEXT_SEGMENT_SEPARATION_091C2CC4", true}, {"TEXT_SEGMENT_COLOR", "TEXT_SEGMENT_COLOR", true},
  {"SPINE_COLOR", "TEXT_SHOW_SNAKE_SPINE", true}, {"TEXT_SKIN_TRANSPARENCY_387BABB1", "TEXT_SKIN_TRANSPARENCY_387BABB1", true},
  {"TEXT_TRANSPARENCY_MODE_A34072F6", "TEXT_TRANSPARENCY_MODE_A34072F6", false},
  {"BOOST_EFFECT_NEON", "TEXT_BOOST_EFFECT_F543873A", true}, {"TEXT_BOOST_EFFECT_STRENGTH_50BF079D", "TEXT_BOOST_EFFECT_STRENGTH_50BF079D", true},
  {"TEXT_BOOST_PULSE_INTERVAL", "TEXT_BOOST_PULSE_INTERVAL", true}, {"TEXT_BOOST_SEGMENT_COLORS", "TEXT_BOOST_SEGMENT_COLORS", true},
  {"FOOD_SHADER_CUSTOM", "TEXT_FOOD_SHADER_487392FD", true}, {"TEXT_HIDE_FOOD", "TEXT_HIDE_FOOD", false}, {"TEXT_FOOD_SHADER_ROTATION", "TEXT_FOOD_SHADER_ROTATION", true}, {"TEXT_FOOD_SCALE_3C049F54", "TEXT_FOOD_SCALE_3C049F54", true},
  {"TEXT_FOOD_OPACITY", "TEXT_FOOD_OPACITY", true}, {"TEXT_FOOD_BRIGHTNESS", "TEXT_FOOD_BRIGHTNESS", true}, {"TEXT_FOOD_FLOAT_C2A7E95D", "TEXT_FOOD_FLOAT_C2A7E95D", true},
  {"TEXT_FOOD_FLICKER_7E21FFF8", "TEXT_FOOD_FLICKER_7E21FFF8", true}, {"TEXT_FOOD_FLICKER_INTERVAL", "TEXT_FOOD_FLICKER_INTERVAL", true}, {"TEXT_FOOD_NEON", "TEXT_FOOD_NEON", true},
  {"TEXT_CONSTANT_FOOD_SCALE_06FC2A40", "TEXT_CONSTANT_FOOD_SCALE_06FC2A40", false}, {"TEXT_UNIFORM_FOOD_COLOR_06A311C3", "TEXT_UNIFORM_FOOD_COLOR_06A311C3", true},
  {"TEXT_FOOD_COLOR_RANGE", "TEXT_FOOD_COLOR_RANGE", true},
  {"TEXT_SNAKE_MOUTH", "TEXT_SNAKE_MOUTH", false}, {"TEXT_SNAKE_EMOTIONS", "TEXT_SNAKE_EMOTIONS", false}, {"TEXT_SNAKE_LIMBS", "TEXT_SNAKE_LIMBS", true},
  {"TEXT_GORE", "TEXT_GORE", true}, {"TEXT_FOOD_VILLAGE", "TEXT_FOOD_VILLAGE", true}};
static void mode_setting_label(int s, int i) {
  if (mode_setting_labels[s].preview) setting_label_preview(mode_setting_labels[s].key, mode_setting_labels[s].text, i);
  else setting_label_mode_as(mode_setting_labels[s].key, mode_setting_labels[s].text, i);
}
static void mode_setting_control(user_settings* usrs, int s, int i) {
  gameplay_mode* mode = usrs->modes + i;
  ImGuiStyle* style = igGetStyle();
  float frame_height = igGetFrameHeight();
  switch (s) {
    case MS_CROSSHAIR: igCheckbox("##crosshair", &mode->show_crosshair); break;
    case MS_BACKGROUND: igCheckbox("##bg", &mode->show_background); break;
    case MS_BG_SCALE:
      igSetNextItemWidth(-1);
      igSliderFloat("##bgs", &mode->bg_scale, 0.05, 4, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
      break;
    case MS_ACCESSORIES: igCheckbox("##acc", &mode->show_accessories); break;
    case MS_SNAKE_TAGS:
      // Tags are accessories: off with them.
      igBeginDisabled(!mode->show_accessories);
      igCheckbox("##snake tags", &usrs->show_snake_tags[i]);
      igEndDisabled();
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText(mode->show_accessories ? "TEXT_SHOW_SNAKE_TAGS_TOOLTIP" : "TEXT_SHOW_SNAKE_TAGS_NEEDS_ACCESSORIES"));
      break;
    case MS_SHADOWS: igCheckbox("##shad", &mode->show_shadows); break;
    case MS_DEATH_EFFECT: igCheckbox("##death effect", &mode->death_effect); break;
    case MS_NAMES_OUTLINE: igCheckbox("##player names outline", &mode->player_names_outline); break;
    case MS_RENDER_MODE:
      igSetNextItemWidth(-1);
      igCombo_Str_arr("##render mode", &mode->render_mode,
                      (const char*[]){LocalizeText("TEXT_TEXTURE_E28411A3"), LocalizeText("TEXT_SOLID_B8B311B0"), LocalizeText("TEXT_FLAT_9285CEDC")}, 3, -1);
      break;
    case MS_CLASSIC_LOOK: {
      // A developer feature: for everyone without it the box is dimmed, and leads to the window that says so and
      // asks the community developers for access.
      bool unlocked = ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_CLASSIC_LOOK) == 1;
      if (unlocked) igCheckbox("##classic look", &usrs->classic_look[i]);
      else {
        bool shown_off = false;
        igPushStyleVar_Float(ImGuiStyleVar_Alpha, igGetStyle()->Alpha * igGetStyle()->DisabledAlpha);
        if (igCheckbox("##classic look", &shown_off)) developer_lock_requested = SOCIAL_DEV_FEATURE_CLASSIC_LOOK;
        igPopStyleVar(1);
      }
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(unlocked ? "TEXT_CLASSIC_LOOK_HINT" : "TEXT_DEVELOPER_FEATURE_TOOLTIP"));
      break;
    }
    case MS_SMOOTH_SKIN:
      // Every render mode, Classic Look too.
      igCheckbox("##smooth skin", &usrs->smooth_skin[i]);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SMOOTH_SKIN_HINT"));
      break;
    case MS_HIGH_VISIBILITY:
      // Only the textured snakes have the darker rings this takes away.
      igBeginDisabled(mode->render_mode != 0 || user_settings_classic_look_in(usrs, i));
      igCheckbox("##high visibility", &usrs->high_visibility[i]);
      igEndDisabled();
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_HIGH_VISIBILITY_HINT"));
      break;
    case MS_SEPARATION:
      igSetNextItemWidth(-1);
      igSliderFloat("##bps", &mode->qsm, 1, 4, "%.2f", ImGuiSliderFlags_AlwaysClamp);
      break;
    case MS_SEGMENT_COLOR:
      igSetNextItemWidth(-1);
      igColorEdit3("##segment color", i == 0 ? usrs->normal_segment_color : usrs->assist_segment_color, ImGuiColorEditFlags_None);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SEGMENT_COLOR_HINT"));
      break;
    case MS_SPINE: {
      // Kept beside the modes like the transparency options: the mode block's layout is part of the settings file.
      bool* snake_spine = i == 0 ? &usrs->normal_snake_spine : &usrs->assist_snake_spine;
      int* spine_targets = i == 0 ? &usrs->normal_spine_targets : &usrs->assist_spine_targets;
      igCheckbox("##snake spine", snake_spine);
      igSameLine(0, -1);
      igBeginDisabled(!*snake_spine);
      ImVec2 room;igGetContentRegionAvail(&room);igSetNextItemWidth(fmaxf(60,room.x-igGetFrameHeight()-igGetStyle()->ItemSpacing.x));
      igCombo_Str_arr("##snake spine targets", spine_targets,
                      (const char*[]){LocalizeText("TEXT_ONLY_ME_0FAC2AF2"), LocalizeText("TEXT_ONLY_OTHERS_02B82030"), LocalizeText("TEXT_EVERYONE_DA2E5DC5")}, 3, -1);
      igSameLine(0,-1);igColorEdit3("##spine color",i==0?usrs->normal_spine_color:usrs->assist_spine_color,ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_NoLabel);
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SPINE_COLOR"));
      igEndDisabled();
      break;
    }
    case MS_SKIN_TRANSPARENCY: {
      float* transparency = i == 0 ? &usrs->normal_skin_transparency : &usrs->assist_skin_transparency;
      float percent = *transparency * 100.0f;
      igSetNextItemWidth(-1);
      if (igSliderFloat("##skin transparency", &percent, 1.0f, 100.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) *transparency = percent / 100.0f;
      break;
    }
    case MS_TRANSPARENCY_MODE:
      igSetNextItemWidth(-1);
      igCombo_Str_arr("##transparency mode", i == 0 ? &usrs->normal_transparency_mode : &usrs->assist_transparency_mode,
                      (const char*[]){LocalizeText("TEXT_ONLY_OTHERS_02B82030"), LocalizeText("TEXT_ONLY_ME_0FAC2AF2"), LocalizeText("TEXT_EVERYONE_DA2E5DC5")},
                      3, -1);
      break;
    case MS_BOOST:
      igCheckbox("##boost", &mode->show_boost);
      igSameLine(0, -1);
      igBeginDisabled(!mode->show_boost);
      igSetNextItemWidth(-1);
      igCombo_Str_arr("##boost type", &mode->boost_type,
                      (const char*[]){LocalizeText("TEXT_NORMAL_A7248EEB"), LocalizeText("TEXT_SIMPLE_3FEE95DA"), LocalizeText("TEXT_BOOST_NEON"), LocalizeText("TEXT_BOOST_NEON_FULL")}, 4, -1);
      igEndDisabled();
      break;
    case MS_BOOST_STRENGTH:
      igBeginDisabled(!mode->show_boost);
      igSetNextItemWidth(-1);
      igSliderFloat("##boost strength", &mode->boost_strength, 0.25f, 3, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
      igEndDisabled();
      break;
    case MS_BOOST_PULSE:
      // The seconds between two beats of the glow; a right click puts it back.
      igBeginDisabled(!mode->show_boost);
      igSetNextItemWidth(-1);
      igSliderFloat("##boost pulse", &usrs->boost_pulse_interval[i], BOOST_PULSE_MIN, BOOST_PULSE_MAX, "%.2f s", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      if (igIsItemClicked(ImGuiMouseButton_Right)) usrs->boost_pulse_interval[i] = BOOST_PULSE_DEFAULT;
      igEndDisabled();
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_BOOST_PULSE_INTERVAL_HINT"));
      break;
    case MS_BOOST_COLORS:
      igBeginDisabled(!mode->show_boost);
      igCheckbox("##boost colors", &usrs->boost_segment_colors[i]);
      igEndDisabled();
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_BOOST_SEGMENT_COLORS_HINT"));
      break;
    case MS_FOOD_SHADER: {
      // The shader's shape beside its dropdown; the player's own shape is the same one in both modes.
      // At the far right, the pencil: Custom chosen and its drawing opened in one click.
      float pencil_width = frame_height * 1.3f;
      igSetNextItemWidth(-(frame_height + style->ItemSpacing.x + pencil_width + style->ItemSpacing.x));
      igCombo_Str_arr("##food type", &mode->food_type,
                      (const char*[]){LocalizeText("TEXT_SOLID_B8B311B0"), LocalizeText("TEXT_RINGS_BAB4C75D"), LocalizeText("TEXT_SQUARE_C11092BC"), LocalizeText("TEXT_TRIANGLE_A0252691"), LocalizeText("TEXT_HOLLOW_SQUARE"), LocalizeText("TEXT_CUSTOM_494CA78F"), LocalizeText("TEXT_FOOD_SCARED_FACE")}, FD_TYPES, -1);
      igSameLine(0, -1);
      ImVec2 box; igGetCursorScreenPos(&box);
      igDummy((ImVec2){frame_height, frame_height});
      ImU32 food = 0xffffffff;
      ImDrawList* draw = igGetWindowDrawList();
      float h = frame_height * 0.5f, r = h * 0.8f;
      ImVec2 c = {box.x + h, box.y + h};
      switch (mode->food_type) {
        case 1: ImDrawList_AddCircle(draw, c, r * 0.85f, food, 24, r * 0.3f); break;
        case 2: ImDrawList_AddRectFilled(draw, (ImVec2){c.x - r, c.y - r}, (ImVec2){c.x + r, c.y + r}, food, 0, 0); break;
        case 3: ImDrawList_AddTriangleFilled(draw, (ImVec2){c.x, c.y - r}, (ImVec2){c.x - r, c.y + r}, (ImVec2){c.x + r, c.y + r}, food); break;
        case 4: ImDrawList_AddRect(draw, (ImVec2){c.x - r * 0.85f, c.y - r * 0.85f}, (ImVec2){c.x + r * 0.85f, c.y + r * 0.85f}, food, 0, 0, r * 0.3f); break;
        case FD_CUSTOM: food_shape_editor_draw_saved(draw, (ImVec2){c.x - h, c.y - h}, frame_height, food); break;
        case FD_TYPE_FACE: food_shape_editor_draw_face(draw, (ImVec2){c.x - h, c.y - h}, frame_height, 0xff5ac8ff); break;
        default: ImDrawList_AddCircleFilled(draw, c, r, food, 24); break;
      }
      igSameLine(0, -1);
      if (ui_social_icon_button("##food_shape_pencil",0xe905,(ImVec2){pencil_width,igGetFrameHeight()})) {
        mode->food_type = FD_CUSTOM;
        food_shape_editor_request();
      }
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_SHAPE_PENCIL_HINT"));
      break;
    }
    case MS_HIDE_FOOD: {
      const char* choices[]={LocalizeText("TEXT_HIDE_FOOD_OFF"),LocalizeText("TEXT_HIDE_FOOD_TINY"),LocalizeText("TEXT_HIDE_FOOD_SMALL"),LocalizeText("TEXT_HIDE_FOOD_ALL")};
      igSetNextItemWidth(-1);igCombo_Str_arr("##hide_food",&usrs->hide_food[i],choices,HIDE_FOOD_OPTIONS,-1);
      break;
    }
    case MS_FOOD_SCALE:
      igSetNextItemWidth(-1);
      igSliderFloat("##food scale", &mode->food_scale, 0.25f, 3, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
      break;
    case MS_FOOD_OPACITY: {
      float percent = usrs->food_opacity[i] * 100.0f;
      igSetNextItemWidth(-1);
      if (igSliderFloat("##food opacity", &percent, 10.0f, 100.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) usrs->food_opacity[i] = percent / 100.0f;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_OPACITY_HINT"));
      break;
    }
    case MS_FOOD_BRIGHTNESS:
      igSetNextItemWidth(-1);
      igSliderFloat("##food brightness", &usrs->food_brightness[i], FOOD_BRIGHTNESS_MIN, FOOD_BRIGHTNESS_MAX, "%.2f", ImGuiSliderFlags_AlwaysClamp);
      if (igIsItemClicked(ImGuiMouseButton_Right)) usrs->food_brightness[i]=FOOD_BRIGHTNESS_DEFAULT;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_BRIGHTNESS_HINT"));
      break;
    case MS_FOOD_ROTATION: igCheckbox("##food rotation", &usrs->food_rotation[i]); break;
    case MS_FOOD_FLOAT: igCheckbox("##food float", &mode->food_float); break;
    case MS_FOOD_FLICKER: igCheckbox("##food flicker", &mode->food_flicker); break;
    case MS_FOOD_FLICKER_INTERVAL:
      // The seconds one flicker takes; a right click puts it back.
      igBeginDisabled(!mode->food_flicker);
      igSetNextItemWidth(-1);
      igSliderFloat("##food flicker interval", &usrs->food_flicker_interval[i], FOOD_FLICKER_MIN, FOOD_FLICKER_MAX, "%.2f s", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      if (igIsItemClicked(ImGuiMouseButton_Right)) usrs->food_flicker_interval[i] = FOOD_FLICKER_DEFAULT;
      igEndDisabled();
      if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_FLICKER_INTERVAL_HINT"));
      break;
    case MS_FOOD_NEON:
      igCheckbox("##food neon", i == 0 ? &usrs->normal_food_neon : &usrs->assist_food_neon);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_NEON_HINT"));
      break;
    case MS_FOOD_CONST_SCALE: igCheckbox("##food const scale", &mode->const_food_scale); break;
    case MS_FOOD_COLOR:
      if (igCheckbox("##uniform food color", &mode->uniform_food_color) && mode->uniform_food_color) usrs->food_colors[i].enabled = false;
      igSameLine(0, -1);
      igBeginDisabled(!mode->uniform_food_color);
      igSetNextItemWidth(-1);
      igColorEdit3("##fdcolor", mode->food_color, ImGuiColorEditFlags_None);
      igEndDisabled();
      break;
    // Cosmetic Fun: what is only there to look at, each with a window of its own.
    case MS_FOOD_COLOR_RANGE:
      if (igCheckbox("##food color range", &usrs->food_colors[i].enabled) && usrs->food_colors[i].enabled) mode->uniform_food_color = false;
      igSameLine(0, -1);
      if (igButton(LocalizeLabel("TEXT_FOOD_COLOR_EDIT"), (ImVec2){-1, 0})) food_colors_requested = i + 1;
      break;
    case MS_MOUTH:
      if (igButton(LocalizeLabel("TEXT_SNAKE_MOUTH_OPTIONS"), (ImVec2){-1, 0})) mouth_requested = i + 1;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SNAKE_MOUTH_TOOLTIP"));
      break;
    case MS_EMOTIONS:
      if (igButton(LocalizeLabel("TEXT_SNAKE_MOUTH_OPTIONS"), (ImVec2){-1, 0})) emotions_requested = i + 1;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SNAKE_EMOTIONS_TOOLTIP"));
      break;
    case MS_LIMBS:
      if (igButton(LocalizeLabel("TEXT_SNAKE_MOUTH_OPTIONS"), (ImVec2){-1, 0})) limbs_requested = i + 1;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SNAKE_LIMBS_TOOLTIP"));
      break;
    case MS_GORE:
      if (igButton(LocalizeLabel("TEXT_SNAKE_MOUTH_OPTIONS"), (ImVec2){-1, 0})) gore_requested = i + 1;
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_GORE_TOOLTIP"));
      break;
    case MS_VILLAGE:
      igCheckbox("##food village", &usrs->village[i]);
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_VILLAGE_TOOLTIP"));
      break;
  }
}
// One setting copied from the mode from into the other, with what belongs to it (the boost's type with the
// boost, the colour with Uniform Food Color, every option of a Cosmetic Fun window).
static void mode_setting_copy(user_settings* s, int setting, int from) {
  int to = !from;
  gameplay_mode *a = s->modes + from, *b = s->modes + to;
#define COPY(field) s->field[to] = s->field[from]
#define COPY_PAIR(field) (to ? (s->assist_##field = s->normal_##field) : (s->normal_##field = s->assist_##field))
  switch (setting) {
    case MS_CROSSHAIR: b->show_crosshair = a->show_crosshair; break;
    case MS_BACKGROUND: b->show_background = a->show_background; break;
    case MS_BG_SCALE: b->bg_scale = a->bg_scale; break;
    case MS_ACCESSORIES: b->show_accessories = a->show_accessories; break;
    case MS_SNAKE_TAGS: COPY(show_snake_tags); break;
    case MS_SHADOWS: b->show_shadows = a->show_shadows; break;
    case MS_DEATH_EFFECT: b->death_effect = a->death_effect; break;
    case MS_NAMES_OUTLINE: b->player_names_outline = a->player_names_outline; break;
    case MS_RENDER_MODE: b->render_mode = a->render_mode; break;
    case MS_CLASSIC_LOOK: COPY(classic_look); break;
    case MS_SMOOTH_SKIN: COPY(smooth_skin); break;
    case MS_HIGH_VISIBILITY: COPY(high_visibility); break;
    case MS_SEPARATION: b->qsm = a->qsm; break;
    case MS_SEGMENT_COLOR:
      memcpy(to ? s->assist_segment_color : s->normal_segment_color, to ? s->normal_segment_color : s->assist_segment_color, sizeof(s->normal_segment_color));
      break;
    case MS_SPINE: COPY_PAIR(snake_spine); COPY_PAIR(spine_targets); memcpy(to?s->assist_spine_color:s->normal_spine_color,to?s->normal_spine_color:s->assist_spine_color,sizeof(s->normal_spine_color)); break;
    case MS_SKIN_TRANSPARENCY: COPY_PAIR(skin_transparency); break;
    case MS_TRANSPARENCY_MODE: COPY_PAIR(transparency_mode); break;
    case MS_BOOST: b->show_boost = a->show_boost; b->boost_type = a->boost_type; break;
    case MS_BOOST_STRENGTH: b->boost_strength = a->boost_strength; break;
    case MS_BOOST_PULSE: COPY(boost_pulse_interval); break;
    case MS_BOOST_COLORS: COPY(boost_segment_colors); break;
    case MS_FOOD_SHADER: b->food_type = a->food_type; break;
    case MS_HIDE_FOOD: COPY(hide_food); break;
    case MS_FOOD_ROTATION: COPY(food_rotation); break;
    case MS_FOOD_SCALE: b->food_scale = a->food_scale; break;
    case MS_FOOD_OPACITY: COPY(food_opacity); break;
    case MS_FOOD_BRIGHTNESS: COPY(food_brightness); break;
    case MS_FOOD_FLOAT: b->food_float = a->food_float; break;
    case MS_FOOD_FLICKER: b->food_flicker = a->food_flicker; break;
    case MS_FOOD_FLICKER_INTERVAL: COPY(food_flicker_interval); break;
    case MS_FOOD_NEON: COPY_PAIR(food_neon); break;
    case MS_FOOD_CONST_SCALE: b->const_food_scale = a->const_food_scale; break;
    case MS_FOOD_COLOR: b->uniform_food_color = a->uniform_food_color; memcpy(b->food_color, a->food_color, sizeof(b->food_color)); if (b->uniform_food_color) s->food_colors[to].enabled = false; break;
    case MS_FOOD_COLOR_RANGE: s->food_colors[to] = s->food_colors[from]; if (s->food_colors[to].enabled) b->uniform_food_color = false; break;
    case MS_MOUTH: COPY(mouth); COPY(mouth_shape); COPY(mouth_chew_speed); COPY(mouth_scale); COPY(mouth_forward); COPY(mouth_sideways); break;
    case MS_EMOTIONS: COPY(emotions); COPY(emotion_mask); COPY(brow_forward); COPY(brow_thickness); break;
    case MS_LIMBS: COPY(limbs); COPY(limb_style); COPY(limb_pairs); COPY(limb_spacing); COPY(limb_size); COPY(limb_speed); break;
    case MS_GORE: COPY(gore); COPY(gore_splatter); COPY(gore_decals); COPY(gore_skeletons); COPY(gore_fade); break;
    case MS_VILLAGE: COPY(village); break;
  }
#undef COPY
#undef COPY_PAIR
}
// One kind of a gameplay mode's settings (MODE_ALL: every kind), copied from the mode from into the other.
static void copy_mode_settings(user_settings* s, int kind, int from) {
  for (int k = 0; k < MODE_SETTINGS; k++)
    if (kind == MODE_ALL || mode_setting_kind(k) == kind) mode_setting_copy(s, k, from);
}
// The two copy arrows between the modes: the right one (in Normal's green) copies Normal into Assist, the left
// one (in Assist's orange) Assist into Normal. Centred in their cell; returns the mode copied from, or -1.
static const ImVec4 mode_button_colors[2][3] = {{{.16f, .53f, .27f, 1}, {.22f, .66f, .35f, 1}, {.12f, .42f, .21f, 1}},
                                                {{.75f, .41f, .12f, 1}, {.88f, .51f, .18f, 1}, {.60f, .32f, .09f, 1}}};
bool ui_settings_mode_button(const char* label, ImVec2 size, bool assist) {
  igPushStyleColor_Vec4(ImGuiCol_Button, mode_button_colors[assist][0]);
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, mode_button_colors[assist][1]);
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive, mode_button_colors[assist][2]);
  bool pressed = igButton(label, size);
  igPopStyleColor(3);
  return pressed;
}
static const ImVec4 mode_text_colors[2] = {{.59f, .94f, .67f, 1}, {1, .78f, .55f, 1}};
// Where the last pair of copy arrows was drawn (for the tour, which lights one pair).
static ImVec2 copy_arrows_min, copy_arrows_max;
static int copy_arrows(const char* right_hint, const char* left_hint) {
  float width = igGetFrameHeight() * 1.6f, gap = igGetStyle()->ItemSpacing.x;
  ImVec2 room; igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width * 2 - gap) * .5f));
  int copied = -1;
  for (int m = 0; m < 2; m++) {
    if (m) igSameLine(0, gap);
    if (m) { ImVec2 first; igGetItemRectMin(&first); copy_arrows_min = first; }
    if (ui_settings_mode_button(m ? "##copy_left" : "##copy_right", (ImVec2){width, 0}, m != 0)) copied = m;
    if (igIsItemHovered(0)) igSetTooltip("%s", m ? left_hint : right_hint);
  }
  igGetItemRectMax(&copy_arrows_max);
  return copied;
}
// The sidebar, in the look of the Community Leaderboards' one: General, Gameplay with the two modes under it,
// and Hotkeys, under the website's logo and the search, standing in the middle of the room left, top to
// bottom. The page shown has its kinds of setting open beneath it, joined to it as a tree. Each page has a
// colour of its own, which its kinds and its title share. While something is typed in the search, the tree
// is of the settings found instead: page, kind, setting, each a click away.
// text, when set, is shown in place of key's text; found marks a setting the search found.
typedef struct { const char* key; int depth, page, kind; const char* text; bool found; } settings_nav_item;
// By page: the selected item's fill, and the light shade of its bar and title.
static const ImU32 page_fills[PAGES] = {0xffb35c1f, 0xff468728, 0xff1e69be, 0xffaa3c78, 0xff828214};
static const ImU32 page_lights[PAGES] = {0xffffd59a, 0xffaaf096, 0xff8cc8ff, 0xffffaad2, 0xffe6eb82};
// What the search looks through beside the gameplay settings and the hotkeys: General's settings, kind by kind.
static const struct { const char* text; int kind; } general_settings[] = {
  {"TEXT_LANGUAGE", GENERAL_LANGUAGE},
  {"TEXT_SINGLEPLAYER_SETTINGS_LABEL", GENERAL_SINGLEPLAYER}, {"TEXT_SINGLEPLAYER_BOTS", GENERAL_SINGLEPLAYER}, {"TEXT_SINGLEPLAYER_SMARTNESS", GENERAL_SINGLEPLAYER}, {"TEXT_SINGLEPLAYER_SKIP_SETUP", GENERAL_SINGLEPLAYER},
  {"TEXT_GAME_LAYOUT_EDITOR", GENERAL_INTERFACE}, {"TEXT_INTERACTION_CONFIGURE", GENERAL_INTERFACE}, {"TEXT_TOP_TEN_TITLE_LABEL", GENERAL_INTERFACE}, {"TEXT_CURSOR_SIZE_4F44D7A3", GENERAL_INTERFACE}, {"TEXT_UI_FONT_SIZE_178AEA9C", GENERAL_INTERFACE},
  {"TEXT_UI_FONT", GENERAL_INTERFACE}, {"TEXT_UI_RENDER_SCALE", GENERAL_INTERFACE}, {"TEXT_STATS_FONT_SIZE_D3F8BC0C", GENERAL_INTERFACE},
  {"TEXT_LEADERBOARD_FONT_SIZE_CA193125", GENERAL_INTERFACE}, {"TEXT_NAMES_FONT_SIZE_60B6D42A", GENERAL_INTERFACE},
  {"TEXT_SHOW_SNAKE_SCORES_E3000612", GENERAL_INTERFACE}, {"TEXT_UNIFORM_NICK_COLOR_2F58D823", GENERAL_INTERFACE},
  {"TEXT_MINIMAP_SIZE_4EF6DC8F", GENERAL_INTERFACE}, {"TEXT_CLASSIC_MINIMAP", GENERAL_INTERFACE}, {"TEXT_ALWAYS_SHOW_HOTKEYS", GENERAL_INTERFACE},
  {"TEXT_UI_UPDATE_RATE_9F3DCFEC", GENERAL_INTERFACE}, {"TEXT_PERF_GRAPH", GENERAL_INTERFACE},
#ifndef __ANDROID__
  {"TEXT_VSYNC_052810DA", GENERAL_DISPLAY},
#else
  {"TEXT_MOBILE_REFRESH_RATE", GENERAL_MOBILE}, {"TEXT_MOBILE_SOCIAL_BUTTON_SCALE", GENERAL_MOBILE},
#endif
  {"TEXT_RESOLUTION_SCALE_F3931361", GENERAL_DISPLAY}, {"TEXT_SMOOTH_ZOOM_F6E641CA", GENERAL_DISPLAY},
  {"TEXT_ZOOM_STEP_99C6C921", GENERAL_DISPLAY}, {"TEXT_DISABLE_ZOOM", GENERAL_DISPLAY},
  {"TEXT_MAIN_MENU_BACKGROUND_LABEL", GENERAL_BACKGROUNDS}, {"TEXT_GAME_BACKGROUND_LABEL", GENERAL_BACKGROUNDS}, {"TEXT_BORDER_COLOR_A55532CE", GENERAL_DISPLAY}, {"TEXT_MAP_CENTER_CIRCLE",GENERAL_DISPLAY},
#ifdef __ANDROID__
  {"TEXT_TOUCH_CONTROLS", GENERAL_MOBILE}, {"TEXT_TOUCH_STEERING", GENERAL_MOBILE}, {"TEXT_TOUCH_SIZE", GENERAL_MOBILE}, {"TEXT_TOUCH_BOOST", GENERAL_MOBILE}, {"TEXT_TOUCH_ZOOM", GENERAL_MOBILE}, {"TEXT_TOUCH_OPACITY", GENERAL_MOBILE}, {"TEXT_TOUCH_PLACE", GENERAL_MOBILE}, {"TEXT_TOUCH_BUTTON_SHAPES", GENERAL_MOBILE}, {"TEXT_TOUCH_LASER", GENERAL_MOBILE}, {"TEXT_TOUCH_CROSSHAIR", GENERAL_MOBILE},
#endif
  {"TEXT_INSTANT_RESTART_A083EDB4", GENERAL_CONTROLS}, {"TEXT_RESTART_WITH_RIGHT_CLICK_7D1B957B", GENERAL_CONTROLS},
  {"TEXT_QUIT_WITH_MIDDLE_CLICK_B861D3A5", GENERAL_CONTROLS}, {"TEXT_REVERSE_STEERING", GENERAL_CONTROLS}, {"TEXT_SIGNAL_MENU_STYLE", GENERAL_CONTROLS},
  {"TEXT_KILLCAM_TITLE", GENERAL_ADVANCED}, {"TEXT_HEAD_MARKER_STYLE", GENERAL_ADVANCED}, {"TEXT_LASER_COLOR_5DDB3F6E", GENERAL_ADVANCED},
  {"TEXT_LASER_THICKNESS_8D3BC7D1", GENERAL_ADVANCED}, {"TEXT_BOT_CIRCLE_AFTER_SCORE_9B42E750", GENERAL_ADVANCED},
  {"TEXT_BOT_RADIUS_MULTIPLIER_B754441A", GENERAL_ADVANCED}, {"TEXT_BOT_DETECTION_F21FF454", GENERAL_ADVANCED}, {"TEXT_ENTER_BOT_IN_CHAT_2BBB5B31", GENERAL_ADVANCED}};
// Settings that need a keyboard or a mouse, left out of the page and the search without one (phones).
static bool general_setting_shown(const user_settings* usrs, const char* text) {
  if (!strcmp(text, "TEXT_ALWAYS_SHOW_HOTKEYS") || !strcmp(text, "TEXT_SIGNAL_MENU_STYLE")) return touch_controls_keyboard();
  if (!strcmp(text, "TEXT_RESTART_WITH_RIGHT_CLICK_7D1B957B") || !strcmp(text, "TEXT_QUIT_WITH_MIDDLE_CLICK_B861D3A5")) return touch_controls_mouse();
  if (!strcmp(text, "TEXT_STEERING_ADJUSTMENT")) return touch_controls_mouse() || usrs->touch_steer == TOUCH_STEER_FINGER;
  return true;
}
// Whether text has what was typed in it, big or small letters alike.
static bool search_matches(const char* text, const char* query) {
  size_t length = strlen(query);
  if (!length) return false;
  for (const char* at = text; *at; at++) if (!_strnicmp(at, query, length)) return true;
  return false;
}
// The tree of what the search found, into items (room for room of them): each page with any, under it each kind
// with any (Hotkeys has none), and under that the settings. Returns how many.
static int search_results(user_settings* usrs, settings_nav_item* items, int room) {
  int count = 0;
  const char* query = settings_search;
#define ADD(...) do { if (count < room) items[count++] = (settings_nav_item){__VA_ARGS__}; } while (0)
  bool page_added = false;
  for (int k = 1; k < GENERAL_KINDS; k++) {
    bool kind_added = false;
    if ((k == GENERAL_PRESETS || k == GENERAL_SOCIAL_THEME
#ifdef __ANDROID__
         || k == GENERAL_MOBILE
#endif
         ) && search_matches(LocalizeText(general_kind_names[k]), query)) {
      if (!page_added) { ADD("TEXT_SETTINGS_NAV_GENERAL", 0, PAGE_GENERAL, 0, NULL, false); page_added = true; }
      ADD(general_kind_names[k], 1, PAGE_GENERAL, k, NULL, false);
    }
    for (size_t s = 0; s < sizeof(general_settings) / sizeof(general_settings[0]); s++) {
      if (general_settings[s].kind != k || !general_setting_shown(usrs, general_settings[s].text) || !search_matches(LocalizeText(general_settings[s].text), query)) continue;
      if (!page_added) { ADD("TEXT_SETTINGS_NAV_GENERAL", 0, PAGE_GENERAL, 0, NULL, false); page_added = true; }
      if (!kind_added) { ADD(general_kind_names[k], 1, PAGE_GENERAL, k, NULL, false); kind_added = true; }
      ADD(general_settings[s].text, 2, PAGE_GENERAL, k, NULL, true);
    }
  }
  // A gameplay setting is found once, on Gameplay, where both modes have it side by side.
  page_added = false;
  for (int k = 1; k < MODE_KINDS; k++) {
    bool kind_added = false;
    for (int s = 0; s < MODE_SETTINGS; s++) {
      if (mode_setting_kind(s) != k || !search_matches(LocalizeText(mode_setting_labels[s].text), query)) continue;
      if (!page_added) { ADD("TEXT_SETTINGS_NAV_GAMEPLAY", 0, PAGE_GAMEPLAY, 0, NULL, false); page_added = true; }
      if (!kind_added) { ADD(mode_kind_names[k], 1, PAGE_GAMEPLAY, k, NULL, false); kind_added = true; }
      ADD(mode_setting_labels[s].text, 2, PAGE_GAMEPLAY, k, NULL, true);
    }
  }
  // The hotkeys: the numbered ones by the descriptions they were saved with, then the rest.
  page_added = false;
  static const char* const other_hotkeys[] = {"TEXT_CONFIGURE_GAME_ACTIONS","TEXT_HEAD_MARKER_1C233112", "TEXT_CHATS_EF5B4049", "TEXT_HOTKEY_SAVE_THAT",
                                              "TEXT_HOTKEY_CLAN_SIGNALS", "TEXT_HOTKEY_CLONE_SKIN", "TEXT_HOTKEY_RECORDING", "TEXT_HOTKEY_REVERSE_STEERING", "TEXT_INTERACTION"};
  int hotkeys = touch_controls_keyboard() ? NUM_HOTKEYS + (int)(sizeof(other_hotkeys) / sizeof(other_hotkeys[0])) : 0;
  for (int h = 0; h < hotkeys; h++) {
    const char* text = h < NUM_HOTKEYS ? LocalizeLegacyText(usrs->hotkeys[h].description) : LocalizeText(other_hotkeys[h - NUM_HOTKEYS]);
    if (!search_matches(text, query)) continue;
    if (!page_added) { ADD("TEXT_SETTINGS_NAV_HOTKEYS", 0, PAGE_HOTKEYS, -1, NULL, false); page_added = true; }
    ADD(NULL, 1, PAGE_HOTKEYS, -1, text, true);
  }
#undef ADD
  return count;
}
// The website's logo, centred in the room left: the "v" in its rounded square, then "vlither / social", over a faint
// line. At the top of the settings' sidebar and of the community leaderboards'.
// The logo at unit (1: the size the settings show it at, its square 36 across): its size, and drawn at.
ImVec2 ui_social_logo_size(float unit) {
  ImFont* font = igGetFont(); ImVec2 name, sub;
  ImFont_CalcTextSizeA(&name, font, 25 * unit, 1e30f, 0, "vlither", NULL, NULL);
  ImFont_CalcTextSizeA(&sub, font, 16 * unit, 1e30f, 0, " / social", NULL, NULL);
  return (ImVec2){36 * unit + 12 * unit + name.x + 1 + sub.x, 36 * unit};
}
void ui_social_logo_draw(ImDrawList* draw, ImVec2 at, float unit) {
  ImFont* font = igGetFont(); ImVec2 name, sub;
  ImFont_CalcTextSizeA(&name, font, 25 * unit, 1e30f, 0, "vlither", NULL, NULL);
  ImFont_CalcTextSizeA(&sub, font, 16 * unit, 1e30f, 0, " / social", NULL, NULL);
  float mark = 36 * unit, x = at.x, y = at.y;
  ImDrawList_AddRectFilled(draw, (ImVec2){x, y}, (ImVec2){x + mark, y + mark}, 0xff3e3b24, 13 * unit, 0);
  ImDrawList_AddRect(draw, (ImVec2){x, y}, (ImVec2){x + mark, y + mark}, 0xff747041, 13 * unit, 0, 1);
  ImVec2 v; ImFont_CalcTextSizeA(&v, font, 32 * unit, 1e30f, 0, "v", NULL, NULL);
  // The "v" is lower case, so it sits a little high in its line: brought down to the middle of the square.
  ImVec2 v_at = {x + (mark - v.x) * .5f, y + (mark - v.y) * .5f - 3 * unit};
  ImDrawList_AddText_FontPtr(draw, font, 32 * unit, v_at, 0xffc7cd57, "v", NULL, 0, NULL);
  ImDrawList_AddText_FontPtr(draw, font, 32 * unit, (ImVec2){v_at.x + 1, v_at.y}, 0xffc7cd57, "v", NULL, 0, NULL);
  // "vlither" heavier (drawn twice a pixel apart), " / social" smaller and grey, on the same baseline.
  ImVec2 name_at = {x + mark + 12 * unit, y + (mark - name.y) * .5f};
  ImDrawList_AddText_FontPtr(draw, font, 25 * unit, name_at, 0xffece7e1, "vlither", NULL, 0, NULL);
  ImDrawList_AddText_FontPtr(draw, font, 25 * unit, (ImVec2){name_at.x + 1, name_at.y}, 0xffece7e1, "vlither", NULL, 0, NULL);
  ImDrawList_AddText_FontPtr(draw, font, 16 * unit, (ImVec2){name_at.x + name.x + 1, name_at.y + name.y - sub.y - 2.25f * unit}, 0xffb1a191, " / social", NULL, 0, NULL);
}
void ui_settings_social_logo(void) {
  ImVec2 at, room; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room);
  float unit = igGetFontSize() / 16;
  // Smaller when the panel is too narrow for it.
  ImVec2 size = ui_social_logo_size(unit);
  if (size.x > room.x) { unit *= room.x / size.x; size = ui_social_logo_size(unit); }
  ImDrawList* draw = igGetWindowDrawList();
  ui_social_logo_draw(draw, (ImVec2){at.x + (room.x - size.x) * .5f, at.y + 6 * unit}, unit);
  float bottom = at.y + 6 * unit + size.y + 12 * unit;
  ImDrawList_AddLine(draw, (ImVec2){at.x, bottom}, (ImVec2){at.x + room.x, bottom}, 0x30ffffff, 1);
  igDummy((ImVec2){room.x, bottom - at.y + 4});
}
// A window too narrow for the sidebar beside the page (a phone held upright, a narrow PC window): the sidebar is a
// band over the whole width above the page instead, and the page has the whole width under it.
static bool settings_stacked(const tcontext* ctx) { return ctx->size[0] < 820 || ctx->size[0] < ctx->size[1] * .9f; }
// Set when a page or a setting found was chosen in the sidebar (the narrow window's dropdown then closes).
static bool settings_nav_chosen;
static void settings_sidebar(user_settings* usrs, float width, float height, bool stacked) {
  float side = width;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
  if (ui_social_begin_child("##settings_nav", (ImVec2){side, height}, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, 0)) {
    // At the top, the website's logo (not in the band of a narrow window, which has no room to spare).
    if (!stacked) ui_settings_social_logo();
    // Under it the search, over the whole width; Escape empties it.
    char hint[96];
    snprintf(hint, sizeof(hint), "  %s", LocalizeText("TEXT_SETTINGS_SEARCH"));
    igSetNextItemWidth(-1);
    igSetNextItemAllowOverlap();
    igInputTextWithHint("##settings_search", hint, settings_search, sizeof(settings_search), ImGuiInputTextFlags_EscapeClearsAll, NULL, NULL);
    // While something is typed: a red cross at the right end inside the field, with no button behind it, that
    // empties it. The field's own colour under it keeps long text from running beneath the cross.
    if (settings_search[0]) {
      ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high);
      float side = high.y - low.y;
      ImVec2 at = {high.x - side - 2, low.y}, end = {high.x - 2, high.y}, after; igGetCursorScreenPos(&after);
      ImDrawList* draw = igGetWindowDrawList();
      ImDrawList_AddRectFilled(draw, (ImVec2){at.x, low.y + 1}, (ImVec2){end.x, high.y - 1}, igGetColorU32_Col(ImGuiCol_FrameBg, 1), 0, 0);
      igSetCursorScreenPos(at);
      if (igInvisibleButton("##settings_search_clear", (ImVec2){side, side}, 0)) { settings_search[0] = 0; igClearActiveID(); }
      bool hovered = igIsItemHovered(0);
      ImU32 color = hovered ? 0xff6666ff : 0xd04d4de6;
      float half = side * (hovered ? .2f : .17f);
      ImVec2 centre = {(at.x + end.x) * .5f, (low.y + high.y) * .5f};
      ImDrawList_AddLine(draw, (ImVec2){centre.x - half, centre.y - half}, (ImVec2){centre.x + half, centre.y + half}, color, 2);
      ImDrawList_AddLine(draw, (ImVec2){centre.x - half, centre.y + half}, (ImVec2){centre.x + half, centre.y - half}, color, 2);
      if (hovered) { igSetMouseCursor(ImGuiMouseCursor_Hand); igSetTooltip("%s", LocalizeText("TEXT_SETTINGS_SEARCH_CLEAR")); }
      igSetCursorScreenPos(after);
    }
    igDummy((ImVec2){0, 4});
    bool searching = settings_search[0] != 0;
    settings_nav_item items[192];
    int count = 0;
    if (searching) count = search_results(usrs, items, 192);
    else {
      items[count++] = (settings_nav_item){"TEXT_SETTINGS_NAV_GENERAL", 0, PAGE_GENERAL, -1};
      if (settings_page == PAGE_GENERAL)
        for (int k = 0; k < GENERAL_KINDS; k++) {
#ifndef __ANDROID__
          if (k == GENERAL_MOBILE) continue;
#endif
          items[count++] = (settings_nav_item){general_kind_names[k], 1, PAGE_GENERAL, k};
        }
#ifdef __ANDROID__
      if (igGetMainViewport()->Size.x >= igGetMainViewport()->Size.y)
#endif
        items[count++] = (settings_nav_item){"TEXT_SETTINGS_NAV_GAMEPLAY", 0, PAGE_GAMEPLAY, -1};
      if (settings_page == PAGE_GAMEPLAY)
        for (int k = 0; k < MODE_KINDS; k++) items[count++] = (settings_nav_item){mode_kind_names[k], 1, PAGE_GAMEPLAY, k};
      for (int m = 0; m < 2; m++) {
        items[count++] = (settings_nav_item){mode_names[m], 1, PAGE_NORMAL + m, -1};
        if (settings_page == PAGE_NORMAL + m)
          for (int k = 0; k < MODE_KINDS; k++) items[count++] = (settings_nav_item){mode_kind_names[k], 2, PAGE_NORMAL + m, k};
      }
      // Without a keyboard there are no keys to set (phones, touch_controls.h).
      if (touch_controls_keyboard()) items[count++] = (settings_nav_item){"TEXT_SETTINGS_NAV_HOTKEYS", 0, PAGE_HOTKEYS, -1};
    }
    // A kind of setting under a mode, or a setting found, is a little lower than the items above it.
    float gap = 6, indent = 22, badge = new_bubble_width(), total = 0;
    for (int i = 0; i < count; i++) total += igGetFrameHeight() * (items[i].depth == 2 ? 1.25f : 1.45f) + gap;
    ImVec2 room; igGetContentRegionAvail(&room);
    if (searching && !count) {
      // Nothing found: said in the middle of the room.
      const char* none = LocalizeText("TEXT_SETTINGS_SEARCH_NONE");
      ImVec2 size; igCalcTextSize(&size, none, NULL, false, room.x);
      igSetCursorPosY(igGetCursorPosY() + fmaxf(0, (room.y - size.y) * .5f));
      igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));
      igPushTextWrapPos(igGetCursorPosX() + room.x);
      igTextColored((ImVec4){.65f, .7f, .75f, 1}, "%s", none);
      igPopTextWrapPos();
    }
    // The pages stand in the middle of the room, top to bottom; what was found starts at the top.
    else if (!searching && !stacked && room.y > total) igSetCursorPosY(igGetCursorPosY() + (room.y - total) * .5f);
    // Where each level of the tree comes down from: its x, and the y it has reached.
    float trunk[3] = {0}, branch_from[3] = {0};
    ImDrawList* draw = igGetWindowDrawList();
    for (int i = 0; i < count; i++) {
      igPushID_Int(i);
      ImVec2 at; igGetCursorScreenPos(&at); igGetContentRegionAvail(&room);
      int depth = items[i].depth, page = items[i].page;
      float tall = igGetFrameHeight() * (depth == 2 ? 1.25f : 1.45f), left = depth * indent;
      if (depth) {
        // The tree: down the trunk from the one above, then across to this item.
        float mid = at.y + tall * .5f;
        ImDrawList_AddLine(draw, (ImVec2){trunk[depth], branch_from[depth]}, (ImVec2){trunk[depth], mid}, 0x80a0a8b0, 1.5f);
        ImDrawList_AddLine(draw, (ImVec2){trunk[depth], mid}, (ImVec2){at.x + left - 4, mid}, 0x80a0a8b0, 1.5f);
        branch_from[depth] = mid;
      }
      ImVec2 min = {at.x + left, at.y}, max = {at.x + room.x, at.y + tall};
      if (depth < 2) { trunk[depth + 1] = min.x + 14; branch_from[depth + 1] = max.y; }
      // A page with kinds is lit while it is shown and the kind shown is selected; Hotkeys, without kinds, is
      // selected itself. Nothing is, among what the search found.
      bool here = !searching && settings_page == page, kinds = page != PAGE_HOTKEYS;
      int shown_kind = page == PAGE_GENERAL ? general_kind : mode_kind;
      bool selected = here && (items[i].kind >= 0 ? items[i].kind == shown_kind : !kinds), open = here && items[i].kind < 0 && kinds;
      igSetCursorScreenPos(min);
      bool clicked = igInvisibleButton("##settings_nav_item", (ImVec2){fmaxf(1, max.x - min.x), tall}, 0), hovered = igIsItemHovered(0);
      // In the page's colour: full when selected, faint when open or under the mouse; else the usual faint grey.
      ImU32 fill = page_fills[page], light = page_lights[page];
      ImDrawList_AddRectFilled(draw, min, max, selected ? fill : hovered ? (fill & 0x00ffffff) | 0x90000000 : open ? (fill & 0x00ffffff) | 0x60000000 : 0x14ffffff, 6, 0);
      if (selected || open) ImDrawList_AddRectFilled(draw, min, (ImVec2){min.x + 4, max.y}, light, 6, ImDrawFlags_RoundCornersLeft);
      // Among what was found, the pages are named in their colour.
      ImU32 text_color = selected || open ? 0xffffffff : searching && depth == 0 ? light : hovered ? 0xfff0f0f0 : 0xffc8d0d8;
      const char* text = items[i].text ? items[i].text : LocalizeText(items[i].key);
      ImVec4 clip = {min.x, min.y, max.x - 4, max.y};
      ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize(), (ImVec2){min.x + 14, min.y + (tall - igGetTextLineHeight()) * .5f}, text_color, text, NULL, 0, &clip);
      if (hovered && items[i].found) igSetTooltip("%s", text);
      // The page a settings path opened: lit for a few seconds.
      if (selected && !searching) path_glow(draw, min, max);
      // New settings not clicked yet somewhere under it. All has the same ones as its page, so it shows none.
      if (!searching && items[i].kind != 0 && settings_section_new(page, items[i].kind < 0 ? 0 : items[i].kind))
        { ui_settings_new_bubble(max.x - badge - 8, min.y, tall); if (ui_settings_new_bubble_clicked()) settings_section_clear(page, items[i].kind < 0 ? 0 : items[i].kind); }
      if (hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
      if (clicked) {
        settings_nav_chosen = true;
        settings_page = page;
        if (items[i].kind >= 0) *(page == PAGE_GENERAL ? &general_kind : &mode_kind) = items[i].kind;
        // A setting found: lit where it is, and scrolled to.
        if (items[i].found) {
          snprintf(found_text, sizeof(found_text), "%s", text);
          found_until = igGetTime() + 2.5;
          found_scroll = true;
        }
      }
      igDummy((ImVec2){0, gap - igGetStyle()->ItemSpacing.y});
      igPopID();
    }
  }
  igEndChild();
  igPopStyleVar(1);
  igPopStyleColor(1);
}

// Friends and Rivals: a list of snake names, each enabled or not, matched as a wildcard and in its case or not,
// edited on a copy (name_list_draft) that Save keeps. Both are to go: a notice at the top says so.
typedef struct name_list_draft {
  char names[MAX_FRIENDS][MAX_FRIEND_NAME_LEN + 1];
  bool enabled[MAX_FRIENDS], case_sensitive[MAX_FRIENDS], wildcard[MAX_FRIENDS];
  int count;
  char input[MAX_FRIEND_NAME_LEN + 1];
} name_list_draft;
static void name_list_open(name_list_draft* d, char names[][MAX_FRIEND_NAME_LEN + 1], const bool* enabled, const bool* case_sensitive, const bool* wildcard, int count) {
  memset(d, 0, sizeof(*d));
  d->count = count < 0 ? 0 : count > MAX_FRIENDS ? MAX_FRIENDS : count;
  memcpy(d->names, names, sizeof(d->names)); memcpy(d->enabled, enabled, sizeof(d->enabled));
  memcpy(d->case_sensitive, case_sensitive, sizeof(d->case_sensitive)); memcpy(d->wildcard, wildcard, sizeof(d->wildcard));
}
static void name_list_remove(name_list_draft* d, int i) {
  int after = d->count - i - 1;
  memmove(&d->names[i], &d->names[i + 1], after * sizeof(d->names[0])); memmove(&d->enabled[i], &d->enabled[i + 1], after * sizeof(d->enabled[0]));
  memmove(&d->case_sensitive[i], &d->case_sensitive[i + 1], after * sizeof(d->case_sensitive[0])); memmove(&d->wildcard[i], &d->wildcard[i + 1], after * sizeof(d->wildcard[0]));
  d->count--; memset(d->names[d->count], 0, sizeof(d->names[0]));
}
// A row of buttons in the middle: each label's width.
static float name_list_button(const char* label) { ImVec2 size; igCalcTextSize(&size, label, NULL, true, -1); return fmaxf(110, size.x + igGetStyle()->FramePadding.x * 2 + 24); }
// The list's popup (id with "###"): true when Save was pressed, the draft then to be kept.
static bool name_list_popup(const char* id, const char* title_key, const char* hint_key, ImVec4 accent, name_list_draft* d) {
  ImGuiViewport* view = igGetMainViewport();
  igSetNextWindowPos((ImVec2){view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(780, view->WorkSize.x - 40), fminf(560, view->WorkSize.y - 40)}, ImGuiCond_Appearing);
  igSetNextWindowSizeConstraints((ImVec2){620, 420}, (ImVec2){10000, 10000}, NULL, NULL);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22, 18})); igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){10, 10});
  igPushStyleVar_Float(ImGuiStyleVar_WindowRounding, 10);
  bool open = igBeginPopupModal(id, NULL, ImGuiWindowFlags_NoTitleBar);
  igPopStyleVar(3);
  if (!open) return false;
  ui_dismiss_popup_outside();
  bool saved = false; ImDrawList* draw = igGetWindowDrawList(); ImVec2 room, at, size; ImVec4 muted = {.65f, .7f, .75f, 1};
  // The title, in the list's colour, a little larger.
  {const char* title = LocalizeText(title_key); ImFont* font = igGetFont(); float big = igGetFontSize() * 1.35f;
   ImFont_CalcTextSizeA(&size, font, big, 1e30f, 0, title, NULL, NULL); igGetContentRegionAvail(&room); igGetCursorScreenPos(&at);
   ImDrawList_AddText_FontPtr(draw, font, big, (ImVec2){at.x + (room.x - size.x) * .5f, at.y}, igColorConvertFloat4ToU32(accent), title, NULL, 0, NULL);
   igDummy((ImVec2){room.x, size.y});}
  // The notice: an amber band with the construction sign.
  {const char* notice = LocalizeText("TEXT_SETTINGS_DEPRECATED"); igGetContentRegionAvail(&room); igGetCursorScreenPos(&at); igCalcTextSize(&size, notice, NULL, false, room.x - 24);
   float height = size.y + 16;
   ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + room.x, at.y + height}, 0x2826a6ff, 8, 0);
   ImDrawList_AddRect(draw, at, (ImVec2){at.x + room.x, at.y + height}, 0xa026a6ff, 8, 0, 1.5f);
   igSetCursorScreenPos((ImVec2){at.x + fmaxf(12, (room.x - size.x) * .5f), at.y + 8});
   igPushTextWrapPos(igGetCursorPosX() + room.x - 24); igTextColored((ImVec4){1, .72f, .3f, 1}, "%s", notice); igPopTextWrapPos();
   igSetCursorScreenPos((ImVec2){at.x, at.y + height}); igDummy((ImVec2){room.x, 2});}
  igPushTextWrapPos(0); igTextColored(muted, "%s", LocalizeText(hint_key)); igPopTextWrapPos();
  // A name to add, and Add (Enter adds too), in the middle.
  bool duplicate = false, full = d->count >= MAX_FRIENDS;
  for (int i = 0; i < d->count; i++) if (d->input[0] && !strcmp(d->names[i], d->input)) duplicate = true;
  {const char* add = LocalizeLabel("TEXT_ADD_9FD728C6"); float button = name_list_button(add), field = 340; igGetContentRegionAvail(&room);
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - field - button - igGetStyle()->ItemSpacing.x) * .5f));
   igSetNextItemWidth(field);
   bool entered = igInputTextWithHint("##name_list_input", LocalizeText("TEXT_SNAKE_AAA73AC7"), d->input, sizeof(d->input), ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL);
   igSameLine(0, -1); igBeginDisabled(!d->input[0] || duplicate || full);
   igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){accent.x * .35f, accent.y * .35f, accent.z * .35f, 1}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){accent.x * .5f, accent.y * .5f, accent.z * .5f, 1});
   bool pressed = igButton(add, (ImVec2){button, 0}); igPopStyleColor(2); igEndDisabled();
   if ((pressed || entered) && d->input[0] && !duplicate && !full) {
     int i = d->count++; snprintf(d->names[i], sizeof(d->names[i]), "%s", d->input); d->enabled[i] = true; d->case_sensitive[i] = d->wildcard[i] = false; d->input[0] = 0;
     if (entered) igSetKeyboardFocusHere(-1);
   }}
  {char line[96]; if (duplicate) snprintf(line, sizeof(line), "%s", LocalizeText("TEXT_ALREADY_ADDED_253B22D7")); else snprintf(line, sizeof(line), LocalizeText("TEXT_NAME_LIST_COUNT"), d->count, MAX_FRIENDS);
   igCalcTextSize(&size, line, NULL, false, -1); igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));
   igTextColored(duplicate ? (ImVec4){1, .62f, .25f, 1} : muted, "%s", line);}
  // The names: enabled, the name, wildcard, case, and a red cross that takes it off.
  float footer = igGetFrameHeight() + igGetStyle()->ItemSpacing.y * 2 + 2;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]); igPushStyleVar_Float(ImGuiStyleVar_ChildRounding, 8);
  ui_social_begin_child("##name_list_rows", (ImVec2){0, -footer}, ImGuiChildFlags_Borders, 0);
  if (!d->count) {
    const char* none = LocalizeText("TEXT_NAME_LIST_EMPTY"); igGetContentRegionAvail(&room); igCalcTextSize(&size, none, NULL, false, -1);
    igSetCursorPos((ImVec2){igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f), igGetCursorPosY() + fmaxf(0, (room.y - size.y) * .5f)}); igTextColored(muted, "%s", none);
  } else if (igBeginTable("##name_list_table", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX, (ImVec2){0, 0}, 0)) {
    float check = igGetFrameHeight();
    igTableSetupColumn(LocalizeText("TEXT_ENABLE_5342E09F"), ImGuiTableColumnFlags_WidthFixed, fmaxf(check, 64), 0);
    igTableSetupColumn(LocalizeText("TEXT_TRIGGER_NICK_EB39DDEC"), ImGuiTableColumnFlags_WidthStretch, 1, 0);
    igTableSetupColumn(LocalizeText("TEXT_WILDCARD_D073B0D3"), ImGuiTableColumnFlags_WidthFixed, 90, 0);
    igTableSetupColumn(LocalizeText("TEXT_CASE_SENSITIVE_FC30A318"), ImGuiTableColumnFlags_WidthFixed, 120, 0);
    igTableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed, check + 8, 0);
    igTableHeadersRow();
    for (int i = 0; i < d->count; i++) {
      igPushID_Int(i); igTableNextRow(0, igGetFrameHeight() + 6);
      // A checkbox in the middle of its column.
      #define NAME_LIST_CHECK(column, value) igTableSetColumnIndex(column); igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - check) * .5f)); igCheckbox("##" #value, &d->value[i]);
      NAME_LIST_CHECK(0, enabled)
      igTableSetColumnIndex(1); igSetNextItemWidth(-1);
      if (!d->enabled[i]) igPushStyleColor_Vec4(ImGuiCol_Text, muted);
      igInputTextWithHint("##name", LocalizeText("TEXT_SNAKE_AAA73AC7"), d->names[i], sizeof(d->names[i]), 0, NULL, NULL);
      if (!d->enabled[i]) igPopStyleColor(1);
      NAME_LIST_CHECK(2, wildcard)
      NAME_LIST_CHECK(3, case_sensitive)
      #undef NAME_LIST_CHECK
      igTableSetColumnIndex(4);
      bool removed = igButton("##remove_name", (ImVec2){check, check});
      {ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); bool hovered = igIsItemHovered(0); float half = check * (hovered ? .2f : .17f);
       ImVec2 centre = {(low.x + high.x) * .5f, (low.y + high.y) * .5f}; ImU32 color = hovered ? 0xff6666ff : 0xd04d4de6;
       ImDrawList* rows = igGetWindowDrawList();
       ImDrawList_AddLine(rows, (ImVec2){centre.x - half, centre.y - half}, (ImVec2){centre.x + half, centre.y + half}, color, 2);
       ImDrawList_AddLine(rows, (ImVec2){centre.x - half, centre.y + half}, (ImVec2){centre.x + half, centre.y - half}, color, 2);
       if (hovered) igSetTooltip("%s", LocalizeText("TEXT_DELETE_E2D0A549"));}
      igPopID();
      if (removed) { name_list_remove(d, i); break; }
    }
    igEndTable();
  }
  igEndChild(); igPopStyleVar(1); igPopStyleColor(1);
  // Save, Close and Delete All, in the middle.
  {const char* save = LocalizeLabel("TEXT_SAVE_1509F561"), *close = LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), *clear = LocalizeLabel("TEXT_DELETE_ALL_EF85AFA1");
   float widths[3] = {name_list_button(save), name_list_button(close), name_list_button(clear)}; igGetContentRegionAvail(&room);
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - widths[0] - widths[1] - widths[2] - igGetStyle()->ItemSpacing.x * 2) * .5f));
   igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f, .48f, .2f, 1}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.16f, .58f, .26f, 1});
   if (igButton(save, (ImVec2){widths[0], 0})) { saved = true; igCloseCurrentPopup(); }
   igPopStyleColor(2); igSameLine(0, -1);
   if (igButton(close, (ImVec2){widths[1], 0}) || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) igCloseCurrentPopup();
   igSameLine(0, -1);
   igBeginDisabled(!d->count);
   igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.42f, .12f, .12f, 1}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.55f, .16f, .16f, 1});
   if (igButton(clear, (ImVec2){widths[2], 0})) { d->count = 0; memset(d->names, 0, sizeof(d->names)); }
   igPopStyleColor(2); igEndDisabled();}
  igEndPopup();
  return saved;
}
// reserve: room kept free at the left (narrow windows: the Back button stands there).
#ifndef __ANDROID__
static void settings_fps_budget(const user_settings* s,int width,int height,float reserve){
 ImVec2 room;igGetContentRegionAvail(&room);room.x-=reserve;float total=fminf(680,room.x);float left=igGetCursorPosX()+reserve+fmaxf(0,(room.x-total)*.5f);igSetCursorPosX(left);
 const char* title=LocalizeText("TEXT_SETTINGS_FPS_BUDGET");igTextUnformatted(title,NULL);if(!setting_seen("TEXT_SETTINGS_FPS_BUDGET")){ImVec2 at;igGetItemRectMax(&at);ui_settings_new_bubble_for(at.x+8,at.y-igGetTextLineHeight(),igGetTextLineHeight(), "TEXT_SETTINGS_FPS_BUDGET");}if(igIsItemClicked(0))setting_mark_seen("TEXT_SETTINGS_FPS_BUDGET");
 bool mixed=settings_page==PAGE_GAMEPLAY;
 int selected=settings_page==PAGE_NORMAL?0:settings_page==PAGE_ASSIST?1:-1;
 int bars=mixed?2:1;float each=mixed?(total-16)*.5f:total;
 settings_cost costs[2]={settings_cost_estimate(s,0,width,height),settings_cost_estimate(s,1,width,height)};
 float cpu_ms[2],gpu_ms[2];int countdown=settings_fps_read(cpu_ms,gpu_ms);
 bool measured[2]={gpu_ms[0]>0,gpu_ms[1]>0};
 for(int bar=0;bar<bars;bar++){
  int mode=mixed?bar:selected;settings_cost cost;float fps;const char* name;
  bool sampled=mode>=0?measured[mode]:measured[0]&&measured[1];
  if(mode>=0){
   cost=costs[mode];
   if(sampled){cost.cpu_ms=cpu_ms[mode];cost.gpu_ms=gpu_ms[mode];}
   fps=settings_cost_fps(cost);name=LocalizeText(mode?"TEXT_REVERSE_STEERING_ASSIST":"TEXT_REVERSE_STEERING_NORMAL");
  }
  else{
   // The overview reports the arithmetic mean of the two FPS estimates; average
   // work figures in its tooltip too, without changing either mode's cost model.
   settings_cost a=costs[0],b=costs[1];
   if(sampled){a.cpu_ms=cpu_ms[0];a.gpu_ms=gpu_ms[0];b.cpu_ms=cpu_ms[1];b.gpu_ms=gpu_ms[1];}
   cost=(settings_cost){.cpu_ms=(a.cpu_ms+b.cpu_ms)*.5f,.gpu_ms=(a.gpu_ms+b.gpu_ms)*.5f,.base=(a.base+b.base)*.5f,.snakes=(a.snakes+b.snakes)*.5f,.effects=(a.effects+b.effects)*.5f,.food=(a.food+b.food)*.5f,.background=(a.background+b.background)*.5f};
   fps=(settings_cost_fps(a)+settings_cost_fps(b))*.5f;name=LocalizeText("TEXT_SETTINGS_FPS_AVERAGE");
  }
  if(bar)igSameLine(0,16);else igSetCursorPosX(left);char label[120];
  if(countdown)snprintf(label,sizeof(label),LocalizeText("TEXT_SETTINGS_FPS_ESTIMATING"),countdown);
  else snprintf(label,sizeof(label),"%s: %.0f / 1000 FPS",name,fps);
  igPushStyleColor_Vec4(ImGuiCol_PlotHistogram,countdown?(ImVec4){.28f,.58f,.9f,1}:fps>=500?(ImVec4){.2f,.7f,.4f,1}:fps>=200?(ImVec4){.85f,.65f,.2f,1}:(ImVec4){.8f,.3f,.25f,1});
  igProgressBar(countdown?-(float)igGetTime():fminf(1,fps/1000),(ImVec2){each,igGetFrameHeight()},label);igPopStyleColor(1);
  if(igIsItemClicked(0))setting_mark_seen("TEXT_SETTINGS_FPS_BUDGET");
  if(igIsItemHovered(0)&&!countdown){
   if(sampled)igSetTooltip(LocalizeText("TEXT_SETTINGS_FPS_MEASURED_HINT"),cost.cpu_ms,cost.gpu_ms);
   else igSetTooltip(LocalizeText("TEXT_SETTINGS_FPS_BUDGET_HINT"),cost.cpu_ms,cost.gpu_ms,cost.snakes,cost.effects,cost.food,cost.background);
  }
 }igSpacing();
}
#endif
#include "head_marker_features.inc"

#include "hotkey_keyboard.inc"
#include "interaction_settings.inc"
#include "game_actions.inc"

#ifdef __ANDROID__
static void mobile_refresh_label(char* label, size_t size, float rate) {
  rate = roundf(rate * 100) / 100;
  snprintf(label, size, rate == floorf(rate) ? "%.0f Hz" : "%.2f Hz", rate);
}
static void mobile_refresh_setting(user_settings* usrs) {
  const char* key = "TEXT_MOBILE_REFRESH_RATE";
  setting_row(); setting_label(key); setting_control();

  float selected = usrs->mobile_refresh_rate;
  bool custom = usrs->mobile_refresh_custom;
  const float active = android_port_current_refresh_rate();
  const char* text = LocalizeText(custom ? "TEXT_CUSTOM_494CA78F" : "TEXT_AUTO_2208FB18");
  char label[32];
  if (!custom && selected > 0) { mobile_refresh_label(label, sizeof(label), selected); text = label; }
  igSetNextItemWidth(-1);
  if (igBeginCombo("##mobile_refresh_rate", text, 0)) {
    if (igSelectable_Bool(LocalizeText("TEXT_AUTO_2208FB18"), selected == 0, 0, (ImVec2){0,0})) {
      selected = 0; custom = false;
    }
    float* rates;
    int count = android_port_refresh_rates(&rates);
    for (int i = 0; i < count; i++) {
      mobile_refresh_label(label, sizeof(label), rates[i]);
      igPushID_Int(i);
      if (igSelectable_Bool(label, !custom && selected == rates[i], 0, (ImVec2){0,0})) {
        selected = rates[i]; custom = false;
      }
      igPopID();
    }
    free(rates);
    if (igSelectable_Bool(LocalizeText("TEXT_CUSTOM_494CA78F"), custom, 0, (ImVec2){0,0})) {
      custom = true;
      if (selected == 0) selected = active > 0 ? active : 60;
    }
    igEndCombo();
  }
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_MOBILE_REFRESH_RATE_TIP"));

  static float draft;
  static int last_edit_frame = -1;
  if (custom) {
    int frame = igGetFrameCount();
    if (last_edit_frame != frame - 1) draft = selected;
    igSetNextItemWidth(-1);
    igInputFloat("##custom_mobile_refresh_rate", &draft, 0, 0, "%.3f Hz", 0);
    if (igIsItemActive()) last_edit_frame = frame;
    if (igIsItemDeactivatedAfterEdit() && isfinite(draft)) selected = fminf(1000, fmaxf(1, draft));
  }
  if (custom != usrs->mobile_refresh_custom || selected != usrs->mobile_refresh_rate) {
    usrs->mobile_refresh_rate = selected;
    usrs->mobile_refresh_custom = custom;
    ui_settings_mark_seen(key);
    save_user_settings(usrs);
  }
  if (active > 0) {
    mobile_refresh_label(label, sizeof(label), active);
    igTextDisabled(LocalizeText("TEXT_MOBILE_REFRESH_RATE_ACTIVE"), label);
  }
}
#endif
// The tour of the settings page (ui/tour.c): the page, the language, how to find things, and the two game modes.
static const tour_step settings_tour[] = {
  {"welcome", "TEXT_TOUR_SETTINGS_WELCOME", "TEXT_TOUR_SETTINGS_WELCOME_BODY", {NULL}},
  {"language", "TEXT_TOUR_SETTINGS_LANGUAGE", "TEXT_TOUR_SETTINGS_LANGUAGE_BODY", {"settings.language"}},
  {"nav", "TEXT_TOUR_SETTINGS_NAV", "TEXT_TOUR_SETTINGS_NAV_BODY", {"settings.nav"}},
  {"modes", "TEXT_TOUR_SETTINGS_MODES", "TEXT_TOUR_SETTINGS_MODES_BODY", {"settings.normal", "settings.assist"}},
  {"copy", "TEXT_TOUR_SETTINGS_COPY", "TEXT_TOUR_SETTINGS_COPY_BODY", {"settings.copy"}},
};
void ui_settings(tenv* env) {
  hotkey_input_env=env;
  ImGuiStyle theme_style=ui_social_theme_begin();ui_social_theme_background();
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  user_settings* usrs = &usr->usrs;
  ImGuiStyle* style = igGetStyle();
  ImGuiIO* io = igGetIO_Nil();
  game_data* gdata = &usr->gdata;
  // The keyboard went away (a phone's): its page with it.
  if (settings_page == PAGE_HOTKEYS && !touch_controls_keyboard()) settings_page = PAGE_GENERAL;

  igPushFont(usr->imgui_data.regular_font[usrs->ui_font_size],
             usr->imgui_data.regular_font[usrs->ui_font_size]->LegacySize);
  if(game_actions_open){game_actions_window(env);igPopFont();ui_social_theme_end(theme_style);return;}
  // The tour brings up what each step talks about: General > All, then Gameplay with both modes.
  if (tour_offer("settings", settings_tour, (int)(sizeof(settings_tour) / sizeof(settings_tour[0])), true)) {
    if (tour_entered("settings", "welcome") || tour_entered("settings", "language") || tour_entered("settings", "nav")) { settings_page = PAGE_GENERAL; general_kind = 0; settings_search[0] = 0; }
    if (tour_entered("settings", "modes") || tour_entered("settings", "copy")) { settings_page = PAGE_GAMEPLAY; mode_kind = 0; settings_search[0] = 0; }
  }

  static int general_preset_delete = -1;
  int preset_load_requested = -1;
  int preset_preview_requested = -1;
  int preset_benchmark_requested = -1;
  bool stacked=settings_stacked(ctx);
#ifdef __ANDROID__
  bool portrait = ctx->size[1] > ctx->size[0];
  if (portrait && settings_page == PAGE_GAMEPLAY) settings_page = PAGE_NORMAL + !!usrs->hotkeys[HOTKEY_ASSIST].active;
#endif
  // Narrow windows: the bottom row's six buttons share the width evenly.
  float row_button=stacked?floorf((ctx->size[0]-style->WindowPadding.x*2-style->ItemSpacing.x*5)/6):0;
#define ROW_X(k) (style->WindowPadding.x+(k)*(row_button+style->ItemSpacing.x))
#ifdef __ANDROID__
  // Leave a row for Back above the settings navigation.
  igDummy((ImVec2){0,igGetFrameHeight()+style->WindowPadding.y});
#else
  {ImVec2 top_room;igGetContentRegionAvail(&top_room);settings_fps_budget(usrs,ctx->size[0],ctx->size[1],stacked?fminf(220,top_room.x*.5f)+12:0);}
#endif
  float frame_height = igGetFrameHeight();
  // The sidebar and the page beside it take the whole height above the bottom row.
  float child_window_height =
      ctx->size[1] - style->WindowPadding.y * 5 - frame_height*3 - 115;
  bool background_requested = false, game_background_requested = false;

  // Where the sidebar starts (screen pixels) and how wide it is (as settings_sidebar makes it), for the Back button.
  ImVec2 sidebar_at;igGetCursorScreenPos(&sidebar_at);
  ImVec2 page_room;igGetContentRegionAvail(&page_room);
  float sidebar_width=stacked?page_room.x:fmaxf(230,igGetFontSize()*14);
  float sidebar_height=stacked?floorf(child_window_height*.34f):child_window_height;
  if (stacked) {
    // A narrow window (a phone held upright): the sidebar is a dropdown under a bar that names the page shown, with
    // the New bubble when anything is new somewhere in it. Opening it acknowledges nothing.
    float bar = igGetFrameHeight() * 1.5f;
    int page_now = settings_page, kind_now = settings_page == PAGE_GENERAL ? general_kind : settings_page == PAGE_HOTKEYS ? 0 : mode_kind;
    const char* page_text = LocalizeText(page_now == PAGE_GENERAL ? "TEXT_SETTINGS_NAV_GENERAL" : page_now == PAGE_GAMEPLAY ? "TEXT_SETTINGS_NAV_GAMEPLAY" : page_now == PAGE_HOTKEYS ? "TEXT_SETTINGS_NAV_HOTKEYS" : mode_names[page_now - PAGE_NORMAL]);
    char label[200];
    if (kind_now) snprintf(label, sizeof(label), "%s  \xc2\xb7  %s", page_text, LocalizeText(page_now == PAGE_GENERAL ? general_kind_names[kind_now] : mode_kind_names[kind_now]));
    else snprintf(label, sizeof(label), "%s", page_text);
    ImVec2 at; igGetCursorScreenPos(&at);
    igPushStyleColor_U32(ImGuiCol_Button, (page_fills[page_now] & 0x00ffffff) | 0xb0000000);
    igPushStyleColor_U32(ImGuiCol_ButtonHovered, page_fills[page_now]);
    igPushStyleColor_U32(ImGuiCol_ButtonActive, page_fills[page_now]);
    igPushStyleVar_Vec2(ImGuiStyleVar_ButtonTextAlign, (ImVec2){0, .5f});
    char button_label[220]; snprintf(button_label, sizeof(button_label), "   %s##settings_nav_bar", label);
    bool open = igButton(button_label, (ImVec2){sidebar_width, bar});
    igPopStyleVar(1); igPopStyleColor(3);
    {ImDrawList* draw = igGetWindowDrawList(); float ax = at.x + sidebar_width - bar * .55f, ay = at.y + bar * .5f, r = bar * .16f;
     ImDrawList_AddTriangleFilled(draw, (ImVec2){ax - r, ay - r * .5f}, (ImVec2){ax + r, ay - r * .5f}, (ImVec2){ax, ay + r * .6f}, 0xffffffff);
     bool any_new = false; for (int p = 0; p < PAGES; p++) any_new |= (p != PAGE_HOTKEYS || touch_controls_keyboard()) && settings_section_new(p, 0);
     if (any_new) ui_settings_new_bubble(ax - r - new_bubble_width() - 14, at.y + (bar - igGetFrameHeight()) * .5f, igGetFrameHeight());}
    tour_target("settings.nav");
    if (open) igOpenPopup_Str("##settings_nav_popup", 0);
    igSetNextWindowPos((ImVec2){at.x, at.y + bar + 4}, ImGuiCond_Always, (ImVec2){0, 0});
    igSetNextWindowSize((ImVec2){sidebar_width, 0}, ImGuiCond_Always);
    if (igBeginPopup("##settings_nav_popup", ImGuiWindowFlags_NoMove)) {
      settings_nav_chosen = false;
      settings_sidebar(usrs, -1, fminf(ctx->size[1] * .62f, child_window_height), stacked);
      if (settings_nav_chosen) igCloseCurrentPopup();
      igEndPopup();
    }
    // The room the logo and the taller band needed is the page's now.
    sidebar_height = bar; child_window_height += 90;
  } else {
    settings_sidebar(usrs, sidebar_width, sidebar_height, stacked);
    tour_target("settings.nav");
  }
  if (stacked) { child_window_height -= sidebar_height + igGetStyle()->ItemSpacing.y; } else igSameLine(0, 10);
  if (ui_social_begin_child("##settings_content", (ImVec2){0, child_window_height}, ImGuiChildFlags_None,
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
#ifdef __ANDROID__
    if (portrait && settings_page == PAGE_GAMEPLAY) settings_page = PAGE_NORMAL + !!usrs->hotkeys[HOTKEY_ASSIST].active;
#endif
    int page = settings_page, i = page - PAGE_NORMAL;
    bool single = page == PAGE_NORMAL || page == PAGE_ASSIST, both = page == PAGE_GAMEPLAY, gameplay = single || both;
    int shown = page == PAGE_GENERAL ? general_kind : gameplay ? mode_kind : 0;
    // The page stands in the middle, no wider than its settings need (both modes side by side need more); only
    // what is under its title scrolls.
    ImVec2 room; igGetContentRegionAvail(&room);
    float page_width = fminf(room.x, page == PAGE_GENERAL && shown == GENERAL_SOCIAL_THEME ? 1400 : both ? igGetFontSize() * 100 : fmaxf(620, igGetFontSize() * 46)), page_left = floorf((room.x - page_width) * .5f);
    // Its title, in its colour: the page, and the kind of setting shown on it.
    const char* page_name = LocalizeText(page == PAGE_GENERAL ? "TEXT_SETTINGS_NAV_GENERAL" : single ? mode_names[i] : both ? "TEXT_SETTINGS_NAV_GAMEPLAY" : "TEXT_SETTINGS_NAV_HOTKEYS");
    char title[160];
    if (shown) snprintf(title, sizeof(title), "%s  \xc2\xb7  %s", page_name, LocalizeText(page == PAGE_GENERAL ? general_kind_names[shown] : mode_kind_names[shown]));
    else snprintf(title, sizeof(title), "%s", page_name);
    igSetCursorPosX(page_left);
    igAlignTextToFramePadding();
    ImVec4 title_color; igColorConvertU32ToFloat4(&title_color, page_lights[page]);
    igTextColored(title_color, "%s", title);
    { ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); path_glow(igGetWindowDrawList(), (ImVec2){low.x - 6, low.y - 2}, (ImVec2){high.x + 6, high.y + 2}); }
    // On the right, for one mode: the settings shown, copied from the other mode once the player says so. In
    // the other mode's colour.
    if (single) {
      const char* copy = LocalizeLabel(i ? "TEXT_SETTINGS_COPY_FROM_NORMAL" : "TEXT_SETTINGS_COPY_FROM_ASSIST");
      ImVec2 copy_size; igCalcTextSize(&copy_size, copy, NULL, true, -1);
      float copy_width = copy_size.x + style->FramePadding.x * 2 + 16;
      igSameLine(page_left + page_width - copy_width, -1);
      if (ui_settings_mode_button(copy, (ImVec2){copy_width, 0}, !i)) {
        copy_requested = true; copy_kind = shown; copy_from = !i;
        setting_mark_seen("SETTINGS_COPY_MODE");
      }
      if (igIsItemHovered(0)) igSetTooltip(LocalizeText("TEXT_SETTINGS_COPY_HINT"), LocalizeText(mode_names[!i]));
      // New, until it is clicked: the bubble just before the button.
      if (!setting_seen("SETTINGS_COPY_MODE")) {
        ImVec2 low; igGetItemRectMin(&low);
        ui_settings_new_bubble_for(low.x - new_bubble_width() - 8, low.y, frame_height, "SETTINGS_COPY_MODE");
      }
    }
    igSeparator();
    // Each page and kind keeps how far down it was scrolled.
    igPushID_Int(page * 16 + shown);
    if (ui_social_begin_child("##settings_page", (ImVec2){0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_None)) {
      new_below = new_above = 0;
      igGetContentRegionAvail(&room);
      igSetCursorPosX(page_left);
      if (igBeginTable("##settings_page_column", 1, ImGuiTableFlags_None, (ImVec2){fminf(page_width, room.x - page_left), 0}, 0)) {
        igTableNextRow(ImGuiTableRowFlags_None, 0);
        igTableSetColumnIndex(0);
        if (page == PAGE_GENERAL) {
          if(shown==GENERAL_SOCIAL_THEME)ui_social_theme_settings();
          tour_area_begin();
          if (settings_kind(GENERAL_LANGUAGE, shown, "TEXT_SETTINGS_KIND_LANGUAGE", false)) {
            // The same choice as the language in My Profile: kept in the game's own config, the one picked last is used.
            setting_row(); setting_label("TEXT_LANGUAGE"); setting_control();
            const char* chosen = localization_preference();
            const char* current = LocalizeText("TEXT_AUTOMATIC_REGION");
            for (size_t k = 0; k < localization_language_count(); k++)
              if (!strcmp(chosen, localization_language(k)->code)) current = localization_language(k)->name;
            char selected_country[3] = "ZZ";
            for (size_t k = 0; k < localization_language_count(); k++) {
              const language_info* info = localization_language(k);
              if (!strcmp(localization_active_code(), info->code) && strlen(info->countries) >= 2) {
                selected_country[0] = info->countries[0]; selected_country[1] = info->countries[1];
              }
            }
            bool failed = false;
            float flag_height = igGetFontSize(), flag_width = flag_height * 16 / 11;
            ImVec2 language_room; igGetContentRegionAvail(&language_room);
            igSetNextItemWidth(fmaxf(40, language_room.x - flag_width - 10));
            if (igBeginCombo("##language", current, ImGuiComboFlags_None)) {
              ImVec2 flag_at, space; igGetCursorScreenPos(&flag_at);
              igCalcTextSize(&space, " ", NULL, false, -1);
              int flag_padding = (int)ceilf((flag_width + 8) / fmaxf(1, space.x));
              char automatic_label[256]; snprintf(automatic_label, sizeof(automatic_label), "%*s%s", flag_padding, "", LocalizeText("TEXT_AUTOMATIC_REGION"));
              if (igSelectable_Bool(automatic_label, !strcmp(chosen, "auto"), ImGuiSelectableFlags_None, (ImVec2){0, 0})) failed = !localization_select("auto");
              ui_social_draw_flag(igGetWindowDrawList(), flag_at, selected_country, flag_height);
              for (size_t k = 0; k < localization_language_count(); k++) {
                const language_info* info = localization_language(k);
                igPushID_Int((int)k);
                char country[3] = {info->countries[0], info->countries[1], 0}, label[160];
                snprintf(label, sizeof(label), "%*s%s", flag_padding, "", info->name);
                igGetCursorScreenPos(&flag_at);
                if (igSelectable_Bool(label, !strcmp(chosen, info->code), ImGuiSelectableFlags_None, (ImVec2){0, 0})) failed = !localization_select(info->code);
                ui_social_draw_flag(igGetWindowDrawList(), flag_at, country, flag_height);
                igPopID();
              }
              igEndCombo();
            }
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_SETTINGS_LANGUAGE_HINT"));
            igSameLine(0, 10);
            ImVec2 flag_pos; igGetCursorScreenPos(&flag_pos); flag_pos.y += (igGetFrameHeight() - flag_height) * .5f;
            ui_social_draw_flag(igGetWindowDrawList(), flag_pos, selected_country, flag_height);
            igDummy((ImVec2){flag_width, igGetFrameHeight()});
            if (failed) ui_social_notify(LocalizeText("TEXT_LANGUAGE_SAVE_FAILED"), true);
            settings_kind_end();
          }
          tour_area_end("settings.language");
          // Language must remain the first section on General > All.
          if(settings_kind(GENERAL_SINGLEPLAYER,shown,"TEXT_PLAY_SINGLEPLAYER",false)){
            setting_row();setting_label_keyed("SINGLEPLAYER_CONFIGURE",LocalizeText("TEXT_SINGLEPLAYER_SETTINGS_LABEL"));setting_control();
            if(igButton(LocalizeLabel("TEXT_KILLCAM_CONFIGURE"),(ImVec2){-1,0})){
              ui_settings_mark_seen("SINGLEPLAYER_CONFIGURE");igOpenPopup_Str("##singleplayer_settings",0);
            }
            if(found_scroll&&found_until>igGetTime()&&(!strcmp(found_text,LocalizeText("TEXT_SINGLEPLAYER_BOTS"))||!strcmp(found_text,LocalizeText("TEXT_SINGLEPLAYER_SMARTNESS"))||!strcmp(found_text,LocalizeText("TEXT_SINGLEPLAYER_SKIP_SETUP")))){
              found_scroll=false;igOpenPopup_Str("##singleplayer_settings",0);
            }
            singleplayer_settings_popup(usrs);
            settings_kind_end();
          }
          if (settings_kind(GENERAL_INTERFACE, shown, "TEXT_SETTINGS_KIND_INTERFACE", false)) {
            setting_row();
            const char* layout_new = !setting_seen("TEXT_GAME_LAYOUT_EDITOR") ? "TEXT_GAME_LAYOUT_EDITOR" :
                !setting_seen("TEXT_LAYOUT_PLACE_ITEMS") ? "TEXT_LAYOUT_PLACE_ITEMS" :
                !setting_seen("TEXT_LAYOUT_VISIBILITY") ? "TEXT_LAYOUT_VISIBILITY" :
                !setting_seen("LAYOUT_EDITOR_BACK") ? "LAYOUT_EDITOR_BACK" :
                !setting_seen("LAYOUT_ITEM_EDITOR") ? "LAYOUT_ITEM_EDITOR" :
                !setting_seen("TEXT_LAYOUT_IMPORT_IMAGE") ? "TEXT_LAYOUT_IMPORT_IMAGE" :
                !setting_seen("LAYOUT_EDGE_RESIZE") ? "LAYOUT_EDGE_RESIZE" : "LAYOUT_CURRENT_CLAN";
            setting_label_keyed(layout_new, LocalizeText("TEXT_GAME_LAYOUT_EDITOR"));
            setting_control();
            igBeginDisabled(!ui_game_layout_available(env));
            if (igButton(LocalizeLabel("TEXT_LAYOUT_OPEN"), (ImVec2){-1, 0})) ui_game_layout_open(env, NULL);
            igEndDisabled();
            interaction_configure_row(usrs);
#ifdef __ANDROID__
            setting_row(); setting_label("TEXT_TOUCH_PLACE"); setting_control();
            if (igButton(LocalizeLabel("TEXT_TOUCH_PLACE_OPEN"), (ImVec2){-1, 0})) touch_controls_edit_open(env);
            touch_controls_editor(env);
#endif
            setting_row(); setting_label("TEXT_TOP_TEN_TITLE_LABEL"); setting_control();
            igSetNextItemWidth(-1);igInputText("##leaderboard_heading",usrs->leaderboard_heading,sizeof(usrs->leaderboard_heading),0,NULL,NULL);
            setting_row(); setting_label("TEXT_CURSOR_SIZE_4F44D7A3"); setting_control();
            igSetNextItemWidth(-1);
            igSliderInt("##cursor size", &usrs->cursor_size, 16, 64, LocalizeText("TEXT_PX_1C85793A"),
                        ImGuiSliderFlags_AlwaysClamp);
            setting_row(); setting_label("TEXT_UI_FONT_SIZE_178AEA9C"); setting_control();
            igSetNextItemWidth(-1);
            {
              int chosen = ui_size_position(usrs->ui_font_size);
              const char* names[UI_SIZES];
              for (int k = 0; k < UI_SIZES; k++) names[k] = LocalizeText(ui_size_names[k]);
              if (igCombo_Str_arr("##ui font size", &chosen, names, UI_SIZES, -1)) usrs->ui_font_size = ui_sizes[chosen];
            }
            setting_row(); setting_label("TEXT_UI_FONT"); setting_control();
      igSetNextItemWidth(-1);
      {
        // Any font installed on this computer. It is loaded when the client starts.
        static char filter[64];
        const system_font* fonts;
        int count = imgui_system_fonts(&fonts);
        const char* current = imgui_font_choice();
        igBeginDisabled(count == 0);
        if (igBeginCombo("##ui font", current[0] ? current : LocalizeText("TEXT_UI_FONT_DEFAULT"), ImGuiComboFlags_HeightLarge)) {
          if (igIsWindowAppearing()) { filter[0] = 0; igSetKeyboardFocusHere(0); }
          igSetNextItemWidth(-1);
          igInputTextWithHint("##ui font filter", LocalizeText("TEXT_UI_FONT_SEARCH"), filter, sizeof(filter), ImGuiInputTextFlags_None, NULL, NULL);
          const char* picked = NULL;
          if (!filter[0] && igSelectable_Bool(LocalizeText("TEXT_UI_FONT_DEFAULT"), !current[0], ImGuiSelectableFlags_None, (ImVec2){0, 0})) picked = "";
          // The rows the filter leaves, and of those only the ones on screen: each is written in its own font,
          // which is loaded for as long as its row is shown.
          static int* shown;
          static int shown_room;
          if (shown_room < count) { free(shown); shown = malloc(sizeof(int) * count); shown_room = shown ? count : 0; }
          int rows = 0;
          size_t length = strlen(filter);
          for (int k = 0; k < count && shown; k++) {
            bool found = !length;
            for (const char* at = fonts[k].name; *at && !found; at++) found = !_strnicmp(at, filter, length);
            if (found) shown[rows++] = k;
          }
          ImGuiListClipper* clipper = ImGuiListClipper_ImGuiListClipper();
          ImGuiListClipper_Begin(clipper, rows, -1);
          while (ImGuiListClipper_Step(clipper))
            for (int row = clipper->DisplayStart; row < clipper->DisplayEnd; row++) {
              int k = shown[row];
              struct ImFont* preview = imgui_font_preview(k);
              igPushID_Int(k);
              // At the size of the list's own text, so every row is as tall as the next.
              if (preview) igPushFont(preview, igGetFontSize());
              if (igSelectable_Bool(fonts[k].name, !_stricmp(fonts[k].name, current), ImGuiSelectableFlags_None, (ImVec2){0, 0})) picked = fonts[k].name;
              if (preview) igPopFont();
              igPopID();
            }
          ImGuiListClipper_destroy(clipper);
          // Nothing is changed yet: the font is shown with a sample first, and confirmed there.
          if (picked && _stricmp(picked, current)) {
            snprintf(font_picked, sizeof(font_picked), "%s", picked);
            font_picked_index = -1;
            for (int k = 0; k < count; k++)
              if (!_stricmp(fonts[k].name, picked)) font_picked_index = k;
            font_restart_requested = true;
          }
          igEndCombo();
        }
        igEndDisabled();
        if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_UI_FONT_TOOLTIP"));
      }
            setting_row(); setting_label("TEXT_UI_RENDER_SCALE"); setting_control();
            ui_render_scale_slider(usrs);
            setting_row(); setting_label("TEXT_STATS_FONT_SIZE_D3F8BC0C"); setting_control();
            igSetNextItemWidth(-1);
            igCombo_Str_arr("##stats font size", (int*)&usrs->stats_font_size,
                            (const char*[]){LocalizeText("TEXT_SMALL_5263293F"), LocalizeText("TEXT_REGULAR_B455784A"), LocalizeText("TEXT_LARGE_AB80540D")}, 3, -1);
            setting_row(); setting_label("TEXT_LEADERBOARD_FONT_SIZE_CA193125"); setting_control();
            igSetNextItemWidth(-1);
            igCombo_Str_arr("##leaderboard font size", (int*)&usrs->lb_font_size,
                            (const char*[]){LocalizeText("TEXT_SMALL_5263293F"), LocalizeText("TEXT_REGULAR_B455784A"), LocalizeText("TEXT_LARGE_AB80540D")}, 3, -1);
            setting_row(); setting_label("TEXT_NAMES_FONT_SIZE_60B6D42A"); setting_control();
            igSetNextItemWidth(-1);
            igCombo_Str_arr("##snake name font size",
                            (int*)&usrs->snake_names_font_size,
                            (const char*[]){LocalizeText("TEXT_SMALL_5263293F"), LocalizeText("TEXT_REGULAR_B455784A"), LocalizeText("TEXT_LARGE_AB80540D")}, 3, -1);
            setting_row(); setting_label("TEXT_SHOW_SNAKE_SCORES_E3000612"); setting_control();
            igCheckbox("##snake scores", &usrs->snake_scores);
            setting_row(); setting_label("TEXT_UNIFORM_NICK_COLOR_2F58D823"); setting_control();
            igCheckbox("##uniform nick color", &usrs->uniform_nick_color);
            igSameLine(0, -1);
            igBeginDisabled(!usrs->uniform_nick_color);
            igSetNextItemWidth(-1);
            igColorEdit3("##uniform nick color value", usrs->uniform_nick_color_value,
                         ImGuiColorEditFlags_None);
            igEndDisabled();
            setting_row(); setting_label("TEXT_MINIMAP_SIZE_4EF6DC8F"); setting_control();
            igSetNextItemWidth(-1);
            igSliderInt("##minimap size", &usrs->minimap_size, 128, 512, LocalizeText("TEXT_PX_1C85793A"),
                        ImGuiSliderFlags_AlwaysClamp);
            setting_row(); setting_label("TEXT_CLASSIC_MINIMAP"); setting_control();
            igCheckbox("##classic minimap", &usrs->classic_minimap);
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_CLASSIC_MINIMAP_HINT"));
            if (general_setting_shown(usrs, "TEXT_ALWAYS_SHOW_HOTKEYS")) {
            setting_row(); setting_label("TEXT_ALWAYS_SHOW_HOTKEYS"); setting_control();
            igCheckbox("##always show hotkeys", &usrs->always_show_hotkeys);
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_ALWAYS_SHOW_HOTKEYS_HINT"));
            }
            setting_row(); setting_label("TEXT_UI_UPDATE_RATE_9F3DCFEC"); setting_control();
            igSetNextItemWidth(-1);
            igSliderInt("##ui update rate", &usrs->ui_update_rate_ms, 250, 2000,
                        LocalizeText("TEXT_MS_1928B72F"), ImGuiSliderFlags_AlwaysClamp);
            setting_row(); setting_label("TEXT_PERF_GRAPH"); setting_control();
            bool perf_graph = !usrs->hide_perf_graph;
            if (igCheckbox("##perf graph", &perf_graph)) usrs->hide_perf_graph = !perf_graph;
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PERF_GRAPH_HINT"));
            settings_kind_end();
          }
          if (settings_kind(GENERAL_DISPLAY, shown, "TEXT_SETTINGS_KIND_DISPLAY_ZOOM", false)) {
#ifndef __ANDROID__
            setting_row(); setting_label("TEXT_VSYNC_052810DA"); setting_control();
            if (igCheckbox("##vsync", &usrs->vsync)) {
              env->config.vsync = usrs->vsync;
              twindow_request_refresh(env->wnd);
            }
#endif
            setting_row(); setting_label("TEXT_RESOLUTION_SCALE_F3931361"); setting_control();
      bool resolution_changed = igCheckbox(LocalizeLabel("TEXT_AUTO_2208FB18"),
                                           &usrs->resolution_auto);
      igSameLine(0, -1);
      igBeginDisabled(usrs->resolution_auto);
      igSetNextItemWidth(-1);
      float resolution_percent = usrs->resolution_scale * 100.0f;
#ifdef __ANDROID__
      if (usrs->resolution_auto) resolution_percent = ui_viewport_auto_scale() * 100.0f;
#endif
      if (igSliderFloat("##resolution scale", &resolution_percent, 10.0f,
                        200.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) {
        usrs->resolution_scale = resolution_percent / 100.0f;
        resolution_changed = true;
      }
      igEndDisabled();
      if (resolution_changed) ui_viewport_request_resize(env);
            // With Disable Zoom on, the two settings above it have nothing to act on.
            igBeginDisabled(usrs->disable_zoom);
            setting_row(); setting_label("TEXT_SMOOTH_ZOOM_F6E641CA"); setting_control();
            igCheckbox("##smooth zoom", &usrs->smooth_zoom);
            setting_row(); setting_label("TEXT_ZOOM_STEP_99C6C921"); setting_control();
            igSetNextItemWidth(-1);
            igSliderFloat("##zoom step", &usrs->zoom_step, 0.05f, 0.5f, "%.2f",
                          ImGuiSliderFlags_AlwaysClamp);
            igEndDisabled();
            setting_row(); setting_label("TEXT_DISABLE_ZOOM"); setting_control();
            igCheckbox("##disable zoom", &usrs->disable_zoom);
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_DISABLE_ZOOM_HINT"));
            // The map's border in a game.
            setting_row(); setting_label("TEXT_BORDER_COLOR_A55532CE"); setting_control();
            igSetNextItemWidth(-1);
            igColorEdit3("##border color", usrs->bd_color, ImGuiColorEditFlags_None);
            border_color_preview(env,usrs->bd_color);
            setting_row();setting_label("TEXT_MAP_CENTER_CIRCLE");setting_control();
            igCheckbox("##map center circle",&usrs->map_center_enabled);
            if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_MAP_CENTER_HINT"));
            igBeginDisabled(!usrs->map_center_enabled);
            setting_row();setting_label("TEXT_MAP_CENTER_COLOR");setting_control();
            igSetNextItemWidth(-1);igColorEdit4("##map center color",usrs->map_center_color,ImGuiColorEditFlags_AlphaBar);
            setting_row();setting_label("TEXT_MAP_CENTER_RADIUS");setting_control();
            igSetNextItemWidth(-1);igSliderFloat("##map center radius",&usrs->map_center_radius,MAP_CENTER_RADIUS_MIN,MAP_CENTER_RADIUS_MAX,"%.0f",ImGuiSliderFlags_AlwaysClamp);
            if(igIsItemClicked(ImGuiMouseButton_Right))usrs->map_center_radius=MAP_CENTER_RADIUS_DEFAULT;
            if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_MAP_CENTER_RADIUS_HINT"));
            igEndDisabled();

            settings_kind_end();
          }
          if (settings_kind(GENERAL_BACKGROUNDS, shown, "TEXT_SETTINGS_KIND_BACKGROUNDS", false)) {
            setting_row(); setting_label_keyed(!setting_seen("BACKGROUND_EFFECTS_MENU_NETWORK") ? "BACKGROUND_EFFECTS_MENU_NETWORK" : !setting_seen("BACKGROUND_EFFECTS_MENU_SMOKE") ? "BACKGROUND_EFFECTS_MENU_SMOKE" : !setting_seen("BACKGROUND_EFFECTS_MENU_GALAXY") ? "BACKGROUND_EFFECTS_MENU_GALAXY" : setting_seen("BACKGROUND_EFFECTS_MENU_BLOB") ? "BACKGROUND_EFFECTS_MENU" : "BACKGROUND_EFFECTS_MENU_BLOB", LocalizeText("TEXT_MAIN_MENU_BACKGROUND_LABEL")); setting_control();
            background_requested=igButton(LocalizeLabel("TEXT_CHANGE_BACKGROUND"),(ImVec2){-1,0});
            setting_row(); setting_label_keyed(!setting_seen("TEXT_GAME_DEFAULT_BACKGROUND")?"TEXT_GAME_DEFAULT_BACKGROUND":!setting_seen("BACKGROUND_GAME_GALAXY_QUALITY") ? "BACKGROUND_GAME_GALAXY_QUALITY" : !setting_seen("BACKGROUND_GAME_INTERACTIVE_ROW") ? "BACKGROUND_GAME_INTERACTIVE_ROW" : !setting_seen("BACKGROUND_GAME_PROCEDURAL_ROW") ? "BACKGROUND_GAME_PROCEDURAL_ROW" : setting_seen("BACKGROUND_GAME_GALAXY_ROW") ? "BACKGROUND_ANIMATED_GAME" : "BACKGROUND_GAME_GALAXY_ROW", LocalizeText("TEXT_GAME_BACKGROUND_LABEL")); setting_control();
            igPushID_Str("game_background");game_background_requested=igButton(LocalizeLabel("TEXT_CHANGE_BACKGROUND"),(ImVec2){-1,0});igPopID();
            if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_GAME_BACKGROUND_HINT"));
            settings_kind_end();
          }
#ifdef __ANDROID__
          if (shown == GENERAL_MOBILE && settings_kind(GENERAL_MOBILE, shown, "TEXT_SETTINGS_KIND_MOBILE", false)) {
            mobile_refresh_setting(usrs);
            setting_row();setting_label("TEXT_MOBILE_SOCIAL_BUTTON_SCALE");setting_control();igSetNextItemWidth(-1);
            if(igSliderInt("##mobile_social_button_scale",&usrs->mobile_social_button_scale,100,500,"%d%%",ImGuiSliderFlags_AlwaysClamp))
              ui_settings_mark_seen("TEXT_MOBILE_SOCIAL_BUTTON_SCALE");
            if(igIsItemDeactivatedAfterEdit())save_user_settings(usrs);
            setting_row();setting_label_keyed("TOUCH_STEERING",LocalizeText("TEXT_TOUCH_STEERING"));setting_control();igSetNextItemWidth(-1);
            const char* steer[TOUCH_STEERS]={LocalizeText("TEXT_TOUCH_STEER_FLOATING"),LocalizeText("TEXT_TOUCH_STEER_FIXED"),LocalizeText("TEXT_TOUCH_STEER_FINGER")};
            igCombo_Str_arr("##touch_steer",&usrs->touch_steer,steer,TOUCH_STEERS,-1);
            setting_row();setting_label_keyed("TOUCH_SIZE",LocalizeText("TEXT_TOUCH_SIZE"));setting_control();igSetNextItemWidth(-1);
            const char* sizes[3]={LocalizeText("TEXT_TOUCH_SIZE_SMALL"),LocalizeText("TEXT_TOUCH_SIZE_MEDIUM"),LocalizeText("TEXT_TOUCH_SIZE_LARGE")};
            igCombo_Str_arr("##touch_size",&usrs->touch_size,sizes,3,-1);
            setting_row();setting_label_keyed("TOUCH_BOOST",LocalizeText("TEXT_TOUCH_BOOST"));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TOUCH_BOOST_TIP"));setting_control();igSetNextItemWidth(-1);
            const char* boosts[TOUCH_BOOSTS]={LocalizeText("TEXT_TOUCH_BOOST_LEFT"),LocalizeText("TEXT_TOUCH_BOOST_RIGHT"),LocalizeText("TEXT_TOUCH_BOOST_OFF")};
            igCombo_Str_arr("##touch_boost",&usrs->touch_boost,boosts,TOUCH_BOOSTS,-1);
            setting_row();setting_label_keyed("TOUCH_ZOOM",LocalizeText("TEXT_TOUCH_ZOOM"));setting_control();igSetNextItemWidth(-1);
            const char* zooms[TOUCH_ZOOMS]={LocalizeText("TEXT_TOUCH_ZOOM_PINCH"),LocalizeText("TEXT_TOUCH_ZOOM_BUTTONS"),LocalizeText("TEXT_TOUCH_ZOOM_BOTH")};
            igCombo_Str_arr("##touch_zoom",&usrs->touch_zoom,zooms,TOUCH_ZOOMS,-1);
            setting_row();setting_label_keyed("TOUCH_OPACITY",LocalizeText("TEXT_TOUCH_OPACITY"));setting_control();igSetNextItemWidth(-1);
            igSliderInt("##touch_opacity",&usrs->touch_opacity,20,100,"%d%%",ImGuiSliderFlags_AlwaysClamp);
            // Where the joystick and the buttons sit, dragged in a window of their own (pc-port/android_touch.c).
            setting_row();setting_label_keyed(setting_seen("TEXT_SETTINGS_KIND_MOBILE") ? "TOUCH_ZOOM_INDEPENDENT" : "TEXT_TOUCH_PLACE", LocalizeText("TEXT_TOUCH_PLACE"));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TOUCH_PLACE_TIP"));setting_control();
            if(igButton(LocalizeLabel("TEXT_TOUCH_PLACE_OPEN"),(ImVec2){-1,0}))touch_controls_edit_open(env);
            setting_row();
            setting_label("TEXT_TOUCH_BUTTON_SHAPES");
            setting_control();
            bool open_shapes = igButton(LocalizeLabel("TEXT_TOUCH_BUTTON_SHAPES_EDIT"), (ImVec2){-1, 0});
            // The laser and the crosshair per mode. With no mouse to aim they point a little ahead of the snake.
            setting_row();setting_label_keyed("TOUCH_LASER",LocalizeText("TEXT_TOUCH_LASER"));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TOUCH_LASER_TIP"));setting_control();
            int first_mode = 0, mode_count = 2;
            if (portrait) {
              static int mobile_mode = -1;
              if (mobile_mode < 0) mobile_mode = !!usrs->hotkeys[HOTKEY_ASSIST].active;
              const char* modes[] = {LocalizeText(mode_names[0]), LocalizeText(mode_names[1])};
              igSetNextItemWidth(-1);
              igCombo_Str_arr("##mobile_mode", &mobile_mode, modes, 2, -1);
              first_mode = mobile_mode;
              mode_count = 1;
            }
            for (int m = first_mode; m < first_mode + mode_count; m++) {
              if (m != first_mode) igSameLine(0, 16);
              igPushID_Int(m);
              igCheckbox(LocalizeLabel(mode_names[m]), &usrs->touch_laser[m]);
              igPopID();
            }
            setting_row();setting_label_keyed("TOUCH_CROSSHAIR",LocalizeText("TEXT_TOUCH_CROSSHAIR"));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TOUCH_CROSSHAIR_TIP"));setting_control();
            igPushID_Str("mobile_crosshair");
            for (int m = first_mode; m < first_mode + mode_count; m++) {
              if (m != first_mode) igSameLine(0, 16);
              igPushID_Int(m);
              igCheckbox(LocalizeLabel(mode_names[m]), &usrs->modes[m].show_crosshair);
              igPopID();
            }
            igPopID();
            settings_kind_end();
            touch_controls_shape_editor(env, open_shapes);
            touch_controls_editor(env);
          }
#endif
          if (settings_kind(GENERAL_CONTROLS, shown, "TEXT_SETTINGS_KIND_CONTROLS", false)) {
            // How the Clan Signals menu looks (a later addition, its own New bubble), with a live preview. First under
            // Controls (2026-11-23: it sat under the Clan Signals hotkey before, where nobody found it).
            if(general_setting_shown(usrs,"TEXT_SIGNAL_MENU_STYLE")){setting_row();setting_label_keyed("SIGNAL_MENU_STYLE",LocalizeText("TEXT_SIGNAL_MENU_STYLE"));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SIGNAL_MENU_STYLE_TIP"));
            setting_control();igSetNextItemWidth(-1);const char* styles[SIGNAL_MENU_STYLES]={LocalizeText("TEXT_SIGNAL_STYLE_LIST"),LocalizeText("TEXT_SIGNAL_STYLE_WHEEL"),LocalizeText("TEXT_SIGNAL_STYLE_BAR"),LocalizeText("TEXT_SIGNAL_STYLE_CLASSIC")};
            if(igCombo_Str_arr("##signal_menu_style",&usrs->signal_menu_style,styles,SIGNAL_MENU_STYLES,-1))ui_settings_mark_seen("SIGNAL_MENU_STYLE");
            ImVec2 room;igGetContentRegionAvail(&room);ui_social_signal_menu_preview(usrs->signal_menu_style,room.x);}
            setting_row(); setting_label("TEXT_INSTANT_RESTART_A083EDB4"); setting_control();
            igCheckbox("##instant restart", &usrs->instant_restart);
            if (general_setting_shown(usrs, "TEXT_RESTART_WITH_RIGHT_CLICK_7D1B957B")) {
            setting_row(); setting_label("TEXT_RESTART_WITH_RIGHT_CLICK_7D1B957B"); setting_control();
            igCheckbox("##restart rc", &usrs->restart_rc);
            setting_row(); setting_label("TEXT_QUIT_WITH_MIDDLE_CLICK_B861D3A5"); setting_control();
            igCheckbox("##quit mc", &usrs->quit_mc);
            }
            setting_row(); setting_label("TEXT_CURSOR_COLOR"); setting_control();
            igCheckbox("##custom_cursor",&usrs->custom_cursor_color);igSameLine(0,8);igBeginDisabled(!usrs->custom_cursor_color);igSetNextItemWidth(-1);igColorEdit3("##cursor_color",usrs->cursor_color,0);igEndDisabled();
            setting_row(); setting_label("TEXT_CUSTOM_CURSOR"); setting_control();
            igCheckbox("##custom_cursor_enabled",&usrs->use_custom_cursor);igSameLine(0,8);if(igButton(LocalizeLabel("TEXT_CURSOR_SELECT_EDIT"),(ImVec2){-1,0}))cursor_edit_open(usrs);
            if(general_setting_shown(usrs,"TEXT_STEERING_ADJUSTMENT")){setting_row();setting_label("TEXT_STEERING_ADJUSTMENT");setting_control();steering_adjustment_button();}
            setting_row(); setting_label("TEXT_REVERSE_STEERING"); setting_control();
      // Reverse steering options configure the steering pattern.
      // A developer feature: for everyone without it the button is dimmed, and leads to the window that says
      // so and asks the community developers for access.
      {
        bool unlocked = !REVERSE_STEERING_DEV_ONLY || ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_REVERSE_STEERING) == 1;
        // On or off as a whole (on by default); its options and hotkey are greyed out while it is off.
        if (unlocked) {
          igCheckbox("##reverse steering enabled", &usrs->reverse_enabled);
          if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_REVERSE_STEERING_TOOLTIP"));
          igSameLine(0, -1);
        }
        igBeginDisabled(unlocked && !usrs->reverse_enabled);
        if (!unlocked) igPushStyleVar_Float(ImGuiStyleVar_Alpha, igGetStyle()->Alpha * igGetStyle()->DisabledAlpha);
        if (igButton(LocalizeLabel("TEXT_REVERSE_STEERING_OPTIONS"), (ImVec2){-1, 0})) {
          if (unlocked) reverse_steering_requested = true;
          else developer_lock_requested = SOCIAL_DEV_FEATURE_REVERSE_STEERING;
        }
        if (!unlocked) igPopStyleVar(1);
        if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(unlocked ? "TEXT_REVERSE_STEERING_TOOLTIP" : "TEXT_DEVELOPER_FEATURE_TOOLTIP"));
        igEndDisabled();
      }
            settings_kind_end();
          }
          if (settings_kind(GENERAL_ADVANCED, shown, "TEXT_SETTINGS_KIND_ADVANCED", false)) {
            setting_row(); setting_label("TEXT_KILLCAM_TITLE"); setting_control();
            killcam_settings_button(env,-1);
            setting_row();
            // Keyed apart from its text: the danger hints came later, so the bubble is back for them.
            setting_label_keyed("HEAD_MARKER_DANGER",LocalizeText("TEXT_HEAD_MARKER_STYLE"));
            setting_control();
      // The head marker's style, and beside it the window with the Smart style's features.
      {
        ImVec2 room; igGetContentRegionAvail(&room);
        const char* features = LocalizeLabel("TEXT_HEAD_MARKER_FEATURES");
        ImVec2 features_size; igCalcTextSize(&features_size, features, NULL, true, -1);
        float button = features_size.x + style->FramePadding.x * 2;
        igSetNextItemWidth(room.x - button - style->ItemSpacing.x);
        igCombo_Str_arr("##head marker style", &usrs->head_marker_style,
                        (const char*[]){LocalizeText("TEXT_HEAD_MARKER_STYLE_NORMAL"), LocalizeText("TEXT_HEAD_MARKER_STYLE_AUTO"),
                                        LocalizeText("TEXT_HEAD_MARKER_STYLE_SMART")}, HEAD_MARKER_STYLES, -1);
        if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_HEAD_MARKER_STYLE_TOOLTIP"));
        igSameLine(0, -1);
        if (igButton(features, (ImVec2){button, 0})) head_marker_features_requested = true;
        if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_HEAD_MARKER_FEATURES_TOOLTIP"));
      }
            setting_row(); setting_label("TEXT_LASER_COLOR_5DDB3F6E"); setting_control();
            igSetNextItemWidth(-1);
            igColorEdit4("##laser color", usrs->laser_color,
                         ImGuiColorEditFlags_AlphaBar);
            setting_row(); setting_label("TEXT_LASER_THICKNESS_8D3BC7D1"); setting_control();
            igSetNextItemWidth(-1);
            igSliderInt("##laser thickness", &usrs->laser_thickness, 1, 4, LocalizeText("TEXT_PX_1C85793A"),
                        ImGuiSliderFlags_AlwaysClamp);
            setting_row(); setting_label("TEXT_BOT_CIRCLE_AFTER_SCORE_9B42E750"); setting_control();
            igSetNextItemWidth(-1);
            igSliderInt("##circle after", &usrs->bot_follow_circle_score, 1000, 6000, "%d",
                        ImGuiSliderFlags_AlwaysClamp);
            setting_row(); setting_label("TEXT_BOT_RADIUS_MULTIPLIER_B754441A"); setting_control();
            igSetNextItemWidth(-1);
            igSliderInt("##rad mult", &usrs->bot_radius_mult, 10, 40, "%dx",
                        ImGuiSliderFlags_AlwaysClamp);
            setting_row(); setting_label_preview("TEXT_BOT_DETECTION_F21FF454","TEXT_BOT_DETECTION_F21FF454",-1); setting_control();
            igCheckbox("##bot detection", &usrs->bot_detection);
            if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BOT_DETECTION_HINT"));
            setting_row(); setting_label("TEXT_ENTER_BOT_IN_CHAT_2BBB5B31"); setting_control();
            igCheckbox("##enter_bot_chat",&usrs->enter_bot_in_chat);
            settings_kind_end();
          }
          if (shown == GENERAL_ALL || shown == GENERAL_PRESETS) {
            if (shown == GENERAL_ALL) igSeparatorText(LocalizeText("TEXT_SETTINGS_KIND_PRESETS"));
            preset_load_requested = settings_presets_list(&general_preset_delete, &preset_preview_requested,&preset_benchmark_requested);
          }
        } else if (gameplay) {
          // Normal Mode and Assist Mode hold the same settings; each mode's are its own. Gameplay shows both side
          // by side, as the settings used to be, with arrows between them that copy a setting across.
          if (both && igBeginTable("##settings_mode_heads", 5, ImGuiTableFlags_None, (ImVec2){0, 0}, 0)) {
            // Over the columns: the modes' names, and between them arrows that copy every setting shown (asked first).
            settings_columns(true);
            igTableNextRow(ImGuiTableRowFlags_None, 0);
            for (int m = 0; m < 2; m++) {
              // For the tour: each mode's two columns, from its name down to the bottom of the page.
              ImVec2 low, high, room_left, window_at, window_size;
              igTableSetColumnIndex(m * 3 + 1); igGetCursorScreenPos(&high); igGetContentRegionAvail(&room_left);
              igTableSetColumnIndex(m * 3); igGetCursorScreenPos(&low);
              igGetWindowPos(&window_at); igGetWindowSize(&window_size);
              tour_target_rect(m ? "settings.assist" : "settings.normal", (ImVec2){low.x - 4, low.y - 4}, (ImVec2){high.x + room_left.x, window_at.y + window_size.y});
              setting_cell(m * 3);
              igTextColored(mode_text_colors[m], "%s", LocalizeText(mode_names[m]));
            }
            igTableSetColumnIndex(2);
            int from = copy_arrows(LocalizeText("TEXT_SETTINGS_COPY_ALL_RIGHT"), LocalizeText("TEXT_SETTINGS_COPY_ALL_LEFT"));
            if (from >= 0) { copy_requested = true; copy_kind = shown; copy_from = from; setting_mark_seen("SETTINGS_COPY_ARROWS"); }
            // New, until an arrow is used: the bubble just before them.
            if (!setting_seen("SETTINGS_COPY_ARROWS")) {
              ImVec2 low; igGetItemRectMin(&low);
              ui_settings_new_bubble_for(low.x - igGetFrameHeight() * 1.6f - style->ItemSpacing.x - new_bubble_width() - 6, low.y, frame_height, "SETTINGS_COPY_ARROWS");
            }
            igEndTable();
          }
          bool copy_lit = false;
          for (int k = MODE_DISPLAY; k < MODE_KINDS; k++) {
            if (!settings_kind(k, shown, mode_kind_names[k], both)) continue;
            for (int s = 0; s < MODE_SETTINGS; s++) {
              if (mode_setting_kind(s) != k) continue;
              igPushID_Int(s);
              // One mode's label and control; on Gameplay Normal's, the arrows, then Assist's.
              for (int m = both ? 0 : i; m <= (both ? 1 : i); m++) {
                if (m == 0 || !both) setting_row(); else setting_cell(3);
                igPushID_Int(m + 1);
                mode_setting_label(s, m);
                igTableSetColumnIndex(both ? m * 3 + 1 : 1);
                mode_setting_control(usrs, s, m);
                igPopID();
                if (both && m == 0) {
                  igTableSetColumnIndex(2);
                  int from = copy_arrows(LocalizeText("TEXT_SETTINGS_COPY_RIGHT"), LocalizeText("TEXT_SETTINGS_COPY_LEFT"));
                  if (from >= 0) { mode_setting_copy(usrs, s, from); setting_mark_seen("SETTINGS_COPY_ARROWS"); }
                  // The tour lights the first row's pair only.
                  if (!copy_lit) { tour_target_rect("settings.copy", copy_arrows_min, copy_arrows_max); copy_lit = true; }
                }
              }
              igPopID();
            }
            settings_kind_end();
          }
        } else {
    if (igBeginTable("field:value", 2, ImGuiTableFlags_None, (ImVec2){}, 0)) {
      setting_row();setting_label("TEXT_CONFIGURE_GAME_ACTIONS");setting_control();if(igButton(LocalizeLabel("TEXT_GAME_ACTIONS_CONFIGURE"),(ImVec2){-1,0}))game_actions_begin(usrs);
      interaction_hotkey_row(usrs);
      for (int i = 0; i < NUM_HOTKEYS; i++) {
        hotkey* hk = usrs->hotkeys + i;
        setting_row();
        {char key[32];snprintf(key,sizeof(key),"HOTKEY_%d",i);setting_label_keyed(i==HOTKEY_HUD?"HUD_VISIBILITY_CYCLE":i==HOTKEY_BIG_FOOD?"INCOGNITO_FOOD_CYCLE":key,LocalizeLegacyText(hk->description));}
        setting_control();
        igPushID_Int(i);
        igSetNextItemWidth(frame_height * 2);
        int fixed_mode=(i==HOTKEY_RESTART||i==HOTKEY_QUIT||i==HOTKEY_HUD)?1:0;
        hotkey_keyboard(usrs,"##hotkey_keyboard",hk,LocalizeLegacyText(hk->description),fixed_mode);
        igSameLine(0, -1);
        ImVec2 rest;
        igGetContentRegionAvail(&rest);
        igSetNextItemWidth(rest.x - style->ItemInnerSpacing.x);
        hotkey_mode_control("##hotkey mode",hk,fixed_mode);
        igPopID();
      }
      setting_row();
      setting_label("TEXT_HEAD_MARKER_1C233112");
      igTableSetColumnIndex(1);
      hotkey* marker_hotkey = &usrs->head_marker_hotkey;
      igPushID_Str("head_marker_hotkey");
      igSetNextItemWidth(frame_height * 2);
      hotkey_keyboard(usrs,"##marker_keyboard",marker_hotkey,LocalizeText("TEXT_HEAD_MARKER_1C233112"),0);
      igSameLine(0, -1);
      ImVec2 marker_rest; igGetContentRegionAvail(&marker_rest);
      igSetNextItemWidth(marker_rest.x - style->ItemInnerSpacing.x);
      hotkey_mode_control("##mode",marker_hotkey,0);
      igPopID();
      setting_row();setting_label("TEXT_CHATS_EF5B4049");igTableSetColumnIndex(1);igSetNextItemWidth(frame_height*2);
      hotkey_keyboard(usrs,"##chat_keyboard",&usrs->chat_hotkey,LocalizeText("TEXT_CHATS_EF5B4049"),1);
      // Always a toggle: the same greyed-out dropdown as Restart and Quit.
      {igSameLine(0,-1);ImVec2 chat_rest;igGetContentRegionAvail(&chat_rest);igSetNextItemWidth(chat_rest.x-style->ItemInnerSpacing.x);
        hotkey_mode_control("##chat_mode",&usrs->chat_hotkey,1);}
      // Save That, Hide UI, Clan Signals, Clone Skin and Recording (the last two for VIP members): each its key, and always a toggle or a press.
      {enum{EXTRA=4};hotkey* extra[EXTRA]={&usrs->save_that_hotkey,&usrs->team_menu_hotkey,&usrs->clone_skin_hotkey,&usrs->record_hotkey};
        const char* names[EXTRA]={"TEXT_HOTKEY_SAVE_THAT","TEXT_HOTKEY_CLAN_SIGNALS","TEXT_HOTKEY_CLONE_SKIN","TEXT_HOTKEY_RECORDING"};
        for(int e=0;e<EXTRA;e++){
          igPushID_Int(1000+e);setting_row();setting_label(names[e]);
          // Clone Skin and Recording are VIP settings: the VIP diamond sits beside their labels.
          if(e>=2){bool hovered=igIsItemHovered(0);float gem=igGetFontSize()*.85f;igSameLine(0,6);ImVec2 at;igGetCursorScreenPos(&at);ui_social_vip_icon(at.x,at.y+(igGetFrameHeight()-gem)*.5f,gem,1);igDummy((ImVec2){gem,gem});
            if(hovered||igIsItemHovered(0))igSetTooltip("%s",LocalizeText(e==2?"TEXT_HOTKEY_CLONE_SKIN_HINT":"TEXT_HOTKEY_RECORDING_HINT"));}
          // Save That is for verified accounts.
          else if(e==0&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_HOTKEY_SAVE_THAT_HINT"));
          igTableSetColumnIndex(1);igSetNextItemWidth(frame_height*2);
          hotkey_keyboard(usrs,"##extra_keyboard",extra[e],LocalizeText(names[e]),2);
          igSameLine(0,-1);ImVec2 rest;igGetContentRegionAvail(&rest);igSetNextItemWidth(rest.x-style->ItemInnerSpacing.x);
          hotkey_mode_control("##mode",extra[e],2);
          igPopID();
}}
      setting_row();setting_label("TEXT_HOTKEY_REVERSE_STEERING");
      bool reverse_unlocked=!REVERSE_STEERING_DEV_ONLY||ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_REVERSE_STEERING)==1;
      if(!reverse_unlocked&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DEVELOPER_FEATURE_TOOLTIP"));
      setting_control();igBeginDisabled(!reverse_unlocked||!usrs->reverse_enabled);
      hotkey_keyboard(usrs,"##reverse_keyboard",&usrs->reverse_steering_hotkey,LocalizeText("TEXT_HOTKEY_REVERSE_STEERING"),0);
      igSameLine(0,-1);ImVec2 reverse_rest;igGetContentRegionAvail(&reverse_rest);
      igSetNextItemWidth(fmaxf(50,reverse_rest.x-(reverse_unlocked?0:igGetFrameHeight()*1.4f)-style->ItemInnerSpacing.x));
      hotkey_mode_control("##reverse_mode",&usrs->reverse_steering_hotkey,0);
      igEndDisabled();
      if(!reverse_unlocked){igSameLine(0,4);if(igButton("?##reverse_access",(ImVec2){igGetFrameHeight(),0}))developer_lock_requested=SOCIAL_DEV_FEATURE_REVERSE_STEERING;if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DEVELOPER_FEATURE_TOOLTIP"));}

      igEndTable();
    }
        }
        igEndTable();
      }
      new_settings_hint();
    }
    igEndChild();
    igPopID();
  }
  igEndChild();

    // A font was picked: a sample of it, and the choice to use it. It is loaded when the client starts,
    // so using it takes a restart, now or whenever the player next starts the client.
    if(font_restart_requested){font_restart_requested=false;igOpenPopup_Str("##font_confirm",0);}
    {ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
     igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
     if(igBeginPopupModal("##font_confirm",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove)){
       // The sample is written in the picked font itself; asked for every frame, it stays loaded while this is open.
       struct ImFont* sample=font_picked_index>=0?imgui_font_preview(font_picked_index):NULL;
       bool own=font_picked_index<0,unavailable=!own&&imgui_font_preview_unavailable(font_picked_index),loading=!own&&!sample&&!unavailable;
       float size=igGetFontSize();
       igTextColored((ImVec4){.6f,.8f,1,1},"%s",own?LocalizeText("TEXT_UI_FONT_DEFAULT"):font_picked);
       igSeparator();
       if(loading)igTextDisabled("%s",LocalizeText("TEXT_UI_FONT_LOADING"));
       else{
         if(sample)igPushFont(sample,size*1.5f);else igPushFont(usr->imgui_data.regular_font[usrs->ui_font_size],size*1.5f);
         igTextUnformatted(own||sample?(own?LocalizeText("TEXT_UI_FONT_DEFAULT"):font_picked):LocalizeText("TEXT_UI_FONT_DEFAULT"),NULL);
         igPopFont();
         if(sample)igPushFont(sample,size);
         igTextUnformatted(LocalizeText("TEXT_UI_FONT_SAMPLE"),NULL);
         igTextUnformatted("ABCDEFGHIJKLMNOPQRSTUVWXYZ\nabcdefghijklmnopqrstuvwxyz\n0123456789  .,:;!?  #1  12,345  @player  [TAG]",NULL);
         if(sample)igPopFont();
         if(unavailable)igTextColored((ImVec4){1,.45f,.4f,1},"%s",LocalizeText("TEXT_UI_FONT_NO_SAMPLE"));
       }
       igSeparator();
       if(!own)igTextColored((ImVec4){1,.7f,.3f,1},"%s",LocalizeText("TEXT_UI_FONT_WARNING"));
       igBeginDisabled(loading);
       if(igButton(LocalizeLabel("TEXT_UI_FONT_RESTART_NOW"),(ImVec2){0,0})){imgui_set_font_choice(font_picked);igCloseCurrentPopup();if(imgui_font_choice_pending()){save_user_settings(usrs);launcher_request_restart();env->config.running=false;}}
       igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_UI_FONT_RESTART_LATER"),(ImVec2){0,0})){imgui_set_font_choice(font_picked);igCloseCurrentPopup();}
       igEndDisabled();
       igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_UI_FONT_CANCEL"),(ImVec2){0,0}))igCloseCurrentPopup();
       igEndPopup();}
     igPopStyleVar(2);}
    food_shape_editor_popup();
    if (food_colors_requested) {
      food_colors_mode = food_colors_requested - 1; food_colors_requested = 0;
      igOpenPopup_Str("##food_colors", 0);
    }
    { ImVec2 middle; ImGuiViewport_GetCenter(&middle, igGetMainViewport());
      igSetNextWindowPos(middle, ImGuiCond_Appearing, (ImVec2){.5f,.5f});
      igSetNextWindowSizeConstraints((ImVec2){420,0}, (ImVec2){igGetMainViewport()->Size.x - 24, igGetMainViewport()->Size.y - 24}, NULL, NULL);
      if (ui_glow_popup_begin("##food_colors", ImGuiWindowFlags_NoTitleBar)) {
        food_color_range* range = &usrs->food_colors[food_colors_mode];


        //ui_glow_popup_text(LocalizeText("TEXT_FOOD_COLOR_RANGE"), (ImVec4){.6f,.85f,1,1});
        //igTextDisabled("%s", LocalizeText(food_colors_mode ? "TEXT_ASSIST_MODE_17D28E7B" : "TEXT_NORMAL_MODE_52BF5F8F"));
        //

        // custom

        // top label
ImGuiStyle* style = igGetStyle();
igPushFont(NULL, style->FontSizeBase * 1.25f);

ui_glow_popup_text(
    LocalizeText("TEXT_FOOD_COLOR_RANGE"),
    (ImVec4){.6f, .85f, 1, 1}
);

igPopFont();

        // bottom label [assist|normal]

       const char* mode_text = LocalizeText(food_colors_mode
    ? "TEXT_ASSIST_MODE_17D28E7B"
    : "TEXT_NORMAL_MODE_52BF5F8F");

// Calculate text size and available width
ImVec2 text_size;
ImVec2 available;
igCalcTextSize(&text_size, mode_text, NULL, false, 0.0f);
igGetContentRegionAvail(&available);

// Center horizontally
igSetCursorPosX(igGetCursorPosX() + fmaxf(0.0f, (available.x - text_size.x) * 0.5f));

// ASSIST = Orange, NORMAL = Green
ImVec4 mode_color = food_colors_mode
    ? (ImVec4){1.0f, 0.55f, 0.0f, 1.0f}
    : (ImVec4){0.2f, 0.85f, 0.3f, 1.0f};

igTextColored(mode_color, "%s", mode_text);

        // CUSTOM END

        igPushTextWrapPos(igGetCursorPosX() + 390);
        igTextWrapped("%s", LocalizeText("TEXT_FOOD_COLOR_ABOUT"));
        igPopTextWrapPos();
        igCheckbox(LocalizeLabel("TEXT_FOOD_COLOR_RANDOM"), &range->random);
        igSeparator();
        ui_social_begin_child("##color_list", (ImVec2){0, fminf(320, igGetMainViewport()->Size.y * .35f)}, 0, 0);
        int remove_color = -1;
        for (int color = 0; color < range->count; color++) {
          igPushID_Int(color);
          ImVec2 room; igGetContentRegionAvail(&room);
          igSetNextItemWidth(fmaxf(100, room.x - igGetFrameHeight() * 2.2f));
          igColorEdit3("##color", range->colors[color], ImGuiColorEditFlags_NoLabel);
          igSameLine(0,-1);
          igBeginDisabled(range->count <= 1);
          bool remove = ui_social_icon_button("##remove",0xe9ac,(ImVec2){igGetFrameHeight(),igGetFrameHeight()});
          igEndDisabled();
          if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_DELETE_E2D0A549"));
          igPopID();
          if (remove) remove_color = color;
        }
        igEndChild();
        if (remove_color >= 0) {
          memmove(range->colors[remove_color], range->colors[remove_color + 1], (size_t)(range->count - remove_color - 1) * sizeof(range->colors[0]));
          range->count--;
        }
        igBeginDisabled(range->count >= FOOD_COLOR_LIMIT);
        if (igButton(LocalizeLabel("TEXT_FOOD_COLOR_ADD"), (ImVec2){-1,0})) {
          memcpy(range->colors[range->count], range->colors[range->count - 1], sizeof(range->colors[0])); range->count++;
        }
        igEndDisabled();
        if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){-1,0})) igCloseCurrentPopup();
        ui_dismiss_popup_outside(); ui_glow_popup_end();
      }
    }
    if(!settings_benchmark_active())setting_preview_window(env);
    // Snake Limbs and Gore, of the mode whose button was clicked. Both are seen best in their previews
    // (a click on their names) and in a game.
    if(limbs_requested){limbs_mode=limbs_requested-1;limbs_requested=0;igOpenPopup_Str("##snake_limbs",0);}
    if(gore_requested){gore_mode=gore_requested-1;gore_requested=0;igOpenPopup_Str("##gore",0);}
    for(int fun=0;fun<2;fun++){
     ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){572,0},ImGuiCond_Always);
     igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
     if(igBeginPopupModal(fun?"##gore":"##snake_limbs",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize)){
       int m=fun?gore_mode:limbs_mode;
       igTextColored((ImVec4){.6f,.8f,1,1},"%s - %s",LocalizeText(fun?"TEXT_GORE":"TEXT_SNAKE_LIMBS"),LocalizeText(m?"TEXT_REVERSE_STEERING_ASSIST":"TEXT_REVERSE_STEERING_NORMAL"));
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(fun?"TEXT_GORE_ABOUT":"TEXT_SNAKE_LIMBS_ABOUT"));igPopTextWrapPos();
       igSeparator();
       // The sliders start past the widest label, whatever the language.
       static const char* const limb_labels[]={"TEXT_SNAKE_LIMBS_STYLE","TEXT_SNAKE_LIMBS_PAIRS","TEXT_SNAKE_LIMBS_SPACING","TEXT_SNAKE_LIMBS_SIZE","TEXT_SNAKE_LIMBS_SPEED"};
       static const char* const gore_labels[]={"TEXT_GORE_FADE"};
       float column=0;for(int k=0;k<(fun?1:5);k++){ImVec2 label;igCalcTextSize(&label,LocalizeText(fun?gore_labels[k]:limb_labels[k]),NULL,false,-1);column=fmaxf(column,label.x);}
       column+=igGetStyle()->WindowPadding.x+16;
       if(!fun){
         igCheckbox(LocalizeLabel("TEXT_SNAKE_LIMBS_SHOW"),&usrs->limbs[m]);
         igBeginDisabled(!usrs->limbs[m]);
         igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_LIMBS_STYLE"),NULL);igSameLine(column,-1);igSetNextItemWidth(-1);
         igCombo_Str_arr("##limb style",&usrs->limb_style[m],(const char*[]){LocalizeText("TEXT_LIMBS_FEET"),LocalizeText("TEXT_LIMBS_LEGS"),LocalizeText("TEXT_LIMBS_ANT"),LocalizeText("TEXT_LIMBS_WHEELS"),LocalizeText("TEXT_LIMBS_CRAB")},LIMB_STYLES,-1);
         igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_LIMBS_PAIRS"),NULL);igSameLine(column,-1);igSetNextItemWidth(-1);
         igSliderInt("##limb pairs",&usrs->limb_pairs[m],1,100,"%d",ImGuiSliderFlags_AlwaysClamp);
         if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SNAKE_LIMBS_PAIRS_HINT"));
         igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_LIMBS_SPACING"),NULL);igSameLine(column,-1);igSetNextItemWidth(-1);
         igSliderFloat("##limb spacing",&usrs->limb_spacing[m],1,20,"%.1f",ImGuiSliderFlags_AlwaysClamp);
         if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SNAKE_LIMBS_SPACING_HINT"));
         igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_LIMBS_SIZE"),NULL);igSameLine(column,-1);igSetNextItemWidth(-1);
         igSliderFloat("##limb size",&usrs->limb_size[m],.4f,2.5f,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
         igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_LIMBS_SPEED"),NULL);igSameLine(column,-1);igSetNextItemWidth(-1);
         igSliderFloat("##limb speed",&usrs->limb_speed[m],.2f,4,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
         igEndDisabled();
       }else{
         igCheckbox(LocalizeLabel("TEXT_GORE_SHOW"),&usrs->gore[m]);
         igBeginDisabled(!usrs->gore[m]);
         igCheckbox(LocalizeLabel("TEXT_GORE_SPLATTER"),&usrs->gore_splatter[m]);
         if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_GORE_SPLATTER_HINT"));
         igCheckbox(LocalizeLabel("TEXT_GORE_DECALS"),&usrs->gore_decals[m]);
         if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_GORE_DECALS_HINT"));
         igCheckbox(LocalizeLabel("TEXT_GORE_SKELETONS"),&usrs->gore_skeletons[m]);
         if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_GORE_SKELETONS_HINT"));
         igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_GORE_FADE"),NULL);igSameLine(column,-1);igSetNextItemWidth(-1);
         igSliderFloat("##gore fade",&usrs->gore_fade[m],2,120,LocalizeText("TEXT_GORE_FADE_VALUE"),ImGuiSliderFlags_AlwaysClamp);
         if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_GORE_FADE_HINT"));
         igEndDisabled();
       }
       // The game itself in small, with these settings: it follows the sliders as they move.
       igSeparatorText(LocalizeText("TEXT_SETTING_PREVIEW"));
       {ImVec2 room;igGetContentRegionAvail(&room);setting_preview_embed(env,fun?"TEXT_GORE":"TEXT_SNAKE_LIMBS",m,floorf(room.x),260);}
       igSeparator();
       if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
       igEndPopup();}
     igPopStyleVar(2);}
    // The snake's emotions, of the mode whose button was clicked.
    if(emotions_requested){emotions_mode=emotions_requested-1;emotions_requested=0;igOpenPopup_Str("##snake_emotions",0);}
    {ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){572,0},ImGuiCond_Always);
     igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
     if(igBeginPopupModal("##snake_emotions",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize)){
       igTextColored((ImVec4){.6f,.8f,1,1},"%s - %s",LocalizeText("TEXT_SNAKE_EMOTIONS"),LocalizeText(emotions_mode?"TEXT_REVERSE_STEERING_ASSIST":"TEXT_REVERSE_STEERING_NORMAL"));
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_SNAKE_EMOTIONS_ABOUT"));igPopTextWrapPos();
       igSeparator();
       emotions_preview(usrs->emotion_mask[emotions_mode],usrs->brow_forward[emotions_mode],usrs->brow_thickness[emotions_mode],usrs->emotions[emotions_mode]);
       igCheckbox(LocalizeLabel("TEXT_SNAKE_EMOTIONS_SHOW"),&usrs->emotions[emotions_mode]);
       igBeginDisabled(!usrs->emotions[emotions_mode]);
       // The second column starts past the widest name, whatever the language.
       float emotion_column=0;for(int e=0;e<EMOTIONS;e++){ImVec2 name;igCalcTextSize(&name,LocalizeText(emotion_names[e]),NULL,true,-1);emotion_column=fmaxf(emotion_column,name.x);}
       emotion_column+=igGetFrameHeight()+igGetStyle()->ItemInnerSpacing.x+24;
       static const char* const when[EMOTIONS]={"TEXT_EMOTION_HAPPY_WHEN","TEXT_EMOTION_ANGRY_WHEN","TEXT_EMOTION_SCARED_WHEN","TEXT_EMOTION_SAD_WHEN","TEXT_EMOTION_SMUG_WHEN","TEXT_EMOTION_PROUD_WHEN","TEXT_EMOTION_DETERMINED_WHEN"};
       for(int e=0;e<EMOTIONS;e++){
         // What only the player's own snake shows, under its own heading.
         if(e==EMOTIONS_EVERYONE)igSeparatorText(LocalizeText("TEXT_EMOTIONS_OWN_SNAKE"));
         bool on=(usrs->emotion_mask[emotions_mode]&1<<e)!=0;igPushID_Int(e);
         if(igCheckbox(LocalizeLabel(emotion_names[e]),&on))usrs->emotion_mask[emotions_mode]^=1<<e;
         igPopID();igSameLine(emotion_column,-1);igTextDisabled("%s",LocalizeText(when[e]));
       }
       // The eyebrows themselves: where they sit and how thick they are. Right click for the usual.
       igSeparatorText(LocalizeText("TEXT_EMOTIONS_BROWS"));
       igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_MOUTH_FORWARD"),NULL);igSameLine(emotion_column,-1);igSetNextItemWidth(-1);
       igSliderFloat("##brow forward",&usrs->brow_forward[emotions_mode],-8,8,"%+.1f",ImGuiSliderFlags_AlwaysClamp);
       if(igIsItemClicked(ImGuiMouseButton_Right))usrs->brow_forward[emotions_mode]=0;
       igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_FOOD_SHAPE_THICKNESS"),NULL);igSameLine(emotion_column,-1);igSetNextItemWidth(-1);
       igSliderFloat("##brow thickness",&usrs->brow_thickness[emotions_mode],.4f,2.5f,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
       if(igIsItemClicked(ImGuiMouseButton_Right))usrs->brow_thickness[emotions_mode]=1;
       igEndDisabled();
       igSeparator();
       if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
       igEndPopup();}
     igPopStyleVar(2);}
    // The snake's mouth, of the mode whose button was clicked.
    if(mouth_requested){mouth_mode=mouth_requested-1;mouth_requested=0;igOpenPopup_Str("##snake_mouth",0);}
    {ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){572,0},ImGuiCond_Always);
     igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
     if(igBeginPopupModal("##snake_mouth",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize)){
       igTextColored((ImVec4){.6f,.8f,1,1},"%s - %s",LocalizeText("TEXT_SNAKE_MOUTH"),LocalizeText(mouth_mode?"TEXT_REVERSE_STEERING_ASSIST":"TEXT_REVERSE_STEERING_NORMAL"));
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_SNAKE_MOUTH_ABOUT"));igPopTextWrapPos();
       igSeparator();
       mouth_preview(usrs->mouth_shape[mouth_mode],usrs->mouth_chew_speed[mouth_mode],usrs->mouth_scale[mouth_mode],usrs->mouth_forward[mouth_mode],usrs->mouth_sideways[mouth_mode],usrs->mouth[mouth_mode]);
       igCheckbox(LocalizeLabel("TEXT_SNAKE_MOUTH_SHOW"),&usrs->mouth[mouth_mode]);
       // The sliders start past the widest label, whatever the language.
       float mouth_column=0;{static const char* const labels[]={"TEXT_SNAKE_MOUTH_SHAPE","TEXT_SNAKE_MOUTH_CHEW","TEXT_SNAKE_MOUTH_SCALE","TEXT_SNAKE_MOUTH_FORWARD","TEXT_SNAKE_MOUTH_SIDEWAYS"};
         for(int k=0;k<5;k++){ImVec2 label;igCalcTextSize(&label,LocalizeText(labels[k]),NULL,false,-1);mouth_column=fmaxf(mouth_column,label.x);}
         mouth_column+=igGetStyle()->WindowPadding.x+16;}
       igBeginDisabled(!usrs->mouth[mouth_mode]);
       igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_MOUTH_SHAPE"),NULL);igSameLine(mouth_column,-1);igSetNextItemWidth(-1);
       igCombo_Str_arr("##mouth shape",&usrs->mouth_shape[mouth_mode],(const char*[]){LocalizeText("TEXT_SNAKE_MOUTH_SMILE"),LocalizeText("TEXT_SNAKE_MOUTH_GAP"),LocalizeText("TEXT_SNAKE_MOUTH_RAZOR"),LocalizeText("TEXT_SNAKE_MOUTH_FANGS")},MOUTH_SHAPES,-1);
       igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_MOUTH_CHEW"),NULL);igSameLine(mouth_column,-1);igSetNextItemWidth(-1);
       igSliderFloat("##mouth chew",&usrs->mouth_chew_speed[mouth_mode],.25f,3,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
       if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SNAKE_MOUTH_CHEW_HINT"));
       igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_MOUTH_SCALE"),NULL);igSameLine(mouth_column,-1);igSetNextItemWidth(-1);
       igSliderFloat("##mouth scale",&usrs->mouth_scale[mouth_mode],.5f,1.75f,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
       // Where it sits: right click a slider to put it back in the middle.
       igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_MOUTH_FORWARD"),NULL);igSameLine(mouth_column,-1);igSetNextItemWidth(-1);
       igSliderFloat("##mouth forward",&usrs->mouth_forward[mouth_mode],-8,8,"%+.1f",ImGuiSliderFlags_AlwaysClamp);
       if(igIsItemClicked(ImGuiMouseButton_Right))usrs->mouth_forward[mouth_mode]=1.6f;
       if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SNAKE_MOUTH_OFFSET_HINT"));
       igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_SNAKE_MOUTH_SIDEWAYS"),NULL);igSameLine(mouth_column,-1);igSetNextItemWidth(-1);
       igSliderFloat("##mouth sideways",&usrs->mouth_sideways[mouth_mode],-8,8,"%+.1f",ImGuiSliderFlags_AlwaysClamp);
       if(igIsItemClicked(ImGuiMouseButton_Right))usrs->mouth_sideways[mouth_mode]=0;
       if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SNAKE_MOUTH_OFFSET_HINT"));
       igEndDisabled();
       igSeparator();
       if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
       igEndPopup();}
     igPopStyleVar(2);}
    // The lock of a developer feature: what it is, and the request for access to this one.
    if(developer_lock_requested){developer_lock_feature=developer_lock_requested;developer_lock_requested=0;igOpenPopup_Str("##developer_feature",0);}
    {ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){440,0},ImGuiCond_Always);
     igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
     if(igBeginPopupModal("##developer_feature",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize)){
       int state=ui_social_dev_feature_state(developer_lock_feature);bool waiting=ui_social_dev_feature_requested(developer_lock_feature);
       igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText("TEXT_DEVELOPER_FEATURE"));
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(state==1?"TEXT_DEVELOPER_FEATURE_GIVEN":state<0?"TEXT_DEVELOPER_FEATURE_SIGN_IN":waiting?"TEXT_DEVELOPER_FEATURE_WAITING":"TEXT_DEVELOPER_FEATURE_ABOUT"));igPopTextWrapPos();
       igSeparator();
       igBeginDisabled(state!=0||waiting);
       if(igButton(LocalizeLabel(waiting?"TEXT_ACCESS_REQUESTED":"TEXT_REQUEST_ACCESS"),(ImVec2){0,0}))ui_social_request_dev_feature(developer_lock_feature);
       igEndDisabled();
       igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
       igEndPopup();}
     igPopStyleVar(2);}
    steering_adjustment_page(usrs);
    // Reverse steering pattern options.
    if(reverse_steering_requested){reverse_steering_requested=false;igOpenPopup_Str("##reverse_steering",0);}
    {ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){520,0},ImGuiCond_Always);
     igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
     if(igBeginPopupModal("##reverse_steering",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize)){
       igTextColored((ImVec4){.6f,.8f,1,1},"%s",LocalizeText("TEXT_REVERSE_STEERING"));
       igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_STEERING_ABOUT"));igPopTextWrapPos();
       igSeparator();
       // The pattern, and under it that pattern's own options.
       igTextUnformatted(LocalizeText("TEXT_REVERSE_PATTERN"),NULL);igSetNextItemWidth(-1);
       igCombo_Str_arr("##reverse pattern",&usrs->reverse_pattern,(const char*[]){LocalizeText("TEXT_REVERSE_PATTERN_SIDES"),LocalizeText("TEXT_REVERSE_PATTERN_SPIN")},2,-1);
       float told_a_second;
       if(usrs->reverse_pattern==REVERSE_SPIN){
         igTextUnformatted(LocalizeText("TEXT_REVERSE_SPIN_TIME"),NULL);igSetNextItemWidth(-1);
         igSliderInt("##reverse spin time",&usrs->reverse_spin_ms,60,2000,LocalizeText("TEXT_REVERSE_INTERVAL_VALUE"),ImGuiSliderFlags_AlwaysClamp);
         igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_SPIN_TIME_ABOUT"));igPopTextWrapPos();
         igTextUnformatted(LocalizeText("TEXT_REVERSE_SPIN_STEPS"),NULL);igSetNextItemWidth(-1);
         igSliderInt("##reverse spin steps",&usrs->reverse_spin_steps,3,16,"%d",ImGuiSliderFlags_AlwaysClamp);
         igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_SPIN_STEPS_ABOUT"));igPopTextWrapPos();
         igTextUnformatted(LocalizeText("TEXT_REVERSE_SPIN_DIRECTION"),NULL);igSetNextItemWidth(-1);
         igCombo_Str_arr("##reverse spin direction",&usrs->reverse_spin_direction,(const char*[]){LocalizeText("TEXT_REVERSE_SPIN_ALTERNATE"),LocalizeText("TEXT_REVERSE_SPIN_CLOCKWISE"),LocalizeText("TEXT_REVERSE_SPIN_COUNTER")},3,-1);
         igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_SPIN_DIRECTION_ABOUT"));igPopTextWrapPos();
         igTextUnformatted(LocalizeText("TEXT_REVERSE_ENGAGE"),NULL);igSetNextItemWidth(-1);
         igSliderFloat("##reverse engage",&usrs->reverse_engage_angle,2,85,LocalizeText("TEXT_REVERSE_DEGREES"),ImGuiSliderFlags_AlwaysClamp);
         igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_ENGAGE_SPIN_ABOUT"));igPopTextWrapPos();
         told_a_second=usrs->reverse_spin_steps*1000.0f/usrs->reverse_spin_ms;
       }else{
         igTextUnformatted(LocalizeText("TEXT_REVERSE_INTERVAL"),NULL);igSetNextItemWidth(-1);
         igSliderInt("##reverse interval",&usrs->reverse_interval_ms,0,500,LocalizeText("TEXT_REVERSE_INTERVAL_VALUE"),ImGuiSliderFlags_AlwaysClamp);
         igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_INTERVAL_ABOUT"));igPopTextWrapPos();
         igTextUnformatted(LocalizeText("TEXT_REVERSE_BEHIND"),NULL);igSetNextItemWidth(-1);
         igSliderFloat("##reverse behind",&usrs->reverse_behind_angle,5,85,LocalizeText("TEXT_REVERSE_DEGREES"),ImGuiSliderFlags_AlwaysClamp);
         igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_BEHIND_ABOUT"));igPopTextWrapPos();
         if(usrs->reverse_engage_angle>usrs->reverse_behind_angle)usrs->reverse_engage_angle=usrs->reverse_behind_angle;
         igTextUnformatted(LocalizeText("TEXT_REVERSE_ENGAGE"),NULL);igSetNextItemWidth(-1);
         igSliderFloat("##reverse engage",&usrs->reverse_engage_angle,2,usrs->reverse_behind_angle,LocalizeText("TEXT_REVERSE_DEGREES"),ImGuiSliderFlags_AlwaysClamp);
         igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_REVERSE_ENGAGE_ABOUT"));igPopTextWrapPos();
         told_a_second=1000.0f/fmaxf(usrs->reverse_interval_ms,1000.0f/fmaxf(igGetIO_Nil()->Framerate,1));
       }
       // What it asks of the server: an ordinary client tells a direction 20 times a second at most.
       igTextColored(told_a_second>20.5f?(ImVec4){1,.6f,.25f,1}:(ImVec4){.5f,.9f,.55f,1},LocalizeText(told_a_second>20.5f?"TEXT_REVERSE_RATE_HIGH":"TEXT_REVERSE_RATE"),(int)(told_a_second+.5f));
       igSeparator();
       if(igButton(LocalizeLabel("TEXT_REVERSE_DEFAULTS"),(ImVec2){0,0})){
         bool enabled=usrs->reverse_enabled;
         int pattern=usrs->reverse_pattern;
         user_settings_reverse_steering_default(usrs);
         usrs->reverse_enabled=enabled;
         usrs->reverse_pattern=pattern;
       }
       igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))igCloseCurrentPopup();
       igEndPopup();}
     igPopStyleVar(2);}
    head_marker_features_popup(usrs);
    if(background_requested)igOpenPopup_Str("##menu_background",0);
    background_popup("##menu_background",LocalizeText("TEXT_MAIN_MENU_BACKGROUND_LABEL"),"app/res/user/menu-background.image",usrs->menu_background,&usrs->custom_menu_background,&usrs->menu_background_image,&usrs->menu_background_revision,NULL,NULL,(float)ctx->size[0]/fmaxf(1,(float)ctx->size[1]),&usrs->menu_fx,&usrs->menu_blob,&usrs->menu_galaxy,&usrs->menu_smoke,NULL);
    cursor_editor_popup(env);
    photo_env=env;
    if(game_background_requested)igOpenPopup_Str("##game_background",0);
    background_popup("##game_background",LocalizeText("TEXT_GAME_BACKGROUND_LABEL"),"app/res/user/game-background.image",usrs->game_background,&usrs->custom_game_background,&usrs->game_background_image,&usrs->game_background_revision,&usrs->game_background_scale,usrs->modes[0].show_background?NULL:LocalizeText("TEXT_GAME_BACKGROUND_HIDDEN"),0,NULL,NULL,NULL,NULL,&usrs->game_galaxy);
    // Copy from: what is copied, from which mode into which, asked once.
    if(copy_requested){copy_requested=false;igOpenPopup_Str("###settings_copy",0);}
    {ImGuiViewport* viewport=igGetMainViewport();ImVec2 middle={viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f};
     igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
     char copy_title[160];snprintf(copy_title,sizeof(copy_title),"%s###settings_copy",LocalizeText(copy_from?"TEXT_SETTINGS_COPY_FROM_ASSIST":"TEXT_SETTINGS_COPY_FROM_NORMAL"));
     if(ui_glow_popup_begin(copy_title,0)){
       const char* from=LocalizeText(mode_names[copy_from]),*into=LocalizeText(mode_names[!copy_from]);
       char question[256];
       if(copy_kind==MODE_ALL)snprintf(question,sizeof(question),LocalizeText("TEXT_SETTINGS_COPY_ASK_ALL"),from,into);
       else snprintf(question,sizeof(question),LocalizeText("TEXT_SETTINGS_COPY_ASK"),LocalizeText(mode_kind_names[copy_kind]),from,into);
       ui_glow_popup_text(question,(ImVec4){1,1,1,1});
       ui_glow_popup_text(LocalizeText("TEXT_SETTINGS_COPY_REPLACES"),(ImVec4){1,.72f,.3f,1});
       int answer=ui_glow_popup_buttons(GLOW_KEY("TEXT_SETTINGS_COPY"),1,true,GLOW_KEY("TEXT_CANCEL_19766ED6"));
       if(answer==1){
         copy_mode_settings(usrs,copy_kind,copy_from);
         char copied[160];snprintf(copied,sizeof(copied),LocalizeText("TEXT_SETTINGS_COPIED"),from);
         ui_social_notify(copied,false);
       }
       if(answer)igCloseCurrentPopup();
       ui_dismiss_popup_outside();
       ui_glow_popup_end();
     }}

  // Friends and Rivals: the bottom left buttons, each opening its list (name_list_popup).
  static name_list_draft friends_draft, rivals_draft;
  igSetCursorPosX(style->WindowPadding.x);
  igSetCursorPosY(ctx->size[1] - style->WindowPadding.y - frame_height);
  if (igButton(LocalizeLabel("TEXT_FRIENDS_BD104D1B"), (ImVec2){stacked ? row_button : 150, 0})) {
    name_list_open(&friends_draft, usrs->friends, usrs->friend_enabled, usrs->friend_case_sensitive, usrs->friend_wildcard, usrs->friend_count);
    igOpenPopup_Str("###friends_list", ImGuiPopupFlags_None);
  }
  igSameLine(0, -1);
  if (igButton(LocalizeLabel("TEXT_RIVALS_53DBABDF"), (ImVec2){stacked ? row_button : 150, 0})) {
    name_list_open(&rivals_draft, usrs->enemies, usrs->enemy_enabled, usrs->enemy_case_sensitive, usrs->enemy_wildcard, usrs->enemy_count);
    igOpenPopup_Str("###rivals_list", ImGuiPopupFlags_None);
  }
  if (name_list_popup("###friends_list", "TEXT_FRIENDS_BD104D1B", "TEXT_ENABLED_FRIENDS_STAY_VISIBLE_WHILE_NAMES_ARE_HIDDEN_WI_B77293D4", (ImVec4){.4f, .9f, .5f, 1}, &friends_draft)) {
    usrs->friend_count = friends_draft.count;
    memcpy(usrs->friends, friends_draft.names, sizeof(friends_draft.names)); memcpy(usrs->friend_enabled, friends_draft.enabled, sizeof(friends_draft.enabled));
    memcpy(usrs->friend_case_sensitive, friends_draft.case_sensitive, sizeof(friends_draft.case_sensitive)); memcpy(usrs->friend_wildcard, friends_draft.wildcard, sizeof(friends_draft.wildcard));
    save_user_settings(usrs);
  }
  if (name_list_popup("###rivals_list", "TEXT_RIVALS_53DBABDF", "TEXT_ENABLED_ENEMIES_ARE_COLORED_RED_WILDCARD_MATCHES_A_NAM_F4D9B315", (ImVec4){1, .38f, .38f, 1}, &rivals_draft)) {
    usrs->enemy_count = rivals_draft.count;
    memcpy(usrs->enemies, rivals_draft.names, sizeof(rivals_draft.names)); memcpy(usrs->enemy_enabled, rivals_draft.enabled, sizeof(rivals_draft.enabled));
    memcpy(usrs->enemy_case_sensitive, rivals_draft.case_sensitive, sizeof(rivals_draft.case_sensitive)); memcpy(usrs->enemy_wildcard, rivals_draft.wildcard, sizeof(rivals_draft.wildcard));
    save_user_settings(usrs);
  }

  // Load Preset and Save Preset, in the middle of the bottom row.
  {
    static char preset_name[PRESET_NAME_LEN + 1], preset_about[PRESET_ABOUT_LEN + 1];
    const char* load_title = LocalizeLabel("TEXT_PRESET_LOAD");
    const char* save_title = LocalizeLabel("TEXT_PRESET_SAVE");
    igSetCursorPosX(stacked ? ROW_X(2) : (ctx->size[0] - 170 * 2 - style->ItemSpacing.x) * 0.5f);
    igSetCursorPosY(ctx->size[1] - style->WindowPadding.y - frame_height);
    if (igButton(load_title, (ImVec2){stacked ? row_button : 170, 0})) {
      settings_presets_refresh();
      settings_page = PAGE_GENERAL;
      general_kind = GENERAL_PRESETS;
      settings_search[0] = 0;
    }
    // A preset that is new leads here: the bubble sits on this button until that preset is clicked.
    if (settings_presets_new_key() && !setting_seen(settings_presets_new_key())) {
      ImVec2 low, high;
      igGetItemRectMin(&low);
      igGetItemRectMax(&high);
      ui_settings_new_bubble(low.x + 6, low.y - frame_height * .55f, frame_height);
      if (ui_settings_new_bubble_clicked()) { setting_mark_seen("PRESET_NTL"); setting_mark_seen("PRESET_SLITHER_LOL"); }
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PRESET_LOAD_HINT"));
    igSameLine(0, -1);
    if (igButton(save_title, (ImVec2){stacked ? row_button : 170, 0})) {
      settings_presets_refresh();
      preset_name[0] = preset_about[0] = 0;
      igOpenPopup_Str("###preset_save", 0);
    }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_PRESET_SAVE_HINT"));

    ImGuiViewport* viewport = igGetMainViewport();
    ImVec2 middle = {viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f};
    char title[160];
    snprintf(title, sizeof(title), "%s###preset_save", LocalizeText("TEXT_PRESET_SAVE"));
    igSetNextWindowPos(middle, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
    if (ui_glow_popup_begin(title, 0)) {
      ui_glow_popup_text(LocalizeText("TEXT_PRESET_SAVE_ABOUT"), (ImVec4){.65f, .7f, .75f, 1});
      if (igIsWindowAppearing()) igSetKeyboardFocusHere(0);
      igSetNextItemWidth(-1);
      bool entered = igInputTextWithHint("##preset_name", LocalizeText("TEXT_PRESET_NAME"), preset_name, sizeof(preset_name), ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL);
      // What it is for, shown under its name in the list. Optional.
      igSetNextItemWidth(-1);
      entered |= igInputTextWithHint("##preset_about", LocalizeText("TEXT_PRESET_ABOUT"), preset_about, sizeof(preset_about), ImGuiInputTextFlags_EnterReturnsTrue, NULL, NULL);
      bool valid = settings_preset_name_valid(preset_name);
      // Said under the field: why the name will not do, or that it replaces one there already.
      if (preset_name[0] && !valid) ui_glow_popup_text(LocalizeText("TEXT_PRESET_NAME_INVALID"), (ImVec4){1, .4f, .4f, 1});
      else if (valid && settings_preset_exists(preset_name)) ui_glow_popup_text(LocalizeText("TEXT_PRESET_REPLACES"), (ImVec4){1, .72f, .3f, 1});
      int answer = ui_glow_popup_buttons(GLOW_KEY("TEXT_SAVE_1509F561"), 1, valid, GLOW_KEY("TEXT_CANCEL_19766ED6"));
      if ((answer == 1 || entered) && valid) {
        char saved[160];
        bool ok = settings_preset_save(preset_name, preset_about, usrs);
        snprintf(saved, sizeof(saved), LocalizeText(ok ? "TEXT_PRESET_SAVED" : "TEXT_PRESET_SAVE_FAILED"), preset_name);
        ui_social_notify(saved, !ok);
        igCloseCurrentPopup();
      } else if (answer == 2) igCloseCurrentPopup();
      ui_dismiss_popup_outside();
      ui_glow_popup_end();
    }
  }

  if (preset_load_requested >= 0) {
    const char* new_key = settings_preset_new_key(preset_load_requested);
    if (settings_preset_load(preset_load_requested, usrs)) {
      if (new_key) setting_mark_seen(new_key);
      env->config.vsync = usrs->vsync;
      twindow_request_refresh(env->wnd);
      ui_viewport_request_resize(env);
      save_user_settings(usrs);
      char loaded[160];
      snprintf(loaded, sizeof(loaded), LocalizeText("TEXT_PRESET_LOADED"), settings_preset_name(preset_load_requested));
      ui_social_notify(loaded, false);
    } else ui_social_notify(LocalizeText("TEXT_PRESET_LOAD_FAILED"), true);
  }

  igSetCursorPosX(stacked ? ROW_X(4) : ctx->size[0] - style->WindowPadding.x - 150 -
                  style->ItemSpacing.x - 150);

  igSetCursorPosY(ctx->size[1] - style->WindowPadding.y - frame_height);
  if (igButton(LocalizeLabel("TEXT_RESET_DAEE7606"), (ImVec2){stacked ? row_button : 150, 0})) {
    user_settings_default(usrs);
    env->config.vsync = usrs->vsync;
    twindow_request_refresh(env->wnd);
  }
  igSameLine(0, -1);
  if (igButton(LocalizeLabel("TEXT_OK_565339BC"), (ImVec2){stacked ? row_button : 150, 0})) {
    save_user_settings(usrs);
    gdata->curr_screen = TITLE_SCREEN;
  }
  // Back to the title screen: like OK, the settings are saved first. Half as wide as the sidebar, centred in the
  // space above it (from the window's top to the sidebar, from the window's left edge to the sidebar's right).
  // Added after the page itself, so it carries its own New bubble until clicked.
  // Nothing else is drawn in this window after it, so the cursor is NOT put back: a SetCursorPos() left without an
  // item after it, below the last item, trips ImGui's End() check (abort, crash 2026-11-13 entering Settings).
  {ImVec2 window;igGetWindowPos(&window);
   float width=stacked?fminf(220,sidebar_width*.5f):sidebar_width*.5f,height=igGetFrameHeight();
   // Over a band as wide as the window (narrow windows) it keeps to the left, clear of the FPS budget on the right.
   igSetCursorScreenPos((ImVec2){stacked?sidebar_at.x:(window.x+sidebar_at.x+sidebar_width-width)*.5f,(window.y+sidebar_at.y-height)*.5f});
   char label[96];snprintf(label,sizeof(label),"\xee\xa9\x80  %s###settings_back",LocalizeText("TEXT_BACK_76900F1B"));
   if(igButton(label,(ImVec2){width,height})){setting_mark_seen("SETTINGS_BACK_BUTTON");save_user_settings(usrs);gdata->curr_screen=TITLE_SCREEN;}
   if(!setting_seen("SETTINGS_BACK_BUTTON")){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);ui_settings_new_bubble_for(high.x+6,low.y+(high.y-low.y-igGetTextLineHeight())*.5f,igGetTextLineHeight(),"SETTINGS_BACK_BUTTON");}}

  if(preset_benchmark_requested>=0)settings_benchmark_start(env,preset_benchmark_requested);
  settings_benchmark_window(env);
  igPopFont();
  if (preset_preview_requested >= 0) game_showcase_start(env, preset_preview_requested);
  ui_social_theme_end(theme_style);
}

void ui_settings_destroy(tenv* env) {settings_benchmark_destroy(env);if(hotkey_mouse_texture){vkDeviceWaitIdle(env->ctx->device);if(hotkey_mouse_image._TexID)igImplVulkan_RemoveTexture((VkDescriptorSet)hotkey_mouse_image._TexID);destroy_texture(env->ctx,hotkey_mouse_texture);hotkey_mouse_texture=NULL;hotkey_mouse_image=(ImTextureRef){0};}}
