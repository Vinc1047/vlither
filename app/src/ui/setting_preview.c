#include "setting_preview.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/preview_world.h"
#include "../localization.h"

static bool window_open;
static bool placed;
static const char* shown_id;
static int shown_mode;
#ifdef __ANDROID__
static float touch_zoom = 1;
#endif
// The frame a settings popup last drew the world in itself (setting_preview_embed).
static int embedded_frame = -10;

void setting_preview_open(const char* text_id, int mode) {
  shown_id = text_id;
  shown_mode = mode;
  window_open = true;
  placed = false;
#ifdef __ANDROID__
  touch_zoom = 1;
#endif
}

void setting_preview_close(tenv* env) {
  window_open = false;
  preview_world_close(env);
#ifdef __ANDROID__
  touch_zoom = 1;
#endif
}

// The little world, drawn into a part of the present window of the size given. False when it could not be.
static bool preview_area(tenv* env, const char* id, int mode, float width, float height) {
  ImVec2 at;
  igGetCursorScreenPos(&at);
  igDummy((ImVec2){width, height});
  // Whole pixels, so that what the game draws and where it is shown are the same place.
  at.x = floorf(at.x); at.y = floorf(at.y);
  ImVec2 end = {at.x + width, at.y + height};
  ImDrawList* draw = igGetWindowDrawList();
  tuser_data* usr = env->usr;
  const float* menu = usr->usrs.menu_background;
  ImDrawList_AddRectFilled(draw, at, end, usr->usrs.custom_menu_background ? igColorConvertFloat4ToU32((ImVec4){menu[0], menu[1], menu[2], 1}) : 0xff221c16, 0, 0);
  // The game's picture of this frame, of which this part holds the little world.
  float full_x = env->ctx->size[0], full_y = env->ctx->size[1];
  usr->r->scene_image_wanted = true; // rendered off-screen this frame, even when empty or drawn direct
  if (full_x > 0 && full_y > 0)
    ImDrawList_AddImage(draw, (ImTextureRef){NULL, (ImTextureID)usr->viewport_widget.scene[env->ctx->current_frame]}, at, end,
                        (ImVec2){at.x / full_x, at.y / full_y}, (ImVec2){end.x / full_x, end.y / full_y}, 0xffffffff);
  // What the game draws over its picture (the spine, names) lands here, on this window.
  igPushClipRect(at, end, true);
  float zoom = 1;
#ifdef __ANDROID__
  zoom = touch_zoom;
#endif
  bool drawn = preview_world_frame(env, id, mode < 0 ? 0 : mode, at.x, at.y, width, height, zoom);
  igPopClipRect();
  ImDrawList_AddRect(draw, at, end, 0xff5a5048, 0, 0, 1);
#ifdef __ANDROID__
  if (drawn && width >= 96 && height >= 54) {
    ImVec2 after;
    igGetCursorScreenPos(&after);
    float side = fminf(igGetFrameHeight() * 1.3f, height * .33f);
    igPushID_Str(id);
    igSetCursorScreenPos((ImVec2){end.x - side * 2 - 12, end.y - side - 6});
    if (igButton("+##preview_zoom_in", (ImVec2){side, side})) touch_zoom = fminf(2.8f, touch_zoom * 1.25f);
    igSetCursorScreenPos((ImVec2){end.x - side - 6, end.y - side - 6});
    if (igButton("-##preview_zoom_out", (ImVec2){side, side})) touch_zoom = fmaxf(.45f, touch_zoom / 1.25f);
    igPopID();
    igSetCursorScreenPos(after);
    igDummy((ImVec2){0, 0});
  }
#endif
  return drawn;
}

void setting_preview_embed(tenv* env, const char* id, int mode, float width, float height) {
  if (env->usr->gdata.conn != DISCONNECTED) return;
  // One world at a time: the window, if it was open, gives way.
  window_open = false;
  if (preview_area(env, id, mode, width, height)) embedded_frame = igGetFrameCount();
}

void setting_preview_window(tenv* env) {
  // Only where no game is running: the world is made in the game's own place.
  if (!window_open || !shown_id || env->usr->gdata.conn != DISCONNECTED) {
    // Left alone while a settings popup is showing the world in itself.
    window_open = false;
#ifndef __ANDROID__
    if (preview_world_benchmark_active() && env->usr->gdata.conn == DISCONNECTED) return;
#endif
    if (igGetFrameCount() - embedded_frame > 1 || env->usr->gdata.conn != DISCONNECTED) preview_world_close(env);
    return;
  }
  char title[200];
  // A setting of no mode (mode below 0) has only its name there.
  if (shown_mode < 0) snprintf(title, sizeof(title), "%s: %s###setting_preview", LocalizeText("TEXT_SETTING_PREVIEW"), LocalizeText(shown_id));
  else snprintf(title, sizeof(title), "%s: %s - %s###setting_preview", LocalizeText("TEXT_SETTING_PREVIEW"), LocalizeText(shown_id),
           LocalizeText(shown_mode ? "TEXT_REVERSE_STEERING_ASSIST" : "TEXT_REVERSE_STEERING_NORMAL"));
  if (!placed) {
    // Beside the mouse, where the label that was clicked is.
    ImVec2 mouse = igGetIO_Nil()->MousePos;
    igSetNextWindowPos((ImVec2){mouse.x + 24, mouse.y - 60}, ImGuiCond_Always, (ImVec2){0, 0});
    placed = true;
  }
  bool drawn = false;
  if (igBegin(title, &window_open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing)) {
    // Kept in front of the settings, which stay in use while it is watched.
    igBringWindowToDisplayFront(igGetCurrentWindow());
    const float width = 560, height = 320;
    igPushTextWrapPos(width);
    igTextDisabled("%s", LocalizeText("TEXT_SETTING_PREVIEW_ABOUT"));
    igPopTextWrapPos();
    drawn = preview_area(env, shown_id, shown_mode, width, height);
  }
  igEnd();
  // Closed, or not drawn this frame: the world is put away, and made again when it is next drawn.
  if (!window_open || !drawn) preview_world_close(env);
}
