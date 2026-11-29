#include "imgui_setup.h"

#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS

#include "cimgui/cimgui.h"
#include "cimgui/cimgui_impl.h"

#include "user.h"
#include "ui/emoji.h"
#include "ui/tour.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define FONT_CHOICE_FILE "font.cfg"
// Present while a chosen font is being loaded for the first frames: found at the start, the last
// start crashed on that font, and the client's own is used again.
#define FONT_LOADING_FILE "font.cfg.loading"

static system_font* system_fonts;
static int system_font_count = -1;
static char font_choice[96], font_loaded[96];
static bool font_choice_read;
static int font_frames = -1;

static int system_font_order(const void* a, const void* b) {
  return _stricmp(((const system_font*)a)->name, ((const system_font*)b)->name);
}
#ifdef _WIN32
static void system_fonts_from(HKEY root, const wchar_t* folder) {
  HKEY key;
  if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 0, KEY_READ, &key) != ERROR_SUCCESS) return;
  for (DWORD index = 0;; index++) {
    wchar_t name[256], file[512];
    DWORD name_length = 256, file_bytes = sizeof(file) - sizeof(wchar_t), type = 0;
    LONG result = RegEnumValueW(key, index, name, &name_length, NULL, &type, (BYTE*)file, &file_bytes);
    if (result == ERROR_NO_MORE_ITEMS) break;
    if (result != ERROR_SUCCESS || type != REG_SZ) continue;
    file[file_bytes / sizeof(wchar_t)] = 0;
    // Only what the interface can load: TrueType and OpenType files, and the first font of a collection.
    const wchar_t* extension = wcsrchr(file, L'.');
    if (!extension || (_wcsicmp(extension, L".ttf") && _wcsicmp(extension, L".otf") && _wcsicmp(extension, L".ttc"))) continue;
    wchar_t* kind = wcsstr(name, L" (");
    if (kind) *kind = 0;
    wchar_t full[768];
    bool absolute = wcschr(file, L'\\') || wcschr(file, L'/');
    _snwprintf(full, 768, absolute ? L"%ls%ls" : L"%ls\\%ls", absolute ? L"" : folder, file);
    full[767] = 0;
    system_font font = {0};
    if (!WideCharToMultiByte(CP_UTF8, 0, name, -1, font.name, sizeof(font.name), NULL, NULL) ||
        !WideCharToMultiByte(CP_UTF8, 0, full, -1, font.path, sizeof(font.path), NULL, NULL) || !font.name[0]) continue;
    bool known = false;
    for (int i = 0; i < system_font_count && !known; i++) known = !_stricmp(system_fonts[i].name, font.name);
    if (known) continue;
    system_font* grown = realloc(system_fonts, (system_font_count + 1) * sizeof(system_font));
    if (!grown) break;
    system_fonts = grown;
    system_fonts[system_font_count++] = font;
  }
  RegCloseKey(key);
}
#endif
int imgui_system_fonts(const system_font** list) {
  if (system_font_count < 0) {
    system_font_count = 0;
#ifdef _WIN32
    wchar_t folder[300];
    UINT length = GetWindowsDirectoryW(folder, 280);
    if (length && length < 280) {
      wcscat(folder, L"\\Fonts");
      // The fonts of this user first, then those installed for everyone.
      system_fonts_from(HKEY_CURRENT_USER, folder);
      system_fonts_from(HKEY_LOCAL_MACHINE, folder);
    }
#endif
    if (system_font_count) qsort(system_fonts, system_font_count, sizeof(system_font), system_font_order);
  }
  if (list) *list = system_fonts;
  return system_font_count;
}
static const system_font* system_font_named(const char* name) {
  const system_font* list;
  int count = imgui_system_fonts(&list);
  for (int i = 0; i < count; i++)
    if (!_stricmp(list[i].name, name)) return list + i;
  return NULL;
}
// A file the font loader can be given: it is there and starts like a font.
static bool font_file_usable(const char* path) {
#ifdef _WIN32
  wchar_t wide[768];
  if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 768)) return false;
  FILE* file = _wfopen(wide, L"rb");
#else
  FILE* file = fopen(path, "rb");
#endif
  if (!file) return false;
  unsigned char start[4] = {0};
  bool read = fread(start, 1, 4, file) == 4;
  fclose(file);
  return read && (!memcmp(start, "\x00\x01\x00\x00", 4) || !memcmp(start, "OTTO", 4) || !memcmp(start, "true", 4) || !memcmp(start, "ttcf", 4));
}
const char* imgui_font_choice(void) {
  if (!font_choice_read) {
    font_choice_read = true;
    FILE* file = fopen(FONT_CHOICE_FILE, "rb");
    if (file) {
      if (fgets(font_choice, sizeof(font_choice), file)) font_choice[strcspn(font_choice, "\r\n")] = 0;
      else font_choice[0] = 0;
      fclose(file);
    }
  }
  return font_choice;
}
void imgui_set_font_choice(const char* name) {
  imgui_font_choice();
  snprintf(font_choice, sizeof(font_choice), "%s", name ? name : "");
  if (!font_choice[0]) { remove(FONT_CHOICE_FILE); return; }
  FILE* file = fopen(FONT_CHOICE_FILE, "wb");
  if (file) { fprintf(file, "%s\n", font_choice); fclose(file); }
}
bool imgui_font_choice_pending(void) { return _stricmp(imgui_font_choice(), font_loaded) != 0; }

// Loads a font of the system. Some installed fonts are in a form the loader cannot read; it then says so
// with an assertion, which is turned off here: such a font is simply not there (NULL).
static ImFont* system_font_add(const char* path, float pixels) {
  ImGuiIO* io = igGetIO_Nil();
  bool assert_before = io->ConfigErrorRecoveryEnableAssert, tooltip_before = io->ConfigErrorRecoveryEnableTooltip, log_before = io->ConfigErrorRecoveryEnableDebugLog;
  io->ConfigErrorRecoveryEnableAssert = io->ConfigErrorRecoveryEnableTooltip = io->ConfigErrorRecoveryEnableDebugLog = false;
  ImFont* font = ImFontAtlas_AddFontFromFileTTF(io->Fonts, path, pixels, NULL, NULL);
  io->ConfigErrorRecoveryEnableAssert = assert_before;
  io->ConfigErrorRecoveryEnableTooltip = tooltip_before;
  io->ConfigErrorRecoveryEnableDebugLog = log_before;
  return font;
}
// Whether the loader can read that font at all: tried once, and taken out again.
static bool system_font_loads(const char* path) {
  if (!font_file_usable(path)) return false;
  ImFont* font = system_font_add(path, 24);
  if (font) ImFontAtlas_RemoveFont(igGetIO_Nil()->Fonts, font);
  return font != NULL;
}
// Previews for the font picker. 0: not asked for, 1: waiting to be loaded, 2: loaded, 3: cannot be shown.
#define FONT_PREVIEWS_KEPT 48
#define FONT_PREVIEW_BYTES (12 << 20)  // a larger file (the big East Asian collections) is not loaded for one row
typedef struct font_preview { ImFont* font; int state, used; } font_preview;
static font_preview* font_previews;
static int font_preview_asked = -1000, font_previews_loaded;

static long font_file_bytes(const char* path) {
#ifdef _WIN32
  wchar_t wide[768];
  if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 768)) return -1;
  FILE* file = _wfopen(wide, L"rb");
#else
  FILE* file = fopen(path, "rb");
#endif
  if (!file) return -1;
  fseek(file, 0, SEEK_END);
  long bytes = ftell(file);
  fclose(file);
  return bytes;
}
ImFont* imgui_font_preview(int index) {
  if (index < 0 || index >= imgui_system_fonts(NULL)) return NULL;
  if (!font_previews) font_previews = calloc(system_font_count, sizeof(font_preview));
  if (!font_previews) return NULL;
  font_preview* preview = font_previews + index;
  font_preview_asked = preview->used = igGetFrameCount();
  if (!preview->state) preview->state = 1;
  return preview->state == 2 ? preview->font : NULL;
}
bool imgui_font_preview_unavailable(int index) { return font_previews && index >= 0 && index < system_font_count && font_previews[index].state == 3; }
// Between two frames: loads the previews asked for, a few at a time, and drops those no longer shown.
static void font_previews_update(void) {
  if (!font_previews) return;
  ImFontAtlas* atlas = igGetIO_Nil()->Fonts;
  int frame = igGetFrameCount();
  bool closed = frame - font_preview_asked > 30;
  if (closed && !font_previews_loaded) return;
  int loading = 0;
  for (int i = 0; i < system_font_count; i++) {
    font_preview* preview = font_previews + i;
    // Dropped: the picker is closed, or too many are held and this row has scrolled away.
    if (preview->state == 2 && (closed || (font_previews_loaded > FONT_PREVIEWS_KEPT && frame - preview->used > 2))) {
      ImFontAtlas_RemoveFont(atlas, preview->font);
      preview->font = NULL;
      preview->state = 0;
      font_previews_loaded--;
    } else if (preview->state == 1 && closed) {
      preview->state = 0;
    } else if (preview->state == 1 && frame - preview->used > 2) {
      preview->state = 0;  // scrolled past before its turn came
    } else if (preview->state == 1 && loading < 3) {
      loading++;
      long bytes = font_file_bytes(system_fonts[i].path);
      preview->font = bytes > 0 && bytes <= FONT_PREVIEW_BYTES && font_file_usable(system_fonts[i].path)
                          ? system_font_add(system_fonts[i].path, 24)
                          : NULL;
      // A font without the letters of its own name (a symbol font) would only show boxes.
      if (preview->font && !(ImFont_IsGlyphInFont(preview->font, 'A') && ImFont_IsGlyphInFont(preview->font, 'a') && ImFont_IsGlyphInFont(preview->font, 'e'))) {
        ImFontAtlas_RemoveFont(atlas, preview->font);
        preview->font = NULL;
      }
      preview->state = preview->font ? 2 : 3;
      if (preview->font) font_previews_loaded++;
    }
  }
}

void imgui_init(tenv* env) {
  tuser_data* usr = env->usr;

  igCreateContext(NULL);
  igImplVulkan_Init(&(ImGui_ImplVulkan_InitInfo){
      .ApiVersion = VK_API_VERSION_1_0,
      .Instance = env->ctx->instance,
      .PhysicalDevice = env->ctx->ph_device,
      .Device = env->ctx->device,
      .QueueFamily = env->ctx->queue_family,
      .Queue = env->ctx->queue,
      .DescriptorPool = env->ctx->descriptor_pool,
      .DescriptorPoolSize = 0,
      .MinImageCount = env->ctx->min_image_count,
      // Twice the frames in flight: a frame may draw a second time (imgui_render_late),
      // and neither draw may reuse buffers the GPU is still reading.
      .ImageCount = env->ctx->fif * 2,
      .PipelineCache = NULL,
      .PipelineInfoMain = {.RenderPass = env->ctx->renderpass,
                           .Subpass = 0,
                           .MSAASamples = VK_SAMPLE_COUNT_1_BIT},
      .UseDynamicRendering = false});
  igImplGlfw_InitForVulkan(env->wnd->handle, true);
  ImGuiIO* io = igGetIO_Nil();
  // io->MouseDrawCursor = true;

  // The font the player chose in the settings, with its bold face when the system has one. The client's own
  // fonts are merged in behind it, so a character the chosen font lacks is still written.
  const char* custom = NULL;
  const char* custom_bold = NULL;
  {
    FILE* crashed = fopen(FONT_LOADING_FILE, "rb");
    if (crashed) {
      fclose(crashed);
      remove(FONT_LOADING_FILE);
      imgui_set_font_choice("");
    }
    const system_font* chosen = imgui_font_choice()[0] ? system_font_named(imgui_font_choice()) : NULL;
    // Marked before the font is first read: a font that kills the client here is not tried a second time.
    bool readable = false;
    if (chosen) {
      FILE* loading = fopen(FONT_LOADING_FILE, "wb");
      if (loading) fclose(loading);
      readable = system_font_loads(chosen->path);
      if (!readable) remove(FONT_LOADING_FILE);
    }
    if (readable) {
      char bold_name[128];
      snprintf(bold_name, sizeof(bold_name), "%s Bold", chosen->name);
      const system_font* bold = system_font_named(bold_name);
      custom = chosen->path;
      custom_bold = bold && system_font_loads(bold->path) ? bold->path : chosen->path;
      snprintf(font_loaded, sizeof(font_loaded), "%s", chosen->name);
      font_frames = 0;
    }
  }
  ImFontConfig behind_config = {.FontDataOwnedByAtlas = true,
                                .OversampleH = 0,
                                .OversampleV = 0,
                                .GlyphMaxAdvanceX = FLT_MAX,
                                .RasterizerDensity = 1,
                                .RasterizerMultiply = 1,
                                .EllipsisChar = 0,
                                .MergeMode = true};
  // One of the four faces: the chosen font with the client's own behind it, or the client's own alone.
#define ADD_FACE(chosen_path, own_path) \
  (chosen_path ? (face = ImFontAtlas_AddFontFromFileTTF(io->Fonts, chosen_path, font_pixels, NULL, NULL), \
                  ImFontAtlas_AddFontFromFileTTF(io->Fonts, own_path, font_pixels, &behind_config, NULL), face) \
               : ImFontAtlas_AddFontFromFileTTF(io->Fonts, own_path, font_pixels, NULL, NULL))
  ImFont* face = NULL;

  for (int i = 0; i < NUM_FONT_SIZES; i++) {
    // Four pixels a step: Small, Regular and Large are 20, 24 and 28 pixels. step counts the
    // sizes from Small; those added later are not in the order of their size: Very Small is
    // 16, Very Large 32, Microscopic 12, Nanoscopic 8 and Im Blind! 40.
    int step = i == FONT_SIZE_VERY_SMALL ? -1 : i == FONT_SIZE_VERY_LARGE ? 3 : i == FONT_SIZE_MICROSCOPIC ? -2 : i == FONT_SIZE_NANOSCOPIC ? -3 : i == FONT_SIZE_IM_BLIND ? 5 : i;
    float font_pixels = 20 + step * 4;
    ImFontConfig icons_config = {.FontDataOwnedByAtlas = true,
                                 .OversampleH = 0,
                                 .OversampleV = 0,
                                 .GlyphMaxAdvanceX = FLT_MAX,
                                 .RasterizerDensity = 1,
                                 .RasterizerMultiply = 1,
                                 .EllipsisChar = 0,
                                 .MergeMode = true,
                                 .GlyphOffset = (ImVec2){0, 2 + step},
                                 .GlyphMinAdvanceX = 26.0f + step * 6};

    usr->imgui_data.mono_font[i] = ADD_FACE(custom, "app/res/fonts/mono_regular.ttf");

    ImFontAtlas_AddFontFromFileTTF(
        io->Fonts, "app/res/fonts/iconfont.ttf", font_pixels, &icons_config,
        (const ImWchar[]){0xe900, 0xeaea, 0});
    emoji_font_merge(io->Fonts, font_pixels);

    usr->imgui_data.regular_font[i] = ADD_FACE(custom, "app/res/fonts/regular_regular.ttf");

    ImFontAtlas_AddFontFromFileTTF(
        io->Fonts, "app/res/fonts/iconfont.ttf", font_pixels, &icons_config,
        (const ImWchar[]){0xe900, 0xeaea, 0});
    emoji_font_merge(io->Fonts, font_pixels);

    usr->imgui_data.mono_font_bold[i] = ADD_FACE(custom_bold, "app/res/fonts/mono_bold.ttf");

    ImFontAtlas_AddFontFromFileTTF(io->Fonts, "app/res/fonts/iconfont.ttf",
                                   font_pixels, &icons_config,
                                   (const ImWchar[]){0xe900, 0xeaea, 0});
    emoji_font_merge(io->Fonts, font_pixels);

    usr->imgui_data.regular_font_bold[i] = ADD_FACE(custom_bold, "app/res/fonts/regular_bold.ttf");

    ImFontAtlas_AddFontFromFileTTF(io->Fonts, "app/res/fonts/iconfont.ttf",
                                   font_pixels, &icons_config,
                                   (const ImWchar[]){0xe900, 0xeaea, 0});
    emoji_font_merge(io->Fonts, font_pixels);
  }
  
  io->ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  io->IniFilename = NULL;

  imgui_apply_layout(LAYOUT_SOCIAL);
}

// The window design of a layout (LAYOUT_*): sizes, rounding and colours. Every layout keeps the same paddings and
// spacing, so the screens built for one fit in all of them.
void imgui_apply_layout(int layout) {
  ImGuiStyle* style = igGetStyle();
  style->DockingNodeHasCloseButton = false;
  style->WindowMenuButtonPosition = ImGuiDir_None;
  style->TabCloseButtonMinWidthUnselected = -1;
  style->WindowBorderSize = style->FrameBorderSize = style->ChildBorderSize =
      style->PopupBorderSize = style->TabBorderSize = 1;
  style->FramePadding = (ImVec2){8, 8};
  style->ItemSpacing = (ImVec2){4, 4};
  style->ItemInnerSpacing = (ImVec2){4, 4};
  style->WindowPadding = (ImVec2){4, 4};
  style->GrabMinSize = 18;
  style->FrameRounding = style->TabRounding = style->ChildRounding =
      style->GrabRounding = style->PopupRounding = style->ScrollbarRounding =
          style->WindowRounding = style->TreeLinesRounding = 3;
  style->ScrollbarSize = 10;
  style->DockingSeparatorSize = 1;
  style->ScrollbarPadding = 1;
  style->CellPadding.x = 2;

  igStyleColorsDark(style);
  style->Colors[ImGuiCol_Text] = (ImVec4){0.89f, 0.89f, 0.89f, 1.00f};
  style->Colors[ImGuiCol_WindowBg] = style->Colors[ImGuiCol_PopupBg] =
      (ImVec4){0.086f, 0.109f, 0.133f, 1.00f};
  style->Colors[ImGuiCol_ChildBg] = (ImVec4){0.086f, 0.109f, 0.133f, 1.00f};
  style->Colors[ImGuiCol_Border] = (ImVec4){0.00f, 0.00f, 0.00f, 1.00f};
  style->Colors[ImGuiCol_BorderShadow] = (ImVec4){1.00f, 1.00f, 1.00f, 0.18f};
  style->Colors[ImGuiCol_FrameBg] = (ImVec4){0.16f, 0.16f, 0.16f, 1.00f};
  style->Colors[ImGuiCol_TitleBgActive] = (ImVec4){0.12f, 0.12f, 0.12f, 1.00f};
  style->Colors[ImGuiCol_Button] = (ImVec4){0.25f, 0.25f, 0.25f, 1.00f};
  style->Colors[ImGuiCol_ButtonHovered] = (ImVec4){0.31f, 0.31f, 0.31f, 1.00f};
  style->Colors[ImGuiCol_Header] = (ImVec4){0.25f, 0.25f, 0.25f, 1.00f};
  style->Colors[ImGuiCol_HeaderHovered] = (ImVec4){0.31f, 0.31f, 0.31f, 1.00f};
  style->Colors[ImGuiCol_TabHovered] = (ImVec4){0.31f, 0.31f, 0.31f, 1.00f};
  style->Colors[ImGuiCol_Tab] = (ImVec4){0.25f, 0.25f, 0.25f, 1.00f};
  style->Colors[ImGuiCol_TabSelected] = (ImVec4){0.31f, 0.31f, 0.31f, 1.00f};
  style->Colors[ImGuiCol_TabSelectedOverline] =
      (ImVec4){0.26f, 0.59f, 0.98f, 0.00f};
  style->Colors[ImGuiCol_TabDimmed] = (ImVec4){0.17f, 0.17f, 0.17f, 1.00f};
  style->Colors[ImGuiCol_TabDimmedSelected] =
      (ImVec4){0.23f, 0.23f, 0.23f, 1.00f};
  style->Colors[ImGuiCol_ModalWindowDimBg] = (ImVec4){0, 0, 0, 0.7f};
  style->Colors[ImGuiCol_FrameBgHovered] = (ImVec4){0.23f, 0.23f, 0.23f, 1.00f};
  style->Colors[ImGuiCol_FrameBgActive] = (ImVec4){0.12f, 0.12f, 0.12f, 1.00f};
  style->Colors[ImGuiCol_SliderGrab] = (ImVec4){0.31f, 0.31f, 0.31f, 1.00f};
  style->Colors[ImGuiCol_SliderGrabActive] =
      (ImVec4){0.31f, 0.31f, 0.31f, 1.00f};
  style->Colors[ImGuiCol_ButtonActive] = (ImVec4){0.14f, 0.14f, 0.14f, 1.00f};
  style->Colors[ImGuiCol_HeaderActive] = (ImVec4){0.14f, 0.14f, 0.14f, 1.00f};

  if (layout == LAYOUT_CLASSIC) {
    // vlither 1.6: ImGui's Classic colours, round "pill" frames and grabs, rounder popups.
    igStyleColorsClassic(style);
    style->FrameRounding = style->GrabRounding = 15;
    style->PopupRounding = 10;
    style->WindowRounding = style->ChildRounding = 0;
    style->ScrollbarRounding = 9;
    style->WindowBorderSize = style->PopupBorderSize = 1;
    style->FrameBorderSize = 0;
    style->Colors[ImGuiCol_ModalWindowDimBg] = (ImVec4){0, 0, 0, 0.6f};
    // Windows in the menu's own blue (what the default background is), not Classic's black: a custom menu
    // background replaces it as in the other layouts (main.c).
    style->Colors[ImGuiCol_WindowBg] = style->Colors[ImGuiCol_PopupBg] = (ImVec4){0.086f, 0.109f, 0.133f, 1.00f};
    style->Colors[ImGuiCol_ChildBg] = (ImVec4){0.086f, 0.109f, 0.133f, 1.00f};
  } else if (layout == LAYOUT_NTL) {
    // The NTL mod's panels: charcoal boxes with a faint white edge, flat dark inputs, its blue buttons,
    // the green of its section headings and the cyan of its numbers.
    style->WindowRounding = style->PopupRounding = 10;
    style->ChildRounding = 6;
    style->FrameRounding = style->TabRounding = 6;
    style->GrabRounding = 4;
    style->ScrollbarRounding = 6;
    ImVec4* c = style->Colors;
    c[ImGuiCol_Text] = (ImVec4){0.95f, 0.95f, 0.95f, 1};
    c[ImGuiCol_TextDisabled] = (ImVec4){0.55f, 0.55f, 0.58f, 1};
    c[ImGuiCol_WindowBg] = c[ImGuiCol_PopupBg] = (ImVec4){0.078f, 0.078f, 0.078f, 0.96f};
    c[ImGuiCol_ChildBg] = (ImVec4){0.17f, 0.17f, 0.17f, 0.5f};
    c[ImGuiCol_Border] = (ImVec4){1, 1, 1, 0.16f};
    c[ImGuiCol_BorderShadow] = (ImVec4){0, 0, 0, 0};
    c[ImGuiCol_FrameBg] = (ImVec4){0.14f, 0.14f, 0.14f, 1};
    c[ImGuiCol_FrameBgHovered] = (ImVec4){0.2f, 0.2f, 0.2f, 1};
    c[ImGuiCol_FrameBgActive] = (ImVec4){0.23f, 0.23f, 0.23f, 1};
    c[ImGuiCol_TitleBg] = (ImVec4){0.12f, 0.12f, 0.12f, 1};
    c[ImGuiCol_TitleBgActive] = (ImVec4){0.16f, 0.16f, 0.16f, 1};
    c[ImGuiCol_TitleBgCollapsed] = (ImVec4){0.12f, 0.12f, 0.12f, 0.8f};
    c[ImGuiCol_Button] = (ImVec4){0.227f, 0.482f, 0.835f, 1};
    c[ImGuiCol_ButtonHovered] = (ImVec4){0.302f, 0.545f, 0.878f, 1};
    c[ImGuiCol_ButtonActive] = (ImVec4){0.18f, 0.40f, 0.72f, 1};
    c[ImGuiCol_Header] = (ImVec4){0.424f, 0.941f, 0.639f, 0.16f};
    c[ImGuiCol_HeaderHovered] = (ImVec4){0.424f, 0.941f, 0.639f, 0.26f};
    c[ImGuiCol_HeaderActive] = (ImVec4){0.424f, 0.941f, 0.639f, 0.36f};
    c[ImGuiCol_CheckMark] = (ImVec4){0.424f, 0.941f, 0.639f, 1};
    c[ImGuiCol_SliderGrab] = (ImVec4){0.212f, 0.776f, 0.851f, 1};
    c[ImGuiCol_SliderGrabActive] = (ImVec4){0.3f, 0.85f, 0.92f, 1};
    c[ImGuiCol_Separator] = (ImVec4){1, 1, 1, 0.1f};
    c[ImGuiCol_ScrollbarBg] = (ImVec4){0.141f, 0.141f, 0.141f, 1};
    c[ImGuiCol_ScrollbarGrab] = (ImVec4){0.353f, 0.353f, 0.353f, 1};
    c[ImGuiCol_Tab] = (ImVec4){0.16f, 0.16f, 0.16f, 1};
    c[ImGuiCol_TabHovered] = (ImVec4){0.227f, 0.482f, 0.835f, 0.8f};
    c[ImGuiCol_TabSelected] = (ImVec4){0.227f, 0.482f, 0.835f, 1};
    c[ImGuiCol_TabDimmed] = (ImVec4){0.12f, 0.12f, 0.12f, 1};
    c[ImGuiCol_TabDimmedSelected] = (ImVec4){0.18f, 0.32f, 0.52f, 1};
    c[ImGuiCol_PlotLines] = c[ImGuiCol_PlotHistogram] = (ImVec4){0.212f, 0.776f, 0.851f, 1};
    c[ImGuiCol_TableHeaderBg] = (ImVec4){0.16f, 0.16f, 0.16f, 1};
    c[ImGuiCol_TableRowBgAlt] = (ImVec4){1, 1, 1, 0.025f};
  }
}

#include "recording_identity.inc"

void imgui_prerender() {
  identity_count = 0;privacy_count=0;
  // The chosen font has drawn a few frames: it did not crash the client.
  if (font_frames >= 0 && ++font_frames > 10) {
    remove(FONT_LOADING_FILE);
    font_frames = -1;
  }
  font_previews_update();
  igImplVulkan_NewFrame();
  igImplGlfw_NewFrame();
  igNewFrame();
  tour_frame_begin();
}

void imgui_render(VkCommandBuffer cmd) {
  igImplVulkan_RenderDrawData(igGetDrawData(), cmd, NULL);
}

// What must reach the screen but not a recording goes on one draw list of its
// own, filled during the frame and drawn once after the recorder's copy.
static ImDrawList* late_list;
static int late_frame = -1;
ImDrawList* imgui_late_draw_list(void) {
  if (!late_list) late_list = ImDrawList_ImDrawList(igGetDrawListSharedData());
  if (late_frame != igGetFrameCount()) {
    late_frame = igGetFrameCount();
    ImDrawList__ResetForNewFrame(late_list);
    ImDrawList_PushTexture(late_list, igGetIO_Nil()->Fonts->TexRef);
    ImDrawList_PushClipRectFullScreen(late_list);
  }
  return late_list;
}
bool imgui_late_pending(void) { return late_list && late_frame == igGetFrameCount() && late_list->VtxBuffer.Size > 0; }
void imgui_render_late(VkCommandBuffer cmd) {
  static ImDrawData* data;
  if (!imgui_late_pending()) return;
  if (!data) data = ImDrawData_ImDrawData();
  ImGuiViewport* viewport = igGetMainViewport();
  ImDrawData_Clear(data);
  data->Valid = true;
  data->DisplayPos = viewport->Pos;
  data->DisplaySize = viewport->Size;
  data->FramebufferScale = igGetIO_Nil()->DisplayFramebufferScale;
  data->OwnerViewport = viewport;
  ImDrawData_AddDrawList(data, late_list);
  if (data->CmdListsCount) igImplVulkan_RenderDrawData(data, cmd, NULL);
}
void imgui_late_line(const float from[2], const float to[2], unsigned color, float thickness) {
  ImDrawList_AddLine(imgui_late_draw_list(), (ImVec2){from[0], from[1]}, (ImVec2){to[0], to[1]}, color, thickness);
}

void imgui_destroy() {
  for(int i=0;i<256;i++){free(identity_alphas[i]);identity_alphas[i]=NULL;identity_alpha_capacity[i]=0;}
  igImplGlfw_Shutdown();
  igImplVulkan_Shutdown();
  // The late draw list is the interface's own to give back: left alive, ImGui's check that no draw
  // list outlives it aborted the game as it closed (after the recording controls or a late laser
  // had been drawn once).
  if (late_list) {
    ImDrawList_destroy(late_list);
    late_list = NULL;
    late_frame = -1;
  }
  igDestroyContext(NULL);
}
