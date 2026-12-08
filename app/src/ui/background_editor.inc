// The photo editor of the main menu's and the game's backgrounds, as the clan banners' editor (banner_editor.inc): the
// picture the player picks, the part of it used dragged into place and zoomed (from all of it that has the part's
// shape, up to eight times closer), over the whole picture with that part outlined. The part has the window's shape
// for the main menu, the picture's own for the game (it repeats). Saved as a PNG where the background is read from;
// the picture as it was picked is kept beside it (".original") with the cut (".cut"), so the pen opens it again as
// it was left.
#define PHOTO_PREVIEW 512
#define PHOTO_OVERVIEW_W 512
#define PHOTO_OVERVIEW_H 256
#define PHOTO_SAVE_MAX 3840 // the saved picture's longer side at most
static tenv* photo_env;     // set by the settings page each frame: the renderer and window the previews need
static struct {
  bool requested;
  unsigned char* image; int w, h; // the picture as picked, RGBA
  float zoom, cx, cy;             // 1: all of the picture the cut's shape takes; the cut's middle, in the picture's pixels
  float aspect;                   // the cut's width over its height; 0: the picture's own
  char path[128];                 // where the background is read from
  bool* image_flag; unsigned* revision;
  uint32_t preview[PHOTO_PREVIEW * PHOTO_PREVIEW], overview[PHOTO_OVERVIEW_W * PHOTO_OVERVIEW_H];
  int preview_w, preview_h, overview_w, overview_h;
  double changed;                 // when the cut last changed: a coarse preview is drawn while it moves
  float drawn_zoom, drawn_cx, drawn_cy, rendered_zoom, rendered_cx, rendered_cy;
} photo;

static float photo_shape(void) { return photo.aspect > 0 ? photo.aspect : (float)photo.w / photo.h; }
// The cut's size in the picture's pixels.
static void photo_cut(float* cw, float* ch) {
  float shape = photo_shape(), base_w = (float)photo.w / photo.h > shape ? photo.h * shape : (float)photo.w;
  *cw = base_w / photo.zoom; *ch = base_w / shape / photo.zoom;
}
// Keeps the cut inside the picture.
static void photo_clamp(void) {
  photo.zoom = fminf(8, fmaxf(1, photo.zoom));
  float cw, ch; photo_cut(&cw, &ch);
  photo.cx = fminf(photo.w - cw * .5f, fmaxf(cw * .5f, photo.cx)); photo.cy = fminf(photo.h - ch * .5f, fmaxf(ch * .5f, photo.cy));
}
// The picture's pixel at u, v (0 to 1 across the cut).
static uint32_t photo_sample(float u, float v) {
  float cw, ch; photo_cut(&cw, &ch);
  int x = (int)floorf(photo.cx + (u - .5f) * cw), y = (int)floorf(photo.cy + (v - .5f) * ch);
  x = x < 0 ? 0 : x >= photo.w ? photo.w - 1 : x; y = y < 0 ? 0 : y >= photo.h ? photo.h - 1 : y;
  uint32_t pixel; memcpy(&pixel, photo.image + 4 * ((size_t)y * photo.w + x), 4); return pixel | 0xff000000;
}
// The cut at ow x oh, each pixel the average of n x n samples (more when it is made smaller than the picture's).
static void photo_render(uint32_t* out, int ow, int oh) {
  float cw, ch; photo_cut(&cw, &ch);
  int n = (int)fminf(4, fmaxf(1, ceilf(cw / ow)));
  for (int y = 0; y < oh; y++)
    for (int x = 0; x < ow; x++) {
      unsigned sum[3] = {0};
      for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) { uint32_t p = photo_sample((x + (i + .5f) / n) / ow, (y + (j + .5f) / n) / oh); for (int c = 0; c < 3; c++) sum[c] += p >> (8 * c) & 255; }
      uint32_t p = 0xff000000; for (int c = 0; c < 3; c++) p |= ((sum[c] + n * n / 2) / (n * n)) << (8 * c);
      out[(size_t)y * ow + x] = p;
    }
}
static void game_preview_release_cut(void);
static void photo_close(void) { stbi_image_free(photo.image); photo.image = NULL; game_preview_release_cut(); }

// Reads a picture file whole: its bytes (to free) and their number, NULL when it cannot be read or is too large.
static unsigned char* photo_read(const char* path, long* size) {
  FILE* f = fopen(path, "rb"); if (!f) return NULL;
  fseek(f, 0, SEEK_END); *size = ftell(f); rewind(f);
  if (*size <= 0 || *size > 20 * 1024 * 1024) { fclose(f); return NULL; }
  unsigned char* bytes = malloc((size_t)*size); bool read = bytes && fread(bytes, 1, (size_t)*size, f) == (size_t)*size; fclose(f);
  if (!read) { free(bytes); return NULL; }
  return bytes;
}
// Writes bytes to path by way of a temporary file, so a failed write leaves the old one.
static bool photo_write(const char* path, const void* bytes, size_t length) {
  char temporary[160]; snprintf(temporary, sizeof(temporary), "%s.tmp", path);
  FILE* f = fopen(temporary, "wb"); if (!f) return false;
  bool written = fwrite(bytes, 1, length, f) == length; written = fclose(f) == 0 && written;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  return written && MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
#else
  return written && rename(temporary, path) == 0;
#endif
}
// Opens the editor on a picture's bytes; cut: the one it was left with ("zoom cx cy"), NULL for all of it.
static bool photo_open(const unsigned char* bytes, long size, const char* cut) {
  int w = 0, h = 0, c = 0;
  if (!stbi_info_from_memory(bytes, (int)size, &w, &h, &c) || w < 1 || h < 1 || w > 8192 || h > 8192 || (int64_t)w * h > 16777216) return false;
  unsigned char* image = stbi_load_from_memory(bytes, (int)size, &w, &h, &c, 4); if (!image) return false;
  photo_close();
  photo.image = image; photo.w = w; photo.h = h; photo.zoom = 1; photo.cx = w * .5f; photo.cy = h * .5f;
  if (cut) sscanf(cut, "%f %f %f", &photo.zoom, &photo.cx, &photo.cy);
  photo_clamp();
  photo.drawn_zoom = photo.rendered_zoom = -1;
  float shape = photo_shape();
  photo.preview_w = shape >= 1 ? PHOTO_PREVIEW : (int)fmaxf(1, PHOTO_PREVIEW * shape); photo.preview_h = shape >= 1 ? (int)fmaxf(1, PHOTO_PREVIEW / shape) : PHOTO_PREVIEW;
  float scale = fminf(1, fminf((float)PHOTO_OVERVIEW_W / w, (float)PHOTO_OVERVIEW_H / h));
  photo.overview_w = (int)fmaxf(1, roundf(w * scale)); photo.overview_h = (int)fmaxf(1, roundf(h * scale));
  for (int y = 0; y < photo.overview_h; y++)
    for (int x = 0; x < photo.overview_w; x++) { uint32_t p; memcpy(&p, image + 4 * ((size_t)(y * h / photo.overview_h) * w + x * w / photo.overview_w), 4); photo.overview[y * photo.overview_w + x] = p | 0xff000000; }
  photo.requested = true;
  return true;
}
// Picks a new picture for the background at path: kept as its original, then opened in the editor.
// 1 opened, 0 cancelled, -1 failed.
// A GIF or an MP4 is not cut: it is kept whole as the background (it moves), and 2 is returned.
static int photo_choose(const char* path, float aspect, bool* image_flag, unsigned* revision) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  wchar_t file[1024] = {0}, filter[256] = {0}; LocalizeNativeText("TEXT_BACKGROUND_FILE_TYPE", filter, 200); 
#ifdef __ANDROID__
  wcscpy(filter + wcslen(filter) + 1, L"*.png;*.jpg;*.jpeg;*.gif"); // MP4 needs Windows' Media Foundation
#else
  wcscpy(filter + wcslen(filter) + 1, L"*.png;*.jpg;*.jpeg;*.gif;*.mp4");
#endif
 
  OPENFILENAMEW dialog = {0}; dialog.lStructSize = sizeof(dialog); dialog.lpstrFile = file; dialog.nMaxFile = 1024; dialog.lpstrFilter = filter; dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!native_open_file(&dialog)) return CommDlgExtendedError() ? -1 : 0;
  FILE* f = _wfopen(file, L"rb"); if (!f) return -1;
  _fseeki64(f, 0, SEEK_END); long long whole = _ftelli64(f); rewind(f);
  unsigned char head[12] = {0}; size_t got = fread(head, 1, sizeof(head), f); rewind(f);
  bool gif = got >= 6 && !memcmp(head, "GIF8", 4), mp4 = got >= 8 && !memcmp(head + 4, "ftyp", 4);
  // Told by its first bytes, as the background is when it is read: a GIF (100 MB at most) or an MP4 (1 GB), copied
  // as it is by way of a temporary file.
  if (gif || mp4) {
    if (whole <= 0 || whole > (gif ? 100ll << 20 : 1ll << 30)) { fclose(f); return -1; }
    char temporary[160]; snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE* out = fopen(temporary, "wb"); if (!out) { fclose(f); return -1; }
    static unsigned char chunk[1 << 16]; size_t n; bool written = true;
    while (written && (n = fread(chunk, 1, sizeof(chunk), f)) > 0) written = fwrite(chunk, 1, n, out) == n;
    written = !ferror(f) && fclose(out) == 0 && written; fclose(f);
    if (!written || !MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { remove(temporary); return -1; }
    // Nothing for the pen to open again.
    char original[160], cut_path[160]; snprintf(original, sizeof(original), "%s.original", path); snprintf(cut_path, sizeof(cut_path), "%s.cut", path);
    remove(original); remove(cut_path);
    (*revision)++; *image_flag = true;
    return 2;
  }
  long size = (long)(whole > 0x7fffffff ? 0x7fffffff : whole);
  if (size <= 0 || size > 20 * 1024 * 1024) { fclose(f); return -1; }
  unsigned char* bytes = malloc((size_t)size); bool read = bytes && fread(bytes, 1, (size_t)size, f) == (size_t)size; fclose(f);
  snprintf(photo.path, sizeof(photo.path), "%s", path); photo.aspect = aspect; photo.image_flag = image_flag; photo.revision = revision;
  bool opened = read && photo_open(bytes, size, NULL);
  char original[160]; snprintf(original, sizeof(original), "%s.original", path);
  if (opened) photo_write(original, bytes, (size_t)size);
  free(bytes);
  return opened ? 1 : -1;
#else
  (void)path; (void)aspect; (void)image_flag; (void)revision; return -1;
#endif
}
// The pen: the background's picture again as it was picked, cut as it was left (the saved one itself, from before
// the editor). False when there is none.
static bool photo_edit(const char* path, float aspect, bool* image_flag, unsigned* revision) {
  char original[160], cut_path[160], cut[96] = ""; snprintf(original, sizeof(original), "%s.original", path); snprintf(cut_path, sizeof(cut_path), "%s.cut", path);
  long size = 0; unsigned char* bytes = photo_read(original, &size); bool from_original = bytes != NULL;
  if (!bytes) bytes = photo_read(path, &size);
  if (!bytes) return false;
  FILE* f = from_original ? fopen(cut_path, "r") : NULL; if (f) { if (!fgets(cut, sizeof(cut), f)) cut[0] = 0; fclose(f); }
  snprintf(photo.path, sizeof(photo.path), "%s", path); photo.aspect = aspect; photo.image_flag = image_flag; photo.revision = revision;
  bool opened = photo_open(bytes, size, cut[0] ? cut : NULL); free(bytes);
  return opened;
}
static void photo_png_append(void* context, void* data, int size) {
  struct { unsigned char* bytes; size_t length, room; bool failed; }* out = context;
  if (out->failed || size <= 0) return;
  if (out->length + (size_t)size > out->room) { size_t room = (out->length + size) * 2; unsigned char* more = realloc(out->bytes, room); if (!more) { out->failed = true; return; } out->bytes = more; out->room = room; }
  memcpy(out->bytes + out->length, data, (size_t)size); out->length += (size_t)size;
}
// The cut saved as the background, at its own size (its longer side at most PHOTO_SAVE_MAX), and the cut beside it.
static bool photo_save(void) {
  float cw, ch; photo_cut(&cw, &ch);
  float scale = fminf(1, PHOTO_SAVE_MAX / fmaxf(cw, ch));
  int ow = (int)fmaxf(1, roundf(cw * scale)), oh = (int)fmaxf(1, roundf(ch * scale));
  uint32_t* pixels = malloc(sizeof(uint32_t) * (size_t)ow * oh); if (!pixels) return false;
  photo_render(pixels, ow, oh);
  struct { unsigned char* bytes; size_t length, room; bool failed; } out = {0};
  bool ok = stbi_write_png_to_func(photo_png_append, &out, ow, oh, 4, pixels, ow * 4) && !out.failed;
  free(pixels);
  ok = ok && photo_write(photo.path, out.bytes, out.length);
  free(out.bytes);
  if (!ok) return false;
  char cut_path[160], cut[96]; snprintf(cut_path, sizeof(cut_path), "%s.cut", photo.path); snprintf(cut, sizeof(cut), "%.4f %.2f %.2f\n", photo.zoom, photo.cx, photo.cy);
  photo_write(cut_path, cut, strlen(cut));
  (*photo.revision)++; *photo.image_flag = true;
  return true;
}

// The game background as a game shows it, in a box of the window's shape: the zoom a game starts with (the game's own
// while one is played), the mode's Background Scale and Show Background, the image scale, the colours, and a snake
// as long as a new one for its size. The picture is the photo editor's cut while it is open, else the one saved.
static struct {
  texture* saved; animated_background* animated; VkDescriptorSet saved_set; unsigned revision; bool tried;
  texture* cut; VkDescriptorSet cut_set; float cut_zoom, cut_cx, cut_cy;
  VkDescriptorSet default_set;  // the game's own background, kept
  int mode;                     // 0 Normal, 1 Assist
} game_preview = {.cut_zoom = -1};
static void game_preview_release_cut(void) {
  if (!game_preview.cut) return;
  vkDeviceWaitIdle(photo_env->ctx->device);
  if (game_preview.cut_set) igImplVulkan_RemoveTexture(game_preview.cut_set);
  destroy_texture(photo_env->ctx, game_preview.cut);
  game_preview.cut = NULL; game_preview.cut_set = 0; game_preview.cut_zoom = -1;
}
static void game_preview_release_saved(void) {
  game_preview.tried = false;
  if (game_preview.saved) vkDeviceWaitIdle(photo_env->ctx->device);
  if (game_preview.saved_set) igImplVulkan_RemoveTexture(game_preview.saved_set);
  animated_background_close(photo_env->ctx, game_preview.animated);
  if (game_preview.saved) destroy_texture(photo_env->ctx, game_preview.saved);
  game_preview.saved = NULL; game_preview.animated = NULL; game_preview.saved_set = 0;
}
// most_height: how tall the whole of it may be, so that it fits where it is pinned; 0 for as the box needs.
#define GAME_GALAXY_PREVIEW_WORLD 733.0f  // GAME_GALAXY_WORLD of game/redraw.c
static void game_preview_draw(bool editing, float most_height) {
  tuser_data* usr = photo_env->usr; tcontext* ctx = photo_env->ctx; user_settings* usrs = &usr->usrs; renderer* r = usr->r;
  igSeparatorText(LocalizeText("TEXT_GAME_BACKGROUND_PREVIEW"));
  // Normal Mode or Assist Mode: a centred pair.
  {const char* names[2] = {LocalizeLabel("TEXT_SETTINGS_MODE_NORMAL"), LocalizeLabel("TEXT_SETTINGS_MODE_ASSIST")};
   ImVec2 a, b, room; igCalcTextSize(&a, names[0], NULL, true, -1); igCalcTextSize(&b, names[1], NULL, true, -1); igGetContentRegionAvail(&room);
   float box = igGetFrameHeight() + igGetStyle()->ItemInnerSpacing.x, width = a.x + b.x + box * 2 + igGetStyle()->ItemSpacing.x;
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
   igRadioButton_IntPtr(names[0], &game_preview.mode, 0); igSameLine(0, -1); igRadioButton_IntPtr(names[1], &game_preview.mode, 1);}
  gameplay_mode* mode = usrs->modes + (game_preview.mode ? 1 : 0);
  // The picture: the cut being edited (made again once it rests), or the saved one (read again when it changes).
  texture* picture = NULL; VkDescriptorSet picture_set = 0; float picture_w = 0, picture_h = 0;
  if (editing && photo.image) {
    if (photo.rendered_zoom >= 0 && (game_preview.cut_zoom != photo.rendered_zoom || game_preview.cut_cx != photo.rendered_cx || game_preview.cut_cy != photo.rendered_cy)) {
      game_preview_release_cut();
      game_preview.cut = create_texture_from_pixels(ctx, (const unsigned char*)photo.preview, photo.preview_w, photo.preview_h);
      if (game_preview.cut) game_preview.cut_set = igImplVulkan_AddTexture(r->linear_sampler, game_preview.cut->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      game_preview.cut_zoom = photo.rendered_zoom; game_preview.cut_cx = photo.rendered_cx; game_preview.cut_cy = photo.rendered_cy;
    }
    // Drawn at the size it is saved at (as photo_save makes it), which is the size a game tiles it at.
    float cw, ch; photo_cut(&cw, &ch); float scale = fminf(1, PHOTO_SAVE_MAX / fmaxf(cw, ch));
    picture = game_preview.cut; picture_set = game_preview.cut_set; picture_w = fmaxf(1, roundf(cw * scale)); picture_h = fmaxf(1, roundf(ch * scale));
  } else if (!usrs->game_default_background && usrs->game_background_image) {
    if (!game_preview.tried || game_preview.revision != usrs->game_background_revision) {
      game_preview_release_saved(); game_preview.tried = true; game_preview.revision = usrs->game_background_revision;
      const char* file = "app/res/user/game-background.image";
      if (animated_background_file(file)) game_preview.animated = animated_background_open(ctx, file, &game_preview.saved);
      else game_preview.saved = create_menu_background_texture(ctx, file);
    }
    if (game_preview.animated) game_preview.saved = animated_background_update(ctx, game_preview.animated);
    if (game_preview.saved && !game_preview.saved_set)
      game_preview.saved_set = igImplVulkan_AddTexture(r->linear_sampler, game_preview.saved->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    picture = game_preview.saved; picture_set = game_preview.saved_set;
    if (picture) { picture_w = picture->size[0]; picture_h = picture->size[1]; }
  }
  // As game/redraw.c draws it.
  bool image = picture && picture_set, shown = mode->show_background;
  if (!image && !game_preview.default_set) game_preview.default_set = igImplVulkan_AddTexture(r->linear_sampler, r->bg_tex->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  float tile_w = image ? picture_w : r->bg_tex->size[0], tile_h = image ? picture_h : r->bg_tex->size[1];
  float scale = mode->bg_scale * (image ? usrs->game_background_scale : 1);
  float tint[3] = {shown, shown, shown};
  const float* segment_color = game_preview.mode ? usrs->assist_segment_color : usrs->normal_segment_color;
  if (!image) for (int i = 0; i < 3; i++) tint[i] *= segment_color[i];
  bool drawn = !(!usrs->game_default_background && usrs->custom_game_background && !image && shown);
  float clear[3] = {.086f, .109f, .133f}; if (!usrs->game_default_background && usrs->custom_game_background) for (int i = 0; i < 3; i++) clear[i] = usrs->game_background[i];
  bool playing = usr->gdata.curr_screen == PLAYING && usr->gdata.conn == CONNECTED;
  float zoom = playing ? usr->gdata.data.gsc : DEFAULT_ZOOM;
  // The box: the window's shape, as wide as there is room for (and not too tall).
  ImVec2 room, at; igGetContentRegionAvail(&room);
  float shape = (float)ctx->size[0] / fmaxf(1, (float)ctx->size[1]); ImVec2 size = {room.x, room.x / shape};
  if (size.y > 300) { size.y = 300; size.x = 300 * shape; }
  if (most_height > 0) {
    // What goes around the box: its heading and mode above, its note below, and each warning there is.
    float line = igGetFrameHeight() + igGetStyle()->ItemSpacing.y, tall = fmaxf(60, most_height - line * (3 + (usrs->village[game_preview.mode ? 1 : 0] ? 1 : 0) + (shown ? 0 : 1)));
    if (size.y > tall) { size.y = tall; size.x = tall * shape; }
  }
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f)); igGetCursorScreenPos(&at); igDummy(size);
  ImDrawList* draw = igGetWindowDrawList(); ImVec2 end = {at.x + size.x, at.y + size.y};
  float to_box = size.x / fmaxf(1, (float)ctx->size[0]), world = 1 / (zoom * to_box);  // a box pixel in world units
  ImDrawList_PushClipRect(draw, at, end, true);
  ImDrawList_AddRectFilled(draw, at, end, igColorConvertFloat4ToU32((ImVec4){clear[0], clear[1], clear[2], 1}), 0, 0);
  if (drawn) {
    ImVec2 span = {size.x * .5f * world / (tile_w * scale), size.y * .5f * world / (tile_h * scale)};
    ImTextureRef ref = {NULL, (ImTextureID)(image ? picture_set : game_preview.default_set)};
    ImDrawList_AddImage(draw, ref, at, end, (ImVec2){-span.x, -span.y}, span, igColorConvertFloat4ToU32((ImVec4){tint[0], tint[1], tint[2], 1}));
  }
  // The Galaxy (game_galaxy_update in game/redraw.c), as large against the box as against the window in a game.
  if (!usrs->game_default_background && usrs->game_galaxy.enabled && shown && !usrs->village[game_preview.mode ? 1 : 0]) {
    static background_fx fx;
    static background_galaxy galaxy;
    const background_game_galaxy* g = &usrs->game_galaxy;
    float side = fmaxf(size.x, size.y);
    fx = (background_fx){.style = BACKGROUND_FX_ANIMATED, .animation = BACKGROUND_FX_GALAXY, .color = {g->color[0], g->color[1], g->color[2]}, .x = .5f, .y = .5f, .size = .5f, .strength = g->strength, .speed = g->speed};
    galaxy = g->galaxy;
    galaxy.detail *= g->screen_fixed ? side / (to_box * 1100) : side * world / GAME_GALAXY_PREVIEW_WORLD;
    if (!g->stars) { galaxy.stars = 0; galaxy.flares = 0; }
    float base[3] = {.02f, .03f, .06f};
    if (!usrs->game_default_background && usrs->custom_game_background) for (int i = 0; i < 3; i++) base[i] = usrs->game_background[i];
    ImDrawList_AddRectFilled(draw, at, end, igColorConvertFloat4ToU32((ImVec4){base[0], base[1], base[2], 1}), 0, 0);
    background_fx_paint(draw, at, end, &fx, NULL, &galaxy, NULL, igGetTime());
  }
  // A new snake (as long and as wide as one that has just started), in the middle: what the background is seen with.
  {float radius = 14.5f / world, step = radius * .62f; int parts = (int)fminf(80, 300 / world / fmaxf(.5f, step));
   ImVec2 middle = {at.x + size.x * .5f, at.y + size.y * .5f}, points[80];
   for (int i = 0; i < parts; i++) { float along = (i - parts * .5f) * step; points[i] = (ImVec2){middle.x - along, middle.y + sinf(along / (radius * 6)) * radius * 1.6f}; }
   for (int i = parts - 1; i >= 0; i--) {
     float light = .78f + .22f * sinf(i * .9f);
     ImDrawList_AddCircleFilled(draw, points[i], radius + 1, 0x60000000, 0);
     ImDrawList_AddCircleFilled(draw, points[i], radius, igColorConvertFloat4ToU32((ImVec4){1 * light, .55f * light, .15f * light, 1}), 0);
   }
   if (parts > 0) {
     ImVec2 head = points[0]; float eye = radius * .42f;
     for (int k = -1; k <= 1; k += 2) {
       ImVec2 e = {head.x + radius * .35f, head.y + k * radius * .45f};
       ImDrawList_AddCircleFilled(draw, e, eye, 0xffffffff, 0); ImDrawList_AddCircleFilled(draw, (ImVec2){e.x + eye * .35f, e.y}, eye * .55f, 0xff000000, 0);
     }
   }}
  ImDrawList_PopClipRect(draw);
  ImDrawList_AddRect(draw, at, end, 0x50ffffff, 4, 0, 1);
  // What it is shown at, and why it may not be what a game shows.
  {const char* note = LocalizeText(playing ? "TEXT_GAME_PREVIEW_ZOOM_NOW" : "TEXT_GAME_PREVIEW_ZOOM_START"); ImVec2 text; igGetContentRegionAvail(&room); igCalcTextSize(&text, note, NULL, false, -1);
   igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - text.x) * .5f)); igTextColored((ImVec4){.65f, .7f, .75f, 1}, "%s", note);}
  if (usrs->village[game_preview.mode ? 1 : 0]) { igPushTextWrapPos(0); igTextColored((ImVec4){1, .62f, .25f, 1}, "%s", LocalizeText("TEXT_GAME_PREVIEW_VILLAGE")); igPopTextWrapPos(); }
  if (!shown) { igPushTextWrapPos(0); igTextColored((ImVec4){1, .3f, .3f, 1}, "%s", LocalizeText("TEXT_GAME_PREVIEW_HIDDEN")); igPopTextWrapPos(); }
}

// The editor's window, every frame, inside the background's popup whose picture it edits.
static void photo_editor_popup(void) {
  if (photo.requested) { photo.requested = false; igOpenPopup_Str("##photo_editor", 0); }
  ImGuiViewport* view = igGetMainViewport();
  igSetNextWindowPos((ImVec2){view->WorkPos.x + view->WorkSize.x * .5f, view->WorkPos.y + view->WorkSize.y * .5f}, ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  bool game = photo.aspect <= 0;  // the game's background: its in-game preview beside the editor
  igSetNextWindowSize((ImVec2){fminf(game ? 1240 : 720, view->WorkSize.x - 40), 0}, ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20, 16})); igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){10, 10});
  bool open = igBeginPopupModal("##photo_editor", NULL, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
  igPopStyleVar(2);
  if (!open) { if (photo.image && !igIsPopupOpen_Str("##photo_editor", 0) && !photo.requested) photo_close(); return; }
  if (!photo.image) { igCloseCurrentPopup(); igEndPopup(); return; }
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){10, 10});
  ImVec4 muted = {.65f, .7f, .75f, 1};
  {const char* title = LocalizeText("TEXT_PHOTO_EDITOR"); ImVec2 room, size; igGetContentRegionAvail(&room); igCalcTextSize(&size, title, NULL, false, -1); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f)); igTextColored((ImVec4){.79f, .64f, 1, 1}, "%s", title);}
  igPushTextWrapPos(0); igTextColored(muted, "%s", LocalizeText("TEXT_PHOTO_EDITOR_HINT")); igPopTextWrapPos();
  bool columns = game && igBeginTable("##photo_columns", 2, ImGuiTableFlags_None, (ImVec2){0, 0}, 0);
  if (columns) { igTableSetupColumn("##photo_edit", ImGuiTableColumnFlags_WidthStretch, 1, 0); igTableSetupColumn("##photo_game", ImGuiTableColumnFlags_WidthStretch, 1, 0); igTableNextRow(0, 0); igTableSetColumnIndex(0); }
  // The background as it will look: dragged to move the picture, the mouse wheel zooms.
  ImVec2 room, at; igGetContentRegionAvail(&room);
  float shape = photo_shape(); ImVec2 size = {room.x, room.x / shape};
  if (size.y > 340) { size.y = 340; size.x = 340 * shape; }
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - size.x) * .5f)); igGetCursorScreenPos(&at);
  igInvisibleButton("##photo_preview", size, 0);
  float cw, ch; photo_cut(&cw, &ch);
  if (igIsItemActive() && igIsMouseDragging(0, 0)) { ImGuiIO* io = igGetIO_Nil(); photo.cx -= io->MouseDelta.x * cw / size.x; photo.cy -= io->MouseDelta.y * ch / size.y; photo_clamp(); }
  if (igIsItemHovered(0)) { igSetMouseCursor(ImGuiMouseCursor_ResizeAll); float wheel = igGetIO_Nil()->MouseWheel; if (wheel != 0) { photo.zoom *= powf(1.1f, wheel); photo_clamp(); } }
  ImDrawList* draw = igGetWindowDrawList();
  bool moved = photo.zoom != photo.drawn_zoom || photo.cx != photo.drawn_cx || photo.cy != photo.drawn_cy;
  if (moved) { photo.drawn_zoom = photo.zoom; photo.drawn_cx = photo.cx; photo.drawn_cy = photo.cy; photo.changed = igGetTime(); }
  // While it moves, a coarse preview of squares; once it rests, the background itself.
  if (igGetTime() - photo.changed < .25) {
    int cols = 96, rows = (int)fmaxf(1, roundf(96 / shape)); float cell_w = size.x / cols, cell_h = size.y / rows;
    for (int y = 0; y < rows; y++) for (int x = 0; x < cols; x++) ImDrawList_AddRectFilled(draw, (ImVec2){at.x + x * cell_w, at.y + y * cell_h}, (ImVec2){at.x + (x + 1) * cell_w + .5f, at.y + (y + 1) * cell_h + .5f}, photo_sample((x + .5f) / cols, (y + .5f) / rows), 0, 0);
  } else {
    if (photo.rendered_zoom != photo.zoom || photo.rendered_cx != photo.cx || photo.rendered_cy != photo.cy) { photo_render(photo.preview, photo.preview_w, photo.preview_h); photo.rendered_zoom = photo.zoom; photo.rendered_cx = photo.cx; photo.rendered_cy = photo.cy; }
    ui_social_draw_picture(photo.preview, photo.preview_w, photo.preview_h, at.x, at.y, size.x, size.y);
  }
  ImDrawList_AddRect(draw, at, (ImVec2){at.x + size.x, at.y + size.y}, 0xffc8a3ff, 4, 0, 2);
  // The zoom, and back to all of it.
  {float shown = photo.zoom * 100; igAlignTextToFramePadding(); igTextUnformatted(LocalizeText("TEXT_BANNER_ZOOM"), NULL); igSameLine(0, -1);
   const char* reset = LocalizeLabel("TEXT_PHOTO_RESET"); ImVec2 text; igCalcTextSize(&text, reset, NULL, true, -1); float button = text.x + igGetStyle()->FramePadding.x * 2;
   igGetContentRegionAvail(&room); igSetNextItemWidth(fmaxf(120, room.x - button - igGetStyle()->ItemSpacing.x));
   if (igSliderFloat("##photo_zoom", &shown, 100, 800, "%.0f%%", ImGuiSliderFlags_Logarithmic)) { photo.zoom = shown / 100; photo_clamp(); }
   igSameLine(0, -1); if (igButton(reset, (ImVec2){0, 0})) { photo.zoom = 1; photo.cx = photo.w * .5f; photo.cy = photo.h * .5f; photo_clamp(); }}
  // The whole picture, the part used outlined; clicking or dragging on it moves that part there.
  {igGetContentRegionAvail(&room); float scale = fminf(room.x / photo.overview_w, 200.0f / photo.overview_h);
   ImVec2 shown = {photo.overview_w * scale, photo.overview_h * scale}; igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - shown.x) * .5f)); igGetCursorScreenPos(&at);
   igInvisibleButton("##photo_overview", shown, 0);
   if (igIsItemActive()) { ImVec2 mouse = igGetIO_Nil()->MousePos; photo.cx = (mouse.x - at.x) / shown.x * photo.w; photo.cy = (mouse.y - at.y) / shown.y * photo.h; photo_clamp(); }
   if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Hand);
   ui_social_draw_picture(photo.overview, photo.overview_w, photo.overview_h, at.x, at.y, shown.x, shown.y);
   float to_screen = shown.x / photo.w; photo_cut(&cw, &ch);
   ImVec2 low = {at.x + (photo.cx - cw * .5f) * to_screen, at.y + (photo.cy - ch * .5f) * to_screen}, high = {at.x + (photo.cx + cw * .5f) * to_screen, at.y + (photo.cy + ch * .5f) * to_screen};
   ImDrawList_PushClipRect(draw, at, (ImVec2){at.x + shown.x, at.y + shown.y}, true);
   ImDrawList_AddRectFilled(draw, at, (ImVec2){at.x + shown.x, low.y}, 0x90000000, 0, 0); ImDrawList_AddRectFilled(draw, (ImVec2){at.x, high.y}, (ImVec2){at.x + shown.x, at.y + shown.y}, 0x90000000, 0, 0);
   ImDrawList_AddRectFilled(draw, (ImVec2){at.x, low.y}, (ImVec2){low.x, high.y}, 0x90000000, 0, 0); ImDrawList_AddRectFilled(draw, (ImVec2){high.x, low.y}, (ImVec2){at.x + shown.x, high.y}, 0x90000000, 0, 0);
   ImDrawList_PopClipRect(draw);
   ImDrawList_AddRect(draw, low, high, 0xffc8a3ff, 0, 0, 2);
   char dimensions[48]; snprintf(dimensions, sizeof(dimensions), "%d x %d", photo.w, photo.h); ImVec2 text; igCalcTextSize(&text, dimensions, NULL, false, -1); igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - text.x) * .5f)); igTextColored(muted, "%s", dimensions);}
  if (columns) { igTableSetColumnIndex(1); game_preview_draw(true, 0); igEndTable(); }
  igSeparator();
  // Save, another picture, Cancel: a centred row.
  {const char* save = LocalizeLabel("TEXT_BANNER_SAVE"), *other = LocalizeLabel("TEXT_BANNER_OTHER_PICTURE"), *cancel = LocalizeLabel("TEXT_CANCEL_19766ED6");
   ImGuiStyle* style = igGetStyle(); ImVec2 a, b, c; igCalcTextSize(&a, save, NULL, true, -1); igCalcTextSize(&b, other, NULL, true, -1); igCalcTextSize(&c, cancel, NULL, true, -1);
   float width = a.x + b.x + c.x + style->FramePadding.x * 6 + style->ItemSpacing.x * 2; igGetContentRegionAvail(&room); igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - width) * .5f));
   igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.12f, .48f, .2f, 1}); igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.16f, .58f, .26f, 1});
   bool saving = igButton(save, (ImVec2){0, 0}); igPopStyleColor(2);
   if (saving) { if (!photo_save()) ui_social_notify(LocalizeText("TEXT_MENU_IMAGE_ERROR"), true); photo_close(); igCloseCurrentPopup(); }
   igSameLine(0, -1);
   if (igButton(other, (ImVec2){0, 0})) {
     char path[128]; snprintf(path, sizeof(path), "%s", photo.path); int result = photo_choose(path, photo.aspect, photo.image_flag, photo.revision);
     if (result < 0) ui_social_notify(LocalizeText("TEXT_MENU_IMAGE_ERROR"), true);
     photo.requested = false;
     // A GIF or an MP4 is saved as it is: nothing left to cut.
     if (result == 2) { photo_close(); igCloseCurrentPopup(); igPopStyleVar(1); igEndPopup(); return; }
   }
   igSameLine(0, -1); if (igButton(cancel, (ImVec2){0, 0}) || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) { photo_close(); igCloseCurrentPopup(); }}
  igPopStyleVar(1);
  igEndPopup();
}
