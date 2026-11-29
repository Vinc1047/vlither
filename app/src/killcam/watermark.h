// The line of text stamped on clips recorded by unverified accounts.
#ifndef WATERMARK_H
#define WATERMARK_H
#include <stdint.h>
// Blends the text into width x height RGBA pixels (top row first): in the
// lower left quarter of the picture, about 45% of its width, 70% transparent.
void watermark_apply(uint8_t* rgba, int width, int height);
// The mark of a clip edited by an unverified account: "slither-social.com" in
// the middle of the picture, small (a fifth of its width) and faint (about 14%).
// Called from the thread that saves the edit only.
void watermark_apply_edit(uint8_t* rgba, int width, int height);
#endif
