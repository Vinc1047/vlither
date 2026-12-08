/*
 * File:   app/src/ui/dotted_number.h
 * Author: Vinc1047
 * Added:  2026-12-07
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - "1.331.112": thousands get dots in every language (feature set 4, T2). The website twin is num() in app.js.
 *  - Header only, included by social_ui.c, clip_repository.c and title_screen.c.
 */
#ifndef UI_DOTTED_NUMBER_H
#define UI_DOTTED_NUMBER_H
#include <stdio.h>
#include <string.h>

static inline const char* ui_dotted(long long value, char* out, size_t size) {
  if (!size) return out;
  char digits[32];
  snprintf(digits, sizeof(digits), "%lld", value < 0 ? -value : value);
  size_t n = strlen(digits), o = 0;
  if (value < 0 && o + 1 < size) out[o++] = '-';
  for (size_t i = 0; i < n && o + 1 < size; i++) {
    if (i && (n - i) % 3 == 0 && o + 2 < size) out[o++] = '.';
    out[o++] = digits[i];
  }
  out[o] = 0;
  return out;
}

// One decimal when there is one, after a comma as dotted thousands go: 1.250,5 (the website's de-DE format).
static inline const char* ui_dotted_points(double value, char* out, size_t size) {
  long long whole = (long long)value;
  int tenth = (int)((value - (double)whole) * 10 + (value < 0 ? -.5 : .5));
  if (tenth < 0) tenth = -tenth;
  if (tenth >= 10) { whole += value < 0 ? -1 : 1; tenth = 0; }
  ui_dotted(whole, out, size);
  if (tenth) { size_t n = strlen(out); if (n + 3 <= size) snprintf(out + n, size - n, ",%d", tenth); }
  return out;
}
#endif
