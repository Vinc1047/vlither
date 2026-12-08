#include "../game/touch_controls.h"
#include "food_shape_editor.h"
#include "social_ui.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "../game/food_shape.h"
#include "food_image.h"
#include "picture_atlas.h"
#include "../localization.h"
#include <external/stb/stb_image.h>
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <stdio.h>
#include "../native_dialog.h"
#endif

#define N FOOD_SHAPE_SIZE
#define CELLS (N * N)
#define UNDO_STEPS 24
// Pixels a cell is drawn at in the window.
#define CELL 3.0f

enum { TOOL_BRUSH, TOOL_ERASER, TOOL_LINE, TOOL_CIRCLE, TOOL_RECTANGLE, TOOL_FILL, TOOLS };

static bool requested,library_requested;
static uint32_t editing_shape_id;
static char shape_name[FOOD_SHAPE_NAME];
static bool library_failed;
static int shape_template_index;
// What is shown beside the setting: the shape as it was last saved.
static unsigned char saved[CELLS];
static bool saved_loaded;
// What is being drawn, the same with the line, circle or rectangle still being dragged, and the steps back.
static unsigned char cells[CELLS], dragged[CELLS], undo[UNDO_STEPS][CELLS];
static int undo_count;
static int tool = TOOL_BRUSH, thickness = 6, paint = FOOD_SHAPE_FOOD_COLOR;
static bool snap = true, dragging, save_failed;
static int start_x, start_y, last_x, last_y;
static food_image imported_image;
static food_image_edit imported_edit,image_draft;
static bool image_edit_requested,image_dirty,image_crop_tool,image_crop_drag;
static unsigned char image_preview[CELLS];


static void load_saved(void) {
 static unsigned shown_revision;if(saved_loaded&&shown_revision==food_shape_revision())return;
 const food_shape_entry* chosen=NULL;for(int i=0;i<food_shape_library_count();i++){const food_shape_entry* e=food_shape_library_get(i);if(e->enabled){chosen=e;break;}}
 if(chosen)memcpy(saved,chosen->cells,CELLS);else{memset(saved,0,CELLS);food_shape_dot(saved,N/2,N/2,112,1);}saved_loaded=true;shown_revision=food_shape_revision();
}

static void remember(void) {
  if (undo_count == UNDO_STEPS) {
    memmove(undo[0], undo[1], sizeof(undo[0]) * (UNDO_STEPS - 1));
    undo_count--;
  }
  memcpy(undo[undo_count++], cells, CELLS);
}

static ImU32 palette_color(int value) {
  const unsigned char* c = food_shape_palette[value];
  return 0xff000000u | (ImU32)c[2] << 16 | (ImU32)c[1] << 8 | c[0];
}

// Rows of cells of one colour as one rectangle each, rather than a rectangle a cell. `food` is the colour
// shown for the cells that take the food's own.
static void draw_cells(ImDrawList* draw, const unsigned char* shape, ImVec2 at, float cell, ImU32 food) {
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N;) {
      unsigned char value = shape[y * N + x];
      int from = x;
      while (x < N && shape[y * N + x] == value) x++;
      if (!value || value >= FOOD_SHAPE_COLORS) continue;
      ImDrawList_AddRectFilled(draw, (ImVec2){at.x + from * cell, at.y + y * cell},
                               (ImVec2){at.x + x * cell, at.y + (y + 1) * cell},
                               value == FOOD_SHAPE_FOOD_COLOR ? food : palette_color(value), 0, 0);
    }
}

void food_shape_editor_draw_saved(ImDrawList* draw, ImVec2 at, float side, ImU32 color) {
  load_saved();
  draw_cells(draw, saved, at, side / N, color);
}

void food_shape_editor_draw_face(ImDrawList* draw, ImVec2 at, float side, ImU32 color) {
  static unsigned char face[CELLS];
  static bool made;
  if (!made) { food_shape_face(face); made = true; }
  draw_cells(draw, face, at, side / N, color);
}

void food_shape_editor_request(void) { library_requested = true; }

// An image's shape on the drawing, in the food's own colour: the image scaled to fit the drawing (in the middle,
// its sides kept), a cell filled where the image is. "Where it is": its opaque parts when it has transparency,
// else what differs from its background (the colour of its corners), as a logo on a plain ground. 1 done, 0 no
// image chosen, -1 it could not be read.
static int import_image(unsigned char* target) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  wchar_t file[1024] = L"";
  OPENFILENAMEW dialog = {0};
  dialog.lStructSize = sizeof(dialog);
  dialog.lpstrFilter = L"Images (*.png;*.jpg;*.jpeg;*.bmp;*.gif)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0";
  dialog.lpstrFile = file;
  dialog.nMaxFile = sizeof(file) / sizeof(*file);
  dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!native_open_file(&dialog)) return 0;
  FILE* f = _wfopen(file, L"rb");
  if (!f) return -1;
  int w=0,h=0,channels=0;
  bool readable=stbi_info_from_file(f,&w,&h,&channels)&&w>0&&h>0&&w<=32768&&h<=32768&&(uint64_t)w*h<=128ull*1024*1024;rewind(f);
  unsigned char* pixels=readable?stbi_load_from_file(f,&w,&h,&channels,4):NULL;fclose(f);
  if(!pixels)return -1;bool made=food_image_set(&imported_image,pixels,w,h);stbi_image_free(pixels);if(!made)return -1;
  imported_edit=food_image_defaults();if(!food_image_mask(&imported_image,&imported_edit))return -1;
  food_image_render(&imported_image,&imported_edit,target,N,FOOD_SHAPE_FOOD_COLOR);
  return 1;
#else
  (void)target;
  return 0;
#endif
}

#include "food_image_editor.inc"

// The line, circle or rectangle from where the mouse went down to (x, y).
static void shape_to(unsigned char* target, int x, int y) {
  unsigned char value = (unsigned char)paint;
  if (tool == TOOL_LINE) food_shape_line(target, start_x, start_y, x, y, thickness, value);
  else if (tool == TOOL_RECTANGLE) food_shape_rectangle(target, start_x, start_y, x, y, thickness, value);
  else food_shape_circle(target, start_x, start_y, hypotf((float)(x - start_x), (float)(y - start_y)), thickness, value);
}

// A tool's picture, in a square of `side` pixels with its corner at `at`.
static void tool_icon(ImDrawList* draw, int which, ImVec2 at, float side, ImU32 ink) {
#define P(px, py) ((ImVec2){at.x + side * (px), at.y + side * (py)})
  switch (which) {
    case TOOL_BRUSH:
      // A handle down to the left, and the tuft at its end.
      ImDrawList_AddLine(draw, P(.76f, .22f), P(.42f, .56f), 0xff6aa5d8, side * .13f);
      ImDrawList_AddCircleFilled(draw, P(.33f, .66f), side * .14f, ink, 16);
      ImDrawList_AddTriangleFilled(draw, P(.24f, .60f), P(.40f, .76f), P(.18f, .82f), ink);
      break;
    case TOOL_ERASER:
      // A block lying aslant: its rubber end and its sleeve.
      ImDrawList_AddQuadFilled(draw, P(.50f, .20f), P(.80f, .50f), P(.62f, .68f), P(.32f, .38f), 0xffb48cf0);
      ImDrawList_AddQuadFilled(draw, P(.32f, .38f), P(.62f, .68f), P(.50f, .80f), P(.20f, .50f), ink);
      ImDrawList_AddLine(draw, P(.16f, .84f), P(.84f, .84f), ink, side * .05f);
      break;
    case TOOL_LINE:
      ImDrawList_AddLine(draw, P(.24f, .76f), P(.76f, .24f), ink, side * .08f);
      ImDrawList_AddCircleFilled(draw, P(.24f, .76f), side * .08f, 0xff40c8ff, 12);
      ImDrawList_AddCircleFilled(draw, P(.76f, .24f), side * .08f, 0xff40c8ff, 12);
      break;
    case TOOL_CIRCLE:
      ImDrawList_AddCircle(draw, P(.5f, .5f), side * .29f, ink, 32, side * .08f);
      break;
    case TOOL_RECTANGLE:
      ImDrawList_AddRect(draw, P(.22f, .28f), P(.78f, .72f), ink, 0, 0, side * .08f);
      break;
    default:
      // A bucket tipped over, and the paint running out of it.
      ImDrawList_AddQuadFilled(draw, P(.44f, .22f), P(.74f, .52f), P(.50f, .76f), P(.20f, .46f), ink);
      ImDrawList_AddLine(draw, P(.44f, .22f), P(.20f, .46f), 0xff8a8078, side * .05f);
      ImDrawList_AddTriangleFilled(draw, P(.74f, .50f), P(.86f, .70f), P(.74f, .78f), 0xff40c8ff);
      ImDrawList_AddCircleFilled(draw, P(.79f, .76f), side * .07f, 0xff40c8ff, 12);
      break;
  }
#undef P
}

// A square button holding a tool's picture; the chosen one is lit.
static bool tool_button(int which, bool chosen) {
  const float side = 38;
  ImVec2 at;
  igGetCursorScreenPos(&at);
  igPushID_Int(which);
  bool clicked = igInvisibleButton("##tool", (ImVec2){side, side}, 0);
  igPopID();
  bool hot = igIsItemHovered(0);
  ImDrawList* draw = igGetWindowDrawList();
  const ImVec4* colors = igGetStyle()->Colors;
  ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + side, at.y + side},
                           igColorConvertFloat4ToU32(colors[chosen ? ImGuiCol_ButtonActive : hot ? ImGuiCol_ButtonHovered : ImGuiCol_Button]), 6, 0);
  if (chosen) ImDrawList_AddRect(draw, at, (ImVec2){at.x + side, at.y + side}, 0xff40c8ff, 6, 0, 2);
  tool_icon(draw, which, at, side, 0xffffffff);
  return clicked;
}

// A colour to draw in. The food's own colour is shown as a blend of several, as it is no one colour.
static bool color_button(int value, bool chosen) {
  const float side = 26;
  ImVec2 at;
  igGetCursorScreenPos(&at);
  igPushID_Int(100 + value);
  bool clicked = igInvisibleButton("##color", (ImVec2){side, side}, 0);
  igPopID();
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 end = {at.x + side, at.y + side};
  if (value == FOOD_SHAPE_FOOD_COLOR) ImDrawList_AddRectFilledMultiColor(draw, at, end, 0xff5a5aff, 0xff5ae6ff, 0xffff9a5a, 0xff64e65a);
  else ImDrawList_AddRectFilled(draw, at, end, palette_color(value), 4, 0);
  ImDrawList_AddRect(draw, at, end, chosen ? 0xffffffff : 0xff000000, 4, 0, chosen ? 2.5f : 1);
  if (chosen) ImDrawList_AddRect(draw, (ImVec2){at.x - 2, at.y - 2}, (ImVec2){end.x + 2, end.y + 2}, 0xff40c8ff, 5, 0, 1.5f);
  return clicked;
}

#include "food_shape_library_ui.inc"

void food_shape_editor_popup(void) {
  food_shape_library_popup();
  if (requested) {
    requested = false;
    load_saved();
    const food_shape_entry* entry=food_shape_library_find(editing_shape_id);
    if(entry){memcpy(cells,entry->cells,CELLS);snprintf(shape_name,sizeof(shape_name),"%s",entry->name);}else{food_shape_default(cells);snprintf(shape_name,sizeof(shape_name),LocalizeText("TEXT_FOOD_LIBRARY_NEW_NAME"),food_shape_library_count()+1);editing_shape_id=0;}
    undo_count = 0;
    dragging = save_failed = false;
    igOpenPopup_Str("##food_shape", 0);
  }
  ImVec2 middle;
  ImGuiViewport_GetCenter(&middle, igGetMainViewport());
  igSetNextWindowPos(middle, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, (ImVec2){20, 16});
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){10, 10});
  ImVec2 editor_limit={fmaxf(1,igGetMainViewport()->WorkSize.x-16),fmaxf(1,igGetMainViewport()->WorkSize.y-16)};
  igSetNextWindowSizeConstraints((ImVec2){0,0},editor_limit,NULL,NULL);
  if (igBeginPopupModal("##food_shape", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_HorizontalScrollbar)) {
    const float side = N * CELL;
    igTextColored((ImVec4){.6f, .8f, 1, 1}, "%s", LocalizeText("TEXT_FOOD_SHAPE_TITLE"));
    igPushTextWrapPos(side + 150);
    igTextDisabled("%s", LocalizeText("TEXT_FOOD_SHAPE_ABOUT"));
    igPopTextWrapPos();
    igSeparator();

    igSetNextItemWidth(190);igInputTextWithHint("##food_shape_name",LocalizeText("TEXT_FOOD_LIBRARY_NAME"),shape_name,sizeof(shape_name),0,NULL,NULL);igSameLine(0,8);
    igSetNextItemWidth(175);const char* templates[16];int template_count=food_shape_template_count();for(int i=0;i<template_count;i++)templates[i]=LocalizeText(food_shape_template_key(i));igCombo_Str_arr("##food_templates",&shape_template_index,templates,template_count,-1);igSameLine(0,8);
    if(igButton(LocalizeLabel("TEXT_FOOD_USE_TEMPLATE"),(ImVec2){120,0})){remember();food_shape_template(cells,shape_template_index);}
    igSpacing();
    static const char* const names[TOOLS] = {"TEXT_FOOD_TOOL_BRUSH", "TEXT_FOOD_TOOL_ERASER", "TEXT_FOOD_TOOL_LINE",
                                             "TEXT_FOOD_TOOL_CIRCLE", "TEXT_FOOD_TOOL_RECTANGLE", "TEXT_FOOD_TOOL_FILL"};
    static const char* const hints[TOOLS] = {"TEXT_FOOD_TOOL_BRUSH_HINT", "TEXT_FOOD_TOOL_ERASER_HINT", "TEXT_FOOD_TOOL_LINE_HINT",
                                             "TEXT_FOOD_TOOL_CIRCLE_HINT", "TEXT_FOOD_TOOL_RECTANGLE_HINT", "TEXT_FOOD_TOOL_FILL_HINT"};
    for (int i = 0; i < TOOLS; i++) {
      if (i) igSameLine(0, 6);
      if (tool_button(i, tool == i)) { tool = i; dragging = false; }
      if (igIsItemHovered(0)) igSetTooltip("%s\n%s", LocalizeText(names[i]), LocalizeText(hints[i]));
    }
    // The colours, beside the tools: the food's own first.
    igSameLine(0, 22);
    igBeginGroup();
    igDummy((ImVec2){1, 0});
    for (int value = FOOD_SHAPE_FOOD_COLOR; value < FOOD_SHAPE_COLORS; value++) {
      if (value > FOOD_SHAPE_FOOD_COLOR) igSameLine(0, 6);
      if (color_button(value, paint == value)) {
        paint = value;
        // A colour is picked to draw with: the eraser gives way to the brush.
        if (tool == TOOL_ERASER) tool = TOOL_BRUSH;
      }
      if (igIsItemHovered(0) && value == FOOD_SHAPE_FOOD_COLOR) igSetTooltip("%s", LocalizeText("TEXT_FOOD_SHAPE_FOOD_COLOR_HINT"));
    }
    igEndGroup();

    // The drawing, on the left.
    igBeginGroup();
    ImVec2 at;
    igGetCursorScreenPos(&at);
    igInvisibleButton("##food_shape_canvas", (ImVec2){side, side}, 0);
    touch_controls_canvas(false);
    bool hovered = igIsItemHovered(0), active = igIsItemActive();
    ImDrawList* draw = igGetWindowDrawList();
    ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + side, at.y + side}, 0xff14110f, 0, 0);
    // The food's own circle and its centre, to draw against.
    ImDrawList_AddCircle(draw, (ImVec2){at.x + side * .5f, at.y + side * .5f}, side * .5f - 1, 0x30ffffff, 96, 1);
    ImDrawList_AddLine(draw, (ImVec2){at.x + side * .5f - 6, at.y + side * .5f}, (ImVec2){at.x + side * .5f + 6, at.y + side * .5f}, 0x50ffffff, 1);
    ImDrawList_AddLine(draw, (ImVec2){at.x + side * .5f, at.y + side * .5f - 6}, (ImVec2){at.x + side * .5f, at.y + side * .5f + 6}, 0x50ffffff, 1);

    ImVec2 mouse = igGetIO_Nil()->MousePos;
    int x = (int)floorf((mouse.x - at.x) / CELL), y = (int)floorf((mouse.y - at.y) / CELL);
    bool shape_tool = tool == TOOL_LINE || tool == TOOL_CIRCLE || tool == TOOL_RECTANGLE;
    unsigned char ink = tool == TOOL_ERASER ? 0 : (unsigned char)paint;
    if (igIsItemActivated()) {
      if (tool == TOOL_FILL) {
        remember();
        food_shape_fill(cells, x, y, ink);
      } else if (shape_tool) {
        // Near the middle the start is the middle itself: circles around the same centre, lines from it.
        bool central = snap && abs(x - N / 2) <= 5 && abs(y - N / 2) <= 5;
        start_x = central ? N / 2 : x;
        start_y = central ? N / 2 : y;
        dragging = true;
      } else {
        remember();
        food_shape_dot(cells, x, y, thickness, ink);
        last_x = x;
        last_y = y;
      }
    } else if (active && (tool == TOOL_BRUSH || tool == TOOL_ERASER) && (x != last_x || y != last_y)) {
      food_shape_line(cells, last_x, last_y, x, y, thickness, ink);
      last_x = x;
      last_y = y;
    }
    const unsigned char* shown = cells;
    if (dragging && shape_tool) {
      if (active) {
        memcpy(dragged, cells, CELLS);
        shape_to(dragged, x, y);
        shown = dragged;
      } else {
        // Let go: what was shown while dragging is now drawn.
        remember();
        shape_to(cells, x, y);
        dragging = false;
      }
    }
    // What takes the food's colour runs through the colours here, as food does: told apart from white.
    float red, green, blue;
    igColorConvertHSVtoRGB(fmodf((float)igGetTime() * .12f, 1), .55f, 1, &red, &green, &blue);
    draw_cells(draw, shown, at, CELL, igColorConvertFloat4ToU32((ImVec4){red, green, blue, 1}));
    ImDrawList_AddRect(draw, at, (ImVec2){at.x + side, at.y + side}, 0xff5a5048, 0, 0, 1);
    // Where the brush is, and how large.
    if (hovered && !active && tool != TOOL_FILL)
      ImDrawList_AddCircle(draw, (ImVec2){at.x + (x + .5f) * CELL, at.y + (y + .5f) * CELL}, thickness * CELL * .5f, 0xff40c8ff, 24, 1);
    igEndGroup();

    // Beside it: the tool's options, the steps back, and the shape at the sizes it has in a game.
    igSameLine(0, 16);
    igBeginGroup();
    igTextUnformatted(LocalizeText("TEXT_FOOD_SHAPE_THICKNESS"), NULL);
    igSetNextItemWidth(130);
    igSliderInt("##food_shape_thickness", &thickness, 1, 24, "%d", ImGuiSliderFlags_AlwaysClamp);
    igCheckbox(LocalizeLabel("TEXT_FOOD_SHAPE_SNAP"), &snap);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_SHAPE_SNAP_HINT"));
    igSeparator();
    igBeginDisabled(!undo_count);
    if (igButton(LocalizeLabel("TEXT_FOOD_SHAPE_UNDO"), (ImVec2){130, 0}) ||
        (undo_count && igGetIO_Nil()->KeyCtrl && igIsKeyPressed_Bool(ImGuiKey_Z, true)))
      memcpy(cells, undo[--undo_count], CELLS);
    igEndDisabled();
    if (igButton(LocalizeLabel("TEXT_FOOD_SHAPE_CLEAR"), (ImVec2){130, 0})) { remember(); memset(cells, 0, CELLS); }
    if (igButton(LocalizeLabel("TEXT_RESET_DAEE7606"), (ImVec2){130, 0})) { remember(); food_shape_default(cells); }
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_SHAPE_RESET_HINT"));
    // An image's shape in place of the drawing (Undo brings the drawing back).
    {
      static bool import_failed;
      if (igButton(LocalizeLabel("TEXT_FOOD_SHAPE_IMPORT"), (ImVec2){130, 0})) {
        unsigned char imported[CELLS];
        int done = import_image(imported);
        import_failed = done < 0;
        if (done > 0) { remember(); memcpy(cells, imported, CELLS); }
      }
#ifndef __ANDROID__
      if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_FOOD_SHAPE_IMPORT_HINT"));
#endif
      if(imported_image.pixels&&igButton(LocalizeLabel("TEXT_FOOD_EDIT_IMAGE"),(ImVec2){130,0}))image_edit_requested=true;
      if (import_failed) igTextColored((ImVec4){1, .45f, .4f, 1}, "%s", LocalizeText("TEXT_FOOD_SHAPE_IMPORT_NONE"));
    }
    igSeparator();
    igTextUnformatted(LocalizeText("TEXT_FOOD_SHAPE_PREVIEW"), NULL);
    {
      ImVec2 box;
      igGetCursorScreenPos(&box);
      igDummy((ImVec2){130, 72});
      ImDrawList_AddRectFilled(draw, box, (ImVec2){box.x + 130, box.y + 72}, 0xff14110f, 4, 0);
      draw_cells(draw, cells, (ImVec2){box.x + 8, box.y + 4}, 64.0f / N, 0xff6ad0ff);
      draw_cells(draw, cells, (ImVec2){box.x + 78, box.y + 12}, 32.0f / N, 0xff80ff9a);
      draw_cells(draw, cells, (ImVec2){box.x + 112, box.y + 44}, 16.0f / N, 0xffff9a80);
    }
    igEndGroup();

    igSeparator();
    if (save_failed) igTextColored((ImVec4){1, .45f, .4f, 1}, "%s", LocalizeText("TEXT_FOOD_SHAPE_SAVE_FAILED"));
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.16f, .5f, .28f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.2f, .62f, .34f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.13f, .42f, .24f, 1});
    igBeginDisabled(strspn(shape_name," \t")==strlen(shape_name));
    bool save = igButton(LocalizeLabel("TEXT_SAVE_1509F561"), (ImVec2){110, 0});igEndDisabled();
    igPopStyleColor(3);
    if (save) {
      uint32_t saved_id=food_shape_library_store(editing_shape_id,shape_name,cells);save_failed=!saved_id;
      if (!save_failed) {
        // Read back, so that what is shown beside the setting is what the game draws.
        editing_shape_id=saved_id;saved_loaded=false;load_saved();library_requested=true;
        igCloseCurrentPopup();
      }
    }
    igSameLine(0, -1);
    igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.5f, .2f, .2f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.62f, .25f, .25f, 1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonActive, (ImVec4){.42f, .17f, .17f, 1});
    bool cancel = igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){110, 0});
    igPopStyleColor(3);
    if (cancel || (!active && !igIsPopupOpen_Str(LocalizeLabel("TEXT_FOOD_IMAGE_EDITOR_TITLE"),0) && igIsKeyPressed_Bool(ImGuiKey_Escape, false))) {library_requested=true;igCloseCurrentPopup();}
    food_image_editor_popup();
    igEndPopup();
  }
  igPopStyleVar(2);
}
