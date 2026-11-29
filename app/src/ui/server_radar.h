// A server's minimap drawn as a radar: shared by the world map's hover card (server_world_map.h) and the chat's
// server info window (social_ui.c).
#ifndef SERVER_RADAR_H
#define SERVER_RADAR_H
#include <math.h>
// A server's minimap as a radar (the map's hover card): a dark green disc with rings and a cross, a scanner line
// circling every three seconds with a fading wedge behind it, and the minimap's dots (size by size bits, row by row
// from the top, highest bit first) lit where the scanner has just swept, fading until it comes round again.
static inline void server_world_radar(ImDrawList* draw, ImVec2 c, float radius, const unsigned char* bits, int size, double t) {
  const float tau = 6.2831853f, sweep = (float)fmod(t * tau / 3.0, tau);
  ImDrawList_AddCircleFilled(draw, c, radius, 0xff0c1f0a, 48);
  for (int ring = 1; ring <= 3; ring++) ImDrawList_AddCircle(draw, c, radius * ring / 3, 0x6040c040, 48, 1);
  ImDrawList_AddLine(draw, (ImVec2){c.x - radius, c.y}, (ImVec2){c.x + radius, c.y}, 0x4040c040, 1);
  ImDrawList_AddLine(draw, (ImVec2){c.x, c.y - radius}, (ImVec2){c.x, c.y + radius}, 0x4040c040, 1);
  // The wedge behind the scanner: brightest at the line, gone a quarter turn back.
  const int steps = 24;
  for (int k = 0; k < steps; k++) {
    float a0 = sweep - (float)k / steps * tau * .25f, a1 = sweep - (float)(k + 1) / steps * tau * .25f;
    ImU32 col = (ImU32)(70 * (1 - (float)k / steps)) << 24 | 0x0040ff40;
    ImDrawList_AddTriangleFilled(draw, c, (ImVec2){c.x + cosf(a0) * radius, c.y + sinf(a0) * radius}, (ImVec2){c.x + cosf(a1) * radius, c.y + sinf(a1) * radius}, col);
  }
  if (bits && size > 0)
    for (int y = 0; y < size; y++)
      for (int x = 0; x < size; x++) {
        int i = y * size + x;
        if (!(bits[i >> 3] & (0x80 >> (i & 7)))) continue;
        float dx = ((x + .5f) / size * 2 - 1), dy = ((y + .5f) / size * 2 - 1);
        if (dx * dx + dy * dy > 1) continue;
        // How long ago the scanner passed it, as a part of a turn: just swept is bright.
        float angle = atan2f(dy, dx), behind = fmodf(sweep - angle + tau * 2, tau) / tau;
        float light = .22f + .78f * expf(-behind * 5);
        ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + dx * radius, c.y + dy * radius}, fmaxf(1.2f, radius / size * 1.1f), (ImU32)(255 * light) << 24 | 0x0060ff60, 8);
      }
  ImDrawList_AddLine(draw, c, (ImVec2){c.x + cosf(sweep) * radius, c.y + sinf(sweep) * radius}, 0xe080ff80, 2);
  ImDrawList_AddCircle(draw, c, radius, 0xc040c040, 48, 1.5f);
}
#endif
