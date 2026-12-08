/*
 * File:   app/src/ui/social_ui.h
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - what the rest of the client uses from Vlither Social
 */
#ifndef SOCIAL_UI_H
#define SOCIAL_UI_H
#include <thermite.h>
#include "../user.h"
ImGuiStyle ui_social_theme_begin(void);
// Shared minimum inset for every themed Social window and nested panel.
extern float social_edge_space;
static inline ImVec2 ui_social_window_padding(ImVec2 preferred){float gap=social_edge_space<8?8:social_edge_space;return (ImVec2){preferred.x<gap?gap:preferred.x,preferred.y<gap?gap:preferred.y};}
static inline bool ui_social_begin_child(const char* id,ImVec2 size,ImGuiChildFlags child,ImGuiWindowFlags flags){
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding(igGetStyle()->WindowPadding));
 bool opened=igBeginChild_Str(id,size,child|ImGuiChildFlags_AlwaysUseWindowPadding,flags);igPopStyleVar(1);return opened;
}
// Mobile rows reserve room for these buttons before drawing them.
#ifdef __ANDROID__
float android_ui_button_scale(void);
static inline float ui_social_button_scale(void){return android_ui_button_scale();}
#else
static inline float ui_social_button_scale(void){return 1;}
#endif
// Center the visible glyph bounds, rather than its advance width or font baseline.
static inline bool ui_social_icon_button(const char* id,unsigned icon,ImVec2 size){
 bool hit=igButton(id,size);ImVec2 a,b;igGetItemRectMin(&a);igGetItemRectMax(&b);
 float scale=fminf(ui_social_button_scale(),fminf(b.x-a.x,b.y-a.y)/igGetFrameHeight());
 if(scale>1)igPushFont(igGetFont(),igGetFontSize()*scale);
 const ImFontGlyph* g=ImFontBaked_FindGlyph(igGetFontBaked(),icon);char text[5]={0};
 if(icon<0x800){text[0]=0xc0|(icon>>6);text[1]=0x80|(icon&63);}else{text[0]=0xe0|(icon>>12);text[1]=0x80|((icon>>6)&63);text[2]=0x80|(icon&63);}
 if(g)ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){(float)(int)(a.x+((b.x-a.x)-g->X0-g->X1)*.5f),(float)(int)(a.y+((b.y-a.y)-g->Y0-g->Y1)*.5f)},igGetColorU32_Col(ImGuiCol_Text,1),text,NULL);
 if(scale>1)igPopFont();
 return hit;
}
void ui_social_theme_end(ImGuiStyle saved);
bool ui_social_theme_button(const char* label,ImVec2 size);
bool ui_social_theme_title_begin(ImGuiStyle* saved);
void ui_social_theme_title_background(void);
void ui_social_theme_background(void);
void ui_social_theme_settings(void);
void ui_social_init(void);
void ui_social_destroy(void);
void ui_social_poll(tenv* env);
void ui_social_record_death(tenv* env);
 void ui_social_record_finish(tenv* env,bool died);
// Play Anonymous: the game about to start is reported to the server as hidden, so nobody sees it.
void ui_social_set_anonymous(bool anonymous);
void ui_social_render(tenv* env);
void ui_social_skin_repository(tenv* env);
void ui_social_skin_preview(tenv* env, const char* code, int default_skin);
// The selected Vlither/NTL tag, for menu and editor previews as well as the isolated game world.
const uint32_t* ui_social_preview_tag(float* rotation,float* scale,float* distance,unsigned* rope);
void ui_social_skin_preview_accessory(tenv* env,const char* code,int default_skin,int accessory,int repeat);
// Submits a skin to the repository with its cosmetics: accessory (-1 none), a public tag (0 none) or an NTL MOD tag
// (-1 none).
bool ui_social_submit_skin(const char* name, const char* code, int accessory, social_id tag, int ntl_tag);
// The red error icon (a circle with "!"), one text line high, whose tooltip is text.
void ui_social_error_icon(const char* text);
void ui_social_worn_tag_for_skin(social_id* tag, int* ntl, bool* blocked);
// A skin preview wearing an accessory and a tag: a custom tag's id, or an NTL MOD tag (-1 none).
void ui_social_skin_preview_cosmetics(tenv* env, const char* code, int accessory, social_id tag, int ntl_tag, int repeat);
// Repository skin usage: called every frame of a game on a server (it notes the skin played), and when the game
// is over (back at the title screen); the server counts the player as one of a repository skin's users.
void ui_social_skin_in_game(tenv* env);
void ui_social_skin_game_over(void);
bool ui_social_repository_button(tenv* env,float width);
void ui_social_repository_icon(tenv* env,const char* label,bool upload);
// The preview drawn repeat times as long (20 segments each).
void ui_social_skin_preview_repeat(tenv* env, const char* code, int default_skin, int repeat);
// On the button drawn last: the snake icon with a pencil on its top right corner, and a red count bubble.
void ui_social_my_skins_icon(tenv* env,const char* label,int count);
void ui_social_render_toasts(void);
void ui_social_notify(const char* text, bool error);
// RGBA pixels (as uint32 ABGR) drawn at x, y, width by height, through the shared picture texture (the settings' photo editor).
void ui_social_draw_picture(const uint32_t* pixels, int w, int h, float x, float y, float width, float height);
bool ui_social_clanmate_snake(const tenv* env,int snake_id);
void ui_social_clan_overlay(tenv* env,bool minimap);
// The party list in a game: on the left, its bottom edge at bottom (screen y, just above the bottom left labels).
void ui_social_party_list(tenv* env,float bottom);
// For the Top 10: the roster colour of each line that is a clanmate's or party member's (0 otherwise), and its dot.
void ui_social_top10_colors(tenv* env,ImU32* colors,int rows);
void ui_social_top10_dot(ImDrawList* draw,ImVec2 line_left,float line_height,ImU32 color);
// The same, with the row's player's minimap icon when they chose one.
void ui_social_top10_mark(ImDrawList* draw,ImVec2 line_left,float line_height,int row,ImU32 color);
void ui_social_entry(tenv* env);
// Welcome back, a member milestone or the notices popup is up on the main menu (the update prompt waits for it).
bool ui_social_menu_popup_up(void);
void ui_social_music_overlay(tenv* env);
void ui_social_set_entry_y(float y);
float ui_social_entry_bottom(void);
void ui_social_set_request_y(float y);
bool ui_social_chat_bot(void);
// Clan signals can be sent right now: in a clan, or in a party hosted by a VIP member.
bool ui_social_signals_available(void);
// A clan signal kind's colour (1 Help … 4 Fake Detected, 5 Attack), the one every signal mark uses.
ImU32 ui_social_signal_color(int kind);
// The tags a snake carries from the clan signals of those the player hears: bit 0 [FAKE] (Fake Detected), bit 1 [TARGET] (Attack).
int ui_social_snake_marks(const tenv* env,int snake_id);
bool ui_social_game_keyboard_captured(void);
bool ui_social_mobile_overlay_open(void);
// Another in-game menu (the recording controls) holds the keyboard: hotkeys and the clan signals stay out of it.
void ui_social_capture_game_keyboard(bool captured);
// The signed-in account's counters as the server holds them: deaths, total kills, best kills, best score,
// BattleDome kills, BattleDome deaths. False while there is no account or its profile has not arrived.
bool ui_social_own_stats(uint32_t* account,int stats[6]);
// Whether the signed-in account is verified.
bool ui_social_self_verified(void);
// The signed-in account's token ("" without one) and id (0 without one), for the Clip Repository's own requests.
const char* ui_social_token(void);
bool ui_social_is_developer(void);
bool ui_social_can_change_endpoint(void);
bool ui_social_change_endpoint(const char* origin);
unsigned ui_social_self_id(void);
// The account signed in on this PC (0 for none), known before the server answers: My Clips goes by it.
unsigned ui_social_session_id(void);
// Opens a player's profile window; the signed-in player's active clan (0 for none).
void ui_social_open_profile(unsigned id);
// Pepe Run's global boards (ui/pepe_run.c): a result sent (signed in only), and the top tens drawn in min..max.
// True when a player's name was clicked (their profile is opened).
void ui_social_pepe_report(int score, int seconds);
bool ui_social_pepe_board(ImVec2 min, ImVec2 max);
// Pepe Run's shipped tuning: asked for now and then (GET /v1/pepe-run/tuning), and shipped by a developer (the Pepe
// Dev Workbench). And whether the player is one of the developers.
void ui_social_pepe_tuning_poll(void);
void ui_social_pepe_tuning_ship(const char* json);
// Pepe Run's save kept with the account: fetched and sent (call each frame Pepe Run is shown).
void ui_social_pepe_sync_poll(void);
// Keeps the favourite servers and last used names with the signed-in account (every frame).
void ui_social_account_prefs_poll(void);
// Window closed: true while the last synced changes are still being sent (Closing Vlither...).
bool ui_social_closing(void);
void ui_social_closing_draw(void);
// Shared leaderboard destinations: claimed profile, reserved profile, or the name-only claim window.
void ui_social_open_board_player(unsigned account,unsigned reserved,const char* name);
void ui_social_board_player_popups(tenv* env);
// A thumbtack, size tall with its top left at `at`: the game's pin wherever something is pinned.
void ui_draw_pin(ImDrawList* draw,ImVec2 at,float size,ImU32 color);
// A player's profile card, width wide (a click opens the profile); note goes after the handle.
void ui_social_user_card(unsigned id,const char* name,float width,const char* note);
// Unread notifications of a type (23: comments on the player's clips), and marking them read.
int ui_social_unread_notices(int type);
void ui_social_bubble(float x,float y,int count);
int ui_social_clip_news(void);
// After the clip windows: a profile just opened from them comes in front of them.
void ui_social_front_after_clips(void);
void ui_social_clip_context(bool active);
// A country's flag (two-letter code) drawn at `at`, height tall; its width, 0 for none.
float ui_social_draw_flag(ImDrawList* draw, ImVec2 at, const char* country, float height);
// A clan's dashboard, in front of the windows drawn after the social ones.
void ui_social_open_clan(unsigned team);
void ui_social_read_notices(int type);
// Comment sections (Clip Repository comments, and EVERY later comment or chat section): they get the chats' clan
// emojis and stickers through these. Ask the backend with emoji=1, pass each answer to ui_social_comment_extras, use
// ui_social_comment_composer (its sticker button) and ui_social_comment to draw. See AGENTS.md.
// A comment drawn as a chat message (picture, name, time, text with clan emojis, GIF or sticker), width wide.
// censor: the comment's censored words (backend chat_censor.go: asked for with censor=1), NULL/0 for none.
struct social_censor;
void ui_social_comment(unsigned author,const char* name,const char* text,const struct social_censor* censor,size_t censor_count,unsigned sticker,long long created,bool pinned,bool edited,float width,bool pending,social_id row);
// The "emojis" and "stickers" of a comment section's answer, learned so its comments draw them.
void ui_social_comment_extras(const char* body,size_t length);
// A comment's text as it is sent (an edit, say): :name: of a clan emoji the player has becomes <:name:id>.
const char* ui_social_comment_text(const char* text);
// A chat's composer (field, emoji, sticker, GIF, Send) for a comment: input holds SOCIAL_TEXT (384) bytes. 1: send the
// text (with its clan emojis), 2: a GIF was picked (gif_text: its message), 3: a sticker was (*sticker: its id; NULL:
// no sticker button). sticker_key: that section's New bubble key for the sticker button.
int ui_social_comment_composer(const char* id,char* input,char* gif_text,size_t gif_size,unsigned* sticker,const char* sticker_key,bool enabled);
// The same for a reply in a comment thread (focus: put the cursor in it this frame).
int ui_social_comment_reply_composer(const char* id,char* input,char* gif_text,size_t gif_size,unsigned* sticker,const char* sticker_key,bool enabled,bool focus);
// Reactions, replies and translation on comments, as in the chats (2026-12-08). A comment's "reactions" as the backend
// sends them (reactionViews), read from its JSON item.
typedef struct ui_comment_reactions {struct {char emoji[48];unsigned count;bool mine;unsigned users[3];unsigned user_count;} list[24];unsigned count;} ui_comment_reactions;
void ui_social_comment_reactions_read(const char* item,size_t length,ui_comment_reactions* out);
// Sends the player's reaction; mine: it is there already, so it comes off.
typedef void (*ui_comment_react_fn)(unsigned id,const char* emoji,bool mine);
typedef struct ui_comment_info {unsigned id,author,sticker;const char* text;const char* lang;const ui_comment_reactions* reactions;} ui_comment_info;
// Under a comment's text: its translation while shown, then its reaction chips.
void ui_social_comment_footer(const ui_comment_info* c,bool can_react,float width,ui_comment_react_fn react);
// The hover row, right to left from right at y: Reply, add reaction, translate. show: the comment is under the mouse;
// discover: it wears the New bubbles (CLIP_COMMENT_REPLY, _REACTIONS, _TRANSLATE in turn). True when Reply was pressed.
bool ui_social_comment_actions(const ui_comment_info* c,float right,float y,bool show,bool discover,bool can_react,bool can_reply,ui_comment_react_fn react);
float ui_social_comment_actions_width(bool can_react,bool can_reply);
// The reaction picker of the comment section: once a frame, after its comments.
void ui_social_comment_picker(void);
unsigned ui_social_active_clan(void);
bool ui_social_current_clan(char* tag,size_t tag_size,char* name,size_t name_size);
// Shares a Clip Repository clip in a chat: channel SOCIAL_GLOBAL, SOCIAL_TEAM (target: the clan) or SOCIAL_DM (target: the player).
void ui_social_share_clip(const char* key,int channel,unsigned target);
// The same, when it is known: 1 verified, 0 not, -1 while the social service
// has nothing to say (offline, or no account).
int ui_social_verified_state(void);
// VIP membership of the signed-in account, in the same three states.
int ui_social_vip_state(void);
int ui_social_vip_level(void);
// VIP levels (VIP_LEVELS.md): a level's name ("SVIP 2"), its diamond colour, and its diamond drawn anywhere.
const char* ui_social_vip_level_name(int level);
ImU32 ui_social_vip_level_color(int level);
// VIP level frames 11401-11407 and sets 11411-11437 (backend vipFrameItem): not giftable, not on the market.
static inline bool vip_level_item(int id){int k=id-11400;return k>0&&k<40&&k%10>=1&&k%10<=7;}
void ui_social_vip_gem(ImDrawList* draw,float x,float y,float size,int level);
// A developer feature (SOCIAL_DEV_FEATURE_*) for the signed-in account, in the same three states: community
// developers have every one, anyone else those a developer gave them.
int ui_social_dev_feature_state(int feature);
// Asks the community developers for it; and whether that request is still waiting for one of them.
void ui_social_request_dev_feature(int feature);
bool ui_social_dev_feature_requested(int feature);
// The signed-in player's region (1 Africa .. 6 Oceania), 0 for none; and a region's name with its globe.
int ui_social_self_region(void);
const char* ui_social_region_label(int region);
// The leaderboard window's Top Scores board (reserved_ui.inc).
void ui_social_top_scores(tenv* env);
// The Top Scores board to show (SCORE_KIND_*), when the page around it chooses it: its own row of boards is then left out.
void ui_social_top_scores_kind(int kind);
// The Top Clans board, in the leaderboard window (reserved_ui.inc).
void ui_social_top_clans(tenv* env);
// The Pepe Runner leaderboard (best Pepe Run scores, with each player's look), a community board; public.
void ui_social_pepe_leaderboard(tenv* env);
// The globe a board's region is chosen with (reserved_ui.inc): present, the regions with something to show
// (NULL: all). Returns whether another was chosen. The width, for centring it in a row.
bool ui_social_region_globe(const char* id, int* region, const bool* present);
float ui_social_region_globe_width(int region);
// The players ranked by their lifetime statistics, of every region or of one: what the website's Ranking
// shows. Drawn into the current window, for the community leaderboard.
void ui_social_player_ranking(tenv* env);
// The player is a community admin with testing mode on.
bool ui_social_testing_mode(void);
// In a game: the goals of the clan event the player has joined on this server, drawn centred with their last line ending at bottom.
void ui_social_event_progress(tenv* env,float bottom);
// In a game: the y above which the bottom centre of the screen is free (over the version label, and over the
// event goals when they show); -1 when neither was drawn this frame.
float ui_social_bottom_centre_top(void);
// Clan events running on a game server; the Clan Events window opened on that
// server alone (NULL for all); and the crossed swords with a count bubble
// drawn on the button submitted last.
int ui_social_server_events(const char* server);
void ui_social_open_events(const char* server);
void ui_social_event_button_art(int count);
// The VIP diamond, size pixels square with its top left corner at x, y, in the look of level (1..7, 0: the plain one).
// On locked content it is the level that unlocks it.
void ui_social_vip_icon(float x,float y,float size,int level);
// The clan and party signals menu in one of its looks (SIGNAL_MENU_*), at the cursor, for the settings preview; its height.
float ui_social_signal_menu_preview(int style,float width);
// The Interaction configurator popup (interaction_config.inc); open: opens it this frame with a fresh draft.
void ui_social_interaction_config(user_settings* usrs,bool open);
bool ui_social_snake_tag(const tenv* env,int snake_id,char* tag,size_t capacity);
// The custom tag this snake wears, as 64 x 64 pixels: the picture that hangs on a rope behind its head. NULL for none.
// How its author set it to hang: turned by *rotation degrees, *scale times the usual size, its centre *distance
// body widths behind the head.
const uint32_t* ui_social_snake_custom_tag(const tenv* env,int snake_id,float* rotation,float* scale,float* distance);
// NTL MOD tags (app/res/ntl): the tag the player chose to wear, as it is sent with the skin (0 to 255 a
// built-in tag, 256 and up a public one), -1 for none; and a tag's 64 x 64 pixels with its rope colour
// (0xRRGGBB), NULL for a tag this client has no picture of.
int ui_ntl_tag_worn(void);
const uint32_t* ui_ntl_tag_pixels(int tag,unsigned* rope);
unsigned ui_ntl_tag_rope_inner(int tag);
// How large an NTL MOD tag is drawn on a snake (and in its previews), in percent of a custom tag's own size.
#define NTL_TAG_SCALE 120
// In the skin editor: a button as wide as `width` that opens the player's snake tags, to pick the one to wear.
void ui_social_tag_picker_button(tenv* env,float width);
// The skin editor's Snake Tags section, drawn where the colour palette is: My Tags, the Tag Browser and the NTL tags.
void ui_social_tag_panel(tenv* env);
// The Snake Tags icon (a tag on its string) in the box from min to max.
void ui_social_tag_icon(ImDrawList* draw,ImVec2 min,ImVec2 max,ImU32 ink);
bool ui_social_highlight_friends(void);
void ui_social_set_highlight_friends(bool enabled);
// Shared ranking medal and enhanced-visuals strip; call after TableNextRow.
void ui_social_ranking_place(tenv* env, int place, int columns, float height);
#endif

// Draw the standard account check at the current cursor (call SameLine after the name).
void ui_social_account_check(bool claimable);

void ui_social_board_player_label(tenv* env,unsigned account,unsigned reserved,const char* name,ImVec4 color);
// A player's cell on a board, as on Top Scores: the name over who it is, centred in a row row_height tall, with the
// orange warning that opens flags (NULL: none). Call ui_social_board_player_popups once a frame for their popups.
struct score_flags;
void ui_social_board_player_cell(tenv* env,unsigned account,unsigned reserved,const char* name,const char* handle,float row_height,const struct score_flags* flags);
// A flagged game's tags as clickable chips at the cursor, each opening its flags (as Top Scores' game lists).
void ui_social_flag_chips(const struct score_flags* f);

int ui_social_board_region(void);
void ui_social_board_choose_region(int region);
