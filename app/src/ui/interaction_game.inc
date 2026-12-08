/*
 * File:   app/src/ui/interaction_game.inc
 * Author: Vinc1047
 * Added:  2026-12-01
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - Remote reactions are drawn only while the game can see the sender's head.
 *  - 2026-12-07 (R1, R3): keys by VIP level (3, VIP 5, VIP 3 8, SVIP 10); the keys above stay saved, only hidden.
 *    SVIP keys may hold a sticker of the player's list (animated from SVIP 2), sent as SOCIAL_INTERACTION_STICKER.
 *    The client waits the server's cooldown plus 500 ms, so a normal client is never refused.
 */

#include <strings.h>
#include "interaction_reactions.h"

// The running VIP level (0 without VIP; VIP without points counts as VIP).
static int interaction_vip_level(const social_snapshot* d) {
  const social_profile* me = social_get_profile(d, d->self_id);
  bool running = me && me->vip && (d->wallet.vip_permanent || d->wallet.vip_until > time(NULL));
  int level = d->wallet.vip_level.level < 0 ? 0 : d->wallet.vip_level.level > 7 ? 7 : d->wallet.vip_level.level;
  return running ? (level ? level : 1) : 0;
}
static int interaction_slot_count(const social_snapshot* d) {
  int level = interaction_vip_level(d);
  return level >= 4 ? 10 : level >= 3 ? 8 : level >= 1 ? 5 : 3;
}
// The sticker a key holds, when the level allows it and it is still in the list; NULL otherwise.
static const social_sticker* interaction_slot_sticker(const social_snapshot* d, const uint64_t* stickers, int slot) {
  uint64_t id = stickers[slot];
  int level = interaction_vip_level(d);
  if (!id || level < 4) return NULL;
  for (size_t i = 0; i < d->sticker_count; i++) {
    const social_sticker* st = &d->stickers[i];
    if (st->id == (social_id)id && st->mine && !st->removed) return st->animated && level < 6 ? NULL : st;
  }
  return NULL;
}

static ImVec2 interaction_menu_size(int style, int count, float room, float scale);
static void interaction_menu_draw(ImDrawList* draw, ImVec2 start, int style, const uint8_t* slots, const uint64_t* stickers,
                                  const social_snapshot* d, int count, float room, float scale, bool cooling, const char* title);

static bool interaction_playing(const game_data* game) {
  return !game_singleplayer_active() && game->curr_screen == PLAYING && game->conn == CONNECTED &&
         game->data.snake_id > 0 && game->data.snake_id != dead_snake_id;
}

static void interaction_keys(tenv* env) {
  const game_data* game = &env->usr->gdata;
  user_settings* settings = &env->usr->usrs;
  if (!interaction_playing(game)) {
    settings->interaction_hotkey.active = interaction_menu_open = false;
    interaction_key_held = GLFW_KEY_UNKNOWN;
    interaction_sent.kind = 0;
    return;
  }
  if (!hotkey_binding_down(env, interaction_key_held)) interaction_key_held = GLFW_KEY_UNKNOWN;
  int binding = settings->interaction_hotkey.key;
  uint64_t now = mg_millis();
  const social_snapshot* snapshot = social_service_get(&service);
  bool ready = snapshot->available && snapshot->interaction_ready && !service.uncounted_game;
  if (!interaction_menu_open) {
    if (!ui_social_game_keyboard_captured() && hotkey_binding_pressed(env, binding)) {
      interaction_key_held = binding;
      if (ready) {
        interaction_menu_open = true;
        interaction_menu_since = now;
      } else show_toast(LocalizeText("TEXT_INTERACTION_UNAVAILABLE"), true);
    }
  } else if (!ready || outside_capture || igGetIO_Nil()->WantTextInput ||
             igIsPopupOpen_Str(NULL, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) ||
             now - interaction_menu_since >= 8000) {
    interaction_menu_open = false;
  } else {
    if (hotkey_binding_pressed(env, GLFW_KEY_ESCAPE)) {
      interaction_key_held = GLFW_KEY_ESCAPE;
      interaction_menu_open = false;
    }
    int slots = interaction_slot_count(snapshot);
    for (int slot = 0; interaction_menu_open && slot < slots; slot++) {
      int key = GLFW_KEY_0 + interaction_slot_key(slot);
      if (!hotkey_binding_pressed(env, key)) continue;
      interaction_key_held = key;
      const social_sticker* st = interaction_slot_sticker(snapshot, settings->interaction_stickers, slot);
      int kind = st ? SOCIAL_INTERACTION_STICKER : settings->interaction_slots[slot];
      if (kind && now >= interaction_cooldown_until) {
        interaction_sent = (social_interaction_reaction){
          .snake = (social_id)game->data.snake_id, .kind = kind, .expires = now + SOCIAL_INTERACTION_DURATION_MS,
          .sticker = st ? st->id : 0, .animated = st && st->animated,
        };
        if (st) snprintf(interaction_sent.hash, sizeof(interaction_sent.hash), "%s", st->hash);
        interaction_session_sent = game->result_started;
        interaction_cooldown_until = now + SOCIAL_INTERACTION_COOLDOWN_MS + 500;
        interaction_menu_open = false;
        presence_force = true;
      }
      settings->interaction_hotkey.active = interaction_menu_open;
      return;
    }
    if (interaction_menu_open && hotkey_binding_pressed(env, binding)) {
      interaction_key_held = binding;
      interaction_menu_open = false;
    }
  }
  settings->interaction_hotkey.active = interaction_menu_open;
}

static void interaction_glyph(ImDrawList* draw, ImVec2 center, float size, ImU32 color, int kind) {
  char text[5];
  emoji_utf8(interaction_emoji[kind], text);
  ImVec2 extent;
  ImFont* font = igGetFont();
  ImFont_CalcTextSizeA(&extent, font, size, FLT_MAX, 0, text, NULL, NULL);
  ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){center.x-extent.x*.5f, center.y-extent.y*.5f},
                            color, text, NULL, 0, NULL);
}

static void draw_interaction_head(ImDrawList* draw, const ImGuiViewport* viewport, const game_data* game,
                                  const social_interaction_reaction* reaction, uint64_t now) {
  bool sticker = reaction->kind == SOCIAL_INTERACTION_STICKER && strlen(reaction->hash) == 16;
  if (reaction->kind <= 0 || (reaction->kind > INTERACTION_REACTIONS && !sticker) || reaction->expires <= now || !reaction->snake) return;
  for (int i = 0; i < tdarray_length(game->data.snakes); i++) {
    const snake* o = &game->data.snakes[i];
    if (o->id != (int)reaction->snake || o->dead) continue;
    ImVec2 head = snake_on_screen(game, o);
    if (head.x < viewport->Pos.x || head.y < viewport->Pos.y ||
        head.x >= viewport->Pos.x+viewport->Size.x || head.y >= viewport->Pos.y+viewport->Size.y) return;

    float left = (reaction->expires-now)*.001f;
    float age = fmaxf(0, SOCIAL_INTERACTION_DURATION_MS*.001f-left);
    float beat = sinf(age*(reaction->kind == 1 ? 15 : 7));
    float pop = fminf(1, age*6);
    float size = roundf(fmaxf(14, igGetFontSize()*(2.1f+.16f*beat)*(.6f+.4f*pop)));
    float radius = o->sc*14.5f*game->data.gsc;
    ImVec2 at = {head.x + (reaction->kind == 2 ? beat*3 : 0), head.y-radius-size*.5f-10+beat*4};
    ImU32 alpha = (ImU32)(255*fminf(1, left*2));
    if (sticker) size *= 1.4f;
    ImDrawList_AddCircleFilled(draw, at, size*.55f, (alpha*155/255)<<24, 24);
    if (age < .45f) {
      float wave = age/.45f;
      ImU32 color = ((ImU32)(alpha*(1-wave))<<24)|0x00a4e4ff;
      ImDrawList_AddCircle(draw, at, size*(.52f+.45f*wave), color, 24, 1.5f);
    }
    if (sticker) {
      social_sticker st = {.id = reaction->sticker, .animated = reaction->animated};
      snprintf(st.hash, sizeof(st.hash), "%s", reaction->hash);
      sticker_draw_on(draw, &st, (ImVec2){at.x-size*.5f, at.y-size*.5f}, size);
    } else interaction_glyph(draw, at, size, (alpha<<24)|0x00ffffff, reaction->kind);
    return;
  }
}

static void draw_interaction(void) {
  tenv* env = social_env;
  if (!env || !interaction_playing(&env->usr->gdata)) return;
  const game_data* game = &env->usr->gdata;
  const user_settings* settings = &env->usr->usrs;
  const social_snapshot* snapshot = social_service_get(&service);
  ImGuiViewport* viewport = igGetMainViewport();
  ImDrawList* draw = igGetForegroundDrawList_ViewportPtr(viewport);
  uint64_t now = mg_millis();

  if (interaction_sent.snake == (social_id)game->data.snake_id && interaction_session_sent == game->result_started)
    draw_interaction_head(draw, viewport, game, &interaction_sent, now);
  if (snapshot->available && snapshot->interaction_snake == (social_id)game->data.snake_id &&
      snapshot->interaction_session == (int64_t)session_started &&
      !strcasecmp(snapshot->interaction_server, settings->ipv4)) {
    for (size_t i = 0; i < snapshot->interaction_count; i++)
      draw_interaction_head(draw, viewport, game, &snapshot->interactions[i], now);
  }

  if (!interaction_menu_open) return;
  bool cooling = now < interaction_cooldown_until;
  char title[128];
  if (cooling) snprintf(title, sizeof(title), LocalizeText("TEXT_INTERACTION_COOLDOWN"),
                        (int)((interaction_cooldown_until-now+999)/1000));
  else snprintf(title, sizeof(title), "%s", LocalizeText("TEXT_INTERACTION"));
  ImVec2 size = interaction_menu_size(settings->interaction_style, interaction_slot_count(snapshot), viewport->Size.x, 1);
  ImVec2 start = {viewport->Pos.x+(viewport->Size.x-size.x)*.5f,
                  viewport->Pos.y+fminf(viewport->Size.y*.62f, viewport->Size.y-size.y-10)};
  interaction_menu_draw(draw, start, settings->interaction_style, settings->interaction_slots, settings->interaction_stickers, snapshot,
                        interaction_slot_count(snapshot), viewport->Size.x, 1, cooling, title);
}

// The menu's size for a style and a number of keys: five to a row in the grid, one row as a bar.
static ImVec2 interaction_menu_size(int style, int count, float room, float scale) {
  int columns = style == INTERACTION_BAR ? count : (count < 5 ? count : 5);
  if (columns < 1) columns = 1;
  int rows = (count+columns-1)/columns;
  float font = igGetFontSize()*scale, pad = 10*scale, gap = 5*scale, header = font+12*scale;
  float cell = fminf(font*3.05f, (room-4*pad-(columns-1)*gap)/columns);
  return (ImVec2){columns*cell+(columns-1)*gap+2*pad, header+rows*cell+(rows-1)*gap+2*pad};
}
// Draws the menu with its top-left at start; the game and the configurator's preview both use it.
static void interaction_menu_draw(ImDrawList* draw, ImVec2 start, int style, const uint8_t* slots, const uint64_t* stickers,
                                  const social_snapshot* d, int count, float room, float scale, bool cooling, const char* title) {
  int columns = style == INTERACTION_BAR ? count : (count < 5 ? count : 5);
  if (columns < 1) columns = 1;
  float font = igGetFontSize()*scale, pad = 10*scale, gap = 5*scale, header = font+12*scale;
  float cell = fminf(font*3.05f, (room-4*pad-(columns-1)*gap)/columns);
  if (cell < 10) return;
  ImVec2 size = interaction_menu_size(style, count, room, scale);
  ImVec2 end = {start.x+size.x, start.y+size.y};
  ImDrawList_AddRectFilled(draw, start, end, 0xf0201712, 10, 0);
  ImDrawList_AddRect(draw, start, end, 0xc0ffbb74, 10, 0, 1);
  ImDrawList_AddText_FontPtr(draw, igGetFont(), font, (ImVec2){start.x+pad,start.y+pad}, 0xffffd998, title, NULL, 0, NULL);
  for (int slot = 0; slot < count; slot++) {
    const social_sticker* st = interaction_slot_sticker(d, stickers, slot);
    int kind = slots[slot];
    ImVec2 at = {start.x+pad+slot%columns*(cell+gap), start.y+pad+header+slot/columns*(cell+gap)};
    ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x+cell,at.y+cell}, kind||st ? 0xff3b2c22 : 0xff281f19, 6, 0);
    char key[] = {(char)('0'+interaction_slot_key(slot)), 0};
    ImDrawList_AddText_FontPtr(draw, igGetFont(), font, (ImVec2){at.x+4, at.y+2}, kind||st ? 0xffffd998 : 0xffa29892, key, NULL, 0, NULL);
    float side = fminf(font*1.6f, cell*.6f);
    if (st) sticker_draw_on(draw, st, (ImVec2){at.x+cell*.57f-side*.5f, at.y+cell*.56f-side*.5f}, side);
    else if (kind) interaction_glyph(draw, (ImVec2){at.x+cell*.57f,at.y+cell*.56f}, side, cooling ? 0x85ffffff : 0xffffffff, kind);
  }
}
