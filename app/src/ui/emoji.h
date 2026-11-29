#ifndef UI_EMOJI_H
#define UI_EMOJI_H
#include <stddef.h>
#include <stdint.h>

struct ImFontAtlas;
// Merges the Apple emoji sheet (app/res/textures/emoji.png) into the font added last.
void emoji_font_merge(struct ImFontAtlas* atlas,float size);
size_t emoji_category_count(void);
// Code points of one picker category, in display order.
const uint32_t* emoji_category(size_t index,size_t* count);
// Writes the UTF-8 form plus a terminator; returns the byte count.
int emoji_utf8(uint32_t code,char out[5]);
// The emojis whose names or keywords (app/res/textures/emoji_names.txt, every client language) start with each word of
// query, in picker order; how many were written to out.
size_t emoji_search(const char* query,uint32_t* out,size_t max);
// The emoji's English name ("grinning face"), NULL when it has none. Valid until the next call.
const char* emoji_name(uint32_t code);
// The emojis the player picked last (app/res/user/emoji_recent.txt), newest first.
const uint32_t* emoji_recent(size_t* count);
void emoji_recent_add(uint32_t code);
#endif
