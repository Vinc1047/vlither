#include "performance_ui.h"
#include "popup_utils.h"
#include "social_ui.h"
#ifndef igButton
#define igButton ui_social_theme_button
#endif
#include "../localization.h"
#include "../launcher/launcher.h"
#include "../game/user_settings.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int vlither_bottleneck(void);

// The last games played, oldest first: when each ended, how long it lasted, its
// average FPS and what held the frame rate back for most of it.
#define PERFORMANCE_FILE "app/res/user/performance.dat"
#define PERFORMANCE_GAMES 10
// A shorter game says too little about the frame rate to be kept.
#define PERFORMANCE_MIN_SECONDS 10
#define BOTTLENECKS 4

typedef struct performance_game {
  int64_t ended_at;
  float fps, seconds;
  uint8_t bottleneck;
} performance_game;
static performance_game games[PERFORMANCE_GAMES];
static int game_count;
static bool games_loaded;

// The file is not meant to be read or edited by hand: after the signature, every
// byte is mixed with a running key that also depends on the bytes before it, and
// a checksum closes it. A file that does not check out is treated as empty.
//   signature (4) | count (1) | count x [ended_at (8) fps (4) seconds (4) bottleneck (1)] | checksum (4)
#define PERFORMANCE_SIGNATURE "VPF1"
#define GAME_BYTES 17
#define FILE_BYTES_MAX (4 + 1 + PERFORMANCE_GAMES * GAME_BYTES + 4)

static uint32_t checksum(const uint8_t* bytes, size_t length) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < length; i++) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}
static void scramble(uint8_t* bytes, size_t length, bool decode) {
  uint32_t key = 0x5ee7c0deu;uint8_t previous = 0xa7;
  for (size_t i = 0; i < length; i++) {
    key ^= key << 13;key ^= key >> 17;key ^= key << 5;
    uint8_t plain_or_coded = bytes[i], mixed = (uint8_t)(plain_or_coded ^ (key >> 11) ^ previous);
    bytes[i] = mixed;previous = decode ? plain_or_coded : mixed;
  }
}
static void games_save(void) {
  uint8_t bytes[FILE_BYTES_MAX];size_t at = 4;
  memcpy(bytes, PERFORMANCE_SIGNATURE, 4);
  bytes[at++] = (uint8_t)game_count;
  for (int i = 0; i < game_count; i++) {
    memcpy(bytes + at, &games[i].ended_at, 8);memcpy(bytes + at + 8, &games[i].fps, 4);memcpy(bytes + at + 12, &games[i].seconds, 4);
    bytes[at + 16] = games[i].bottleneck;at += GAME_BYTES;
  }
  uint32_t sum = checksum(bytes + 4, at - 4);
  memcpy(bytes + at, &sum, 4);at += 4;
  scramble(bytes + 4, at - 4, false);
  FILE* f = fopen(PERFORMANCE_FILE, "wb");
  if (!f) return;
  fwrite(bytes, 1, at, f);
  fclose(f);
}
static void games_load(void) {
  if (games_loaded) return;
  games_loaded = true;game_count = 0;
  FILE* f = fopen(PERFORMANCE_FILE, "rb");
  if (!f) return;
  uint8_t bytes[FILE_BYTES_MAX + 1];size_t length = fread(bytes, 1, sizeof(bytes), f);
  fclose(f);
  if (length < 9 || length > FILE_BYTES_MAX || memcmp(bytes, PERFORMANCE_SIGNATURE, 4)) return;
  scramble(bytes + 4, length - 4, true);
  int count = bytes[4];uint32_t sum;
  if (count > PERFORMANCE_GAMES || length != (size_t)(4 + 1 + count * GAME_BYTES + 4)) return;
  memcpy(&sum, bytes + length - 4, 4);
  if (sum != checksum(bytes + 4, length - 8)) return;
  for (int i = 0; i < count; i++) {
    const uint8_t* at = bytes + 5 + i * GAME_BYTES;performance_game* game = &games[i];
    memcpy(&game->ended_at, at, 8);memcpy(&game->fps, at + 8, 4);memcpy(&game->seconds, at + 12, 4);
    game->bottleneck = at[16];
    if (!isfinite(game->fps) || !isfinite(game->seconds) || game->fps < 0 || game->seconds < 0 || game->bottleneck >= BOTTLENECKS) return;
  }
  game_count = count;
}
static void games_add(performance_game game) {
  games_load();
  if (game_count == PERFORMANCE_GAMES) memmove(games, games + 1, sizeof(games[0]) * (size_t)--game_count);
  games[game_count++] = game;
  games_save();
}

void performance_tick(bool playing, double now, int bottleneck) {
  // The game being measured: its frames, the time they took, and how much of
  // that time each bottleneck was the one named.
  static bool measuring;
  static double last, seconds, held[BOTTLENECKS];
  static int frames;
  if (bottleneck < 0 || bottleneck >= BOTTLENECKS) bottleneck = 0;
  if (playing) {
    if (!measuring) {
      measuring = true;frames = 0;seconds = 0;
      memset(held, 0, sizeof(held));
    } else {
      // A frame that took over a second is the window being minimized or dragged,
      // not the frame rate (and the clock going backwards is it being reset).
      double took = now - last;
      if (took > 0 && took <= 1) { frames++;seconds += took;held[bottleneck] += took; }
    }
    last = now;
  } else if (measuring) {
    measuring = false;
    if (seconds < PERFORMANCE_MIN_SECONDS || frames <= 0) return;
    int most = 0;
    for (int i = 1; i < BOTTLENECKS; i++) if (held[i] > held[most]) most = i;
    games_add((performance_game){.ended_at = (int64_t)time(NULL), .fps = (float)(frames / seconds), .seconds = (float)seconds, .bottleneck = (uint8_t)most});
  }
}

// As under the HUD's graph: blue for the CPU, yellow for the GPU, orange for memory.
static const char* const bottleneck_names[BOTTLENECKS] = {"CPU", "GPU", "MEM", "VSync"};
static const ImVec4 bottleneck_tints[BOTTLENECKS] = {{.25f, .6f, 1, 1}, {1, .85f, .19f, 1}, {1, .63f, .19f, 1}, {1, 1, 1, .7f}};
static const char* const bottleneck_details[BOTTLENECKS] = {"TEXT_BOTTLENECK_CPU", "TEXT_BOTTLENECK_GPU", "TEXT_BOTTLENECK_MEM", "TEXT_BOTTLENECK_VSYNC"};

static void centered(const char* text, ImVec4 color) {
  ImVec2 room, size;igGetContentRegionAvail(&room);igCalcTextSize(&size, text, NULL, false, -1);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f));igTextColored(color, "%s", text);
}
// The same for a text of several lines, each centred on its own.
static void centered_lines(const char* text, ImVec4 color) {
  char line[256];
  for (const char* at = text; *at;) {
    size_t length = strcspn(at, "\n");snprintf(line, sizeof(line), "%.*s", (int)(length < sizeof(line) - 1 ? length : sizeof(line) - 1), at);
    centered(line, color);at += length;if (*at) at++;
  }
}
static ImVec4 mix(ImVec4 a, ImVec4 b, float t) { return (ImVec4){a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t}; }
// The window's cards, as Social's profile cards: a bordered panel as wide as the room and as tall as what it holds,
// kept clear of its edges by the Social Theme's spacing. Their headings are in Social's teal.
static const ImVec4 heading_tint = {.42f, .84f, .8f, 1};
static void card_begin(const char* id) {
  igPushStyleColor_Vec4(ImGuiCol_ChildBg, igGetStyle()->Colors[ImGuiCol_ChildBg]);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){16, 14}));
  ui_social_begin_child(id, (ImVec2){0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
}
static void card_end(void) { igEndChild();igPopStyleVar(1);igPopStyleColor(1); }
// A card's heading, with text (the graph's average) at its right end.
static void card_heading(const char* heading, const char* right) {
  igTextColored(heading_tint, "%s", heading);
  if (!right) return;
  ImVec2 room, size;igSameLine(0, 12);igGetContentRegionAvail(&room);igCalcTextSize(&size, right, NULL, false, -1);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, room.x - size.x));igTextUnformatted(right, NULL);
}
// One graph, as wide as the card: a bar for each recorded game (ten slots, the oldest on the left) with its value
// above it, over the theme's input colour with faint guide lines. Returns the game under the mouse, or -1.
#define GRAPH_LABEL 12
static int graph_bars(const char* id, const float* values, const ImU32* tints, char labels[][GRAPH_LABEL], float height) {
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 min, room, size;igGetCursorScreenPos(&min);igGetContentRegionAvail(&room);
  float width = fmaxf(120, room.x), small = igGetFontSize() * .75f;int hovered = -1;
  igInvisibleButton(id, (ImVec2){width, height}, 0);
  ImVec2 max = {min.x + width, min.y + height};
  ImDrawList_AddRectFilled(draw, min, max, igGetColorU32_Col(ImGuiCol_FrameBg, 1), 8, 0);
  float top = 0;
  for (int i = 0; i < game_count; i++) top = fmaxf(top, values[i]);
  // Room is kept above the tallest bar for its value.
  float base = max.y - 10, tallest = base - min.y - small - 14, slot = (width - 16) / PERFORMANCE_GAMES;
  for (int i = 1; i <= 3; i++) { float y = base - tallest * i / 3;ImDrawList_AddLine(draw, (ImVec2){min.x + 8, y}, (ImVec2){max.x - 8, y}, igGetColorU32_Col(ImGuiCol_Border, .5f), 1); }
  ImDrawList_AddLine(draw, (ImVec2){min.x + 8, base}, (ImVec2){max.x - 8, base}, igGetColorU32_Col(ImGuiCol_Border, 1), 1);
  bool inside = igIsItemHovered(0);
  for (int i = 0; i < game_count; i++) {
    float left = min.x + 8 + slot * i, bar = top > 0 ? fmaxf(2, tallest * values[i] / top) : 2;
    bool over = inside && igIsMouseHoveringRect((ImVec2){left, min.y}, (ImVec2){left + slot, max.y}, false);
    if (over) { hovered = i;ImDrawList_AddRectFilled(draw, (ImVec2){left, min.y + 4}, (ImVec2){left + slot, max.y - 4}, igGetColorU32_Col(ImGuiCol_ButtonHovered, .25f), 5, 0); }
    ImDrawList_AddRectFilled(draw, (ImVec2){roundf(left + slot * .2f), roundf(base - bar)}, (ImVec2){roundf(left + slot * .8f), base}, tints[i], 3, ImDrawFlags_RoundCornersTop);
    igPushFont(igGetFont(), small);
    igCalcTextSize(&size, labels[i], NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){roundf(left + (slot - size.x) * .5f), roundf(base - bar - size.y - 3)}, igGetColorU32_Col(over ? ImGuiCol_Text : ImGuiCol_TextDisabled, 1), labels[i], NULL);
    igPopFont();
  }
  return hovered;
}
// The bottleneck's name in a pill of its colour.
static void bottleneck_pill(int which, ImFont* bold, float size) {
  igPushFont(bold, size);
  ImVec2 text, at;igCalcTextSize(&text, bottleneck_names[which], NULL, false, -1);igGetCursorScreenPos(&at);
  ImVec2 pill = {text.x + 36, text.y + 16};
  igDummy(pill);
  ImDrawList* draw = igGetWindowDrawList();ImVec4 tint = bottleneck_tints[which];
  ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + pill.x, at.y + pill.y}, igColorConvertFloat4ToU32((ImVec4){tint.x, tint.y, tint.z, .16f}), pill.y * .5f, 0);
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + pill.x, at.y + pill.y}, igColorConvertFloat4ToU32((ImVec4){tint.x, tint.y, tint.z, .75f}), pill.y * .5f, 0, 1.5f);
  ImDrawList_AddText_Vec2(draw, (ImVec2){roundf(at.x + 18), roundf(at.y + 8)}, igColorConvertFloat4ToU32((ImVec4){tint.x, tint.y, tint.z, 1}), bottleneck_names[which], NULL);
  igPopFont();
}
static void performance_window(tenv* env, int which, bool from_game) {
  ImGuiViewport* viewport = igGetMainViewport();
  // In the Social Theme, as the other modern windows: its colours, its background and its spacing.
  ImGuiStyle theme_style = ui_social_theme_begin();
  float window_width = fminf(780, viewport->Size.x - 40);
  igSetNextWindowPos((ImVec2){viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f}, ImGuiCond_Always, (ImVec2){.5f, .5f});
  igSetNextWindowSizeConstraints((ImVec2){window_width, 0}, (ImVec2){window_width, viewport->Size.y - 40}, NULL, NULL);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){20, 18}));
  bool open = igBeginPopupModal("###performance", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if (!open) { ui_social_theme_end(theme_style);return; }
  ui_social_theme_background();
  int font_size = env->usr->usrs.ui_font_size;
  ImFont* font = env->usr->imgui_data.regular_font[font_size];ImFont* bold = env->usr->imgui_data.regular_font_bold[font_size];
  if (!font) font = igGetFont();
  if (!bold) bold = font;
  igPushFont(font, font->LegacySize);
  ImVec4 text = igGetStyle()->Colors[ImGuiCol_Text], muted = igGetStyle()->Colors[ImGuiCol_TextDisabled];
  igPushFont(bold, font->LegacySize * 1.5f);centered(LocalizeText("TEXT_BOTTLENECK_TITLE"), text);igPopFont();
  centered_lines(LocalizeText("TEXT_BOTTLENECK_TOOLTIP"), muted);
  igSpacing();

  // What holds the frame rate back: its name in its colour, what that means and where it was measured; then the
  // graphics card the game is drawing with, and Change GPU at the line's end: it opens the launcher's question,
  // and another answer than this card restarts the game on that one.
  card_begin("##bottleneck_status");
  bottleneck_pill(which, bold, font->LegacySize * 1.25f);
  igSameLine(0, 16);igBeginGroup();igPushTextWrapPos(0);
  igTextUnformatted(LocalizeText(bottleneck_details[which]), NULL);
  igTextColored(muted, "%s", LocalizeText(from_game ? "TEXT_BOTTLENECK_FROM_GAME" : "TEXT_BOTTLENECK_FROM_MENU"));
  igPopTextWrapPos();igEndGroup();
  igSpacing();igSeparator();igSpacing();
  {
    static char card[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
    if (!card[0]) { VkPhysicalDeviceProperties properties;vkGetPhysicalDeviceProperties(env->ctx->ph_device, &properties);snprintf(card, sizeof(card), "%s", properties.deviceName); }
    igAlignTextToFramePadding();
    // The name in the GPU's yellow, as in the graph below.
    igTextColored(muted, "%s", LocalizeText("TEXT_BOTTLENECK_CARD"));
    igSameLine(0, 8);igTextColored(bottleneck_tints[1], "%s", card);
    if (launcher_present()) {
      const char* change = LocalizeLabel("TEXT_BOTTLENECK_CHANGE_GPU");ImVec2 size, room;
      igCalcTextSize(&size, change, NULL, true, -1);
      float width = size.x + igGetStyle()->FramePadding.x * 2;
      igSameLine(0, 16);igGetContentRegionAvail(&room);
      if (room.x > width) igSetCursorPosX(igGetCursorPosX() + room.x - width);
      if (igButton(change, (ImVec2){width, 0})) launcher_choose_card();
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BOTTLENECK_CHANGE_GPU_HINT"));
    }
    if (launcher_card_changed()) { save_user_settings(&env->usr->usrs);launcher_request_restart();env->config.running = false; }
  }
  card_end();
  igSpacing();

  if (!game_count) {
    card_begin("##bottleneck_games");igSpacing();centered(LocalizeText("TEXT_BOTTLENECK_NO_GAMES"), muted);igSpacing();card_end();
  } else {
    // Two graphs side by side (one above the other in a narrow window), a bar per game with the oldest on the left:
    // the average FPS, each bar in its bottleneck's colour, and how long the game lasted.
    float fps[PERFORMANCE_GAMES], minutes[PERFORMANCE_GAMES];ImU32 fps_tints[PERFORMANCE_GAMES], length_tints[PERFORMANCE_GAMES];
    char fps_labels[PERFORMANCE_GAMES][GRAPH_LABEL], length_labels[PERFORMANCE_GAMES][GRAPH_LABEL];
    double frames = 0, seconds = 0;
    ImU32 length_tint = igColorConvertFloat4ToU32(mix(igGetStyle()->Colors[ImGuiCol_ButtonHovered], text, .2f));
    for (int i = 0; i < game_count; i++) {
      const performance_game* game = &games[i];int length = (int)game->seconds;
      fps[i] = game->fps;minutes[i] = game->seconds;
      fps_tints[i] = igColorConvertFloat4ToU32(bottleneck_tints[game->bottleneck]);length_tints[i] = length_tint;
      snprintf(fps_labels[i], GRAPH_LABEL, "%.0f", game->fps);snprintf(length_labels[i], GRAPH_LABEL, "%d:%02d", length / 60, length % 60);
      frames += (double)game->fps * game->seconds;seconds += game->seconds;
    }
    int mean_length = (int)(seconds / game_count);
    char fps_average[96], length_average[96];
    // The average FPS alone: its heading says what it is.
    snprintf(fps_average, sizeof(fps_average), "%.0f", seconds > 0 ? frames / seconds : 0);
    snprintf(length_average, sizeof(length_average), LocalizeText("TEXT_BOTTLENECK_AVERAGE_LENGTH"), mean_length / 60, mean_length % 60);
    ImVec2 room;igGetContentRegionAvail(&room);
    int columns = room.x >= 620 ? 2 : 1, over = -1, over_length = -1;
    if (igBeginTable("##bottleneck_graphs", columns, ImGuiTableFlags_SizingStretchSame, (ImVec2){0, 0}, 0)) {
      igTableNextColumn();
      card_begin("##bottleneck_fps");
      card_heading(LocalizeText("TEXT_BOTTLENECK_GRAPH_FPS"), fps_average);igSpacing();
      over = graph_bars("##fps_graph", fps, fps_tints, fps_labels, 170);
      // What the FPS bars' colours stand for.
      {
        float dot = igGetFontSize() * .28f, gap = 6, legend = 0;ImVec2 sizes[BOTTLENECKS];
        for (int i = 0; i < BOTTLENECKS; i++) { igCalcTextSize(&sizes[i], bottleneck_names[i], NULL, false, -1);legend += dot * 2 + gap + sizes[i].x + (i ? gap * 3 : 0); }
        igSpacing();
        ImVec2 at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);at.x += fmaxf(0, (room.x - legend) * .5f);
        ImDrawList* draw = igGetWindowDrawList();
        for (int i = 0; i < BOTTLENECKS; i++) {
          ImDrawList_AddCircleFilled(draw, (ImVec2){at.x + dot, at.y + sizes[i].y * .5f}, dot, igColorConvertFloat4ToU32(bottleneck_tints[i]), 12);
          ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + dot * 2 + gap, at.y}, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), bottleneck_names[i], NULL);
          at.x += dot * 2 + gap + sizes[i].x + gap * 3;
        }
        igDummy((ImVec2){legend, sizes[0].y});
      }
      card_end();
      igTableNextColumn();
      card_begin("##bottleneck_length");
      card_heading(LocalizeText("TEXT_BOTTLENECK_GRAPH_LENGTH"), length_average);igSpacing();
      over_length = graph_bars("##length_graph", minutes, length_tints, length_labels, 170);
      // Beside the FPS card, as tall as it is: its legend is one line more.
      if (columns == 2) { igSpacing();igDummy((ImVec2){1, igGetTextLineHeight()}); }
      card_end();
      igEndTable();
    }
    if (over < 0) over = over_length;
    if (over >= 0) {
      const performance_game* game = &games[over];
      char when[32] = "-";time_t ended = (time_t)game->ended_at;struct tm* local = localtime(&ended);
      if (local) strftime(when, sizeof(when), "%Y-%m-%d %H:%M", local);
      igSetTooltip("%s\n%s: %s\n%s: %s\n%s %s", when, LocalizeText("TEXT_BOTTLENECK_COLUMN_FPS"), fps_labels[over],
                   LocalizeText("TEXT_BOTTLENECK_COLUMN_LENGTH"), length_labels[over], LocalizeText("TEXT_GRAPH_BOTTLENECK"), bottleneck_names[game->bottleneck]);
    }
  }
  igSpacing();
  ImVec2 room;igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - 160) * .5f));
  if (igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"), (ImVec2){160, 0})) igCloseCurrentPopup();
  ui_dismiss_popup_outside();
  igPopFont();
  igEndPopup();
  ui_social_theme_end(theme_style);
}

void ui_performance_label(tenv* env) {
  tuser_data* usr = env->usr;
  ImGuiStyle* style = igGetStyle();
  games_load();
  // The menu itself draws next to nothing, so the last game played is the better
  // judge of the system; the menu's own measure only stands in until there is one.
  bool from_game = game_count > 0;
  int which = from_game ? games[game_count - 1].bottleneck : vlither_bottleneck();
  if (which < 0 || which >= BOTTLENECKS) which = 0;
  char heading[160];snprintf(heading, sizeof(heading), " %s", LocalizeText("TEXT_BOTTLENECK_TITLE"));
  // A little smaller than the version above it.
  igPushFont(usr->imgui_data.regular_font[FONT_SIZE_SMALL], usr->imgui_data.regular_font[FONT_SIZE_SMALL]->LegacySize * .85f);
  ImVec2 heading_size;
  igCalcTextSize(&heading_size, heading, NULL, false, -1);
  igSetCursorPosX(env->ctx->size[0] - heading_size.x - style->WindowPadding.x);
  igTextColored((ImVec4){1, .62f, .25f, 1}, "%s", heading);
  igPopFont();
  if (igIsItemHovered(0)) {
    igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s", LocalizeText("TEXT_BOTTLENECK_TOOLTIP"));
    if (igIsMouseClicked_Bool(ImGuiMouseButton_Left, false)) igOpenPopup_Str("###performance", 0);
  }
  performance_window(env, which, from_game);
}
