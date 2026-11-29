#ifndef IMGUI_SETUP_H
#define IMGUI_SETUP_H

#include <thermite.h>

void imgui_init(tenv* env);
// Sets the window design of a layout (LAYOUT_*, constants.h).
void imgui_apply_layout(int layout);
void imgui_prerender();
void imgui_render(VkCommandBuffer cmd);
// Two text variants in the same frame: recorded alias before capture, real name on screen.
struct ImFont;
struct ImDrawList;
unsigned imgui_recording_private_regions(float* out,unsigned capacity);
unsigned imgui_recording_private_region_count(void);
void imgui_recording_scale_private_regions(unsigned first, float x, float y, float sx, float sy);
void imgui_recording_text(const char* live, const char* recorded, float r, float g, float b, float a);
void imgui_recording_replace(struct ImDrawList* draw, int first, const char* recorded,
                            struct ImFont* font, float size, float x, float y, unsigned color, const float* clip);
bool imgui_recording_identity_pending(void);
void imgui_recording_identity_show(bool recorded);
void imgui_recording_range(struct ImDrawList* draw,int first,bool recorded);
// A draw list of its own, outside the frame's interface: for what must reach
// the screen after the recorder has taken its copy of the frame (the Assist
// laser with Record Laser off, the recording controls). Filled during the
// frame, drawn once by imgui_render_late.
struct ImDrawList;
struct ImDrawList* imgui_late_draw_list(void);
bool imgui_late_pending(void);
void imgui_late_line(const float from[2], const float to[2], unsigned color, float thickness);
void imgui_render_late(VkCommandBuffer cmd);
void imgui_destroy();

// The font the interface is written in: any font installed on this computer, or the client's own.
// The choice is kept in font.cfg and read when the client starts.
typedef struct system_font {
  char name[96];   // as the system lists it, without "(TrueType)"
  char path[512];  // its file
} system_font;
// The fonts installed on this computer, by name. Read once.
int imgui_system_fonts(const system_font** list);
// The font of that list at index, to write its row of the picker in: NULL while it is not loaded yet (it is
// asked for, and there a few frames later), and for a font that cannot be shown. Previews are loaded only for
// the rows asked for, and dropped once the picker has not asked for a moment.
struct ImFont;
struct ImFont* imgui_font_preview(int index);
// That font cannot be shown as a preview: it has no letters of its own, or its file is too large or unreadable.
bool imgui_font_preview_unavailable(int index);
// The chosen font's name; empty for the client's own.
const char* imgui_font_choice(void);
void imgui_set_font_choice(const char* name);
// The choice is not the font on screen: it takes a restart.
bool imgui_font_choice_pending(void);

#endif
