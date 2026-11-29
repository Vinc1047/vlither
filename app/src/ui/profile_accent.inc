// A verified player's profile accent (the backend's profile_banner.go): two colours, each starting at a place of
// the profile chosen by the player, fading from the first to the second along the line between those places. It
// is the background the profile is shown on, faint enough to read on; the banner stays above it.
typedef struct accent_stop { float color[3], x, y; } accent_stop; // x, y: 0 to 1 of the width and height
// "#rrggbb x y;#rrggbb x y" (x, y in hundredths) as two stops; false when it is none or not that.
static bool accent_parse(const char* text, accent_stop out[2]) {
  const char* at = text;
  for (int k = 0; k < 2; k++) {
    unsigned color; int x, y;
    if (!at || sscanf(at, " #%6x %d %d", &color, &x, &y) != 3) return false;
    out[k] = (accent_stop){{(color >> 16 & 255) / 255.f, (color >> 8 & 255) / 255.f, (color & 255) / 255.f}, x / 100.f, y / 100.f};
    at = strchr(at, ';'); if (at) at++;
  }
  return true;
}
// The colour at a point of a w x h area (px, py: 0 to 1): where the point falls on the line from the first stop
// to the second, before the first all of the first colour, past the second all of the second.
static ImU32 accent_at(const accent_stop s[2], float w, float h, float px, float py, float alpha) {
  float dx = (s[1].x - s[0].x) * w, dy = (s[1].y - s[0].y) * h, length = dx * dx + dy * dy;
  float t = length > 0 ? ((px - s[0].x) * w * dx + (py - s[0].y) * h * dy) / length : 0;
  t = fminf(1, fmaxf(0, t));
  return igColorConvertFloat4ToU32((ImVec4){s[0].color[0] + (s[1].color[0] - s[0].color[0]) * t, s[0].color[1] + (s[1].color[1] - s[0].color[1]) * t, s[0].color[2] + (s[1].color[2] - s[0].color[2]) * t, alpha});
}
// Fills min..max with the accent: an 8 x 8 grid of cells, each shaded from its corners, so the fade bends where
// it reaches either colour as the true gradient does.
static void accent_fill(ImDrawList* draw, const accent_stop s[2], ImVec2 min, ImVec2 max, float alpha, float rounding) {
  float w = max.x - min.x, h = max.y - min.y; if (w <= 0 || h <= 0) return;
  ImDrawList_PushClipRect(draw, min, max, true);
  (void)rounding;
  for (int j = 0; j < 8; j++)
    for (int i = 0; i < 8; i++) {
      float x0 = i / 8.f, x1 = (i + 1) / 8.f, y0 = j / 8.f, y1 = (j + 1) / 8.f;
      ImDrawList_AddRectFilledMultiColor(draw, (ImVec2){min.x + w * x0, min.y + h * y0}, (ImVec2){min.x + w * x1, min.y + h * y1},
        accent_at(s, w, h, x0, y0, alpha), accent_at(s, w, h, x1, y0, alpha), accent_at(s, w, h, x1, y1, alpha), accent_at(s, w, h, x0, y1, alpha));
    }
  ImDrawList_PopClipRect(draw);
}
// The accent behind a profile window's content (called first thing in it): the whole window under its title bar.
static void profile_accent_background(const social_profile* p) {
  accent_stop s[2]; if (!p->accent[0] || !accent_parse(p->accent, s)) return;
  ImGuiWindow* window = igGetCurrentWindow(); float top = window->Pos.y + igGetFrameHeight();
  accent_fill(igGetWindowDrawList(), s, (ImVec2){window->Pos.x, top}, (ImVec2){window->Pos.x + window->Size.x, window->Pos.y + window->Size.y}, .12f, 0);
}
// My Profile > Settings > Appearance: the accent's two colours, and where each starts, dragged on the preview.
static void profile_accent_settings(const social_snapshot* d, const social_profile* p) {
  static accent_stop edit[2]; static char loaded[40] = "-"; static int dragging = -1;
  if (strcmp(loaded, p->accent)) {
    snprintf(loaded, sizeof(loaded), "%s", p->accent);
    if (!accent_parse(p->accent, edit)) { edit[0] = (accent_stop){{.2f, .8f, .4f}, 0, 0}; edit[1] = (accent_stop){{1, 1, 1}, 1, 1}; }
  }
  igDummy((ImVec2){0, 4}); igSeparator(); igDummy((ImVec2){0, 4});
  igAlignTextToFramePadding(); igTextUnformatted(LocalizeText("TEXT_PROFILE_ACCENT"), NULL);
  if (!self_verified(d)) { igTextDisabled("%s", LocalizeText("TEXT_PROFILE_ACCENT_VERIFIED_ONLY")); return; }
  igPushTextWrapPos(0); igTextDisabled("%s", LocalizeText("TEXT_PROFILE_ACCENT_HINT")); igPopTextWrapPos();
  // The preview, as the profile will look: upright like a profile window, in the middle; the two numbered
  // handles are where each colour starts.
  ImVec2 room, at; igGetContentRegionAvail(&room);
  ImVec2 size = {fminf(room.x, igGetFontSize() * 12), 0}; size.y = size.x * 1.6f;
  igSetCursorPosX(igGetCursorPosX() + (room.x - size.x) * .5f); igGetCursorScreenPos(&at);
  igInvisibleButton("##accent_preview", size, 0);
  ImDrawList* draw = igGetWindowDrawList(); ImVec2 mouse = igGetIO_Nil()->MousePos;
  if (igIsItemActivated()) { float best = 1e9f; for (int k = 0; k < 2; k++) { float dx = mouse.x - (at.x + edit[k].x * size.x), dy = mouse.y - (at.y + edit[k].y * size.y), dist = dx * dx + dy * dy; if (dist < best) { best = dist; dragging = k; } } }
  if (igIsItemActive() && dragging >= 0) { edit[dragging].x = fminf(1, fmaxf(0, (mouse.x - at.x) / size.x)); edit[dragging].y = fminf(1, fmaxf(0, (mouse.y - at.y) / size.y)); }
  if (!igIsItemActive()) dragging = -1;
  if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_ResizeAll);
  ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + size.x, at.y + size.y}, 0xff1f1a17, 6, 0);
  accent_fill(draw, edit, at, (ImVec2){at.x + size.x, at.y + size.y}, .3f, 6);
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + size.x, at.y + size.y}, 0x60ffffff, 6, 0, 1);
  for (int k = 0; k < 2; k++) {
    ImVec2 c = {at.x + edit[k].x * size.x, at.y + edit[k].y * size.y}; char number[2] = {(char)('1' + k), 0}; ImVec2 text; igCalcTextSize(&text, number, NULL, false, -1);
    ImDrawList_AddCircleFilled(draw, c, 11, igColorConvertFloat4ToU32((ImVec4){edit[k].color[0], edit[k].color[1], edit[k].color[2], 1}), 20);
    ImDrawList_AddCircle(draw, c, 11, 0xffffffff, 20, 2); ImDrawList_AddCircle(draw, c, 13, 0x90000000, 20, 1.5f);
    float light = edit[k].color[0] * .3f + edit[k].color[1] * .59f + edit[k].color[2] * .11f;
    ImDrawList_AddText_Vec2(draw, (ImVec2){c.x - text.x * .5f, c.y - text.y * .5f}, light > .6f ? 0xff000000 : 0xffffffff, number, NULL);
  }
  // The two colours, then Save and Remove, each row centred.
  igSpacing();
  {const char* first = LocalizeText("TEXT_PROFILE_ACCENT_FIRST"), *second = LocalizeText("TEXT_PROFILE_ACCENT_SECOND"); ImVec2 a, b; igCalcTextSize(&a, first, NULL, false, -1); igCalcTextSize(&b, second, NULL, false, -1);
   float swatch = igGetFrameHeight(), gap = igGetStyle()->ItemInnerSpacing.x, between = igGetStyle()->ItemSpacing.x * 4;
   center_row(swatch * 2 + gap * 2 + a.x + b.x + between);
   igColorEdit3("##accent_first", edit[0].color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel); igSameLine(0, gap); igAlignTextToFramePadding(); igTextUnformatted(first, NULL);
   igSameLine(0, between); igColorEdit3("##accent_second", edit[1].color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel); igSameLine(0, gap); igTextUnformatted(second, NULL);}
  igSpacing();
  {bool has = p->accent[0] != 0; float width = action_width(LocalizeText("TEXT_SAVE_1509F561")) + (has ? action_width(LocalizeText("TEXT_PROFILE_ACCENT_REMOVE")) + igGetStyle()->ItemSpacing.x : 0);
   center_row(width);
   if (colored_action(LocalizeLabel("TEXT_SAVE_1509F561"), true)) {
     char code[48]; snprintf(code, sizeof(code), "#%02x%02x%02x %d %d;#%02x%02x%02x %d %d",
       (int)roundf(edit[0].color[0] * 255), (int)roundf(edit[0].color[1] * 255), (int)roundf(edit[0].color[2] * 255), (int)roundf(edit[0].x * 100), (int)roundf(edit[0].y * 100),
       (int)roundf(edit[1].color[0] * 255), (int)roundf(edit[1].color[1] * 255), (int)roundf(edit[1].color[2] * 255), (int)roundf(edit[1].x * 100), (int)roundf(edit[1].y * 100));
     run((social_command){.action = SOCIAL_SET_PROFILE_ACCENT, .code = code});
   }
   if (has) { igSameLine(0, -1); if (colored_action(LocalizeLabel("TEXT_PROFILE_ACCENT_REMOVE"), false)) run((social_command){.action = SOCIAL_SET_PROFILE_ACCENT, .code = ""}); }}
}
