/*
 * File:   app/src/ui/social_ui.c
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - Vlither Social window; VIP diamonds per level (draw_vip_gem) and SVIP name colours in chats
 *  - main menu popups (Welcome back, milestone, notices) never open while update_ui has a modal up, or they flash
 */
#include "../game/touch_controls.h"
#include "../game/game_layout.h"
#include "game_layout_editor.h"
#include "../game/hotkey_binding.h"
#include "tour.h"
#include "dotted_number.h"
#include "../game/loop.h"
#include "../game/settings_presets.h"
#include "../game/minimap_projection.h"
#include "../game/skin_colors.h"
#include "../imgui_setup.h"
#include "../killcam/killcam.h"
#include "../native_dialog.h"
#include "title_screen.h"
#include "picture_atlas.h"
#include "skin_preview.h"
#include "marker_image.h"
#include "../localization.h"
#include "social_ui.h"
#include "update_ui.h"
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#include "clip_repository.h"
#include "settings.h"
#include "settings_benchmark.h"
#include "skin_editor.h"
#include "../social/social_service.h"
#include "../social/social_https.h"
#include "pepe_run.h"
#include "../user.h"
#include "../network/server.h"
#include "../network/server_list.h"
#include "../network/game_servers.h"
#include "chat_server_id.h"
#include "server_radar.h"
#include "chat_link.h"
#include "chat_format.h"
#include "settings_path.h"
#include "../network/connection_policy.h"
#include "popup_utils.h"
#include "emoji.h"
#include "stream_player.h"
#include "music_rooms.h"
#include "music_audio.h"
#include "../game/ui_overlay.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "../external/mongoose.h"
#include "../userdata.h"
// AI Training (game/ai_training.h): the trained AI steers the snake now, reported as aiControlled.
bool ai_control_steering(void);
#include <external/stb/stb_image.h>
#include "../../../thermite/src/external/stb/stb_image_write.h"
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <mmsystem.h>
#endif

#include "background_fx.h"
#include "social_modern.inc"

static social_service service;
static int keyboard_focus_frame=-100;
// Clan Signals: the small in-game menu, and what was last chosen from it.
// fake_menu: the Clan Signals menu is on its snake page, where a key picks a snake, for Fake Detected (4) or Attack (5); 0 on its first page.
// 6 is the same snake page opened by the Clone Skin hotkey: no signal, the snake picked gives its skin to My Skins.
// signal_keys_held: a key the menu took is still down, so no game hotkey may react to it yet.
static bool signal_menu_open,signal_keys_held;static int fake_menu;
static bool interaction_menu_open;
static int interaction_key_held = GLFW_KEY_UNKNOWN;
static uint64_t interaction_menu_since, interaction_cooldown_until;
static social_interaction_reaction interaction_sent;
static int64_t interaction_session_sent;
// When the page of the menu now showing was opened: each closes by itself after eight seconds.
static double signal_menu_since;static social_id signal_target;static int signal_sending;static long long signal_token;static double signal_until;static bool presence_force;
// Set by the recording controls while they are open: their keys are theirs alone.
static bool outside_capture;
void ui_social_capture_game_keyboard(bool captured){outside_capture=captured;}
static int party_list_hover_frame=-10;
bool ui_social_game_keyboard_captured(void){return outside_capture||party_list_hover_frame>=igGetFrameCount()-1||signal_menu_open||signal_keys_held||interaction_menu_open||interaction_key_held!=GLFW_KEY_UNKNOWN||igGetIO_Nil()->WantTextInput||igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)||keyboard_focus_frame>=igGetFrameCount()-1;}
static int social_window_frame=-10;
static void track_social_keyboard_focus(void){social_window_frame=igGetFrameCount();if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))keyboard_focus_frame=igGetFrameCount();}
static bool profile_open, dm_open, teams_open, dashboard_open, notices_open, my_profile_open, my_profile_settings;
static bool clan_comp_open;
static bool help_open;
// Opening a window: as setting its flag, and when it is already open behind another it is brought to the
// front, where begin_auxiliary draws it. A request is only good for the frame it was made in or the next.
static struct{bool* open;int frame;} raised_windows[8];
// Only one profile shows at a time: opening a player's closes My Profile, and the other way round.
static bool raise_window(bool* open){*open=true;if(open==&profile_open)my_profile_open=false;if(open==&my_profile_open)profile_open=false;for(int i=0;i<8;i++)if(raised_windows[i].open==open||!raised_windows[i].open||raised_windows[i].frame<igGetFrameCount()-1){raised_windows[i].open=open;raised_windows[i].frame=igGetFrameCount();break;}return true;}
static bool streams_open,stream_link_open,stream_detail_request;static char stream_link[200],stream_detail[128];
static social_id profile_id, dm_id, team_id, chat_team_id;
static char regional_input[SOCIAL_TEXT], global_input[SOCIAL_TEXT], team_input[SOCIAL_TEXT], dm_input[SOCIAL_TEXT], party_input[SOCIAL_TEXT];
static bool clan_invites_focus,ranking_focus;
static bool clan_manage_focus;static char edit_clan_name[64],edit_clan_tag[15];static social_id editing_clan,transfer_target;
static bool edit_clan_standalone,new_team_standalone=true; // the display tag's Allow Standalone (backend clan_tag_rules.go)
static char new_team_tag[15];
// The new clan's region: required, and never changed afterwards (0 until chosen).
static int new_team_region;
// A clan's tag: at most this many Latin letters or digits, nothing else. Whatever else is typed is dropped.
#define CLAN_TAG_MAX 14
// Clan tags: letters, digits and the symbols the server allows (backend clan_tag_rules.go, set on the Developer page).
// Under SOCIAL_CLAN_TAG_STANDALONE_MIN characters a tag is always brackets only (Allow Standalone off).
#define SOCIAL_CLAN_TAG_STANDALONE_MIN 3
static char clan_tag_symbols[17]="!~";
static void clan_tag_symbols_sync(const social_snapshot* d){if(d)snprintf(clan_tag_symbols,sizeof(clan_tag_symbols),"%s",d->clan_tag_symbols);}
static int clan_tag_filter(ImGuiInputTextCallbackData* data){ImWchar c=data->EventChar;return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||(c>32&&c<127&&strchr(clan_tag_symbols,(char)c))?0:1;}
static bool clan_tag_bracket_forced(const char* tag){return strlen(tag)<SOCIAL_CLAN_TAG_STANDALONE_MIN;}
// The Allow Standalone checkbox of a tag: ticked = it also counts without brackets. Forced off (and disabled) for short
// tags. Returns whether the player changed it.
static bool clan_standalone_checkbox(const char* id,const char* tag,bool* standalone){
  bool forced=clan_tag_bracket_forced(tag),shown=forced?false:*standalone,changed=false;
  igBeginDisabled(forced);if(igCheckbox(id,&shown)&&!forced){*standalone=shown;changed=true;}igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CLAN_TAG_STANDALONE_TIP"));
  return changed;
}
// Clan menu discovery: the trigger tags, or Allow Standalone added to them later, not seen yet.
static bool clan_tags_discovery(void){return !ui_settings_seen("TEXT_CLAN_TRIGGER_TAGS")||!ui_settings_seen("CLAN_TAG_STANDALONE");}
// The one New bubble of Allow Standalone (a later addition to clan tags), drawn right of the last item.
static void clan_standalone_bubble(void){if(ui_settings_seen("CLAN_TAG_STANDALONE"))return;ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,"CLAN_TAG_STANDALONE");}
static float new_team_color[3]={.75f,.73f,.86f};
static ImVec4 clan_tag_color(const social_team* team){uint32_t color=team&&team->has_tag_color?team->tag_color:0xc0badb;return (ImVec4){((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f,1};}
static int clan_color_value(const float color[3]){int value=0;for(int i=0;i<3;i++){int byte=(int)roundf(fminf(1,fmaxf(0,color[i]))*255);value=(value<<8)|byte;}return value;}
static char new_team_name[64], skin_name[64], skin_code[MAX_SKIN_CODE_LEN + 1];
static bool run(social_command c);
static void party_radar_open(const char* platform,const char* channel);static const social_party* party_radar_of(const social_snapshot* d);
static tenv* social_env;
static void reset_achievement_window(void);
static social_id activate_clan_target;static bool activate_clan_confirmation,activate_clan_confirm_open;
static void request_clan_activation(const social_profile* p,social_id target){if(service.active_clan_pending)return;if(social_env&&social_env->usr->gdata.conn!=DISCONNECTED)return;if(p->active_team_id==target)return;if(p->active_team_id){activate_clan_target=target;activate_clan_confirmation=true;}else run((social_command){.action=SOCIAL_SET_ACTIVE_TEAM,.team_id=target});}
static double last_presence;
static bool anonymous_play;
// A game that is not on the profile: played privately, or left out by the server because the mobile app is in
// the counted one. Nothing of the clan or the party is shown in it.
#define hidden_game ((anonymous_play||service.uncounted_game)&&!service.cache.screenshot_preview)
static time_t session_started;
static bool was_playing;
// Deaths of the signed-in account: the server's count, plus the one of a game that just ended until the
// server has it too. deaths_owner is the account they belong to.
static int deaths;static social_id deaths_owner;
static bool friends_expanded, team_chat_open;
static int global_user_limit=30;
static bool new_chat_open;
static social_id invite_search_team;
static bool applications_focus;
static bool staff_pinned,ticket_open;
static bool avatar_hide_presence;
static bool account_streamer;
static int mention_focus=-1;
static bool notification_enabled(const social_snapshot* d,int bit);
static bool chat_only_open,clan_servers_open;
// Just below the in-game Chats button, where the Chats window opens.
static ImVec2 chats_anchor;static int chats_anchor_frame=-10;
static float social_entry_y=8,play_request_y;static int chat_frame=-10;static bool chat_bot_owned,chat_previous_bot;
void ui_social_set_entry_y(float y){social_entry_y=y;}
// In a game: where the Social / Chats buttons under the hotkey list end (their window is 48 high).
float ui_social_entry_bottom(void){return social_entry_y+48;}
void ui_social_set_request_y(float y){play_request_y=y;}
bool ui_social_chat_bot(void){return chat_bot_owned;}
static void join_social_server(const char* server){if(!social_env||social_env->usr->gdata.conn!=DISCONNECTED)return;anonymous_play=false;server_set_incognito(false);snprintf(social_env->usr->usrs.ipv4,sizeof(social_env->usr->usrs.ipv4),"%s",server);save_user_settings(&social_env->usr->usrs);social_env->usr->gdata.conn=CONNECTING;social_env->usr->gdata.curr_screen=PLAYING;glfwSetTime(0);server_connect(social_env);}
static bool user_playing_visible(const social_snapshot* d,const social_profile* p){return p&&p->online&&p->server[0]&&social_field_visible(p,d->self_id,SOCIAL_HIDE_ONLINE)&&social_field_visible(p,d->self_id,SOCIAL_HIDE_SERVER);}
static int all_user_group(const social_snapshot* d,const social_profile* p){return p->id==d->self_id?0:!social_field_visible(p,d->self_id,SOCIAL_HIDE_ONLINE)?3:p->online?1:2;}
// In a game a clan counts only once activated: clanmates are the active members of the player's
// own active clan who have activated it too. A player who hides their clans shows no active one
// to anyone; the server only tells where they are to those it has checked this for, so for them
// the membership is enough here.
static bool game_clanmate(const social_snapshot* d,const social_profile* p){const social_profile* me=social_get_profile(d,d->self_id);if(!me||!me->active_team_id||p->id==me->id)return false;
  const social_membership* a=social_get_membership(d,me->active_team_id,me->id);const social_membership* b=social_get_membership(d,me->active_team_id,p->id);
  return a&&b&&!social_is_suspended(a)&&!social_is_suspended(b)&&(p->active_team_id==me->active_team_id||!p->active_team_id);}
static bool game_clan_member(const social_snapshot* d){const social_profile* me=social_get_profile(d,d->self_id);const social_membership* m=me&&me->active_team_id?social_get_membership(d,me->active_team_id,me->id):NULL;return m&&!social_is_suspended(m);}
// A request the viewer may decide: someone else's, or any once they are a developer (no rank above theirs could).
static bool own_decidable(const social_snapshot* d,const social_request* r){const social_profile* me=social_get_profile(d,d->self_id);return r->actor_id!=d->self_id||(me&&me->community_role>=3);}
static bool same_active_clan(const social_snapshot* d,const social_profile* p){const social_profile* me=social_get_profile(d,d->self_id);const social_membership* a=me?social_get_membership(d,me->active_team_id,me->id):NULL;const social_membership* b=me?social_get_membership(d,me->active_team_id,p->id):NULL;return me&&me->active_team_id&&me->active_team_id==p->active_team_id&&a&&b&&!social_is_suspended(a)&&!social_is_suspended(b);}
static const social_party_member* party_member(const social_party* party,social_id user){if(party)for(size_t i=0;i<party->member_count;i++)if(party->members[i].user==user)return &party->members[i];return NULL;}
static const social_party* user_party(const social_snapshot* d,social_id user){for(size_t i=0;i<d->party_count;i++)if(party_member(&d->parties[i],user))return &d->parties[i];return NULL;}
static bool play_pair(const social_snapshot* d,social_id user){const social_party* party=user_party(d,d->self_id);if(party)return user!=d->self_id&&party_member(party,user);for(size_t i=0;i<d->play_request_count;i++){const social_play_request* r=&d->play_requests[i];if(r->status==1&&((r->requester==d->self_id&&r->recipient==user)||(r->recipient==d->self_id&&r->requester==user)))return true;}return false;}
// Waiting for this host already. A request to someone else replaces the one waiting.
static bool play_request_pending(const social_snapshot* d,social_id host){for(size_t i=0;i<d->play_request_count;i++)if(d->play_requests[i].requester==d->self_id&&d->play_requests[i].recipient==host&&d->play_requests[i].status<=1)return true;return false;}
// When this player may ask the host again after a Reject; 0 when they may now.
static time_t play_cooldown(const social_snapshot* d,social_id host){for(size_t i=0;i<d->play_cooldown_count;i++)if(d->play_cooldowns[i].host==host&&d->play_cooldowns[i].until>time(NULL))return d->play_cooldowns[i].until;return 0;}
// The request this player is waiting on, the newest one.
static const social_play_request* own_waiting_request(const social_snapshot* d){const social_play_request* w=NULL;for(size_t i=0;i<d->play_request_count;i++){const social_play_request* r=&d->play_requests[i];if(r->requester==d->self_id&&r->status==0&&(!w||r->id>w->id))w=r;}return w;}
static social_id play_requested_user,play_requested_after;static double play_requested_until;

static social_id clan_servers_team;
// pinned: 0, or the conversation's place among the pinned ones (the smallest on top): pins keep their order whatever is written.
typedef struct conversation_pref {social_id id;social_id hidden_until;int pinned;} conversation_pref;
static conversation_pref conversation_prefs[SOCIAL_USERS+1];
static size_t conversation_pref_count;static social_id preference_account;
static void save_conversation_prefs(void){if(!preference_account)return;char file[80];snprintf(file,sizeof(file),"social-chats-%u.cfg",preference_account);FILE* f=userdata_fopen(file,"w");if(!f)return;for(size_t i=0;i<conversation_pref_count;i++)fprintf(f,"%u %u %d\n",conversation_prefs[i].id,conversation_prefs[i].hidden_until,conversation_prefs[i].pinned);fclose(f);}
static conversation_pref* conversation_pref_for(social_id id){for(size_t i=0;i<conversation_pref_count;i++)if(conversation_prefs[i].id==id)return &conversation_prefs[i];if(conversation_pref_count>=SOCIAL_USERS+1)return NULL;conversation_pref* p=&conversation_prefs[conversation_pref_count++];*p=(conversation_pref){.id=id};return p;}
static void load_conversation_prefs(social_id account){if(preference_account==account)return;preference_account=account;conversation_pref_count=0;staff_pinned=false;char file[80];snprintf(file,sizeof(file),"social-chats-%u.cfg",account);FILE* f=userdata_fopen(file,"r");if(!f)return;unsigned id,hidden;int pin;int pins=0;while(fscanf(f,"%u %u %d",&id,&hidden,&pin)==3&&conversation_pref_count<SOCIAL_USERS+1){conversation_pref* p=conversation_pref_for(id);p->hidden_until=hidden;p->pinned=pin>0&&id!=99999&&pins<5?pin:0;if(p->pinned)pins++;}fclose(f);}
static void reveal_conversation(social_id id){conversation_pref* p=conversation_pref_for(id);if(p&&p->hidden_until){p->hidden_until=0;save_conversation_prefs();}}
static bool conversation_hidden(social_id id,const social_message* latest){conversation_pref* p=conversation_pref_for(id);if(!p||!p->hidden_until)return false;if(latest&&latest->id>p->hidden_until){reveal_conversation(id);return false;}return true;}static social_id ticket_id,suspend_member,kick_member,kick_team;
static social_id suspend_team;static float member_controls_width,member_controls_height;
static const char* member_card_name;
static bool member_card_unknown_avatar;
static void unclaimed_avatar(ImVec2 center,float radius);
static char ticket_input[SOCIAL_TEXT];static int suspend_period=0,suspend_hours=2;
static char new_chat_search[64];
static bool social_open,admin_open,create_clan_open;
// Where Back leaves the Skin Repository: the screen it was opened from.
static screen repository_return=TITLE_SCREEN;
// The Skin Repository's search and My Skins Only (a skin card's Show in Repo sets them).
static char skin_search[64];static bool skin_mine_only=false;
static social_id report_message_id,moderation_user,rename_display_user;
static char rename_display_name[64],rename_display_reason[128];
static char report_reason[128],mute_reason[128],account_name[64],account_handle[32];
static int mute_scope=7,mute_duration=3600;
static bool mute_permanent;
static char *clan_icon_upload,*clan_banner_upload;
static bool clan_submitting;static uint64_t clan_feedback;static social_id clan_before_id;
static bool account_pending;static uint64_t account_feedback;
static bool policy_checked,account_policy_expanded,ban_details,moderation_ban,review_open,skin_required,staff_chat_open;
static social_id context_user,message_actions,avatar_user,staff_target,delete_skin_id,denial_skin_id;
// A chat (chat_key) whose input takes the keyboard next: a reply was started from its messages or the message menu.
static uint64_t focus_chat_key;static bool focus_chat_pending; // (the global chat's key is 0, so the key alone cannot say "none")
static ImVec2 context_pos,message_pos;
static char denial_reason[128],staff_input[SOCIAL_TEXT],*account_avatar;
static int new_chat_limit=10;static char last_chat_search[64];
static bool highlight_social_friends=true;
static char verification_email[255],verification_code[7],deletion_handle[32],deletion_code[7];
static bool deletion_confirmed,verification_requested;
static double verification_hint_until;
static ImVec2 verification_hint_pos;
// A raised window takes the focus at its next Begin, which closes any popup already open over it.
static bool raise_pending(bool* open){for(int i=0;i<8;i++)if(raised_windows[i].open==open)return true;return false;}
static void request_verification(void){raise_window(&my_profile_open);social_open=true;verification_requested=true;}
static void verification_notice(void){const char* text=LocalizeText("SERVER_VERIFY_FEATURE");ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,text,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.65f,.25f,1});if(igSelectable_Bool(text,false,0,size))request_verification();igPopStyleColor(1);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);}
static char* choose_image(bool gif);static char* choose_image_limit(bool gif,int category);static char* choose_clan_image(void);
static bool snakeatar_open;
static void choose_profile_picture(void);
static void draw_snakeatar_picker(tenv* env);
static void centered_heading(const char* text,ImVec4 color);
static void draw_social_media_settings(const social_snapshot* d,const social_profile* me);
static void draw_ticket_chat(void);
static ImVec4 ticket_color(const social_report* r);
static bool colored_action(const char* label,bool green);
static void handle_request_open(void);
static void handle_request_popup(const social_snapshot* d,const social_profile* p);
static const social_request* handle_request_own(const social_snapshot* d);
static void claim_settings(const social_snapshot* d);
static void identifiers_settings(const social_snapshot* d);
static void clan_stats_view(const social_snapshot* d,const social_team* team);
static void clan_claim_settings(const social_snapshot* d,const social_team* team);
static void unclaimed_link(const char* text,social_id reserved,const char* name,ImVec4 color);
static void place_mark(int place,float row_height,bool hidden);
static void share_link_button(const char* kind,unsigned id,float side);
static void center_row(float width);
static void empty_state(const char* text,float below);
static void corner_link_button(const char* kind,unsigned id,ImVec2 origin,float width);
static int place_tier(int place);
static void partner_settings(const social_snapshot* d);
static void signup_claim_row(tenv* env);
static bool notice_likes_requested;
// The same button in orange, for what is serious but can be undone (a suspension, a demotion).
static bool orange_action(const char* label){igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.68f,.3f,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.34f,.19f,.05f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.55f,.31f,.08f,1});bool clicked=igButton(label,(ImVec2){0,0});igPopStyleColor(3);return clicked;}
static void error_tooltip(const char* text);
static void draw_verified_badge(ImVec2 pos,float size);
static void draw_verified_check(void);
static void draw_vip_badge(ImVec2 pos,float size,bool tooltip);static void draw_vip_badge_for(ImVec2 pos,float size,bool tooltip,const social_profile* p);
static void draw_vip_badge_on(ImDrawList* draw,ImVec2 pos,float size);
// Reward animations (reward_fx.inc).
static void reward_fx_sent(int action,int kind,bool vip_use);static void reward_fx_sent_at(int action,int kind,bool vip_use,ImVec2 from);static int reward_fx_partner_kind(const char* kind);
// VIP Bonuses (vip_bonuses.inc): asked for by a click on a player's VIP diamond, and the frame of that click.
static bool vip_bonuses_requested;static int vip_badge_click_frame=-1;static social_id vip_bonuses_player; // whose perks VIP Bonuses shows, 0: the ladder
static void draw_vip_bonuses_popup(void);
static bool shown_verified(const social_snapshot* d,const social_profile* p);
static bool shown_vip(const social_snapshot* d,const social_profile* p);
static void draw_champion_badge(ImVec2 pos,float size,bool global,bool tooltip);
static void country_badge(const social_profile* p);
static void channel_badges(const social_profile* p);
static bool self_verified(const social_snapshot* d);
static void upload_preview(const char* encoded,bool banner);
static void upload_hint(ImVec2 pos,ImVec2 size,bool hovered,bool banner);
static void profile_banner_strip(const social_profile* p);static void banner_edit_choose_for(social_id team,bool profile);static void banner_editor_popup(void);
static void banner_corner_controls(social_action action,social_id team,const char* banner_color,bool banner_use_color,bool has_banner,const uint32_t* picture,ImVec2 origin,float width);
static social_profile clan_icon(const social_team* team);
static int clan_active_events(const social_snapshot* d,social_id team);
static void event_strip(int tier,const char* text);
static ImVec4 event_progress_color(int progress,int target);
static void toolbar_bubble(ImVec2 corner,int count);
// The red count bubble other windows draw (the Community Leaderboards' Clip Repository): its centre near corner.
void ui_social_bubble(float x,float y,int count){toolbar_bubble((ImVec2){x,y},count);}
// New clips in the Clip Repository and new comments on the player's own (notice type 23).
int ui_social_clip_news(void){return ui_social_self_id()?ui_clip_unseen()+ui_social_unread_notices(23):0;}
static bool events_open,events_focus;
// The quests: so many invited members for so many points. The server keeps the same list, and what VIP costs.
// How long an unlocked achievement stays in the Ranking feed.
#define RANKING_ACHIEVEMENT_SECONDS 86400
// How many messages a chat shows at first, and how many more each time its top is reached.
#define CHAT_PAGE 60
// The clan store, as the server has it: member slots come in packs paid from the clan's stash.
#define CLAN_SLOT_PACK 5
#define CLAN_SLOT_PACK_COST 50
#define CLAN_SLOT_COST 25
#define CLAN_MAX_MEMBERS 100
#define CLAN_SKIN_SLOT_COST 35
#define CLAN_MAX_SKINS 5
#define CLAN_PAUSE_CUT_COST 100
#define CLAN_EVENT_PAUSE_HOURS 4
// Points as text: whole, or with a half ("12.5").
static const char* points_text(double points,char* out,size_t size){return ui_dotted_points(points,out,size);}
static const int quests[4][2]={{1,10},{5,50},{15,150},{30,300}};
// Quests completed whose points are still to be claimed. Shown as a red bubble all the way to them: the settings cogwheels, the Rewards tab, its Points tab.
static int top_up_claimable(const social_snapshot* d); // top_up_ui.inc: Top Up milestones reached and not claimed
static int claimable_quests(const social_snapshot* d){int n=0;for(int q=0;q<4;q++)if(d->self_invites>=quests[q][0]&&!(d->self_quests&(1<<q)))n++;return n;}
// A red bubble on the top right corner of the tab just submitted.
static void tab_bubble(int count){ImVec2 tab_min,tab_max;igGetItemRectMin(&tab_min);igGetItemRectMax(&tab_max);toolbar_bubble((ImVec2){tab_max.x-2,tab_min.y+2},count);}
// Clan signals heard from clanmates, and the player's own last one: the ring and mark on the screen and the minimap.
static struct{social_id user;long long at;int kind;double until,mark_until;} signal_heard[64];static int signal_heard_next;
static int own_signal_kind;static double own_signal_time=-100;
static void clan_header(const social_team* team);
// A block is kept but has no effect while the two share a clan (as on the server): it counts again once they
// no longer do. own_block_set is the block itself, for the button that lifts it.
static bool own_block_set(const social_snapshot* d,social_id other){return social_blocked_by(d,d->self_id,other);}
static bool own_block(const social_snapshot* d,social_id other){return own_block_set(d,other)&&!social_same_clan(d,d->self_id,other);}
static bool other_block(const social_snapshot* d,social_id other){return social_blocked_by(d,other,d->self_id)&&!social_same_clan(d,d->self_id,other);}
static VkDescriptorSet preview_atlas;
static float preview_scale=1;
static int preview_repeat=1;
static bool preview_dynamic;
typedef struct action_toast { char text[256]; double started; bool error,verify; } action_toast;
static action_toast toasts[5];
static int toast_count;
typedef struct play_observation {social_id id;int status;bool pending_seen,handled,cancel_sent;} play_observation;
static play_observation play_observations[128];static size_t play_observation_count;static social_id play_observation_account,play_responding;static uint64_t play_response_revision;
// The player's own requests they ended themselves (Cancel, or asking someone else): no "cancelled" toast for those.
static void play_requests_quiet(const social_snapshot* d,social_id only){for(size_t i=0;i<d->play_request_count;i++){const social_play_request* r=&d->play_requests[i];if(r->requester!=d->self_id||r->status!=0||(only&&r->id!=only))continue;bool found=false;for(size_t j=0;j<play_observation_count;j++)if(play_observations[j].id==r->id){play_observations[j].handled=true;found=true;}if(!found&&play_observation_count<128)play_observations[play_observation_count++]=(play_observation){.id=r->id,.status=r->status,.handled=true};}}
static void show_toast(const char* text, bool error) {
  double now=mg_millis()/1000.0;
  for(int i=0;i<toast_count;i++)if(toasts[i].error==error&&!strcmp(toasts[i].text,text)&&now-toasts[i].started<5)return;
  if(toast_count==5) {memmove(toasts,toasts+1,4*sizeof(toasts[0]));toast_count--;}
  action_toast* toast=&toasts[toast_count++];
  snprintf(toast->text,sizeof(toast->text),"%s",text);
  toast->started=mg_millis()/1000.0;toast->error=error;toast->verify=!strcmp(text,LocalizeText("SERVER_VERIFY_FEATURE"));
}
void ui_social_notify(const char* text, bool error) {show_toast(text,error);}
#include "social_docking.inc"

// Opens the window beside the social window and as tall as it; the width is
// kept from the last time it was open.
static void align_social_window(const char* title,float default_width) {
  ImGuiViewport* viewport=igGetMainViewport();
  ImGuiWindow* social=social_open?igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")):NULL;
  // Without the social window, what is opened from Chats lines up beside that window instead.
  if(!social_open&&chat_only_open){ImGuiWindow* chats=igFindWindowByName(LocalizeLabel("TEXT_CHATS_EF5B4049"));if(chats)social=chats;}
  ImVec2 pos=social?social->Pos:(ImVec2){viewport->Pos.x+10,viewport->Pos.y+60};
  // Narrow windows: over the social window, at its width (social_docking.inc).
  bool stacked=social_panels_stacked();
  if(!stacked)pos.x+=social?social->Size.x+12:702+12;
  igSetNextWindowPos(pos,ImGuiCond_Appearing,(ImVec2){0,0});
  ImGuiWindow* existing=igFindWindowByName(title);float height=social?social->Size.y:fmaxf(240,viewport->Size.y-80);
  igSetNextWindowSize((ImVec2){stacked?(social?social->Size.x:viewport->Size.x-20):existing?existing->Size.x:default_width,height},ImGuiCond_Appearing);
}
// Where the enlarged achievement view was last drawn. It floats beside the
// window it was opened from, so clicks inside it must not dismiss that window.
static ImVec2 achievement_detail_min,achievement_detail_max;static int achievement_detail_frame=-2;
static bool mouse_in_achievement_detail(void) {
  return achievement_detail_frame>=igGetFrameCount()-1&&igIsMouseHoveringRect(achievement_detail_min,achievement_detail_max,false);
}
// The same for the enlarged view of all achievements, which a profile opens.
static ImVec2 achievement_list_min,achievement_list_max;static int achievement_list_frame=-2;
static bool mouse_in_achievement_list(void) {
  return achievement_list_frame>=igGetFrameCount()-1&&igIsMouseHoveringRect(achievement_list_min,achievement_list_max,false);
}
// Where each of Social's side windows was last drawn. One often opens from another (the clan's page from
// the clans list, a chat from a profile): a click inside any of them, such as on its close button, is not a
// click "outside" for the others, and must not close them.
static struct{ImGuiID id;ImVec2 min,max;int frame;} side_windows[32];
// Call inside the window, each frame it is drawn.
static void side_window_note(void) {
  ImGuiWindow* window=igGetCurrentWindow();const float border=10;int slot=-1;
  for(int i=0;i<32;i++)if(side_windows[i].id==window->ID){slot=i;break;}
  for(int i=0;slot<0&&i<32;i++)if(!side_windows[i].id||side_windows[i].frame<igGetFrameCount()-1)slot=i;
  if(slot<0)return;
  side_windows[slot].id=window->ID;side_windows[slot].frame=igGetFrameCount();
  side_windows[slot].min=(ImVec2){window->Pos.x-border,window->Pos.y-border};side_windows[slot].max=(ImVec2){window->Pos.x+window->Size.x+border,window->Pos.y+window->Size.y+border};
}
// Whether the mouse is over another side window than the one being drawn.
static bool mouse_in_other_side_window(void) {
  ImGuiID self=igGetCurrentWindow()->ID;
  for(int i=0;i<32;i++)if(side_windows[i].id&&side_windows[i].id!=self&&side_windows[i].frame>=igGetFrameCount()-1&&igIsMouseHoveringRect(side_windows[i].min,side_windows[i].max,false))return true;
  return false;
}
static bool clip_profile_context,clip_profile_overlay,clip_profile_draw,clip_profile_popup_began,clip_profile_pending;
void ui_social_clip_context(bool active){clip_profile_context=active;}
static bool begin_auxiliary(const char* title, bool* open) {
  if(clip_profile_draw&&open==&profile_open){
    ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos((ImVec2){v->WorkPos.x+v->WorkSize.x*.5f,v->WorkPos.y+v->WorkSize.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
    igSetNextWindowSize((ImVec2){fminf(700,v->WorkSize.x-32),fminf(780,v->WorkSize.y-40)},ImGuiCond_Always);
    igSetNextWindowSizeConstraints((ImVec2){fminf(420,v->WorkSize.x-32),160},(ImVec2){fminf(700,v->WorkSize.x-32),fminf(780,v->WorkSize.y-40)},NULL,NULL);
    clip_profile_popup_began=igBeginPopup("##clip_profile_popup",ImGuiWindowFlags_NoSavedSettings);if(!clip_profile_popup_began)*open=false;else ui_social_theme_background();return clip_profile_popup_began;
  }

  if(social_open&&igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")))return social_panel_begin(title,open);
  ImGuiViewport* viewport=igGetMainViewport();
  float chat_width=!strcmp(title,LocalizeLabel("TEXT_PRIVATE_CHAT_11BBFF5F"))?520:
    !strcmp(title,LocalizeLabel("TEXT_CLAN_CHAT_F90A2537"))?600:
    !strcmp(title,LocalizeLabel("TEXT_STAFF_DM_08DA5447"))?600:
    !strcmp(title,LocalizeLabel("TEXT_TICKET_CHAT_661A6466"))?640:
    !strcmp(title,LocalizeLabel("TEXT_CHATS_EF5B4049"))?650:0;
  float profile_width=!strcmp(title,LocalizeLabel("TEXT_MY_PROFILE_991BFA01"))?840:
    !strcmp(title,LocalizeLabel("TEXT_PLAYER_PROFILE_7EC4B5BC"))?840:0;
  // Streamers and Notifications open beside the social window, at its top.
  ImGuiWindow* social=social_open&&(!strcmp(title,LocalizeLabel("TEXT_STREAMERS"))||!strcmp(title,LocalizeLabel("TEXT_NOTIFICATIONS_78801183"))||!strcmp(title,LocalizeLabel("TEXT_HELP_TITLE")))?igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")):NULL;
  if(chat_width||profile_width){if(open!=&chat_only_open)align_social_window(title,chat_width?chat_width:profile_width);}
  else if(social)igSetNextWindowPos((ImVec2){social->Pos.x+social->Size.x+12,social->Pos.y},ImGuiCond_Appearing,(ImVec2){0,0});
  // The clan's page: beside the social window and level with it, with the same gap as the windows above;
  // without the social window, in the middle of the screen near the top.
  else if(open==&dashboard_open){ImGuiWindow* beside=social_open?igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")):NULL;
    if(beside)igSetNextWindowPos((ImVec2){beside->Pos.x+beside->Size.x+12,beside->Pos.y},ImGuiCond_Appearing,(ImVec2){0,0});
    else igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x/2,viewport->Pos.y+60},ImGuiCond_Appearing,(ImVec2){.5f,0});}
  else igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x/2,viewport->Pos.y+viewport->Size.y/2},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  for(int i=0;i<8;i++)if(raised_windows[i].open==open){if(raised_windows[i].frame>=igGetFrameCount()-1)igSetNextWindowFocus();raised_windows[i].open=NULL;}
  // Clamp only on opening; subsequent user positioning and resizing stay intact.
  ImGuiContext* context=igGetCurrentContext();ImGuiWindow* existing_window=igFindWindowByName(title);
  if(!existing_window||existing_window->LastFrameActive<igGetFrameCount()-1){
    ImVec2 size=existing_window?existing_window->Size:(ImVec2){profile_width?profile_width:chat_width?chat_width:700,fmaxf(240,viewport->WorkSize.y-80)};
    if(context->NextWindowData.HasFlags&ImGuiNextWindowDataFlags_HasSize){ImVec2 requested=context->NextWindowData.SizeVal;if(requested.x>0)size.x=requested.x;if(requested.y>0)size.y=requested.y;}
    size.x=fminf(size.x,viewport->WorkSize.x-20);size.y=fminf(size.y,viewport->WorkSize.y-70);
    ImVec2 position={viewport->WorkPos.x+(viewport->WorkSize.x-size.x)*.5f,viewport->WorkPos.y+60};
    if(context->NextWindowData.HasFlags&ImGuiNextWindowDataFlags_HasPos){position=context->NextWindowData.PosVal;position.x-=size.x*context->NextWindowData.PosPivotVal.x;position.y-=size.y*context->NextWindowData.PosPivotVal.y;}
    position.x=fmaxf(viewport->WorkPos.x+10,fminf(position.x,viewport->WorkPos.x+viewport->WorkSize.x-size.x-10));position.y=fmaxf(viewport->WorkPos.y+10,fminf(position.y,viewport->WorkPos.y+viewport->WorkSize.y-size.y-10));
    igSetNextWindowPos(position,ImGuiCond_Appearing,(ImVec2){0,0});igSetNextWindowSize(size,ImGuiCond_Appearing);
  }
  // A background dock tab uses an off-screen placeholder. Restore a usable
  // floating window when Social closes or this profile opens from a board.
  bool from_dock=false;if(existing_window&&(existing_window->Flags&ImGuiWindowFlags_NoSavedSettings))for(int i=0;i<social_panel_count;i++)if(social_panels[i].id==existing_window->ID){from_dock=true;break;}
  if(from_dock){
    float width=profile_width?profile_width:chat_width?chat_width:700,height=fmaxf(240,viewport->WorkSize.y-80);
    if(context->NextWindowData.HasFlags&ImGuiNextWindowDataFlags_HasSize){ImVec2 wanted=context->NextWindowData.SizeVal;if(wanted.x>=200)width=wanted.x;if(wanted.y>=200)height=wanted.y;}
    width=fminf(width,viewport->WorkSize.x-20);height=fminf(height,viewport->WorkSize.y-20);
    igSetNextWindowSize((ImVec2){width,height},ImGuiCond_Always);igSetNextWindowPos((ImVec2){viewport->WorkPos.x+(viewport->WorkSize.x-width)*.5f,viewport->WorkPos.y+(viewport->WorkSize.y-height)*.5f},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowCollapsed(false,ImGuiCond_Always);
  }
  bool visible=igBegin(title,open,0);if(visible)ui_social_theme_background();track_social_keyboard_focus();side_window_note();
  // Opening clicks and clicks inside dropdown popups must not dismiss a window.
  bool sensitive=open==&create_clan_open||open==&my_profile_open||open==&dashboard_open||open==&new_chat_open||!strcmp(title,LocalizeLabel("TEXT_REPORT_MESSAGE_57FCEFFC"))||!strcmp(title,LocalizeLabel("TEXT_MUTE_ACCOUNT_3194A5E6"))||!strcmp(title,LocalizeLabel("TEXT_BAN_ACCOUNT_6AD391A6"));
  if(!sensitive&&!igIsWindowAppearing() && igIsMouseClicked_Bool(ImGuiMouseButton_Left,false) &&
     !ui_mouse_in_window_or_resize_border() && !mouse_in_achievement_detail() && !mouse_in_achievement_list() && !mouse_in_other_side_window() &&
     !igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)) *open=false;
  return visible;
}
// The SVIP name colours (backend vipNameColors): a level colour, picked from the levels reached. 0 when not one.
static int chat_svip_color_level(const char* code){
  static const struct {int level;const char* code;} colors[4]={{1,"#2eb0f2"},{4,"#f2b62e"},{6,"#a35cf2"},{7,"#e8304a"}};
  for(int i=0;i<4;i++)if(code&&!strcmp(code,colors[i].code))return colors[i].level;
  return 0;
}
// An SVIP member's name in chats (VIP_LEVELS.md): the level colour they picked, else their level's. false below SVIP.
// A colour that is not a reached level colour (the old free picker) falls back to the level's.
static bool chat_svip_color(const social_profile* author,ImVec4* color){
  if(!author||author->vip_level<4||!author->vip)return false;
  int picked=chat_svip_color_level(author->name_color);
  igColorConvertU32ToFloat4(color,ui_social_vip_level_color(picked&&picked<=author->vip_level?picked:author->vip_level));return true;
}
static void vip_glow_text_in(ImDrawList* draw,ImVec2 at,const char* text,const char* end,bool effects,float phase,ImVec4 color); // vip_bonuses.inc
// The level's shimmer over a name just drawn in an SVIP member's colour (the last item).
// Where global_user_link drew the name itself (after the clan tag, before the Discord tag) and its text.
static ImVec2 global_link_at;static const char* global_link_text;
static void chat_svip_glow(const social_snapshot* d,social_id sender){
  ImVec4 color;if(!chat_svip_color(social_get_profile(d,sender),&color)||!global_link_text)return;
  bool effects=social_env&&social_env->usr->usrs.enhanced_visuals;if(!effects)return;
  // Only over the name: the whole label here drew "[TAG] Name" a second time, shifted (B2, 2026-12-05).
  vip_glow_text_in(igGetWindowDrawList(),global_link_at,global_link_text,NULL,true,global_link_at.y,color);
}
static ImVec4 chat_name_color(const social_snapshot* d, social_channel channel, social_id target, social_id sender) {
  if(sender==99999)return (ImVec4){1,.25f,.25f,1};
  const social_profile* author=social_get_profile(d,sender);
  if(channel==SOCIAL_GLOBAL&&author&&author->community_role>0&&(author->hidden_fields&SOCIAL_SHOW_ADMIN_STATUS))return (ImVec4){1,.25f,.25f,1};
  {ImVec4 svip;if(channel!=SOCIAL_TEAM&&chat_svip_color(author,&svip))return svip;}
  // A clan's owner (purple) and admins (red) stand out in that clan's own chat only.
  // old behaviour: in every other chat the highest role held in any clan coloured the name, so the owner of
  // some clan was purple in the global chat, and an admin of one red, like the community's staff.
  social_role role=SOCIAL_MEMBER;
  for(size_t i=0;channel==SOCIAL_TEAM&&i<d->membership_count;i++) {
    const social_membership* member=&d->memberships[i];
    if(member->user_id!=sender || social_is_suspended(member))continue;
    if(member->team_id!=target)continue;
    if(member->role>role)role=member->role;
  }
  return role==SOCIAL_CREATOR?(ImVec4){.76f,.4f,1,1}:role==SOCIAL_ADMIN?(ImVec4){1,.28f,.28f,1}:(ImVec4){.55f,.8f,1,1};
}
static const char* name_of(const social_snapshot* d, social_id id) {
  if(id==99999)return LocalizeText("TEXT_STAFF_EDEEA485");if(id==d->self_id)return LocalizeText("TEXT_YOU_08B04193");
  const social_profile* p = social_get_profile(d, id); return p ? p->name : LocalizeText("TEXT_UNKNOWN_PLAYER_F5A29B32");
}
static bool staff_send_command(const social_command* c);
static bool run(social_command c) {
  if(c.action==SOCIAL_SET_ACTIVE_TEAM&&social_env&&social_env->usr->gdata.conn!=DISCONNECTED)return false;
  if(staff_send_command(&c))c.as_staff=true;
  const char* message=LocalizeText("TEXT_ACTION_COMPLETED_30833CF2");
  switch(c.action) {
    case SOCIAL_SET_REGION:message=LocalizeText("TEXT_REGION_REQUEST_SENT");break;
    case SOCIAL_SEND_FRIEND_REQUEST:message=LocalizeText("TEXT_FRIEND_REQUEST_SENT_C32E415A");break;
    case SOCIAL_ACCEPT_REQUEST:case SOCIAL_REJECT_REQUEST: {
      const social_snapshot* d=social_service_get(&service);
      social_request_type type=SOCIAL_FRIEND_REQUEST;
      for(size_t i=0;i<d->request_count;i++)if(d->requests[i].id==c.item_id)type=d->requests[i].type;
      message=c.action==SOCIAL_ACCEPT_REQUEST?(type==SOCIAL_FRIEND_REQUEST?LocalizeText("TEXT_FRIEND_REQUEST_ACCEPTED_7E7EE1C6"):type==SOCIAL_APPLICATION?LocalizeText("TEXT_TEAMMATE_ACCEPTED_137FDD2A"):type==SOCIAL_DEV_FEATURE_REQUEST?LocalizeText("SERVER_REQUEST_ACCEPTED_CE48AD91"):LocalizeText("TEXT_TEAM_INVITATION_ACCEPTED_CA5F9803")):
        (type==SOCIAL_FRIEND_REQUEST?LocalizeText("TEXT_FRIEND_REQUEST_REJECTED_0CAB4A77"):type==SOCIAL_APPLICATION?LocalizeText("TEXT_TEAM_APPLICATION_DENIED_BA5F3E37"):type==SOCIAL_DEV_FEATURE_REQUEST?LocalizeText("SERVER_REQUEST_REJECTED_21B36B60"):LocalizeText("TEXT_TEAM_INVITATION_DECLINED_FF2D8195"));break;
    }
    case SOCIAL_REMOVE_FRIEND:message=LocalizeText("TEXT_FRIEND_REMOVED_D50E65FC");break;
    case SOCIAL_SEND_MESSAGE:message=LocalizeText("TEXT_MESSAGE_SENT_44BF5CB3");break;
    case SOCIAL_CREATE_TEAM:message=LocalizeText("TEXT_TEAM_CREATED_42B40B7C");break;
    case SOCIAL_JOIN_TEAM:message=LocalizeText("TEXT_JOIN_REQUEST_SENT_F5B187DF");break;
    case SOCIAL_INVITE_USER:message=LocalizeText("TEXT_TEAM_INVITATION_SENT_007D6429");break;
    case SOCIAL_REMOVE_MEMBER:message=LocalizeText("TEXT_TEAM_MEMBER_REMOVED_B6D84F8F");break;
    case SOCIAL_SUSPEND_MEMBER:message=c.duration_seconds?LocalizeText("TEXT_TEAM_MEMBER_SUSPENDED_080248BE"):LocalizeText("TEXT_SUSPENSION_LIFTED_B8E035B8");break;
    case SOCIAL_PROMOTE_ADMIN:message=LocalizeText("TEXT_MEMBER_PROMOTED_TO_ADMIN_E289CE9B");break;
    case SOCIAL_DEMOTE_ADMIN:message=LocalizeText("TEXT_ADMIN_DEMOTED_TO_MEMBER_8E644AF8");break;
    case SOCIAL_MARK_READ:message=LocalizeText("TEXT_NOTIFICATIONS_MARKED_READ_35C5588C");break;
    case SOCIAL_SUBMIT_SKIN:message=LocalizeText("TEXT_SKIN_SUBMITTED_7388080D");break;
    case SOCIAL_VOTE_SKIN:message=c.value?LocalizeText("TEXT_SKIN_VOTE_UPDATED_FE873EE6"):LocalizeText("TEXT_SKIN_VOTE_REMOVED_9A0F1734");break;
    case SOCIAL_SET_INVITE_POLICY:message=LocalizeText("TEXT_INVITATION_PERMISSIONS_UPDATED_823050C0");break;
    case SOCIAL_SET_PRIVACY:message=LocalizeText("TEXT_PRIVACY_SETTINGS_SAVED_1CBDEABF");break;
    case SOCIAL_SET_ACTIVE_TEAM:message=LocalizeText("TEXT_ACTIVE_CLAN_UPDATED_6B799B64");break;
    case SOCIAL_MARK_CHAT_READ:break;
    case SOCIAL_UPDATE_PRESENCE:break;
    case SOCIAL_SHARE_PARTY:message=LocalizeText("TEXT_PARTY_SHARED");break;
    case SOCIAL_JOIN_PARTY_CARD:message=LocalizeText("TEXT_PARTY_JOINED");break;
  }
  bool ok=social_service_execute(&service,&c);
  // What the game reports by itself (presence, a chat read) fails without a word: the player asked
  // for nothing. The end of a game has a message of its own (see ui_social_record_death).
  if(!ok&&c.action!=SOCIAL_UPDATE_PRESENCE && c.action!=SOCIAL_PARTY_RADAR && c.action!=SOCIAL_MARK_CHAT_READ && c.action!=SOCIAL_FINISH_GAME && c.action!=SOCIAL_SKIN_USE && c.action!=SOCIAL_INVENTORY_SEEN)show_toast(ok?message:service.error[0]?service.error:LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),!ok);
  return ok;
}
#include "social_region.inc"
static void reset_endpoint_views(void);
static void ds_reset(void);
static void reset_social_account_views(void) {
  ds_reset();
  clan_comp_open=false;
  profile_open=dm_open=teams_open=dashboard_open=notices_open=my_profile_open=team_chat_open=false;
  new_chat_open=false;new_chat_search[0]=0;last_chat_search[0]=0;invite_search_team=0;applications_focus=false;
  staff_pinned=ticket_open=false;ticket_id=suspend_member=kick_member=0;
  admin_open=create_clan_open=clan_submitting=account_pending=false;
  report_message_id=moderation_user=rename_display_user=0;report_reason[0]=mute_reason[0]=0;
  account_name[0]=account_handle[0]=0;
  account_streamer=false;
  free(clan_icon_upload);free(clan_banner_upload);clan_icon_upload=clan_banner_upload=NULL;
  profile_id=dm_id=team_id=chat_team_id=0;regional_input[0]=global_input[0]=team_input[0]=dm_input[0]=party_input[0]=0;
  friends_expanded=false;global_user_limit=30;last_presence=0;
  reset_achievement_window();
  show_toast(LocalizeText("TEXT_SWITCHING_SOCIAL_ACCOUNT_8429B2B6"),false);
}
static void account_prefs_leave(void);
static void client_data_leave(void);
// A switch of account reports the start again, so the new account is linked with this install (backend installs.go).
static bool launch_report_again;
static void debug_switch_account(unsigned slot) {
 client_data_leave();
 if(!social_identity_debug_select(slot)){show_toast(LocalizeText("TEXT_COULD_NOT_SAVE_DEBUG_ACCOUNT_SELECTION_ECE0CE6A"),true);return;}
 social_service_restart(&service);reset_social_account_views();launch_report_again=true;
}
bool ui_social_can_change_endpoint(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 return social_service_can_set_endpoint(&service);
#else
 return false;
#endif
}
bool ui_social_change_endpoint(const char* origin){
 if(!ui_social_can_change_endpoint())return false;
 if(!social_service_set_endpoint(&service,origin)){show_toast(service.error,true);return false;}
 reset_endpoint_views();reset_social_account_views();return true;
}
static void debug_accounts_menu(void) {
  if(igButton(LocalizeLabel("TEXT_DEBUG_ACCOUNTS_93DE7561"),(ImVec2){0,0}))igOpenPopup_Str(LocalizeLabel("TEXT_DEBUG_ACCOUNTS_93DE7561"),0);
  if(igBeginPopup(LocalizeLabel("TEXT_DEBUG_ACCOUNTS_93DE7561"),0)) {
    igText("%s",LocalizeText("TEXT_LOCAL_TEST_ACCOUNTS_3ED495E0"));igSeparator();
    const social_profile* me=social_get_profile(&service.cache,service.cache.self_id);
    bool admin=me&&me->community_role>=2;
    igBeginDisabled(!service.cache.available);
    if(igCheckbox(LocalizeLabel("TEXT_ADMIN_C1C224B0"),&admin))run((social_command){.action=SOCIAL_DEBUG_ADMIN,.value=admin});
    igEndDisabled();igTextDisabled("%s",LocalizeText("TEXT_REQUIRES_LOCAL_BACKEND_DEBUG_ACCOUNTS_24A6F270"));
    igTextDisabled("%s",LocalizeText("TEXT_SWITCHING_CANCELS_QUEUED_SOCIAL_ACTIONS_080F99E7"));
    unsigned current=service.debug_slot;
    for(unsigned slot=0;slot<SOCIAL_DEBUG_ACCOUNTS;slot++) {
      social_session account;bool valid=social_identity_debug_read(slot,&account);
      if(!valid||!account.user_id)continue;
      char label[96];snprintf(label,sizeof(label),LocalizeText("TEXT_USER_8F82F0CE"),slot==0?LocalizeText("TEXT_ORIGINAL_ACCOUNT_EFF60C62"):LocalizeText("TEXT_TEST_ACCOUNT_7E8AB922"),slot,account.user_id);
      if(igSelectable_Bool(label,slot==current,0,(ImVec2){0,0})&&slot!=current){debug_switch_account(slot);igCloseCurrentPopup();}
    }
    igSeparator();int free_slot=social_identity_debug_free_slot();
    igBeginDisabled(free_slot<0||!service.cache.available);
    if(igButton(LocalizeLabel("TEXT_CREATE_NEW_ACCOUNT_0E24EC84"),(ImVec2){0,0})){debug_switch_account((unsigned)free_slot);igCloseCurrentPopup();}
    igEndDisabled();
    if(free_slot<0)igTextDisabled("%s",LocalizeText("TEXT_ALL_8_LOCAL_SLOTS_ARE_IN_USE_A246B954"));
    else igTextDisabled("%s",LocalizeText("TEXT_EXISTING_ACCOUNTS_ARE_PRESERVED_CONNECT_FIRST_TO_CREAT_5EB919F0"));
    igEndPopup();
  }
}
static void date_text(time_t value, char* out, size_t size) {
  // Up to ten hours old: how long ago instead of the date.
  long long age=(long long)time(NULL)-(long long)value;
  if(value>0&&age>=0&&age<36000){int hours=(int)(age/3600),minutes=(int)(age%3600/60);
    if(age<60)snprintf(out,size,"%s",LocalizeText("TEXT_TIME_JUST_NOW"));
    else if(!hours)snprintf(out,size,LocalizeText("TEXT_TIME_MINUTES_AGO"),minutes);
    else if(!minutes)snprintf(out,size,LocalizeText("TEXT_TIME_HOURS_AGO"),hours);
    else snprintf(out,size,LocalizeText("TEXT_TIME_HOURS_MINUTES_AGO"),hours,minutes);
    return;}
  struct tm* t = localtime(&value); if (t) strftime(out, size, "%Y-%m-%d %H:%M", t); else snprintf(out, size, LocalizeText("TEXT_UNKNOWN_B764CDC0"));
}
static void day_separator(time_t value,char previous[24]){char day[24];struct tm local;struct tm* p=localtime(&value);if(!p)return;local=*p;strftime(day,sizeof(day),"%d.%m.%Y",&local);if(!strcmp(day,previous))return;snprintf(previous,24,"%s",day);time_t now=time(NULL);p=localtime(&now);if(p&&p->tm_year==local.tm_year&&p->tm_yday==local.tm_yday)snprintf(day,sizeof(day),"%s",LocalizeText("TEXT_TODAY_2B065C7C"));igSeparatorText(day);}
bool ui_social_submit_skin(const char* name,const char* code,int accessory,social_id tag,int ntl_tag) {
  if(!name||strspn(name," \t\r\n")==strlen(name)||!code||!code[0]){skin_required=true;show_toast(LocalizeText("TEXT_THIS_IS_A_REQUIRED_FIELD_55F61EF2"),true);return false;}skin_required=false;
  // Cosmetics go with it (backend skin_usage.go): value = accessory + 1, item_id = a public tag, channel = NTL tag + 1.
  return run((social_command){.action=SOCIAL_SUBMIT_SKIN,.text=name,.code=code,.value=accessory>=0&&accessory<NUM_ACCESSORIES?accessory+1:0,.item_id=ntl_tag>=0?0:tag,.channel=(social_channel)(ntl_tag>=0?ntl_tag+1:0)});
}
// The tag the player wears now, as a skin may be submitted with it: a public custom tag (*tag) or an NTL MOD tag
// (*ntl). *blocked: they wear a tag that cannot go with a skin (private, or not open to everyone).
void ui_social_worn_tag_for_skin(social_id* tag,int* ntl,bool* blocked){
  const social_snapshot* d=social_service_get(&service);const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;
  *tag=0;*ntl=-1;*blocked=false;
  const social_snake_tag* worn=me&&me->tag?social_get_tag(d,me->tag):NULL;
  if(worn&&!worn->deleted&&worn->has_picture){if(!worn->private_tag&&!worn->pending&&worn->access==SOCIAL_TAG_EVERYONE)*tag=worn->id;else *blocked=true;return;}
  *ntl=ui_ntl_tag_worn();
}
// When an offline player was last online: Just now, 10m ago, 3 hours ago, Today, Yesterday, 5 days ago.
static void last_online_tooltip(const social_profile* p){
  if(!p||p->online||p->last_online<=0)return;
  time_t then=(time_t)p->last_online,now=time(NULL);long long age=(long long)now-(long long)then;if(age<0)age=0;
  char when[64];struct tm day_then={0},day_now={0};struct tm* local=localtime(&then);if(local)day_then=*local;local=localtime(&now);if(local)day_now=*local;
  // Whole days between the two dates, whatever the hour.
  day_then.tm_hour=day_now.tm_hour=12;day_then.tm_min=day_now.tm_min=day_then.tm_sec=day_now.tm_sec=0;day_then.tm_isdst=day_now.tm_isdst=-1;
  int days=(int)((mktime(&day_now)-mktime(&day_then)+43200)/86400);
  if(age<60)snprintf(when,sizeof(when),"%s",LocalizeText("TEXT_TIME_JUST_NOW"));
  else if(age<3600)snprintf(when,sizeof(when),LocalizeText("TEXT_AGO_MINUTES"),(int)(age/60));
  else if(age<2*3600)snprintf(when,sizeof(when),"%s",LocalizeText("TEXT_AGO_HOUR"));
  else if(age<6*3600)snprintf(when,sizeof(when),LocalizeText("TEXT_AGO_HOURS"),(int)(age/3600));
  else if(days<=0)snprintf(when,sizeof(when),"%s",LocalizeText("TEXT_TODAY_2B065C7C"));
  else if(days==1)snprintf(when,sizeof(when),"%s",LocalizeText("TEXT_KILLCAM_YESTERDAY"));
  else snprintf(when,sizeof(when),LocalizeText("TEXT_AGO_DAYS"),days);
  igSetTooltip(LocalizeText("TEXT_LAST_ONLINE"),when);
}
static void duration(int64_t seconds, char* out, size_t size) {
  if (seconds < 0) seconds = 0;
  snprintf(out, size, LocalizeText("TEXT_H_M_S_D2EB6949"), (long long)(seconds / 3600), (long long)(seconds / 60 % 60), (long long)(seconds % 60));
}
// A profile opened from a window drawn after the social ones (the Clip Repository's, over the whole screen) is put in
// front of it for its first frames (ui_social_front_after_clips); else it opened behind it, unseen.
static int profile_front_until;
// The Clan Member Card opened on the Community Leaderboard screen (its claimable clan pages cover it all): kept in
// front of it while open, until a profile opens from the card (clan_competition.inc).
static bool clan_comp_keep_front;
static int clan_comp_front_until;
static void open_profile(social_id id) { if(clip_profile_context){clip_profile_overlay=true;clip_profile_pending=true;}else if(!clip_profile_draw)clip_profile_overlay=false;profile_id = id; raise_window(&profile_open); profile_front_until = igGetFrameCount() + 2; clan_comp_keep_front = false; }
static int dashboard_front_until;
static void draw_profile(void);
void ui_social_front_after_clips(void) {
  if(clip_profile_overlay){
    if(clip_profile_pending){igOpenPopup_Str("##clip_profile_popup",0);clip_profile_pending=false;}
    clip_profile_draw=true;draw_profile();clip_profile_draw=false;
    if(!profile_open)clip_profile_overlay=false;
  }

  if (clan_comp_open && (clan_comp_keep_front || igGetFrameCount() <= clan_comp_front_until)) {
    ImGuiWindow* w = igFindWindowByName(LocalizeLabel("TEXT_CLAN_COMP_CARD"));
    if (w) igBringWindowToDisplayFront(w);
  }
  if (!clip_profile_overlay && profile_open && igGetFrameCount() <= profile_front_until) {
    ImGuiWindow* w = igFindWindowByName(LocalizeLabel("TEXT_PLAYER_PROFILE_7EC4B5BC"));
    if (w) igBringWindowToDisplayFront(w);
  }
  if (dashboard_open && igGetFrameCount() <= dashboard_front_until) {
    ImGuiWindow* w = igFindWindowByName(LocalizeLabel("TEXT_TEAM_DASHBOARD_F51E1464"));
    if (w) igBringWindowToDisplayFront(w);
  }
}
// A clan's dashboard, from a window drawn after the social ones (the server page): in front of it.
void ui_social_open_clan(unsigned team) {
  if (!team) return;
  team_id = team; social_open = true; raise_window(&dashboard_open);
  dashboard_front_until = igGetFrameCount() + 2;
}
// Action errors are shown by the transient toast, never as a sticky label.
static bool can_offer_invite(const social_snapshot* d,social_id team,social_id user) {
  const social_team* clan=social_get_team(d,team);if(!clan||clan->pending_review)return false;
  return user!=d->self_id && !own_block(d,user)&&!other_block(d,user)&&social_get_profile(d,user) &&
    social_can_invite(d,team,d->self_id) && !social_get_membership(d,team,user);
}
static bool invite_pending(const social_snapshot* d,social_id team,social_id user){for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_INVITATION&&d->requests[i].team_id==team&&d->requests[i].recipient_id==user)return true;return false;}
static void user_context(social_id id){if(igIsItemHovered(0)&&igIsMouseClicked_Bool(ImGuiMouseButton_Right,false)){context_user=id;igGetMousePos(&context_pos);}}
static bool badges_hidden(void);
static void name_badges(const social_snapshot* d,const social_profile* p,bool chat);
// The link gives way to what is drawn over its edge after it (a chat message's mention, just under the sender's name).
static void user_link(const social_snapshot* d,social_id id,const char* text){ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);igSetNextItemAllowOverlap();if(igSelectable_Bool(text,false,0,size))open_profile(id);user_context(id);name_badges(d,social_get_profile(d,id),true);}
static bool contains_case_insensitive(const char* text,const char* query) {
  for(;*text;text++) {
    size_t i=0;while(query[i]&&text[i]) {
      unsigned char a=(unsigned char)text[i],b=(unsigned char)query[i];
      if(a>='A'&&a<='Z')a+='a'-'A';if(b>='A'&&b<='Z')b+='a'-'A';
      if(a!=b)break;i++;
    }
    if(!query[i])return true;
  }return !query[0];
}
static bool chat_search_matches(const social_profile* p,const char* query) {
  char id[16];snprintf(id,sizeof(id),"%u",p->id);
  if(query[0]=='@')query++;
  return contains_case_insensitive(p->name,query)||contains_case_insensitive(p->handle,query)||contains_case_insensitive(id,query);
}
static bool request_visible(const social_snapshot* d, const social_request* r) {
  // A developer feature is given by any community developer, the one asking too.
  if (r->type == SOCIAL_DEV_FEATURE_REQUEST) { const social_profile* me = social_get_profile(d, d->self_id); return me && me->community_role >= 3; }
  return r->type == SOCIAL_APPLICATION ? social_can_manage(d, r->team_id, d->self_id, r->actor_id, SOCIAL_ACCEPT_REQUEST) : r->recipient_id == d->self_id;
}
static int incoming_clan_invites(const social_snapshot* d){if(!notification_enabled(d,4))return 0;int n=0;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_INVITATION&&d->requests[i].recipient_id==d->self_id)n++;return n;}
static void request_row(const social_request* r) {
  igPushID_Int((int)r->id);
  if (colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"),true)) run((social_command){.action=SOCIAL_ACCEPT_REQUEST,.item_id=r->id});
  igSameLine(0,-1);
  if (colored_action(r->type==SOCIAL_INVITATION?LocalizeLabel("TEXT_DENY_05A2D733"):LocalizeLabel("TEXT_REJECT_AB604A36"),false)) run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=r->id});
  igPopID();
}
static float action_width(const char* label);
static void draw_picture(const uint32_t* pixels,int w,int h,ImVec2 pos,ImVec2 size);
static bool gif_avatar_draw(const char* url,ImVec2 center,float radius);static const char* gif_avatar_address(const social_profile* p,char* out,size_t size);
#include "decoration_fx.inc"
#include "profile_decorations.inc"
static void draw_avatar(const social_snapshot* d,const social_profile* p,ImVec2 center,float radius) {
  if(!p)return;ImDrawList* draw=igGetWindowDrawList();
  const social_team* clan=!strcmp(p->handle,"clan")?social_get_team(d,p->id):NULL;
  dfx_sync(d->decoration_revision,false);
  if(clan&&clan->has_icon){
    dfx_avatar(draw,center,radius,p->decoration_ids[0],true);
    draw_picture(clan->icon,64,64,(ImVec2){center.x-radius,center.y-radius},(ImVec2){radius*2,radius*2});
    decoration_avatar(draw,center,radius,dfx_template(p->decoration_ids[0],p->decorations[0]),p->decoration_colors[0]);dfx_avatar(draw,center,radius,p->decoration_ids[0],false);
    return;}
  dfx_avatar(draw,center,radius,p->decoration_ids[0],true);
  // A VIP member's animated picture, once it is loaded; their still one until then.
  char gif_address[SOCIAL_TEXT];
  if(p->avatar_gif[0]&&gif_avatar_draw(gif_avatar_address(p,gif_address,sizeof(gif_address)),center,radius)){}
  else if(p->has_avatar)draw_picture(p->avatar,64,64,(ImVec2){center.x-radius,center.y-radius},(ImVec2){radius*2,radius*2});
  else {
  ImDrawList_AddCircleFilled(draw,center,radius,igColorConvertFloat4ToU32((ImVec4){p->avatar_color[0],p->avatar_color[1],p->avatar_color[2],1}),32);
  unsigned char first=(unsigned char)p->name[0];int bytes=first<32||first==127?0:first<0x80?1:(first&0xe0)==0xc0?2:(first&0xf0)==0xe0?3:(first&0xf8)==0xf0?4:0;
  char initial[5]={0};for(int k=0;k<bytes&&p->name[k];k++)initial[k]=p->name[k];if(!initial[0])initial[0]='?';
  ImVec2 size;igCalcTextSize(&size,initial,NULL,false,-1);
  ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-size.x/2,center.y-size.y/2},0xffffffff,initial,NULL);
  }
  decoration_avatar(draw,center,radius,dfx_template(p->decoration_ids[0],p->decorations[0]),p->decoration_colors[0]);
  dfx_avatar(draw,center,radius,p->decoration_ids[0],false);
  if(!avatar_hide_presence){
    ImVec2 dot={center.x+radius*.7f,center.y+radius*.7f};
    ImDrawList_AddCircleFilled(draw,dot,6,igColorConvertFloat4ToU32((ImVec4){.11f,.14f,.17f,1}),16);
    ImDrawList_AddCircleFilled(draw,dot,4,igColorConvertFloat4ToU32(!social_field_visible(p,d->self_id,SOCIAL_HIDE_ONLINE)?(ImVec4){.55f,.55f,.55f,1}:p->online?(ImVec4){.3f,1,.4f,1}:(ImVec4){1,.3f,.3f,1}),16);
    // The mouse on a red dot: when the player was last online.
    if(!p->online&&p->last_online>0&&igIsMouseHoveringRect((ImVec2){dot.x-7,dot.y-7},(ImVec2){dot.x+7,dot.y+7},true)&&igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))last_online_tooltip(p);
  }
}
static void message_badge(ImVec2 pos,int count) {
  if(count<=0)return;ImDrawList* draw=igGetWindowDrawList();
  char label[12];snprintf(label,sizeof(label),"%d",count>99?99:count);ImVec2 size;igCalcTextSize(&size,label,NULL,false,-1);
  ImVec2 center={pos.x+12,pos.y+5};float radius=size.x/2+1.5f;if(radius<9)radius=9;
  ImDrawList_AddCircleFilled(draw,center,radius,igColorConvertFloat4ToU32((ImVec4){.9f,.15f,.2f,1}),24);
  ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-size.x/2,center.y-size.y/2},0xffffffff,label,NULL);
}
#include "discord_icon_data.inc"
static texture* discord_icon;static VkDescriptorSet discord_icon_set;
static texture* partner_shortcut_icon;static VkDescriptorSet partner_shortcut_icon_set;
static texture* repo_icon;
static VkDescriptorSet repo_icon_set;
static void load_repo_icon(tenv* env){if(!repo_icon&&env->ctx&&env->usr->r){repo_icon=create_menu_background_texture(env->ctx,"app/res/icons/skin_repo.png");if(repo_icon)repo_icon_set=igImplVulkan_AddTexture(env->usr->r->linear_sampler,repo_icon->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);}}
// Draws the Skin Repository snake icon on the button drawn last, left of its centred label; upload adds a red arrow on the icon's top right corner.
static void repository_icon(tenv* env,const char* label,int mark);
void ui_social_repository_icon(tenv* env,const char* label,bool upload){repository_icon(env,label,upload?1:0);}
void ui_social_my_skins_icon(tenv* env,const char* label,int count){repository_icon(env,label,2);ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);message_badge((ImVec2){end.x-16,start.y+2},count);}
// mark: 0 none, 1 a red upload arrow, 2 a pencil.
static void repository_icon(tenv* env,const char* label,int mark) {
  load_repo_icon(env);if(!repo_icon_set)return;
  ImVec2 min,max,text;igGetItemRectMin(&min);igGetItemRectMax(&max);igCalcTextSize(&text,label?label:"",NULL,true,-1);
  float side=max.y-min.y-6,x=label?fmaxf(min.x+4,(min.x+max.x-text.x)*.5f-side-8):min.x+6,y=min.y+3;ImDrawList* draw=igGetWindowDrawList();
  ImU32 tint=igGetColorU32_Col(ImGuiCol_Text,1)|0xffffff;
  ImDrawList_AddImageRounded(draw,(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)repo_icon_set},(ImVec2){x,y},(ImVec2){x+side,y+side},(ImVec2){0,0},(ImVec2){1,1},tint,4,0);
  if(!mark)return;
  float a=side*.19f;ImVec2 c={x+side,y+a*1.1f};ImU32 red=(tint&0xff000000)|0x3030f0,edge=tint&0xff000000;
  if(mark==2){
    // A pencil leaning to the top right, its point at the bottom left.
    ImVec2 butt={c.x+a*1.1f,c.y-a*1.1f},neck={c.x-a*.5f,c.y+a*.5f},point={c.x-a*1.3f,c.y+a*1.3f};float half=a*.3f;
    ImDrawList_AddLine(draw,butt,neck,edge,a*.8f+2);
    ImDrawList_AddTriangleFilled(draw,(ImVec2){point.x-1.5f,point.y+1.5f},(ImVec2){neck.x-half-1.5f,neck.y-half-1.5f},(ImVec2){neck.x+half+1.5f,neck.y+half+1.5f},edge);
    ImDrawList_AddLine(draw,butt,neck,(tint&0xff000000)|0x30c0f0,a*.8f);
    ImDrawList_AddTriangleFilled(draw,point,(ImVec2){neck.x-half,neck.y-half},(ImVec2){neck.x+half,neck.y+half},(tint&0xff000000)|0xb0d8f0);
    return;
  }
  ImDrawList_AddRectFilled(draw,(ImVec2){c.x-a*.4f-1,c.y-1},(ImVec2){c.x+a*.4f+1,c.y+a*1.1f+1},edge,0,0);
  ImDrawList_AddTriangleFilled(draw,(ImVec2){c.x,c.y-a*1.1f-2},(ImVec2){c.x-a-2,c.y+1},(ImVec2){c.x+a+2,c.y+1},edge);
  ImDrawList_AddRectFilled(draw,(ImVec2){c.x-a*.4f,c.y-1},(ImVec2){c.x+a*.4f,c.y+a*1.1f},red,0,0);
  ImDrawList_AddTriangleFilled(draw,(ImVec2){c.x,c.y-a*1.1f},(ImVec2){c.x-a,c.y},(ImVec2){c.x+a,c.y},red);
}
bool ui_social_repository_button(tenv* env,float width){
 const social_snapshot* d=social_service_get(&service);igBeginDisabled(env->usr->gdata.conn!=DISCONNECTED);
 bool clicked=igButton("##skin_repository_button",(ImVec2){width,0});ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);float side=high.y-low.y-6;
 repository_icon(env,NULL,0);const char* text=LocalizeText("TEXT_SKIN_REPOSITORY_6B109EF9");ImVec2 start={low.x+side+14,low.y+(high.y-low.y-igGetFontSize())*.5f};float right=fmaxf(start.x,high.x-26);
 igRenderTextEllipsis(igGetWindowDrawList(),start,(ImVec2){right,high.y},right,text,NULL,NULL);if(igIsItemHovered(0))igSetTooltip("%s",text);
 message_badge((ImVec2){high.x-22,low.y+2},(int)(d->skin_total>d->skin_count?d->skin_total:d->skin_count));igEndDisabled();
 if(clicked){repository_return=env->usr->gdata.curr_screen;env->usr->gdata.curr_screen=SKIN_REPOSITORY;}return clicked;
}

static bool notification_enabled(const social_snapshot* d,int bit){const social_profile* me=social_get_profile(d,d->self_id);return !me||!(me->hidden_fields&(1u<<(11+bit)));}
static int unread_mentions(const social_snapshot* d,int channel){if(!notification_enabled(d,9))return 0;int count=0;for(size_t i=0;i<d->message_count;i++){const social_message* m=&d->messages[i];if(m->read||m->sender_id==d->self_id||(channel>=0&&m->channel!=channel)||own_block(d,m->sender_id)||other_block(d,m->sender_id))continue;if(m->reply.id&&!m->reply.deleted&&m->reply.sender==d->self_id){count++;continue;}for(size_t k=0;k<m->mention_count;k++)if(m->mentions[k].user==d->self_id){count++;break;}}return count;}
static int raw_unread_chat(const social_snapshot* d,social_channel channel,social_id target) {
  int count=0;
  for(size_t i=0;i<d->message_count;i++) {
    const social_message* m=&d->messages[i];
    if(m->channel==channel && !m->read && (m->system||m->sender_id!=d->self_id) &&
       (channel==SOCIAL_GLOBAL || channel==SOCIAL_REGIONAL || (channel==SOCIAL_TEAM||channel==SOCIAL_PARTY||channel==SOCIAL_STAFF||channel==SOCIAL_TICKET?m->target_id==target:(m->target_id==d->self_id && m->sender_id==target)||(m->system&&m->sender_id==d->self_id&&m->target_id==target))))count++;
  }
  return count;
}
static int unread_chat(const social_snapshot* d,social_channel channel,social_id target){if((channel<=SOCIAL_DM||channel==SOCIAL_REGIONAL)&&!notification_enabled(d,(channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL)?1:channel==SOCIAL_TEAM?2:0))return 0;return raw_unread_chat(d,channel,target);}
static int unread_channel(const social_snapshot* d,social_channel channel) {
  if(channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL)return unread_chat(d,channel,0);
  int count=0;
  if(channel==SOCIAL_STAFF){for(size_t i=0;i<d->message_count;i++)if(d->messages[i].channel==SOCIAL_STAFF&&!d->messages[i].read)count++;return count;}
  if(channel==SOCIAL_TICKET){for(size_t i=0;i<d->message_count;i++)if(d->messages[i].channel==SOCIAL_TICKET&&!d->messages[i].read)count++;return count;}
  if(channel==SOCIAL_DM)for(size_t i=0;i<d->user_count;i++)count+=unread_chat(d,channel,d->users[i].id);
  if(channel==SOCIAL_PARTY){const social_party* party=user_party(d,d->self_id);return party?unread_chat(d,channel,party->id):0;}
  if(channel==SOCIAL_TEAM)for(size_t i=0;i<d->team_count;i++) {
    const social_membership* member=social_get_membership(d,d->teams[i].id,d->self_id);
    if(member && !social_is_suspended(member))count+=unread_chat(d,channel,d->teams[i].id);
  }
  return count;
}
static int pending_applications(const social_snapshot* d,social_id team) {
  if(!notification_enabled(d,5))return 0;
  int count=0;
  for(size_t i=0;i<d->request_count;i++) {
    const social_request* r=&d->requests[i];
    if(r->type==SOCIAL_APPLICATION && (!team||r->team_id==team) &&
       social_can_manage(d,r->team_id,d->self_id,r->actor_id,SOCIAL_ACCEPT_REQUEST))count++;
  }return count;
}
// The Social button as the website's logo: a button's height, its frame lit when hovered, the badge on it.
static bool logo_button(int count){
 float side=fmaxf(36,igGetFrameHeight());ImVec2 at;igGetCursorScreenPos(&at);
 bool clicked=igInvisibleButton("###social_logo",(ImVec2){side,side},0),hovered=igIsItemHovered(0);
 ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+side,at.y+side};
 ImDrawList_AddRectFilled(draw,at,end,hovered?0xff554c29:0xff3e3b24,side*.28f,0);
 ImVec2 v;ImFont_CalcTextSizeA(&v,igGetFont(),side*.88f,1e30f,0,"v",NULL,NULL);
 ImVec2 text={at.x+(side-v.x)*.5f,at.y+(side-v.y)*.5f-side*.08f};
 ImDrawList_AddText_FontPtr(draw,igGetFont(),side*.88f,text,0xffc7cd57,"v",NULL,0,NULL);text.x+=1;ImDrawList_AddText_FontPtr(draw,igGetFont(),side*.88f,text,0xffc7cd57,"v",NULL,0,NULL);
 if(count)toolbar_bubble((ImVec2){end.x-1,at.y+1},count);
 if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_SOCIAL_F1B7505A"));}return clicked;
}
static bool application_button(const char* name,int count) {
  char label[128];snprintf(label,sizeof(label),"%s%s###%s",name,count?"       ":"",LocalizeStableID(name));
  bool clicked=igButton(label,(ImVec2){0,0});
  if(count) {
    ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);
    message_badge((ImVec2){end.x-24,start.y-1},count);
    if(igIsItemHovered(0))igSetTooltip(LocalizeText("TEXT_PENDING_ITEM_9ACC9D52"),count,count==1?"":"s");
  }return clicked;
}
// Whether the Private Chat tab currently lists a conversation with this player:
// there are messages, and the player has not hidden it.
static bool private_conversation_listed(const social_snapshot* d,social_id other) {
  const social_message* latest=NULL;
  for(size_t i=0;i<d->message_count;i++){const social_message* m=&d->messages[i];if(m->channel==SOCIAL_DM&&((m->sender_id==other&&m->target_id==d->self_id)||(m->sender_id==d->self_id&&m->target_id==other))&&(!latest||m->id>latest->id))latest=m;}
  return latest&&conversation_pref_for(other)&&!conversation_hidden(other,latest);
}
// The icon in front of a main tab's name, and its colour (0 for the text colour).
static ImWchar tab_icon(const char* name,ImU32* color) {
  *color=0;
  if(!strcmp(name,LocalizeText("TEXT_ALL_USERS_741CF594")))return 0xe972;
  if(!strcmp(name,LocalizeText("TEXT_PRIVATE_CHAT_11BBFF5F"))||!strcmp(name,LocalizeText("TEXT_PRIVATE_C63EB672")))return 0xe96c;
  if(!strcmp(name,LocalizeText("TEXT_GLOBAL_CHAT_A3337D96"))||!strcmp(name,LocalizeText("TEXT_GLOBAL_A258B30F"))||!strcmp(name,LocalizeText("TEXT_REGIONAL_CHAT")))return 0xe9ca;
  if(!strcmp(name,LocalizeText("TEXT_TEAM_CHAT_8801E114"))||!strcmp(name,LocalizeText("TEXT_CLAN_BDA5CE1B"))){*color=0xff80ff66;return 0xe972;}
  // The party chat: the members' icon, in the light blue of the player's own line in the party list.
  if(!strcmp(name,LocalizeText("TEXT_PARTY_CHAT_TAB"))){*color=0xffffb34d;return 0xe972;}
  if(!strcmp(name,LocalizeText("TEXT_RANKING_2EF9D509"))){*color=0xff3bbff2;return 0xe99e;}
  if(!strcmp(name,LocalizeText("TEXT_TICKETS_3D131368"))){*color=0xff4d4dff;return 0xe996;}
  // The clan page: Manage (a wrench) and, inside it, Applications (a member with a tick).
  if(!strcmp(name,LocalizeText("TEXT_MANAGE_5A234448")))return 0xe991;
  // The clans window: My Clans.
  if(!strcmp(name,LocalizeText("TEXT_MY_TEAMS_7EA5D062")))return 0xe972;
  if(!strcmp(name,LocalizeText("TEXT_APPLICATIONS_98E33B0F")))return 0xe975;
  return 0;
}
// A tab with an icon in front of its name, for the tabs that have no count to show. key names both the
// text and the tab (as LocalizeLabel does). The icon is drawn over leading spaces that keep its place.
static bool icon_tab(ImWchar icon,const char* key,ImGuiTabItemFlags flags) {
  char indent[16]="",label[176];ImVec2 blank;igCalcTextSize(&blank," ",NULL,false,-1);
  int spaces=(int)ceilf((igGetFontSize()+6)/fmaxf(1,blank.x));if(spaces>(int)sizeof(indent)-1)spaces=(int)sizeof(indent)-1;memset(indent,' ',(size_t)spaces);indent[spaces]=0;
  snprintf(label,sizeof(label),"%s%s###%s",indent,LocalizeText(key),key);
  bool active=igBeginTabItem(label,NULL,flags);
  ImVec2 start,end;igGetItemRectMin(&start);igGetItemRectMax(&end);char glyph[5];emoji_utf8(icon,glyph);const ImFontGlyph* shape=ImFontBaked_FindGlyph(igGetFontBaked(),icon);
  float side=igGetFontSize()+6,x=start.x+igGetStyle()->FramePadding.x,y=start.y+(end.y-start.y-igGetFontSize())*.5f;
  // icon 0: none is drawn, and the caller draws its own in the room kept for it.
  if(icon&&shape)ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){roundf(x+(side-shape->X0-shape->X1)*.5f-3),roundf(y)},igGetColorU32_Col(ImGuiCol_Text,1),glyph,NULL);
  return active;
}
static bool unread_tab(const char* name,int count) {
  const social_snapshot* d=social_service_get(&service);int channel=-1;if(!strcmp(name,LocalizeText("TEXT_GLOBAL_CHAT_A3337D96"))||!strcmp(name,LocalizeText("TEXT_GLOBAL_A258B30F")))channel=SOCIAL_GLOBAL;else if(!strcmp(name,LocalizeText("TEXT_REGIONAL_CHAT")))channel=SOCIAL_REGIONAL;else if(!strcmp(name,LocalizeText("TEXT_PRIVATE_CHAT_11BBFF5F"))||!strcmp(name,LocalizeText("TEXT_PRIVATE_C63EB672")))channel=SOCIAL_DM;else if(!strcmp(name,LocalizeText("TEXT_TEAM_CHAT_8801E114"))||!strcmp(name,LocalizeText("TEXT_CLAN_BDA5CE1B")))channel=SOCIAL_TEAM;else if(!strcmp(name,LocalizeText("TEXT_TICKETS_3D131368")))channel=SOCIAL_TICKET;else if(!strcmp(name,LocalizeText("TEXT_PARTY_CHAT_TAB")))channel=SOCIAL_PARTY;int mentions=channel>=0?unread_mentions(d,channel):0;if(channel==SOCIAL_DM)mentions+=unread_mentions(d,SOCIAL_STAFF);
  // Leading spaces keep the icon's place; it is drawn over them once the tab has its position.
  ImU32 icon_color=0;ImWchar icon=tab_icon(name,&icon_color);char indent[16]="";
  if(icon){ImVec2 blank;igCalcTextSize(&blank," ",NULL,false,-1);int spaces=(int)ceilf((igGetFontSize()+6)/fmaxf(1,blank.x));if(spaces>(int)sizeof(indent)-1)spaces=(int)sizeof(indent)-1;memset(indent,' ',(size_t)spaces);indent[spaces]=0;}
  char label[176];snprintf(label,sizeof(label),"%s%s%s%s###%s",indent,name,count||channel==SOCIAL_TICKET||(channel==SOCIAL_PARTY&&!mentions&&!ui_settings_seen("PARTY_CHAT"))?"       ":"",mentions?"          ":"",LocalizeStableID(name));
  bool active=igBeginTabItem(label,NULL,(channel>=0&&mention_focus==channel)||(ranking_focus&&!strcmp(name,LocalizeText("TEXT_RANKING_2EF9D509")))?ImGuiTabItemFlags_SetSelected:0);if(active&&!strcmp(name,LocalizeText("TEXT_RANKING_2EF9D509")))ranking_focus=false;if(active&&channel>=0&&mention_focus==channel)mention_focus=-1;
  if(icon) {
    ImVec2 start,end;igGetItemRectMin(&start);igGetItemRectMax(&end);char glyph[5];emoji_utf8(icon,glyph);const ImFontGlyph* shape=ImFontBaked_FindGlyph(igGetFontBaked(),icon);
    float side=igGetFontSize()+6,x=start.x+igGetStyle()->FramePadding.x,y=start.y+(end.y-start.y-igGetFontSize())*.5f;
    if(shape)ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){roundf(x+(side-shape->X0-shape->X1)*.5f-3),roundf(y)},icon_color?icon_color:igGetColorU32_Col(ImGuiCol_Text,1),glyph,NULL);
  }
  if(count) {
    ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);
    message_badge((ImVec2){end.x-23-(mentions?45:0),start.y},count);
  }
  if(mentions){ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);char badge[16];snprintf(badge,sizeof(badge),mentions>=99?"@99+":"@%d",mentions);ImVec2 size;igCalcTextSize(&size,badge,NULL,false,-1);ImVec2 pos={end.x-size.x-7,start.y+2};ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,(ImVec2){pos.x-3,pos.y-1},(ImVec2){pos.x+size.x+3,pos.y+size.y+1},0xff3535dd,5,0);ImDrawList_AddText_Vec2(draw,pos,0xffffffff,badge,NULL);}
  if(channel==SOCIAL_DM&&d&&d->chat_assistant&&!count&&!mentions&&!ui_settings_seen("CHAT_ASSISTANT")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble(hi.x-38,lo.y,igGetTextLineHeight());}
  if(channel==SOCIAL_REGIONAL&&!ui_settings_seen("TEXT_REGIONAL_CHAT")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-38,lo.y,igGetTextLineHeight(),"TEXT_REGIONAL_CHAT");}
  // Party chat (2026-11-21): one New bubble on its tab covers the whole chat; it clears once the chat is shown.
  if(channel==SOCIAL_PARTY&&!count&&!mentions&&!ui_settings_seen("PARTY_CHAT")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-38,lo.y,igGetTextLineHeight(),"PARTY_CHAT");}
  return active;
}
static bool application_tab(const char* name,int count) {
  if((applications_focus||clan_manage_focus)&&(!strcmp(name,LocalizeText("TEXT_MANAGE_5A234448"))||!strcmp(name,LocalizeText("TEXT_APPLICATIONS_98E33B0F")))){char label[100];snprintf(label,sizeof(label),"%s%s###%s",name,count?"       ":"",LocalizeStableID(name));bool active=igBeginTabItem(label,NULL,ImGuiTabItemFlags_SetSelected);if(active&&!strcmp(name,LocalizeText("TEXT_MANAGE_5A234448")))clan_manage_focus=false;if(active&&!strcmp(name,LocalizeText("TEXT_APPLICATIONS_98E33B0F")))applications_focus=false;if(count){ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);message_badge((ImVec2){end.x-23,start.y},count);}return active;}
  bool active=unread_tab(name,count);
  if(count&&igIsItemHovered(0))igSetTooltip(LocalizeText("TEXT_PENDING_CLAN_APPLICATION_7DAE9E6F"),count,count==1?"":"s");
  return active;
}
static void chat_display_name(const social_snapshot* d,social_id user,char* out,size_t size) {
  const social_profile* p=social_get_profile(d,user);
  const social_team* clan=p?social_get_team(d,p->active_team_id):NULL;
  const social_membership* member=clan?social_get_membership(d,clan->id,user):NULL;
  if(clan && member && !social_is_suspended(member) && social_field_visible(p,d->self_id,SOCIAL_HIDE_TEAMS))snprintf(out,size,"[%s] %s",clan->tag[0]?clan->tag:clan->name,name_of(d,user));
  else snprintf(out,size,"%s",name_of(d,user));
  if(user!=d->self_id&&social_are_friends(d,d->self_id,user)){size_t used=strlen(out);snprintf(out+used,size-used,"  \ue971");}
}
// A clan's tag in its colour, clickable as a name is: it opens the clan's window.
static void clan_tag_link(const social_team* clan){
  char tag[80],label[96];snprintf(tag,sizeof(tag),"[%s]",clan->tag[0]?clan->tag:clan->name);snprintf(label,sizeof(label),"%s##clan_tag",tag);
  ImVec2 size;igCalcTextSize(&size,tag,NULL,false,-1);
  igPushStyleColor_Vec4(ImGuiCol_Text,clan_tag_color(clan));bool clicked=igSelectable_Bool(label,false,0,size);igPopStyleColor(1);
  if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
  // Its dashboard is a Social window, drawn only while Social is open: from Top Clans Social is usually closed.
  if(clicked){team_id=clan->id;social_open=true;raise_window(&dashboard_open);}
}
// The DISCORD tag of a Discord dummy (backend chat_bridge_inbound.go): someone writing in the Discord server's
// #global-chat. The game's own Discord logo (the Join Discord button's) and DISCORD in Discord's blue.
static bool discord_icon_ready(void){
 if(!discord_icon&&social_env&&social_env->ctx&&social_env->usr->r){int w,h,c;unsigned char* pixels=stbi_load_from_memory(discord_icon_png,sizeof(discord_icon_png),&w,&h,&c,4);if(pixels){discord_icon=create_texture_from_pixels(social_env->ctx,pixels,w,h);stbi_image_free(pixels);}if(discord_icon)discord_icon_set=igImplVulkan_AddTexture(social_env->usr->r->linear_sampler,discord_icon->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);}
 return discord_icon_set!=0;
}
static float discord_tag_width(void){ImVec2 size;igCalcTextSize(&size,"DISCORD",NULL,false,-1);return size.x+igGetFontSize()+3;}
static void discord_tag(void){
 float side=igGetFontSize();ImVec2 at;igGetCursorScreenPos(&at);
 if(discord_icon_ready()){igDummy((ImVec2){side,side});ImDrawList_AddImage(igGetWindowDrawList(),(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)discord_icon_set},at,(ImVec2){at.x+side,at.y+side},(ImVec2){0,0},(ImVec2){1,1},0xffffffff);igSameLine(0,3);}
 igTextColored((ImVec4){.345f,.396f,.949f,1},"DISCORD");
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DISCORD_DUMMY_TIP"));
}
static void global_user_link(const social_snapshot* d,social_id user,const char* display){const social_profile* p=social_get_profile(d,user);const social_team* clan=p?social_get_team(d,p->active_team_id):NULL;const social_membership* member=clan?social_get_membership(d,clan->id,user):NULL;if(clan&&member&&!social_is_suspended(member)&&social_field_visible(p,d->self_id,SOCIAL_HIDE_TEAMS)){const char* tag=clan->tag[0]?clan->tag:clan->name;clan_tag_link(clan);igSameLine(0,4);display+=strlen(tag)+3;}igGetCursorScreenPos(&global_link_at);global_link_text=display;user_link(d,user,display);if(p&&p->discord){igSameLine(0,6);discord_tag();}}
static ImVec4 achievement_tier_color(int tier);
// A score as the lists show it: in thousands with two decimals (32881 is 32.88k), in the colour of the
// ranking card it would earn: bronze from 50k, silver from 80k, gold from 100k, diamond from 200k.
static void score_label(int score,char* out,size_t size){snprintf(out,size,"%.2fk",floor(score/10.0)/100.0);}
static ImVec4 score_color(int score){return score>=200000?achievement_tier_color(3):score>=100000?achievement_tier_color(2):score>=80000?achievement_tier_color(1):score>=50000?achievement_tier_color(0):(ImVec4){.62f,.68f,.74f,1};}
// After a row's second line (drawn at pos): " | " and the score.
static void score_after(ImDrawList* draw,ImVec2 pos,const char* detail,int score){
  ImVec2 size,bar;igCalcTextSize(&size,detail,NULL,false,-1);igCalcTextSize(&bar," | ",NULL,false,-1);char text[24];score_label(score,text,sizeof(text));
  ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+size.x,pos.y},igColorConvertFloat4ToU32((ImVec4){.62f,.68f,.74f,1})," | ",NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+size.x+bar.x,pos.y},igColorConvertFloat4ToU32(score_color(score)),text,NULL);
}
static bool user_card_actions,conversation_name_action;
static bool card_plain;  // a card over a window of another colour (ui_social_user_card): no background until hovered
static bool user_card_base(const social_snapshot* d,const social_profile* p,const char* subtitle,const social_request* request,int unread) {
  if(!p)return false;
  ImVec2 pos,available;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&available);
  float height=fmaxf(member_controls_height,fmaxf(54,igGetFontSize()*2+18));
  float controls=request?action_width(LocalizeText("TEXT_ACCEPT_89713B9C"))+action_width(LocalizeText("TEXT_REJECT_AB604A36"))+igGetStyle()->ItemSpacing.x+16:member_controls_width;
  bool join=user_card_actions&&!request&&member_controls_width==0&&strcmp(p->handle,"clan")&&p->id!=d->self_id&&user_playing_visible(d,p);if(join)controls+=action_width(LocalizeText("TEXT_JOIN_FD30FE68"))+16;
  const social_party* party=user_party(d,p->id);social_id play_target=party?party->host:p->id;char together_label[120];if(party&&party->host!=p->id){const social_profile* host=social_get_profile(d,party->host);snprintf(together_label,sizeof(together_label),LocalizeText("TEXT_PLAYING_WITH"),host?host->handle:"unknown-user");}else snprintf(together_label,sizeof(together_label),"%s",LocalizeText("TEXT_PLAY_TOGETHER"));
  const social_profile* viewer=social_get_profile(d,d->self_id);const social_profile* party_host=party?social_get_profile(d,party->host):p;bool together=join&&!same_active_clan(d,p)&&viewer&&!(viewer->hidden_fields&3)&&!(p->hidden_fields&SOCIAL_DISABLE_PLAY_TOGETHER)&&party_host&&!(party_host->hidden_fields&SOCIAL_DISABLE_PLAY_TOGETHER)&&!own_block(d,p->id)&&!other_block(d,p->id);float together_width=together?action_width(together_label)+8:0;controls+=together_width;
  if(unread>0)controls+=48;
  float text_width=available.x-controls;if(text_width<54)text_width=54;
  // The custom rounded card paints its own hover state. Suppress the native
  // selectable's expanded square highlight behind it.
  igPushStyleColor_Vec4(ImGuiCol_Header,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_HeaderHovered,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_HeaderActive,(ImVec4){0,0,0,0});
  bool clicked=igSelectable_Bool("##user_card",false,0,(ImVec2){controls>0?text_width:available.x,height});
  igPopStyleColor(3);
  if(strcmp(p->handle,"clan"))user_context(p->id);
  ImVec2 next;igGetCursorScreenPos(&next);
  bool hovered=igIsItemHovered(0);
  ImDrawList* draw=igGetWindowDrawList();
  ImVec2 end={pos.x+available.x,pos.y+height};
  if(!card_plain||hovered)ImDrawList_AddRectFilled(draw,pos,end,igColorConvertFloat4ToU32(igGetStyle()->Colors[hovered?ImGuiCol_ButtonHovered:ImGuiCol_ChildBg]),4,0);
  decoration_panel(draw,pos,end,dfx_template(p->decoration_ids[1],p->decorations[1]),p->decoration_colors[1],false);
  dfx_panel(draw,pos,end,p->decoration_ids[1],2,true);
  ImVec2 center={pos.x+26,pos.y+height/2};
  if(member_card_unknown_avatar)unclaimed_avatar(center,20);else draw_avatar(d,p,center,20);
  if(strcmp(p->handle,"clan")&&(own_block(d,p->id)||other_block(d,p->id))){ImVec2 c={end.x-24,pos.y+height*.5f};ImDrawList_AddCircleFilled(draw,c,9,0xff4545ee,20);ImDrawList_AddLine(draw,(ImVec2){c.x-5,c.y},(ImVec2){c.x+5,c.y},0xffffffff,2);}
  message_badge((ImVec2){end.x-24-(join?action_width(LocalizeText("TEXT_JOIN_FD30FE68"))+16:0),pos.y+3},unread);
  char detail[SOCIAL_TEXT+1];snprintf(detail,sizeof(detail),"%s",subtitle?subtitle:p->handle);
  char card_name[96];snprintf(card_name,sizeof(card_name),"%s",member_card_name?member_card_name:strcmp(p->handle,"clan")?name_of(d,p->id):p->name);
  // The friend icon is drawn apart in the normal font: decoration name fonts have no icon glyphs (showed a "?").
  bool friend_mark=strcmp(p->handle,"clan")&&social_are_friends(d,d->self_id,p->id);
  for(char* c=detail;*c;c++)if(*c=='\n' || *c=='\r')*c=' ';
  ImDrawList_PushClipRect(draw,(ImVec2){pos.x+54,pos.y},(ImVec2){pos.x+text_width-10,end.y},true);
  // A clan's card wears the clan's colour: its name, and a bar down the left edge.
  const social_team* card_clan=!strcmp(p->handle,"clan")?social_get_team(d,p->id):NULL;
  if(card_clan){ImDrawList_PopClipRect(draw);ImDrawList_AddRectFilled(draw,pos,(ImVec2){pos.x+4,end.y},igColorConvertFloat4ToU32(clan_tag_color(card_clan)),4,ImDrawFlags_RoundCornersLeft);ImDrawList_PushClipRect(draw,(ImVec2){pos.x+54,pos.y},(ImVec2){pos.x+text_width-10,end.y},true);}
  ImFont* decorated_name=decoration_name_font(p->decorations[2]);
  if(!card_clan)dfx_name_glow(draw,decorated_name?decorated_name:igGetFont(),igGetFontSize(),(ImVec2){pos.x+54,pos.y+7},card_name,p->decoration_ids[2]);
  ImDrawList_AddText_FontPtr(draw,decorated_name?decorated_name:igGetFont(),igGetFontSize(),(ImVec2){pos.x+54,pos.y+7},
    p->id==99999||card_clan?igColorConvertFloat4ToU32(p->id==99999?(ImVec4){1,.25f,.25f,1}:clan_tag_color(card_clan)):dfx_name_color(p->decoration_ids[2],igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_Text])),card_name,NULL,0,NULL);
  float name_width;{ImVec2 size;ImFont_CalcTextSizeA(&size,decorated_name?decorated_name:igGetFont(),igGetFontSize(),FLT_MAX,0,card_name,NULL,NULL);name_width=size.x;}
  if(friend_mark){ImVec2 size;igCalcTextSize(&size,"  \ue971",NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+54+name_width,pos.y+7},igGetColorU32_Col(ImGuiCol_Text,1),"  \ue971",NULL);name_width+=size.x;}
  ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+54,pos.y+9+igGetFontSize()},igGetColorU32_Col(ImGuiCol_TextDisabled,1),detail,NULL);
  // The score of the game being played, for those who let it be seen.
  if(strcmp(p->handle,"clan")&&p->online&&p->score>0&&social_field_visible(p,d->self_id,SOCIAL_HIDE_SCORE))score_after(draw,(ImVec2){pos.x+54,pos.y+9+igGetFontSize()},detail,p->score);
  ImDrawList_PopClipRect(draw);
  dfx_panel(draw,pos,end,p->decoration_ids[1],2,false);
  if(conversation_name_action&&p->id!=99999){ImVec2 mouse;igGetMousePos(&mouse);bool name_hit=hovered&&mouse.x>=pos.x+54&&mouse.x<=fminf(pos.x+54+name_width,pos.x+text_width-10)&&mouse.y>=pos.y+7&&mouse.y<=pos.y+7+igGetFontSize();if(name_hit){igSetMouseCursor(ImGuiMouseCursor_Hand);if(clicked){open_profile(p->id);clicked=false;}}}
  if(hovered)igSetTooltip(LocalizeText("TEXT__BEB7D70F"),p->name,p->handle,detail);
  if(strcmp(p->handle,"clan")){float x=pos.x+54+name_width+5,side=igGetFontSize();
    // The player's own card carries the whole badge row; the others those that fit beside the name.
    if(p->id==d->self_id){igSetCursorScreenPos((ImVec2){x-5,pos.y+7});igDummy((ImVec2){0,side});name_badges(d,p,false);igSetCursorScreenPos(next);}
    else if(!badges_hidden()){
      if(shown_verified(d,p)&&x+side<pos.x+text_width-10){draw_verified_badge((ImVec2){x,pos.y+7},side);x+=side+4;}
      if(shown_vip(d,p)&&x+side<pos.x+text_width-10){draw_vip_badge_for((ImVec2){x,pos.y+7},side,true,p);x+=side+4;}
      // A champion's badge after those, the global one before the region's, where there is room.
      if(p->global_champion&&x+side<pos.x+text_width-10){draw_champion_badge((ImVec2){x,pos.y+7},side,true,true);x+=side+4;}
      if(p->region_champion&&x+side<pos.x+text_width-10)draw_champion_badge((ImVec2){x,pos.y+7},side,false,true);
    }
  }
  // A click on the VIP diamond opens VIP Bonuses, not the card.
  if(vip_badge_click_frame==igGetFrameCount())clicked=false;
  if(request) {
    igSetCursorScreenPos((ImVec2){end.x-controls+8,pos.y+(height-igGetFrameHeight())/2});
    request_row(request);
    igSetCursorScreenPos(next);
  }
  if(join){igSetCursorScreenPos((ImVec2){end.x-together_width-action_width(LocalizeText("TEXT_JOIN_FD30FE68"))-8,pos.y+(height-igGetFrameHeight())*.5f});igBeginDisabled(!social_env||social_env->usr->gdata.conn!=DISCONNECTED);if(igButton(LocalizeLabel("TEXT_JOIN_FD30FE68"),(ImVec2){0,0}))join_social_server(p->server);igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip(LocalizeText("TEXT_JOIN_DISCONNECT_FROM_YOUR_CURRENT_GAME_FIRST_4375E6E3"),p->server);if(together){igSameLine(0,8);bool full=party&&party->member_count>=10;const social_profile* host=social_get_profile(d,play_target);igBeginDisabled(!self_verified(d)||!p->verified||full||user_party(d,d->self_id)||!user_playing_visible(d,host)||!social_env||game_singleplayer_active()||social_env->usr->gdata.conn!=DISCONNECTED||play_request_pending(d,play_target)||play_cooldown(d,play_target));if(igButton(together_label,(ImVec2){0,0})&&run((social_command){.action=SOCIAL_REQUEST_PLAY,.user_id=play_target})){play_requests_quiet(d,0);play_requested_user=play_target;play_requested_after=0;for(size_t i=0;i<d->play_request_count;i++)if(d->play_requests[i].id>play_requested_after)play_requested_after=d->play_requests[i].id;play_requested_until=igGetTime()+90;}igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){if(!self_verified(d)||!p->verified)error_tooltip(LocalizeText("SERVER_VERIFY_FEATURE"));else if(full)error_tooltip(LocalizeText("SERVER_PARTY_FULL"));else if(play_cooldown(d,play_target)){long left=(long)(play_cooldown(d,play_target)-time(NULL));char wait[160];snprintf(wait,sizeof(wait),LocalizeText("TEXT_PLAY_COOLDOWN"),left/60,left%60);error_tooltip(wait);}else if(play_request_pending(d,play_target))error_tooltip(LocalizeText("SERVER_PLAY_ALREADY_WAITING"));}}igSetCursorScreenPos(next);}
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){igGetStyle()->ItemSpacing.x,4});
  igSetCursorScreenPos((ImVec2){pos.x,pos.y+height});igDummy((ImVec2){0,0});igPopStyleVar(1);return clicked;
}
static bool user_card(const social_snapshot* d,const social_profile* p,const char* subtitle) {
  return user_card_base(d,p,subtitle,NULL,0);
}
static int incoming_friend_count(const social_snapshot* d) {
  if(!notification_enabled(d,3))return 0;
  int count=0;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_FRIEND_REQUEST && d->requests[i].recipient_id==d->self_id)count++;
  return count;
}
static void friend_request_cards(const social_snapshot* d) {
  bool any=false;
  for(size_t i=0;i<d->request_count;i++) {
    social_request r=d->requests[i];
    if(r.type!=SOCIAL_FRIEND_REQUEST || r.recipient_id!=d->self_id)continue;
    any=true;
    igPushID_Int((int)r.id);
    if(user_card_base(d,social_get_profile(d,r.actor_id),LocalizeText("TEXT_WANTS_TO_BE_YOUR_FRIEND_D304F6DF"),&r,0))open_profile(r.actor_id);
    igPopID();
  }
  if(!any)igTextDisabled("%s",LocalizeText("TEXT_NO_PENDING_FRIEND_REQUESTS_6205D4B3"));
}
static void player_detail(const social_snapshot* d,const social_profile* p,char* out,size_t size) {
  // In a clan event: that, and where, comes before the ordinary "playing on".
  if(p->event_server[0]){snprintf(out,size,LocalizeText("TEXT_EVENT_IN"),p->handle,p->event_server);return;}
  if(p->online && p->server[0] && social_field_visible(p,d->self_id,SOCIAL_HIDE_SERVER))snprintf(out,size,LocalizeText("TEXT__F6D1A728"),p->handle,p->server);
  else snprintf(out,size,LocalizeText("TEXT__05820957"),p->handle);
}
// A ranker's row in All Users: a snake of a top ten played without the client. Nobody's account, so an
// unknown user: the score, the game server, Join, and Play Together greyed out (there is nobody to ask).
// observer: one of the server's own observer snakes (for developers), named as one under its handle's place.
static void ranker_card_of(const char* name,const char* server,int score,bool observer){
  ImVec2 pos,available;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&available);
  float height=igGetFontSize()*2+18;if(height<54)height=54;
  const char* join=LocalizeText("TEXT_JOIN_FD30FE68");const char* together=LocalizeText("TEXT_PLAY_TOGETHER");
  float controls=action_width(join)+action_width(together)+8+16;
  igDummy((ImVec2){available.x,height});bool hovered=igIsItemHovered(0);
  ImVec2 next;igGetCursorScreenPos(&next);ImVec2 end={pos.x+available.x,pos.y+height};ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,pos,end,igColorConvertFloat4ToU32((ImVec4){.11f,.14f,.17f,1}),4,0);
  ImVec2 center={pos.x+26,pos.y+height/2},question;igCalcTextSize(&question,"?",NULL,false,-1);
  ImDrawList_AddCircleFilled(draw,center,20,observer?0xffaa3c78:0xff606060,32);ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-question.x*.5f,center.y-question.y*.5f},0xffffffff,"?",NULL);
  // As any player's row: the name (the snake's, from the top ten), then the handle, the server and the score.
  char detail[200];snprintf(detail,sizeof(detail),LocalizeText("TEXT__F6D1A728"),observer?LocalizeText("TEXT_OBSERVER_HANDLE"):SOCIAL_UNKNOWN_HANDLE,server);
  ImDrawList_PushClipRect(draw,(ImVec2){pos.x+54,pos.y},(ImVec2){end.x-controls-10,end.y},true);
  ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+54,pos.y+7},igColorConvertFloat4ToU32((ImVec4){.93f,.94f,.96f,1}),name[0]?name:LocalizeText("TEXT_UNKNOWN_USER_EE09A905"),NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+54,pos.y+9+igGetFontSize()},igGetColorU32_Col(ImGuiCol_TextDisabled,1),detail,NULL);
  score_after(draw,(ImVec2){pos.x+54,pos.y+9+igGetFontSize()},detail,score);
  ImDrawList_PopClipRect(draw);
  if(hovered)igSetTooltip("%s",LocalizeText(observer?"TEXT_OBSERVER_ABOUT":"TEXT_RANKER_ABOUT"));
  igSetCursorScreenPos((ImVec2){end.x-controls+8,pos.y+(height-igGetFrameHeight())*.5f});
  igBeginDisabled(!social_env||social_env->usr->gdata.conn!=DISCONNECTED);if(igButton(LocalizeLabel("TEXT_JOIN_FD30FE68"),(ImVec2){0,0}))join_social_server(server);igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip(LocalizeText("TEXT_JOIN_DISCONNECT_FROM_YOUR_CURRENT_GAME_FIRST_4375E6E3"),server);
  igSameLine(0,8);igBeginDisabled(true);igButton(LocalizeLabel("TEXT_PLAY_TOGETHER"),(ImVec2){0,0});igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_RANKER_NO_TOGETHER"));
  igSetCursorScreenPos(next);igDummy((ImVec2){0,3});
}
static void ranker_card(const char* name,const char* server,int score){ranker_card_of(name,server,score,false);}

static bool icon_button(const char* id,ImWchar icon,float side);
static struct {bool loaded;int count;char keys[512][16];} ranker_filter;
static void ranker_filter_load(void){
 if(ranker_filter.loaded)return;ranker_filter.loaded=true;
 FILE* f=userdata_fopen("ranker-clans.txt","r");if(!f)return;
 char key[64];while(fgets(key,sizeof(key),f)&&ranker_filter.count<512){key[strcspn(key,"\r\n")]=0;if((key[0]=='t'||key[0]=='c')&&strspn(key+1,"0123456789")==strlen(key+1)&&strlen(key)>1&&strlen(key)<16)snprintf(ranker_filter.keys[ranker_filter.count++],16,"%s",key);}fclose(f);
}
static int ranker_filter_index(const char* key){for(int i=0;i<ranker_filter.count;i++)if(!strcmp(key,ranker_filter.keys[i]))return i;return -1;}
static bool ranker_filter_matches(const char* key){return !ranker_filter.count||ranker_filter_index(key)>=0;}
static void ranker_filter_save(void){FILE* f=userdata_fopen("ranker-clans.txt","w");if(f){for(int i=0;i<ranker_filter.count;i++)fprintf(f,"%s\n",ranker_filter.keys[i]);fclose(f);}}
static void ranker_settings(const social_snapshot* d){
 ranker_filter_load();
 ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float side=igGetFrameHeight();
 igSeparatorText(LocalizeText("TEXT_RANKERS"));ImVec2 after;igGetCursorScreenPos(&after);
 igSetCursorScreenPos((ImVec2){at.x+room.x-side,at.y});
 if(icon_button("##ranker_settings",0xe994,side))igOpenPopup_Str("##ranker_options",0);
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RANKER_SETTINGS"));
 // Register the restored position even when this heading is the last visible item.
 after.y=fmaxf(after.y,at.y+side+igGetStyle()->ItemSpacing.y);
 igSetCursorScreenPos(after);igDummy((ImVec2){0,0});
 igSetNextWindowSize((ImVec2){430,0},ImGuiCond_Appearing);
 if(igBeginPopup("##ranker_options",0)){
  igTextColored((ImVec4){.42f,.84f,.8f,1},"%s",LocalizeText("TEXT_RANKER_SETTINGS"));
  if(social_env){
          {int* least=&social_env->usr->usrs.ranker_min_score;static bool typing;bool changed=false;float side=igGetFrameHeight(),gap=6;
            igDummy((ImVec2){0,4});igSeparator();igDummy((ImVec2){0,4});
            igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_RANKER_MIN_SCORE"),NULL);
            if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RANKER_MIN_SCORE_HINT"));
            igSpacing();
            igBeginDisabled(*least<=RANKER_SCORE_MIN);if(igButton("-##ranker_less",(ImVec2){side,0})){*least-=5000;changed=true;}igEndDisabled();
            igSameLine(0,gap);igSetNextItemWidth(220);
            if(typing){
              // Typed as it is; brought back inside the limits once it is entered.
              igInputInt("##ranker_min_typed",least,0,0,0);
              if(igIsItemDeactivatedAfterEdit())changed=true;
            }else{
              int thousands=*least/1000;
              if(igSliderInt("##ranker_min_score",&thousands,RANKER_SCORE_MIN/1000,RANKER_SCORE_MAX/1000,"%d 000",ImGuiSliderFlags_AlwaysClamp))*least=thousands*1000;
              if(igIsItemDeactivatedAfterEdit())changed=true;
            }
            igSameLine(0,gap);igBeginDisabled(*least>=RANKER_SCORE_MAX);if(igButton("+##ranker_more",(ImVec2){side,0})){*least+=5000;changed=true;}igEndDisabled();
            igSameLine(0,gap);
            if(typing){igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.42f,.7f,1});}
            bool toggled=icon_button("##ranker_type",0xe905,side);
            if(typing)igPopStyleColor(1);
            if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(typing?"TEXT_RANKER_USE_SLIDER":"TEXT_RANKER_TYPE_NUMBER"));
            if(toggled){typing=!typing;changed=true;}
            if(changed){*least=*least<RANKER_SCORE_MIN?RANKER_SCORE_MIN:*least>RANKER_SCORE_MAX?RANKER_SCORE_MAX:*least;save_user_settings(&social_env->usr->usrs);}
            igDummy((ImVec2){0,2});}

  }
  igSeparator();igSpacing();igTextUnformatted(LocalizeText("TEXT_RANKER_CLAN_FILTER"),NULL);
  igTextWrapped("%s",LocalizeText("TEXT_RANKER_CLAN_FILTER_HINT"));
  if(igButton(LocalizeLabel("TEXT_RANKER_ALL_CLANS"),(ImVec2){0,0})){ranker_filter.count=0;ranker_filter_save();}
  static char search[64];igSetNextItemWidth(-1);igInputTextWithHint("##clan_search",LocalizeText("TEXT_RANKER_SEARCH_CLANS"),search,sizeof(search),0,NULL,NULL);
  ui_social_begin_child("##ranker_clan_list",(ImVec2){0,220},ImGuiChildFlags_Borders,0);
  if(!d->ranker_clan_count)igTextDisabled("%s",LocalizeText("TEXT_RANKER_NO_CLANS"));
  for(size_t i=0;i<d->ranker_clan_count;i++){
   const char* key=d->ranker_clans[i].key;char label[128];snprintf(label,sizeof(label),"[%s] %s",d->ranker_clans[i].tag,d->ranker_clans[i].name);
   if(search[0]&&!contains_case_insensitive(label,search))continue;
   int index=ranker_filter_index(key);bool selected=index>=0;igPushID_Str(key);
   if(igCheckbox(label,&selected)){
    if(selected&&ranker_filter.count<512)snprintf(ranker_filter.keys[ranker_filter.count++],16,"%s",key);
    else if(!selected&&index>=0){memmove(ranker_filter.keys[index],ranker_filter.keys[index+1],(ranker_filter.count-index-1)*16);ranker_filter.count--;}
    ranker_filter_save();
   }igPopID();
  }igEndChild();igEndPopup();
 }
}
static bool show_message_receipt(const social_snapshot* d,const social_message* m) {
  const social_profile* me=social_get_profile(d,d->self_id);return m->channel!=SOCIAL_GLOBAL && m->channel!=SOCIAL_REGIONAL && (m->sender_id==d->self_id||((m->channel==SOCIAL_STAFF||m->channel==SOCIAL_TICKET)&&m->sender_id==99999&&me&&me->community_role>0));
}
static void stop_label(const char* label) {
  ImVec2 pos;igGetCursorScreenPos(&pos);ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddCircleFilled(draw,(ImVec2){pos.x+10,pos.y+10},9,0xff4545ee,20);
  ImDrawList_AddLine(draw,(ImVec2){pos.x+5,pos.y+10},(ImVec2){pos.x+15,pos.y+10},0xffffffff,2);
  igDummy((ImVec2){20,20});igSameLine(0,8);igTextColored((ImVec4){1,.35f,.35f,1},"%s",label);
}
static void centered_stop_label(const char* label){ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,label,NULL,false,-1);float width=size.x+28;if(room.x>width)igSetCursorPosX(igGetCursorPosX()+(room.x-width)*.5f);stop_label(label);}
static void draw_message_receipt(const social_message* m,ImVec2 pos) {
  ImDrawList* draw=igGetWindowDrawList();
  ImU32 color=igColorConvertFloat4ToU32(m->recipient_read?(ImVec4){.25f,.7f,1,1}:(ImVec4){.6f,.64f,.68f,1});
  // Draw ticks directly, independent of font glyph coverage.
  ImDrawList_AddLine(draw,(ImVec2){pos.x+1,pos.y+7},(ImVec2){pos.x+5,pos.y+11},color,1.8f);
  ImDrawList_AddLine(draw,(ImVec2){pos.x+5,pos.y+11},(ImVec2){pos.x+14,pos.y+2},color,1.8f);
  if(m->delivered||m->recipient_read) {
    ImDrawList_AddLine(draw,(ImVec2){pos.x+9,pos.y+8},(ImVec2){pos.x+12,pos.y+11},color,1.8f);
    ImDrawList_AddLine(draw,(ImVec2){pos.x+12,pos.y+11},(ImVec2){pos.x+21,pos.y+2},color,1.8f);
  }
  igPushID_Int((int)m->id);igSetCursorScreenPos(pos);
  igInvisibleButton("##message_receipt",(ImVec2){25,16},0);
  if(igIsItemHovered(0)) {
    if(m->reader_count){igBeginTooltip();igText("%s",LocalizeText("TEXT_READ_BY_68D5DDF2"));for(size_t i=0;i<m->reader_count;i++)igText("%s",name_of(social_service_get(&service),m->readers[i]));igEndTooltip();}
    else igSetTooltip(m->recipient_read?LocalizeText("TEXT_READ_9B9A8D05"):m->delivered?LocalizeText("TEXT_RECEIVED_49F19BEE"):LocalizeText("TEXT_SENT_C16BC82B"));
  }igPopID();
}
static bool scroll_arrow(const char* id,bool down){ImVec2 p;igGetCursorScreenPos(&p);bool hit=igButton(id,(ImVec2){28,22});ImDrawList* draw=igGetWindowDrawList();float y=p.y+11;ImDrawList_AddTriangleFilled(draw,(ImVec2){p.x+9,y+(down?-3:3)},(ImVec2){p.x+19,y+(down?-3:3)},(ImVec2){p.x+14,y+(down?3:-3)},0xffdddddd);return hit;}
// Send as STAFF (backend staff_send.go, 2026-11-23): administrators tick it in a chat's + menu; it holds for that chat
// only, and every kind of message sent there (text, GIF, sticker, picture, voice, gift) goes out as STAFF.
#define STAFF_SEND_ROLE 2
typedef struct staff_send_chat{social_channel channel;social_id target;}staff_send_chat;
static staff_send_chat staff_send_chats[16];static int staff_send_count;
static bool staff_send_admin(void){const social_snapshot* d=social_service_get(&service);const social_profile* me=d?social_get_profile(d,d->self_id):NULL;return me&&me->community_role>=STAFF_SEND_ROLE;}
static int staff_send_index(social_channel channel,social_id target){for(int i=0;i<staff_send_count;i++)if(staff_send_chats[i].channel==channel&&staff_send_chats[i].target==target)return i;return -1;}
static bool staff_send_on(social_channel channel,social_id target){return staff_send_admin()&&staff_send_index(channel,target)>=0;}
static void staff_send_set(social_channel channel,social_id target,bool on){int i=staff_send_index(channel,target);
  if(on&&i<0&&staff_send_count<16)staff_send_chats[staff_send_count++]=(staff_send_chat){channel,target};
  if(!on&&i>=0)staff_send_chats[i]=staff_send_chats[--staff_send_count];}
// Whether a command is a chat message of a chat sent as STAFF: the chat is known by its channel and the command's target.
static bool staff_send_command(const social_command* c){
  if(c->action!=SOCIAL_SEND_MESSAGE&&c->action!=SOCIAL_SEND_STICKER&&c->action!=SOCIAL_SEND_GIFT&&c->action!=SOCIAL_SEND_IMAGE&&c->action!=SOCIAL_SEND_VOICE)return false;
  if(!staff_send_admin())return false;
  for(int i=0;i<staff_send_count;i++){const staff_send_chat* k=&staff_send_chats[i];if(k->channel!=c->channel)continue;
    social_id t=c->channel==SOCIAL_DM?c->user_id:c->channel==SOCIAL_GLOBAL||c->channel==SOCIAL_REGIONAL?0:c->team_id;if(k->target==t||k->target==0&&(c->channel==SOCIAL_GLOBAL||c->channel==SOCIAL_REGIONAL))return true;}
  return false;
}
static bool send_chat_command(social_command command){
  static social_id account;static uint64_t recent[3];uint64_t now=mg_millis();bool global=(command.action==SOCIAL_SEND_MESSAGE||command.action==SOCIAL_SHARE_ACHIEVEMENT||command.action==SOCIAL_SHARE_TAG||command.action==SOCIAL_SHARE_CLIP||command.action==SOCIAL_SHARE_CONFIG||command.action==SOCIAL_SEND_GIFT||command.action==SOCIAL_SEND_STICKER||command.action==SOCIAL_SEND_IMAGE||command.action==SOCIAL_SEND_VOICE)&&(command.channel==SOCIAL_GLOBAL||command.channel==SOCIAL_REGIONAL);
  if(account!=service.cache.self_id){account=service.cache.self_id;memset(recent,0,sizeof(recent));}
  int oldest=0,count=0;if(global){if(now<service.global_chat_cooldown_until)return false;for(int i=0;i<3;i++){if(recent[i]&&now-recent[i]<1000)count++;if(recent[i]<recent[oldest])oldest=i;}if(count>=3){service.global_chat_cooldown_until=now+5000;return false;}}
  bool sent=run(command);if(sent&&global)recent[oldest]=now;return sent;
}
// A server ID clicked in a chat: a small window with that server's info (address, where it is, players or load,
// open or closed), Join and Copy IP at the bottom. The website shows the same, with Copy IP alone.
static unsigned chat_server_popup_id;static bool chat_server_popup_open,chat_server_popup_appearing;static ImVec2 chat_server_popup_at;static int chat_server_popup_frame;
static void select_chat_server(unsigned id){chat_server_popup_id=id;chat_server_popup_open=chat_server_popup_appearing=true;chat_server_popup_frame=igGetFrameCount();igGetMousePos(&chat_server_popup_at);}
static const char* chat_server_region(int region){static const char* const codes[7]={"","AF","AS","EU","NA","SA","OC"};if(region<1||region>6)return "";char key[48];snprintf(key,sizeof(key),"TEXT_SERVER_REGION_%s",codes[region]);const char* name=LocalizeText(key);return strncmp(name,"unknown_",8)?name:codes[region];}
static void chat_server_row(const char* label,const char* value){igTableNextRow(0,0);igTableSetColumnIndex(0);igTextDisabled("%s",label);igTableSetColumnIndex(1);igTextUnformatted(value,NULL);}
static void draw_chat_server_popup(void){
 if(!chat_server_popup_open||!social_env)return;
 // The server: the social server's list (country, region, load), else slither.io's own list; players from the observers.
 const game_servers* list=game_servers_want(social_env);const game_server_place* place=NULL;
 for(int i=0;list&&i<list->count;i++)if(list->list[i].id==chat_server_popup_id&&!list->list[i].battledome){place=&list->list[i];break;}
 char address[64]="";bool active=place?place->active:false;
 if(place)snprintf(address,sizeof(address),"%s",place->address);
 else for(int i=0;i<server_list_count_all();i++){char a[64];unsigned current=0;bool on=false;if(server_list_entry(i,a,sizeof(a),&current,&on)&&current==chat_server_popup_id){snprintf(address,sizeof(address),"%s",a);active=on;break;}}
 const community_leaderboard* board=&social_env->usr->gdata.community_leaderboard;const community_leaderboard_server* seen=NULL;
 for(int i=0;address[0]&&i<board->server_count;i++)if(!strcmp(board->servers[i].server_key,address)){seen=&board->servers[i];break;}
 bool loading=!address[0]&&(!list||!list->answered)&&!server_list_count_all();
 char title[96];snprintf(title,sizeof(title),LocalizeText("TEXT_CHAT_SERVER_TITLE"),chat_server_popup_id);char window[128];snprintf(window,sizeof(window),"%s###chat_server_info",title);
 if(chat_server_popup_appearing){ImGuiViewport* v=igGetMainViewport();ImVec2 at=chat_server_popup_at;float w=320,h=220;
  if(at.x+w>v->WorkPos.x+v->WorkSize.x-8)at.x=v->WorkPos.x+v->WorkSize.x-8-w;if(at.y+h>v->WorkPos.y+v->WorkSize.y-8)at.y=v->WorkPos.y+v->WorkSize.y-8-h;
  igSetNextWindowPos((ImVec2){fmaxf(v->WorkPos.x+8,at.x),fmaxf(v->WorkPos.y+8,at.y)},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowFocus();chat_server_popup_appearing=false;}
 igSetNextWindowSizeConstraints((ImVec2){300,0},(ImVec2){460,FLT_MAX},NULL,NULL);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
 bool open=true;
 if(igBegin(window,&open,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
  ui_social_theme_background();
  if(loading)centered_heading(LocalizeText("TEXT_CHAT_SERVER_LOADING"),(ImVec4){.65f,.7f,.75f,1});
  else if(!address[0])centered_heading(LocalizeText("TEXT_CHAT_SERVER_UNKNOWN"),(ImVec4){1,.45f,.45f,1});
  // The server's minimap (its observer's last look) to the right of the rows, when there is one.
  const server_minimap* map=address[0]?server_minimap_want(address):NULL;bool radar=map&&map->answered&&map->size>0;
  if(address[0]&&radar)igBeginGroup();
  if(address[0]&&igBeginTable("chat_server_rows",2,ImGuiTableFlags_SizingFixedFit,(ImVec2){0,0},0)){
   chat_server_row(LocalizeText("TEXT_CHAT_SERVER_ADDRESS"),address);
   if(place&&(place->country[0]||place->region)){char where[96];const char* region=chat_server_region(place->region);snprintf(where,sizeof(where),"%s%s%s",place->country,place->country[0]&&region[0]?" · ":"",region);chat_server_row(LocalizeText("TEXT_CHAT_SERVER_LOCATION"),where);}
   char number[32];
   if(seen){snprintf(number,sizeof(number),"%d",seen->total_players);chat_server_row(LocalizeText("TEXT_CHAT_SERVER_PLAYERS"),number);}
   if(place&&place->load){snprintf(number,sizeof(number),"%d",place->load);chat_server_row(LocalizeText("TEXT_CHAT_SERVER_LOAD"),number);}
   igTableNextRow(0,0);igTableSetColumnIndex(0);igTextDisabled("%s",LocalizeText("TEXT_CHAT_SERVER_STATUS"));igTableSetColumnIndex(1);
   igTextColored(active?(ImVec4){.4f,1,.5f,1}:(ImVec4){1,.45f,.45f,1},"%s",LocalizeText(active?"TEXT_CHAT_SERVER_OPEN":"TEXT_CHAT_SERVER_CLOSED"));
   igEndTable();
  }
  if(address[0]&&radar){
   igEndGroup();ImVec2 rows;igGetItemRectSize(&rows);igSameLine(0,16);
   float radius=fmaxf(56,rows.y*.5f);ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){radius*2,radius*2});
   server_world_radar(igGetWindowDrawList(),(ImVec2){at.x+radius,at.y+radius},radius,map->bits,map->size,igGetTime());
   if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SERVER_WORLD_RADAR"));
  }
  if(address[0]){
   igSeparator();const char* join=LocalizeText("TEXT_JOIN_FD30FE68");const char* copy=LocalizeText("TEXT_CHAT_SERVER_COPY_IP");
   center_row(action_width(join)+action_width(copy)+igGetStyle()->ItemSpacing.x);
   igBeginDisabled(social_env->usr->gdata.conn!=DISCONNECTED);if(colored_action(LocalizeLabel("TEXT_JOIN_FD30FE68"),true)){join_social_server(address);open=false;}igEndDisabled();
   if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)&&social_env->usr->gdata.conn!=DISCONNECTED)igSetTooltip(LocalizeText("TEXT_JOIN_DISCONNECT_FROM_YOUR_CURRENT_GAME_FIRST_4375E6E3"),address);
   igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CHAT_SERVER_COPY_IP"),(ImVec2){0,0})){igSetClipboardText(address);show_toast(LocalizeText("TEXT_CHAT_SERVER_IP_COPIED"),false);}
  }
  // Always whole on the screen: a link low in the chat (or the minimap arriving later) must not push it past an edge.
  {ImGuiViewport* v=igGetMainViewport();ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);
   float x=fmaxf(v->WorkPos.x+8,fminf(pos.x,v->WorkPos.x+v->WorkSize.x-8-size.x)),y=fmaxf(v->WorkPos.y+8,fminf(pos.y,v->WorkPos.y+v->WorkSize.y-8-size.y));
   if(x!=pos.x||y!=pos.y)igSetWindowPos_Vec2((ImVec2){x,y},ImGuiCond_Always);}
  // Closes on Escape or a click elsewhere, as a popup would.
  if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))open=false;
  if(igGetFrameCount()>chat_server_popup_frame&&!igIsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&(igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)||igIsMouseClicked_Bool(ImGuiMouseButton_Right,false)))open=false;
 }
 igEnd();igPopStyleVar(1);
 if(!open)chat_server_popup_open=false;
}
// Links in player text (chat_link.h): a click opens the link confirmation, which shows where it really goes, the
// site's icon (fetched by the server, so this computer does not contact the site before Open), Open, Report Link and
// Cancel. Who posted it (author), the chat message and where (place: 0 chat, 1 Notice Board, 2 clan mail, 3 ticket)
// go with a report. A player whose link permission was taken (no_links) has their links drawn as plain text.
#include "clan_level_ui.inc"
#include "clan_emoji_ui.inc"
// Keeps the current popup inside the game window (8 px edge space): pickers are placed by hand next to their button,
// and ImGui never moves a window placed that way, so near an edge (or after growing, like More reactions) it left the screen.
static void keep_popup_on_screen(void){
  ImGuiViewport* v=igGetMainViewport();ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);const float edge=8;
  float left=v->WorkPos.x+edge,top=v->WorkPos.y+edge,right=v->WorkPos.x+v->WorkSize.x-edge,bottom=v->WorkPos.y+v->WorkSize.y-edge;
  ImVec2 to=pos;if(to.x+size.x>right)to.x=right-size.x;if(to.y+size.y>bottom)to.y=bottom-size.y;if(to.x<left)to.x=left;if(to.y<top)to.y=top;
  if(to.x!=pos.x||to.y!=pos.y)igSetWindowPos_Vec2(to,ImGuiCond_Always);
}
#include "sticker_ui.inc"
#include "clan_emoji_editor.inc"
#include "chat_image_ui.inc"
#include "chat_censor_ui.inc"
#include "chat_effects_ui.inc"
// place: where it was posted (backend linkPlaces); -1 where links stay plain text (comments).
typedef struct link_source { social_id author,message; int place; } link_source;
static void draw_picture_shape(const uint32_t* pixels,int w,int h,ImVec2 pos,ImVec2 size,bool round);
static char link_confirm_url[CHAT_LINK_MAX+1];static link_source link_confirm_from;
// Where the confirmation opens: 0 over everything, 1 inside the Notice Board popup (a modal of its own).
static int link_confirm_request=-1;static bool notice_popup_drawing,notice_popup_visible;
static void open_link_confirm(const char* url,size_t length,link_source from){
  if(length>CHAT_LINK_MAX||!chat_link_valid(url,length))return;
  memcpy(link_confirm_url,url,length);link_confirm_url[length]=0;link_confirm_from=from;link_confirm_request=notice_popup_drawing?1:0;
}
// One clickable piece of a link (a word of its label, or a part of a long address), underlined, brighter when hovered.
static void link_piece(const char* text,size_t bytes,ImVec2 size,const char* url,size_t url_length,link_source from,int id){
  ImVec2 low;igGetCursorScreenPos(&low);igPushID_Int(id);bool clicked=igInvisibleButton("##link",(ImVec2){fmaxf(1,size.x),igGetTextLineHeight()},0);igPopID();bool hot=igIsItemHovered(0);
  ImDrawList* draw=igGetWindowDrawList();ImU32 tint=igColorConvertFloat4ToU32(hot?(ImVec4){.62f,.86f,1,1}:(ImVec4){.38f,.72f,1,1});
  ImDrawList_AddText_Vec2(draw,low,tint,text,text+bytes);ImDrawList_AddLine(draw,(ImVec2){low.x,low.y+igGetTextLineHeight()-1},(ImVec2){low.x+size.x,low.y+igGetTextLineHeight()-1},tint,1);
  if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);char where[CHAT_LINK_MAX+1];snprintf(where,sizeof(where),"%.*s",(int)url_length,url);char tip[CHAT_LINK_MAX+256];snprintf(tip,sizeof(tip),LocalizeText("TEXT_LINK_TIP"),where);igBeginTooltip();igPushTextWrapPos(igGetFontSize()*28);igTextUnformatted(tip,NULL);igPopTextWrapPos();igEndTooltip();}
  if(clicked)open_link_confirm(url,url_length,from);
}
// A settings path (settings_path.h): blue and underlined as links are; a click opens that page of the settings. Only
// from the menus: during a game (or singleplayer) it says to leave the game first.
static int profile_settings_page;
// A MyProfile path's privacy option (C1), lit for 3 s once the page shows.
static int profile_path_lit=-1;static double profile_path_lit_until;
static void open_settings_path(const settings_path* path){
  if(!social_env)return;
  // My Profile settings open anywhere, in a game too.
  if(path->profile){raise_window(&my_profile_open);my_profile_settings=true;social_open=true;profile_settings_page=path->page;profile_path_lit=path->kind;profile_path_lit_until=igGetTime()+3;return;}
  if(social_env->usr->gdata.conn!=DISCONNECTED||social_env->usr->gdata.curr_screen==PLAYING||game_singleplayer_active()){show_toast(LocalizeText("TEXT_SETTINGS_PATH_IN_GAME"),true);return;}
  ui_settings_show_path(path->page,path->kind);social_env->usr->gdata.curr_screen=SETTINGS;social_open=false;
}
static void settings_path_piece(const char* text,const settings_path* path,float origin,float width,bool* line){
  ImVec2 size;igCalcTextSize(&size,text+path->start,text+path->end,false,-1);
  if(*line&&igGetCursorPosX()+size.x>origin+width){igNewLine();*line=false;}
  ImVec2 low;igGetCursorScreenPos(&low);igPushID_Int((int)path->start);bool clicked=igInvisibleButton("##settings_path",(ImVec2){fmaxf(1,size.x),igGetTextLineHeight()},0);igPopID();bool hot=igIsItemHovered(0);
  ImDrawList* draw=igGetWindowDrawList();ImU32 tint=igColorConvertFloat4ToU32(hot?(ImVec4){.62f,.86f,1,1}:(ImVec4){.38f,.72f,1,1});
  ImDrawList_AddText_Vec2(draw,low,tint,text+path->start,text+path->end);ImDrawList_AddLine(draw,(ImVec2){low.x,low.y+igGetTextLineHeight()-1},(ImVec2){low.x+size.x,low.y+igGetTextLineHeight()-1},tint,1);
  if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_SETTINGS_PATH_TIP"));}
  if(clicked)open_settings_path(path);
  igSameLine(0,0);*line=true;
}
// Draws text[start,end) word by word on the current line, wrapping at origin+width; a link's words are clickable, and
// a word wider than the whole line (a long address) is cut where it must be.
static void rich_words(const char* text,size_t start,size_t end,float origin,float width,bool* line,const chat_link* link,const char* base,link_source from){
  size_t at=start;
  while(at<end){
    if(text[at]=='\n'){igNewLine();*line=false;at++;continue;}
    size_t stop=at+1;
    if(isspace((unsigned char)text[at]))while(stop<end&&text[stop]!='\n'&&isspace((unsigned char)text[stop]))stop++;
    else while(stop<end&&!isspace((unsigned char)text[stop]))stop++;
    ImVec2 size;igCalcTextSize(&size,text+at,text+stop,false,-1);
    if(*line&&igGetCursorPosX()+size.x>origin+width){igNewLine();*line=false;if(isspace((unsigned char)text[at])){at=stop;continue;}}
    if(!link){igTextUnformatted(text+at,text+stop);igSameLine(0,0);*line=true;at=stop;continue;}
    // The spaces between a label's words are part of the link: underlined and clickable as its words are.
    if(isspace((unsigned char)text[at])){link_piece(text+at,stop-at,size,base+link->url_start,link->url_end-link->url_start,from,(int)at);igSameLine(0,0);*line=true;at=stop;continue;}
    // A link's word: in parts that fit the line, never splitting a UTF-8 character.
    size_t part=at;
    while(part<stop){
      size_t cut=stop;ImVec2 room;
      for(;;){igCalcTextSize(&room,text+part,text+cut,false,-1);if(igGetCursorPosX()+room.x<=origin+width||cut<=part+1)break;size_t back=cut-1;while(back>part+1&&((unsigned char)text[back]&0xc0)==0x80)back--;cut=back;}
      if(cut<stop&&*line&&cut<=part+1){igNewLine();*line=false;continue;}
      igCalcTextSize(&room,text+part,text+cut,false,-1);
      link_piece(text+part,cut-part,room,base+link->url_start,link->url_end-link->url_start,from,(int)part);
      igSameLine(0,0);*line=true;part=cut;if(part<stop){igNewLine();*line=false;}
    }
    at=stop;
  }
}
// Chat formatting (chat_format.h, 2026-11-23): the parse of the text being drawn, the message it belongs to (spoilers
// are opened per message) and the spoilers clicked open.
static chat_format fmt_now;static bool fmt_on;static social_id fmt_message;
static uint64_t fmt_revealed[64];static int fmt_revealed_next;
static bool fmt_spoiler_open(uint16_t key){uint64_t k=((uint64_t)fmt_message<<16)|key;for(int i=0;i<64;i++)if(fmt_revealed[i]==k&&k)return true;return false;}
static void fmt_spoiler_reveal(uint16_t key){fmt_revealed[fmt_revealed_next]=((uint64_t)fmt_message<<16)|key;fmt_revealed_next=(fmt_revealed_next+1)%64;}
static ImFont* fmt_font(uint8_t style){
  if(!social_env)return NULL;int size=social_env->usr->usrs.ui_font_size;
  if(style&CHAT_FMT_CODE)return social_env->usr->imgui_data.mono_font[size];
  if(style&CHAT_FMT_BOLD)return social_env->usr->imgui_data.regular_font_bold[size];
  return NULL;
}
static ImVec2 fmt_measure(const char* b,const char* e,uint8_t style){
  ImFont* f=fmt_font(style);if(f)igPushFont(f,igGetFontSize());ImVec2 size;igCalcTextSize(&size,b,e,false,-1);if(f)igPopFont();
  if(style&CHAT_FMT_CODE)size.x+=6;return size;
}
// A timestamp as the viewer reads it: local time, in the game's language.
static void fmt_stamp_text(long long when,char style,char* out,size_t size){
  if(style=='R'){long long amount;int which=chat_fmt_relative(when-(long long)time(NULL),&amount);
    static const char* const keys[]={"TEXT_FMT_NOW","TEXT_FMT_IN_SECONDS","TEXT_FMT_IN_MINUTE","TEXT_FMT_IN_MINUTES","TEXT_FMT_IN_HOUR","TEXT_FMT_IN_HOURS","TEXT_FMT_IN_DAY","TEXT_FMT_IN_DAYS",
      "TEXT_FMT_SECONDS_AGO","TEXT_FMT_MINUTE_AGO","TEXT_FMT_MINUTES_AGO","TEXT_FMT_HOUR_AGO","TEXT_FMT_HOURS_AGO","TEXT_FMT_DAYS_AGO"};
    snprintf(out,size,LocalizeText(keys[which]),(int)amount);return;}
  time_t t=(time_t)when;struct tm tm;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(localtime_s(&tm,&t)){snprintf(out,size,"%lld",when);return;}
#else
  if(!localtime_r(&t,&tm)){snprintf(out,size,"%lld",when);return;}
#endif
  char month[48];{char key[24];snprintf(key,sizeof(key),"TEXT_MONTH_%d",tm.tm_mon+1);snprintf(month,sizeof(month),"%s",LocalizeText(key));}
  char weekday[48];{char key[24];snprintf(key,sizeof(key),"TEXT_FMT_WEEKDAY_%d",tm.tm_wday);snprintf(weekday,sizeof(weekday),"%s",LocalizeText(key));}
  switch(style){
    case 't':snprintf(out,size,"%02d:%02d",tm.tm_hour,tm.tm_min);break;
    case 'T':snprintf(out,size,"%02d:%02d:%02d",tm.tm_hour,tm.tm_min,tm.tm_sec);break;
    case 'd':snprintf(out,size,"%02d/%02d/%04d",tm.tm_mday,tm.tm_mon+1,tm.tm_year+1900);break;
    case 'D':snprintf(out,size,"%d %s %04d",tm.tm_mday,month,tm.tm_year+1900);break;
    case 'F':snprintf(out,size,"%s, %d %s %04d %02d:%02d",weekday,tm.tm_mday,month,tm.tm_year+1900,tm.tm_hour,tm.tm_min);break;
    default:snprintf(out,size,"%d %s %04d %02d:%02d",tm.tm_mday,month,tm.tm_year+1900,tm.tm_hour,tm.tm_min);break;
  }
}
// Text with its markers taken out and its timestamps written out, for previews and notifications (one line, no styles).
static const char* fmt_plain(const char* text,char* out,size_t size){
  size_t n=strlen(text);if(!size)return text;if(!strpbrk(text,"*_~`|<>")){snprintf(out,size,"%s",text);return out;}
  static chat_format f;chat_format_parse(text,n,&f);if(!f.any){snprintf(out,size,"%s",text);return out;}
  size_t o=0;uint16_t spoiler=0;
  for(size_t i=0;i<n&&o+1<size;){
    if(i<f.length){const chat_fmt_stamp* st=chat_fmt_stamp_starting(&f,i);
      if(st){char t[96];fmt_stamp_text(st->when,st->style,t,sizeof(t));for(const char* c=t;*c&&o+1<size;c++)out[o++]=*c;i=st->end;continue;}
      if(f.hidden[i]){i++;continue;}
      if(f.spoiler[i]){if(f.spoiler[i]!=spoiler){spoiler=f.spoiler[i];const char* sp=LocalizeText("TEXT_FMT_SPOILER");out[o++]='[';for(const char* c=sp;*c&&o+2<size;c++)out[o++]=*c;if(o+1<size)out[o++]=']';}i++;continue;}
    }
    spoiler=0;out[o++]=text[i++];
  }
  out[o]=0;return out;
}
// One styled piece of chat text at the cursor, as one item: bold/code in their fonts, italic slanted, underline and
// strike drawn as lines, code on a dark box, a closed spoiler as a box that opens on a click.
static void fmt_piece(const char* b,const char* e,uint8_t style,uint16_t spoiler,int id){
  ImFont* f=fmt_font(style);if(f)igPushFont(f,igGetFontSize());
  ImVec2 size;igCalcTextSize(&size,b,e,false,-1);float pad=(style&CHAT_FMT_CODE)?3:0,h=igGetTextLineHeight();
  ImVec2 low;igGetCursorScreenPos(&low);ImVec2 box={fmaxf(1,size.x+pad*2),h};ImDrawList* dl=igGetWindowDrawList();
  if(style&CHAT_FMT_SPOILER){
    bool open=fmt_spoiler_open(spoiler);igPushID_Int(id);bool click=igInvisibleButton("##spoiler",box,0);igPopID();bool hot=igIsItemHovered(0);
    if(!open){ImDrawList_AddRectFilled(dl,low,(ImVec2){low.x+box.x,low.y+h},hot?0xff5c534a:0xff463f38,3,0);
      if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_FMT_SPOILER_TIP"));}
      if(click)fmt_spoiler_reveal(spoiler);if(f)igPopFont();return;}
    ImDrawList_AddRectFilled(dl,low,(ImVec2){low.x+box.x,low.y+h},0x30ffffff,3,0);
  }else igDummy(box);
  if(style&CHAT_FMT_CODE){ImDrawList_AddRectFilled(dl,low,(ImVec2){low.x+box.x,low.y+h},0xc0140f0b,3,0);ImDrawList_AddRect(dl,low,(ImVec2){low.x+box.x,low.y+h},0xff4a3e33,3,0,1);}
  ImU32 color=igGetColorU32_Col(ImGuiCol_Text,1);ImVec2 at={low.x+pad,low.y};
  int first=dl->VtxBuffer.Size;
  ImDrawList_AddText_Vec2(dl,at,color,b,e);
  if((style&CHAT_FMT_BOLD)&&!f)ImDrawList_AddText_Vec2(dl,(ImVec2){at.x+1,at.y},color,b,e);
  if(style&CHAT_FMT_ITALIC){float base=low.y+h;for(int i=first;i<dl->VtxBuffer.Size;i++){ImDrawVert* v=&dl->VtxBuffer.Data[i];v->pos.x+=(base-v->pos.y)*.18f;}}
  if(style&CHAT_FMT_UNDER)ImDrawList_AddLine(dl,(ImVec2){at.x,low.y+h-1},(ImVec2){at.x+size.x,low.y+h-1},color,1);
  if(style&CHAT_FMT_STRIKE)ImDrawList_AddLine(dl,(ImVec2){at.x,low.y+h*.55f},(ImVec2){at.x+size.x,low.y+h*.55f},color,1);
  if(f)igPopFont();
}
// A timestamp: its text on a soft pill, the full date and time as its tooltip; a relative one changes as time goes.
static void fmt_stamp_piece(const chat_fmt_stamp* st,uint8_t style,float origin,float width,bool* line){
  char text[96];fmt_stamp_text(st->when,st->style,text,sizeof(text));
  ImVec2 size=fmt_measure(text,NULL,style&~CHAT_FMT_CODE);ImVec2 box={size.x+6,igGetTextLineHeight()};
  if(*line&&igGetCursorPosX()+box.x>origin+width){igNewLine();*line=false;}
  if((style&CHAT_FMT_SPOILER)&&!fmt_spoiler_open(fmt_now.spoiler[st->start])){fmt_piece(text,NULL,(uint8_t)(style&(CHAT_FMT_SPOILER|CHAT_FMT_BOLD)),fmt_now.spoiler[st->start],(int)st->start);igSameLine(0,0);*line=true;return;}
  ImVec2 low;igGetCursorScreenPos(&low);igDummy(box);bool hot=igIsItemHovered(0);ImDrawList* dl=igGetWindowDrawList();
  ImDrawList_AddRectFilled(dl,low,(ImVec2){low.x+box.x,low.y+box.y},hot?0x50ffffff:0x30ffffff,4,0);
  ImFont* f=fmt_font(style&CHAT_FMT_BOLD);if(f)igPushFont(f,igGetFontSize());
  ImDrawList_AddText_Vec2(dl,(ImVec2){low.x+3,low.y},igGetColorU32_Col(ImGuiCol_Text,1),text,NULL);if(f)igPopFont();
  if(hot){char full[96];fmt_stamp_text(st->when,'F',full,sizeof(full));igSetTooltip("%s",full);}
  igSameLine(0,0);*line=true;
}
// Player text with its mentions (from message, when given), server IDs (chat only) and links, wrapped at width.
static void draw_rich_text(const social_snapshot* d,const char* text,const social_message* message,bool server_ids,link_source from,float width){
  size_t length=strlen(text);
  fmt_on=false;if(length<CHAT_FMT_MAX&&strpbrk(text,"*_~`|<>")){chat_format_parse(text,length,&fmt_now);fmt_on=fmt_now.any;fmt_message=from.message;}
  bool ids=false;if(server_ids)for(size_t i=0;text[i];i++){unsigned id;size_t end;if(chat_server_id_at(text,i,&id,&end)){ids=true;break;}}
  bool links=chat_has_links(text),paths=settings_has_paths(text);size_t mentions=message?message->mention_count:0;bool emojis=strstr(text,"<:")!=NULL,big=emojis&&clan_emoji_only(text);
  // Chat effects (chat_effects_ui.inc): the triggers in this text, drawn as words of their own.
  chat_fx_match fx[10];int fx_count=fx_find(text,length,message,server_ids,fx,10),fx_next=0;ImVec2 fx_low;igGetCursorScreenPos(&fx_low);
  bool fx_text_whole=fx_now.on&&fx_now.whole&&!fx_count&&!fmt_on&&!censor_now.count&&!mentions&&!ids&&!links&&!paths&&!emojis&&chat_fx_kind(fx_now.whole)>=0&&!fx_is_particles(chat_fx_kind(fx_now.whole))&&length<=160&&!strchr(text,'\n');
  if(fx_text_whole){static chat_fx_trigger whole;memset(&whole,0,sizeof(whole));whole.effect=chat_fx_kind(fx_now.whole);whole.size=whole.speed=1;
    ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);if(size.x<=width){ImVec2 pos;igGetCursorScreenPos(&pos);bool visible=igIsRectVisible_Vec2(pos,(ImVec2){pos.x+size.x,pos.y+size.y});igDummy(size);
      float duration=fx_duration(whole.effect),elapsed=0;uint64_t key=fx_mix_key(fx_now.key,0xEFFEC7);const fx_play* play=fx_play_of(key,-1,0,duration,visible,&elapsed);
      if(play)fx_draw(igGetWindowDrawList(),pos,size,text,text+length,whole.effect,&whole,false,elapsed,duration,key);else ImDrawList_AddText_Vec2(igGetWindowDrawList(),pos,igGetColorU32_Col(ImGuiCol_Text,1),text,NULL);return;}}
  if(!mentions&&!ids&&!links&&!paths&&!emojis&&!fx_count&&!fmt_on&&!censor_now.count){igTextWrapped("%s",text);{ImVec2 hi;igGetItemRectMax(&hi);fx_whole(fx_low,(ImVec2){fx_low.x+width,hi.y});}return;}
  const social_profile* author=from.author?social_get_profile(d,from.author):NULL;bool plain=from.place<0||(author&&author->no_links);
  float origin=igGetCursorPosX();size_t at=0;bool line=false;
  // A "> " quote (chat_format.h): indented with a bar beside it, to the end of its line.
  bool quote=false;size_t quote_end=0;ImVec2 quote_low={0,0};const float quote_indent=14;
  #define FMT_QUOTE_CLOSE() do{if(quote){ImVec2 now_at;igGetCursorScreenPos(&now_at);float bottom=line?now_at.y+igGetTextLineHeight():now_at.y;\
    ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){quote_low.x+2,quote_low.y},(ImVec2){quote_low.x+5,fmaxf(bottom,quote_low.y+igGetTextLineHeight())},0xff7a6a5c,2,0);\
    igUnindent(quote_indent);origin-=quote_indent;width+=quote_indent;quote=false;}}while(0)
  while(at<length){
    if(quote&&at>=quote_end)FMT_QUOTE_CLOSE();
    if(text[at]=='\n'){igNewLine();line=false;at++;continue;}
    if(fmt_on&&at<fmt_now.length){
      if(!quote&&chat_fmt_quote_starting(&fmt_now,at)){if(line){igNewLine();line=false;}igGetCursorScreenPos(&quote_low);igIndent(quote_indent);origin+=quote_indent;width-=quote_indent;quote=true;
        quote_end=at;while(quote_end<length&&text[quote_end]!='\n')quote_end++;}
      const chat_fmt_stamp* stamp=chat_fmt_stamp_starting(&fmt_now,at);
      if(stamp){fmt_stamp_piece(stamp,fmt_now.style[at],origin,width,&line);at=stamp->end;continue;}
      if(fmt_now.hidden[at]){at++;continue;}
    }
    // A censored word (chat_censor_ui.inc).
    {const social_censor* c=censor_now.count?censor_at(at,length):NULL;if(c){censor_word(d,text,c,origin,width,&line);at=(size_t)(c->start+c->length);continue;}}
    if(fx_next<fx_count&&fx[fx_next].start<at)fx_next++;
    if(fx_next<fx_count&&fx[fx_next].start==at){const chat_fx_match* m=&fx[fx_next++];ImVec2 size;igCalcTextSize(&size,text+m->start,text+m->end,false,-1);
      if(line&&igGetCursorPosX()+size.x>origin+width){igNewLine();line=false;}fx_span(text+m->start,text+m->end,m);igSameLine(0,0);line=true;at=m->end;continue;}
    chat_link link;
    if(links&&(text[at]=='['||text[at]=='h'||text[at]=='H')&&chat_link_at(text,at,length,&link)){
      // Without link permission: the label alone (an address shown as it is), as plain text.
      rich_words(text,link.label_start,link.label_end,origin,width,&line,plain?NULL:&link,text,from);at=link.end;continue;
    }
    // A settings path (settings_path.h), shown as written.
    settings_path spath;
    if(paths&&settings_path_at(text,at,length,&spath)){settings_path_piece(text,&spath,origin,width,&line);at=spath.end;continue;}
    // A clan emoji (clan_emoji_ui.inc).
    {char name[33];social_id emoji_id;size_t stop;if(emojis&&text[at]=='<'&&clan_emoji_token(text,at,length,name,&emoji_id,&stop)){clan_emoji_inline(d,name,emoji_id,(int)at,origin,width,&line,big);at=stop;continue;}}
    size_t end=at+1;unsigned server_id=0;bool server_link=ids&&chat_server_id_at(text,at,&server_id,&end);social_id user=0;
    for(size_t k=0;k<mentions;k++)if((size_t)message->mentions[k].start==at){end=at+message->mentions[k].length;user=message->mentions[k].user;break;}
    size_t fx_stop=fx_next<fx_count&&fx[fx_next].start>at?fx[fx_next].start:length;
    #define FMT_BREAK(k) (fmt_on&&(k)<fmt_now.length&&(fmt_now.hidden[k]||fmt_now.style[k]!=fmt_now.style[at]||fmt_now.spoiler[k]!=fmt_now.spoiler[at]||chat_fmt_stamp_starting(&fmt_now,k)))
    // `code` and ||spoilers|| stay one box when they fit on a line; longer ones go word by word like any text.
    bool fmt_run=false;
    if(!user&&!server_link&&fmt_on&&at<fmt_now.length&&(fmt_now.style[at]&(CHAT_FMT_CODE|CHAT_FMT_SPOILER))){size_t e=at+1;while(e<fx_stop&&text[e]!='\n'&&!FMT_BREAK(e)&&!(censor_now.count&&censor_at(e,length)))e++;
      ImVec2 run=fmt_measure(text+at,text+e,fmt_now.style[at]);if(run.x<=width){end=e;fmt_run=true;}}
    if(!user&&!server_link&&!fmt_run){if(isspace((unsigned char)text[at])){while(end<fx_stop&&text[end]!='\n'&&isspace((unsigned char)text[end])&&!FMT_BREAK(end))end++;}else while(end<fx_stop&&!isspace((unsigned char)text[end])&&text[end]!='@'&&!FMT_BREAK(end)){if(censor_now.count&&censor_at(end,length))break;unsigned id;size_t stop;if(ids&&chat_server_id_at(text,end,&id,&stop))break;if(links&&text[end]=='['&&chat_link_at(text,end,length,&link))break;if(paths&&settings_path_at(text,end,length,&spath))break;{char name[33];social_id emoji_id;size_t stop;if(emojis&&text[end]=='<'&&clan_emoji_token(text,end,length,name,&emoji_id,&stop))break;}end++;}}
    char token[SOCIAL_TEXT];size_t bytes=end-at;if(bytes>=sizeof(token))bytes=sizeof(token)-1;memcpy(token,text+at,bytes);token[bytes]=0;
    uint8_t token_style=fmt_on&&at<fmt_now.length&&!user&&!server_link?fmt_now.style[at]:0;
    ImVec2 size;if(token_style)size=fmt_measure(token,NULL,token_style);else igCalcTextSize(&size,token,NULL,false,-1);if(line&&igGetCursorPosX()+size.x>origin+width){igNewLine();line=false;}
    // A mention: a button of its own over its text, opening the mentioned player's profile (the sender's name above
    // reaches into this line, and a click on plain text was taken by it: the sender's profile opened instead).
    if(user||server_link){ImVec2 low;igGetCursorScreenPos(&low);igPushID_Int((int)at);bool open=igInvisibleButton(server_link?"##server_id":"##mention",(ImVec2){fmaxf(1,size.x),igGetTextLineHeight()},0);igPopID();bool hot=igIsItemHovered(0);
      ImDrawList* draw=igGetWindowDrawList();ImU32 tint=igColorConvertFloat4ToU32(hot?(ImVec4){.6f,.85f,1,1}:(ImVec4){.35f,.7f,1,1});ImDrawList_AddText_Vec2(draw,low,tint,token,NULL);
      if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);ImDrawList_AddLine(draw,(ImVec2){low.x,low.y+igGetTextLineHeight()-1},(ImVec2){low.x+size.x,low.y+igGetTextLineHeight()-1},tint,1);if(server_link)igSetTooltip("%s",LocalizeText("TEXT_CHAT_SERVER_LINK_TIP"));}
      if(open){if(server_link)select_chat_server(server_id);else open_profile(user);}if(user)user_context(user);}else if(token_style)fmt_piece(token,NULL,token_style,fmt_now.spoiler[at],(int)at);else igTextUnformatted(token,NULL);
    igSameLine(0,0);line=true;at=end;
  }
  FMT_QUOTE_CLOSE();
  #undef FMT_QUOTE_CLOSE
  #undef FMT_BREAK
  fmt_on=false;
  if(line)igNewLine();
  {ImVec2 hi;igGetCursorScreenPos(&hi);fx_whole(fx_low,(ImVec2){fx_low.x+width,hi.y-igGetStyle()->ItemSpacing.y});}
}
static void draw_chat_text(const social_snapshot* d,const social_message* message,float width) {
  link_source from={message->system?0:message->sender_id,message->id,message->channel==SOCIAL_TICKET?3:0};
  const social_id row=social_post_row_id(&service,message->id,false);
  if(!message->system)fx_begin(d,0xC4A70000ull^row,(long long)message->created_at,fx_chat_of(message->channel),message->sender_id,message->effect);
  censor_begin(message->censor,message->censor_count,0xCE750000ull^row);
  draw_rich_text(d,message->text,message,true,from,width);fx_end();censor_end();
}
// Opens an address the player confirmed, in the default browser. Only a valid link (chat_link.h) gets here.
static void open_external_link(const char* url){
  if(!chat_link_valid(url,strlen(url)))return;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  wchar_t wide[CHAT_LINK_MAX+1];if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url,-1,wide,CHAT_LINK_MAX+1)>0)ShellExecuteW(NULL,L"open",wide,NULL,NULL,SW_SHOWNORMAL);
#else
  if(strchr(url,'\''))return;char command[CHAT_LINK_MAX+64];snprintf(command,sizeof(command),"xdg-open '%s' >/dev/null 2>&1 &",url);if(system(command)){}
#endif
}
// The site's icon as 64 x 64 pixels, decoded once per host; NULL while it is fetched or when the site has none.
static const uint32_t* link_icon_pixels(const char* host){
  static uint32_t pixels[64*64];static char decoded[256];static bool ready;
  const char* image=social_remote_link_icon(&service,host);
  if(!image)return NULL;
  if(strcmp(decoded,host)){snprintf(decoded,sizeof(decoded),"%s",host);ready=false;size_t n=strlen(image);
    if(n&&n<=65536){unsigned char* raw=malloc(n+1);size_t bytes=raw?mg_base64_decode(image,n,(char*)raw,n+1):0;int w=0,h=0,c=0;
      unsigned char* picture=bytes&&stbi_info_from_memory(raw,(int)bytes,&w,&h,&c)&&w==64&&h==64?stbi_load_from_memory(raw,(int)bytes,&w,&h,&c,4):NULL;
      if(picture){memcpy(pixels,picture,sizeof(pixels));ready=true;}stbi_image_free(picture);free(raw);}}
  return ready?pixels:NULL;
}
static void draw_link_confirm(int context){
  const char* title=LocalizeLabel("TEXT_LINK_CONFIRM_TITLE");
  if(link_confirm_request==context){link_confirm_request=-1;igOpenPopup_Str(title,0);}
  ImGuiViewport* view=igGetMainViewport();igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(460,view->WorkSize.x-40),0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  bool open=igBeginPopupModal(title,NULL,ImGuiWindowFlags_NoResize|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if(!open)return;
  const social_snapshot* d=social_service_get(&service);char host[256];chat_link_host(link_confirm_url,host,sizeof(host));
  // The site: its icon (the link icon until it arrives, or when it has none) and its host, centred.
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   ImVec2 host_size;if(bold)igPushFont(bold,bold->LegacySize*1.15f);igCalcTextSize(&host_size,host,NULL,false,-1);float side=fmaxf(32,host_size.y*1.6f);
   center_row(side+10+host_size.x);ImVec2 at;igGetCursorScreenPos(&at);const uint32_t* icon=link_icon_pixels(host);
   if(icon){igDummy((ImVec2){side,side});draw_picture_shape(icon,64,64,at,(ImVec2){side,side},false);}
   else{ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+side,at.y+side},0xff2e261b,6,0);ImVec2 glyph;igCalcTextSize(&glyph,"",NULL,false,-1);ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+(side-glyph.x)*.5f,at.y+(side-glyph.y)*.5f},0xffffb860,"",NULL);igDummy((ImVec2){side,side});}
   igSameLine(0,10);igSetCursorPosY(igGetCursorPosY()+(side-host_size.y)*.5f);igTextUnformatted(host,NULL);if(bold)igPopFont();}
  const social_profile* poster=link_confirm_from.author&&link_confirm_from.author!=99999?social_get_profile(d,link_confirm_from.author):NULL;
  char line[160];if(poster){char handle[40];snprintf(handle,sizeof(handle),"@%s",poster->handle);snprintf(line,sizeof(line),LocalizeText("TEXT_LINK_POSTED_BY"),handle);centered_heading(line,(ImVec4){.65f,.7f,.75f,1});}
  igSpacing();igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_LINK_CONFIRM_TEXT"),NULL);igPopTextWrapPos();
  // The whole address, as it will be opened.
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.06f,.09f,.11f,1});
  if(ui_social_begin_child("##link_address",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0)){igPushTextWrapPos(0);igTextColored((ImVec4){.62f,.86f,1,1},"%s",link_confirm_url);igPopTextWrapPos();}
  igEndChild();igPopStyleColor(1);igSpacing();
  bool can_report=service.session.user_id&&link_confirm_from.author&&link_confirm_from.author!=99999&&link_confirm_from.author!=d->self_id;
  const char* open_label=LocalizeLabel("TEXT_LINK_OPEN");char report_label[96];snprintf(report_label,sizeof(report_label)," %s###link_report",LocalizeText("TEXT_LINK_REPORT"));const char* cancel_label=LocalizeLabel("TEXT_CANCEL_19766ED6");
  float spacing=igGetStyle()->ItemSpacing.x;center_row(action_width(open_label)+action_width(cancel_label)+spacing+(can_report?action_width(report_label)+spacing:0));
  if(colored_action(open_label,true)){open_external_link(link_confirm_url);igCloseCurrentPopup();}
  static bool report_asked;
  if(can_report){igSameLine(0,-1);if(colored_action(report_label,false)){report_asked=true;igOpenPopup_Str("##link_report_confirm",0);}}
  igSameLine(0,-1);if(igButton(cancel_label,(ImVec2){0,0})||(igIsKeyPressed_Bool(ImGuiKey_Escape,false)&&!report_asked))igCloseCurrentPopup();
  // Report Link: asked once more, as reports are.
  igSetNextWindowSize((ImVec2){380,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  bool asking=igBeginPopupModal("##link_report_confirm",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if(asking){
    centered_heading(LocalizeText("TEXT_LINK_REPORT"),(ImVec4){1,.45f,.45f,1});igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_LINK_REPORT_CONFIRM"),NULL);igPopTextWrapPos();igSpacing();
    const char* yes=LocalizeLabel("TEXT_LINK_REPORT");center_row(action_width(yes)+action_width(cancel_label)+spacing);
    bool close=false;
    if(colored_action(yes,false)){if(run((social_command){.action=SOCIAL_REPORT_LINK,.user_id=link_confirm_from.author,.item_id=link_confirm_from.message,.value=link_confirm_from.place,.text=link_confirm_url}))show_toast(LocalizeText("TEXT_LINK_REPORTED"),false);close=true;}
    igSameLine(0,-1);if(igButton(cancel_label,(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))close=true;
    if(close){report_asked=false;igCloseCurrentPopup();}
    igEndPopup();
  }else report_asked=false;
  igEndPopup();
}
// Up to 8 clan members and 12 rows in all in a clan chat; 10 rows elsewhere.
#define MENTION_ROWS 12
#define MENTION_MEMBERS 8
typedef struct mention_picker_state {
 ImGuiID id;int start,cursor,selected,count;double update_at;bool valid,ready,dismissed;char query[64],insert[68];social_id users[MENTION_ROWS];
 // In a clan chat (team set) the clan's members come first, then a separator before row split.
 social_id team;int split;
 // Typing :na (two characters at least) suggests clan emojis instead (clan_emoji_ui.inc).
 bool emoji;social_clan_emoji emojis[10];
 // Typing <t: (and a unix time, or none for now) offers the timestamp styles, each with its example (2026-11-23).
 bool stamp;long long stamp_when;
 // Settings-> / MyProfile-> paths (C2, path_suggest_ui.inc): the list picked from and its rows.
 bool path;int path_list;short paths[16];
} mention_picker_state;
#define STAMP_STYLES "tTdDfFR"
static mention_picker_state mention_pickers[40];
static bool mention_token(const char* input,int cursor,int* start,char* query,size_t capacity){
 int length=(int)strlen(input);if(cursor<0||cursor>length)return false;int at=cursor;
 while(at>0&&((input[at-1]>='a'&&input[at-1]<='z')||(input[at-1]>='A'&&input[at-1]<='Z')||(input[at-1]>='0'&&input[at-1]<='9')||input[at-1]=='_'))at--;
 if(at<=0||input[at-1]!='@'||(at>1&&!isspace((unsigned char)input[at-2]))||(size_t)(cursor-at)>=capacity)return false;
 *start=at-1;memcpy(query,input+at,(size_t)(cursor-at));query[cursor-at]=0;return true;
}
// The :name being typed just before the cursor, after the start or a space.
static bool emoji_query_token(const char* input,int cursor,int* start,char* query,size_t capacity){
 int length=(int)strlen(input);if(cursor<0||cursor>length)return false;int at=cursor;
 while(at>0&&(isalnum((unsigned char)input[at-1])||input[at-1]=='_'))at--;
 if(at<=0||input[at-1]!=':'||(at>1&&!isspace((unsigned char)input[at-2]))||cursor-at<2||cursor-at>32||(size_t)(cursor-at)>=capacity)return false;
 *start=at-1;for(int i=at;i<cursor;i++)query[i-at]=(char)tolower((unsigned char)input[i]);query[cursor-at]=0;return true;
}
// "<t:" and digits (a unix time, maybe none yet) just before the cursor: the timestamp picker's token.
static bool stamp_query_token(const char* input,int cursor,int* start,char* query,size_t capacity){
 int length=(int)strlen(input);if(cursor<0||cursor>length)return false;int at=cursor;
 while(at>0&&isdigit((unsigned char)input[at-1]))at--;
 if(at<3||strncmp(input+at-3,"<t:",3)||cursor-at>12||(size_t)(cursor-at)>=capacity)return false;
 *start=at-3;memcpy(query,input+at,(size_t)(cursor-at));query[cursor-at]=0;return true;
}
#include "path_suggest_ui.inc"
static bool mention_prefix(const char* text,const char* query){for(;*query;text++,query++)if(!*text||tolower((unsigned char)*text)!=tolower((unsigned char)*query))return false;return true;}
static void mention_choose(mention_picker_state* state,const social_snapshot* d){
 // A page with more under it gets its separator, so the next list shows straight away.
 if(state->path){if(state->count){int i=state->paths[state->selected];char name[64];path_suggestion_name(i,name,sizeof(name));snprintf(state->insert,sizeof(state->insert),"%s%s",name,path_suggestions[i].deeper?"->":" ");}state->ready=false;return;}
 if(state->stamp){if(state->count)snprintf(state->insert,sizeof(state->insert),"<t:%lld:%c> ",state->stamp_when,STAMP_STYLES[state->selected]);state->ready=false;return;}if(state->emoji){if(state->count){const social_clan_emoji* e=&state->emojis[state->selected];snprintf(state->insert,sizeof(state->insert),":%s: ",e->name);clan_emoji_pick(e);}state->ready=false;return;}const social_profile* p=state->count?social_get_profile(d,state->users[state->selected]):NULL;if(p)snprintf(state->insert,sizeof(state->insert),"@%s ",p->handle);state->ready=false;}
static int mention_input_callback(ImGuiInputTextCallbackData* data){
 mention_picker_state* state=data->UserData;
 if(state->insert[0]){int n=(int)strlen(state->insert),removed=state->cursor-state->start;if(state->start>=0&&removed>=0&&state->cursor<=data->BufTextLen&&data->BufTextLen-removed+n<data->BufSize){memmove(data->Buf+state->start+n,data->Buf+state->cursor,(size_t)(data->BufTextLen-state->cursor+1));memcpy(data->Buf+state->start,state->insert,(size_t)n);data->BufTextLen+=n-removed;data->BufDirty=true;data->CursorPos=state->start+n;data->SelectionStart=data->SelectionEnd=data->CursorPos;}state->insert[0]=0;state->valid=false;state->dismissed=false;}
 if(data->EventFlag==ImGuiInputTextFlags_CallbackHistory&&state->ready&&state->count){if(data->EventKey==ImGuiKey_UpArrow)state->selected=(state->selected+state->count-1)%state->count;else if(data->EventKey==ImGuiKey_DownArrow)state->selected=(state->selected+1)%state->count;}
 if(data->EventFlag==ImGuiInputTextFlags_CallbackCompletion&&state->ready&&state->count)mention_choose(state,social_service_get(&service));
 char query[64];int start=0,path_list=0;bool valid=mention_token(data->Buf,data->CursorPos,&start,query,sizeof(query)),emoji=false,stamp=false,path=false;
 if(!valid)valid=emoji=emoji_query_token(data->Buf,data->CursorPos,&start,query,sizeof(query));
 if(!valid)valid=stamp=stamp_query_token(data->Buf,data->CursorPos,&start,query,sizeof(query));
 if(!valid)valid=path=path_query_token(data->Buf,data->CursorPos,&start,&path_list,query,sizeof(query));
 if(valid&&(emoji!=state->emoji||stamp!=state->stamp||path!=state->path||(path&&path_list!=state->path_list))){state->valid=false;state->emoji=emoji;state->stamp=stamp;state->path=path;state->path_list=path_list;}
 if(valid&&(!state->valid||start!=state->start||data->CursorPos!=state->cursor||strcmp(query,state->query))){state->update_at=igGetTime()+.25;state->ready=false;state->dismissed=false;state->count=0;snprintf(state->query,sizeof(state->query),"%s",query);state->selected=0;}
 state->valid=valid;state->start=start;state->cursor=data->CursorPos;return 0;
}
static void draw_mention_picker(mention_picker_state* state,const social_snapshot* d,ImVec2 input_min,ImVec2 input_max,bool active){
 clan_emoji_search_poll();
 if(!state->valid||state->dismissed)return;
 // Timestamps: every style for the time typed (now while none is), right away.
 if(state->stamp&&active){long long typed=state->query[0]?atoll(state->query):0;state->stamp_when=typed>0?typed:(long long)time(NULL);
   if(state->selected>=7)state->selected=0;state->count=7;state->ready=true;}
 // Settings and profile paths: the names of the list that start with what is typed, right away.
 if(state->path&&active){int count=path_matches(state->path_list,state->query,state->paths,16);if(state->selected>=count)state->selected=0;state->count=count;state->ready=true;}
 // Clan emojis: the player's clans' first, then what a search of other clans' public ones found (it answers later).
 if(state->emoji&&active&&igGetTime()>=state->update_at){int count=0;
   for(size_t i=0;i<d->team_count&&count<10;i++)if(clan_emoji_own(d,&d->teams[i]))for(int k=0;k<d->teams[i].emoji_count&&count<10;k++)if(!strncmp(d->teams[i].emojis[k].name,state->query,strlen(state->query))){state->emojis[count]=d->teams[i].emojis[k];snprintf(state->emojis[count].tag,sizeof(state->emojis[count].tag),"%s",d->teams[i].tag);count++;}
   if(strcmp(clan_emoji_found_query,state->query))clan_emoji_search(state->query);
   if(clan_emoji_found_query[0]&&!strncmp(state->query,clan_emoji_found_query,strlen(clan_emoji_found_query)))for(int i=0;i<clan_emoji_found_count&&count<10;i++){bool there=false;for(int k=0;k<count;k++)there|=state->emojis[k].id==clan_emoji_found[i].id;if(!there&&!strncmp(clan_emoji_found[i].name,state->query,strlen(state->query)))state->emojis[count++]=clan_emoji_found[i];}
   if(state->selected>=count)state->selected=0;state->count=count;state->ready=true;}
 // Players: the snapshot's own first, then what the server's search found (slim snapshots only carry related players,
 // so a stranger is found by the search). Rebuilt every frame so late search answers and profiles join the list;
 // the selected player keeps the highlight. Not while a pick is waiting to be inserted.
 if(!state->emoji&&!state->stamp&&!state->path&&active&&!state->insert[0]&&igGetTime()>=state->update_at){
   social_id selected=state->ready&&state->selected<state->count?state->users[state->selected]:0;int count=0,limit=state->team?MENTION_ROWS:10;
   // A clan chat: the clan's own members first (not the suspended), a separator, then everyone else.
   if(state->team)for(size_t i=0;i<d->membership_count&&count<MENTION_MEMBERS;i++){const social_membership* m=&d->memberships[i];if(m->team_id!=state->team||social_is_suspended(m))continue;const social_profile* p=social_get_profile(d,m->user_id);bool there=false;for(int j=0;j<count&&!there;j++)there=state->users[j]==m->user_id;if(!there&&p&&p->ready&&p->id!=d->self_id&&p->id!=99999&&p->handle[0]&&(mention_prefix(p->handle,state->query)||mention_prefix(p->name,state->query)))state->users[count++]=p->id;}
   int split=count;
   for(size_t i=0;i<d->user_count&&count<limit;i++){const social_profile* p=&d->users[i];bool there=false;for(int j=0;j<split&&!there;j++)there=state->users[j]==p->id;if(!there&&p->ready&&p->id!=d->self_id&&p->id!=99999&&p->handle[0]&&(mention_prefix(p->handle,state->query)||mention_prefix(p->name,state->query)))state->users[count++]=p->id;}
   if(state->query[0]&&count<limit&&!new_chat_open&&!service.search_pending&&strcmp(service.search_query,state->query)&&social_service_execute(&service,&(social_command){.action=SOCIAL_SEARCH_USERS,.text=state->query})){snprintf(service.search_query,sizeof(service.search_query),"%s",state->query);service.search_count=service.search_total=0;service.search_pending=true;}
   if(state->query[0]&&!strcmp(service.search_query,state->query))for(size_t k=0;k<service.search_count&&count<limit;k++){social_id id=service.search_ids[k];bool there=id==d->self_id||id==99999;for(int j=0;j<count&&!there;j++)there=state->users[j]==id;if(there)continue;const social_profile* p=social_get_profile(d,id);if(p&&p->ready&&p->handle[0])state->users[count++]=id;}
   state->selected=0;for(int j=0;j<count;j++)if(state->users[j]==selected)state->selected=j;state->count=count;state->split=split>0&&split<count?split:0;state->ready=true;}
 if(!state->ready||!state->count)return;
 if(active&&igIsKeyPressed_Bool(ImGuiKey_Escape,false)){state->dismissed=true;return;}
 ImGuiViewport* viewport=igGetMainViewport();float height=state->count*(state->stamp||state->path?igGetTextLineHeightWithSpacing():igGetFrameHeightWithSpacing())+16+(!state->emoji&&!state->path&&state->split?igGetStyle()->ItemSpacing.y+1:0);float width=fminf(360,input_max.x-input_min.x);float y=fmaxf(viewport->WorkPos.y,input_min.y-height-4);
 igSetNextWindowPos((ImVec2){input_min.x,y},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width,height},ImGuiCond_Always);
 char name[64];snprintf(name,sizeof(name),"##mention_picker_%u",state->id);bool hover=false;
 // Kept above the chat window: it overlaps the messages, and focusing the chat window again would hide it behind.
 // Hover allows the row's own press, or the list vanished between press and release and the click did nothing.
 if(igBegin(name,NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing)){igBringWindowToDisplayFront(igGetCurrentWindow());hover=igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);if(state->stamp)for(int i=0;i<state->count;i++){char example[96],label[160];fmt_stamp_text(state->stamp_when,STAMP_STYLES[i],example,sizeof(example));snprintf(label,sizeof(label),"%s###stamp_%d",example,i);
   ImVec2 row;igGetCursorScreenPos(&row);if(igSelectable_Bool(label,i==state->selected,0,(ImVec2){0,0})){state->selected=i;mention_choose(state,d);}
   char code[8];snprintf(code,sizeof(code),":%c>",STAMP_STYLES[i]);ImVec2 size;igCalcTextSize(&size,code,NULL,false,-1);ImVec2 high;igGetItemRectMax(&high);
   ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){high.x-size.x-4,row.y},0xff8a8a8a,code,NULL);}
 else if(state->path)for(int i=0;i<state->count;i++){char label[80];path_suggestion_name(state->paths[i],label,sizeof(label));if(path_suggestions[state->paths[i]].deeper)snprintf(label+strlen(label),sizeof(label)-strlen(label),"  >");
   igPushID_Int(i);if(igSelectable_Bool(label,i==state->selected,0,(ImVec2){0,0})){state->selected=i;mention_choose(state,d);}igPopID();}
 else if(state->emoji)for(int i=0;i<state->count;i++){if(clan_emoji_row(d,&state->emojis[i],i==state->selected)){state->selected=i;mention_choose(state,d);}}else for(int i=0;i<state->count;i++){if(i&&i==state->split)igSeparator();const social_profile* p=social_get_profile(d,state->users[i]);if(!p)continue;char label[160];snprintf(label,sizeof(label),"@%s  %s###mention_%u",p->handle,p->name,p->id);if(igSelectable_Bool(label,i==state->selected,0,(ImVec2){0,0})){state->selected=i;mention_choose(state,d);}}}igEnd();
 if(!active&&!hover&&!state->insert[0]){state->valid=false;state->ready=false;}
}
// Square button with one icon glyph centered on its drawn bounds; the icon
// font pads advances, so label alignment leaves icons visibly off-center.
static bool icon_button(const char* id,ImWchar icon,float side) {
  return ui_social_icon_button(id,icon,(ImVec2){side,side});
}
static void emoji_insert(char* input,mention_picker_state* state,uint32_t code) {
  char text[5];int n=emoji_utf8(code,text),length=(int)strlen(input);
  if(length+n>=SOCIAL_TEXT)return;
  int at=state->cursor;if(at<0||at>length)at=length;
  while(at<length&&((unsigned char)input[at]&0xc0)==0x80)at++;
  memmove(input+at+n,input+at,(size_t)(length-at+1));memcpy(input+at,text,(size_t)n);state->cursor=at+n;
}
// The chat picker (emojis, GIFs, stickers) and voice messages: chat_picker_ui.inc and chat_voice_ui.inc, below.
static bool emoji_grid(uint32_t* picked);
static void info_icon(const char* text);
static void accounts_button(ImVec2 at,float side);
static void profile_card_begin(const char* id);
static void profile_card_end(void);
#include "achievement_ui.inc"
static void draw_picture_shape(const uint32_t* pixels,int w,int h,ImVec2 pos,ImVec2 size,bool round);
static void privacy_hint(const char* text);
static bool social_section_dropdown(const char* id,const char* name,ImVec2* lo,ImVec2* hi){
  ImVec2 room;igGetContentRegionAvail(&room);
  igSetNextItemWidth(room.x);
  igGetCursorScreenPos(lo);
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){10,igGetFrameHeight()*.33f});
  *hi=(ImVec2){lo->x+room.x,lo->y+igGetFrameHeight()};
  bool open=igBeginCombo(id,name,ImGuiComboFlags_HeightLarge);
  igPopStyleVar(1);
  return open;
}
#include "snake_tags_ui.inc"
#include "gif_ui.inc"
#include "chat_picker_ui.inc"
#include "chat_voice_ui.inc"
#include "gifts_ui.inc"
#include "decoration_studio_ui.inc"
#include "clan_decorations_ui.inc"
#include "clan_achievements_ui.inc"
#include "reward_fx.inc"
#include "store_ui.inc"
#include "market_ui.inc"
#include "profile_accent.inc"
// A message as a chat list shows it in one line: a GIF message as "Sent a GIF", not its address.
static const char* fmt_plain(const char* text,char* out,size_t size);
static const char* message_preview(const char* text){game_layout layout;char layout_name[GAME_LAYOUT_NAME_SIZE];if(game_layout_read_message(text,&layout,layout_name))return LocalizeText("TEXT_LAYOUT_SHARED");char url[SOCIAL_TEXT];static char plain[4][SOCIAL_TEXT];static char unformatted[4][SOCIAL_TEXT];static int turn;if(gif_message_address(text,url,sizeof(url)))return LocalizeText("TEXT_SENT_A_GIF");if(strpbrk(text,"*_~`|<>")){turn=(turn+1)%4;text=fmt_plain(text,unformatted[turn],sizeof(unformatted[turn]));}if(!strstr(text,"<:"))return text;turn=(turn+1)%4;return clan_emoji_plain(text,plain[turn],sizeof(plain[turn]));}
// Message replies (backend replies.go). A chat is known by its channel and target (chat_key). The message being
// answered, the one a quote was clicked to show (looked for, a page more at a time, until it is found or the history
// ends) and the one flashing once it is shown.
static social_id reply_to,jump_to,flash_id;static uint64_t reply_key,jump_key,menu_key;static double flash_until;
// Editing one of the player's own messages (backend message_edit.go): which, in which chat, whether its text is still to
// be put in the input, and what the input held before, given back when the edit is saved or left.
static social_id edit_id;static uint64_t edit_key;static bool edit_pending;static char edit_draft[SOCIAL_TEXT];
#define CHAT_EDIT_SECONDS 3600
// Whether the player may still edit m: their own plain text message (no GIF, sticker, picture, gift, clip, tag or
// achievement) in the Global, Regional, clan or private chat, sent less than an hour ago. A STAFF message is only its
// real sender's (staff_actor), in the STAFF conversation too (C3).
static bool message_editable(const social_snapshot* d,const social_message* m){char gif[SOCIAL_TEXT];
  return m&&(m->sender_id==d->self_id||(m->sender_id==99999&&m->staff_actor==d->self_id&&d->self_id))&&!m->system&&!m->moderation&&(m->channel==SOCIAL_GLOBAL||m->channel==SOCIAL_REGIONAL||m->channel==SOCIAL_TEAM||m->channel==SOCIAL_PARTY||m->channel==SOCIAL_DM||(m->channel==SOCIAL_STAFF&&m->sender_id==99999))&&!m->sticker&&!m->image.name[0]&&!m->voice.name[0]&&!m->gift&&!m->clip.key[0]&&!m->tag_invite&&!m->achievement&&m->text[0]&&!gif_message_address(m->text,gif,sizeof(gif))&&time(NULL)-m->created_at<CHAT_EDIT_SECONDS;}
static uint64_t chat_key(social_channel channel,social_id target){return ((uint64_t)channel<<32)|target;}
// Replies go with ordinary messages only (not the staff and ticket conversations).
static bool reply_allowed(social_channel channel){return channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL||channel==SOCIAL_TEAM||channel==SOCIAL_PARTY||channel==SOCIAL_DM;}
static bool in_chat(const social_snapshot* d,const social_message* m,social_channel channel,social_id target){
  if(m->channel!=channel)return false;
  if((channel==SOCIAL_TEAM||channel==SOCIAL_PARTY||channel==SOCIAL_STAFF||channel==SOCIAL_TICKET)&&m->target_id!=target)return false;
  if(channel==SOCIAL_DM&&!((m->sender_id==target&&m->target_id==d->self_id)||(m->sender_id==d->self_id&&m->target_id==target)))return false;
  return true;}
static const char* reply_kind_label(const char* kind){
  return !strcmp(kind,"gif")?LocalizeText("TEXT_SENT_A_GIF"):!strcmp(kind,"sticker")?LocalizeText("TEXT_REPLY_KIND_STICKER"):!strcmp(kind,"gift")?LocalizeText("TEXT_REPLY_KIND_GIFT"):!strcmp(kind,"clip")?LocalizeText("TEXT_REPLY_KIND_CLIP"):!strcmp(kind,"tag")?LocalizeText("TEXT_REPLY_KIND_TAG"):!strcmp(kind,"achievement")?LocalizeText("TEXT_REPLY_KIND_ACHIEVEMENT"):"";}
// One line of a quote: what the original said, its line breaks as spaces.
static void reply_line(const char* text,char* out,size_t size){clan_emoji_plain(text,out,size);for(char* c=out;*c;c++)if(*c=='\n'||*c=='\r'||*c=='\t')*c=' ';}
static const char* reply_body(const social_message* m,char* out,size_t size){
  if(m->reply.deleted)return LocalizeText("TEXT_REPLY_DELETED");
  if(m->reply.kind[0])return reply_kind_label(m->reply.kind);
  // Its censored words starred (chat_censor_ui.inc).
  char starred[SOCIAL_REPLY_TEXT];censor_star_text(social_service_get(&service),m->reply.text,m->reply.censor,m->reply.censor_count,starred,sizeof(starred));
  reply_line(starred,out,size);return out;}
// The quote above a reply's text: a bar in the original sender's colour, their name and the start of what they said.
// Clicking it shows the original.
static bool draw_reply_quote(const social_snapshot* d,social_channel channel,social_id target,const social_message* m,float width){
  char line[SOCIAL_REPLY_TEXT];const char* body=reply_body(m,line,sizeof(line));const char* who=m->reply.deleted?"":name_of(d,m->reply.sender);
  float height=igGetTextLineHeight();ImVec2 at,who_size,body_size;igGetCursorScreenPos(&at);igCalcTextSize(&who_size,who,NULL,false,-1);igCalcTextSize(&body_size,body,NULL,false,-1);
  float w=fmaxf(40,fminf(width,fmaxf(who_size.x,body_size.x)+20)),h=(who[0]?height*2:height)+8;
  bool clicked=igInvisibleButton("##reply_quote",(ImVec2){w,h},0),hot=igIsItemHovered(0)&&!m->reply.deleted;
  ImDrawList* draw=igGetWindowDrawList();ImU32 color=m->reply.deleted?0xff998c80:igColorConvertFloat4ToU32(chat_name_color(d,channel,target,m->reply.sender));
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+w,at.y+h},hot?0x26ffffff:0x14ffffff,4,0);
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+3,at.y+h},color,4,ImDrawFlags_RoundCornersLeft);
  ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+w-6,at.y+h},true);float y=at.y+4;
  if(who[0]){ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+10,y},color,who,NULL);y+=height;}
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+10,y},igGetColorU32_Col(ImGuiCol_TextDisabled,1),body,NULL);ImDrawList_PopClipRect(draw);
  if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);if(m->reply.text[0]&&body_size.x+20>width)igSetTooltip("%s",line);}
  return clicked&&!m->reply.deleted;
}
static void reply_quote(const social_snapshot* d,social_channel channel,social_id target,const social_message* m,float width){
  if(draw_reply_quote(d,channel,target,m,width)){jump_to=m->reply.id;jump_key=chat_key(channel,target);}
}
// The curved reply arrow, drawn in a box of size at at.
static void draw_reply_arrow(ImDrawList* draw,ImVec2 at,float size,ImU32 color){
  float x=at.x+size*.5f,y=at.y+size*.5f,r=size*.28f;
  ImVec2 curve[]={{x-r,y-r*.35f},{x+r*.25f,y-r*.35f},{x+r,y+r*.1f},{x+r,y+r}};
  ImDrawList_AddBezierCubic(draw,curve[0],curve[1],curve[2],curve[3],color,1.6f,12);
  ImDrawList_AddTriangleFilled(draw,(ImVec2){x-r-r*.55f,y-r*.35f},(ImVec2){x-r+r*.15f,y-r*.95f},(ImVec2){x-r+r*.15f,y+r*.25f},color);}
// Message reactions (backend reactions.go). Under a message, a chip for each emoji with how many reacted (the
// player's own highlighted; clicking one adds or takes off the player's reaction), and a gray smiley with a plus,
// beside the reply arrow and after the chips, opening the picker: the player's recent emojis (asked of the server
// when the picker opens) and More for every emoji.
static social_id react_target;static uint64_t react_key;static bool react_open,react_more;static ImVec2 react_pos;
static char react_recent[16][48];static int react_recent_count;static double react_recent_asked=-1000;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* react_recent_job;
#endif
static const char* const react_defaults[]={"\xf0\x9f\x91\x8d","\xe2\x9d\xa4\xef\xb8\x8f","\xf0\x9f\x98\x82","\xf0\x9f\x94\xa5","\xf0\x9f\x98\xae","\xf0\x9f\x98\xa2","\xf0\x9f\x8e\x89","\xf0\x9f\x90\x8d"};
static void react_recent_add(const char* emoji){
  int at=react_recent_count;for(int i=0;i<react_recent_count;i++)if(!strcmp(react_recent[i],emoji)){at=i;break;}
  if(at==react_recent_count&&react_recent_count<16)react_recent_count++;if(at>=react_recent_count)at=react_recent_count-1;
  memmove(react_recent[1],react_recent[0],sizeof(react_recent[0])*(size_t)at);snprintf(react_recent[0],sizeof(react_recent[0]),"%s",emoji);}
static void react_recent_fetch(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(react_recent_job||igGetTime()-react_recent_asked<30)return;react_recent_asked=igGetTime();
  char url[512];if(social_remote_address(&service,"/v1/reactions/recent?emoji=1",url,sizeof(url)))react_recent_job=social_https_begin(url,ui_social_token(),NULL);
#endif
}
static void react_recent_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!react_recent_job||!InterlockedCompareExchange(&react_recent_job->done,0,0))return;
  if(react_recent_job->status==200&&react_recent_job->response){struct mg_str json=mg_str_n(react_recent_job->response,react_recent_job->length);int count=0;
    for(int i=0;i<16;i++){char path[24];snprintf(path,sizeof(path),"$.recent[%d]",i);char* v=mg_json_get_str(json,path);if(!v)break;if(v[0]&&strlen(v)<sizeof(react_recent[0]))snprintf(react_recent[count++],sizeof(react_recent[0]),"%s",v);mg_free(v);}
    react_recent_count=count;
    // What draws the clan emojis among them.
    struct mg_str list=mg_json_get_tok(json,"$.emojis"),e;int refs=0;
    for(size_t at=0;refs<16&&(at=mg_json_next(list,at,NULL,&e))>0;){social_clan_emoji* x=&clan_emoji_recent[refs];memset(x,0,sizeof(*x));double v=0;if(mg_json_get_num(e,"$.id",&v))x->id=(social_id)v;v=0;if(mg_json_get_num(e,"$.team",&v))x->team=(social_id)v;
      char* s=mg_json_get_str(e,"$.name");if(s){snprintf(x->name,sizeof(x->name),"%s",s);mg_free(s);}s=mg_json_get_str(e,"$.hash");if(s){snprintf(x->hash,sizeof(x->hash),"%s",s);mg_free(s);}s=mg_json_get_str(e,"$.tag");if(s){snprintf(x->tag,sizeof(x->tag),"%s",s);mg_free(s);}
      if(x->id&&x->name[0]&&strlen(x->hash)==16)refs++;}
    clan_emoji_recent_count=refs;}
  social_https_release(react_recent_job);react_recent_job=NULL;
#endif
}
// Adds the player's reaction with emoji, or takes it off when it is there already.
static void react_send(const social_message* m,const char* emoji){
  bool mine=false;for(size_t i=0;i<m->reaction_count;i++)if(!strcmp(m->reactions[i].emoji,emoji))mine=m->reactions[i].mine;
  if(!mine&&m->reaction_count>=SOCIAL_REACTIONS){bool there=false;for(size_t i=0;i<m->reaction_count;i++)there|=!strcmp(m->reactions[i].emoji,emoji);if(!there)return;}
  run((social_command){.action=SOCIAL_REACT,.item_id=m->id,.text=emoji,.value=mine?0:1});if(!mine){react_recent_add(emoji);if(!strncmp(emoji,"<:",2))ui_settings_mark_seen("REACTION_CLAN_EMOJIS");}}
// The add-reaction mark: a gray smiley with a plus at its top right, in a box of size at at.
static void draw_add_reaction(ImDrawList* draw,ImVec2 at,float size,ImU32 color,ImU32 back){
  float r=size*.36f;ImVec2 c={at.x+size*.44f,at.y+size*.54f};
  ImDrawList_AddCircle(draw,c,r,color,20,1.4f);
  ImDrawList_AddCircleFilled(draw,(ImVec2){c.x-r*.36f,c.y-r*.22f},r*.12f,color,8);ImDrawList_AddCircleFilled(draw,(ImVec2){c.x+r*.36f,c.y-r*.22f},r*.12f,color,8);
  ImDrawList_PathArcTo(draw,c,r*.55f,.35f,2.79f,10);ImDrawList_PathStroke(draw,color,0,1.3f);
  ImVec2 p={at.x+size*.8f,at.y+size*.22f};float q=size*.2f;ImDrawList_AddCircleFilled(draw,p,q+1.5f,back,12);
  ImDrawList_AddLine(draw,(ImVec2){p.x-q*.7f,p.y},(ImVec2){p.x+q*.7f,p.y},color,1.4f);ImDrawList_AddLine(draw,(ImVec2){p.x,p.y-q*.7f},(ImVec2){p.x,p.y+q*.7f},color,1.4f);}
// Message translation. Every message carries the language it seems to be in (lang, backend language_detect.go); left
// of the add-reaction smiley, a translate button: on the message under the mouse, and always, highlighted, on messages
// in another language than the player's. Pressing it translates the message here, on the player's own computer: it
// asks a free translation service directly (Google's, then MyMemory), never the Vlither server. Clan emojis,
// :shortcodes:, @mentions and links are never sent; only the words between them are. The translation shows under the
// original; pressing the button again hides it. Translations are kept for the run, the last CHAT_TRANSLATIONS of them.
#define CHAT_TRANSLATIONS 48
#define TRANSLATE_SEGMENTS 16
typedef struct {social_id id;int state;bool shown;char lang[8],from[8],target[8],source[1728],text[4608];double used;
  // MyMemory takes one part at a time: the next part of source to look at, and what is put together so far (text).
  int stage;size_t cursor;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job;
#endif
} chat_translation;
enum {TRANSLATE_PENDING=1,TRANSLATE_DONE,TRANSLATE_SAME,TRANSLATE_FAILED};
enum {TRANSLATE_GOOGLE,TRANSLATE_MYMEMORY};
static chat_translation chat_translations[CHAT_TRANSLATIONS];
static double translate_google_rest,translate_stamps[12];
// The player's own language, its base ("pt" of pt-BR).
static void translate_own_language(char* out,size_t size){const char* code=localization_active_code();size_t n=strcspn(code?code:"en","-_");if(!code||!n)code="en",n=2;snprintf(out,size,"%.*s",(int)(n<size?n:size-1),code);for(char* c=out;*c;c++)*c=(char)tolower((unsigned char)*c);}
// Whether a message is one words of which can be translated: a text, no sticker, GIF, clip, gift, tag or achievement.
static bool translatable_message(const social_message* m){game_layout layout;char layout_name[GAME_LAYOUT_NAME_SIZE];if(game_layout_read_message(m->text,&layout,layout_name))return false;char gif[SOCIAL_TEXT];return !m->system&&m->text[0]&&!m->sticker&&!m->image.name[0]&&!m->voice.name[0]&&!m->clip.key[0]&&!m->gift&&!m->tag_invite&&!m->achievement&&!gif_message_address(m->text,gif,sizeof(gif));}
// A message the player is pointed to: in another language than theirs, by someone else.
static bool foreign_message(const social_snapshot* d,const social_message* m){if(!m->lang[0]||m->sender_id==d->self_id||!translatable_message(m))return false;char own[8];translate_own_language(own,sizeof(own));return strcmp(own,m->lang)!=0;}
// A language's name as its speakers write it, for the Latin-script ones; the others by their code.
static const char* translate_language_name(const char* code){static const char* const names[][2]={{"en","English"},{"pt","Português"},{"es","Español"},{"fr","Français"},{"de","Deutsch"},{"it","Italiano"},{"nl","Nederlands"},{"tr","Türkçe"},{"pl","Polski"},{"id","Bahasa Indonesia"}};
  for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++)if(!strcmp(names[i][0],code))return names[i][1];static char upper[8];snprintf(upper,sizeof(upper),"%s",code);for(char* c=upper;*c;c++)*c=(char)toupper((unsigned char)*c);return upper;}
static chat_translation* translation_of(social_id id,const char* source){
  char target[8];translate_own_language(target,sizeof(target));
  for(int i=0;i<CHAT_TRANSLATIONS;i++){chat_translation* t=&chat_translations[i];if(t->id==id&&!strcmp(t->target,target)&&!strcmp(t->source,source))return t;}
  return NULL;
}
// The length of what is kept as it is at s (a clan emoji, GIF, :shortcode:, @mention or link), 0 for none.
static size_t translate_kept(const char* s){
  size_t n=0;
  if(s[0]=='\n'&&s[1]=='\n')return strspn(s,"\n");
  if(!strncmp(s,"<:",2)){n=2;while((s[n]>='a'&&s[n]<='z')||(s[n]>='0'&&s[n]<='9')||s[n]=='_')n++;if(n<4||n>34||s[n]!=':')return 0;size_t digits=++n;while(s[n]>='0'&&s[n]<='9')n++;return n>digits&&n-digits<=10&&s[n]=='>'?n+1:0;}
  if(!strncmp(s,"<gif>",5)){const char* end=strstr(s,"</gif>");return end?(size_t)(end-s)+6:0;}
  if(s[0]==':'){n=1;while((s[n]>='a'&&s[n]<='z')||(s[n]>='0'&&s[n]<='9')||s[n]=='_'||s[n]=='+'||s[n]=='-')n++;return n>=3&&n<=33&&s[n]==':'?n+1:0;}
  if(s[0]=='@'){n=1;while(isalnum((unsigned char)s[n])||s[n]=='.'||s[n]=='_'||s[n]=='-')n++;return n>=3&&n<=33?n:0;}
  if(!strncasecmp(s,"http://",7)||!strncasecmp(s,"https://",8)||!strncasecmp(s,"www.",4)){while(s[n]&&!isspace((unsigned char)s[n]))n++;return n;}
  return 0;}
// The next part of s from at: its length, and whether it is kept as it is (a kept token, or no letters at all).
static size_t translate_part(const char* s,size_t at,bool* keep){
  size_t n=translate_kept(s+at);if(n){*keep=true;return n;}
  bool letters=false;n=0;while(s[at+n]&&(n==0||!translate_kept(s+at+n))){unsigned char c=(unsigned char)s[at+n];letters|=isalpha(c)||c>=0x80;n++;}
  *keep=!letters;return n;}
// A part without the spaces around it.
static void translate_trimmed(const char* s,size_t length,const char** start,size_t* n){while(length&&isspace((unsigned char)*s))s++,length--;while(length&&isspace((unsigned char)s[length-1]))length--;*start=s;*n=length;}
static void translate_append(chat_translation* t,const char* s,size_t n){size_t used=strlen(t->text);if(used+n>=sizeof(t->text))n=sizeof(t->text)-1-used;memcpy(t->text+used,s,n);t->text[used+n]=0;}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// Asks Google for every part at once (a form with one q each).
static bool translate_ask_google(chat_translation* t,const char* own){
  size_t size=4*sizeof(t->source)+64;char* form=calloc(1,size);if(!form)return false;size_t used=0;int count=0;
  for(size_t at=0,n;t->source[at];at+=n){bool keep;n=translate_part(t->source,at,&keep);if(keep)continue;const char* start;size_t length;translate_trimmed(t->source+at,n,&start,&length);
    if(++count>TRANSLATE_SEGMENTS){free(form);return false;}used+=snprintf(form+used,size-used,"%sq=",used?"&":"");used+=mg_url_encode(start,length,form+used,size-used);}
  char url[200];snprintf(url,sizeof(url),"https://clients5.google.com/translate_a/t?client=dict-chrome-ex&sl=auto&tl=%s",own);
  t->job=count?social_https_begin_outside(url,form):NULL;free(form);t->stage=TRANSLATE_GOOGLE;return t->job!=NULL;}
// Asks MyMemory for the next part to translate from t->cursor on, after copying the kept parts before it; false when
// none is left (the translation is then complete) or it cannot be asked.
static bool translate_ask_memory(chat_translation* t,const char* own,bool* complete){
  *complete=false;
  for(size_t n;t->source[t->cursor];t->cursor+=n){bool keep;n=translate_part(t->source,t->cursor,&keep);if(keep){translate_append(t,t->source+t->cursor,n);continue;}
    const char* start;size_t length;translate_trimmed(t->source+t->cursor,n,&start,&length);char q[3*sizeof(t->source)+1],url[sizeof(q)+128];mg_url_encode(start,length,q,sizeof(q));
    if(snprintf(url,sizeof(url),"https://api.mymemory.translated.net/get?q=%s&langpair=%s%%7C%s",q,t->lang[0]?t->lang:"autodetect",own)>=(int)sizeof(url))return false;
    t->job=social_https_begin_outside(url,NULL);t->stage=TRANSLATE_MYMEMORY;return t->job!=NULL;}
  *complete=true;return false;}
#endif
static void translate_toggle(social_id id,const char* source,const char* lang){
  chat_translation* t=translation_of(id,source);
  if(t&&t->state==TRANSLATE_PENDING)return;
  if(t&&t->state!=TRANSLATE_FAILED){t->shown=!t->shown;t->used=igGetTime();return;}
  if(!t){t=&chat_translations[0];for(int i=1;i<CHAT_TRANSLATIONS;i++){chat_translation* c=&chat_translations[i];if(!c->id){t=c;break;}if(c->used<t->used&&c->state!=TRANSLATE_PENDING)t=c;}}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(t->job){social_https_release(t->job);t->job=NULL;}
#endif
  memset(t,0,sizeof(*t));t->id=id;t->shown=true;t->used=igGetTime();t->state=TRANSLATE_FAILED;
  snprintf(t->source,sizeof(t->source),"%s",source);snprintf(t->lang,sizeof(t->lang),"%s",lang);
  translate_own_language(t->target,sizeof(t->target));
  if(t->lang[0]&&!strcmp(t->lang,t->target)){t->state=TRANSLATE_SAME;return;}
  // At most 12 a minute, as a courtesy to the free services.
  double now=igGetTime();int slot=0;for(int i=0;i<12;i++){if(translate_stamps[i]<translate_stamps[slot])slot=i;}
  if(translate_stamps[slot]>0&&now-translate_stamps[slot]<60)return;translate_stamps[slot]=now;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  bool complete=false;
  if((now>=translate_google_rest&&translate_ask_google(t,t->target))||translate_ask_memory(t,t->target,&complete))t->state=TRANSLATE_PENDING;
#endif
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// Puts Google's answer together with the kept parts; false when it does not fit the question.
static bool translate_google_answer(chat_translation* t,struct mg_str json){
  int count=0;for(size_t at=0,n;t->source[at];at+=n){bool keep;n=translate_part(t->source,at,&keep);count+=!keep;}
  char* out[TRANSLATE_SEGMENTS]={0};int got=0;bool ok=true;char path[24];
  // With one part, the answer can be the bare ["text","lang"].
  char* first=mg_json_get_str(json,"$[0]");char* second=mg_json_get_str(json,"$[1]");
  if(count==1&&first&&second){out[got++]=first;snprintf(t->from,sizeof(t->from),"%s",second);mg_free(second);}
  else{mg_free(first);mg_free(second);
    for(int i=0;i<count&&ok;i++){snprintf(path,sizeof(path),"$[%d]",i);char* text=mg_json_get_str(json,path);
      if(!text){snprintf(path,sizeof(path),"$[%d][0]",i);text=mg_json_get_str(json,path);snprintf(path,sizeof(path),"$[%d][1]",i);char* lang=mg_json_get_str(json,path);if(lang&&!t->from[0])snprintf(t->from,sizeof(t->from),"%s",lang);mg_free(lang);}
      if(text)out[got++]=text;else ok=false;}}
  ok=ok&&got==count;
  if(ok){t->text[0]=0;int i=0;for(size_t at=0,n;t->source[at];at+=n){bool keep;n=translate_part(t->source,at,&keep);if(keep){translate_append(t,t->source+at,n);continue;}
      const char* start;size_t length;translate_trimmed(t->source+at,n,&start,&length);translate_append(t,t->source+at,(size_t)(start-(t->source+at)));
      const char* x;size_t xn;translate_trimmed(out[i],strlen(out[i]),&x,&xn);translate_append(t,x,xn);i++;
      translate_append(t,start+length,n-(size_t)(start-(t->source+at))-length);}}
  for(int i=0;i<got;i++)mg_free(out[i]);return ok;}
#endif
static void translate_finish(chat_translation* t){
  size_t n=strcspn(t->from,"-_");t->from[n]=0;for(char* c=t->from;*c;c++)*c=(char)tolower((unsigned char)*c);
  char trimmed[sizeof(t->text)];const char* start;size_t length;translate_trimmed(t->text,strlen(t->text),&start,&length);snprintf(trimmed,sizeof(trimmed),"%.*s",(int)length,start);snprintf(t->text,sizeof(t->text),"%s",trimmed);
  t->state=!t->text[0]?TRANSLATE_FAILED:!strcmp(t->from,t->target)||!strcmp(t->text,t->source)?TRANSLATE_SAME:TRANSLATE_DONE;}
static void translate_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  for(int i=0;i<CHAT_TRANSLATIONS;i++){chat_translation* t=&chat_translations[i];if(!t->job||!InterlockedCompareExchange(&t->job->done,0,0))continue;
    social_https_job* job=t->job;t->job=NULL;bool complete=false;
    struct mg_str json=job->status==200&&job->response?mg_str_n(job->response,job->length):mg_str_n("",0);
    if(t->stage==TRANSLATE_GOOGLE){
      if(json.len&&translate_google_answer(t,json))translate_finish(t);
      // Refused or not understood: Google is left alone a few minutes, MyMemory is asked.
      else{translate_google_rest=igGetTime()+180;t->text[0]=0;t->from[0]=0;t->cursor=0;if(!translate_ask_memory(t,t->target,&complete))t->state=TRANSLATE_FAILED;}}
    else{char* text=json.len?mg_json_get_str(json,"$.responseData.translatedText"):NULL;double status=0;bool quota=false;if(json.len){mg_json_get_num(json,"$.responseStatus",&status);mg_json_get_bool(json,"$.quotaFinished",&quota);}
      if(!text||!text[0]||quota||status!=200)t->state=TRANSLATE_FAILED;
      else{char* lang=mg_json_get_str(json,"$.responseData.detectedLanguage");if(lang){snprintf(t->from,sizeof(t->from),"%s",lang);mg_free(lang);}else if(!t->from[0])snprintf(t->from,sizeof(t->from),"%s",t->lang);
        bool keep;size_t n=translate_part(t->source,t->cursor,&keep);const char* start;size_t length;translate_trimmed(t->source+t->cursor,n,&start,&length);
        translate_append(t,t->source+t->cursor,(size_t)(start-(t->source+t->cursor)));const char* x;size_t xn;translate_trimmed(text,strlen(text),&x,&xn);translate_append(t,x,xn);translate_append(t,start+length,n-(size_t)(start-(t->source+t->cursor))-length);t->cursor+=n;
        if(!translate_ask_memory(t,t->target,&complete))t->state=complete?(translate_finish(t),t->state):TRANSLATE_FAILED;}
      mg_free(text);}
    social_https_release(job);}
#endif
}
// The translate icon (app/res/textures/translate.png, the same picture as the website's): two speech bubbles, 文 and A.
static uint32_t* translate_icon_pixels;static int translate_icon_w,translate_icon_h;static uint64_t translate_icon_hash;
static void draw_translate_icon(ImDrawList* draw,ImVec2 at,ImVec2 size,ImU32 tint){
  static bool tried;if(!tried){tried=true;int c=0;translate_icon_pixels=(uint32_t*)stbi_load("app/res/textures/translate.png",&translate_icon_w,&translate_icon_h,&c,4);}
  if(!translate_icon_pixels)return;
  // Faded when it is not pointed out: the same picture, drawn over with the window's colour.
  if(!picture_atlas_draw_cached(draw,translate_icon_pixels,translate_icon_w,translate_icon_h,at,(ImVec2){at.x+size.x,at.y+size.y},0,&translate_icon_hash))return;
  if((tint>>24)<0xff)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+size.x,at.y+size.y},(igGetColorU32_Col(ImGuiCol_WindowBg,1)&0x00ffffff)|((0xffu-(tint>>24))<<24),0,0);}
static bool translate_icon_button(float width,float height,bool foreign,bool showing,const char* lang){
  ImVec2 at;igGetCursorScreenPos(&at);
  bool press=igInvisibleButton("##translate",(ImVec2){width,height},0),hot=igIsItemHovered(0);
  if(hot){if(showing)igSetTooltip("%s",LocalizeText("TEXT_TRANSLATE_ORIGINAL_TOOLTIP"));else if(foreign&&lang[0])igSetTooltip(LocalizeText("TEXT_TRANSLATE_FOREIGN_TOOLTIP"),translate_language_name(lang));else igSetTooltip("%s",LocalizeText("TEXT_TRANSLATE_TOOLTIP"));}
  if((foreign&&!showing)||hot)ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x,at.y+1},(ImVec2){at.x+width,at.y+height-1},foreign&&!showing?0x40ffc25e:0x22ffffff,4,0);
  float icon_h=fminf(15*width/26,height-2),icon_w=icon_h*1.6f;
  draw_translate_icon(igGetWindowDrawList(),(ImVec2){at.x+(width-icon_w)*.5f,at.y+(height-icon_h)*.5f},(ImVec2){icon_w,icon_h},hot||foreign||showing?0xffffffff:0x99ffffff);
  return press;
}
static bool translation_ready(const chat_translation* t){
  if(!t||!t->shown)return false;
  if(t->state==TRANSLATE_DONE)return true;
  const char* status=t->state==TRANSLATE_PENDING?"TEXT_TRANSLATING":t->state==TRANSLATE_SAME?"TEXT_TRANSLATE_SAME":"TEXT_TRANSLATE_FAILED";
  igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[ImGuiCol_TextDisabled]);
  igTextWrapped("%s",LocalizeText(status));igPopStyleColor(1);
  return false;
}
// Under the original: the translation, or what became of the request.
static void translation_lines(const social_snapshot* d,const social_message* m,float width){
  chat_translation* t=translation_of(m->id,m->text);if(!translation_ready(t))return;
  // Drawn as the message would be (clan emojis, links), without its mentions: they point into the original's text.
  static social_message copy;copy=*m;snprintf(copy.text,sizeof(copy.text),"%s",t->text);
  if(strlen(t->text)>=sizeof(copy.text)){size_t n=strlen(copy.text);while(n&&((unsigned char)copy.text[n-1]&0xc0)==0x80)n--;if(n&&((unsigned char)copy.text[n-1]&0x80))n--;copy.text[n]=0;}copy.mention_count=0;copy.censor_count=0;copy.effect[0]=0;
  ImVec2 top;igGetCursorScreenPos(&top);igIndent(10);
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.78f,.86f,1,1});draw_chat_text(d,&copy,fmaxf(1,width-10));igPopStyleColor(1);
  igTextDisabled(LocalizeText("TEXT_TRANSLATED_FROM"),translate_language_name(t->from[0]?t->from:m->lang[0]?m->lang:"?"));
  igUnindent(10);ImVec2 bottom;igGetCursorScreenPos(&bottom);
  ImDrawList_AddLine(igGetWindowDrawList(),(ImVec2){top.x+3,top.y+2},(ImVec2){top.x+3,bottom.y-igGetStyle()->ItemSpacing.y-2},0xffffc25e,2);}
static void notice_translation(const social_snapshot* d,social_id id,const char* source,const char* lang,const char* key,link_source links){
  if(!source[0])return;
  chat_translation* t=translation_of(id,source);
  char own[8];translate_own_language(own,sizeof(own));
  bool foreign=lang[0]&&strcmp(lang,own);
  if(translate_icon_button(26,igGetFrameHeight(),foreign,t&&t->shown,lang)){
    translate_toggle(id,source,lang);ui_settings_mark_seen(key);t=translation_of(id,source);
  }
  if(igIsItemVisible()&&!ui_settings_seen(key)){
    static struct {const char* key;int frame;} discoveries[]={
      {"SYSTEM_NOTICE_TRANSLATE",-1},{"BOARD_NOTICE_TRANSLATE",-1},{"ANNOUNCEMENT_TRANSLATE",-1}
    };
    for(size_t i=0;i<sizeof(discoveries)/sizeof(discoveries[0]);i++)if(!strcmp(key,discoveries[i].key)){
      if(discoveries[i].frame!=igGetFrameCount()){item_new_bubble(key);discoveries[i].frame=igGetFrameCount();}
      break;
    }
  }
  if(!translation_ready(t))return;
  ImVec2 top,room;igGetCursorScreenPos(&top);igIndent(10);igGetContentRegionAvail(&room);
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.78f,.86f,1,1});
  if(links.place)draw_rich_text(d,t->text,NULL,false,links,fmaxf(1,room.x));else igTextWrapped("%s",t->text);
  igPopStyleColor(1);
  igTextDisabled(LocalizeText("TEXT_TRANSLATED_FROM"),translate_language_name(t->from[0]?t->from:lang[0]?lang:"?"));
  igUnindent(10);ImVec2 bottom;igGetCursorScreenPos(&bottom);
  ImDrawList_AddLine(igGetWindowDrawList(),(ImVec2){top.x+3,top.y+2},(ImVec2){top.x+3,bottom.y-igGetStyle()->ItemSpacing.y-2},0xffffc25e,2);
}
static void reaction_picker_open(const social_message* m,uint64_t key,ImVec2 below_right){react_target=m->id;react_key=key;react_open=true;react_pos=below_right;ui_settings_mark_seen("CHAT_REACTIONS");}
// The chips under a message. allowed: the player may react in this chat.
static void reaction_chips(const social_snapshot* d,const social_message* m,uint64_t key,bool allowed,float width,void (*send)(const social_message*,const char*)){
  if(!m->reaction_count)return;
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){7,1});igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,10);igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize,1);
  float used=0;
  for(size_t i=0;i<m->reaction_count;i++){const __typeof__(m->reactions[0])* r=&m->reactions[i];
    // A clan emoji (clan_emoji_ui.inc): its picture and the count drawn over a button of their size.
    float side=igGetTextLineHeight(),clan_width=clan_emoji_reaction_width(d,r->emoji,side);char count[16];snprintf(count,sizeof(count),"%u",r->count);ImVec2 count_size;igCalcTextSize(&count_size,count,NULL,false,-1);
    char label[96];snprintf(label,sizeof(label),"%s %u##react_%zu",r->emoji,r->count,i);ImVec2 size;igCalcTextSize(&size,label,NULL,true,-1);float w=clan_width>=0?clan_width+count_size.x+18:size.x+14;
    if(i){if(used+w<=width)igSameLine(0,4);else used=0;}
    igPushStyleColor_Vec4(ImGuiCol_Button,r->mine?(ImVec4){.14f,.33f,.48f,1}:(ImVec4){1,1,1,.07f});igPushStyleColor_Vec4(ImGuiCol_Border,r->mine?(ImVec4){.37f,.76f,1,1}:(ImVec4){0,0,0,0});
    bool pressed;
    if(clan_width>=0){char id[32];snprintf(id,sizeof(id),"##react_%zu",i);ImVec2 at;igGetCursorScreenPos(&at);pressed=igButton(id,(ImVec2){w,igGetFrameHeight()});float y=at.y+(igGetFrameHeight()-side)*.5f;
      clan_emoji_reaction_draw(d,r->emoji,(ImVec2){at.x+7,y},(ImVec2){at.x+7+clan_width,y+side});ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+11+clan_width,at.y+(igGetFrameHeight()-count_size.y)*.5f},igGetColorU32_Col(ImGuiCol_Text,1),count,NULL);}
    else pressed=igButton(label,(ImVec2){0,0});
    if(pressed&&allowed)send(m,r->emoji);
    igPopStyleColor(2);used+=w+4;
    if(igIsItemHovered(0)){char who[256]="";for(unsigned k=0;k<r->user_count;k++){const char* name=r->users[k]==d->self_id?LocalizeText("TEXT_REACTION_YOU"):name_of(d,r->users[k]);size_t n=strlen(who);snprintf(who+n,sizeof(who)-n,"%s%s",k?", ":"",name);}
      char line[320];if(r->count>r->user_count)snprintf(line,sizeof(line),LocalizeText("TEXT_REACTION_AND_MORE"),who,r->count-r->user_count);else snprintf(line,sizeof(line),"%s",who);
      char shown[48];clan_emoji_plain(r->emoji,shown,sizeof(shown));igSetTooltip("%s\n%s",shown,line);}}
  if(allowed&&m->reaction_count<SOCIAL_REACTIONS){float h=igGetFrameHeight(),w=h+10;if(used+w<=width)igSameLine(0,4);
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){1,1,1,.07f});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){0,0,0,0});
    ImVec2 at;igGetCursorScreenPos(&at);bool open=igButton("##react_add_chip",(ImVec2){w,h});bool hot=igIsItemHovered(0);igPopStyleColor(2);
    draw_add_reaction(igGetWindowDrawList(),(ImVec2){at.x+(w-h)*.5f,at.y},h,hot?0xffffffff:0xffaaaaaa,0x00000000);
    if(hot)igSetTooltip("%s",LocalizeText("TEXT_REACTION_ADD"));if(open)reaction_picker_open(m,key,(ImVec2){at.x+w,at.y+h});}
  igPopStyleVar(3);}
// The picker, for the chat being drawn: opened by an add-reaction button of one of its messages.
static void reaction_picker(const social_snapshot* d,uint64_t key,const social_message* selected,void (*send)(const social_message*,const char*)){
  if(react_open&&react_key==key){react_open=false;react_more=false;igOpenPopup_Str("##reaction_picker",0);react_recent_fetch();clan_emoji_found_ready=false;clan_emoji_searched=false;clan_emoji_search("");}
  if(react_key!=key)return;
  igSetNextWindowPos(react_pos,ImGuiCond_Appearing,(ImVec2){1,0});
  if(!igBeginPopup("##reaction_picker",0))return;
  keep_popup_on_screen();
  react_recent_poll();
  const social_message* m=selected;if(!m)for(size_t i=0;i<d->message_count;i++)if(d->messages[i].id==react_target){m=&d->messages[i];break;}
  if(!m){igCloseCurrentPopup();igEndPopup();return;}
  float cell=igGetFontSize()+12;int shown=0;
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){0,0});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});
  for(int i=0;i<8;i++){const char* e=i<react_recent_count?react_recent[i]:NULL;
    if(!e){int k=i-react_recent_count;for(int j=0;j<8&&!e;j++){const char* candidate=react_defaults[(k+j)%8];bool dup=false;for(int r=0;r<react_recent_count&&r<8;r++)dup|=!strcmp(react_recent[r],candidate);if(!dup)e=candidate;}if(!e)continue;}
    bool clan=!strncmp(e,"<:",2);char label[64];snprintf(label,sizeof(label),"%s##recent_%d",clan?"":e,i);if(shown++)igSameLine(0,2);
    bool mine=false;for(size_t r=0;r<m->reaction_count;r++)if(!strcmp(m->reactions[r].emoji,e))mine=m->reactions[r].mine;
    if(mine)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.14f,.33f,.48f,1});
    ImVec2 at;igGetCursorScreenPos(&at);if(igButton(label,(ImVec2){cell,cell})){send(m,e);igCloseCurrentPopup();}
    if(clan){float pad=5;igPushClipRect(at,(ImVec2){at.x+cell,at.y+cell},true);clan_emoji_reaction_draw(d,e,(ImVec2){at.x+pad,at.y+pad},(ImVec2){at.x+cell-pad,at.y+cell-pad});igPopClipRect();
      if(igIsItemHovered(0)){char shown_name[48];igSetTooltip("%s",clan_emoji_plain(e,shown_name,sizeof(shown_name)));}}
    if(mine)igPopStyleColor(1);}
  igPopStyleColor(1);igPopStyleVar(1);
  igSameLine(0,8);if(igButton(LocalizeLabel(react_more?"TEXT_REACTION_LESS":"TEXT_REACTION_MORE"),(ImVec2){0,cell}))react_more=!react_more;
  // Clan emojis: the player's clans' first, then other clans' public ones (one search when the picker opens). Added
  // after reactions were: the row's label carries the REACTION_CLAN_EMOJIS New bubble until one is reacted with.
  {social_clan_emoji row[24];int count=0;clan_emoji_search_poll();
    for(size_t i=0;i<d->team_count&&count<24;i++)if(clan_emoji_own(d,&d->teams[i]))for(int k=0;k<d->teams[i].emoji_count&&count<24;k++)row[count++]=d->teams[i].emojis[k];
    if(!clan_emoji_found_query[0]&&clan_emoji_found_ready)for(int i=0;i<clan_emoji_found_count&&count<24;i++){bool there=false;for(int k=0;k<count;k++)there|=row[k].id==clan_emoji_found[i].id;if(!there)row[count++]=clan_emoji_found[i];}
    if(count){igSeparator();igTextDisabled("%s",LocalizeText("TEXT_REACTION_CLAN"));item_new_bubble("REACTION_CLAN_EMOJIS");
      igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){0,0});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});
      for(int k=0;k<count;k++){const social_clan_emoji* x=&row[k];char token[48];snprintf(token,sizeof(token),"<:%s:%u>",x->name,x->id);char id[32];snprintf(id,sizeof(id),"##clan_react_%u",x->id);
        if(k%9)igSameLine(0,2);bool mine=false;for(size_t r=0;r<m->reaction_count;r++)if(!strcmp(m->reactions[r].emoji,token))mine=m->reactions[r].mine;
        if(mine)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.14f,.33f,.48f,1});
        ImVec2 at;igGetCursorScreenPos(&at);if(igButton(id,(ImVec2){cell,cell})){send(m,token);igCloseCurrentPopup();}
        if(mine)igPopStyleColor(1);
        if(!clan_emoji_draw(igGetWindowDrawList(),x->hash,(ImVec2){at.x+4,at.y+4},(ImVec2){at.x+cell-4,at.y+cell-4}))ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x+4,at.y+4},(ImVec2){at.x+cell-4,at.y+cell-4},0x18ffffff,4,0);
        if(igIsItemHovered(0)){const social_team* t=social_get_team(d,x->team);const char* tag=t?t->tag:x->tag;if(tag[0])igSetTooltip(":%s: \xc2\xb7 [%s]",x->name,tag);else igSetTooltip(":%s:",x->name);}}
      igPopStyleColor(1);igPopStyleVar(1);}}
  if(react_more){uint32_t code;if(emoji_grid(&code)){char e[5];emoji_utf8(code,e);send(m,e);igCloseCurrentPopup();}}
  igEndPopup();}
// Floating gift indicators: a gift the player can still claim, out of sight in the chat, is pointed to by a pill at
// the chat's top or bottom ("↑ 1 unclaimed gift above"), bobbing towards it. Clicking it shows the nearest such gift
// (loading older messages when it is in them) and flashes it; the next click goes on to the next.
static bool gift_claimable(const social_snapshot* d,const social_message* m){
  if(!m->gift)return false;const social_gift* g=gift_by_id(d,m->gift);
  return g&&g->can_claim&&!g->mine&&g->left>0&&!g->ended&&g->expires_at>time(NULL)&&g->sender_id!=d->self_id&&self_verified(d);}
// The pill: centred across the chat, at y (its top), pointing down or up. True when clicked.
static bool gift_pill(ImVec2 window,ImVec2 size,float y,bool down,int count){
  char text[96];snprintf(text,sizeof(text),LocalizeText(down?(count==1?"TEXT_GIFT_BELOW_ONE":"TEXT_GIFTS_BELOW"):(count==1?"TEXT_GIFT_ABOVE_ONE":"TEXT_GIFTS_ABOVE")),count);
  char label[112];snprintf(label,sizeof(label),"\xf0\x9f\x8e\x81 %s",text);
  ImVec2 text_size;igCalcTextSize(&text_size,label,NULL,false,-1);
  float bob=sinf((float)igGetTime()*4)*4*(down?1:-1),arrow=text_size.y*.55f,width=text_size.x+arrow+34,height=text_size.y+12;
  ImVec2 low={window.x+(size.x-width)*.5f,y+bob},high={low.x+width,low.y+height};
  bool hovered=igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&igIsMouseHoveringRect(low,high,false);
  ImDrawList* draw=igGetWindowDrawList();
  for(int ring=3;ring>=1;ring--)ImDrawList_AddRectFilled(draw,(ImVec2){low.x-ring*3,low.y-ring*3},(ImVec2){high.x+ring*3,high.y+ring*3},igColorConvertFloat4ToU32((ImVec4){.95f,.7f,.24f,.08f}),height*.5f+ring*3,0);
  ImDrawList_AddRectFilled(draw,low,high,igColorConvertFloat4ToU32(hovered?(ImVec4){1,.78f,.32f,1}:(ImVec4){.95f,.7f,.24f,.97f}),height*.5f,0);
  float ax=low.x+14+arrow*.5f,ay=(low.y+high.y)*.5f;ImU32 ink=0xff051a24;
  if(down)ImDrawList_AddTriangleFilled(draw,(ImVec2){ax-arrow*.5f,ay-arrow*.3f},(ImVec2){ax+arrow*.5f,ay-arrow*.3f},(ImVec2){ax,ay+arrow*.4f},ink);
  else ImDrawList_AddTriangleFilled(draw,(ImVec2){ax-arrow*.5f,ay+arrow*.3f},(ImVec2){ax+arrow*.5f,ay+arrow*.3f},(ImVec2){ax,ay-arrow*.4f},ink);
  ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+arrow+22,low.y+6},ink,label,NULL);
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);if(igIsMouseClicked_Bool(0,false))return true;}
  return false;}
#include "share_cards_ui.inc"
// Music room invitations and shared rooms (music_rooms_ui.inc, backend music_invites.go).
static void music_chat_card(const social_snapshot* d,const social_message* m);
static bool music_share(int channel,social_id user,social_id reply);
static void music_invitations(tenv* env);
// A shared party (backend party_cards.go) with its current server, host features and JOIN.
static void party_chat_card(const social_snapshot* d,const social_message* m){
  const social_profile* host=social_get_profile(d,m->party_card.host);char title[160];snprintf(title,sizeof(title),LocalizeText("TEXT_PARTY_TITLE"),host?host->handle:"unknown-user");
  bool closed=!strcmp(m->party_card.state,"closed")||!m->party_card.host,full=!strcmp(m->party_card.state,"full");
  const social_party* mine=user_party(d,d->self_id);bool inside=mine&&mine->id==m->party_card.id;
  igPushID_Int((int)m->id);igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,8}));
  ImVec2 card_room;igGetContentRegionAvail(&card_room);
  ui_social_begin_child("##party_card",(ImVec2){fminf(360,card_room.x),0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  igTextDisabled("%s",LocalizeText("TEXT_PARTY_CARD_KIND"));igTextUnformatted(title,NULL);
  char count[96];if(closed)snprintf(count,sizeof(count),"%s",LocalizeText("TEXT_PARTY_CARD_CLOSED"));else if(full)snprintf(count,sizeof(count),"%s",LocalizeText("TEXT_PARTY_CARD_FULL"));else snprintf(count,sizeof(count),LocalizeText("TEXT_PARTY_CARD_COUNT"),m->party_card.count,m->party_card.limit+1);
  igTextColored(closed||full?(ImVec4){1,.45f,.45f,1}:(ImVec4){.75f,.85f,.95f,1},"%s",count);
  if(!closed&&m->party_card.server[0])igTextWrapped(LocalizeText("TEXT_PLAY_HOST_SERVER"),m->party_card.server);
  if(!closed&&m->party_card.following[0]){
    igTextWrapped("%s",LocalizeText("TEXT_PARTY_CARD_RADAR_ON"));
    char line[128];snprintf(line,sizeof(line),LocalizeText("TEXT_PARTY_FOLLOWING"),m->party_card.following);ImVec2 size;igCalcTextSize(&size,line,NULL,false,-1);ImVec2 lo;igGetCursorScreenPos(&lo);
    if(igInvisibleButton("##card_following",(ImVec2){fmaxf(1,size.x),igGetTextLineHeight()},0))party_radar_open(m->party_card.platform,m->party_card.following);bool hot=igIsItemHovered(0);
    ImDrawList_AddText_Vec2(igGetWindowDrawList(),lo,hot?0xffffb0d8:0xffff8cb5,line,NULL);if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_PARTY_FOLLOWING_TIP"));}}
  if(!closed&&m->party_card.music_room)igTextWrapped("%s",LocalizeText("TEXT_PARTY_CARD_MUSIC_ON"));
  igDummy((ImVec2){0,2});
  const char* join=LocalizeLabel(inside?"TEXT_PARTY_CARD_INSIDE":"TEXT_PARTY_CARD_JOIN");
  igBeginDisabled(closed||full||inside||mine!=NULL);if(colored_action(join,true))run((social_command){.action=SOCIAL_JOIN_PARTY_CARD,.item_id=m->party_card.id});igEndDisabled();
  if(mine&&!inside&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_PARTY_CARD_LEAVE_FIRST"));
  igEndChild();igPopStyleVar(1);igPopStyleColor(1);igPopID();
}
static bool chat_dots_button(ImVec2 at,float width,float height) {
  bool clicked=igInvisibleButton("##message_menu",(ImVec2){width,height},0);
  ImU32 ink=igIsItemHovered(0)?0xffffffff:0xffbbbbbb;
  for(int dot=0;dot<3;dot++)
    ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){at.x+width*.5f,at.y+height*.5f+(dot-1)*width/6},1.3f*width/24,ink,8);
  return clicked;
}

static bool chat_plus_button(float side) {
  bool pressed=igButton("##chat_plus",(ImVec2){side,side});
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  ImVec2 c={(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};
  float r=side*.24f;
  ImU32 ink=igGetColorU32_Col(ImGuiCol_Text,1);
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddLine(draw,(ImVec2){c.x-r,c.y},(ImVec2){c.x+r,c.y},ink,2);
  ImDrawList_AddLine(draw,(ImVec2){c.x,c.y-r},(ImVec2){c.x,c.y+r},ink,2);
  return pressed;
}

static void draw_pending_clock(void) {
  ImVec2 at;
  igGetCursorScreenPos(&at);
  float h=igGetTextLineHeight(),r=fmaxf(3,h*.32f);
  ImVec2 center={at.x+r+1,at.y+h*.5f};
  ImU32 color=igGetColorU32_Col(ImGuiCol_TextDisabled,1);
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddCircle(draw,center,r,color,16,1.2f);
  ImDrawList_AddLine(draw,(ImVec2){center.x,center.y-r*.55f},center,color,1.2f);
  ImDrawList_AddLine(draw,center,(ImVec2){center.x+r*.42f,center.y+r*.25f},color,1.2f);
  igDummy((ImVec2){r*2+2,h});
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_PENDING_331551B0"));
}

static void draw_chat(social_channel channel, social_id target, char* input) {
  chat_frame=igGetFrameCount();const social_snapshot* d = social_service_get(&service);
  const social_membership* membership = social_get_membership(d, target, d->self_id);
  const social_team* pending_clan=channel==SOCIAL_TEAM?social_get_team(d,target):NULL;
  if(pending_clan&&pending_clan->pending_review){centered_heading(LocalizeText("TEXT_CLAN_PENDING_REVIEW"),(ImVec4){1,.65f,.25f,1});return;}
  // Regional chat requires a region: show a padded prompt with the way to choose
  // one. Every account, including staff, must select a region.
  if(channel==SOCIAL_REGIONAL)ui_settings_mark_seen("TEXT_REGIONAL_CHAT");
  if(channel==SOCIAL_PARTY)ui_settings_mark_seen("PARTY_CHAT");
  if(channel==SOCIAL_REGIONAL&&!region_of_self(d)){
      ImVec2 room;igGetContentRegionAvail(&room);
      igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.5f,.5f,.5f,.07f});
      ui_social_begin_child("global_chat_locked",(ImVec2){0,0},ImGuiChildFlags_Borders,0);
      igDummy((ImVec2){0,fmaxf(0,room.y*.3f)});
      centered_heading(LocalizeText("TEXT_REGIONAL_CHAT_LOCKED"),(ImVec4){.65f,.7f,.75f,1});
      centered_heading(LocalizeText("TEXT_REGIONAL_CHAT_NEEDS_REGION"),(ImVec4){.5f,.55f,.6f,1});
      igSpacing();
      int region=0;igPushID_Str("global_chat_region");if(region_setting(0,&region,"TEXT_REGION_UNSET"))run((social_command){.action=SOCIAL_SET_REGION,.value=region});igPopID();
      igEndChild();igPopStyleColor(1);return;}
  if (channel == SOCIAL_TEAM && !membership) {
    igTextWrapped("%s",LocalizeText("TEXT_TEAM_CHAT_ACCESS_IS_SUSPENDED_OR_UNAVAILABLE_BA3D89CD")); return;
  }
  bool clan_suspended=channel==SOCIAL_TEAM&&social_is_suspended(membership);
  bool blocked=channel==SOCIAL_DM&&(own_block(d,target)||other_block(d,target));
  const social_mute* mute=channel==SOCIAL_TICKET?NULL:social_chat_mute(d,d->self_id,channel);
  const social_report* ticket=NULL;if(channel==SOCIAL_TICKET)for(size_t i=0;i<d->report_count;i++)if(d->reports[i].id==target)ticket=&d->reports[i];bool closed=channel==SOCIAL_TICKET&&(!ticket||ticket->closed);
  uint64_t now=mg_millis();bool cooling=(channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL)&&now<service.global_chat_cooldown_until;
  // Identify the selected regional conversation.
  if(channel==SOCIAL_REGIONAL)region_label(region_of_self(d));
  ImVec2 chat_room;igGetContentRegionAvail(&chat_room);
  float composer_side=fminf(igGetFrameHeight()*ui_social_button_scale(),fmaxf(igGetFrameHeight(),chat_room.x*.22f));
  float footer=composer_side+2*igGetStyle()->ItemSpacing.y;if(cooling)footer+=igGetTextLineHeightWithSpacing();if(closed||clan_suspended)footer+=igGetFrameHeightWithSpacing();uint64_t key=chat_key(channel,target);const social_message* replying=NULL;if(reply_to&&reply_key==key&&reply_allowed(channel)){for(size_t i=0;i<d->message_count;i++)if(d->messages[i].id==reply_to){replying=&d->messages[i];break;}if(!replying)reply_to=0;}if(replying)footer+=igGetFrameHeightWithSpacing();
  // The message being edited: its text into the input once (what was typed waits in edit_draft), and the edit left
  // when the message is gone or its hour is over.
  const social_message* editing=NULL;if(edit_id&&edit_key==key){for(size_t i=0;i<d->message_count;i++)if(d->messages[i].id==edit_id){editing=&d->messages[i];break;}
    if(!message_editable(d,editing)){editing=NULL;edit_id=0;if(!edit_pending)snprintf(input,SOCIAL_TEXT,"%s",edit_draft);edit_pending=false;}
    else if(edit_pending){edit_pending=false;snprintf(edit_draft,sizeof(edit_draft),"%s",input);clan_emoji_plain(editing->text,input,SOCIAL_TEXT);focus_chat_key=key;focus_chat_pending=true;}}
  if(editing)footer+=igGetFrameHeightWithSpacing();if(blocked)footer=igGetFrameHeightWithSpacing()*2+8;else if(mute){ImVec2 reason_size;igCalcTextSize(&reason_size,mute->reason,NULL,false,chat_room.x);footer+=reason_size.y+igGetFrameHeightWithSpacing()*2;}float history_height=chat_room.y-footer;if(history_height<20)history_height=20;igSetScrollY_Float(0);
  igPushID_Int((int)channel);igPushID_Int((int)target);
  ui_social_begin_child("chat_messages", (ImVec2){0,history_height}, 0, 0);
  if(raw_unread_chat(d,channel,target)>0)
    run((social_command){.action=SOCIAL_MARK_CHAT_READ,.channel=channel,.user_id=target,.team_id=target});
  bool any = false;social_id latest_in_chat=0,latest_own_message=0;char previous_day[24]="";
  // Private and clan chats: every other message on a slightly lighter background.
  bool striped=channel==SOCIAL_DM||channel==SOCIAL_TEAM||channel==SOCIAL_PARTY;int listed=0;
  // A long chat is not laid out whole: its last CHAT_PAGE messages at first, and a page more each time its
  // top is reached (shown, per chat). What scrolling up then brings is slipped in above without moving the view.
  typedef struct chat_scroll_state{ImGuiID id;social_id last_message,last_pending;bool force_bottom;double force_until;int shown,anchoring,fetched;float anchor_max;double opened,fetched_at;bool exhausted;} chat_scroll_state;
  static chat_scroll_state scroll_states[40];static ImGuiID focus_chat;
  ImGuiID current=igGetID_Str("chat_scroll");chat_scroll_state* state=NULL;for(int k=0;k<40;k++)if(scroll_states[k].id==current){state=&scroll_states[k];break;}if(!state){for(int k=0;k<40;k++)if(!scroll_states[k].id){state=&scroll_states[k];break;}}if(!state)state=&scroll_states[0];bool new_chat=state->id!=current||igIsWindowAppearing();
  if(new_chat||state->shown<CHAT_PAGE){state->shown=CHAT_PAGE;state->anchoring=0;state->opened=igGetTime();state->fetched=0;state->exhausted=false;}

  int total=0,passed=0;
  for(size_t i=0;i<d->message_count;i++){const social_message* message=&d->messages[i];
    if(message->channel!=channel||((channel==SOCIAL_TEAM||channel==SOCIAL_PARTY)&&message->target_id!=target)||((channel==SOCIAL_STAFF||channel==SOCIAL_TICKET)&&message->target_id!=target))continue;
    if(channel==SOCIAL_DM&&!((message->sender_id==target&&message->target_id==d->self_id)||(message->sender_id==d->self_id&&message->target_id==target)))continue;
    total++;}
  int gifts_above=0,gifts_below=0;social_id gift_up=0,gift_down=0;
  social_id newest_other=0;for(size_t i=0;i<d->message_count;i++){const social_message* m=&d->messages[i];if(!m->system&&m->sender_id!=d->self_id&&m->id>newest_other&&in_chat(d,m,channel,target))newest_other=m->id;}
  // The newest message of the player's own that can still be edited: until Edit has been found, its dots carry a New bubble.
  social_id newest_editable=0;if(!ui_settings_seen("CHAT_EDIT"))for(size_t i=0;i<d->message_count;i++){const social_message* m=&d->messages[i];if(m->id>newest_editable&&in_chat(d,m,channel,target)&&message_editable(d,m))newest_editable=m->id;}
  social_id newest_foreign=0;for(size_t i=0;i<d->message_count;i++){const social_message* m=&d->messages[i];if(m->id>newest_foreign&&foreign_message(d,m)&&in_chat(d,m,channel,target))newest_foreign=m->id;}
  // Whether the server may hold more of this chat than it has sent: it sent as many as were asked for.
  bool deeper=service.chat_channel==(int)channel&&service.chat_target==target&&service.chat_depth>CHAT_PAGE;
  // How far back this account may read a chat: 2048 for VIP members, 1024 verified, 256 unverified (512 with an older server).
  int history=d->chat_history>0?d->chat_history:512;if(history>SOCIAL_MESSAGES/2)history=SOCIAL_MESSAGES/2;
  bool more_on_server=!state->exhausted&&total>=(deeper?service.chat_depth:CHAT_PAGE)&&total<history;
  // Asked for, and nothing more came in a few seconds: that was all of it (or the server sends everything anyway).
  if(state->fetched&&igGetTime()-state->fetched_at>4){state->fetched=0;state->exhausted=true;more_on_server=false;}
  // Earlier messages that were waited for have come: shown, with the view kept on what it was showing.
  if(state->fetched&&total>state->fetched){state->shown=total<state->shown+CHAT_PAGE?total:state->shown+CHAT_PAGE;state->fetched=0;state->anchor_max=igGetScrollMaxY();state->anchoring=1;}
  // A quote was clicked: its original is laid out (with everything after it), or more of the chat is asked for.
  if(jump_to&&jump_key==key){int at=-1,k=0;for(size_t i=0;i<d->message_count;i++)if(in_chat(d,&d->messages[i],channel,target)){if(d->messages[i].id==jump_to)at=k;k++;}
    if(at>=0){if(total-at>state->shown)state->shown=total-at;}
    else if(more_on_server&&!state->fetched){state->fetched=total;state->fetched_at=igGetTime();service.chat_channel=(int)channel;service.chat_target=target;service.chat_depth=total+CHAT_PAGE<history?total+CHAT_PAGE:history;service.chat_dirty=true;}
    else if(!more_on_server&&!state->fetched)jump_to=0;}
  if(total>state->shown||more_on_server){igDummy((ImVec2){0,2});centered_heading(LocalizeText(state->fetched?"TEXT_CHAT_EARLIER_LOADING":"TEXT_CHAT_EARLIER"),(ImVec4){.55f,.6f,.66f,1});igDummy((ImVec2){0,2});}
  // The whole of this account's share is showing: what would bring more of it.
  else if(d->chat_history>0&&total>=history&&history<2048){igDummy((ImVec2){0,2});centered_heading(LocalizeText(self_verified(d)?"TEXT_CHAT_HISTORY_END_VERIFIED":"TEXT_CHAT_HISTORY_END_UNVERIFIED"),(ImVec4){.55f,.6f,.66f,1});igDummy((ImVec2){0,2});}
  social_id latest_pending=0;
  for (size_t i = 0;; i++) {
    bool pending=i>=d->message_count;
    const social_message* message=pending?social_pending_message(&service,i-d->message_count,false):&d->messages[i];
    if(!message)break;
    if (message->channel != channel) continue;
    if ((channel == SOCIAL_TEAM || channel == SOCIAL_PARTY) && message->target_id != target) continue;
    if(channel==SOCIAL_DM&&(pending?message->target_id!=target:!in_chat(d,message,channel,target)))continue;
    if((channel==SOCIAL_STAFF||channel==SOCIAL_TICKET)&&message->target_id!=target)continue;
    if(!pending){
      if(message->id>latest_in_chat)latest_in_chat=message->id;
      if(message->sender_id==d->self_id&&message->id>latest_own_message&&
          social_post_row_id(&service,message->id,false)==message->id)latest_own_message=message->id;
    }else latest_pending=message->id;
    any = true;
    // Older than the pages shown so far.
    if(!pending&&passed++<total-state->shown){if(gift_claimable(d,message)){gifts_above++;gift_up=message->id;}continue;}
    if(channel!=SOCIAL_DM&&channel!=SOCIAL_STAFF)day_separator(message->created_at,previous_day);
    if(message->system){igPushID_Int((int)message->id);char text[SOCIAL_TEXT+8];snprintf(text,sizeof(text),"%s%s",message->moderation?"\xee\xa6\x96 ":"",message->text);if(message->mention_count||chat_has_server_ids(message->text)){ImVec2 room;igGetContentRegionAvail(&room);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.75f,.75f,1,1});draw_chat_text(d,message,fmaxf(1,room.x));igPopStyleColor(1);}else centered_heading(text,message->moderation?(ImVec4){1,.25f,.25f,1}:(ImVec4){.75f,.75f,1,1});if(!message->system_localized)notice_translation(d,message->id,message->text,message->lang,"SYSTEM_NOTICE_TRANSLATE",(link_source){0});igSeparator();igPopID();continue;}
    const social_profile* sender=social_get_profile(d,message->sender_id);
    igPushID_Int((int)social_post_row_id(&service,message->id,false));
    ImVec2 avatar_pos;igGetCursorScreenPos(&avatar_pos);
    if(!pending&&jump_to==message->id&&jump_key==key){igSetScrollHereY(.3f);flash_id=message->id;flash_until=igGetTime()+1.6;jump_to=0;}
    // The background goes under the message, so it is added first; how far down it reaches is only known once the message is drawn.
    int stripe=-1;if(striped&&(listed++&1)){ImDrawList* draw=igGetWindowDrawList();ImVec2 window_pos,window_size;igGetWindowPos(&window_pos);igGetWindowSize(&window_size);float top=avatar_pos.y-igGetStyle()->ItemSpacing.y;
      stripe=draw->VtxBuffer.Size;ImDrawList_PrimReserve(draw,6,4);ImDrawList_PrimRect(draw,(ImVec2){window_pos.x,top},(ImVec2){window_pos.x+window_size.x,top},0x0cffffff);}
    if(igInvisibleButton("##avatar",(ImVec2){36,36},0))avatar_user=message->sender_id;
    avatar_hide_presence=channel==SOCIAL_GLOBAL&&social_env&&!social_env->usr->usrs.global_online_indicators;
    draw_avatar(d,sender,(ImVec2){avatar_pos.x+16,avatar_pos.y+16},16);avatar_hide_presence=false;
    igSameLine(0,8);ImVec2 text_pos,room;igGetCursorScreenPos(&text_pos);igGetContentRegionAvail(&room);
    bool receipt=!pending&&show_message_receipt(d,message);
    igBeginGroup();
    igPushTextWrapPos(igGetCursorPosX()+fmaxf(1,room.x-60));
    char display[140];chat_display_name(d,message->sender_id,display,sizeof(display));
    char team_label[120];const social_team* message_clan=social_get_team(d,target);snprintf(team_label,sizeof(team_label),"[%s] %s%s",message_clan?(message_clan->tag[0]?message_clan->tag:message_clan->name):"?",name_of(d,message->sender_id),social_are_friends(d,d->self_id,message->sender_id)?"  \ue971":"");const char* label=channel==SOCIAL_TEAM?team_label:display;
    // The clan tag in the clan's colour, the name after it in the name's own.
    igPushStyleColor_Vec4(ImGuiCol_Text,chat_name_color(d,channel,target,message->sender_id));
    // A message from the clan's Discord channel (the clan bridge) has a Discord dummy as sender: the DISCORD tag, as in Global.
    if(channel==SOCIAL_TEAM&&message_clan){clan_tag_link(message_clan);igSameLine(0,4);user_link(d,message->sender_id,strchr(label,']')?strchr(label,']')+2:label);if(sender&&sender->discord){igSameLine(0,6);discord_tag();}}
    else{global_link_text=NULL;global_user_link(d,message->sender_id,label);chat_svip_glow(d,message->sender_id);}
    igPopStyleColor(1);
    igSameLine(0,-1); char stamp[32]; date_text(message->created_at,stamp,sizeof(stamp)); igTextDisabled("%s",stamp);
    if(pending){igSameLine(0,5);draw_pending_clock();}
    // A STAFF message's real sender, for administrators and developers (the server sends it to them only).
    if(message->sender_id==99999&&message->staff_actor){igSameLine(0,6);char by[160];snprintf(by,sizeof(by),LocalizeText("TEXT_CHAT_STAFF_SENT_BY"),name_of(d,message->staff_actor));igTextColored((ImVec4){1,.69f,.13f,1},"%s",by);}
    if(message->edited){igSameLine(0,4);igTextDisabled("%s",LocalizeText("TEXT_MESSAGE_EDITED"));if(igIsItemHovered(0)){char when[32];date_text(message->edited,when,sizeof(when));igSetTooltip(LocalizeText("TEXT_MESSAGE_EDITED_TOOLTIP"),when);}}
    if(message->reply.id)reply_quote(d,channel,target,message,fmaxf(1,room.x-60));
    if(message->config_card.hash[0]){config_chat_card(message);}else if(message->skin_card.code[0]){skin_chat_card(message);}else
    if(message->party_card.id){party_chat_card(d,message);}else
    if(message->music_card.id){music_chat_card(d,message);}else
    if(message->chest_card.kind){chest_chat_card(d,message);}else
    if(layout_chat_card(message)){}else if(message->clip.key[0]){igTextUnformatted(LocalizeText("TEXT_CLIP_SHARED_MESSAGE"),NULL);ui_clip_chat_card(social_env,message->clip.key,message->clip.title,message->clip.victim,message->clip.score,message->clip.seconds);}else if(message->achievement)igTextUnformatted(LocalizeText("TEXT_SHARED_ACHIEVEMENT"),NULL);else if(message->tag_invite){igTextUnformatted(LocalizeText("TEXT_TAG_INVITE_MESSAGE"),NULL);tag_invite_card(d,message);}else if(message->gift){gift_message_line(d,message);gift_card(d,message);}else if(message->image.name[0])chat_image_message(message,fmaxf(1,room.x-60));else if(message->voice.name[0])chat_voice_message(message,fmaxf(1,room.x-60));else if(message->sticker)sticker_message(d,message);else{char gif[SOCIAL_TEXT];if(!message->system&&gif_message_address(message->text,gif,sizeof(gif)))gif_message(gif);else{draw_chat_text(d,message,fmaxf(1,room.x-60));if(!pending)translation_lines(d,message,fmaxf(1,room.x-60));}}
    if(!pending)reaction_chips(d,message,key,reply_allowed(channel)&&!mute&&!clan_suspended&&!blocked,fmaxf(1,room.x-60),react_send);
    if(message->achievement){const social_achievement* record=achievement_by_id(d,message->achievement);const social_achievement_definition* definition=record?achievement_definition(d,record->definition):NULL;if(definition){achievement_card_tone=stripe>=0;achievement_card_with_votes(d,record->user,definition,record,true);achievement_card_tone=0;}else igTextDisabled("%s",LocalizeText("TEXT_ACHIEVEMENT_UNAVAILABLE"));}
    igPopTextWrapPos();
    igEndGroup();
    ImVec2 row_end;igGetItemRectMax(&row_end);
    bool touch_actions=false;
#ifdef __ANDROID__
    touch_actions=true;
#endif
    const float action_scale=touch_actions?fminf(ui_social_button_scale(),fmaxf(1,(room.x-ui_settings_new_bubble_width()-8)/100)):1;
    const float base_height=igGetFrameHeight(),menu_height=base_height*action_scale;
    const float dots_width=24*action_scale,action_width=20*action_scale;
    ImVec2 actions_at=text_pos;
    if(touch_actions&&!pending){
      igGetCursorScreenPos(&actions_at);
      igDummy((ImVec2){0,menu_height});
    }
    ImVec2 after_menu;igGetCursorScreenPos(&after_menu);
    if(stripe>=0){ImDrawVert* corners=&igGetWindowDrawList()->VtxBuffer.Data[stripe];corners[2].pos.y=corners[3].pos.y=after_menu.y;}
    if(pending){igPopID();igSeparator();continue;}
    if(gift_claimable(d,message)){ImVec2 wp,ws;igGetWindowPos(&wp);igGetWindowSize(&ws);
      if(after_menu.y<wp.y+8){gifts_above++;gift_up=message->id;}else if(avatar_pos.y>wp.y+ws.y-8){gifts_below++;if(!gift_down)gift_down=message->id;}}
    if(flash_id==message->id){double left=flash_until-igGetTime();if(left>0){ImVec2 wp,ws;igGetWindowPos(&wp);igGetWindowSize(&ws);ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){wp.x,avatar_pos.y-2},(ImVec2){wp.x+ws.x,after_menu.y-2},((ImU32)(fmin(1,left)*70)<<24)|0x00ffc25e,0,0);}else flash_id=0;}
    // The menu's dots first, so nothing drawn beside them can take their clicks. A right click anywhere on the message
    // (not on a link or button of its own) opens the same menu, at the dots.
    igSetCursorScreenPos((ImVec2){text_pos.x+fmaxf(0,room.x-dots_width-2),actions_at.y});
    ImVec2 menu_pos;igGetCursorScreenPos(&menu_pos);
    float touch_bubble_x=menu_pos.x-72*action_scale-ui_settings_new_bubble_width()-4;
    float badge_y=menu_pos.y+(menu_height-base_height)*.5f+2;
    bool row_hover=igIsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&igIsMouseHoveringRect((ImVec2){avatar_pos.x,avatar_pos.y-2},(ImVec2){text_pos.x+room.x,after_menu.y},false);
    bool right_click=row_hover&&igIsMouseClicked_Bool(ImGuiMouseButton_Right,false)&&!igIsAnyItemHovered();
    if(chat_dots_button(menu_pos,dots_width,menu_height)||right_click){message_actions=message->id;menu_key=key;message_pos=(ImVec2){menu_pos.x+dots_width,menu_pos.y+menu_height};}
    // Edit, added later to the message menu: its dots lead there (clear of the buttons a hovered message shows beside them).
    if(message->id==newest_editable){float beside=(touch_actions||row_hover)?(reply_allowed(channel)?48:0)+(translatable_message(message)?30:0):0;ui_settings_new_bubble_for(menu_pos.x-beside*action_scale-ui_settings_new_bubble_width()-2,badge_y,base_height-4,"CHAT_EDIT");}
    // The reply arrow left of the dots: on the message under the mouse (still while it is being clicked), and, until the
    // player has found it, always on the newest message of someone else, with its New bubble.
    if(reply_allowed(channel)){bool discover=!ui_settings_seen("CHAT_REPLY")&&message->sender_id!=d->self_id&&message->id==newest_other;
      if(row_hover||discover||reply_to==message->id&&reply_key==key){ImVec2 arrow_pos={menu_pos.x-22*action_scale,menu_pos.y};igSetCursorScreenPos(arrow_pos);
        if(igInvisibleButton("##reply",(ImVec2){action_width,menu_height},0)){reply_to=message->id;reply_key=key;focus_chat_key=key;focus_chat_pending=true;ui_settings_mark_seen("CHAT_REPLY");}
        bool hot=igIsItemHovered(0);if(hot)igSetTooltip("%s",LocalizeText("TEXT_REPLY_TOOLTIP"));float icon=fminf(14*action_scale,menu_height);draw_reply_arrow(igGetWindowDrawList(),(ImVec2){arrow_pos.x+action_width*.5f-icon*.5f,arrow_pos.y+(menu_height-icon)*.5f},icon,hot||reply_to==message->id?0xffffffff:0xffbbbbbb);
        if(discover)ui_settings_new_bubble_for(touch_actions?touch_bubble_x:arrow_pos.x-ui_settings_new_bubble_width()-2,badge_y,base_height-4,"CHAT_REPLY");}
      // The add-reaction smiley left of the arrow; its New bubble once the reply arrow has been found.
      bool react_discover=!discover&&!ui_settings_seen("CHAT_REACTIONS")&&ui_settings_seen("CHAT_REPLY")&&message->sender_id!=d->self_id&&message->id==newest_other;
      // Then, for a player with clan emojis, the same place points to reacting with them (REACTION_CLAN_EMOJIS).
      bool clan_react_discover=!discover&&!react_discover&&ui_settings_seen("CHAT_REACTIONS")&&!ui_settings_seen("REACTION_CLAN_EMOJIS")&&message->sender_id!=d->self_id&&message->id==newest_other;
      if(clan_react_discover){bool any=false;for(size_t i=0;i<d->team_count&&!any;i++)any=clan_emoji_own(d,&d->teams[i])&&d->teams[i].emoji_count>0;clan_react_discover=any;}
      if(!mute&&!clan_suspended&&!blocked&&(touch_actions||row_hover||react_discover||clan_react_discover||react_target==message->id&&igIsPopupOpen_Str("##reaction_picker",ImGuiPopupFlags_AnyPopupId))){ImVec2 smile_pos={menu_pos.x-44*action_scale,menu_pos.y};igSetCursorScreenPos(smile_pos);
        bool open=igInvisibleButton("##add_reaction",(ImVec2){action_width,menu_height},0);bool hot=igIsItemHovered(0);if(hot)igSetTooltip("%s",LocalizeText("TEXT_REACTION_ADD"));
        float icon=fminf(16*action_scale,menu_height);draw_add_reaction(igGetWindowDrawList(),(ImVec2){smile_pos.x+action_width*.5f-icon*.5f,smile_pos.y+(menu_height-icon)*.5f},icon,hot?0xffffffff:0xffbbbbbb,igGetColorU32_Col(ImGuiCol_WindowBg,1));
        if(open)reaction_picker_open(message,key,(ImVec2){smile_pos.x+action_width,smile_pos.y+menu_height});
        if(react_discover)ui_settings_new_bubble_for(touch_actions?touch_bubble_x:smile_pos.x-ui_settings_new_bubble_width()-2,badge_y,base_height-4,"CHAT_REACTIONS");
        else if(clan_react_discover)ui_settings_new_bubble_for(touch_actions?touch_bubble_x:smile_pos.x-ui_settings_new_bubble_width()-2,badge_y,base_height-4,"REACTION_CLAN_EMOJIS");}}
    // The translate button left of the smiley: on the message under the mouse, while its translation shows, and always,
    // highlighted, on a message in another language. Its New bubble (CHAT_TRANSLATE) once the reply arrow and the
    // smiley have been found, on the newest message in another language (else the newest of someone else).
    if(translatable_message(message)){bool foreign=foreign_message(d,message);chat_translation* translated=translation_of(message->id,message->text);
      bool translate_discover=!ui_settings_seen("CHAT_TRANSLATE")&&(!reply_allowed(channel)||ui_settings_seen("CHAT_REPLY")&&ui_settings_seen("CHAT_REACTIONS"))&&message->sender_id!=d->self_id&&message->id==(newest_foreign?newest_foreign:newest_other);
      if(touch_actions||row_hover||foreign||translate_discover||translated&&translated->shown){ImVec2 tr_pos={menu_pos.x-(reply_allowed(channel)?72:28)*action_scale,menu_pos.y};igSetCursorScreenPos(tr_pos);
        bool showing=translated&&translated->shown;
        if(translate_icon_button(26*action_scale,menu_height,foreign,showing,message->lang)){
          translate_toggle(message->id,message->text,message->lang);ui_settings_mark_seen("CHAT_TRANSLATE");
        }
        if(translate_discover)ui_settings_new_bubble_for(tr_pos.x-ui_settings_new_bubble_width()-2,badge_y,base_height-4,"CHAT_TRANSLATE");}}
    igSetCursorScreenPos(after_menu);
    if(receipt) {
      ImVec2 bottom,after;igGetItemRectMax(&bottom);igGetCursorScreenPos(&after);
      draw_message_receipt(message,(ImVec2){text_pos.x+room.x-55,row_end.y-16});
      igSetCursorScreenPos(after);
    }
    igPopID();igSeparator();
  }
  if (!any) centered_heading(LocalizeText("TEXT_NO_MESSAGES_YET_F0D5968F"),(ImVec4){.65f,.7f,.75f,1});
  reaction_picker(d,key,NULL,react_send);
  {static int sticker_frame=-1;if(sticker_frame!=igGetFrameCount()){sticker_frame=igGetFrameCount();sticker_creator(d);}}
  // The page of earlier messages asked for two frames ago is laid out by now: the view is moved down by
  // what it added above, so it stays on the messages it showed. Reaching the top again asks for the next.
  if(state->anchoring>0){if(--state->anchoring==0)igSetScrollY_Float(igGetScrollY()+fmaxf(0,igGetScrollMaxY()-state->anchor_max));}
  // (Not in a chat's first moments, while it is still settling at its bottom.)
  else if(!new_chat&&igGetTime()-state->opened>.5&&igGetScrollMaxY()>0&&igGetScrollY()<=2) {
    // First what is already here; once all of that shows, a page more is asked of the server.
    if(total>state->shown){state->shown+=CHAT_PAGE;state->anchor_max=igGetScrollMaxY();state->anchoring=2;}
    else if(more_on_server&&!state->fetched){state->fetched=total;state->fetched_at=igGetTime();service.chat_channel=(int)channel;service.chat_target=target;service.chat_depth=total+CHAT_PAGE<history?total+CHAT_PAGE:history;service.chat_dirty=true;}
  }
  if(state->force_bottom&&igGetTime()>state->force_until)state->force_bottom=false;
  bool at_bottom=igGetScrollY()>=igGetScrollMaxY()-4;
  if(new_chat||latest_pending>state->last_pending||latest_own_message>state->last_message||state->force_bottom||(at_bottom&&latest_in_chat!=state->last_message)){igSetScrollHereY(1);if(latest_in_chat!=state->last_message)state->force_bottom=false;}state->id=current;state->last_message=latest_in_chat;state->last_pending=latest_pending;
  if(igGetScrollY()>4){ImVec2 p,sz;igGetWindowPos(&p);igGetWindowSize(&sz);igSetCursorScreenPos((ImVec2){p.x+sz.x*.5f-14,p.y+6});if(scroll_arrow("##scroll_top",false))igSetScrollY_Float(0);}
  if(!at_bottom){ImVec2 p,sz;igGetWindowPos(&p);igGetWindowSize(&sz);igSetCursorScreenPos((ImVec2){p.x+sz.x*.5f-14,p.y+sz.y-28});if(scroll_arrow("##scroll_bottom",true))igSetScrollY_Float(igGetScrollMaxY());}
  // The gift pills, clear of the scroll arrows.
  if(gifts_above||gifts_below){ImVec2 p,sz;igGetWindowPos(&p);igGetWindowSize(&sz);float h=igGetTextLineHeight()+12;
    if(gifts_above&&gift_pill(p,sz,p.y+(igGetScrollY()>4?40:10),false,gifts_above)){jump_to=gift_up;jump_key=key;}
    if(gifts_below&&gift_pill(p,sz,p.y+sz.y-h-(at_bottom?10:40),true,gifts_below)){jump_to=gift_down;jump_key=key;}}
  igEndChild();tour_target("chat.messages");
  {ImVec2 at,pos,size;igGetCursorScreenPos(&at);igGetWindowPos(&pos);igGetWindowSize(&size);tour_target_rect("chat.composer",(ImVec2){pos.x,at.y},(ImVec2){pos.x+size.x,pos.y+size.y});}
if(blocked){centered_stop_label(own_block(d,target)?LocalizeText("TEXT_YOU_HAVE_BLOCKED_THIS_PERSON_5CAF4AC6"):LocalizeText("TEXT_THE_RECIPIENT_HAS_BLOCKED_YOU_CAA08BC1"));if(own_block(d,target)){ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+(room.x-action_width(LocalizeText("TEXT_UNBLOCK_712DA631")))*.5f);if(igButton(LocalizeLabel("TEXT_UNBLOCK_712DA631"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_UNBLOCK_USER,.user_id=target});}igPopID();igPopID();return;}
  if(mute) {
    char remaining[64];if(mute->until==(time_t)-1)snprintf(remaining,sizeof(remaining),"%s",LocalizeText("TEXT_PERMANENT_455A9549"));else {int64_t s=mute->until-time(NULL);snprintf(remaining,sizeof(remaining),"%02lld:%02lld:%02lld",(long long)(s/3600),(long long)(s/60%60),(long long)(s%60));}
    centered_stop_label(LocalizeText("TEXT_YOUR_CHAT_ACCESS_HAS_BEEN_REVOKED_1CECDA72"));centered_heading(mute->reason,(ImVec4){1,.35f,.35f,1});centered_heading(remaining,(ImVec4){1,.35f,.35f,1});
  }
  if(closed)centered_heading(LocalizeText("TEXT_THIS_TICKET_IS_CLOSED_READ_ONLY_83ADE880"),(ImVec4){.65f,.7f,.75f,1});
  if(clan_suspended)centered_stop_label(LocalizeText("TEXT_CLAN_ACCESS_SUSPENDED_READ_ONLY_68BA1D05"));
  char cooldown_label[160]="";if(cooling){int seconds=(int)((service.global_chat_cooldown_until-now+999)/1000);snprintf(cooldown_label,sizeof(cooldown_label),LocalizeText("TEXT_GLOBAL_CHAT_COOLDOWN"),seconds);char timer[64];snprintf(timer,sizeof(timer),LocalizeText("TEXT_GLOBAL_CHAT_TIMER"),seconds);centered_heading(input[0]?cooldown_label:timer,(ImVec4){1,.65f,.25f,1});}
  if(focus_chat_pending&&focus_chat_key==key){focus_chat=current;focus_chat_pending=false;}
  // Answering a message: who and what, and the cross that leaves it (Escape does too).
  if(replying){char line[SOCIAL_TEXT],label[SOCIAL_TEXT+96];const char* body=replying->gift?LocalizeText("TEXT_REPLY_KIND_GIFT"):replying->image.name[0]?LocalizeText("TEXT_REPLY_KIND_IMAGE"):replying->voice.name[0]?LocalizeText("TEXT_REPLY_KIND_VOICE"):replying->clip.key[0]?LocalizeText("TEXT_REPLY_KIND_CLIP"):replying->tag_invite?LocalizeText("TEXT_REPLY_KIND_TAG"):replying->achievement?LocalizeText("TEXT_REPLY_KIND_ACHIEVEMENT"):(reply_line(message_preview(replying->text),line,sizeof(line)),line);
    snprintf(label,sizeof(label),LocalizeText("TEXT_REPLYING_TO"),name_of(d,replying->sender_id));
    ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=igGetFrameHeight();ImDrawList* draw=igGetWindowDrawList();ImU32 color=igColorConvertFloat4ToU32(chat_name_color(d,channel,target,replying->sender_id));
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+h},0x14ffffff,4,0);ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+3,at.y+h},color,4,ImDrawFlags_RoundCornersLeft);
    ImVec2 label_size;igCalcTextSize(&label_size,label,NULL,false,-1);float y=at.y+(h-igGetTextLineHeight())*.5f;
    ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+room.x-h-4,at.y+h},true);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+10,y},color,label,NULL);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+18+label_size.x,y},igGetColorU32_Col(ImGuiCol_TextDisabled,1),body,NULL);ImDrawList_PopClipRect(draw);
    igSetCursorScreenPos((ImVec2){at.x+room.x-h,at.y});if(igInvisibleButton("##reply_cancel",(ImVec2){h,h},0))reply_to=0;bool hot=igIsItemHovered(0);if(hot)igSetTooltip("%s",LocalizeText("TEXT_REPLY_CANCEL"));
    ImU32 cross=hot?0xffffffff:0xffbbbbbb;float c=h*.5f,r=h*.18f;ImDrawList_AddLine(draw,(ImVec2){at.x+room.x-c-r,at.y+c-r},(ImVec2){at.x+room.x-c+r,at.y+c+r},cross,1.6f);ImDrawList_AddLine(draw,(ImVec2){at.x+room.x-c+r,at.y+c-r},(ImVec2){at.x+room.x-c-r,at.y+c+r},cross,1.6f);
    igSetCursorScreenPos((ImVec2){at.x,at.y+igGetFrameHeightWithSpacing()});}
  // Editing a message: the bar above the input says so, with the cross that leaves it (Escape does too).
  if(editing){ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=igGetFrameHeight();ImDrawList* draw=igGetWindowDrawList();ImU32 color=0xff5ec2ff;
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+h},0x14ffffff,4,0);ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+3,at.y+h},color,4,ImDrawFlags_RoundCornersLeft);
    const char* label=LocalizeText("TEXT_EDITING_MESSAGE");ImVec2 label_size;igCalcTextSize(&label_size,label,NULL,false,-1);float y=at.y+(h-igGetTextLineHeight())*.5f;
    ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+room.x-h-4,at.y+h},true);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+10,y},color,label,NULL);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+18+label_size.x,y},igGetColorU32_Col(ImGuiCol_TextDisabled,1),message_preview(editing->text),NULL);ImDrawList_PopClipRect(draw);
    igSetCursorScreenPos((ImVec2){at.x+room.x-h,at.y});bool leave=igInvisibleButton("##edit_cancel",(ImVec2){h,h},0);bool hot=igIsItemHovered(0);if(hot)igSetTooltip("%s",LocalizeText("TEXT_EDIT_CANCEL"));
    ImU32 cross=hot?0xffffffff:0xffbbbbbb;float c=h*.5f,r=h*.18f;ImDrawList_AddLine(draw,(ImVec2){at.x+room.x-c-r,at.y+c-r},(ImVec2){at.x+room.x-c+r,at.y+c+r},cross,1.6f);ImDrawList_AddLine(draw,(ImVec2){at.x+room.x-c+r,at.y+c-r},(ImVec2){at.x+room.x-c-r,at.y+c+r},cross,1.6f);
    igSetCursorScreenPos((ImVec2){at.x,at.y+igGetFrameHeightWithSpacing()});
    if(leave){edit_id=0;snprintf(input,SOCIAL_TEXT,"%s",edit_draft);editing=NULL;}}
  igBeginDisabled(mute!=NULL||closed||clan_suspended);
  bool emoji=emoji_category_count()>0;
  bool gif_button=channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL||channel==SOCIAL_TEAM||channel==SOCIAL_PARTY||channel==SOCIAL_DM;
  // The gift box (gifts_ui.inc) wherever a GIF can be sent.
  bool gift_box=gif_button;
  // Send with effect (chat_effects_ui.inc): VIP members, wherever a GIF can be sent.
  const social_profile* fx_self=social_get_profile(d,d->self_id);bool effect_box=gif_button&&channel!=SOCIAL_TICKET&&fx_self&&fx_self->vip&&fx_config.loaded;
  // Images (chat_image_ui.inc): VIP members send them wherever a GIF can be sent but in a party chat (user, 2026-11-21:
  // party chats have everything else); the row shows for everyone there.
  bool image_box=gif_button&&channel!=SOCIAL_PARTY;
  // The + menu (user, 2026-11-21): all of these but the emojis in one list, opened from a + beside the input, instead
  // of a button each along it.
  // Voice messages (chat_voice_ui.inc): verified players and VIP members, wherever a GIF can be sent; the row shows
  // for everyone there.
  bool voice_box=gif_button;
  // The + menu (gift, effect, picture, voice) and the smiley's picker (emojis, GIFs, stickers): the row is
  // [input] [smiley] [+] (user, 2026-11-21); Enter sends. Save stays while a message is being edited.
  // Send as STAFF: administrators, wherever a GIF can be sent.
  bool staff_box=gif_button&&staff_send_admin();
  // Share party (backend party_cards.go): in Global, Regional and private chats, while in a party.
  bool party_box=(channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL||channel==SOCIAL_DM)&&user_party(d,d->self_id)!=NULL;
  // Share music room (music_rooms_ui.inc): the same chats, while in a room.
  bool music_box=(channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL||channel==SOCIAL_DM)&&music_rooms_active();
  // Share Config (VIP members; greyed with the diamond for others) and Share Skin (anyone): wherever a GIF can be sent.
  bool config_box=gif_button,skin_box=gif_button;
  bool plus_box=gift_box||effect_box||image_box||voice_box||staff_box||party_box||music_box||config_box||skin_box;
  // Recording a voice message: the recording takes the input row's place.
  if(voice_box&&chat_voice_recording(current)){if(chat_voice_record_bar(current)){if(replying)reply_to=0;focus_chat=current;state->force_bottom=true;state->force_until=igGetTime()+5;}igEndDisabled();igPopID();igPopID();return;}
  igSetNextItemWidth(-(editing?70:0)-(plus_box?composer_side+igGetStyle()->ItemSpacing.x:0)-(emoji?composer_side+igGetStyle()->ItemSpacing.x:0));
  if(focus_chat==current){igSetKeyboardFocusHere(0);focus_chat=0;}
  mention_picker_state* picker=NULL;for(int i=0;i<40;i++)if(mention_pickers[i].id==current){picker=&mention_pickers[i];break;}if(!picker)for(int i=0;i<40;i++)if(!mention_pickers[i].id){picker=&mention_pickers[i];picker->id=current;break;}if(!picker){picker=&mention_pickers[0];if(picker->id!=current){memset(picker,0,sizeof(*picker));picker->id=current;}}
  picker->team=channel==SOCIAL_TEAM?target:0;
  if(picker->insert[0])igSetKeyboardFocusHere(0);
  bool send = igInputText("##message",input,SOCIAL_TEXT,ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_CallbackAlways|ImGuiInputTextFlags_CallbackHistory|ImGuiInputTextFlags_CallbackCompletion,mention_input_callback,picker);
  bool input_active=igIsItemActive();ImVec2 input_min,input_max;igGetItemRectMin(&input_min);igGetItemRectMax(&input_max);
  if(input_active&&editing&&igIsKeyPressed_Bool(ImGuiKey_Escape,false)){edit_id=0;snprintf(input,SOCIAL_TEXT,"%s",edit_draft);editing=NULL;}
  else if(input_active&&replying&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))reply_to=0;
  if(send&&picker->valid&&picker->ready&&picker->count&&!picker->dismissed){mention_choose(picker,d);send=false;}
  if(cooling&&!input[0]){ImVec2 min,max,size;igGetItemRectMin(&min);igGetItemRectMax(&max);igCalcTextSize(&size,cooldown_label,NULL,false,-1);float scale=fminf(1,fmaxf(1,max.x-min.x-16)/fmaxf(1,size.x));ImDrawList* draw=igGetWindowDrawList();ImDrawList_PushClipRect(draw,min,max,true);ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize()*scale,(ImVec2){min.x+(max.x-min.x-size.x*scale)*.5f,min.y+(max.y-min.y-size.y*scale)*.5f},igColorConvertFloat4ToU32((ImVec4){1,.65f,.25f,1}),cooldown_label,NULL,0,NULL);ImDrawList_PopClipRect(draw);}
  static char send_effect[16];if(!effect_box)send_effect[0]=0;
  bool sending_blocked=mute!=NULL||closed||clan_suspended||cooling;social_id reply_id=replying&&reply_allowed(channel)?replying->id:0;
  // Emojis stay beside the input (user, 2026-11-21), outside the + menu.
  if(emoji){igSameLine(0,-1);char gif[SOCIAL_TEXT],gif_text[SOCIAL_TEXT];
    int picked=chat_picker(d,input,picker,gif_button,channel,target,reply_id,sending_blocked,NULL,NULL,gif,sizeof(gif),composer_side);
    if(picked==CHAT_PICKED_GIF&&snprintf(gif_text,sizeof(gif_text),"<gif>%s</gif>",gif)<(int)sizeof(gif_text)&&send_chat_command((social_command){.action=SOCIAL_SEND_MESSAGE,.item_id=target,.channel=channel,.team_id=target,.user_id=target,.text=gif_text,.reply_id=reply_id}))picked=CHAT_PICKED_STICKER;
    if(picked==CHAT_PICKED_STICKER){if(replying)reply_to=0;focus_chat=current;state->force_bottom=true;state->force_until=igGetTime()+5;}}
  if(plus_box){igSameLine(0,-1);float side=composer_side;
    bool layout_new=gif_button&&(!ui_settings_seen("TEXT_LAYOUT_SHARE")||!ui_settings_seen("TEXT_LAYOUT_CARD_SAVE"));
    // The + itself: a New bubble while it, or anything in it, is new (its bubble clears them all; opening the
    // menu acknowledges only the menu, the rows keep their own bubbles until they are used).
    bool plus_new=!ui_settings_seen("CHAT_PLUS_MENU")||image_box&&!ui_settings_seen("CHAT_IMAGES")||voice_box&&!ui_settings_seen("CHAT_VOICE")||gift_box&&!ui_settings_seen("CHAT_GIFT_BUTTON")||effect_box&&!ui_settings_seen("CHAT_SEND_EFFECT")||staff_box&&!ui_settings_seen("CHAT_SEND_AS_STAFF")||party_box&&!ui_settings_seen("PARTY_SHARE")||music_box&&!ui_settings_seen("MUSIC_ROOM_SHARE")||config_box&&!ui_settings_seen("CHAT_SHARE_CONFIG")||skin_box&&!ui_settings_seen("CHAT_SHARE_SKIN")||layout_new;
    bool as_staff=staff_box&&staff_send_on(channel,channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL?0:target);
    bool on=send_effect[0]!=0||as_staff;if(on)igPushStyleColor_Vec4(ImGuiCol_Button,as_staff?(ImVec4){.75f,.18f,.2f,.85f}:(ImVec4){.85f,.62f,.12f,.75f});
    bool open_plus=chat_plus_button(side);if(on)igPopStyleColor(1);
    ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(as_staff?"TEXT_CHAT_SENDING_AS_STAFF":"TEXT_CHAT_PLUS_TIP"));
    if(open_plus){ui_settings_mark_seen("CHAT_PLUS_MENU");igOpenPopup_Str("##chat_plus_menu",0);}
    if(plus_new)ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()*.5f,lo.y-6,12,"CHAT_PLUS_MENU");
    igSetNextWindowPos((ImVec2){hi.x,lo.y-4},ImGuiCond_Appearing,(ImVec2){1,1});
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));
    bool menu=igBeginPopup("##chat_plus_menu",0);igPopStyleVar(1);
    if(menu){
      // Each row: its button (where it stood before, with its own bubble on its left, room kept for it) and its name.
      // The buttons in one column as wide as the widest (GIF), each centred in it, the names all starting at the same
      // place; room on the left for the rows' own New bubbles only while one shows.
      bool rows_new=image_box&&!ui_settings_seen("CHAT_IMAGES")||voice_box&&!ui_settings_seen("CHAT_VOICE")||gift_box&&!ui_settings_seen("CHAT_GIFT_BUTTON")||staff_box&&!ui_settings_seen("CHAT_SEND_AS_STAFF")||party_box&&!ui_settings_seen("PARTY_SHARE")||music_box&&!ui_settings_seen("MUSIC_ROOM_SHARE")||config_box&&!ui_settings_seen("CHAT_SHARE_CONFIG")||skin_box&&!ui_settings_seen("CHAT_SHARE_SKIN")||layout_new;
      float start=igGetCursorPosX(),indent=start+(rows_new?ui_settings_new_bubble_width()+4:0),column=side,names=indent+column+10;bool done=false;
      // Each row is one button as wide as the menu, under its own button (which keeps its clicks, AllowOverlap) and
      // name: a click anywhere else on the row does what its button does. Lit while the mouse is on it.
      float label_width=0;{const char* keys[]={"TEXT_CHAT_VOICE_ROW","TEXT_CHAT_PLUS_GIFT","TEXT_CHAT_PLUS_EFFECT","TEXT_CHAT_IMAGE_SEND","TEXT_CHAT_SEND_AS_STAFF","TEXT_PARTY_SHARE","TEXT_MUSIC_SHARE_ROW","TEXT_SHARE_CONFIG_ROW","TEXT_SHARE_SKIN_ROW","TEXT_LAYOUT_SHARE"};for(size_t k=0;k<sizeof(keys)/sizeof(keys[0]);k++){ImVec2 size;igCalcTextSize(&size,LocalizeText(keys[k]),NULL,false,-1);label_width=fmaxf(label_width,size.x);}}
      float row_width=names-start+label_width+6;
      #define PLUS_ROW_AT(id,width,enabled) ImVec2 row_at;igGetCursorScreenPos(&row_at);igSetNextItemAllowOverlap();bool row_click=igInvisibleButton(id,(ImVec2){row_width,side},0)&&(enabled);\
        if(igIsItemHovered(0)&&(enabled)){ImVec2 rlo,rhi;igGetItemRectMin(&rlo);igGetItemRectMax(&rhi);ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){rlo.x-4,rlo.y-2},(ImVec2){rhi.x+4,rhi.y+2},0x18ffffff,4,0);igSetMouseCursor(ImGuiMouseCursor_Hand);}\
        igSetCursorScreenPos(row_at);igSetCursorPosX(indent+(column-(width))*.5f)
      #define PLUS_ROW_LABEL(key) {igSameLine(names,0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText(key),NULL);}
      if(gift_box){PLUS_ROW_AT("##row_gift",side,true);if(icon_button("##gift_button",0xe99f,side)){gift_popup_open(channel,target,0);done=true;}
        if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_GIFT_BUTTON_TOOLTIP"));
        if(!ui_settings_seen("CHAT_GIFT_BUTTON")){ImVec2 glo,ghi;igGetItemRectMin(&glo);igGetItemRectMax(&ghi);ui_settings_new_bubble_for(glo.x-ui_settings_new_bubble_width()-2,glo.y,ghi.y-glo.y,"CHAT_GIFT_BUTTON");}
        PLUS_ROW_LABEL("TEXT_CHAT_PLUS_GIFT");if(row_click){gift_popup_open(channel,target,0);done=true;}}
      if(effect_box){PLUS_ROW_AT("##row_effect",side,true);fx_send_button(send_effect,sizeof(send_effect));PLUS_ROW_LABEL("TEXT_CHAT_PLUS_EFFECT");if(row_click){ui_settings_mark_seen("CHAT_SEND_EFFECT");igOpenPopup_Str("##send_effect_menu",0);}}
      if(image_box){bool vip=fx_self&&fx_self->vip;PLUS_ROW_AT("##row_image",side,vip&&!sending_blocked);
        igBeginDisabled(!vip||sending_blocked);bool pick=icon_button("##chat_image_send",0xe90d,side);igEndDisabled();
        bool hot=igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);ImVec2 ilo,ihi;igGetItemRectMin(&ilo);igGetItemRectMax(&ihi);
        if(!vip){float icon=side*.42f;ui_social_vip_icon(ihi.x-icon*.75f,ilo.y-icon*.25f,icon,1);}
        if(!ui_settings_seen("CHAT_IMAGES"))ui_settings_new_bubble_for(ilo.x-ui_settings_new_bubble_width()-2,ilo.y,ihi.y-ilo.y,"CHAT_IMAGES");
        if(hot)igSetTooltip("%s",LocalizeText(vip?"TEXT_CHAT_IMAGE_SEND_TIP":"TEXT_CHAT_IMAGE_VIP_ONLY"));
        if(pick){ui_settings_mark_seen("CHAT_IMAGES");chat_image_pick(channel,target,reply_id,current,false);done=true;}
        igBeginDisabled(!vip);PLUS_ROW_LABEL("TEXT_CHAT_IMAGE_SEND");igEndDisabled();
        if(row_click){ui_settings_mark_seen("CHAT_IMAGES");chat_image_pick(channel,target,reply_id,current,false);done=true;}}
      // Voice message: verified players and VIP members; records at once, the input row showing the recording.
      if(voice_box){bool allowed=fx_self&&(fx_self->verified||fx_self->vip);PLUS_ROW_AT("##row_voice",side,allowed&&!sending_blocked);
        igBeginDisabled(!allowed||sending_blocked);bool rec=icon_button("##chat_voice",0xe91e,side);igEndDisabled();
        bool hot=igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);ImVec2 vlo,vhi;igGetItemRectMin(&vlo);igGetItemRectMax(&vhi);
        if(!ui_settings_seen("CHAT_VOICE"))ui_settings_new_bubble_for(vlo.x-ui_settings_new_bubble_width()-2,vlo.y,vhi.y-vlo.y,"CHAT_VOICE");
        if(hot)igSetTooltip("%s",LocalizeText(allowed?"TEXT_CHAT_VOICE_TIP":"TEXT_CHAT_VOICE_VERIFIED_ONLY"));
        igBeginDisabled(!allowed);PLUS_ROW_LABEL("TEXT_CHAT_VOICE_ROW");igEndDisabled();
        if(rec||row_click){ui_settings_mark_seen("CHAT_VOICE");chat_voice_record_start(channel,target,reply_id,current,false);done=true;}}
      if(party_box){PLUS_ROW_AT("##row_party",side,!sending_blocked);igBeginDisabled(sending_blocked);bool share=icon_button("##share_party",0xe972,side);igEndDisabled();
        ImVec2 plo,phi;igGetItemRectMin(&plo);igGetItemRectMax(&phi);if(!ui_settings_seen("PARTY_SHARE"))ui_settings_new_bubble_for(plo.x-ui_settings_new_bubble_width()-2,plo.y,phi.y-plo.y,"PARTY_SHARE");
        if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_PARTY_SHARE_TIP"));PLUS_ROW_LABEL("TEXT_PARTY_SHARE");
        if((share||row_click)&&!sending_blocked){ui_settings_mark_seen("PARTY_SHARE");send_chat_command((social_command){.action=SOCIAL_SHARE_PARTY,.channel=channel,.user_id=target,.team_id=target,.reply_id=reply_id});done=true;}}
      if(music_box){PLUS_ROW_AT("##row_music",side,!sending_blocked);igBeginDisabled(sending_blocked);bool share=icon_button("##share_music",0xe972,side);igEndDisabled();
        ImVec2 mlo,mhi;igGetItemRectMin(&mlo);igGetItemRectMax(&mhi);if(!ui_settings_seen("MUSIC_ROOM_SHARE"))ui_settings_new_bubble_for(mlo.x-ui_settings_new_bubble_width()-2,mlo.y,mhi.y-mlo.y,"MUSIC_ROOM_SHARE");
        if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_MUSIC_SHARE_ROW_TIP"));PLUS_ROW_LABEL("TEXT_MUSIC_SHARE_ROW");
        if((share||row_click)&&!sending_blocked){ui_settings_mark_seen("MUSIC_ROOM_SHARE");music_share(channel,target,reply_id);done=true;}}
      if(config_box){bool vip=fx_self&&fx_self->vip;PLUS_ROW_AT("##row_config",side,vip&&!sending_blocked);
        igBeginDisabled(!vip||sending_blocked);bool pick=icon_button("##share_config",0xe992,side);igEndDisabled();
        bool hot=igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);ImVec2 clo,chi;igGetItemRectMin(&clo);igGetItemRectMax(&chi);
        if(!vip){float icon=side*.42f;ui_social_vip_icon(chi.x-icon*.75f,clo.y-icon*.25f,icon,1);}
        if(!ui_settings_seen("CHAT_SHARE_CONFIG"))ui_settings_new_bubble_for(clo.x-ui_settings_new_bubble_width()-2,clo.y,chi.y-clo.y,"CHAT_SHARE_CONFIG");
        if(hot)igSetTooltip("%s",LocalizeText(vip?"TEXT_SHARE_CONFIG_TIP":"TEXT_SHARE_CONFIG_VIP_ONLY"));
        igBeginDisabled(!vip);PLUS_ROW_LABEL("TEXT_SHARE_CONFIG_ROW");igEndDisabled();
        if((pick||row_click)&&vip){ui_settings_mark_seen("CHAT_SHARE_CONFIG");share_open(1,channel,target,reply_id,current);done=true;}}
      if(skin_box){PLUS_ROW_AT("##row_skin",side,!sending_blocked);igBeginDisabled(sending_blocked);bool pick=icon_button("##share_skin",0xe90b,side);igEndDisabled();
        ImVec2 klo,khi;igGetItemRectMin(&klo);igGetItemRectMax(&khi);if(!ui_settings_seen("CHAT_SHARE_SKIN"))ui_settings_new_bubble_for(klo.x-ui_settings_new_bubble_width()-2,klo.y,khi.y-klo.y,"CHAT_SHARE_SKIN");
        if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_SHARE_SKIN_TIP"));PLUS_ROW_LABEL("TEXT_SHARE_SKIN_ROW");
        if((pick||row_click)&&!sending_blocked){ui_settings_mark_seen("CHAT_SHARE_SKIN");share_open(2,channel,target,reply_id,current);done=true;}}
      if (gif_button) {
        PLUS_ROW_AT("##row_layout",side,!sending_blocked);
        igBeginDisabled(sending_blocked);
        bool pick = icon_button("##share_layout",0xe992,side);
        igEndDisabled();
        ImVec2 low, high;
        igGetItemRectMin(&low); igGetItemRectMax(&high);
        if (layout_new)
          ui_settings_new_bubble_for(low.x-ui_settings_new_bubble_width()-2,low.y,high.y-low.y,
              ui_settings_seen("TEXT_LAYOUT_SHARE") ? "TEXT_LAYOUT_CARD_SAVE" : "TEXT_LAYOUT_SHARE");
        PLUS_ROW_LABEL("TEXT_LAYOUT_SHARE");
        if (pick || row_click) {
          ui_settings_mark_seen("TEXT_LAYOUT_SHARE");
          igOpenPopup_Str("##choose_layout_to_share", 0);
        }
        igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));
        bool choose = igBeginPopup("##choose_layout_to_share", 0);
        igPopStyleVar(1);
        if (choose) {
          igBeginDisabled(sending_blocked);
          for (int i = -1; i < game_layout_preset_count(); i++) {
            igPushID_Int(i);
            const char* name = i < 0 ? LocalizeText("TEXT_LAYOUT_CURRENT") : game_layout_preset_name(i);
            if (igSelectable_Bool(name,false,ImGuiSelectableFlags_NoAutoClosePopups,(ImVec2){0,0})) {
              const game_layout* layout = i < 0 ? game_layout_active() : game_layout_preset(i);
              game_layout current_layout;
              if (i < 0 && social_env) {
                current_layout = *layout;
                current_layout.has_heading = true;
                snprintf(current_layout.labels[0], sizeof(current_layout.labels[0]), "%s",
                         social_env->usr->usrs.leaderboard_heading);
                layout = &current_layout;
              }
              char code[GAME_LAYOUT_MESSAGE_SIZE];
              game_layout_message(layout,i < 0 ? NULL : name,code);
              if (strlen(code) >= SOCIAL_TEXT) show_toast(LocalizeText("TEXT_LAYOUT_CHAT_TOO_LONG"), true);
              else if (send_chat_command((social_command){.action=SOCIAL_SEND_MESSAGE,.item_id=target,.channel=channel,
                    .team_id=target,.user_id=target,.text=code,.reply_id=reply_id})) {
                if (replying) reply_to=0;
                focus_chat=current;state->force_bottom=true;state->force_until=igGetTime()+5;
                igCloseCurrentPopup();
                done=true;
              }
            }
            igPopID();
          }
          igEndDisabled();
          igEndPopup();
        }
      }
      // Send as STAFF: a checkbox for this chat only (administrators); it stays ticked until unticked.
      if(staff_box){PLUS_ROW_AT("##row_staff",side,true);bool tick=as_staff;
        igPushStyleColor_Vec4(ImGuiCol_CheckMark,(ImVec4){1,.35f,.35f,1});bool changed=igCheckbox("##send_as_staff",&tick);igPopStyleColor(1);
        bool hot=igIsItemHovered(0);ImVec2 slo,shi;igGetItemRectMin(&slo);igGetItemRectMax(&shi);
        if(!ui_settings_seen("CHAT_SEND_AS_STAFF"))ui_settings_new_bubble_for(slo.x-ui_settings_new_bubble_width()-2,slo.y,shi.y-slo.y,"CHAT_SEND_AS_STAFF");
        if(hot)igSetTooltip("%s",LocalizeText("TEXT_CHAT_SEND_AS_STAFF_TIP"));
        PLUS_ROW_LABEL("TEXT_CHAT_SEND_AS_STAFF");
        if(changed||row_click){if(row_click&&!changed)tick=!as_staff;ui_settings_mark_seen("CHAT_SEND_AS_STAFF");staff_send_set(channel,channel==SOCIAL_GLOBAL||channel==SOCIAL_REGIONAL?0:target,tick);}}
      #undef PLUS_ROW_LABEL
      #undef PLUS_ROW_AT
      if(done)igCloseCurrentPopup();
      igEndPopup();}
  }
  // The gift window stays open after the menu closes.
  if(gift_box)gift_popup(d);
  // The picked image's prompt (drawing over it, then Send), for this chat only.
  if(image_box&&chat_image_prompt(current)){if(replying)reply_to=0;focus_chat=current;state->force_bottom=true;state->force_until=igGetTime()+5;}
  if(editing){igSameLine(0,-1);send |= igButton(LocalizeLabel("TEXT_EDIT_SAVE"),(ImVec2){60,0});}
  igEndDisabled();
  if(!mute&&!closed&&!clan_suspended)draw_mention_picker(picker,d,input_min,input_max,input_active);
  // Saving an edit: the new text goes to the server and what was typed before comes back into the input.
  if(send&&editing){if(input[0]&&!mute&&!closed&&!clan_suspended&&run((social_command){.action=SOCIAL_EDIT_MESSAGE,.item_id=editing->id,.text=clan_emoji_send_text(d,input)})){edit_id=0;snprintf(input,SOCIAL_TEXT,"%s",edit_draft);focus_chat=current;}send=false;}
  if (send&&input[0]&&!mute&&!closed&&!clan_suspended&&!cooling && send_chat_command((social_command){.action=channel==SOCIAL_TICKET?SOCIAL_SEND_TICKET_MESSAGE:channel==SOCIAL_STAFF?SOCIAL_SEND_STAFF_MESSAGE:SOCIAL_SEND_MESSAGE,.item_id=target,.channel=channel,.team_id=target,.user_id=target,.text=channel==SOCIAL_TICKET||channel==SOCIAL_STAFF?input:clan_emoji_send_text(d,input),.reply_id=replying&&reply_allowed(channel)?replying->id:0,.effect=effect_box&&send_effect[0]?send_effect:NULL})){input[0]=0;send_effect[0]=0;if(replying)reply_to=0;focus_chat=current;state->force_bottom=true;state->force_until=igGetTime()+5;}
  if(!input[0]){picker->valid=false;picker->ready=false;}
  igPopID();igPopID();
}

// Country flags come from one atlas, app/res/textures/flags.png: a 26x26 grid indexed
// by the two letters of the ISO code, each 18x13 cell holding a 16x11 flag
// inside a one-pixel gutter. Cells without a flag hold the "?" tile.
static texture* flag_texture;
static VkDescriptorSet flag_texture_set;
// The Skin Repository button's picture on the profile card.
// Draws the flag of the country a player connects from after the current
// item, like the other name badges. Players who hide it have no country.
// A country's flag drawn at `at`, height tall, with no layout of its own (the server list, the server page); its
// width, 0 when there is no flag to draw.
float ui_social_draw_flag(ImDrawList* draw, ImVec2 at, const char* country, float height) {
  if(!country||!country[0])return 0;
  if(!flag_texture&&social_env&&social_env->ctx&&social_env->usr->r){flag_texture=create_menu_background_texture(social_env->ctx,"app/res/textures/flags.png");if(flag_texture)flag_texture_set=igImplVulkan_AddTexture(social_env->usr->r->nearest_sampler,flag_texture->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);}
  if(!flag_texture_set)return 0;
  char code[3]={(char)toupper((unsigned char)country[0]),(char)toupper((unsigned char)country[1]),0};
  bool letters=code[0]>='A'&&code[0]<='Z'&&code[1]>='A'&&code[1]<='Z';
  int column=letters?code[0]-'A':25,row=letters?code[1]-'A':25;
  float width=height*16/11;
  ImDrawList_AddImage(draw,(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)flag_texture_set},at,(ImVec2){at.x+width,at.y+height},
    (ImVec2){(column*18+1)/468.f,(row*13+1)/338.f},(ImVec2){(column*18+17)/468.f,(row*13+12)/338.f},0xffffffff);
  return width;
}
static void country_badge(const social_profile* p) {
  if(!p||!p->country[0])return;
  if(!flag_texture&&social_env&&social_env->ctx&&social_env->usr->r){flag_texture=create_menu_background_texture(social_env->ctx,"app/res/textures/flags.png");if(flag_texture)flag_texture_set=igImplVulkan_AddTexture(social_env->usr->r->nearest_sampler,flag_texture->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);}
  if(!flag_texture_set)return;
  char code[3]={(char)toupper((unsigned char)p->country[0]),(char)toupper((unsigned char)p->country[1]),0};
  bool letters=code[0]>='A'&&code[0]<='Z'&&code[1]>='A'&&code[1]<='Z';
  int column=letters?code[0]-'A':25,row=letters?code[1]-'A':25;
  float scale=igGetFontSize()>=26?2:1,width=16*scale,height=11*scale;
  igSameLine(0,5);ImVec2 pos;igGetCursorScreenPos(&pos);igDummy((ImVec2){width,igGetFontSize()});
  ImVec2 min={floorf(pos.x),floorf(pos.y+(igGetFontSize()-height)*.5f)+2*scale},max={min.x+width,min.y+height};
  ImDrawList_AddImage(igGetWindowDrawList(),(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)flag_texture_set},min,max,
    (ImVec2){(column*18+1)/468.f,(row*13+1)/338.f},(ImVec2){(column*18+17)/468.f,(row*13+12)/338.f},0xffffffff);
  if(igIsWindowHovered(0)&&igIsMouseHoveringRect(min,max,true)) {
    char key[16],name[96];snprintf(key,sizeof(key),"COUNTRY_%s",code);const char* country=letters?LocalizeText(key):"unknown_";
    if(!strncmp(country,"unknown_",8))igSetTooltip("%s",LocalizeText("TEXT_COUNTRY_UNKNOWN"));
    else {size_t n=0;for(;country[n]&&n+1<sizeof(name);n++)name[n]=(char)toupper((unsigned char)country[n]);name[n]=0;igSetTooltip(LocalizeText("TEXT_COUNTRY_TOOLTIP"),name);}
  }
}
static void open_stream_url(const char* url);
// The channels a player linked, after the other name badges; a click opens the channel.
static void channel_badge(const char* icon,ImVec4 color,const char* platform,const char* name,const char* url) {
  igSameLine(0,4);igTextColored(color,"%s",icon);
  if(!igIsItemHovered(0))return;
  igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip(LocalizeText("TEXT_CHANNEL_BADGE"),platform,name);
  if(igIsMouseClicked_Bool(ImGuiMouseButton_Left,false))open_stream_url(url);
}
static void channel_badges(const social_profile* p) {
  char url[128];
  if(!p)return;
  if(p->twitch[0]){snprintf(url,sizeof(url),"https://www.twitch.tv/%s",p->twitch);channel_badge("\xee\xaa\x9f",(ImVec4){.66f,.44f,1,1},"Twitch",p->twitch,url);}
  if(!strncmp(p->youtube,"channel/",8)||p->youtube[0]=='@'){snprintf(url,sizeof(url),"https://www.youtube.com/%s",p->youtube);channel_badge("\xee\xaa\x9d",(ImVec4){1,.2f,.2f,1},"YouTube",p->youtube[0]=='@'?p->youtube:p->youtube+8,url);}
}
// The check after a name: blue for a verified account, green for a claimable one (a reserved account nobody claimed).
static void draw_check_badge(ImVec2 pos,float size,bool claimable) {
  ImDrawList* draw=igGetWindowDrawList();ImVec2 center={pos.x+size*.5f,pos.y+size*.5f};
  ImDrawList_AddCircleFilled(draw,center,size*.46f,igColorConvertFloat4ToU32(claimable?(ImVec4){.18f,.7f,.35f,1}:(ImVec4){.12f,.62f,1,1}),12);
  ImDrawList_AddLine(draw,(ImVec2){pos.x+size*.25f,pos.y+size*.52f},(ImVec2){pos.x+size*.43f,pos.y+size*.68f},0xffffffff,1.8f);
  ImDrawList_AddLine(draw,(ImVec2){pos.x+size*.43f,pos.y+size*.68f},(ImVec2){pos.x+size*.76f,pos.y+size*.32f},0xffffffff,1.8f);
  if(igIsWindowHovered(0)&&igIsMouseHoveringRect(pos,(ImVec2){pos.x+size,pos.y+size},true))igSetTooltip("%s",LocalizeText(claimable?"TEXT_TOP_SCORES_UNCLAIMED":"TEXT_VERIFIED_USER"));
}
static void draw_verified_badge(ImVec2 pos,float size) { draw_check_badge(pos,size,false); }
static void draw_claimable_badge(ImVec2 pos,float size) { draw_check_badge(pos,size,true); }
// The verified (or claimable: green) check after the text on the line before (igSameLine first), as tall as a line of text.
static void draw_check_line(bool claimable) {
  ImVec2 pos;igGetCursorScreenPos(&pos);float side=igGetTextLineHeight()*.85f;
  igDummy((ImVec2){side,igGetTextLineHeight()});draw_check_badge((ImVec2){pos.x,pos.y+igGetTextLineHeight()*.08f},side,claimable);
}
void ui_social_account_check(bool claimable) { draw_check_line(claimable); }
static void draw_verified_check(void) { draw_check_line(false); }
static void draw_claimable_check(void) { draw_check_line(true); }
// VIP diamond looks per level (VIP_LEVELS.md): blue for VIP to VIP 3, gold for SVIP and SVIP 1, purple SVIP 2, red
// SVIP 3. Palette 0 is the old cyan to pink halo, for players whose level an older backend does not send.
typedef struct vip_palette { ImU32 hues[4],fill,crown,facet,spark; } vip_palette;
static const vip_palette vip_palettes[5]={
  {{0x00ffd15a,0x00f26558,0x00ff5cb0,0x00d56aff},0xfff2b02e,0xffffdf8a,0xff9a5a10,0xffffeebd}, // old (ABGR)
  {{0x00ffd15a,0x00ff8b2e,0x00ff8c6a,0x00ffc03a},0xfff2b02e,0xffffdf8a,0xff9a5a10,0xffffeebd}, // blue
  {{0x005ad3ff,0x002ea6ff,0x00a8f0ff,0x002e9aff},0xff2eb6f2,0xff8ae2ff,0xff105a8a,0xffa0e9ff}, // gold
  {{0x00ff8cc5,0x00ff5a8a,0x00ffa8f0,0x00ff4aa6},0xfff25ca3,0xffffb8dc,0xff8a1a4a,0xffffd0f0}, // purple
  {{0x004a4aff,0x007a2eff,0x003a8aff,0x005a3aff},0xff4a30e8,0xffa497ff,0xff20107a,0xffa0c0ff}, // red
};
// What each level draws: palette, halo (0 none, 1 normal, 2 big), pulsing halo, neon rim, sparkles.
static const struct { unsigned char palette,halo,pulse,neon,sparks; } vip_looks[8]={
  {0,1,0,0,0},{1,1,0,0,0},{1,1,1,0,0},{1,1,1,1,1},{2,2,0,1,0},{2,2,0,1,1},{3,2,0,1,1},{4,2,0,1,1},
};
const char* ui_social_vip_level_name(int level){
  static const char* const names[8]={"VIP","VIP","VIP 2","VIP 3","SVIP","SVIP 1","SVIP 2","SVIP 3"};
  return names[level<0||level>7?0:level];
}
ImU32 ui_social_vip_level_color(int level){ return vip_palettes[vip_looks[level<0||level>7?0:level].palette].fill; }
static ImU32 vip_mix(ImU32 from,ImU32 to,float t){
  ImU32 mixed=0;for(int c=0;c<3;c++){float x=((from>>(c*8))&255)*(1-t)+((to>>(c*8))&255)*t;mixed|=(ImU32)(x+.5f)<<(c*8);}return mixed;
}
static bool vip_effects(void){ return social_env&&social_env->usr->usrs.enhanced_visuals; }
// The glow around the VIP diamond, as Discord's around its Boosting button: a soft halo that goes round the palette's
// hues and fades out, its colours slowly turning with enhanced visuals. strength scales its alpha.
static void draw_vip_glow(ImDrawList* draw,ImVec2 center,float size,const vip_palette* pal,float strength){
  const int sides=32;float inner=size*.42f,outer=size*.9f,turn=vip_effects()?(float)fmod(igGetTime()*.35,6.2831853):0;
  ImU32 a_center=(ImU32)fminf(255,0x70*strength)<<24,a_inner=(ImU32)fminf(255,0x9c*strength)<<24;
  ImVec2 uv;igGetFontTexUvWhitePixel(&uv);
  ImDrawList_PrimReserve(draw,sides*9,1+sides*2);unsigned first=draw->_VtxCurrentIdx;
  ImDrawList_PrimWriteVtx(draw,center,uv,a_center|0x00ffe4f0);
  for(int i=0;i<sides;i++){
    float a=6.2831853f*i/sides,h=fmodf((a+turn)/6.2831853f*4,4);int k=(int)h;ImU32 mixed=vip_mix(pal->hues[k%4],pal->hues[(k+1)%4],h-k);
    ImDrawList_PrimWriteVtx(draw,(ImVec2){center.x+cosf(a)*inner,center.y+sinf(a)*inner},uv,mixed|a_inner);
    ImDrawList_PrimWriteVtx(draw,(ImVec2){center.x+cosf(a)*outer,center.y+sinf(a)*outer},uv,mixed);
  }
  for(int i=0;i<sides;i++){
    unsigned in=first+1+i*2,out=in+1,next_in=first+1+((i+1)%sides)*2,next_out=next_in+1;
    ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)first);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)in);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)next_in);
    ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)in);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)out);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)next_out);
    ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)in);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)next_out);ImDrawList_PrimWriteIdx(draw,(ImDrawIdx)next_in);
  }
}
static const float vip_gem_x[5]={.27f,.73f,.97f,.5f,.03f},vip_gem_y[5]={.14f,.14f,.42f,.94f,.42f};
// A neon tube around the gem: a wide faint stroke under narrower brighter ones and a white core, its colour running
// through the palette's hues.
static void draw_vip_neon(ImDrawList* draw,ImVec2 pos,float size,const vip_palette* pal){
  bool live=vip_effects();double t=live?igGetTime():0;
  float h=fmodf((float)(t*.5),4);int k=(int)h;ImU32 hue=vip_mix(pal->hues[k],pal->hues[(k+1)%4],h-k);
  float pulse=live?.85f+.15f*sinf((float)t*3):1,grow=size*.1f;
  ImVec2 c={pos.x+size*.5f,pos.y+size*.52f},rim[5];
  for(int i=0;i<5;i++){ImVec2 p={pos.x+size*vip_gem_x[i],pos.y+size*vip_gem_y[i]};float dx=p.x-c.x,dy=p.y-c.y,l=sqrtf(dx*dx+dy*dy);if(l<1e-3f)l=1;rim[i]=(ImVec2){p.x+dx/l*grow,p.y+dy/l*grow};}
  const float widths[3]={.34f,.2f,.1f};const unsigned alpha[3]={0x30,0x70,0xd0};
  for(int i=0;i<3;i++)ImDrawList_AddPolyline(draw,rim,5,hue|(ImU32)(alpha[i]*pulse)<<24,ImDrawFlags_Closed,fmaxf(1,size*widths[i]));
  ImDrawList_AddPolyline(draw,rim,5,0xe0ffffff,ImDrawFlags_Closed,fmaxf(1,size*.035f));
}
// Four twinkling eight-point stars at the gem's corners.
static void draw_vip_sparks(ImDrawList* draw,ImVec2 pos,float size,ImU32 color){
  static const float spots[4][3]={{.95f,.08f,0},{.08f,.85f,1.7f},{1.02f,.78f,3.1f},{.02f,.1f,4.4f}};
  bool live=vip_effects();float t=live?(float)igGetTime():0;
  for(int s=0;s<4;s++){
    float life=live?(sinf(t*2.2f+spots[s][2])+1)*.5f:.7f;if(life<.15f)continue;
    float r=size*.16f*life,rot=live?t*.8f+spots[s][2]:0;ImVec2 c={pos.x+size*spots[s][0],pos.y+size*spots[s][1]},pts[8];
    for(int i=0;i<8;i++){float a=rot+i*.7853982f,rr=i%2?r*.28f:r;pts[i]=(ImVec2){c.x+cosf(a)*rr,c.y+sinf(a)*rr};}
    ImDrawList_AddConcavePolyFilled(draw,pts,8,(color&0x00ffffff)|(ImU32)(242*life)<<24);
  }
}
// The VIP diamond: a cut gem, lighter on its crown, in its level's look. level 0 is the old look (an older backend);
// glow 1 is the bare diamond of VIP to VIP 3 with under 7 days left.
static void draw_vip_gem(ImDrawList* draw,ImVec2 pos,float size,int level,int glow) {
  if(level<0||level>7)level=0;
  const vip_palette* pal=&vip_palettes[vip_looks[level].palette];
  bool bare=glow==1&&level<4,live=vip_effects();
  if(!bare&&vip_looks[level].halo){
    float pulse=vip_looks[level].pulse&&live?sinf((float)igGetTime()*2.6f):0;
    float halo=size*(vip_looks[level].halo==2?1.15f:1)*(1+.08f*pulse),strength=vip_looks[level].pulse?.92f+.38f*pulse:level==0?1:.8f;
    draw_vip_glow(draw,(ImVec2){pos.x+size*.5f,pos.y+size*.5f},halo,pal,level==0?1:strength);
  }
  if(!bare&&vip_looks[level].neon)draw_vip_neon(draw,pos,size,pal);
#define GEM(gx,gy) (ImVec2){pos.x+size*(gx),pos.y+size*(gy)}
  ImVec2 gem[5]={GEM(.27f,.14f),GEM(.73f,.14f),GEM(.97f,.42f),GEM(.5f,.94f),GEM(.03f,.42f)};
  ImVec2 crown[4]={GEM(.27f,.14f),GEM(.73f,.14f),GEM(.97f,.42f),GEM(.03f,.42f)};
  ImDrawList_AddConvexPolyFilled(draw,gem,5,pal->fill);ImDrawList_AddConvexPolyFilled(draw,crown,4,pal->crown);
  const ImU32 facet=pal->facet;float line=fmaxf(1,size*.06f);
  ImDrawList_AddLine(draw,GEM(.03f,.42f),GEM(.97f,.42f),facet,line);
  ImDrawList_AddLine(draw,GEM(.27f,.14f),GEM(.36f,.42f),facet,line);ImDrawList_AddLine(draw,GEM(.73f,.14f),GEM(.64f,.42f),facet,line);
  ImDrawList_AddLine(draw,GEM(.36f,.42f),GEM(.5f,.94f),facet,line);ImDrawList_AddLine(draw,GEM(.64f,.42f),GEM(.5f,.94f),facet,line);
  ImDrawList_AddPolyline(draw,gem,5,facet,ImDrawFlags_Closed,line);
#undef GEM
  if(!bare&&vip_looks[level].sparks)draw_vip_sparks(draw,pos,size,pal->spark);
}
void ui_social_vip_gem(ImDrawList* draw,float x,float y,float size,int level){ draw_vip_gem(draw,(ImVec2){x,y},size,level,0); }
static void draw_vip_badge_on(ImDrawList* draw,ImVec2 pos,float size) { draw_vip_gem(draw,pos,size,0,0); }
// The diamond beside a player's name, in their level's look. Clicking it opens VIP Bonuses on that player's perks
// (vip_bonuses.inc). The click is taken on the release, like the Selectable of a user card under it, which then
// leaves it alone (vip_badge_click_frame).
static void draw_vip_badge_for(ImVec2 pos,float size,bool tooltip,const social_profile* p) {
  int level=p?p->vip_level:0;
  draw_vip_gem(igGetWindowDrawList(),pos,size,level,p?p->vip_glow:0);
  if(tooltip&&igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&igIsMouseHoveringRect(pos,(ImVec2){pos.x+size,pos.y+size},true)){
    igSetMouseCursor(ImGuiMouseCursor_Hand);
    if(level>0)igSetTooltip("%s\n%s",ui_social_vip_level_name(level),LocalizeText("TEXT_VIP_BADGE_TOOLTIP"));else igSetTooltip("%s",LocalizeText("TEXT_VIP_BADGE_TOOLTIP"));
    if(igIsMouseReleased_Nil(ImGuiMouseButton_Left)&&!igIsMouseDragging(ImGuiMouseButton_Left,-1)){vip_bonuses_requested=true;vip_bonuses_player=p?p->id:0;vip_badge_click_frame=igGetFrameCount();}
  }
}
static void draw_vip_badge(ImVec2 pos,float size,bool tooltip) { draw_vip_badge_for(pos,size,tooltip,NULL); }
void ui_social_vip_icon(float x,float y,float size,int level){draw_vip_gem(igGetWindowDrawList(),(ImVec2){x,y},size,level,0);}
// The weekly champions' badges (rank_holds.go in the backend): for the first of a region's Player Ranking when
// the last week ended, "#1" on a gold medal; for the first of the global one, the globe (the Global chat's icon)
// with "#1" across its middle.
static void draw_champion_badge(ImVec2 pos,float size,bool global,bool tooltip) {
  ImDrawList* draw=igGetWindowDrawList();ImFont* font=igGetFont();ImVec2 c={pos.x+size*.5f,pos.y+size*.5f},extent;
  const char* number="#1";float text_size=size*(global?.5f:.56f);
  if(global){
    char glyph[5];emoji_utf8(0xe9ca,glyph);ImFont_CalcTextSizeA(&extent,font,size,FLT_MAX,0,glyph,NULL,NULL);
    ImDrawList_AddText_FontPtr(draw,font,size,(ImVec2){roundf(c.x-extent.x*.5f),roundf(c.y-extent.y*.5f)},0xfff0b040,glyph,NULL,0,NULL);
  }else{
    ImDrawList_AddCircleFilled(draw,c,size*.5f,0xff1478c8,0);ImDrawList_AddCircleFilled(draw,c,size*.42f,0xff2ec8f5,0);
  }
  ImFont_CalcTextSizeA(&extent,font,text_size,FLT_MAX,0,number,NULL,NULL);
  ImVec2 at={roundf(c.x-extent.x*.5f),roundf(c.y-extent.y*.5f)};
  // A dark rim around the number, so it reads on the globe's lines.
  if(global)for(int k=0;k<4;k++)ImDrawList_AddText_FontPtr(draw,font,text_size,(ImVec2){at.x+(k&1?1:-1),at.y+(k&2?1:-1)},0xff201810,number,NULL,0,NULL);
  ImDrawList_AddText_FontPtr(draw,font,text_size,at,global?0xffffffff:0xff103050,number,NULL,0,NULL);
  if(tooltip&&igIsWindowHovered(0)&&igIsMouseHoveringRect(pos,(ImVec2){pos.x+size,pos.y+size},true))igSetTooltip("%s",LocalizeText(global?"TEXT_GLOBAL_CHAMPION_BADGE":"TEXT_REGION_CHAMPION_BADGE"));
}
// Every badge a name carries, each placed after the last item: verified, VIP, the weekly champions,
// country, linked channels, staff. Hide Badges leaves only the staff one; in
// chats the country flag also follows its own setting.
static bool badges_hidden(void){return social_env&&social_env->usr->usrs.hide_badges;}
static void name_badges(const social_snapshot* d,const social_profile* p,bool chat) {
  if(!p)return;
  if(!badges_hidden()) {
    float side=igGetFontSize();
    if(shown_verified(d,p)){igSameLine(0,5);ImVec2 badge;igGetCursorScreenPos(&badge);igDummy((ImVec2){side,side});draw_verified_badge(badge,side);}
    if(shown_vip(d,p)){igSameLine(0,5);ImVec2 badge;igGetCursorScreenPos(&badge);igDummy((ImVec2){side,side});draw_vip_badge_for(badge,side,true,p);}
    if(p->global_champion){igSameLine(0,5);ImVec2 badge;igGetCursorScreenPos(&badge);igDummy((ImVec2){side,side});draw_champion_badge(badge,side,true,true);}
    if(p->region_champion){igSameLine(0,5);ImVec2 badge;igGetCursorScreenPos(&badge);igDummy((ImVec2){side,side});draw_champion_badge(badge,side,false,true);}
    if(!chat||!social_env||social_env->usr->usrs.chat_country_flags)country_badge(p);
    channel_badges(p);
  }
  if(p->community_role>0&&(p->hidden_fields&SOCIAL_SHOW_ADMIN_STATUS)){igSameLine(0,4);igTextColored((ImVec4){1,.25f,.25f,1},"%s","\xee\xa6\x96");if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_COMMUNITY_MODERATOR_BADGE"));}
}
static void profile_card_begin_sized(const char* id,bool fill){
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
 ImGuiChildFlags sizing=fill?0:ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysAutoResize;
 ui_social_begin_child(id,(ImVec2){0,fill?-igGetStyle()->ItemSpacing.y:0},ImGuiChildFlags_Borders|sizing|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
}
static void profile_card_begin(const char* id){profile_card_begin_sized(id,false);}
static void profile_card_end(void){igEndChild();igPopStyleVar(1);igPopStyleColor(1);igSpacing();}
static bool profile_name_can_edit(const social_snapshot* d,const social_profile* p){
 const social_profile* me=social_get_profile(d,d->self_id);return me&&p->id!=99999&&(p->id==d->self_id||me->community_role>p->community_role);
}
static void profile_name_popup(const social_snapshot* d,const social_profile* p){
 if(rename_display_user!=p->id)return;
 // Fixed field width: a -1 (fill) width inside an auto-resizing popup made it measure itself narrower every frame.
 const float field=388;igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
 bool open=igBeginPopup("##rename_display",ImGuiWindowFlags_AlwaysAutoResize);igPopStyleVar(1);if(!open)return;keep_popup_on_screen();
 if(!profile_name_can_edit(d,p)){rename_display_user=0;igCloseCurrentPopup();igEndPopup();return;}
 ui_settings_mark_seen("TEXT_RENAME_DISPLAY_NAME");igTextUnformatted(LocalizeText("TEXT_RENAME_DISPLAY_NAME"),NULL);igSetNextItemWidth(field);if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
 bool entered=igInputText("##rename_display_name",rename_display_name,sizeof(rename_display_name),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
 bool own=p->id==d->self_id;
 if(!own){igSetNextItemWidth(field);igInputTextWithHint("##rename_display_reason",LocalizeText("TEXT_OPTIONAL_MODERATION_REASON"),rename_display_reason,sizeof(rename_display_reason),0,NULL,NULL);}
 if(igButton(LocalizeLabel("TEXT_SAVE_1509F561"),(ImVec2){0,0})||entered){social_command c=own?(social_command){.action=SOCIAL_SET_PROFILE,.text=rename_display_name,.code=p->handle}:(social_command){.action=SOCIAL_RENAME_DISPLAY_NAME,.user_id=p->id,.text=rename_display_name,.code=rename_display_reason};if(run(c))igCloseCurrentPopup();}
 igSameLine(0,8);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();igEndPopup();
}
static void profile_header(const social_snapshot* d,const social_profile* p) {
  decoration_profile_frame(dfx_template(p->decoration_ids[3],p->decorations[3]),p->decoration_colors[3]);
  // A profile effect's design fills the whole profile window (decoration_fx.inc dfx_profile_window).
  dfx_profile_window(p->decoration_ids[3]);
  profile_card_begin("##profile_identity");
  ImVec2 pos,area;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&area);
  decoration_panel(igGetWindowDrawList(),pos,(ImVec2){pos.x+area.x,pos.y+62},dfx_template(p->decoration_ids[3],p->decorations[3]),p->decoration_colors[3],true);
  if(igInvisibleButton("##profile_avatar",(ImVec2){48,48},0)){if(p->id==d->self_id)choose_profile_picture();else avatar_user=p->id;}bool hovered=igIsItemHovered(0);draw_avatar(d,p,(ImVec2){pos.x+24,pos.y+24},24);if(p->id==d->self_id)upload_hint(pos,(ImVec2){48,48},hovered,false);
  igSameLine(0,-1);igBeginGroup();
  ImFont* decorated_name=decoration_name_font(p->decorations[2]);
  igBeginGroup();if(decorated_name)igPushFont(decorated_name,0);
  {ImVec2 at;igGetCursorScreenPos(&at);
    dfx_name_glow(igGetWindowDrawList(),igGetFont(),igGetFontSize(),at,p->name,p->decoration_ids[2]);
    igPushStyleColor_U32(ImGuiCol_Text,dfx_name_color(p->decoration_ids[2],igGetColorU32_Col(ImGuiCol_Text,1)));igTextUnformatted(p->name,NULL);igPopStyleColor(1);}
  if(decorated_name)igPopFont();
  // Friend icon in the normal font, the decoration fonts have no icon glyphs.
  if(social_are_friends(d,d->self_id,p->id)){igSameLine(0,0);igTextUnformatted("  \ue971",NULL);}
  igEndGroup();
  if(profile_name_can_edit(d,p)){
    if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_RENAME_DISPLAY_NAME"));}
    if(igIsItemClicked(ImGuiMouseButton_Left)){rename_display_user=p->id;snprintf(rename_display_name,sizeof(rename_display_name),"%s",p->name);rename_display_reason[0]=0;igOpenPopup_Str("##rename_display",0);}
    profile_name_popup(d,p);
  }
  name_badges(d,p,false);
  igSameLine(0,16);
  if(own_block(d,p->id))igTextColored((ImVec4){1,.3f,.3f,1},LocalizeText("TEXT_YOU_BLOCKED_THIS_PERSON_5546E475"));
  else if(social_field_visible(p,d->self_id,SOCIAL_HIDE_ONLINE))
    {igTextColored(p->online?(ImVec4){.3f,1,.4f,1}:(ImVec4){1,.3f,.3f,1},"%s",p->online?LocalizeText("TEXT_ONLINE_0D21BD52"):LocalizeText("TEXT_OFFLINE_A1794783"));if(igIsItemHovered(0))last_online_tooltip(p);}
  else igTextDisabled("%s",LocalizeText("TEXT_STATUS_PRIVATE_3008E7E1"));
  // One's own handle is a link: it opens the request for another (handle_request_ui.inc).
  if(p->id==d->self_id){char handle[48];snprintf(handle,sizeof(handle),LocalizeText("TEXT__05820957"),p->handle);ImVec2 size;igCalcTextSize(&size,handle,NULL,false,-1);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.55f,.82f,1,1});if(igSelectable_Bool(handle,false,0,size))handle_request_open();igPopStyleColor(1);
    if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);ImDrawList_AddLine(igGetWindowDrawList(),(ImVec2){low.x,high.y},high,0xffffd08c,1);igSetTooltip("%s",LocalizeText("TEXT_HANDLE_CLICK_TO_CHANGE"));}
    const social_request* waiting=handle_request_own(d);if(waiting){char line[96];snprintf(line,sizeof(line),LocalizeText("TEXT_HANDLE_WAITING"),waiting->handle);igSameLine(0,10);igTextColored((ImVec4){1,.72f,.3f,1},"%s",line);}
    handle_request_popup(d,p);}
  else igTextDisabled(LocalizeText("TEXT__05820957"),p->handle);
  igEndGroup();igDummy((ImVec2){0,8});
  // The player's own card: the account switcher in its top right corner (2026-11-23; under the cogwheel before).
  if(p->id==d->self_id){ImVec2 card_pos,card_size;igGetWindowPos(&card_pos);igGetWindowSize(&card_size);float side=igGetFrameHeight(),pad=igGetStyle()->WindowPadding.x;
    accounts_button((ImVec2){card_pos.x+card_size.x-pad-side,card_pos.y+pad},side);}
  profile_card_end();
}
static void profile_value(const char* value){ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,value,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-size.x));igTextUnformatted(value,NULL);}
static void profile_stat(const char* locale,const char* value){const char* format=LocalizeText(locale),*end=strstr(format,"%d");if(!end)end=strstr(format,"%s");if(!end)end=format+strlen(format);while(end>format&&end[-1]==' ')end--;igTableNextRow(0,0);igTableSetColumnIndex(0);igPushTextWrapPos(0);igTextUnformatted(format,end);igPopTextWrapPos();igTableSetColumnIndex(1);profile_value(value);}
static void profile_number(const char* locale,int number){char value[32];snprintf(value,sizeof(value),"%d",number);profile_stat(locale,value);}
static void info_icon(const char* text){ImVec2 pos;igGetCursorScreenPos(&pos);float size=igGetFontSize();igDummy((ImVec2){size,size});ImDrawList* draw=igGetWindowDrawList();ImVec2 center={pos.x+size*.5f,pos.y+size*.5f},glyph;igCalcTextSize(&glyph,"i",NULL,false,-1);ImDrawList_AddCircle(draw,center,size*.42f,0xffffa640,16,1);ImDrawList_AddText_FontPtr(draw,igGetFont(),size*.8f,(ImVec2){center.x-glyph.x*.4f,center.y-glyph.y*.4f},0xffffa640,"i",NULL,0,NULL);if(igIsItemHovered(0)){igBeginTooltip();igPushTextWrapPos(igGetFontSize()*28);igTextUnformatted(text,NULL);igPopTextWrapPos();igEndTooltip();}}
static void info_hint(const char* text){igSameLine(0,5);info_icon(text);}
// The same place and size as info_icon, for something that has gone wrong: a red disc with an exclamation mark.
static void error_icon(const char* text);
void ui_social_error_icon(const char* text){error_icon(text);}
static void error_icon(const char* text){ImVec2 pos;igGetCursorScreenPos(&pos);float size=igGetFontSize();igDummy((ImVec2){size,size});ImDrawList* draw=igGetWindowDrawList();ImVec2 center={pos.x+size*.5f,pos.y+size*.5f},glyph;ImFont_CalcTextSizeA(&glyph,igGetFont(),size*.8f,FLT_MAX,0,"!",NULL,NULL);ImDrawList_AddCircleFilled(draw,center,size*.46f,0xff4545ee,16);ImDrawList_AddText_FontPtr(draw,igGetFont(),size*.8f,(ImVec2){center.x-glyph.x*.5f,center.y-glyph.y*.5f},0xffffffff,"!",NULL,0,NULL);if(igIsItemHovered(0)){igBeginTooltip();igPushTextWrapPos(igGetFontSize()*28);igTextUnformatted(text,NULL);igPopTextWrapPos();igEndTooltip();}}
static void privacy_hint(const char* text){info_icon(text);igSameLine(0,5);}
static bool privacy_checkbox(const char* label,bool* value,const char* hint){bool changed=igCheckbox(label,value);if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",hint);return changed;}
// Flagged scores (reserved_ui.inc): a best score's warning and the popup it opens.
static void profile_flagged_number(const char* locale,int number,const score_flags* f);
static void score_flags_popup(const social_snapshot* d);
static void profile_marks_rows(const social_snapshot* d,const char* id,social_id account,social_id reserved,const int counts[3]);
#include "profile_activity.inc"

// The player's own "Activate Clan" checkbox for clan t (membership m), on My Profile's clan list and below the
// picture on the full-screen clan page. The caller draws draw_clan_activation_popup in its window.
static void clan_activate_checkbox(const social_profile* p,const social_team* t,const social_membership* m){
  social_id shown_active=(activate_clan_confirmation||activate_clan_confirm_open)?activate_clan_target:p->active_team_id;bool activated=shown_active==t->id;
  bool cooling=p->active_changed>0&&time(NULL)-p->active_changed<1800;
  bool in_game=social_env&&social_env->usr->gdata.conn!=DISCONNECTED;
  // The cooldown holds back turning a clan on only: the active one can always be turned off.
  igBeginDisabled(service.active_clan_pending||in_game||(cooling&&!activated)||(!activated&&(t->pending_review||social_is_suspended(m))));
  if(igCheckbox(LocalizeLabel("TEXT_ACTIVATE_CLAN"),&activated))request_clan_activation(p,activated?t->id:0);
  igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){char note[200];int seconds=cooling?(int)(1800-(time(NULL)-p->active_changed)):0;snprintf(note,sizeof(note),LocalizeText(activated?"TEXT_ACTIVE_CLAN_DISABLE_ANYTIME":"TEXT_ACTIVE_CLAN_COOLDOWN"),seconds/60,seconds%60);igSetTooltip("%s",in_game?LocalizeText("TEXT_CLAN_ACTIVATION_IN_GAME"):cooling?note:LocalizeText("SERVER_ACTIVE_CLAN_COOLDOWN"));}
}
static void profile_details(const social_snapshot* d,const social_profile* p) {
  profile_card_begin("##profile_stats_card");igTextColored((ImVec4){.42f,.84f,.80f,1},"%s",LocalizeText("TEXT_PROFILE_STATS_HEADING"));igSpacing();
  if(igBeginTable("profile_statistics",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH,(ImVec2){0,0},0)){
  igTableSetupColumn("##stat_label",ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("##stat_value",ImGuiTableColumnFlags_WidthStretch,1,0);
  if(social_field_visible(p,d->self_id,SOCIAL_HIDE_SCORE))profile_number("TEXT_CURRENT_SCORE_BCAAF287",p->score);
  if(social_field_visible(p,d->self_id,SOCIAL_HIDE_STATS))profile_flagged_number("TEXT_BEST_SCORE_603E8742",p->best_score,p->has_best_flags?&p->best_flags:NULL);
  if(social_field_visible(p,d->self_id,SOCIAL_HIDE_KILLS))profile_number("TEXT_CURRENT_KILLS_6239ABB4",p->kills);
  if(social_field_visible(p,d->self_id,SOCIAL_HIDE_STATS)) {
    profile_number("TEXT_TOTAL_KILLS_7FA43581",p->total_kills);profile_number("TEXT_BEST_KILLS_EFA4C206",p->best_kills);
    char duration_text[48];duration(p->longest_session,duration_text,sizeof(duration_text));
    char played_text[48];duration(p->total_play_time,played_text,sizeof(played_text));
    bool can_activity=p->id==d->self_id||!(p->hidden_fields&(SOCIAL_HIDE_ONLINE|SOCIAL_HIDE_SERVER|SOCIAL_HIDE_STATS|SOCIAL_HIDE_SESSION));
    if(can_activity){if(!activity.open)activity_prepare(p->id);igTableNextRow(0,0);igTableSetColumnIndex(0);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.8f,1,1});if(igSelectable_Bool(LocalizeLabel("TEXT_ACTIVITY_TOTAL_LABEL"),false,ImGuiSelectableFlags_SpanAllColumns,(ImVec2){0,0}))activity_open(p->id,false);igPopStyleColor(1);igTableSetColumnIndex(1);profile_value(played_text);if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_ACTIVITY_HOURS"));}
      igTableNextRow(0,0);igTableSetColumnIndex(0);if(igSelectable_Bool(LocalizeLabel("TEXT_FAVORITE_SERVER"),false,ImGuiSelectableFlags_SpanAllColumns,(ImVec2){0,0}))activity_open(p->id,true);igTableSetColumnIndex(1);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.8f,1,1});profile_value(activity_favorite_server(p->id));igPopStyleColor(1);
    }else profile_stat("TEXT_TOTAL_TIME_PLAYED",played_text);
    profile_stat("TEXT_LONGEST_SESSION_CAFDA701",duration_text);profile_number("TEXT_TOTAL_DEATHS_70218107",p->deaths);
    {const int counts[3]={p->score_50k,p->score_100k,p->score_300k};profile_marks_rows(d,"profile_statistics",p->id,0,counts);}
    profile_number("TEXT_BATTLEDOME_KILLS",p->battledome_kills);profile_number("TEXT_BATTLEDOME_DEATHS",p->battledome_deaths);
    char dome_text[48];duration(p->battledome_time,dome_text,sizeof(dome_text));profile_stat("TEXT_BATTLEDOME_TIME",dome_text);
  } else {igTableNextRow(0,0);igTableSetColumnIndex(0);igTextDisabled("%s",LocalizeText("TEXT_LIFETIME_STATISTICS_PRIVATE_A313F14A"));}
  if(user_playing_visible(d,p))profile_stat("TEXT_SERVER_AD2E7017",p->server);
  if(user_playing_visible(d,p)&&social_field_visible(p,d->self_id,SOCIAL_HIDE_SESSION) && p->session_started) {
    char duration_text[48];duration(time(NULL)-p->session_started,duration_text,sizeof(duration_text));profile_stat("TEXT_CURRENT_SESSION_3C8FB929",duration_text);
  }
  igEndTable();}
  profile_card_end();score_flags_popup(d);
  if(!profile_section(SECTION_CLANS,LocalizeText("TEXT_CLANS_TEAMS_FE504F11"),NULL,NULL))return;
  if(!social_field_visible(p,d->self_id,SOCIAL_HIDE_TEAMS))igTextDisabled("%s",LocalizeText("TEXT_CLAN_MEMBERSHIPS_PRIVATE_578EDC65"));
  else {
    bool any=false;
    for(size_t i=0;i<d->membership_count;i++)if(d->memberships[i].user_id==p->id) {
      const social_membership* m=&d->memberships[i];const social_team* t=social_get_team(d,m->team_id);
      if(!t)continue;any=true;
      social_profile icon=clan_icon(t);igPushID_Int((int)t->id);char detail[80];snprintf(detail,sizeof(detail),"%s%s",m->role==SOCIAL_CREATOR?LocalizeText("TEXT_OWNER_4B1B8AA3"):m->role==SOCIAL_ADMIN?LocalizeText("TEXT_ADMIN_C1C224B0"):LocalizeText("TEXT_MEMBER_7C968FB7"),social_is_suspended(m)?LocalizeText("TEXT_SUSPENDED_B81642D1"):"");
      ImVec2 card,room,after;igGetCursorScreenPos(&card);igGetContentRegionAvail(&room);
      bool own=p->id==d->self_id;float control=action_width(LocalizeText("TEXT_ACTIVATE_CLAN"))+26;
      if(own)member_controls_width=control;
      if(user_card_base(d,&icon,detail,NULL,clan_active_events(d,t->id))){team_id=t->id;raise_window(&dashboard_open);}
      member_controls_width=0;igGetCursorScreenPos(&after);
      if(own){
        igSetCursorScreenPos((ImVec2){card.x+room.x-control,card.y+(fmaxf(54,igGetFontSize()*2+18)-igGetFrameHeight())*.5f});
        clan_activate_checkbox(p,t,m);
        igSetCursorScreenPos(after);igDummy((ImVec2){0,0});
      }
      igPopID();
    }
    if(!any)centered_heading(LocalizeText("TEXT_NO_CLAN_MEMBERSHIPS_DD9703FC"),(ImVec4){.65f,.7f,.75f,1});
    if(!any&&p->id==d->self_id){ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_BROWSE_CLANS_155D7E05")))*.5f));if(igButton(LocalizeLabel("TEXT_BROWSE_CLANS_155D7E05"),(ImVec2){0,0}))raise_window(&teams_open);}
  }
  profile_section_end();
}
static void centered_verification_text(const char* text,ImVec4 color){
  ImVec2 room;igGetContentRegionAvail(&room);float left=igGetCursorPosX();const char* limit=text+strlen(text);
  igPushStyleColor_Vec4(ImGuiCol_Text,color);
  while(text<limit){const char* end=ImFont_CalcWordWrapPosition(igGetFont(),igGetFontSize(),text,limit,fmaxf(1,room.x));
    const char* newline=strchr(text,'\n');if(newline&&newline<end)end=newline;
    if(end==text&&*text!='\n'){end=text+1;while(end<limit&&((unsigned char)*end&0xc0)==0x80)end++;}
    const char* visible_end=end;while(visible_end>text&&(visible_end[-1]==' '||visible_end[-1]=='\r'))visible_end--;
    ImVec2 size;igCalcTextSize(&size,text,visible_end,false,-1);igSetCursorPosX(left+fmaxf(0,(room.x-size.x)*.5f));
    if(visible_end>text)igTextUnformatted(text,visible_end);else igNewLine();
    text=end;while(text<limit&&(*text==' '||*text=='\r'))text++;if(text<limit&&*text=='\n')text++;
  }igPopStyleColor(1);
}
static void draw_verification_popup(const social_snapshot* d,const social_profile* p){
  if(verification_requested&&!raise_pending(&my_profile_open)){verification_requested=false;verification_email[0]=verification_code[0]=0;igOpenPopup_Str("##verify_email",0);}
  igSetNextWindowSize((ImVec2){440,0},ImGuiCond_Appearing);
  if(igBeginPopupModal("##verify_email",NULL,ImGuiWindowFlags_AlwaysAutoResize)) {
    centered_heading(LocalizeText("TEXT_EMAIL_VERIFICATION"),(ImVec4){.9f,.94f,1,1});igSeparator();
    centered_heading(LocalizeText("TEXT_EMAIL_ADDRESS"),(ImVec4){.9f,.94f,1,1});
    igSetNextItemWidth(-1);igInputText("##verification_email",verification_email,sizeof(verification_email),(p->hidden_fields&SOCIAL_STREAMER_MODE)?ImGuiInputTextFlags_Password:0,NULL,NULL);
    ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_SEND_CODE")))*.5f));
    igBeginDisabled(!verification_email[0]);if(igButton(LocalizeLabel("TEXT_SEND_CODE"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_REQUEST_EMAIL_CODE,.text=verification_email});igEndDisabled();
    centered_verification_text(LocalizeText("TEXT_CODE_HELP"),(ImVec4){.65f,.7f,.75f,1});
    centered_heading(LocalizeText("TEXT_EMAIL_CODE"),(ImVec4){.9f,.94f,1,1});
    igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-140)*.5f));igSetNextItemWidth(140);igInputText("##verification_code",verification_code,sizeof(verification_code),ImGuiInputTextFlags_CharsDecimal|((p->hidden_fields&SOCIAL_STREAMER_MODE)?ImGuiInputTextFlags_Password:0),NULL,NULL);
    igGetContentRegionAvail(&room);float actions=action_width(LocalizeText("TEXT_CONFIRM_EMAIL"))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+8;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-actions)*.5f));
    igBeginDisabled(strlen(verification_code)!=6||p->verified);
    if(igButton(LocalizeLabel("TEXT_CONFIRM_EMAIL"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_VERIFY_EMAIL,.code=verification_code});igEndDisabled();
    if(p->verified){verification_email[0]=verification_code[0]=0;igCloseCurrentPopup();}
    igSameLine(0,8);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();
  }
}
#include "sync_config_ui.inc"
void social_json_localized(struct mg_str json,const char* field,char* out,size_t capacity);
#include "account_links_ui.inc"
static void draw_email_settings(const social_snapshot* d,const social_profile* p) {
  igSeparatorText(LocalizeText("TEXT_EMAIL_VERIFICATION"));
  if(p->verified) {
    centered_heading(LocalizeText("TEXT_ACCOUNT_VERIFIED"),(ImVec4){.3f,1,.4f,1});
    const char* shown_email=(p->hidden_fields&SOCIAL_STREAMER_MODE)?LocalizeText("TEXT_STREAMER_EMAIL_HIDDEN"):d->self_email;
    ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,shown_email,NULL,false,-1);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x-24)*.5f));igBeginGroup();
    igTextDisabled("%s",(p->hidden_fields&SOCIAL_STREAMER_MODE)?LocalizeText("TEXT_STREAMER_EMAIL_HIDDEN"):d->self_email);igSameLine(0,6);ImVec2 pos;igGetCursorScreenPos(&pos);
    ImDrawList* draw=igGetWindowDrawList();ImVec2 glyph;igCalcTextSize(&glyph,"i",NULL,false,-1);
    ImVec2 center={pos.x+8,pos.y+size.y*.5f};ImDrawList_AddCircleFilled(draw,center,8,igColorConvertFloat4ToU32((ImVec4){.3f,.65f,1,1}),20);
    ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-glyph.x*.5f,center.y-glyph.y*.5f},0xffffffff,"i",NULL);
    igDummy((ImVec2){16,size.y});igEndGroup();if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EMAIL_PERMANENT"));
  } else {
    ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(LocalizeText("TEXT_VERIFY_NOW"));igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
    igBeginDisabled(!d->email_enabled);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.7f,.3f,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.38f,.2f,.06f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.55f,.3f,.08f,1});
    if(igButton(LocalizeLabel("TEXT_VERIFY_NOW"),(ImVec2){0,0})){request_verification();}
    igPopStyleColor(3);
    igEndDisabled();
    centered_verification_text(LocalizeText("TEXT_UNVERIFIED_WARNING"),(ImVec4){1,.3f,.3f,1});
    if(!d->expiry_enabled)centered_verification_text(LocalizeText("TEXT_ACCOUNT_EXPIRY_PAUSED"),(ImVec4){.65f,.7f,.75f,1});
    if(!d->email_enabled)centered_verification_text(LocalizeText("TEXT_EMAIL_UNAVAILABLE"),(ImVec4){.65f,.7f,.75f,1});
  }

  // The account's password: one button, Change password (Set Password while there is none), opening the popup
  // that sets the first one or changes it with the current one.
  {static char current[129],next[129],again[129];
    igSeparatorText(LocalizeText("TEXT_PASSWORD_SECTION"));
    const char* key=d->self_password?"TEXT_CHANGE_PASSWORD":"TEXT_SET_PASSWORD";
    ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(LocalizeText(key))+24;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
    if(igButton(LocalizeLabel(key),(ImVec2){width,0})){memset(current,0,sizeof(current));memset(next,0,sizeof(next));memset(again,0,sizeof(again));igOpenPopup_Str("##password_popup",0);}
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(d->self_password?"TEXT_PASSWORD_HAS":"TEXT_PASSWORD_NONE"));
    ImGuiViewport* view=igGetMainViewport();igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
    igSetNextWindowSize((ImVec2){400,0},ImGuiCond_Always);
    if(igBeginPopup("##password_popup",0)){
      centered_heading(LocalizeText(key),(ImVec4){.55f,.82f,1,1});
      centered_verification_text(LocalizeText(d->self_password?"TEXT_PASSWORD_HAS":"TEXT_PASSWORD_NONE"),(ImVec4){.65f,.7f,.75f,1});
      if(d->self_password){igSetNextItemWidth(-1);if(igIsWindowAppearing())igSetKeyboardFocusHere(0);igInputTextWithHint("##current_password",LocalizeText("TEXT_CURRENT_PASSWORD"),current,sizeof(current),ImGuiInputTextFlags_Password,NULL,NULL);}
      igSetNextItemWidth(-1);if(!d->self_password&&igIsWindowAppearing())igSetKeyboardFocusHere(0);igInputTextWithHint("##new_password",LocalizeText("TEXT_NEW_PASSWORD"),next,sizeof(next),ImGuiInputTextFlags_Password,NULL,NULL);
      igSetNextItemWidth(-1);igInputTextWithHint("##new_password_again",LocalizeText("TEXT_CONFIRM_PASSWORD"),again,sizeof(again),ImGuiInputTextFlags_Password,NULL,NULL);
      bool differ=again[0]&&strcmp(next,again),ready=strlen(next)>=8&&!strcmp(next,again)&&(!d->self_password||current[0]);
      if(differ)centered_verification_text(LocalizeText("TEXT_PASSWORDS_DIFFER"),(ImVec4){1,.72f,.3f,1});
      else if(!ready)centered_verification_text(LocalizeText("TEXT_PASSWORD_RULE"),next[0]?(ImVec4){1,.72f,.3f,1}:(ImVec4){.65f,.7f,.75f,1});
      else centered_verification_text(LocalizeText("TEXT_PASSWORD_RULE"),(ImVec4){.4f,1,.5f,1});
      // The two buttons, centred together.
      {ImVec2 room;igGetContentRegionAvail(&room);float both=action_width(LocalizeText(key))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-both)*.5f));}
      igBeginDisabled(!ready);
      if(colored_action(LocalizeLabel(key),true)&&run((social_command){.action=SOCIAL_SET_PASSWORD,.code=current,.secret=next})){memset(current,0,sizeof(current));memset(next,0,sizeof(next));memset(again,0,sizeof(again));igCloseCurrentPopup();}
      igEndDisabled();
      igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0})){memset(current,0,sizeof(current));memset(next,0,sizeof(next));memset(again,0,sizeof(again));igCloseCurrentPopup();}
      igEndPopup();}}

  // Synchronization configuration (sync_config_ui.inc), added later: its own New bubble.
  sync_config_button();draw_sync_config(d);
  // Discord account (account_links_ui.inc, A11), added later: its own New bubble.
  discord_link_button();draw_discord_link(d);

  igSeparatorText(LocalizeText("TEXT_ACCOUNT_CONTROL"));
  bool owner=false;for(size_t i=0;i<d->membership_count;i++)if(d->memberships[i].user_id==d->self_id&&d->memberships[i].role==SOCIAL_CREATOR)owner=true;
  // Log Out and Delete Account side by side. An account with neither an e-mail nor a password cannot be
  // signed in to again, so it cannot log out: the button is there and says so.
  bool log_out_now=false;
  ImVec2 delete_room;igGetContentRegionAvail(&delete_room);float delete_width=action_width(LocalizeText("TEXT_LOG_OUT"))+igGetStyle()->ItemSpacing.x+action_width(LocalizeText("TEXT_DELETE_ACCOUNT"));if(delete_room.x>delete_width)igSetCursorPosX(igGetCursorPosX()+(delete_room.x-delete_width)*.5f);
  if(colored_action(LocalizeLabel("TEXT_LOG_OUT"),false)){if(!p->verified&&!d->self_password)show_toast(LocalizeText("TEXT_VERIFY_TO_LEAVE"),true);else igOpenPopup_Str("##log_out",0);}
  ImGuiViewport* log_out_viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){log_out_viewport->Pos.x+log_out_viewport->Size.x*.5f,log_out_viewport->Pos.y+log_out_viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(igBeginPopupModal("##log_out",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)) {
    centered_heading(LocalizeText("TEXT_LOG_OUT"),(ImVec4){1,.3f,.3f,1});igSeparator();
    igPushTextWrapPos(igGetCursorPosX()+380);igTextUnformatted(LocalizeText("TEXT_LOG_OUT_CONFIRM"),NULL);igPopTextWrapPos();
    ImVec2 room;igGetContentRegionAvail(&room);float actions=action_width(LocalizeText("TEXT_LOG_OUT"))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-actions)*.5f));
    igPushID_Str("confirm");
    if(colored_action(LocalizeLabel("TEXT_LOG_OUT"),false)){log_out_now=true;igCloseCurrentPopup();}
    igPopID();
    igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();
  }
  igSameLine(0,-1);
  igBeginDisabled(owner);
  if(colored_action(LocalizeLabel("TEXT_DELETE_ACCOUNT"),false)){deletion_handle[0]=deletion_code[0]=0;deletion_confirmed=false;igOpenPopup_Str("##delete_account",0);}igEndDisabled();
  if(owner&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))error_tooltip(LocalizeText("TEXT_DELETE_OWNER_WARNING"));
  // Developers can give up only being a developer; the server leaves them an admin.
  if(p->community_role>=3) {
    ImVec2 resign_room;igGetContentRegionAvail(&resign_room);float resign_width=action_width(LocalizeText("TEXT_RESIGN_DEVELOPER"));if(resign_room.x>resign_width)igSetCursorPosX(igGetCursorPosX()+(resign_room.x-resign_width)*.5f);
    if(colored_action(LocalizeLabel("TEXT_RESIGN_DEVELOPER"),false))igOpenPopup_Str("##resign_developer",0);
    ImGuiViewport* resign_viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){resign_viewport->Pos.x+resign_viewport->Size.x*.5f,resign_viewport->Pos.y+resign_viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
    if(igBeginPopupModal("##resign_developer",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)) {
      centered_heading(LocalizeText("TEXT_RESIGN_DEVELOPER"),(ImVec4){1,.3f,.3f,1});igSeparator();
      igPushTextWrapPos(igGetCursorPosX()+380);igTextUnformatted(LocalizeText("TEXT_RESIGN_DEVELOPER_CONFIRM"),NULL);igPopTextWrapPos();
      ImVec2 room;igGetContentRegionAvail(&room);float actions=action_width(LocalizeText("TEXT_RESIGN_DEVELOPER"))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-actions)*.5f));
      igPushID_Str("confirm");
      if(colored_action(LocalizeLabel("TEXT_RESIGN_DEVELOPER"),false)){run((social_command){.action=SOCIAL_RESIGN_ADMIN,.value=1});igCloseCurrentPopup();}
      igPopID();
      igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
      igEndPopup();
    }
  }
  // Community admins can give up the role themselves; the server makes them an ordinary player.
  if(p->community_role>=2) {
    ImVec2 resign_room;igGetContentRegionAvail(&resign_room);float resign_width=action_width(LocalizeText("TEXT_RESIGN_ADMIN"));if(resign_room.x>resign_width)igSetCursorPosX(igGetCursorPosX()+(resign_room.x-resign_width)*.5f);
    if(colored_action(LocalizeLabel("TEXT_RESIGN_ADMIN"),false))igOpenPopup_Str("##resign_admin",0);
    ImGuiViewport* resign_viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){resign_viewport->Pos.x+resign_viewport->Size.x*.5f,resign_viewport->Pos.y+resign_viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
    if(igBeginPopupModal("##resign_admin",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)) {
      centered_heading(LocalizeText("TEXT_RESIGN_ADMIN"),(ImVec4){1,.3f,.3f,1});igSeparator();
      igPushTextWrapPos(igGetCursorPosX()+380);igTextUnformatted(LocalizeText("TEXT_RESIGN_ADMIN_CONFIRM"),NULL);igPopTextWrapPos();
      ImVec2 room;igGetContentRegionAvail(&room);float actions=action_width(LocalizeText("TEXT_RESIGN_ADMIN"))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-actions)*.5f));
      igPushID_Str("confirm");
      if(colored_action(LocalizeLabel("TEXT_RESIGN_ADMIN"),false)){run((social_command){.action=SOCIAL_RESIGN_ADMIN});igCloseCurrentPopup();}
      igPopID();
      igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
      igEndPopup();
    }
  }
  igSetNextWindowSize((ImVec2){440,0},ImGuiCond_Appearing);
  if(igBeginPopupModal("##delete_account",NULL,ImGuiWindowFlags_AlwaysAutoResize)) {
    ImVec4 danger={1,.3f,.3f,1},heading={.9f,.94f,1,1},muted={.65f,.7f,.75f,1};ImVec2 room;
    centered_heading(LocalizeText("TEXT_DELETE_ACCOUNT"),danger);igSeparator();
    centered_verification_text(LocalizeText("TEXT_DELETE_PERMANENT_WARNING"),danger);
    igSpacing();
    char confirm_handle[96];snprintf(confirm_handle,sizeof(confirm_handle),"%s: @%s",LocalizeText("TEXT_CONFIRM_HANDLE"),p->handle);centered_heading(confirm_handle,heading);
    igSetNextItemWidth(-1);igInputTextWithHint("##delete_handle",p->handle,deletion_handle,sizeof(deletion_handle),0,NULL,NULL);
    if(p->verified) {
      igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_SEND_DELETE_CODE")))*.5f));
      igBeginDisabled(!d->email_enabled);
      if(igButton(LocalizeLabel("TEXT_SEND_DELETE_CODE"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_REQUEST_DELETE_CODE});igEndDisabled();
      centered_verification_text(LocalizeText("TEXT_CODE_HELP"),muted);
      centered_heading(LocalizeText("TEXT_EMAIL_CODE"),heading);
      igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-140)*.5f));igSetNextItemWidth(140);
      igInputText("##delete_code",deletion_code,sizeof(deletion_code),ImGuiInputTextFlags_CharsDecimal|((p->hidden_fields&SOCIAL_STREAMER_MODE)?ImGuiInputTextFlags_Password:0),NULL,NULL);
    }
    igSpacing();
    ImVec2 label;igCalcTextSize(&label,LocalizeText("TEXT_DELETE_CONFIRMATION"),NULL,false,-1);igGetContentRegionAvail(&room);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-label.x-igGetFrameHeight()-igGetStyle()->ItemInnerSpacing.x)*.5f));
    igCheckbox(LocalizeLabel("TEXT_DELETE_CONFIRMATION"),&deletion_confirmed);
    igSeparator();
    igGetContentRegionAvail(&room);float actions=action_width(LocalizeText("TEXT_DELETE_ACCOUNT"))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+8;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-actions)*.5f));
    igBeginDisabled(owner||!deletion_confirmed||strcmp(deletion_handle,p->handle)||(p->verified&&strlen(deletion_code)!=6));
    if(colored_action(LocalizeLabel("TEXT_DELETE_ACCOUNT"),false))run((social_command){.action=SOCIAL_DELETE_ACCOUNT,.text=deletion_handle,.code=deletion_code});igEndDisabled();
    igSameLine(0,8);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();
  }
  // Last, as it empties everything drawn above: this computer forgets the account, and the sign-in is back.
  if(log_out_now){account_prefs_leave();unsigned slot=service.debug_slot;social_identity_forget_real_slot(slot);debug_switch_account(slot);show_toast(LocalizeText("TEXT_LOGGED_OUT"),false);}
}
// Cogwheel in the top right corner of My Profile; switches between the profile
// and its settings. Carries a "New" bubble until it has been opened once.
// What waits behind the two shortcuts in My Profile's top corner: clan applications and new achievements.
static int profile_shortcut_count(const social_snapshot* d){
  const social_profile* me=social_get_profile(d,d->self_id);if(!me)return 0;
  return pending_applications(d,0)+(achievement_list_open&&achievement_list_owner==me->id?0:achievements_new(d));
}
// My Profile's top right corner: My Teams, all achievements, then the settings.
static void sessions_toolbar_button(float side);
static void sessions_popup(const social_snapshot* d);
static bool partner_has_weekly_play(const social_snapshot* d){
  for(size_t i=0;i<d->partner_invite_count;i++)if(d->partner_invites[i].weekly_play_target>0)return true;
  return false;
}
static bool partner_spectator_allowed(const social_snapshot* d) {
  const social_profile* me = social_get_profile(d, d->self_id);
  return d->available && me && me->community_role >= 3 && !strcmp(me->accepted_policy, d->policy_version);
}
static int partner_discovery_count(const social_snapshot* d){return (partner_spectator_allowed(d)&&!ui_settings_seen("TEXT_PARTNER_SPECTATOR")) + (!ui_settings_seen("TEXT_PARTNER_PROGRAM")?1:!ui_settings_seen("TEXT_PARTNER_OPEN_PAGE")?1:!d->self_partner&&d->self_partner_entry_until>time(NULL)&&!ui_settings_seen("TEXT_PARTNER_ENTER_CODE")?1:d->self_partner?(!ui_settings_seen("TEXT_PARTNER_REFRESH")+!ui_settings_seen("TEXT_PARTNER_CLAIM_ALL")+!ui_settings_seen("TEXT_PARTNER_DISCORD_CLAIM_ALL")+!ui_settings_seen("TEXT_PARTNER_PURCHASE_CONFIRM")+!ui_settings_seen("TEXT_PARTNER_CLAIM")+!ui_settings_seen("TEXT_PARTNER_DISCORD_REWARDS")+(partner_has_weekly_play(d)&&!ui_settings_seen("TEXT_PARTNER_WEEKLY_PLAY"))+(d->self_partner_link[0]&&!ui_settings_seen("TEXT_PARTNER_LINK"))+(d->partner_terms.locked&&!ui_settings_seen("TEXT_PARTNER_CONTRACT"))+(d->partner_stats.has&&!ui_settings_seen("TEXT_PARTNER_STATS"))+(d->partner_stats.has&&d->partner_terms.stream_coins_per_hour&&!ui_settings_seen("TEXT_PARTNER_STREAMING"))):0);}
static int chat_effects_discovery_count(void){return !ui_settings_seen("TEXT_CHAT_EFFECTS")+!ui_settings_seen("TEXT_CHAT_CENSOR")+!ui_settings_seen("TEXT_REWARD_ANIMATIONS");}
// Show my Global messages on Discord (the chat bridge), a later addition to the Privacy page.
// Hide my game client, added later too.
static int privacy_discovery_count(void){return !ui_settings_seen("TEXT_PRIVACY_DISCORD_BRIDGE")+!ui_settings_seen("TEXT_PRIVACY_HIDE_GAME_CLIENT")+!ui_settings_seen("TEXT_PRIVACY_SHOW_WINNERS")+(ui_social_is_developer()&&!ui_settings_seen("WEB_PRIVACY_HIDE_CLAN_BADGES"));}
static int snakeatar_discovery(void){return ui_social_is_developer()&&!ui_settings_seen("PROFILE_SNAKEATAR");}
static int profile_settings_badge(const social_snapshot* d){return sync_config_discovery()+dlink_discovery()+claimable_quests(d)+top_up_claimable(d)+partner_discovery_count(d)+rewards_discovery_count()+inventory_new_total(d)+inventory_market_unread(d)+chat_effects_discovery_count()+privacy_discovery_count()+snakeatar_discovery();}
#include "accounts_ui.inc"
static void profile_settings_button(user_settings* settings,ImVec2 origin,float width,float side) {
  ImVec2 after;igGetCursorScreenPos(&after);bool active=my_profile_settings;
  const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
  if(me){
    const float between=6;ImVec2 min,max;
    // The current policy must be accepted for My Teams, like the other sections of Social.
    bool allowed=d->available&&me->ready&&!strcmp(me->accepted_policy,d->policy_version);
    // The link to the profile on the website, first of the row.
    igSetCursorScreenPos((ImVec2){origin.x+width-side*5-between*4,origin.y});
    share_link_button("player",(unsigned)me->id,side);
    // Active Sessions, left of the others (sessions_ui.inc).
    igSetCursorScreenPos((ImVec2){origin.x+width-side*4-between*3,origin.y});
    sessions_toolbar_button(side);sessions_popup(d);
    igSetCursorScreenPos((ImVec2){origin.x+width-side*3-between*2,origin.y});
    igBeginDisabled(!allowed);
    if(icon_button("##profile_teams",0xe972,side)&&allowed)raise_window(&teams_open);
    igGetItemRectMin(&min);igGetItemRectMax(&max);igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CARD_TEAMS_TOOLTIP"));
    toolbar_bubble((ImVec2){max.x-2,min.y+2},pending_applications(d,0));
    // The diamond medal alone, without a button's background; a touch larger under the mouse.
    igSetCursorScreenPos((ImVec2){origin.x+width-side*2-between,origin.y});
    bool listed=achievement_list_open&&achievement_list_owner==me->id;
    bool medal=igInvisibleButton("##profile_achievements",(ImVec2){side,side},0);
    igGetItemRectMin(&min);igGetItemRectMax(&max);
    {float grow=igIsItemHovered(0)?2:0;achievement_medal((ImVec2){min.x-grow,min.y-grow},side+grow*2,3,false);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);}
    // How many are new, until the list has been opened and closed.
    if(!listed)toolbar_bubble((ImVec2){max.x-2,min.y+2},achievements_new(d));
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_ACHIEVEMENTS_ALL_TOOLTIP"));
    if(medal){if(listed&&social_panel_selected(LocalizeLabel("TEXT_ACHIEVEMENTS_ALL_TITLE")))achievement_list_open=false;else achievement_list_show(me->id);}
  }
  igSetCursorScreenPos((ImVec2){origin.x+width-side,origin.y});
  if(active)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.26f,.59f,.98f,.6f});
  if(icon_button("##profile_settings",0xe994,side)){my_profile_settings=!my_profile_settings;if(!settings->profile_settings_seen){settings->profile_settings_seen=true;save_user_settings(settings);}}
  if(active)igPopStyleColor(1);
  // Quests to claim wait in the settings.
  if(!active){ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);toolbar_bubble((ImVec2){max.x-2,min.y+2},profile_settings_badge(d));}
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(active?"TEXT_BACK_TO_PROFILE":"TEXT_SETTINGS_74A883A0"));
  igSetCursorScreenPos(after);
}
#include "social_theme_editor.inc"
static const char* profile_settings_keys[]={"TEXT_PROFILE_ACCOUNT_SECURITY","TEXT_PROFILE_IDENTITY_LINKS","TEXT_PROFILE_REGION_LANGUAGE","TEXT_PRIVACY_54A57C31","TEXT_APPEARANCE","TEXT_NOTIFICATION_PREFERENCES","TEXT_REWARDS","TEXT_PARTNER_PROGRAM","TEXT_BLOCKLIST","TEXT_CODE_REDEMPTION"};
// The groups the Social tour explains My Settings' pages in (social_tour).
// The page the player just picked in My Settings' navigation (-1 none): a tour led there may explain it.
static int profile_settings_clicked=-1;
// One step per page of My Settings, shown when a Social tour step led the player to click that page.
static const tour_step profile_settings_tours[10]={
 {"page","TEXT_TOUR_MSP_ACCOUNT","TEXT_TOUR_MSP_ACCOUNT_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_IDENTITY","TEXT_TOUR_MSP_IDENTITY_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_REGION","TEXT_TOUR_MSP_REGION_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_PRIVACY","TEXT_TOUR_MSP_PRIVACY_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_APPEARANCE","TEXT_TOUR_MSP_APPEARANCE_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_NOTIFY","TEXT_TOUR_MSP_NOTIFY_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_REWARDS","TEXT_TOUR_MSP_REWARDS_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_PARTNER","TEXT_TOUR_MSP_PARTNER_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_BLOCKLIST","TEXT_TOUR_MSP_BLOCKLIST_BODY",{"ms.content"}},
 {"page","TEXT_TOUR_MSP_CODES","TEXT_TOUR_MSP_CODES_BODY",{"ms.content"}},
};
static const char* profile_settings_group[10]={"social.ms.account","social.ms.account","social.ms.region","social.ms.region","social.ms.region","social.ms.notify","social.ms.rewards","social.ms.rewards","social.ms.more","social.ms.more"};
static void profile_settings_choices(const social_snapshot* d){
  igTextDisabled("%s",LocalizeText("TEXT_SETTINGS_74A883A0"));igSpacing();
  const ImWchar icons[]={0xe98d,0xe976,0xe9ca,0xe9ce,0xe90c,0xe951,0xe99f,0xe972,0xea0e,0xe992};
  for(int i=0;i<10;i++){igPushID_Int(i);char icon[5],label[192];emoji_utf8(icons[i],icon);snprintf(label,sizeof(label),"%s  %s",icon,LocalizeText(profile_settings_keys[i]));
   igPushStyleColor_Vec4(ImGuiCol_Button,i==profile_settings_page?igGetStyle()->Colors[ImGuiCol_Button]:(ImVec4){0,0,0,0});if(igButton(label,(ImVec2){-1,36})){profile_settings_page=i;profile_settings_clicked=i;}igPopStyleColor(1);
   tour_target(profile_settings_group[i]);

   if(i==6||i==7){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+4},i==6?claimable_quests(d)+top_up_claimable(d)+rewards_discovery_count()+inventory_new_total(d)+inventory_market_unread(d):partner_discovery_count(d));}
   // Account & Security: Synchronization configuration came after the page.
   if(i==0){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+4},sync_config_discovery()+dlink_discovery());}
   if(i==2||i==3){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+4},i==2?chat_effects_discovery_count():privacy_discovery_count());}
   // Appearance's owned decorations came after the page: the way to them.
   if(i==4){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+4},appearance_decorations_new()+snakeatar_discovery());}igPopID();
  }
}
static void profile_settings_navigation(const social_snapshot* d){
 ImVec2 room;igGetContentRegionAvail(&room);float nav_width=igGetFontSize()*13+28;
 bool portrait=social_overlay_portrait(),sidebar=!portrait&&room.x>=nav_width+350;
 if(sidebar){
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
  if(ui_social_begin_child("##profile_settings_navigation",(ImVec2){nav_width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0))
   profile_settings_choices(d);
  igEndChild();igPopStyleColor(1);igSameLine(0,12);
 }else if(!portrait){
  const char* labels[10];for(int i=0;i<10;i++)labels[i]=LocalizeText(profile_settings_keys[i]);
  char appearance[128];int count=appearance_decorations_new()+snakeatar_discovery();
  if(count){snprintf(appearance,sizeof(appearance),"%s (%d)",labels[4],count);labels[4]=appearance;}
  char account[128];if(sync_config_discovery()+dlink_discovery()){snprintf(account,sizeof(account),"%s (%d)",labels[0],sync_config_discovery()+dlink_discovery());labels[0]=account;}
  igSetNextItemWidth(-1);if(igCombo_Str_arr("##profile_settings_section",&profile_settings_page,labels,10,10))profile_settings_clicked=profile_settings_page;
  for(int i=0;i<10;i++)tour_target(profile_settings_group[i]);igSpacing();
 }
 ui_social_begin_child("##profile_settings_content",(ImVec2){0,0},0,0);
 tour_target_window("ms.content");
 if(portrait){
  const char* menu="##profile_settings_sections";
  ImVec2 padding=igGetStyle()->FramePadding;
  float height=fmaxf(6,padding.y);
  height=(igGetFontSize()+2*height)*ui_social_button_scale();
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){padding.x,(height-igGetFontSize())*.5f});
  if(igArrowButton("##profile_settings_menu",ImGuiDir_Right))igOpenPopup_Str(menu,0);
  igPopStyleVar(1);
  for(int i=0;i<10;i++)tour_target(profile_settings_group[i]);
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  ImGuiViewport* vp=igGetMainViewport();
  igSetNextWindowPos((ImVec2){lo.x,hi.y+4},ImGuiCond_Always,(ImVec2){0,0});
  igSetNextWindowSize((ImVec2){fminf(room.x-16,nav_width),0},ImGuiCond_Always);
  igSetNextWindowSizeConstraints((ImVec2){1,1},(ImVec2){FLT_MAX,fmaxf(40,vp->WorkPos.y+vp->WorkSize.y-hi.y-12)},NULL,NULL);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding(igGetStyle()->WindowPadding));
  if(igBeginPopup(menu,ImGuiWindowFlags_NoMove)){
   profile_settings_choices(d);
   if(profile_settings_clicked>=0)igCloseCurrentPopup();
   igEndPopup();
  }
  igPopStyleVar(1);
  igSameLine(0,10);igAlignTextToFramePadding();
 }
 {int page=profile_settings_page<0||profile_settings_page>9?0:profile_settings_page;char key[24];snprintf(key,sizeof(key),"sub_ms%d",page);
  tour_offer_sub(key,&profile_settings_tours[page],1,profile_settings_clicked==page,false);profile_settings_clicked=-1;}
 igTextColored((ImVec4){.43f,.85f,.8f,1},"%s",LocalizeText(profile_settings_keys[profile_settings_page]));igSpacing();
}
// The Rewards tabs (Points, Quests, Store, Inventory, VIP), drawn in the full-screen Rewards Center (rewards_center.inc).
static void rewards_center_tabs(const social_snapshot* d){
          // Points are earned by inviting players; rewards are what they buy.
          if(igBeginTabBar("reward_sections",0)){
            bool points_tab=rewards_tab(0xe93b,"TEXT_REWARDS_POINTS",REWARDS_TAB_POINTS,NULL);tab_bubble(claimable_quests(d));
            if(points_tab){
              char total[96],have[24],earned[24];snprintf(total,sizeof(total),LocalizeText("TEXT_REWARDS_BALANCE_TEXT"),points_text(d->self_points,have,sizeof(have)),points_text(d->self_points_earned,earned,sizeof(earned)));centered_heading(total,(ImVec4){.4f,.85f,1,1});
              igSeparatorText(LocalizeText("TEXT_REFERRAL_CODE"));
              ImVec2 room;igGetContentRegionAvail(&room);
              if(d->self_referral[0]){
                // The code, large enough to read out, and a button to copy it.
                ImVec2 size;igPushFont(igGetFont(),igGetFontSize()*1.5f);igCalcTextSize(&size,d->self_referral,NULL,false,-1);igPopFont();float width=size.x+12+action_width(LocalizeText("TEXT_COPY_MESSAGE"));
                igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));igPushFont(igGetFont(),igGetFontSize()*1.5f);igTextColored((ImVec4){1,.85f,.35f,1},"%s",d->self_referral);igPopFont();
                igSameLine(0,12);if(igButton(LocalizeLabel("TEXT_COPY_MESSAGE"),(ImVec2){0,0})){igSetClipboardText(d->self_referral);show_toast(LocalizeText("TEXT_REFERRAL_COPIED"),false);}
              }else{
                igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_REFERRAL_MAKE")))*.5f));
                if(igButton(LocalizeLabel("TEXT_REFERRAL_MAKE"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_MAKE_REFERRAL});
              }
              centered_heading(LocalizeText(d->email_enabled?"TEXT_REFERRAL_HINT_VERIFIED":"TEXT_REFERRAL_HINT"),(ImVec4){.55f,.6f,.66f,1});
              igSeparatorText(LocalizeText("TEXT_QUESTS"));
              // The invite quests as compact tiles (gifts_ui.inc), each with its tier's medal: so many invited members for so many points, done once.
              {quest_tile_info tiles[4];
                for(int q=0;q<4;q++){
                  int need=quests[q][0],have=d->self_invites<need?d->self_invites:need;bool done=d->self_invites>=need,claimed=(d->self_quests&(1<<q))!=0;
                  quest_tile_info* t=&tiles[q];memset(t,0,sizeof(*t));t->tier=q;t->slot=300+q;
                  snprintf(t->text,sizeof(t->text),LocalizeText(need==1?"TEXT_QUEST_INVITE_ONE":"TEXT_QUEST_INVITE"),need);snprintf(t->reward,sizeof(t->reward),LocalizeText("TEXT_QUEST_REWARD"),quests[q][1]);
                  snprintf(t->progress,sizeof(t->progress),"%d / %d",have,need);
                  t->share=need>0?(float)have/(float)need:0;t->done=claimed;t->claim=done&&!claimed?101+q:0;
                  t->bar=done?(ImVec4){.3f,.8f,.4f,1}:event_progress_color(have,need);
                }
                quest_grid(d,tiles,4);}
              {char invited[96];snprintf(invited,sizeof(invited),LocalizeText("TEXT_REWARDS_INVITED"),d->self_invites);centered_heading(invited,(ImVec4){.55f,.6f,.66f,1});}
              igEndTabItem();
            }
            // Daily, weekly and milestone quests (gifts_ui.inc).
            if(rewards_tab(0xe9b8,"TEXT_REWARDS_QUESTS",REWARDS_TAB_QUESTS,quests_tab_new_key())){rewards_quests_tab(d);igEndTabItem();}
            // The store: VIP for 7 days, 30 days or for good, bought into the inventory.
            // Its sections in a sidebar (store_ui.inc). The tab's bubble leads to the first later addition not seen yet.
            const char* store_key=!ui_settings_seen("REWARDS_STORE_VIP_TIMED")?"REWARDS_STORE_VIP_TIMED":!ui_settings_seen("TAG_SLOTS")?"TAG_SLOTS":!ui_settings_seen("STORE_CHESTS")?"STORE_CHESTS":chest_reset_kind(d)?CHEST_RESET_KEY:store_top_up_key(d);
            bool store_tab=rewards_tab(0xe93a,"TEXT_REWARDS_LIST",REWARDS_TAB_STORE,store_key);
            // Top Up lives in the store's sidebar now (2026-12-07): its ready milestones count on this tab.
            if(!store_key)tab_bubble((d->decoration_count&&!ui_settings_seen("PROFILE_DECORATION"))+top_up_claimable(d));
            if(store_tab){chest_notice_check();rewards_store_tab(d);igEndTabItem();}
            if(rewards_tab(0xe95c,"TEXT_REWARDS_INVENTORY",REWARDS_TAB_INVENTORY,inventory_muted()?NULL:!ui_settings_seen("REWARDS_INVENTORY_TAB")?"REWARDS_INVENTORY_TAB":store_chests_held(d,0)&&!ui_settings_seen("INVENTORY_CHESTS")?"INVENTORY_CHESTS":"INVENTORY_RECYCLE")){chest_notice_check();rewards_inventory_tab(d);igEndTabItem();}
            // VIP: the Upgrade card of VIP levels (a later addition: its own bubble), a count when the daily reward waits.
            {bool vip_tab=rewards_tab(0xe919,"TEXT_REWARDS_VIP",REWARDS_TAB_VIP,!ui_settings_seen("REWARDS_VIP_TAB")?"REWARDS_VIP_TAB":d->wallet.vip_level.known&&!ui_settings_seen("VIP_LEVELS")?"VIP_LEVELS":d->wallet.vip_level.pass_price[1]?"VIP_STORE_PASS":NULL);
              if(ui_settings_seen("VIP_LEVELS")&&d->wallet.vip_level.daily_ready)tab_bubble(1);
              if(vip_tab){rewards_vip_tab(d);igEndTabItem();}}
            igEndTabBar();
          }
          chest_share_popup(d);chest_reset_popup(d);chest_winners_popup(d);chest_notice_popup();
}
static void draw_clan_activation_popup(void){
    if(activate_clan_confirmation){igOpenPopup_Str("##activate_clan_confirmation",0);activate_clan_confirmation=false;activate_clan_confirm_open=true;}
    igSetNextWindowSize((ImVec2){440,0},ImGuiCond_Appearing);
    if(igBeginPopupModal("##activate_clan_confirmation",NULL,ImGuiWindowFlags_AlwaysAutoResize)){bool turning_off=!activate_clan_target;centered_heading(LocalizeText(turning_off?"TEXT_ACTIVE_CLAN_DISABLE_CONFIRM":"TEXT_ACTIVE_CLAN_CONFIRM"),(ImVec4){.9f,.94f,1,1});centered_heading("\uea0c",(ImVec4){1,.65f,.25f,1});centered_verification_text(LocalizeText(turning_off?"TEXT_ACTIVE_CLAN_DISABLE_NOTE":"SERVER_ACTIVE_CLAN_COOLDOWN"),(ImVec4){1,.65f,.25f,1});ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(LocalizeText("TEXT_CONFIRM_692AFE64"))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));if(igButton(LocalizeLabel("TEXT_CONFIRM_692AFE64"),(ImVec2){0,0})){if(run((social_command){.action=SOCIAL_SET_ACTIVE_TEAM,.team_id=activate_clan_target})){activate_clan_confirm_open=false;igCloseCurrentPopup();}}igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0})){activate_clan_confirm_open=false;igCloseCurrentPopup();}igEndPopup();}
}
static void draw_my_profile(tenv* env) {
  if(!my_profile_open)return;ImGuiStyle profile_style=social_modern_begin();const social_snapshot* d=social_service_get(&service);
  const social_profile* p=social_get_profile(d,d->self_id);
  if(begin_auxiliary(LocalizeLabel("TEXT_MY_PROFILE_991BFA01"),&my_profile_open)) {
    if(!p)igTextDisabled("%s",LocalizeText("TEXT_PROFILE_UNAVAILABLE_B0762FB0"));
    else {
      profile_accent_background(p);profile_banner_strip(p);
      ImVec2 header_pos,header_room;igGetCursorScreenPos(&header_pos);igGetContentRegionAvail(&header_room);
      float scale=ui_social_button_scale(),side=igGetFrameHeight();
      if(scale>1)side=fminf(side*scale,fmaxf(side,(header_room.x-24)/5));
      profile_header(d,p);igGetCursorScreenPos(&header_pos);igDummy((ImVec2){0,side+4});profile_settings_button(&env->usr->usrs,header_pos,header_room.x,side);
      igTextDisabled(LocalizeText("TEXT_BACKEND_USER_ID_COMMUNITY_ROLE_60819955"),p->id,p->community_role>=3?LocalizeText("TEXT_DEVELOPER"):p->community_role==2?LocalizeText("TEXT_ADMIN_C1C224B0"):p->community_role==1?LocalizeText("TEXT_MODERATOR_6748EC8B"):LocalizeText("TEXT_PLAYER_64AEE8C6"));
      {
        if(!my_profile_settings) {
          profile_details(d,p);
          draw_profile_achievements(d,p);
          draw_clan_badges(p->id);
        }
        else {
          profile_settings_navigation(d);
profile_card_begin_sized("##settings_section",profile_settings_page==7||profile_settings_page==4);
if(profile_settings_page==0){
draw_email_settings(d,p);
}
else if(profile_settings_page==1){
draw_social_media_settings(d,p);
social_service_want(&service,SOCIAL_WANT_RESERVED);claim_settings(d);
identifiers_settings(d);
}
else if(profile_settings_page==2){
igSeparatorText(LocalizeText("TEXT_LANGUAGE"));
          const char* current=localization_active_code();
          for(size_t i=0;i<localization_language_count();i++){const language_info* info=localization_language(i);if(!strcmp(current,info->code)){current=info->name;break;}}
          const char* language_label=LocalizeText("TEXT_CURRENT_LANGUAGE_LABEL");ImVec2 language_room,language_size;igGetContentRegionAvail(&language_room);igCalcTextSize(&language_size,language_label,NULL,false,-1);
          float language_width=language_size.x+8+action_width(current);if(language_room.x>language_width)igSetCursorPosX(igGetCursorPosX()+(language_room.x-language_width)*.5f);
          igAlignTextToFramePadding();igTextUnformatted(language_label,NULL);igSameLine(0,8);
          char language_button[160];snprintf(language_button,sizeof(language_button),"%s###current_language",current);
          if(igButton(language_button,(ImVec2){0,0}))igOpenPopup_Str("##language_picker",0);
          if(igBeginPopup("##language_picker",0)) {
            bool failed=false;
            if(igSelectable_Bool(LocalizeLabel("TEXT_AUTOMATIC_REGION"),!strcmp(localization_preference(),"auto"),0,(ImVec2){0,0}))failed=!localization_select("auto");
            for(size_t i=0;i<localization_language_count();i++) {
              const language_info* info=localization_language(i);igPushID_Int((int)i);
              if(igSelectable_Bool(info->name,!strcmp(localization_preference(),info->code),0,(ImVec2){0,0}))failed=!localization_select(info->code);
              igPopID();
            }
            if(failed)show_toast(LocalizeText("TEXT_LANGUAGE_SAVE_FAILED"),true);
            igEndPopup();
          }
         // igTextWrapped("%s",LocalizeText("TEXT_LANGUAGE_HELP"));
          // Under the language: the region, whose global chat and players this account sees.
          {int region=0;igPushID_Str("profile_region");if(region_setting(region_of_self(d),&region,"TEXT_REGION_UNSET"))run((social_command){.action=SOCIAL_SET_REGION,.value=region});igPopID();}
          igTextWrapped("%s",LocalizeText("TEXT_REGION_APPROVAL_HINT"));
          for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_REGION_REQUEST&&d->requests[i].actor_id==d->self_id){int wanted=d->requests[i].feature;if(wanted>=0&&wanted<SOCIAL_REGIONS)igTextColored((ImVec4){1,.72f,.3f,1},"%s: %s",LocalizeText("TEXT_REGION_REQUEST_PENDING"),LocalizeText(region_names[wanted]));}
          

          if(igCheckbox(LocalizeLabel("TEXT_GLOBAL_ONLINE_INDICATORS"),&env->usr->usrs.global_online_indicators))save_user_settings(&env->usr->usrs);

          if(igCheckbox(LocalizeLabel("TEXT_SHOW_CHAT_COUNTRY_FLAGS"),&env->usr->usrs.chat_country_flags))save_user_settings(&env->usr->usrs);
          // Chat effects (chat_effects_ui.inc), a later addition: one New bubble for both, until it is clicked.
          {bool changed=igCheckbox(LocalizeLabel("TEXT_CHAT_EFFECTS"),&env->usr->usrs.chat_effects);
           if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CHAT_EFFECTS_TIP"));
           if(!ui_settings_seen("TEXT_CHAT_EFFECTS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"TEXT_CHAT_EFFECTS");}
           if(changed){ui_settings_mark_seen("TEXT_CHAT_EFFECTS");save_user_settings(&env->usr->usrs);}
           igIndent(igGetFrameHeight());igBeginDisabled(!env->usr->usrs.chat_effects);
           if(igCheckbox(LocalizeLabel("TEXT_CHAT_EFFECTS_REDUCE"),&env->usr->usrs.chat_effects_reduce)){ui_settings_mark_seen("TEXT_CHAT_EFFECTS");save_user_settings(&env->usr->usrs);}
           if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CHAT_EFFECTS_REDUCE_TIP"));
           igEndDisabled();igUnindent(igGetFrameHeight());}
          // Chat censoring (chat_censor_ui.inc), a later addition: its own New bubble until it is clicked.
          {bool changed=igCheckbox(LocalizeLabel("TEXT_CHAT_CENSOR"),&env->usr->usrs.chat_censor);
           if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CHAT_CENSOR_TIP"));
           if(!ui_settings_seen("TEXT_CHAT_CENSOR")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"TEXT_CHAT_CENSOR");}
           if(changed){ui_settings_mark_seen("TEXT_CHAT_CENSOR");save_user_settings(&env->usr->usrs);}}
          // Reward animations (reward_fx.inc), a later addition: its own New bubble until it is clicked.
          {bool changed=igCheckbox(LocalizeLabel("TEXT_REWARD_ANIMATIONS"),&env->usr->usrs.reward_fx);
           if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_REWARD_ANIMATIONS_TIP"));
           if(!ui_settings_seen("TEXT_REWARD_ANIMATIONS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"TEXT_REWARD_ANIMATIONS");}
           if(changed){ui_settings_mark_seen("TEXT_REWARD_ANIMATIONS");save_user_settings(&env->usr->usrs);}}

}
else if(profile_settings_page==3){
igSeparatorText(LocalizeText("TEXT_PRIVACY_54A57C31"));
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CHOOSE_WHAT_OTHER_PLAYERS_CAN_SEE_YOU_CAN_ALWAYS_SEE_Y_9FADBC92"));
          const char* labels[]={LocalizeLabel("TEXT_SHOW_ONLINE_STATUS_7F94FC60"),LocalizeLabel("TEXT_SHOW_SERVER_32EFF24B"),LocalizeLabel("TEXT_SHOW_CURRENT_SCORE_CA7A5210"),LocalizeLabel("TEXT_SHOW_CURRENT_KILLS_F7AE089D"),LocalizeLabel("TEXT_SHOW_LIFETIME_STATISTICS_A62445B8"),LocalizeLabel("TEXT_SHOW_CLAN_MEMBERSHIPS_2ADE757A"),LocalizeLabel("TEXT_SHOW_SESSION_TIME_D5F59216")};
          igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){8,4});
          ImVec2 privacy_room;igGetContentRegionAvail(&privacy_room);
          if(igBeginTable("profile_privacy_controls",privacy_room.x>=600?2:1,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)) {
          for(int i=0;i<7;i++) {
            igTableNextColumn();
            const char* hints[]={"TEXT_PRIVACY_ONLINE_HINT","TEXT_PRIVACY_SERVER_HINT","TEXT_PRIVACY_SCORE_HINT","TEXT_PRIVACY_KILLS_HINT","TEXT_PRIVACY_STATS_HINT","TEXT_PRIVACY_CLANS_HINT","TEXT_PRIVACY_SESSION_HINT"};
            bool visible=!(p->hidden_fields&(1u<<i));
            if(privacy_checkbox(labels[i],&visible,LocalizeText(hints[i]))) {
              unsigned hidden=visible?p->hidden_fields&~(1u<<i):p->hidden_fields|(1u<<i);
              run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)hidden});
            }
            if(i==profile_path_lit&&igGetTime()<profile_path_lit_until){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);float pulse=.55f+.45f*sinf((float)igGetTime()*6);
              ImDrawList_AddRect(igGetWindowDrawList(),(ImVec2){lo.x-4,lo.y-3},(ImVec2){hi.x+4,hi.y+3},igColorConvertFloat4ToU32((ImVec4){.38f,.72f,1,pulse}),5,0,2);
              if(profile_path_lit_until-igGetTime()>2.9)igSetScrollHereY(.5f);}
          }
          bool milestones=p->share_milestones;
          igTableNextColumn();
          
          if(privacy_checkbox(LocalizeLabel("TEXT_PRIVACY_MILESTONES"),&milestones,LocalizeText("TEXT_SHARE_MILESTONES_PROFILE_IDENTITY_D635B0D5")))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(milestones?p->hidden_fields|256:p->hidden_fields&~256u)});
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SHARE_MILESTONES_PROFILE_IDENTITY_D635B0D5"));
          igEndTable();
          }
          bool share_ach=(p->hidden_fields&SOCIAL_SHARE_ACHIEVEMENTS)!=0;if(privacy_checkbox(LocalizeLabel("TEXT_SHARE_ACHIEVEMENTS"),&share_ach,LocalizeText("TEXT_SHARE_ACHIEVEMENTS_HINT")))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(share_ach?p->hidden_fields|SOCIAL_SHARE_ACHIEVEMENTS:p->hidden_fields&~SOCIAL_SHARE_ACHIEVEMENTS)});
          bool clan_display=(p->hidden_fields&SOCIAL_USE_CLAN_GAME_NAME)==0;
          if(igCheckbox(LocalizeLabel("TEXT_USE_DISPLAY_NAME"),&clan_display))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(clan_display?p->hidden_fields&~SOCIAL_USE_CLAN_GAME_NAME:p->hidden_fields|SOCIAL_USE_CLAN_GAME_NAME)});
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_USE_DISPLAY_NAME_HINT"));
          bool enforce_display=(p->hidden_fields&SOCIAL_ENFORCE_DISPLAY_NAME)!=0;
          if(igCheckbox(LocalizeLabel("TEXT_ENFORCE_DISPLAY_NAME"),&enforce_display))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(enforce_display?p->hidden_fields|SOCIAL_ENFORCE_DISPLAY_NAME:p->hidden_fields&~SOCIAL_ENFORCE_DISPLAY_NAME)});
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_ENFORCE_DISPLAY_NAME_HINT"));
          // DM Permissions: a button that opens the choice of who may write to you privately.
          {const char* summary=LocalizeText(p->dm==SOCIAL_DM_EVERYONE?"TEXT_DM_EVERYONE":p->dm==SOCIAL_DM_NOBODY?"TEXT_DM_NOBODY":p->dm==(SOCIAL_DM_FRIENDS|SOCIAL_DM_CLAN)?"TEXT_DM_FRIENDS_AND_CLAN":p->dm==SOCIAL_DM_FRIENDS?"TEXT_DM_FRIENDS":"TEXT_DM_CLAN");
            char button[200];snprintf(button,sizeof(button),"%s: %s###dm_permissions",LocalizeText("TEXT_DM_PERMISSIONS"),summary);
            if(igButton(button,(ImVec2){0,0}))igOpenPopup_Str("##dm_permissions_menu",0);
            if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DM_PERMISSIONS_HINT"));
            if(igBeginPopup("##dm_permissions_menu",0)) {
              igTextDisabled("%s",LocalizeText("TEXT_DM_PERMISSIONS_WHO"));igSeparator();
              // Everyone and No one each stand alone; Friends and Clan Members go together. With nothing ticked, no one may.
              // What was just ticked shows at once and stands until the server's answer has come round (a second
              // or so): the boxes would otherwise jump back to the old choice and forth again, and a second
              // click in that moment would be worked out from the wrong one.
              static int dm_chosen=-1;static double dm_chosen_until;
              if(dm_chosen>=0&&(p->dm==dm_chosen||igGetTime()>dm_chosen_until))dm_chosen=-1;
              int value=dm_chosen>=0?dm_chosen:p->dm,next=value;bool everyone=value==SOCIAL_DM_EVERYONE,friends=!everyone&&(value&SOCIAL_DM_FRIENDS),clan=!everyone&&(value&SOCIAL_DM_CLAN),nobody=value==SOCIAL_DM_NOBODY;
              if(igCheckbox(LocalizeLabel("TEXT_DM_EVERYONE"),&everyone))next=everyone?SOCIAL_DM_EVERYONE:SOCIAL_DM_NOBODY;
              if(igCheckbox(LocalizeLabel("TEXT_DM_FRIENDS"),&friends)){next=(friends?SOCIAL_DM_FRIENDS:0)|(clan?SOCIAL_DM_CLAN:0);if(!next)next=SOCIAL_DM_NOBODY;}
              if(igCheckbox(LocalizeLabel("TEXT_DM_CLAN"),&clan)){next=(friends?SOCIAL_DM_FRIENDS:0)|(clan?SOCIAL_DM_CLAN:0);if(!next)next=SOCIAL_DM_NOBODY;}
              if(igCheckbox(LocalizeLabel("TEXT_DM_NOBODY"),&nobody))next=nobody?SOCIAL_DM_NOBODY:SOCIAL_DM_EVERYONE;
              if(next!=value&&run((social_command){.action=SOCIAL_SET_DM_PERMISSIONS,.value=next})){dm_chosen=next;dm_chosen_until=igGetTime()+5;}
              igEndPopup();
            }}
          bool disable_play=(p->hidden_fields&SOCIAL_DISABLE_PLAY_TOGETHER)!=0;if(privacy_checkbox(LocalizeLabel("TEXT_DISABLE_PLAY_TOGETHER"),&disable_play,LocalizeText("TEXT_DISABLE_PLAY_TOGETHER_HINT")))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(disable_play?p->hidden_fields|SOCIAL_DISABLE_PLAY_TOGETHER:p->hidden_fields&~SOCIAL_DISABLE_PLAY_TOGETHER)});
          bool hide_country=(p->hidden_fields&SOCIAL_HIDE_COUNTRY)!=0;if(privacy_checkbox(LocalizeLabel("TEXT_HIDE_COUNTRY"),&hide_country,LocalizeText("TEXT_HIDE_COUNTRY_HINT")))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(hide_country?p->hidden_fields|SOCIAL_HIDE_COUNTRY:p->hidden_fields&~SOCIAL_HIDE_COUNTRY)});
          // Show what content I like: off, and the owners of what this player likes are told "Someone" liked it.
          bool show_likes=!(p->hidden_fields&SOCIAL_HIDE_LIKES);if(privacy_checkbox(LocalizeLabel("TEXT_PRIVACY_SHOW_LIKES"),&show_likes,LocalizeText("TEXT_PRIVACY_SHOW_LIKES_HINT")))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(show_likes?p->hidden_fields&~(unsigned)SOCIAL_HIDE_LIKES:p->hidden_fields|SOCIAL_HIDE_LIKES)});
          // Show my Global messages on Discord (the chat bridge, backend chat_bridge.go), a later addition: off sets
          // SOCIAL_HIDE_BRIDGE; its own New bubble until it is clicked.
          {bool show_bridge=!(p->hidden_fields&SOCIAL_HIDE_BRIDGE);bool changed=privacy_checkbox(LocalizeLabel("TEXT_PRIVACY_DISCORD_BRIDGE"),&show_bridge,LocalizeText("TEXT_PRIVACY_DISCORD_BRIDGE_HINT"));
           if(!ui_settings_seen("TEXT_PRIVACY_DISCORD_BRIDGE")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"TEXT_PRIVACY_DISCORD_BRIDGE");}
           if(changed){ui_settings_mark_seen("TEXT_PRIVACY_DISCORD_BRIDGE");run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(show_bridge?p->hidden_fields&~(unsigned)SOCIAL_HIDE_BRIDGE:p->hidden_fields|SOCIAL_HIDE_BRIDGE)});}}
          // Hide my game client (backend game_client.go), a later addition with its own New bubble. Admins still see it.
          {bool hide_client=(p->hidden_fields&SOCIAL_HIDE_GAME_CLIENT)!=0;bool changed=privacy_checkbox(LocalizeLabel("TEXT_PRIVACY_HIDE_GAME_CLIENT"),&hide_client,LocalizeText("TEXT_PRIVACY_HIDE_GAME_CLIENT_HINT"));
           if(!ui_settings_seen("TEXT_PRIVACY_HIDE_GAME_CLIENT")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"TEXT_PRIVACY_HIDE_GAME_CLIENT");}
           if(changed){ui_settings_mark_seen("TEXT_PRIVACY_HIDE_GAME_CLIENT");run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(hide_client?p->hidden_fields|SOCIAL_HIDE_GAME_CLIENT:p->hidden_fields&~(unsigned)SOCIAL_HIDE_GAME_CLIENT)});}}
          // Show me in public winner lists and leaderboards (Recent Winners, backend chest_extras.go): off sets SOCIAL_HIDE_WINNER.
          {bool show_wins=!(p->hidden_fields&SOCIAL_HIDE_WINNER);bool changed=privacy_checkbox(LocalizeLabel("TEXT_PRIVACY_SHOW_WINNERS"),&show_wins,LocalizeText("TEXT_PRIVACY_SHOW_WINNERS_HINT"));
           if(!ui_settings_seen("TEXT_PRIVACY_SHOW_WINNERS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"TEXT_PRIVACY_SHOW_WINNERS");}
           if(changed){ui_settings_mark_seen("TEXT_PRIVACY_SHOW_WINNERS");run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(show_wins?p->hidden_fields&~(unsigned)SOCIAL_HIDE_WINNER:p->hidden_fields|SOCIAL_HIDE_WINNER)});}}
          // Hide my clan badges (clan achievements, backend clan_achievements.go): on sets SOCIAL_HIDE_CLAN_BADGES.
          // DEV WIP: developers only for now.
          if(ui_social_is_developer()){bool hide_badges=(p->hidden_fields&SOCIAL_HIDE_CLAN_BADGES)!=0;bool changed=privacy_checkbox(LocalizeLabel("WEB_PRIVACY_HIDE_CLAN_BADGES"),&hide_badges,LocalizeText("WEB_PRIVACY_HIDE_CLAN_BADGES_HINT"));
           if(!ui_settings_seen("WEB_PRIVACY_HIDE_CLAN_BADGES")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"WEB_PRIVACY_HIDE_CLAN_BADGES");}
           if(changed){ui_settings_mark_seen("WEB_PRIVACY_HIDE_CLAN_BADGES");run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(hide_badges?p->hidden_fields|SOCIAL_HIDE_CLAN_BADGES:p->hidden_fields&~(unsigned)SOCIAL_HIDE_CLAN_BADGES)});}}
          // Kept with the Twitch link rather than in hidden_fields; it has nothing to hide until a channel is linked.
          bool hide_streams=d->self_twitch_hidden;igBeginDisabled(!d->self_twitch[0]&&!d->self_youtube[0]);if(privacy_checkbox(LocalizeLabel("TEXT_HIDE_MY_STREAMS"),&hide_streams,LocalizeText("TEXT_HIDE_MY_STREAMS_HINT")))run((social_command){.action=SOCIAL_LINK_TWITCH,.value=hide_streams?4:5});igEndDisabled();
          bool show_server=d->self_twitch_server;igBeginDisabled(!d->self_twitch[0]&&!d->self_youtube[0]);if(privacy_checkbox(LocalizeLabel("TEXT_TWITCH_SHOW_SERVER"),&show_server,LocalizeText("TEXT_TWITCH_SHOW_SERVER_HINT")))run((social_command){.action=SOCIAL_LINK_TWITCH,.value=show_server?3:2});igEndDisabled();
          bool streamer=(p->hidden_fields&SOCIAL_STREAMER_MODE)!=0;
          
          if(privacy_checkbox(LocalizeLabel("TEXT_STREAMER_MODE"),&streamer,LocalizeText("TEXT_STREAMER_HINT")))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(streamer?p->hidden_fields|SOCIAL_STREAMER_MODE:p->hidden_fields&~SOCIAL_STREAMER_MODE)});
          if(p->community_role>0){bool status=(p->hidden_fields&SOCIAL_SHOW_ADMIN_STATUS)!=0;if(privacy_checkbox(LocalizeLabel("TEXT_SHOW_ADMIN_STATUS"),&status,LocalizeText("TEXT_COMMUNITY_MODERATOR_BADGE")))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(status?p->hidden_fields|SOCIAL_SHOW_ADMIN_STATUS:p->hidden_fields&~SOCIAL_SHOW_ADMIN_STATUS)});}
          // Temporary, admins only: lifts waiting periods and count limits while features are tried out.
          if(p->community_role>=2){bool testing=d->self_testing;if(privacy_checkbox(LocalizeLabel("TEXT_TESTING_MODE"),&testing,LocalizeText("TEXT_TESTING_MODE_HINT")))run((social_command){.action=SOCIAL_SET_TESTING_MODE,.value=testing?1:0});}
          igPopStyleVar(1);
          
        
}
else if(profile_settings_page==4){
          // The page scrolls above a footer that always shows (Apply / Cancel for the decorations draft).
          {ImVec2 room;igGetContentRegionAvail(&room);ui_social_begin_child("##appearance_scroll",(ImVec2){0,fmaxf(80,room.y-appearance_footer_height())},0,0);}
          // A VIP member's animated profile picture: an uploaded GIF, shown in place of the still picture
          // wherever the avatar is. Without VIP a GIF is kept as its first frame.
          {igDummy((ImVec2){0,4});igSeparator();igDummy((ImVec2){0,4});
            ImVec2 at;igGetCursorScreenPos(&at);float side=igGetFrameHeight()*1.6f;igDummy((ImVec2){side,side});draw_avatar(d,p,(ImVec2){at.x+side*.5f,at.y+side*.5f},side*.5f);
            igSameLine(0,10);igBeginGroup();
            igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_AVATAR_GIF"),NULL);igSameLine(0,6);{ImVec2 gem;igGetCursorScreenPos(&gem);float gem_side=igGetFontSize();igDummy((ImVec2){gem_side,gem_side});ui_social_vip_icon(gem.x,gem.y+igGetStyle()->FramePadding.y,gem_side,1);}
            igSameLine(0,10);
            bool developer=ui_social_is_developer();
            if(igButton(LocalizeLabel(developer?"TEXT_SNAKEATAR":"TEXT_AVATAR_GIF_UPLOAD"),(ImVec2){0,0}))choose_profile_picture();
            if(!developer&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText(p->vip?"TEXT_AVATAR_GIF_PICK":"TEXT_AVATAR_GIF_FROZEN"));
            if(snakeatar_discovery()){
              igSameLine(0,6);ImVec2 bubble;igGetCursorScreenPos(&bubble);
              float width=ui_settings_new_bubble_for(bubble.x,bubble.y,igGetFrameHeight(),"PROFILE_SNAKEATAR");
              igDummy((ImVec2){width,igGetFrameHeight()});
            }
            if(p->avatar_gif[0]){igSameLine(0,6);if(colored_action(LocalizeLabel("TEXT_AVATAR_GIF_REMOVE"),false))run((social_command){.action=SOCIAL_SET_AVATAR_GIF,.text=""});}
            igTextDisabled("%s",LocalizeText(p->vip?"TEXT_AVATAR_GIF_HINT":"TEXT_AVATAR_GIF_FROZEN"));
            igEndGroup();}
          appearance_decorations(d);
          // The profile banner (banner_editor.inc), a verified player's (a VIP member's may move): clicked, a picture
          // (or a VIP member's GIF) for the banner editor; the swatch in its corner makes it one colour, the bin takes it away.
          {igDummy((ImVec2){0,4});igSeparator();igDummy((ImVec2){0,4});
            igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_PROFILE_BANNER"),NULL);igSameLine(0,6);{ImVec2 gem;igGetCursorScreenPos(&gem);float gem_side=igGetFontSize();igDummy((ImVec2){gem_side,gem_side});ui_social_vip_icon(gem.x,gem.y+igGetStyle()->FramePadding.y,gem_side,1);}
            if(self_verified(d)){ImVec2 room,pos;igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);float h=fminf(120,room.x/4);
              igSetNextItemAllowOverlap();if(igInvisibleButton("##profile_banner",(ImVec2){room.x,h},0))banner_edit_choose_for(0,true);
              bool hovered=igIsItemHovered(0);if(hovered)igSetTooltip("%s",LocalizeText(p->vip?"TEXT_PROFILE_BANNER_TOOLTIP":"TEXT_PROFILE_BANNER_TOOLTIP_STILL"));
              if(!(p->banner[0]||p->banner_gif[0])||!profile_banner_draw(p,pos,(ImVec2){pos.x+room.x,pos.y+h}))ImDrawList_AddRectFilled(igGetWindowDrawList(),pos,(ImVec2){pos.x+room.x,pos.y+h},0xff353b45,5,0);
              upload_hint(pos,(ImVec2){room.x,h},hovered,true);
              banner_corner_controls(SOCIAL_SET_PROFILE_BANNER,0,p->banner_color,p->banner_use_color,p->banner[0]!=0,p->has_avatar?p->avatar:NULL,pos,room.x);
              banner_editor_popup();}
            else igTextDisabled("%s",LocalizeText("TEXT_PROFILE_BANNER_VERIFIED_ONLY"));}
          profile_accent_settings(d,p);
          if(igCheckbox(LocalizeLabel("TEXT_ENHANCED_VISUALS"),&env->usr->usrs.enhanced_visuals))save_user_settings(&env->usr->usrs);
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_ENHANCED_VISUALS_HINT"));
          if(igCheckbox(LocalizeLabel("TEXT_HIDE_BADGES"),&env->usr->usrs.hide_badges))save_user_settings(&env->usr->usrs);
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_HIDE_BADGES_HINT"));
          if(igCheckbox(LocalizeLabel("TEXT_SNAKE_PREVIEW_EYES"),&env->usr->usrs.preview_eyes))save_user_settings(&env->usr->usrs);
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(
#ifdef __ANDROID__
            "TEXT_SNAKE_PREVIEW_EYES_MOBILE_HINT"
#else
            "TEXT_SNAKE_PREVIEW_EYES_HINT"
#endif
          ));
          
          
        
          igEndChild();appearance_footer(d);
}
else if(profile_settings_page==5){

          centered_heading(LocalizeText("TEXT_IMPORTANT_NOTIFICATIONS_ALWAYS_ON"),(ImVec4){1,.65f,.25f,1});
          const char* labels[]={"TEXT_NOTIFY_PRIVATE","TEXT_NOTIFY_GLOBAL","TEXT_NOTIFY_CLAN","TEXT_NOTIFY_FRIENDS","TEXT_NOTIFY_INVITES","TEXT_NOTIFY_APPLICATIONS","TEXT_NOTIFY_RANKINGS","TEXT_NOTIFY_ACHIEVEMENTS","TEXT_NOTIFY_MENTIONS"};int bits[]={0,1,2,3,4,5,6,7,9};
          ImVec2 notify_room;igGetContentRegionAvail(&notify_room);
          if(igBeginTable("notification_preferences",notify_room.x>=500?2:1,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){for(int i=0;i<9;i++){igTableNextColumn();bool enabled=notification_enabled(d,bits[i]);if(igCheckbox(LocalizeLabel(labels[i]),&enabled)){unsigned flag=1u<<(11+bits[i]);run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(enabled?p->hidden_fields&~flag:p->hidden_fields|flag)});}}igEndTable();}
          
        
bool chat_sound=!env->usr->usrs.chat_sound_muted;if(igCheckbox(LocalizeLabel("TEXT_CHAT_SOUND"),&chat_sound)){env->usr->usrs.chat_sound_muted=!chat_sound;save_user_settings(&env->usr->usrs);}
          if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CHAT_SOUND_HINT"));
}
else if(profile_settings_page==6){
rewards_center_entry(d);
}
else if(profile_settings_page==7){
partner_settings(d);
}
else if(profile_settings_page==8){

          bool any=false;
          for(size_t i=0;i<d->block_count;i++) {
            if(d->blocks[i].owner!=d->self_id)continue;
            social_id blocked_id=d->blocks[i].target;const social_profile* blocked=social_get_profile(d,blocked_id);if(!blocked)continue;
            any=true;igPushID_Int((int)blocked_id);
            ImVec2 card_pos,card_room,after;igGetCursorScreenPos(&card_pos);igGetContentRegionAvail(&card_room);
            float width=action_width(LocalizeText("TEXT_UNBLOCK_712DA631")),height=fmaxf(54,igGetFontSize()*2+18);
            member_controls_width=width+16;bool clicked=user_card(d,blocked,NULL);member_controls_width=0;igGetCursorScreenPos(&after);
            igSetCursorScreenPos((ImVec2){card_pos.x+card_room.x-width-8,card_pos.y+(height-igGetFrameHeight())*.5f});
            if(colored_action(LocalizeLabel("TEXT_UNBLOCK_712DA631"),false))run((social_command){.action=SOCIAL_UNBLOCK_USER,.user_id=blocked_id});
            igSetCursorScreenPos(after);igPopID();
            if(clicked)open_profile(blocked_id);
          }
          if(!any)centered_heading(LocalizeText("TEXT_BLOCKLIST_EMPTY"),(ImVec4){.65f,.7f,.75f,1});
          else igDummy((ImVec2){0,0}); // the last row ends on a SetCursorScreenPos; ImGui asserts unless an item follows
          
        
}
else if(profile_settings_page==9){

          static char redemption_code[65];
          centered_heading(LocalizeText("TEXT_CODE_REDEMPTION"),(ImVec4){.9f,.94f,1,1});info_hint(LocalizeText("TEXT_REDEMPTION_HINT"));
          ImVec2 room;igGetContentRegionAvail(&room);float width=fminf(340,room.x);
          igSetCursorPosX(igGetCursorPosX()+(room.x-width)*.5f);igSetNextItemWidth(width);
          igInputTextWithHint("##redemption_code",LocalizeText("TEXT_ENTER_REDEMPTION_CODE"),redemption_code,sizeof(redemption_code),ImGuiInputTextFlags_Password,NULL,NULL);
          igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+(room.x-action_width(LocalizeText("TEXT_REDEEM_CODE")))*.5f);
          igBeginDisabled(!redemption_code[0]);
          if(igButton(LocalizeLabel("TEXT_REDEEM_CODE"),(ImVec2){0,0})&&run((social_command){.action=SOCIAL_REDEEM_ADMIN_CODE,.code=redemption_code}))redemption_code[0]=0;
          igEndDisabled();
        
}
profile_card_end();
igEndChild(); // settings content

        }
      }
    }
    if(p)draw_verification_popup(d,p);
    draw_clan_activation_popup();
  }igEnd();social_modern_end(profile_style);
}
// Notes the player keeps on other players: stored on this computer only, by
// user id, and shown to nobody else.
#define NOTES_FILE "app/res/user/profile-notes.txt"
#define NOTE_LENGTH 400
static struct{social_id user;char text[NOTE_LENGTH+1];} profile_notes[256];static int profile_note_count=-1;
static void profile_notes_load(void){
  if(profile_note_count>=0)return;profile_note_count=0;FILE* f=fopen(NOTES_FILE,"r");if(!f)return;
  char line[NOTE_LENGTH*2+32];
  while(profile_note_count<256&&fgets(line,sizeof(line),f)){
    char* tab=strchr(line,'\t');unsigned long id=strtoul(line,NULL,10);if(!tab||!id)continue;
    // One note a line, with its line breaks written as \n.
    char* out=profile_notes[profile_note_count].text;size_t n=0;
    for(const char* c=tab+1;*c&&*c!='\n'&&*c!='\r'&&n<NOTE_LENGTH;c++){if(c[0]=='\\'&&c[1]=='n'){out[n++]='\n';c++;}else if(c[0]=='\\'&&c[1]=='\\'){out[n++]='\\';c++;}else out[n++]=*c;}
    out[n]=0;if(n)profile_notes[profile_note_count++].user=(social_id)id;
  }
  fclose(f);
}
static void profile_notes_save(void){
  FILE* f=fopen(NOTES_FILE,"w");if(!f)return;
  for(int i=0;i<profile_note_count;i++){fprintf(f,"%u\t",profile_notes[i].user);for(const char* c=profile_notes[i].text;*c;c++){if(*c=='\n')fputs("\\n",f);else if(*c=='\\')fputs("\\\\",f);else if(*c!='\r')fputc(*c,f);}fputc('\n',f);}
  fclose(f);
}
static const char* profile_note(social_id user){profile_notes_load();for(int i=0;i<profile_note_count;i++)if(profile_notes[i].user==user)return profile_notes[i].text;return NULL;}
// An empty text deletes the note.
static void profile_note_set(social_id user,const char* text){
  profile_notes_load();int slot=-1;for(int i=0;i<profile_note_count;i++)if(profile_notes[i].user==user)slot=i;
  bool empty=strspn(text," \t\r\n")==strlen(text);
  if(empty){if(slot>=0){memmove(&profile_notes[slot],&profile_notes[slot+1],(size_t)(profile_note_count-slot-1)*sizeof(profile_notes[0]));profile_note_count--;}}
  else{if(slot<0){if(profile_note_count==256)return;slot=profile_note_count++;profile_notes[slot].user=user;}snprintf(profile_notes[slot].text,sizeof(profile_notes[slot].text),"%s",text);}
  profile_notes_save();
}
// The pen in a profile's button row, and the small editor it opens.
static void profile_action_continue(float width){
  igSameLine(0,-1);ImVec2 room;igGetContentRegionAvail(&room);
  if(room.x<width)igNewLine();
}
static void profile_note_button(social_id user){
  static char draft[NOTE_LENGTH+1];float side=igGetFrameHeight();const char* note=profile_note(user);
  profile_action_continue(side);igPushID_Str("profile_note");igPushStyleVarX(ImGuiStyleVar_FramePadding,0);
  if(note)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.26f,.59f,.98f,.6f});
  bool edit=ui_social_icon_button("##profile_note_pen",0xe905,(ImVec2){side,side});
  if(note)igPopStyleColor(1);igPopStyleVar(1);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(note?"TEXT_PROFILE_NOTE_EDIT":"TEXT_PROFILE_NOTE_ADD"));
  if(edit){snprintf(draft,sizeof(draft),"%s",note?note:"");igOpenPopup_Str("##note_editor",0);}
  if(igBeginPopup("##note_editor",0)){
    igTextDisabled("%s",LocalizeText("TEXT_PROFILE_NOTE_HINT"));
    if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
    igInputTextMultiline("##note_text",draft,sizeof(draft),(ImVec2){380,120},0,NULL,NULL);track_social_keyboard_focus();
    if(colored_action(LocalizeLabel("TEXT_SAVE_1509F561"),true)){profile_note_set(user,draft);igCloseCurrentPopup();}
    igSameLine(0,-1);igBeginDisabled(!note);if(colored_action(LocalizeLabel("TEXT_DELETE_E2D0A549"),false)){profile_note_set(user,"");igCloseCurrentPopup();}igEndDisabled();
    igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();
  }
  igPopID();
}
// The note itself: under a "Notes" separator, grey and slanted. No italic font
// is loaded, so each glyph is leaned over about the middle of its own line.
static void profile_note_text(social_id user){
  const char* note=profile_note(user);if(!note)return;
  if(!profile_section(SECTION_NOTES,LocalizeText("TEXT_PROFILE_NOTES"),NULL,NULL))return;
  ImDrawList* draw=igGetWindowDrawList();ImVec2 top;igGetCursorScreenPos(&top);float line=igGetTextLineHeight();int first=draw->VtxBuffer.Size;
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.62f,.66f,.72f,1});igPushTextWrapPos(0);igTextUnformatted(note,NULL);igPopTextWrapPos();igPopStyleColor(1);
  for(int i=first;i+3<draw->VtxBuffer.Size;i+=4){
    ImDrawVert* quad=&draw->VtxBuffer.Data[i];float middle=(quad[0].pos.y+quad[2].pos.y)*.5f;float row=floorf((middle-top.y)/line);float axis=top.y+(row+.5f)*line;
    for(int k=0;k<4;k++)quad[k].pos.x+=(axis-quad[k].pos.y)*.2f;
  }
  profile_section_end();
}
// A VIP member's profile banner across the top of their profile (gif_ui.inc loads it); room for it while it loads.
static void profile_banner_strip(const social_profile* p){
  if(!p->banner[0]&&!p->banner_gif[0])return;
  ImVec2 room,pos;igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);float h=fminf(160,room.x/4);
  if(!profile_banner_draw(p,pos,(ImVec2){pos.x+room.x,pos.y+h}))ImDrawList_AddRectFilled(igGetWindowDrawList(),pos,(ImVec2){pos.x+room.x,pos.y+h},0xff2f2a26,5,0);
  igDummy((ImVec2){room.x,h});
}
// A Discord dummy's profile (backend chat_bridge_inbound.go): their Discord information instead of game stats, the
// Vlither account they linked, Open in Discord, and for staff the mute that stops their messages coming over.
static void discord_profile_row(const char* locale,const char* value){igTextDisabled("%s",LocalizeText(locale));igSameLine(0,8);igTextUnformatted(value,NULL);}
static void discord_profile_card(const social_snapshot* d,const social_profile* p){
 {ImVec2 room;igGetContentRegionAvail(&room);float w=discord_tag_width();if(room.x>w)igSetCursorPosX(igGetCursorPosX()+(room.x-w)*.5f);discord_tag();}
 igSpacing();profile_card_begin("discord_profile");
 char value[96];
 if(p->discord_username[0]){snprintf(value,sizeof(value),"@%s",p->discord_username);discord_profile_row("TEXT_DISCORD_DUMMY_USERNAME",value);}
 if(p->discord_joined){date_text((time_t)p->discord_joined,value,sizeof(value));discord_profile_row("TEXT_DISCORD_DUMMY_JOINED",value);}
 snprintf(value,sizeof(value),"%d",p->discord_level);discord_profile_row("TEXT_DISCORD_DUMMY_LEVEL",value);
 if(p->discord_booster)igTextColored((ImVec4){.96f,.5f,1,1},"%s",LocalizeText("TEXT_DISCORD_DUMMY_BOOSTER"));
 if(p->discord_role_count){igTextDisabled("%s",LocalizeText("TEXT_DISCORD_DUMMY_ROLES"));
  for(int i=0;i<p->discord_role_count;i++){uint32_t c=p->discord_role_colors[i];ImVec4 color=c?(ImVec4){((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f,1}:(ImVec4){.6f,.67f,.71f,1};
   ImVec2 size;igCalcTextSize(&size,p->discord_roles[i],NULL,false,-1);float need=size.x+igGetFontSize()+igGetStyle()->ItemSpacing.x*2;ImVec2 room;igGetContentRegionAvail(&room);
   if(i>0){igSameLine(0,12);igGetContentRegionAvail(&room);if(room.x<need)igNewLine();}
   {float r=igGetFontSize()*.3f;ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){r*2,igGetFontSize()});ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){at.x+r,at.y+igGetFontSize()*.5f},r,igGetColorU32_Vec4(color),12);}igSameLine(0,4);igTextUnformatted(p->discord_roles[i],NULL);}}
 if(p->discord_linked){igTextDisabled("%s",LocalizeText("TEXT_DISCORD_DUMMY_LINKED"));igSameLine(0,8);user_link(d,p->discord_linked,name_of(d,p->discord_linked));}
 else igTextDisabled("%s",LocalizeText("TEXT_DISCORD_DUMMY_NOT_LINKED"));
 if(p->discord_muted)igTextColored((ImVec4){1,.68f,.3f,1},"%s",LocalizeText("TEXT_DISCORD_DUMMY_MUTED"));
 profile_card_end();
 const social_profile* viewer=social_get_profile(d,d->self_id);bool staff=viewer&&viewer->community_role>0;
 float width=action_width(LocalizeText("TEXT_OPEN_IN_DISCORD"))+(staff?action_width(LocalizeText("TEXT_MUTE_UNMUTE_276766BB"))+igGetStyle()->ItemSpacing.x:0);
 {ImVec2 room;igGetContentRegionAvail(&room);if(room.x>width)igSetCursorPosX(igGetCursorPosX()+(room.x-width)*.5f);}
 if(igButton(LocalizeLabel("TEXT_OPEN_IN_DISCORD"),(ImVec2){0,0})&&p->discord_user[0]){char url[96];snprintf(url,sizeof(url),"https://discord.com/users/%s",p->discord_user);open_external_link(url);}
 if(staff){igSameLine(0,-1);if(orange_action(LocalizeLabel("TEXT_MUTE_UNMUTE_276766BB"))){moderation_user=p->id;moderation_ban=false;mute_scope=1;}}
}
static void draw_profile(void) {
  if (!profile_open||(clip_profile_overlay&&!clip_profile_draw)) return;
  ImGuiStyle profile_style=social_modern_begin();
  const social_snapshot* d=social_service_get(&service); const social_profile* p=social_get_profile(d,profile_id);
  if (begin_auxiliary(LocalizeLabel("TEXT_PLAYER_PROFILE_7EC4B5BC"),&profile_open)) {
    if (!p) igTextDisabled("%s",LocalizeText("TEXT_PROFILE_UNAVAILABLE_B0762FB0"));
    else if (p->discord) {profile_header(d,p);igSeparator();discord_profile_card(d,p);}
    else {
      profile_accent_background(p);profile_banner_strip(p);
      // The link to the profile on the website, in the top right corner.
      {ImVec2 origin,room;igGetCursorScreenPos(&origin);igGetContentRegionAvail(&room);profile_header(d,p);if(profile_id!=99999)corner_link_button("player",(unsigned)p->id,origin,room.x);}
      // Also Known As (A7): the extra snake names the player is credited for.
      if(p->aka_count){char aka[160];int n=snprintf(aka,sizeof(aka),"%s:",LocalizeText("TEXT_ALSO_KNOWN_AS"));for(int k=0;k<p->aka_count&&n>0&&n<(int)sizeof(aka);k++)n+=snprintf(aka+n,sizeof(aka)-(size_t)n,"%s %s",k?",":"",p->aka[k]);
        ImVec2 size;igCalcTextSize(&size,aka,NULL,false,-1);ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igTextDisabled("%s",aka);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_ALSO_KNOWN_AS_TIP"));}
      if (profile_id != d->self_id&&profile_id!=99999) {
        bool friends=social_are_friends(d,d->self_id,profile_id);
        ImVec2 room;igGetContentRegionAvail(&room);float buttons=action_width(friends?LocalizeText("TEXT_REMOVE_FRIEND_68B2B4F5"):LocalizeText("TEXT_ADD_FRIEND_0967CA7C"))+action_width(LocalizeText("TEXT_CHAT_460B3A7D"))+action_width(own_block(d,profile_id)?LocalizeText("TEXT_UNBLOCK_712DA631"):LocalizeText("TEXT_BLOCK_211D0BB8"))+igGetStyle()->ItemSpacing.x*2;
        buttons+=igGetFrameHeight()+igGetStyle()->ItemSpacing.x; // the notes pen
        if(room.x>buttons)igSetCursorPosX(igGetCursorPosX()+(room.x-buttons)*.5f);
        igBeginDisabled(own_block(d,profile_id)||other_block(d,profile_id));
        // Add Friend in green (removing one in red), Chat in orange, Block in red (unblocking in green).
        if (colored_action(friends?LocalizeLabel("TEXT_REMOVE_FRIEND_68B2B4F5"):LocalizeLabel("TEXT_ADD_FRIEND_0967CA7C"),!friends)) run((social_command){.action=friends?SOCIAL_REMOVE_FRIEND:SOCIAL_SEND_FRIEND_REQUEST,.user_id=profile_id});
        igEndDisabled();
        profile_action_continue(action_width(LocalizeText("TEXT_CHAT_460B3A7D"))); if (orange_action(LocalizeLabel("TEXT_CHAT_460B3A7D"))) {dm_id=profile_id; raise_window(&dm_open);}
        // A clanmate cannot be blocked: the button is greyed out and says why. One blocked before can still be unblocked.
        {bool clanmate=!own_block_set(d,profile_id)&&social_same_clan(d,d->self_id,profile_id);profile_action_continue(action_width(own_block_set(d,profile_id)?LocalizeText("TEXT_UNBLOCK_712DA631"):LocalizeText("TEXT_BLOCK_211D0BB8")));igBeginDisabled(clanmate);
          if(colored_action(own_block_set(d,profile_id)?LocalizeLabel("TEXT_UNBLOCK_712DA631"):LocalizeLabel("TEXT_BLOCK_211D0BB8"),own_block_set(d,profile_id)))run((social_command){.action=own_block_set(d,profile_id)?SOCIAL_UNBLOCK_USER:SOCIAL_BLOCK_USER,.user_id=profile_id});
          igEndDisabled();if(clanmate){if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CANNOT_BLOCK_CLANMATE"));}}
        profile_note_button(profile_id);
        if(!own_block_set(d,profile_id)&&social_same_clan(d,d->self_id,profile_id)){
          igPushTextWrapPos(0);igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText("TEXT_CANNOT_BLOCK_CLANMATE"));igPopTextWrapPos();
        }
        // The player's own notes on this person, above their scores, and a line between the two.
        if(profile_note(profile_id))profile_note_text(profile_id);
        igSeparator();
        profile_details(d,p);
        staff_inspect_button(d,p);
        for (size_t i=0;i<d->request_count;i++) {
          social_request r=d->requests[i]; if (r.type!=SOCIAL_FRIEND_REQUEST) continue;
          if (r.actor_id==profile_id && r.recipient_id==d->self_id) {centered_heading(LocalizeText("TEXT_INCOMING_FRIEND_REQUEST_A036917A"),(ImVec4){1,1,1,1});ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(LocalizeText("TEXT_ACCEPT_89713B9C"))+action_width(LocalizeText("TEXT_REJECT_AB604A36"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));request_row(&r); break;}
          if (r.actor_id==d->self_id && r.recipient_id==profile_id) {igTextDisabled("%s",LocalizeText("TEXT_FRIEND_REQUEST_SENT_60D42F7F")); break;}
        }
        const social_team* invites[SOCIAL_TEAMS];int invite_count=0;for(size_t i=0;i<d->team_count;i++)if(can_offer_invite(d,d->teams[i].id,profile_id))invites[invite_count++]=&d->teams[i];
        if(invite_count){igSeparator();centered_heading(LocalizeText("TEXT_INVITE_TO_TEAM_6F14B81E"),(ImVec4){.65f,.7f,.75f,1});for(int row=0;row<invite_count;row+=3){int count=invite_count-row;if(count>3)count=3;float width=0;for(int j=0;j<count;j++)width+=action_width(invites[row+j]->name);width+=igGetStyle()->ItemSpacing.x*(count-1);ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+(room.x-width)*.5f);for(int j=0;j<count;j++){const social_team* team=invites[row+j];if(j)igSameLine(0,-1);igPushID_Int(team->id);igBeginDisabled(invite_pending(d,team->id,profile_id));if(igButton(team->name,(ImVec2){0,0}))run((social_command){.action=SOCIAL_INVITE_USER,.team_id=team->id,.user_id=profile_id});igEndDisabled();igPopID();}}}
      }else profile_details(d,p);
      if(p->id==d->self_id)draw_clan_activation_popup();
      draw_profile_achievements(d,p);
      draw_clan_badges(p->id);
      const social_profile* viewer=social_get_profile(d,d->self_id);if(viewer&&viewer->community_role>0&&profile_id!=99999){static social_id history_profile;static bool history_expanded;if(history_profile!=profile_id){history_profile=profile_id;history_expanded=false;}if(separator_action(LocalizeText("TEXT_RECENT_GLOBAL_CHAT_10_8889F035"),history_expanded?2:1,NULL,NULL))history_expanded=!history_expanded;if(history_expanded){int indices[10],n=0;for(size_t i=d->message_count;i>0&&n<10;i--)if(d->messages[i-1].channel==SOCIAL_GLOBAL&&d->messages[i-1].sender_id==profile_id&&!d->messages[i-1].system)indices[n++]=(int)i-1;ui_social_begin_child("profile_global_history",(ImVec2){0,180},0,0);for(int k=n;k>0;k--){const social_message* m=&d->messages[indices[k-1]];igPushID_Int(m->id);ImVec2 avatar;igGetCursorScreenPos(&avatar);if(igInvisibleButton("##recent_global_avatar",(ImVec2){36,36},0))avatar_user=m->sender_id;draw_avatar(d,social_get_profile(d,m->sender_id),(ImVec2){avatar.x+16,avatar.y+16},16);igSameLine(0,8);igBeginGroup();char display[140],stamp[32];chat_display_name(d,m->sender_id,display,sizeof(display));igPushStyleColor_Vec4(ImGuiCol_Text,chat_name_color(d,SOCIAL_GLOBAL,0,m->sender_id));user_link(d,m->sender_id,display);igPopStyleColor(1);igSameLine(0,-1);date_text(m->created_at,stamp,sizeof(stamp));igTextDisabled("%s",stamp);{char gif[SOCIAL_TEXT];igTextWrapped("%s",m->system?LocalizeLegacyText(m->text):gif_message_address(m->text,gif,sizeof(gif))?LocalizeText("TEXT_GIF"):m->text);}igEndGroup();igSeparator();igPopID();}if(!n)centered_heading(LocalizeText("TEXT_NO_RECENT_GLOBAL_MESSAGES_05940107"),(ImVec4){.65f,.7f,.75f,1});igEndChild();}}
    }
  } if(clip_profile_draw){if(clip_profile_popup_began)igEndPopup();}else igEnd();social_modern_end(profile_style);
}
static bool invite_picker_card(const social_snapshot* d,const social_profile* p,const char* detail){
 bool member=social_get_membership(d,invite_search_team,p->id)!=NULL,pending=invite_pending(d,invite_search_team,p->id),allowed=can_offer_invite(d,invite_search_team,p->id)&&!pending;const char* label=pending?LocalizeText("TEXT_INVITED_63B17BEC"):LocalizeText("TEXT_INVITE_1FD9AE16");bool picked=false;
 if(igBeginTable("invite_picker_row",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){igTableSetupColumn(LocalizeText("TEXT_USER_B512D97E"),ImGuiTableColumnFlags_WidthStretch,0,0);igTableSetupColumn(LocalizeText("TEXT_INVITE_1FD9AE16"),ImGuiTableColumnFlags_WidthFixed,82,0);igTableNextRow(0,0);igTableSetColumnIndex(0);member_controls_width=1;bool clicked=user_card(d,p,detail);member_controls_width=0;if(clicked&&allowed)picked=true;if(clicked&&!allowed)show_toast(member?LocalizeText("TEXT_ALREADY_A_CLAN_MEMBER_F6CA53D4"):pending?LocalizeText("TEXT_A_CLAN_INVITATION_IS_ALREADY_PENDING_90742D1F"):LocalizeText("TEXT_YOU_CANNOT_INVITE_THIS_ACCOUNT_F6B5BAC8"),true);
 igTableSetColumnIndex(1);float h=igGetFontSize()*2+18;if(h<54)h=54;igSetCursorPosY(igGetCursorPosY()+(h-igGetFrameHeight())*.5f);igBeginDisabled(!allowed);if(igButton(label,(ImVec2){76,0}))picked=true;igEndDisabled();igEndTable();}
 return picked&&run((social_command){.action=SOCIAL_INVITE_USER,.team_id=invite_search_team,.user_id=p->id});
}
static void draw_new_chat(void) {
  if(!new_chat_open)return;
  const social_snapshot* d=social_service_get(&service);
  igSetNextWindowSize((ImVec2){520,460},ImGuiCond_FirstUseEver);
  igSetNextWindowSizeConstraints((ImVec2){360,280},(ImVec2){10000,10000},NULL,NULL);
  if(begin_auxiliary(invite_search_team?LocalizeLabel("TEXT_INVITE_TO_CLAN_5AF9F675"):LocalizeLabel("TEXT_NEW_CHAT_0D332351"),&new_chat_open)) {
    ImVec2 space;igGetContentRegionAvail(&space);igSetNextItemWidth(space.x);
    igInputTextWithHint("##new_chat_search",LocalizeText("TEXT_SEARCH_NAME_HANDLE_OR_USER_ID_0E62301E"),new_chat_search,sizeof(new_chat_search),0,NULL,NULL);
    static double search_at;static bool search_started;
    if(strcmp(last_chat_search,new_chat_search)){snprintf(last_chat_search,sizeof(last_chat_search),"%s",new_chat_search);new_chat_limit=10;search_at=igGetTime()+.25;search_started=false;service.search_count=service.search_total=0;snprintf(service.search_query,sizeof(service.search_query),"%s",new_chat_search);service.search_pending=false;}
    bool remote_search=new_chat_search[0];
    if(remote_search&&!search_started&&igGetTime()>=search_at){search_started=social_service_execute(&service,&(social_command){.action=SOCIAL_SEARCH_USERS,.text=new_chat_search});service.search_pending=search_started;}
    igBeginDisabled(!d->available);
    ui_social_begin_child("new_chat_users",(ImVec2){0,0},0,0);
    int matched=0;char previous_day[24]="";
    if(remote_search){
for(size_t k=0;k<service.search_count;k++){const social_profile* p=social_get_profile(d,service.search_ids[k]);if(!p)continue;day_separator(p->created_at,previous_day);igPushID_Int((int)p->id);char detail[100];player_detail(d,p,detail,sizeof(detail));if(invite_search_team){if(invite_picker_card(d,p,detail))new_chat_open=false;}else if(user_card(d,p,detail)){dm_id=p->id;dm_input[0]=0;raise_window(&dm_open);new_chat_open=false;}igPopID();}
      if(service.search_pending||!search_started)igTextDisabled("%s",LocalizeText("TEXT_SEARCHING_78C9D9F6"));
      else if(!service.search_count)centered_heading(LocalizeText("TEXT_NO_USERS_MATCHING_QUERY_FOUND_4E236806"),(ImVec4){.65f,.7f,.75f,1});
      if(!service.search_pending&&service.search_count<service.search_total&&igButton(LocalizeLabel("TEXT_LOAD_MORE_10_C35272E7"),(ImVec2){0,0})){service.search_pending=social_service_execute(&service,&(social_command){.action=SOCIAL_SEARCH_USERS,.text=new_chat_search,.value=(int)service.search_count});}
    }
    for(int section=0;!remote_search&&section<2;section++) {
      if(section==1&&!new_chat_search[0])continue;
      igSeparatorText(section==0?LocalizeText("TEXT_FRIENDS_BD104D1B"):LocalizeText("TEXT_OTHER_USERS_8E6365AC"));bool any=false;
      for(size_t i=0;i<d->user_count;i++) {
        const social_profile* p=&d->users[i];
        if(p->id==d->self_id||own_block(d,p->id)||other_block(d,p->id)||!chat_search_matches(p,new_chat_search))continue;
        bool friend=social_are_friends(d,d->self_id,p->id);
        if(friend!=(section==0))continue;
        matched++;if(matched>new_chat_limit)continue;
        any=true;igPushID_Int((int)p->id);char detail[100];player_detail(d,p,detail,sizeof(detail));
        if(invite_search_team){if(invite_picker_card(d,p,detail))new_chat_open=false;}
        else if(user_card_base(d,p,detail,NULL,unread_chat(d,SOCIAL_DM,p->id))){if(dm_id!=p->id)dm_input[0]=0;dm_id=p->id;raise_window(&dm_open);new_chat_open=false;}igPopID();
      }
      if(!any)igTextDisabled(section==0?LocalizeText("TEXT_NO_MATCHING_FRIENDS_20823A67"):LocalizeText("TEXT_NO_MATCHING_USERS_579F8C39"));
    }
    if(matched>new_chat_limit&&igButton(LocalizeLabel("TEXT_LOAD_MORE_10_C35272E7"),(ImVec2){0,0}))new_chat_limit+=10;
    igEndChild();igEndDisabled();
  }igEnd();
}
// Login tab of the account window: mail a code to a linked address, then
// exchange it for this installation's session.
static char login_email[128],login_code[8];
// Or the handle and password, with no email: the tab opens on this way, email codes are the other.
static char login_handle[32],login_password[129];static int login_mode;
// The account window's own look: a wide button in one strong colour for the step that moves on
// (green to create, blue to log in), numbered steps, and a quiet Cancel.
static bool account_primary(const char* label,bool green){
  igPushStyleColor_Vec4(ImGuiCol_Button,green?(ImVec4){.10f,.42f,.18f,1}:(ImVec4){.12f,.36f,.70f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,green?(ImVec4){.14f,.55f,.24f,1}:(ImVec4){.16f,.46f,.86f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive,green?(ImVec4){.08f,.34f,.14f,1}:(ImVec4){.10f,.30f,.60f,1});
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,1,1,1});
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){10,11});
  bool clicked=igButton(label,(ImVec2){-1,0});
  igPopStyleVar(1);igPopStyleColor(4);return clicked;
}
static void account_step(int number,const char* text){
  ImVec2 at,size;igGetCursorScreenPos(&at);float line=igGetTextLineHeight(),radius=line*.62f;char digit[4];snprintf(digit,sizeof(digit),"%d",number);igCalcTextSize(&size,digit,NULL,false,-1);
  ImDrawList* draw=igGetWindowDrawList();ImVec2 centre={at.x+radius,at.y+line*.5f};
  ImDrawList_AddCircleFilled(draw,centre,radius,0xffd9872e,24);ImDrawList_AddText_Vec2(draw,(ImVec2){centre.x-size.x*.5f,centre.y-size.y*.5f},0xffffffff,digit,NULL);
  igDummy((ImVec2){radius*2+8,line});igSameLine(0,0);igTextColored((ImVec4){.9f,.94f,1,1},"%s",text);
}
// "Saving account..." with its dots coming one after the other while it waits.
static void account_waiting(const char* text){
  char line[160];size_t length=strlen(text);while(length&&text[length-1]=='.')length--;
  snprintf(line,sizeof(line),"%.*s%.*s",(int)(length>150?150:length),text,(int)(igGetTime()*3)%4,"...");centered_heading(line,(ImVec4){.47f,.78f,1,1});
}
// A password typed into the account window is kept no longer than it is needed.
static char account_password[129],account_password_again[129];
static void forget_passwords(void){memset(account_password,0,sizeof(account_password));memset(account_password_again,0,sizeof(account_password_again));memset(login_password,0,sizeof(login_password));}
// What the two password fields of a new account hold: 0 fine, 1 too short, 2 not the same.
static int account_password_state(void){if(strlen(account_password)<8)return 1;return strcmp(account_password,account_password_again)?2:0;}
static bool relogin_open;
static void draw_account_login(const social_snapshot* d) {
  ImVec4 muted={.65f,.7f,.75f,1};
  {ImVec2 room,first,second;igGetContentRegionAvail(&room);igCalcTextSize(&first,LocalizeText("TEXT_LOGIN_WITH_PASSWORD"),NULL,false,-1);igCalcTextSize(&second,LocalizeText("TEXT_LOGIN_WITH_EMAIL"),NULL,false,-1);
    float width=first.x+second.x+igGetFrameHeight()*2+igGetStyle()->ItemSpacing.x*4;
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
    igRadioButton_IntPtr(LocalizeLabel("TEXT_LOGIN_WITH_PASSWORD"),&login_mode,0);igSameLine(0,igGetStyle()->ItemSpacing.x*2);igRadioButton_IntPtr(LocalizeLabel("TEXT_LOGIN_WITH_EMAIL"),&login_mode,1);}
  if(login_mode==0){
    centered_verification_text(LocalizeText("TEXT_LOGIN_PASSWORD_INTRO"),muted);igSpacing();
    igBeginDisabled(account_pending||(!d->available&&!service.auth_required));
    igSetNextItemWidth(-1);igInputTextWithHint("##login_handle",LocalizeText("TEXT_LOGIN_HANDLE"),login_handle,sizeof(login_handle),ImGuiInputTextFlags_CharsNoBlank,NULL,NULL);
    igSetNextItemWidth(-1);bool enter=igInputTextWithHint("##login_password",LocalizeText("TEXT_PASSWORD"),login_password,sizeof(login_password),ImGuiInputTextFlags_Password|ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
    igBeginDisabled(!login_handle[0]||!login_password[0]);
    if((account_primary(LocalizeLabel("TEXT_LOGIN_WITH_PASSWORD_BUTTON"),false)||(enter&&login_handle[0]&&login_password[0]))&&run((social_command){.action=SOCIAL_LOGIN_PASSWORD,.text=login_handle,.secret=login_password})){
      free(account_avatar);account_avatar=NULL;account_pending=true;account_feedback=service.feedback_revision;memset(login_password,0,sizeof(login_password));
    }
    igEndDisabled();igEndDisabled();
    if(account_pending)account_waiting(LocalizeText("TEXT_LOGIN_PENDING"));
    return;
  }
  centered_verification_text(LocalizeText("TEXT_LOGIN_INTRO"),muted);igSpacing();
  igBeginDisabled(account_pending||(!d->available&&!service.auth_required)||!service.email_login);
  account_step(1,LocalizeText("TEXT_LOGIN_STEP_EMAIL"));
  igSetNextItemWidth(-1);igInputTextWithHint("##login_email",LocalizeText("TEXT_EMAIL_ADDRESS"),login_email,sizeof(login_email),0,NULL,NULL);
  // Step 2 stays greyed out until a code was sent to the address typed (2026-11-23).
  static char login_code_sent[sizeof(login_email)];
  igBeginDisabled(!login_email[0]);if(igButton(LocalizeLabel("TEXT_LOGIN_SEND_CODE"),(ImVec2){-1,0})&&run((social_command){.action=SOCIAL_REQUEST_LOGIN_CODE,.text=login_email}))snprintf(login_code_sent,sizeof(login_code_sent),"%s",login_email);igEndDisabled();
  centered_verification_text(LocalizeText("TEXT_CODE_HELP"),muted);igSpacing();
  bool code_sent=login_code_sent[0]&&!strcmp(login_code_sent,login_email);
  igBeginDisabled(!code_sent);
  account_step(2,LocalizeText("TEXT_LOGIN_STEP_CODE"));
  igSetNextItemWidth(-1);igInputTextWithHint("##login_code",LocalizeText("TEXT_EMAIL_CODE"),login_code,sizeof(login_code),ImGuiInputTextFlags_CharsDecimal,NULL,NULL);
  igBeginDisabled(!login_email[0]||strlen(login_code)!=6);
  if(account_primary(LocalizeLabel("TEXT_LOGIN_CONFIRM"),false)&&run((social_command){.action=SOCIAL_LOGIN,.text=login_email,.code=login_code})){
    // A picture chosen on the Register tab belongs to no existing account.
    free(account_avatar);account_avatar=NULL;account_pending=true;account_feedback=service.feedback_revision;login_code[0]=0;
  }
  igEndDisabled();igEndDisabled();igEndDisabled();
  if(account_pending)account_waiting(LocalizeText("TEXT_LOGIN_PENDING"));
  centered_verification_text(LocalizeText(d->available&&!service.email_login?"SERVER_EMAIL_LOGIN_IS_NOT_AVAILABLE_ON_THIS_SERVER_YET_A14F1B45":"TEXT_LOGIN_OTHER_DEVICES"),muted);
}
static void draw_account_setup(void) {
  const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
  social_profile draft={0};if(!me&&!service.session.user_id)me=&draft;
  const char* popup=LocalizeLabel("TEXT_CREATE_SOCIAL_ACCOUNT_CC4F41CD");bool visible=igIsPopupOpen_Str(popup,0);
  if((!d->available&&!visible)||!me||(!social_open&&!visible)||me->ban_until==(time_t)-1||me->ban_until>time(NULL))return;
  bool accepted=!d->policy_version[0]||!strcmp(me->accepted_policy,d->policy_version);
  if(me->ready&&accepted&&!visible)return;
  static char reviewed_version[64];if(strcmp(reviewed_version,d->policy_version)){snprintf(reviewed_version,sizeof(reviewed_version),"%s",d->policy_version);policy_checked=false;account_policy_expanded=false;}
  if((!me->ready||!accepted)&&!visible){policy_checked=false;account_policy_expanded=false;igOpenPopup_Str(popup,0);}
  // In the middle of the screen, as tall as what it holds (the Login tab and an opened policy differ), with
  // room at its edges and between its rows, and rounded corners throughout.
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){580,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){26,20}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){10,7});
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,6);igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,10);igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);igPushStyleVar_Float(ImGuiStyleVar_TabRounding,6);
  bool open=true;if(igBeginPopupModal(popup,&open,ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove)) {
    if(me->ready&&accepted){if(account_pending&&account_avatar){run((social_command){.action=SOCIAL_SET_AVATAR,.asset=account_avatar});free(account_avatar);account_avatar=NULL;}
      // The region picked while creating the account, now that there is an account to give it to.
      if(account_pending&&account_region){run((social_command){.action=SOCIAL_SET_REGION,.value=account_region});account_region=0;}
      account_pending=false;forget_passwords();igCloseCurrentPopup();}
    else {
      // What the server refused (the handle is taken, the code is wrong) is said in the window itself, over
      // its buttons, until the next try: the toast alone is easily missed behind it.
      static char account_error[256];
      if(account_pending&&service.feedback_revision!=account_feedback&&service.feedback_error){account_pending=false;snprintf(account_error,sizeof(account_error),"%s",service.feedback);}
      if(account_pending)account_error[0]=0;
      ImVec4 accent={.47f,.78f,1,1},muted={.65f,.7f,.75f,1};
      // The welcome, large, over everything else.
      {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
        if(bold)igPushFont(bold,bold->LegacySize*1.35f);centered_heading(LocalizeText("TEXT_ACCOUNT_WELCOME"),accent);if(bold)igPopFont();}
      // Signed-out players can register or log in; an existing account only finishes its setup.
      bool tabs=!service.session.user_id&&igBeginTabBar("account_tabs",0);
      if(!tabs||igBeginTabItem(LocalizeLabel("TEXT_ACCOUNT_REGISTER"),NULL,0)){
      centered_verification_text(LocalizeText("TEXT_CHOOSE_YOUR_SOCIAL_IDENTITY_THIS_IS_SEPARATE_FROM_YOUR_2790593F"),muted);
      if(me->id){char id_line[96];snprintf(id_line,sizeof(id_line),LocalizeText("TEXT_BACKEND_USER_ID_9180EA9B"),me->id);centered_heading(id_line,(ImVec4){.5f,.54f,.6f,1});}
      igBeginDisabled(account_pending);
      if(!me->ready){
        // The identity card: the picture on the left (click it to choose one), the two names beside it,
        // and under them whether the handle can be used.
        igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,14}));
        ui_social_begin_child("account_preview",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);
        const float side=88;ImVec2 picture;igGetCursorScreenPos(&picture);
        if(igInvisibleButton("##upload_profile",(ImVec2){side,side},0)){char* pic=choose_image(true);if(pic){free(account_avatar);account_avatar=pic;}}
        bool hovered=igIsItemHovered(0);
        // A chosen picture is drawn 80 pixels square: centred in the place.
        if(account_avatar){igSetCursorScreenPos((ImVec2){picture.x+(side-80)*.5f,picture.y+(side-80)*.5f});upload_preview(account_avatar,false);}
        else{draw_avatar(d,me,(ImVec2){picture.x+side*.5f,picture.y+side*.5f},side*.5f-4);ImDrawList_AddCircle(igGetWindowDrawList(),(ImVec2){picture.x+side*.5f,picture.y+side*.5f},side*.5f-1,hovered?0xffffc878:0x80ffc878,48,2);}
        upload_hint(picture,(ImVec2){side,side},hovered,false);
        igSetCursorScreenPos((ImVec2){picture.x+side+14,picture.y});igBeginGroup();
        igSetNextItemWidth(-1);igInputTextWithHint("##display_name",LocalizeText("TEXT_DISPLAY_NAME_2B7F6A84"),account_name,sizeof(account_name),0,NULL,NULL);
        igSetNextItemWidth(-1);igInputTextWithHint("##unique_handle",LocalizeText("TEXT_UNIQUE_HANDLE_4FEB3140"),account_handle,SOCIAL_HANDLE_LIMIT+1,0,NULL,NULL);
        // The handle's rule, turning green with a tick once what is typed keeps it.
        {size_t length=strlen(account_handle);bool fits=length>=3&&length<=SOCIAL_HANDLE_LIMIT;for(size_t k=0;k<length;k++)if(!isalnum((unsigned char)account_handle[k])&&account_handle[k]!='_')fits=false;
          if(fits)igTextColored((ImVec4){.4f,1,.5f,1}," %s",LocalizeText("TEXT_ACCOUNT_HANDLE_OK"));
          else igTextColored(length?(ImVec4){1,.72f,.3f,1}:muted,"%s",LocalizeText("TEXT_HANDLE_3_24_LETTERS_DIGITS_OR_UNDERSCORES_8277AEE5"));}
        igEndGroup();igEndChild();igPopStyleVar(1);igPopStyleColor(1);
      }
      // A new account's password: with its handle it signs in later, without email.
      if(!service.session.user_id){
        igSetNextItemWidth(-1);igInputTextWithHint("##account_password",LocalizeText("TEXT_PASSWORD"),account_password,sizeof(account_password),ImGuiInputTextFlags_Password,NULL,NULL);
        igSetNextItemWidth(-1);igInputTextWithHint("##account_password_again",LocalizeText("TEXT_CONFIRM_PASSWORD"),account_password_again,sizeof(account_password_again),ImGuiInputTextFlags_Password,NULL,NULL);
        int state=account_password_state();
        if(!state)igTextColored((ImVec4){.4f,1,.5f,1}," %s",LocalizeText("TEXT_PASSWORD_RULE"));
        else if(state==2&&account_password_again[0])igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText("TEXT_PASSWORDS_DIFFER"));
        else igTextColored(account_password[0]?(ImVec4){1,.72f,.3f,1}:muted,"%s",LocalizeText("TEXT_PASSWORD_RULE"));
      }
      // Select your Region: left alone, the account starts in the region it is registered from (the server
      // tells by the connection's country). Either way it is changed later under My Profile, Settings.
      if(!me->ready){int region=0;igPushID_Str("account_region");if(region_setting(account_region,&region,"TEXT_REGION_AUTOMATIC"))account_region=region;igPopID();}
      // "Is this you?": a reserved account to claim once the new one exists.
      if(!me->ready&&social_env)signup_claim_row(social_env);
      // Optional: the code of the player who invited you.
      static char account_referral[16];
      if(!service.session.user_id){igSetNextItemWidth(-1);igInputTextWithHint("##account_referral",LocalizeText("TEXT_REFERRAL_SIGNUP_HINT"),account_referral,sizeof(account_referral),ImGuiInputTextFlags_CharsUppercase|ImGuiInputTextFlags_CharsNoBlank,NULL,NULL);}
      if(!service.session.user_id&&service.invite_required){igSetNextItemWidth(-1);igInputTextWithHint("##enrollment_invite",LocalizeText("TEXT_INVITE_CODE_C6A8991E"),service.invite_code,sizeof(service.invite_code),ImGuiInputTextFlags_Password,NULL,NULL);}
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.25f,.65f,1,1});ImVec2 link_size,link_room;igCalcTextSize(&link_size,LocalizeText("TEXT_PRIVACY_POLICY_LINK"),NULL,false,-1);igGetContentRegionAvail(&link_room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(link_room.x-link_size.x)*.5f));if(igSelectable_Bool(LocalizeLabel("TEXT_PRIVACY_POLICY_LINK"),false,ImGuiSelectableFlags_NoAutoClosePopups,link_size))account_policy_expanded=!account_policy_expanded;igPopStyleColor(1);
      if(account_policy_expanded){igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.09f,.11f,.14f,1});ui_social_begin_child("policy_text",(ImVec2){0,150},ImGuiChildFlags_Borders,0);igTextWrapped("%s",d->policy_text);igEndChild();igPopStyleColor(1);}
      igCheckbox(LocalizeLabel("TEXT_I_ACCEPT_THE_CURRENT_TERMS_AND_PRIVACY_POLICY_DC0557B4"),&policy_checked);igBeginDisabled(!policy_checked);
      if(!me->ready)igCheckbox(LocalizeLabel("TEXT_IM_A_STREAMER"),&account_streamer);
      bool signup_allowed=d->available&&(service.session.user_id||d->registration_open);bool password_ready=service.session.user_id||!account_password_state();igBeginDisabled(!signup_allowed||!password_ready);
      if(account_primary(me->ready?LocalizeLabel("TEXT_ACCEPT_UPDATED_POLICY_474B0BD1"):LocalizeLabel("TEXT_CREATE_ACCOUNT_0DFFE234"),true)&&policy_checked&&!account_pending&&signup_allowed){bool ok;
        if(!service.session.user_id)ok=password_ready&&run((social_command){.action=SOCIAL_CREATE_ACCOUNT,.text=account_name,.code=account_handle,.value=account_streamer,.asset=account_referral,.secret=account_password});
        else {ok=accepted||run((social_command){.action=SOCIAL_ACCEPT_POLICY,.text=d->policy_version});if(ok&&!me->ready)ok=run((social_command){.action=SOCIAL_SET_PROFILE,.text=account_name,.code=account_handle});if(ok&&account_streamer&&!me->ready)ok=run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(me->hidden_fields|SOCIAL_STREAMER_MODE)});}
        if(ok){account_pending=true;account_feedback=service.feedback_revision;}}
      igEndDisabled();
      if(!signup_allowed&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))error_tooltip(d->available?LocalizeText("SERVER_ACCOUNT_REGISTRATION_IS_CURRENTLY_CLOSED_8D8DD81A"):d->status);
      igEndDisabled();
      igEndDisabled();if(account_pending)account_waiting(LocalizeText("TEXT_SAVING_ACCOUNT_8B9E2331"));
      if(tabs)igEndTabItem();}
      if(tabs){if(igBeginTabItem(LocalizeLabel("TEXT_ACCOUNT_LOGIN"),NULL,0)){draw_account_login(d);igEndTabItem();}igEndTabBar();}
      if(account_error[0]&&!account_pending){igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.32f,.08f,.08f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,8}));
        ui_social_begin_child("account_error",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);centered_heading(account_error,(ImVec4){1,.55f,.55f,1});igEndChild();igPopStyleVar(1);igPopStyleColor(1);}
      // Cancel stays out of the way: no fill until the pointer is on it.
      igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){1,1,1,.07f});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){1,1,1,.12f});igPushStyleColor_Vec4(ImGuiCol_Text,muted);
      bool cancelled=igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){-1,0});igPopStyleColor(4);
      if(cancelled){social_open=false;policy_checked=false;forget_passwords();igCloseCurrentPopup();}
    }igEndPopup();
  }
  igPopStyleVar(7);
  if(!open){social_open=false;policy_checked=false;forget_passwords();}
}
static void draw_report(void) {
  if(!report_message_id)return;bool open=true;const social_snapshot* d=social_service_get(&service);
  static social_id validated_report;static bool required;static double required_at;
  if(validated_report!=report_message_id){validated_report=report_message_id;required=false;}
  igSetNextWindowSize((ImVec2){520,360},ImGuiCond_FirstUseEver);
  if(begin_auxiliary(LocalizeLabel("TEXT_REPORT_MESSAGE_57FCEFFC"),&open)) {
    for(size_t i=0;i<d->message_count;i++)if(d->messages[i].id==report_message_id){char from[160];snprintf(from,sizeof(from),LocalizeText("TEXT_FROM_DD2888A3"),name_of(d,d->messages[i].sender_id));centered_heading(from,(ImVec4){.65f,.8f,1,1});igSeparator();centered_verification_text(d->messages[i].text,(ImVec4){.9f,.9f,.9f,1});break;}
    igSeparator();centered_heading(LocalizeText("TEXT_REPORT_REASON"),(ImVec4){1,1,1,1});
    igInputTextMultiline("##report_reason",report_reason,sizeof(report_reason),(ImVec2){-1,90},0,NULL,NULL);
    bool empty=strspn(report_reason," \t\r\n")==strlen(report_reason);if(!empty)required=false;
    bool input_hovered=igIsItemHovered(0);igSpacing();ImVec2 room;igGetContentRegionAvail(&room);
    float width=action_width(LocalizeText("TEXT_REPORT_B6CE788D"))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+igGetStyle()->ItemSpacing.x;
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
    if(colored_action(LocalizeLabel("TEXT_REPORT_B6CE788D"),false)){if(empty){required=true;required_at=igGetTime();}else if(run((social_command){.action=SOCIAL_REPORT_MESSAGE,.item_id=report_message_id,.text=report_reason}))open=false;}
    bool submit_hovered=igIsItemHovered(0);igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))open=false;
    if(required&&(input_hovered||submit_hovered||igGetTime()-required_at<2))error_tooltip(LocalizeText("TEXT_FIELD_REQUIRED"));
  }igEnd();if(!open){report_message_id=0;validated_report=0;required=false;}
}
static void ticket_order(const social_snapshot* d,size_t* order){for(size_t i=0;i<d->report_count;i++){order[i]=i;size_t k=i;while(k){const social_report* a=&d->reports[order[k]],*b=&d->reports[order[k-1]];int ag=!a->closed?0:!a->resolved?1:2,bg=!b->closed?0:!b->resolved?1:2;if(ag>bg||(ag==bg&&a->id<=b->id))break;size_t temp=order[k];order[k]=order[k-1];order[k-1]=temp;k--;}}}
static int unresolved_reports(const social_snapshot* d){int n=0;for(size_t i=0;i<d->report_count;i++)if(!d->reports[i].closed)n++;return n;}
static int pending_clan_reviews(const social_snapshot* d){int n=0;for(size_t i=0;i<d->team_count;i++)if(d->teams[i].pending_review)n++;return n;}
// One entry of the admin page as a bordered card that grows to fit.
static void admin_card_begin(const char* id){igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,10}));ui_social_begin_child(id,(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);}
static void admin_card_end(void){igEndChild();igPopStyleVar(1);igPopStyleColor(1);}
// Whether a registered user matches the admin page's search: name, handle or id, ignoring case.
static bool admin_user_matches(const social_profile* p,const char* query){
  if(!query[0])return true;char id[16];snprintf(id,sizeof(id),"%u",(unsigned)p->id);if(strstr(id,query))return true;if(query[0]=='@')query++;
  const char* fields[]={p->name,p->handle};size_t length=strlen(query);
  for(int f=0;f<2;f++)for(const char* at=fields[f];*at;at++){size_t k=0;while(k<length&&at[k]&&tolower((unsigned char)at[k])==tolower((unsigned char)query[k]))k++;if(k==length)return true;}
  return false;
}
#include "announcement_ui.inc"
#include "handle_request_ui.inc"
#include "region_request_ui.inc"
#include "clan_tag_request_ui.inc"
#include "clan_detection_tags.inc"
#include "reserved_ui.inc"

void ui_social_open_board_player(unsigned account,unsigned reserved,const char* name){
  if (clip_profile_context) {
    const social_snapshot* d = social_service_get(&service);
    if ((account && !social_get_profile(d, account)) || (reserved && !reserved_known(d, reserved))) {
      char url[96];
      snprintf(url, sizeof(url), "https://slither-social.com/%s/%u", account ? "player" : "reserved", account ? account : reserved);
      open_external_link(url);
      return;
    }
  }
  if (account) {
    ui_social_open_profile(account);
    return;
  }
  memset(&unclaimed_entry,0,sizeof(unclaimed_entry));unclaimed_entry.reserved=reserved;
  snprintf(unclaimed_entry.name,sizeof(unclaimed_entry.name),"%s",name?name:"");
  snprintf(unclaimed_entry.reserved_name,sizeof(unclaimed_entry.reserved_name),"%s",name?name:"");
  unclaimed_requested=true;
}
void ui_social_board_player_popups(tenv* env){
  social_env=env;const social_snapshot* d=social_service_get(&service);
  // Public boards can be opened before Top Scores has fetched the unclaimed profile metadata.
  if((unclaimed_requested||igIsPopupOpen_Str("##unclaimed",0))&&unclaimed_entry.reserved&&!reserved_known(d,unclaimed_entry.reserved))
    score_board_poll(env,score_board_get()->period,score_board_get()->region);
  unclaimed_popup(d);
  // The flags a board's warning opened (ui_social_board_player_cell).
  score_flags_popup(d);
}


void ui_social_ranking_place(tenv* env, int place, int columns, float height) {
  tenv* previous = social_env;
  social_env = env;
  int index = place - 1;
  if (index >= 0 && index < 3) ranking_row_strip(index, place_tier(index), height);
  else igTableSetColumnIndex(0);
  place_mark(index < 0 ? 3 : index, height, false);
  social_env = previous;
}

// Counted by the Windows window procedure (glfw/src/win32_window.c).
void glfwVlitherInputStats(unsigned* injected,unsigned long long* last_real_ms,unsigned long long* now_ms);
#include "partner_ui.inc"
static bool account_suspended(const social_profile* p);
#include "staff_requests_ui.inc"
static void draw_admin(void) {
  const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
  if(!me||me->community_role==0){admin_open=false;moderation_user=0;return;}
  if(admin_open) {
    igSetNextWindowSize((ImVec2){1040,720},ImGuiCond_FirstUseEver);
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
    bool admin_visible=begin_auxiliary(LocalizeLabel("TEXT_COMMUNITY_ADMIN_FEE87020"),&admin_open);
    igPopStyleVar(1);igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){8,8});
    if(admin_visible) {
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.68f,.72f,.77f,1});igTextWrapped("%s",LocalizeText("TEXT_COMMUNITY_ROLES_ARE_SEPARATE_FROM_CLAN_ROLES_727E6716"));igPopStyleColor(1);
      static int admin_page=1;
      static const char* pages[]={"TEXT_CLAN_REVIEW","TEXT_REPORTS_DACCA3CB","TEXT_REFERRALS","TEXT_REGISTERED_USERS_F1DF5EB5","TEXT_MODERATION_126D4415","TEXT_ANNOUNCE_TAB","TEXT_HANDLE_REQUESTS","TEXT_IDENTIFIER_REQUESTS","TEXT_TOP_CLANS_CLAIMS","TEXT_RESERVED_TAB","TEXT_CLAIMS_TAB","TEXT_PARTNERS_TAB","TEXT_DEV_FEATURE_REQUESTS","TEXT_REGION_REQUESTS","TEXT_CLAN_TAG_REQUESTS","TEXT_BETA_TESTERS","STAFF_ADMIN_WARNINGS","STAFF_ADMIN_REQUESTS","TEXT_DECORATION_STUDIO"};
      static const int roles[]={2,1,1,1,1,2,2,2,2,2,2,2,3,2,2,2,1,1,3};
      if(admin_page<0||admin_page>=19||me->community_role<roles[admin_page])admin_page=1;
      int badges[]={pending_clan_reviews(d),unresolved_reports(d),0,0,0,0,handle_requests_waiting(d),identifier_requests_waiting(d),clan_claims_waiting(d),0,claims_waiting(d),partner_requests_waiting(d),0,region_requests_waiting(d),clan_tag_requests_waiting(d),0,open_warning_flags(d),0,0};
      for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_DEV_FEATURE_REQUEST&&own_decidable(d,&d->requests[i]))badges[12]++;
      ImVec2 admin_room;igGetContentRegionAvail(&admin_room);
      float nav_width=fminf(240,fmaxf(150,admin_room.x*.28f));
      ui_social_begin_child("##admin_navigation",(ImVec2){nav_width,0},ImGuiChildFlags_Borders,0);
      for(int i=0;i<19;i++)if(me->community_role>=roles[i]){
        char text[256];snprintf(text,sizeof(text),badges[i]?"%s  (%d)":"%s",LocalizeText(pages[i]),badges[i]);
        ImVec2 room,at,size;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
        igCalcTextSize(&size,text,NULL,false,fmaxf(1,room.x-20));
        char nav_id[48];snprintf(nav_id,sizeof(nav_id),"##admin_page_%d",i);igPushID_Int(i);bool clicked=igInvisibleButton(nav_id,(ImVec2){room.x,fmaxf(38,size.y+16)},0);
        bool hover=igIsItemHovered(0);ImVec2 end;igGetItemRectMax(&end);
        ImDrawList_AddRectFilled(igGetWindowDrawList(),at,end,igColorConvertFloat4ToU32(igGetStyle()->Colors[admin_page==i?ImGuiCol_ButtonActive:hover?ImGuiCol_ButtonHovered:ImGuiCol_Button]),6,0);
        ImDrawList_AddText_FontPtr(igGetWindowDrawList(),igGetFont(),igGetFontSize(),(ImVec2){at.x+10,at.y+(end.y-at.y-size.y)*.5f},igGetColorU32_Col(ImGuiCol_Text,1),text,NULL,fmaxf(1,room.x-20),NULL);
        if(i==13&&!ui_settings_seen("TEXT_REGION_REQUESTS"))ui_settings_new_bubble_for(end.x-38,at.y+5,26,"TEXT_REGION_REQUESTS");
        // Static Name on the unclaimed account editor (2026-11-28), added later: the way to it. Opening the page does not acknowledge it.
        if(i==9&&!ui_settings_seen("RESERVED_STATIC_NAME"))ui_settings_new_bubble_for(end.x-38,at.y+5,26,"RESERVED_STATIC_NAME");
        if(i==15&&!ui_settings_seen("TEXT_BETA_TESTERS"))ui_settings_new_bubble_for(end.x-38,at.y+5,26,"TEXT_BETA_TESTERS");
        // The sent notices' grouping controls (announcement_ui.inc), added later: the way to them. Opening the page does not acknowledge them.
        const char* announcement_new=i==5?announcement_vip_discovery():NULL;
        if(i==5&&announcement_undo_discovery(d))announcement_new="ANNOUNCE_UNDO";
        if(announcement_new)ui_settings_new_bubble_for(end.x-38,at.y+5,26,announcement_new);
        else if(i==5&&!ui_settings_seen("ANNOUNCE_GROUPING")&&(!ui_settings_seen("ANNOUNCE_ONLY_OPEN")||!ui_settings_seen("ANNOUNCE_JUMP")||!ui_settings_seen("ANNOUNCE_COLLAPSE_ALL")))ui_settings_new_bubble_for(end.x-38,at.y+5,26,"ANNOUNCE_GROUPING");
        // Removals with Round to zero (announcement_ui.inc), added later: the way to the checkbox.
        else if(i==5&&!ui_settings_seen("ANNOUNCE_ROUND_ZERO"))ui_settings_new_bubble_for(end.x-38,at.y+5,26,"ANNOUNCE_ROUND_ZERO");
        // Decorations as rewards (developers), added later: the way to the composer's attach button.
        else if(i==5&&me->community_role>=3&&!ui_settings_seen("ANNOUNCE_DECORATIONS"))ui_settings_new_bubble_for(end.x-38,at.y+5,26,"ANNOUNCE_DECORATIONS");
        if(i>=16&&i<18&&!ui_settings_seen(pages[i]))ui_settings_new_bubble_for(end.x-38,at.y+5,26,pages[i]);
        if(i==18&&(!ui_settings_seen(DECORATION_STUDIO_KEY)||!ui_settings_seen(DECORATION_PACKLESS_KEY)))ui_settings_new_bubble_for(end.x-38,at.y+5,26,DECORATION_STUDIO_KEY);
        if(clicked){if(i==18){ds_open=true;ds_creator=false;}else admin_page=i;}
        igPopID();
      }
      igEndChild();igSameLine(0,8);
      ui_social_begin_child("##admin_content",(ImVec2){0,0},ImGuiChildFlags_Borders,0);
      ImVec2 content;igGetContentRegionAvail(&content);float form_width=fminf(content.x,760);
      if(content.x>form_width)igSetCursorPosX(igGetCursorPosX()+(content.x-form_width)*.5f);
      ui_social_begin_child("##admin_form",(ImVec2){form_width,0},0,0);
      centered_heading(LocalizeText(pages[admin_page]),(ImVec4){.5f,.8f,1,1});igSpacing();
      {
        if(me->community_role>=2&&admin_page==15){ui_settings_mark_seen("TEXT_BETA_TESTERS");static char beta_handle[33];igInputText(LocalizeLabel("TEXT_BETA_ACCOUNT_HANDLE"),beta_handle,sizeof(beta_handle),0,NULL,NULL);igBeginDisabled(!beta_handle[0]);if(igButton(LocalizeLabel("TEXT_BETA_GRANT"),(ImVec2){0,0})&&run((social_command){.action=SOCIAL_BETA_ACCESS,.text=beta_handle,.value=1}))beta_handle[0]=0;igEndDisabled();if(!d->beta_tester_count)igTextDisabled("%s",LocalizeText("TEXT_BETA_EMPTY"));for(size_t i=0;i<d->beta_tester_count;i++){social_id id=d->beta_testers[i];igPushID_Int((int)id);admin_card_begin("beta");const social_profile* p=social_get_profile(d,id);if(p){if(user_card(d,p,""))open_profile(id);}else igText("#%u",id);if(colored_action(LocalizeLabel("TEXT_BETA_REVOKE"),false))run((social_command){.action=SOCIAL_BETA_ACCESS,.user_id=id,.value=0});admin_card_end();igPopID();}}
        if(me->community_role>=2&&admin_page==0) {
          static char reason[128];for(size_t i=0;i<d->team_count;i++){const social_team* t=&d->teams[i];if(!t->pending_review)continue;igPushID_Int(t->id);admin_card_begin("clan_review");clan_header(t);user_link(d,t->owner,name_of(d,t->owner));igSetNextItemWidth(-1);igInputTextWithHint("##review_reason",LocalizeText("TEXT_REPORT_REASON"),reason,sizeof(reason),0,NULL,NULL);if(colored_action(LocalizeLabel("TEXT_APPROVE_CLAN"),true))run((social_command){.action=SOCIAL_REVIEW_CLAN,.item_id=t->id,.value=1});igSameLine(0,-1);igBeginDisabled(!reason[0]);if(colored_action(LocalizeLabel("TEXT_DECLINE_CLAN"),false))run((social_command){.action=SOCIAL_REVIEW_CLAN,.item_id=t->id,.value=0,.text=reason});igEndDisabled();admin_card_end();igPopID();}
        }
        if(admin_page==1) {social_service_want(&service,SOCIAL_WANT_REPORTS);
          size_t sorted_reports[SOCIAL_REPORTS];ticket_order(d,sorted_reports);for(size_t i=0;i<d->report_count;i++){const social_report* r=&d->reports[sorted_reports[i]];igPushID_Int((int)r->id);
            char title[100];snprintf(title,sizeof(title),LocalizeText("TEXT_TICKET_225BCA4C"),r->id,r->closed?(r->resolved?LocalizeText("TEXT_RESOLVED_5BE3C2C8"):LocalizeText("TEXT_CLOSED_UNRESOLVED_57E0A998")):LocalizeText("TEXT_PENDING_331551B0"));admin_card_begin("ticket");igTextColored(ticket_color(r),"%s",title);igSameLine(0,10);igTextDisabled("%s",name_of(d,r->reporter));igPushTextWrapPos(0);if(r->text[0])igTextUnformatted(r->text,NULL);if(r->reason[0])igTextColored((ImVec4){.75f,.78f,.82f,1},"%s",r->reason);igPopTextWrapPos();if(r->sender){const social_profile* attached=social_get_profile(d,r->sender);igPushID_Str("reported_profile");if(attached&&user_card(d,attached,LocalizeText("TEXT_REPORTED_ACCOUNT_B004D2FF")))open_profile(r->sender);igPopID();}
            // Every action on one row.
            if(application_button(LocalizeText("TEXT_TICKET_CHAT_661A6466"),unread_chat(d,SOCIAL_TICKET,r->id))){ticket_id=r->id;raise_window(&ticket_open);ticket_input[0]=0;}
            const social_profile* reported=social_get_profile(d,r->sender);if(!r->closed&&r->sender){igSameLine(0,-1);igBeginDisabled(!reported||reported->id==me->id||reported->community_role>=me->community_role);if(igButton(LocalizeLabel("TEXT_MODERATE_ACCOUNT_D1B46EB2"),(ImVec2){0,0})){moderation_user=r->sender;moderation_ban=false;}igEndDisabled();}
            if(!r->closed){igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_SEND_STAFF_DM_977F9A46"),(ImVec2){0,0})){staff_target=r->reporter;raise_window(&staff_chat_open);}}
            // A partner's redemption is closed by the partner alone, once the money arrived (partner_ui.inc).
            if(r->payout){char paid[96];snprintf(paid,sizeof(paid),LocalizeText("TEXT_PARTNER_TICKET_ADMIN"),r->payout_coins,r->payout_cents/100.0);igTextColored((ImVec4){.5f,.85f,1,1},"%s",paid);}
            // A score dispute closes keeping the flag or approving the score (backend disputes.go).
            if(!r->closed&&r->dispute[0]){igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_DISPUTE_APPROVE"),true))run((social_command){.action=SOCIAL_RESOLVE_REPORT,.item_id=r->id,.value=3});if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DISPUTE_APPROVE_TIP"));igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_DISPUTE_KEEP"),false))run((social_command){.action=SOCIAL_RESOLVE_REPORT,.item_id=r->id,.value=2});if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DISPUTE_KEEP_TIP"));}
            else if(!r->closed&&!r->payout){igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_RESOLVE_TICKET_25481051"),true))run((social_command){.action=SOCIAL_RESOLVE_REPORT,.item_id=r->id,.value=1});igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_CLOSE_TICKET_3A168505"),false))run((social_command){.action=SOCIAL_RESOLVE_REPORT,.item_id=r->id,.value=2});}admin_card_end();igPopID();
          }
        }
        if(admin_page==2) {
          // Who invited how many: a card for each player whose code was used, the most invites first. A click on
          // one opens the list of those they invited, and a click on one of those their profile.
          static social_id referral_inviter;
          if(!d->referral_count){referral_inviter=0;centered_heading(LocalizeText("TEXT_REFERRALS_NONE"),(ImVec4){.65f,.7f,.75f,1});}
          else if(referral_inviter) {
            int invited=0;for(size_t k=0;k<d->referral_count;k++)if(d->referrals[k].by==referral_inviter)invited++;
            char back[96];snprintf(back,sizeof(back),"\uea38  %s###referrals_back",LocalizeText("TEXT_REFERRALS_BACK"));
            if(igButton(back,(ImVec2){0,0})||!invited)referral_inviter=0;
            else {
              igSameLine(0,12);igAlignTextToFramePadding();const social_profile* inviter=social_get_profile(d,referral_inviter);
              char heading[200];if(inviter)snprintf(heading,sizeof(heading),LocalizeText("TEXT_REFERRALS_INVITED_BY"),inviter->name,inviter->handle,invited);else snprintf(heading,sizeof(heading),"#%u: %d",referral_inviter,invited);
              igTextColored((ImVec4){.47f,.78f,1,1},"%s",heading);
              ui_social_begin_child("referral_invited",(ImVec2){0,0},0,0);
              for(size_t k=0;k<d->referral_count;k++){if(d->referrals[k].by!=referral_inviter)continue;social_id who=d->referrals[k].user;const social_profile* p=social_get_profile(d,who);igPushID_Int((int)who);
                if(p){char detail[100];player_detail(d,p,detail,sizeof(detail));if(user_card(d,p,detail))open_profile(who);}
                else igTextDisabled("#%u",who);
                igPopID();}
              igEndChild();
            }
          } else {
            social_id inviters[SOCIAL_USERS];int counts[SOCIAL_USERS],inviter_count=0;
            for(size_t k=0;k<d->referral_count;k++){int at=-1;for(int n=0;n<inviter_count;n++)if(inviters[n]==d->referrals[k].by)at=n;
              if(at<0&&inviter_count<SOCIAL_USERS){at=inviter_count++;inviters[at]=d->referrals[k].by;counts[at]=0;}if(at>=0)counts[at]++;}
            for(int a=0;a<inviter_count;a++)for(int b=a+1;b<inviter_count;b++)if(counts[b]>counts[a]){social_id id=inviters[a];int count=counts[a];inviters[a]=inviters[b];counts[a]=counts[b];inviters[b]=id;counts[b]=count;}
            ui_social_begin_child("referral_inviters",(ImVec2){0,0},0,0);
            for(int n=0;n<inviter_count;n++){const social_profile* p=social_get_profile(d,inviters[n]);igPushID_Int((int)inviters[n]);
              char invited[96];snprintf(invited,sizeof(invited),LocalizeText("TEXT_REFERRALS_COUNT"),counts[n]);
              if(p){if(user_card(d,p,invited))referral_inviter=inviters[n];}
              else {char label[140];snprintf(label,sizeof(label),"#%u  %s",inviters[n],invited);if(igSelectable_Bool(label,false,0,(ImVec2){0,0}))referral_inviter=inviters[n];}
              igPopID();}
            igEndChild();
          }
          
        }
        if(admin_page==3) {
          // Players are looked up on the server, newest first and ten at a time: the snapshot only carries
          // those this admin has to do with.
          static char admin_search[64],admin_searched[64]="\x01";static double admin_search_at;static bool admin_search_started;
          igSetNextItemWidth(-1);if(igInputTextWithHint("##admin_user_search",LocalizeText("TEXT_SEARCH_NAME_HANDLE_OR_USER_ID_0E62301E"),admin_search,sizeof(admin_search),0,NULL,NULL))admin_search_at=igGetTime()+.25;
          if(strcmp(admin_searched,admin_search)||strcmp(service.search_query,admin_search)){snprintf(admin_searched,sizeof(admin_searched),"%s",admin_search);admin_search_started=false;service.search_count=service.search_total=0;snprintf(service.search_query,sizeof(service.search_query),"%s",admin_search);service.search_pending=false;}
          if(!admin_search_started&&igGetTime()>=admin_search_at){admin_search_started=social_service_execute(&service,&(social_command){.action=SOCIAL_SEARCH_USERS,.text=admin_search,.duration_seconds=1});service.search_pending=admin_search_started;}
          ui_social_begin_child("admin_users",(ImVec2){0,0},0,0);
          for(size_t k=0;k<service.search_count;k++){const social_profile* p=social_get_profile(d,service.search_ids[k]);if(!p||p->id==99999)continue;igPushID_Int((int)p->id);char info[96],date[32];date_text(p->created_at,date,sizeof(date));snprintf(info,sizeof(info),LocalizeText("TEXT_USER_A217B103"),p->id,date);if(user_card(d,p,info))open_profile(p->id);igPopID();}
          if(service.search_pending||!admin_search_started)igTextDisabled("%s",LocalizeText("TEXT_SEARCHING_78C9D9F6"));
          else if(!service.search_count)centered_heading(LocalizeText("TEXT_NO_USERS_MATCHING_QUERY_FOUND_4E236806"),(ImVec4){.65f,.7f,.75f,1});
          if(!service.search_pending&&service.search_count<service.search_total&&service.search_count<74){center_row(action_width(LocalizeText("TEXT_LOAD_MORE_10_C35272E7")));if(igButton(LocalizeLabel("TEXT_LOAD_MORE_10_C35272E7"),(ImVec2){0,0}))service.search_pending=social_service_execute(&service,&(social_command){.action=SOCIAL_SEARCH_USERS,.text=admin_search,.value=(int)service.search_count,.duration_seconds=1});}
          igEndChild();
        }
        if(admin_page==4) {
          bool active_any=false;
          for(size_t i=0;i<d->user_count;i++){const social_profile* p=&d->users[i];if(p->id==me->id||p->id==99999)continue;bool active= p->ban_until==(time_t)-1||p->ban_until>time(NULL);for(size_t k=0;k<d->mute_count;k++)if(d->mutes[k].user==p->id&&(d->mutes[k].until==(time_t)-1||d->mutes[k].until>time(NULL)))active=true;if(!active)continue;active_any=true;igPushID_Int((int)p->id);admin_card_begin("moderated");
            igText(LocalizeText("TEXT__A4D91AFF"),p->name,p->handle,p->community_role>=3?LocalizeText("TEXT_COMMUNITY_DEVELOPER"):p->community_role==2?LocalizeText("TEXT_COMMUNITY_ADMIN_FEE87020"):p->community_role==1?LocalizeText("TEXT_COMMUNITY_MODERATOR_93F987E8"):LocalizeText("TEXT_PLAYER_64AEE8C6"));
            if(p->ban_until==(time_t)-1||p->ban_until>time(NULL))igTextColored((ImVec4){1,.35f,.35f,1},LocalizeText("TEXT_SUSPENDED_E68DDEB0"),p->ban_reason);
            for(size_t k=0;k<d->mute_count;k++){const social_mute* m=&d->mutes[k];if(m->user==p->id&&(m->until==(time_t)-1||m->until>time(NULL)))igTextWrapped(LocalizeText("TEXT_MUTED_84F0EE4F"),m->scope==1?LocalizeText("TEXT_GLOBAL_A258B30F"):m->scope==2?LocalizeText("TEXT_TEAM_5985039F"):LocalizeText("TEXT_DM_6A3AEA19"),m->reason);}
            igBeginDisabled(p->community_role>=me->community_role);if(igButton(LocalizeLabel("TEXT_MUTE_UNMUTE_276766BB"),(ImVec2){0,0})){moderation_user=p->id;moderation_ban=false;}igEndDisabled();
            igSameLine(0,-1);igBeginDisabled(p->community_role>=me->community_role);if(igButton(LocalizeLabel("TEXT_BAN_UNBAN_E6211A6F"),(ImVec2){0,0})){moderation_user=p->id;moderation_ban=true;}igEndDisabled();
            // Change Handle: a player cannot change their own once it is set; an admin can, to be rid of an offensive one.
            if(me->community_role>=2){igSameLine(0,-1);igBeginDisabled(p->id!=me->id&&p->community_role>=me->community_role);static char new_handle[SOCIAL_HANDLE_LIMIT+1];
              if(igButton(LocalizeLabel("TEXT_CHANGE_HANDLE"),(ImVec2){0,0})){snprintf(new_handle,sizeof(new_handle),"%s",p->handle);igOpenPopup_Str("##change_handle",0);}
              igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CHANGE_HANDLE_HINT"));
              if(igBeginPopup("##change_handle",0)){igTextDisabled(LocalizeText("TEXT_CHANGE_HANDLE_OF"),p->handle);igSetNextItemWidth(260);if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
                bool entered=igInputTextWithHint("##new_handle",LocalizeText("TEXT_UNIQUE_HANDLE_4FEB3140"),new_handle,sizeof(new_handle),ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_CharsNoBlank,NULL,NULL);
                igTextDisabled("%s",LocalizeText("TEXT_HANDLE_3_24_LETTERS_DIGITS_OR_UNDERSCORES_8277AEE5"));
                bool usable=strlen(new_handle)>=3&&strcmp(new_handle,p->handle);igBeginDisabled(!usable);bool apply=colored_action(LocalizeLabel("TEXT_CHANGE_HANDLE"),true);igEndDisabled();
                if((apply||entered)&&usable&&run((social_command){.action=SOCIAL_SET_USER_HANDLE,.user_id=p->id,.code=new_handle}))igCloseCurrentPopup();
                igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
                igEndPopup();}}
            // A developer's rank comes from a developer code and is nobody's to change.
            if(me->community_role>=2){igSameLine(0,-1);igBeginDisabled(p->community_role>=3);if(igButton(p->community_role?LocalizeLabel("TEXT_REMOVE_COMMUNITY_ROLE_A0500479"):LocalizeLabel("TEXT_MAKE_MODERATOR_92CF486A"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_SET_COMMUNITY_ROLE,.user_id=p->id,.value=p->community_role?0:1});igEndDisabled();}
            admin_card_end();igPopID();
          }if(!active_any)centered_heading(LocalizeText("TEXT_NO_ACTIVE_MODERATIONS_2086B54C"),(ImVec4){.65f,.7f,.75f,1});
        }
        if(me->community_role>=2&&admin_page==5){announcements_admin(d);}
        if(me->community_role>=2&&admin_page==6){handle_requests_admin(d);}
        // Warnings and staff requests (staff_requests_ui.inc): their New bubbles go once the page is shown.
        if(admin_page==16){ui_settings_mark_seen("STAFF_ADMIN_WARNINGS");warnings_admin(d);}
        if(admin_page==17){ui_settings_mark_seen("STAFF_ADMIN_REQUESTS");sent_asks_admin(d);}
        if(me->community_role>=2&&admin_page==13){region_requests_admin(d);}
        if(me->community_role>=2&&admin_page==14){clan_tag_requests_admin(d);}
        if(me->community_role>=2&&admin_page==7){identifier_requests_admin(d);}
        if(me->community_role>=2&&admin_page==8){clan_claims_admin(d);}
        // Reserved accounts for players without the client, and the claims of them.
        if(me->community_role>=2&&admin_page==9){social_service_want(&service,SOCIAL_WANT_RESERVED);reserved_admin(d);}
        if(me->community_role>=2&&admin_page==10){social_service_want(&service,SOCIAL_WANT_RESERVED);claims_admin(d);}
        if(me->community_role>=2&&admin_page==11){partner_admin(d);}
        // Developers: every developer feature request still waiting, whether or not its notice is still there.
        if(me->community_role>=3){
          int waiting=0;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_DEV_FEATURE_REQUEST&&own_decidable(d,&d->requests[i]))waiting++;
          if(admin_page==12){
            for(size_t i=0;i<d->request_count;i++){const social_request* r=&d->requests[i];const social_profile* asking=social_get_profile(d,r->actor_id);
              if(r->type!=SOCIAL_DEV_FEATURE_REQUEST||!own_decidable(d,r)||!asking)continue;
              igPushID_Int((int)r->id);admin_card_begin("dev_feature_request");
              user_link(d,asking->id,name_of(d,asking->id));char handle[48];snprintf(handle,sizeof(handle),LocalizeText("TEXT__05820957"),asking->handle);igSameLine(0,8);igTextDisabled("%s",handle);
              igSameLine(0,12);igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText(r->feature==SOCIAL_DEV_FEATURE_CLASSIC_LOOK?"TEXT_CLASSIC_LOOK":r->feature==SOCIAL_DEV_FEATURE_STEERING_ADJUSTMENT?"TEXT_STEERING_ADJUSTMENT":r->feature==SOCIAL_DEV_FEATURE_NTL_TAGS?"TEXT_TAG_TAB_NTL":"TEXT_REVERSE_STEERING"));
              char stamp[32];date_text(r->created_at,stamp,sizeof(stamp));igSameLine(0,12);igTextDisabled("%s",stamp);
              if(colored_action(LocalizeLabel("TEXT_DEV_FEATURE_GRANT"),true))run((social_command){.action=SOCIAL_ACCEPT_REQUEST,.item_id=r->id});
              igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_DEV_FEATURE_DECLINE"),false))run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=r->id});
              admin_card_end();igPopID();}
            if(!waiting)centered_heading(LocalizeText("TEXT_DEV_FEATURE_NO_REQUESTS"),(ImVec4){.65f,.7f,.75f,1});
            }
        }
        igEndChild();igEndChild();
      }
    }igEnd();igPopStyleVar(1);
  }
  if(moderation_user) {
    bool open=true;igSetNextWindowSize((ImVec2){520,320},ImGuiCond_FirstUseEver);
    if(begin_auxiliary(moderation_ban?LocalizeLabel("TEXT_BAN_ACCOUNT_6AD391A6"):LocalizeLabel("TEXT_MUTE_ACCOUNT_3194A5E6"),&open)) {
      igText(LocalizeText("TEXT_ACCOUNT_E5C4EEE8"),name_of(d,moderation_user));int scope=mute_scope==7?0:mute_scope==1?1:mute_scope==2?2:3;
      if(!moderation_ban&&igCombo_Str_arr(LocalizeLabel("TEXT_CHAT_SCOPE_142090C0"),&scope,(const char*[]){LocalizeText("TEXT_EVERYWHERE_DCC10BFD"),LocalizeText("TEXT_GLOBAL_A258B30F"),LocalizeText("TEXT_TEAM_5985039F"),LocalizeText("TEXT_DIRECT_MESSAGES_C61CA1C3")},4,-1))mute_scope=(int[]){7,1,2,4}[scope];
      igCheckbox(LocalizeLabel("TEXT_PERMANENT_455A9549"),&mute_permanent);igBeginDisabled(mute_permanent);igInputInt(LocalizeText("TEXT_DURATION_SECONDS_E4A69A7C"),&mute_duration,60,3600,0);igEndDisabled();
      igInputText(LocalizeLabel("TEXT_REASON_F81AB834"),mute_reason,sizeof(mute_reason),0,NULL,NULL);
      if(igButton(moderation_ban?LocalizeLabel("TEXT_SUSPEND_ACCOUNT_83B2C004"):LocalizeLabel("TEXT_MUTE_8DD6857B"),(ImVec2){0,0})&&run((social_command){.action=moderation_ban?SOCIAL_BAN_USER:SOCIAL_MUTE_USER,.user_id=moderation_user,.value=mute_scope,.duration_seconds=mute_permanent?-1:mute_duration,.text=mute_reason}))open=false;
      igSameLine(0,-1);if(igButton(moderation_ban?LocalizeLabel("TEXT_REMOVE_SUSPENSION_1951F0A6"):LocalizeLabel("TEXT_UNMUTE_SELECTED_SCOPE_C17F39E2"),(ImVec2){0,0})&&run((social_command){.action=moderation_ban?SOCIAL_BAN_USER:SOCIAL_MUTE_USER,.user_id=moderation_user,.value=mute_scope,.duration_seconds=0}))open=false;
    }igEnd();if(!open){moderation_user=0;moderation_ban=false;}
  }
}
static void draw_dm(void) {
  if (!dm_open) return;reveal_conversation(dm_id);
  igSetNextWindowSize((ImVec2){520,440},ImGuiCond_FirstUseEver);
  if (begin_auxiliary(LocalizeLabel("TEXT_PRIVATE_CHAT_11BBFF5F"),&dm_open)) {
    char heading[100];snprintf(heading,sizeof(heading),LocalizeText("TEXT_CONVERSATION_WITH_DC97D6F0"),name_of(social_service_get(&service),dm_id));
    ImVec2 available,size;igGetContentRegionAvail(&available);igCalcTextSize(&size,heading,NULL,false,-1);
    if(available.x>size.x)igSetCursorPosX(igGetCursorPosX()+(available.x-size.x)/2);
    igTextColored((ImVec4){.8f,.72f,1,1},"%s",heading);igSeparator();
    draw_chat(SOCIAL_DM,dm_id,dm_input);
  } igEnd();
}
static const char* role_label(social_role role) {return role==SOCIAL_CREATOR?LocalizeText("TEXT_OWNER_4B1B8AA3"):role==SOCIAL_ADMIN?LocalizeText("TEXT_ADMIN_C1C224B0"):LocalizeText("TEXT_MEMBER_7C968FB7");}
static void centered_heading(const char* text,ImVec4 color) {
  // Every line is centred on its own, so a two-line label is not left-aligned as one block.
  igPushStyleColor_Vec4(ImGuiCol_Text,color);
  for(const char* line=text;;){
    const char* end=strchr(line,'\n');const char* stop=end?end:line+strlen(line);
    ImVec2 available,size;igGetContentRegionAvail(&available);igCalcTextSize(&size,line,stop,false,available.x);
    if(available.x>size.x)igSetCursorPosX(igGetCursorPosX()+(available.x-size.x)/2);
    igPushTextWrapPos(igGetCursorPosX()+size.x+1);igTextUnformatted(line,stop);igPopTextWrapPos();
    if(!end)break;line=end+1;
  }
  igPopStyleColor(1);
}
static ImVec4 ticket_color(const social_report* r){return !r->closed?(ImVec4){1,.6f,.2f,1}:r->resolved?(ImVec4){.3f,1,.4f,1}:(ImVec4){1,.3f,.3f,1};}
static void error_tooltip(const char* text){
  if(!strcmp(text,LocalizeText("SERVER_VERIFY_FEATURE"))){ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);verification_hint_pos=(ImVec2){min.x,max.y+5};verification_hint_until=igGetTime()+.25;return;}
  igSetMouseCursor(ImGuiMouseCursor_NotAllowed);igBeginTooltip();
  ImVec2 pos,size;igGetCursorScreenPos(&pos);igCalcTextSize(&size,"!",NULL,false,-1);ImVec2 center={pos.x+8,pos.y+igGetTextLineHeight()*.5f};ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddCircleFilled(draw,center,8,igColorConvertFloat4ToU32((ImVec4){1,.25f,.25f,1}),20);
  ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-size.x*.5f,center.y-size.y*.5f},0xffffffff,"!",NULL);igDummy((ImVec2){16,igGetTextLineHeight()});igSameLine(0,8);
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.35f,.35f,1});igPushTextWrapPos(igGetCursorPosX()+360);igTextWrapped("%s",text);igPopTextWrapPos();igPopStyleColor(1);igEndTooltip();
}
// The floating in-game shortcuts (Create a Party, Streamer Radar): a rounded pill with a glyph in a tinted circle,
// dark glass behind so they read over the game. width 0 fits the text; right_room keeps space at the end (New bubble).
static bool hud_pill_button(const char* id,const char* glyph,const char* label,ImVec4 accent,float width,float right_room){
  ImVec2 text,icon;igCalcTextSize(&text,label,NULL,true,-1);igCalcTextSize(&icon,glyph,NULL,false,-1);
  float height=igGetFrameHeight()+6,disc=height-8;
  if(width<=0)width=4+disc+10+text.x+16+right_room;
  ImVec2 lo;igGetCursorScreenPos(&lo);bool pressed=igInvisibleButton(id,(ImVec2){width,height},0);
  bool hot=igIsItemHovered(0),held=igIsItemActive();ImVec2 hi={lo.x+width,lo.y+height};ImDrawList* draw=igGetWindowDrawList();
  float a=igGetStyle()->Alpha;ImU32 tint=igColorConvertFloat4ToU32((ImVec4){accent.x,accent.y,accent.z,(held?.55f:hot?.42f:.28f)*a});
  ImDrawList_AddRectFilled(draw,lo,hi,igColorConvertFloat4ToU32((ImVec4){.06f,.07f,.1f,(hot?.9f:.78f)*a}),height*.5f,0);
  ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){lo.x+height*.5f,lo.y+1},(ImVec2){hi.x-height*.5f,lo.y+height*.5f},0x18ffffff,0x18ffffff,0,0);
  ImDrawList_AddRect(draw,lo,hi,igColorConvertFloat4ToU32((ImVec4){accent.x,accent.y,accent.z,(hot?.95f:.6f)*a}),height*.5f,0,1.2f);
  ImVec2 centre={lo.x+4+disc*.5f,lo.y+height*.5f};ImDrawList_AddCircleFilled(draw,centre,disc*.5f,tint,24);
  ImDrawList_AddText_Vec2(draw,(ImVec2){centre.x-icon.x*.5f,centre.y-icon.y*.5f},igColorConvertFloat4ToU32((ImVec4){fminf(1,accent.x+.25f),fminf(1,accent.y+.25f),fminf(1,accent.z+.25f),a}),glyph,NULL);
  float room=width-(4+disc+10)-right_room-12;
  ImDrawList_AddText_Vec2(draw,(ImVec2){lo.x+4+disc+10+fmaxf(0,(room-text.x)*.5f),lo.y+(height-text.y)*.5f},igGetColorU32_Col(ImGuiCol_Text,hot?1:.92f),label,igFindRenderedTextEnd(label,NULL));
  if(hot)igSetMouseCursor(ImGuiMouseCursor_Hand);
  return pressed;
}
static bool colored_action(const char* label,bool green){igPushStyleColor_Vec4(ImGuiCol_Text,green?(ImVec4){.4f,1,.5f,1}:(ImVec4){1,.4f,.4f,1});igPushStyleColor_Vec4(ImGuiCol_Button,green?(ImVec4){.08f,.28f,.12f,1}:(ImVec4){.32f,.08f,.08f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,green?(ImVec4){.12f,.48f,.2f,1}:(ImVec4){.55f,.15f,.15f,1});bool clicked=igButton(label,(ImVec2){0,0});bool disabled=(igGetItemFlags()&ImGuiItemFlags_Disabled)!=0;igPopStyleColor(3);if(!green&&disabled&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetMouseCursor(ImGuiMouseCursor_NotAllowed);return clicked&&!disabled;}
static int team_members(const social_snapshot* d,social_id id) {
  const social_team* t=social_get_team(d,id);if(t&&t->member_count>0)return t->member_count;
  int count=0;for(size_t i=0;i<d->membership_count;i++)if(d->memberships[i].team_id==id)count++;return count;
}
static social_profile clan_icon(const social_team* team) {
  social_profile icon={.id=team->id,.hidden_fields=SOCIAL_HIDE_ALL,.avatar_color={.3f,.4f,.65f}};
  icon.has_avatar=team->has_icon;if(team->has_icon)memcpy(icon.avatar,team->icon,sizeof(icon.avatar));
  snprintf(icon.name,sizeof(icon.name),"%s",team->name);snprintf(icon.handle,sizeof(icon.handle),"clan");
  // What the clan wears (backend clan_decorations.go), so its picture shows its avatar effect like a player's.
  memcpy(icon.decorations,team->decorations,sizeof(icon.decorations));memcpy(icon.decoration_colors,team->decoration_colors,sizeof(icon.decoration_colors));memcpy(icon.decoration_ids,team->decoration_ids,sizeof(icon.decoration_ids));
  return icon;
}
static int team_sort=1;static bool team_sort_descending=true;
static bool team_before(const social_snapshot* d,const social_team* a,const social_team* b) {
  int comparison=team_sort==0?strcmp(a->name,b->name):team_members(d,a->id)-team_members(d,b->id);
  if(!comparison)return strcmp(a->name,b->name)<0;
  return team_sort_descending?comparison>0:comparison<0;
}
static void draw_picture_shape(const uint32_t* pixels,int w,int h,ImVec2 pos,ImVec2 size,bool round) {
  // Nothing of it on screen (a card scrolled out of its list): nothing to build.
  if(!igIsRectVisible_Vec2(pos,(ImVec2){pos.x+size.x,pos.y+size.y}))return;
  // One textured quad from the shared picture texture; a circle for the round ones.
  if(picture_atlas_draw(igGetWindowDrawList(),pixels,w,h,pos,(ImVec2){pos.x+size.x,pos.y+size.y},round?size.x*.5f:0))return;
  // old render method: one rectangle per pixel (4096 for an avatar), every
  // frame. Still what draws a picture the texture cannot hold, and each new
  // picture for the one frame before it reaches the GPU.
  ImDrawList* draw=igGetWindowDrawList();float radius=size.x*.5f;
  // Do not submit sub-pixel quads when fitting a detailed original into a popup.
  int sx=round?1:(int)fmaxf(1,ceilf(w/fmaxf(1,size.x))),sy=round?1:(int)fmaxf(1,ceilf(h/fmaxf(1,size.y)));
  for(int y=0;y<h;y+=sy)for(int x=0;x<w;x+=sx){
    int xend=x+sx<w?x+sx:w,yend=y+sy<h?y+sy:h;
    uint32_t a=pixels[y*w+x];ImVec2 start={pos.x+x*size.x/w,pos.y+y*size.y/h},end={pos.x+xend*size.x/w,pos.y+yend*size.y/h};
    if(round){float top=start.y-pos.y-size.y*.5f,bottom=end.y-pos.y-size.y*.5f;float dy=fmaxf(fabsf(top),fabsf(bottom));float span=sqrtf(fmaxf(0,radius*radius-dy*dy));start.x=fmaxf(start.x,pos.x+radius-span);end.x=fminf(end.x,pos.x+radius+span);if(end.x<=start.x)continue;}
    if(size.x>w||size.y>h){int nx=x+1<w?x+1:x,ny=y+1<h?y+1:y;uint32_t b=pixels[y*w+nx],c=pixels[ny*w+nx],d=pixels[ny*w+x];if((a|b|c|d)>>24)ImDrawList_AddRectFilledMultiColor(draw,start,end,a,b,c,d);}else if(a>>24)ImDrawList_AddRectFilled(draw,start,end,a,0,0);
  }
}
static void draw_picture(const uint32_t* pixels,int w,int h,ImVec2 pos,ImVec2 size){draw_picture_shape(pixels,w,h,pos,size,w==h);}
void ui_social_draw_picture(const uint32_t* pixels,int w,int h,float x,float y,float width,float height){draw_picture_shape(pixels,w,h,(ImVec2){x,y},(ImVec2){width,height},false);}
// Decodes a fetched original (avatar or stream preview) once per content.
// Returns its pixels, at most 512 on the longer side, or NULL.
static const uint32_t* decoded_original(const char* original,int* width,int* height){
  static uint32_t pixels[512*512];static char fingerprint[65];static int pw,ph;
  bool full=false;
  if(original&&original[0]){
    unsigned char digest[32];char hex[65];mg_sha256_ctx hash;mg_sha256_init(&hash);mg_sha256_update(&hash,(const unsigned char*)original,strlen(original));mg_sha256_final(digest,&hash);for(int k=0;k<32;k++)snprintf(hex+k*2,3,"%02x",digest[k]);
    if(strcmp(hex,fingerprint)){snprintf(fingerprint,sizeof(fingerprint),"%s",hex);pw=ph=0;size_t n=strlen(original);unsigned char* raw=malloc(n+1);size_t bytes=raw?mg_base64_decode(original,n,(char*)raw,n+1):0;int w=0,h=0,c=0;
      bool safe=bytes<=262144&&bytes&&stbi_info_from_memory(raw,(int)bytes,&w,&h,&c)&&w>0&&h>0&&w<=2048&&h<=2048&&(int64_t)w*h<=2097152;
      unsigned char* image=safe?stbi_load_from_memory(raw,(int)bytes,&w,&h,&c,4):NULL;
      if(image){float scale=fminf(1,512.0f/fmaxf(w,h));pw=fmaxf(1,roundf(w*scale));ph=fmaxf(1,roundf(h*scale));for(int y=0;y<ph;y++)for(int x=0;x<pw;x++)memcpy(&pixels[y*pw+x],image+4*((y*h/ph)*w+x*w/pw),4);}
      stbi_image_free(image);free(raw);
    }full=pw>0&&ph>0;
  }
  *width=pw;*height=ph;return full?pixels:NULL;
}
static void draw_expanded_avatar(const social_snapshot* d,const social_profile* p){
  if(!p)return;int pw=0,ph=0;const uint32_t* pixels=NULL;
  // A Discord member: their full picture straight from Discord's CDN (the server only keeps a 64 x 64 copy).
  // Without a picture hash (Discord's default picture, or an older server) the small copy is all there is.
  if(p->discord&&p->discord_user[0]&&strspn(p->discord_user,"0123456789")==strlen(p->discord_user)&&p->discord_avatar[0]&&strspn(p->discord_avatar,"a_0123456789abcdef")==strlen(p->discord_avatar)){
    char url[160];snprintf(url,sizeof(url),"https://cdn.discordapp.com/avatars/%s/%s.png?size=512",p->discord_user,p->discord_avatar);
    gif_picture* g=gif_get_kind_large(url,false,false,true);if(g&&g->state==3){pixels=g->pixels;pw=g->w;ph=g->h;}
  }else pixels=decoded_original(social_remote_avatar(&service,p->id),&pw,&ph);
  bool full=pixels!=NULL;
  ImVec2 room,pos;igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);int w=full?pw:64,h=full?ph:64;
  float scale=fmaxf(1,fminf(room.x,room.y))/(float)fmaxf(w,h);if(room.x>0&&room.y>0)scale=fminf(room.x/w,room.y/h);
  ImVec2 size={w*scale,h*scale};pos.x+=fmaxf(0,(room.x-size.x)*.5f);
  if(full||p->has_avatar)draw_picture_shape(full?pixels:p->avatar,w,h,pos,size,false);else draw_avatar(d,p,(ImVec2){pos.x+size.x*.5f,pos.y+size.y*.5f},size.x*.5f);
  igDummy(size);
}
static void upload_preview(const char* encoded,bool banner){
  if(!encoded)return;static uint32_t cached[2][SOCIAL_BANNER_W*SOCIAL_BANNER_H];static bool valid[2];int slot=banner?1:0;
  // Compare content rather than a freed allocation's address; selecting another file can reuse it.
  static char fingerprint[2][65];unsigned char digest[32];mg_sha256_ctx hash;mg_sha256_init(&hash);mg_sha256_update(&hash,(const unsigned char*)encoded,strlen(encoded));mg_sha256_final(digest,&hash);char hex[65];for(int k=0;k<32;k++)snprintf(hex+k*2,3,"%02x",digest[k]);
  if(strcmp(hex,fingerprint[slot])){snprintf(fingerprint[slot],65,"%s",hex);size_t n=strlen(encoded);unsigned char* raw=malloc(n+1);int width=0,height=0,components=0;size_t bytes=raw?mg_base64_decode(encoded,n,(char*)raw,n+1):0;bool safe=bytes&&stbi_info_from_memory(raw,(int)bytes,&width,&height,&components)&&width>0&&height>0&&width<=2048&&height<=2048&&(int64_t)width*height<=2097152;unsigned char* image=safe?stbi_load_from_memory(raw,(int)bytes,&width,&height,&components,4):NULL;valid[slot]=image!=NULL;if(valid[slot]){int w=banner?SOCIAL_BANNER_W:64,h=banner?SOCIAL_BANNER_H:64;for(int y=0;y<h;y++)for(int x=0;x<w;x++)memcpy(&cached[slot][y*w+x],image+4*((y*height/h)*width+x*width/w),4);}stbi_image_free(image);free(raw);}
  ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);ImVec2 size=banner?(ImVec2){room.x,100}:(ImVec2){80,80};if(valid[slot])draw_picture(cached[slot],banner?SOCIAL_BANNER_W:64,banner?SOCIAL_BANNER_H:64,pos,size);igDummy(size);
}
static void upload_hint(ImVec2 pos,ImVec2 size,bool hovered,bool banner){
  if(!hovered)return;ImDrawList* draw=igGetWindowDrawList();ImVec2 label;
  igCalcTextSize(&label,LocalizeText("TEXT_UPLOAD_497338E8"),NULL,false,-1);
  float scale=fminf(1,fminf(14/igGetFontSize(),fminf((size.x*.75f)/fmaxf(1,label.x),(size.y*.5f)/fmaxf(1,label.y))));label.x*=scale;label.y*=scale;
  if(banner)ImDrawList_AddRectFilled(draw,pos,(ImVec2){pos.x+size.x,pos.y+size.y},0x80000000,4,0);
  else ImDrawList_AddCircleFilled(draw,(ImVec2){pos.x+size.x/2,pos.y+size.y/2},size.x/2,0x80000000,32);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize()*scale,(ImVec2){pos.x+(size.x-label.x)/2,pos.y+(size.y-label.y)/2},0xffffffff,LocalizeText("TEXT_UPLOAD_497338E8"),NULL,0,NULL);
  igSetTooltip(banner?LocalizeText("TEXT_PNG_JPEG_UNDER_256_KB_RECOMMENDED_BANNER_RATIO_4_1_F6F23D33"):LocalizeText("TEXT_PNG_JPEG_UNDER_256_KB_A_SQUARE_IMAGE_WORKS_BEST_D92E19D9"));
}
static int my_clan_count(const social_snapshot* d,bool owned_only){if(d->self_testing)return 0;int n=0;for(size_t i=0;i<d->membership_count;i++)if(d->memberships[i].user_id==d->self_id&&(!owned_only||d->memberships[i].role==SOCIAL_CREATOR))n++;return n;}
// Testing mode, for admins, lifts what unverified accounts may not do.
static bool self_verified(const social_snapshot* d){const social_profile* p=social_get_profile(d,d->self_id);return p&&(p->verified||d->self_testing);}
// Testing Mode shows its admin as a verified VIP member on their own screen
// instead of only lifting the limits; the server is told nothing.
static bool shown_verified(const social_snapshot* d,const social_profile* p){return p&&(p->verified||(p->id==d->self_id&&d->self_testing));}
static bool shown_vip(const social_snapshot* d,const social_profile* p){return p&&(p->vip||(p->id==d->self_id&&d->self_testing));}
bool ui_social_testing_mode(void){const social_snapshot* d=social_service_get(&service);return d->available&&d->self_testing;}
bool ui_social_own_stats(uint32_t* account,int stats[6]){
  const social_snapshot* d=social_service_get(&service);const social_profile* p=d->available?social_get_profile(d,d->self_id):NULL;if(!p)return false;
  *account=p->id;stats[0]=p->deaths;stats[1]=p->total_kills;stats[2]=p->best_kills;stats[3]=p->best_score;stats[4]=p->battledome_kills;stats[5]=p->battledome_deaths;return true;
}
int ui_social_dev_feature_state(int feature){const social_snapshot* d=social_service_get(&service);const social_profile* p=d->available?social_get_profile(d,d->self_id):NULL;return p?(p->community_role>=3||(p->dev_features>>(feature-1)&1))?1:0:-1;}
bool ui_social_dev_feature_requested(int feature){const social_snapshot* d=social_service_get(&service);for(size_t i=0;d->available&&i<d->request_count;i++)if(d->requests[i].type==SOCIAL_DEV_FEATURE_REQUEST&&d->requests[i].actor_id==d->self_id&&d->requests[i].feature==feature)return true;return false;}
void ui_social_request_dev_feature(int feature){run((social_command){.action=SOCIAL_REQUEST_DEV_FEATURE,.value=feature});}
// The player's own VIP level while VIP runs: the backend's vipLevel, 1 for VIP from an older backend, 0 without.
int ui_social_vip_level(void){const social_snapshot* d=social_service_get(&service);const social_profile* p=d->available?social_get_profile(d,d->self_id):NULL;return p&&shown_vip(d,p)?(p->vip_level>0?p->vip_level:1):0;}
int ui_social_vip_state(void){const social_snapshot* d=social_service_get(&service);const social_profile* p=d->available?social_get_profile(d,d->self_id):NULL;return p?shown_vip(d,p)?1:0:-1;}
bool ui_social_self_verified(void){return self_verified(social_service_get(&service));}
const char* ui_social_token(void){return service.session.token;}
bool ui_social_is_developer(void){const social_snapshot* d=social_service_get(&service);const social_profile* p=d->available?social_get_profile(d,d->self_id):NULL;return p&&p->community_role>=3;}
void ui_social_open_profile(unsigned id){if(id)open_profile(id);}
// Pepe Run's results go to the social server as the player's own; signed out they are not counted.
void ui_social_pepe_report(int score,int seconds){
  const social_snapshot* d=social_service_get(&service);
  if(!d||!d->available||!d->self_id||score<0||seconds<0)return;
  run((social_command){.action=SOCIAL_PEPE_RUN_RESULT,.value=score,.duration_seconds=seconds>3600?3600:seconds});
}
// The global top tens (GET /v1/pepe-run/top, public), asked for every half minute while they are shown.
#define PEPE_BOARD_ROWS 10
static struct{social_https_job* job;double asked;bool loaded,times;int count[2];struct{unsigned id;char name[40];long long value;}rows[2][PEPE_BOARD_ROWS];}pepe_board;
static void pepe_board_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  double now=igGetTime();
  if(pepe_board.job&&InterlockedCompareExchange(&pepe_board.job->done,0,0)){
    social_https_job* j=pepe_board.job;pepe_board.job=NULL;
    if(j->status==200&&j->response){
      struct mg_str json=mg_str_n(j->response,j->length);
      for(int list=0;list<2;list++){pepe_board.count[list]=0;
        for(int i=0;i<PEPE_BOARD_ROWS;i++){char key[48];snprintf(key,sizeof(key),"$.%s[%d].account",list?"times":"scores",i);long id=mg_json_get_long(json,key,0);if(!id)break;
          snprintf(key,sizeof(key),"$.%s[%d].name",list?"times":"scores",i);char* name=mg_json_get_str(json,key);
          snprintf(key,sizeof(key),"$.%s[%d].value",list?"times":"scores",i);long long value=mg_json_get_long(json,key,0);
          pepe_board.rows[list][i].id=(unsigned)id;pepe_board.rows[list][i].value=value;snprintf(pepe_board.rows[list][i].name,sizeof(pepe_board.rows[list][i].name),"%s",name?name:"?");mg_free(name);pepe_board.count[list]=i+1;}}
      pepe_board.loaded=true;
    }
    social_https_release(j);
  }
  if(!pepe_board.job&&(!pepe_board.asked||now-pepe_board.asked>30)){
    char url[512];pepe_board.asked=now;
    if(social_remote_address(&service,"/v1/pepe-run/top",url,sizeof(url)))pepe_board.job=social_https_begin(url,NULL,NULL);
  }
#endif
}
static struct{social_https_job* job;double asked;}pepe_tuning;
void ui_social_pepe_tuning_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(pepe_tuning.job&&InterlockedCompareExchange(&pepe_tuning.job->done,0,0)){
    social_https_job* j=pepe_tuning.job;pepe_tuning.job=NULL;
    if(j->status==200&&j->response){
      // {"values":{"jump":430,...}}: each one, by its key.
      struct mg_str json=mg_str_n(j->response,j->length),key,value;size_t offset=0;
      struct mg_str values=mg_json_get_tok(json,"$.values");
      while(values.len&&(offset=mg_json_next(values,offset,&key,&value))>0){
        char name[40];if(key.len<2||key.len-2>=sizeof(name))continue;memcpy(name,key.buf+1,key.len-2);name[key.len-2]=0;
        char number[32];if(value.len>=sizeof(number))continue;memcpy(number,value.buf,value.len);number[value.len]=0;
        pepe_run_tuning_shipped(name,(float)atof(number));
      }
      // Paused for the public: developers play on, and BETA testers when the developers allow it ("betaPlay").
      bool paused=false,beta_play=false;mg_json_get_bool(json,"$.paused",&paused);mg_json_get_bool(json,"$.betaPlay",&beta_play);
      const social_snapshot* d=social_service_get(&service);const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;
      pepe_run_set_public_paused(paused&&!(me&&me->community_role>=3)&&!(beta_play&&d->available&&d->beta_tester));
    }
    social_https_release(j);
  }
  double now=igGetTime();
  // Every minute: a pause for the public reaches the games soon.
  if(!pepe_tuning.job&&(!pepe_tuning.asked||now-pepe_tuning.asked>60)){
    char url[512];pepe_tuning.asked=now;
    if(social_remote_address(&service,"/v1/pepe-run/tuning",url,sizeof(url)))pepe_tuning.job=social_https_begin(url,NULL,NULL);
  }
#endif
}
// Pepe Run's save with the account: fetched when the player signs in (and every two minutes, for the website's
// changes); this game's sent when it is newer (pepe_run.c decides, through the push hook).
static struct{social_https_job* job;double asked;social_id account;}pepe_save;
static void pepe_save_push(const char* json,long long rev){
  const social_snapshot* d=social_service_get(&service);
  if(!d||!d->available||!d->self_id||!sync_on(SYNC_PEPE_RUN))return;
  run((social_command){.action=(social_action)142,.text=json,.duration_seconds=rev});
}
void ui_social_pepe_sync_poll(void){
  pepe_run_set_sync(pepe_save_push);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(pepe_save.job){
    if(!InterlockedCompareExchange(&pepe_save.job->done,0,0))return;
    social_https_job* j=pepe_save.job;pepe_save.job=NULL;
    if(j->status==200&&j->response){
      // {"rev":12,"save":{...}} (save null: none yet).
      struct mg_str json=mg_str_n(j->response,j->length);
      long rev=mg_json_get_long(json,"$.rev",0);
      int length=0,at=mg_json_get(json,"$.save",&length);
      char* save=NULL;
      if(at>=0&&length>2&&j->response[at]=='{'&&(save=malloc((size_t)length+1))){memcpy(save,j->response+at,(size_t)length);save[length]=0;}
      pepe_run_sync_received(save,rev,(unsigned)pepe_save.account);
      free(save);
    }
    social_https_release(j);
    return;
  }
  const social_snapshot* d=social_service_get(&service);
  if(!d||!d->available||!d->self_id||!sync_on(SYNC_PEPE_RUN))return;
  double now=igGetTime();
  if(pepe_save.account==d->self_id&&now-pepe_save.asked<120)return;
  char url[512];pepe_save.asked=now;pepe_save.account=d->self_id;
  if(social_remote_address(&service,"/v1/pepe-run/save",url,sizeof(url)))pepe_save.job=social_https_begin(url,ui_social_token(),NULL);
#endif
}
// The favourite servers and last used names (and the name in the input), kept with the account (backend
// account_prefs.go; PC client only for now). Sent when the player logs out and at most once a day while signed in,
// not at every game close; downloaded only on a real log in, never when the game just starts signed in (what is
// on this PC may be newer than the last copy sent). app/res/user/account_prefs.txt remembers whose they are:
// "<owner> <previous owner> <last sent>": owner is the signed-in account they belong to (0 after a log out),
// previous the account that logged out last, so its leftovers are never given to another account at its log in.
#define ACCOUNT_PREFS_SIZE 8192
#define ACCOUNT_PREFS_FILE "app/res/user/account_prefs.txt"
#define ACCOUNT_PREFS_DAY 86400
static struct{
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job *get,*put;
#endif
  social_id account,owner,previous;long long sent_at;bool loaded,ready;double checked;}account_prefs;
static void account_prefs_load(void){
  if(account_prefs.loaded)return;account_prefs.loaded=true;
  FILE* f=fopen(ACCOUNT_PREFS_FILE,"r");if(!f)return;
  unsigned long long owner=0,previous=0;long long sent=0;
  if(fscanf(f,"%llu %llu %lld",&owner,&previous,&sent)>=1){account_prefs.owner=(social_id)owner;account_prefs.previous=(social_id)previous;account_prefs.sent_at=sent;}
  fclose(f);
}
static void account_prefs_store(void){
  FILE* f=fopen(ACCOUNT_PREFS_FILE,"w");if(!f)return;
  fprintf(f,"%llu %llu %lld\n",(unsigned long long)account_prefs.owner,(unsigned long long)account_prefs.previous,account_prefs.sent_at);fclose(f);
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static void account_prefs_send(const user_settings* usrs){
  static char prefs[ACCOUNT_PREFS_SIZE],body[ACCOUNT_PREFS_SIZE+16];char url[512];
  if(!service.session.token[0]||!ui_title_screen_account_prefs(usrs,prefs,sizeof(prefs))||!social_remote_address(&service,"/v1/account-prefs",url,sizeof(url)))return;
  snprintf(body,sizeof(body),"{\"prefs\":%s}",prefs);
  // A send still under way goes on by itself; only its answer is no longer waited for.
  if(account_prefs.put)social_https_release(account_prefs.put);
  account_prefs.put=social_https_begin(url,service.session.token,body);
}
#endif
// Log Out: the account sends its favourites and names one last time; they stay on this PC, no longer its.
static void account_prefs_leave(void){
  account_prefs_load();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  // Only once they are the account's own: before that this PC's could overwrite what it keeps.
  if(social_env&&account_prefs.ready&&account_prefs.account&&account_prefs.owner==account_prefs.account&&sync_on(SYNC_NICKNAME|SYNC_NAMES|SYNC_FAVORITES))account_prefs_send(&social_env->usr->usrs);
  if(account_prefs.get){social_https_release(account_prefs.get);account_prefs.get=NULL;}
  if(account_prefs.put){social_https_release(account_prefs.put);account_prefs.put=NULL;}
#endif
  if(account_prefs.owner){account_prefs.previous=account_prefs.owner;account_prefs.owner=0;account_prefs.sent_at=0;account_prefs_store();}
  account_prefs.account=0;account_prefs.ready=false;account_prefs.checked=0;
}
#include "client_data_ui.inc"
void ui_social_account_prefs_poll(void){
  // The per-account lists sync (client_data_ui.inc) takes over from the older prefs where the server has it.
  client_data_poll();if(client_data.supported==1)return;
  // Older servers only: their prefs go as one, so they stay on this PC while any of their parts is turned off.
  if(!sync_on(SYNC_NICKNAME|SYNC_NAMES|SYNC_FAVORITES))return;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  double now=igGetTime();long long clock=(long long)time(NULL);
  account_prefs_load();
  if(account_prefs.put&&InterlockedCompareExchange(&account_prefs.put->done,0,0)){
    // Lost or the server failed: tried again in an hour (a refusal waits for the next day: it would only be refused again).
    if(account_prefs.put->status==0||account_prefs.put->status>=500){account_prefs.sent_at=clock-ACCOUNT_PREFS_DAY+3600;account_prefs_store();}
    social_https_release(account_prefs.put);account_prefs.put=NULL;
  }
  const social_snapshot* d=social_service_get(&service);
  if(!social_env||!d||!d->available||!d->self_id||!service.session.token[0])return;
  user_settings* usrs=&social_env->usr->usrs;
  if(account_prefs.account!=d->self_id){
    if(account_prefs.get){social_https_release(account_prefs.get);account_prefs.get=NULL;}
    account_prefs.account=d->self_id;account_prefs.checked=0;
    // The game started signed in: what is on this PC is the account's already.
    account_prefs.ready=account_prefs.owner==d->self_id;
  }
  if(account_prefs.get){
    if(!InterlockedCompareExchange(&account_prefs.get->done,0,0))return;
    social_https_job* j=account_prefs.get;account_prefs.get=NULL;
    if(j->status==200&&j->response){
      // {"prefs":{...}}: the account's replace this PC's. {"prefs":null}, none kept yet: this PC's become the
      // account's and are sent, unless they are what another account left behind at its log out.
      struct mg_str body=mg_str_n(j->response,j->length);int length=0,at=mg_json_get(body,"$.prefs",&length);
      bool kept=at>=0&&length>1&&j->response[at]=='{';
      if(kept)ui_title_screen_apply_account_prefs(usrs,j->response+at,(size_t)length);
      else if(!account_prefs.previous||account_prefs.previous==d->self_id){account_prefs_send(usrs);}
      account_prefs.owner=d->self_id;account_prefs.sent_at=clock;account_prefs_store();account_prefs.ready=true;
    }
    account_prefs.checked=now;social_https_release(j);return;
  }
  if(!account_prefs.ready){
    // A log in: asked for at once, and again every 10 seconds while it fails.
    if(account_prefs.checked&&now-account_prefs.checked<10)return;
    char url[512];account_prefs.checked=now;
    if(social_remote_address(&service,"/v1/account-prefs",url,sizeof(url)))account_prefs.get=social_https_begin(url,service.session.token,NULL);
    return;
  }
  // Once a day while signed in (the backend saves nothing when they did not change).
  if(account_prefs.put||(account_prefs.checked&&now-account_prefs.checked<60))return;
  account_prefs.checked=now;
  if(clock-account_prefs.sent_at<ACCOUNT_PREFS_DAY&&clock>=account_prefs.sent_at)return;
  account_prefs.sent_at=clock;account_prefs_store();account_prefs_send(usrs);
#endif
}
void ui_social_pepe_tuning_ship(const char* json){
  if(!ui_social_is_developer())return;
  run((social_command){.action=(social_action)128,.value=15,.text=json});
  pepe_tuning.asked=0;
}
bool ui_social_pepe_board(ImVec2 min,ImVec2 max){
  pepe_board_poll();
  ImDrawList* draw=igGetWindowDrawList();bool clicked=false;
  ImDrawList_AddRectFilled(draw,min,max,0xd0201812,8,0);ImDrawList_AddRect(draw,min,max,0x40ffffff,8,0,1);
  float pad=8,line=igGetTextLineHeight()+3;ImVec2 back;igGetCursorScreenPos(&back);
  // The two boards, one at a time: best scores and time played.
  igSetCursorScreenPos((ImVec2){min.x+pad,min.y+pad});
  igTextColored((ImVec4){1,.85f,.35f,1},"%s",LocalizeText("TEXT_PEPE_RUN_TOP"));
  float tab_y=min.y+pad+line+2,tab_w=(max.x-min.x-pad*2-6)*.5f;
  for(int k=0;k<2;k++){
    igSetCursorScreenPos((ImVec2){min.x+pad+k*(tab_w+6),tab_y});
    bool on=pepe_board.times==(bool)k;if(on)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonActive]);
    char label[64];snprintf(label,sizeof(label),"%s##pepe_board_%d",LocalizeText(k?"TEXT_PEPE_RUN_TOP_TIME":"TEXT_PEPE_RUN_TOP_SCORE"),k);
    if(igButton(label,(ImVec2){tab_w,0}))pepe_board.times=k;
    if(on)igPopStyleColor(1);
  }
  int list=pepe_board.times?1:0;float y=tab_y+igGetFrameHeight()+6;
  if(!pepe_board.loaded||!pepe_board.count[list]){igSetCursorScreenPos((ImVec2){min.x+pad,y});igTextDisabled("%s",LocalizeText(pepe_board.loaded?"TEXT_PEPE_RUN_TOP_EMPTY":"TEXT_UPDATING_0A4E0B71"));}
  for(int i=0;i<pepe_board.count[list]&&y+line<max.y-pad;i++,y+=line){
    char value[32];long long v=pepe_board.rows[list][i].value;
    if(list)snprintf(value,sizeof(value),"%lldh %02lldm",v/3600,v/60%60);else snprintf(value,sizeof(value),"%lld",v);
    ImVec2 vs;igCalcTextSize(&vs,value,NULL,false,-1);
    ImU32 rank=i==0?0xff3cc8ff:i==1?0xffd0d0d0:i==2?0xff3c8ccd:0xffa0a8b0;
    char place[8];snprintf(place,sizeof(place),"%d",i+1);ImDrawList_AddText_Vec2(draw,(ImVec2){min.x+pad,y},rank,place,NULL);
    // The name opens their profile (and pauses the game: the caller does that).
    igSetCursorScreenPos((ImVec2){min.x+pad+22,y});igPushID_Int(i*2+list);
    float name_w=fmaxf(20,max.x-min.x-pad*2-22-vs.x-8);
    char shown[44];snprintf(shown,sizeof(shown),"%s",pepe_board.rows[list][i].name);
    if(igSelectable_Bool(shown,false,0,(ImVec2){name_w,0})){ui_social_open_profile(pepe_board.rows[list][i].id);clicked=true;}
    if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
    igPopID();
    ImDrawList_AddText_Vec2(draw,(ImVec2){max.x-pad-vs.x,y},0xffe6e6e6,value,NULL);
  }
  igSetCursorScreenPos(back);igDummy((ImVec2){0,0});
  return clicked;
}
// The Pepe Runner leaderboard (user, 2026-11-06), a board of the community boards (title_screen.c): every player's
// best Pepe Run score, with their rank, time played and, on the right, their Pepe as he looks now (GET
// /v1/pepe-run/board, public: shown signed out too). Asked for once a minute while it is shown.
#define PEPE_LEADERBOARD_ROWS 100
typedef struct{unsigned id;int rank,look[4],accessory;char name[40],handle[40];long long score,time;}pepe_leaderboard_row;
static struct{social_https_job* job;double asked;bool loaded,failed;int count;pepe_leaderboard_row rows[PEPE_LEADERBOARD_ROWS];}pepe_leaderboard;
static void pepe_leaderboard_poll(bool force){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  double now=igGetTime();
  if(pepe_leaderboard.job&&InterlockedCompareExchange(&pepe_leaderboard.job->done,0,0)){
    social_https_job* j=pepe_leaderboard.job;pepe_leaderboard.job=NULL;
    if(j->status==200&&j->response){
      struct mg_str json=mg_str_n(j->response,j->length);int n=0;
      for(int i=0;i<PEPE_LEADERBOARD_ROWS;i++){char key[64];snprintf(key,sizeof(key),"$.entries[%d].account",i);long id=mg_json_get_long(json,key,0);if(!id)break;
        pepe_leaderboard_row* r=&pepe_leaderboard.rows[n++];r->id=(unsigned)id;
        snprintf(key,sizeof(key),"$.entries[%d].rank",i);r->rank=(int)mg_json_get_long(json,key,i+1);
        snprintf(key,sizeof(key),"$.entries[%d].score",i);r->score=mg_json_get_long(json,key,0);
        snprintf(key,sizeof(key),"$.entries[%d].time",i);r->time=mg_json_get_long(json,key,0);
        static const char* const parts[4]={"shoes","pants","shirt","hat"};
        for(int k=0;k<4;k++){snprintf(key,sizeof(key),"$.entries[%d].look.%s",i,parts[k]);r->look[k]=(int)mg_json_get_long(json,key,0);}
        snprintf(key,sizeof(key),"$.entries[%d].look.acc",i);r->accessory=(int)mg_json_get_long(json,key,-1);
        snprintf(key,sizeof(key),"$.entries[%d].name",i);char* name=mg_json_get_str(json,key);snprintf(r->name,sizeof(r->name),"%s",name?name:"?");mg_free(name);
        snprintf(key,sizeof(key),"$.entries[%d].handle",i);char* handle=mg_json_get_str(json,key);snprintf(r->handle,sizeof(r->handle),"%s",handle?handle:"");mg_free(handle);}
      pepe_leaderboard.count=n;pepe_leaderboard.loaded=true;pepe_leaderboard.failed=false;
    }else pepe_leaderboard.failed=true;
    social_https_release(j);
  }
  if(!pepe_leaderboard.job&&(force||!pepe_leaderboard.asked||now-pepe_leaderboard.asked>60)){
    char url[512];pepe_leaderboard.asked=now;
    if(social_remote_address(&service,"/v1/pepe-run/board",url,sizeof(url)))pepe_leaderboard.job=social_https_begin(url,NULL,NULL);
  }
#else
  (void)force;
#endif
}
void ui_social_pepe_leaderboard(tenv* env){
  (void)env;
  bool refresh=false;
  const social_snapshot* d=social_service_get(&service);ImGuiStyle* style=igGetStyle();ImVec4 muted={.65f,.7f,.75f,1};
  unsigned self=d&&d->available?d->self_id:0;
  // The count and Refresh, centred as a pair.
  {char counted[96];snprintf(counted,sizeof(counted),LocalizeText("TEXT_PEPE_LEADERBOARD_COUNT"),pepe_leaderboard.count);
   char label[96];snprintf(label,sizeof(label),"  %s###pepe_leaderboard_refresh",LocalizeText("TEXT_REFRESH_0E916101"));
   ImVec2 size,button,room;igCalcTextSize(&size,counted,NULL,false,-1);igCalcTextSize(&button,label,strstr(label,"###"),false,-1);igGetContentRegionAvail(&room);
   igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x-style->ItemSpacing.x-button.x-style->FramePadding.x*2)*.5f));
   igAlignTextToFramePadding();igTextColored(muted,"%s",counted);igSameLine(0,-1);
   igBeginDisabled(pepe_leaderboard.job!=NULL);if(igButton(label,(ImVec2){0,0}))refresh=true;igEndDisabled();}
  pepe_leaderboard_poll(refresh);
  igSeparator();
  if(!pepe_leaderboard.count){igDummy((ImVec2){0,20});centered_heading(LocalizeText(pepe_leaderboard.loaded?"TEXT_PEPE_LEADERBOARD_EMPTY":pepe_leaderboard.failed?"TEXT_PEPE_LEADERBOARD_FAILED":"TEXT_UPDATING_0A4E0B71"),muted);return;}
  enum{COLUMNS=5};
  static const char* const columns[COLUMNS]={"#","TEXT_PLAYER_RANKING_PLAYER","TEXT_PEPE_LEADERBOARD_SCORE","TEXT_PLAYER_RANKING_PLAY_TIME","TEXT_PEPE_LEADERBOARD_LOOK"};
  float radius=igGetFontSize()*.9f,look=fmaxf(radius*2+10,igGetFontSize()*3.4f),row_height=look+4;
  if(!igBeginTable("##pepe_leaderboard",COLUMNS,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_ScrollY|ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0))return;
  igTableSetupScrollFreeze(0,1);
  for(int c=0;c<COLUMNS;c++){char label[96];snprintf(label,sizeof(label),"%s###pepe_leaderboard_column_%d",c?LocalizeText(columns[c]):columns[c],c);
   igTableSetupColumn(label,c==0||c==4?ImGuiTableColumnFlags_WidthFixed:ImGuiTableColumnFlags_WidthStretch,c==0?igGetFontSize()*2.2f+16:c==4?look+style->CellPadding.x*2:c==1?3:1,0);}
  igTableHeadersRow();
  for(int i=0;i<pepe_leaderboard.count;i++){
   pepe_leaderboard_row* r=&pepe_leaderboard.rows[i];bool own=self&&r->id==self;
   const social_profile* p=d&&d->available?social_get_profile(d,r->id):NULL;
   igTableNextRow(0,row_height);
   if(own)igTableSetBgColor(ImGuiTableBgTarget_RowBg0,0x40ffb060,-1);
   if(r->rank<=3)ranking_row_strip(r->rank-1,place_tier(r->rank-1),row_height);else igTableSetColumnIndex(0);
   place_mark(r->rank-1,row_height,false);
   igTableSetColumnIndex(1);
   {ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();float text_x=at.x,line=igGetTextLineHeight();
    if(p){draw_avatar(d,p,(ImVec2){at.x+radius,at.y+row_height*.5f},radius);text_x+=radius*2+8;}
    ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+row_height*.5f-line},own?0xff80ffb0:0xffffffff,r->name,NULL);
    char handle[48];snprintf(handle,sizeof(handle),"@%s",r->handle);ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+row_height*.5f},0xffa0a8b0,handle,NULL);
    // Known here (signed in): the cell opens the player's profile, as on Player Ranking.
    if(p){ImVec2 name_size,cell;igCalcTextSize(&name_size,r->name,NULL,false,-1);igGetContentRegionAvail(&cell);
     igPushID_Int((int)r->id);bool clicked=igInvisibleButton("##pepe_leaderboard_profile",(ImVec2){fmaxf(1,fminf(cell.x,text_x-at.x+name_size.x+40)),row_height},0);igPopID();
     if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);ImDrawList_AddLine(draw,(ImVec2){text_x,at.y+row_height*.5f-1},(ImVec2){text_x+name_size.x,at.y+row_height*.5f-1},own?0xff80ffb0:0xffffffff,1);}
     if(clicked){social_open=true;open_profile(r->id);igCloseCurrentPopup();}}}
   igTableSetColumnIndex(2);igSetCursorPosY(igGetCursorPosY()+(row_height-igGetTextLineHeight())*.5f);
   {char value[32];snprintf(value,sizeof(value),"%lld",r->score);if(r->rank<=3)igTextColored(achievement_tier_color(place_tier(r->rank-1)),"%s",value);else igTextColored((ImVec4){.55f,.85f,1,1},"%s",value);}
   igTableSetColumnIndex(3);igSetCursorPosY(igGetCursorPosY()+(row_height-igGetTextLineHeight())*.5f);
   {char value[48];duration(r->time,value,sizeof(value));igTextUnformatted(value,NULL);}
   // Their Pepe, on the right, as the game dresses him.
   igTableSetColumnIndex(4);
   {ImVec2 at;igGetCursorScreenPos(&at);pepe_run_draw_look(igGetWindowDrawList(),(ImVec2){at.x,at.y+2},(ImVec2){at.x+look,at.y+2+look},r->look,r->accessory);igDummy((ImVec2){look,row_height});}
  }
  igEndTable();
}
// A player's profile card (picture, name, handle, badges), width wide; a click opens their profile. note: under the
// handle instead of it, when given. Only a name when their profile is not known here.
void ui_social_user_card(unsigned id,const char* name,float width,const char* note){
  const social_snapshot* d=social_service_get(&service);const social_profile* p=d&&d->available?social_get_profile(d,id):NULL;
  if(!p){igTextColored((ImVec4){.55f,.8f,1,1},"%s",name&&name[0]?name:"?");if(note&&note[0]){igSameLine(0,-1);igTextDisabled("·  %s",note);}return;}
  char subtitle[SOCIAL_TEXT];snprintf(subtitle,sizeof(subtitle),"@%s%s%s",p->handle,note&&note[0]?"  ·  ":"",note?note:"");
  igPushID_Int((int)id);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});
  if(ui_social_begin_child("##user_card_box",(ImVec2){width,fmaxf(54,igGetFontSize()*2+18)+4},0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){card_plain=true;if(user_card(d,p,subtitle))open_profile(id);card_plain=false;}
  igPopStyleColor(1);
  igEndChild();igPopID();
}
// Unread notifications of a type, and marking them read.
int ui_social_unread_notices(int type){const social_snapshot* d=social_service_get(&service);int n=0;if(!d||!d->available)return 0;for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].recipient_id==d->self_id&&!d->notices[i].read&&(int)d->notices[i].type==type)n++;return n;}
void ui_social_read_notices(int type){const social_snapshot* d=social_service_get(&service);if(!d||!d->available)return;for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].recipient_id==d->self_id&&!d->notices[i].read&&(int)d->notices[i].type==type)run((social_command){.action=SOCIAL_MARK_READ,.item_id=d->notices[i].id});}
// A thumbtack, drawn (no font's pin looks right): its round head at the top, its point at the bottom, size tall.
void ui_draw_pin(ImDrawList* draw,ImVec2 at,float size,ImU32 color){
  // A pushpin leaning to the right: its cap, its body, the wide collar and the needle, turned 35 degrees.
  float c=cosf(.61f),sn=sinf(.61f),cx=at.x+size*.5f,cy=at.y+size*.5f;
  #define PIN(x,y) (ImVec2){cx+((x)-.5f)*size*c-((y)-.5f)*size*sn,cy+((x)-.5f)*size*sn+((y)-.5f)*size*c}
  ImVec2 cap[4]={PIN(.3f,0),PIN(.7f,0),PIN(.7f,.14f),PIN(.3f,.14f)};
  ImVec2 body[4]={PIN(.38f,.14f),PIN(.62f,.14f),PIN(.66f,.5f),PIN(.34f,.5f)};
  ImVec2 collar[4]={PIN(.16f,.5f),PIN(.84f,.5f),PIN(.84f,.62f),PIN(.16f,.62f)};
  ImDrawList_AddConvexPolyFilled(draw,cap,4,color);
  ImDrawList_AddConvexPolyFilled(draw,body,4,color);
  ImDrawList_AddConvexPolyFilled(draw,collar,4,color);
  ImDrawList_AddLine(draw,PIN(.5f,.62f),PIN(.5f,1),color,fmaxf(1.2f,size*.08f));
  #undef PIN
}
// A comment section's answer: the clan emojis ("emojis") and stickers ("stickers") its comments hold, learned so
// ui_social_comment draws them (backend comment_extras.go). Every comment or chat section outside the snapshot's chats
// passes its answer here and asks with emoji=1.
void ui_social_comment_extras(const char* body,size_t length){
  if(!body||!length)return;
  struct mg_str json=mg_str_n(body,length),list=mg_json_get_tok(json,"$.emojis"),e;
  for(size_t at=0;(at=mg_json_next(list,at,NULL,&e))>0;){social_clan_emoji x={0};double v=0;
    if(mg_json_get_num(e,"$.id",&v))x.id=(social_id)v;v=0;if(mg_json_get_num(e,"$.team",&v))x.team=(social_id)v;
    char* s=mg_json_get_str(e,"$.name");if(s){snprintf(x.name,sizeof(x.name),"%s",s);mg_free(s);}s=mg_json_get_str(e,"$.hash");if(s){snprintf(x.hash,sizeof(x.hash),"%s",s);mg_free(s);}
    s=mg_json_get_str(e,"$.tag");if(s){snprintf(x.tag,sizeof(x.tag),"%s",s);mg_free(s);}mg_json_get_bool(e,"$.public",&x.is_public);
    if(x.id&&x.name[0]&&strlen(x.hash)==16)clan_emoji_learn(&x);}
  list=mg_json_get_tok(json,"$.stickers");
  for(size_t at=0;(at=mg_json_next(list,at,NULL,&e))>0;){social_sticker x={0};double v=0;
    if(mg_json_get_num(e,"$.id",&v))x.id=(social_id)v;v=0;if(mg_json_get_num(e,"$.owner",&v))x.owner=(social_id)v;
    char* s=mg_json_get_str(e,"$.name");if(s){snprintf(x.name,sizeof(x.name),"%s",s);mg_free(s);}s=mg_json_get_str(e,"$.hash");if(s){snprintf(x.hash,sizeof(x.hash),"%s",s);mg_free(s);}
    mg_json_get_bool(e,"$.animated",&x.animated);mg_json_get_bool(e,"$.public",&x.is_public);mg_json_get_bool(e,"$.removed",&x.removed);mg_json_get_bool(e,"$.mine",&x.mine);mg_json_get_bool(e,"$.own",&x.own);mg_json_get_bool(e,"$.fav",&x.fav);
    if(x.id)sticker_learn(&x);}
}
// A comment's text to send: each :name: the player has a clan emoji for becomes <:name:id>, as in the chats.
const char* ui_social_comment_text(const char* text){const social_snapshot* d=social_service_get(&service);return d?clan_emoji_send_text(d,text):text;}
// A comment (Clip Repository, and any later comment section) as a chat message is drawn: the author's picture, name
// (with their clan tag) and time, then the text with its clan emojis, a GIF shown as one, or its sticker.
static void social_comment_draw(unsigned author,const char* name,const char* text,const social_censor* censor,size_t censor_count,unsigned sticker,long long created,bool pinned,bool edited,float width,const char* effect,const social_message* media,bool pending,social_id row){
  const social_snapshot* d=social_service_get(&service);
  const social_profile* p=d?social_get_profile(d,author):NULL;
  ImVec2 at;igGetCursorScreenPos(&at);
  if(igInvisibleButton("##comment_avatar",(ImVec2){36,36},0)&&author)open_profile(author);
  if(p)draw_avatar(d,p,(ImVec2){at.x+16,at.y+16},16);
  else{ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){at.x+16,at.y+16},16,0xff5a4a3a,24);char first[2]={name&&name[0]?(char)toupper((unsigned char)name[0]):'?',0};ImVec2 s;igCalcTextSize(&s,first,NULL,false,-1);ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+16-s.x*.5f,at.y+16-s.y*.5f},0xffffffff,first,NULL);}
  igSameLine(0,8);igBeginGroup();
  igPushTextWrapPos(igGetCursorPosX()+fmaxf(1,width-52));
  if(p){char display[140];chat_display_name(d,author,display,sizeof(display));igPushStyleColor_Vec4(ImGuiCol_Text,chat_name_color(d,SOCIAL_GLOBAL,0,author));global_user_link(d,author,display);igPopStyleColor(1);}
  else igTextColored((ImVec4){.55f,.8f,1,1},"%s",name&&name[0]?name:"?");
  if(pinned){igSameLine(0,10);ImVec2 pin;igGetCursorScreenPos(&pin);float h=igGetTextLineHeight();ui_draw_pin(igGetWindowDrawList(),(ImVec2){pin.x,pin.y+1},h-2,0xff5cc4ed);igDummy((ImVec2){h,h});igSameLine(0,3);igTextColored((ImVec4){.93f,.77f,.36f,1},"%s",LocalizeText("TEXT_CLIP_PINNED"));}
  igSameLine(0,-1);char stamp[32];date_text((time_t)created,stamp,sizeof(stamp));igTextDisabled("%s%s%s",stamp,edited?"  ·  ":"",edited?LocalizeText("TEXT_CLIP_EDITED"):"");
  if(pending){igSameLine(0,5);draw_pending_clock();}
  char gif[SOCIAL_TEXT];
  if(media && media->image.name[0]) chat_image_message(media,fmaxf(1,width-52));
  else if(media && media->voice.name[0]) chat_voice_message(media,fmaxf(1,width-52));
  else if(sticker)sticker_show(sticker_by_id(d,sticker),sticker);
  else if(text&&gif_message_address(text,gif,sizeof(gif)))gif_message(gif);
  else if(d&&text&&(strstr(text,"<:")||fx_enabled()||(censor&&censor_count))){
    // Comments get the chat effects too (a key of their author, time and text).
    uint64_t key=0xC0FFEE00ull^row;
    fx_begin(d,key,created,effect?CHAT_FX_CLAN:CHAT_FX_COMMENTS,author,effect);censor_begin(censor,censor_count,key);draw_rich_text(d,text,NULL,false,(link_source){author,0,-1},fmaxf(1,width-52));fx_end();censor_end();}
  else igTextWrapped("%s",text?text:"");
  igPopTextWrapPos();igEndGroup();
}
void ui_social_comment(unsigned author,const char* name,const char* text,const social_censor* censor,size_t count,unsigned sticker,long long created,bool pinned,bool edited,float width,bool pending,social_id row){
  social_comment_draw(author,name,text,censor,count,sticker,created,pinned,edited,width,NULL,NULL,pending,row);
}
// A chat's composer for any text (Clip Repository comments): the field, the emoji, sticker and GIF pickers, and Send.
// input holds SOCIAL_TEXT bytes. 1 when the text is to be sent (input then holds it with its clan emojis as
// <:name:id>), 2 when a GIF was picked (gif: its "<gif>…</gif>" message), 3 when a sticker was (*sticker: its id).
// sticker_key: the New bubble of the sticker button, added later to that section (registered in settings.c).
static int social_comment_compose(const char* id,char* input,char* gif_text,size_t gif_size,unsigned* sticker,const char* sticker_key,bool enabled,bool media,const char* hint,const char* send_label,bool focus){
  // Two slots: a section's comment field and its reply field show at once.
  static mention_picker_state pickers[2];static int picker_frame[2];
  igPushID_Str(id);
  ImGuiID key=igGetID_Str("##composer");int slot=pickers[0].id==key?0:pickers[1].id==key?1:picker_frame[0]<=picker_frame[1]?0:1;
  mention_picker_state* p=&pickers[slot];picker_frame[slot]=igGetFrameCount();
  if(p->id!=key){memset(p,0,sizeof(*p));p->id=key;}
  bool emoji=emoji_category_count()>0;int result=0;
  igBeginDisabled(!enabled);
  ImVec2 room;igGetContentRegionAvail(&room);
  float picker_side=fminf(igGetFrameHeight()*ui_social_button_scale(),fmaxf(igGetFrameHeight(),room.x*.25f));
  igSetNextItemWidth(-90-(emoji?picker_side+igGetStyle()->ItemSpacing.x:0));
  if(p->insert[0]||focus)igSetKeyboardFocusHere(0);
  bool send=igInputTextWithHint("##comment",LocalizeText(hint),input,SOCIAL_TEXT,ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_CallbackAlways|ImGuiInputTextFlags_CallbackHistory|ImGuiInputTextFlags_CallbackCompletion,mention_input_callback,p);
  bool active=igIsItemActive();ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);
  if(send&&p->valid&&p->ready&&p->count&&!p->dismissed){mention_choose(p,social_service_get(&service));send=false;}
  // The chat picker: emojis, GIFs and (when the section takes them) stickers, one window as in the chats.
  if(emoji){igSameLine(0,-1);char gif[SOCIAL_TEXT];social_id picked=0;
    int got=chat_picker(social_service_get(&service),input,p,media,SOCIAL_GLOBAL,0,0,!enabled,&picked,sticker_key,gif,sizeof(gif),picker_side);
    if(got==CHAT_PICKED_GIF&&enabled&&snprintf(gif_text,gif_size,"<gif>%s</gif>",gif)<(int)gif_size)result=2;
    else if(got==CHAT_PICKED_STICKER&&sticker&&picked&&enabled){*sticker=(unsigned)picked;result=3;}}
  igSameLine(0,-1);
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.18f,.45f,.8f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.24f,.55f,.92f,1});
  send|=igButton(LocalizeLabel(send_label),(ImVec2){80,0});
  igPopStyleColor(2);
  igEndDisabled();
  if(enabled)draw_mention_picker(p,social_service_get(&service),low,high,active);
  if(send&&input[0]&&enabled&&!result){const social_snapshot* d=social_service_get(&service);if(d){char out[SOCIAL_TEXT];snprintf(out,sizeof(out),"%s",clan_emoji_send_text(d,input));snprintf(input,SOCIAL_TEXT,"%s",out);}result=1;}
  if(!input[0]){p->valid=false;p->ready=false;}
  igPopID();
  return result;
}
int ui_social_comment_composer(const char* id,char* input,char* gif_text,size_t gif_size,unsigned* sticker,const char* sticker_key,bool enabled){
  return social_comment_compose(id,input,gif_text,gif_size,sticker,sticker_key,enabled,true,"TEXT_CLIP_COMMENT_HINT","TEXT_CLIP_COMMENT_SEND",false);
}
int ui_social_comment_reply_composer(const char* id,char* input,char* gif_text,size_t gif_size,unsigned* sticker,const char* sticker_key,bool enabled,bool focus){
  return social_comment_compose(id,input,gif_text,gif_size,sticker,sticker_key,enabled,true,"TEXT_CLIP_REPLY_HINT","TEXT_CLIP_REPLY_SEND",focus);
}
// Comment reactions, translation and the hover row (2026-12-08). A comment is drawn through a social_message copy so
// the chats' reaction chips, picker and translation lines work on it as they are. Its translation goes by id with the
// top bit set, so it never meets a chat message's.
#define COMMENT_REACT_KEY (UINT64_C(1)<<62)
static social_message comment_selected;
static ui_comment_react_fn comment_react;
static social_id comment_translation_id(unsigned id){return (social_id)id|0x80000000u;}
void ui_social_comment_reactions_read(const char* item,size_t length,ui_comment_reactions* out){
  memset(out,0,sizeof(*out));
  struct mg_str list=mg_json_get_tok(mg_str_n(item,length),"$.reactions"),e;
  for(size_t at=0;out->count<sizeof(out->list)/sizeof(out->list[0])&&(at=mg_json_next(list,at,NULL,&e))>0;){
    __typeof__(out->list[0])* r=&out->list[out->count];double v=0;
    char* s=mg_json_get_str(e,"$.emoji");if(!s)continue;snprintf(r->emoji,sizeof(r->emoji),"%s",s);mg_free(s);
    if(mg_json_get_num(e,"$.count",&v))r->count=(unsigned)v;mg_json_get_bool(e,"$.mine",&r->mine);
    for(unsigned k=0;k<3;k++){char path[16];snprintf(path,sizeof(path),"$.users[%u]",k);v=0;if(!mg_json_get_num(e,path,&v))break;r->users[r->user_count++]=(unsigned)v;}
    out->count++;}
}
static bool comment_translatable(const ui_comment_info* c){char gif[SOCIAL_TEXT];return c->text&&c->text[0]&&!c->sticker&&!gif_message_address(c->text,gif,sizeof(gif));}
static bool comment_foreign(const ui_comment_info* c){if(!c->lang||!c->lang[0]||c->author==ui_social_self_id()||!comment_translatable(c))return false;char own[8];translate_own_language(own,sizeof(own));return strcmp(own,c->lang)!=0;}
static social_message* comment_message(const ui_comment_info* c){
  static social_message m;memset(&m,0,sizeof(m));
  m.id=c->id;m.sender_id=c->author;m.sticker=c->sticker;m.channel=SOCIAL_GLOBAL;
  snprintf(m.text,sizeof(m.text),"%s",c->text?c->text:"");if(c->lang)snprintf(m.lang,sizeof(m.lang),"%s",c->lang);
  if(c->reactions)for(unsigned i=0;i<c->reactions->count&&i<SOCIAL_REACTIONS;i++){
    snprintf(m.reactions[i].emoji,sizeof(m.reactions[i].emoji),"%s",c->reactions->list[i].emoji);m.reactions[i].count=c->reactions->list[i].count;m.reactions[i].mine=c->reactions->list[i].mine;
    m.reactions[i].user_count=c->reactions->list[i].user_count;for(unsigned k=0;k<m.reactions[i].user_count;k++)m.reactions[i].users[k]=c->reactions->list[i].users[k];m.reaction_count++;}
  // The picker reads the comment it was opened on from here.
  if(react_key==COMMENT_REACT_KEY&&react_target==m.id)comment_selected=m;
  return &m;
}
static void comment_react_send(const social_message* m,const char* emoji){
  if(!comment_react)return;
  bool mine=false,there=false;for(size_t i=0;i<m->reaction_count;i++)if(!strcmp(m->reactions[i].emoji,emoji)){there=true;mine=m->reactions[i].mine;}
  if(!mine&&!there&&m->reaction_count>=SOCIAL_REACTIONS)return;
  comment_react(m->id,emoji,mine);
  if(!mine){react_recent_add(emoji);if(!strncmp(emoji,"<:",2))ui_settings_mark_seen("REACTION_CLAN_EMOJIS");}
}
void ui_social_comment_footer(const ui_comment_info* c,bool can_react,float width,ui_comment_react_fn react){
  const social_snapshot* d=social_service_get(&service);if(!d)return;
  comment_react=react;
  social_message* m=comment_message(c);
  if(comment_translatable(c)){m->id=comment_translation_id(c->id);translation_lines(d,m,width);m->id=c->id;}
  reaction_chips(d,m,COMMENT_REACT_KEY,can_react,width,comment_react_send);
}
float ui_social_comment_actions_width(bool can_react,bool can_reply){return (can_reply?22.f:0)+(can_react?22.f:0)+28.f;}
bool ui_social_comment_actions(const ui_comment_info* c,float right,float y,bool show,bool discover,bool can_react,bool can_reply,ui_comment_react_fn react){
  const social_snapshot* d=social_service_get(&service);if(!d)return false;
  comment_react=react;
  float h=igGetFrameHeight(),x=right,bubble_y=y+2;bool replied=false;
  // The New bubbles one at a time, on the comment that discovers them: Reply, then reactions, then translate.
  const char* bubble=!discover?NULL:can_reply&&!ui_settings_seen("CLIP_COMMENT_REPLY")?"CLIP_COMMENT_REPLY":can_react&&!ui_settings_seen("CLIP_COMMENT_REACTIONS")?"CLIP_COMMENT_REACTIONS":comment_translatable(c)&&!ui_settings_seen("CLIP_COMMENT_TRANSLATE")?"CLIP_COMMENT_TRANSLATE":NULL;
  bool picking=react_key==COMMENT_REACT_KEY&&react_target==c->id&&igIsPopupOpen_Str("##reaction_picker",ImGuiPopupFlags_AnyPopupId);
  if(can_reply){x-=22;
    if(show||bubble){igSetCursorScreenPos((ImVec2){x,y});
      if(igInvisibleButton("##comment_reply",(ImVec2){20,h},0)){replied=true;ui_settings_mark_seen("CLIP_COMMENT_REPLY");}
      bool hot=igIsItemHovered(0);if(hot)igSetTooltip("%s",LocalizeText("TEXT_CLIP_REPLY_TOOLTIP"));float icon=fminf(14,h);
      draw_reply_arrow(igGetWindowDrawList(),(ImVec2){x+10-icon*.5f,y+(h-icon)*.5f},icon,hot?0xffffffff:0xffbbbbbb);
      if(bubble&&!strcmp(bubble,"CLIP_COMMENT_REPLY"))ui_settings_new_bubble_for(x-ui_settings_new_bubble_width()-2,bubble_y,h-4,bubble);}}
  if(can_react){x-=22;
    if(show||picking||bubble){igSetCursorScreenPos((ImVec2){x,y});
      bool open=igInvisibleButton("##comment_react",(ImVec2){20,h},0),hot=igIsItemHovered(0);if(hot)igSetTooltip("%s",LocalizeText("TEXT_REACTION_ADD"));
      float icon=fminf(16,h);draw_add_reaction(igGetWindowDrawList(),(ImVec2){x+10-icon*.5f,y+(h-icon)*.5f},icon,hot?0xffffffff:0xffbbbbbb,igGetColorU32_Col(ImGuiCol_WindowBg,1));
      if(open){react_target=c->id;react_key=COMMENT_REACT_KEY;react_open=true;react_pos=(ImVec2){x+20,y+h};comment_message(c);ui_settings_mark_seen("CLIP_COMMENT_REACTIONS");}
      if(bubble&&!strcmp(bubble,"CLIP_COMMENT_REACTIONS"))ui_settings_new_bubble_for(x-ui_settings_new_bubble_width()-2,bubble_y,h-4,bubble);}}
  if(comment_translatable(c)){x-=28;
    social_id tid=comment_translation_id(c->id);chat_translation* t=translation_of(tid,c->text);bool foreign=comment_foreign(c),showing=t&&t->shown;
    if(show||foreign||showing||bubble){igSetCursorScreenPos((ImVec2){x,y});
      if(translate_icon_button(26,h,foreign,showing,c->lang?c->lang:"")){translate_toggle(tid,c->text,c->lang?c->lang:"");ui_settings_mark_seen("CLIP_COMMENT_TRANSLATE");}
      if(bubble&&!strcmp(bubble,"CLIP_COMMENT_TRANSLATE"))ui_settings_new_bubble_for(x-ui_settings_new_bubble_width()-2,bubble_y,h-4,bubble);}}
  return replied;
}
void ui_social_comment_picker(void){
  const social_snapshot* d=social_service_get(&service);
  if(d&&react_key==COMMENT_REACT_KEY&&comment_selected.id==react_target)reaction_picker(d,COMMENT_REACT_KEY,&comment_selected,comment_react_send);
}
unsigned ui_social_active_clan(void){const social_snapshot* d=social_service_get(&service);const social_profile* p=d&&d->available?social_get_profile(d,d->self_id):NULL;return p?(unsigned)p->active_team_id:0;}
// The player's activated clan (a membership that is not suspended): its tag and name.
bool ui_social_current_clan(char* tag,size_t tag_size,char* name,size_t name_size){
 if(tag_size)tag[0]=0;if(name_size)name[0]=0;
 const social_snapshot* d=social_service_get(&service);const social_profile* p=d&&d->available?social_get_profile(d,d->self_id):NULL;
 const social_team* t=p&&p->active_team_id?social_get_team(d,p->active_team_id):NULL;const social_membership* m=t?social_get_membership(d,t->id,d->self_id):NULL;
 if(!t||!m||social_is_suspended(m))return false;
 if(tag_size)snprintf(tag,tag_size,"%s",t->tag[0]?t->tag:t->name);if(name_size)snprintf(name,name_size,"%s",t->name);return true;
}
unsigned ui_social_self_id(void){const social_snapshot* d=social_service_get(&service);return d&&d->available?(unsigned)d->self_id:0;}
unsigned ui_social_session_id(void){return service.session.token[0]?(unsigned)service.session.user_id:0;}
// A clip of the Clip Repository shared in a chat (action 134): channel and target as a message's.
void ui_social_share_clip(const char* key,int channel,unsigned target){social_command c={.action=SOCIAL_SHARE_CLIP,.channel=(social_channel)channel,.code=key};if(channel==SOCIAL_TEAM)c.team_id=target;else if(channel==SOCIAL_DM)c.user_id=target;run(c);}
int ui_social_verified_state(void){const social_snapshot* d=social_service_get(&service);if(!d->available||!social_get_profile(d,d->self_id))return -1;return self_verified(d)?1:0;}
static int my_clan_limit(const social_snapshot* d){return self_verified(d)?2:1;}
static bool application_sent(const social_snapshot* d,social_id clan){for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_APPLICATION&&d->requests[i].team_id==clan&&d->requests[i].actor_id==d->self_id)return true;return false;}
static void clan_apply_button(const social_snapshot* d,const social_team* t){
 bool pending=application_sent(d,t->id),joined=social_get_membership(d,t->id,d->self_id)!=NULL;
 igBeginDisabled(joined||pending||t->pending_review||t->private_clan||my_clan_count(d,false)>=my_clan_limit(d));
 // Apply in green; once sent it is an ordinary greyed-out button.
 if(pending?igButton(LocalizeLabel("TEXT_APPLICATION_SENT_96481B77"),(ImVec2){0,0}):colored_action(LocalizeLabel("TEXT_APPLY_31E392D1"),true))run((social_command){.action=SOCIAL_JOIN_TEAM,.team_id=t->id});igEndDisabled();
 if(my_clan_count(d,false)>=my_clan_limit(d)&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(self_verified(d)?"TEXT_YOU_CAN_BELONG_TO_AT_MOST_TWO_CLANS_91BB5324":"TEXT_UNVERIFIED_CLAN_LIMIT"));
}
// A picture file, base64-encoded: PNG/JPEG up to 256 KB, and for a profile picture also GIF up to 1 MB
// (the server keeps its first frame, and for a VIP member the animation).
// A limit of its own for the next pick (the Config Repository's screenshots), else the server's for the category.
static int choose_image_bytes;
static char* choose_image(bool gif){return choose_image_limit(gif,gif?2:0);}
static char* choose_image_limit(bool gif,int category) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  wchar_t path[1024]={0},filter[256]={0};LocalizeNativeText(gif?"TEXT_IMAGE_FILE_TYPE_GIF":"TEXT_IMAGE_FILE_TYPE",filter,200);size_t index=wcslen(filter)+1;wcscpy(filter+index,gif?L"*.png;*.jpg;*.jpeg;*.gif":L"*.png;*.jpg;*.jpeg");OPENFILENAMEW dlg={0};dlg.lStructSize=sizeof(dlg);dlg.lpstrFile=path;dlg.nMaxFile=1024;dlg.lpstrFilter=filter;dlg.Flags=OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!native_open_file(&dlg))return NULL;
  FILE* f=_wfopen(path,L"rb");if(!f)return NULL;fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
  unsigned char head[6]={0};bool is_gif=gif&&fread(head,1,6,f)==6&&!memcmp(head,"GIF8",4);rewind(f);
  int configured_limit=choose_image_bytes>0?choose_image_bytes:service.cache.upload_limits[category];if(configured_limit<=0)configured_limit=gif?1048576:262144;
  if(size<=0||size>configured_limit){fclose(f);char error[200];snprintf(error,sizeof(error),LocalizeText("TEXT_UPLOAD_CONFIG_LIMIT"),configured_limit/1024);show_toast(error,true);return NULL;}
  unsigned char* raw=malloc((size_t)size);char* out=malloc(4*((size_t)size+2)/3+1);
  if(!raw||!out){free(raw);free(out);fclose(f);return NULL;}
  bool read=fread(raw,1,(size_t)size,f)==(size_t)size;fclose(f);
  if(!read){free(raw);free(out);return NULL;}mg_base64_encode(raw,(size_t)size,out,4*((size_t)size+2)/3+1);free(raw);
  // Without VIP a GIF does not move: said before it is sent.
  if(is_gif){const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);if(!me||!me->vip)show_toast(LocalizeText("TEXT_AVATAR_GIF_FROZEN"),false);}
  return out;
#else
  (void)gif;show_toast(LocalizeText("TEXT_IMAGE_PICKER_IS_CURRENTLY_AVAILABLE_IN_THE_WINDOWS_BUI_F933F8BE"),true);return NULL;
#endif
}
static char* choose_clan_image(void){return choose_image(false);}

static void upload_profile_picture(void) {
  char* image=choose_image(true);
  if(image){run((social_command){.action=SOCIAL_SET_AVATAR,.asset=image});free(image);}
}

#if defined(_WIN32) || defined(__ANDROID__)
static social_id snakeatar_account;
static social_https_job* snakeatar_job;
#ifdef _WIN32
static bool snakeatar_open_next;
static double snakeatar_started;
#endif

static bool snakeatar_allowed(void) {
  return service.session.user_id==snakeatar_account&&ui_social_is_developer();
}

static void finish_snakeatar(const char* reply) {
  snakeatar_open=false;
  if(snakeatar_job){
    InterlockedExchange(&snakeatar_job->cancelled,1);
    social_https_release(snakeatar_job);
    snakeatar_job=NULL;
  }
#ifdef _WIN32
  stream_player_snakeatar_close();
#elif defined(__ANDROID__)
  native_snakeatar_close();
#endif
  if(!reply||!snakeatar_allowed())return;
  if(!strcmp(reply,"custom")||!strcmp(reply,"unavailable"))upload_profile_picture();
  else if(!strncmp(reply,"png:",4)){
    const char* encoded=reply+4;
    size_t size=strlen(encoded);
    if(size<=262144&&size%4==0&&!strncmp(encoded,"iVBORw0KGgo",11)&&
       strspn(encoded,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")==size)
      run((social_command){.action=SOCIAL_SET_AVATAR,.asset=encoded});
  }
}
#endif

static void choose_profile_picture(void) {
#if defined(_WIN32) || defined(__ANDROID__)
  if(snakeatar_open)return;
  if(ui_social_is_developer()){
    char url[512];
    if(service.session.user_id&&social_remote_address(&service,"/v1/dev-snakeatar",url,sizeof(url)))
      snakeatar_job=social_https_begin_limit(url,ui_social_token(),NULL,1048576);
    if(snakeatar_job){snakeatar_open=true;snakeatar_account=service.session.user_id;return;}
  }
#endif
  upload_profile_picture();
}

static void draw_snakeatar_picker(tenv* env) {
#if defined(_WIN32) || defined(__ANDROID__)
  if(!snakeatar_open)return;
  if(snakeatar_job){
    if(!snakeatar_allowed()){finish_snakeatar(NULL);return;}
    if(!InterlockedCompareExchange(&snakeatar_job->done,0,0))return;
    social_https_job* job=snakeatar_job;
    snakeatar_job=NULL;
    bool loaded=job->status==200&&job->length&&job->response&&strlen(job->response)==job->length;
#ifdef _WIN32
    if(loaded)loaded=stream_player_snakeatar_begin(job->response);
    if(loaded){snakeatar_open_next=true;snakeatar_started=igGetTime();}
#else
    if(loaded)loaded=native_snakeatar_open(job->response,job->length);
#endif
    social_https_release(job);
    if(!loaded){finish_snakeatar("unavailable");return;}
  }
#endif
#ifdef _WIN32
  const char* popup=LocalizeLabel("TEXT_SNAKEATAR");
  if(snakeatar_open_next){igOpenPopup_Str(popup,0);snakeatar_open_next=false;}
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(1050,viewport->Size.x-16),fminf(840,viewport->Size.y-16)},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,8}));
  bool open=true;
  if(igBeginPopupModal(popup,&open,ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings)){
    bool ready=stream_player_snakeatar_ready();
    if(ready&&snakeatar_allowed())ui_settings_mark_seen("PROFILE_SNAKEATAR");
    char* reply=stream_player_snakeatar_take();
    if(!open||reply||!snakeatar_allowed()){
      igCloseCurrentPopup();finish_snakeatar(open?reply:NULL);
    }else if(stream_player_state()==STREAM_PLAYER_FAILED||(!ready&&igGetTime()-snakeatar_started>15)){
      igTextWrapped("%s",LocalizeText("TEXT_SNAKEATAR_UNAVAILABLE"));
      if(igButton(LocalizeLabel("TEXT_SNAKEATAR_CUSTOM"),(ImVec2){0,0})){
        igCloseCurrentPopup();finish_snakeatar("custom");
      }
    }else if(env&&env->wnd){
      ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
      stream_player_show(env->wnd->handle,"snakeatar","",at.x,at.y,room.x,room.y);
    }
    free(reply);
    igEndPopup();
  }
  if(!open&&snakeatar_open)finish_snakeatar(NULL);
  igPopStyleVar(1);
#elif defined(__ANDROID__)
  (void)env;
  if(!snakeatar_allowed()){finish_snakeatar(NULL);return;}
  char* reply=native_snakeatar_take();
  if(!reply)return;
  if(strcmp(reply,"unavailable"))ui_settings_mark_seen("PROFILE_SNAKEATAR");
  if(strcmp(reply,"ready"))finish_snakeatar(reply);
  free(reply);
#else
  (void)env;
#endif
}

#include "banner_editor.inc"
static bool gear_button(float size){return icon_button("##manage_clan",0xe994,size);}
static void clan_header(const social_team* team) {
  ImVec2 room,pos;igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);
  if(team->has_banner){float height=room.x/4;if(height>160)height=160;draw_picture(team->banner,SOCIAL_BANNER_W,SOCIAL_BANNER_H,pos,(ImVec2){room.x,height});clan_banner_frame(team,pos,(ImVec2){pos.x+room.x,pos.y+height});igDummy((ImVec2){room.x,height});}
  const social_snapshot* d=social_service_get(&service);const social_membership* me=social_get_membership(d,team->id,d->self_id);// Not on the clan's own page: the cogwheel only leads there.
  // The link to the clan on the website, in the top right corner (over the banner, if any).
  corner_link_button("clan",(unsigned)team->id,(ImVec2){pos.x-5,pos.y+5},room.x);
  if(me&&strcmp(igGetCurrentWindow()->RootWindow->Name,LocalizeLabel("TEXT_TEAM_DASHBOARD_F51E1464"))){ImVec2 after;igGetCursorScreenPos(&after);float button=igGetFrameHeight();igSetCursorScreenPos((ImVec2){pos.x+room.x-button*2-11,pos.y+5});int pending=pending_applications(d,team->id)+clan_active_events(d,team->id);if(gear_button(button)){team_id=team->id;raise_window(&dashboard_open);applications_focus=pending>0;clan_manage_focus=true;}if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_MANAGE_CLAN_E4738231"));if(pending){ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);message_badge((ImVec2){end.x-8,start.y+2},pending);}igSetCursorScreenPos(after);}
  // The clan's decorations (clan_decorations_ui.inc): its page effect behind the picture and name, the avatar effect
  // around the picture and its name font.
  ImDrawList* draw=igGetWindowDrawList();ImVec2 deco_lo;igGetCursorScreenPos(&deco_lo);
  ImFont* name_font=clan_deco_font(team);float deco_h=(team->has_icon?64+igGetStyle()->ItemSpacing.y:0)+igGetTextLineHeight()+4;ImVec2 deco_hi={deco_lo.x+room.x,deco_lo.y+deco_h};
  clan_deco_backdrop(draw,deco_lo,deco_hi,team,true);
  if(team->has_icon){igGetCursorScreenPos(&pos);float left=(room.x-64)/2;if(left<0)left=0;pos.x+=left;ImVec2 middle={pos.x+32,pos.y+32};clan_deco_ring(draw,middle,34,team,true);draw_picture(team->icon,64,64,pos,(ImVec2){64,64});clan_deco_ring(draw,middle,34,team,false);igDummy((ImVec2){room.x,64});}
  char title[100];snprintf(title,sizeof(title),"[%s] %s",team->tag[0]?team->tag:team->name,team->name);if(name_font)igPushFont(name_font,igGetFontSize());ImVec2 size;igCalcTextSize(&size,title,NULL,false,-1);float pill=clan_level_pill_width(team);igSetCursorPosX(igGetCursorPosX()+(room.x-size.x-(pill>0?pill+8:0))*.5f);igPushStyleColor_U32(ImGuiCol_Text,dfx_name_color(team->decoration_ids[2],0xffffccd9));if(igSelectable_Bool(title,false,0,size)){team_id=team->id;raise_window(&dashboard_open);}igPopStyleColor(1);if(name_font)igPopFont();if(pill>0){igSameLine(0,8);clan_level_pill(team->level);}
  clan_deco_backdrop(draw,deco_lo,deco_hi,team,false);igSeparator();
}
static void draw_teams(void) {
 if(!teams_open)return;const social_snapshot* d=social_service_get(&service);igSetNextWindowSize((ImVec2){660,520},ImGuiCond_FirstUseEver);
 // Room at its edges, and the tab in use in the buttons' blue, as on the clan's page.
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));bool teams_visible=begin_auxiliary(LocalizeLabel("TEXT_MY_TEAMS_7EA5D062"),&teams_open);igPopStyleVar(1);
 igPushStyleColor_Vec4(ImGuiCol_TabSelected,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);igPushStyleColor_Vec4(ImGuiCol_TabSelectedOverline,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);igPushStyleColor_Vec4(ImGuiCol_TabDimmedSelected,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);
 if(teams_visible){
 if(igBeginTabBar("team_lists",0)){
 if(application_tab(LocalizeText("TEXT_MY_TEAMS_7EA5D062"),pending_applications(d,0))){
 ui_social_begin_child("my_clan_list",(ImVec2){0,-40},0,0);bool any=false;
 for(size_t i=0;i<d->team_count;i++){const social_team* t=&d->teams[i];const social_membership* m=social_get_membership(d,t->id,d->self_id);if(!m)continue;any=true;char detail[100];snprintf(detail,sizeof(detail),LocalizeText("TEXT_MEMBERS_688D9054"),team_members(d,t->id),role_label(m->role));social_profile icon=clan_icon(t);igPushID_Int(t->id);if(user_card_base(d,&icon,detail,NULL,pending_applications(d,t->id)+clan_active_events(d,t->id))){team_id=t->id;raise_window(&dashboard_open);}igPopID();}
 if(!any)centered_heading(LocalizeText("TEXT_YOU_DO_NOT_BELONG_TO_ANY_TEAMS_9BF8D111"),(ImVec4){.65f,.7f,.75f,1});igEndChild();ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+(room.x-action_width(LocalizeText("TEXT_CREATE_CLAN_74253B33")))*.5f);
 igBeginDisabled(!self_verified(d)||my_clan_count(d,true)>=1||my_clan_count(d,false)>=my_clan_limit(d));
 if(colored_action(LocalizeLabel("TEXT_CREATE_CLAN_74253B33"),true)&&!create_clan_open){raise_window(&create_clan_open);new_team_name[0]=0;new_team_tag[0]=0;new_team_standalone=true;new_team_region=region_of_self(d);clan_submitting=false;free(clan_icon_upload);free(clan_banner_upload);clan_icon_upload=clan_banner_upload=NULL;}igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(self_verified(d)?"TEXT_YOU_CAN_OWN_ONE_CLAN_AND_BELONG_TO_TWO_CLANS_IN_TOTAL_B5140A88":"SERVER_VERIFY_TO_CREATE_CLAN"));igEndTabItem();}
 if(icon_tab(0xe986,"TEXT_AVAILABLE_TEAMS_A63BBFDE",0)){
 // With a region chosen the list holds that region's clans (a clan is of its owner's region). A banner at the
 // very top says which region, over the sorting bar; Show All Clans, under the list, adds the others ten at a
 // time, and any of them can be applied to.
 static int outside_clans_shown;const int clan_step=10;int my_region=region_of_self(d),outside_clans=0,outside_listed=0,regional_listed=0;
 if(!my_region)outside_clans_shown=0;
 else {igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.09f,.17f,.27f,1});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){.25f,.5f,.8f,.7f});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,10}));igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);
  ui_social_begin_child("regional_clans_banner",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  char line[200];snprintf(line,sizeof(line),"%s %s %s",LocalizeText("TEXT_REGIONAL_CLANS"),region_globes[my_region],LocalizeText(region_names[my_region]));
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.15f);centered_heading(line,(ImVec4){.55f,.82f,1,1});if(bold)igPopFont();
  centered_heading(LocalizeText("TEXT_REGIONAL_CLANS_HINT"),(ImVec4){.65f,.7f,.75f,1});
  igEndChild();igPopStyleVar(2);igPopStyleColor(2);}
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child("clan_sort_toolbar",(ImVec2){0,igGetFrameHeightWithSpacing()+8},ImGuiChildFlags_Borders,0);igAlignTextToFramePadding();igText("%s",LocalizeText("TEXT_SORT_BY_C9129025"));igSameLine(0,8);igSetNextItemWidth(150);igCombo_Str_arr("##sort_clans",&team_sort,(const char*[]){LocalizeText("TEXT_NAME_DCD1D522"),LocalizeText("TEXT_MEMBERS_1044A4C0")},2,-1);igSameLine(0,8);if(igButton(team_sort_descending?LocalizeLabel("TEXT_DESCENDING_V_1EA45080"):LocalizeLabel("TEXT_ASCENDING_FBFF0E36"),(ImVec2){0,0}))team_sort_descending=!team_sort_descending;igEndChild();igPopStyleColor(1);
 size_t order[SOCIAL_TEAMS];for(size_t i=0;i<d->team_count;i++){order[i]=i;size_t j=i;while(j&&team_before(d,&d->teams[order[j]],&d->teams[order[j-1]])){size_t x=order[j];order[j]=order[j-1];order[j-1]=x;j--;}}
 if(igBeginTable("available_clan_cards",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){igTableSetupColumn(LocalizeText("TEXT_CLAN_BDA5CE1B"),ImGuiTableColumnFlags_WidthStretch,0,0);igTableSetupColumn(LocalizeText("TEXT_JOIN_FD30FE68"),ImGuiTableColumnFlags_WidthFixed,action_width(LocalizeText("TEXT_APPLICATION_SENT_96481B77")),0);
 // The region's own first, then as many of the others as were asked for.
 for(int outside=0;outside<2;outside++)for(size_t i=0;i<d->team_count;i++){const social_team* t=&d->teams[order[i]];if(t->private_clan)continue;
 {const social_profile* owner=social_get_profile(d,t->owner);bool regional=!my_region||(owner&&owner->region==my_region);if(regional==(outside!=0))continue;
  if(outside){outside_clans++;if(outside_clans>outside_clans_shown)continue;outside_listed++;}else regional_listed++;}
 igPushID_Int(t->id);igTableNextRow(0,0);igTableSetColumnIndex(0);char detail[100];snprintf(detail,sizeof(detail),LocalizeText("TEXT_MEMBERS_7E3859BE"),team_members(d,t->id));social_profile icon=clan_icon(t);if(user_card_base(d,&icon,detail,NULL,clan_active_events(d,t->id))){team_id=t->id;raise_window(&dashboard_open);}
 igTableSetColumnIndex(1);float h=igGetFontSize()*2+18;if(h<54)h=54;igSetCursorPosY(igGetCursorPosY()+(h-igGetFrameHeight())*.5f);clan_apply_button(d,t);igPopID();}igEndTable();}
 if(my_region){
  // Nothing of this region yet: said, so the empty list is not taken for a fault.
  if(!regional_listed&&!outside_listed){igSpacing();centered_heading(LocalizeText("TEXT_REGIONAL_CLANS_NONE"),(ImVec4){.65f,.7f,.75f,1});}
  if(outside_clans){igSpacing();igSeparator();igSpacing();
   char count[120];snprintf(count,sizeof(count),LocalizeText("TEXT_CLANS_SHOWN"),regional_listed+outside_listed,regional_listed+outside_clans);centered_heading(count,(ImVec4){.55f,.6f,.66f,1});
   bool more=outside_clans>outside_listed;char text[160];
   if(more)snprintf(text,sizeof(text),"%s (%d)",LocalizeText("TEXT_SHOW_ALL_CLANS"),outside_clans-outside_listed);else snprintf(text,sizeof(text),"%s",LocalizeText("TEXT_SHOW_REGIONAL_CLANS"));
   // As wide as its text needs and no narrower than the others in this window; in the middle of the row.
   ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,text,NULL,false,-1);float width=fminf(room.x,fmaxf(280,size.x+40));
   igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));char label[200];snprintf(label,sizeof(label),"%s###show_all_clans",text);
   igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.36f,.70f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.16f,.46f,.86f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.10f,.30f,.60f,1});igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){10,8});igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,6);
   if(igButton(label,(ImVec2){width,0}))outside_clans_shown=more?outside_clans_shown+clan_step:0;
   igPopStyleVar(2);igPopStyleColor(3);
   if(more&&igIsItemHovered(0))igSetTooltip(LocalizeText("TEXT_SHOW_ALL_CLANS_HINT"),clan_step);
   igSpacing();}}
 igEndTabItem();}
 char invites_label[80];int invites=incoming_clan_invites(d);snprintf(invites_label,sizeof(invites_label),LocalizeText("TEXT_INVITES_6497F56C"),invites?"       ":"");bool invite_tab=igBeginTabItem(invites_label,NULL,clan_invites_focus?ImGuiTabItemFlags_SetSelected:0);if(invites){ImVec2 a,b;igGetItemRectMin(&a);igGetItemRectMax(&b);message_badge((ImVec2){b.x-23,a.y},invites);}if(invite_tab){clan_invites_focus=false;bool any=false;for(size_t i=0;i<d->request_count;i++){social_request r=d->requests[i];if(r.type!=SOCIAL_INVITATION||r.recipient_id!=d->self_id)continue;const social_team* t=social_get_team(d,r.team_id);if(!t)continue;any=true;social_profile icon=clan_icon(t);char subtitle[100];snprintf(subtitle,sizeof(subtitle),LocalizeText("TEXT_INVITED_BY_323B172A"),t->tag[0]?t->tag:t->name,name_of(d,r.actor_id));igPushID_Int(r.id);if(user_card_base(d,&icon,subtitle,&r,0)){team_id=t->id;raise_window(&dashboard_open);}igPopID();}if(!any)centered_heading(LocalizeText("TEXT_NO_PENDING_CLAN_INVITES_F1AA7304"),(ImVec4){.65f,.7f,.75f,1});igEndTabItem();}
 igEndTabBar();}}igPopStyleColor(3);igEnd();
}
// The official clan skin. A preview is 20 segments wide at the default scale.
#define CLAN_SKIN_PREVIEW_WIDTH 182
static char new_team_skin[MAX_SKIN_CODE_LEN+1],clan_skin_draft[MAX_SKIN_CODE_LEN+1],clan_skin_picked_name[64];
static social_id clan_skin_team;
// The skin's preview, or a note that there is none, centred on its own line.
// repeat: how many times the 20 segments are drawn, one after the other (4 in the clan's settings).
void ui_social_skin_preview_repeat(tenv* env, const char* code, int default_skin, int repeat);
static void clan_skin_preview(const char* code,int repeat) {
  ImVec2 room,none;igGetContentRegionAvail(&room);igCalcTextSize(&none,LocalizeText("TEXT_NO_CLAN_SKIN"),NULL,false,-1);
  float width=30+8*(20.f*repeat-1);
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-(code[0]?width:none.x))*.5f));
  if(code[0]&&social_env)ui_social_skin_preview_repeat(social_env,code,-1,repeat);else igTextDisabled("%s",LocalizeText("TEXT_NO_CLAN_SKIN"));
}
// Starts a centred line of buttons of the given total width.
static void clan_skin_buttons(float width) {
  ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
}
// What a member sees: each of the clan's skins with a button that makes it their current skin.
static void draw_clan_skin_member(const social_team* clan) {
  if(!clan->skin_count||!social_env)return;
  igSeparator();centered_heading(LocalizeText("TEXT_OFFICIAL_CLAN_SKIN"),(ImVec4){.65f,.7f,.75f,1});
  for(int k=0;k<clan->skin_count;k++) {
    ImVec2 room;igGetContentRegionAvail(&room);igPushID_Int(k);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-CLAN_SKIN_PREVIEW_WIDTH-igGetStyle()->ItemSpacing.x-action_width(LocalizeText("TEXT_USE_CLAN_SKIN")))*.5f));
    ui_social_skin_preview(social_env,clan->skins[k],-1);igSameLine(0,-1);
    if(colored_action(LocalizeLabel("TEXT_USE_CLAN_SKIN"),true)) {
      user_settings* usrs=&social_env->usr->usrs;
      snprintf(usrs->skin_code,sizeof(usrs->skin_code),"%s",clan->skins[k]);usrs->custom_skin=true;save_user_settings(usrs);
      show_toast(LocalizeText("TEXT_CLAN_SKIN_IN_USE"),false);
    }
    igPopID();
  }
}
// What an owner or admin sees in the clan's settings: each of the clan's skins as a preview with a pencil
// (pick another of My Skins in its place) and a red cross (remove it), and Add Clan Skin under them while a
// slot is free. Each change is sent at once.
static void draw_clan_skin_settings(const social_team* team) {
  // The place the skin picked in My Skins is meant for; -1 while none is being picked.
  static int picking=-1;static char picked[MAX_SKIN_CODE_LEN+1];bool open_picker=false;
  if(clan_skin_team!=team->id){clan_skin_team=team->id;picking=-1;picked[0]=0;}
  float side=igGetFrameHeight(),spacing=igGetStyle()->ItemSpacing.x;
  {char count[96];snprintf(count,sizeof(count),LocalizeText("TEXT_CLAN_SKINS_COUNT"),team->skin_count,team->skin_limit);centered_heading(count,(ImVec4){.65f,.7f,.75f,1});}
  for(int k=0;k<team->skin_count;k++) {
    ImVec2 room;igGetContentRegionAvail(&room);int repeat=room.x>=30+8*79.f+side*2+spacing*2?4:room.x>=30+8*39.f+side*2+spacing*2?2:1;float width=30+8*(20.f*repeat-1);
    igPushID_Int(k);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width-side*2-spacing*2)*.5f));
    if(social_env)ui_social_skin_preview_repeat(social_env,team->skins[k],-1,repeat);else igDummy((ImVec2){width,side});
    igSameLine(0,-1);if(icon_button("##edit_clan_skin",0xe905,side)){picking=k;open_picker=true;}
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLAN_SKIN_EDIT"));
    igSameLine(0,-1);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.35f,.35f,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.32f,.08f,.08f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.55f,.15f,.15f,1});
    bool removed=icon_button("##remove_clan_skin",0xea0f,side);igPopStyleColor(3);
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_REMOVE_CLAN_SKIN"));
    if(removed)run((social_command){.action=SOCIAL_SET_CLAN_SKIN,.team_id=team->id,.value=k,.code=""});
    igPopID();
  }
  if(!team->skin_count)centered_heading(LocalizeText("TEXT_NO_CLAN_SKIN"),(ImVec4){.6f,.65f,.7f,1});
  // Add Clan Skin: while a slot is free. Otherwise it says where more come from, or that there are none.
  bool room_left=team->skin_count<team->skin_limit;
  clan_skin_buttons(action_width(LocalizeText("TEXT_CLAN_SKIN_ADD")));
  igBeginDisabled(!room_left);if(colored_action(LocalizeLabel("TEXT_CLAN_SKIN_ADD"),true)){picking=team->skin_count;open_picker=true;}igEndDisabled();
  if(!room_left&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(team->skin_limit>=CLAN_MAX_SKINS?"TEXT_CLAN_SKIN_SLOTS_MAX":"TEXT_CLAN_SKIN_ADD_FULL"));
  if(open_picker){picked[0]=0;igOpenPopup_Str(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),0);}
  // The saved skin picked in the popup goes to the place it was picked for.
  if(social_env)ui_skin_editor_saved_picker(social_env,clan_skin_picked_name,sizeof(clan_skin_picked_name),picked,sizeof(picked));
  if(picked[0]&&picking>=0){run((social_command){.action=SOCIAL_SET_CLAN_SKIN,.team_id=team->id,.value=picking,.code=picked});picked[0]=0;picking=-1;}
}
// In the creation window: the skin the new clan starts with, sent once the clan exists.
static void draw_clan_skin_creation(void) {
  clan_skin_preview(new_team_skin,1);
  clan_skin_buttons(action_width(LocalizeText("TEXT_MY_SKINS_C2D0926B"))+igGetStyle()->ItemSpacing.x+action_width(LocalizeText("TEXT_REMOVE_CLAN_SKIN")));
  char my_skins[96];snprintf(my_skins,sizeof(my_skins),"%s###clan_skin_my_skins",LocalizeText("TEXT_MY_SKINS_C2D0926B"));
  if(igButton(my_skins,(ImVec2){0,0}))igOpenPopup_Str(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),0);
  igSameLine(0,-1);igBeginDisabled(!new_team_skin[0]);
  if(colored_action(LocalizeLabel("TEXT_REMOVE_CLAN_SKIN"),false))new_team_skin[0]=0;
  igEndDisabled();
  if(social_env)ui_skin_editor_saved_picker(social_env,clan_skin_picked_name,sizeof(clan_skin_picked_name),new_team_skin,sizeof(new_team_skin));
}
// "used/limit" after a text input, on its line.
static void input_limit(const char* text,int limit) {
  igSameLine(0,igGetStyle()->ItemInnerSpacing.x);igTextDisabled("%d/%d",(int)strlen(text),limit);
}
// Room to leave beside an input for input_limit.
static float input_limit_width(int limit) {
  char widest[24];snprintf(widest,sizeof(widest),"%d/%d",limit,limit);ImVec2 size;igCalcTextSize(&size,widest,NULL,false,-1);return size.x+igGetStyle()->ItemInnerSpacing.x;
}
static void draw_create_clan(void) {
  if(!create_clan_open)return;const social_snapshot* d=social_service_get(&service);
  igSetNextWindowSize((ImVec2){560,640},ImGuiCond_FirstUseEver);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
  bool create_visible=begin_auxiliary(LocalizeLabel("TEXT_CREATE_CLAN_74253B33"),&create_clan_open);
  igPopStyleVar(1);
  if(create_visible) {
    if(clan_submitting&&service.feedback_revision!=clan_feedback&&service.feedback_error)clan_submitting=false;
    if(clan_submitting) {
      for(size_t i=0;i<d->team_count;i++){const social_team* t=&d->teams[i];const social_membership* m=social_get_membership(d,t->id,d->self_id);
        if(m&&m->role==SOCIAL_CREATOR&&t->id>clan_before_id&&!strcmp(t->name,new_team_name)){
          if(clan_icon_upload)run((social_command){.action=SOCIAL_SET_TEAM_IMAGE,.team_id=t->id,.value=0,.asset=clan_icon_upload});
          if(clan_banner_upload)run((social_command){.action=SOCIAL_SET_TEAM_IMAGE,.team_id=t->id,.value=1,.asset=clan_banner_upload});
          if(new_team_skin[0])run((social_command){.action=SOCIAL_SET_CLAN_SKIN,.team_id=t->id,.code=new_team_skin});
          free(clan_icon_upload);free(clan_banner_upload);clan_icon_upload=clan_banner_upload=NULL;new_team_skin[0]=0;team_id=t->id;raise_window(&dashboard_open);create_clan_open=false;clan_submitting=false;break;
        }
      }
    }
    bool blocked=!self_verified(d)||my_clan_count(d,true)>=1||my_clan_count(d,false)>=my_clan_limit(d);
    igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
    ui_social_begin_child("create_clan_form",(ImVec2){0,-igGetFrameHeightWithSpacing()-(blocked?igGetTextLineHeightWithSpacing():0)-12},0,0);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.68f,.72f,.77f,1});igTextWrapped("%s",LocalizeText("TEXT_CREATE_YOUR_CLAN_AND_CHOOSE_AN_OPTIONAL_PROFILE_PICTUR_28C1B546"));igPopStyleColor(1);igBeginDisabled(clan_submitting);
    // The clan as it will look: banner, picture, and its tag and name in the chosen colour. It grows to fit, so it never scrolls.
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child("create_clan_preview",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);
    if(igInvisibleButton("##upload_banner",(ImVec2){room.x,100},0))banner_edit_choose(0);
    bool banner_hovered=igIsItemHovered(0);if(banner_hovered)igSetTooltip("%s",LocalizeText("TEXT_BANNER_PICTURE_TOOLTIP"));banner_editor_popup();ImVec2 after;igGetCursorScreenPos(&after);
    if(clan_banner_upload){igSetCursorScreenPos(pos);upload_preview(clan_banner_upload,true);}else ImDrawList_AddRectFilled(igGetWindowDrawList(),pos,(ImVec2){pos.x+room.x,pos.y+100},0xff493d35,4,0);
    upload_hint(pos,(ImVec2){room.x,100},banner_hovered,true);igSetCursorScreenPos(after);igGetCursorScreenPos(&pos);
    if(igInvisibleButton("##upload_clan_icon",(ImVec2){80,80},0)){char* p=choose_clan_image();if(p){free(clan_icon_upload);clan_icon_upload=p;}}
    bool icon_hovered=igIsItemHovered(0);igGetCursorScreenPos(&after);
    if(clan_icon_upload){igSetCursorScreenPos(pos);upload_preview(clan_icon_upload,false);}else ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){pos.x+40,pos.y+40},40,0xff79564f,32);
    upload_hint(pos,(ImVec2){80,80},icon_hovered,false);
    {char shown_tag[40];snprintf(shown_tag,sizeof(shown_tag),"[%s]",new_team_tag[0]?new_team_tag:LocalizeText("TEXT_TAG_1503916A"));const char* shown_name=new_team_name[0]?new_team_name:LocalizeText("TEXT_CLAN_NAME_92E17C03");
     ImDrawList* draw=igGetWindowDrawList();float line=igGetTextLineHeight(),x=pos.x+96,y=pos.y+40-line-2;
     ImDrawList_PushClipRect(draw,(ImVec2){x,pos.y},(ImVec2){pos.x+room.x,pos.y+80},true);
     ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},igColorConvertFloat4ToU32((ImVec4){new_team_color[0],new_team_color[1],new_team_color[2],new_team_tag[0]?1:.45f}),shown_tag,NULL);
     ImDrawList_AddText_Vec2(draw,(ImVec2){x,y+line+4},igColorConvertFloat4ToU32((ImVec4){1,1,1,new_team_name[0]?1:.4f}),shown_name,NULL);
     ImDrawList_PopClipRect(draw);}
    igSetCursorScreenPos(after);igDummy((ImVec2){0,0});igEndChild();igPopStyleColor(1);
    // Name, tag and colour, each on a labelled row.
    igSeparatorText(LocalizeText("TEXT_CLAN_DETAILS"));
    if(igBeginTable("create_clan_fields",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)) {
      igTableSetupColumn("label",ImGuiTableColumnFlags_WidthFixed,fmaxf(action_width(LocalizeText("TEXT_NAME_DCD1D522")),fmaxf(action_width(LocalizeText("TEXT_TAG_1503916A")),action_width(LocalizeText("TEXT_CLAN_COLOR"))))+8,0);igTableSetupColumn("field",ImGuiTableColumnFlags_WidthStretch,1,0);
      igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_NAME_DCD1D522"),NULL);igTableSetColumnIndex(1);
      igSetNextItemWidth(-input_limit_width(63));igInputTextWithHint("##clan_name",LocalizeText("TEXT_CLAN_NAME_92E17C03"),new_team_name,sizeof(new_team_name),0,NULL,NULL);input_limit(new_team_name,63);
      igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_TAG_1503916A"),NULL);igTableSetColumnIndex(1);
      clan_tag_symbols_sync(d);igSetNextItemWidth(-input_limit_width(63));igInputTextWithHint("##clan_tag",LocalizeText("TEXT_CLAN_TAG_HINT"),new_team_tag,CLAN_TAG_MAX+1,ImGuiInputTextFlags_CharsUppercase|ImGuiInputTextFlags_CallbackCharFilter,clan_tag_filter,NULL);input_limit(new_team_tag,CLAN_TAG_MAX);
      igTableNextRow(0,0);igTableSetColumnIndex(1);if(clan_standalone_checkbox(LocalizeLabel("TEXT_CLAN_TAG_STANDALONE"),new_team_tag,&new_team_standalone))ui_settings_mark_seen("CLAN_TAG_STANDALONE");clan_standalone_bubble();
      igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_CLAN_COLOR"),NULL);igTableSetColumnIndex(1);
      igSetNextItemWidth(-input_limit_width(63));igColorEdit3("##clan_color",new_team_color,0);
      igEndTable();
    }
    // Its region: its tag is unique there, and it tracks that region's games and shows on its Top Clans.
    igSeparatorText(LocalizeText("TEXT_CLAN_REGION"));
    {int region=new_team_region;igPushID_Str("new_clan_region");if(clan_region_setting(new_team_region,&region))new_team_region=region;igPopID();}
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CLAN_REGION_HINT"));igPopTextWrapPos();
    igSeparatorText(LocalizeText("TEXT_CLAN_SKIN"));
    draw_clan_skin_creation();igEndDisabled();igEndChild();
    igPopStyleVar(1);
    if(blocked){const char* reason=LocalizeText(!self_verified(d)?"SERVER_VERIFY_FEATURE":"TEXT_CLAN_CREATE_LIMIT");ImVec2 size;igGetContentRegionAvail(&room);igCalcTextSize(&size,reason,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igTextColored((ImVec4){1,.65f,.3f,1},"%s",reason);}
    float create_width=fmaxf(220,action_width(LocalizeText("TEXT_CREATE_CLAN_74253B33"))+40);
    igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-create_width)*.5f));
    igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){(create_width-action_width(LocalizeText("TEXT_CREATE_CLAN_74253B33")))*.5f+igGetStyle()->FramePadding.x,igGetStyle()->FramePadding.y});
    igBeginDisabled(clan_submitting||!self_verified(d)||my_clan_count(d,true)>=1||my_clan_count(d,false)>=my_clan_limit(d)||new_team_region<=0);
    if(colored_action(LocalizeLabel("TEXT_CREATE_CLAN_74253B33"),true)){clan_before_id=0;for(size_t i=0;i<d->team_count;i++)if(d->teams[i].id>clan_before_id)clan_before_id=d->teams[i].id;if(run((social_command){.action=SOCIAL_CREATE_TEAM,.text=new_team_name,.code=new_team_tag,.value=clan_color_value(new_team_color)+1,.duration_seconds=new_team_region,.channel=(social_channel)(new_team_standalone&&!clan_tag_bracket_forced(new_team_tag)?2:1)})){clan_submitting=true;clan_feedback=service.feedback_revision;}}
    igEndDisabled();igPopStyleVar(1);
  }igEnd();
}
static void team_chat_list(const social_snapshot* d) {
  bool any=false;
  for(size_t i=0;i<d->team_count;i++) {
    const social_team* team=&d->teams[i];
    const social_membership* member=social_get_membership(d,team->id,d->self_id);
    if(!member)continue;any=true;
    const social_message* latest=NULL;
    for(size_t j=0;j<d->message_count;j++)if(d->messages[j].channel==SOCIAL_TEAM && d->messages[j].target_id==team->id && (!latest || d->messages[j].created_at>=latest->created_at))latest=&d->messages[j];
    char preview[SOCIAL_TEXT+80];
    if(social_is_suspended(member))snprintf(preview,sizeof(preview),"%s",LocalizeText("TEXT_READ_ONLY_CLAN_ACCESS_SUSPENDED_C1645169"));
    else if(latest)snprintf(preview,sizeof(preview),"%s: %s",name_of(d,latest->sender_id),message_preview(latest->text));
    else snprintf(preview,sizeof(preview),"%s",LocalizeText("TEXT_NO_MESSAGES_YET_F42E0F66"));
    social_profile icon=clan_icon(team);snprintf(icon.name,sizeof(icon.name),"[%s] %s",team->tag[0]?team->tag:team->name,team->name);
    igPushID_Int((int)team->id);
    if(user_card_base(d,&icon,preview,NULL,unread_chat(d,SOCIAL_TEAM,team->id))) {chat_team_id=team->id;team_input[0]=0;raise_window(&team_chat_open);}
    igPopID();
  }
  if(!any)centered_heading(LocalizeText("TEXT_JOIN_A_CLAN_TO_USE_TEAM_CHAT_DAF99E17"),(ImVec4){.65f,.7f,.75f,1});
  ImVec2 browse_room;igGetContentRegionAvail(&browse_room);float browse_width=action_width(LocalizeText("TEXT_BROWSE_CLANS_155D7E05"))+(incoming_clan_invites(d)?igGetFontSize()*7:0);igSetCursorPosX(igGetCursorPosX()+(browse_room.x-browse_width)*.5f);if(application_button(LocalizeText("TEXT_BROWSE_CLANS_155D7E05"),incoming_clan_invites(d))){raise_window(&teams_open);clan_invites_focus=incoming_clan_invites(d)>0;}
}
static void draw_team_chat(void) {
  if(!team_chat_open)return;const social_snapshot* d=social_service_get(&service);
  const social_team* clan=social_get_team(d,chat_team_id);
  igSetNextWindowSize((ImVec2){600,480},ImGuiCond_FirstUseEver);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,12}));
  bool team_chat_visible=begin_auxiliary(LocalizeLabel("TEXT_CLAN_CHAT_F90A2537"),&team_chat_open);
  igPopStyleVar(1);
  if(team_chat_visible) {
    if(clan){clan_header(clan);if(igIsItemHovered(0)&&igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)){team_id=clan->id;raise_window(&dashboard_open);}}else centered_heading(LocalizeText("TEXT_CLAN_UNAVAILABLE_EF3F0862"),(ImVec4){.8f,.72f,1,1});
    const social_membership* me=social_get_membership(d,chat_team_id,d->self_id);
    char role[64];snprintf(role,sizeof(role),LocalizeText("TEXT_YOUR_ROLE_ADCF4C40"),me?role_label(me->role):LocalizeText("TEXT_NOT_A_MEMBER_1099A75B"));
    centered_heading(role,(ImVec4){.65f,.7f,.75f,1});
    if(clan&&me)draw_clan_skin_member(clan);
    igSeparator();
    draw_chat(SOCIAL_TEAM,chat_team_id,team_input);
  }igEnd();
}
#include "clan_competition.inc"

static void member_card(const social_snapshot* d,const social_membership* member,bool competition) {
  const social_profile* p=social_get_profile(d,member->user_id);if(!p)return;
  char detail[384],stats[80]="",server[80]="",session[64]="";
  if(social_field_visible(p,d->self_id,SOCIAL_HIDE_KILLS))snprintf(stats,sizeof(stats),LocalizeText("TEXT_KILLS_B4109D4C"),p->kills);
  if(social_field_visible(p,d->self_id,SOCIAL_HIDE_SCORE)) {
    size_t used=strlen(stats);snprintf(stats+used,sizeof(stats)-used,LocalizeText("TEXT_SCORE_65EEAEAB"),p->score);
  }
  if(user_playing_visible(d,p))snprintf(server,sizeof(server),LocalizeText("TEXT__5A386406"),p->server);
  if(user_playing_visible(d,p)&&social_field_visible(p,d->self_id,SOCIAL_HIDE_SESSION) && p->session_started) {
    char elapsed[48];duration(time(NULL)-p->session_started,elapsed,sizeof(elapsed));snprintf(session,sizeof(session),LocalizeText("TEXT__5A386406"),elapsed);
  }
  snprintf(detail,sizeof(detail),"%s%s%s%s%s",role_label(member->role),social_is_suspended(member)?LocalizeText("TEXT_SUSPENDED_B81642D1"):"",server,stats,session);
  if(user_card(d,p,detail)){
    if(competition){
      char key[16];
      snprintf(key,sizeof(key),"a%u",p->id);
      clan_comp_open_player(member->team_id,key);
    }else open_profile(p->id);
  }
}
static void clan_member_cards(const social_snapshot* d,social_id clan){
  static const char* headings[]={"TEXT_ONLINE_0D21BD52","TEXT_OFFLINE_A1794783","WEB_036"};
  const social_team* team=social_get_team(d,clan);
  const social_membership* viewer=social_get_membership(d,clan,d->self_id);
  bool member=viewer&&!social_is_suspended(viewer);
  // A clan that made its cards public (backend member_achievements.go) lets visitors in too.
  bool competition=team&&!team->pending_review&&(member||!viewer&&team->public_cards);
  if(competition){
    // The Clan Member Card's way in: the standings button carries its New bubble (the Members entry in the
    // clan list leads here); opening the card, from here or from a member, acknowledges it once shown.
    // Visitors have their own key, CLAN_CARDS_VISIT.
    const char* key=member?"CLAN_MEMBER_CARD":"CLAN_CARDS_VISIT";
    char label[128];snprintf(label,sizeof(label),"  %s###clan_comp_weekly",LocalizeText("TEXT_CLAN_COMP_WEEKLY"));
    if(igButton(label,(ImVec2){0,0}))clan_comp_open_player(clan,NULL);
    if(!ui_settings_seen(key)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,key);}
    igSpacing();
  }
  for(int group=0;group<3;group++){
    bool shown=false;
    for(size_t i=0;i<d->membership_count;i++){
      const social_membership* member=&d->memberships[i];
      if(member->team_id!=clan)continue;
      const social_profile* p=social_get_profile(d,member->user_id);
      if(!p)continue;
      int presence=!social_field_visible(p,d->self_id,SOCIAL_HIDE_ONLINE)?2:p->online?0:1;
      if(presence!=group)continue;
      if(!shown){igSeparatorText(LocalizeText(headings[group]));shown=true;}
      igPushID_Int((int)p->id);member_card(d,member,competition);igPopID();
    }
    if(group==0&&competition&&member)clan_claimable_cards(d,clan);
  }
}
static void draw_clan_playing(const social_snapshot* d,social_id clan){
 int count=0;for(size_t i=0;i<d->membership_count;i++){const social_membership* m=&d->memberships[i];if(m->team_id==clan&&!social_is_suspended(m)&&user_playing_visible(d,social_get_profile(d,m->user_id)))count++;}
 if(count){char label[90];snprintf(label,sizeof(label),LocalizeText("TEXT_CLAN_MEMBER_CURRENTLY_PLAYING_021A4B81"),count,count==1?"":"s");ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,label,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+(room.x-size.x)*.5f);if(igSelectable_Bool(label,false,0,size)){clan_servers_team=clan;raise_window(&clan_servers_open);}}
}
static void draw_clan_servers(void){if(!clan_servers_open)return;const social_snapshot* d=social_service_get(&service);igSetNextWindowSize((ImVec2){600,420},ImGuiCond_FirstUseEver);if(begin_auxiliary(LocalizeLabel("TEXT_PLAYING_CLAN_MEMBERS_ED63ED42"),&clan_servers_open)){for(size_t i=0;i<d->membership_count;i++){const social_membership* m=&d->memberships[i];const social_profile* p=social_get_profile(d,m->user_id);if(m->team_id!=clan_servers_team||social_is_suspended(m)||!user_playing_visible(d,p))continue;igPushID_Int(p->id);if(user_card(d,p,p->server))open_profile(p->id);igPopID();}}igEnd();}
static void draw_clan_exit(const social_team* team,const social_membership* me,bool vertical){
 // Under the clan's settings (which end with its skins) it is parted from them by a line.
 if(!vertical){igDummy((ImVec2){0,6});igSeparator();igDummy((ImVec2){0,6});}
 ImVec2 room;igGetContentRegionAvail(&room);if(vertical&&room.y>80)igSetCursorPosY(igGetCursorPosY()+(room.y-igGetFrameHeight())*.5f);igSetCursorPosX(igGetCursorPosX()+(room.x-action_width(LocalizeText("TEXT_LEAVE_CLAN_D910BFAF")))*.5f);
 if(colored_action(LocalizeLabel("TEXT_LEAVE_CLAN_D910BFAF"),false))igOpenPopup_Str(LocalizeLabel("TEXT_CONFIRM_LEAVE_CLAN_69933190"),0);
 if(ui_glow_popup_begin(LocalizeLabel("TEXT_CONFIRM_LEAVE_CLAN_69933190"),0)){
  char ask[160];snprintf(ask,sizeof(ask),LocalizeText("TEXT_LEAVE_6123A604"),team->name);ui_glow_popup_text(ask,(ImVec4){.9f,.94f,1,1});
  if(me->role==SOCIAL_ADMIN)ui_glow_popup_text(LocalizeText("TEXT_LEAVING_REMOVES_YOUR_CLAN_ADMIN_RANK_1C3FEA35"),(ImVec4){1,.6f,.2f,1});
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_LEAVE_FC6E4A40"),2,true,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1&&run((social_command){.action=SOCIAL_LEAVE_TEAM,.team_id=team->id})){igCloseCurrentPopup();dashboard_open=false;}
  if(pressed==2)igCloseCurrentPopup();
  ui_glow_popup_end();}
}
static void draw_clan_ownership(const social_snapshot* d,const social_team* team,const social_membership* me){
 // Room above the first line, and around the line that parts leadership from dissolution.
 igDummy((ImVec2){0,10});
 centered_heading(LocalizeText("TEXT_TRANSFER_LEADERSHIP_BEFORE_LEAVING_THIS_CLAN_801E5DA7"),(ImVec4){1,.65f,.25f,1});ImVec2 owner_room;igGetContentRegionAvail(&owner_room);float picker_width=fminf(360,owner_room.x);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(owner_room.x-picker_width)*.5f));igSetNextItemWidth(picker_width);const social_profile* target=social_get_profile(d,transfer_target);if(igBeginCombo("##new_clan_owner",target?name_of(d,target->id):LocalizeText("TEXT_SELECT_A_MEMBER_185E2C1D"),0)){for(size_t i=0;i<d->membership_count;i++){const social_membership* m=&d->memberships[i];if(m->team_id!=team->id||m->user_id==d->self_id||social_is_suspended(m))continue;if(igSelectable_Bool(name_of(d,m->user_id),transfer_target==m->user_id,0,(ImVec2){0,0}))transfer_target=m->user_id;}igEndCombo();}
 const social_membership* selected=social_get_membership(d,team->id,transfer_target);igGetContentRegionAvail(&owner_room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(owner_room.x-action_width(LocalizeText("TEXT_TRANSFER_LEADERSHIP_CDD07802")))*.5f));igBeginDisabled(!selected||social_is_suspended(selected)||transfer_target==d->self_id);if(igButton(LocalizeLabel("TEXT_TRANSFER_LEADERSHIP_CDD07802"),(ImVec2){0,0}))igOpenPopup_Str(LocalizeLabel("TEXT_CONFIRM_TRANSFER_LEADERSHIP_C6281CC5"),0);igEndDisabled();
 // The confirmation opens right under this button, centred on it.
 {ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);igSetNextWindowPos((ImVec2){(min.x+max.x)*.5f,max.y+8},ImGuiCond_Appearing,(ImVec2){.5f,0});}
 if(ui_glow_popup_begin(LocalizeLabel("TEXT_CONFIRM_TRANSFER_LEADERSHIP_C6281CC5"),0)){
  char ask[200];snprintf(ask,sizeof(ask),LocalizeText("TEXT_MAKE_THE_CLAN_OWNER_2FAE1F76"),name_of(d,transfer_target));
  {const social_profile* heir=social_get_profile(d,transfer_target);ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);if(heir){draw_avatar(d,heir,(ImVec2){at.x+room.x*.5f,at.y+24},24);igDummy((ImVec2){room.x,48});}}
  ui_glow_popup_text(ask,(ImVec4){1,.85f,.35f,1});
  ui_glow_popup_text(LocalizeText("TEXT_YOU_WILL_BECOME_A_CLAN_ADMIN_AND_MAY_THEN_LEAVE_1C671DB2"),(ImVec4){.65f,.7f,.75f,1});
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_TRANSFER_DDE8BEF7"),1,true,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1&&run((social_command){.action=SOCIAL_TRANSFER_CLAN,.team_id=team->id,.user_id=transfer_target})){igCloseCurrentPopup();transfer_target=0;}
  if(pressed==2)igCloseCurrentPopup();
  ui_glow_popup_end();}
 igDummy((ImVec2){0,10});igSeparator();igDummy((ImVec2){0,10});centered_heading(LocalizeText("TEXT_PERMANENT_DISSOLUTION_CANNOT_BE_UNDONE_EADE4F33"),(ImVec4){1,.3f,.3f,1});ImVec2 dissolve_room;igGetContentRegionAvail(&dissolve_room);igSetCursorPosX(igGetCursorPosX()+(dissolve_room.x-action_width(LocalizeText("TEXT_DISSOLVE_CLAN_E8F85410")))*.5f);if(colored_action(LocalizeLabel("TEXT_DISSOLVE_CLAN_E8F85410"),false))igOpenPopup_Str(LocalizeLabel("TEXT_PERMANENTLY_DISSOLVE_CLAN_18ED7B2C"),0);
 if(ui_glow_popup_begin(LocalizeLabel("TEXT_PERMANENTLY_DISSOLVE_CLAN_18ED7B2C"),0)){
  char ask[200];snprintf(ask,sizeof(ask),LocalizeText("TEXT_DELETE_PERMANENTLY_ED5D4058"),team->name);ui_glow_popup_text(ask,(ImVec4){1,.3f,.3f,1});
  ui_glow_popup_text(LocalizeText("TEXT_THIS_DELETES_THE_CLAN_ITS_MEMBERSHIP_ROSTER_PENDING_IN_8A220B2A"),(ImVec4){.65f,.7f,.75f,1});
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_DELETE_PERMANENTLY_48C015AD"),2,true,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1&&run((social_command){.action=SOCIAL_DISSOLVE_CLAN,.team_id=team->id})){igCloseCurrentPopup();dashboard_open=false;}
  if(pressed==2)igCloseCurrentPopup();
  ui_glow_popup_end();}
}
typedef struct clan_settings_draft {social_id team,user;int frame;bool valid,allow,hidden,private_clan,reveal,cards,saving;float color[3];uint64_t feedback;} clan_settings_draft;
static clan_settings_draft clan_draft;
static int clan_draft_flags(void){return (clan_draft.allow?1:0)|(clan_draft.hidden?2:0)|(clan_draft.private_clan?4:0);}
static int clan_saved_flags(const social_team* team){return (team->members_can_invite?1:0)|(team->hide_members?2:0)|(team->private_clan?4:0);}
static void prepare_clan_draft(const social_snapshot* d,const social_team* team){
 int frame=igGetFrameCount();if(!clan_draft.valid||clan_draft.team!=team->id||clan_draft.user!=d->self_id||clan_draft.frame<frame-1){ImVec4 color=clan_tag_color(team);clan_draft=(clan_settings_draft){.valid=true,.team=team->id,.user=d->self_id,.reveal=team->reveal_insights,.cards=team->public_cards,.allow=team->members_can_invite,.hidden=team->hide_members,.private_clan=team->private_clan,.color={color.x,color.y,color.z}};}clan_draft.frame=frame;
 if(clan_draft.saving&&((clan_draft_flags()==clan_saved_flags(team)&&clan_color_value(clan_draft.color)==clan_color_value((float[]){clan_tag_color(team).x,clan_tag_color(team).y,clan_tag_color(team).z}))||service.feedback_revision!=clan_draft.feedback))clan_draft.saving=false;
}
// ---- Clan events ----------------------------------------------------------
// Goal kinds: 1 score, 2 clan domination (minutes), 3 clan war (kills), 4 power in numbers (snakes).
static const int event_goal_limits[5][2]={{0,0},{50000,1000000},{1,60},{1,1000},{2,50}};
static const int event_goal_defaults[5]={0,100000,5,60,5};
static const char* event_goal_name(int kind){static const char* const names[5]={"","TEXT_EVENT_GOAL_SCORE","TEXT_EVENT_GOAL_DOMINATION","TEXT_EVENT_GOAL_WAR","TEXT_EVENT_GOAL_NUMBERS"};return LocalizeText(names[kind>=1&&kind<=4?kind:1]);}
// A goal in words, with its target: "Reach a score of 100000".
static void event_goal_text(const social_snapshot* d,int kind,int target,social_id enemy,char* out,size_t size) {
  if(kind==3){const social_team* clan=enemy?social_get_team(d,enemy):NULL;char who[80];if(clan)snprintf(who,sizeof(who),"[%s] %s",clan->tag[0]?clan->tag:clan->name,clan->name);else snprintf(who,sizeof(who),"%s",LocalizeText(enemy?"TEXT_EVENT_ENEMY_UNKNOWN":"TEXT_EVENT_ENEMY_ANY"));snprintf(out,size,LocalizeText("TEXT_EVENT_GOAL_WAR_LINE"),target,who);}
  else snprintf(out,size,LocalizeText(kind==2?"TEXT_EVENT_GOAL_DOMINATION_LINE":kind==4?"TEXT_EVENT_GOAL_NUMBERS_LINE":"TEXT_EVENT_GOAL_SCORE_LINE"),target);
}
// An event's tier is that of its hardest goal, one higher (up to diamond) with
// four goals or more. The server decides; this is the same sum, to show the
// tier while an event is being set up.
static int event_goal_tier(int kind,int target){static const int steps[5][3]={{0,0,0},{100000,175000,250000},{1,5,15},{60,120,300},{5,10,20}};int tier=0;if(kind<1||kind>4)return 0;for(int k=0;k<3;k++)if(target>=steps[kind][k])tier++;return tier;}
static const char* event_tier_name(int tier){static const char* const names[4]={"TEXT_EVENT_TIER_BRONZE","TEXT_EVENT_TIER_SILVER","TEXT_EVENT_TIER_GOLD","TEXT_EVENT_TIER_DIAMOND"};return LocalizeText(names[tier>=0&&tier<4?tier:0]);}
// The top of an event card: a strip in the tier's colour that shines as an
// unlocked achievement's does, the tier's medal on its left and "Clan Event"
// across the middle. The tier's name is the strip's tooltip.
static void event_strip(int tier,const char* text) {
  ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);float header=fmaxf(30,igGetTextLineHeight()+12);
  ImVec4 color=achievement_tier_color(tier);ImU32 edge=igColorConvertFloat4ToU32((ImVec4){color.x*.5f,color.y*.5f,color.z*.5f,1}),middle=igColorConvertFloat4ToU32(color);ImDrawList* draw=igGetWindowDrawList();
  ImVec2 end={pos.x+room.x,pos.y+header};
  ImDrawList_AddRectFilledMultiColor(draw,pos,(ImVec2){pos.x+room.x*.5f,end.y},edge,middle,middle,edge);ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){pos.x+room.x*.5f,pos.y},end,middle,edge,edge,middle);
  if(enhanced_visuals())achievement_strip_shine(pos,end,tier);
  // The medal, with its glow kept inside the strip.
  {float icon=header-6;ImDrawList_PushClipRect(draw,pos,end,true);achievement_icon((ImVec2){pos.x+8,pos.y+3},icon,tier,false);ImDrawList_PopClipRect(draw);}
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
  igPushFont(bold?bold:igGetFont(),igGetFontSize()*1.1f);ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);ImVec2 at={pos.x+(room.x-size.x)*.5f,pos.y+(header-size.y)*.5f};
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+1.5f,at.y+1.5f},0xb0000000,text,NULL);ImDrawList_AddText_Vec2(draw,at,0xffffffff,text,NULL);igPopFont();
  igDummy((ImVec2){room.x,header+4});
}
// On a card it reads "Clan Event", with the tier's name as its tooltip.
static void event_header(int tier){event_strip(tier,LocalizeText("TEXT_EVENT_RANKING_LABEL"));if(igIsItemHovered(0))igSetTooltip("%s",event_tier_name(tier));}
// Running events on a game server, among those the player may see; and the Clan Events window narrowed to one server.
static char events_filter[32];
int ui_social_server_events(const char* server){const social_snapshot* d=social_service_get(&service);int n=0;for(size_t i=0;d->available&&i<d->event_count;i++)if(d->events[i].status==1&&!strcmp(d->events[i].server,server))n++;return n;}
void ui_social_open_events(const char* server){snprintf(events_filter,sizeof(events_filter),"%s",server?server:"");raise_window(&events_open);social_open=true;}
// Progress towards a target: green past three quarters, orange from half, red below.
static ImVec4 event_progress_color(int progress,int target){float share=target>0?(float)progress/target:0;return share>.75f?(ImVec4){.4f,1,.5f,1}:share>=.5f?(ImVec4){1,.65f,.25f,1}:(ImVec4){1,.38f,.38f,1};}
static int clan_active_events(const social_snapshot* d,social_id team){int n=0;for(size_t i=0;i<d->event_count;i++)if(d->events[i].team==team&&d->events[i].status==1)n++;return n;}
static int listed_active_events(const social_snapshot* d){int n=0;for(size_t i=0;i<d->event_count;i++)if(d->events[i].status==1)n++;return n;}
static bool event_has(const social_id* list,int count,social_id user){for(int i=0;i<count;i++)if(list[i]==user)return true;return false;}
// The goals of an event, one a line under "Goals:", each with its progress while the event runs.
static void event_goals(const social_snapshot* d,const social_event* e) {
  igTextDisabled("%s",LocalizeText("TEXT_EVENT_GOALS_LABEL"));
  for(int g=0;g<e->goal_count;g++) {
    char line[160];event_goal_text(d,e->goals[g].kind,e->goals[g].target,e->goals[g].enemy,line,sizeof(line));bool done=e->goals[g].done;
    // A dot in the goal's tier colour before it: bronze, silver, gold, diamond.
    {ImVec2 at;igGetCursorScreenPos(&at);float r=igGetFontSize()*.22f;ImVec4 tier=achievement_tier_color(event_goal_tier(e->goals[g].kind,e->goals[g].target));
     ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){at.x+igGetFontSize()*.6f,at.y+igGetTextLineHeight()*.5f},r,igColorConvertFloat4ToU32(tier),12);
     igSetCursorScreenPos((ImVec2){at.x+igGetFontSize()*1.1f,at.y});}
    igTextColored(done?(ImVec4){.4f,1,.5f,1}:(ImVec4){.9f,.92f,.95f,1},"%s%s",done?" ":"",line);
    if(!done&&e->status==1){igSameLine(0,8);igTextColored(event_progress_color(e->goals[g].progress,e->goals[g].target),"%d / %d",e->goals[g].progress,e->goals[g].target);}
  }
}
// Starts a row of buttons of a known total width in the middle of the card.
static void center_row(float width){ImVec2 room;igGetContentRegionAvail(&room);if(room.x>width)igSetCursorPosX(igGetCursorPosX()+(room.x-width)*.5f);}
// A panel with nothing in it: its label in the middle, top to bottom as well; below: room kept under it for a button.
static void empty_state(const char* text,float below){ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,text,NULL,false,room.x);float y=(room.y-size.y-below)*.5f;if(y>0)igSetCursorPosY(igGetCursorPosY()+y);centered_heading(text,(ImVec4){.65f,.7f,.75f,1});}
// When and on which game server this player was last alive in a game, in this run of the client: a clan
// event's participation time stops three minutes after that.
static time_t event_played_at;static char event_played_server[32];
static void draw_swords(ImVec2 min,ImVec2 max);
// One event as a card. On the clan's own page it shows who took part (to
// members) and the buttons to join, leave, connect and cancel; in the list
// of all running events it shows the clan and offers Fight, or the way to
// the clan page for its members.
static void event_card(const social_snapshot* d,const social_event* e,bool listed) {
  const social_team* team=social_get_team(d,e->team);const social_membership* me=social_get_membership(d,e->team,d->self_id);
  bool member=me&&!social_is_suspended(me),admin=member&&me->role>=SOCIAL_ADMIN;long long now=(long long)time(NULL);
  static const char* const status_text[5]={"TEXT_EVENT_PLANNED","TEXT_EVENT_RUNNING","TEXT_EVENT_COMPLETED","TEXT_EVENT_FAILED","TEXT_EVENT_CANCELLED"};
  static const ImVec4 status_color[5]={{1,.82f,.3f,1},{.4f,.75f,1,1},{.4f,1,.5f,1},{1,.35f,.35f,1},{.6f,.62f,.66f,1}};
  int status=e->status>=0&&e->status<5?e->status:0;float spacing=igGetStyle()->ItemSpacing.x;
  igPushID_Int((int)e->id);igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
  ui_social_begin_child("event",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
  event_header(e->tier);
  // In the list of all events: the clan's picture on the left, the rest beside it.
  if(listed&&team){ImVec2 at;igGetCursorScreenPos(&at);social_profile icon=clan_icon(team);draw_avatar(d,&icon,(ImVec2){at.x+24,at.y+24},24);igDummy((ImVec2){48,48});igSameLine(0,10);}
  igBeginGroup();
  // An icon before the status, in its colour: a calendar while planned, crossed swords while running (drawn
  // here, as the icon font has none), a tick once completed, a cross when failed, a struck circle when cancelled.
  if(status==1){ImVec2 min;igGetCursorScreenPos(&min);float side=igGetFontSize();igDummy((ImVec2){side,side});
    igPushStyleColor_Vec4(ImGuiCol_Text,status_color[status]);draw_swords((ImVec2){min.x-2,min.y-1},(ImVec2){min.x+side+2,min.y+side+3});igPopStyleColor(1);}
  else{static const char* const status_icon[5]={"\ue953","","\uea10","\uea0f","\uea0e"};igTextColored(status_color[status],"%s",status_icon[status]);}
  igSameLine(0,6);
  igTextColored(status_color[status],"%s",LocalizeText(status_text[status]));
  if(listed&&team){igSameLine(0,10);clan_tag_link(team);igSameLine(0,6);igTextUnformatted(team->name,NULL);}
  char stamp[40];date_text((time_t)e->start,stamp,sizeof(stamp));
  // A planned event has not happened yet: date_text's "ago" would read wrong, so it gets the plain date.
  if(e->start>now){struct tm* local=localtime(&(time_t){(time_t)e->start});if(local)strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M",local);}
  igTextDisabled(LocalizeText("TEXT_EVENT_WHEN"),stamp,(int)(e->duration/60),e->server);
  // A repeating event that is planned or running says how often it comes back.
  // On the same line when it fits there, else on a line of its own: it used to run off the card's edge.
  if(e->repeat>0&&status<=1){char repeats[120];if(e->repeat==24)snprintf(repeats,sizeof(repeats),"%s",LocalizeText("TEXT_EVENT_REPEATS_DAILY"));else snprintf(repeats,sizeof(repeats),LocalizeText("TEXT_EVENT_REPEATS"),e->repeat);
    {ImVec2 size,room;igCalcTextSize(&size,repeats,NULL,false,-1);igSameLine(0,10);igGetContentRegionAvail(&room);if(room.x<size.x)igNewLine();}igTextDisabled("%s",repeats);
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EVENT_REPEATS_HINT"));}
  if(status==1){long long left=e->start+e->duration-now;if(left<0)left=0;char remaining[96];snprintf(remaining,sizeof(remaining),LocalizeText("TEXT_EVENT_LEFT"),(int)(left/60),(int)(left%60));
    {ImVec2 size,room;igCalcTextSize(&size,remaining,NULL,false,-1);igSameLine(0,10);igGetContentRegionAvail(&room);if(room.x<size.x)igNewLine();}igTextColored((ImVec4){.4f,.75f,1,1},"%s",remaining);}
  event_goals(d,e);
  // Who took part: by name to the clan on its own page, as a number (in white) everywhere else.
  if(member&&!listed&&e->present_count) {
    igTextDisabled(LocalizeText("TEXT_EVENT_PARTICIPANTS"),e->present_count);
    for(int k=0;k<e->present_count;k++){const social_profile* p=social_get_profile(d,e->present[k]);igSameLine(0,6);
      igTextColored(event_has(e->joined,e->joined_count,e->present[k])?(ImVec4){.4f,1,.5f,1}:(ImVec4){.7f,.73f,.78f,1},"@%s",p?p->handle:"?");
      ImVec2 room;igGetContentRegionAvail(&room);if(k+1<e->present_count&&room.x<140){igNewLine();igDummy((ImVec2){8,1});}}
  } else if(e->count){igTextDisabled("%s",LocalizeText("TEXT_EVENT_PARTICIPANT_LABEL"));igSameLine(0,6);igTextColored((ImVec4){1,1,1,1},"%d",e->count);}
  // For those in a running event: how much longer to take part for it to count for them.
  if(status==1&&member&&e->attendance_needed>0&&event_has(e->joined,e->joined_count,d->self_id)) {
    long long had=e->attended<e->attendance_needed?e->attended:e->attendance_needed;bool enough=had>=e->attendance_needed;char overlay[48];
    snprintf(overlay,sizeof(overlay),"%d:%02d / %d:%02d",(int)(had/60),(int)(had%60),(int)(e->attendance_needed/60),(int)(e->attendance_needed%60));
    // Both in the middle of the card, under the participants.
    // Joined with too little of the event left for it to count: said plainly, in red.
    bool late=e->late&&!enough;
    char attend[160];if(enough)snprintf(attend,sizeof(attend),"%s",LocalizeText("TEXT_EVENT_ATTEND_DONE"));else if(late)snprintf(attend,sizeof(attend),"%s",LocalizeText("TEXT_EVENT_ATTEND_LATE"));else snprintf(attend,sizeof(attend),LocalizeText("TEXT_EVENT_ATTEND"),(int)((e->attendance_needed+59)/60));
    // The text itself is what sits in the middle, over the bar; its icon hangs to its left.
    {ImVec2 size;igCalcTextSize(&size,attend,NULL,false,-1);center_row(size.x);igSetCursorPosX(fmaxf(igGetCursorPosX()-igGetFontSize()-5,0));}
    // Their time has stopped (not playing on the event's server, the break run out): everything turns red, under an error icon.
    // The server says so; a server that does not is made up for by what this game knows of its own play.
    bool lapsed=event_played_at&&!strcmp(event_played_server,e->server)&&time(NULL)-event_played_at>180;
    bool stopped=((e->paused||lapsed)&&!enough)||late;
    if(stopped){char why[900];snprintf(why,sizeof(why),"%s\n\n%s",LocalizeText(late?"TEXT_EVENT_ATTEND_LATE_HINT":"TEXT_EVENT_ATTEND_PAUSED"),LocalizeText("TEXT_EVENT_ATTEND_HINT"));error_icon(why);igSameLine(0,5);}
    else privacy_hint(LocalizeText("TEXT_EVENT_ATTEND_HINT"));
    igTextColored(stopped?(ImVec4){1,.35f,.35f,1}:enough?(ImVec4){.4f,1,.5f,1}:igGetStyle()->Colors[ImGuiCol_TextDisabled],"%s",attend);
    center_row(260);
    igPushStyleColor_Vec4(ImGuiCol_PlotHistogram,stopped?(ImVec4){.85f,.22f,.22f,1}:enough?(ImVec4){.25f,.7f,.35f,1}:(ImVec4){.2f,.5f,.9f,1});igProgressBar((float)had/e->attendance_needed,(ImVec2){260,igGetTextLineHeight()+2},"");igPopStyleColor(1);
    // The time, in the middle of the bar (ImGui would put it at the end of the filled part).
    {ImVec2 min,max,size;igGetItemRectMin(&min);igGetItemRectMax(&max);igCalcTextSize(&size,overlay,NULL,false,-1);ImVec2 at={roundf((min.x+max.x-size.x)*.5f),roundf((min.y+max.y-size.y)*.5f)};
      ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+1,at.y+1},0xa0000000,overlay,NULL);ImDrawList_AddText_Vec2(igGetWindowDrawList(),at,0xffffffff,overlay,NULL);}
  }
  // Not in it yet, on the clan's page: what joining now would ask, or that it is too late for the rewards.
  else if(status==1&&member&&!listed&&e->attendance_needed>0&&!event_has(e->joined,e->joined_count,d->self_id)&&!event_has(e->present,e->present_count,d->self_id)) {
    char note[200];if(e->late)snprintf(note,sizeof(note),"%s",LocalizeText("TEXT_EVENT_JOIN_LATE"));else snprintf(note,sizeof(note),LocalizeText("TEXT_EVENT_JOIN_NEED"),(int)((e->attendance_needed+59)/60));
    centered_heading(note,e->late?(ImVec4){1,.55f,.3f,1}:(ImVec4){.65f,.7f,.75f,1});
  }
  // In the history, for the clan's members: what a completed event paid each participant, to how many, and in all.
  if(status==2&&member&&!listed) {
    char line[200],each[24],total[24];
    if(e->rewarded_count>0){snprintf(line,sizeof(line),LocalizeText("TEXT_EVENT_PAID"),points_text(e->reward,each,sizeof(each)),e->rewarded_count,points_text(e->reward*e->rewarded_count,total,sizeof(total)));igTextColored((ImVec4){.4f,.85f,1,1},"%s",line);
      if(e->rewarded){snprintf(line,sizeof(line),LocalizeText("TEXT_EVENT_PAID_YOU"),each);igTextColored((ImVec4){.4f,1,.5f,1},"%s",line);}}
    else igTextDisabled("%s",LocalizeText("TEXT_EVENT_PAID_NONE"));
  }
  // In the history, for a member who never joined it.
  if(e->missed&&!listed)igTextColored((ImVec4){1,.35f,.35f,1},"%s",LocalizeText("TEXT_EVENT_MISSED"));
  igEndGroup();
  bool can_connect=social_env&&social_env->usr->gdata.conn==DISCONNECTED;
  if(status==1&&listed) {
    // Outsiders go and fight; members go to their clan's page, where they join.
    const char* label=LocalizeText(member?"TEXT_EVENT_JOIN":"TEXT_EVENT_FIGHT");center_row(action_width(label));
    if(member){if(colored_action(LocalizeLabel("TEXT_EVENT_JOIN"),true)){team_id=e->team;raise_window(&dashboard_open);events_focus=true;}if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EVENT_JOIN_HINT"));}
    else{igBeginDisabled(!can_connect);if(colored_action(LocalizeLabel("TEXT_EVENT_FIGHT"),false))join_social_server(e->server);igEndDisabled();}
  }
  if(!listed) {
    // The control buttons, as one centred row: Join or Leave, Connect, and Cancel for the admins while it can still be cancelled.
    bool running=status==1&&member,joined=event_has(e->joined,e->joined_count,d->self_id);
    // Admins see Cancel Event on a planned event and Stop Event on a running one; too late to stop, it stays but greyed out. Testing Mode can always stop.
    bool cancellable=admin&&(status==0||status==1),too_late=status==1&&now-e->start>600&&!d->self_testing;
    const char* stop_text=status==1?"TEXT_EVENT_STOP":"TEXT_EVENT_CANCEL";
    const char* first=LocalizeText(joined?"TEXT_EVENT_LEAVE":"TEXT_EVENT_JOIN");
    float width=(running?action_width(first)+spacing+action_width(LocalizeText("TEXT_EVENT_CONNECT")):0)+(cancellable?action_width(LocalizeText(stop_text))+(running?spacing:0):0);
    if(running||cancellable)center_row(width);
    if(running) {
      if(joined){if(colored_action(LocalizeLabel("TEXT_EVENT_LEAVE"),false))run((social_command){.action=SOCIAL_LEAVE_EVENT,.item_id=e->id});if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EVENT_LEAVE_HINT"));}
      else{if(colored_action(LocalizeLabel("TEXT_EVENT_JOIN"),true))run((social_command){.action=SOCIAL_JOIN_EVENT,.item_id=e->id});if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EVENT_JOIN_HINT"));}
      igSameLine(0,-1);igBeginDisabled(!can_connect);
      // Blue once joined: connecting now counts for the event.
      if(joined){igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.38f,.82f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.5f,1,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.08f,.3f,.68f,1});}
      if(igButton(LocalizeLabel("TEXT_EVENT_CONNECT"),(ImVec2){0,0}))join_social_server(e->server);
      if(joined)igPopStyleColor(3);
      igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(joined?"TEXT_EVENT_CONNECT_JOINED_HINT":"TEXT_EVENT_CONNECT_HINT"));
    }
    if(cancellable){if(running)igSameLine(0,-1);igBeginDisabled(too_late);if(colored_action(LocalizeLabel(stop_text),false))run((social_command){.action=SOCIAL_CANCEL_EVENT,.item_id=e->id});igEndDisabled();
      if(too_late&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_EVENT_STOP_TOO_LATE"));}
  }
  igEndChild();igPopStyleColor(1);igPopID();
}
// A soft glow around a rectangle: a few widening outlines, fading out.
static void glow_rect(ImDrawList* draw,ImVec2 low,ImVec2 high,ImU32 color,float rounding){
  for(int k=4;k>=1;k--){ImU32 faded=(color&0x00ffffff)|((ImU32)(((color>>24)&0xff)*(.14f*(5-k)))<<24);ImDrawList_AddRect(draw,(ImVec2){low.x-k*1.5f,low.y-k*1.5f},(ImVec2){high.x+k*1.5f,high.y+k*1.5f},faded,rounding+k*1.5f,0,2);}
  ImDrawList_AddRect(draw,low,high,color,rounding,0,1.5f);
}
// The event's time as a clock to turn: grab the short hand for the hour or the long one for the minutes (in
// fives) and turn it; AM and PM beside it say which half of the day. The time chosen is written under it.
static void event_clock(int* hour,int* minute,bool disabled){
  const float size=156,r=size*.5f;const float tau=6.2831853f;
  ImVec2 pos;igGetCursorScreenPos(&pos);ImVec2 c={pos.x+r,pos.y+r};
  static int grabbed;  // 0 nothing, 1 the hour hand, 2 the minute hand
  igInvisibleButton("##event_clock",(ImVec2){size,size},0);
  bool hovered=igIsItemHovered(0)&&!disabled,active=igIsItemActive()&&!disabled;
  ImVec2 mouse=igGetIO_Nil()->MousePos;float dx=mouse.x-c.x,dy=mouse.y-c.y,distance=sqrtf(dx*dx+dy*dy);
  // Turned from 12 o'clock, clockwise, as a share of a turn.
  float turn=atan2f(dx,-dy)/tau;if(turn<0)turn+=1;
  float hour_turn=((*hour%12)+*minute/60.f)/12,minute_turn=*minute/60.f;
  ImVec2 hour_end={c.x+sinf(hour_turn*tau)*r*.5f,c.y-cosf(hour_turn*tau)*r*.5f},minute_end={c.x+sinf(minute_turn*tau)*r*.78f,c.y-cosf(minute_turn*tau)*r*.78f};
  // Which hand the pointer would take: the knob nearer to it, else by how far from the middle.
  int closest=0;if(hovered||active){float hx=mouse.x-hour_end.x,hy=mouse.y-hour_end.y,mx=mouse.x-minute_end.x,my=mouse.y-minute_end.y;closest=hx*hx+hy*hy<mx*mx+my*my?1:2;if(hx*hx+hy*hy>400&&mx*mx+my*my>400)closest=distance<r*.62f?1:2;}
  if(igIsItemActivated()&&!disabled)grabbed=closest;
  if(!active)grabbed=0;
  if(grabbed==1){int h12=(int)lroundf(turn*12)%12;*hour=(*hour>=12?12:0)+h12;}
  if(grabbed==2){int m=((int)lroundf(turn*12)%12)*5;*minute=m;}
  if(hovered||active)igSetMouseCursor(grabbed||closest?ImGuiMouseCursor_Hand:ImGuiMouseCursor_Arrow);
  ImDrawList* draw=igGetWindowDrawList();float fade=disabled?.4f:1;
  ImU32 accent=igColorConvertFloat4ToU32((ImVec4){.35f,.72f,1,fade}),gold=igColorConvertFloat4ToU32((ImVec4){1,.78f,.35f,fade});
  // The face, with a glowing rim.
  for(int k=5;k>=1;k--)ImDrawList_AddCircle(draw,c,r-2+k*1.6f,igColorConvertFloat4ToU32((ImVec4){.35f,.72f,1,.07f*(6-k)*fade}),64,2);
  ImDrawList_AddCircleFilled(draw,c,r-2,igColorConvertFloat4ToU32((ImVec4){.07f,.10f,.14f,1}),64);
  ImDrawList_AddCircle(draw,c,r-2,accent,64,2);
  for(int k=0;k<60;k++){float a=k/60.f*tau,inner=k%5?r*.88f:r*.80f;ImDrawList_AddLine(draw,(ImVec2){c.x+sinf(a)*inner,c.y-cosf(a)*inner},(ImVec2){c.x+sinf(a)*(r-7),c.y-cosf(a)*(r-7)},k%5?0x50ffffff:igColorConvertFloat4ToU32((ImVec4){.85f,.9f,1,.8f*fade}),k%5?1:2);}
  for(int k=1;k<=12;k++){float a=k/12.f*tau;char number[4];snprintf(number,sizeof(number),"%d",*hour>=12?(k==12?12:k+12):k);ImVec2 size_text;igCalcTextSize(&size_text,number,NULL,false,-1);float at=r*.66f;
    bool lit=(*hour%12)==(k%12);ImDrawList_AddText_Vec2(draw,(ImVec2){c.x+sinf(a)*at-size_text.x*.5f,c.y-cosf(a)*at-size_text.y*.5f},lit?gold:igColorConvertFloat4ToU32((ImVec4){.75f,.8f,.88f,fade}),number,NULL);}
  // The hands: the hour's short and gold, the minutes' long and blue; the grabbed or hovered one's knob grows.
  ImDrawList_AddLine(draw,c,hour_end,gold,5);ImDrawList_AddCircleFilled(draw,hour_end,(grabbed==1||(!grabbed&&closest==1))?8:6,gold,20);
  ImDrawList_AddLine(draw,c,minute_end,accent,3);ImDrawList_AddCircleFilled(draw,minute_end,(grabbed==2||(!grabbed&&closest==2))?8:6,accent,20);
  ImDrawList_AddCircleFilled(draw,c,5,0xffffffff,16);
  if(hovered&&!grabbed)igSetTooltip("%s",LocalizeText("TEXT_EVENT_CLOCK_HINT"));
  // AM / PM, stacked beside the face.
  igSameLine(0,12);igBeginGroup();igDummy((ImVec2){0,r-igGetFrameHeight()-4});
  for(int half=0;half<2;half++){bool on=(*hour>=12)==half;igPushID_Int(half);if(on)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.42f,.86f,1});
    igBeginDisabled(disabled);if(igButton(half?"PM":"AM",(ImVec2){48,0})&&!on)*hour=(*hour+12)%24;igEndDisabled();
    if(on){igPopStyleColor(1);ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);if(!disabled)glow_rect(draw,low,high,accent,igGetStyle()->FrameRounding);}
    igPopID();}
  igEndGroup();
  // The time chosen, large, under the clock.
  {char text[16];snprintf(text,sizeof(text),"%02d:%02d",*hour,*minute);ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   igPushFont(bold?bold:igGetFont(),igGetFontSize()*1.6f);ImVec2 size_text;igCalcTextSize(&size_text,text,NULL,false,-1);
   igSetCursorScreenPos((ImVec2){c.x-size_text.x*.5f,pos.y+size+6});igTextColored(disabled?(ImVec4){.5f,.55f,.6f,1}:(ImVec4){.85f,.93f,1,1},"%s",text);igPopFont();}
}
// A month as a grid of days to pick the event's day from: today up to thirty days on.
static void event_calendar(int* year,int* month,int* day) {
  static int shown_year,shown_month;if(!shown_year){shown_year=*year;shown_month=*month;}
  time_t today_time=time(NULL);struct tm today=*localtime(&today_time);
  time_t last_time=today_time+30*86400;struct tm last=*localtime(&last_time);
  struct tm first={.tm_year=shown_year-1900,.tm_mon=shown_month-1,.tm_mday=1,.tm_hour=12,.tm_isdst=-1};mktime(&first);
  char title[40];strftime(title,sizeof(title),"%B %Y",&first);float cell=igGetFrameHeight()+4;
  if(igButton("<##month",(ImVec2){cell,0})){if(--shown_month<1){shown_month=12;shown_year--;}}
  igSameLine(0,-1);ImVec2 size;igCalcTextSize(&size,title,NULL,false,-1);float width=cell*7+igGetStyle()->ItemSpacing.x*6;
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(width-2*cell-2*igGetStyle()->ItemSpacing.x-size.x)*.5f));igAlignTextToFramePadding();igTextUnformatted(title,NULL);
  igSameLine(0,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(width-2*cell-2*igGetStyle()->ItemSpacing.x-size.x)*.5f));if(igButton(">##month",(ImVec2){cell,0})){if(++shown_month>12){shown_month=1;shown_year++;}}
  // Monday first. tm_wday counts from Sunday.
  int lead=(first.tm_wday+6)%7,days=31;{struct tm probe={.tm_year=shown_year-1900,.tm_mon=shown_month,.tm_mday=0,.tm_hour=12,.tm_isdst=-1};mktime(&probe);days=probe.tm_mday;}
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){0,igGetStyle()->FramePadding.y});
  for(int slot=0;slot<lead+days;slot++) {
    if(slot%7)igSameLine(0,-1);
    if(slot<lead){igDummy((ImVec2){cell,cell});continue;}
    int number=slot-lead+1;long stamp=(long)shown_year*10000+shown_month*100+number;
    bool allowed=stamp>=(long)(today.tm_year+1900)*10000+(today.tm_mon+1)*100+today.tm_mday&&stamp<=(long)(last.tm_year+1900)*10000+(last.tm_mon+1)*100+last.tm_mday;
    bool chosen=*year==shown_year&&*month==shown_month&&*day==number;char label[16];snprintf(label,sizeof(label),"%d##day%d",number,number);
    bool is_today=shown_year==today.tm_year+1900&&shown_month==today.tm_mon+1&&number==today.tm_mday;
    igBeginDisabled(!allowed);
    if(chosen)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.42f,.86f,1});else if(allowed)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.14f,.22f,.32f,1});
    if(chosen||allowed)igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.5f,.95f,1});
    if(igButton(label,(ImVec2){cell,cell})){*year=shown_year;*month=shown_month;*day=number;}
    if(chosen||allowed)igPopStyleColor(2);
    // The chosen day glows; today has a ring.
    {ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);ImDrawList* draw=igGetWindowDrawList();
     if(chosen)glow_rect(draw,low,high,igColorConvertFloat4ToU32((ImVec4){.35f,.7f,1,1}),igGetStyle()->FrameRounding);
     else if(is_today&&allowed)ImDrawList_AddRect(draw,low,high,0xffffd070,igGetStyle()->FrameRounding,0,1.5f);}
    igEndDisabled();
  }
  igPopStyleVar(1);
}
// Host Event: when, how long, where and towards which goals.
static void event_create_popup(const social_snapshot* d,const social_team* team) {
  static bool now_start=true;static int year,month,day,hour=20,minute,length=60;static char server[32];
  // Make Repetitive: held again every repeat_hours, counted from one start to the next.
  static bool repeat;static int repeat_hours=24;
  static struct{int kind,target;social_id enemy;} goals[SOCIAL_EVENT_GOALS];static int goal_count;
  ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){520,0},ImGuiCond_Always);
  // Room between the window's edges and its rows, as in the Settings' background windows.
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));
  bool hosting=igBeginPopupModal(LocalizeLabel("TEXT_EVENT_HOST"),NULL,ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings);
  igPopStyleVar(1);
  if(!hosting)return;
  track_social_keyboard_focus();
  if(igIsWindowAppearing()){if(!server[0]&&social_env)snprintf(server,sizeof(server),"%s",social_env->usr->usrs.ipv4);if(!year){time_t today=time(NULL);struct tm* local=localtime(&today);year=local->tm_year+1900;month=local->tm_mon+1;day=local->tm_mday;}}
  // Each row: its label on the left, its input filling the right.
#define EVENT_ROW(text) igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText(text),NULL);igTableSetColumnIndex(1);igSetNextItemWidth(-1)
  igSeparatorText(LocalizeText("TEXT_EVENT_START"));
  if(igBeginTable("event_start",2,0,(ImVec2){0,0},0)) {
    igTableSetupColumn("label",ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("input",ImGuiTableColumnFlags_WidthStretch,1.6f,0);
    EVENT_ROW("TEXT_EVENT_START_NOW");igCheckbox("##start_now",&now_start);
    igBeginDisabled(now_start);
    EVENT_ROW("TEXT_EVENT_DAY");char date[32];snprintf(date,sizeof(date),"%04d-%02d-%02d###event_date",year,month,day);
    // The day opens a calendar; the time sits beside it as hour and minute.
    // The day: a glowing button with the calendar's icon, opening the calendar.
    {char shown[64];snprintf(shown,sizeof(shown),"\xee\xa5\x93  %s",date);
     igPushStyleColor_Vec4(ImGuiCol_Button,now_start?(ImVec4){.16f,.18f,.21f,1}:(ImVec4){.10f,.26f,.48f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.16f,.38f,.70f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.20f,.45f,.85f,1});
     igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){10,6});
     if(igButton(shown,(ImVec2){-1,0}))igOpenPopup_Str("##event_calendar",0);
     igPopStyleVar(1);igPopStyleColor(3);
     if(!now_start){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);glow_rect(igGetWindowDrawList(),low,high,igColorConvertFloat4ToU32(igIsItemHovered(0)?(ImVec4){.5f,.8f,1,1}:(ImVec4){.35f,.7f,1,.85f}),igGetStyle()->FrameRounding);}}
    if(igBeginPopup("##event_calendar",0)){event_calendar(&year,&month,&day);igEndPopup();}
    EVENT_ROW("TEXT_EVENT_TIME");{igDummy((ImVec2){0,4});ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-156-60)*.5f));
      event_clock(&hour,&minute,now_start);igDummy((ImVec2){0,4});}
    igEndDisabled();
    EVENT_ROW("TEXT_EVENT_LENGTH");igSliderInt("##length",&length,15,240,LocalizeText("TEXT_EVENT_MINUTES"),ImGuiSliderFlags_AlwaysClamp);length-=length%15;if(length<15)length=15;
    // Make Repetitive: the next one is planned by the server when this one ends, never sooner than it can end.
    EVENT_ROW("TEXT_EVENT_REPEAT");igCheckbox("##repeat",&repeat);
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EVENT_REPEAT_HINT"));
    if(repeat){int least=(length+59)/60;if(repeat_hours<least)repeat_hours=least;
      EVENT_ROW("TEXT_EVENT_REPEAT_EVERY");igSliderInt("##repeat_hours",&repeat_hours,least,168,LocalizeText("TEXT_EVENT_REPEAT_HOURS"),ImGuiSliderFlags_AlwaysClamp);}
    // The servers of the main menu's list, or any address typed in.
    EVENT_ROW("TEXT_EVENT_SERVER");
    if(igBeginCombo("##event_server_list",server[0]?server:LocalizeText("TEXT_EVENT_SERVER_PICK"),0)){
      for(int k=0;k<ui_title_screen_server_count();k++){const char* id="";const char* address=ui_title_screen_server(k,&id);char label[80];if(id[0])snprintf(label,sizeof(label),"%s  (%s)",address,id);else snprintf(label,sizeof(label),"%s",address);
        igPushID_Int(k);if(igSelectable_Bool(label,!strcmp(address,server),0,(ImVec2){0,0}))snprintf(server,sizeof(server),"%s",address);igPopID();}
      igEndCombo();}
    EVENT_ROW("TEXT_EVENT_SERVER_CUSTOM");igInputTextWithHint("##event_server","0.0.0.0:444",server,sizeof(server),0,NULL,NULL);
    igEndTable();
  }
  igSeparatorText(LocalizeText("TEXT_EVENT_GOALS"));
  // A testing admin may ask for almost nothing, to try an event out.
  bool testing=d->self_testing;int remove_goal=-1;
  if(igBeginTable("event_goals",3,0,(ImVec2){0,0},0)) {
    igTableSetupColumn("label",ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("input",ImGuiTableColumnFlags_WidthStretch,1.6f,0);igTableSetupColumn("remove",ImGuiTableColumnFlags_WidthFixed,igGetFrameHeight(),0);
    for(int g=0;g<goal_count;g++) {
      int kind=goals[g].kind,low=testing?1:event_goal_limits[kind][0],high=event_goal_limits[kind][1];
      igPushID_Int(g);igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(event_goal_name(kind),NULL);
      // Score: how several Score goals share one game.
      if(kind==1)info_hint(LocalizeText("TEXT_EVENT_SCORE_INFO"));
      igTableSetColumnIndex(1);
      // The value that kind of goal asks for: a score, minutes, kills or snakes.
      const char* unit=LocalizeText(kind==1?"TEXT_EVENT_UNIT_SCORE":kind==2?"TEXT_EVENT_UNIT_MINUTES":kind==3?"TEXT_EVENT_UNIT_KILLS":"TEXT_EVENT_UNIT_SNAKES");
      ImVec2 room;igGetContentRegionAvail(&room);igSetNextItemWidth(kind==3?(room.x-igGetStyle()->ItemSpacing.x)*.45f:-1);
      if(kind==1)igInputInt("##value",&goals[g].target,10000,50000,0);else igSliderInt("##value",&goals[g].target,low,high,unit,ImGuiSliderFlags_AlwaysClamp);
      if(goals[g].target<low)goals[g].target=low;if(goals[g].target>high)goals[g].target=high;
      if(kind==1&&igIsItemHovered(0))igSetTooltip(LocalizeText("TEXT_EVENT_SCORE_HINT"),low,high);
      if(kind==3) {
        // Clan War: the clan to fight, or any.
        const social_team* enemy=goals[g].enemy?social_get_team(d,goals[g].enemy):NULL;char shown[80];if(enemy)snprintf(shown,sizeof(shown),"[%s] %s",enemy->tag[0]?enemy->tag:enemy->name,enemy->name);else snprintf(shown,sizeof(shown),"%s",LocalizeText("TEXT_EVENT_ENEMY_ANY"));
        igSameLine(0,-1);igSetNextItemWidth(-1);
        if(igBeginCombo("##enemy",shown,0)){
          if(igSelectable_Bool(LocalizeText("TEXT_EVENT_ENEMY_ANY"),!goals[g].enemy,0,(ImVec2){0,0}))goals[g].enemy=0;
          for(size_t k=0;k<d->team_count;k++){const social_team* other=&d->teams[k];if(other->id==team->id||other->pending_review)continue;char label[96];snprintf(label,sizeof(label),"[%s] %s##%u",other->tag[0]?other->tag:other->name,other->name,other->id);if(igSelectable_Bool(label,goals[g].enemy==other->id,0,(ImVec2){0,0}))goals[g].enemy=other->id;}
          igEndCombo();}
      }
      igTableSetColumnIndex(2);if(ui_social_icon_button("##remove_goal",0xea0f,(ImVec2){igGetFrameHeight(),igGetFrameHeight()}))remove_goal=g;
      igPopID();
    }
    igEndTable();
  }
  if(remove_goal>=0){memmove(&goals[remove_goal],&goals[remove_goal+1],(size_t)(goal_count-remove_goal-1)*sizeof(goals[0]));goal_count--;}
  // Clan War only counts kills of players who use this client and are in a clan: say so, and what helps.
  {bool war=false;for(int g=0;g<goal_count;g++)if(goals[g].kind==3)war=true;
    if(war){igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.7f,.3f,1});igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_EVENT_WAR_NOTICE"),NULL);igPopTextWrapPos();igPopStyleColor(1);}}
  // Add Goal, centred: the same goal may be added twice, and must then be reached twice.
  center_row(action_width(LocalizeText("TEXT_EVENT_ADD_GOAL")));
  igBeginDisabled(goal_count>=SOCIAL_EVENT_GOALS);if(igButton(LocalizeLabel("TEXT_EVENT_ADD_GOAL"),(ImVec2){0,0}))igOpenPopup_Str("##add_goal",0);igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_EVENT_ADD_GOAL_HINT"));
  if(igBeginPopup("##add_goal",0)){for(int kind=1;kind<=4;kind++)if(igSelectable_Bool(event_goal_name(kind),false,0,(ImVec2){0,0})&&goal_count<SOCIAL_EVENT_GOALS){goals[goal_count].kind=kind;goals[goal_count].target=event_goal_defaults[kind];goals[goal_count].enemy=0;goal_count++;}igEndPopup();}
  igSpacing();
  // The start in this computer's time, as the moment the server will compare with its own clock.
  long long start=0;if(!now_start){struct tm when={.tm_year=year-1900,.tm_mon=month-1,.tm_mday=day,.tm_hour=hour,.tm_min=minute,.tm_isdst=-1};start=(long long)mktime(&when);}
  // The tier these goals make, as the server will work it out.
  if(goal_count){int tier=0;for(int g=0;g<goal_count;g++)if(event_goal_tier(goals[g].kind,goals[g].target)>tier)tier=event_goal_tier(goals[g].kind,goals[g].target);if(goal_count>=4&&tier<3)tier++;
    // The tier on its own strip, with room above and below so it does not crowd Add Goal or the buttons.
    igDummy((ImVec2){0,6});event_strip(tier,event_tier_name(tier));
    // Under it, what each participant can earn: every goal pays by its own tier (0.5, 1, 2 or 3 quest points).
    {static const double goal_points[4]={.5,1,2,3};double reward=0;for(int g=0;g<goal_count;g++){int goal_tier=event_goal_tier(goals[g].kind,goals[g].target);reward+=goal_points[goal_tier>=0&&goal_tier<4?goal_tier:0];}
      char number[24],line[120];snprintf(line,sizeof(line),LocalizeText("TEXT_EVENT_POSSIBLE_REWARDS"),points_text(reward,number,sizeof(number)));
      ImVec2 size;igCalcTextSize(&size,line,NULL,false,-1);center_row(size.x+igGetFontSize()+5);igTextColored((ImVec4){.4f,.85f,1,1},"%s",line);info_hint(LocalizeText("TEXT_EVENT_POSSIBLE_REWARDS_HINT"));}
    // And the clan's own reward: stash points by each goal's tier (5, 10, 20, 30), claimed from its Mail.
    {static const int goal_stash[4]={5,10,20,30};int stash=0;for(int g=0;g<goal_count;g++){int goal_tier=event_goal_tier(goals[g].kind,goals[g].target);stash+=goal_stash[goal_tier>=0&&goal_tier<4?goal_tier:0];}
      char line[120];snprintf(line,sizeof(line),LocalizeText("TEXT_EVENT_CLAN_REWARD"),stash);
      ImVec2 size;igCalcTextSize(&size,line,NULL,false,-1);center_row(size.x+igGetFontSize()+5);igTextColored((ImVec4){.93f,.76f,.3f,1},"%s",line);info_hint(LocalizeText("TEXT_EVENT_CLAN_REWARD_HINT"));}
    igDummy((ImVec2){0,6});}
  bool past=!now_start&&start<(long long)time(NULL);const char* problem=past?"TEXT_EVENT_IN_PAST":!goal_count?"TEXT_EVENT_PICK_GOALS":!server[0]?"TEXT_EVENT_PICK_SERVER":NULL;
  // What the server would refuse is refused here, at Create Event, and said why: a clan's events keep a break
  // between them. A new one may not start within the break after the last that ran, nor within it of another
  // that is running or planned; further ahead it can be planned freely. Not in testing mode.
  char held[240]="";
  if(!problem&&!d->self_testing) {
    int pause_hours=team->event_pause_hours>0?team->event_pause_hours:CLAN_EVENT_PAUSE_HOURS;long long pause=pause_hours*3600LL,begins=now_start?(long long)time(NULL):start,ends=begins+length*60LL;
    // The earliest start that clears whatever is in the way: the last event's break, or another event's.
    long long earliest=begins<team->next_event_at?team->next_event_at:0;
    for(size_t k=0;k<d->event_count;k++){const social_event* other=&d->events[k];if(other->team!=team->id||(other->status!=0&&other->status!=1))continue;
      if(begins<other->start+other->duration+pause&&other->start<ends+pause&&other->start+other->duration+pause>earliest)earliest=other->start+other->duration+pause;}
    if(earliest){char when[40]="";time_t at=(time_t)earliest;struct tm* local=localtime(&at);if(local)strftime(when,sizeof(when),"%Y-%m-%d %H:%M",local);
      snprintf(held,sizeof(held),LocalizeText("TEXT_EVENT_HOST_EARLIEST"),pause_hours,when);}
  }
  if(problem||held[0]){const char* text=problem?LocalizeText(problem):held;centered_heading(text,(ImVec4){1,.35f,.35f,1});}
  // Create Event and Cancel, centred as a pair.
  center_row(action_width(LocalizeText("TEXT_EVENT_CREATE"))+igGetStyle()->ItemSpacing.x+action_width(LocalizeText("TEXT_CANCEL_19766ED6")));
  igBeginDisabled(problem!=NULL||held[0]);
  if(colored_action(LocalizeLabel("TEXT_EVENT_CREATE"),true)) {
    char code[160]="";size_t used=0;for(int g=0;g<goal_count;g++)used+=(size_t)snprintf(code+used,sizeof(code)-used,used?",%d:%d:%u":"%d:%d:%u",goals[g].kind,goals[g].target,goals[g].enemy);
    if(run((social_command){.action=SOCIAL_CREATE_EVENT,.team_id=team->id,.item_id=(social_id)start,.duration_seconds=length*60,.value=repeat?repeat_hours:0,.text=server,.code=code})){goal_count=0;igCloseCurrentPopup();}
  }
  igEndDisabled();igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_CANCEL_19766ED6"),false))igCloseCurrentPopup();
#undef EVENT_ROW
  igEndPopup();
}
// The Events tab of a clan's page: running first, then what is planned, then
// the history, newest first or by how it ended; Host Event for its admins at the bottom.
static void draw_clan_events(const social_snapshot* d,const social_team* team,const social_membership* me) {
  bool admin=me&&!social_is_suspended(me)&&me->role>=SOCIAL_ADMIN;int shown=0;
  // How the history is ordered: newest first, or those that ended one way before the others.
  static int history_sort;
  // None at all: the label in the middle of the panel, Host Event right under it.
  {bool any=false;for(size_t k=0;k<d->event_count;k++)if(d->events[k].team==team->id&&d->events[k].status<=4)any=true;
   if(!any){empty_state(LocalizeText("TEXT_EVENT_NONE"),admin?igGetFrameHeightWithSpacing()+8:0);
    if(admin){igSpacing();center_row(action_width(LocalizeText("TEXT_EVENT_HOST")));if(colored_action(LocalizeLabel("TEXT_EVENT_HOST"),true))igOpenPopup_Str(LocalizeLabel("TEXT_EVENT_HOST"),0);event_create_popup(d,team);}
    return;}}
  ui_social_begin_child("clan_event_list",(ImVec2){0,admin?-igGetFrameHeightWithSpacing()-4:0},0,0);
  for(int pass=0;pass<2;pass++)for(size_t k=d->event_count;k>0;k--) {
    const social_event* e=&d->events[k-1];if(e->team!=team->id)continue;
    int group=e->status==1?0:e->status==0?1:2;if(group!=pass)continue;
    event_card(d,e,false);igDummy((ImVec2){0,4});shown++;
  }
  // The history, newest first within each status. rank: where completed, failed and cancelled events come for each order.
  static const int rank[4][3]={{0,0,0},{0,1,2},{1,0,2},{1,2,0}};size_t history[128];int past=0;
  for(size_t k=d->event_count;k>0&&past<128;k--) {
    const social_event* e=&d->events[k-1];if(e->team!=team->id||e->status<2||e->status>4)continue;
    int at=past++;while(at>0&&rank[history_sort][d->events[history[at-1]].status-2]>rank[history_sort][e->status-2]){history[at]=history[at-1];at--;}history[at]=k-1;
  }
  if(past) {
    igSeparatorText(LocalizeText("TEXT_EVENT_HISTORY"));
    // How the clan's events went, in all: those completed and those failed.
    {int won=0,lost=0;for(int k=0;k<past;k++){int outcome=d->events[history[k]].status;if(outcome==2)won++;else if(outcome==3)lost++;}
      char tally[160];snprintf(tally,sizeof(tally),LocalizeText("TEXT_EVENT_TALLY"),won,lost);centered_heading(tally,(ImVec4){.85f,.88f,.92f,1});}
    igAlignTextToFramePadding();igText("%s",LocalizeText("TEXT_SORT_BY_C9129025"));igSameLine(0,8);igSetNextItemWidth(190);
    igCombo_Str_arr("##sort_event_history",&history_sort,(const char*[]){LocalizeText("TEXT_EVENT_SORT_NEWEST"),LocalizeText("TEXT_EVENT_SORT_COMPLETED"),LocalizeText("TEXT_EVENT_SORT_FAILED"),LocalizeText("TEXT_EVENT_SORT_CANCELLED")},4,-1);igDummy((ImVec2){0,2});
    for(int k=0;k<past;k++){event_card(d,&d->events[history[k]],false);igDummy((ImVec2){0,4});shown++;}
  }
  if(!shown)centered_heading(LocalizeText("TEXT_EVENT_NONE"),(ImVec4){.65f,.7f,.75f,1});
  igEndChild();
  if(admin){
    // Host Event always opens: what cannot be hosted (one event at a time, the break after each) is refused inside,
    // at Create Event, so that an event can still be planned for a time that is allowed.
    center_row(action_width(LocalizeText("TEXT_EVENT_HOST")));
    if(colored_action(LocalizeLabel("TEXT_EVENT_HOST"),true))igOpenPopup_Str(LocalizeLabel("TEXT_EVENT_HOST"),0);
    if(igIsItemHovered(0)){char rule[200];snprintf(rule,sizeof(rule),LocalizeText("TEXT_EVENT_HOST_RULE"),team->event_pause_hours>0?team->event_pause_hours:CLAN_EVENT_PAUSE_HOURS);igSetTooltip("%s",rule);}
    event_create_popup(d,team);}
}
// The Notice Board (backend notice_board.go): the admins' notices, in the game's language when one was written in
// it, else in English. Those not seen yet (of the last 30 days) open by themselves on the main menu; all of them stay
// on the board, opened from the Social window's toolbar.
static bool notice_board_open,notice_popup_requested;
static social_id notice_popup_shown;
// The language the notices are shown in: the game's (its file is default.lang, br.lang or cl.lang).
static int notice_lang(void){
  const char* code=localization_active_code();
  for(size_t i=0;i<localization_language_count();i++){const language_info* l=localization_language(i);if(!l||strcmp(l->code,code))continue;
    const char* file=strrchr(l->filename,'/');const char* back=strrchr(l->filename,'\\');if(back>file)file=back;file=file?file+1:l->filename;
    if(!strncmp(file,"br.",3))return SOCIAL_NOTICE_LANG_BR;if(!strncmp(file,"cl.",3))return SOCIAL_NOTICE_LANG_CL;}
  return SOCIAL_NOTICE_LANG_EN;
}
static const char* notice_part(const char (*parts)[1600],int lang){return parts[lang][0]?parts[lang]:parts[SOCIAL_NOTICE_LANG_EN];}
static bool board_notice_translation_source(const social_board_notice* n,int lang,char* source,size_t size){
  char own[8];translate_own_language(own,sizeof(own));
  if(!strcmp(own,"en"))return false;
  const char* title=lang!=SOCIAL_NOTICE_LANG_EN&&n->title[lang][0]?"":n->title[SOCIAL_NOTICE_LANG_EN];
  const char* body=lang!=SOCIAL_NOTICE_LANG_EN&&n->text[lang][0]?"":n->text[SOCIAL_NOTICE_LANG_EN];
  snprintf(source,size,"%s%s%s",title,title[0]&&body[0]?"\n\n":"",body);
  return source[0]!=0;
}
static bool board_notice_translation_new(const social_snapshot* d){
  if(ui_settings_seen("BOARD_NOTICE_TRANSLATE"))return false;
  char source[1728];int lang=notice_lang();
  for(size_t i=0;i<d->board_notice_count;i++)if(board_notice_translation_source(&d->board_notices[i],lang,source,sizeof(source)))return true;
  return false;
}
static int notice_board_unseen(const social_snapshot* d){int n=0;for(size_t i=0;i<d->board_notice_count;i++)n+=d->board_notices[i].id>d->notice_board_seen&&!d->board_notices[i].not_for_you;return n;}
// Who a notice is for, as staff see it on each notice: its groups (Everyone when none) and its clients (when not all).
static void notice_audience(const social_board_notice* n,char* out,size_t size){
  static const char* clients[]={"TEXT_NOTICE_CLIENT_PC","TEXT_NOTICE_CLIENT_WEB_PC","TEXT_NOTICE_CLIENT_WEB_MOBILE","TEXT_NOTICE_CLIENT_EXTENSION","TEXT_NOTICE_CLIENT_APK"};
  static const char* targets[]={"TEXT_NOTICE_TARGET_EVERYONE","TEXT_NOTICE_TARGET_CLAN_ADMINS","TEXT_NOTICE_TARGET_CLAN_OWNERS","TEXT_NOTICE_TARGET_VERIFIED","TEXT_NOTICE_TARGET_VIP","TEXT_NOTICE_TARGET_VIP_PERMANENT","TEXT_NOTICE_TARGET_ADMINS","TEXT_NOTICE_TARGET_DEVELOPERS"};
  char who[512]="";size_t used=0;unsigned groups=n->targets?n->targets:1u;
  for(int b=0;b<8;b++)if(groups&(1u<<b))used+=snprintf(who+used,used<sizeof(who)?sizeof(who)-used:0,"%s%s",used?", ":"",LocalizeText(targets[b]));
  if(n->clients){bool first=true;for(int b=0;b<5;b++)if(n->clients&(1u<<b)){used+=snprintf(who+used,used<sizeof(who)?sizeof(who)-used:0,"%s%s",first?" \xc2\xb7 ":", ",LocalizeText(clients[b]));first=false;}}
  snprintf(out,size,LocalizeText("TEXT_NOTICE_FOR"),who);
}
// Opened from the Social tour: short tours of the windows its buttons open (ui/tour.c).
static const tour_step events_tour[]={
 {"tabs","TEXT_TOUR_EVENTS_TABS","TEXT_TOUR_EVENTS_TABS_BODY",{"events.tabs"}},
 {"window","TEXT_TOUR_EVENTS_WINDOW","TEXT_TOUR_EVENTS_WINDOW_BODY",{"events.window"}},
};
static const tour_step notice_board_tour[]={{"window","TEXT_TOUR_NOTICE_BOARD","TEXT_TOUR_NOTICE_BOARD_BODY",{"notice.window"}}};
static const tour_step notifications_tour[]={{"window","TEXT_TOUR_NOTIFICATIONS","TEXT_TOUR_NOTIFICATIONS_BODY",{"notifications.window"}}};
static const tour_step help_tour[]={
 {"search","TEXT_TOUR_HELP_SEARCH","TEXT_TOUR_HELP_SEARCH_BODY",{"help.search"}},
 {"window","TEXT_TOUR_HELP_WINDOW","TEXT_TOUR_HELP_WINDOW_BODY",{"help.window"}},
};
static const tour_step skin_repo_tour[]={
 {"toolbar","TEXT_TOUR_REPO_TOOLBAR","TEXT_TOUR_REPO_TOOLBAR_BODY",{"repo.toolbar"}},
 {"skins","TEXT_TOUR_REPO_SKINS","TEXT_TOUR_REPO_SKINS_BODY",{NULL}},
};
#define TOUR_COUNT(steps) ((int)(sizeof(steps)/sizeof(steps[0])))
static void notice_board_show(void){raise_window(&notice_board_open);}
// One notice: its title in the boards' blue, its date, its text wrapped.
static void board_notice_card(const social_board_notice* n,int lang){
  const char* title=n->title[lang][0]?n->title[lang]:n->title[SOCIAL_NOTICE_LANG_EN];
  igPushID_Int((int)n->id);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
  if(ui_social_begin_child("##notice_card",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0)){
    igTextColored((ImVec4){.55f,.8f,1,1},"%s",title);
    char when[40];date_text(n->created,when,sizeof(when));igTextDisabled("%s",when);
    const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
    if(me&&me->community_role>=2){char who[640];notice_audience(n,who,sizeof(who));igPushTextWrapPos(0);igTextDisabled("%s",who);if(n->not_for_you)igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText("TEXT_NOTICE_NOT_FOR_YOU"));igPopTextWrapPos();}
    link_source links={n->author,0,1};ImVec2 room;igGetContentRegionAvail(&room);
    draw_rich_text(d,notice_part(n->text,lang),NULL,false,links,fmaxf(1,room.x));
    char source[1728];
    if(board_notice_translation_source(n,lang,source,sizeof(source)))notice_translation(d,n->id,source,"en","BOARD_NOTICE_TRANSLATE",links);
  }
  igEndChild();igPopStyleColor(1);igPopID();
}
static void mark_notices_seen(const social_snapshot* d){if(d->board_notice_count&&d->board_notices[0].id>d->notice_board_seen)run((social_command){.action=SOCIAL_NOTICE_BOARD_SEEN,.item_id=d->board_notices[0].id});}
static void draw_notice_board(void){
  if(notice_board_open&&tour_part_done("sub_notice_board"))notice_board_open=false;
  if(!notice_board_open)return;const social_snapshot* d=social_service_get(&service);if(!d->available){notice_board_open=false;return;}
  igSetNextWindowSize((ImVec2){560,520},ImGuiCond_Appearing);
  if(begin_auxiliary(LocalizeLabel("TEXT_NOTICE_BOARD"),&notice_board_open)){
    tour_offer_sub("sub_notice_board",notice_board_tour,TOUR_COUNT(notice_board_tour),false,true);tour_target_window("notice.window");
    if(igIsWindowAppearing())mark_notices_seen(d);
    int lang=notice_lang();
    if(!d->board_notice_count)centered_heading(LocalizeText("TEXT_NOTICE_BOARD_EMPTY"),(ImVec4){.65f,.7f,.75f,1});
    for(size_t i=0;i<d->board_notice_count;i++){board_notice_card(&d->board_notices[i],lang);igSpacing();}
  }
  igEnd();
}
// A claimable clan a developer assigned to this clan (backend clan_twins.go, notice type 25): a popup for its owner
// and admins the next time they open the clan's page, until OK marks the notice read.
static void clan_assigned_popup(const social_snapshot* d,const social_team* team){
  static social_id shown;
  if(!igIsPopupOpen_Str("##clan_assigned_popup",0))for(size_t i=0;i<d->notice_count;i++){const social_notification* n=&d->notices[i];if(n->type==25&&n->recipient_id==d->self_id&&n->team_id==team->id&&!n->read&&n->id!=shown){shown=n->id;igOpenPopup_Str("##clan_assigned_popup",0);break;}}
  const social_notification* n=NULL;for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].id==shown)n=&d->notices[i];
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(440,viewport->Size.x-60),0},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));
  bool visible=igBeginPopupModal("##clan_assigned_popup",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if(!visible)return;
  if(!n){igCloseCurrentPopup();igEndPopup();return;}
  igPushFont(igGetFont(),igGetFontSize()*1.4f);centered_heading(LocalizeText("TEXT_CLAN_ASSIGNED_TITLE"),(ImVec4){.79f,.64f,1,1});igPopFont();
  igSpacing();
  char line[sizeof(n->payload)];snprintf(line,sizeof(line),"%s",n->payload);
  igPushTextWrapPos(0);igTextUnformatted(line,NULL);igSpacing();igTextDisabled("%s",LocalizeText("TEXT_CLAN_ASSIGNED_HINT"));igPopTextWrapPos();
  igSpacing();center_row(action_width(LocalizeText("TEXT_OK_565339BC")));
  if(colored_action(LocalizeLabel("TEXT_OK_565339BC"),true)){run((social_command){.action=SOCIAL_MARK_READ,.item_id=n->id});igCloseCurrentPopup();}
  igEndPopup();
}
// Welcome back (backend away_credit.go): games the observers credited to the account's extra snake names while the
// player was away. On the main menu, before the member milestone and notices; OK starts the tally over.
static bool away_popup_visible,away_popup_closed;static bool milestone_popup_visible;
static void away_number(long long v,char* out,size_t size){
  if(v>=1000000){snprintf(out,size,"%.1fM",v/1000000.0);}else if(v>=1000){snprintf(out,size,"%.1fk",v/1000.0);}else{snprintf(out,size,"%lld",v);return;}
  char* dot=strstr(out,".0");if(dot)memmove(dot,dot+2,strlen(dot+2)+1); // 126.0k -> 126k
}
static void draw_away_popup(tenv* env){
  const social_snapshot* d=social_service_get(&service);
  if(!d->away_games)away_popup_closed=false;
  if(!away_popup_visible&&!away_popup_closed&&!milestone_popup_visible&&!notice_popup_visible&&!ui_update_modal_up()&&d->available&&d->away_games>0&&env->usr->gdata.curr_screen==TITLE_SCREEN)igOpenPopup_Str("##away_popup",0);
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(560,viewport->Size.x-60),0},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));
  away_popup_visible=igBeginPopupModal("##away_popup",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if(!away_popup_visible)return;
  ImDrawList* draw=igGetWindowDrawList();float font=igGetFontSize();ImVec2 room,pos;
  // The trophy over the title, like the Best score tiles.
  char glyph[5];emoji_utf8(0xe9d9,glyph);igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),font*2,(ImVec2){pos.x+(room.x-font*2)*.5f,pos.y},0xff52d1ff,glyph,NULL,0,NULL);igDummy((ImVec2){1,font*2+4});
  igPushFont(igGetFont(),font*1.5f);centered_heading(LocalizeText("TEXT_AWAY_TITLE"),(ImVec4){1,1,1,1});igPopFont();
  centered_heading(LocalizeText("TEXT_AWAY_SUBTITLE"),(ImVec4){.65f,.7f,.75f,1});
  igSpacing();centered_heading(LocalizeText("TEXT_AWAY_TEXT"),(ImVec4){1,1,1,1});
  igSpacing();igSeparator();igSpacing();
  // Games credited, total score, highest score.
  char values[3][32];snprintf(values[0],sizeof(values[0]),"%d",d->away_games);away_number(d->away_total,values[1],sizeof(values[1]));away_number(d->away_best,values[2],sizeof(values[2]));
  const char* names[3]={LocalizeText("TEXT_AWAY_GAMES"),LocalizeText("TEXT_AWAY_TOTAL"),LocalizeText("TEXT_AWAY_BEST")};
  ImWchar icons[3]={0xe916,0xe99e,0xe9d9};ImU32 tints[3]={0xffc6bcb4,0xffc6bcb4,0xff52d1ff};
  ImFont* bold=env->usr->imgui_data.regular_font_bold[env->usr->usrs.ui_font_size];
  igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);float column=room.x/3,big=font*1.6f,height=font*2+big+16;
  for(int i=0;i<3;i++){
    float mid=pos.x+column*(i+.5f),y=pos.y;ImVec2 size;
    emoji_utf8(icons[i],glyph);igCalcTextSize(&size,glyph,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){mid-size.x*.5f,y},tints[i],glyph,NULL);y+=font+6;
    ImFont* f=bold?bold:igGetFont();ImVec2 wide;ImFont_CalcTextSizeA(&wide,f,big,FLT_MAX,0,values[i],NULL,NULL);
    ImDrawList_AddText_FontPtr(draw,f,big,(ImVec2){mid-wide.x*.5f,y},0xffffffff,values[i],NULL,0,NULL);y+=big+6;
    igCalcTextSize(&size,names[i],NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){mid-size.x*.5f,y},0xffc6bcb4,names[i],NULL);
  }
  igDummy((ImVec2){room.x,height});
  // The games themselves, closed until opened. Its New bubble goes once the list was shown.
  if(d->away_list_count){
    igSpacing();igSetNextItemOpen(false,ImGuiCond_Appearing);
    char head[128];snprintf(head,sizeof(head),"%s (%d)###away_list",LocalizeText("TEXT_AWAY_LIST"),d->away_list_count);
    bool open=igCollapsingHeader_TreeNodeFlags(head,ImGuiTreeNodeFlags_SpanAvailWidth);
    if(open)ui_settings_mark_seen("AWAY_GAME_LIST");
    else if(!ui_settings_seen("AWAY_GAME_LIST")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"AWAY_GAME_LIST");}
    if(open){
      if(d->away_games>d->away_list_count){char more[128];snprintf(more,sizeof(more),LocalizeText("TEXT_AWAY_LIST_NEWEST"),d->away_list_count,d->away_games);centered_heading(more,(ImVec4){.65f,.7f,.75f,1});}
      float row=igGetTextLineHeightWithSpacing()+4,shown=fminf((float)d->away_list_count,8)+1;igGetContentRegionAvail(&room);
      if(igBeginTable("##away_games",4,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_ScrollY|ImGuiTableFlags_SizingStretchProp,(ImVec2){room.x,row*shown+6},0)){
        igTableSetupScrollFreeze(0,1);
        igTableSetupColumn(LocalizeText("TEXT_AWAY_COL_WHEN"),ImGuiTableColumnFlags_WidthStretch,.8f,0);igTableSetupColumn(LocalizeText("TEXT_AWAY_COL_SCORE"),ImGuiTableColumnFlags_WidthStretch,.8f,0);
        igTableSetupColumn(LocalizeText("TEXT_AWAY_COL_IP"),ImGuiTableColumnFlags_WidthStretch,1.2f,0);igTableSetupColumn(LocalizeText("TEXT_AWAY_COL_NICK"),ImGuiTableColumnFlags_WidthStretch,1.2f,0);
        igTableHeadersRow();
        time_t now=time(NULL);
        for(int i=0;i<d->away_list_count;i++){
          char ago[64],score[32];long long seconds=now>d->away_list[i].at?(long long)(now-d->away_list[i].at):0;
          if(seconds<60)snprintf(ago,sizeof(ago),"%s",LocalizeText("TEXT_TOP_SCORES_JUST_NOW"));else{char span[40];ago_span(seconds,span,sizeof(span));snprintf(ago,sizeof(ago),LocalizeText("TEXT_TOP_SCORES_AGO"),span);}
          clan_dotted_number(d->away_list[i].score,score,sizeof(score));
          igTableNextRow(0,row);
          igTableSetColumnIndex(0);igTextDisabled("%s",ago);
          igTableSetColumnIndex(1);igTextUnformatted(score,NULL);
          igTableSetColumnIndex(2);igTextUnformatted(d->away_list[i].ip,NULL);
          igTableSetColumnIndex(3);igTextUnformatted(d->away_list[i].nick,NULL);
        }
        igEndTable();
      }
    }
  }
  igSpacing();igSeparator();igSpacing();
  centered_heading(LocalizeText("TEXT_AWAY_UPDATED"),(ImVec4){.65f,.7f,.75f,1});igSpacing();
  center_row(action_width(LocalizeText("TEXT_OK_565339BC")));
  if(colored_action(LocalizeLabel("TEXT_OK_565339BC"),true)){run((social_command){.action=SOCIAL_AWAY_SEEN});away_popup_closed=true;away_popup_visible=false;igCloseCurrentPopup();}
  igEndPopup();
}
bool ui_social_menu_popup_up(void){return away_popup_visible||milestone_popup_visible||notice_popup_visible;}
// A member milestone (backend member_milestones.go, notice type 24): the member number is the notice's related id,
// the reward its text. On the main menu, over the rest, until Awesome! marks the notice read. The partner welcome
// (notice type 26, backend welcomePartner) uses the same popup.
static bool milestone_popup_visible;static social_id milestone_popup_id;
static void draw_member_milestone_popup(tenv* env){
  const social_snapshot* d=social_service_get(&service);
  if(!milestone_popup_visible&&!away_popup_visible&&!notice_popup_visible&&!ui_update_modal_up()&&d->available&&env->usr->gdata.curr_screen==TITLE_SCREEN){
    for(size_t i=0;i<d->notice_count;i++){const social_notification* n=&d->notices[i];if((n->type==24||n->type==26)&&n->recipient_id==d->self_id&&!n->read&&n->id!=milestone_popup_id){milestone_popup_id=n->id;igOpenPopup_Str("##member_milestone_popup",0);break;}}
  }
  const social_notification* n=NULL;for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].id==milestone_popup_id)n=&d->notices[i];
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(460,viewport->Size.x-60),0},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));
  milestone_popup_visible=igBeginPopupModal("##member_milestone_popup",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if(!milestone_popup_visible)return;
  if(!n){milestone_popup_visible=false;igCloseCurrentPopup();igEndPopup();return;}
  // The VIP diamond over a gold title.
  float badge=44;ImVec2 room;igGetContentRegionAvail(&room);ImVec2 pos;igGetCursorScreenPos(&pos);
  draw_vip_badge((ImVec2){pos.x+(room.x-badge)*.5f,pos.y},badge,false);igDummy((ImVec2){1,badge+6});
  // Notice 26 is the partner welcome (backend welcomePartner): same popup, its own title.
  bool partner=n->type==26;
  igPushFont(igGetFont(),igGetFontSize()*1.5f);centered_heading(LocalizeText(partner?"TEXT_PARTNER_WELCOME_TITLE":"TEXT_MEMBER_MILESTONE_TITLE"),(ImVec4){1,.82f,.32f,1});igPopFont();
  char number[128];if(partner)snprintf(number,sizeof(number),"%s",LocalizeText("TEXT_PARTNER_WELCOME_SUB"));else snprintf(number,sizeof(number),LocalizeText("TEXT_MEMBER_MILESTONE_NUMBER"),(int)n->related_id);
  centered_heading(number,(ImVec4){.4f,.75f,1,1});
  igSpacing();
  char line[sizeof(n->payload)];snprintf(line,sizeof(line),"%s",n->payload);
  igPushTextWrapPos(0);igTextUnformatted(line,NULL);igPopTextWrapPos();
  igSpacing();centered_heading(LocalizeText(partner?"TEXT_PARTNER_WELCOME_THANKS":"TEXT_MEMBER_MILESTONE_THANKS"),(ImVec4){.65f,.7f,.75f,1});igSpacing();
  // Awesome! closes it; Open Inventory also leads to the VIP waiting there. Both mark the notice read.
  center_row(action_width(LocalizeText("TEXT_MEMBER_MILESTONE_OK"))+action_width(LocalizeText("TEXT_MEMBER_MILESTONE_OPEN"))+igGetStyle()->ItemSpacing.x);
  bool ok=colored_action(LocalizeLabel("TEXT_MEMBER_MILESTONE_OK"),true);igSameLine(0,-1);bool open=igButton(LocalizeLabel("TEXT_MEMBER_MILESTONE_OPEN"),(ImVec2){0,0});
  if(ok||open){run((social_command){.action=SOCIAL_MARK_READ,.item_id=n->id});milestone_popup_visible=false;igCloseCurrentPopup();if(open){social_open=true;rewards_open(REWARDS_TAB_INVENTORY);}}
  igEndPopup();
}
// On the main menu: the notices not seen yet (of the last 30 days), once, in a window of their own over the rest.
static void draw_notice_popup(tenv* env){
  const social_snapshot* d=social_service_get(&service);
  if(d->available&&env->usr->gdata.curr_screen==TITLE_SCREEN&&d->board_notice_count){
    // The newest notice meant for this player (staff are also sent the others, marked not for them).
    const social_board_notice* newest=NULL;for(size_t i=0;i<d->board_notice_count&&!newest;i++)if(!d->board_notices[i].not_for_you)newest=&d->board_notices[i];
    if(newest&&newest->id>d->notice_board_seen&&newest->id>notice_popup_shown&&newest->created>time(NULL)-30*86400){notice_popup_shown=newest->id;notice_popup_requested=true;}
  }
  // A member milestone popup goes first: the notices open once it is closed.
  if(notice_popup_requested&&!milestone_popup_visible&&!away_popup_visible&&!ui_update_modal_up()){notice_popup_requested=false;igOpenPopup_Str("##notice_popup",0);}
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(620,viewport->Size.x-60),0},ImGuiCond_Appearing);
  notice_popup_visible=igBeginPopupModal("##notice_popup",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_AlwaysAutoResize);
  if(notice_popup_visible){
    centered_heading(LocalizeText("TEXT_NOTICE_BOARD"),(ImVec4){.4f,.75f,1,1});
    int lang=notice_lang();
    ui_social_begin_child("##notice_popup_list",(ImVec2){fminf(600,viewport->Size.x-80),fminf(420,viewport->Size.y*.6f)},0,0);
    notice_popup_drawing=true;
    for(size_t i=0;i<d->board_notice_count;i++){const social_board_notice* n=&d->board_notices[i];if(n->id<=d->notice_board_seen||n->not_for_you||n->created<=time(NULL)-30*86400)continue;board_notice_card(n,lang);igSpacing();}
    notice_popup_drawing=false;
    igEndChild();
    float got=action_width(LocalizeText("TEXT_NOTICE_BOARD_GOT_IT")),board=action_width(LocalizeText("TEXT_NOTICE_BOARD_OPEN"));
    center_row(got+board+igGetStyle()->ItemSpacing.x);
    if(colored_action(LocalizeLabel("TEXT_NOTICE_BOARD_GOT_IT"),true)){mark_notices_seen(d);igCloseCurrentPopup();}
    igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_NOTICE_BOARD_OPEN"),(ImVec2){0,0})){mark_notices_seen(d);igCloseCurrentPopup();notice_board_show();}
    // A link clicked in a notice here: its confirmation opens over this popup.
    draw_link_confirm(1);
    igEndPopup();
  }
}
// Clan Events: every event running right now that the player may see. It
// stands beside the Social window, as tall as it and at its height.
static void draw_events(void) {
  if(events_open&&tour_part_done("sub_events"))events_open=false;
  if(!events_open)return;const social_snapshot* d=social_service_get(&service);
  ImGuiWindow* social=social_open?igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")):NULL;
  if(social){igSetNextWindowPos((ImVec2){social->Pos.x+social->Size.x+12,social->Pos.y},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){560,social->Size.y},ImGuiCond_Always);}
  else igSetNextWindowSize((ImVec2){560,fmaxf(240,igGetMainViewport()->Size.y-160)},ImGuiCond_Appearing);
  if(begin_auxiliary(LocalizeLabel("TEXT_EVENT_WINDOW"),&events_open)) {
    tour_offer_sub("sub_events",events_tour,TOUR_COUNT(events_tour),false,true);tour_target_window("events.window");
    track_social_keyboard_focus();side_window_note();
    igTextDisabled("%s",LocalizeText("TEXT_EVENT_WINDOW_HINT"));igSpacing();int shown=0;
    // Opened from a server's card: only that server's events, until Show All.
    if(events_filter[0]){igAlignTextToFramePadding();igTextColored((ImVec4){.4f,.75f,1,1},LocalizeText("TEXT_EVENT_FILTERED"),events_filter);igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_EVENT_SHOW_ALL"),(ImVec2){0,0}))events_filter[0]=0;}
    {ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);tour_target_rect("events.tabs",at,(ImVec2){at.x+room.x,at.y+igGetFrameHeight()});}
    if(igBeginTabBar("event_lists",0)) {
      // Running under crossed swords (drawn, as the icon font has none), Planned under a calendar.
      bool running_tab=icon_tab(0,"TEXT_EVENT_TAB_RUNNING",0);
      {ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);float side=igGetFontSize();ImVec2 at={low.x+igGetStyle()->FramePadding.x,low.y+(high.y-low.y-side)*.5f};draw_swords((ImVec2){at.x-3,at.y-3},(ImVec2){at.x+side+3,at.y+side+3});}
      if(running_tab) {
        for(size_t k=d->event_count;k>0;k--){const social_event* e=&d->events[k-1];if(e->status!=1||(events_filter[0]&&strcmp(events_filter,e->server)))continue;event_card(d,e,true);igDummy((ImVec2){0,4});shown++;}
        if(!shown)centered_heading(LocalizeText("TEXT_EVENT_NONE_RUNNING"),(ImVec4){.65f,.7f,.75f,1});
        igEndTabItem();
      }
      if(icon_tab(0xe953,"TEXT_EVENT_TAB_PLANNED",0)) {
        // Every clan's planned events the player may see, the soonest first.
        size_t order[128];int planned=0;
        for(size_t k=0;k<d->event_count&&planned<128;k++){const social_event* e=&d->events[k];if(e->status!=0||(events_filter[0]&&strcmp(events_filter,e->server)))continue;int at=planned++;while(at>0&&d->events[order[at-1]].start>e->start){order[at]=order[at-1];at--;}order[at]=k;}
        for(int k=0;k<planned;k++){event_card(d,&d->events[order[k]],true);igDummy((ImVec2){0,4});}
        if(!planned)centered_heading(LocalizeText("TEXT_EVENT_NONE_PLANNED"),(ImVec4){.65f,.7f,.75f,1});
        igEndTabItem();
      }
      igEndTabBar();
    }
  }
  igEnd();
}
// In a game, for a player who joined a running event on this server: a small
// panel in the middle above the version label, with the clan, the time left
// and each goal over a bar that fills and changes colour as it nears its target.
// Where the bottom centre of the game screen is taken from: the top of the version label, or of the
// clan event's goals when they are shown above it. What else sits there (the recording mark) goes above this.
static float bottom_centre_top;static int bottom_centre_frame=-10;
float ui_social_bottom_centre_top(void){return bottom_centre_frame>=igGetFrameCount()-1?bottom_centre_top:-1;}
void ui_social_event_progress(tenv* env,float bottom) {
  bottom_centre_top=bottom;bottom_centre_frame=igGetFrameCount();
  const social_snapshot* d=social_service_get(&service);if(!d->available)return;
  for(size_t k=0;k<d->event_count;k++) {
    const social_event* e=&d->events[k];if(e->status!=1||strcmp(e->server,env->usr->usrs.ipv4)||!event_has(e->joined,e->joined_count,d->self_id))continue;
    const social_team* team=social_get_team(d,e->team);ImDrawList* draw=igGetWindowDrawList();
    long long left=e->start+e->duration-(long long)time(NULL);if(left<0)left=0;
    char title[160],clock[32];snprintf(clock,sizeof(clock),LocalizeText("TEXT_EVENT_LEFT"),(int)(left/60),(int)(left%60));
    snprintf(title,sizeof(title),"[%s] %s",team?(team->tag[0]?team->tag:team->name):"?",event_tier_name(e->tier));
    // As wide as its longest line needs, within reason.
    float line=igGetTextLineHeight(),row=line+11,pad=10,width=300;ImVec2 size;char texts[SOCIAL_EVENT_GOALS][160],counts[SOCIAL_EVENT_GOALS][48];
    for(int g=0;g<e->goal_count;g++){event_goal_text(d,e->goals[g].kind,e->goals[g].target,e->goals[g].enemy,texts[g],sizeof(texts[g]));
      if(e->goals[g].done)snprintf(counts[g],sizeof(counts[g]),"\uea10");else snprintf(counts[g],sizeof(counts[g]),"%d / %d",e->goals[g].progress,e->goals[g].target);
      ImVec2 a,b;igCalcTextSize(&a,texts[g],NULL,false,-1);igCalcTextSize(&b,counts[g],NULL,false,-1);if(a.x+b.x+24+line*.8f>width)width=a.x+b.x+24+line*.8f;}
    igCalcTextSize(&size,title,NULL,false,-1);ImVec2 clock_size;igCalcTextSize(&clock_size,clock,NULL,false,-1);if(size.x+clock_size.x+24>width)width=size.x+clock_size.x+24;
    // A last line, until the player has taken part long enough for the event to count for them.
    bool attending=e->attendance_needed>0&&e->attended<e->attendance_needed;char attend[160],attend_count[48];
    if(attending){snprintf(attend,sizeof(attend),LocalizeText("TEXT_EVENT_ATTEND"),(int)((e->attendance_needed+59)/60));snprintf(attend_count,sizeof(attend_count),"%d:%02d / %d:%02d",(int)(e->attended/60),(int)(e->attended%60),(int)(e->attendance_needed/60),(int)(e->attendance_needed%60));
      ImVec2 a,b;igCalcTextSize(&a,attend,NULL,false,-1);igCalcTextSize(&b,attend_count,NULL,false,-1);if(a.x+b.x+24>width)width=a.x+b.x+24;}
    width=fminf(width,env->ctx->size[0]-40);
    float height=pad+line+6+row*(e->goal_count+(attending?1:0))+pad-4;ImVec2 min={env->ctx->size[0]*.5f-width*.5f-pad,bottom-height-6},max={min.x+width+pad*2,min.y+height};
    if(min.y<bottom_centre_top)bottom_centre_top=min.y;
    ImU32 accent=igColorConvertFloat4ToU32(achievement_tier_color(e->tier));
    ImDrawList_AddRectFilled(draw,min,max,0xc8140f0a,7,0);ImDrawList_AddRect(draw,min,max,(accent&0x00ffffff)|0xb0000000,7,0,1.5f);
    float x=min.x+pad,y=min.y+pad;
    ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},accent,title,NULL);ImDrawList_AddText_Vec2(draw,(ImVec2){x+width-clock_size.x,y},0xffffc070,clock,NULL);y+=line+6;
    for(int g=0;g<e->goal_count;g++,y+=row) {
      bool done=e->goals[g].done;float share=done?1:e->goals[g].target>0?fminf(1,(float)e->goals[g].progress/e->goals[g].target):0;
      ImU32 color=igColorConvertFloat4ToU32(done?(ImVec4){.4f,1,.5f,1}:event_progress_color(e->goals[g].progress,e->goals[g].target));
      ImVec2 count_size;igCalcTextSize(&count_size,counts[g],NULL,false,-1);
      // The goal's tier as a dot before it, the text after.
      ImDrawList_AddCircleFilled(draw,(ImVec2){x+line*.3f,y+line*.5f},line*.22f,igColorConvertFloat4ToU32(achievement_tier_color(event_goal_tier(e->goals[g].kind,e->goals[g].target))),12);
      ImDrawList_AddText_Vec2(draw,(ImVec2){x+line*.8f,y},done?0xff9ad8a8:0xfff0f0f0,texts[g],NULL);ImDrawList_AddText_Vec2(draw,(ImVec2){x+width-count_size.x,y},color,counts[g],NULL);
      // The bar under the line.
      ImVec2 bar_min={x,y+line+3},bar_max={x+width,y+line+7};
      ImDrawList_AddRectFilled(draw,bar_min,bar_max,0x38ffffff,2,0);if(share>0)ImDrawList_AddRectFilled(draw,bar_min,(ImVec2){bar_min.x+width*share,bar_max.y},color,2,0);
    }
    if(attending) {
      float share=(float)e->attended/e->attendance_needed;ImVec2 count_size;igCalcTextSize(&count_size,attend_count,NULL,false,-1);
      ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},0xffc8c8c8,attend,NULL);ImDrawList_AddText_Vec2(draw,(ImVec2){x+width-count_size.x,y},0xffffc070,attend_count,NULL);
      ImVec2 bar_min={x,y+line+3},bar_max={x+width,y+line+7};
      ImDrawList_AddRectFilled(draw,bar_min,bar_max,0x38ffffff,2,0);if(share>0)ImDrawList_AddRectFilled(draw,bar_min,(ImVec2){bar_min.x+width*share,bar_max.y},0xffe68033,2,0);
    }
    return;
  }
}
// Confetti, for a completed event: bits of coloured paper thrown up from the
// bottom of the screen that tumble down again over a few seconds.
static double confetti_started=-100;
static struct{float x,vx,vy,spin,size;ImU32 color;} confetti[140];
static void confetti_start(void) {
  static const ImU32 colors[6]={0xff4040f0,0xff30c0ff,0xff60e070,0xffffc070,0xfff070c0,0xff40e0ff};
  for(int i=0;i<140;i++){confetti[i].x=(float)rand()/RAND_MAX;confetti[i].vx=((float)rand()/RAND_MAX-.5f)*.35f;confetti[i].vy=-(.9f+(float)rand()/RAND_MAX*.9f);confetti[i].spin=((float)rand()/RAND_MAX-.5f)*14;confetti[i].size=5+(float)rand()/RAND_MAX*6;confetti[i].color=colors[rand()%6];}
  confetti_started=igGetTime();
}
static void confetti_draw(void) {
  float t=(float)(igGetTime()-confetti_started);if(t<0||t>4.5f)return;
  ImGuiViewport* viewport=igGetMainViewport();ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(viewport);float w=viewport->Size.x,h=viewport->Size.y;
  // Fading out over the last second.
  ImU32 alpha=(ImU32)(255*fminf(1,4.5f-t))<<24;
  for(int i=0;i<140;i++) {
    // Heights in screen heights: thrown upwards, pulled back down.
    float px=viewport->Pos.x+(confetti[i].x+confetti[i].vx*t)*w,py=viewport->Pos.y+h+(confetti[i].vy*t+.55f*t*t)*h,angle=confetti[i].spin*t,half=confetti[i].size*.5f;
    float c=cosf(angle)*half,s=sinf(angle)*half*.6f;
    ImDrawList_AddQuadFilled(draw,(ImVec2){px-c-s,py-s+c*.4f},(ImVec2){px+c-s,py+s+c*.4f},(ImVec2){px+c+s,py+s-c*.4f},(ImVec2){px-c+s,py-s-c*.4f},(confetti[i].color&0x00ffffff)|alpha);
  }
}
// The player's clans' events as last seen: one that has just been completed
// is cheered with a toast and confetti, one that failed gets a plain toast.
static void watch_clan_events(void) {
  static struct{social_id id;int status;} seen[128];static int seen_count;static social_id seen_for;
  const social_snapshot* d=social_service_get(&service);if(!d->available)return;
  if(seen_for!=d->self_id){seen_for=d->self_id;seen_count=0;}
  for(size_t k=0;k<d->event_count;k++) {
    const social_event* e=&d->events[k];if(!social_get_membership(d,e->team,d->self_id))continue;
    int slot=-1;for(int i=0;i<seen_count;i++)if(seen[i].id==e->id)slot=i;
    if(slot<0){if(seen_count==128){memmove(seen,seen+1,127*sizeof(seen[0]));seen_count--;}seen[seen_count].id=e->id;seen[seen_count++].status=e->status;continue;}
    if(seen[slot].status==1&&e->status==2){show_toast(LocalizeText("TEXT_EVENT_DONE_TOAST"),false);confetti_start();}
    else if(seen[slot].status==1&&e->status==3)show_toast(LocalizeText("TEXT_EVENT_FAILED_TOAST"),true);
    seen[slot].status=e->status;
  }
}
// One thing the store sells, laid out as a profile's card: a picture on the left (a disc with an icon), what
// is bought and its description beside it, and the Buy button on the right; all three in the middle of the
// card's height. blocked: why it cannot be bought (shown over the greyed-out button), NULL when it can.
// Returns whether Buy was pressed.
static bool clan_store_card(const char* id,const char* glyph,const char* title,const char* hint,const char* blocked) {
  bool bought=false;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child(id,(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
  ImVec2 card,room,size;igGetCursorScreenPos(&card);igGetContentRegionAvail(&room);const float radius=24,glyph_size=26;
  // The description wraps in the room left of the Buy button; the card grows to hold it.
  float buy_width=action_width(LocalizeText("TEXT_CLAN_STORE_BUY")),text_width=fmaxf(80,room.x-radius*2-12-buy_width-14);ImVec2 hint_size;igCalcTextSize(&hint_size,hint,NULL,false,text_width);
  float line=igGetTextLineHeight(),gap=4,height=fmaxf(radius*2+8,line+gap+hint_size.y+12),middle=roundf(card.y+height*.5f);ImDrawList* draw=igGetWindowDrawList();
  {ImVec2 centre={card.x+radius,middle};
    ImDrawList_AddCircleFilled(draw,centre,radius,igColorConvertFloat4ToU32((ImVec4){.2f,.27f,.36f,1}),40);ImDrawList_AddCircle(draw,centre,radius,igColorConvertFloat4ToU32((ImVec4){.5f,.66f,.76f,1}),40,1.5f);
    ImFont_CalcTextSizeA(&size,igGetFont(),glyph_size,FLT_MAX,0,glyph,NULL,NULL);ImDrawList_AddText_FontPtr(draw,igGetFont(),glyph_size,(ImVec2){roundf(centre.x-size.x*.5f),roundf(centre.y-size.y*.5f)},0xffffffff,glyph,NULL,0,NULL);}
  // The title and the description under it, kept clear of the button.
  {float left=card.x+radius*2+12,top=roundf(middle-(line+gap+hint_size.y)*.5f);ImDrawList_PushClipRect(draw,(ImVec2){left,card.y},(ImVec2){card.x+room.x-buy_width-10,card.y+height},true);
    ImDrawList_AddText_Vec2(draw,(ImVec2){left,top},igGetColorU32_Col(ImGuiCol_Text,1),title,NULL);
    ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){left,top+line+gap},igGetColorU32_Col(ImGuiCol_TextDisabled,1),hint,NULL,text_width,NULL);
    ImDrawList_PopClipRect(draw);}
  igSetCursorScreenPos((ImVec2){card.x+room.x-buy_width,roundf(middle-igGetFrameHeight()*.5f)});
  igBeginDisabled(blocked!=NULL);if(colored_action(LocalizeLabel("TEXT_CLAN_STORE_BUY"),true))bought=true;igEndDisabled();
  if(blocked&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",blocked);
  // The card's own room is laid out last, from where it began.
  igSetCursorScreenPos(card);igDummy((ImVec2){room.x,height});
  igEndChild();igPopStyleColor(1);
  return bought;
}
// The clan's store: the stash its members donate their quest points to, and what the owner and admins
// buy with it: member slots, in a pack or one at a time, and clan skin slots.
static void draw_clan_store(const social_snapshot* d,const social_team* team,const social_membership* me) {
  static float amount=1;char text[200],number[24];bool admin=me->role>=SOCIAL_ADMIN;int members=team_members(d,team->id),limit=team->member_limit>0?team->member_limit:members;
  igSpacing();
  // The stash, counting up when it grows while this page is open: fast at first, slowing into the new
  // number, with a green arrow rising beside it for as long as it counts. A purchase just sets it.
  static social_id counted_team;static double counted_from,counted_to;static double counted_since=-10;
  if(counted_team!=team->id){counted_team=team->id;counted_from=counted_to=team->stash;counted_since=-10;}
  double counting=igGetTime()-counted_since;const double count_time=1.6;
  if(team->stash!=counted_to) {
    // From wherever the number stands now, should it change again mid-count.
    double done=counting>=0&&counting<count_time?counting/count_time:1,standing=counted_from+(counted_to-counted_from)*(1-pow(1-done,3));
    if(team->stash>standing){counted_from=standing;counted_since=igGetTime();counting=0;}else{counted_from=team->stash;counted_since=-10;counting=count_time;}
    counted_to=team->stash;
  }
  bool rising=counting>=0&&counting<count_time&&counted_to>counted_from;
  // While it counts, in halves of a point as the stash itself.
  double shown_stash=rising?round((counted_from+(counted_to-counted_from)*(1-pow(1-counting/count_time,3)))*2)/2:team->stash;
  igPushFont(igGetFont(),igGetFontSize()*1.3f);// Always with two decimals ("22.50"): a number that gains and loses its ".5" as it counts would make the line jump.
  snprintf(number,sizeof(number),"%.2f",shown_stash);snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_STASH_TEXT"),number);centered_heading(text,rising?(ImVec4){.45f,1,.55f,1}:(ImVec4){.4f,.85f,1,1});
  if(rising) {
    // Two arrows, half a beat apart, each rising a little and fading as it goes.
    ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);float side=igGetFontSize()*.42f;ImDrawList* draw=igGetWindowDrawList();
    for(int k=0;k<2;k++){float beat=fmodf((float)counting*2.2f+k*.5f,1),x=max.x+12+k*(side*2+4),y=(min.y+max.y)*.5f+side*.9f-beat*side*1.8f;ImU32 green=igColorConvertFloat4ToU32((ImVec4){.35f,1,.45f,1-beat});
      ImDrawList_AddTriangleFilled(draw,(ImVec2){x,y-side},(ImVec2){x-side,y+side*.3f},(ImVec2){x+side,y+side*.3f},green);ImDrawList_AddRectFilled(draw,(ImVec2){x-side*.35f,y+side*.3f},(ImVec2){x+side*.35f,y+side},green,0,0);}
  }
  igPopFont();
  centered_heading(LocalizeText("TEXT_CLAN_STASH_HINT"),(ImVec4){.65f,.7f,.75f,1});
  // Donating, out of the player's own points: half a point at the least, and in halves.
  igSeparatorText(LocalizeText("TEXT_CLAN_DONATE_TITLE"));
  // Clan points only (backend wallet.go): quest points are the player's own.
  float most=(float)(floor(d->wallet.clan_points*2)/2);amount=roundf(amount*2)/2;if(amount>most)amount=most;if(amount<.5f)amount=.5f;
  snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_DONATE_HAVE"),points_text(d->wallet.clan_points,number,sizeof(number)));centered_heading(text,(ImVec4){.85f,.88f,.92f,1});
  {const char* label=LocalizeText("TEXT_CLAN_DONATE");float width=170+igGetStyle()->ItemSpacing.x+action_width(label);center_row(width);
    igBeginDisabled(most<.5f);igSetNextItemWidth(170);igInputFloat("##donate_points",&amount,.5f,5,"%.1f",0);amount=roundf(amount*2)/2;if(amount>most)amount=most;if(amount<.5f)amount=.5f;
    igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_CLAN_DONATE"),true))igOpenPopup_Str("##confirm_donation",0);igEndDisabled();
    if(most<.5f&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CLAN_DONATE_NONE"));}
  // A donation cannot be taken back, so it is asked for twice.
  {ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));
    if(igBeginPopupModal("##confirm_donation",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)){
      snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_DONATE_CONFIRM_TEXT"),points_text(amount,number,sizeof(number)),team->name);centered_heading(text,(ImVec4){.9f,.94f,1,1});centered_heading(LocalizeText("TEXT_CLAN_DONATE_FINAL"),(ImVec4){1,.65f,.25f,1});igSpacing();
      center_row(action_width(LocalizeText("TEXT_CLAN_DONATE"))+igGetStyle()->ItemSpacing.x+action_width(LocalizeText("TEXT_CANCEL_19766ED6")));
      // The server counts a donation in halves of a point.
      if(colored_action(LocalizeLabel("TEXT_CLAN_DONATE"),true)){run((social_command){.action=SOCIAL_DONATE_POINTS,.team_id=team->id,.value=(int)lroundf(amount*2)});amount=1;igCloseCurrentPopup();}
      igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
      igEndPopup();}
    igPopStyleVar(1);}
  // The store itself. Each thing says why it cannot be bought, when it cannot.
  igSeparatorText(LocalizeText("TEXT_CLAN_STORE_ITEMS"));
  snprintf(text,sizeof(text),LocalizeText("TEXT_MEMBERS_OF_LIMIT"),members,limit);centered_heading(text,(ImVec4){.85f,.88f,.92f,1});
  static const struct{int item,amount,cost;const char* id;const char* glyph;} wares[4]={{1,CLAN_SLOT_PACK,CLAN_SLOT_PACK_COST,"store_slots",""},{2,1,CLAN_SLOT_COST,"store_slot",""},{3,1,CLAN_SKIN_SLOT_COST,"store_skin",""},{4,1,CLAN_PAUSE_CUT_COST,"store_pause","\ue94e"}};
  for(int k=0;k<4;k++) {
    char title[120],hint[200],blocked[200]="";bool skin=wares[k].item==3,pause=wares[k].item==4;
    // The hour off the break between the clan's events: bought once.
    if(pause){snprintf(title,sizeof(title),LocalizeText("TEXT_CLAN_PAUSE_ITEM"),wares[k].cost);snprintf(hint,sizeof(hint),LocalizeText("TEXT_CLAN_PAUSE_HINT"),CLAN_EVENT_PAUSE_HOURS-1,CLAN_EVENT_PAUSE_HOURS);}
    else if(skin){snprintf(title,sizeof(title),LocalizeText("TEXT_CLAN_SKIN_SLOT_ITEM"),wares[k].cost);snprintf(hint,sizeof(hint),LocalizeText("TEXT_CLAN_SKIN_SLOT_HINT"),team->skin_limit,CLAN_MAX_SKINS);}
    else if(wares[k].amount==1){snprintf(title,sizeof(title),LocalizeText("TEXT_CLAN_SLOT_ITEM"),wares[k].cost);snprintf(hint,sizeof(hint),"%s",LocalizeText("TEXT_CLAN_SLOT_HINT"));}
    else{snprintf(title,sizeof(title),LocalizeText("TEXT_CLAN_SLOTS_ITEM"),wares[k].amount,wares[k].cost);snprintf(hint,sizeof(hint),LocalizeText("TEXT_CLAN_SLOTS_HINT"),CLAN_MAX_MEMBERS);}
    // The cap and the level steps go by the bought slots, not the clan level's free ones (clan_level_ui.inc).
    int bought=limit-(team->level>0?clan_level_members(team->level):0);
    bool full=pause?team->event_pause_hours>0&&team->event_pause_hours<CLAN_EVENT_PAUSE_HOURS:skin?team->skin_limit+1>CLAN_MAX_SKINS:bought+wares[k].amount>CLAN_MAX_MEMBERS;
    if(!admin)snprintf(blocked,sizeof(blocked),"%s",LocalizeText("TEXT_CLAN_STORE_ADMINS"));
    else if(team->member_limit<=0)snprintf(blocked,sizeof(blocked),"%s",LocalizeText("TEXT_CLAN_STORE_UNAVAILABLE"));
    else if(pause&&team->event_pause_hours<=0)snprintf(blocked,sizeof(blocked),"%s",LocalizeText("TEXT_CLAN_STORE_UNAVAILABLE"));
    else if(full)snprintf(blocked,sizeof(blocked),"%s",LocalizeText(pause?"TEXT_CLAN_PAUSE_OWNED":skin?"TEXT_CLAN_SKIN_SLOTS_MAX":"TEXT_CLAN_SLOTS_MAX"));
    // A level the clan has not reached (clan_level_ui.inc): grayed, with a lock and the level it needs.
    bool locked=!blocked[0]&&!full&&clan_level_blocks(team,pause?3:skin?2:1,pause?0:skin?team->skin_limit+1:bought+wares[k].amount,blocked,sizeof(blocked));
    if(team->stash<wares[k].cost&&!blocked[0])snprintf(blocked,sizeof(blocked),LocalizeText("TEXT_CLAN_STASH_NEEDS_TEXT"),points_text(wares[k].cost-team->stash,number,sizeof(number)));
    if(locked)igPushStyleVar_Float(ImGuiStyleVar_Alpha,igGetStyle()->Alpha*.55f);
    if(clan_store_card(wares[k].id,locked?"\ue98f":wares[k].glyph,title,hint,blocked[0]?blocked:NULL))run((social_command){.action=SOCIAL_BUY_CLAN_SLOTS,.team_id=team->id,.value=wares[k].item});
    if(locked)igPopStyleVar(1);
    igDummy((ImVec2){0,2});
  }
  // Purchase history, for every member: who bought what and when, the newest first.
  igSpacing();igSeparatorText(LocalizeText("TEXT_CLAN_PURCHASES"));
  if(!team->purchase_count)centered_heading(LocalizeText("TEXT_CLAN_PURCHASES_NONE"),(ImVec4){.65f,.7f,.75f,1});
  for(int k=team->purchase_count-1;k>=0;k--) {
    const social_profile* buyer=social_get_profile(d,team->purchases[k].by);char what[160],stamp[40];ImVec2 at,avail,size;
    if(team->purchases[k].item==1&&team->purchases[k].amount==1)snprintf(what,sizeof(what),LocalizeText("TEXT_CLAN_PURCHASE_SLOT"),team->purchases[k].cost);
    else if(team->purchases[k].item==1)snprintf(what,sizeof(what),LocalizeText("TEXT_CLAN_PURCHASE_SLOTS"),team->purchases[k].amount,team->purchases[k].cost);
    else if(team->purchases[k].item==2)snprintf(what,sizeof(what),LocalizeText("TEXT_CLAN_PURCHASE_SKIN_SLOT"),team->purchases[k].cost);
    else if(team->purchases[k].item==3)snprintf(what,sizeof(what),LocalizeText("TEXT_CLAN_PURCHASE_PAUSE"),team->purchases[k].cost);
    else if(team->purchases[k].item==4)snprintf(what,sizeof(what),LocalizeText("TEXT_CLAN_PURCHASE_EMOJI_SLOT"),team->purchases[k].cost);
    else if(team->purchases[k].item==5){const social_decoration* x=decoration_find(d,team->purchases[k].amount);snprintf(what,sizeof(what),"%s: %s (%d)",LocalizeText("TEXT_CLAN_DECORATIONS"),x?x->name:"?",team->purchases[k].cost);}
    else snprintf(what,sizeof(what),LocalizeText("TEXT_CLAN_PURCHASE_OTHER"),team->purchases[k].cost);
    date_text((time_t)team->purchases[k].at,stamp,sizeof(stamp));
    igPushID_Int(k);igGetCursorScreenPos(&at);igGetContentRegionAvail(&avail);
    if(k&1)ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x,at.y-2},(ImVec2){at.x+avail.x,at.y+34},0x0cffffff,4,0);
    if(buyer)draw_avatar(d,buyer,(ImVec2){at.x+16,at.y+16},14);else ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){at.x+16,at.y+16},14,0xff606060,24);
    igDummy((ImVec2){32,32});igSameLine(0,8);igSetCursorPosY(igGetCursorPosY()+(32-igGetTextLineHeight())*.5f);
    {char handle[64];snprintf(handle,sizeof(handle),"@%s",buyer?buyer->handle:"?");igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.7f,1,1});if(buyer)user_link(d,buyer->id,handle);else igTextUnformatted(handle,NULL);igPopStyleColor(1);}
    igSameLine(0,8);igTextUnformatted(what,NULL);
    igCalcTextSize(&size,stamp,NULL,false,-1);ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+avail.x-size.x-6,at.y+(32-size.y)*.5f},igGetColorU32_Col(ImGuiCol_TextDisabled,1),stamp,NULL);
    igSetCursorScreenPos((ImVec2){at.x,at.y+36});igDummy((ImVec2){0,0});igPopID();
  }
}
// Top Donors: the ten members who gave the most to the clan's stash, each on a card like the Ranking's
// score entries: a strip with the place (gold, silver and bronze for the first three), the picture, the
// name with the handle under it, and the points on the right.
// Mail: what the clan was sent (rewards of the weekly and monthly Top Clans, completed events), newest first, each a
// card. Its stash points are claimed once, by any owner or admin; afterwards who claimed them.
static void draw_clan_mail(const social_snapshot* d,const social_team* team){
  bool any=false;ImVec4 muted={.65f,.7f,.75f,1};
  for(size_t i=0;i<d->clan_mail_count;i++){
    const social_clan_mail* m=&d->clan_mails[i];if(m->team_id!=team->id)continue;any=true;igPushID_Int((int)m->id);
    ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);ImDrawList* draw=igGetWindowDrawList();
    ImVec4 accent=m->kind==1?(ImVec4){.93f,.76f,.3f,1}:(ImVec4){.34f,.8f,.78f,1};
    ImDrawList_ChannelsSplit(draw,2);ImDrawList_ChannelsSetCurrent(draw,1);
    igSetCursorScreenPos((ImVec2){at.x+18,at.y+10});igBeginGroup();
    igPushTextWrapPos(at.x+room.x-12);
    igTextColored(accent,"%s",m->title);
    draw_rich_text(d,m->text,NULL,false,(link_source){0,0,2},fmaxf(1,room.x-30));
    char ago[64];long long seconds=(long long)time(NULL)-m->created_at;if(seconds<0)seconds=0;{char span[40];if(seconds<60)snprintf(ago,sizeof(ago),"%s",LocalizeText("TEXT_TOP_SCORES_JUST_NOW"));else{if(seconds<3600)snprintf(span,sizeof(span),"%lldm",seconds/60);else if(seconds<86400)snprintf(span,sizeof(span),"%lldh",seconds/3600);else snprintf(span,sizeof(span),"%lldd",seconds/86400);snprintf(ago,sizeof(ago),LocalizeText("TEXT_TOP_SCORES_AGO"),span);}}
    igTextColored(muted,"%s",ago);
    igPopTextWrapPos();
    if(m->stash>0){
      char reward[64];snprintf(reward,sizeof(reward),LocalizeText("TEXT_CLAN_MAIL_STASH"),m->stash);
      igTextColored((ImVec4){.4f,.85f,1,1},"%s",reward);igSameLine(0,14);
      if(m->stash_claimed_by){char line[160];snprintf(line,sizeof(line),LocalizeText("TEXT_CLAN_MAIL_CLAIMED_BY"),name_of(d,m->stash_claimed_by));igTextColored(muted,"%s",line);}
      else if(m->can_claim){if(colored_action(LocalizeLabel("TEXT_CLAN_MAIL_CLAIM"),true))run((social_command){.action=SOCIAL_CLAIM_CLAN_MAIL,.item_id=m->id,.team_id=team->id});}
      else igTextColored(muted,"%s",LocalizeText("TEXT_CLAN_MAIL_ADMINS"));
    }
    igEndGroup();
    ImVec2 end;igGetItemRectMax(&end);float bottom=end.y+10;
    ImDrawList_ChannelsSetCurrent(draw,0);
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,bottom},0xff2b2218,8,0);
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+5,bottom},igColorConvertFloat4ToU32(accent),8,ImDrawFlags_RoundCornersLeft);
    if(m->stash>0&&!m->stash_claimed_by)ImDrawList_AddRect(draw,at,(ImVec2){at.x+room.x,bottom},igColorConvertFloat4ToU32((ImVec4){accent.x,accent.y,accent.z,.6f}),8,0,1.5f);
    ImDrawList_ChannelsMerge(draw);
    igSetCursorScreenPos((ImVec2){at.x,bottom+8});igDummy((ImVec2){room.x,0});
    igPopID();
  }
  if(!any)empty_state(LocalizeText("TEXT_CLAN_MAIL_EMPTY"),0);
}
static void draw_clan_donors(const social_snapshot* d,const social_team* team) {
  igSpacing();
  if(!team->donor_count){empty_state(LocalizeText("TEXT_CLAN_DONORS_NONE"),0);return;}
  ui_social_begin_child("donor_list",(ImVec2){0,0},0,0);
  for(int k=0;k<team->donor_count;k++) {
    const social_profile* p=social_get_profile(d,team->donors[k].user);char place[24],points[64];snprintf(place,sizeof(place),"#%d",k+1);{char number[24];snprintf(points,sizeof(points),LocalizeText("TEXT_CLAN_DONOR_POINTS_TEXT"),points_text(team->donors[k].points,number,sizeof(number)));}
    igPushID_Int(k);igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
    ui_social_begin_child("donor",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
    if(k<3)event_strip(2-k,place);
    else{ImVec2 pos,room,size;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);float header=fmaxf(22,igGetTextLineHeight()+4);ImDrawList* draw=igGetWindowDrawList();
      ImDrawList_AddRectFilledMultiColor(draw,pos,(ImVec2){pos.x+room.x*.5f,pos.y+header},0xff2a2f35,0xff4a525c,0xff4a525c,0xff2a2f35);ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){pos.x+room.x*.5f,pos.y},(ImVec2){pos.x+room.x,pos.y+header},0xff4a525c,0xff2a2f35,0xff2a2f35,0xff4a525c);
      igCalcTextSize(&size,place,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){roundf(pos.x+(room.x-size.x)*.5f),roundf(pos.y+(header-size.y)*.5f)},0xffffffff,place,NULL);igDummy((ImVec2){room.x,header+4});}
    ImVec2 pos,room,size;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);
    if(p)draw_avatar(d,p,(ImVec2){pos.x+20,pos.y+20},20);else ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){pos.x+20,pos.y+20},20,0xff606060,32);
    igDummy((ImVec2){44,44});igSameLine(0,8);igBeginGroup();
    igTextColored(k<3?achievement_tier_color(2-k):(ImVec4){.93f,.94f,.96f,1},"%s",p?name_of(d,p->id):LocalizeText("TEXT_UNKNOWN_USER_EE09A905"));
    if(p){char handle[48];snprintf(handle,sizeof(handle),"@%s",p->handle);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.7f,1,1});user_link(d,p->id,handle);igPopStyleColor(1);}
    igEndGroup();
    // The points, on the right and level with the middle of the picture.
    igPushFont(igGetFont(),igGetFontSize()*1.15f);igCalcTextSize(&size,points,NULL,false,-1);
    ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){roundf(pos.x+room.x-size.x-4),roundf(pos.y+22-size.y*.5f)},igColorConvertFloat4ToU32((ImVec4){.4f,.85f,1,1}),points,NULL);igPopFont();
    igEndChild();igPopStyleColor(1);igDummy((ImVec2){0,4});igPopID();
  }
  igEndChild();
}
// The clan dashboard's sections, chosen from the list down its left side (clan_nav). Manage's parts are its own
// entries, indented under it; a member who does not manage the clan has Manage alone (leaving the clan).
#include "clan_markers.inc"

// Manage -> Discord Bridge (backend discord_clan_bridge.go): the clan's bridge to a channel of its Discord server, for
// its owner and admins: a request from Discord to Accept or Deny, what it is linked to, and Pause / Resume / Unlink
// (action SOCIAL_CLAN_DISCORD_BRIDGE).
static void draw_clan_discord_bridge(const social_snapshot* d,const social_team* team){
  ImVec4 muted={.65f,.7f,.75f,1};char text[256];
  igSpacing();
  {ImVec2 room;igGetContentRegionAvail(&room);float w=discord_tag_width();if(room.x>w)igSetCursorPosX(igGetCursorPosX()+(room.x-w)*.5f);discord_tag();}
  centered_heading(LocalizeText("TEXT_CLAN_DISCORD_BRIDGE"),(ImVec4){.345f,.396f,.949f,1});
  igPushTextWrapPos(0);igTextColored(muted,"%s",LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_HINT"));igPopTextWrapPos();
  igSpacing();igSeparator();igSpacing();
  if(!team->bridge_status[0]){
    centered_heading(LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_NONE"),muted);igSpacing();
    igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_HOWTO"),NULL);igPopTextWrapPos();
    return;
  }
  bool active=!strcmp(team->bridge_status,"active"),paused=!strcmp(team->bridge_status,"paused"),pending=!active&&!paused;
  if(pending){centered_heading(LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_REQUEST"),(ImVec4){.4f,.7f,1,1});igSpacing();}
  ImVec4 color=active?(ImVec4){.34f,.78f,.52f,1}:paused?(ImVec4){.95f,.7f,.2f,1}:(ImVec4){.4f,.7f,1,1};
  const char* state=LocalizeText(active?"TEXT_CLAN_DISCORD_BRIDGE_ACTIVE":paused?"TEXT_CLAN_DISCORD_BRIDGE_PAUSED":"TEXT_CLAN_DISCORD_BRIDGE_PENDING");
  if(igBeginTable("##discord_bridge",2,ImGuiTableFlags_SizingFixedFit,(ImVec2){0,0},0)){
    #define BRIDGE_ROW(key,draw) igTableNextRow(0,0);igTableNextColumn();igTextColored(muted,"%s",LocalizeText(key));igTableNextColumn();draw;
    BRIDGE_ROW("TEXT_CLAN_DISCORD_BRIDGE_STATUS",igTextColored(color,"%s",state))
    BRIDGE_ROW("TEXT_CLAN_DISCORD_BRIDGE_SERVER",igTextUnformatted(team->bridge_server[0]?team->bridge_server:"?",NULL))
    snprintf(text,sizeof(text),"#%s",team->bridge_channel[0]?team->bridge_channel:"?");
    BRIDGE_ROW("TEXT_CLAN_DISCORD_BRIDGE_CHANNEL",igTextUnformatted(text,NULL))
    if(team->bridge_since){date_text((time_t)team->bridge_since,text,sizeof(text));BRIDGE_ROW("TEXT_CLAN_DISCORD_BRIDGE_SINCE",igTextUnformatted(text,NULL))}
    if(team->bridge_requested_by){BRIDGE_ROW("TEXT_CLAN_DISCORD_BRIDGE_REQUESTED_BY",user_link(d,team->bridge_requested_by,name_of(d,team->bridge_requested_by)))}
    if(team->bridge_by&&!pending){BRIDGE_ROW("TEXT_CLAN_DISCORD_BRIDGE_BY",user_link(d,team->bridge_by,name_of(d,team->bridge_by)))}
    #undef BRIDGE_ROW
    igEndTable();
  }
  igSpacing();
  if(paused){igPushTextWrapPos(0);igTextColored(muted,"%s",LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_PAUSED_HINT"));igPopTextWrapPos();igSpacing();}
  // A request: Accept and Deny, centred.
  if(pending){
    {ImVec2 room;igGetContentRegionAvail(&room);float w=action_width(LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_ACCEPT"))+action_width(LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_DENY"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-w)*.5f));}
    if(colored_action(LocalizeLabel("TEXT_CLAN_DISCORD_BRIDGE_ACCEPT"),true))run((social_command){.action=SOCIAL_CLAN_DISCORD_BRIDGE,.team_id=team->id,.value=4});
    igSameLine(0,-1);
    if(colored_action(LocalizeLabel("TEXT_CLAN_DISCORD_BRIDGE_DENY"),false))run((social_command){.action=SOCIAL_CLAN_DISCORD_BRIDGE,.team_id=team->id,.value=5});
    return;
  }
  // The buttons, centred: Pause or Resume, then Unlink.
  const char* first=active?"TEXT_CLAN_DISCORD_BRIDGE_PAUSE":paused?"TEXT_CLAN_DISCORD_BRIDGE_RESUME":NULL;
  const char* unlink="TEXT_CLAN_DISCORD_BRIDGE_UNLINK";
  {ImVec2 room;igGetContentRegionAvail(&room);float w=action_width(LocalizeText(unlink))+(first?action_width(LocalizeText(first))+igGetStyle()->ItemSpacing.x:0);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-w)*.5f));}
  if(first){if(igButton(LocalizeLabel(first),(ImVec2){0,0}))run((social_command){.action=SOCIAL_CLAN_DISCORD_BRIDGE,.team_id=team->id,.value=active?1:2});
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(active?"TEXT_CLAN_DISCORD_BRIDGE_PAUSE_TIP":"TEXT_CLAN_DISCORD_BRIDGE_RESUME_TIP"));igSameLine(0,-1);}
  if(colored_action(LocalizeLabel(unlink),false))igOpenPopup_Str("##bridge_unlink",0);
  ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(igBeginPopupModal("##bridge_unlink",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)){
    centered_heading(LocalizeText(unlink),(ImVec4){1,.3f,.3f,1});igSeparator();
    igPushTextWrapPos(igGetCursorPosX()+380);igTextUnformatted(LocalizeText("TEXT_CLAN_DISCORD_BRIDGE_UNLINK_CONFIRM"),NULL);igPopTextWrapPos();
    ImVec2 room;igGetContentRegionAvail(&room);float actions=action_width(LocalizeText(unlink))+action_width(LocalizeText("TEXT_CANCEL_19766ED6"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-actions)*.5f));
    igPushID_Str("confirm");
    if(colored_action(LocalizeLabel(unlink),false)){run((social_command){.action=SOCIAL_CLAN_DISCORD_BRIDGE,.team_id=team->id,.value=3});igCloseCurrentPopup();}
    igPopID();
    igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();
  }
}
// CLAN_SETTINGS is Manage -> Settings -> General; Privacy and Appearance came after the rest, and Mail.
enum {CLAN_MEMBERS,CLAN_STATS,CLAN_EVENTS,CLAN_STORE,CLAN_DONORS,CLAN_SETTINGS,CLAN_OWNERSHIP,CLAN_INVITES,CLAN_MANAGE_MEMBERS,CLAN_APPLICATIONS,CLAN_MAIL,CLAN_PRIVACY,CLAN_APPEARANCE,CLAN_GAMEPLAY_TEAM,CLAN_EMOJIS,CLAN_LEVEL,CLAN_DISCORD_BRIDGE,CLAN_DECORATIONS,CLAN_ACHIEVEMENTS,CLAN_SECTIONS};
static int clan_section=CLAN_MEMBERS;
// The tree lines in front of an indented entry: for each level above it a "│" where that level goes on, and its own
// "├" (or "└" when it is the last at its level). tree: bit 0 last at its level, bit 1 its parent (Settings) is last.
static void clan_nav_tree(ImVec2 low,ImVec2 high,int indent,int tree){
  ImDrawList* draw=igGetWindowDrawList();ImU32 line=0x70a0a0a0;float step=igGetFontSize()*1.1f,mid=(low.y+high.y)*.5f;
  for(int level=1;level<=indent;level++){
    float x=low.x+igGetStyle()->FramePadding.x+step*(level-1)+step*.45f;bool own=level==indent,last=own?(tree&1):(tree&2);
    if(own){ImDrawList_AddLine(draw,(ImVec2){x,low.y},(ImVec2){x,last?mid:high.y},line,1);ImDrawList_AddLine(draw,(ImVec2){x,mid},(ImVec2){x+step*.45f,mid},line,1);}
    else if(!last)ImDrawList_AddLine(draw,(ImVec2){x,low.y},(ImVec2){x,high.y},line,1);
  }
}
// One entry: the tree lines, its icon, its name and a red bubble with count. Choosing it shows its section.
// indent: 0 a section, 1 one of Manage's parts, 2 one of Manage -> Settings' parts. tree: see clan_nav_tree.
// section<0 is a parent that only folds and unfolds (open: its arrow), drawn lit when one of its parts is chosen.
static bool clan_nav_row(int section,ImWchar icon,const char* key,int count,int indent,int tree,bool chosen,int open){
  char id[80];snprintf(id,sizeof(id),"##clan_nav_%d_%s",section,key);
  if(chosen){igPushStyleColor_Vec4(ImGuiCol_Header,(ImVec4){.2f,.48f,.9f,section<0?.25f:.55f});igPushStyleColor_Vec4(ImGuiCol_HeaderHovered,(ImVec4){.2f,.48f,.9f,.7f});}
  bool clicked=igSelectable_Bool(id,chosen,0,(ImVec2){0,igGetFrameHeight()+4});
  if(chosen)igPopStyleColor(2);
  ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);
  ImDrawList* draw=igGetWindowDrawList();float size=igGetFontSize(),step=size*1.1f,y=low.y+(high.y-low.y-size)*.5f;
  float x=low.x+igGetStyle()->FramePadding.x+step*indent;
  if(indent)clan_nav_tree(low,high,indent,tree);
  ImU32 text=igGetColorU32_Col(ImGuiCol_Text,1);char glyph[5]="";
  if(open>=0){// the parent's arrow: right when folded, down when open
    float s=size*.26f,cx=x+s*1.2f,cy=low.y+(high.y-low.y)*.5f;
    if(open)ImDrawList_AddTriangleFilled(draw,(ImVec2){cx-s,cy-s*.6f},(ImVec2){cx+s,cy-s*.6f},(ImVec2){cx,cy+s*.8f},text);
    else ImDrawList_AddTriangleFilled(draw,(ImVec2){cx-s*.6f,cy-s},(ImVec2){cx-s*.6f,cy+s},(ImVec2){cx+s,cy},text);
    x+=s*2.4f+4;
  }
  if(icon){emoji_utf8(icon,glyph);ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},text,glyph,NULL);x+=size+6;}
  ImDrawList_PushClipRect(draw,low,(ImVec2){high.x-(count?30:4),high.y},true);
  ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},text,LocalizeText(key),NULL);
  ImDrawList_PopClipRect(draw);
  if(count)message_badge((ImVec2){high.x-26,low.y+(high.y-low.y-18)*.5f},count);
  return clicked;
}
static void clan_nav_item(int section,ImWchar icon,const char* key,int count,int indent,int tree){
  if(clan_nav_row(section,icon,key,count,indent,tree,clan_section==section,-1))clan_section=section;
}
// Manage -> Settings: folded or not. Clicking it only folds and unfolds; it opens when Manage is asked for.
static bool clan_settings_open;
static bool clan_gameplay_open=true;
static bool clan_manage_open=true;
// The list's width in font sizes: wider on the full-screen clan page (clan_fullscreen.inc).
static float clan_nav_em=11;
// The list down the dashboard's left side; returns its width. A section that is not open to the player (a
// suspended member's, a pending clan's Stats, an admin's part for a member) gives way to the first that is.
static float clan_nav(const social_snapshot* d,const social_team* team,const social_membership* me){
  bool suspended=social_is_suspended(me),manager=me->role!=SOCIAL_MEMBER&&!suspended;int applications=pending_applications(d,team->id);
  if(events_focus){clan_section=CLAN_EVENTS;events_focus=false;}
  if(clan_store_focus){clan_section=CLAN_STORE;clan_store_focus=false;}
  if(applications_focus){clan_manage_open=true;clan_section=manager?CLAN_APPLICATIONS:CLAN_SETTINGS;applications_focus=false;clan_manage_focus=false;}
  if(clan_manage_focus){clan_manage_open=true;clan_section=CLAN_SETTINGS;clan_manage_focus=false;clan_settings_open=true;}
  bool open[CLAN_SECTIONS]={!suspended,!suspended&&!team->pending_review,true,!suspended,!suspended,true,manager&&me->role==SOCIAL_CREATOR,manager,manager,manager,!suspended,manager,manager,!suspended,!suspended,!team->pending_review,manager,!suspended,!team->pending_review&&ui_social_is_developer()};
  // the last one, Achievements: the clan-made ones, DEV WIP since 2026-12-07, developers only (clan_achievements_ui.inc)
  if(!open[clan_section])clan_section=suspended?CLAN_EVENTS:CLAN_MEMBERS;
  float width=igGetFontSize()*clan_nav_em;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,6);
  ui_social_begin_child("clan_nav",(ImVec2){width,0},ImGuiChildFlags_Borders,0);
  if(open[CLAN_MEMBERS]){
    clan_nav_item(CLAN_MEMBERS,0xe972,"TEXT_MEMBERS_1044A4C0",0,0,0);
    if(!team->pending_review&&!ui_settings_seen("CLAN_MEMBER_CARD")){
      ImVec2 lo,hi;
      igGetItemRectMin(&lo);igGetItemRectMax(&hi);
      ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_MEMBER_CARD");
    }else if(!team->pending_review&&clan_claimables.team==team->id&&clan_claimables.count&&!ui_settings_seen("CLAN_CLAIMABLE_MEMBERS")){
      // The claimable accounts on Members, added later: this leads there until one's card is opened.
      ImVec2 lo,hi;
      igGetItemRectMin(&lo);igGetItemRectMax(&hi);
      ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_CLAIMABLE_MEMBERS");
    }
  }
  // The 50k+/100k+/300k+ tier lists came later: their bubble shows here until one is opened.
  if(open[CLAN_STATS]){clan_nav_item(CLAN_STATS,0xe99e,"TEXT_CLAN_STATS_TAB",0,0,0);
    if(!ui_settings_seen("CLAN_STATS_TIER_LIST")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_STATS_TIER_LIST");}}
  // Level (clan_level_ui.inc): new with its New bubble, which choosing it (the section is then shown) takes away.
  if(open[CLAN_LEVEL]){clan_nav_item(CLAN_LEVEL,0xe9d9,"TEXT_CLAN_LEVEL_TAB",0,0,0);ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    // The 7-day XP graph (clicking the XP bar), added later: its own bubble here leads to it until the bar is clicked.
    if(clan_section==CLAN_LEVEL)ui_settings_mark_seen("CLAN_LEVELS");else if(!ui_settings_seen("CLAN_LEVELS"))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_LEVELS");
    else if(!ui_settings_seen("CLAN_XP_GRAPH"))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_XP_GRAPH");}
  clan_nav_item(CLAN_EVENTS,0xe953,"TEXT_EVENT_TAB",clan_active_events(d,team->id),0,0);
  if(open[CLAN_STORE])clan_nav_item(CLAN_STORE,0xe93a,"TEXT_CLAN_STORE",0,0,0);
  // Decorations (clan_decorations_ui.inc): new with its New bubble, seen once the section is shown.
  if(open[CLAN_DECORATIONS]){clan_nav_item(CLAN_DECORATIONS,0xe90c,"TEXT_CLAN_DECORATIONS",0,0,0);ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    if(clan_section!=CLAN_DECORATIONS&&!ui_settings_seen(CLAN_DECORATIONS_KEY))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,CLAN_DECORATIONS_KEY);}
  // Achievements (clan_achievements_ui.inc): new with its New bubble, seen once the section is shown.
  if(open[CLAN_ACHIEVEMENTS]){clan_nav_item(CLAN_ACHIEVEMENTS,0xe9d9,"TEXT_CLAN_ACHIEVEMENTS",0,0,0);ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    if(clan_section!=CLAN_ACHIEVEMENTS&&!ui_settings_seen(CLAN_ACH_KEY))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,CLAN_ACH_KEY);}
  if(open[CLAN_DONORS])clan_nav_item(CLAN_DONORS,0xe99f,"TEXT_CLAN_TOP_DONORS",0,0,0);
  // Mail: rewards to claim (a bubble with how many the player may claim) and what the clan was told.
  if(open[CLAN_MAIL]){int claimable=0;for(size_t i=0;i<d->clan_mail_count;i++)if(d->clan_mails[i].team_id==team->id&&d->clan_mails[i].can_claim)claimable++;clan_nav_item(CLAN_MAIL,0xe945,"TEXT_CLAN_MAIL",claimable,0,0);}
  // Emojis (clan_emoji_ui.inc): new with its New bubble, which choosing it (the section is then shown) takes away.
  if(open[CLAN_EMOJIS]){clan_nav_item(CLAN_EMOJIS,0xe9e1,"TEXT_CLAN_EMOJIS",0,0,0);ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    if(clan_section==CLAN_EMOJIS)ui_settings_mark_seen("CLAN_EMOJIS");else if(!ui_settings_seen("CLAN_EMOJIS"))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_EMOJIS");
    // The emoji editor, added later (clan_emoji_editor.inc), for those who add emojis: the way to it. Choosing the
    // entry only shows the section; the key is seen once the editor itself is shown.
    else if(manager&&clan_section!=CLAN_EMOJIS&&!ui_settings_seen("CLAN_EMOJI_EDITOR"))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_EMOJI_EDITOR");}
  igSpacing();igSeparator();igSpacing();
  if(open[CLAN_GAMEPLAY_TEAM]){
    // Show the marker discovery on Team, or on Gameplay while folded.
    const char* marker_discovery=clan_section!=CLAN_GAMEPLAY_TEAM?clan_marker_picker_discovery(social_get_profile(d,d->self_id)):NULL;
    if(clan_nav_row(-2,0xe916,"TEXT_CLAN_GAMEPLAY",0,0,0,clan_section==CLAN_GAMEPLAY_TEAM&&!clan_gameplay_open,clan_gameplay_open))clan_gameplay_open=!clan_gameplay_open;
    if(marker_discovery&&!clan_gameplay_open){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,marker_discovery);}
    if(clan_gameplay_open){clan_nav_item(CLAN_GAMEPLAY_TEAM,0xe972,"TEXT_CLAN_GAMEPLAY_TEAM",0,1,1);
      if(marker_discovery){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,marker_discovery);}}
    igSpacing();igSeparator();igSpacing();
  }
  if(!manager)clan_nav_item(CLAN_SETTINGS,0xe991,"TEXT_MANAGE_5A234448",0,0,0);
  else {
    // Manage: a heading, its parts under it as a tree.
    bool in_manage=clan_section==CLAN_SETTINGS||clan_section==CLAN_PRIVACY||clan_section==CLAN_APPEARANCE||clan_section==CLAN_OWNERSHIP||clan_section==CLAN_INVITES||clan_section==CLAN_MANAGE_MEMBERS||clan_section==CLAN_APPLICATIONS||clan_section==CLAN_DISCORD_BRIDGE;
    // Public Clan Member Cards, added later under Privacy: counted on the way there until shown.
    int cards_new=!ui_settings_seen("CLAN_PUBLIC_CARDS");
    if(clan_nav_row(-3,0xe991,"TEXT_MANAGE_5A234448",applications+(clan_tags_discovery()?1:0)+!strcmp(team->bridge_status,"pending")+cards_new,0,0,in_manage&&!clan_manage_open,clan_manage_open))clan_manage_open=!clan_manage_open;
    // Discord Bridge, added later under Manage: while Manage is folded its New bubble sits on Manage, the way to it.
    if(!clan_manage_open&&!ui_settings_seen("CLAN_DISCORD_BRIDGE")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_DISCORD_BRIDGE");}
    if(clan_manage_open){
    // Settings: folds its three parts away; lit while one of them is shown.
    bool in_settings=clan_section==CLAN_SETTINGS||clan_section==CLAN_PRIVACY||clan_section==CLAN_APPEARANCE;
    if(clan_nav_row(-1,0xe994,"TEXT_SETTINGS_74A883A0",clan_tags_discovery()+cards_new,1,0,in_settings&&!clan_settings_open,clan_settings_open))clan_settings_open=!clan_settings_open;
    if(clan_settings_open){
      clan_nav_item(CLAN_SETTINGS,0xe992,"TEXT_CLAN_SETTINGS_GENERAL",clan_tags_discovery(),2,0);
      clan_nav_item(CLAN_PRIVACY,0xe98f,"TEXT_CLAN_SETTINGS_PRIVACY",cards_new,2,0);
      clan_nav_item(CLAN_APPEARANCE,0xe90c,"TEXT_CLAN_SETTINGS_APPEARANCE",0,2,1);
    }
    if(open[CLAN_OWNERSHIP])clan_nav_item(CLAN_OWNERSHIP,0xe976,"TEXT_OWNERSHIP_C7D3ACC8",0,1,0);
    clan_nav_item(CLAN_INVITES,0xe973,"TEXT_OUTGOING_CLAN_INVITES",0,1,0);
    clan_nav_item(CLAN_MANAGE_MEMBERS,0xe972,"TEXT_MEMBERS_1044A4C0",0,1,0);
    clan_nav_item(CLAN_APPLICATIONS,0xe975,"TEXT_APPLICATIONS_98E33B0F",applications,1,0);
    // Discord Bridge (backend discord_clan_bridge.go): its New bubble goes once the section is shown.
    {clan_nav_item(CLAN_DISCORD_BRIDGE,0xe9cb,"TEXT_CLAN_DISCORD_BRIDGE",!strcmp(team->bridge_status,"pending"),1,1);ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
     if(clan_section==CLAN_DISCORD_BRIDGE)ui_settings_mark_seen("CLAN_DISCORD_BRIDGE");else if(!ui_settings_seen("CLAN_DISCORD_BRIDGE"))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_DISCORD_BRIDGE");}
    }
  }
  igEndChild();igPopStyleVar(1);igPopStyleColor(1);
  return width;
}
// The chosen clan section's contents, shared by the windowed dashboard and the full-screen view (clan_fullscreen.inc).
// settings_visible: set when a settings section holding the clan draft is shown.
static void clan_section_body(const social_snapshot* d,const social_team* team,const social_membership* me,bool* settings_visible){
        if(clan_section==CLAN_MEMBERS)clan_member_cards(d,team->id);
        // Stats: the Top Clans numbers of the period, Insight and the tracked players, who include the members.
        if (clan_section==CLAN_STATS) clan_stats_view(d,team);
        if(clan_section==CLAN_MAIL)draw_clan_mail(d,team);
        if(clan_section==CLAN_EMOJIS)draw_clan_emojis(d,team,me);
        if(clan_section==CLAN_LEVEL)draw_clan_level(team);
        if(clan_section==CLAN_ACHIEVEMENTS){char key[16];snprintf(key,sizeof(key),"t%u",(unsigned)team->id);draw_clan_achievements(key);}
        if(clan_section==CLAN_DISCORD_BRIDGE)draw_clan_discord_bridge(d,team);
        if(clan_section==CLAN_GAMEPLAY_TEAM)draw_clan_team(d,team);
        if(clan_section>=CLAN_SETTINGS&&clan_section!=CLAN_MAIL&&clan_section!=CLAN_GAMEPLAY_TEAM&&clan_section!=CLAN_DISCORD_BRIDGE&&clan_section!=CLAN_ACHIEVEMENTS) {
          if(me->role==SOCIAL_MEMBER||social_is_suspended(me)){draw_clan_exit(team,me,true);}else{
          {
          if(clan_section==CLAN_PRIVACY&&me->role>=SOCIAL_ADMIN){*settings_visible=true;prepare_clan_draft(d,team);
          igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
          // Privacy: one option per row, saved together.
          igSeparatorText(LocalizeText("TEXT_CLAN_SETTINGS_PRIVACY"));
          igBeginDisabled(clan_draft.saving);
          privacy_hint(LocalizeText("TEXT_CLAN_INVITE_HINT"));igCheckbox(LocalizeLabel("TEXT_MEMBERS_CAN_INVITE_57DB06AB"),&clan_draft.allow);
          privacy_hint(LocalizeText("TEXT_CLAN_MEMBERS_HINT"));igCheckbox(LocalizeLabel("TEXT_HIDE_MEMBERS_FROM_NON_MEMBERS_BE05682A"),&clan_draft.hidden);
          privacy_hint(LocalizeText("TEXT_CLAN_PRIVATE_HINT"));igCheckbox(LocalizeLabel("TEXT_PRIVATE_CLAN_5D56FF20"),&clan_draft.private_clan);
          privacy_hint(LocalizeText("TEXT_CLAN_REVEAL_INSIGHTS_HINT"));igCheckbox(LocalizeLabel("TEXT_CLAN_REVEAL_INSIGHTS"),&clan_draft.reveal);
          // Public Clan Member Cards (backend member_achievements.go): added later, with its own New bubble.
          privacy_hint(LocalizeText("TEXT_CLAN_PUBLIC_CARDS_HINT"));if(igCheckbox(LocalizeLabel("TEXT_CLAN_PUBLIC_CARDS"),&clan_draft.cards))ui_settings_mark_seen("CLAN_PUBLIC_CARDS");
          if(!ui_settings_seen("CLAN_PUBLIC_CARDS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,"CLAN_PUBLIC_CARDS");}
          igEndDisabled();
          // A clan from before regions: its owner chooses one, once; every other clan shows the one it has.
          igSeparatorText(LocalizeText("TEXT_CLAN_REGION"));
          if(team->region>0&&team->region<SOCIAL_REGIONS)region_label(team->region);
          else if(me->role==SOCIAL_CREATOR){int region=0;igPushID_Str("clan_region");if(clan_region_setting(0,&region)&&region>0)run((social_command){.action=SOCIAL_SET_CLAN_REGION,.team_id=team->id,.value=region});igPopID();}
          else igTextDisabled("%s",LocalizeText("TEXT_CLAN_REGION_OWNER"));
          igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CLAN_REGION_HINT"));igPopTextWrapPos();
          bool dirty=clan_draft_flags()!=clan_saved_flags(team)||clan_draft.reveal!=team->reveal_insights||clan_draft.cards!=team->public_cards;
          {ImVec2 room;igGetContentRegionAvail(&room);float width=fmaxf(220,action_width(LocalizeText("TEXT_SAVE_CLAN_SETTINGS"))+40);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));igBeginDisabled(!dirty||clan_draft.saving);
           igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.14f,.36f,.18f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.18f,.48f,.24f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.12f,.30f,.15f,1});
           // The colour as saved goes along: it is Appearance's to change.
           if(igButton(LocalizeLabel("TEXT_SAVE_CLAN_SETTINGS"),(ImVec2){width,0})){ImVec4 saved=clan_tag_color(team);
             if(clan_draft.reveal!=team->reveal_insights)run((social_command){.action=SOCIAL_REVEAL_INSIGHTS,.team_id=team->id,.value=clan_draft.reveal?1:0});
             if(clan_draft.cards!=team->public_cards)run((social_command){.action=SOCIAL_PUBLIC_CARDS,.team_id=team->id,.value=clan_draft.cards?1:0});
             if(clan_draft_flags()!=clan_saved_flags(team)&&run((social_command){.action=SOCIAL_SAVE_CLAN_SETTINGS,.team_id=team->id,.value=clan_color_value((float[]){saved.x,saved.y,saved.z}),.settings_flags=clan_draft_flags()})){clan_draft.saving=true;clan_draft.feedback=service.feedback_revision;}}
           igPopStyleColor(3);igEndDisabled();}
          igPopStyleVar(1);}
          if(clan_section==CLAN_APPEARANCE&&me->role>=SOCIAL_ADMIN){*settings_visible=true;prepare_clan_draft(d,team);
          igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
          // Appearance: the clan colour (its tag's), then the banner and picture as a card, each replaced by clicking it.
          igSeparatorText(LocalizeText("TEXT_CLAN_APPEARANCE"));
          privacy_hint(LocalizeText("TEXT_CLAN_COLOR_HINT"));igSetNextItemWidth(igGetFrameHeight());igColorEdit3("##clan_color",clan_draft.color,ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_NoLabel);igSameLine(0,igGetStyle()->ItemInnerSpacing.x);igTextUnformatted(LocalizeText("TEXT_CLAN_COLOR"),NULL);
          {ImVec4 saved_color=clan_tag_color(team);bool dirty=clan_color_value(clan_draft.color)!=clan_color_value((float[]){saved_color.x,saved_color.y,saved_color.z});
           if(dirty){igSameLine(0,12);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.14f,.36f,.18f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.18f,.48f,.24f,1});
             // The privacy options as saved go along: they are Privacy's to change.
             if(igButton(LocalizeLabel("TEXT_SAVE_CLAN_COLOR"),(ImVec2){0,0})&&run((social_command){.action=SOCIAL_SAVE_CLAN_SETTINGS,.team_id=team->id,.value=clan_color_value(clan_draft.color),.settings_flags=clan_saved_flags(team)})){clan_draft.saving=true;clan_draft.feedback=service.feedback_revision;}
             igPopStyleColor(2);}}
          igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child("clan_appearance",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
          {ImVec2 room,picture;igGetContentRegionAvail(&room);igGetCursorScreenPos(&picture);float banner_height=fminf(140,room.x/4);
           // Clicking the banner picks a picture for the banner editor (banner_editor.inc); the roller in its corner makes it one colour.
           // The colour swatch and the bin in its corner (banner_color_button) take their own clicks.
           igSetNextItemAllowOverlap();if(igInvisibleButton("##change_clan_banner",(ImVec2){room.x,banner_height},0))banner_edit_choose(team_id);
           bool hovered=igIsItemHovered(0);if(hovered)igSetTooltip("%s",LocalizeText("TEXT_BANNER_PICTURE_TOOLTIP"));if(team->has_banner)draw_picture(team->banner,SOCIAL_BANNER_W,SOCIAL_BANNER_H,picture,(ImVec2){room.x,banner_height});else ImDrawList_AddRectFilled(igGetWindowDrawList(),picture,(ImVec2){picture.x+room.x,picture.y+banner_height},0xff353b45,5,0);upload_hint(picture,(ImVec2){room.x,banner_height},hovered,true);
           banner_color_button(team,picture,room.x);banner_editor_popup();
           igGetCursorScreenPos(&picture);igSetNextItemAllowOverlap();if(igInvisibleButton("##change_clan_icon",(ImVec2){64,64},0)){char* image=choose_clan_image();if(image){run((social_command){.action=SOCIAL_SET_TEAM_IMAGE,.team_id=team_id,.asset=image});free(image);}}
           hovered=igIsItemHovered(0);social_profile icon=clan_icon(team);draw_avatar(d,&icon,(ImVec2){picture.x+32,picture.y+32},32);upload_hint(picture,(ImVec2){64,64},hovered,false);
           // A small bin at the picture's lower right corner takes it away (asked once more).
           if(team->has_icon)clan_image_bin(team,4,(ImVec2){picture.x+64-igGetFontSize()*1.1f+4,picture.y+64-igGetFontSize()*1.1f+4},igGetFontSize()*1.1f);
           char shown_tag[40];snprintf(shown_tag,sizeof(shown_tag),"[%s]",team->tag[0]?team->tag:team->name);ImDrawList* draw=igGetWindowDrawList();float line=igGetTextLineHeight(),x=picture.x+78,y=picture.y+32-line-2;
           ImDrawList_PushClipRect(draw,(ImVec2){x,picture.y},(ImVec2){picture.x+room.x,picture.y+64},true);
           ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},igColorConvertFloat4ToU32((ImVec4){clan_draft.color[0],clan_draft.color[1],clan_draft.color[2],1}),shown_tag,NULL);ImDrawList_AddText_Vec2(draw,(ImVec2){x,y+line+4},0xffffffff,team->name,NULL);
           ImDrawList_PopClipRect(draw);igDummy((ImVec2){0,0});}// the bin moved the cursor back: an item before the end
          igEndChild();igPopStyleColor(1);
          igSeparatorText(LocalizeText("TEXT_CLAN_SKIN"));
          draw_clan_skin_settings(team);
          igPopStyleVar(1);
          }
          if(clan_section==CLAN_SETTINGS){
          if(me->role<SOCIAL_ADMIN)igTextDisabled("%s",LocalizeText("TEXT_ONLY_CLAN_OWNERS_AND_ADMINS_CAN_CHANGE_SETTINGS_45076F14"));
          if(me->role==SOCIAL_CREATOR){if(editing_clan!=team->id){editing_clan=team->id;snprintf(edit_clan_name,sizeof(edit_clan_name),"%s",team->name);snprintf(edit_clan_tag,sizeof(edit_clan_tag),"%s",team->tag);edit_clan_standalone=!team->tag_bracket&&!clan_tag_bracket_forced(team->tag);}
          igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
          igSeparatorText(LocalizeText("TEXT_CLAN_IDENTITY_OWNER_ONLY_5BD97D31"));
          if(igBeginTable("clan_identity_fields",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)) {
            igTableSetupColumn("label",ImGuiTableColumnFlags_WidthFixed,fmaxf(action_width(LocalizeText("TEXT_NAME_DCD1D522")),action_width(LocalizeText("TEXT_TAG_1503916A")))+8,0);igTableSetupColumn("field",ImGuiTableColumnFlags_WidthStretch,1,0);
            igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_NAME_DCD1D522"),NULL);igTableSetColumnIndex(1);
            igSetNextItemWidth(-input_limit_width(63));igInputText("##clan_name",edit_clan_name,sizeof(edit_clan_name),0,NULL,NULL);input_limit(edit_clan_name,63);
            igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_TAG_1503916A"),NULL);igTableSetColumnIndex(1);
            clan_tag_symbols_sync(d);igSetNextItemWidth(-input_limit_width(63));igInputText("##clan_tag",edit_clan_tag,CLAN_TAG_MAX+1,ImGuiInputTextFlags_CharsUppercase|ImGuiInputTextFlags_CallbackCharFilter,clan_tag_filter,NULL);input_limit(edit_clan_tag,CLAN_TAG_MAX);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLAN_TAG_HINT"));
            igTableNextRow(0,0);igTableSetColumnIndex(1);if(clan_standalone_checkbox(LocalizeLabel("TEXT_CLAN_TAG_STANDALONE"),edit_clan_tag,&edit_clan_standalone))ui_settings_mark_seen("CLAN_TAG_STANDALONE");clan_standalone_bubble();
            igEndTable();
          }
          {ImVec2 room;igGetContentRegionAvail(&room);float width=fmaxf(220,action_width(LocalizeText("TEXT_SAVE_NAME_TAG_45C454E9"))+40);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
           bool standalone_now=edit_clan_standalone&&!clan_tag_bracket_forced(edit_clan_tag),standalone_was=!team->tag_bracket&&!clan_tag_bracket_forced(team->tag);
           igBeginDisabled(!strcmp(edit_clan_name,team->name)&&!strcmp(edit_clan_tag,team->tag)&&standalone_now==standalone_was);if(igButton(LocalizeLabel("TEXT_SAVE_NAME_TAG_45C454E9"),(ImVec2){width,0}))run((social_command){.action=SOCIAL_SET_CLAN_IDENTITY,.team_id=team->id,.text=edit_clan_name,.code=edit_clan_tag,.channel=(social_channel)(standalone_now?2:1)});igEndDisabled();}
          igPopStyleVar(1);}
          if(me->role>=SOCIAL_ADMIN&&!social_is_suspended(me)&&!team->pending_review){
            clan_detection_settings(d,team);
            clan_claim_settings(d,team);
          }
          if(me->role!=SOCIAL_CREATOR)draw_clan_exit(team,me,false);}
          if(me->role==SOCIAL_CREATOR&&clan_section==CLAN_OWNERSHIP){draw_clan_ownership(d,team,me);}
          if(clan_section==CLAN_INVITES){
            bool any=false;for(size_t i=0;i<d->request_count;i++){const social_request* r=&d->requests[i];if(r->type!=SOCIAL_INVITATION||r->team_id!=team_id)continue;const social_profile* recipient=social_get_profile(d,r->recipient_id);if(!recipient)continue;any=true;igPushID_Int(r->id);ImVec2 card_pos,card_room,after;igGetCursorScreenPos(&card_pos);igGetContentRegionAvail(&card_room);float width=action_width(LocalizeText("TEXT_CANCEL_INVITATION")),height=fmaxf(54,igGetFontSize()*2+18);member_controls_width=width+16;if(user_card(d,recipient,LocalizeText("TEXT_INVITATION_PENDING")))open_profile(recipient->id);member_controls_width=0;igGetCursorScreenPos(&after);igSetCursorScreenPos((ImVec2){card_pos.x+card_room.x-width-8,card_pos.y+(height-igGetFrameHeight())*.5f});if(colored_action(LocalizeLabel("TEXT_CANCEL_INVITATION"),false))run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=r->id});igSetCursorScreenPos(after);igPopID();}
            if(!any)empty_state(LocalizeText("TEXT_NO_PENDING_INVITATIONS"),0);
          }

          if(clan_section==CLAN_MANAGE_MEMBERS){
          for(size_t i=0;i<d->membership_count;i++){social_membership member=d->memberships[i];if(member.team_id!=team_id)continue;igPushID_Int(member.user_id);
          const social_profile* p=social_get_profile(d,member.user_id);if(!p){igPopID();continue;}
          bool can=social_can_manage(d,team_id,d->self_id,member.user_id,SOCIAL_REMOVE_MEMBER),promote=social_can_manage(d,team_id,d->self_id,member.user_id,SOCIAL_PROMOTE_ADMIN);
          ImVec2 start,after,room;igGetCursorScreenPos(&start);igGetContentRegionAvail(&room);float height=igGetFontSize()*2+18;if(height<54)height=54;
          const char* suspend=social_is_suspended(&member)?LocalizeText("TEXT_LIFT_SUSPENSION_05DB6132"):LocalizeText("TEXT_SUSPEND_4948E134");const char* promotion=member.role==SOCIAL_ADMIN?LocalizeText("TEXT_DEMOTE_BF0692A7"):LocalizeText("TEXT_PROMOTE_TO_ADMIN_D8A7D06E");
          float controls=can?action_width(LocalizeText("TEXT_KICK_37CA3CFB"))+action_width(suspend)+16:0;if(promote)controls+=action_width(promotion)+8;
          member_controls_width=controls;member_card(d,&member,!team->pending_review);member_controls_width=0;igGetCursorScreenPos(&after);
          if(controls){igSetCursorScreenPos((ImVec2){start.x+room.x-controls+4,start.y+(height-igGetFrameHeight())*.5f});
          // Kick in red, Suspend in orange (lifting one in green), Promote in green (demoting in orange).
          if(can){if(colored_action(LocalizeLabel("TEXT_KICK_37CA3CFB"),false)){kick_member=member.user_id;kick_team=team_id;}igSameLine(0,6);if(social_is_suspended(&member)?colored_action(suspend,true):orange_action(suspend)){if(social_is_suspended(&member))run((social_command){.action=SOCIAL_SUSPEND_MEMBER,.team_id=team_id,.user_id=member.user_id});else{suspend_member=member.user_id;suspend_team=team_id;}}}
          if(promote){if(can)igSameLine(0,6);if(member.role==SOCIAL_ADMIN?orange_action(promotion):colored_action(promotion,true))run((social_command){.action=member.role==SOCIAL_ADMIN?SOCIAL_DEMOTE_ADMIN:SOCIAL_PROMOTE_ADMIN,.team_id=team_id,.user_id=member.user_id});}igSetCursorScreenPos(after);}igPopID();}}
          if(clan_section==CLAN_APPLICATIONS) {
            bool any=false;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_APPLICATION&&d->requests[i].team_id==team_id)any=true;
            // None waiting: the label in the middle, Invite Members right under it. Else the list, Invite Members below it.
            if(!any){empty_state(LocalizeText("TEXT_NO_PENDING_APPLICATIONS_393518FE"),igGetFrameHeightWithSpacing()+8);igSpacing();}
            else {ui_social_begin_child("clan_application_list",(ImVec2){0,-igGetFrameHeightWithSpacing()-8},0,0);
            for(size_t i=0;i<d->request_count;i++){social_request r=d->requests[i];if(r.type==SOCIAL_APPLICATION && r.team_id==team_id){igPushID_Int((int)r.id);if(user_card_base(d,social_get_profile(d,r.actor_id),LocalizeText("TEXT_WANTS_TO_JOIN_THIS_CLAN_F7DE8B96"),&r,0))open_profile(r.actor_id);igPopID();}}
            igEndChild();}
            center_row(action_width(LocalizeText("TEXT_INVITE_MEMBERS_C30FB238")));if(colored_action(LocalizeLabel("TEXT_INVITE_MEMBERS_C30FB238"),true)){invite_search_team=team_id;new_chat_search[0]=0;last_chat_search[0]=0;raise_window(&new_chat_open);}
          }
          }}
        }
        // The clan's events: those running and planned, and the history.
        if(clan_section==CLAN_EVENTS)draw_clan_events(d,team,me);
        if(clan_section==CLAN_STORE)draw_clan_store(d,team,me);
        if(clan_section==CLAN_DECORATIONS)draw_clan_decorations(d,team,me);
        if(clan_section==CLAN_DONORS)draw_clan_donors(d,team);
        // Some sections end by moving the cursor back under a card; ImGui wants an item after that before the end.
        igDummy((ImVec2){0,0});
}
#include "clan_fullscreen.inc"
#include "clan_info_modern.inc"
#include "rewards_center.inc"
#include "vip_levels_ui.inc"
#include "vip_bonuses.inc"
static void draw_dashboard(void) {
  bool settings_visible=false;
  if (!dashboard_open) {clan_draft.valid=false;clan_skin_team=0;clan_fullscreen_choose(false,0);return;}
  const social_snapshot* d=social_service_get(&service); const social_team* team=social_get_team(d,team_id);
  const social_membership* me=social_get_membership(d,team_id,d->self_id);
  // The full-screen page (clan_fullscreen.inc), members' and visitors': opens by default, switched on either page.
  clan_fullscreen_choose(true,team_id);
  if(clan_fullscreen_view&&team){draw_clan_fullscreen(d,team,me,&settings_visible);if(!settings_visible||!dashboard_open)clan_draft.valid=false;return;}
  // As tall as the social window and level with it, each time it is opened; its width is kept.
  {ImGuiViewport* viewport=igGetMainViewport();ImGuiWindow* social=social_open?igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")):NULL,*existing=igFindWindowByName(LocalizeLabel("TEXT_TEAM_DASHBOARD_F51E1464"));
    igSetNextWindowSize((ImVec2){existing?existing->Size.x:850,social?social->Size.y:fmaxf(240,viewport->Size.y-80)},ImGuiCond_Appearing);}
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
  bool dashboard_visible=begin_auxiliary(LocalizeLabel("TEXT_TEAM_DASHBOARD_F51E1464"),&dashboard_open);
  igPopStyleVar(1);
  // Keep selected tabs on the theme highlight, including nested tabs.
  igPushStyleColor_Vec4(ImGuiCol_TabSelected,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);igPushStyleColor_Vec4(ImGuiCol_TabSelectedOverline,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);
  // Keep the selection visible when another window has focus.
  igPushStyleColor_Vec4(ImGuiCol_TabDimmedSelected,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);
  if (dashboard_visible) {
    if (!team) igTextDisabled("%s",LocalizeText("TEXT_TEAM_ACCESS_UNAVAILABLE_71210091"));
    else if(!me){
      {ImVec2 room;igGetContentRegionAvail(&room);float w=clan_fullscreen_toggle_width();igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-w)*.5f));clan_fullscreen_toggle();}
      clan_header(team);draw_clan_playing(d,team->id);social_id owner=team->owner;for(size_t i=0;!owner&&i<d->membership_count;i++)if(d->memberships[i].team_id==team->id&&d->memberships[i].role==SOCIAL_CREATOR)owner=d->memberships[i].user_id;
      centered_heading(LocalizeText("TEXT_CLAN_OWNER_67821461"),(ImVec4){.65f,.7f,.75f,1});ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,name_of(d,owner),NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+(room.x-size.x)*.5f);user_link(d,owner,name_of(d,owner));
      char count[64];snprintf(count,sizeof(count),LocalizeText("TEXT_MEMBERS_DEA6239C"),team_members(d,team->id));centered_heading(count,(ImVec4){.65f,.7f,.75f,1});
      ui_social_begin_child("clan_preview_members",(ImVec2){0,-40},0,0);
      // Members and Top Clans on tabs of their own: the tracked players list the members too.
      if(igBeginTabBar("preview_clan_tabs",0)){if(!team->hide_members&&icon_tab(0xe972,"TEXT_MEMBERS_1044A4C0",0)){clan_member_cards(d,team->id);igEndTabItem();}if(!team->pending_review&&icon_tab(0xe99e,"TEXT_CLAN_STATS_TAB",0)){clan_stats_view(d,team);igEndTabItem();}if(igBeginTabItem(LocalizeLabel("TEXT_EVENT_TAB"),NULL,0)){draw_clan_events(d,team,NULL);igEndTabItem();}igEndTabBar();}
      igEndChild();igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(application_sent(d,team->id)?LocalizeText("TEXT_APPLICATION_SENT_96481B77"):LocalizeText("TEXT_APPLY_31E392D1")))*.5f));clan_apply_button(d,team);
    }
    else {
      {ImVec2 room;igGetContentRegionAvail(&room);float w=clan_fullscreen_toggle_width();igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-w)*.5f));clan_fullscreen_toggle();}
      clan_header(team);
      {char role[64],count[64],line[140];snprintf(role,sizeof(role),LocalizeText("TEXT_YOUR_ROLE_ADCF4C40"),role_label(me->role));if(team->member_limit>0)snprintf(count,sizeof(count),LocalizeText("TEXT_MEMBERS_OF_LIMIT"),team_members(d,team->id),team->member_limit);else snprintf(count,sizeof(count),LocalizeText("TEXT_MEMBERS_DEA6239C"),team_members(d,team->id));snprintf(line,sizeof(line),"%s   |   %s",count,role);centered_heading(line,(ImVec4){.65f,.7f,.75f,1});
}
      if(team->pending_review)centered_heading(LocalizeText("TEXT_CLAN_PENDING_REVIEW"),(ImVec4){1,.65f,.25f,1});if(!social_is_suspended(me)&&!team->pending_review)draw_clan_playing(d,team->id);
      // One list of the clan's sections down the left, Manage's parts indented under it (clan_nav); the section
      // chosen on the right.
      {float nav=clan_nav(d,team,me);igSameLine(0,14);ui_social_begin_child("clan_section",(ImVec2){0,0},0,0);(void)nav;}
      clan_section_body(d,team,me,&settings_visible);
      igEndChild();
      clan_assigned_popup(d,team);
    }
  } igPopStyleColor(3);igEnd();
  if(!settings_visible||!dashboard_open)clan_draft.valid=false;
}
static bool notice_matches(social_notice_type type,int category) {
  if(type==SOCIAL_NEW_DM)return false;
  return category==0 || (category==1 && (type==SOCIAL_NEW_FRIEND_REQUEST || type==SOCIAL_FRIEND_ACCEPTED)) ||
    (category==2 && type==SOCIAL_NEW_DM) || (category==3 && type==SOCIAL_NEW_APPLICATION) ||
    (category==4 && type==SOCIAL_NEW_INVITATION) || (category==5 && type>=SOCIAL_REMOVED && type<=SOCIAL_DEMOTED) || (category==6 && type>=SOCIAL_REPORT_NOTICE&&type!=14&&type!=20&&type!=21&&type!=22&&type!=24)||(category==7&&(type==14||type==20||type==21||type==24));
}
// A button's width; a label's hidden part (after "##", as LocalizeLabel adds) is not shown, so not counted.
static float action_width(const char* label) {
  ImVec2 size;igCalcTextSize(&size,label,NULL,true,-1);
  return size.x+igGetStyle()->FramePadding.x*2;
}
// The requests the community admins decide (a handle, a claim, partnership, an extra snake name): any admin but
// the one asking (a developer may decide their own); a denial needs a reason.
static bool admin_decided(const social_request* r){return r->type==SOCIAL_PARTNER_INSTANT_REQUEST||r->type==SOCIAL_REGION_REQUEST||r->type==SOCIAL_HANDLE_REQUEST||r->type==SOCIAL_CLAIM_REQUEST||r->type==SOCIAL_PARTNER_REQUEST||r->type==SOCIAL_IDENTIFIER_REQUEST||r->type==SOCIAL_CLAN_CLAIM_REQUEST||r->type==SOCIAL_CLAN_TAG_REQUEST||r->type==SOCIAL_LINK_REPORT_REQUEST;}
// A link report (backend links.go) is the moderators' too, never about themselves.
static bool admin_request_visible(const social_snapshot* d,const social_request* r){const social_profile* me=social_get_profile(d,d->self_id);if(r->type==SOCIAL_PARTNER_INSTANT_REQUEST)return me&&me->community_role>=3;if(r->type==SOCIAL_LINK_REPORT_REQUEST)return me&&me->community_role>=1&&r->subject_id!=d->self_id&&own_decidable(d,r);return admin_decided(r)&&me&&me->community_role>=2&&own_decidable(d,r);}
static bool notice_request(const social_snapshot* d,const social_notification* n,social_request* out) {
  for(size_t i=0;i<d->request_count;i++)if(d->requests[i].id==n->related_id && (request_visible(d,&d->requests[i])||admin_request_visible(d,&d->requests[i]))) {
    *out=d->requests[i];return true;
  }
  return false;
}
static float notice_actions_width(const social_notification* n,bool request) {
  float width=0,spacing=igGetStyle()->ItemSpacing.x;int count=0;
  if(n->type==SOCIAL_NEW_DM||n->type==SOCIAL_FRIEND_ACCEPTED){width+=action_width(LocalizeText("TEXT_OPEN_CHAT_0600175A"));count++;}
  if(n->type==23){width+=action_width(LocalizeText("TEXT_CLIP_OPEN"));count++;}
  if((n->type==14||n->type==20)){width+=action_width(LocalizeText(n->type==20?"TEXT_OPEN_ACHIEVEMENTS":"TEXT_OPEN_RANKING_8DAF12E9"));count++;}if(n->type==SOCIAL_REPORT_NOTICE||n->type==SOCIAL_REGISTRATION_NOTICE){width+=action_width(LocalizeText("TEXT_ADMIN_C1C224B0"));count++;}if(n->type==13){width+=action_width(LocalizeText("TEXT_OPEN_TICKET_0834E374"));count++;}
  if(request){width+=action_width(LocalizeText("TEXT_ACCEPT_89713B9C"))+action_width(LocalizeText("TEXT_REJECT_AB604A36"));count+=2;}
  if(!n->read){width+=roundf(igGetFrameHeight()*.72f);count++;}
  return width+(count>0?count-1:0)*spacing;
}
// One notification as a card: unread ones are brighter with a blue edge and
// dot; the time sits bottom left and what can be done with it bottom right.
static void notice_card(const social_snapshot* d,social_notification n) {
  social_request request;bool pending=notice_request(d,&n,&request);
  igPushID_Int((int)n.id);
  // A denial (a skin denied, a ticket closed unresolved, a clan or request declined) is on red.
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,n.denied?(n.read?(ImVec4){.17f,.11f,.11f,1}:(ImVec4){.25f,.14f,.14f,1}):n.read?(ImVec4){.10f,.12f,.14f,1}:(ImVec4){.12f,.17f,.23f,1});
  igPushStyleColor_Vec4(ImGuiCol_Border,n.denied?(ImVec4){.58f,.28f,.28f,.9f}:igGetStyle()->Colors[ImGuiCol_Border]);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,10}));
  ui_social_begin_child("notice_card",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  // The card's own border only: what is inside keeps its usual ones.
  igPopStyleColor(1);
  char line[sizeof(n.payload)];snprintf(line,sizeof(line),"%s",n.payload);
  for(char* c=line;*c;c++)if(*c=='\n' || *c=='\r')*c=' ';
  // The card's accents (the unread dot, the bar down its left edge, the mark-as-read button): blue, or red on a denial.
  const ImU32 accent=n.denied?0xff5a5aeb:0xffff9a40;
  if(!n.read){ImVec2 dot;igGetCursorScreenPos(&dot);ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){dot.x+5,dot.y+igGetTextLineHeight()*.5f},4,accent,12);igDummy((ImVec2){10,1});igSameLine(0,6);}
  igPushStyleColor_Vec4(ImGuiCol_Text,n.read?(ImVec4){.68f,.71f,.75f,1}:(ImVec4){1,1,1,1});
  // A link report: its address can be opened (through the confirmation) to see what was reported.
  if(pending&&request.type==SOCIAL_LINK_REPORT_REQUEST){ImVec2 room;igGetContentRegionAvail(&room);draw_rich_text(d,line,NULL,false,(link_source){0,0,0},fmaxf(1,room.x));}
  else{igPushTextWrapPos(0);igTextUnformatted(line,NULL);igPopTextWrapPos();}
  igPopStyleColor(1);
  igAlignTextToFramePadding();char stamp[32];date_text(n.created_at,stamp,sizeof(stamp));igTextDisabled("%s",stamp);
  float width=notice_actions_width(&n,pending);
  {igSameLine(0,-1);ImVec2 available;igGetContentRegionAvail(&available);if(width>0&&available.x>width)igSetCursorPosX(igGetCursorPosX()+available.x-width);
    bool previous=false;
    if(n.type==14){if(igButton(LocalizeLabel("TEXT_OPEN_RANKING_8DAF12E9"),(ImVec2){0,0})){social_open=true;ranking_focus=true;notices_open=false;}previous=true;}
    // An unlocked achievement: the enlarged view of all of them, the player's own.
    if(n.type==20){if(igButton(LocalizeLabel("TEXT_OPEN_ACHIEVEMENTS"),(ImVec2){0,0})){achievement_list_show(d->self_id);notices_open=false;}previous=true;}
    // A tenth like: the list of all of them.
    if(n.type==22){if(igButton(LocalizeLabel("TEXT_LIKES_OPEN"),(ImVec2){0,0})){notice_likes_requested=true;run((social_command){.action=SOCIAL_MARK_READ,.item_id=n.id});}previous=true;}
    // A comment on the player's clip: the clip.
    if(n.type==23){if(igButton(LocalizeLabel("TEXT_CLIP_OPEN"),(ImVec2){0,0})){ui_clip_open_id(n.related_id);notices_open=false;run((social_command){.action=SOCIAL_MARK_READ,.item_id=n.id});}previous=true;}
    if(n.type==13){if(igButton(LocalizeLabel("TEXT_OPEN_TICKET_0834E374"),(ImVec2){0,0})){ticket_id=n.related_id;raise_window(&ticket_open);ticket_input[0]=0;run((social_command){.action=SOCIAL_MARK_READ,.item_id=n.id});}previous=true;}
    if(n.type==SOCIAL_REPORT_NOTICE||n.type==SOCIAL_REGISTRATION_NOTICE||(n.type==19&&social_get_profile(d,d->self_id)->community_role>=2)) {
      if(igButton(LocalizeLabel("TEXT_ADMIN_C1C224B0"),(ImVec2){0,0})){raise_window(&admin_open);run((social_command){.action=SOCIAL_MARK_READ,.item_id=n.id});}previous=true;
    }
    if((n.type==SOCIAL_NEW_DM||n.type==SOCIAL_FRIEND_ACCEPTED) && igButton(LocalizeLabel("TEXT_OPEN_CHAT_0600175A"),(ImVec2){0,0})) {
      bool staff=n.actor_id==99999;social_id target=d->self_id;for(size_t i=0;i<d->message_count;i++)if(d->messages[i].id==n.related_id&&d->messages[i].channel==SOCIAL_STAFF){staff=true;target=d->messages[i].target_id;}
      if(staff){staff_target=target;raise_window(&staff_chat_open);}else{dm_id=n.actor_id;raise_window(&dm_open);}run((social_command){.action=SOCIAL_MARK_READ,.item_id=n.id});
    }
    if(n.type==SOCIAL_NEW_DM||n.type==SOCIAL_FRIEND_ACCEPTED)previous=true;
    if(pending) {
      if(previous)igSameLine(0,-1);
      if(igButton(LocalizeLabel("TEXT_ACCEPT_89713B9C"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_ACCEPT_REQUEST,.item_id=request.id});
      if(request.type==SOCIAL_LINK_REPORT_REQUEST&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_LINK_REPORT_APPROVE_TIP"));
      igSameLine(0,-1);
      // An admin's denial carries a reason, asked for in a small popup.
      static char deny_reason[128];static social_id deny_for;
      if(igButton(LocalizeLabel("TEXT_REJECT_AB604A36"),(ImVec2){0,0})){if(admin_decided(&request)){deny_for=request.id;deny_reason[0]=0;igOpenPopup_Str("##notice_deny",0);}else run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=request.id});}
      igSetNextWindowSize((ImVec2){360,0},ImGuiCond_Always);
      if(igBeginPopup("##notice_deny",0)){
        igTextUnformatted(LocalizeText("TEXT_HANDLE_DENY_REASON"),NULL);igSetNextItemWidth(-1);if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
        bool entered=igInputText("##notice_deny_reason",deny_reason,sizeof(deny_reason),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
        bool has=deny_reason[strspn(deny_reason," ")]!=0;igBeginDisabled(!has);
        if((colored_action(LocalizeLabel("TEXT_DENY_05A2D733"),false)||entered)&&has&&run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=deny_for,.text=deny_reason})){deny_reason[0]=0;igCloseCurrentPopup();}
        igEndDisabled();igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
        igEndPopup();}
      previous=true;
    }
    if(!n.read) {
      if(previous)igSameLine(0,-1);
      // Mark read: a round button holding a blue check mark.
      // Smaller than the buttons beside it, and centred on their height.
      float row=igGetFrameHeight(),side=roundf(row*.72f);ImVec2 at;igGetCursorScreenPos(&at);
      if(igInvisibleButton("##mark_read",(ImVec2){side,row},0))run((social_command){.action=SOCIAL_MARK_READ,.item_id=n.id});
      bool hot=igIsItemHovered(0),held=igIsItemActive();if(hot)igSetTooltip("%s",LocalizeText("TEXT_MARK_READ_B49C9B6C"));
      ImDrawList* mark_draw=igGetWindowDrawList();ImVec2 middle={at.x+side*.5f,at.y+row*.5f};const ImU32 blue=n.denied?accent:0xfffa9642;
      ImDrawList_AddCircleFilled(mark_draw,middle,side*.5f-1,n.denied?(held?0xff30305a:hot?0xff2a2a4a:0xff1e1e2e):held?0xff5a4630:hot?0xff4a3a2a:0xff2e261e,32);ImDrawList_AddCircle(mark_draw,middle,side*.5f-1,blue,32,1.5f);
      igPushFont(igGetFont(),igGetFontSize()*.52f);ImVec2 check;igCalcTextSize(&check,"\uea10",NULL,false,-1);
      ImDrawList_AddText_Vec2(mark_draw,(ImVec2){middle.x-check.x*.5f,middle.y-check.y*.5f},blue,"\uea10",NULL);igPopFont();
    }
  }
  if(!n.read){ImVec2 min,size;igGetWindowPos(&min);igGetWindowSize(&size);ImDrawList_AddRectFilled(igGetWindowDrawList(),min,(ImVec2){min.x+3,min.y+size.y},accent,0,0);}
  igEndChild();igPopStyleVar(1);igPopStyleColor(1);igPopID();
}
#include "likes_ui.inc"
#include "sessions_ui.inc"
static void notice_list(int category) {
  const social_snapshot* d=social_service_get(&service);bool any=false;char previous_day[24]="";
  ui_social_begin_child("notification_items",(ImVec2){0,0},0,0);
  // What the admins sent comes first, whatever its age: it may hold rewards to claim.
  announcement_reward_below=-1;if(category==0)any=announcements_mine(d);
  for(size_t i=d->notice_count;i>0;i--) {
    social_notification n=d->notices[i-1];
    if(n.recipient_id!=d->self_id || !notice_matches(n.type,category))continue;
    any=true;day_separator(n.created_at,previous_day);notice_card(d,n);
  }
  reward_scroll_hint(announcement_reward_below);
  if(!any){igDummy((ImVec2){0,24});centered_heading(LocalizeText("TEXT_NO_NOTIFICATIONS_IN_THIS_CATEGORY_B4B8A423"),(ImVec4){.65f,.7f,.75f,1});}
  igEndChild();
}
static void draw_notices(void) {
  if(notices_open&&tour_part_done("sub_notifications"))notices_open=false;
  if(!notices_open)return;const social_snapshot* d=social_service_get(&service);
  igSetNextWindowSize((ImVec2){640,560},ImGuiCond_FirstUseEver);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
  bool visible=begin_auxiliary(LocalizeLabel("TEXT_NOTIFICATIONS_78801183"),&notices_open);
  igPopStyleVar(1);
  if(visible) {
    tour_offer_sub("sub_notifications",notifications_tour,TOUR_COUNT(notifications_tour),false,true);tour_target_window("notifications.window");
    static int selected;
    // A notification about likes leads to the list of them.
    if(notice_likes_requested){notice_likes_requested=false;selected=8;likes_open();}
    const char* names[]={LocalizeText("TEXT_ALL_A52ACE42"),LocalizeText("TEXT_FRIEND_REQUESTS_460E6EDE"),LocalizeText("TEXT_MESSAGES_04D7B483"),LocalizeText("TEXT_TEAM_APPLICATIONS_205C8316"),LocalizeText("TEXT_INVITATIONS_14210E69"),LocalizeText("TEXT_TEAM_UPDATES_9C14988B"),LocalizeText("TEXT_MODERATION_126D4415"),LocalizeText("TEXT_RANKING_2EF9D509"),LocalizeText("TEXT_LIKES_TAB")};
    int unread[9]={0};
    for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].recipient_id==d->self_id&&!d->notices[i].read)for(int category=0;category<8;category++)if(notice_matches(d->notices[i].type,category))unread[category]++;
    unread[0]+=announcements_waiting(d);
    // Heading: how many are unread on the left, Mark all read on the right.
    char summary[96];if(unread[0])snprintf(summary,sizeof(summary),LocalizeText("TEXT_NOTIFICATIONS_UNREAD"),unread[0]);else snprintf(summary,sizeof(summary),"%s",LocalizeText("TEXT_NOTIFICATIONS_ALL_READ"));
    igAlignTextToFramePadding();igTextColored(unread[0]?(ImVec4){.45f,.72f,1,1}:(ImVec4){.65f,.7f,.75f,1},"%s",summary);
    float mark_width=action_width(LocalizeText("TEXT_MARK_ALL_READ_3BC62A9E"))+16;igSameLine(0,-1);ImVec2 room;igGetContentRegionAvail(&room);if(room.x>mark_width)igSetCursorPosX(igGetCursorPosX()+room.x-mark_width);
    igBeginDisabled(!unread[0]);if(igButton(LocalizeLabel("TEXT_MARK_ALL_READ_3BC62A9E"),(ImVec2){mark_width,0}))run((social_command){.action=SOCIAL_MARK_READ});igEndDisabled();
    // Categories as chips that wrap onto further lines; each shows its unread count.
    igDummy((ImVec2){0,2});igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){6,6});igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,12);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){12,4});
    float right=igGetCursorPosX();igGetContentRegionAvail(&room);right+=room.x;bool first=true;
    for(int category=0;category<9;category++) {if(category==2)continue;
      char label[120];if(unread[category])snprintf(label,sizeof(label),"%s (%d)###notice_category_%d",names[category],unread[category],category);else snprintf(label,sizeof(label),"%s###notice_category_%d",names[category],category);
      char shown[110];if(unread[category])snprintf(shown,sizeof(shown),"%s (%d)",names[category],unread[category]);else snprintf(shown,sizeof(shown),"%s",names[category]);
      float width=action_width(shown);if(!first){igSameLine(0,-1);if(igGetCursorPosX()+width>right)igNewLine();}first=false;
      bool active=selected==category;
      igPushStyleColor_Vec4(ImGuiCol_Button,active?(ImVec4){.16f,.38f,.66f,1}:(ImVec4){.16f,.19f,.23f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,active?(ImVec4){.20f,.46f,.78f,1}:(ImVec4){.22f,.27f,.33f,1});igPushStyleColor_Vec4(ImGuiCol_Text,active||unread[category]?(ImVec4){1,1,1,1}:(ImVec4){.72f,.75f,.79f,1});
      // The Likes are fetched when their chip is clicked, not before.
      if(igButton(label,(ImVec2){0,0})){selected=category;if(category==8)likes_open();}if(category==0){
        notification_gift_badge();
        if(selected!=0&&announcement_translation_new(d)){
          ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
          ui_settings_new_bubble_for(lo.x,hi.y-8,14,"ANNOUNCEMENT_TRANSLATE");
        }
      }
      igPopStyleColor(3);
    }
    igPopStyleVar(3);igDummy((ImVec2){0,2});igSeparator();igDummy((ImVec2){0,2});
    igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){8,8});igPushID_Int(selected);if(selected==8)likes_list(d);else notice_list(selected);igPopID();igPopStyleVar(1);
  } igEnd();
}
static int skin_sort=0;
static time_t skin_sort_now;
static bool skin_submit_open;
static int unread_rankings(const social_snapshot* d){int n=0;for(size_t i=0;i<d->notice_count;i++){const social_notification* notice=&d->notices[i];if(notice->read||notice->recipient_id!=d->self_id)continue;bool visible=false;if(notice->type==14){for(size_t j=0;j<d->milestone_count;j++)if(d->milestones[j].id==notice->related_id)visible=true;}else if(notice->type==20){for(size_t j=0;j<d->achievement_activity_count;j++)if(d->achievement_activity[j].id==notice->related_id&&time(NULL)-d->achievement_activity[j].unlocked<RANKING_ACHIEVEMENT_SECONDS)visible=true;}if(visible)n++;}return n;}
static bool skin_before(const social_skin* a,const social_skin* b) {
  if(skin_sort==3){int name=strcmp(a->name,b->name);if(name)return name<0;}
  else if(skin_sort==2){if(a->created_at!=b->created_at)return a->created_at>b->created_at;}
  else {
    double x=a->popularity,y=b->popularity;
    if(skin_sort==0){if(x>0)x/=1+fmax(0,difftime(skin_sort_now,(time_t)a->created_at))/86400.;if(y>0)y/=1+fmax(0,difftime(skin_sort_now,(time_t)b->created_at))/86400.;}
    if(x!=y)return x>y;
  }
  if(a->created_at!=b->created_at)return a->created_at>b->created_at;
  return a->id>b->id;
}
static int preview_decode(const game_data* data,const char* code,int* colors,int limit) {
  int count=0;
  for(const char* c=code;*c && count<limit;c++) {
    for(int i=0;i<NUM_COLOR_GROUPS;i++)if(data->ntl_cg_map[i]==*c) {colors[count++]=i;break;}
  }
  return count;
}
static int preview_nodes(const game_data* data,const char* code,int colors[20]){return preview_decode(data,code,colors,20);}
void ui_social_skin_preview(tenv* env, const char* code, int default_skin);
void ui_social_skin_preview_repeat(tenv* env, const char* code, int default_skin, int repeat) {
  int previous=preview_repeat;preview_repeat=repeat;ui_social_skin_preview(env,code,default_skin);preview_repeat=previous;
}
static int preview_accessory=NO_ACCESSORY;
// A tag the next preview wears (NULL none), as its author set it to hang.
static const uint32_t* preview_tag;static float preview_tag_rotation,preview_tag_scale=1,preview_tag_distance;static unsigned preview_tag_rope=0xdbe673;
void ui_social_skin_preview_accessory(tenv* env,const char* code,int default_skin,int accessory,int repeat){int previous=preview_accessory;preview_accessory=accessory;ui_social_skin_preview_repeat(env,code,default_skin,repeat);preview_accessory=previous;}
void ui_social_skin_preview(tenv* env,const char* code,int default_skin){
 ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float diameter=30*preview_scale,height=diameter+4;
 int parts=preview_dynamic?80:20*preview_repeat;if(parts>MAX_SKIN_CODE_LEN)parts=MAX_SKIN_CODE_LEN;
 float width=fminf(room.x,diameter+8*preview_scale*(parts-1));
 skin_preview_spec spec={.code=code,.default_skin=default_skin,.accessory=preview_accessory,.parts=parts,.placeholders=preview_dynamic,.follow_eyes=env->usr->usrs.preview_eyes,.social=true,.tag=preview_tag,.tag_rotation=preview_tag_rotation,.tag_scale=preview_tag_scale,.tag_distance=preview_tag_distance,.rope=preview_tag_rope};
 if(preview_tag)height=diameter*(1.5f*preview_tag_scale+.32f)+6;
 skin_preview_draw(env,skin_preview_texture(env,&preview_atlas),igGetWindowDrawList(),at,width,height,diameter*.82f,&spec);igDummy((ImVec2){width,height});
}
const uint32_t* ui_social_preview_tag(float* rotation,float* scale,float* distance,unsigned* rope){
 const social_snapshot* d=social_service_get(&service);const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;const social_snake_tag* tag=me?social_get_tag(d,me->tag):NULL;
 if(tag&&(!tag->has_picture||tag->deleted))tag=NULL;
 *rotation=tag?tag->rotation:0;*scale=tag?tag->scale/100.f:NTL_TAG_SCALE/100.f;*distance=tag?tag->distance/10.f:SOCIAL_TAG_DISTANCE/10.f;if(rope)*rope=0xdbe673;
 if(tag&&tag->has_picture&&!tag->deleted)return tag->picture;
 return ui_ntl_tag_pixels(ui_ntl_tag_worn(),rope);
}
// The width the vote buttons are given (0: as wide as their text), for the two stacked beside a skin.
static float skin_vote_width;
static bool skin_vote_button(const char* label,bool like,bool selected) {
  igPushStyleColor_Vec4(ImGuiCol_Text,like?(ImVec4){.4f,1,.5f,1}:(ImVec4){1,.4f,.4f,1});
  igPushStyleColor_Vec4(ImGuiCol_Button,like?(ImVec4){.08f,selected?.42f:.24f,.12f,1}:(ImVec4){selected?.5f:.28f,.08f,.08f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,like?(ImVec4){.12f,.48f,.2f,1}:(ImVec4){.55f,.15f,.15f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive,like?(ImVec4){.1f,.58f,.18f,1}:(ImVec4){.65f,.12f,.12f,1});
  bool clicked=igButton(label,(ImVec2){skin_vote_width,0});igPopStyleColor(4);return clicked;
}
// The picture and look of a repository skin's tag: its public custom tag (while still public) or its NTL MOD tag.
static const uint32_t* skin_tag_picture(social_id tag,int ntl,float* rotation,float* scale,float* distance,unsigned* rope){
  const social_snapshot* d=social_service_get(&service);*rotation=0;*scale=NTL_TAG_SCALE/100.f;*distance=SOCIAL_TAG_DISTANCE/10.f;*rope=0xdbe673;
  if(tag){const social_snake_tag* t=social_get_tag(d,tag);if(!t||!t->has_picture||t->deleted||t->private_tag||t->pending)return NULL;*rotation=t->rotation;*scale=t->scale/100.f;*distance=t->distance/10.f;return t->picture;}
  return ntl>=0?ui_ntl_tag_pixels(ntl,rope):NULL;
}
void ui_social_skin_preview_cosmetics(tenv* env,const char* code,int accessory,social_id tag,int ntl_tag,int repeat){
  const uint32_t* previous=preview_tag;float r=preview_tag_rotation,s=preview_tag_scale,dist=preview_tag_distance;unsigned rope=preview_tag_rope;
  preview_tag=skin_tag_picture(tag,ntl_tag,&preview_tag_rotation,&preview_tag_scale,&preview_tag_distance,&preview_tag_rope);
  ui_social_skin_preview_accessory(env,code,-1,accessory>=0&&accessory<NUM_ACCESSORIES?accessory:NO_ACCESSORY,repeat);
  preview_tag=previous;preview_tag_rotation=r;preview_tag_scale=s;preview_tag_distance=dist;preview_tag_rope=rope;
}
// Load In Editor: the skin, and the cosmetics saved with it (its accessory; its tag, added to the list and worn).
// Counts the player as one of its users.
static void load_repository_skin(tenv* env,const social_skin* skin) {
  user_settings* usrs=&env->usr->usrs;const social_snapshot* d=social_service_get(&service);
  snprintf(usrs->skin_code,sizeof(usrs->skin_code),"%s",skin->code);
  usrs->custom_skin=true;env->usr->gdata.curr_screen=SKIN_EDITOR;
  if(skin->accessory>=0&&skin->accessory<NUM_ACCESSORIES)usrs->accessory=(uint8_t)skin->accessory;
  const social_snake_tag* tag=skin->tag?social_get_tag(d,skin->tag):NULL;
  if(tag&&!tag->deleted&&!tag->private_tag&&!tag->pending){
    if(!tag->held&&tag->creator_id!=d->self_id)run((social_command){.action=SOCIAL_ADD_TAG,.item_id=tag->id});
    run((social_command){.action=SOCIAL_WEAR_TAG,.item_id=tag->id});ntl_tag_wear(-1);
  } else if(skin->ntl_tag>=0&&ntl_tags_unlocked()&&ui_ntl_tag_pixels(skin->ntl_tag,NULL)){
    const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;if(me&&me->tag)run((social_command){.action=SOCIAL_WEAR_TAG});
    ntl_tag_wear(skin->ntl_tag);
  }
  save_user_settings(usrs);
  if(d->available&&skin->creator_id!=d->self_id)run((social_command){.action=SOCIAL_SKIN_USE,.item_id=skin->id,.value=1});
  show_toast(LocalizeText("TEXT_SKIN_LOADED_6D99778B"),false);
}
static void copy_repository_skin(const social_skin* skin){
  igSetClipboardText(skin->code);show_toast(LocalizeText("TEXT_SKIN_CODE_COPIED"),false);
  const social_snapshot* d=social_service_get(&service);
  if(d->available&&skin->creator_id!=d->self_id)run((social_command){.action=SOCIAL_SKIN_USE,.item_id=skin->id,.value=2});
}
// "12 people use this skin", and what it comes with, on one dim line.
static void repository_skin_extras(const social_skin* skin){
  char line[160]="";
  if(skin->users>0)snprintf(line,sizeof(line),LocalizeText(skin->users==1?"TEXT_SKIN_USERS_ONE":"TEXT_SKIN_USERS"),skin->users);
  if(skin->accessory>=0){size_t n=strlen(line);snprintf(line+n,sizeof(line)-n,"%s%s",n?"  ·  ":"",LocalizeText("TEXT_SKIN_WITH_ACCESSORY"));}
  if(skin->tag||skin->ntl_tag>=0){size_t n=strlen(line);snprintf(line+n,sizeof(line)-n,"%s%s",n?"  ·  ":"",LocalizeText("TEXT_SKIN_WITH_TAG"));}
  if(line[0])igTextDisabled("%s",line);
}
// The skin of the game being played, noted once it is played on a server; reported (and forgotten) when the
// game is over. Kept in a file meanwhile, so a game the player quits the client in is reported at the next start.
#define SKIN_PLAYED_FILE "app/res/user/skin_played.txt"
static char skin_played[MAX_SKIN_CODE_LEN+1];static bool skin_played_loaded;
static void skin_played_load(void){if(skin_played_loaded)return;skin_played_loaded=true;FILE* f=fopen(SKIN_PLAYED_FILE,"r");if(f){if(!fgets(skin_played,sizeof(skin_played),f))skin_played[0]=0;skin_played[strcspn(skin_played,"\r\n")]=0;fclose(f);}}
void ui_social_skin_in_game(tenv* env){
  skin_played_load();const user_settings* usrs=&env->usr->usrs;const game_data* g=&env->usr->gdata;
  if(!usrs->custom_skin||!usrs->skin_code[0]||g->data.dead||g->data.snake_id<=0||!strcmp(skin_played,usrs->skin_code))return;
  snprintf(skin_played,sizeof(skin_played),"%s",usrs->skin_code);
  FILE* f=fopen(SKIN_PLAYED_FILE,"w");if(f){fprintf(f,"%s\n",skin_played);fclose(f);}
}
void ui_social_skin_game_over(void){
  skin_played_load();if(!skin_played[0])return;
  const social_snapshot* d=social_service_get(&service);bool known=false;
  // Only a repository skin's code is worth a request.
  for(size_t i=0;i<d->skin_count;i++)if(!strcmp(d->skins[i].code,skin_played))known=true;
  // Slim snapshots leave the skins out until the repository is opened: the server matches the code itself.
  if(!d->skin_count&&d->skin_total)known=true;
  if(!d->available||(known&&!run((social_command){.action=SOCIAL_SKIN_USE,.value=3,.code=skin_played})))return;
  skin_played[0]=0;remove(SKIN_PLAYED_FILE);
}
static ImVec4 skin_score_color(double score,int likes) {
  return score<0?(ImVec4){1,.3f,.3f,1}:likes>50?(ImVec4){.3f,1,.4f,1}:(ImVec4){1,.85f,.3f,1};
}
static void draw_swords(ImVec2 min,ImVec2 max);
#include "death_replay_ui.inc"
#include "social_advanced.inc"
#include "skin_repository_modern.inc"
#include "config_diff.inc"
#include "config_repo_ui.inc"
static void social_skin_repository_content(tenv* env) {
  tour_offer_sub("sub_skin_repo",skin_repo_tour,TOUR_COUNT(skin_repo_tour),false,true);
  social_service_want(&service,SOCIAL_WANT_SKINS);
  static bool classic,layout_loaded;if(!layout_loaded){layout_loaded=true;FILE* f=fopen("app/res/user/skin_repository_layout.txt","r");int value=0;if(f){fscanf(f,"%d",&value);fclose(f);}classic=value!=0;}
  ImFont* font=env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];
  if(font)igPushFont(font,font->LegacySize);
  const social_snapshot* d=social_service_get(&service);
  ImVec2 available;igGetContentRegionAvail(&available);
  // The left arrow of the icon font, and some extra width so the button is easy to hit.
  char back_label[96],back_text[80];snprintf(back_text,sizeof(back_text),"\uea38  %s",LocalizeText("TEXT_BACK_76900F1B"));snprintf(back_label,sizeof(back_label),"%s###repository_back",back_text);
  bool back=igButton(back_label,(ImVec2){action_width(back_text)+32,0});igSameLine(0,12);igAlignTextToFramePadding();
  igText("%s",LocalizeText("TEXT_SKIN_REPOSITORY_6B109EF9"));
  igSameLine(0,20);if(igButton(LocalizeLabel(classic?"TEXT_REPOSITORY_MODERN":"TEXT_REPOSITORY_CLASSIC"),(ImVec2){0,0})){classic=!classic;FILE* f=fopen("app/res/user/skin_repository_layout.txt","w");if(f){fprintf(f,"%d\n",classic?1:0);fclose(f);}}
  {const social_profile* admin=social_get_profile(d,d->self_id);
    if(admin&&admin->community_role>=2&&!account_suspended(admin)&&!strcmp(admin->accepted_policy,d->policy_version)){igSameLine(0,0);ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(LocalizeText("TEXT_ACTIVE_SUBMISSIONS_938EFCFC"))+(pending_skins(d)?igGetFontSize()*7:0);if(room.x>width)igSetCursorPosX(igGetCursorPosX()+room.x-width);if(application_button(LocalizeText("TEXT_ACTIVE_SUBMISSIONS_938EFCFC"),pending_skins(d)))raise_window(&review_open);}}
  // Escape goes back too, unless a popup or a text field has the keyboard.
  if(!ui_social_game_keyboard_captured()&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))back=true;
  if(back||tour_part_done("sub_skin_repo"))env->usr->gdata.curr_screen=repository_return;
  igTextDisabled("%s",LocalizeText("TEXT_BROWSE_COMMUNITY_SKINS_PREVIEW_THEM_AND_LOAD_ONE_IN_TH_DE01EA9E"));
  const social_profile* account=social_get_profile(d,d->self_id);
  if(account_suspended(account)){draw_suspension(d,account);if(font)igPopFont();return;}
  if(account&&strcmp(account->accepted_policy,d->policy_version)){draw_account_setup();if(font)igPopFont();return;}
  igSeparator();igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child("skin_sort_toolbar",(ImVec2){0,igGetFrameHeightWithSpacing()*2+12},ImGuiChildFlags_Borders,0);
  const char* sorts[]={"TEXT_SKIN_SORT_TRENDING","TEXT_SKIN_SORT_TOP","TEXT_SKIN_SORT_NEWEST","TEXT_NAME_DCD1D522"};
  {ImVec2 room;igGetContentRegionAvail(&room);float total=igGetStyle()->ItemSpacing.x*3;for(int i=0;i<4;i++)total+=action_width(LocalizeText(sorts[i]));igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-total)*.5f));
   for(int i=0;i<4;i++){if(i)igSameLine(0,-1);bool selected=skin_sort==i;if(selected)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_Button]);if(igButton(LocalizeLabel(sorts[i]),(ImVec2){0,0}))skin_sort=i;if(selected)igPopStyleColor(1);if(i==0&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SKIN_TRENDING_HINT"));}}
  igCheckbox(LocalizeLabel("TEXT_MY_SKINS_ONLY_A4F8FD70"),&skin_mine_only);igSameLine(0,12);igSetNextItemWidth(-1);igInputTextWithHint("##skin_search",LocalizeText("TEXT_SKIN_SEARCH_HINT"),skin_search,sizeof(skin_search),0,NULL,NULL);
  igEndChild();tour_target("repo.toolbar");igPopStyleColor(1);igTextDisabled("%s",d->status);
    social_skin entries[SOCIAL_SKINS*2];size_t entry_count=0;
    for(size_t i=0;i<d->skin_count;i++){if(skin_mine_only&&d->skins[i].creator_id!=d->self_id)continue;
      if(skin_search[0]&&!contains_case_insensitive(d->skins[i].name,skin_search)&&!contains_case_insensitive(name_of(d,d->skins[i].creator_id),skin_search))continue;
      entries[entry_count++]=d->skins[i];}
    for(size_t i=0;i<d->submission_count;i++){const social_submission* sub=&d->submissions[i];if(sub->creator!=d->self_id||sub->status)continue;social_skin pending={.id=sub->id,.creator_id=sub->creator,.created_at=sub->created,.accessory=sub->accessory,.tag=sub->tag,.ntl_tag=sub->ntl_tag};snprintf(pending.name,sizeof(pending.name),"%s",sub->name);snprintf(pending.code,sizeof(pending.code),"%s",sub->code);entries[entry_count++]=pending;}
    skin_sort_now=time(NULL);
    size_t order[SOCIAL_SKINS*2];for(size_t i=0;i<entry_count;i++){order[i]=i;size_t j=i;while(j>0 && skin_before(&entries[order[j]],&entries[order[j-1]])){size_t tmp=order[j];order[j]=order[j-1];order[j-1]=tmp;j--;}}
    igSameLine(0,12);igTextDisabled(LocalizeText("TEXT_SKIN_COUNT"),(int)entry_count);
    igGetContentRegionAvail(&available);
    // The submission form stays folded away until wanted, leaving the list the room.
    bool submit_shown=skin_submit_open||skin_required;
    float preview_height=68+2*igGetStyle()->WindowPadding.y+igGetStyle()->ScrollbarSize;
    float footer=submit_shown?preview_height+igGetFrameHeightWithSpacing()*4+igGetStyle()->ItemSpacing.y*3+(self_verified(d)?0:igGetTextLineHeightWithSpacing()):igGetFrameHeightWithSpacing()+igGetStyle()->ItemSpacing.y;
    float list_height=available.y-footer;if(list_height<60)list_height=60;
    ui_social_begin_child("skin_list",(ImVec2){0,list_height},ImGuiChildFlags_Borders,0);
    igBeginDisabled(!d->available);
    if(!classic)modern_skin_repository(env,d,entries,order,entry_count);else{
    igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){10,8});
    if(igBeginTable("repository_cards",1,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH,(ImVec2){0,0},0)) {
    const social_profile* me=social_get_profile(d,d->self_id);bool admin=me&&me->community_role>=2;float spacing=igGetStyle()->ItemSpacing.x;
    for(size_t i=0;i<entry_count;i++) {
      social_skin skin=entries[order[i]];bool reviewing=false;for(size_t j=0;j<d->submission_count;j++)if(d->submissions[j].id==skin.id&&!d->submissions[j].status)reviewing=true;igPushID_Int((int)skin.id);
      igTableNextRow(0,0);igTableSetColumnIndex(0);ImVec2 row_top,room;igGetCursorScreenPos(&row_top);igGetContentRegionAvail(&room);float row_left=igGetCursorPosX();
      // Top line: name and creator on the left; score, votes and date on the right.
      const social_profile* creator=social_get_profile(d,skin.creator_id);
      igTextColored((ImVec4){.55f,.85f,1,1},LocalizeText("TEXT__89B514BE"),skin.name);igSameLine(0,-1);user_link(d,skin.creator_id,creator?name_of(d,creator->id):LocalizeText("TEXT_UNKNOWN_B764CDC0"));
      char stamp[32],score[48],votes[96];date_text(skin.created_at,stamp,sizeof(stamp));snprintf(score,sizeof(score),LocalizeText("TEXT_SCORE_CA2D40FC"),skin.popularity);snprintf(votes,sizeof(votes),LocalizeText("TEXT_LIKES_DISLIKES_889F222F"),skin.upvotes,skin.downvotes);
      {ImVec2 a,b,c;igCalcTextSize(&a,score,NULL,false,-1);igCalcTextSize(&b,votes,NULL,false,-1);igCalcTextSize(&c,stamp,NULL,false,-1);float right=row_left+room.x-(a.x+b.x+c.x+spacing*3);
        igSameLine(0,-1);if(right>igGetCursorPosX())igSetCursorPosX(right);
        igTextColored(skin_score_color(skin.popularity,skin.upvotes),"%s",score);igSameLine(0,-1);igTextDisabled("%s",votes);igSameLine(0,spacing*2);igTextDisabled("%s",stamp);}
      // The preview in the middle of the card, the code centred under it (in full as a tooltip).
      {float width=fminf(room.x,30+8*79.f);igSetCursorPosX(row_left+(room.x-width)*.5f);ui_social_skin_preview_cosmetics(env,skin.code,skin.accessory,skin.tag,skin.ntl_tag,4);}
      {ImVec2 size;char probe[160]="";if(skin.users>0)snprintf(probe,sizeof(probe),LocalizeText(skin.users==1?"TEXT_SKIN_USERS_ONE":"TEXT_SKIN_USERS"),skin.users);igCalcTextSize(&size,probe,NULL,false,-1);if(skin.users>0||skin.accessory>=0||skin.tag||skin.ntl_tag>=0){igSetCursorPosX(row_left+fmaxf(0,(room.x-size.x)*.5f));repository_skin_extras(&skin);}}
      {ImVec2 size,at;igCalcTextSize(&size,skin.code,NULL,false,-1);float width=fminf(size.x,room.x),font_size=igGetFontSize();igSetCursorPosX(row_left+(room.x-width)*.5f);igGetCursorScreenPos(&at);
        igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.62f,.66f,.74f,1});igRenderTextEllipsis(igGetWindowDrawList(),at,(ImVec2){at.x+width,at.y+font_size},at.x+width,skin.code,NULL,NULL);igPopStyleColor(1);
        igDummy((ImVec2){width,font_size});if(igIsItemHovered(0))igSetTooltip("%s",skin.code);}
      if(reviewing){const char* notice=LocalizeText("TEXT_SKIN_IS_BEING_REVIEWED_YOU_WILL_BE_NOTIFIED_ONCE_A_DEC_3F6B65F5");ImVec2 size;igCalcTextSize(&size,notice,NULL,false,-1);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.6f,.2f,1});if(size.x<room.x){igSetCursorPosX(row_left+(room.x-size.x)*.5f);igTextUnformatted(notice,NULL);}else igTextWrapped("%s",notice);igPopStyleColor(1);}
      // One centred row of actions; Like and Dislike stand apart, one above the other at the entry's right.
      const char* like=skin.my_vote==1?LocalizeText("TEXT_LIKED_33CC9FDE"):LocalizeText("TEXT_LIKE_64F915CB");const char* dislike=skin.my_vote==-1?LocalizeText("TEXT_DISLIKED_FDAAB0A7"):LocalizeText("TEXT_DISLIKE_119CEC41");
      bool removable=!reviewing&&(skin.creator_id==d->self_id||admin);const char* remove=admin?LocalizeLabel("TEXT_ADMIN_DELETE_SKIN_2126FCD3"):LocalizeLabel("TEXT_DELETE_SKIN_F264147B");
      float actions=action_width(LocalizeText("TEXT_LOAD_IN_EDITOR_DE189164"))+action_width(LocalizeText("TEXT_COPY_MESSAGE"))+action_width(LocalizeText("TEXT_REPO_SHARE"))+spacing*2+(removable?action_width(admin?LocalizeText("TEXT_ADMIN_DELETE_SKIN_2126FCD3"):LocalizeText("TEXT_DELETE_SKIN_F264147B"))+spacing:0);
      if(actions<room.x)igSetCursorPosX(row_left+(room.x-actions)*.5f);
      if(igButton(LocalizeLabel("TEXT_LOAD_IN_EDITOR_DE189164"),(ImVec2){0,0}))load_repository_skin(env,&skin);
      igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_COPY_MESSAGE"),(ImVec2){0,0}))copy_repository_skin(&skin);
      igSameLine(0,-1);igBeginDisabled(reviewing||!d->available);if(igButton(LocalizeLabel("TEXT_REPO_SHARE"),(ImVec2){0,0})){repo_share_skin=skin.id;repo_share_open=true;}igEndDisabled();
      if(removable){igSameLine(0,-1);if(admin){igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.1f,.08f,0,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.85f,.65f,.12f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){1,.82f,.25f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.7f,.5f,.08f,1});}if(igButton(remove,(ImVec2){0,0}))delete_skin_id=skin.id;if(admin)igPopStyleColor(4);}
      // Like above Dislike, the same width, in the middle of the entry's height at its right edge.
      {ImVec2 after;igGetCursorScreenPos(&after);float frame=igGetFrameHeight(),gap=4,pair=frame*2+gap;
        skin_vote_width=fmaxf(action_width(like),action_width(dislike))+8;
        float x=row_top.x+room.x-skin_vote_width,y=row_top.y+fmaxf(igGetTextLineHeightWithSpacing(),(after.y-igGetStyle()->ItemSpacing.y-row_top.y-pair)*.5f);
        igBeginDisabled(reviewing||!self_verified(d));
        igSetCursorScreenPos((ImVec2){x,y});if(skin_vote_button(like,true,skin.my_vote==1))run((social_command){.action=SOCIAL_VOTE_SKIN,.item_id=skin.id,.value=skin.my_vote==1?0:1});
        igSetCursorScreenPos((ImVec2){x,y+frame+gap});if(skin_vote_button(dislike,false,skin.my_vote==-1))run((social_command){.action=SOCIAL_VOTE_SKIN,.item_id=skin.id,.value=skin.my_vote==-1?0:-1});
        igEndDisabled();skin_vote_width=0;
        // Back to where the entry ends (the two may reach a little below a short one).
        ImVec2 below;igGetCursorScreenPos(&below);igSetCursorScreenPos((ImVec2){after.x,fmaxf(after.y,below.y)});igDummy((ImVec2){0,0});}
      // The row under the pointer is lit as a whole.
      {ImVec2 row_bottom,mouse,list_min,list_size;igGetCursorScreenPos(&row_bottom);igGetMousePos(&mouse);igGetWindowPos(&list_min);igGetWindowSize(&list_size);
        if(igIsWindowHovered(ImGuiHoveredFlags_ChildWindows)&&mouse.y>=row_top.y-8&&mouse.y<row_bottom.y+8&&mouse.x>=list_min.x&&mouse.x<list_min.x+list_size.x)igTableSetBgColor(ImGuiTableBgTarget_RowBg1,0x24f58f4d,-1);}
      igPopID();
    }igEndTable();}
    igPopStyleVar(1);}
    if(!entry_count)centered_heading(LocalizeText("TEXT_NO_SKINS_AVAILABLE_818FA88E"),(ImVec4){.65f,.7f,.75f,1});
    igEndDisabled();igEndChild();
    igSetNextItemOpen(submit_shown,ImGuiCond_Always);skin_submit_open=igCollapsingHeader_TreeNodeFlags(LocalizeLabel("TEXT_SUBMIT_A_SKIN_9E9D7778"),0);
    if(submit_shown){
    if(!self_verified(d))verification_notice();igBeginDisabled(!d->available||!self_verified(d));
    ui_social_begin_child("submission_preview",(ImVec2){0,preview_height},0,ImGuiWindowFlags_HorizontalScrollbar);
    preview_scale=2;preview_dynamic=true;ui_social_skin_preview(env,skin_code,-1);preview_dynamic=false;preview_scale=1;igEndChild();
    igSetNextItemWidth(-100);
    igInputText(LocalizeLabel("TEXT_SKIN_NAME_3D5086F1"),skin_name,sizeof(skin_name),0,NULL,NULL);
    igSetNextItemWidth(-100);igInputText(LocalizeLabel("TEXT_SKIN_CODE_0FD91BA5"),skin_code,sizeof(skin_code),0,NULL,NULL);
    if(igButton(LocalizeLabel("TEXT_USE_CURRENT_SKIN_CODE_1CE79426"),(ImVec2){0,0}))snprintf(skin_code,sizeof(skin_code),"%s",env->usr->usrs.skin_code);
    igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_SAVED_SKINS_EFA6A41B"),(ImVec2){0,0}))igOpenPopup_Str(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),0);
    igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_SUBMIT_SKIN_06962D94"),(ImVec2){0,0}))ui_social_submit_skin(skin_name,skin_code,-1,0,-1);
    if(skin_required){bool missing_name=strspn(skin_name," \t\r\n")==strlen(skin_name),missing_code=!skin_code[0];if(missing_name||missing_code){igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.25f,.08f,.1f,1});ui_social_begin_child("skin_required_fields",(ImVec2){0,igGetFrameHeightWithSpacing()*(missing_name+missing_code)+10},ImGuiChildFlags_Borders,0);if(missing_name)igTextColored((ImVec4){1,.3f,.3f,1},LocalizeText("TEXT_SKIN_NAME_THIS_IS_A_REQUIRED_FIELD_286C7C76"));if(missing_code)igTextColored((ImVec4){1,.3f,.3f,1},LocalizeText("TEXT_SKIN_CODE_THIS_IS_A_REQUIRED_FIELD_342E55AA"));igEndChild();igPopStyleColor(1);}}
    igEndDisabled();
    }
  repo_share_popup(d);
  ui_skin_editor_saved_picker(env,skin_name,sizeof(skin_name),skin_code,sizeof(skin_code));draw_skin_review(env);draw_user_actions();draw_profile();draw_my_profile(env);appearance_leave_check();draw_rewards_center();draw_dashboard();draw_achievement_list();draw_achievement_detail();draw_vip_bonuses_popup();draw_vip_level_up();
  if(font)igPopFont();
}

void ui_social_skin_repository(tenv* env){ImGuiStyle saved=ui_social_theme_begin();ui_social_theme_background();social_skin_repository_content(env);ui_social_theme_end(saved);}

void ui_social_init(void){
  FILE* pref=fopen("app/res/user/social-highlight-friends.cfg","r");if(pref){int enabled=1;if(fscanf(pref,"%d",&enabled)==1)highlight_social_friends=enabled!=0;fclose(pref);}
  social_service_init(&service);
}
// The count is the server's. It used to be read once, here at the start, before the profile had arrived:
// every run then began at zero and reported that, which reset the deaths on the profile.
static void follow_deaths(const social_snapshot* d){
  const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;if(!me)return;
  if(deaths_owner!=me->id){deaths_owner=me->id;deaths=me->deaths;}
  else if(me->deaths>deaths)deaths=me->deaths;
}
// The lifetime numbers are the server's too. In the menus, this game folder's own copy (best score, best
// kills, total kills in the settings file) is made to match the signed-in account's, so a fresh folder or
// another computer shows the same numbers. Not during a game: the folder counts that game itself, and
// the server's count of it is still on its way.
static void follow_statistics(tenv* env,const social_snapshot* d){
  if(env->usr->gdata.conn!=DISCONNECTED)return;
  const social_profile* me=d->available?social_get_profile(d,d->self_id):NULL;if(!me)return;
  user_settings* usrs=&env->usr->usrs;
  if(usrs->top_score==me->best_score&&usrs->top_kills==me->best_kills&&usrs->total_kills==me->total_kills)return;
  usrs->top_score=me->best_score;usrs->top_kills=me->best_kills;usrs->total_kills=me->total_kills;
  save_user_settings(usrs);
}
// The player ranking's order: the column sorted by, and which way. Players whose statistics are private
// come last whatever the order, then the handle decides.
static const social_snapshot* ranking_data;static int ranking_column;static bool ranking_ascending;
static long long ranking_value(const social_profile* p,int column){
  return column==2?p->total_play_time:column==3?p->total_kills:column==4?p->deaths:column==5?p->score_50k:column==6?p->score_100k:column==7?p->score_300k:column==8?p->battledome_kills:p->battledome_deaths;
}
// Unclaimed accounts share the list (A5): an entry from RANKING_RESERVED on is ranking_data->reserved[entry-RANKING_RESERVED].
// They have no BattleDome numbers.
#define RANKING_RESERVED 1000000
static const social_reserved* ranking_reserved(int e){return e>=RANKING_RESERVED?&ranking_data->reserved[e-RANKING_RESERVED]:NULL;}
static long long ranking_entry_value(int e,int column){
  const social_reserved* r=ranking_reserved(e);if(!r)return ranking_value(&ranking_data->users[e],column);
  return column==2?r->play_time:column==3?r->kills:column==4?r->deaths:column==5?r->score_50k:column==6?r->score_100k:column==7?r->score_300k:0;
}
static bool ranking_entry_hidden(int e){return !ranking_reserved(e)&&!social_field_visible(&ranking_data->users[e],ranking_data->self_id,SOCIAL_HIDE_STATS);}
static const char* ranking_entry_key(int e){const social_reserved* r=ranking_reserved(e);return r?r->name:ranking_data->users[e].handle;}
static int ranking_compare(const void* a,const void* b){
  int x=*(const int*)a,y=*(const int*)b;
  bool hidden_x=ranking_entry_hidden(x),hidden_y=ranking_entry_hidden(y);
  if(hidden_x!=hidden_y)return hidden_x?1:-1;
  if(!hidden_x){long long vx=ranking_entry_value(x,ranking_column),vy=ranking_entry_value(y,ranking_column);if(vx!=vy)return ((vx<vy)==ranking_ascending)?-1:1;}
  int handles=strcmp(ranking_entry_key(x),ranking_entry_key(y));return handles?handles:x<y?-1:x>y;
}
void ui_social_player_ranking(tenv* env){
  const social_snapshot* d=social_service_get(&service);ImGuiStyle* style=igGetStyle();ImVec4 muted={.65f,.7f,.75f,1};
  if(!d->available||!social_get_profile(d,d->self_id)){igDummy((ImVec2){0,30});centered_heading(LocalizeText("TEXT_PLAYER_RANKING_SIGN_IN"),muted);return;}
  // All, and each region. It starts on the player's own region; choosing here changes nothing on the profile.
  static int region=-1;if(region<0){int own=region_of_self(d);region=own>0&&own<SOCIAL_REGIONS?own:0;}
  static int order[SOCIAL_USERS+SOCIAL_RESERVED];int count=0;
  for(size_t i=0;i<d->user_count&&count<SOCIAL_USERS;i++){const social_profile* p=&d->users[i];if(p->id==99999||(region&&p->region!=region))continue;order[count++]=(int)i;}
  int players=count;
  for(size_t i=0;i<d->reserved_count;i++){const social_reserved* r=&d->reserved[i];if(r->banned||(region&&r->region!=region))continue;order[count++]=RANKING_RESERVED+(int)i;}
  char counted[64];snprintf(counted,sizeof(counted),LocalizeText("TEXT_PLAYER_RANKING_COUNT"),players);
  // How many players, and the globe to choose the region by, centred as a pair.
  {ImVec2 size,room;igCalcTextSize(&size,counted,NULL,false,-1);igGetContentRegionAvail(&room);float total=size.x+style->ItemSpacing.x*4+ui_social_region_globe_width(region);
   igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-total)*.5f));igAlignTextToFramePadding();igTextColored(muted,"%s",counted);
   igSameLine(0,style->ItemSpacing.x*4);ui_social_region_globe("player_ranking_region",&region,NULL);}
  igSeparator();
  if(!count){igDummy((ImVec2){0,20});centered_heading(LocalizeText("TEXT_PLAYER_RANKING_EMPTY"),muted);return;}
  // 50k+, 100k+, 300k+: how many games reached that score.
  enum{RANKING_COLUMNS=10};
  static const char* const columns[RANKING_COLUMNS]={"#","TEXT_PLAYER_RANKING_PLAYER","TEXT_PLAYER_RANKING_PLAY_TIME","TEXT_PLAYER_RANKING_KILLS","TEXT_PLAYER_RANKING_DEATHS","TEXT_PLAYER_RANKING_50K","TEXT_PLAYER_RANKING_100K","TEXT_PLAYER_RANKING_300K","TEXT_PLAYER_RANKING_DOME_KILLS","TEXT_PLAYER_RANKING_DOME_DEATHS"};
  // Each column as wide as its widest text, the header's included (with room for the sort arrow): they share out
  // any room left over in that proportion, and when they do not all fit the list scrolls sideways rather than
  // cutting them short. Each can be dragged wider or narrower.
  float radius=igGetFontSize()*.9f,row_height=radius*2+4;
  float need[RANKING_COLUMNS],total=0;
  for(int c=0;c<RANKING_COLUMNS;c++){ImVec2 size;igCalcTextSize(&size,c?LocalizeText(columns[c]):columns[c],NULL,false,-1);need[c]=size.x+igGetFontSize()*1.2f;}
  need[0]=fmaxf(need[0],igGetFontSize()*2.2f+16);
  ranking_data=d;
  for(int i=0;i<count;i++){const social_reserved* r=ranking_reserved(order[i]);const social_profile* p=r?NULL:&d->users[order[i]];ImVec2 size;char text[80];
   igCalcTextSize(&size,r?r->name:p->name,NULL,false,-1);float person=size.x;snprintf(text,sizeof(text),"@%s",r?LocalizeText("TEXT_PLAYER_RANKING_UNCLAIMED"):p->handle);igCalcTextSize(&size,text,NULL,false,-1);person=fmaxf(person,size.x);
   need[1]=fmaxf(need[1],radius*2+8+person);
   for(int c=2;c<RANKING_COLUMNS;c++){if(c==2)duration(ranking_entry_value(order[i],2),text,sizeof(text));else snprintf(text,sizeof(text),"%lld",ranking_entry_value(order[i],c));igCalcTextSize(&size,text,NULL,false,-1);need[c]=fmaxf(need[c],size.x+4);}}
  for(int c=0;c<RANKING_COLUMNS;c++){need[c]+=style->CellPadding.x*2+2;total+=need[c];}
  ImVec2 table_room;igGetContentRegionAvail(&table_room);
  if(!igBeginTable("##player_ranking",RANKING_COLUMNS,ImGuiTableFlags_Sortable|ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_Resizable|ImGuiTableFlags_ScrollY|ImGuiTableFlags_ScrollX|ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},fmaxf(table_room.x-style->ScrollbarSize,total)))return;
  igTableSetupScrollFreeze(1,1);
  for(int c=0;c<RANKING_COLUMNS;c++){char label[96];snprintf(label,sizeof(label),"%s###ranking_column_%d",c?LocalizeText(columns[c]):columns[c],c);
   igTableSetupColumn(label,c==0?ImGuiTableColumnFlags_NoSort|ImGuiTableColumnFlags_WidthFixed|ImGuiTableColumnFlags_NoResize:c==1?ImGuiTableColumnFlags_NoSort:c==3?ImGuiTableColumnFlags_DefaultSort|ImGuiTableColumnFlags_PreferSortDescending:ImGuiTableColumnFlags_PreferSortDescending,need[c],0);}
  igTableHeadersRow();
  // Click a column's name to sort by it, again for the other way round. Kills first, the most on top.
  ranking_column=3;ranking_ascending=false;
  {ImGuiTableSortSpecs* specs=igTableGetSortSpecs();if(specs&&specs->SpecsCount>0&&specs->Specs[0].ColumnIndex>=2){ranking_column=specs->Specs[0].ColumnIndex;ranking_ascending=specs->Specs[0].SortDirection==ImGuiSortDirection_Ascending;}}
  ranking_data=d;qsort(order,(size_t)count,sizeof(order[0]),ranking_compare);
  for(int i=0;i<count;i++){
   const social_reserved* unclaimed=ranking_reserved(order[i]);
   if(unclaimed){
    // An unclaimed account: a grey "?" for the picture, its name opens what Top Scores shows of it.
    igTableNextRow(0,row_height);int tier=i<3?i:-1,medal_tier=place_tier(tier<0?3:tier);ImVec4 medal_tint={1,1,1,1};if(tier>=0){medal_tint=achievement_tier_color(medal_tier);ranking_row_strip(tier,medal_tier,row_height);}else igTableSetColumnIndex(0);
    place_mark(i,row_height,false);igTableSetColumnIndex(1);
    {ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();ImVec2 centre={at.x+radius,at.y+row_height*.5f};
     ImDrawList_AddCircleFilled(draw,centre,radius,0xff5a5550,24);ImVec2 q;igCalcTextSize(&q,"?",NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){centre.x-q.x*.5f,centre.y-q.y*.5f},0xffe0e0e0,"?",NULL);
     float text_x=at.x+radius*2+8,line=igGetTextLineHeight();ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+row_height*.5f-line},0xffd8d8d8,unclaimed->name,NULL);
     ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+row_height*.5f},0xff4fb8ff,LocalizeText("TEXT_PLAYER_RANKING_UNCLAIMED"),NULL);
     ImVec2 name_size;igCalcTextSize(&name_size,unclaimed->name,NULL,false,-1);igPushID_Int(RANKING_RESERVED+(int)unclaimed->id);
     bool clicked=igInvisibleButton("##ranking_unclaimed",(ImVec2){radius*2+8+name_size.x,row_height},0);igPopID();
     if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_PLAYER_RANKING_UNCLAIMED_TIP"));}
     if(clicked){memset(&unclaimed_entry,0,sizeof(unclaimed_entry));unclaimed_entry.reserved=(unsigned)unclaimed->id;snprintf(unclaimed_entry.name,sizeof(unclaimed_entry.name),"%s",unclaimed->name);snprintf(unclaimed_entry.reserved_name,sizeof(unclaimed_entry.reserved_name),"%s",unclaimed->name);unclaimed_requested=true;}}
    for(int c=2;c<RANKING_COLUMNS;c++){igTableSetColumnIndex(c);igSetCursorPosY(igGetCursorPosY()+(row_height-igGetTextLineHeight())*.5f);
     if(c>=8){igTextDisabled("-");continue;}
     char value[48];if(c==2)duration(ranking_entry_value(order[i],2),value,sizeof(value));else snprintf(value,sizeof(value),"%lld",ranking_entry_value(order[i],c));
     if(tier>=0)igTextColored(medal_tint,"%s",value);else if(c==ranking_column)igTextColored((ImVec4){.55f,.85f,1,1},"%s",value);else igTextUnformatted(value,NULL);}
    continue;
   }
   const social_profile* p=&d->users[order[i]];bool hidden=!social_field_visible(p,d->self_id,SOCIAL_HIDE_STATS),own=p->id==d->self_id;
   igTableNextRow(0,row_height);
   if(own)igTableSetBgColor(ImGuiTableBgTarget_RowBg0,0x40ffb060,-1);
   // The first three: a strip in the tier's colour that fades to the right, the tier's medal for the
   // place, and the numbers in that colour.
   // Gold, silver and bronze for the first three (place_tier), with their medals.
   int tier=!hidden&&i<3?i:-1,medal_tier=place_tier(tier<0?3:tier);
   ImVec4 medal_tint={1,1,1,1};ImU32 medals[3]={0,0,0};if(tier>=0){medal_tint=achievement_tier_color(medal_tier);medals[tier]=igColorConvertFloat4ToU32(medal_tint);}
   // The strip, and with enhanced visuals its shine (reserved_ui.inc), as on the Top Scores board.
   if(tier>=0)ranking_row_strip(tier,medal_tier,row_height);else igTableSetColumnIndex(0);
   // A little clear of the list's edge. The medal brings its own glow with enhanced visuals.
   const float inset=8;
   (void)inset;place_mark(i,row_height,hidden);
   igTableSetColumnIndex(1);
   {ImVec2 at;igGetCursorScreenPos(&at);draw_avatar(d,p,(ImVec2){at.x+radius,at.y+row_height*.5f},radius);
    float text_x=at.x+radius*2+8,line=igGetTextLineHeight();
    ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+row_height*.5f-line},own?0xff80ffb0:0xffffffff,p->name,NULL);
    char handle[80];snprintf(handle,sizeof(handle),"@%s",p->handle);ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+row_height*.5f},0xffa0a8b0,handle,NULL);
    // The whole cell opens the player's profile. That window cannot be used under this one, so this one closes.
    ImVec2 name_size,handle_size,cell;igCalcTextSize(&name_size,p->name,NULL,false,-1);igCalcTextSize(&handle_size,handle,NULL,false,-1);igGetContentRegionAvail(&cell);
    float reach=fminf(fmaxf(cell.x,1),radius*2+8+fmaxf(name_size.x,handle_size.x));
    igPushID_Int((int)p->id);bool clicked=igInvisibleButton("##ranking_profile",(ImVec2){reach,row_height},0);igPopID();
    if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);ImDrawList_AddLine(draw,(ImVec2){text_x,at.y+row_height*.5f-1},(ImVec2){text_x+name_size.x,at.y+row_height*.5f-1},own?0xff80ffb0:0xffffffff,1);}
    if(clicked){social_open=true;open_profile(p->id);igCloseCurrentPopup();}}
   for(int c=2;c<RANKING_COLUMNS;c++){igTableSetColumnIndex(c);igSetCursorPosY(igGetCursorPosY()+(row_height-igGetTextLineHeight())*.5f);
    if(hidden){igTextDisabled("-");if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_PLAYER_RANKING_PRIVATE"));continue;}
    char value[48];if(c==2)duration(p->total_play_time,value,sizeof(value));else snprintf(value,sizeof(value),"%lld",ranking_value(p,c));
    if(tier>=0)igTextColored(medal_tint,"%s",value);else if(c==ranking_column)igTextColored((ImVec4){.55f,.85f,1,1},"%s",value);else igTextUnformatted(value,NULL);}
  }
  igEndTable();
  unclaimed_popup(d);
}
void ui_social_destroy(void){
 if(social_env)ui_social_record_finish(social_env,false);
 ds_reset();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_release(activity_job);activity_job=NULL;
#endif
  stbi_image_free(social_theme_image);social_theme_image=NULL;stbi_image_free(social_theme_draft_image);social_theme_draft_image=NULL;social_theme_loaded=false;social_theme_open=false;
  memset(&activity,0,sizeof(activity));memset(social_panels,0,sizeof(social_panels));social_panel_count=0;social_panel_active=social_panel_pending=social_panel_drawn_id=0;social_panel_drawn_frame=-1;social_panel_reserved=false;
  if(achievement_texture&&social_env&&social_env->ctx){vkDeviceWaitIdle(social_env->ctx->device);if(achievement_texture_set)igImplVulkan_RemoveTexture(achievement_texture_set);destroy_texture(social_env->ctx,achievement_texture);}achievement_texture=NULL;achievement_texture_set=0;
  if(flag_texture&&social_env&&social_env->ctx){vkDeviceWaitIdle(social_env->ctx->device);if(flag_texture_set)igImplVulkan_RemoveTexture(flag_texture_set);destroy_texture(social_env->ctx,flag_texture);}
  if(discord_icon&&social_env&&social_env->ctx){vkDeviceWaitIdle(social_env->ctx->device);if(discord_icon_set)igImplVulkan_RemoveTexture(discord_icon_set);destroy_texture(social_env->ctx,discord_icon);}discord_icon=NULL;discord_icon_set=0;
  if(partner_shortcut_icon&&social_env&&social_env->ctx){vkDeviceWaitIdle(social_env->ctx->device);if(partner_shortcut_icon_set)igImplVulkan_RemoveTexture(partner_shortcut_icon_set);destroy_texture(social_env->ctx,partner_shortcut_icon);}partner_shortcut_icon=NULL;partner_shortcut_icon_set=0;
  if(repo_icon&&social_env&&social_env->ctx){vkDeviceWaitIdle(social_env->ctx->device);if(repo_icon_set)igImplVulkan_RemoveTexture(repo_icon_set);destroy_texture(social_env->ctx,repo_icon);}repo_icon=NULL;repo_icon_set=VK_NULL_HANDLE;flag_texture=NULL;flag_texture_set=0;
  if(preview_atlas)igImplVulkan_RemoveTexture(preview_atlas);
  preview_atlas=VK_NULL_HANDLE;toast_count=0;social_service_destroy(&service);
  free(clan_icon_upload);free(clan_banner_upload);clan_icon_upload=clan_banner_upload=NULL;free(ntl_pixels);ntl_pixels=NULL;ntl_tag_count=0;ntl_loaded=false;
}
static bool clan_present(const tenv* env,const social_profile* p) {
  const social_snapshot* d=social_service_get(&service);
  const social_profile* me=social_get_profile(d,d->self_id);
  return me&&!hidden_game&&!(me->hidden_fields&(SOCIAL_HIDE_ONLINE|SOCIAL_HIDE_SERVER))&&d->available&&env->usr->gdata.conn==CONNECTED&&p->id!=d->self_id&&p->online&&p->snake_id&&p->position_at>0&&
    time(NULL)-p->position_at<=15&&!strcmp(p->server,env->usr->usrs.ipv4)&&
    !own_block(d,p->id)&&!other_block(d,p->id)&&(game_clanmate(d,p)||play_pair(d,p->id));
}
bool ui_social_clanmate_snake(const tenv* env,int snake_id) {
  const social_snapshot* d=social_service_get(&service);
  for(size_t i=0;i<d->user_count;i++)if(d->users[i].snake_id==(social_id)snake_id&&clan_present(env,&d->users[i]))return true;
  return false;
}
bool ui_social_highlight_friends(void){return highlight_social_friends;}
void ui_social_set_highlight_friends(bool enabled){highlight_social_friends=enabled;FILE* f=fopen("app/res/user/social-highlight-friends.cfg","w");if(f){fprintf(f,"%d\n",enabled?1:0);fclose(f);}}
int ui_social_snake_marks(const tenv* env,int snake_id) {
  const social_snapshot* d=social_service_get(&service);if(!d->available||env->usr->gdata.conn!=CONNECTED||hidden_game||snake_id==env->usr->gdata.data.snake_id)return 0;
  int marks=0;for(size_t i=0;i<d->fake_count;i++)if(d->fakes[i].snake==(social_id)snake_id)marks|=d->fakes[i].kind==5?2:1;
  return marks;
}
const uint32_t* ui_social_snake_custom_tag(const tenv* env,int snake_id,float* rotation,float* scale,float* distance){
 if((env->usr->gdata.curr_screen==SKIN_EDITOR||env->usr->gdata.curr_screen==SETTINGS)&&env->usr->gdata.conn==DISCONNECTED){
  const social_snapshot* preview=social_service_get(&service);const social_profile* me=preview->available?social_get_profile(preview,preview->self_id):NULL;const social_snake_tag* tag=me?social_get_tag(preview,me->tag):NULL;
  if(tag&&tag->has_picture&&!tag->deleted){*rotation=tag->rotation;*scale=tag->scale/100.f;*distance=tag->distance/10.f;return tag_shown_pixels(tag);}return NULL;
 }
 const social_snapshot* d=social_service_get(&service);if(!d->available||env->usr->gdata.conn!=CONNECTED||hidden_game||snake_id<=0)return NULL;
 for(size_t i=0;i<d->worn_tag_count;i++)if(d->worn_tags[i].snake==(social_id)snake_id){
  const social_snake_tag* tag=social_get_tag(d,d->worn_tags[i].tag);if(!tag||!tag->has_picture||tag->deleted)return NULL;
  *rotation=(float)tag->rotation;*scale=tag->scale/100.f;*distance=tag->distance/10.f;return tag_shown_pixels(tag);}
 return NULL;
}
bool ui_social_snake_tag(const tenv* env,int snake_id,char* tag,size_t capacity){
 const social_snapshot* d=social_service_get(&service);if(capacity)tag[0]=0;if(!capacity||!d->available||env->usr->gdata.conn!=CONNECTED||hidden_game)return false;
 const social_profile* viewer=social_get_profile(d,d->self_id);
 for(size_t i=0;i<d->user_count;i++){const social_profile* p=&d->users[i];bool mine=p->id==d->self_id&&snake_id==env->usr->gdata.data.snake_id;
 if(!mine&&(!viewer||(viewer->hidden_fields&(SOCIAL_HIDE_ONLINE|SOCIAL_HIDE_SERVER))||p->id==d->self_id||p->snake_id!=(social_id)snake_id||!p->online||!p->position_at||time(NULL)-p->position_at>15||strcmp(p->server,env->usr->usrs.ipv4)||own_block(d,p->id)||other_block(d,p->id)))continue;
 const social_team* t=social_get_team(d,p->active_team_id);const social_membership* m=t?social_get_membership(d,t->id,p->id):NULL;
 if(t&&m&&!social_is_suspended(m)&&social_field_visible(p,d->self_id,SOCIAL_HIDE_TEAMS)){snprintf(tag,capacity,"[%.12s]",t->tag[0]?t->tag:t->name);return true;}
 const social_profile* me=social_get_profile(d,d->self_id);
 if(!mine&&me&&!(me->hidden_fields&(SOCIAL_HIDE_ONLINE|SOCIAL_HIDE_SERVER))&&play_pair(d,p->id)){snprintf(tag,capacity,LocalizeText("TEXT__195C5513"),p->handle);return true;}
 }return false;
}
static bool clan_list_present(const tenv* env,const social_profile* p){
 const social_snapshot* d=social_service_get(&service);
 if(p->id!=d->self_id)return clan_present(env,p)&&game_clanmate(d,p);
 if(!d->available||env->usr->gdata.conn!=CONNECTED||!env->usr->gdata.data.snake_id)return false;
 // old rule: any clan the player was in counted; now only the one they activated.
 return game_clan_member(d);
}
static const char* clan_list_name(const tenv* env,const social_profile* p){const char* name=p->id==social_service_get(&service)->self_id?env->usr->usrs.nickname:p->snake_name;return name[0]?name:LocalizeText("TEXT_UNNAMED_E504E615");}
static int clan_list_score(const tenv* env,const social_profile* p){return p->id==social_service_get(&service)->self_id?env->usr->gdata.data.score:p->score;}
static bool roster_present(const tenv* env,const social_profile* p,const social_party* party){return party?party_member(party,p->id)!=NULL:clan_list_present(env,p);}
static struct {social_id id;ImU32 color;char snake_name[64];} roster_colors[SOCIAL_USERS];
static social_id roster_viewer;
static float roster_hue;
static ImU32 roster_color(social_id id){if(id==roster_viewer)return 0xff8080ff;for(int i=0;i<SOCIAL_USERS;i++)if(roster_colors[i].id==id)return roster_colors[i].color;return 0xffffffff;}
static void prepare_roster(const tenv* env){
 const social_snapshot* d=social_service_get(&service);const social_party* party=user_party(d,d->self_id);
 if(roster_viewer!=d->self_id){memset(roster_colors,0,sizeof(roster_colors));roster_viewer=d->self_id;roster_hue=(float)rand()/((float)RAND_MAX+1);}
 for(int i=0;i<SOCIAL_USERS;i++){const social_profile* p=social_get_profile(d,roster_colors[i].id);if(!p||(!clan_list_present(env,p)&&!party_member(party,p->id)))roster_colors[i].id=0;}
 for(size_t n=0;n<d->user_count;n++){const social_profile* p=&d->users[n];if(!clan_list_present(env,p)&&!party_member(party,p->id))continue;int slot=-1;
  for(int i=0;i<SOCIAL_USERS;i++)if(roster_colors[i].id==p->id){slot=i;break;}
  if(slot<0){for(int i=0;i<SOCIAL_USERS;i++)if(!roster_colors[i].id){slot=i;break;}if(slot<0)continue;
   float r,g,b;igColorConvertHSVtoRGB(.09f+fmodf(roster_hue+slot*.61803399f,1)*.82f,.65f,.95f,&r,&g,&b);ImU32 color=igColorConvertFloat4ToU32((ImVec4){r,g,b,1});
   roster_colors[slot].id=p->id;roster_colors[slot].color=color;roster_colors[slot].snake_name[0]=0;
  }
  if(p->snake_name[0])snprintf(roster_colors[slot].snake_name,sizeof(roster_colors[slot].snake_name),"%s",p->snake_name);
 }
}
static const char* roster_name(const tenv* env,const social_profile* p,const social_party* party){if(party&&p->id!=social_service_get(&service)->self_id&&!p->snake_name[0]&&!p->snake_id)for(int i=0;i<SOCIAL_USERS;i++)if(roster_colors[i].id==p->id&&roster_colors[i].snake_name[0])return roster_colors[i].snake_name;return clan_list_name(env,p);}
static bool party_lobby(const tenv* env,const social_party* party,const social_profile* p){const social_party_member* member=party_member(party,p->id);return member&&(member->lobby_since||!p->online||!p->server[0]||(p->id==social_service_get(&service)->self_id&&env->usr->gdata.conn!=CONNECTED));}
// The Top 10 lines that are a clanmate's or a party member's (the player too): each gets that player's roster colour,
// the colour of their dot in the clan and party lists; 0 for the other lines. The Top 10 only has names and scores,
// so a member is matched by snake name, and among equal names by the closest score.
// Who each Top 10 row is (filled with the colours below), for their minimap icon beside the place.
static social_id top10_users[32];
// A clanmate's or party member's minimap icon (2026-11-24): their marker in the player's active clan, else the one of
// their own active clan when the snapshot has it; NULL for none (the plain dot then).
static const social_clan_marker* mate_marker(const social_snapshot* d,social_id user){
 const social_clan_marker* m=active_clan_marker(d,user);if(m)return m;
 const social_profile* p=social_get_profile(d,user);return p&&p->active_team_id?clan_marker(d,p->active_team_id,user):NULL;
}
void ui_social_top10_colors(tenv* env,ImU32* colors,int rows){
 for(int i=0;i<rows;i++)colors[i]=0;memset(top10_users,0,sizeof(top10_users));
 const social_snapshot* d=social_service_get(&service);game_data* game=&env->usr->gdata;
 if(!d->available||game->conn!=CONNECTED||!game->data.gotlb||game_singleplayer_active())return;
 prepare_roster(env);const social_party* party=user_party(d,d->self_id);
 const social_profile* me=social_get_profile(d,d->self_id);
 if(me&&game->data.lb_pos>=1&&game->data.lb_pos<=rows&&(party||clan_list_present(env,me))){colors[game->data.lb_pos-1]=roster_color(me->id);if(game->data.lb_pos-1<32)top10_users[game->data.lb_pos-1]=me->id;}
 for(size_t n=0;n<d->user_count;n++){const social_profile* p=&d->users[n];if(p->id==d->self_id)continue;
  bool present=party_member(party,p->id)?!party_lobby(env,party,p)&&p->snake_id&&!strcmp(p->server,env->usr->usrs.ipv4):clan_list_present(env,p);
  if(!present||!p->snake_name[0])continue;
  int best=-1;long best_gap=0;
  for(int i=0;i<rows;i++){if(colors[i]||i==game->data.lb_pos-1||strcmp(game->data.lb.entries[i].nickname,p->snake_name))continue;long gap=labs((long)game->data.lb.entries[i].score-(long)p->score);if(best<0||gap<best_gap){best=i;best_gap=gap;}}
  // A stale score is a few seconds old; a stranger with the same name usually is far off.
  if(best>=0&&best_gap<=300+labs((long)p->score)/4){colors[best]=roster_color(p->id);if(best<32)top10_users[best]=p->id;}
 }
}
// The dot before a Top 10 line, left of its place number; drawn outside the table's clipping.
// Before a Top 10 place: the player's minimap icon (image, emoji or colour), else the roster colour's dot.
void ui_social_top10_mark(ImDrawList* draw,ImVec2 line_left,float line_height,int row,ImU32 color){
 if(!color)return;const social_snapshot* d=social_service_get(&service);
 const social_clan_marker* marker=row>=0&&row<32&&top10_users[row]?mate_marker(d,top10_users[row]):NULL;
 if(!marker){ui_social_top10_dot(draw,line_left,line_height,color);return;}
 float size=line_height*(marker->kind?1.f:.75f);ImDrawList_PushClipRectFullScreen(draw);
 draw_clan_marker(draw,(ImVec2){line_left.x-size*.5f-4,line_left.y+line_height*.5f},size,marker,color|0xff000000);ImDrawList_PopClipRect(draw);
}
void ui_social_top10_dot(ImDrawList* draw,ImVec2 line_left,float line_height,ImU32 color){
 if(!color)return;float radius=fmaxf(2.5f,line_height*.2f);
 ImDrawList_PushClipRectFullScreen(draw);ImDrawList_AddCircleFilled(draw,(ImVec2){line_left.x-radius-4,line_left.y+line_height*.5f},radius,color|0xff000000,12);ImDrawList_PopClipRect(draw);
}
#define MINIMAP_MAP_SCALE .9f
// A signal on a minimap dot: rings spreading out from it for the first six
// seconds, and a "!" in the signal's colour beside it for thirty, or until
// the next signal replaces it.
static void minimap_signal(ImDrawList* draw,ImVec2 dot,int kind,double since) {
  static const ImU32 colors[6]={0,0xffffa64d,0xff84dc3d,0xff20b0ff,0xffff7bb5,0xff4d4dff};
  double age=igGetTime()-since;if(kind<1||kind>5||age<0||age>=30)return;
  ImU32 color=colors[kind];
  if(age<6){float phase=(float)fmod(age*1.2,1.0);ImU32 fading=(color&0x00ffffff)|((ImU32)(255*(1-phase))<<24);ImDrawList_AddCircle(draw,dot,5+15*phase,fading,24,2);}
  // Large enough to catch the eye on a small map, with a dark copy behind it for contrast.
  float mark=igGetFontSize()*1.9f;
  ImDrawList_AddText_FontPtr(draw,igGetFont(),mark,(ImVec2){dot.x+9,dot.y-mark*.55f+1},0xff000000,"!",NULL,0,NULL);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),mark,(ImVec2){dot.x+8,dot.y-mark*.55f},color,"!",NULL,0,NULL);
}
// The developers' observers in a game: shown to a developer in a game, those on its game server.
static bool observers_shown(const tenv* env,const social_snapshot* d){const social_profile* me=social_get_profile(d,d->self_id);return me&&me->community_role>=3&&!hidden_game&&env->usr->gdata.conn==CONNECTED&&d->observer_count>0;}
static bool observer_here(const tenv* env,const social_snapshot* d,size_t i){return !strcmp(d->observers[i].server,env->usr->usrs.ipv4);}
// Each observer's colour, its dot's in the list and on the minimap: the developers' purple first, then other clear ones.
static ImU32 observer_color(size_t i){static const ImU32 colors[6]={0xffff8ad2,0xffffd24a,0xff4ad2ff,0xff7aff6a,0xff6a8aff,0xffd2d2d2};return colors[i%6];}
static ImU32 observer_entry_color(const social_snapshot* d,size_t i){return observer_color(d->observers[i].ai_v2||d->observers[i].squad?7+(size_t)d->observers[i].slot:d->observers[i].ai?3+(size_t)d->observers[i].slot:i);}
// Which of the developers' lists an observer is in: 0 Observers, 1 AI bots, 2 Test Crew (their test bots).
static int observer_list_of(const social_snapshot* d,size_t i){return d->observers[i].squad?4:d->observers[i].ai_v2?3:d->observers[i].test?2:d->observers[i].ai?1:0;}
static void streamer_radar_minimap_marker(tenv* env);static void streamer_radar_screen_arrow(tenv* env);static void party_radar_relay(tenv* env);static void party_radar_marker(tenv* env);
#include "party_invites_ui.inc"
// The red X's question. Opened outside the party list: that window is brought to the front every frame, so a popup of
// its own was drawn under it and could not be clicked.
static bool party_close_ask;static int party_close_frame=-10;
static bool party_close_showing(void){return party_close_frame>=igGetFrameCount()-1;}
static void party_close_confirm(const social_snapshot* d){
  const social_party* party=user_party(d,d->self_id);
  if(party_close_ask){party_close_ask=false;if(party)igOpenPopup_Str("##party_close_modal",0);}
  // Drawn at half size (user, 2026-12-08): font, icon, gaps and buttons all follow em.
  const float scale=.5f;bool host=party&&party->host==d->self_id;float em=igGetFontSize()*scale;
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){em*19,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18*scale,16*scale}));igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,10*scale);igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize,1);
  igPushStyleColor_Vec4(ImGuiCol_PopupBg,(ImVec4){.07f,.09f,.14f,.97f});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){.9f,.32f,.34f,.5f});
  bool open=igBeginPopupModal("##party_close_modal",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleColor(2);igPopStyleVar(3);
  if(!open)return;
  party_close_frame=igGetFrameCount();
  // The party may be gone meanwhile (the host ended it).
  if(!party){igCloseCurrentPopup();igEndPopup();return;}
  igPushFont(igGetFont(),em);ImVec2 spacing=igGetStyle()->ItemSpacing;igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){spacing.x*scale,spacing.y*scale});
  ImVec2 frame_padding=igGetStyle()->FramePadding;igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){frame_padding.x*scale,frame_padding.y*scale});
  ImDrawList* draw=igGetWindowDrawList();ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float r=em*1.35f;ImVec2 center={at.x+room.x*.5f,at.y+r};
  ImDrawList_AddCircleFilled(draw,center,r,0x403a3ae6,32);ImDrawList_AddCircle(draw,center,r,0xb05a5aff,32,1.5f*scale);
  const char* glyph="\uea0c";float glyph_size=em*1.25f;ImVec2 g;igCalcTextSize(&g,glyph,NULL,false,-1);g.x*=glyph_size/em;g.y*=glyph_size/em;
  ImDrawList_AddText_FontPtr(draw,igGetFont(),glyph_size,(ImVec2){center.x-g.x*.5f,center.y-g.y*.5f},0xff7a7aff,glyph,NULL,0,NULL);
  igDummy((ImVec2){room.x,2*r+em*.6f});
  centered_heading(LocalizeText(host?"TEXT_PARTY_DISBAND_CONFIRM":"TEXT_PARTY_LEAVE_CONFIRM"),(ImVec4){.95f,.96f,1,1});
  igDummy((ImVec2){0,em*.15f});
  centered_verification_text(LocalizeText(host?"TEXT_PARTY_DISBAND_NOTE":"TEXT_PARTY_LEAVE_NOTE"),(ImVec4){.62f,.66f,.74f,1});
  igDummy((ImVec2){0,em*.6f});
  float gap=igGetStyle()->ItemSpacing.x;igGetContentRegionAvail(&room);ImVec2 button={(room.x-gap)*.5f,igGetFrameHeight()*1.3f};
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,7*scale);igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize,0);
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.17f,.2f,.27f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.23f,.27f,.36f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.14f,.16f,.22f,1});
  bool cancel=igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),button);igPopStyleColor(3);
  igSameLine(0,gap);
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.74f,.17f,.2f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.88f,.24f,.27f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.6f,.12f,.15f,1});igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,1,1,1});
  bool yes=igButton(LocalizeLabel(host?"TEXT_PARTY_DISBAND_YES":"TEXT_PARTY_LEAVE_YES"),button);igPopStyleColor(4);igPopStyleVar(4);igPopFont();
  if(yes){run((social_command){.action=host?SOCIAL_DISBAND_PARTY:SOCIAL_LEAVE_PARTY});igCloseCurrentPopup();}
  else if(cancel||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  igEndPopup();
}
// One roster under the Top 10: the active clanmates (party NULL) or the player's party. apart: the party list in its
// own window (ui_social_party_list), laid out from that window's left edge.
static void draw_roster_list(tenv* env,const social_party* party,float leaderboard_left,bool apart){
    const social_snapshot* d=social_service_get(&service);
    char title[120];if(party){const social_profile* host=social_get_profile(d,party->host);snprintf(title,sizeof(title),LocalizeText("TEXT_PARTY_TITLE"),host?host->handle:"unknown-user");}else snprintf(title,sizeof(title),"%s",LocalizeText("TEXT_CLAN_MEMBERS_452B913F"));
    float names_width=0;int score_digits=6;bool any=false;int members=0;ImVec2 measured;
    for(size_t i=0;i<d->user_count;i++){const social_profile* p=&d->users[i];if(!roster_present(env,p,party))continue;any=true;char label[104],score[24];snprintf(label,sizeof(label),LocalizeText("TEXT__0C5A0ACE"),roster_name(env,p,party),p->handle);igCalcTextSize(&measured,label,NULL,false,-1);if(measured.x>names_width)names_width=measured.x;if(social_field_visible(p,d->self_id,SOCIAL_HIDE_SCORE)){snprintf(score,sizeof(score),"%d",clan_list_score(env,p));if((int)strlen(score)>score_digits)score_digits=(int)strlen(score);}}
    for(size_t i=0;i<d->user_count;i++)if(roster_present(env,&d->users[i],party))members++;
    if(any&&(party||members>1)){
      ImVec2 window;igGetWindowSize(&window);ImGuiStyle* style=igGetStyle();igCalcTextSize(&measured,LocalizeText(party?"TEXT_PARTY_LOBBY":"TEXT_BOT_48B4AC6F"),NULL,false,-1);float bot_width=measured.x;
      char score_example[32];snprintf(score_example,sizeof(score_example),": %*d",score_digits,0);igCalcTextSize(&measured,score_example,NULL,false,-1);float score_width=measured.x;igCalcTextSize(&measured,LocalizeText("TEXT_PRIVATE_25C83CBD"),NULL,false,-1);if(measured.x>score_width)score_width=measured.x;
      igCalcTextSize(&measured,title,NULL,false,-1);
      // The party's own controls at the box's top right (user, 2026-11-23): its cogwheel (the party window, which the
      // "Party" button under the Top 10 opened before) and a red X (disband for the host, leave for the others).
      const char* action_key=party&&party->host==d->self_id?"TEXT_DISBAND_PARTY_TIP":"TEXT_LEAVE_PARTY_TIP";
      float control=igGetFrameHeight();
      float title_width=measured.x+(party?2*control+4+8:0),bot_column=bot_width+2*style->CellPadding.x;
      float body_width=fmaxf(title_width,names_width+score_width+12+6*style->CellPadding.x);
      if(apart){
        hud_scale scale=game_layout_active()->scale[HUD_PARTY];
        body_width=fmaxf(title_width,body_width*game_layout_scale(scale.x)/game_layout_scale(scale.y));
      }
      body_width=fminf(body_width,apart?fmaxf(160,igGetMainViewport()->WorkSize.x*.35f-bot_column):fmaxf(160,party?window.x-2*style->WindowPadding.x:window.x*.48f)-bot_column);
      float leaderboard_width=window.x-style->WindowPadding.x-leaderboard_left;
      float body_left=leaderboard_left+(leaderboard_width-body_width)*.5f;
      float left=fmaxf(style->WindowPadding.x,body_left-bot_column),width=body_width+bot_column;
      // Apart (the party list's own window): from the window's own left edge.
      if(apart)left=style->WindowPadding.x;
      body_left=left+bot_column;
      igSetCursorPosX(body_left+fmaxf(0,(body_width-title_width)*.5f));if(party)igAlignTextToFramePadding();char recording_title[160];const char* recording_host=party&&party->host==d->self_id?killcam_recording_nick(env):NULL;if(recording_host)snprintf(recording_title,sizeof(recording_title),LocalizeText("TEXT_PARTY_TITLE"),recording_host);imgui_recording_text(title,recording_host?recording_title:NULL,.85f,.85f,.85f,1);if(party){igSameLine(0,8);
        if(icon_button("##party_cog",0xe994,control)){party_window_open=!party_window_open;if(party_window_open)ui_settings_mark_seen(PARTY_BUBBLE_KEY);}if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_PARTY_SETTINGS_TIP"));
        igSameLine(0,4);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.55f,.12f,.14f,.85f});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.75f,.16f,.18f,1});igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.82f,.82f,1});
        bool close=igButton(party->host==d->self_id?"X##party_disband":"X##party_leave",(ImVec2){control,control});igPopStyleColor(3);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(action_key));
        // Asked first (user, 2026-11-23): a click by mistake would end the party for everyone. The question is its own
        // modal (party_close_confirm), a popup of this list sat behind it.
        if(close)party_close_ask=true;}ImVec2 heading_min,heading_max;igGetItemRectMin(&heading_min);igGetItemRectMax(&heading_max);ImVec2 win_pos;igGetWindowPos(&win_pos);ImDrawList_AddLine(igGetWindowDrawList(),(ImVec2){win_pos.x+body_left,heading_max.y},(ImVec2){win_pos.x+body_left+body_width,heading_max.y},0xff999999,1);igSetCursorPosX(left);
      if(party){// Under the heading: whom the host's Streamer Radar follows (a click opens the stream), and for a player whose
        // online status is private, that only the party sees their server.
        const social_party* followed=party_radar_of(d);
        if(followed){igSetCursorPosX(body_left);char line[128];snprintf(line,sizeof(line),LocalizeText("TEXT_PARTY_FOLLOWING"),followed->radar_channel);
          ImVec2 lsize;igCalcTextSize(&lsize,line,NULL,false,-1);ImVec2 lo;igGetCursorScreenPos(&lo);if(igInvisibleButton("##party_following",(ImVec2){fmaxf(1,lsize.x),igGetTextLineHeight()},0))party_radar_open(followed->radar_platform,followed->radar_channel);
          bool hot=igIsItemHovered(0);ImDrawList_AddText_Vec2(igGetWindowDrawList(),lo,hot?0xffffb0d8:0xffff8cb5,line,NULL);if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_PARTY_FOLLOWING_TIP"));}}
        const social_profile* self_profile=social_get_profile(d,d->self_id);
        if(self_profile&&(self_profile->hidden_fields&(SOCIAL_HIDE_ONLINE|SOCIAL_HIDE_SERVER))){igSetCursorPosX(body_left);igTextDisabled("%s",LocalizeText("TEXT_PARTY_PRIVATE_NOTE"));}
        igSetCursorPosX(left);}
      // The marker column fits an icon at the player's minimap icon size (clan_marker_list_size).
      float marker_column=fmaxf(12,clan_marker_list_size(&(social_clan_marker){.kind=1},14)+2);
      if(igBeginTable(party?"party_roster":"active_clanmates",4,ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_NoHostExtendX|ImGuiTableFlags_NoSavedSettings,(ImVec2){width,0},0)){
        igTableSetupColumn(LocalizeText("TEXT_BOT_41E35BA1"),ImGuiTableColumnFlags_WidthFixed,bot_width,0);igTableSetupColumn(LocalizeText("TEXT_PLAYER_64AEE8C6"),ImGuiTableColumnFlags_WidthFixed,fmaxf(30,width-bot_width-score_width-marker_column-8*style->CellPadding.x),0);igTableSetupColumn(LocalizeText("TEXT_SCORE_38E5A46C"),ImGuiTableColumnFlags_WidthFixed,score_width,0);igTableSetupColumn("##member_color",ImGuiTableColumnFlags_WidthFixed,marker_column,0);
        for(size_t i=0;i<d->user_count;i++){const social_profile* p=&d->users[i];if(!roster_present(env,p,party))continue;bool mine=p->id==d->self_id;ImVec4 color=mine?(ImVec4){.3f,.7f,1,1}:(ImVec4){1,1,1,1};bool bot=mine?env->usr->usrs.hotkeys[HOTKEY_BOT].active:p->bot_mode;bool lobby=party&&party_lobby(env,party,p);
          igTableNextRow(0,0);igTableSetColumnIndex(0);igTextColored(color,"%s",lobby?LocalizeText("TEXT_PARTY_LOBBY"):bot?LocalizeText("TEXT_BOT_48B4AC6F"):"");
          igTableSetColumnIndex(1);char live_name[192];snprintf(live_name,sizeof(live_name),LocalizeText("TEXT__0C5A0ACE"),roster_name(env,p,party),p->handle);imgui_recording_text(live_name,mine?killcam_recording_nick(env):NULL,color.x,color.y,color.z,color.w);
          igTableSetColumnIndex(2);if(lobby)igTextColored(color,": %*s",score_digits,"-");else if(social_field_visible(p,d->self_id,SOCIAL_HIDE_SCORE))igTextColored(color,": %*d",score_digits,clan_list_score(env,p));else igTextColored(color,LocalizeText("TEXT_PRIVATE_25C83CBD"));
          igTableSetColumnIndex(3);ImVec2 marker;igGetCursorScreenPos(&marker);const social_clan_marker* shown=mate_marker(d,p->id);float icon=clan_marker_list_size(shown,14);draw_clan_marker(igGetWindowDrawList(),(ImVec2){marker.x+fmaxf(8,icon*.5f+1),marker.y+igGetTextLineHeight()*.5f},icon,shown,roster_color(p->id));igDummy((ImVec2){fmaxf(16,icon+2),igGetTextLineHeight()});
        }igEndTable();
      }
    }}
// The party list in a game: in its own window under the Top 10 and its lists (user, 2026-12-07; it sat at the bottom
// left from 2026-11-21), with a thin outline and a light background. Like the music player it fades (to 80% here)
// a few seconds after the last use; a click on it brings it back. bottom: where it goes when there is no Top 10 to sit under.
static float party_anchor_x,party_anchor_y;static int party_anchor_frame=-10;
static double party_list_activity;static bool party_list_faded;static ImVec2 party_list_min,party_list_max;
void ui_social_party_list(tenv* env,float bottom){
  if(env->usr->gdata.curr_screen==TITLE_SCREEN||!game_layout_visible(game_layout_active(),HUD_PARTY,env->usr->usrs.hotkeys[HOTKEY_ASSIST].active))return;
  const social_snapshot* d=social_service_get(&service);if(!d->available||hidden_game)return;const social_party* party=user_party(d,d->self_id);if(!party)return;
  bool any=false;for(size_t i=0;i<d->user_count&&!any;i++)any=roster_present(env,&d->users[i],party);if(!any)return;
  prepare_roster(env);
  ImGuiViewport* viewport=igGetMainViewport();
  static ImVec2 party_size;
  hud_position position = game_layout_active()->items[HUD_PARTY];
  bool under_top10=party_anchor_frame>=igGetFrameCount()-1;
  ImVec2 at = {game_layout_axis(position.x, 8, viewport->Size.x - 16, party_size.x, under_top10 ? party_anchor_x - viewport->Pos.x - party_size.x * .5f : 8),
               game_layout_axis(position.y, 8, viewport->Size.y - 16, party_size.y, under_top10 ? party_anchor_y - viewport->Pos.y : bottom - party_size.y)};
  at.x = fmaxf(8, fminf(at.x, viewport->Size.x - party_size.x - 8));
  igSetNextWindowPos((ImVec2){viewport->Pos.x + at.x, viewport->Pos.y + (position.y || under_top10 ? at.y : bottom)},
                     ImGuiCond_Always, (ImVec2){0, position.y || under_top10 ? 0 : 1});
  double now=igGetTime();ImVec2 mouse=igGetIO_Nil()->MousePos;
  bool over=mouse.x>=party_list_min.x&&mouse.x<party_list_max.x&&mouse.y>=party_list_min.y&&mouse.y<party_list_max.y;
  // Shown in full again whenever it comes back (a new game, a new party).
  static int party_list_frame=-10;if(party_list_frame<igGetFrameCount()-1)party_list_activity=now;party_list_frame=igGetFrameCount();
  if(party_list_faded&&over&&igIsMouseClicked_Bool(ImGuiMouseButton_Left,false))party_list_activity=now;
  party_list_faded=now-party_list_activity>3;
  float alpha=1.f-.2f*fminf(1,fmaxf(0,(float)(now-party_list_activity-3)*4));
  // Faded, it takes no input; still no boost from a click on it (the click that brings it back).
  if(over)party_list_hover_frame=igGetFrameCount();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,8}));igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize,0);igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,6);
  igPushStyleVar_Float(ImGuiStyleVar_Alpha,alpha*igGetStyle()->Alpha);igPushStyleColor_Vec4(ImGuiCol_WindowBg,(ImVec4){.07f,.1f,.16f,.55f});
  // Its cogwheel and red X take clicks in a game too (2026-11-23: it sat behind the game's full-screen window, which
  // took them): kept in front of it every frame, never taking the keyboard.
  if(igBegin("##party_list",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoNav|(party_list_faded?ImGuiWindowFlags_NoInputs:0))){
    if(!party_close_showing())igBringWindowToDisplayFront(igGetCurrentWindow());
    if(igIsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByPopup))party_list_hover_frame=igGetFrameCount(); // a click there is no boost
    if(!party_list_faded&&(igIsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByPopup|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)||party_close_showing()))party_list_activity=now;
    hud_scale scale=game_layout_active()->scale[HUD_PARTY];
    float sx=game_layout_scale(scale.x),sy=game_layout_scale(scale.y);
    ImFont* font=env->usr->imgui_data.mono_font[env->usr->usrs.lb_font_size];if(!font)font=igGetFont();igPushFont(font,fmaxf(4,font->LegacySize*.85f*sy));
    igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){2*sx,sy});igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){igGetStyle()->ItemSpacing.x*sx,sy});
    draw_roster_list(env,party,igGetStyle()->WindowPadding.x,true);
    igPopStyleVar(2);igPopFont();
    // The outline: white at 80%, 1.5 px, just inside the window.
    ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);party_size=size;party_list_min=pos;party_list_max=(ImVec2){pos.x+size.x,pos.y+size.y};
    ImDrawList_AddRect(igGetWindowDrawList(),(ImVec2){pos.x+1,pos.y+1},(ImVec2){pos.x+size.x-1,pos.y+size.y-1},igColorConvertFloat4ToU32((ImVec4){1,1,1,.8f*alpha}),6,0,1.5f);
  }igEnd();igPopStyleColor(1);igPopStyleVar(4);
  party_close_confirm(d);
}
void ui_social_clan_overlay(tenv* env,bool minimap) {
  const social_snapshot* d=social_service_get(&service);
  prepare_roster(env);
  // redraw resets this once per frame; repeated overlay passes must not reveal a replaced dot.
  if(!minimap){
    // The caller leaves the cursor at the Top 10's left edge.
    float leaderboard_left=igGetCursorPosX();
    ImFont* font=env->usr->imgui_data.mono_font[env->usr->usrs.lb_font_size];if(!font)font=igGetFont();igPushFont(font,fmaxf(8,font->LegacySize*.85f));
    igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){2,1});igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){igGetStyle()->ItemSpacing.x,1});
    // In a game the party has its own list under these (ui_social_party_list); the title screen's lobby
    // window keeps it here.
    bool party_apart=env->usr->gdata.curr_screen!=TITLE_SCREEN;
    draw_roster_list(env,NULL,leaderboard_left,false);
    if(!party_apart){const social_party* party=user_party(d,d->self_id);if(party)draw_roster_list(env,party,leaderboard_left,false);}
    // For developers, under those: the observers on this game server, a copy of the party's list (name, score and
    // the colour of its dot on the minimap), named Observers.
    // Developer-only parties: Observers, AI bots, Test Crew, AI v2 and Squads.
    for(int ai=0;ai<5;ai++)if(observers_shown(env,d)){
      bool any=false;for(size_t i=0;i<d->observer_count;i++)if(observer_here(env,d,i)&&observer_list_of(d,i)==ai)any=true;if(!any)continue;
      float names_width=0;ImVec2 measured;
      for(size_t i=0;i<d->observer_count;i++)if(observer_here(env,d,i)&&observer_list_of(d,i)==ai){igCalcTextSize(&measured,d->observers[i].name,NULL,false,-1);names_width=fmaxf(names_width,measured.x);}
      ImVec2 window;igGetWindowSize(&window);ImGuiStyle* style=igGetStyle();const char* title=LocalizeText(ai==4?"TEXT_SQUADS_PARTY":ai==3?"TEXT_AI_V2_PARTY":ai==2?"TEXT_TEST_CREW":ai?"TEXT_AI_OBSERVERS":"TEXT_OBSERVERS");
      igCalcTextSize(&measured,": 000000",NULL,false,-1);float score_width=measured.x;
      // Its ping, "(45ms)", as wide as the longest one shown (at least three digits, so it does not jump about).
      char ping_text[32];int widest_ping=999;
      for(size_t i=0;i<d->observer_count;i++)if(observer_here(env,d,i)&&observer_list_of(d,i)==ai&&d->observers[i].ping>widest_ping)widest_ping=d->observers[i].ping;
      snprintf(ping_text,sizeof(ping_text),LocalizeText("TEXT_MS_3CAF0DDC"),widest_ping);igCalcTextSize(&measured,ping_text,NULL,false,-1);float ping_width=measured.x;
      igCalcTextSize(&measured,title,NULL,false,-1);float title_width=measured.x;
      float body_width=fmaxf(title_width,names_width+score_width+ping_width+10+8*style->CellPadding.x+8);
      float leaderboard_width=window.x-style->WindowPadding.x-leaderboard_left,left=leaderboard_left+fmaxf(0,(leaderboard_width-body_width)*.5f);
      igSetCursorPosX(left+(body_width-title_width)*.5f);igTextColored((ImVec4){.85f,.85f,.85f,1},"%s",title);
      igSetCursorPosX(left);
      if(igBeginTable(ai==4?"squad_party_roster":ai==3?"ai_v2_party_roster":ai==2?"test_crew_roster":ai?"ai_observer_roster":"observer_roster",4,ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_NoHostExtendX|ImGuiTableFlags_NoSavedSettings,(ImVec2){body_width,0},0)){
        igTableSetupColumn("##observer",ImGuiTableColumnFlags_WidthFixed,body_width-score_width-ping_width-10-8*style->CellPadding.x,0);igTableSetupColumn("##score",ImGuiTableColumnFlags_WidthFixed,score_width,0);igTableSetupColumn("##ping",ImGuiTableColumnFlags_WidthFixed,ping_width,0);igTableSetupColumn("##dot",ImGuiTableColumnFlags_WidthFixed,10,0);
        for(size_t i=0;i<d->observer_count;i++){if(!observer_here(env,d,i)||observer_list_of(d,i)!=ai)continue;
          const ImVec4 white={1,1,1,1};
          igTableNextRow(0,0);igTableSetColumnIndex(0);igTextColored(white,"%s",d->observers[i].name);
          igTableSetColumnIndex(1);igTextColored(white,": %6d",d->observers[i].score);
          igTableSetColumnIndex(2);if(d->observers[i].ping>0){snprintf(ping_text,sizeof(ping_text),LocalizeText("TEXT_MS_3CAF0DDC"),d->observers[i].ping);igTextColored((ImVec4){.7f,.7f,.7f,1},"%s",ping_text);}
          igTableSetColumnIndex(3);ImVec2 marker;igGetCursorScreenPos(&marker);ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){marker.x+5,marker.y+igGetTextLineHeight()*.5f},3,observer_entry_color(d,i),16);igDummy((ImVec2){10,igGetTextLineHeight()});}
        igEndTable();
      }
    }
    // Create a Party / Party: below the Top 10 and every list under it, so nothing covers it.
    party_overlay_button(env,leaderboard_left);
    // The party list's own window sits here too (ui_social_party_list), centred on the Top 10.
    {ImVec2 at,pos,window;igGetCursorScreenPos(&at);igGetWindowPos(&pos);igGetWindowSize(&window);
      party_anchor_x=pos.x+leaderboard_left+(window.x-igGetStyle()->WindowPadding.x-leaderboard_left)*.5f;party_anchor_y=at.y+4;party_anchor_frame=igGetFrameCount();}
    igPopStyleVar(2);igPopFont();
    if(!party_apart)party_close_confirm(d);
    return;
  }
  for(size_t i=0;i<d->user_count;i++){
    const social_profile* p=&d->users[i];bool mine=p->id==d->self_id;const social_clan_marker* selected_marker=active_clan_marker(d,p->id);if(mine?(!selected_marker||!clan_list_present(env,p)):!clan_present(env,p))continue;
    if(env->usr->r&&env->usr->gdata.data.flux_grd>0){
      float size=env->usr->r->global.minimap_circ[2];const float* map=env->usr->r->global.minimap_circ;
      float nx=((mine?env->usr->gdata.data.view_xx:p->x)-env->usr->gdata.data.grd)/env->usr->gdata.data.flux_grd,ny=((mine?env->usr->gdata.data.view_yy:p->y)-env->usr->gdata.data.grd)/env->usr->gdata.data.flux_grd;
      if(nx*nx+ny*ny>1.02f)continue;
      // The minimap shader draws the map at nine tenths of its circle (its SHADOW), the rest being the rim.
      ImGuiViewport* vp=igGetMainViewport();ImVec2 dot={minimap_project_axis(map[0],size,nx,env->ctx->size[0],vp->Pos.x,vp->Size.x),minimap_project_axis(map[1],map[3],ny,env->ctx->size[1],vp->Pos.y,vp->Size.y)};ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(igGetMainViewport());
      draw_clan_minimap_marker(env,draw,dot,selected_marker&&selected_marker->kind?16:9,selected_marker,roster_color(p->id),mine);
      for(int k=0;k<64;k++)if(signal_heard[k].user==p->id)minimap_signal(draw,dot,signal_heard[k].kind,signal_heard[k].mark_until-30);
    }
  }
  // For developers: each observer on this game server, a dot of its list's colour where its snake last was.
  if(observers_shown(env,d)&&env->usr->r&&env->usr->gdata.data.flux_grd>0)
    for(size_t i=0;i<d->observer_count;i++){if(!observer_here(env,d,i))continue;
      float size=env->usr->r->global.minimap_circ[2];const float* map=env->usr->r->global.minimap_circ;
      float nx=(d->observers[i].x-env->usr->gdata.data.grd)/env->usr->gdata.data.flux_grd,ny=(d->observers[i].y-env->usr->gdata.data.grd)/env->usr->gdata.data.flux_grd;
      if(nx*nx+ny*ny>1.02f)continue;
      ImGuiViewport* vp=igGetMainViewport();ImVec2 dot={minimap_project_axis(map[0],size,nx,env->ctx->size[0],vp->Pos.x,vp->Size.x),minimap_project_axis(map[1],map[3],ny,env->ctx->size[1],vp->Pos.y,vp->Size.y)};ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(igGetMainViewport());
      ImDrawList_AddCircleFilled(draw,dot,5,0xff181818,20);ImDrawList_AddCircleFilled(draw,dot,3,observer_entry_color(d,i),20);
    }
  // The Streamer Radar's streamer (streamer_radar_ui.inc): here, after the minimap is drawn, like the observers' dots.
  streamer_radar_minimap_marker(env);streamer_radar_screen_arrow(env);party_radar_relay(env);party_radar_marker(env);
  // The player's own signal, on their own place on the minimap.
  if(env->usr->r&&env->usr->gdata.data.flux_grd>0&&igGetTime()-own_signal_time<30) {
    float size=env->usr->r->global.minimap_circ[2];const float* map=env->usr->r->global.minimap_circ;
    float nx=(env->usr->gdata.data.view_xx-env->usr->gdata.data.grd)/env->usr->gdata.data.flux_grd,ny=(env->usr->gdata.data.view_yy-env->usr->gdata.data.grd)/env->usr->gdata.data.flux_grd;
    if(nx*nx+ny*ny<=1.02f){ImGuiViewport* vp=igGetMainViewport();minimap_signal(igGetForegroundDrawList_ViewportPtr(vp),(ImVec2){minimap_project_axis(map[0],size,nx,env->ctx->size[0],vp->Pos.x,vp->Size.x),minimap_project_axis(map[1],map[3],ny,env->ctx->size[1],vp->Pos.y,vp->Size.y)},own_signal_kind,own_signal_time);}
  }
}
static void poll_play_requests(tenv* env){
 const social_snapshot* d=social_service_get(&service);if(!d->available)return;
 static social_id leaving_party;static uint64_t leave_feedback;const social_party* own_party=user_party(d,d->self_id);
 if(!own_party||(service.feedback_revision!=leave_feedback&&service.feedback_error))leaving_party=0;
 // The party follows its host: the host never leaves it by changing server, and a member still on the server the host left has the lobby time to follow.
 const social_party_member* own_member=own_party?party_member(own_party,d->self_id):NULL;
 // Accepted during a game on another server: they come over once that game is over.
 {static social_id auto_joined;if(!own_party)auto_joined=0;else if(own_member&&own_member->joining&&own_party->id!=auto_joined&&env->usr->gdata.conn==DISCONNECTED&&!game_singleplayer_active()){auto_joined=own_party->id;join_social_server(own_party->server);show_toast(LocalizeText("TEXT_PLAY_ACCEPTED"),false);}}
 // A member playing on another server stays in the party: the server counts those games and ends the membership
 // after too many (backend party.go), so nothing is left here.
 (void)leaving_party;(void)leave_feedback;
 if(play_observation_account!=d->self_id){play_observation_count=0;play_observation_account=d->self_id;play_responding=0;}
 if(play_responding&&service.feedback_revision!=play_response_revision)play_responding=0;
 for(size_t i=0;i<d->play_request_count;i++){const social_play_request* r=&d->play_requests[i];play_observation* seen=NULL;for(size_t j=0;j<play_observation_count;j++)if(play_observations[j].id==r->id){seen=&play_observations[j];break;}if(!seen){if(play_observation_count==128){memmove(play_observations,play_observations+1,127*sizeof(*play_observations));play_observation_count--;}seen=&play_observations[play_observation_count++];*seen=(play_observation){.id=r->id,.status=r->status};}
  // A request survives its host dying or changing server, and the requester playing elsewhere: only the requester's Cancel ends it.
  if(r->requester!=d->self_id)continue;
  if(play_requested_user==r->recipient&&r->id>play_requested_after&&igGetTime()<play_requested_until)seen->pending_seen=true;
  if(r->status==0){seen->pending_seen=true;continue;}
  if(seen->handled||!seen->pending_seen)continue;seen->handled=true;if(play_requested_user==r->recipient)play_requested_user=0;
  if(r->status==1){if(env->usr->gdata.conn==DISCONNECTED&&!game_singleplayer_active()&&time(NULL)<r->connect_by){join_social_server(r->server);show_toast(LocalizeText("TEXT_PLAY_ACCEPTED"),false);}else if((env->usr->gdata.conn==CONNECTED||env->usr->gdata.conn==CONNECTING)&&!strcmp(env->usr->usrs.ipv4,r->server))show_toast(LocalizeText("TEXT_PLAY_ACCEPTED"),false);else if(env->usr->gdata.conn!=DISCONNECTED)show_toast(LocalizeText("TEXT_PLAY_ACCEPTED_LATER"),false);else show_toast(LocalizeText("TEXT_PLAY_CANCELLED"),true);}
  else show_toast(LocalizeText(r->status==2?"TEXT_PLAY_DENIED":r->status==3?"TEXT_PLAY_EXPIRED":"TEXT_PLAY_CANCELLED"),r->status==4);
 }
}
static void draw_play_requests(void){
 const social_snapshot* d=social_service_get(&service);if(!d->available||!social_env)return;const social_profile* me=social_get_profile(d,d->self_id);if(!me||account_suspended(me))return;
 ImGuiViewport* viewport=igGetMainViewport();float y=play_request_y>0?play_request_y:viewport->WorkPos.y+igGetStyle()->WindowPadding.y+igGetTextLineHeightWithSpacing()+8;
 for(size_t i=0;i<d->play_request_count;i++){const social_play_request* r=&d->play_requests[i];if(r->recipient!=d->self_id||r->status!=0||time(NULL)>=r->expires||social_env->usr->gdata.conn!=CONNECTED||strcmp(social_env->usr->usrs.ipv4,r->server))continue;
  char name[64],title[160],timer[64];snprintf(name,sizeof(name),"##play_request_%u",r->id);snprintf(title,sizeof(title),LocalizeText("TEXT_PLAY_REQUEST_FROM"),name_of(d,r->requester));snprintf(timer,sizeof(timer),LocalizeText("TEXT_PLAY_REQUEST_TIMER"),(int)(r->expires-time(NULL)));
  float width=fminf(360,viewport->WorkSize.x-20);igSetNextWindowPos((ImVec2){viewport->WorkPos.x+(viewport->WorkSize.x-width)*.5f,y},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width,115},ImGuiCond_Always);
  if(igBegin(name,NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing)){centered_heading(title,(ImVec4){.9f,.94f,1,1});centered_heading(timer,(ImVec4){1,.65f,.25f,1});float buttons=action_width(LocalizeText("TEXT_ACCEPT_89713B9C"))+action_width(LocalizeText("TEXT_REJECT_AB604A36"))+igGetStyle()->ItemSpacing.x;ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-buttons)*.5f));igBeginDisabled(play_responding==r->id||social_env->usr->gdata.conn!=CONNECTED||strcmp(social_env->usr->usrs.ipv4,r->server));bool accept=colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"),true);igSameLine(0,-1);bool deny=colored_action(LocalizeLabel("TEXT_REJECT_AB604A36"),false);if((accept||deny)&&run((social_command){.action=SOCIAL_RESPOND_PLAY,.item_id=r->id,.value=accept})){play_responding=r->id;play_response_revision=service.feedback_revision;}igEndDisabled();}igEnd();y+=123;
 }
}
// The party a player asked to join, on the title screen while the host has not answered: only the host,
// the server the host is on (or was on last) and Cancel; nothing about the members or their game.
static void draw_waiting_party(void){
 const social_snapshot* d=social_service_get(&service);if(!d->available||!social_env||social_env->usr->gdata.curr_screen==PLAYING)return;
 const social_play_request* r=own_waiting_request(d);if(!r)return;
 static social_id cancelling;if(cancelling==r->id)return;
 const social_profile* host=social_get_profile(d,r->recipient);char title[120],server[96];
 snprintf(title,sizeof(title),LocalizeText("TEXT_PARTY_TITLE"),host?host->handle:"unknown-user");snprintf(server,sizeof(server),LocalizeText("TEXT_PLAY_HOST_SERVER"),r->server[0]?r->server:"-");
 ImGuiViewport* viewport=igGetMainViewport();float width=fminf(320,viewport->WorkSize.x-32);
 igSetNextWindowPos((ImVec2){viewport->WorkPos.x+(viewport->WorkSize.x-width)*.5f,viewport->WorkPos.y+igGetStyle()->WindowPadding.y+igGetTextLineHeightWithSpacing()+8},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width,0},ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
 if(igBegin("##waiting_party",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_AlwaysAutoResize)){
  centered_heading(title,(ImVec4){.9f,.94f,1,1});centered_heading(LocalizeText("TEXT_PLAY_WAITING_HOST"),(ImVec4){1,.65f,.25f,1});centered_heading(server,(ImVec4){.75f,.8f,.86f,1});
  const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(cancel))*.5f));
  if(colored_action(cancel,false)&&run((social_command){.action=SOCIAL_CANCEL_PLAY,.item_id=r->id})){cancelling=r->id;play_requests_quiet(d,r->id);}
 }igEnd();igPopStyleVar(1);
}
// The pending-update notice: a centred card with an accent bar, a pulsing refresh badge, the title, the
// message and one wide OK. Social Theme colours and edge spacing; Enter or Escape also close it.
static void draw_system_update_popup(const char* message){
  if(!igIsPopupOpen_Str("##system_update_warning",0))return;
  ImGuiStyle saved=ui_social_theme_begin();ImGuiStyle* s=igGetStyle();
  ImGuiViewport* vp=igGetMainViewport();float width=fminf(400,vp->WorkSize.x-24);
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+vp->WorkSize.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){width,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,20}));igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,14);
  igPushStyleColor_Vec4(ImGuiCol_ModalWindowDimBg,(ImVec4){0,0,0,.55f});
  if(igBeginPopupModal("##system_update_warning",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize)){
    const ImVec4 amber={1,.74f,.24f,1};ImDrawList* draw=igGetWindowDrawList();ImVec2 wp,ws;igGetWindowPos(&wp);igGetWindowSize(&ws);
    ImDrawList_AddRectFilled(draw,wp,(ImVec2){wp.x+ws.x,wp.y+4},igGetColorU32_Vec4(amber),14,ImDrawFlags_RoundCornersTop);
    float t=(float)igGetTime(),pulse=.5f+.5f*sinf(t*2.6f),radius=24;ImVec2 cursor;igGetCursorScreenPos(&cursor);ImVec2 room;igGetContentRegionAvail(&room);
    ImVec2 c={cursor.x+room.x*.5f,cursor.y+radius+2+pulse*2};
    ImDrawList_AddCircleFilled(draw,c,radius+5+pulse*3,igGetColorU32_Vec4((ImVec4){amber.x,amber.y,amber.z,.10f+.08f*pulse}),40);
    ImDrawList_AddCircleFilled(draw,c,radius,igGetColorU32_Vec4((ImVec4){amber.x,amber.y,amber.z,.18f}),40);
    ImDrawList_AddCircle(draw,c,radius,igGetColorU32_Vec4((ImVec4){amber.x,amber.y,amber.z,.85f}),40,2);
    const char* glyph="\ue984";float glyph_size=igGetFontSize()*1.6f;ImVec2 gs;igPushFont(igGetFont(),glyph_size);igCalcTextSize(&gs,glyph,NULL,false,-1);igPopFont();
    ImDrawList_AddText_FontPtr(draw,igGetFont(),glyph_size,(ImVec2){c.x-gs.x*.5f,c.y-gs.y*.5f},igGetColorU32_Vec4(amber),glyph,NULL,0,NULL);
    igDummy((ImVec2){1,radius*2+12});
    ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
    if(bold)igPushFont(bold,bold->LegacySize*1.25f);centered_heading(LocalizeText("TEXT_SYSTEM_UPDATE_TITLE"),amber);if(bold)igPopFont();
    igDummy((ImVec2){1,2});centered_heading(message[0]?message:LocalizeText("TEXT_SYSTEM_UPDATE_PENDING"),s->Colors[ImGuiCol_Text]);igDummy((ImVec2){1,8});
    const char* ok=LocalizeLabel("TEXT_OK_565339BC");float bw=fmaxf(140,action_width(ok)+24);igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-bw)*.5f));
    igPushStyleColor_Vec4(ImGuiCol_Button,s->Colors[ImGuiCol_ButtonHovered]);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){12,9});
    bool close=ui_social_theme_button(ok,(ImVec2){bw,0})||igIsKeyPressed_Bool(ImGuiKey_Enter,false)||igIsKeyPressed_Bool(ImGuiKey_KeypadEnter,false)||igIsKeyPressed_Bool(ImGuiKey_Escape,false);
    igPopStyleVar(1);igPopStyleColor(1);if(close)igCloseCurrentPopup();
    igEndPopup();
  }
  igPopStyleColor(1);igPopStyleVar(2);ui_social_theme_end(saved);
}
static void draw_clan_signals(void);
static void draw_interaction(void);
static void render_toasts_body(void);
// In the player's UI font and size (2026-11-23): toasts and the popups drawn here fell back to the monospace face.
void ui_social_render_toasts(void) {
  ImFont* font=social_env?social_env->usr->imgui_data.regular_font[social_env->usr->usrs.ui_font_size]:NULL;if(font)igPushFont(font,font->LegacySize);
  render_toasts_body();
  if(font)igPopFont();
}
static void render_toasts_body(void) {
  watch_clan_events();confetti_draw();reward_fx_draw();chest_fx_draw();
  draw_clan_signals();draw_interaction();chat_voice_frame();
  draw_play_requests();
  draw_waiting_party();
  draw_party_windows();
  // The System Update notice never shows in a game (connecting, playing, or singleplayer): it waits for the
  // menu, and one already open when a game starts closes and comes back once the game is over.
  {const social_snapshot* data=social_service_get(&service);static char warned_update[64],warning_message[sizeof(data->system_update_message)];
   bool in_game=game_singleplayer_active()||(social_env&&(social_env->usr->gdata.conn!=DISCONNECTED||social_env->usr->gdata.curr_screen==PLAYING));
   if(in_game){
     if(igIsPopupOpen_Str("##system_update_warning",0)){warned_update[0]=0;
       if(igBeginPopupModal("##system_update_warning",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)){igCloseCurrentPopup();igEndPopup();}}
   }else{
     if(data->system_update_id[0]&&data->system_update_until>time(NULL)&&strcmp(warned_update,data->system_update_id)){
       snprintf(warned_update,sizeof(warned_update),"%s",data->system_update_id);
       snprintf(warning_message,sizeof(warning_message),"%s",data->system_update_message);
       igOpenPopup_Str("##system_update_warning",0);
     }
     draw_system_update_popup(warning_message);
   }}
  if(verification_hint_until>igGetTime()){
    ImGuiViewport* vp=igGetMainViewport();const char* text=LocalizeText("SERVER_VERIFY_FEATURE");ImVec2 size;float wrap=fmaxf(1,fminf(360,vp->Size.x-36));igCalcTextSize(&size,text,NULL,false,wrap);
    ImVec2 min={fmaxf(vp->Pos.x+8,fminf(verification_hint_pos.x,vp->Pos.x+vp->Size.x-size.x-24)),verification_hint_pos.y},max={min.x+size.x+16,min.y+size.y+12};ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(vp);
    ImDrawList_AddRectFilled(draw,min,max,igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_WindowBg]),4,0);ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){min.x+8,min.y+6},0xff40a6ff,text,NULL,wrap,NULL);
    if(igIsMouseHoveringRect(min,max,false)){verification_hint_until=igGetTime()+.25;igSetMouseCursor(ImGuiMouseCursor_Hand);igGetIO_Nil()->WantCaptureMouse=true;if(igIsMouseClicked_Bool(0,false)){request_verification();verification_hint_until=0;}}
  }
  double now=mg_millis()/1000.0;
  for(int i=0;i<toast_count;) {
    if(now-toasts[i].started>=5) {memmove(toasts+i,toasts+i+1,(--toast_count-i)*sizeof(toasts[0]));}
    else i++;
  }
  ImGuiViewport* viewport=igGetMainViewport();float y=viewport->Pos.y+18;
  for(int i=0;i<toast_count;i++) {
    action_toast* toast=&toasts[i];double age=now-toast->started;
    float alpha=age<.15?(float)(age/.15):age>4?(float)(5-age):1;
    ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(viewport);
    float wrap=fmaxf(1,fminf(520,viewport->Size.x-78));ImVec2 size,glyph;
    igCalcTextSize(&size,toast->text,NULL,false,wrap);igCalcTextSize(&glyph,"i",NULL,false,-1);
    float width=size.x+58,height=fmaxf(20,size.y)+20;
    ImVec2 min={viewport->Pos.x+(viewport->Size.x-width)*.5f,y},max={min.x+width,y+height};
    if(toast->verify&&igIsMouseHoveringRect(min,max,false)){igSetMouseCursor(ImGuiMouseCursor_Hand);igGetIO_Nil()->WantCaptureMouse=true;if(igIsMouseClicked_Bool(0,false)){request_verification();toast->started=now-5;}}
    ImVec4 bg=igGetStyle()->Colors[ImGuiCol_WindowBg];bg.w=.94f*alpha;
    ImDrawList_AddRectFilled(draw,min,max,igColorConvertFloat4ToU32(bg),8,0);
    ImVec2 center={min.x+23,y+height*.5f};
    ImDrawList_AddCircleFilled(draw,center,9,igColorConvertFloat4ToU32((ImVec4){toast->error?1:.3f,toast->error?.35f:.65f,toast->error?.35f:1,alpha}),20);
    ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-glyph.x*.5f,center.y-glyph.y*.5f},igColorConvertFloat4ToU32((ImVec4){1,1,1,alpha}),"i",NULL);
    ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){min.x+44,y+(height-size.y)*.5f},igColorConvertFloat4ToU32((ImVec4){1,1,1,alpha}),toast->text,NULL,wrap,NULL);
    y+=height+8;
  }
}
void ui_social_set_anonymous(bool anonymous){anonymous_play=anonymous;}
// The snake being played, and the one that just died: the connection outlives
// it for a moment, which is not playing any more. The game replaces a dying
// snake's id with -1, so the last real one is kept here.
static int last_live_snake,dead_snake_id;
void ui_social_record_death(tenv* env){ui_social_record_finish(env,true);}
void ui_social_record_finish(tenv* env,bool died) {
 if(!env||!env->usr||game_singleplayer_active()||game_showcase_active()||settings_benchmark_active())return;
 game_data* game=&env->usr->gdata;
 died=died||game->result_death_seen;
 if(game->own_kills.finished||(!game->result_snake&&!last_live_snake))return;
 const social_snapshot* d=social_service_get(&service);
 social_id owner=game->result_owner?game->result_owner:service.session.user_id;
 if(!owner||!service.state)return;
 social_profile presence={.session_started=game->result_started?game->result_started:session_started,.snake_id=game->result_snake?game->result_snake:(social_id)last_live_snake,.score=game->data.score,.kills=game->data.kills,.game_died=died,.game_seconds=(int64_t)game->data.play_etm,.anonymous=anonymous_play};
 snprintf(presence.game_id,sizeof(presence.game_id),"%s",game->result_game_id);
 snprintf(presence.server,sizeof(presence.server),"%s",game->result_server[0]?game->result_server:env->usr->usrs.ipv4);
 game_web_nickname(presence.snake_name,env->usr->usrs.nickname);
 if(died){follow_deaths(d);if(!game->result_social_death_seen){deaths++;game->result_social_death_seen=true;}presence.deaths=deaths;}
 if(run((social_command){.action=SOCIAL_FINISH_GAME,.user_id=owner,.presence=presence})){
  game->own_kills.finished=true;was_playing=false;if(died)dead_snake_id=presence.snake_id;
 }else show_toast(LocalizeText("TEXT_STATS_UPDATE_FAILED"),true);
}
// "Killed by" on the ranking cards: each kill of the player's is matched to the snake seen dying nearest the
// player's body around that moment (as the killcam does), and a big one (a ranking card is 50 000 and up) is
// reported with its name and score. Matched once the death has had time to arrive too.
#define REPORT_KILL_MIN_SCORE 45000
// The Gameplay Recording tip: in every 10th game (the 1st, 11th, 21st...) with a kill of a 4000+ snake, for a
// player who never turned recording on.
#define RECORD_TIP_MIN_SCORE 4000
static void record_tip(tenv* env,int victim_score){
  static bool counted_this_game;user_settings* usrs=&env->usr->usrs;
  if(env->usr->gdata.conn!=CONNECTED){counted_this_game=false;return;}
  if(usrs->kill_cam)usrs->kill_cam_ever_enabled=true;
  if(victim_score<RECORD_TIP_MIN_SCORE||counted_this_game||usrs->kill_cam_ever_enabled)return;
  counted_this_game=true;
  if(usrs->record_tip_games++%10==0)show_toast(LocalizeText("TEXT_RECORDING_TIP"),false);
  save_user_settings(usrs);
}
static void report_kills(tenv* env){
 record_tip(env,-1);
 if(game_singleplayer_active())return;
  double at;game_data* game=&env->usr->gdata;
  while(server_next_own_kill(server_clock()-.6,&at)){
    if(game->conn!=CONNECTED)continue;
    const snake* me=NULL;for(int i=0;i<tdarray_length(game->data.snakes);i++)if(game->data.snake_id>=0&&game->data.snakes[i].id==game->data.snake_id)me=&game->data.snakes[i];
    if(!me)continue;
    server_death deaths[32];int count=server_recent_deaths(at-1.0,deaths,32),best=-1;float best_distance=400.f*400.f;
    for(int k=0;k<count;k++){
      if(deaths[k].time>at+.6)continue;
      float dx=deaths[k].x-(me->xx+me->fx),dy=deaths[k].y-(me->yy+me->fy),nearest=dx*dx+dy*dy;
      for(int j=0;me->pts&&j<tdarray_length(me->pts);j++){dx=deaths[k].x-(me->pts[j].xx+me->pts[j].fx);dy=deaths[k].y-(me->pts[j].yy+me->pts[j].fy);if(dx*dx+dy*dy<nearest)nearest=dx*dx+dy*dy;}
      if(nearest<best_distance){best_distance=nearest;best=k;}
    }
    if(best>=0)record_tip(env,deaths[best].score);
    const social_snapshot* d=social_service_get(&service);
    if(!d->available||!d->self_id)continue;
    if(best<0||deaths[best].score<REPORT_KILL_MIN_SCORE||!deaths[best].nick[0])continue;
    social_profile context={.anonymous=hidden_game,.incognito=server_incognito(),.snake_id=(uint32_t)game->data.snake_id};
    snprintf(context.server,sizeof(context.server),"%s",env->usr->usrs.ipv4);
    run((social_command){.action=SOCIAL_REPORT_KILL,.text=deaths[best].nick,.value=deaths[best].score,.presence=context});
  }
}
// Incognito clanmates and Play Together partners: the game server shows them
// as a nameless snake in a random skin. Social carries their real name, skin
// and cosmetic, and their snake is drawn with those here.
static void show_incognito_players(tenv* env) {
  game_data* game=&env->usr->gdata;if(game->conn!=CONNECTED)return;
  const social_snapshot* d=social_service_get(&service);
  for(size_t i=0;i<d->user_count;i++) {
    const social_profile* p=&d->users[i];if(!p->incognito||!clan_present(env,p))continue;
    for(int k=0;k<tdarray_length(game->data.snakes);k++) {
      snake* o=&game->data.snakes[k];if(o->id!=(int)p->snake_id)continue;
      snprintf(o->nk,sizeof(o->nk),"%s",p->snake_name);
      o->accessory=(uint8_t)p->real_accessory;
      int length=0;for(const char* c=p->real_skin;*c&&length<MAX_SKIN_CODE_LEN;c++){int id=get_cg_id(game,*c);o->cusk_data[length++]=(uint8_t)skin_color_group(id);}
      if(length){o->cusk_len=length;o->cusk=true;}
      else{o->cusk=false;o->cusk_len=0;o->cv=p->real_default_skin>=0&&p->real_default_skin<NUM_DEFAULT_SKINS?p->real_default_skin:SKIN_FALLBACK_COLOR;}
      break;
    }
  }
}
// The clan signal sound, app/res/sfx/clan_signal.mp3: the same for all three
// signals, sent or heard, and at most once in five seconds.
static void signal_beep(void) {
  static double played=-100;
  if(igGetTime()-played<5)return;played=igGetTime();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  // MP3 needs the media player interface; the file is opened anew each time so it starts from the top.
  mciSendStringA("close vlither_clan_signal",NULL,0,NULL);
  if(!mciSendStringA("open \"app\\res\\sfx\\clan_signal.mp3\" type mpegvideo alias vlither_clan_signal",NULL,0,NULL))mciSendStringA("play vlither_clan_signal",NULL,0,NULL);
#endif
}
// The Clan Signals menu: its hotkey opens and closes it; while it is open the
// number keys choose a signal and no game hotkey reacts. For clan members,
// and for everyone in a party whose host is a VIP member (the signals then go
// to the party and to the sender's clan members); a party of any other host has none.
// The fourth and fifth, Fake Detected and Attack, open a second page: every
// other snake on the screen that is no clanmate gets a key of its own, 0 to 9
// and then a to z, shown in the list and on its head. Pressing it marks that
// snake [FAKE] or [TARGET] for everyone the signal reaches.
static const char* const signal_texts[6]={"","TEXT_SIGNAL_HELP","TEXT_SIGNAL_COME","TEXT_SIGNAL_DANGER","TEXT_SIGNAL_FAKE","TEXT_SIGNAL_ATTACK"};
// Signal colours by meaning (user, 2026-11-23; they looked random before): Help me! blue, Come Here green, Danger
// amber, Fake Detected purple, Attack / [TARGET] red; the Clone Skin page's light blue last. Menus, rings, edge marks,
// toasts and the [FAKE]/[TARGET] tags all take them from here (and minimap_signal from the same values).
static const ImU32 signal_colors[7]={0,0xffffa64d,0xff84dc3d,0xff20b0ff,0xffff7bb5,0xff4d4dff,0xffffd060};
ImU32 ui_social_signal_color(int kind){return kind>=0&&kind<7?signal_colors[kind]:0xffffffff;}
// Each signal's icon from the game's own icon font: lifebuoy, map pin, warning, eye blocked, target.
static const ImWchar signal_icons[6]={0,0xe941,0xe947,0xea07,0xe9d1,0xe9b3};
enum{CLONE_MENU=6};
enum{FAKE_KEYS=36};
// The snake on each key, -1 for a free one. A snake keeps its key while it stays on the screen.
static int fake_slots[FAKE_KEYS];
static char fake_key_char(int slot){return (char)(slot<10?'0'+slot:'a'+slot-10);}
static ImVec2 snake_on_screen(const game_data* game,const snake* o) {
  ImGuiViewport* viewport=igGetMainViewport();
  return (ImVec2){viewport->Pos.x+(o->xx+o->fx-game->data.view_xx)*game->data.gsc+viewport->Size.x*.5f,viewport->Pos.y+(o->yy+o->fy-game->data.view_yy)*game->data.gsc+viewport->Size.y*.5f};
}
static const snake* fake_slot_snake(const game_data* game,int slot) {
  for(int k=0;fake_slots[slot]>=0&&k<tdarray_length(game->data.snakes);k++)if(game->data.snakes[k].id==fake_slots[slot])return &game->data.snakes[k];
  return NULL;
}
static void fake_slots_update(tenv* env) {
  game_data* game=&env->usr->gdata;ImGuiViewport* viewport=igGetMainViewport();
  bool keeps[FAKE_KEYS]={0};
  for(int k=0;k<tdarray_length(game->data.snakes);k++) {
    const snake* o=&game->data.snakes[k];ImVec2 at=snake_on_screen(game,o);
    // Never the player's own snake, nor (for a signal) a clanmate's or a party member's.
    if(o->dead||o->id==game->data.snake_id||(fake_menu!=CLONE_MENU&&ui_social_clanmate_snake(env,o->id))||at.x<viewport->Pos.x||at.y<viewport->Pos.y||at.x>viewport->Pos.x+viewport->Size.x||at.y>viewport->Pos.y+viewport->Size.y)continue;
    int slot=-1;for(int s=0;s<FAKE_KEYS;s++)if(fake_slots[s]==o->id)slot=s;
    for(int s=0;slot<0&&s<FAKE_KEYS;s++)if(fake_slots[s]<0&&!keeps[s]){fake_slots[s]=o->id;slot=s;}
    if(slot>=0)keeps[slot]=true;
  }
  for(int s=0;s<FAKE_KEYS;s++)if(!keeps[s])fake_slots[s]=-1;
}
// Clone Skin: the skin the snake wears goes into My Skins as "<its name>'s Cloned Skin".
static void clone_snake_skin(tenv* env,int snake_id) {
  game_data* game=&env->usr->gdata;signal_menu_open=false;fake_menu=0;
  for(int k=0;k<tdarray_length(game->data.snakes);k++) {
    const snake* o=&game->data.snakes[k];if(o->id!=snake_id)continue;
    // The name is cut so that the whole of it fits a saved skin's name.
    char name[32];if(o->nk[0])snprintf(name,sizeof(name),LocalizeText("TEXT_CLONE_SKIN_NAME"),o->nk);else snprintf(name,sizeof(name),"%s",LocalizeText("TEXT_CLONE_SKIN_NAMELESS"));
    int result=ui_skin_editor_add_saved(env,name,o->cusk_data,o->cusk?o->cusk_len:0,o->cv,o->accessory);
    char said[128];snprintf(said,sizeof(said),LocalizeText(result>0?"TEXT_CLONE_SKIN_SAVED":result==0?"TEXT_CLONE_SKIN_KNOWN":"TEXT_CLONE_SKIN_FULL"),name);show_toast(said,result<0);
    return;
  }
}
static void send_signal(int choice,social_id target) {
  signal_sending=choice;signal_target=target;signal_token=(long long)mg_millis()+1;signal_until=igGetTime()+2;presence_force=true;signal_menu_open=false;fake_menu=0;
  own_signal_kind=choice;own_signal_time=igGetTime();signal_beep();
  char sent[96];snprintf(sent,sizeof(sent),LocalizeText("TEXT_SIGNAL_SENT"),LocalizeText(signal_texts[choice]));show_toast(sent,false);
}
static bool signals_available(const social_snapshot* d) {
  if(!d->available||hidden_game)return false;
  const social_party* party=user_party(d,d->self_id);
  // Every party has signals since 2026-11-23 (a VIP host's only before).
  return party!=NULL||game_clan_member(d);
}
bool ui_social_signals_available(void){return signals_available(social_service_get(&service));}
#include "interaction_game.inc"
#include "interaction_config.inc"

static void clan_signal_keys(tenv* env) {
  game_data* game=&env->usr->gdata;bool playing=!game_singleplayer_active()&&game->curr_screen==PLAYING&&game->conn==CONNECTED;
  if(!playing){signal_menu_open=signal_keys_held=false;fake_menu=0;return;}
  // The recording controls are open: the keys go to them.
  if((outside_capture||interaction_menu_open||interaction_key_held!=GLFW_KEY_UNKNOWN)&&!signal_menu_open)return;
  // A key the menu takes (a choice, a snake's key, ESC, its own hotkey) stays the menu's
  // until it is let go: closing the menu must not hand that same press to Quit, Restart or any other hotkey.
  if(signal_menu_open)signal_keys_held=true;
  else if(signal_keys_held){bool down=hotkey_binding_down(env,GLFW_KEY_ESCAPE)||hotkey_binding_down(env,env->usr->usrs.team_menu_hotkey.key)||hotkey_binding_down(env,env->usr->usrs.clone_skin_hotkey.key);
    for(int key=GLFW_KEY_0;key<=GLFW_KEY_Z&&!down;key++)if(key<=GLFW_KEY_9||key>=GLFW_KEY_A)down=hotkey_binding_down(env,key);
    signal_keys_held=down;}
  const social_snapshot* d=social_service_get(&service);
  bool typing=igGetIO_Nil()->WantTextInput||igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)||keyboard_focus_frame>=igGetFrameCount()-1;
  if(!typing&&hotkey_binding_pressed(env,env->usr->usrs.team_menu_hotkey.key)) {
    // Without a clan or a VIP member's party the key does nothing at all.
    signal_menu_open=!signal_menu_open&&signals_available(d);fake_menu=0;signal_menu_since=igGetTime();
    return;
  }
  // Clone Skin, for VIP members: its hotkey opens the snake page on its own, and closes it.
  if(!typing&&hotkey_binding_pressed(env,env->usr->usrs.clone_skin_hotkey.key)&&!(signal_menu_open&&fake_menu!=CLONE_MENU)) {
    if(signal_menu_open){signal_menu_open=false;fake_menu=0;}
    else if(ui_social_vip_state()==1){signal_menu_open=true;fake_menu=CLONE_MENU;signal_menu_since=igGetTime();for(int s=0;s<FAKE_KEYS;s++)fake_slots[s]=-1;fake_slots_update(env);}
    return;
  }
  if(!signal_menu_open)return;
  if(hotkey_binding_pressed(env,GLFW_KEY_ESCAPE)||igGetTime()-signal_menu_since>=8||igGetTime()<signal_menu_since){signal_menu_open=false;fake_menu=0;return;}
  if(fake_menu) {
    // The keys as they stood on the screen when the press came, then brought up to date.
    for(int slot=0;slot<FAKE_KEYS;slot++)if(fake_slots[slot]>=0&&hotkey_binding_pressed(env,slot<10?GLFW_KEY_0+slot:GLFW_KEY_A+slot-10)){if(fake_menu==CLONE_MENU)clone_snake_skin(env,fake_slots[slot]);else send_signal(fake_menu,(social_id)fake_slots[slot]);return;}
    fake_slots_update(env);
    return;
  }
  for(int choice=1;choice<=3;choice++)if(hotkey_binding_pressed(env,GLFW_KEY_0+choice)){send_signal(choice,0);return;}
  for(int choice=4;choice<=5;choice++)if(hotkey_binding_pressed(env,GLFW_KEY_0+choice)){fake_menu=choice;signal_menu_since=igGetTime();for(int s=0;s<FAKE_KEYS;s++)fake_slots[s]=-1;fake_slots_update(env);return;}
}
// Marks for what is out of view (a clanmate's signal, a [TARGET] snake) slide along a circle around
// the middle of the screen instead of along the window's edges, where they would sit on the leaderboard,
// the minimap and the rest of the interface. Its radius is a share of the window's smaller side.
static float tracker_radius(const ImGuiViewport* viewport){return fminf(viewport->Size.x,viewport->Size.y)*.36f;}
// The arrow for something out of view, on the circle around the middle of the screen (tracker_radius) and pointing at
// it: [TARGET] snakes and the Streamer Radar's streamer use this one. A navigation pointer with a notch at its back, a
// soft glow of its colour and a dark rim, so it reads on any background; it breathes a little. The label sits behind it,
// towards the middle. dx, dy: the direction (any length); alpha fades the whole of it; scale sizes the arrow (1: 32 px
// long; [TARGET] uses .43, the Streamer Radar its own setting, 43% by default). The label keeps its size.
static void tracker_arrow(ImDrawList* draw,const ImGuiViewport* viewport,float dx,float dy,ImU32 color,const char* label,float alpha,float scale){
  float span=sqrtf(dx*dx+dy*dy);if(span<1e-6f||alpha<=0)return;dx/=span;dy/=span;alpha=fminf(alpha,1);
  ImVec2 centre={viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f};
  float beat=.5f+.5f*sinf((float)igGetTime()*5),radius=tracker_radius(viewport)+beat*5*scale,length=32*scale,wing=19*scale;
  ImVec2 at={centre.x+dx*radius,centre.y+dy*radius},side={-dy,dx};
  ImVec2 points[4]={{at.x+dx*length,at.y+dy*length},{at.x-dx*length*.55f+side.x*wing,at.y-dy*length*.55f+side.y*wing},
                    {at.x-dx*length*.2f,at.y-dy*length*.2f},{at.x-dx*length*.55f-side.x*wing,at.y-dy*length*.55f-side.y*wing}};
  ImU32 rgb=color&0x00ffffff,a=(ImU32)(alpha*((color>>24)&255));
  // The glow: the same shape a little larger, faint, twice.
  ImVec2 middle={(points[0].x+points[1].x+points[2].x+points[3].x)*.25f,(points[0].y+points[1].y+points[2].y+points[3].y)*.25f};
  for(int g=2;g>=1;g--){float grow=1+g*(.22f+.08f*beat);ImVec2 halo[4];for(int k=0;k<4;k++)halo[k]=(ImVec2){middle.x+(points[k].x-middle.x)*grow,middle.y+(points[k].y-middle.y)*grow};
    ImDrawList_AddConcavePolyFilled(draw,halo,4,rgb|((a*(g==2?28:55)/255)<<24));}
  ImDrawList_AddConcavePolyFilled(draw,points,4,rgb|a<<24);
  // A lighter half, for a little depth, then the rim.
  ImDrawList_AddTriangleFilled(draw,points[0],points[1],points[2],0x00ffffff|((a*55/255)<<24));
  ImDrawList_AddPolyline(draw,points,4,(a*210/255)<<24,ImDrawFlags_Closed,fmaxf(1,2*scale));
  if(!label||!label[0])return;
  float label_height=igGetFontSize()*.85f;ImVec2 size;ImFont_CalcTextSizeA(&size,igGetFont(),label_height,FLT_MAX,0,label,NULL,NULL);
  // Clear of the arrow's back whatever the direction: as far again as the box's own half-extent along it.
  float half_w=size.x*.5f+6,half_h=size.y*.5f+3,edge=fminf(fabsf(dx)>1e-3f?half_w/fabsf(dx):1e9f,fabsf(dy)>1e-3f?half_h/fabsf(dy):1e9f);
  float away=length*.55f+wing*.5f+10+edge;
  ImVec2 text={at.x-dx*away-size.x*.5f,at.y-dy*away-size.y*.5f};
  text.x=fminf(fmaxf(text.x,viewport->Pos.x+8),viewport->Pos.x+viewport->Size.x-size.x-8);text.y=fminf(fmaxf(text.y,viewport->Pos.y+6),viewport->Pos.y+viewport->Size.y-size.y-6);
  ImDrawList_AddRectFilled(draw,(ImVec2){text.x-6,text.y-3},(ImVec2){text.x+size.x+6,text.y+size.y+3},(a*192/255)<<24,5,0);
  ImDrawList_AddRect(draw,(ImVec2){text.x-6,text.y-3},(ImVec2){text.x+size.x+6,text.y+size.y+3},rgb|((a*120/255)<<24),5,0,1);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),label_height,text,rgb|a<<24,label,NULL,0,NULL);
}
// Drawn each frame of a game: the menu while open, and for six seconds each
// signal a clanmate sent: a ring on their snake, or a mark at the screen's
// edge towards them, with their name and the call.
// The signals menu's title: whom the signals reach.
static const char* signal_menu_title(const social_snapshot* d){
  bool party=d&&user_party(d,d->self_id)!=NULL,clan=d&&game_clan_member(d);
  return LocalizeText(party&&clan?"TEXT_SIGNAL_MENU_CLAN_PARTY":party?"TEXT_SIGNAL_MENU_PARTY":"TEXT_SIGNAL_MENU_TITLE");
}
static void signal_icon_text(ImWchar icon,char out[5]){emoji_utf8(icon,out);}
// The signals menu, centred on top (x) from top (y): SIGNAL_MENU_LIST (number chips, icons, names; Attack's row tinted
// red), _WHEEL (the five around a circle), _BAR (icons in a row, a name while the mouse is on it) or _CLASSIC (the
// first look: a text list). scale for the settings preview; hover: names follow the mouse (in the game).
static void signal_menu_draw(ImDrawList* draw,ImVec2 at,int style,const char* title,float scale,bool hover){
  ImFont* font=igGetFont();float fs=igGetFontSize()*scale,line=fs*1.45f;ImVec2 size;ImVec2 mouse=igGetIO_Nil()->MousePos;
  #define TEXT_AT(p,c,t) ImDrawList_AddText_FontPtr(draw,font,fs,(p),(c),(t),NULL,0,NULL)
  #define MEASURE(t) (ImFont_CalcTextSizeA(&size,font,fs,FLT_MAX,0,(t),NULL,NULL),size)
  if(style==SIGNAL_MENU_CLASSIC){
    char lines[5][64];float width=MEASURE(title).x;
    for(int i=0;i<5;i++){snprintf(lines[i],sizeof(lines[i]),"[%d]  %s",i+1,LocalizeText(signal_texts[i+1]));float w=MEASURE(lines[i]).x;if(w>width)width=w;}
    ImVec2 min={at.x-width*.5f-14*scale,at.y},max={min.x+width+28*scale,min.y+line*6+18*scale};
    ImDrawList_AddRectFilled(draw,min,max,0xe61c1611,6,0);ImDrawList_AddRect(draw,min,max,0xff80ff66,6,0,1.5f);
    TEXT_AT(((ImVec2){min.x+14*scale,min.y+8*scale}),0xff80ff66,title);
    for(int i=0;i<5;i++)TEXT_AT(((ImVec2){min.x+14*scale,min.y+10*scale+line*(i+1)}),signal_colors[i+1],lines[i]);
  }else if(style==SIGNAL_MENU_WHEEL){
    // The five around a circle, each name outside its own circle on a dark backing so none runs into another.
    float radius=fs*3.4f,dot=fs*1.1f;ImVec2 c={at.x,at.y+line+radius+fs*3.4f};
    TEXT_AT(((ImVec2){at.x-MEASURE(title).x*.5f,at.y}),0xffd0d6dd,title);
    ImDrawList_AddCircleFilled(draw,c,radius+dot+4*scale,0xdd1c1611,48);ImDrawList_AddCircle(draw,c,radius+dot+4*scale,0xff3c3229,48,1.5f);
    for(int i=0;i<5;i++){float a=-1.5707963f+i*1.2566371f,ca=cosf(a),sa=sinf(a);ImVec2 p={c.x+ca*radius,c.y+sa*radius};ImU32 col=signal_colors[i+1];
      ImDrawList_AddCircleFilled(draw,p,dot,(col&0x00ffffff)|0x40000000,24);ImDrawList_AddCircle(draw,p,dot,col,24,i==4?2.5f:1.5f);
      char num[4];snprintf(num,sizeof(num),"%d",i+1);ImVec2 n=MEASURE(num);TEXT_AT(((ImVec2){p.x-n.x*.5f,p.y-n.y*.5f}),col,num);
      const char* name=LocalizeText(signal_texts[i+1]);float small=fs*.85f;ImVec2 t;ImFont_CalcTextSizeA(&t,font,small,FLT_MAX,0,name,NULL,NULL);
      float out=dot+fs*.9f;ImVec2 lc={p.x+ca*(out+t.x*.5f*fabsf(ca)),p.y+sa*(out+t.y*.5f*fabsf(sa))};ImVec2 lo={lc.x-t.x*.5f,lc.y-t.y*.5f};
      ImDrawList_AddRectFilled(draw,(ImVec2){lo.x-4*scale,lo.y-1},(ImVec2){lo.x+t.x+4*scale,lo.y+t.y+1},0xcc0e0b09,4*scale,0);
      ImDrawList_AddText_FontPtr(draw,font,small,lo,i==4?0xff8080ff:0xffe0e4e8,name,NULL,0,NULL);}
  }else if(style==SIGNAL_MENU_BAR){
    float cell=fs*2.4f,gap=6*scale,width=cell*5+gap*4+12*scale;ImVec2 min={at.x-width*.5f,at.y+line},max={min.x+width,min.y+cell+12*scale};
    TEXT_AT(((ImVec2){at.x-MEASURE(title).x*.5f,at.y}),0xffd0d6dd,title);
    ImDrawList_AddRectFilled(draw,min,max,0xee1c1611,10*scale,0);ImDrawList_AddRect(draw,min,max,0xff3c3229,10*scale,0,1);
    int hot=-1;
    for(int i=0;i<5;i++){ImVec2 lo={min.x+6*scale+i*(cell+gap),min.y+6*scale},hi={lo.x+cell,lo.y+cell};ImU32 col=signal_colors[i+1];
      if(hover&&mouse.x>=lo.x&&mouse.x<hi.x&&mouse.y>=lo.y&&mouse.y<hi.y)hot=i;
      if(i==4||hot==i)ImDrawList_AddRectFilled(draw,lo,hi,(col&0x00ffffff)|0x33000000,8*scale,0);ImDrawList_AddRect(draw,lo,hi,i==4?col:(col&0x00ffffff)|0x99000000,8*scale,0,1);
      char icon[5];signal_icon_text(signal_icons[i+1],icon);ImVec2 g=MEASURE(icon);TEXT_AT(((ImVec2){lo.x+(cell-g.x)*.5f,lo.y+2*scale}),col,icon);
      char num[4];snprintf(num,sizeof(num),"%d",i+1);ImVec2 n=MEASURE(num);ImDrawList_AddText_FontPtr(draw,font,fs*.8f,(ImVec2){lo.x+(cell-n.x*.8f)*.5f,hi.y-fs*.9f},col,num,NULL,0,NULL);}
    if(hot>=0){const char* name=LocalizeText(signal_texts[hot+1]);ImVec2 t=MEASURE(name);TEXT_AT(((ImVec2){at.x-t.x*.5f,max.y+4*scale}),signal_colors[hot+1],name);}
  }else{
    float chip=fs*1.15f,width=MEASURE(title).x;for(int i=0;i<5;i++){float w=chip+fs*1.6f+MEASURE(LocalizeText(signal_texts[i+1])).x;if(w>width)width=w;}
    width+=28*scale;ImVec2 min={at.x-width*.5f,at.y},max={min.x+width,min.y+line*6+14*scale};
    ImDrawList_AddRectFilled(draw,min,max,0xee1c1611,10*scale,0);ImDrawList_AddRect(draw,min,max,0xff3c3229,10*scale,0,1);
    TEXT_AT(((ImVec2){min.x+14*scale,min.y+6*scale}),0xffadA39a,title);
    ImDrawList_AddLine(draw,(ImVec2){min.x+8*scale,min.y+line+2*scale},(ImVec2){max.x-8*scale,min.y+line+2*scale},0xff3c3229,1);
    for(int i=0;i<5;i++){float y=min.y+8*scale+line*(i+1);ImU32 col=signal_colors[i+1];
      if(i==4)ImDrawList_AddRectFilled(draw,(ImVec2){min.x+6*scale,y-2*scale},(ImVec2){max.x-6*scale,y+line-2*scale},0x224d4dff,6*scale,0);
      ImVec2 c0={min.x+14*scale,y+(line-chip)*.5f-2*scale};ImDrawList_AddRectFilled(draw,c0,(ImVec2){c0.x+chip,c0.y+chip},col,4*scale,0);
      char num[4];snprintf(num,sizeof(num),"%d",i+1);ImVec2 n=MEASURE(num);TEXT_AT(((ImVec2){c0.x+(chip-n.x)*.5f,c0.y+(chip-n.y)*.5f}),0xff0d0b0b,num);
      char icon[5];signal_icon_text(signal_icons[i+1],icon);TEXT_AT(((ImVec2){c0.x+chip+8*scale,y}),col,icon);
      TEXT_AT(((ImVec2){c0.x+chip+fs*1.6f+8*scale,y}),i==4?0xff8080ff:0xffe8e8e8,LocalizeText(signal_texts[i+1]));}
  }
  #undef TEXT_AT
  #undef MEASURE
}
// The settings' live preview of a menu style (Settings -> Hotkeys): drawn into the current window at the cursor.
float ui_social_signal_menu_preview(int style,float width){
  ImVec2 at;igGetCursorScreenPos(&at);float scale=.8f,height=style==SIGNAL_MENU_WHEEL?igGetFontSize()*scale*14.8f:style==SIGNAL_MENU_BAR?igGetFontSize()*scale*6:igGetFontSize()*scale*10.5f;
  signal_menu_draw(igGetWindowDrawList(),(ImVec2){at.x+width*.5f,at.y+4},style,LocalizeText("TEXT_SIGNAL_MENU_CLAN_PARTY"),scale,false);
  igDummy((ImVec2){width,height});return height;
}
static void draw_clan_signals(void) {
  tenv* env=social_env;if(!env)return;game_data* game=&env->usr->gdata;if(game->curr_screen!=PLAYING||game->conn!=CONNECTED)return;
  const social_snapshot* d=social_service_get(&service);ImGuiViewport* viewport=igGetMainViewport();ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(viewport);
  ImFont* font=env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];if(font)igPushFont(font,font->LegacySize);
  if(signal_menu_open&&fake_menu) {
    // The snake page of Fake Detected or Attack: each snake's key on its head, and the same keys listed at the bottom, twelve to a column.
    enum{ROWS=12};char lines[FAKE_KEYS][64];int listed=0;float line=igGetTextLineHeightWithSpacing(),column=0;ImVec2 size;
    for(int slot=0;slot<FAKE_KEYS;slot++) {
      const snake* o=fake_slot_snake(game,slot);if(!o)continue;
      snprintf(lines[listed],sizeof(lines[listed]),"[%c]  %.40s",fake_key_char(slot),o->nk[0]?o->nk:"-");igCalcTextSize(&size,lines[listed],NULL,false,-1);if(size.x>column)column=size.x;listed++;
      char key[2]={fake_key_char(slot),0};float big=igGetFontSize()*1.5f;ImVec2 at=snake_on_screen(game,o);ImVec2 key_size;ImFont_CalcTextSizeA(&key_size,igGetFont(),big,FLT_MAX,0,key,NULL,NULL);
      ImVec2 box_min={at.x-key_size.x*.5f-6,at.y-key_size.y*.5f-2},box_max={at.x+key_size.x*.5f+6,at.y+key_size.y*.5f+2};
      ImDrawList_AddRectFilled(draw,box_min,box_max,0xe6000000,5,0);ImDrawList_AddRect(draw,box_min,box_max,signal_colors[fake_menu],5,0,1.5f);
      ImDrawList_AddText_FontPtr(draw,igGetFont(),big,(ImVec2){at.x-key_size.x*.5f,at.y-key_size.y*.5f},0xffffffff,key,NULL,0,NULL);
    }
    const char* title=LocalizeText(fake_menu==CLONE_MENU?"TEXT_CLONE_SKIN_TITLE":fake_menu==5?"TEXT_SIGNAL_ATTACK_TITLE":"TEXT_SIGNAL_FAKE_TITLE");const char* none=LocalizeText("TEXT_SIGNAL_FAKE_NONE");
    int columns=listed?(listed+ROWS-1)/ROWS:1,rows=listed?(listed<ROWS?listed:ROWS):1;column+=18;
    float width=column*columns-18;igCalcTextSize(&size,title,NULL,false,-1);if(size.x>width)width=size.x;igCalcTextSize(&size,none,NULL,false,-1);if(!listed&&size.x>width)width=size.x;
    ImVec2 max={viewport->Pos.x+(viewport->Size.x+width)*.5f+14,viewport->Pos.y+viewport->Size.y-24},min={max.x-width-28,max.y-line*(rows+1)-18};
    ImDrawList_AddRectFilled(draw,min,max,0xe61c1611,6,0);ImDrawList_AddRect(draw,min,max,signal_colors[fake_menu],6,0,1.5f);
    ImDrawList_AddText_Vec2(draw,(ImVec2){min.x+14,min.y+8},signal_colors[fake_menu],title,NULL);
    if(!listed)ImDrawList_AddText_Vec2(draw,(ImVec2){min.x+14,min.y+10+line},0xb3ffffff,none,NULL);
    for(int i=0;i<listed;i++)ImDrawList_AddText_Vec2(draw,(ImVec2){min.x+14+column*(i/ROWS),min.y+10+line*(i%ROWS+1)},0xffffffff,lines[i],NULL);
  } else if(signal_menu_open) {
    signal_menu_draw(draw,(ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.62f},env->usr->usrs.signal_menu_style,signal_menu_title(d),1,true);
  }
  // [TARGET] snakes are tracked while their mark lasts: a ring on the snake when it is on the screen, else a
  // mark at the screen's edge with an arrow towards it. A little smaller than a signal's. The place is the
  // snake's own when this game knows it, else where someone who hears the mark last saw it.
  // A target nobody sees any more (it died, or left everyone's view) is not shown at all until someone
  // sees it again: its last place is dropped once no new sighting has come for a few seconds, and at
  // once when that place is on this screen, where the snake would be known if it were still there.
  {ImU32 color=signal_colors[5];float beat=.5f+.5f*sinf((float)igGetTime()*7);social_id tracked[16];int tracked_count=0;
    ImVec2 centre={viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f};
    for(size_t i=0;i<d->fake_count&&tracked_count<16;i++) {
      if(d->fakes[i].kind!=5)continue;social_id id=d->fakes[i].snake;bool again=false;for(int k=0;k<tracked_count;k++)if(tracked[k]==id)again=true;if(again)continue;
      const snake* known=NULL;for(int k=0;k<tdarray_length(game->data.snakes);k++)if(game->data.snakes[k].id==(int)id&&!game->data.snakes[k].dead)known=&game->data.snakes[k];
      float x=0,y=0;bool placed=known!=NULL;if(known){x=known->xx+known->fx;y=known->yy+known->fy;}
      for(size_t k=0;!placed&&k<d->fake_count;k++)if(d->fakes[k].kind==5&&d->fakes[k].snake==id&&d->fakes[k].seen) {
        // When this sighting last changed, by this game's clock: the server keeps passing an old one on for a while.
        static struct{social_id snake;double seen_at,changed;} sightings[16];static int sighting_next;int slot=-1;
        for(int n=0;n<16;n++)if(sightings[n].snake==id)slot=n;
        if(slot<0){slot=sighting_next++%16;sightings[slot].snake=id;sightings[slot].seen_at=0;}
        if(sightings[slot].seen_at!=d->fakes[k].seen_at||igGetTime()<sightings[slot].changed){sightings[slot].seen_at=d->fakes[k].seen_at;sightings[slot].changed=igGetTime();}
        if(igGetTime()-sightings[slot].changed>=6)continue;
        x=d->fakes[k].x;y=d->fakes[k].y;placed=true;}
      if(!placed)continue;
      tracked[tracked_count++]=id;
      ImVec2 at={centre.x+(x-game->data.view_xx)*game->data.gsc,centre.y+(y-game->data.view_yy)*game->data.gsc};
      const float edge=52;bool off=at.x<viewport->Pos.x+edge||at.y<viewport->Pos.y+edge||at.x>viewport->Pos.x+viewport->Size.x-edge||at.y>viewport->Pos.y+viewport->Size.y-edge;
      // The ring fades out as the target's head nears the player's own (the middle of the screen), so that
      // it does not cover the snakes when it matters, and comes back as they part.
      if(!off){float away=sqrtf((at.x-centre.x)*(at.x-centre.x)+(at.y-centre.y)*(at.y-centre.y)),shown=fminf(fmaxf((away-200)/120,0),1);
        if(known&&shown>0)ImDrawList_AddCircle(draw,at,30+7*beat,(color&0x00ffffff)|((ImU32)((color>>24)*shown)<<24),40,3);continue;}
      // Towards it from the middle of the screen, the mark held on a circle around the middle (see tracker_radius).
      float dx=at.x-centre.x,dy=at.y-centre.y,span=sqrtf(dx*dx+dy*dy);if(span<1)continue;dx/=span;dy/=span;
      // Its tag and, when the snake is known here, its name, behind the arrow.
      char label[96];if(known&&known->nk[0])snprintf(label,sizeof(label),"%s %.40s",LocalizeText("TEXT_SIGNAL_TARGET_TAG"),known->nk);else snprintf(label,sizeof(label),"%s",LocalizeText("TEXT_SIGNAL_TARGET_TAG"));
      tracker_arrow(draw,viewport,dx,dy,color,label,1,.43f);
    }}
  // Which clanmates and party members were seen signalling, and when: a later time is a new signal.
  // The server only passes on the signals meant for this player.
#define heard signal_heard
  for(size_t i=0;i<d->user_count;i++) {
    const social_profile* p=&d->users[i];if(p->id==d->self_id||!clan_present(env,p)||!(game_clanmate(d,p)||play_pair(d,p->id)))continue;
    int slot=-1;for(int k=0;k<64;k++)if(heard[k].user==p->id)slot=k;
    // First sight of a clanmate: whatever they signalled before is old news.
    if(slot<0){slot=signal_heard_next++%64;heard[slot].user=p->id;heard[slot].at=p->signal_at;heard[slot].until=heard[slot].mark_until=0;continue;}
    if(p->signal>=1&&p->signal<=5&&p->signal_at>heard[slot].at) {
      heard[slot].kind=p->signal;heard[slot].until=igGetTime()+6;heard[slot].mark_until=igGetTime()+30;signal_beep();
      char said[160];snprintf(said,sizeof(said),LocalizeText("TEXT_SIGNAL_FROM"),p->handle,LocalizeText(signal_texts[p->signal]));show_toast(said,p->signal==3);
    }
    heard[slot].at=p->signal_at;
    if(igGetTime()>=heard[slot].until)continue;
    // Where they are: their snake when it is in view, else their last reported place.
    float x=p->x,y=p->y;for(int k=0;k<tdarray_length(game->data.snakes);k++){const snake* o=&game->data.snakes[k];if(o->id==(int)p->snake_id){x=o->xx+o->fx;y=o->yy+o->fy;break;}}
    ImVec2 at={viewport->Pos.x+(x-game->data.view_xx)*game->data.gsc+viewport->Size.x*.5f,viewport->Pos.y+(y-game->data.view_yy)*game->data.gsc+viewport->Size.y*.5f};
    const float edge=70;bool off=at.x<viewport->Pos.x+edge||at.y<viewport->Pos.y+edge||at.x>viewport->Pos.x+viewport->Size.x-edge||at.y>viewport->Pos.y+viewport->Size.y-edge;
    // Out of view: the mark is held on the circle around the middle of the screen, towards them.
    if(off){ImVec2 middle={viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f};float dx=at.x-middle.x,dy=at.y-middle.y,span=sqrtf(dx*dx+dy*dy);if(span<1)continue;
      at=(ImVec2){middle.x+dx/span*tracker_radius(viewport),middle.y+dy/span*tracker_radius(viewport)};}
    ImU32 color=signal_colors[heard[slot].kind];float pulse=.5f+.5f*sinf((float)igGetTime()*7);
    if(off)ImDrawList_AddCircleFilled(draw,at,10+4*pulse,color,24);else ImDrawList_AddCircle(draw,at,46+12*pulse,color,48,4);
    char label[160];snprintf(label,sizeof(label),LocalizeText("TEXT_SIGNAL_FROM"),p->handle,LocalizeText(signal_texts[heard[slot].kind]));
    ImVec2 size;igCalcTextSize(&size,label,NULL,false,-1);ImVec2 text={at.x-size.x*.5f,at.y-(off?34:78)};
    ImDrawList_AddRectFilled(draw,(ImVec2){text.x-6,text.y-3},(ImVec2){text.x+size.x+6,text.y+size.y+3},0xc0000000,4,0);ImDrawList_AddText_Vec2(draw,text,color,label,NULL);
  }
#undef heard
  if(font)igPopFont();
}
// This install's start, reported once a run (backend installs.go, 2026-11-23): a random ID made on the first start and
// kept in the player's folder, PC, the version and whether someone is signed in. Nothing else is sent. It waits until
// the service knows whether someone is signed in (or 15 seconds), so the report says so rightly.
#define INSTALL_ID_FILE "install_id.txt"
#ifndef APP_VERSION
#define APP_VERSION "unknown"
#endif
static bool install_id(char out[33]){
  FILE* f=userdata_fopen(INSTALL_ID_FILE,"r");if(f){char line[64]={0};bool ok=fgets(line,sizeof(line),f)!=NULL;fclose(f);line[strcspn(line,"\r\n")]=0;
    if(ok&&strlen(line)==32&&strspn(line,"0123456789abcdef")==32){memcpy(out,line,33);return true;}}
  unsigned char raw[16];if(!mg_random(raw,sizeof(raw)))return false;for(int i=0;i<16;i++)snprintf(out+i*2,3,"%02x",raw[i]);
  f=userdata_fopen(INSTALL_ID_FILE,"w");if(!f)return false;fprintf(f,"%s\n",out);fclose(f);return true;
}
static void report_launch(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  static bool sent;static double first=-1;static social_https_job* job;
  if(launch_report_again&&!job){launch_report_again=false;sent=false;first=-1;}
  if(job&&InterlockedCompareExchange(&job->done,0,0)){social_https_release(job);job=NULL;}
  if(sent)return;if(first<0)first=igGetTime();
  const social_snapshot* d=social_service_get(&service);bool known=d->available||service.auth_required;if(!known&&igGetTime()-first<15)return;
  sent=true;char id[33];if(!install_id(id))return;char url[512];if(!social_remote_address(&service,"/v1/launch",url,sizeof(url)))return;
  char body[256];snprintf(body,sizeof(body),"{\"install\":\"%s\",\"platform\":\"pc\",\"version\":\"%s\",\"signedIn\":%s}",id,APP_VERSION,d->available&&d->self_id?"true":"false");
  job=social_https_begin(url,d->available&&d->self_id?ui_social_token():NULL,body);
#endif
}
static void music_pump(const social_snapshot* d);
static void music_sync(void);
void ui_social_poll(tenv* env) {
  // A game the client was closed in reports its repository skin at the next start, once the service is up.
  {static bool skin_report_tried;if(!skin_report_tried&&env->usr->gdata.conn==DISCONNECTED&&social_service_get(&service)->available){skin_report_tried=true;ui_social_skin_game_over();}}
  report_launch();account_cards_remember(social_service_get(&service));
  social_env=env;service.chat_page=CHAT_PAGE;/* the latest messages of each chat only; more of one on request */social_service_poll(&service);show_incognito_players(env);report_kills(env);interaction_keys(env);clan_signal_keys(env);env->usr->usrs.team_menu_hotkey.active=signal_menu_open&&fake_menu!=CLONE_MENU;env->usr->usrs.clone_skin_hotkey.active=signal_menu_open&&fake_menu==CLONE_MENU;const social_snapshot* preference_data=social_service_get(&service);load_conversation_prefs(preference_data->self_id);
  music_pump(preference_data);
  if(music_rooms_active() && env->wnd) music_player_keep_playing(env->wnd->handle);
  music_sync();
  poll_play_requests(env);
  poll_party_invites(env);
  signup_claim_send(preference_data);
  static social_id achievement_notice_owner,achievement_notice_seen;if(preference_data->available){social_id latest=achievement_notice_seen;if(achievement_notice_owner!=preference_data->self_id){achievement_notice_owner=preference_data->self_id;achievement_notice_seen=0;for(size_t i=0;i<preference_data->notice_count;i++)if(preference_data->notices[i].id>achievement_notice_seen)achievement_notice_seen=preference_data->notices[i].id;latest=achievement_notice_seen;}for(size_t i=0;i<preference_data->notice_count;i++){const social_notification* notice=&preference_data->notices[i];if(notice->id>achievement_notice_seen&&notice->type==20&&!notice->read&&notification_enabled(preference_data,7))show_toast(notice->payload,false);if(notice->id>latest)latest=notice->id;}achievement_notice_seen=latest;}
  const social_message* incoming_staff=NULL;for(size_t i=0;i<preference_data->message_count;i++){const social_message* m=&preference_data->messages[i];if(m->channel==SOCIAL_STAFF&&m->target_id==preference_data->self_id&&(!incoming_staff||m->id>incoming_staff->id))incoming_staff=m;}if(incoming_staff&&!conversation_hidden(99999,incoming_staff))staff_pinned=true;
  bool chat_visible=chat_frame>=igGetFrameCount()-1;user_settings* settings=&env->usr->usrs;
  if(env->usr->gdata.curr_screen==PLAYING&&!ui_social_game_keyboard_captured()&&hotkey_binding_pressed(env,settings->chat_hotkey.key))toggle_social_panel(&chat_only_open,LocalizeLabel("TEXT_CHATS_EF5B4049"));
  settings->chat_hotkey.active=chat_only_open;
  if(settings->enter_bot_in_chat&&chat_visible&&env->usr->gdata.conn==CONNECTED){if(!chat_bot_owned){chat_previous_bot=settings->hotkeys[HOTKEY_BOT].active;chat_bot_owned=true;}settings->hotkeys[HOTKEY_BOT].active=true;}else if(chat_bot_owned){settings->hotkeys[HOTKEY_BOT].active=chat_previous_bot;chat_bot_owned=false;}
  follow_deaths(preference_data);follow_statistics(env,preference_data);
  int live_snake=env->usr->gdata.data.snake_id>0?env->usr->gdata.data.snake_id:0;
  if(env->usr->gdata.conn!=CONNECTED||(live_snake&&live_snake!=dead_snake_id))dead_snake_id=0;
  bool playing=!game_singleplayer_active()&&env->usr->gdata.conn==CONNECTED&&!dead_snake_id;
  if(playing&&!anonymous_play){event_played_at=time(NULL);snprintf(event_played_server,sizeof(event_played_server),"%s",env->usr->usrs.ipv4);}
  // Told once in each game the server leaves out.
  {static bool uncounted_told;if(!playing){uncounted_told=false;service.uncounted_game=false;}else if(service.uncounted_game&&!uncounted_told){uncounted_told=true;show_toast(LocalizeText("TEXT_SOCIAL_UNCOUNTED_GAME"),true);}}
  if(playing&&!was_playing)social_open=false;
  // In a game with no social window, chat, party, play request or tracked clanmate, updates are fetched far less often.
  {bool quiet=playing&&!music_rooms_active()&&!chat_visible&&social_window_frame<igGetFrameCount()-1&&!preference_data->play_request_count&&!user_party(preference_data,preference_data->self_id);
    for(size_t i=0;quiet&&i<preference_data->user_count;i++)if(clan_present(env,&preference_data->users[i]))quiet=false;
    service.quiet=quiet;
    service.interaction_nearby=playing&&preference_data->interaction_ready&&tdarray_length(env->usr->gdata.data.snakes)>1;}
  // A snake that lost its id is dying: nothing is reported until its death is, or it would look like a new game with the old score.
  bool dying=playing&&!live_snake&&last_live_snake;
  bool new_snake=playing&&live_snake&&last_live_snake!=live_snake;if(!playing)last_live_snake=0;else if(live_snake)last_live_snake=live_snake;
  static uint64_t seen_feedback;
  if(service.feedback_revision!=seen_feedback){seen_feedback=service.feedback_revision;reward_fx_feedback();chest_feedback();if(service.feedback_error||!service.feedback_quiet)show_toast(service.feedback,service.feedback_error);}
  static bool last_bot_mode,last_ai;bool bot_mode=playing&&settings->hotkeys[HOTKEY_BOT].active,ai=playing&&ai_control_steering();
  bool changed=playing!=was_playing||bot_mode!=last_bot_mode||ai!=last_ai||new_snake;last_bot_mode=bot_mode;last_ai=ai;
  if(playing && (!was_playing||new_snake))session_started=env->usr->gdata.result_started?env->usr->gdata.result_started:time(NULL);
 if(playing&&!env->usr->gdata.result_owner&&service.session.user_id)env->usr->gdata.result_owner=service.session.user_id;
  was_playing=playing;
  // Use an independent clock; gameplay resets glfwGetTime when respawning.
  if(dying)return;
  double now=(double)time(NULL);if(presence_force){changed=true;presence_force=false;}if(!changed&&now-last_presence<(playing&&preference_data->achievement_catalog_count?1:5))return;last_presence=now;
  social_profile presence={.session_started=playing?session_started:0,.kills=playing?env->usr->gdata.data.kills:0,
    .score=playing?env->usr->gdata.data.score:0,.best_score=env->usr->usrs.top_score,.bot_mode=bot_mode,.ai_controlled=ai,.total_kills=env->usr->usrs.total_kills,.best_kills=env->usr->usrs.top_kills,
    .deaths=deaths,.longest_session=playing?time(NULL)-session_started:(int64_t)env->usr->usrs.play_time,.anonymous=playing&&anonymous_play,.fifth_score=-1};
  if(playing) {
    game_web_nickname(presence.snake_name,env->usr->usrs.nickname);
    snprintf(presence.server,sizeof(presence.server),"%s",env->usr->usrs.ipv4);
    for(int i=0;i<tdarray_length(env->usr->gdata.data.snakes);i++) {
      const snake* me=&env->usr->gdata.data.snakes[i];if(live_snake&&me->id==live_snake){presence.snake_id=me->id;presence.x=me->xx+me->fx;presence.y=me->yy+me->fy;presence.map_radius=env->usr->gdata.data.grd;break;}
    }
    game_data* seen=&env->usr->gdata;presence.server_players=seen->data.slither_count;presence.fifth_score=seen->data.gotlb?seen->data.lb.entries[4].score:-1;
    count_seen_bots(seen,&presence.seen_snakes,&presence.seen_bots);
    if(seen->data.gotlb)for(int row=0;row<NUM_LEADERBOARD_ENTRIES;row++)if(seen->data.lb.entries[row].score>0)presence.top_count++;
    // Once a minute from 5k on: the minimap and the top ten as a proof, should this game be flagged where no
    // observer is (backend rivalless.go).
    static double last_proof;int size=seen->data.mmsz;
    if(!anonymous_play&&presence.score>=5000&&now-last_proof>=60&&seen->data.mmgad&&size>0&&size<=192){
      last_proof=now;static unsigned char packed[(192*192+7)/8];static char encoded[(192*192+7)/8*4/3+8];size_t bytes=((size_t)size*size+7)/8;memset(packed,0,bytes);
      for(int y=0;y<size;y++)for(int x=0;x<size;x++)if(seen->data.mm_data[y*MAX_MINIMAP_SIZE+x]==255){int i=y*size+x;packed[i/8]|=0x80>>(i%8);}
      if(mg_base64_encode(packed,bytes,encoded,sizeof(encoded))>0){
        char top[1200]="[";size_t used=1;
        for(int row=0;row<NUM_LEADERBOARD_ENTRIES&&used<sizeof(top)-120;row++){if(seen->data.lb.entries[row].score<=0)continue;char* entry=mg_mprintf("%s{\"nick\":%m,\"score\":%d}",used>1?",":"",MG_ESC(seen->data.lb.entries[row].nickname),seen->data.lb.entries[row].score);if(entry){snprintf(top+used,sizeof(top)-used,"%s",entry);used=strlen(top);mg_free(entry);}}
        snprintf(top+used,sizeof(top)-used,"]");
        char* proof=mg_mprintf("{\"size\":%d,\"bits\":\"%s\",\"top\":%s}",size,encoded,top);social_set_seen_proof(proof);mg_free(proof);
      }
    }
  }
  // Clan Domination: a running event of the player's clan on this server asks for a top ten of clanmates alone.
  if(playing&&!anonymous_play){const social_snapshot* d=preference_data;game_data* game=&env->usr->gdata;
    for(size_t k=0;k<d->event_count&&!presence.domination;k++){const social_event* e=&d->events[k];bool wanted=false;
      for(int g=0;g<e->goal_count;g++)if(e->goals[g].kind==2&&!e->goals[g].done)wanted=true;
      if(e->status!=1||!wanted||strcmp(e->server,env->usr->usrs.ipv4)||!social_get_membership(d,e->team,d->self_id))continue;
      bool all=game->data.gotlb;
      for(int row=0;all&&row<NUM_LEADERBOARD_ENTRIES;row++){if(row+1==game->data.lb_pos)continue;const char* name=game->data.lb.entries[row].nickname;bool ours=false;
        for(size_t u=0;name[0]&&u<d->user_count&&!ours;u++){const social_profile* p=&d->users[u];if(p->id!=d->self_id&&clan_present(env,p)&&social_get_membership(d,e->team,p->id)&&!strcmp(p->snake_name,name))ours=true;}
        if(!ours)all=false;}
      presence.domination=all;}}
  // A clan signal rides along for two seconds, so one lost or replaced report does not lose it; the server counts a press once.
  // A partner's client tells, while in a game, what the streaming rewards check (backend partner_stream.go): the window
  // in front, seconds since real mouse or keyboard input, and input that a script injected.
  if(playing&&preference_data->self_partner&&env->wnd&&env->wnd->handle){unsigned injected=0;unsigned long long last_real=0,now_ms=0;glfwVlitherInputStats(&injected,&last_real,&now_ms);
    presence.stream_check=true;presence.stream_focused=glfwGetWindowAttrib(env->wnd->handle,GLFW_FOCUSED)!=0;presence.stream_idle=last_real?(int)((now_ms-last_real)/1000):9999;presence.stream_injected=(int)injected;}
  presence.interaction_client=preference_data->interaction_ready;
  if (playing && presence.interaction_client && presence.snake_id && presence.snake_id == interaction_sent.snake &&
      interaction_session_sent == env->usr->gdata.result_started && mg_millis() < interaction_sent.expires) {
    presence.interaction_kind = interaction_sent.kind;
    if (interaction_sent.kind == SOCIAL_INTERACTION_STICKER) presence.interaction_sticker = interaction_sent.sticker;
    presence.interaction_token = (long long)(interaction_sent.expires - SOCIAL_INTERACTION_DURATION_MS + 1);
  }
  if(playing&&!anonymous_play&&igGetTime()<signal_until){presence.signal=signal_sending;presence.signal_token=signal_token;presence.signal_target=signal_target;}
  // Real appearance goes only to recipients authorized by the backend; private
  // games allow active clanmates on the same server, never public viewers.
  if(playing&&(anonymous_play||server_incognito())){presence.incognito=true;presence.real_default_skin=env->usr->usrs.default_skin;presence.real_accessory=env->usr->usrs.accessory;if(env->usr->usrs.custom_skin)snprintf(presence.real_skin,sizeof(presence.real_skin),"%s",env->usr->usrs.skin_code);}
  if(social_service_get(&service)->available) {
    char previous_error[sizeof(service.error)];memcpy(previous_error,service.error,sizeof(previous_error));
    // Where the [TARGET] snakes in this game's view are, so that those who do not see them can be pointed there.
    static char sightings[256];size_t sighted=0;sightings[0]=0;
    for(size_t i=0;playing&&!anonymous_play&&i<preference_data->fake_count&&sighted<sizeof(sightings)-48;i++) {
      if(preference_data->fakes[i].kind!=5)continue;bool listed=false;for(size_t k=0;k<i;k++)if(preference_data->fakes[k].kind==5&&preference_data->fakes[k].snake==preference_data->fakes[i].snake)listed=true;if(listed)continue;
      const game_data* game=&env->usr->gdata;
      for(int k=0;k<tdarray_length(game->data.snakes);k++){const snake* o=&game->data.snakes[k];if(o->id!=(int)preference_data->fakes[i].snake||o->dead)continue;
        sighted+=(size_t)snprintf(sightings+sighted,sizeof(sightings)-sighted,sighted?",%u:%.0f:%.0f":"%u:%.0f:%.0f",preference_data->fakes[i].snake,(double)(o->xx+o->fx),(double)(o->yy+o->fy));break;}
    }
    run((social_command){.action=SOCIAL_UPDATE_PRESENCE,.presence=presence,.code=sightings});
    memcpy(service.error,previous_error,sizeof(service.error));
  }
}
// Kick asks first (as on the website): the member's name, Kick in red and Cancel.
static void draw_kick_confirm(void){
 if(!kick_member)return;bool open=true;const social_snapshot* d=social_service_get(&service);
 igSetNextWindowSize((ImVec2){380,150},ImGuiCond_Appearing);
 if(begin_auxiliary(LocalizeLabel("TEXT_KICK_MEMBER_TITLE"),&open)){
  char question[160];snprintf(question,sizeof(question),LocalizeText("TEXT_KICK_MEMBER_CONFIRM"),name_of(d,kick_member));centered_heading(question,(ImVec4){.85f,.85f,.85f,1});igSpacing();
  const char* kick=LocalizeText("TEXT_KICK_37CA3CFB");const char* cancel=LocalizeText("TEXT_CANCEL_19766ED6");center_row(action_width(kick)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
  if(colored_action(LocalizeLabel("TEXT_KICK_37CA3CFB"),false)){if(run((social_command){.action=SOCIAL_REMOVE_MEMBER,.team_id=kick_team,.user_id=kick_member}))open=false;}
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))open=false;
 }igEnd();if(!open)kick_member=0;
}
static void draw_member_suspension(void){
 if(!suspend_member)return;bool open=true;const social_snapshot* d=social_service_get(&service);
 igSetNextWindowSize((ImVec2){420,240},ImGuiCond_Appearing);
 if(begin_auxiliary(LocalizeLabel("TEXT_MEMBER_SUSPENSION_9A01EAAB"),&open)){centered_heading(name_of(d,suspend_member),(ImVec4){.85f,.85f,.85f,1});igCombo_Str_arr(LocalizeLabel("TEXT_DURATION_4FC52A3C"),&suspend_period,(const char*[]){LocalizeText("TEXT_1_HOUR_F8B8883F"),LocalizeText("TEXT_1_DAY_FA665D95"),LocalizeText("TEXT_7_DAYS_7F920BB6"),LocalizeText("TEXT_CUSTOM_494CA78F"),LocalizeText("TEXT_INDEFINITE_674087CF")},5,-1);if(suspend_period==3)igSliderInt(LocalizeLabel("TEXT_HOURS_21E84929"),&suspend_hours,1,8760,"%d",0);
 if(igButton(LocalizeLabel("TEXT_SUSPEND_4948E134"),(ImVec2){0,0})){int64_t period=suspend_period==0?3600:suspend_period==1?86400:suspend_period==2?604800:suspend_period==3?suspend_hours*3600LL:-1;if(run((social_command){.action=SOCIAL_SUSPEND_MEMBER,.team_id=suspend_team,.user_id=suspend_member,.duration_seconds=period}))open=false;}igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))open=false;
 }igEnd();if(!open)suspend_member=0;
}
static bool pin_chat_button(bool pinned){
 // The thumbtack (ui_draw_pin): gold on a blue button while pinned, grey while not.
 if(pinned)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.26f,.59f,.98f,.45f});
 float side=igGetFrameHeight();bool hit=igButton("##pin_chat",(ImVec2){side,side});
 {ImVec2 low;igGetItemRectMin(&low);ui_draw_pin(igGetWindowDrawList(),(ImVec2){low.x+side*.22f,low.y+side*.16f},side*.68f,pinned?0xff54deff:0xffc7bab3);}
 igPopStyleColor(pinned?1:0);
 if(igIsItemHovered(0))igSetTooltip(pinned?LocalizeText("TEXT_UNPIN_CHAT_1944E0EB"):LocalizeText("TEXT_PIN_CHAT_MAXIMUM_5_923D6722"));return hit;
}
static bool toggle_conversation_pin(conversation_pref* pref){if(!pref)return false;int count=0;for(size_t i=0;i<conversation_pref_count;i++)if(conversation_prefs[i].pinned)count++;if(pref->pinned||count<5){int last=0;for(size_t i=0;i<conversation_pref_count;i++)if(conversation_prefs[i].pinned>last)last=conversation_prefs[i].pinned;pref->pinned=pref->pinned?0:last+1;save_conversation_prefs();return true;}show_toast(LocalizeText("TEXT_YOU_CAN_PIN_UP_TO_5_CHATS_CBB26F8B"),true);return false;}
// A chat's newest reaction, when it is newer than its newest message: "X reacted with ❤️ to "…"" for the chat list.
static bool conversation_reaction(const social_snapshot* d,social_id other,const social_message* latest,char* out,size_t size){
 const social_message* best=NULL;
 for(size_t j=0;j<d->message_count;j++){const social_message* m=&d->messages[j];if(m->channel!=SOCIAL_DM||!m->last_react.at)continue;
   if(!((m->sender_id==other&&m->target_id==d->self_id)||(m->sender_id==d->self_id&&m->target_id==other)))continue;
   if(!best||m->last_react.at>best->last_react.at)best=m;}
 if(!best||(latest&&best->last_react.at<latest->created_at))return false;
 const char* who=best->last_react.user==d->self_id?LocalizeText("TEXT_REACTION_YOU"):name_of(d,best->last_react.user);
 char emoji[64];if(best->last_react.emoji[0]=='<')clan_emoji_plain(best->last_react.emoji,emoji,sizeof(emoji));else snprintf(emoji,sizeof(emoji),"%s",best->last_react.emoji);
 char quote[48];const char* shown=message_preview(best->text);size_t n=strlen(shown);if(n>28){size_t cut=28;while(cut>0&&((unsigned char)shown[cut]&0xc0)==0x80)cut--;snprintf(quote,sizeof(quote),"%.*s...",(int)cut,shown);}else snprintf(quote,sizeof(quote),"%s",shown);
 if(quote[0])snprintf(out,size,LocalizeText("TEXT_CHAT_REACTED_TO"),who,emoji,quote);else snprintf(out,size,LocalizeText("TEXT_CHAT_REACTED"),who,emoji);
 return true;
}
static void conversation_card(const social_snapshot* d,const social_profile* p,const social_message* latest,bool staff){
 social_id id=staff?99999:p->id;conversation_pref* pref=conversation_pref_for(id);igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){8,0});igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){igGetStyle()->ItemSpacing.x,4});igPushID_Int((int)id);
 if(igBeginTable("conversation_row",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){
 igTableSetupColumn(LocalizeText("TEXT_CHAT_460B3A7D"),ImGuiTableColumnFlags_WidthStretch,0,0);igTableSetupColumn("##actions",ImGuiTableColumnFlags_WidthFixed,igGetFrameHeight()*2+8,0);igTableNextRow(0,0);igTableSetColumnIndex(0);
 char preview[SOCIAL_TEXT+12];snprintf(preview,sizeof(preview),"%s%s",latest&&latest->sender_id==d->self_id&&!latest->system?LocalizeText("TEXT_YOU_7B1AAB93"):"",latest?message_preview(latest->text):LocalizeText(!staff&&p->id==d->chat_assistant?"TEXT_TALK_TO_VLITHER_SOCIAL_AI":"TEXT_CONTACT_STAFF_DA59235F"));if(!staff&&conversation_reaction(d,p->id,latest,preview,sizeof(preview))){}
 ImVec2 card_at,card_room;igGetCursorScreenPos(&card_at);igGetContentRegionAvail(&card_room);
 float card_height=fmaxf(54,igGetFontSize()*2+18);
 conversation_name_action=!staff;bool open_chat=user_card_base(d,p,preview,NULL,unread_chat(d,staff?SOCIAL_STAFF:SOCIAL_DM,staff?d->self_id:id));conversation_name_action=false;
 bool active=staff?staff_chat_open&&staff_target==d->self_id:dm_open&&dm_id==id;
 if(active)ImDrawList_AddRect(igGetWindowDrawList(),(ImVec2){card_at.x+1,card_at.y+1},
   (ImVec2){card_at.x+card_room.x-1,card_at.y+card_height-1},igGetColorU32_Col(ImGuiCol_Text,.8f),4,0,2);
 // Its own New bubble, top right of the card: clicking the bubble clears it; opening the chat does not.
 if(!staff&&id==d->chat_assistant&&!ui_settings_seen("CHAT_ASSISTANT"))ui_settings_new_bubble_for(card_at.x+card_room.x-ui_settings_new_bubble_width()-8,card_at.y+4,igGetTextLineHeight(),"CHAT_ASSISTANT");if(open_chat){reveal_conversation(id);if(staff){staff_target=d->self_id;raise_window(&staff_chat_open);}else{dm_id=id;raise_window(&dm_open);}}
 igTableSetColumnIndex(1);igSetCursorPosY(igGetCursorPosY()+(card_height-igGetFrameHeight())*.5f);if(staff)igDummy((ImVec2){igGetFrameHeight(),igGetFrameHeight()});else if(pref&&pin_chat_button(pref->pinned)){toggle_conversation_pin(pref);}
 igSameLine(0,8);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.3f,.3f,1});if(igButton(LocalizeLabel("TEXT_X_9B243DEC"),(ImVec2){igGetFrameHeight(),igGetFrameHeight()})){if(pref){pref->hidden_until=latest?latest->id:1;pref->pinned=false;save_conversation_prefs();}if(staff){staff_pinned=false;staff_chat_open=false;}else if(dm_id==id)dm_open=false;}igPopStyleColor(1);igEndTable();}igPopID();igPopStyleVar(2);
}
static void draw_private_conversations(const social_snapshot* d){
 igSeparatorText(LocalizeText("TEXT_PRIVATE_CONVERSATIONS_04918E80"));ui_social_begin_child("private_conversation_list",(ImVec2){0,-40},0,0);
 const social_message* staff_latest=NULL;for(size_t i=0;i<d->message_count;i++){const social_message* m=&d->messages[i];if(m->channel==SOCIAL_STAFF&&m->target_id==d->self_id&&(!staff_latest||m->id>staff_latest->id))staff_latest=m;}
 const social_profile* staff=social_get_profile(d,99999);if(staff&&staff_pinned&&!conversation_hidden(99999,staff_latest))conversation_card(d,staff,staff_latest,true);
 // The newest thing in a chat is its newest message or a newer reaction (backend lastReact): a reaction moves the chat up.
 static time_t activity[SOCIAL_USERS];const social_message* latest[SOCIAL_USERS]={0};size_t order[SOCIAL_USERS];for(size_t i=0;i<d->user_count;i++){order[i]=i;activity[i]=0;social_id other=d->users[i].id;for(size_t j=0;j<d->message_count;j++){const social_message* m=&d->messages[j];if(m->channel==SOCIAL_DM&&((m->sender_id==other&&m->target_id==d->self_id)||(m->sender_id==d->self_id&&m->target_id==other))){if(!latest[i]||m->id>latest[i]->id)latest[i]=m;if(m->last_react.at>activity[i])activity[i]=m->last_react.at;}}if(latest[i]&&latest[i]->created_at>activity[i])activity[i]=latest[i]->created_at;size_t k=i;while(k&&latest[order[k]]&&(!latest[order[k-1]]||activity[order[k]]>activity[order[k-1]]||(activity[order[k]]==activity[order[k-1]]&&latest[order[k]]->id>latest[order[k-1]]->id))){size_t t=order[k];order[k]=order[k-1];order[k-1]=t;k--;}}
 // The pinned ones first, in the order they were pinned; then the rest, the one with the newest message on top.
 size_t pinned_order[SOCIAL_USERS];int pinned_rank[SOCIAL_USERS];size_t pinned_count=0;
 for(size_t k=0;k<d->user_count;k++){size_t i=order[k];const social_profile* p=&d->users[i];if(p->id==d->self_id||p->id==99999||!latest[i])continue;conversation_pref* pref=conversation_pref_for(p->id);if(!pref||!pref->pinned||conversation_hidden(p->id,latest[i]))continue;
   size_t at=pinned_count++;while(at&&pinned_rank[at-1]>pref->pinned){pinned_order[at]=pinned_order[at-1];pinned_rank[at]=pinned_rank[at-1];at--;}pinned_order[at]=i;pinned_rank[at]=pref->pinned;}
 bool any=pinned_count>0;for(size_t k=0;k<pinned_count;k++)conversation_card(d,&d->users[pinned_order[k]],latest[pinned_order[k]],false);
 // Vlither Social (the chat AI) is there for everyone, even before a first message, unless pinned (above) or hidden.
 for(size_t i=0;i<d->user_count&&d->chat_assistant;i++){const social_profile* p=&d->users[i];if(p->id!=d->chat_assistant||p->id==d->self_id)continue;conversation_pref* pref=conversation_pref_for(p->id);if(pref&&!pref->pinned&&!conversation_hidden(p->id,latest[i])){any=true;conversation_card(d,p,latest[i],false);}}
 for(size_t k=0;k<d->user_count;k++){size_t i=order[k];const social_profile* p=&d->users[i];if(p->id==d->self_id||p->id==99999||p->id==d->chat_assistant||!latest[i])continue;conversation_pref* pref=conversation_pref_for(p->id);if(!pref||pref->pinned||conversation_hidden(p->id,latest[i]))continue;any=true;conversation_card(d,p,latest[i],false);}
 if(!any&&!staff_pinned)centered_heading(LocalizeText("TEXT_NO_PRIVATE_CONVERSATIONS_YET_D490853A"),(ImVec4){.65f,.7f,.75f,1});const social_profile* me=social_get_profile(d,d->self_id);if(me&&me->community_role>0){igSeparatorText(LocalizeText("TEXT_SHARED_STAFF_INBOX_4578D53B"));draw_staff_inbox(d);}igEndChild();
 ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(LocalizeText("TEXT_NEW_CHAT_0D332351"))+action_width(LocalizeText("TEXT_CONTACT_STAFF_DA59235F"))+igGetStyle()->ItemSpacing.x;igSetCursorPosX(igGetCursorPosX()+(room.x-width)*.5f);
 if(igButton(LocalizeLabel("TEXT_NEW_CHAT_0D332351"),(ImVec2){0,0})){invite_search_team=0;new_chat_search[0]=0;last_chat_search[0]=0;raise_window(&new_chat_open);}
 igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_CONTACT_STAFF_DA59235F"),false)&&run((social_command){.action=SOCIAL_CONTACT_STAFF})){reveal_conversation(99999);staff_pinned=true;staff_target=d->self_id;raise_window(&staff_chat_open);}
}
// The icon row at the right of the Social window's status line:
// [Community Admin, staff only] [My Teams] [Skin Repository] [Friend requests] [Profile settings].
// A count bubble sits on its button's top right corner; the gap after that
// button grows by the bubble's radius, so it never covers the next button.
static float toolbar_bubble_radius(int count) {
  if(count<=0)return 0;
  char number[12];snprintf(number,sizeof(number),"%d",count>99?99:count);ImVec2 size;igCalcTextSize(&size,number,NULL,false,-1);
  return fmaxf(9,size.x/2+1.5f);
}
static void toolbar_bubble(ImVec2 corner,int count) {
  float radius=toolbar_bubble_radius(count);if(radius<=0)return;
  char number[12];snprintf(number,sizeof(number),"%d",count>99?99:count);ImVec2 size;igCalcTextSize(&size,number,NULL,false,-1);
  ImDrawList* draw=igGetWindowDrawList();ImVec2 center={corner.x,corner.y+4};
  ImDrawList_AddCircleFilled(draw,center,radius,igColorConvertFloat4ToU32((ImVec4){.9f,.15f,.2f,1}),24);
  ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-size.x/2,center.y-size.y/2},0xffffffff,number,NULL);
}
// Two crossed swords inside a button's rectangle, drawn here as the icon font has none.
static void draw_swords(ImVec2 min,ImVec2 max) {
  ImDrawList* draw=igGetWindowDrawList();ImU32 blade=igGetColorU32_Col(ImGuiCol_Text,1);float side=fminf(max.x-min.x,max.y-min.y),inset=side*.22f,guard=side*.13f;
  for(int flip=0;flip<2;flip++){
    // From the pommel at the bottom to the point at the top, mirrored for the second sword.
    ImVec2 hilt={flip?max.x-inset:min.x+inset,max.y-inset},point={flip?min.x+inset:max.x-inset,min.y+inset};float direction=flip?-1:1;
    ImDrawList_AddLine(draw,hilt,point,blade,2);
    ImVec2 cross={hilt.x+direction*side*.16f,hilt.y-side*.16f};
    ImDrawList_AddLine(draw,(ImVec2){cross.x-direction*guard,cross.y-guard},(ImVec2){cross.x+direction*guard,cross.y+guard},blade,2);
  }
}
// The same on the button drawn last, with the red bubble of a count on its corner.
void ui_social_event_button_art(int count){ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);draw_swords(min,max);toolbar_bubble((ImVec2){max.x,min.y},count);}
static void social_toolbar_next(float gap,float side,float right) {
  ImVec2 end;igGetItemRectMax(&end);
  if(ui_social_button_scale()<=1||end.x+gap+side<=right)igSameLine(0,gap);
}
static void draw_social_toolbar(tenv* env,const social_snapshot* d,const social_profile* account) {
  const float scale=ui_social_button_scale(),side=igGetFrameHeight()*scale,spacing=6;
  bool staff=account&&account->community_role>0,ready=account&&d->available&&account->ready;
  // The current policy must be accepted for these, like the other sections of this window.
  bool allowed=ready&&!strcmp(account->accepted_policy,d->policy_version),in_game=env->usr->gdata.conn!=DISCONNECTED;
  int admin_count=staff?unresolved_reports(d)+(account->community_role>=2?pending_clan_reviews(d):0)+open_warning_flags(d):0;
  int skin_count=account&&account->community_role>=2?pending_skins(d):0,requests=incoming_friend_count(d);
  int event_count=listed_active_events(d);float gap_events=spacing+toolbar_bubble_radius(event_count);
  float gap_admin=spacing+toolbar_bubble_radius(admin_count),gap_skins=spacing+toolbar_bubble_radius(skin_count);
  // For an admin: the tag uploads that wait for a review.
  int tag_count=account&&account->community_role>=2?tag_review_count(d):0;float gap_tags=spacing+toolbar_bubble_radius(tag_count);
  int clip_news=account?ui_clip_unseen()+ui_social_unread_notices(23):0;
  int board_news=account?notice_board_unseen(d):0;
  float width=(staff?side+gap_admin:0)+(account?side+gap_tags+side+gap_events+side+gap_skins+side+spacing+toolbar_bubble_radius(clip_news)+side+spacing+side+spacing+toolbar_bubble_radius(board_news):0)+side+toolbar_bubble_radius(requests)+8;
  ImVec2 room,min,max,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
  const float right=at.x+room.x-8;
  if(room.x>width)igSetCursorPosX(igGetCursorPosX()+room.x-width);
  if(staff) {
    igBeginDisabled(!allowed);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.3f,.3f,1});
    bool admin=icon_button("##card_admin",0xe996,side);igPopStyleColor(1);
    if(admin&&allowed)raise_window(&admin_open);
    igGetItemRectMin(&min);igGetItemRectMax(&max);igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CARD_ADMIN_TOOLTIP"));
    toolbar_bubble((ImVec2){max.x,min.y},admin_count);
    // The Admin window's new Warnings and Staff requests pages: a New bubble leads there until both were shown.
    if(!admin_count&&(!ui_settings_seen("STAFF_ADMIN_WARNINGS")||!ui_settings_seen("STAFF_ADMIN_REQUESTS")||account->community_role>=2&&!ui_settings_seen("RESERVED_STATIC_NAME")||account->community_role>=3&&!ui_settings_seen("DECORATION_PACKLESS")))ui_settings_new_bubble_for(min.x-4,max.y-6,14,"STAFF_ADMIN_PAGES");
    social_toolbar_next(gap_admin,side,right);
  }
  if(account) {
    // Snake Tags: a tag on its string, drawn here like the swords.
    igBeginDisabled(!allowed);
    if(igButton("##card_snake_tags",(ImVec2){side,side})&&allowed)raise_window(&tags_open);tour_target("social.tags");
    igGetItemRectMin(&min);igGetItemRectMax(&max);igEndDisabled();
    ui_social_tag_icon(igGetWindowDrawList(),min,max,igGetColorU32_Col(ImGuiCol_Text,1));
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_TAG_WINDOW_TOOLTIP"));
    toolbar_bubble((ImVec2){max.x,min.y},tag_count);
    if(!tags_open&&!ui_settings_seen("TEXT_TAG_TAB_SAVED"))
      ui_settings_new_bubble_for(min.x-4,max.y-6,14,"TEXT_TAG_TAB_SAVED");
    social_toolbar_next(gap_tags,side,right);
    // Clan Events: two crossed swords, drawn here as the icon font has none.
    igBeginDisabled(!allowed);
    if(igButton("##card_events",(ImVec2){side,side})&&allowed)raise_window(&events_open);tour_target("social.events");
    igGetItemRectMin(&min);igGetItemRectMax(&max);igEndDisabled();
    draw_swords(min,max);
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_EVENT_WINDOW_TOOLTIP"));
    toolbar_bubble((ImVec2){max.x,min.y},event_count);social_toolbar_next(gap_events,side,right);
    load_repo_icon(env);
    igBeginDisabled(!allowed||in_game);
    bool repository=igButton("##card_skin_repository",(ImVec2){side,side});tour_target("social.skins");
    igGetItemRectMin(&min);igGetItemRectMax(&max);
    if(repo_icon_set)ImDrawList_AddImageRounded(igGetWindowDrawList(),(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)repo_icon_set},(ImVec2){min.x+2,min.y+2},(ImVec2){max.x-2,max.y-2},(ImVec2){0,0},(ImVec2){1,1},igGetColorU32_Col(ImGuiCol_Text,1)|0xffffff,4,0);
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(in_game?"TEXT_REPO_DISABLED_IN_GAME":"TEXT_CARD_SKIN_REPO_TOOLTIP"));
    toolbar_bubble((ImVec2){max.x,min.y},skin_count);social_toolbar_next(gap_skins,side,right);
    // The Clip Repository: a film strip, its bubble the new clips and the comments on the player's own.
    {
      bool open_clips=igButton("##card_clips",(ImVec2){side,side});tour_target("social.clips");
      ImVec2 cmin,cmax;igGetItemRectMin(&cmin);igGetItemRectMax(&cmax);
      {char glyph[5];emoji_utf8(0xe913,glyph);if(scale>1)igPushFont(igGetFont(),igGetFontSize()*scale);ImVec2 gs;igCalcTextSize(&gs,glyph,NULL,false,-1);ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){roundf((cmin.x+cmax.x-gs.x)*.5f),roundf((cmin.y+cmax.y-gs.y)*.5f)},0xff78c8ff,glyph,NULL);if(scale>1)igPopFont();}
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLIP_REPOSITORY_TOOLTIP"));
      int clip_news=ui_clip_unseen()+ui_social_unread_notices(23);
      toolbar_bubble((ImVec2){cmax.x,cmin.y},clip_news);social_toolbar_next(spacing+toolbar_bubble_radius(clip_news),side,right);
      if(open_clips){ui_clip_repository_open();ui_social_read_notices(23);}
    }
    // The Game Config Repository (config_repo_ui.inc): sliders, the game's config glyph; one New bubble for the feature.
    {
      bool open_configs=igButton("##card_config_repo",(ImVec2){side,side});tour_target("social.configs");
      ImVec2 gmin,gmax;igGetItemRectMin(&gmin);igGetItemRectMax(&gmax);
      {char glyph[5];emoji_utf8(0xe992,glyph);if(scale>1)igPushFont(igGetFont(),igGetFontSize()*scale);ImVec2 gs;igCalcTextSize(&gs,glyph,NULL,false,-1);ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){roundf((gmin.x+gmax.x-gs.x)*.5f),roundf((gmin.y+gmax.y-gs.y)*.5f)},0xff7ae0a8,glyph,NULL);if(scale>1)igPopFont();}
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_TOOLTIP"));
      const char* config_discovery=config_repo_discovery(config_repo.used>0);
      if(config_discovery)ui_settings_new_bubble_for(gmin.x-4,gmax.y-6,14,config_discovery);
      social_toolbar_next(spacing,side,right);
      if(open_configs)config_repo_show();
    }
    // The Notice Board: a pin, its bubble the admins' notices not seen yet.
    {
      bool open_board=igButton("##card_notice_board",(ImVec2){side,side});tour_target("social.notices");
      ImVec2 nmin,nmax;igGetItemRectMin(&nmin);igGetItemRectMax(&nmax);
      float pin=(nmax.y-nmin.y)*.62f;ui_draw_pin(igGetWindowDrawList(),(ImVec2){(nmin.x+nmax.x-pin)*.5f,(nmin.y+nmax.y-pin)*.5f},pin,0xff5ac8ff);
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_NOTICE_BOARD_TOOLTIP"));
      toolbar_bubble((ImVec2){nmax.x,nmin.y},board_news);
      if(!notice_board_open&&board_notice_translation_new(d))ui_settings_new_bubble_for(nmin.x,nmax.y-12,14,"BOARD_NOTICE_TRANSLATE");
      social_toolbar_next(spacing+toolbar_bubble_radius(board_news),side,right);
      if(open_board)notice_board_show();
    }
    if(repository&&allowed&&!in_game) {
      if(env->usr->gdata.curr_screen!=SKIN_REPOSITORY)repository_return=env->usr->gdata.curr_screen;
      env->usr->gdata.curr_screen=SKIN_REPOSITORY;
      profile_open=dm_open=teams_open=dashboard_open=notices_open=my_profile_open=team_chat_open=false;
      new_chat_open=false;
    }
  }
  ImVec2 icon;igGetCursorScreenPos(&icon);
  if(igInvisibleButton("##friend_requests_icon",(ImVec2){side,side},0))igOpenPopup_Str(LocalizeLabel("TEXT_FRIEND_REQUESTS_460E6EDE"),0);
  bool icon_hovered=igIsItemHovered(0);
  if(icon_hovered)igSetTooltip(LocalizeText("TEXT_FRIEND_REQUESTS_FE469051"),requests);
  ImDrawList* draw=igGetWindowDrawList();ImVec2 center={icon.x+side/2,icon.y+side/2};
  ImU32 icon_color=igColorConvertFloat4ToU32(icon_hovered?(ImVec4){1,1,1,1}:(ImVec4){.7f,.75f,.8f,1});
  ImDrawList_AddCircleFilled(draw,(ImVec2){center.x,center.y-6*scale},5*scale,icon_color,20);
  ImDrawList_AddRectFilled(draw,(ImVec2){center.x-9*scale,center.y+scale},(ImVec2){center.x+9*scale,center.y+10*scale},icon_color,5*scale,0);
  toolbar_bubble((ImVec2){icon.x+side,icon.y},requests);
}
// Navigation is presentation only; the existing content blocks still enforce every access check.
static int social_page;
static bool social_reset_geometry=true,social_visible_last_frame;
// The Social page the player just picked (-1 none), and short tours of the pages, shown when the Social tour's
// navigation step led the player to click one (ui/tour.c).
static int social_nav_clicked=-1;
static const tour_step social_page_tours[]={
 {"page","TEXT_TOUR_SP_USERS","TEXT_TOUR_SP_USERS_BODY",{"social.content"}},
 {"page","TEXT_TOUR_SP_PRIVATE","TEXT_TOUR_SP_PRIVATE_BODY",{"social.content"}},
 {"messages","TEXT_TOUR_SP_CHAT","TEXT_TOUR_SP_CHAT_BODY",{"chat.messages"}},
 {"composer","TEXT_TOUR_SP_COMPOSER","TEXT_TOUR_SP_COMPOSER_BODY",{"chat.composer"}},
 {"page","TEXT_TOUR_SP_CLAN","TEXT_TOUR_SP_CLAN_BODY",{"social.content"}},
 {"page","TEXT_TOUR_SP_RANKING","TEXT_TOUR_SP_RANKING_BODY",{"social.content"}},
 {"page","TEXT_TOUR_SP_TICKETS","TEXT_TOUR_SP_TICKETS_BODY",{"social.content"}},
};
static void social_page_tour(void){
 // Where each page's tour starts in social_page_tours, and how many steps it has: All users, Private, Global,
 // Clan, Ranking, Tickets, Regional (Global and Regional share the chat's two steps).
 static const int first[7]={0,1,2,4,5,6,2},count[7]={1,1,2,1,1,1,2};
 static const char* keys[7]={"sub_users","sub_private","sub_global","sub_clan","sub_ranking","sub_tickets","sub_regional"};
 int page=social_page<0||social_page>6?0:social_page;
 tour_target_window("social.content");
 tour_offer_sub(keys[page],&social_page_tours[first[page]],count[page],social_nav_clicked==page,false);social_nav_clicked=-1;
}
#include "music_rooms_ui.inc"
static bool music_navigation_button(const char* label,bool compact,ImVec2 button) {
  const bool clicked=igButton("###social_nav_7",button);
  ImVec2 lo,hi,text={0,0};
  igGetItemRectMin(&lo);
  igGetItemRectMax(&hi);
  if(!compact) igCalcTextSize(&text,label,NULL,false,0);
  const float size=18,gap=compact?0:8;
  const float x=roundf((lo.x+hi.x-size-gap-text.x)*.5f);
  const float y=roundf((lo.y+hi.y-size)*.5f);
  ImDrawList* draw=igGetWindowDrawList();
  const ImU32 ink=igGetColorU32_Col(ImGuiCol_Text,1);
  music_note_glyph(draw,x,y,ink);
  if(!compact) ImDrawList_AddText_Vec2(draw,(ImVec2){x+size+gap,(lo.y+hi.y-text.y)*.5f},ink,label,NULL);
  return clicked;
}

static void social_navigation_new(const char* key,ImVec2 lo,ImVec2 hi){
 ui_settings_new_bubble_for(hi.x-38,lo.y+5,26,key);
}

static void social_navigation(const social_snapshot* d,bool dropdown){
 const char* keys[]={"TEXT_ALL_USERS_741CF594","TEXT_PRIVATE_CHAT_11BBFF5F","TEXT_GLOBAL_CHAT_A3337D96","TEXT_TEAM_CHAT_8801E114","TEXT_RANKING_2EF9D509","TEXT_TICKETS_3D131368","TEXT_REGIONAL_CHAT","TEXT_MUSIC_TITLE"};
 int counts[]={0,unread_channel(d,SOCIAL_DM)+unread_channel(d,SOCIAL_STAFF),unread_channel(d,SOCIAL_GLOBAL),unread_channel(d,SOCIAL_TEAM)+incoming_clan_invites(d),unread_rankings(d),unread_channel(d,SOCIAL_TICKET),unread_channel(d,SOCIAL_REGIONAL),0};
 int channels[]={-1,SOCIAL_DM,SOCIAL_GLOBAL,SOCIAL_TEAM,-1,SOCIAL_TICKET,SOCIAL_REGIONAL,-1};
 if(ranking_focus){social_page=4;ranking_focus=false;}if(mention_focus>=0){for(int i=1;i<7;i++)if(channels[i]==mention_focus)social_page=i;mention_focus=-1;}
 // Measure translated labels at the active font size; leave space for unread/New badges.
 const char* short_keys[]={"TEXT_ALL_USERS_741CF594","TEXT_PRIVATE_C63EB672","TEXT_GLOBAL_A258B30F","TEXT_TEAM_5985039F","TEXT_RANKING_2EF9D509","TEXT_TICKETS_3D131368","TEXT_NAV_REGIONAL","TEXT_MUSIC_TAB"};
 float full_width=148;for(int i=0;i<8;i++){ImU32 color;char glyph[5],label[160];emoji_utf8(i==7?0x266b:tab_icon(LocalizeText(keys[i]),&color),glyph);snprintf(label,sizeof(label),"%s  %s",glyph,LocalizeText(short_keys[i]));ImVec2 text;igCalcTextSize(&text,label,NULL,false,0);full_width=fmaxf(full_width,text.x+2*igGetStyle()->WindowPadding.x+2*igGetStyle()->FramePadding.x+12);}
 if(music_rooms_active()){ImVec2 text;igCalcTextSize(&text,LocalizeText("TEXT_MUSIC_ROOM_CHAT"),NULL,false,0);full_width=fmaxf(full_width,text.x+56);}
 // Section headings must also fit when a translation is longer than its buttons.
 {ImVec2 text;igCalcTextSize(&text,LocalizeText("TEXT_SOCIAL_CONVERSATIONS"),NULL,false,0);full_width=fmaxf(full_width,text.x+2*igGetStyle()->WindowPadding.x);}
 ImVec2 room;igGetContentRegionAvail(&room);float width=room.x<fmaxf(680,full_width+400)?56:full_width;
 ImGuiStyle* style=igGetStyle();
 const float button_height=38;
 const bool music_chat=music_rooms_active();
 ImVec2 nav_low,nav_high;
 bool show=true;
 if(dropdown)show=social_section_dropdown("##social_sections",LocalizeText(social_page==7&&music_chat&&music_ui.tab==1?"TEXT_MUSIC_ROOM_CHAT":keys[social_page]),&nav_low,&nav_high);
 else{
  show=ui_social_begin_child("##social_navigation",(ImVec2){width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  if(show&&width>60){ImVec2 at;igGetCursorScreenPos(&at);float scale=fminf(.70f,(width-32)/250.f);ui_social_logo_draw(igGetWindowDrawList(),at,scale);igDummy((ImVec2){0,42});igTextDisabled("%s",LocalizeText("TEXT_SOCIAL_COMMUNITY"));igSpacing();}
 }
 if(show){
 const int order[]={0,4,5,7,2,6,8,3,1};
 for(int entry=0;entry<9;entry++){
  int i=order[entry];
  bool chat_shortcut=i==8;
  if(chat_shortcut&&!music_chat)continue;
  ImVec2 button={-1,button_height};
  if(entry==4){
    igSpacing();if(dropdown||width>60)igTextDisabled("%s",LocalizeText("TEXT_SOCIAL_CONVERSATIONS"));else igSeparator();igSpacing();
  }
  const char* name=LocalizeText(chat_shortcut?"TEXT_MUSIC_ROOM_CHAT":keys[i]);
  const char* short_name=chat_shortcut?name:LocalizeText(short_keys[i]);
  ImU32 color;
  ImWchar icon=chat_shortcut?0xe911:i==7?0x266b:tab_icon(name,&color);
  char glyph[5],label[160];emoji_utf8(icon,glyph);
  int mentions=!chat_shortcut&&channels[i]>=0?unread_mentions(d,channels[i]):0;
  if(i==1)mentions+=unread_mentions(d,SOCIAL_STAFF);
  bool compact=!dropdown&&width<=60;
  char id[40];
  if(chat_shortcut)snprintf(id,sizeof(id),"social_nav_music_chat");
  else snprintf(id,sizeof(id),"social_nav_%d",i);
  snprintf(label,sizeof(label),"%s%s%s###%s",glyph,
      !compact?"  ":"",compact?"":short_name,id);
  bool allowed=i!=4||region_of_self(d)!=0;igBeginDisabled(!allowed);
  bool selected=chat_shortcut?social_page==7&&music_ui.tab==1:social_page==i;
  igPushStyleColor_Vec4(ImGuiCol_Button,selected?style->Colors[ImGuiCol_Button]:(ImVec4){0,0,0,0});
  if(i==7?music_navigation_button(short_name,compact,button):igButton(label,button)){
    social_page=social_nav_clicked=chat_shortcut?7:i;
    if(chat_shortcut){music_ui.seek_active=false;music_ui.tab=1;}
    if(dropdown)igCloseCurrentPopup();
  }
  igPopStyleColor(1);
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  int badge=chat_shortcut?0:counts[i]+mentions;
  if((i==7||chat_shortcut)&&music_ui.chat_unread&&(social_page!=7||music_ui.tab!=1)){
    if(dropdown)badge=music_ui.chat_unread;else tab_bubble(music_ui.chat_unread);
  }
  if(i==7){
    struct mg_str snapshot=mg_str(music_ui.snapshot?music_ui.snapshot:"");
    const char* picker_new=music_picker_discovery();
    const char* new_key=!ui_settings_seen("social.music_rooms")?"social.music_rooms":
        social_page!=7&&music_rooms_active()&&!ui_settings_seen(music_invite_discovery)?music_invite_discovery:
        social_page!=7&&!music_rooms_active()&&music_item(mg_str(music_ui.list?music_ui.list:""),"$.rooms",0).len&&
            !ui_settings_seen(music_room_menu_discovery)?music_room_menu_discovery:
        social_page!=7&&picker_new?picker_new:
        social_page!=7&&music_rooms_active()&&(music_ui.host==d->self_id||music_ui.public_room)&&!ui_settings_seen("social.music_rooms.previous_track")?"social.music_rooms.previous_track":
        social_page!=7&&!ui_settings_seen("social.music_rooms.track_details")?"social.music_rooms.track_details":
        social_page!=7&&music_flag(snapshot,"$.playlistControls")&&!ui_settings_seen("social.music_rooms.play_now")?"social.music_rooms.play_now":
        social_page!=7&&!ui_settings_seen("social.music_rooms.chat_actions")?"social.music_rooms.chat_actions":
        social_page!=7&&!ui_settings_seen("social.music_rooms.chat_stickers")?"social.music_rooms.chat_stickers":
        social_page!=7&&music_item(snapshot,"$.choices",0).len&&!ui_settings_seen("social.music_rooms.developers_choice")?"social.music_rooms.developers_choice":
        social_page!=7&&(music_flag(snapshot,"$.chatImages")||music_flag(snapshot,"$.chatVoice"))&&!ui_settings_seen("social.music_rooms.chat_media")?"social.music_rooms.chat_media":NULL;
    if(new_key&&!(music_ui.chat_unread&&(social_page!=7||music_ui.tab!=1)))social_navigation_new(new_key,lo,hi);
  }
  if((i==2||i==6)&&social_page!=i&&!ui_settings_seen("SYSTEM_NOTICE_TRANSLATE")&&(i!=6||ui_settings_seen("TEXT_REGIONAL_CHAT"))){
    for(size_t j=0;j<d->message_count;j++){
      const social_message* m=&d->messages[j];
      if(m->channel==channels[i]&&m->system&&!m->system_localized&&m->text[0]){
        social_navigation_new("SYSTEM_NOTICE_TRANSLATE",lo,hi);break;
      }
    }
  }
  if(i==6&&!ui_settings_seen("TEXT_REGIONAL_CHAT"))social_navigation_new("TEXT_REGIONAL_CHAT",lo,hi);
  if(chat_shortcut&&!(music_ui.chat_unread&&(social_page!=7||music_ui.tab!=1))&&
      !ui_settings_seen("social.music_rooms.chat_shortcut"))social_navigation_new("social.music_rooms.chat_shortcut",lo,hi);
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",allowed?name:LocalizeText("TEXT_RANKING_NEEDS_REGION"));
  if(badge){
    float radius=toolbar_bubble_radius(badge);
    toolbar_bubble(dropdown?(ImVec2){hi.x-radius-3,lo.y+radius+2}:(ImVec2){hi.x-5,lo.y+7},badge);
  }
  igEndDisabled();
 }
 }
 if(dropdown){
  if(show)igEndCombo();
  tour_target_rect("social.nav",nav_low,nav_high);
  int total=music_ui.chat_unread;
  for(int i=0;i<8;i++){
    total+=counts[i];
    if(channels[i]>=0)total+=unread_mentions(d,channels[i]);
  }
  total+=unread_mentions(d,SOCIAL_STAFF);
  if(total)toolbar_bubble((ImVec2){nav_high.x-(nav_high.y-nav_low.y)-toolbar_bubble_radius(total)-4,(nav_low.y+nav_high.y)*.5f},total);
 }else{
  igEndChild();tour_target("social.nav");igSameLine(0,14);
 }
 ui_social_begin_child("##social_content",(ImVec2){0,0},0,0);
}
// The tour of the Social window (ui/tour.c): its sections and buttons, then, through the cogwheel, My Settings.
static const tour_step social_tour[]={
 {"welcome","TEXT_TOUR_SOCIAL_WELCOME","TEXT_TOUR_SOCIAL_WELCOME_BODY",{NULL}},
 {"nav","TEXT_TOUR_SOCIAL_NAV","TEXT_TOUR_SOCIAL_NAV_BODY",{"social.nav"}},
 {"tags","TEXT_TOUR_SOCIAL_TAGS","TEXT_TOUR_SOCIAL_TAGS_BODY",{"social.tags"}},
 {"events","TEXT_TOUR_SOCIAL_EVENTS","TEXT_TOUR_SOCIAL_EVENTS_BODY",{"social.events"}},
 {"skins","TEXT_TOUR_SOCIAL_SKINS","TEXT_TOUR_SOCIAL_SKINS_BODY",{"social.skins"}},
 {"clips","TEXT_TOUR_SOCIAL_CLIPS","TEXT_TOUR_SOCIAL_CLIPS_BODY",{"social.clips"}},
 {"configs","TEXT_TOUR_SOCIAL_CONFIGS","TEXT_TOUR_SOCIAL_CONFIGS_BODY",{"social.configs"}},
 {"notices","TEXT_TOUR_SOCIAL_NOTICES","TEXT_TOUR_SOCIAL_NOTICES_BODY",{"social.notices","social.bell"}},
 {"help","TEXT_TOUR_SOCIAL_HELP","TEXT_TOUR_SOCIAL_HELP_BODY",{"social.help"}},
 {"cog","TEXT_TOUR_SOCIAL_COG","TEXT_TOUR_SOCIAL_COG_BODY",{"social.cog"},true},
 {"ms_account","TEXT_TOUR_MS_ACCOUNT","TEXT_TOUR_MS_ACCOUNT_BODY",{"social.ms.account"}},
 {"ms_region","TEXT_TOUR_MS_REGION","TEXT_TOUR_MS_REGION_BODY",{"social.ms.region"}},
 {"ms_notify","TEXT_TOUR_MS_NOTIFY","TEXT_TOUR_MS_NOTIFY_BODY",{"social.ms.notify"}},
 {"ms_rewards","TEXT_TOUR_MS_REWARDS","TEXT_TOUR_MS_REWARDS_BODY",{"social.ms.rewards"}},
 {"ms_more","TEXT_TOUR_MS_MORE","TEXT_TOUR_MS_MORE_BODY",{"social.ms.more"}},
};
static const tour_step social_configs_tour[]={{"configs","TEXT_TOUR_SOCIAL_CONFIGS","TEXT_TOUR_SOCIAL_CONFIGS_BODY",{"social.configs"}}};
// While the tour is on My Settings: My Profile open on its settings, at the first page of the group explained.
static void social_tour_drive(tenv* env,const social_snapshot* d){
 const social_profile* me=social_get_profile(d,d->self_id);
 bool allowed=d->available&&me&&me->ready&&!(env->usr->gdata.curr_screen==PLAYING&&env->usr->gdata.conn==CONNECTED);
 // The Config Repository (2026-11-23): in the tour above for those who have not seen it; those who have get its step
 // alone, once.
 if(tour_at("social","configs"))ui_settings_mark_seen("TOUR_social_configs");
 if(ui_settings_seen("TOUR_social")&&!tour_running("social")&&tour_offer("social_configs",social_configs_tour,1,allowed))return;
 if(!tour_offer("social",social_tour,(int)(sizeof(social_tour)/sizeof(social_tour[0])),allowed))return;
 if(tour_action("social","cog")){raise_window(&my_profile_open);my_profile_settings=true;}
 // Each group starts on its first page; the player may click through its pages meanwhile.
 int page=tour_entered("social","ms_account")?0:tour_entered("social","ms_region")?2:tour_entered("social","ms_notify")?5:tour_entered("social","ms_rewards")?6:tour_entered("social","ms_more")?8:-1;
 if(page<0)return;
 if(!my_profile_open||!my_profile_settings){raise_window(&my_profile_open);my_profile_settings=true;}
 profile_settings_page=page;
}
void ui_social_render(tenv* env) {
  ImGuiStyle render_style=social_modern_begin();
  ImFont* font=env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];
  if(font)igPushFont(font,font->LegacySize);
  social_env=env;const social_snapshot* d=social_service_get(&service);ImGuiViewport* viewport=igGetMainViewport();
  fx_poll();
  // Summoned into a ticket and not yet answered: the ticket is all there is. Closing it closes Social.
  {const social_report* summon=pending_summon(d);
    if(summon){ticket_id=summon->id;ticket_open=true;draw_ticket_chat();if(!ticket_open)social_open=false;if(font)igPopFont();social_modern_end(render_style);return;}}
  if(ds_open){
    const social_profile* developer=social_get_profile(d,d->self_id);
    if(!developer||developer->community_role<3||account_suspended(developer))ds_reset();
    else {
      decoration_studio_page(d);
      if(font)igPopFont();
      social_modern_end(render_style);
      return;
    }
  }
  igSetNextWindowPos((ImVec2){viewport->Pos.x+10,viewport->Pos.y+60},ImGuiCond_Always,(ImVec2){0,0});
  bool overlay=social_panels_overlay();
  bool side_needed=!overlay&&(chat_only_open||profile_open||my_profile_open||dashboard_open||dm_open||team_chat_open||teams_open||new_chat_open||notices_open||streams_open||help_open||admin_open||create_clan_open||events_open||tags_open||achievement_list_open||achievement_open||activity.open||social_panels_recent());
  ImGuiWindow* social_window=igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A"));
  bool reopening=social_reset_geometry||!social_window||social_window->LastFrameActive<igGetFrameCount()-1;
  bool horizontal_nav=false;
#ifdef __ANDROID__
  static bool previous_horizontal_nav;
  horizontal_nav=viewport->WorkSize.y>viewport->WorkSize.x;
  if(horizontal_nav!=previous_horizontal_nav)reopening=true;
  previous_horizontal_nav=horizontal_nav;
#endif
  if(reopening&&!overlay){
    igSetNextWindowSize((ImVec2){side_needed?fminf(940,social_panel_left_max()):fminf(940,viewport->Size.x-20),viewport->Size.y-80},ImGuiCond_Always);
    igSetNextWindowCollapsed(false,ImGuiCond_Always);
  }
  if(side_needed){if(!social_panel_reserved){social_panel_restore_width=social_window?social_window->SizeFull.x:fminf(940,viewport->Size.x-20);social_panel_reserved=true;}if(!reopening&&social_window&&social_window->SizeFull.x>social_panel_left_max())igSetNextWindowSize((ImVec2){social_panel_left_max(),social_window->SizeFull.y},ImGuiCond_Always);}
  else if(social_panel_reserved){if(!reopening&&social_window)igSetNextWindowSize((ImVec2){fminf(social_panel_restore_width,viewport->Size.x-20),social_window->SizeFull.y},ImGuiCond_Always);social_panel_reserved=false;}
  social_reset_geometry=false;
  igSetNextWindowSizeConstraints((ImVec2){side_needed?fminf(260,social_panel_left_max()):fminf(620,viewport->Size.x-20),240},(ImVec2){side_needed?social_panel_left_max():viewport->Size.x-(overlay?16:20),viewport->Size.y-70},NULL,NULL);
  ImGuiWindowFlags root_flags=ImGuiWindowFlags_NoMove;
  if(side_needed&&social_panels_stacked())root_flags|=ImGuiWindowFlags_NoBringToFrontOnFocus;
  if(overlay){
    static bool overlay_was_open;
    bool covered=ui_social_mobile_overlay_open();
    root_flags|=ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoResize;
    igSetNextWindowPos((ImVec2){viewport->WorkPos.x+8,viewport->WorkPos.y+64},ImGuiCond_Always,(ImVec2){0,0});
    igSetNextWindowSize((ImVec2){viewport->WorkSize.x-16,viewport->WorkSize.y-72},ImGuiCond_Always);
    igSetNextWindowCollapsed(false,ImGuiCond_Always);
    if(covered)root_flags|=ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoBringToFrontOnFocus;
    else if(reopening||overlay_was_open)igSetNextWindowFocus();
    overlay_was_open=covered;
  }
  if(igBegin(LocalizeLabel("TEXT_SOCIAL_F1B7505A"),&social_open,root_flags)) {ui_social_theme_background();track_social_keyboard_focus();
    // The first snapshot is still on its way: the window stays greyed out under a spinner, for at least a second so it does not flash.
    static double login_started=-1;bool logging_in=service.session.user_id&&!d->available&&service.connecting;
    if(logging_in&&login_started<0)login_started=igGetTime();
    bool login_overlay=logging_in||(login_started>=0&&igGetTime()-login_started<1.0);if(!login_overlay)login_started=-1;
    // The account is in use on the mobile app: the window stays greyed out under the server's words for it.
    bool used_elsewhere=service.in_use_elsewhere&&!d->available;if(used_elsewhere)login_overlay=true;
    // Same for an unofficial copy while the server refuses those (official_builds.go): its words, no spinner.
    if(service.unofficial_client&&!d->available){used_elsewhere=true;login_overlay=true;}
    igBeginDisabled(login_overlay);
    const social_profile* account=social_get_profile(d,d->self_id);bool restricted=account_suspended(account);
    igBeginDisabled(restricted);
    social_tour_drive(env,d);
    social_navigation(d,horizontal_nav);
    if(account){igBeginDisabled(!d->available||!account->ready);igPushID_Str("self_profile_card");
      // The card leaves its right end to the settings button in its top corner.
      float side=igGetFrameHeight(),scale=ui_social_button_scale();const float margin=5;
      ImVec2 card,card_room;igGetCursorScreenPos(&card);igGetContentRegionAvail(&card_room);
      if(scale>1)side=fminf(side*scale,fmaxf(side,card_room.x/6));
      member_controls_width=side*2+margin*3+(d->warning_count?side+margin:0);
      member_controls_height=side+margin*2;
      bool card_clicked=user_card_base(d,account,LocalizeText("TEXT_MY_PROFILE_991BFA01"),NULL,0);
      member_controls_width=member_controls_height=0;
      if(card_clicked){raise_window(&my_profile_open);my_profile_settings=false;}
      // New achievements and clan applications wait behind the buttons inside My Profile: the bubble on the
      // card leads there, until the profile is open and its own bubbles take over.
      if(!my_profile_open||my_profile_settings)toolbar_bubble((ImVec2){card.x+9,card.y+5},profile_shortcut_count(d));
      ImVec2 after;igGetCursorScreenPos(&after);
      // The account switcher left of the cogwheel (accounts_ui.inc), active warnings left of it (staff_requests_ui.inc).
      accounts_button((ImVec2){card.x+card_room.x-margin*2-side*2,card.y+margin},side);
      my_warnings_button(d,(ImVec2){card.x+card_room.x-margin*3-side*3,card.y+margin},side);
      igSetCursorScreenPos((ImVec2){card.x+card_room.x-margin-side,card.y+margin});
      // Blue while the settings page is open, like the cogwheel inside My Profile, and it toggles the same way.
      bool active=my_profile_open&&my_profile_settings&&social_panel_selected(LocalizeLabel("TEXT_MY_PROFILE_991BFA01"));
      if(active)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.26f,.59f,.98f,.6f});
      if(icon_button("##card_settings",0xe994,side)){raise_window(&my_profile_open);my_profile_settings=!active;}tour_target("social.cog");
      if(active)igPopStyleColor(1);
      // Quests to claim: the bubble leads from here to the Rewards tab of the settings.
      if(!active){ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);toolbar_bubble((ImVec2){max.x-2,min.y+2},profile_settings_badge(d));}
      if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(active?"TEXT_BACK_TO_PROFILE":"TEXT_CARD_SETTINGS_TOOLTIP"));
      igSetCursorScreenPos(after);igPopID();igEndDisabled();}
    igTextColored(d->available?(ImVec4){.3f,1,.4f,1}:service.connecting?(ImVec4){1,.65f,.25f,1}:(ImVec4){1,.3f,.3f,1},"%s",d->status);
    // Local test accounts: only against a local development server, never a hosted one.
    {static int local=-1;if(local<0){char url[192];social_identity_server(url,sizeof(url));local=!strncmp(url,"http://127.0.0.1",16);}
      if(local){igSameLine(0,10);debug_accounts_menu();}}
    if(service.auth_required){igSameLine(0,12);if(igButton(LocalizeLabel("TEXT_ACCOUNT_LOGIN"),(ImVec2){0,0})){relogin_open=true;account_pending=false;}}
    if(relogin_open)igOpenPopup_Str("##social_relogin",0);
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,12}));if(igBeginPopupModal("##social_relogin",&relogin_open,ImGuiWindowFlags_AlwaysAutoResize)){if(!service.auth_required){relogin_open=false;account_pending=false;igCloseCurrentPopup();}else{igTextUnformatted(LocalizeText("TEXT_ACCOUNT_LOGIN"),NULL);draw_account_login(d);if(account_pending&&service.feedback_revision!=account_feedback&&service.feedback_error){account_pending=false;}if(service.feedback_error)igTextWrapped("%s",service.feedback);}igEndPopup();}igPopStyleVar(1);
    draw_social_toolbar(env,d,account);
    igSetNextWindowSize((ImVec2){440,360},ImGuiCond_FirstUseEver);
    if(igBeginPopup(LocalizeLabel("TEXT_FRIEND_REQUESTS_460E6EDE"),0)) {
      igText("%s",LocalizeText("TEXT_FRIEND_REQUESTS_460E6EDE"));igSeparator();
      ui_social_begin_child("request_card_list",(ImVec2){0,0},0,0);
      friend_request_cards(d);igEndChild();igEndPopup();
    }
    const social_profile* me=social_get_profile(d,d->self_id);
    igBeginDisabled(!d->available||!me||!me->ready||strcmp(me->accepted_policy,d->policy_version));
    if(true) {
      social_page_tour();
      if(social_page==0) {
        igPushID_Str("all_users");int other_count=0;
        // With a region chosen, the list holds that region's players (and the player themselves), and says so.
        static bool all_users_global;int my_region=region_of_self(d),listed_region=all_users_global?0:my_region;
        ImVec2 filter_room;igGetContentRegionAvail(&filter_room);float filter_width=fmaxf(100,fminf(180,(filter_room.x-12)*.5f));igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(filter_room.x-filter_width*2-12)*.5f));
        bool was_regional=!all_users_global;if(was_regional)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_FrameBg]);if(igButton(LocalizeLabel("TEXT_USERS_GLOBAL"),(ImVec2){filter_width,0}))all_users_global=true;
        igPopStyleColor(was_regional?1:0);
        igSameLine(0,12);igBeginDisabled(!my_region);if(igButton(LocalizeLabel("TEXT_USERS_MY_REGION"),(ImVec2){filter_width,0}))all_users_global=false;
        if(me&&me->country[0]){ImVec2 at;igGetItemRectMin(&at);ui_social_draw_flag(igGetWindowDrawList(),(ImVec2){at.x+8,at.y+5},me->country,igGetFontSize());}igEndDisabled();listed_region=all_users_global?0:my_region;
        if(!service.directory_ready&&!service.directory_pending||service.directory_region!=listed_region){social_service_reset_directory(&service,listed_region);service.directory_pending=true;service.chat_dirty=true;global_user_limit=30;}
        // The player and everyone online first, then those offline or keeping their presence private.
        // The player, their friends online, then everyone else online; after those the Rankers (snakes of the
        // region's top tens played without the client, 30 at most); then those offline.
        int section=-1;
        const social_profile* viewer=social_get_profile(d,d->self_id);bool developer=viewer&&viewer->community_role>=3;
        for(int pass=0;pass<5;pass++){
         // For developers, before the Rankers: the observers (the server's own snakes), every game server's.
         if(pass==3&&developer&&d->observer_count){
           for(int ai=0;ai<2;ai++){bool any=false;for(size_t i=0;i<d->observer_count;i++)if(observer_list_of(d,i)<3&&d->observers[i].ai==(bool)ai)any=true;if(!any)continue;
           igSeparatorText(LocalizeText(ai?"TEXT_AI_OBSERVERS":"TEXT_OBSERVERS"));section=-1;
           for(size_t i=0;i<d->observer_count;i++){if(observer_list_of(d,i)>=3||d->observers[i].ai!=(bool)ai)continue;igPushID_Int(-1000-(int)i);ranker_card_of(d->observers[i].name,d->observers[i].server,d->observers[i].score,true);igPopID();}}
         }
         // Always expose the settings, even when the threshold or clan filter hides every ranker.
         if(pass==3){ranker_settings(d);section=-1;}
         int ranker_least=social_env?social_env->usr->usrs.ranker_min_score:RANKER_SCORE_DEFAULT;
         for(size_t i=0,listed=0;pass==3&&i<d->ranker_count&&listed<30;i++){
           if(d->rankers[i].score<ranker_least||!ranker_filter_matches(d->rankers[i].clan))continue;
           listed++;
           igPushID_Int(-1-(int)i);ranker_card(d->rankers[i].name,d->rankers[i].server,d->rankers[i].score);igPopID();
         }
         for(size_t i=0;i<(service.directory_ready?service.directory_count:d->user_count);i++){
          const social_profile* user=service.directory_ready?service.directory_profiles+i:d->users+i;if(user->id==99999||own_block(d,user->id)||other_block(d,user->id))continue;
          int group=all_user_group(d,user);bool online_friend=group==1&&social_are_friends(d,d->self_id,user->id);
          if((pass==0?group!=0:pass==1?!online_friend:pass==2?group!=1||online_friend:group!=pass-1))continue;
          if(listed_region&&user->region!=listed_region&&user->id!=d->self_id)continue;
          other_count++;if(other_count>global_user_limit)continue;
          if(section!=group/2){section=group/2;igSeparatorText(LocalizeText(section?"TEXT_OFFLINE_A1794783":"TEXT_ONLINE_0D21BD52"));}
          igPushID_Int((int)user->id);char detail[100];player_detail(d,user,detail,sizeof(detail));
          user_card_actions=true;bool open_user=user_card(d,user,detail);user_card_actions=false;if(open_user)open_profile(user->id);igPopID();
         }
        }igPopID();
        // Load More and Collapse, centred together on one row (user, 2026-11-14).
        {bool more=!service.directory_ready||global_user_limit<(int)service.directory_count||(service.directory_count<SOCIAL_DIRECTORY_USERS&&service.directory_offset<(int)service.directory_total),first=global_user_limit>30;
         float row=(more?action_width(LocalizeText("TEXT_SHOW_30_MORE_3B55798B")):0)+(first?action_width(LocalizeText("TEXT_SHOW_FIRST_30_2B6D5504")):0)+(more&&first?igGetStyle()->ItemSpacing.x:0);
         if(more||first){igSpacing();center_row(row);}
         if(more){igBeginDisabled(service.directory_pending);if(igButton(LocalizeLabel("TEXT_SHOW_30_MORE_3B55798B"),(ImVec2){0,0})){global_user_limit+=30;if(!service.directory_ready||global_user_limit>(int)service.directory_count){service.directory_pending=true;service.chat_dirty=true;}}igEndDisabled();}
         if(first){if(more)igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_SHOW_FIRST_30_2B6D5504"),(ImVec2){0,0}))global_user_limit=30;}}
        
      }
      if(social_page==1) {draw_private_conversations(d);}
      if(social_page==2){draw_chat(SOCIAL_GLOBAL,0,global_input);}
      if(social_page==6){draw_chat(SOCIAL_REGIONAL,0,regional_input);}
      if(social_page==3) {
        team_chat_list(d);
      }
      // The ranking is the region's: without a region it is greyed out, and says what to do.
      {bool regional=region_of_self(d)!=0;igBeginDisabled(!regional);bool ranking_open=social_page==4;igEndDisabled();
        if(!regional&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_RANKING_NEEDS_REGION"));
        if(ranking_open){if(regional)draw_ranking(env,d);else centered_heading(LocalizeText("TEXT_RANKING_NEEDS_REGION"),(ImVec4){.65f,.7f,.75f,1});}}
      if(social_page==5){draw_tickets(d);}
      if(social_page==7){music_room_page(d);}
      
    }igEndDisabled();
    igEndChild();
    igEndDisabled();
    igEndDisabled();
    if(login_overlay){
      ImVec2 min,size,label;igGetWindowPos(&min);igGetWindowSize(&size);const char* text=used_elsewhere?d->status:LocalizeText("TEXT_SOCIAL_LOGGING_IN");float wrap=fmaxf(120,size.x-48);igCalcTextSize(&label,text,NULL,false,wrap);
      ImDrawList* draw=igGetWindowDrawList();ImVec2 center={min.x+size.x*.5f,min.y+size.y*.5f};float turn=(float)igGetTime()*6;
      ImDrawList_PushClipRect(draw,min,(ImVec2){min.x+size.x,min.y+size.y},false);
      ImDrawList_AddRectFilled(draw,min,(ImVec2){min.x+size.x,min.y+size.y},0x99000000,0,0);
      if(!used_elsewhere){ImDrawList_PathClear(draw);ImDrawList_PathArcTo(draw,(ImVec2){center.x,center.y-22},16,turn,turn+4.4f,32);ImDrawList_PathStroke(draw,0xffffffff,0,3);}
      ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){center.x-label.x*.5f,center.y+8},0xffffffff,text,NULL,wrap,NULL);
      ImDrawList_PopClipRect(draw);
    }
  }igEnd();
  const social_profile* current=social_get_profile(d,d->self_id);
  if(!account_suspended(current)){
  draw_events();draw_snake_tags();draw_config_repo();draw_death_replay();draw_staff_inspect(social_service_get(&service));draw_profile();draw_my_profile(env);appearance_leave_check();draw_rewards_center();draw_new_chat();draw_dm();draw_team_chat();draw_teams();draw_dashboard();draw_notices();draw_report();draw_admin();draw_my_warnings();draw_staff_sender();draw_create_clan();draw_account_setup();draw_skin_review(env);draw_user_actions();draw_staff_chat();draw_ticket_chat();draw_member_suspension();draw_kick_confirm();draw_clan_servers();draw_clan_competition();draw_chat_server_popup();}
  if(ds_open){igSetNextWindowFocus();decoration_studio_page(d);}
  draw_suspension(d,current);
  if(font)igPopFont();
  social_modern_end(render_style);
}
static void draw_chat_only(tenv* env){
 if(!chat_only_open)return;social_env=env;const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
 if(social_open)align_social_window(LocalizeLabel("TEXT_CHATS_EF5B4049"),650);
 else {
  // On its own it opens below the Chats button, half as tall as beside the social window.
  ImGuiViewport* viewport=igGetMainViewport();ImGuiWindow* existing=igFindWindowByName(LocalizeLabel("TEXT_CHATS_EF5B4049"));
  igSetNextWindowPos(chats_anchor_frame>=igGetFrameCount()-1?chats_anchor:(ImVec2){viewport->Pos.x+10,viewport->Pos.y+60},ImGuiCond_Appearing,(ImVec2){0,0});
  igSetNextWindowSize((ImVec2){existing?existing->Size.x:650,fmaxf(240,(viewport->Size.y-80)*.5f)},ImGuiCond_Appearing);
 }
 if(begin_auxiliary(LocalizeLabel("TEXT_CHATS_EF5B4049"),&chat_only_open)){track_social_keyboard_focus();
 if(!me||!me->ready||account_suspended(me)||strcmp(me->accepted_policy,d->policy_version))centered_heading(LocalizeText("TEXT_OPEN_SOCIAL_TO_ACCESS_YOUR_ACCOUNT_B35E68D6"),(ImVec4){1,.6f,.3f,1});
 else if(igBeginTabBar("chat_only_tabs",0)){if(unread_tab(LocalizeText("TEXT_GLOBAL_A258B30F"),unread_channel(d,SOCIAL_GLOBAL))){draw_chat(SOCIAL_GLOBAL,0,global_input);igEndTabItem();}if(unread_tab(LocalizeText("TEXT_REGIONAL_CHAT"),unread_channel(d,SOCIAL_REGIONAL))){draw_chat(SOCIAL_REGIONAL,0,regional_input);igEndTabItem();}if(unread_tab(LocalizeText("TEXT_PRIVATE_C63EB672"),unread_channel(d,SOCIAL_DM)+unread_channel(d,SOCIAL_STAFF))){draw_private_conversations(d);igEndTabItem();}if(unread_tab(LocalizeText("TEXT_CLAN_BDA5CE1B"),unread_channel(d,SOCIAL_TEAM)+incoming_clan_invites(d))){team_chat_list(d);igEndTabItem();}
  // Party (2026-11-21): the chat of the player's party, while in one.
  {const social_party* party=user_party(d,d->self_id);static social_id party_chat_of;if(!party||party->id!=party_chat_of){party_input[0]=0;party_chat_of=party?party->id:0;}
   if(party&&unread_tab(LocalizeText("TEXT_PARTY_CHAT_TAB"),unread_channel(d,SOCIAL_PARTY))){draw_chat(SOCIAL_PARTY,party->id,party_input);igEndTabItem();}}
  igEndTabBar();}
 }igEnd();if(!social_open&&!account_suspended(me)){draw_dm();draw_team_chat();draw_staff_chat();draw_new_chat();draw_profile();draw_user_actions();draw_report();}}
// Opens a stream or its uploader's page in the browser. Only the canonical
// forms the server builds are accepted, so nothing else can reach the shell.
static void open_stream_url(const char* url) {
  if(strncmp(url,"https://www.twitch.tv/",22)&&strncmp(url,"https://www.youtube.com/watch?v=",32)&&strncmp(url,"https://www.youtube.com/channel/",32)&&strncmp(url,"https://www.youtube.com/@",25))return;
  for(const char* p=url+8;*p;p++)if(!isalnum((unsigned char)*p)&&!strchr("._-/?=@",*p))return;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  ShellExecuteA(NULL,"open",url,NULL,NULL,SW_SHOWNORMAL);
#else
  char command[200];snprintf(command,sizeof(command),"xdg-open '%s' >/dev/null 2>&1 &",url);if(system(command)){}
#endif
}
// Opens the server's Twitch sign-in page for a link attempt. state is the
// server's one-time code; only hex after the configured https origin reaches the shell.
static void open_twitch_link(const char* state) {
  char origin[192],url[320];social_identity_server(origin,sizeof(origin));
  if(strlen(state)!=64||strncmp(origin,"https://",8))return;
  for(const char* c=state;*c;c++)if(!isxdigit((unsigned char)*c))return;
  for(const char* c=origin+8;*c;c++)if(!isalnum((unsigned char)*c)&&!strchr(".-:",*c))return;
  snprintf(url,sizeof(url),"%s/v1/twitch/link?state=%s",origin,state);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  ShellExecuteA(NULL,"open",url,NULL,NULL,SW_SHOWNORMAL);
#else
  char command[360];snprintf(command,sizeof(command),"xdg-open '%s' >/dev/null 2>&1 &",url);if(system(command)){}
#endif
}
// After Link Twitch is pressed, the browser opens once the server's new code arrives.
static bool twitch_link_wait;static double twitch_link_deadline;static char twitch_link_seen[72];
static void twitch_link_poll(const social_snapshot* d) {
  if(!twitch_link_wait)return;
  if(igGetTime()>twitch_link_deadline){twitch_link_wait=false;return;}
  if(!d->self_twitch_state[0]||!strcmp(d->self_twitch_state,twitch_link_seen))return;
  twitch_link_wait=false;snprintf(twitch_link_seen,sizeof(twitch_link_seen),"%s",d->self_twitch_state);open_twitch_link(d->self_twitch_state);
}
// Settings > Social Media: one sign-in in the browser per platform, then the listed stream shows its player.
typedef struct channel_platform {
  const char *icon,*link,*hint,*linked,*unavailable;
  ImVec4 button,hovered,active;int start,stop;
} channel_platform;
static void channel_link_text(const channel_platform* platform,const char* channel,char* out,size_t size) {
  char linked[96];
  if(!channel[0]){snprintf(out,size,"%s  %s",platform->icon,LocalizeText(platform->link));return;}
  snprintf(linked,sizeof(linked),LocalizeText(platform->linked),channel);snprintf(out,size,"%s  %s",platform->icon,linked);
}
static float channel_link_width(const channel_platform* platform,const char* channel) {
  char shown[128];channel_link_text(platform,channel,shown,sizeof(shown));return action_width(shown);
}
// One platform's entry at the cursor, a button in its brand colour: the sign-in, or once linked
// the channel's name, which opens a small menu to visit the channel (url, "" when unknown) or unlink it.
static void channel_link_row(const social_snapshot* d,const social_profile* me,const channel_platform* platform,const char* channel,const char* url,bool offered) {
  bool revoked=me->stream_link_revoked,can_link=offered&&service.session.user_id&&me->ready&&self_verified(d)&&!revoked;
  char shown[128];channel_link_text(platform,channel,shown,sizeof(shown));
  char label[176];snprintf(label,sizeof(label),"%s###%s",shown,platform->link);
  igBeginDisabled(!channel[0]&&!can_link);
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,1,1,1});igPushStyleColor_Vec4(ImGuiCol_Button,platform->button);igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,platform->hovered);igPushStyleColor_Vec4(ImGuiCol_ButtonActive,platform->active);
  bool pressed=igButton(label,(ImVec2){0,0});igPopStyleColor(4);
  if(!channel[0]) {
    if(pressed&&run((social_command){.action=SOCIAL_LINK_TWITCH,.value=platform->start})){twitch_link_wait=true;twitch_link_deadline=igGetTime()+20;snprintf(twitch_link_seen,sizeof(twitch_link_seen),"%s",d->self_twitch_state);}
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){if(can_link)igSetTooltip("%s",LocalizeText(platform->hint));else error_tooltip(LocalizeText(!offered?platform->unavailable:revoked?"TEXT_STREAM_LINK_REVOKED":"TEXT_LINK_STREAM_REQUIRES"));}
    return;
  }
  igEndDisabled();
  if(pressed)igOpenPopup_Str(platform->linked,0);
  if(igBeginPopup(platform->linked,0)) {
    igBeginDisabled(!url[0]);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,1,1,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.38f,.82f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.5f,1,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.08f,.3f,.68f,1});
    if(igButton(LocalizeLabel("TEXT_OPEN_CHANNEL"),(ImVec2){0,0})){open_stream_url(url);igCloseCurrentPopup();}
    igPopStyleColor(4);igEndDisabled();igSameLine(0,-1);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,1,1,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.7f,.12f,.12f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.9f,.2f,.2f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.55f,.08f,.08f,1});
    if(igButton(LocalizeLabel("TEXT_UNLINK_STREAM"),(ImVec2){0,0})){run((social_command){.action=SOCIAL_LINK_TWITCH,.value=platform->stop});igCloseCurrentPopup();}
    igPopStyleColor(4);
    igEndPopup();
  }
}
static void draw_social_media_settings(const social_snapshot* d,const social_profile* me) {
  // Each platform's glyph and brand colour: Twitch purple (#9146FF), YouTube red.
  static const channel_platform twitch={"\uea9f","TEXT_LINK_TWITCH","TEXT_LINK_TWITCH_HINT","TEXT_TWITCH_LINKED","SERVER_TWITCH_UNAVAILABLE",{.569f,.275f,1,1},{.663f,.439f,1,1},{.467f,.173f,.91f,1},1,0};
  static const channel_platform youtube={"\uea9d","TEXT_LINK_YOUTUBE","TEXT_LINK_YOUTUBE_HINT","TEXT_YOUTUBE_LINKED","SERVER_YOUTUBE_UNAVAILABLE",{.8f,.1f,.1f,1},{1,.2f,.2f,1},{.65f,.05f,.05f,1},6,7};
  igSeparatorText(LocalizeText("TEXT_SOCIAL_MEDIA"));
  // The player's own profile carries where each linked channel lives.
  char twitch_url[128]="",youtube_url[128]="";
  if(me->twitch[0])snprintf(twitch_url,sizeof(twitch_url),"https://www.twitch.tv/%s",me->twitch);
  if(!strncmp(me->youtube,"channel/",8)||me->youtube[0]=='@')snprintf(youtube_url,sizeof(youtube_url),"https://www.youtube.com/%s",me->youtube);
  // Side by side, centred as a pair; one above the other when the window is too narrow for both.
  ImVec2 room;igGetContentRegionAvail(&room);
  float twitch_width=channel_link_width(&twitch,d->self_twitch),youtube_width=channel_link_width(&youtube,d->self_youtube),gap=igGetStyle()->ItemSpacing.x*2;
  bool paired=twitch_width+gap+youtube_width<=room.x;float left=igGetCursorPosX();
  igSetCursorPosX(left+fmaxf(0,(room.x-(paired?twitch_width+gap+youtube_width:twitch_width))*.5f));
  channel_link_row(d,me,&twitch,d->self_twitch,twitch_url,d->twitch_linking);
  if(paired)igSameLine(0,gap);else igSetCursorPosX(left+fmaxf(0,(room.x-youtube_width)*.5f));
  channel_link_row(d,me,&youtube,d->self_youtube,youtube_url,d->youtube_linking);
}
// "Added by @handle" (or "Player @handle" for a linked channel) at the cursor; the handle opens that player's profile.
static void stream_added_by(const social_snapshot* d,const social_stream* st) {
  social_id user=st->owner?st->owner:st->user;
  const social_profile* p=social_get_profile(d,user);char handle[48];snprintf(handle,sizeof(handle),"@%s",p&&p->handle[0]?p->handle:"?");
  igTextDisabled("%s",LocalizeText(st->owner?"TEXT_STREAM_PLAYER":"TEXT_STREAM_ADDED_BY"));igSameLine(0,5);
  ImVec2 size;igCalcTextSize(&size,handle,NULL,false,-1);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.35f,.7f,1,1});
  bool clicked=igSelectable_Bool(handle,false,0,size);igPopStyleColor(1);
  if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
  if(clicked&&p)open_profile(user);
}
static void stream_detail_row(const char* label,const char* value){igTableNextRow(0,0);igTableSetColumnIndex(0);igTextDisabled("%s",label);igTableSetColumnIndex(1);profile_value(value);}
static social_id stream_picture;static int stream_picture_request;
static void stream_count_text(char* out,size_t size,int value){if(value<0)snprintf(out,size,"%s",LocalizeText("TEXT_NOT_AVAILABLE"));else snprintf(out,size,"%d",value);}
// Voting and linking need a signed-in account, verified where the server uses email.
static bool stream_can_interact(const social_snapshot* d){const social_profile* me=social_get_profile(d,d->self_id);return service.session.user_id&&me&&me->ready&&(!d->email_enabled||self_verified(d));}
static void stream_no_thumbnail(ImVec2 center,float font_size) {
  const char* text=LocalizeText("TEXT_NO_THUMBNAIL");const char* split=strchr(text,' ');float scale=font_size/igGetFontSize();ImDrawList* draw=igGetWindowDrawList();
  ImVec2 first,second={0,0};igCalcTextSize(&first,text,split,false,-1);if(split)igCalcTextSize(&second,split+1,NULL,false,-1);
  float y=center.y-(split?font_size:font_size*.5f);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),font_size,(ImVec2){center.x-first.x*scale*.5f,y},0xffb0b0b0,text,split,0,NULL);
  if(split)ImDrawList_AddText_FontPtr(draw,igGetFont(),font_size,(ImVec2){center.x-second.x*scale*.5f,y+font_size},0xffb0b0b0,split+1,NULL,0,NULL);
}
// Round preview in a thin frame; a black disc reading "No Thumbnail" without one.
static void stream_thumbnail(const social_stream* st,ImVec2 center,float radius) {
  ImVec2 min={center.x-radius,center.y-radius},max={center.x+radius,center.y+radius};
  if(!igIsRectVisible_Vec2(min,max))return;ImDrawList* draw=igGetWindowDrawList();
  if(st->has_thumbnail)draw_picture(st->thumbnail,64,64,min,(ImVec2){radius*2,radius*2});
  else {ImDrawList_AddCircleFilled(draw,center,radius,0xff000000,32);stream_no_thumbnail(center,fminf(igGetFontSize(),radius*.38f));}
  ImDrawList_AddCircle(draw,center,radius,0xff707070,32,1.5f);
}
// Enlarged preview. level tells the two places it can be opened from apart.
static void stream_picture_popup(const social_snapshot* d,int level) {
  if(stream_picture_request==level){stream_picture_request=0;igOpenPopup_Str("##stream_picture",0);}
  ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(!igBeginPopupModal("##stream_picture",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  const social_stream* st=NULL;for(size_t i=0;i<d->stream_count;i++)if(d->streams[i].id==stream_picture)st=&d->streams[i];
  // The sharp version is downloaded when this opens; the small one shows meanwhile.
  int pw=0,ph=0;const uint32_t* full=st?decoded_original(social_remote_stream_picture(&service,st->id),&pw,&ph):NULL;
  ImVec2 pos;igGetCursorScreenPos(&pos);float side=320;
  if(!full)igDummy((ImVec2){side,side});
  if(full){ImVec2 size={512,roundf(512.0f*ph/pw)};igDummy(size);draw_picture_shape(full,pw,ph,pos,size,false);}
  else if(st&&st->has_thumbnail)draw_picture_shape(st->thumbnail,64,64,pos,(ImVec2){side,side},false);
  else {ImDrawList_AddRectFilled(igGetWindowDrawList(),pos,(ImVec2){pos.x+side,pos.y+side},0xff000000,0,0);stream_no_thumbnail((ImVec2){pos.x+side*.5f,pos.y+side*.5f},igGetFontSize());}
  ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")))*.5f));
  if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))igCloseCurrentPopup();
  ui_dismiss_popup_outside();
  igEndPopup();
}
static social_id stream_menu_id;static int stream_menu_request;static ImVec2 stream_menu_pos;static char stream_report_reason[100];
// Three-dot button of a stream; level tells the card list (1) from the enlarged view (2).
static void stream_menu_button(const social_stream* st,ImVec2 pos,float height,int level) {
  ImVec2 after;igGetCursorScreenPos(&after);igSetCursorScreenPos(pos);
  if(igInvisibleButton("##stream_menu",(ImVec2){20,height},0)){stream_menu_id=st->id;stream_menu_request=level;igGetMousePos(&stream_menu_pos);}
  ImU32 color=igIsItemHovered(0)?0xffffffff:0xffbbbbbb;for(int dot=0;dot<3;dot++)ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){pos.x+10,pos.y+height*.5f+(dot-1)*4},1.3f,color,8);
  igSetCursorScreenPos(after);
}
// The menu behind that button, and the reason prompt its Report entry opens.
// A report reaches staff as a support ticket naming the stream.
static void stream_menu_popups(const social_snapshot* d,int level) {
  if(stream_menu_request==level){stream_menu_request=0;igSetNextWindowPos(stream_menu_pos,ImGuiCond_Always,(ImVec2){0,0});igOpenPopup_Str("##stream_actions",0);}
  bool report=false;
  if(igBeginPopup("##stream_actions",0)) {
    const social_profile* me=social_get_profile(d,d->self_id);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.25f,.25f,1});
    if(igSelectable_Bool(LocalizeLabel("TEXT_REPORT_B6CE788D"),false,0,(ImVec2){0,0}))report=true;
    // Staff only: removes the stream and keeps it off the list for six hours.
    if(me&&me->community_role>0&&igSelectable_Bool(LocalizeLabel("TEXT_DELETE_E2D0A549"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_DELETE_STREAM,.item_id=stream_menu_id});
    igPopStyleColor(1);igEndPopup();
  }
  if(report){stream_report_reason[0]=0;igOpenPopup_Str("##stream_report",0);}
  if(igBeginPopupModal("##stream_report",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar)) {
    centered_heading(LocalizeText("TEXT_REPORT_STREAM"),(ImVec4){.9f,.94f,1,1});
    igSetNextItemWidth(320);igInputTextWithHint("##stream_report_reason",LocalizeText("TEXT_REPORT_REASON"),stream_report_reason,sizeof(stream_report_reason),0,NULL,NULL);
    bool empty=true;for(const char* c=stream_report_reason;*c;c++)if(!isspace((unsigned char)*c))empty=false;
    igBeginDisabled(empty||!service.session.user_id);
    if(colored_action(LocalizeLabel("TEXT_REPORT_B6CE788D"),false)&&run((social_command){.action=SOCIAL_REPORT_STREAM,.item_id=stream_menu_id,.text=stream_report_reason}))igCloseCurrentPopup();
    igEndDisabled();igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();
  }
}
// Community Like and Dislike; the viewer's own vote is outlined. Clicking it again withdraws it.
static void stream_vote_button(const social_stream* st,bool like) {
  char label[48];snprintf(label,sizeof(label),LocalizeText(like?"TEXT_LIKE_1914C15A":"TEXT_DISLIKE_96C7B5B1"),like?st->up:st->down);
  int value=like?1:-1;
  if(colored_action(label,like))run((social_command){.action=SOCIAL_VOTE_STREAM,.item_id=st->id,.value=st->vote==value?0:value});
  if(st->vote==value){ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);ImDrawList_AddRect(igGetWindowDrawList(),min,max,like?0xff80ff66:0xff6666ff,3,0,1.5f);}
}
// Enlarged view of one stream; Watch Now and the link are what open the browser.
static void draw_stream_detail(const social_snapshot* d) {
  if(stream_detail_request){stream_detail_request=false;igOpenPopup_Str("##stream_detail",0);}
  ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(!igBeginPopupModal("##stream_detail",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  const social_stream* st=NULL;for(size_t i=0;i<d->stream_count;i++)if(!strcmp(d->streams[i].url,stream_detail))st=&d->streams[i];
  if(!st){igCloseCurrentPopup();igEndPopup();return;}
  bool twitch=!strcmp(st->platform,"twitch");const float width=640,radius=40;igDummy((ImVec2){width,1});
  // Laid out like a profile: picture on the left, title above the uploader.
  ImVec2 pos;igGetCursorScreenPos(&pos);
  stream_menu_button(st,(ImVec2){pos.x+width-20,pos.y},igGetFrameHeight(),2);
  if(igInvisibleButton("##thumbnail",(ImVec2){radius*2,radius*2},0)){stream_picture=st->id;stream_picture_request=2;}
  if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
  stream_thumbnail(st,(ImVec2){pos.x+radius,pos.y+radius},radius);
  igSameLine(0,12);igBeginGroup();
  igPushTextWrapPos(igGetCursorPosX()+width-radius*2-36);igTextUnformatted(st->title[0]?st->title:"-",NULL);igPopTextWrapPos();
  // The uploader's name opens their own page when the server knows it.
  if(st->channel[0]&&st->channel_url[0]) {
    ImVec2 name_size;igCalcTextSize(&name_size,st->channel,NULL,false,-1);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.35f,.7f,1,1});
    if(igSelectable_Bool(st->channel,false,ImGuiSelectableFlags_NoAutoClosePopups,name_size))open_stream_url(st->channel_url);
    igPopStyleColor(1);if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",st->channel_url);}
  } else igTextColored((ImVec4){.55f,.8f,1,1},"%s",st->channel[0]?st->channel:"-");
  igEndGroup();
  igSpacing();
  // The stream itself, 16:9 across the card: the official player in a web view over this place (stream_player.c),
  // or what keeps it from playing. It steps aside while something opens over the card (its menu, its picture),
  // which it would hide, being a window of its own above the game's.
#ifdef __ANDROID__
  // A phone has no WebView2: the stream opens in the Twitch or YouTube app (or the browser) instead.
  if(st->url[0]){char watch[160];snprintf(watch,sizeof(watch),"\xE2\x96\xB6 %s###watch_stream",LocalizeText("TEXT_STREAM_OPEN_APP"));
    if(igButton(watch,(ImVec2){width,igGetFrameHeight()*1.6f}))open_stream_url(st->url);igSpacing();}
  if(0)
#endif
  {char page[256];if(stream_player_page(st->platform,st->url,page,sizeof(page))){
    ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+width,at.y+width*9/16};igDummy((ImVec2){width,end.y-at.y});
    ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,at,end,0xff000000,8,0);ImDrawList_AddRect(draw,at,end,igGetColorU32_Col(ImGuiCol_Border,1),8,0,1);
    bool covered=igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId);
    if(!covered&&social_env&&social_env->wnd)stream_player_show(social_env->wnd->handle,st->platform,st->url,at.x,at.y,end.x-at.x,end.y-at.y);
    else if(covered)stream_player_keep();
    int player=stream_player_state();const char* note=player==STREAM_PLAYER_FAILED?LocalizeText("TEXT_STREAM_PLAYER_UNAVAILABLE"):player==STREAM_PLAYER_READY?NULL:LocalizeText("TEXT_STREAM_PLAYER_LOADING");
    if(note){ImVec2 size;igCalcTextSize(&size,note,NULL,false,width-40);ImVec2 place={at.x+(width-size.x)*.5f,(at.y+end.y-size.y)*.5f};ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),place,0xffb0b8c0,note,NULL,width-40,NULL);}
    igSpacing();}}
  igSeparator();
  if(igBeginTable("stream_details",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){width,0},0)) {
    igTableSetupColumn("##label",ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("##value",ImGuiTableColumnFlags_WidthStretch,3,0);
    char number[32];
    stream_detail_row(LocalizeText("TEXT_STREAM_PLATFORM_LABEL"),twitch?"Twitch":"YouTube");
    stream_count_text(number,sizeof(number),st->viewers);stream_detail_row(LocalizeText("TEXT_STREAM_VIEWERS_LABEL"),number);
    stream_count_text(number,sizeof(number),st->likes);stream_detail_row(LocalizeText("TEXT_STREAM_LIKES_LABEL"),number);
    // A linked channel also shows what its player shares on their profile.
    const social_profile* owner=st->owner?social_get_profile(d,st->owner):NULL;
    if(owner) {
      if(social_field_visible(owner,d->self_id,SOCIAL_HIDE_SCORE)){snprintf(number,sizeof(number),"%d",owner->score);stream_detail_row(LocalizeText("TEXT_STREAM_SCORE"),number);}
      if(social_field_visible(owner,d->self_id,SOCIAL_HIDE_KILLS)){snprintf(number,sizeof(number),"%d",owner->kills);stream_detail_row(LocalizeText("TEXT_STREAM_KILLS"),number);}
      if(social_field_visible(owner,d->self_id,SOCIAL_HIDE_STATS)){snprintf(number,sizeof(number),"%d",owner->best_score);stream_detail_row(LocalizeText("TEXT_STREAM_BEST_SCORE"),number);snprintf(number,sizeof(number),"%d",owner->total_kills);stream_detail_row(LocalizeText("TEXT_STREAM_TOTAL_KILLS"),number);}
    }
    if(st->server[0])stream_detail_row(LocalizeText("TEXT_STREAM_SERVER"),st->server);
    igEndTable();
  }
  ImVec2 room,link_size;igGetContentRegionAvail(&room);igCalcTextSize(&link_size,st->url,NULL,false,-1);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-link_size.x)*.5f));
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.35f,.7f,1,1});
  if(igSelectable_Bool(st->url,false,ImGuiSelectableFlags_NoAutoClosePopups,link_size))open_stream_url(st->url);
  igPopStyleColor(1);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
  if(st->owner||st->user)stream_added_by(d,st);
  // Same compact vote buttons as on the cards.
  igPushFont(igGetFont(),igGetFontSize()*.8f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){4,2});
  igGetContentRegionAvail(&room);
  {char like[48],dislike[48];snprintf(like,sizeof(like),LocalizeText("TEXT_LIKE_1914C15A"),st->up);snprintf(dislike,sizeof(dislike),LocalizeText("TEXT_DISLIKE_96C7B5B1"),st->down);
   igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(like)-action_width(dislike)-igGetStyle()->ItemSpacing.x)*.5f));}
  igBeginDisabled(!d->available||!stream_can_interact(d));stream_vote_button(st,true);igSameLine(0,-1);stream_vote_button(st,false);igEndDisabled();
  igPopStyleVar(1);igPopFont();
  igSeparator();
  igGetContentRegionAvail(&room);float buttons=action_width(LocalizeText("TEXT_WATCH_NOW"))+action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC"))+igGetStyle()->ItemSpacing.x;
  if(st->server[0])buttons+=action_width(LocalizeText("TEXT_JOIN_FD30FE68"))+igGetStyle()->ItemSpacing.x;
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-buttons)*.5f));
  if(colored_action(LocalizeLabel("TEXT_WATCH_NOW"),true))open_stream_url(st->url);
  if(st->server[0]){igSameLine(0,-1);igBeginDisabled(!social_env||social_env->usr->gdata.conn!=DISCONNECTED);if(igButton(LocalizeLabel("TEXT_JOIN_FD30FE68"),(ImVec2){0,0})){join_social_server(st->server);igCloseCurrentPopup();}igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip(LocalizeText("TEXT_JOIN_DISCONNECT_FROM_YOUR_CURRENT_GAME_FIRST_4375E6E3"),st->server);}
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))igCloseCurrentPopup();
  stream_picture_popup(d,2);stream_menu_popups(d,2);
  ui_dismiss_popup_outside();
  igEndPopup();
}
// Help: the questions players ask about the less obvious parts (accounts, VIP, clans, clan events, recording),
// by topic, and a dictionary of the words the client uses. Both are searched by the line at the top.
// The texts are TEXT_HELP_TOPIC_<t>, TEXT_HELP_Q_<n>/TEXT_HELP_A_<n> and TEXT_HELP_TERM_<n>/TEXT_HELP_DEF_<n>.
#define HELP_TOPICS 7
#define HELP_TERMS 24
static const int help_topic_questions[HELP_TOPICS]={3,2,3,5,1,3,1};
static bool help_matches(const char* text,const char* search){
  if(!search[0])return true;size_t length=strlen(search);
  for(;*text;text++){size_t k=0;while(k<length&&text[k]&&tolower((unsigned char)text[k])==tolower((unsigned char)search[k]))k++;if(k==length)return true;}
  return false;
}
// The guided tours (ui/tour.c) Help can start: the tour's key, its name and what it shows, and where it lives
// (screen: a menu screen of its own, not opened from a game).
enum{HELP_TOUR_SOCIAL,HELP_TOUR_EVENTS,HELP_TOUR_TAGS,HELP_TOUR_NOTICE_BOARD,HELP_TOUR_NOTIFICATIONS,HELP_TOUR_PARTNER,HELP_TOUR_HELP,
     HELP_TOUR_SETTINGS,HELP_TOUR_SKIN_EDITOR,HELP_TOUR_SKIN_REPO,HELP_TOUR_COMMUNITY,HELP_TOUR_CLIPS,HELP_TOUR_COUNT};
static const struct{const char* key;const char* name;const char* about;bool screen;}help_tours[HELP_TOUR_COUNT]={
 {"social","TEXT_HELP_TOUR_SOCIAL","TEXT_HELP_TOUR_SOCIAL_BODY",false},
 {"sub_events","TEXT_HELP_TOUR_EVENTS","TEXT_HELP_TOUR_EVENTS_BODY",false},
 {"sub_tags","TEXT_HELP_TOUR_TAGS","TEXT_HELP_TOUR_TAGS_BODY",false},
 {"sub_notice_board","TEXT_HELP_TOUR_NOTICE_BOARD","TEXT_HELP_TOUR_NOTICE_BOARD_BODY",false},
 {"sub_notifications","TEXT_HELP_TOUR_NOTIFICATIONS","TEXT_HELP_TOUR_NOTIFICATIONS_BODY",false},
 {"partner","TEXT_HELP_TOUR_PARTNER","TEXT_HELP_TOUR_PARTNER_BODY",false},
 {"sub_help","TEXT_HELP_TOUR_HELP","TEXT_HELP_TOUR_HELP_BODY",false},
 {"settings","TEXT_HELP_TOUR_SETTINGS","TEXT_HELP_TOUR_SETTINGS_BODY",true},
 {"skin_editor","TEXT_HELP_TOUR_SKIN_EDITOR","TEXT_HELP_TOUR_SKIN_EDITOR_BODY",true},
 {"sub_skin_repo","TEXT_HELP_TOUR_SKIN_REPO","TEXT_HELP_TOUR_SKIN_REPO_BODY",true},
 {"community","TEXT_HELP_TOUR_COMMUNITY","TEXT_HELP_TOUR_COMMUNITY_BODY",true},
 {"sub_clips","TEXT_HELP_TOUR_CLIPS","TEXT_HELP_TOUR_CLIPS_BODY",true},
};
// Opens what the tour is about and starts it there. Help itself closes, except for its own tour.
static void help_start_tour(int tour){
 tenv* env=social_env;if(!env)return;game_data* game=&env->usr->gdata;
 tour_replay(help_tours[tour].key);
 switch(tour){
  case HELP_TOUR_EVENTS:raise_window(&events_open);break;
  case HELP_TOUR_TAGS:raise_window(&tags_open);break;
  case HELP_TOUR_NOTICE_BOARD:raise_window(&notice_board_open);break;
  case HELP_TOUR_NOTIFICATIONS:raise_window(&notices_open);break;
  case HELP_TOUR_PARTNER:partner_open_page();break;
  case HELP_TOUR_SETTINGS:game->curr_screen=SETTINGS;break;
  case HELP_TOUR_SKIN_EDITOR:game->curr_screen=SKIN_EDITOR;break;
  case HELP_TOUR_SKIN_REPO:if(game->curr_screen!=SKIN_REPOSITORY){repository_return=game->curr_screen;game->curr_screen=SKIN_REPOSITORY;}break;
  case HELP_TOUR_COMMUNITY:ui_community_boards_open(env,0);break;
  case HELP_TOUR_CLIPS:ui_community_boards_open(env,4);break;
  default:break;
 }
 if(tour!=HELP_TOUR_HELP)help_open=false;
}
static ImFont* help_bold(void){return social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;}
// A rounded card that grows with what is in it.
static bool help_card_begin(const char* id,ImVec4 fill){
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,fill);igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){1,1,1,.07f});
 igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){14,12});
 bool shown=ui_social_begin_child(id,(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
 igPopStyleVar(2);igPopStyleColor(2);return shown;
}
// The pages, as one segmented control: each segment its label and, while searching, how many it found.
static bool help_segment(const char* label,int found,bool searching,bool selected,float width,float height){
 ImVec2 at;igGetCursorScreenPos(&at);
 bool clicked=igInvisibleButton(label,(ImVec2){width,height},0),hovered=igIsItemHovered(0);
 ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+width,at.y+height};
 if(selected)ImDrawList_AddRectFilled(draw,at,end,0xffe08a3a,8,0);
 else if(hovered)ImDrawList_AddRectFilled(draw,at,end,0x22ffffff,8,0);
 char text[96];const char* shown=label;
 {const char* hash=strstr(label,"##");int length=hash?(int)(hash-label):(int)strlen(label);
  if(searching)snprintf(text,sizeof(text),"%.*s  %d",length,label,found);else snprintf(text,sizeof(text),"%.*s",length,label);shown=text;}
 ImVec2 size;igCalcTextSize(&size,shown,NULL,false,-1);
 ImDrawList_AddText_Vec2(draw,(ImVec2){roundf(at.x+(width-size.x)*.5f),roundf(at.y+(height-size.y)*.5f)},selected?0xffffffff:hovered?0xffeeeeee:0xffc8bcb2,shown,NULL);
 if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
 return clicked;
}
// A topic chip of the Q&A page.
static bool help_chip(const char* label,bool selected){
 igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,999);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){11,4});
 igPushStyleColor_Vec4(ImGuiCol_Button,selected?(ImVec4){.23f,.54f,.88f,1}:(ImVec4){1,1,1,.06f});
 igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,selected?(ImVec4){.28f,.6f,.95f,1}:(ImVec4){1,1,1,.12f});
 igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.2f,.48f,.85f,1});
 bool clicked=igButton(label,(ImVec2){0,0});
 igPopStyleColor(3);igPopStyleVar(2);return clicked;
}
// Places the next chip on this line when it fits, else on the next.
static void help_chip_flow(const char* label,bool first){
 if(first)return;ImVec2 size;igCalcTextSize(&size,label,NULL,true,-1);
 ImVec2 last,pos,window;igGetItemRectMax(&last);igGetWindowPos(&pos);igGetWindowSize(&window);
 float right=pos.x+window.x-igGetStyle()->WindowPadding.x;
 if(last.x+6+size.x+22<=right)igSameLine(0,6);
}
static void help_questions(const char* search,int topic_filter,int* found){
 int question=0;*found=0;
 for(int topic=0;topic<HELP_TOPICS;topic++)for(int k=0;k<help_topic_questions[topic];k++){
  char id[40];snprintf(id,sizeof(id),"TEXT_HELP_Q_%d",++question);const char* asked=LocalizeText(id);
  snprintf(id,sizeof(id),"TEXT_HELP_A_%d",question);const char* answer=LocalizeText(id);
  if((topic_filter<0||topic_filter==topic)&&(help_matches(asked,search)||help_matches(answer,search)))(*found)++;
 }
}
static int help_terms_found(const char* search){
 int found=0;
 for(int term=1;term<=HELP_TERMS;term++){char id[40];snprintf(id,sizeof(id),"TEXT_HELP_TERM_%d",term);const char* word=LocalizeText(id);
  snprintf(id,sizeof(id),"TEXT_HELP_DEF_%d",term);if(help_matches(word,search)||help_matches(LocalizeText(id),search))found++;}
 return found;
}
static int help_tours_found(const char* search){
 int found=0;for(int i=0;i<HELP_TOUR_COUNT;i++)if(help_matches(LocalizeText(help_tours[i].name),search)||help_matches(LocalizeText(help_tours[i].about),search))found++;
 return found;
}
static void help_empty(void){
 igDummy((ImVec2){0,30});centered_heading(LocalizeText("TEXT_HELP_NOTHING"),(ImVec4){.65f,.7f,.75f,1});
 igSpacing();centered_heading(LocalizeText("TEXT_HELP_NOTHING_HINT"),(ImVec4){.5f,.55f,.6f,1});
}
static void help_qa_page(const char* search,int* topic_filter){
 // The topics, as chips: All, or one of them.
 if(!search[0]){
  if(help_chip(LocalizeLabel("TEXT_HELP_ALL_TOPICS"),*topic_filter<0))*topic_filter=-1;
  for(int topic=0;topic<HELP_TOPICS;topic++){char id[40];snprintf(id,sizeof(id),"TEXT_HELP_TOPIC_%d",topic+1);const char* name=LocalizeText(id);
   char label[96];snprintf(label,sizeof(label),"%s##topic%d",name,topic);help_chip_flow(label,false);
   if(help_chip(label,*topic_filter==topic))*topic_filter=*topic_filter==topic?-1:topic;}
  igDummy((ImVec2){0,4});
 }
 ui_social_begin_child("help_questions",(ImVec2){0,0},0,0);
 int question=0,found=0;ImFont* bold=help_bold();
 for(int topic=0;topic<HELP_TOPICS;topic++){
  bool headed=false,shown=search[0]||*topic_filter<0||*topic_filter==topic;
  for(int k=0;k<help_topic_questions[topic];k++){
   char id[40];snprintf(id,sizeof(id),"TEXT_HELP_Q_%d",++question);const char* asked=LocalizeText(id);
   snprintf(id,sizeof(id),"TEXT_HELP_A_%d",question);const char* answer=LocalizeText(id);
   if(!shown||(!help_matches(asked,search)&&!help_matches(answer,search)))continue;
   if(!headed){headed=true;if(found)igDummy((ImVec2){0,6});snprintf(id,sizeof(id),"TEXT_HELP_TOPIC_%d",topic+1);
    if(bold)igPushFont(bold,0);igTextColored((ImVec4){.47f,.78f,1,1},"%s",LocalizeText(id));if(bold)igPopFont();igDummy((ImVec2){0,2});}
   found++;igPushID_Int(question);
   // A search opens what it finds; without one, every answer starts closed.
   if(search[0])igSetNextItemOpen(true,ImGuiCond_Always);
   igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,8);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){12,8});
   igPushStyleColor_Vec4(ImGuiCol_Header,(ImVec4){1,1,1,.05f});igPushStyleColor_Vec4(ImGuiCol_HeaderHovered,(ImVec4){.23f,.54f,.88f,.28f});igPushStyleColor_Vec4(ImGuiCol_HeaderActive,(ImVec4){.23f,.54f,.88f,.4f});
   char label[400];snprintf(label,sizeof(label),"%s###question",asked);
   bool open=igCollapsingHeader_TreeNodeFlags(label,ImGuiTreeNodeFlags_SpanAvailWidth);
   igPopStyleColor(3);igPopStyleVar(2);
   if(open){
    // The answer beside a thin accent line.
    ImVec2 from;igGetCursorScreenPos(&from);igIndent(18);igDummy((ImVec2){0,2});
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.86f,.88f,.9f,1});igPushTextWrapPos(0);igTextUnformatted(answer,NULL);igPopTextWrapPos();igPopStyleColor(1);
    igUnindent(18);ImVec2 to;igGetCursorScreenPos(&to);
    ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){from.x+6,from.y+2},(ImVec2){from.x+9,to.y-4},0xffe08a3a,2,0);
    igDummy((ImVec2){0,4});
   }
   igPopID();
  }
 }
 if(!found)help_empty();
 igEndChild();
}
static void help_dictionary_page(const char* search){
 ui_social_begin_child("help_terms",(ImVec2){0,0},0,0);
 ImVec2 room;igGetContentRegionAvail(&room);int columns=room.x>520?2:1,found=0;ImFont* bold=help_bold();
 if(igBeginTable("help_terms_grid",columns,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){
  for(int term=1;term<=HELP_TERMS;term++){
   char id[40];snprintf(id,sizeof(id),"TEXT_HELP_TERM_%d",term);const char* word=LocalizeText(id);
   snprintf(id,sizeof(id),"TEXT_HELP_DEF_%d",term);const char* meaning=LocalizeText(id);
   if(!help_matches(word,search)&&!help_matches(meaning,search))continue;
   igTableNextColumn();found++;
   snprintf(id,sizeof(id),"term%d",term);
   if(help_card_begin(id,(ImVec4){1,1,1,.04f})){
    if(bold)igPushFont(bold,0);igTextColored((ImVec4){.47f,.78f,1,1},"%s",word);if(bold)igPopFont();
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.82f,.84f,.87f,1});igPushTextWrapPos(0);igTextUnformatted(meaning,NULL);igPopTextWrapPos();igPopStyleColor(1);
   }
   igEndChild();
  }
  igEndTable();
 }
 if(!found)help_empty();
 igEndChild();
}
static void help_tours_page(const char* search){
 ui_social_begin_child("help_tours",(ImVec2){0,0},0,0);
 tenv* env=social_env;bool in_game=env&&(env->usr->gdata.curr_screen==PLAYING||env->usr->gdata.conn!=DISCONNECTED);
 igPushTextWrapPos(0);igTextColored((ImVec4){.62f,.66f,.7f,1},"%s",LocalizeText("TEXT_HELP_TOURS_INTRO"));igPopTextWrapPos();igDummy((ImVec2){0,4});
 ImVec2 room;igGetContentRegionAvail(&room);int columns=room.x>520?2:1,found=0;ImFont* bold=help_bold();bool table=false;
 for(int group=0;group<2;group++){
  bool headed=false;
  for(int i=0;i<HELP_TOUR_COUNT;i++){
   if(help_tours[i].screen!=(group==1))continue;
   const char* name=LocalizeText(help_tours[i].name),*about=LocalizeText(help_tours[i].about);
   if(!help_matches(name,search)&&!help_matches(about,search))continue;
   if(!headed){
    if(table){igEndTable();table=false;}if(found)igDummy((ImVec2){0,6});
    headed=true;
    if(bold)igPushFont(bold,0);igTextColored((ImVec4){.47f,.78f,1,1},"%s",LocalizeText(group?"TEXT_HELP_TOURS_MENUS":"TEXT_HELP_TOURS_SOCIAL"));if(bold)igPopFont();igDummy((ImVec2){0,2});
    table=igBeginTable(group?"help_tours_menus":"help_tours_social",columns,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0);
   }
   found++;if(table)igTableNextColumn();igPushID_Int(i);
   if(help_card_begin("tour",(ImVec4){1,1,1,.04f})){
    if(bold)igPushFont(bold,0);igTextUnformatted(name,NULL);if(bold)igPopFont();
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.74f,.77f,.8f,1});igPushTextWrapPos(0);igTextUnformatted(about,NULL);igPopTextWrapPos();igPopStyleColor(1);
    igDummy((ImVec2){0,4});
    // Menu screens and Social's own tour wait for the menu: not from a game.
    bool blocked=in_game&&(help_tours[i].screen||i==HELP_TOUR_SOCIAL);
    const char* start=LocalizeLabel("TEXT_HELP_TOUR_START");ImVec2 size;igCalcTextSize(&size,start,NULL,true,-1);
    float width=size.x+igGetStyle()->FramePadding.x*2+20;igGetContentRegionAvail(&room);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
    igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,8);
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.23f,.54f,.88f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.28f,.6f,.95f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.2f,.48f,.85f,1});
    igBeginDisabled(blocked);bool clicked=igButton(start,(ImVec2){width,0});igEndDisabled();
    igPopStyleColor(3);igPopStyleVar(1);
    if(blocked&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_HELP_TOUR_IN_GAME"));
    if(clicked)help_start_tour(i);
   }
   igEndChild();igPopID();
  }
 }
 if(table)igEndTable();if(!found)help_empty();
 igEndChild();
}
static void draw_help(void) {
  if(help_open&&tour_part_done("sub_help"))help_open=false;
  if(!help_open)return;
  igSetNextWindowSize((ImVec2){680,640},ImGuiCond_FirstUseEver);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
  bool visible=begin_auxiliary(LocalizeLabel("TEXT_HELP_TITLE"),&help_open);
  igPopStyleVar(1);
  if(visible) {
    // 0 Q&A, 1 Dictionary, 2 Guided Tours; the Q&A topic shown (-1 all of them).
    static char search[64];static int page,topic=-1;
    tour_offer_sub("sub_help",help_tour,TOUR_COUNT(help_tour),false,true);tour_target_window("help.window");
    if(tour_running("sub_help"))page=0;
    // The heading: what Help is for.
    {ImFont* bold=help_bold();if(bold)igPushFont(bold,bold->LegacySize*1.3f);igTextColored((ImVec4){.47f,.78f,1,1},"%s",LocalizeText("TEXT_HELP_HEADING"));if(bold)igPopFont();
     igTextColored((ImVec4){.6f,.64f,.68f,1},"%s",LocalizeText("TEXT_HELP_SUBHEADING"));igDummy((ImVec2){0,4});}
    igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,10);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){12,8});
    igSetNextItemWidth(-1);igInputTextWithHint("##help_search",LocalizeText("TEXT_HELP_SEARCH"),search,sizeof(search),0,NULL,NULL);tour_target("help.search");
    igPopStyleVar(2);
    igDummy((ImVec2){0,4});
    // The pages, as one segmented control. Guided Tours came later: its own New bubble, cleared once it is shown.
    {const char* labels[3]={LocalizeLabel("TEXT_HELP_QA"),LocalizeLabel("TEXT_HELP_DICTIONARY"),LocalizeLabel("TEXT_HELP_TOURS")};
     int found[3]={0,help_terms_found(search),help_tours_found(search)};help_questions(search,-1,&found[0]);
     ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
     float height=igGetFrameHeight()+8,width=(room.x-8)/3;
     ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+room.x,at.y+height},0x18ffffff,10,0);
     igSetCursorScreenPos((ImVec2){at.x+4,at.y+4});
     for(int i=0;i<3;i++){if(i)igSameLine(0,0);char id[96];snprintf(id,sizeof(id),"%s##help_page%d",labels[i],i);
      if(help_segment(id,found[i],search[0]!=0,page==i,width,height-8))page=i;
      if(i==2&&!ui_settings_seen("HELP_GUIDED_TOURS")){ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);
       ImVec2 keep;igGetCursorScreenPos(&keep);ui_settings_new_bubble_for(end.x-ui_settings_new_bubble_width()-6,start.y,end.y-start.y,"HELP_GUIDED_TOURS");igSetCursorScreenPos(keep);}}
     igSetCursorScreenPos((ImVec2){at.x,at.y+height});igDummy((ImVec2){0,6});}
    if(page==2)ui_settings_mark_seen("HELP_GUIDED_TOURS");
    if(page==0)help_qa_page(search,&topic);
    else if(page==1)help_dictionary_page(search);
    else help_tours_page(search);
  }
  igEnd();
}
// A part's tour ended with Done or Skip: the windows opened from Social meanwhile close, so nothing covers what
// the Social tour goes on with (the Social window itself stays).
static void tour_close_opened_panels(void){
  profile_open=dm_open=teams_open=dashboard_open=notices_open=my_profile_open=my_profile_settings=false;
  team_chat_open=new_chat_open=chat_only_open=streams_open=help_open=admin_open=create_clan_open=false;
  events_open=tags_open=achievement_list_open=achievement_open=notice_board_open=ticket_open=clan_servers_open=false;
  activity.open=false;partner_page_open=false;
}
#include "streamer_radar_ui.inc"
static void draw_streams(void) {
  const social_snapshot* d=social_service_get(&service);twitch_link_poll(d);if(!streams_open)return;
  // As wide as My Profile and as high as the social window.
  ImGuiWindow* social=igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A"));
  igSetNextWindowSize((ImVec2){840,social?social->Size.y:igGetMainViewport()->Size.y-80},ImGuiCond_Appearing);
  if(begin_auxiliary(LocalizeLabel("TEXT_STREAMERS"),&streams_open)) {
    streamer_radar_entry(d);
    ImVec2 room;igGetContentRegionAvail(&room);float footer=igGetFrameHeightWithSpacing()*(stream_link_open?2:1)+igGetTextLineHeightWithSpacing()*(d->self_stream[0]?2:0)+12;
    ui_social_begin_child("stream_list",(ImVec2){0,fmaxf(60,room.y-footer)},0,0);
    if(!d->stream_count)centered_heading(LocalizeText("TEXT_NO_LIVE_STREAMS"),(ImVec4){.65f,.7f,.75f,1});
    // Twitch first, then YouTube, each under its name and in the order the server lists them.
    bool headed[2]={false,false};
    for(int group=0;group<2;group++)for(size_t i=0;i<d->stream_count;i++) {
      const social_stream* st=&d->streams[i];bool twitch=!strcmp(st->platform,"twitch");if(twitch!=(group==0))continue;
      // Each platform under its name in its colour, with how many of its streams are live.
      if(!headed[group]){headed[group]=true;int live=0;for(size_t k=0;k<d->stream_count;k++)if(!strcmp(d->streams[k].platform,"twitch")==twitch)live++;
        if(group&&headed[0])igSpacing();igTextColored(twitch?(ImVec4){.66f,.5f,1,1}:(ImVec4){1,.35f,.35f,1},"%s",twitch?"Twitch":"YouTube");igSameLine(0,8);igTextDisabled("%d",live);igSpacing();}
      igPushID_Int((int)i);
      // Card: round preview, then title / platform and counts / uploader, with the votes on the right.
      float normal_font=igGetFontSize(),line=igGetTextLineHeight(),height=fmaxf(line*3+14,60);
      char like[48],dislike[48];snprintf(like,sizeof(like),LocalizeText("TEXT_LIKE_1914C15A"),st->up);snprintf(dislike,sizeof(dislike),LocalizeText("TEXT_DISLIKE_96C7B5B1"),st->down);
      igPushFont(igGetFont(),normal_font*.8f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){4,2});float vote_width=fmaxf(action_width(like),action_width(dislike))+16,vote_height=igGetFrameHeight();igPopStyleVar(1);igPopFont();
      ImVec2 pos,row;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&row);
      // The card: a rounded panel of the theme's colours around the stream, a little lighter under the pointer.
      {ImVec2 low={pos.x,pos.y},high={pos.x+row.x,pos.y+height+12};bool over=igIsWindowHovered(0)&&igIsMouseHoveringRect(low,high,true);ImDrawList* card=igGetWindowDrawList();
       ImDrawList_AddRectFilled(card,low,high,igGetColorU32_Col(ImGuiCol_FrameBg,over?.9f:.55f),9,0);ImDrawList_AddRect(card,low,high,igGetColorU32_Col(ImGuiCol_Border,1),9,0,1);}
      pos.x+=8;pos.y+=6;row.x-=16;igSetCursorScreenPos(pos);
      row.x-=22; // the three-dot menu
      igPushStyleColor_Vec4(ImGuiCol_HeaderHovered,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_HeaderActive,(ImVec4){0,0,0,0});
      bool clicked=igSelectable_Bool("##stream",false,ImGuiSelectableFlags_AllowOverlap,(ImVec2){fmaxf(1,row.x-vote_width),height});igPopStyleColor(2);
      if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
      ImVec2 after;igGetCursorScreenPos(&after);const float radius=26;ImVec2 center={pos.x+4+radius,pos.y+height*.5f};
      igSetCursorScreenPos((ImVec2){center.x-radius,center.y-radius});
      if(igInvisibleButton("##thumbnail",(ImVec2){radius*2,radius*2},0)){stream_picture=st->id;stream_picture_request=1;}
      if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
      stream_thumbnail(st,center,radius);
      // LIVE on the picture's lower edge.
      {ImDrawList* badge=igGetWindowDrawList();float small=igGetFontSize()*.7f;ImVec2 text;ImFont_CalcTextSizeA(&text,igGetFont(),small,FLT_MAX,0,"LIVE",NULL,NULL);
       ImVec2 low={center.x-text.x*.5f-6,center.y+radius-text.y*.6f},high={center.x+text.x*.5f+6,center.y+radius+text.y*.4f+2};
       ImDrawList_AddRectFilled(badge,low,high,0xff2b2be6,(high.y-low.y)*.5f,0);ImDrawList_AddText_FontPtr(badge,igGetFont(),small,(ImVec2){low.x+6,low.y+1},0xffffffff,"LIVE",NULL,0,NULL);}
      float text_x=pos.x+radius*2+14,text_right=pos.x+row.x-vote_width-6;ImDrawList* draw=igGetWindowDrawList();
      const char* platform=twitch?"Twitch":"YouTube";ImVec2 platform_size;igCalcTextSize(&platform_size,platform,NULL,false,-1);
      char viewers[24],likes[24],counts[160];stream_count_text(viewers,sizeof(viewers),st->viewers);stream_count_text(likes,sizeof(likes),st->likes);
      snprintf(counts,sizeof(counts),"%s: %s  \xc2\xb7  %s: %s",LocalizeText("TEXT_STREAM_VIEWERS_LABEL"),viewers,LocalizeText("TEXT_STREAM_LIKES_LABEL"),likes);
      ImDrawList_PushClipRect(draw,(ImVec2){text_x,pos.y},(ImVec2){text_right,pos.y+height},true);
      ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,pos.y+4},0xffffffff,st->title[0]?st->title:"-",NULL);
      ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,pos.y+line+7},twitch?0xffff6491:0xff4040ff,platform,NULL);
      ImDrawList_AddText_Vec2(draw,(ImVec2){text_x+platform_size.x+10,pos.y+line+7},0xffa8a8a8,counts,NULL);
      ImDrawList_PopClipRect(draw);
      igPushClipRect((ImVec2){text_x,pos.y},(ImVec2){text_right,pos.y+height},true);
      igSetCursorScreenPos((ImVec2){text_x,pos.y+line*2+10});
      if(st->channel[0])igTextColored((ImVec4){.55f,.8f,1,1},"%s",st->channel);
      if(st->owner||st->user){if(st->channel[0])igSameLine(0,10);stream_added_by(d,st);}
      igPopClipRect();
      igPushFont(igGetFont(),normal_font*.8f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){4,2});igBeginDisabled(!d->available||!stream_can_interact(d));
      float vote_x=pos.x+row.x-vote_width+8,vote_y=pos.y+(height-vote_height*2-4)*.5f;
      igSetCursorScreenPos((ImVec2){vote_x,vote_y});stream_vote_button(st,true);
      igSetCursorScreenPos((ImVec2){vote_x,vote_y+vote_height+4});stream_vote_button(st,false);
      igEndDisabled();igPopStyleVar(1);igPopFont();
      stream_menu_button(st,(ImVec2){pos.x+row.x+2,pos.y},height,1);
      igSetCursorScreenPos((ImVec2){pos.x-8,fmaxf(after.y,pos.y+height+6+igGetStyle()->ItemSpacing.y)});igDummy((ImVec2){0,0});
      if(clicked){snprintf(stream_detail,sizeof(stream_detail),"%s",st->url);stream_detail_request=true;}
      igPopID();
    }
    igEndChild();igSeparator();
    draw_stream_detail(d);stream_picture_popup(d,1);stream_menu_popups(d,1);
    if(d->self_stream[0]) {
      igTextDisabled("%s",LocalizeText("TEXT_YOUR_STREAM_LINK"));igSameLine(0,6);
      ImVec2 size;igCalcTextSize(&size,d->self_stream,NULL,false,-1);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.35f,.7f,1,1});
      if(igSelectable_Bool(d->self_stream,false,0,size))open_stream_url(d->self_stream);
      igPopStyleColor(1);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
      bool listed=false;for(size_t i=0;i<d->stream_count;i++)if(!strcmp(d->streams[i].url,d->self_stream))listed=true;
      if(!listed)igTextColored((ImVec4){1,.65f,.25f,1},"%s",LocalizeText("TEXT_STREAM_LINK_PENDING"));
    }
    igGetContentRegionAvail(&room);float width=action_width(LocalizeText("TEXT_LINK_STREAM"))+(d->self_stream[0]?action_width(LocalizeText("TEXT_UNLINK_STREAM"))+igGetStyle()->ItemSpacing.x:0);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
    // Linking needs a signed-in account, verified where the server uses email.
    // Linking always needs a verified account that staff have not barred from it.
    const social_profile* me=social_get_profile(d,d->self_id);bool revoked=me&&me->stream_link_revoked,can_link=service.session.user_id&&me&&me->ready&&self_verified(d)&&!revoked;
    if(!can_link)stream_link_open=false;
    igBeginDisabled(!can_link);
    if(igButton(LocalizeLabel("TEXT_LINK_STREAM"),(ImVec2){0,0}))stream_link_open=!stream_link_open;
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){if(can_link)igSetTooltip("%s",LocalizeText("TEXT_LINK_STREAM_HINT"));else error_tooltip(LocalizeText(revoked?"TEXT_STREAM_LINK_REVOKED":"TEXT_LINK_STREAM_REQUIRES"));}
    if(d->self_stream[0]){igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_UNLINK_STREAM"),false))run((social_command){.action=SOCIAL_LINK_STREAM,.text=""});}
    if(stream_link_open) {
      igSetNextItemWidth(-action_width(LocalizeText("TEXT_SAVE_STREAM_LINK"))-igGetStyle()->ItemSpacing.x);
      bool submit=igInputTextWithHint("##stream_link",LocalizeText("TEXT_LINK_STREAM_PLACEHOLDER"),stream_link,sizeof(stream_link),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
      igSameLine(0,-1);igBeginDisabled(!stream_link[0]);submit|=igButton(LocalizeLabel("TEXT_SAVE_STREAM_LINK"),(ImVec2){0,0});igEndDisabled();
      if(submit&&stream_link[0]&&run((social_command){.action=SOCIAL_LINK_STREAM,.text=stream_link})){stream_link[0]=0;stream_link_open=false;}
    }
  }igEnd();
}
// The chat notification sound, app/res/sfx/chat_notification.wav.
static void chat_beep(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  // Read once and played from memory; the buffer must outlive the sound, so it is never freed.
  static unsigned char* wav;static long wav_size;static bool tried;
  if(!tried) {
    tried=true;FILE* f=fopen("app/res/sfx/chat_notification.wav","rb");
    if(f){if(!fseek(f,0,SEEK_END)&&(wav_size=ftell(f))>44&&wav_size<(8<<20)&&!fseek(f,0,SEEK_SET)&&(wav=malloc((size_t)wav_size))&&fread(wav,1,(size_t)wav_size,f)!=(size_t)wav_size){free(wav);wav=NULL;}fclose(f);}
  }
  if(wav)PlaySoundA((LPCSTR)wav,NULL,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
#endif
}
// Plays it when a chat message from someone else arrives during a game, only for
// channels whose notifications are enabled: global chat at most every 10
// seconds, private and clan chat every 2, the length of the sound, so it is
// never cut off. Ranking updates are notices, not messages, and never play it.
// muted is the player's Appearance setting.
static void chat_beep_poll(const social_snapshot* d,bool in_game,bool muted) {
  static social_id owner,last;static bool primed;static double next_beep,next_global;
  if(owner!=d->self_id){owner=d->self_id;primed=false;}
  if(!d->available)return;
  social_id newest=primed?last:0;bool wanted=music_ui.chat_notification,global=false;
  music_ui.chat_notification=false;
  for(size_t i=0;i<d->message_count;i++) {
    const social_message* m=&d->messages[i];if(m->id>newest)newest=m->id;
    if(!primed||m->id<=last||m->sender_id==d->self_id||own_block(d,m->sender_id)||other_block(d,m->sender_id))continue;
    if(!notification_enabled(d,(m->channel==SOCIAL_GLOBAL||m->channel==SOCIAL_REGIONAL)?1:m->channel==SOCIAL_TEAM?2:0))continue;
    if(m->channel==SOCIAL_GLOBAL||m->channel==SOCIAL_REGIONAL)global=true;else wanted=true;
  }
  last=newest;primed=true;
  double now=igGetTime();if(global&&now>=next_global)wanted=true;else global=false;
  if(!wanted||!in_game||muted||now<next_beep)return;
  next_beep=now+2;if(global)next_global=now+10;chat_beep();
}
static bool discord_invite_valid(const char* url){
 const char* prefix="https://discord.gg/";if(strncmp(url,prefix,strlen(prefix)))return false;const char* code=url+strlen(prefix);size_t n=strlen(code);if(n<2||n>64)return false;for(const char* p=code;*p;p++)if(!isalnum((unsigned char)*p)&&*p!='-'&&*p!='_')return false;return true;
}
static social_https_job* discord_join_job;
static char discord_last_invite[160];
static void discord_join_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 if(!discord_join_job||!InterlockedCompareExchange(&discord_join_job->done,0,0))return;
 social_https_job* j=discord_join_job;discord_join_job=NULL;
 if(!strcmp(j->token,ui_social_token())){
  struct mg_str json=mg_str_n(j->response?j->response:"",j->length);
  char* state=mg_json_get_str(json,"$.state");
  bool invite_mode=false;mg_json_get_bool(json,"$.invite",&invite_mode);char* invite_url=invite_mode?mg_json_get_str(json,"$.url"):NULL;
  if(j->status==200&&invite_url&&discord_invite_valid(invite_url))ShellExecuteA(NULL,"open",invite_url,NULL,NULL,SW_SHOWNORMAL);/* Developer page: plain invite link */
  else if(j->status==200&&state&&strlen(state)==64&&strspn(state,"0123456789abcdef")==64){
   char path[160],url[512];snprintf(path,sizeof(path),"/v1/discord/authorize?state=%s",state);
   if(social_remote_address(&service,path,url,sizeof(url)))ShellExecuteA(NULL,"open",url,NULL,NULL,SW_SHOWNORMAL);
  }else if(j->status==503){const char* invite=discord_invite_valid(discord_last_invite)?discord_last_invite:"https://discord.gg/KcAcJsGQK";ShellExecuteA(NULL,"open",invite,NULL,NULL,SW_SHOWNORMAL);/* linking not configured on the server: plain invite */
  }else{char* error=mg_json_get_str(json,"$.error");show_toast(error?error:"Discord linking could not start. Please try again.",true);mg_free(error);}
  mg_free(state);mg_free(invite_url);
 }
 social_https_release(j);
#endif
}
static void discord_join_button(const social_snapshot* d){
 const char* url=discord_invite_valid(d->discord_invite)?d->discord_invite:"https://discord.gg/KcAcJsGQK";
 snprintf(discord_last_invite,sizeof(discord_last_invite),"%s",url);
 float side=fmaxf(36,igGetFrameHeight());ImVec2 at;igGetCursorScreenPos(&at);bool clicked=igInvisibleButton("##discord_join",(ImVec2){side,side},0);bool hover=igIsItemHovered(0);
 if(!discord_icon&&social_env&&social_env->ctx&&social_env->usr->r){int w,h,c;unsigned char* pixels=stbi_load_from_memory(discord_icon_png,sizeof(discord_icon_png),&w,&h,&c,4);if(pixels){discord_icon=create_texture_from_pixels(social_env->ctx,pixels,w,h);stbi_image_free(pixels);}if(discord_icon)discord_icon_set=igImplVulkan_AddTexture(social_env->usr->r->linear_sampler,discord_icon->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);}
 if(discord_icon_set)ImDrawList_AddImage(igGetWindowDrawList(),(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)discord_icon_set},at,(ImVec2){at.x+side,at.y+side},(ImVec2){0,0},(ImVec2){1,1},hover?0xffdddddd:0xffffffff);
 if(hover){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_JOIN_DISCORD"));}
 if(clicked){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 if(d->available&&service.session.user_id&&ui_social_token()[0]){
  char endpoint[512];if(!discord_join_job&&social_remote_address(&service,"/v1/discord/join",endpoint,sizeof(endpoint)))discord_join_job=social_https_begin(endpoint,ui_social_token(),"{}");
 }else ShellExecuteA(NULL,"open",url,NULL,NULL,SW_SHOWNORMAL);
#else
 // Through Dear ImGui's link opener: xdg-open on Linux, the system browser on Android (apk-implementation/pc-port).
 ImGuiPlatformIO* platform=igGetPlatformIO_Nil();if(platform->Platform_OpenInShellFn)platform->Platform_OpenInShellFn(igGetCurrentContext(),url);
#endif
 }
}
void ui_social_entry(tenv* env) {
  discord_join_poll();
  ImGuiStyle social_style=social_modern_begin();
  if(env->usr->gdata.curr_screen==TITLE_SCREEN&&user_party(social_service_get(&service),social_service_get(&service)->self_id)){
    ImGuiViewport* party_viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){party_viewport->WorkPos.x+8,party_viewport->WorkPos.y+party_viewport->WorkSize.y-64},ImGuiCond_Always,(ImVec2){0,1});igSetNextWindowSize((ImVec2){360,0},ImGuiCond_Always);
    if(igBegin("##lobby_party",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings))ui_social_clan_overlay(env,false);igEnd();
  }
  // Everything below in the player's UI font and size (2026-11-23): windows drawn here after Social's own
  // (VIP Bonuses, profiles, achievements, Help, Streams, the radar, staff requests...) fell back to ImGui's default,
  // the monospace face at Small. The in-game overlays keep their own fonts (they push them).
  ImFont* entry_font=env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];if(entry_font)igPushFont(entry_font,entry_font->LegacySize);
  const social_snapshot* d=social_service_get(&service);int count=pending_applications(d,0);
  chat_beep_poll(d,env->usr->gdata.curr_screen==PLAYING,env->usr->usrs.chat_sound_muted);
  // The Notice Board: new notices open by themselves on the main menu; the board, from the Social window.
  if(service.market_tab&&market_drawn_frame<igGetFrameCount()-1)market_request(0,0);
  translate_poll();draw_away_popup(env);draw_member_milestone_popup(env);draw_notice_popup(env);draw_notice_board();inventory_seen_flush(social_service_get(&service));
  // A link clicked anywhere else: its confirmation (draw_rich_text); one asked for in the popup, if that has closed since.
  if(link_confirm_request==1&&!notice_popup_visible)link_confirm_request=0;
  draw_link_confirm(0);
  const social_profile* me=social_get_profile(d,d->self_id);if(me&&me->community_role>=2)count+=pending_skins(d);
  count+=unread_channel(d,SOCIAL_DM)+unread_channel(d,SOCIAL_STAFF)+unread_channel(d,SOCIAL_TICKET)+music_ui.chat_unread;
  // Unread notifications count toward the bubble in the menus only, not during a game.
  if(env->usr->gdata.curr_screen!=PLAYING)for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].type!=SOCIAL_NEW_DM&&!d->notices[i].read&&d->notices[i].recipient_id==d->self_id)count++;
  // The Community Leaderboards page has its own Back where these buttons would be: they are left out there (its
  // boards still open the Social window, for a clan or a profile clicked).
  bool entry_shown=env->usr->gdata.curr_screen!=COMMUNITY_BOARDS;
  // Social left open in the menu does not follow onto the Community Leaderboards (it would cover the boards and
  // their tour); it comes back on leaving them. Opened from the boards themselves, it shows as usual.
  {static int boards_before=-1;static bool reopen_after_boards;int screen=env->usr->gdata.curr_screen;
   if(screen==COMMUNITY_BOARDS&&boards_before!=COMMUNITY_BOARDS){reopen_after_boards=social_open;social_open=false;}
   else if(screen!=COMMUNITY_BOARDS&&boards_before==COMMUNITY_BOARDS){if(reopen_after_boards)social_open=true;reopen_after_boards=false;}
   boards_before=screen;}
  ImGuiViewport* vp=igGetMainViewport();if(entry_shown)igSetNextWindowPos((ImVec2){vp->Pos.x+10,vp->Pos.y+(env->usr->gdata.curr_screen==PLAYING?social_entry_y:8)},ImGuiCond_Always,(ImVec2){0,0});
  // As wide as its buttons, whatever their labels and badges need.
  if(entry_shown)igSetNextWindowSize((ImVec2){0,48},ImGuiCond_Always);
  bool in_game=env->usr->gdata.curr_screen==PLAYING;bool live_shortcut=env->usr->gdata.curr_screen==TITLE_SCREEN&&d->available&&me&&service.session.user_id;ImGuiStyle entry_theme=*igGetStyle();*igGetStyle()=social_style;igPushStyleColor_Vec4(ImGuiCol_WindowBg,(ImVec4){0,0,0,0});
  if(entry_shown){igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){6,6}));if(igBegin("##social_entry",NULL,ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings)) {
    if(in_game){igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.1f,.3f,.6f,.2f});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.1f,.3f,.6f,.3f});igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.3f,.65f,1,1});}
    // In the menus the button is the website's logo, a button's height; in a game the plain Social button.
    if(!in_game){if(logo_button(count?count:me&&!me->ready?1:0)&&!ui_social_mobile_overlay_open()){social_open=!social_open;if(social_open)social_reset_geometry=true;}
      const social_team* active=d->available&&me&&!account_suspended(me)&&game_clan_member(d)?social_get_team(d,me->active_team_id):NULL;
      if(active){igSameLine(0,10);float side=fmaxf(36,igGetFrameHeight());ImVec2 at;igGetCursorScreenPos(&at);bool clicked=igInvisibleButton("##active_clan_entry",(ImVec2){side,side},0);bool hover=igIsItemHovered(0);social_profile icon=clan_icon(active);avatar_hide_presence=true;draw_avatar(d,&icon,(ImVec2){at.x+side*.5f,at.y+side*.5f},side*.5f);avatar_hide_presence=false;if(hover){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("[%s] %s",active->tag,active->name);}if(clicked){team_id=active->id;raise_window(&dashboard_open);social_open=true;social_reset_geometry=true;}}
#ifdef __ANDROID__
      // Phones (2026-11-28): the clan and the Clip Repository one tap from the main menu, beside Social. Without an
      // activated clan the clan button opens the clan list. Each wears its own New bubble until it is tapped.
      {float side=fmaxf(36,igGetFrameHeight());ImVec2 lo,hi;
       if(!active){igSameLine(0,10);bool clicked=icon_button("##clan_shortcut",0xe972,side);igGetItemRectMin(&lo);igGetItemRectMax(&hi);
         if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_BROWSE_CLANS_155D7E05"));
         if(clicked){social_open=true;social_reset_geometry=true;raise_window(&teams_open);ui_settings_mark_seen("TITLE_CLAN_SHORTCUT");}}
       else{igGetItemRectMin(&lo);igGetItemRectMax(&hi);if(igIsItemClicked(0))ui_settings_mark_seen("TITLE_CLAN_SHORTCUT");}
       if(!ui_settings_seen("TITLE_CLAN_SHORTCUT"))ui_settings_new_bubble_for((lo.x+hi.x-ui_settings_new_bubble_width())*.5f,lo.y-igGetTextLineHeight()*.45f,igGetTextLineHeight(),"TITLE_CLAN_SHORTCUT");
       igSameLine(0,10);bool clips=icon_button("##clips_shortcut",0xe913,side);igGetItemRectMin(&lo);igGetItemRectMax(&hi);
       if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLIP_REPOSITORY"));
       if(clips){ui_community_boards_open(env,4);ui_settings_mark_seen("TITLE_CLIPS_SHORTCUT");}
       if(!ui_settings_seen("TITLE_CLIPS_SHORTCUT"))ui_settings_new_bubble_for((lo.x+hi.x-ui_settings_new_bubble_width())*.5f,lo.y-igGetTextLineHeight()*.45f,igGetTextLineHeight(),"TITLE_CLIPS_SHORTCUT");
       else if(ui_social_clip_news())ui_social_bubble(hi.x-2,lo.y+2,ui_social_clip_news());}
#endif
      igSameLine(0,10);discord_join_button(d);
      if(d->self_partner){igSameLine(0,10);partner_entry_button(env,d);}
      // The inventory, one click from the menu (user, 2026-11-29): the backpack icon with the count of new items.
      // Only while the inventory is unmuted (Rewards Center, top right).
      if(!inventory_muted()){int fresh=d->available&&me?inventory_new_total(d)+inventory_market_unread(d)+inventory_key_new("INVENTORY_MARKET"):0;
       igSameLine(0,10);float side=fmaxf(36,igGetFrameHeight());
       // Drawn like the backpack in the bottom-right corner (reward_fx.inc).
       bool clicked=igInvisibleButton("##inventory_shortcut",(ImVec2){side,side},0),hover=igIsItemHovered(0);ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
       rfx_bag_tile(igGetWindowDrawList(),(ImVec2){(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f},side*.5f-1,hover||igIsItemActive(),1);if(fresh>0)toolbar_bubble((ImVec2){hi.x-2,lo.y+2},fresh);
       if(hover){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_REWARD_FX_BAG_TIP"));}
       if(clicked){social_open=true;social_reset_geometry=true;rewards_open(REWARDS_TAB_INVENTORY);}}
      if(live_shortcut){
        igSameLine(0,10);float side=fmaxf(36,igGetFrameHeight());
        igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){0,0,0,0});
        bool clicked=igInvisibleButton("###live_streamers",(ImVec2){side,side},0),hover=igIsItemHovered(0);ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ImVec2 centre={(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};
        // A gentle breathing pulse; keep the hit target and lettering stationary.
        float pulse=.5f+.5f*sinf((float)fmod(igGetTime(),2.4)*(2.f*3.14159265f/2.4f));
        ImDrawList* draw=igGetWindowDrawList();
        ImDrawList_AddCircleFilled(draw,centre,side*.49f,igColorConvertFloat4ToU32((ImVec4){1,.18f,.18f,.08f+.12f*pulse}),48);
        ImVec4 live_color=igIsItemActive()?(ImVec4){.73f,.15f,.15f,1}:hover?(ImVec4){.96f,.33f,.33f,1}:(ImVec4){.78f+.12f*pulse,.15f+.06f*pulse,.15f+.06f*pulse,1};
        ImDrawList_AddCircleFilled(draw,centre,side*(.425f+.025f*pulse),igColorConvertFloat4ToU32(live_color),48);
        ImDrawList_AddCircle(draw,centre,side*(.425f+.025f*pulse),hover?0xff9999ff:0xff6868fa,48,1);
        ImFont* font=env->usr->imgui_data.regular_font_bold[0];igPushFont(font?font:igGetFont(),side*.30f);
        // Centre the visible glyph bounds, including vertical bearings, inside the icon.
        float advance=0,left=FLT_MAX,right=-FLT_MAX,top=FLT_MAX,bottom=-FLT_MAX;
        for(const char* c="LIVE";*c;c++){const ImFontGlyph* g=ImFontBaked_FindGlyph(igGetFontBaked(),*c);if(g){left=fminf(left,advance+g->X0);right=fmaxf(right,advance+g->X1);top=fminf(top,g->Y0);bottom=fmaxf(bottom,g->Y1);advance+=g->AdvanceX;}}
        if(left!=FLT_MAX)ImDrawList_AddText_Vec2(draw,(ImVec2){roundf(centre.x-(left+right)*.5f),roundf(centre.y-(top+bottom)*.5f)},0xffffffff,"LIVE",NULL);
        igPopFont();igPopStyleColor(4);
        if(clicked){social_open=true;raise_window(&streams_open);ui_settings_mark_seen("STREAMERS_LIVE_SHORTCUT");}
        if(hover){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_STREAMERS"));}
        if(!ui_settings_seen("STREAMERS_LIVE_SHORTCUT")){ui_settings_new_bubble_for(hi.x-12,lo.y-4,igGetTextLineHeight(),"STREAMERS_LIVE_SHORTCUT");igSameLine(0,0);igDummy((ImVec2){ui_settings_new_bubble_width(),side});}
      }
    }
    else if(application_button(LocalizeText("TEXT_SOCIAL_F1B7505A"),count?count:me&&!me->ready?1:0)&&!ui_social_mobile_overlay_open())social_open=!social_open;
    // In a game, Chats opens the same window as the chats hotkey; its bubble counts unread messages.
    if(in_game){igSameLine(0,10);if(application_button(LocalizeText("TEXT_CHATS_EF5B4049"),unread_channel(d,SOCIAL_GLOBAL)+unread_channel(d,SOCIAL_REGIONAL)+unread_channel(d,SOCIAL_DM)+unread_channel(d,SOCIAL_STAFF)+unread_channel(d,SOCIAL_TEAM)+unread_channel(d,SOCIAL_PARTY)))toggle_social_panel(&chat_only_open,LocalizeLabel("TEXT_CHATS_EF5B4049"));ImVec2 chats_min,chats_max;igGetItemRectMin(&chats_min);igGetItemRectMax(&chats_max);chats_anchor=(ImVec2){chats_min.x,chats_max.y+8};chats_anchor_frame=igGetFrameCount();}
    if(in_game)igPopStyleColor(4);
    // Streamers and Notifications belong to the open social window.
    if(social_open){
    igPushStyleColor_Vec4(ImGuiCol_Button,entry_theme.Colors[ImGuiCol_Button]);igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,entry_theme.Colors[ImGuiCol_ButtonHovered]);igPushStyleColor_Vec4(ImGuiCol_ButtonActive,entry_theme.Colors[ImGuiCol_ButtonActive]);igPushStyleColor_Vec4(ImGuiCol_Text,entry_theme.Colors[ImGuiCol_Text]);igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,entry_theme.FrameRounding);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,entry_theme.FramePadding);
    if(!live_shortcut){
    igSameLine(0,10);{char label[128];int live=(int)d->stream_count;snprintf(label,sizeof(label),"\xF0\x9F\x94\xB4 %s%s###streamers",LocalizeText("TEXT_STREAMERS"),live?"       ":"");if(igButton(label,(ImVec2){0,0})){toggle_social_panel(&streams_open,LocalizeLabel("TEXT_STREAMERS"));if(streams_open&&ui_social_is_developer())ui_settings_mark_seen("TEXT_STREAMERS");}if(live){ImVec2 end,start;igGetItemRectMax(&end);igGetItemRectMin(&start);message_badge((ImVec2){end.x-24,start.y-1},live);if(igIsItemHovered(0))igSetTooltip(LocalizeText("TEXT_STREAMS_LIVE"),live);}if(ui_social_is_developer()&&radar_allowed(d)&&(!ui_settings_seen("TEXT_STREAMER_RADAR")||!ui_settings_seen("STREAMER_RADAR_CHANGE"))){igSameLine(0,6);ImVec2 at;igGetCursorScreenPos(&at);float w=ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),"TEXT_STREAMERS");igDummy((ImVec2){w,igGetFrameHeight()});}}
    }
    igSameLine(0,10);int notifications=0;for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].type!=SOCIAL_NEW_DM&&d->notices[i].recipient_id==d->self_id&&!d->notices[i].read)notifications++;notifications+=announcements_waiting(d);char bell[96];snprintf(bell,sizeof(bell),"\xF0\x9F\x94\x94 %s",LocalizeText("TEXT_NOTIFICATIONS_78801183"));// the gift box and the count bubble share a corner: the gift wins
    if(application_button(bell,unclaimed_reward_count(d)?0:notifications))raise_window(&notices_open);tour_target("social.bell");notification_gift_badge();
    if(!notices_open&&announcement_translation_new(d)){
      igSameLine(0,6);ImVec2 at;igGetCursorScreenPos(&at);
      float width=ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),"ANNOUNCEMENT_TRANSLATE");
      igDummy((ImVec2){width,igGetFrameHeight()});
    }
    // Help: the questions and the dictionary, beside the social window like the two before it.
    igSameLine(0,10);{char label[96];snprintf(label,sizeof(label),"\xE2\x9D\x93 %s###help",LocalizeText("TEXT_HELP_BUTTON"));if(igButton(label,(ImVec2){0,0})){toggle_social_panel(&help_open,LocalizeLabel("TEXT_HELP_TITLE"));}tour_target("social.help");if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_HELP_BUTTON_HINT"));
      // Guided Tours, added to Help later: the way to it, until it has been shown.
      if(!ui_settings_seen("HELP_GUIDED_TOURS")){igSameLine(0,6);ImVec2 at;igGetCursorScreenPos(&at);float w=ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),"HELP_GUIDED_TOURS");igDummy((ImVec2){w,igGetFrameHeight()});}}
    igPopStyleVar(2);igPopStyleColor(4);
    }
    int mentions=unread_mentions(d,-1);if(mentions){igSameLine(0,8);char label[32];snprintf(label,sizeof(label),mentions>=99?"@99+###mentions":"@%d###mentions",mentions);igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,12);if(colored_action(label,false)){social_open=true;for(int channel=0;channel<=SOCIAL_REGIONAL;channel++)if(unread_mentions(d,channel)){mention_focus=channel==SOCIAL_STAFF?SOCIAL_DM:channel;break;}}igPopStyleVar(1);}
  }igEnd();igPopStyleVar(1);}igPopStyleColor(1);*igGetStyle()=entry_theme;{const social_report* summon=pending_summon(d);static social_id summon_forced,summon_told;bool playing=env->usr->gdata.curr_screen==PLAYING&&env->usr->gdata.conn==CONNECTED;
    // A summon opens Social on its ticket by itself, once: at once in the menus, and after the game for a
    // player in one, who is told meanwhile. Until it is answered nothing else of Social opens.
    if(!summon)summon_forced=summon_told=0;
    else {if(summon->id!=summon_forced&&!playing){summon_forced=summon->id;social_open=true;}
      if(summon->id!=summon_told&&playing){summon_told=summon->id;show_toast(LocalizeText("TEXT_SUMMON_TOAST"),true);}
      notices_open=chat_only_open=streams_open=help_open=false;}}
  if(tour_part_closed())tour_close_opened_panels();
  if(social_open){if(!social_visible_last_frame)social_reset_geometry=true;ui_social_render(env);}else draw_notices();social_visible_last_frame=social_open;draw_chat_only(env);if(!social_open&&!chat_only_open&&!account_suspended(social_get_profile(d,d->self_id)))draw_profile();draw_achievement_list();draw_achievement_detail();if(social_open){if(!snakeatar_open)draw_streams();draw_help();}streamer_radar_minimap_button(env);draw_streamer_radar();draw_staff_ask(env);draw_vip_bonuses_popup();draw_vip_level_up();draw_share_popup();share_fetch_poll();draw_accounts_window();
  if(!pending_summon(d)&&!account_suspended(me))draw_profile_activity();else activity.open=false;social_panel_tabs();
  // The full Partner Program page (partner_ui.inc), over everything else of Social.
  if(pending_summon(d)||account_suspended(me))partner_page_open=false;
  partner_page(d);
  music_mini(env);
  music_invitations(env);
  draw_snakeatar_picker(env);
  if(entry_font)igPopFont();
  social_modern_end(social_style);
}

void ui_social_music_overlay(tenv* env) {
  if(!music_rooms_active()) return;
  ImGuiStyle style=social_modern_begin();
  ImFont* font=env->usr->imgui_data.regular_font[env->usr->usrs.ui_font_size];
  if(font) igPushFont(font,font->LegacySize);
  music_mini(env);
  if(font) igPopFont();
  social_modern_end(style);
}

void ui_social_board_player_label(tenv* env,unsigned account,unsigned reserved,const char* name,ImVec4 color) {
 const social_snapshot* d=social_service_get(&service);const social_profile* p=account?social_get_profile(d,account):NULL;
 if(account&&account==d->self_id)igTableSetBgColor(ImGuiTableBgTarget_RowBg0,igColorConvertFloat4ToU32((ImVec4){.16f,.27f,.36f,1}),-1);
 ImVec2 size;igCalcTextSize(&size,name,NULL,false,-1);igPushStyleColor_Vec4(ImGuiCol_Text,color);
 if(igSelectable_Bool(name,false,0,(ImVec2){size.x,0}))ui_social_open_board_player(account,reserved,name);
 igPopStyleColor(1);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
 if(account||reserved){igSameLine(0,5);draw_check_line(!account);}
 if(p&&p->handle[0])igTextDisabled("@%s",p->handle);else igTextDisabled("%s",account?"Vlither-Social":LocalizeText(reserved?"TEXT_TOP_SCORES_UNCLAIMED":"TEXT_SERVER_NOT_REGISTERED"));
}
// A flagged game's tags as clickable chips (as Top Scores' game lists show them), at the cursor; each opens the flags.
// Laid out side by side as items of the line (flag_chips steps the cursor for each, which makes a table's row taller).
void ui_social_flag_chips(const score_flags* f){
 if(!f)return;const char* texts[4]={"BOTTED",LocalizeText("TEXT_TAG_RIVALLESS"),"AI CONTROLLED","UNSURE"};const unsigned colors[4]={CHIP_BOTTED,CHIP_RIVALLESS,CHIP_AI,CHIP_BOTTED};const bool shown[4]={f->botted,f->rivalless,f->ai_controlled,f->bot_unsure};bool first=true;float top=igGetCursorPosY();
 for(int k=0;k<4;k++){if(!shown[k])continue;if(!first){igSameLine(0,4);igSetCursorPosY(top);}first=false;
  ImVec2 size,pos;igCalcTextSize(&size,texts[k],NULL,false,-1);ImVec2 box={size.x+12,size.y+2};igGetCursorScreenPos(&pos);
  igPushID_Ptr(f);igPushID_Int(k);bool clicked=igInvisibleButton("##chip",box,0);igPopID();igPopID();bool hovered=igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,pos,(ImVec2){pos.x+box.x,pos.y+box.y},(hovered?0x60000000u:0x30000000u)|colors[k],box.y*.5f,0);
  ImDrawList_AddRect(draw,pos,(ImVec2){pos.x+box.x,pos.y+box.y},0xb0000000u|colors[k],box.y*.5f,0,1);
  ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+6,pos.y+1},hovered?0xffffffff:0xff000000u|colors[k],texts[k],NULL);
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_CLAN_INVALID_DETAILS"));}
  if(clicked)show_score_flags(f);}
}
// A player's cell on a board outside Top Scores (a server's MVPs and regulars), drawn as Top Scores draws its own
// (top_score_row): the name over who it is (the handle, an unclaimed account, or nobody's), centred top to bottom
// in a row row_height tall, the claimable check after an unclaimed account's name, and with flags (NULL: none)
// the orange warning that opens them. A click on the name opens the profile, or the unclaimed account's card.
void ui_social_board_player_cell(tenv* env,unsigned account,unsigned reserved,const char* name,const char* handle,float row_height,const score_flags* flags){
 social_env=env;const social_snapshot* d=social_service_get(&service);const social_profile* p=account?social_get_profile(d,account):NULL;
 bool own=d->available&&account&&account==d->self_id;if(own)igTableSetBgColor(ImGuiTableBgTarget_RowBg0,0x40ffb060,-1);
 if(p&&p->handle[0])handle=p->handle;
 char under[96];
 if(account)snprintf(under,sizeof(under),"@%s",handle&&handle[0]?handle:"Vlither-Social");
 else snprintf(under,sizeof(under),"%s",LocalizeText(reserved?"TEXT_TOP_SCORES_UNCLAIMED":"TEXT_TOP_SCORES_UNREGISTERED"));
 ImVec2 at,cell,name_size,under_size;igGetCursorScreenPos(&at);igGetContentRegionAvail(&cell);ImDrawList* draw=igGetWindowDrawList();float line=igGetTextLineHeight();
 igCalcTextSize(&name_size,name,NULL,false,-1);igCalcTextSize(&under_size,under,NULL,false,-1);
 ImU32 name_color=own?0xff80ffb0:account||reserved?0xffffffff:0xffd0d4d8;
 float badge=reserved&&!account?line+8:0,warning=flags?igGetFontSize()+8:0;
 float name_width=fminf(name_size.x,fmaxf(1,cell.x-badge-warning-4)),name_y=at.y+row_height*.5f-line;
 ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+name_width,at.y+row_height},true);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x,name_y},name_color,name,NULL);ImDrawList_PopClipRect(draw);
 ImDrawList_AddText_Vec2(draw,(ImVec2){at.x,at.y+row_height*.5f},account||reserved?0xffa0a8b0:0xff808890,under,NULL);
 if(badge)draw_claimable_badge((ImVec2){at.x+name_width+4,name_y+line*.1f},line*.85f);
 float flag_x=at.x+name_width+badge+6,reach=fminf(fmaxf(cell.x,1),fmaxf(name_width,under_size.x));
 if(flags)reach=fminf(reach,fmaxf(1,flag_x-at.x-2));
 bool clicked=igInvisibleButton("##board_player",(ImVec2){reach,row_height},0),hovered=igIsItemHovered(0);
 if(flags){float size=igGetFontSize();ImVec2 back;igGetCursorScreenPos(&back);igSetCursorScreenPos((ImVec2){flag_x,name_y+(line-size)*.5f});flags_warning_icon(flags);igSetCursorScreenPos(back);igDummy((ImVec2){0,0});}
 if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);ImDrawList_AddLine(draw,(ImVec2){at.x,at.y+row_height*.5f-1},(ImVec2){at.x+name_width,at.y+row_height*.5f-1},name_color,1);}
 if(clicked)ui_social_open_board_player(account,reserved,name);
}

static void reset_endpoint_views(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 social_https_release(activity_job);activity_job=NULL;
 social_https_release(pepe_board.job);social_https_release(pepe_tuning.job);social_https_release(pepe_save.job);social_https_release(pepe_leaderboard.job);
#endif
 memset(&activity,0,sizeof(activity));memset(&pepe_board,0,sizeof(pepe_board));memset(&pepe_tuning,0,sizeof(pepe_tuning));memset(&pepe_save,0,sizeof(pepe_save));memset(&pepe_leaderboard,0,sizeof(pepe_leaderboard));
 deaths=0;deaths_owner=0;last_presence=0;
 if(social_env)ui_clip_reset_backend(social_env);
}

