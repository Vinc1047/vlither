/*
 * File:   app/src/ui/banner_editor.inc
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-01]
 *
 * Notes:
 *  - banner cutting tool; an SVIP profile banner is encoded at 2K (1920 x 480)
 */
// Clan banners (the backend's banners.go): 512 x 128, so 4:1. A picture the player picks (PNG or JPEG, up to 2048
// on either side) opens the banner editor: the banner as it will look, dragged to move the picture and zoomed
// (from the whole picture inside the banner up to four times the size that just covers it), over the picture
// with the part used outlined. What is outside the picture stays see-through. The banner is sent as a 512 x 128
// PNG. A banner can also be one colour, fading from a deeper shade at the top to a lighter one at the bottom.
#define BANNER_EDIT_MAX 2048
#define BANNER_OVERVIEW_W 512
#define BANNER_OVERVIEW_H 256
static struct {
  bool requested;
  unsigned char* image; int w, h; // the picture, RGBA
  float zoom;                      // 1: the picture just covers the banner
  float cx, cy;                    // the middle of the part used, in the picture's pixels
  social_id team;                  // the clan it is for; 0: the clan being created (clan_banner_upload)
  bool profile;                    // for the player's own profile banner (VIP) instead of a clan's
  char* gif;                       // a profile banner's GIF, as base64: sent whole with the cut, cut by the server
  uint32_t preview[SOCIAL_BANNER_W * SOCIAL_BANNER_H], overview[BANNER_OVERVIEW_W * BANNER_OVERVIEW_H];
  int overview_w, overview_h;
  double changed;                  // when the cut last changed: a coarse preview is drawn while it moves
  float drawn_zoom, drawn_cx, drawn_cy;
} banner_edit;

// The picture's pixels per banner pixel at zoom 1 (just covering), and the smallest zoom (all of it inside).
static float banner_cover(void) { return fminf((float)banner_edit.w / SOCIAL_BANNER_W, (float)banner_edit.h / SOCIAL_BANNER_H); }
static float banner_zoom_min(void) { float cover = banner_cover(), contain = fmaxf((float)banner_edit.w / SOCIAL_BANNER_W, (float)banner_edit.h / SOCIAL_BANNER_H); return cover / contain; }
// The pixel of the picture a point of the banner shows (u, v in banner pixels); see-through outside it.
static uint32_t banner_sample(float u, float v) {
  float step = banner_cover() / banner_edit.zoom;
  int x = (int)floorf(banner_edit.cx + (u - SOCIAL_BANNER_W * .5f) * step), y = (int)floorf(banner_edit.cy + (v - SOCIAL_BANNER_H * .5f) * step);
  if (x < 0 || y < 0 || x >= banner_edit.w || y >= banner_edit.h) return 0;
  uint32_t pixel; memcpy(&pixel, banner_edit.image + 4 * ((size_t)y * banner_edit.w + x), 4); return pixel;
}
// The banner at 512 x 128, each pixel the average of 3 x 3 samples of the picture.
// The cut at w x h (SOCIAL_BANNER_W x SOCIAL_BANNER_H, or 2K for an SVIP profile banner), 3 x 3 samples a pixel.
static void banner_render_sized(uint32_t* out, int w, int h) {
  float scale = (float)SOCIAL_BANNER_W / w;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      unsigned sum[4] = {0};
      for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) { uint32_t p = banner_sample((x + (i + .5f) / 3) * scale, (y + (j + .5f) / 3) * scale); for (int c = 0; c < 4; c++) sum[c] += p >> (8 * c) & 255; }
      uint32_t p = 0; for (int c = 0; c < 4; c++) p |= ((sum[c] + 4) / 9) << (8 * c);
      out[y * w + x] = p;
    }
}
static void banner_render(uint32_t* out) { banner_render_sized(out, SOCIAL_BANNER_W, SOCIAL_BANNER_H); }
// Keeps the middle of the cut on the picture.
static void banner_clamp(void) {
  banner_edit.zoom = fminf(4, fmaxf(banner_zoom_min(), banner_edit.zoom));
  banner_edit.cx = fminf((float)banner_edit.w, fmaxf(0, banner_edit.cx)); banner_edit.cy = fminf((float)banner_edit.h, fmaxf(0, banner_edit.cy));
}
static void banner_edit_close(void) { stbi_image_free(banner_edit.image); banner_edit.image = NULL; free(banner_edit.gif); banner_edit.gif = NULL; }
// Opens the editor with a picture the player chooses, for that clan (0: the one being created), or with profile
// set for the player's profile banner, which may also be a GIF (its first frame is what the editor shows).
static void banner_edit_choose_for(social_id team, bool profile) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  wchar_t path[1024] = {0}, filter[256] = {0}; LocalizeNativeText(profile ? "TEXT_IMAGE_FILE_TYPE_GIF" : "TEXT_IMAGE_FILE_TYPE", filter, 200); size_t index = wcslen(filter) + 1; wcscpy(filter + index, profile ? L"*.png;*.jpg;*.jpeg;*.gif" : L"*.png;*.jpg;*.jpeg");
  OPENFILENAMEW dlg = {0}; dlg.lStructSize = sizeof(dlg); dlg.lpstrFile = path; dlg.nMaxFile = 1024; dlg.lpstrFilter = filter; dlg.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
  if (!native_open_file(&dlg)) return;
  FILE* f = _wfopen(path, L"rb"); if (!f) return;
  fseek(f, 0, SEEK_END); long size = ftell(f); rewind(f);
  // A 2048 x 2048 picture fits in far less, even as a PNG.
  if (size <= 0 || size > (service.cache.upload_limits[profile?3:1]>0?service.cache.upload_limits[profile?3:1]:1048576)) { fclose(f); show_toast(LocalizeText("TEXT_BANNER_TOO_BIG"), true); return; }
  unsigned char* raw = malloc((size_t)size); bool read = raw && fread(raw, 1, (size_t)size, f) == (size_t)size; fclose(f);
  int w = 0, h = 0, c = 0;
  if (!read || !stbi_info_from_memory(raw, (int)size, &w, &h, &c)) { free(raw); show_toast(LocalizeText("TEXT_BANNER_UNREADABLE"), true); return; }
  if (w < 1 || h < 1 || w > BANNER_EDIT_MAX || h > BANNER_EDIT_MAX) { free(raw); show_toast(LocalizeText("TEXT_BANNER_TOO_BIG"), true); return; }
  bool is_gif = size >= 6 && !memcmp(raw, "GIF8", 4);
  // A moving banner is a VIP member's.
  if (is_gif && profile) { const social_snapshot* d = social_service_get(&service); const social_profile* self = social_get_profile(d, d->self_id); if (!self || !self->vip) { free(raw); show_toast(LocalizeText("TEXT_PROFILE_BANNER_GIF_VIP"), true); return; } }
  if (is_gif && (!profile || size > (service.cache.upload_limits[3]>0?service.cache.upload_limits[3]:1048576))) { free(raw); show_toast(LocalizeText(profile ? "TEXT_BANNER_GIF_TOO_BIG" : "TEXT_BANNER_TOO_BIG"), true); return; }
  char* gif = NULL;
  if (is_gif && (gif = malloc(4 * ((size_t)size + 2) / 3 + 1))) mg_base64_encode(raw, (size_t)size, gif, 4 * ((size_t)size + 2) / 3 + 1);
  unsigned char* image = stbi_load_from_memory(raw, (int)size, &w, &h, &c, 4); free(raw);
  if (!image || is_gif && !gif) { stbi_image_free(image); free(gif); show_toast(LocalizeText("TEXT_BANNER_UNREADABLE"), true); return; }
  banner_edit_close();
  banner_edit.image = image; banner_edit.w = w; banner_edit.h = h; banner_edit.team = team; banner_edit.profile = profile; banner_edit.gif = gif;
  banner_edit.zoom = 1; banner_edit.cx = w * .5f; banner_edit.cy = h * .5f; banner_edit.drawn_zoom = -1;
  // The picture small enough for the overview, at most 512 x 256.
  float scale = fminf(1, fminf((float)BANNER_OVERVIEW_W / w, (float)BANNER_OVERVIEW_H / h));
  banner_edit.overview_w = (int)fmaxf(1, roundf(w * scale)); banner_edit.overview_h = (int)fmaxf(1, roundf(h * scale));
  for (int y = 0; y < banner_edit.overview_h; y++)
    for (int x = 0; x < banner_edit.overview_w; x++) memcpy(&banner_edit.overview[y * banner_edit.overview_w + x], image + 4 * ((size_t)(y * h / banner_edit.overview_h) * w + x * w / banner_edit.overview_w), 4);
  banner_edit.requested = true;
#else
  (void)team; (void)profile; show_toast(LocalizeText("TEXT_IMAGE_PICKER_IS_CURRENTLY_AVAILABLE_IN_THE_WINDOWS_BUI_F933F8BE"), true);
#endif
}
static void banner_edit_choose(social_id team) { banner_edit_choose_for(team, false); }
static void banner_png_append(void* context, void* data, int size) {
  struct { unsigned char* bytes; size_t length, room; bool failed; }* out = context;
  if (out->failed || size <= 0) return;
  if (out->length + (size_t)size > out->room) { size_t room = (out->length + size) * 2; unsigned char* more = realloc(out->bytes, room); if (!more) { out->failed = true; return; } out->bytes = more; out->room = room; }
  memcpy(out->bytes + out->length, data, (size_t)size); out->length += (size_t)size;
}
// The banner as the base64 of a 512 x 128 PNG, NULL when it could not be made.
static char* banner_encode(void) {
  // An SVIP's profile banner goes at 2K (1920 x 480, backend banners.go); a smaller picture at its own width.
  int w = SOCIAL_BANNER_W, h = SOCIAL_BANNER_H;
  if (banner_edit.profile && ui_social_vip_level() >= 4) {
    int wide = (int)(SOCIAL_BANNER_W * banner_cover() / banner_edit.zoom);
    w = wide > 1920 ? 1920 : wide < SOCIAL_BANNER_W ? SOCIAL_BANNER_W : wide; h = w / 4;
  }
  uint32_t* pixels = malloc(sizeof(uint32_t) * w * h); if (!pixels) return NULL;
  banner_render_sized(pixels, w, h);
  struct { unsigned char* bytes; size_t length, room; bool failed; } out = {0};
  bool written = stbi_write_png_to_func(banner_png_append, &out, w, h, 4, pixels, w * 4) && !out.failed;
  free(pixels);
  char* encoded = written ? malloc(4 * (out.length + 2) / 3 + 1) : NULL;
  if (encoded) mg_base64_encode(out.bytes, out.length, encoded, 4 * (out.length + 2) / 3 + 1);
  free(out.bytes); return encoded;
}
// The editor's window, every frame.
static void banner_editor_popup(void) {
  if (banner_edit.requested) { banner_edit.requested = false; igOpenPopup_Str("##banner_editor", 0); }
  ImGuiViewport* view = igGetMainViewport();
  igSetNextWindowPos((ImVec2){view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  igSetNextWindowSize((ImVec2){fminf(720, view->WorkSize.x - 40), 0}, ImGuiCond_Always);
  if (!igBeginPopupModal("##banner_editor", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize)) { if (banner_edit.image && !igIsPopupOpen_Str("##banner_editor", 0)) banner_edit_close(); return; }
  if (!banner_edit.image) { igCloseCurrentPopup(); igEndPopup(); return; }
  ImVec4 muted = {.65f, .7f, .75f, 1};
  centered_heading(LocalizeText("TEXT_BANNER_EDITOR"), (ImVec4){.79f, .64f, 1, 1});
  igPushTextWrapPos(0); igTextColored(muted, "%s", LocalizeText("TEXT_BANNER_EDITOR_HINT")); igPopTextWrapPos();
  // The banner as it will look: dragged to move the picture, the mouse wheel zooms.
  ImVec2 room, at; igGetContentRegionAvail(&room); igGetCursorScreenPos(&at);
  ImVec2 size = {room.x, room.x / 4};
  igInvisibleButton("##banner_preview", size, 0);
  float per_pixel = SOCIAL_BANNER_W / size.x; // banner pixels per screen pixel
  if (igIsItemActive() && igIsMouseDragging(0, 0)) { ImGuiIO* io = igGetIO_Nil(); float step = banner_cover() / banner_edit.zoom * per_pixel; banner_edit.cx -= io->MouseDelta.x * step; banner_edit.cy -= io->MouseDelta.y * step; banner_clamp(); }
  if (igIsItemHovered(0)) { igSetMouseCursor(ImGuiMouseCursor_ResizeAll); float wheel = igGetIO_Nil()->MouseWheel; if (wheel != 0) { banner_edit.zoom *= powf(1.1f, wheel); banner_clamp(); } }
  ImDrawList* draw = igGetWindowDrawList();
  // A checkerboard under it shows what stays see-through.
  for (float y = 0; y < size.y; y += 12) for (float x = 0; x < size.x; x += 12) ImDrawList_AddRectFilled(draw, (ImVec2){at.x + x, at.y + y}, (ImVec2){at.x + fminf(x + 12, size.x), at.y + fminf(y + 12, size.y)}, ((int)(x / 12) + (int)(y / 12)) % 2 ? 0xff3a3a3a : 0xff2a2a2a, 0, 0);
  bool moved = banner_edit.zoom != banner_edit.drawn_zoom || banner_edit.cx != banner_edit.drawn_cx || banner_edit.cy != banner_edit.drawn_cy;
  if (moved) { banner_edit.drawn_zoom = banner_edit.zoom; banner_edit.drawn_cx = banner_edit.cx; banner_edit.drawn_cy = banner_edit.cy; banner_edit.changed = igGetTime(); }
  // While it moves, a coarse preview (128 x 32 squares); once it rests, the banner itself.
  if (igGetTime() - banner_edit.changed < .25) {
    float cell = size.x / 128;
    for (int y = 0; y < 32; y++) for (int x = 0; x < 128; x++) { uint32_t p = banner_sample(x * 4 + 2, y * 4 + 2); if (p >> 24) ImDrawList_AddRectFilled(draw, (ImVec2){at.x + x * cell, at.y + y * cell}, (ImVec2){at.x + (x + 1) * cell + .5f, at.y + (y + 1) * cell + .5f}, p, 0, 0); }
  } else {
    static float rendered_zoom = -1, rendered_cx, rendered_cy; static const unsigned char* rendered_image;
    if (rendered_zoom != banner_edit.zoom || rendered_cx != banner_edit.cx || rendered_cy != banner_edit.cy || rendered_image != banner_edit.image) { banner_render(banner_edit.preview); rendered_zoom = banner_edit.zoom; rendered_cx = banner_edit.cx; rendered_cy = banner_edit.cy; rendered_image = banner_edit.image; }
    draw_picture(banner_edit.preview, SOCIAL_BANNER_W, SOCIAL_BANNER_H, at, size);
  }
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + size.x, at.y + size.y}, 0xffc8a3ff, 4, 0, 2);
  // The zoom, and the two usual cuts.
  igSpacing();
  {float shown = banner_edit.zoom * 100; igAlignTextToFramePadding(); igTextUnformatted(LocalizeText("TEXT_BANNER_ZOOM"), NULL); igSameLine(0, -1);
   float buttons = action_width(LocalizeText("TEXT_BANNER_FILL")) + action_width(LocalizeText("TEXT_BANNER_FIT")) + igGetStyle()->ItemSpacing.x * 2;
   ImVec2 left; igGetContentRegionAvail(&left); igSetNextItemWidth(fmaxf(120, left.x - buttons));
   if (igSliderFloat("##banner_zoom", &shown, banner_zoom_min() * 100, 400, "%.0f%%", ImGuiSliderFlags_Logarithmic)) { banner_edit.zoom = shown / 100; banner_clamp(); }
   igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_BANNER_FILL"), (ImVec2){0, 0})) { banner_edit.zoom = 1; banner_edit.cx = banner_edit.w * .5f; banner_edit.cy = banner_edit.h * .5f; }
   igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_BANNER_FIT"), (ImVec2){0, 0})) { banner_edit.zoom = banner_zoom_min(); banner_edit.cx = banner_edit.w * .5f; banner_edit.cy = banner_edit.h * .5f; }}
  // The whole picture, the part used outlined; clicking or dragging on it moves that part there.
  igSpacing();
  {igGetContentRegionAvail(&room); float scale = fminf(room.x / banner_edit.overview_w, 220.0f / banner_edit.overview_h);
   ImVec2 shown = {banner_edit.overview_w * scale, banner_edit.overview_h * scale}; igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - shown.x) * .5f)); igGetCursorScreenPos(&at);
   igInvisibleButton("##banner_overview", shown, 0);
   if (igIsItemActive()) { ImVec2 mouse = igGetIO_Nil()->MousePos; banner_edit.cx = (mouse.x - at.x) / shown.x * banner_edit.w; banner_edit.cy = (mouse.y - at.y) / shown.y * banner_edit.h; banner_clamp(); }
   if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
   draw_picture(banner_edit.overview, banner_edit.overview_w, banner_edit.overview_h, at, shown);
   float to_screen = shown.x / banner_edit.w, half_w = SOCIAL_BANNER_W * .5f * banner_cover() / banner_edit.zoom, half_h = SOCIAL_BANNER_H * .5f * banner_cover() / banner_edit.zoom;
   ImVec2 low = {at.x + (banner_edit.cx - half_w) * to_screen, at.y + (banner_edit.cy - half_h) * to_screen}, high = {at.x + (banner_edit.cx + half_w) * to_screen, at.y + (banner_edit.cy + half_h) * to_screen};
   ImDrawList_PushClipRect(draw, at, (ImVec2){at.x + shown.x, at.y + shown.y}, true);
   ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + shown.x, low.y}, 0x90000000, 0, 0); ImDrawList_AddRectFilled(draw, (ImVec2){at.x, high.y}, (ImVec2){at.x + shown.x, at.y + shown.y}, 0x90000000, 0, 0);
   ImDrawList_AddRectFilled(draw, (ImVec2){at.x, low.y}, (ImVec2){low.x, high.y}, 0x90000000, 0, 0); ImDrawList_AddRectFilled(draw, (ImVec2){high.x, low.y}, (ImVec2){at.x + shown.x, high.y}, 0x90000000, 0, 0);
   ImDrawList_PopClipRect(draw);
   ImDrawList_AddRect(draw, low, high, 0xffc8a3ff, 0, 0, 2);
   char dimensions[48]; snprintf(dimensions, sizeof(dimensions), "%d x %d", banner_edit.w, banner_edit.h); centered_heading(dimensions, muted);}
  igSeparator();
  // Save, another picture, Cancel.
  {const char* save = LocalizeText("TEXT_BANNER_SAVE"), *other = LocalizeText("TEXT_BANNER_OTHER_PICTURE"), *cancel = LocalizeText("TEXT_CANCEL_19766ED6");
   float width = action_width(save) + action_width(other) + action_width(cancel) + igGetStyle()->ItemSpacing.x * 2; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
   if (colored_action(LocalizeLabel("TEXT_BANNER_SAVE"), true)) {
     // A GIF goes whole, with the cut ("zoom,cx,cy") for the server to apply to every frame.
     if (banner_edit.gif) { char cut[96]; snprintf(cut, sizeof(cut), "%.3f,%.3f,%.3f", banner_edit.zoom, banner_edit.cx, banner_edit.cy); run((social_command){.action = SOCIAL_SET_PROFILE_BANNER, .value = 1, .asset = banner_edit.gif, .code = cut}); banner_edit_close(); igCloseCurrentPopup(); igEndPopup(); return; }
     char* encoded = banner_encode();
     if (!encoded) show_toast(LocalizeText("TEXT_BANNER_UNREADABLE"), true);
     else if (banner_edit.profile) { run((social_command){.action = SOCIAL_SET_PROFILE_BANNER, .value = 1, .asset = encoded}); free(encoded); }
     else if (banner_edit.team) { run((social_command){.action = SOCIAL_SET_TEAM_IMAGE, .team_id = banner_edit.team, .value = 1, .asset = encoded}); free(encoded); }
     else { free(clan_banner_upload); clan_banner_upload = encoded; }
     banner_edit_close(); igCloseCurrentPopup();
   }
   igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_BANNER_OTHER_PICTURE"), (ImVec2){0, 0})) { social_id team = banner_edit.team; banner_edit_choose_for(team, banner_edit.profile); banner_edit.requested = false; }
   igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) { banner_edit_close(); igCloseCurrentPopup(); }}
  igEndPopup();
}
// The colour of a banner of one colour, as the server makes it: deeper at the top, halfway to white at the bottom.
static ImU32 banner_shade(const float color[3], bool top) {
  float c[3]; for (int k = 0; k < 3; k++) c[k] = top ? color[k] * .82f : color[k] + (1 - color[k]) * .5f;
  return igColorConvertFloat4ToU32((ImVec4){c[0], c[1], c[2], 1});
}
// The banner's colour as the swatch in its corner shows it: the one chosen, else the average of the clan picture.
static void banner_color_of(const char* banner_color, const uint32_t* picture, float out[3]) {
  unsigned value = 0;
  if (banner_color[0] == '#' && sscanf(banner_color + 1, "%6x", &value) == 1) { out[0] = (value >> 16 & 255) / 255.f; out[1] = (value >> 8 & 255) / 255.f; out[2] = (value & 255) / 255.f; return; }
  double sum[3] = {0}, weight = 0;
  if (picture)
    for (int i = 0; i < 4096; i++) { uint32_t p = picture[i]; double a = (p >> 24 & 255) / 255.0; for (int c = 0; c < 3; c++) sum[c] += (p >> (8 * c) & 255) * a; weight += a; }
  if (weight > 0) for (int c = 0; c < 3; c++) out[c] = (float)(sum[c] / weight / 255);
  else { out[0] = .88f; out[1] = .25f; out[2] = .56f; }
}
// A small red bin at pos (side x side) that takes away the clan's banner (what 3) or picture (4), asked once more.
// action: SOCIAL_SET_TEAM_IMAGE for a clan (team), SOCIAL_SET_PROFILE_BANNER for the player's profile banner.
static void image_bin(social_action action, social_id team, int what, ImVec2 pos, float side) {
  ImVec2 after; igGetCursorScreenPos(&after); igSetCursorScreenPos(pos);
  igPushID_Int(what);
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.32f, .08f, .08f, .9f}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.55f, .15f, .15f, 1}); igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, .45f, .45f, 1});
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding, (ImVec2){0, 0});
  if (icon_button("##clan_image_bin", 0xe9ac, side)) igOpenPopup_Str("##clan_image_bin_confirm", 0);
  igPopStyleVar(1); igPopStyleColor(3);
  const char* confirm = what == 4 ? "TEXT_CLAN_PICTURE_REMOVE_CONFIRM" : action == SOCIAL_SET_PROFILE_BANNER ? "TEXT_PROFILE_BANNER_REMOVE_CONFIRM" : "TEXT_BANNER_REMOVE_CONFIRM";
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText(what == 3 ? "TEXT_BANNER_REMOVE" : "TEXT_CLAN_PICTURE_REMOVE"));
  if (igBeginPopup("##clan_image_bin_confirm", 0)) {
    igTextUnformatted(LocalizeText(confirm), NULL);
    center_row(action_width(LocalizeText("TEXT_DELETE_E2D0A549")) + action_width(LocalizeText("TEXT_CANCEL_19766ED6")) + igGetStyle()->ItemSpacing.x);
    if (colored_action(LocalizeLabel("TEXT_DELETE_E2D0A549"), false)) { run((social_command){.action = action, .team_id = team, .value = what}); igCloseCurrentPopup(); }
    igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  igPopID();
  igSetCursorScreenPos(after);
}
static void clan_image_bin(const social_team* team, int what, ImVec2 pos, float side) { image_bin(SOCIAL_SET_TEAM_IMAGE, team->id, what, pos, side); }
// The colour swatch in a banner's top right corner (origin, width: the banner's): the banner's colour, and whether
// it is shown instead of the picture. Neither the colour nor the picture is lost by switching between them. Right
// of it, when there is a banner, the bin that takes it away. action, team: whose banner (image_bin); picture: the
// 64 x 64 picture whose average colour the swatch shows while no colour was chosen (NULL: none).
static void banner_corner_controls(social_action action, social_id team, const char* banner_color, bool banner_use_color, bool has_banner, const uint32_t* picture, ImVec2 origin, float width) {
  static float color[3]; static bool use_color;
  ImVec2 after; igGetCursorScreenPos(&after); float side = igGetFrameHeight() * .85f;
  if (has_banner) image_bin(action, team, 3, (ImVec2){origin.x + width - side - 6, origin.y + 6}, side);
  igSetCursorScreenPos((ImVec2){origin.x + width - side * (has_banner ? 2 : 1) - (has_banner ? 10 : 6), origin.y + 6});
  igPushID_Int((int)team + (action == SOCIAL_SET_PROFILE_BANNER ? 0x40000000 : 0));
  float shown[3]; banner_color_of(banner_color, picture, shown);
  if (igColorButton("##banner_color", (ImVec4){shown[0], shown[1], shown[2], 1}, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, (ImVec2){side, side})) {
    memcpy(color, shown, sizeof(color)); use_color = banner_use_color || !banner_color[0]; igOpenPopup_Str("##banner_color_popup", 0);
  }
  {ImVec2 low, high; igGetItemRectMin(&low); igGetItemRectMax(&high); ImDrawList_AddRect(igGetWindowDrawList(), low, high, 0xffffffff, 3, 0, 1.5f);}
  if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BANNER_COLOR_TOOLTIP"));
  if (igBeginPopup("##banner_color_popup", 0)) {
    centered_heading(LocalizeText("TEXT_BANNER_COLOR"), (ImVec4){.79f, .64f, 1, 1});
    igSetNextItemWidth(igGetFontSize() * 14); igColorPicker3("##banner_color_picker", color, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_PickerHueBar);
    // The banner it makes, as it will look.
    ImVec2 at; igGetCursorScreenPos(&at); float w = igGetFontSize() * 14, h = w / 4;
    ImDrawList_AddRectFilledMultiColor(igGetWindowDrawList(), at, (ImVec2){at.x + w, at.y + h}, banner_shade(color, true), banner_shade(color, true), banner_shade(color, false), banner_shade(color, false));
    igDummy((ImVec2){w, h});
    igCheckbox(LocalizeLabel("TEXT_BANNER_USE_COLOR"), &use_color);
    if (igIsItemHovered(0)) igSetTooltip("%s", LocalizeText("TEXT_BANNER_USE_COLOR_TOOLTIP"));
    center_row(action_width(LocalizeText("TEXT_SAVE_1509F561")) + action_width(LocalizeText("TEXT_CANCEL_19766ED6")) + igGetStyle()->ItemSpacing.x);
    if (colored_action(LocalizeLabel("TEXT_SAVE_1509F561"), true)) {
      char code[8]; snprintf(code, sizeof(code), "#%02x%02x%02x", (int)roundf(color[0] * 255), (int)roundf(color[1] * 255), (int)roundf(color[2] * 255));
      run((social_command){.action = action, .team_id = team, .value = 2, .asset = code, .code = use_color ? "1" : "0"});
      igCloseCurrentPopup();
    }
    igSameLine(0, -1); if (igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"), (ImVec2){0, 0})) igCloseCurrentPopup();
    igEndPopup();
  }
  igPopID();
  igSetCursorScreenPos(after);
}
static void banner_color_button(const social_team* team, ImVec2 origin, float width) {
  banner_corner_controls(SOCIAL_SET_TEAM_IMAGE, team->id, team->banner_color, team->banner_use_color, team->has_banner, team->has_icon ? team->icon : NULL, origin, width);
}
