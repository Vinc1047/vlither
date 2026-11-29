// The world map of Show All Servers (IPs list, title_screen.c, 2026-11-05): the continents (world_shapes.h) in size,
// a dot for each server where it stands. The mouse wheel zooms about the cursor, dragging moves the map, a double
// click away from the servers shows the whole world again. Servers of one place are scattered around it at random (the same spots every
// time, from their address), only on land, so a city's servers can be told apart once zoomed in. Draws its own
// legend in the lower left corner and the controls' hint in the lower right.
#ifndef SERVER_WORLD_MAP_H
#define SERVER_WORLD_MAP_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <float.h>
#include "world_shapes.h"
#include "server_radar.h"
#define SERVER_WORLD_MAX 512
#define SERVER_WORLD_ZOOM_MAX 14.f
typedef struct server_world_point {
  float lat, lon;
  ImU32 color;
  bool selected;  // a white ring
  bool on_top;    // drawn after the others (selected and favourites)
  const char* label;  // shown beside the dot while hovered; also what its scatter is drawn from
  bool flash;         // a search result: a ring pulses round it
  bool unofficial;    // a BattleDome, not one of slither.io's servers: a "?" instead of a dot
} server_world_point;
// The stations (backend stations.go): the machines running a backend or observers, drawn as datacenter icons. A
// click on one selects it (again: none) and draws its links to the servers it watches (indices into the points).
#define SERVER_WORLD_STATIONS 16
#define SERVER_WORLD_STATION_LINKS 128
typedef struct server_world_station { float lat, lon; int count; int servers[SERVER_WORLD_STATION_LINKS]; char id[32]; } server_world_station;
static server_world_station server_world_stations[SERVER_WORLD_STATIONS];
static int server_world_station_count, server_world_station_hovered = -1, server_world_station_selected = -1;
static ImVec2 server_world_station_at[SERVER_WORLD_STATIONS];
// A single click on empty map, or on a station, unselects the selected server (user, 2026-11-06): the caller clears it.
static bool server_world_unselect_server;
// Keep prior offsets instead of restarting a density-amplified force solver on
// each zoom frame. Rendering, links and hit testing all use the clear result.
typedef struct server_world_station_layout { bool valid; char id[32]; float lat,lon; ImVec2 offset; } server_world_station_layout;
static server_world_station_layout server_world_station_history[SERVER_WORLD_STATIONS];
static bool server_world_station_clear(ImVec2 c,int k,const ImVec2* dots,int count,float gap,float padding){
  float server_gap=(gap+padding)*(gap+padding),rack_gap=(42+padding)*(42+padding);
  for(int i=0;i<count;i++){float dx=c.x-dots[i].x,dy=c.y-dots[i].y;if(dx*dx+dy*dy<server_gap)return false;}
  for(int j=0;j<server_world_station_count&&j<SERVER_WORLD_STATIONS;j++)if(j!=k){float dx=c.x-server_world_station_at[j].x,dy=c.y-server_world_station_at[j].y;if(dx*dx+dy*dy<rack_gap)return false;}
  return true;
}
static void server_world_spread_stations(const ImVec2* dots, int dot_count, float dot) {
  const float gap=30+dot,return_step=fminf(4,fmaxf(0,igGetIO_Nil()->DeltaTime)*90);
  ImVec2 anchors[SERVER_WORLD_STATIONS];server_world_station_layout previous[SERVER_WORLD_STATIONS];
  memcpy(previous,server_world_station_history,sizeof(previous));
  memset(server_world_station_history,0,sizeof(server_world_station_history));
  int count=server_world_station_count<SERVER_WORLD_STATIONS?server_world_station_count:SERVER_WORLD_STATIONS;
  for(int k=0;k<count;k++){
    anchors[k]=server_world_station_at[k];
    const server_world_station* station=&server_world_stations[k];
    for(int j=0;j<SERVER_WORLD_STATIONS;j++){
      const server_world_station_layout* old=&previous[j];
      bool same=station->id[0]?old->id[0]&&!strcmp(station->id,old->id):j==k&&!old->id[0]&&old->lat==station->lat&&old->lon==station->lon;
      if(old->valid&&same){server_world_station_at[k].x+=old->offset.x;server_world_station_at[k].y+=old->offset.y;break;}
    }
  }
  for(int k=0;k<count;k++){
    ImVec2* c=&server_world_station_at[k],origin=*c,anchor=anchors[k];
    float dx=anchor.x-c->x,dy=anchor.y-c->y,distance=sqrtf(dx*dx+dy*dy),step=fminf(return_step,distance);
    if(distance>0){ImVec2 closer={c->x+dx/distance*step,c->y+dy/distance*step};if(server_world_station_clear(closer,k,dots,dot_count,gap,2))*c=closer;}
    if(!server_world_station_clear(*c,k,dots,dot_count,gap,0)){
      bool found=false;
      for(float radius=4;!found;radius=radius<256?radius+4:radius*2){
        float best=FLT_MAX;ImVec2 winner=origin;
        for(int sample=0;sample<64;sample++){
          float angle=sample*6.28318530718f/64;ImVec2 candidate={origin.x+sinf(angle)*radius,origin.y-cosf(angle)*radius};
          if(!server_world_station_clear(candidate,k,dots,dot_count,gap,1))continue;
          float ax=candidate.x-anchor.x,ay=candidate.y-anchor.y,score=ax*ax+ay*ay;
          if(score<best){winner=candidate;best=score;found=true;}
        }
        if(found)*c=winner;
      }
    }
    server_world_station_layout* saved=&server_world_station_history[k];saved->valid=true;
    memcpy(saved->id,server_world_stations[k].id,sizeof(saved->id));saved->lat=server_world_stations[k].lat;saved->lon=server_world_stations[k].lon;
    saved->offset=(ImVec2){c->x-anchor.x,c->y-anchor.y};
  }
}

// The player's rough place, a map pin (set before drawing; server_world_pin_hovered says the mouse is on it).
static bool server_world_pin_on, server_world_pin_hovered;
static float server_world_pin_lat, server_world_pin_lon;
static ImVec2 server_world_pin_head;  // where its head was drawn last
// The line from the pin to the selected server: its label in two parts (the ping in its colour, then the distance),
// set before drawing; "" for no line.
static char server_world_line_ping[32], server_world_line_rest[48];
static ImU32 server_world_line_color = 0xffffffff;
// Where each point's dot is drawn (screen), filled by server_world_map.
static ImVec2 server_world_dots[SERVER_WORLD_MAX];
// The view: zoom (1 the whole world) and the place at the middle (degrees).
static float server_world_zoom = 1, server_world_lon = 0, server_world_lat = (WORLD_NORTH + WORLD_SOUTH) * .5f;
// Each point's scatter from its place (degrees), made again when the points change.
static float server_world_dlon[SERVER_WORLD_MAX], server_world_dlat[SERVER_WORLD_MAX];
static uint32_t server_world_scatter_of;

// Whether a place (degrees) is on land: inside one of the outlines (even-odd rule).
static bool server_world_land(float lon, float lat) {
  for (int k = 0; k < WORLD_SHAPES; k++) {
    const float* p = world_shapes[k].points;
    int n = world_shapes[k].count;
    bool inside = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      float xi = p[i * 2], yi = p[i * 2 + 1], xj = p[j * 2], yj = p[j * 2 + 1];
      if ((yi > lat) != (yj > lat) && lon < (xj - xi) * (lat - yi) / (yj - yi) + xi) inside = !inside;
    }
    if (inside) return true;
  }
  return false;
}

static uint32_t server_world_hash(const char* text, uint32_t salt) {
  uint32_t h = 2166136261u ^ salt * 16777619u;
  for (; text && *text; text++) h = (h ^ (uint8_t)*text) * 16777619u;
  h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
  return h;
}

// The scatter: within a radius that grows with how many share the place (by whole degrees), each point at a random
// spot on land, kept a little apart from those already placed. A place in the water (the outlines are coarse) puts
// its servers on the nearest land the tries reach; failing that they stay on it.
static void server_world_scatter(const server_world_point* points, int count) {
  uint32_t sig = 2166136261u ^ (uint32_t)count;
  for (int i = 0; i < count; i++) sig = server_world_hash(points[i].label, sig ^ (uint32_t)(points[i].lat * 1000) ^ (uint32_t)(points[i].lon * 7919));
  if (sig == server_world_scatter_of) return;
  server_world_scatter_of = sig;
  for (int i = 0; i < count; i++) {
    const server_world_point* p = &points[i];
    int shared = 0;
    for (int j = 0; j < count; j++) shared += roundf(points[j].lat) == roundf(p->lat) && roundf(points[j].lon) == roundf(p->lon);
    server_world_dlon[i] = server_world_dlat[i] = 0;
    bool home_land = server_world_land(p->lon, p->lat);
    if (shared < 2 && home_land) continue;
    float reach = .9f + .75f * sqrtf((float)shared), squash = fmaxf(.2f, cosf(p->lat * 3.14159265f / 180));
    bool placed = false;
    for (int round = 0; round < 4 && !placed; round++, reach *= 1.6f)
      for (int attempt = 0; attempt < 40 && !placed; attempt++) {
        uint32_t h = server_world_hash(p->label, (uint32_t)(round * 64 + attempt) + 1);
        float angle = (h & 0xffff) / 65536.f * 6.2831853f, r = reach * sqrtf((h >> 16) / 65536.f);
        float dlon = cosf(angle) * r / squash, dlat = sinf(angle) * r;
        if (!server_world_land(p->lon + dlon, p->lat + dlat)) continue;
        bool crowded = false;
        for (int j = 0; j < i && !crowded && attempt < 30; j++)
          if (roundf(points[j].lat) == roundf(p->lat) && roundf(points[j].lon) == roundf(p->lon)) {
            float ex = (points[j].lon + server_world_dlon[j] - p->lon - dlon) * squash, ey = points[j].lat + server_world_dlat[j] - p->lat - dlat;
            crowded = ex * ex + ey * ey < .35f * .35f * shared / 4 + .05f;
          }
        if (crowded) continue;
        server_world_dlon[i] = dlon;
        server_world_dlat[i] = dlat;
        placed = true;
      }
  }
}

// Keeps the view on the map: never past its edges.
static void server_world_clamp(ImVec2 size, float base) {
  if (server_world_zoom < 1) server_world_zoom = 1;
  if (server_world_zoom > SERVER_WORLD_ZOOM_MAX) server_world_zoom = SERVER_WORLD_ZOOM_MAX;
  float scale = base * server_world_zoom, half_w = size.x * .5f / scale, half_h = size.y * .5f / scale;
  float mid_lat = (WORLD_NORTH + WORLD_SOUTH) * .5f;
  server_world_lon = half_w >= 180 ? 0 : fmaxf(-180 + half_w, fminf(180 - half_w, server_world_lon));
  float span = (WORLD_NORTH - WORLD_SOUTH) * .5f;
  server_world_lat = half_h >= span ? mid_lat : fmaxf(WORLD_SOUTH + half_h, fminf(WORLD_NORTH - half_h, server_world_lat));
}

// The map and its dots, as an item of size. Returns the point under the mouse (-1 for none); clicked / right_clicked
// say that point was clicked this frame (a left click only when the mouse did not drag the map).
static int server_world_map(const char* id, ImVec2 size, const server_world_point* points, int count, int legend_count, const ImU32* legend_colors, const char* const* legend_texts, const char* hint, bool* clicked, bool* right_clicked) {
  if (count > SERVER_WORLD_MAX) count = SERVER_WORLD_MAX;
  if (clicked) *clicked = false;
  if (right_clicked) *right_clicked = false;
  ImGuiIO* io = igGetIO_Nil();
  float base = fminf(size.x / 360, size.y / (WORLD_NORTH - WORLD_SOUTH));
  ImVec2 at;
  igGetCursorScreenPos(&at);
  igInvisibleButton(id, size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
  bool hovered_map = igIsItemHovered(0), active = igIsItemActive();
  // A left click on the map ends this frame (the press began on it); a drag is not a click (dragged, below).
  bool released_here = igIsItemDeactivated() && igIsMouseReleased_Nil(0);
  ImVec2 mouse = io->MousePos, middle = {at.x + size.x * .5f, at.y + size.y * .5f};
  // Zoom about the cursor: the place under it stays under it.
  if (hovered_map && io->MouseWheel != 0) {
    float scale = base * server_world_zoom;
    float lon = server_world_lon + (mouse.x - middle.x) / scale, lat = server_world_lat - (mouse.y - middle.y) / scale;
    server_world_zoom *= powf(1.25f, io->MouseWheel);
    server_world_clamp(size, base);
    scale = base * server_world_zoom;
    server_world_lon = lon - (mouse.x - middle.x) / scale;
    server_world_lat = lat + (mouse.y - middle.y) / scale;
    // While the map is lower than the window it stays centred up and down, so only across is the place kept.
    server_world_clamp(size, base);
  }
  // Dragging moves the map; a press that moved more than a few pixels is a drag, not a click.
  static bool dragged;
  if (igIsItemActivated()) dragged = false;
  if (active && igIsMouseDragging(0, 4)) {
    dragged = true;
    float scale = base * server_world_zoom;
    server_world_lon -= io->MouseDelta.x / scale;
    server_world_lat += io->MouseDelta.y / scale;
  }
  server_world_clamp(size, base);
  float scale = base * server_world_zoom;
#define WORLD_X(lon) (middle.x + ((lon) - server_world_lon) * scale)
#define WORLD_Y(lat) (middle.y - ((lat) - server_world_lat) * scale)
  ImDrawList* draw = igGetWindowDrawList();
  ImVec2 clip_min = at, clip_max = {at.x + size.x, at.y + size.y};
  ImVec2 map_min = {fmaxf(clip_min.x, WORLD_X(-180)), fmaxf(clip_min.y, WORLD_Y(WORLD_NORTH))}, map_max = {fminf(clip_max.x, WORLD_X(180)), fminf(clip_max.y, WORLD_Y(WORLD_SOUTH))};
  ImDrawList_PushClipRect(draw, map_min, map_max, true);
  ImDrawList_AddRectFilled(draw, map_min, map_max, 0xff2a1d14, 6, 0);
  for (int k = 0; k < WORLD_SHAPES; k++) {
    ImVec2 shape[128];
    int n = world_shapes[k].count < 128 ? world_shapes[k].count : 128;
    for (int j = 0; j < n; j++) shape[j] = (ImVec2){WORLD_X(world_shapes[k].points[j * 2]), WORLD_Y(world_shapes[k].points[j * 2 + 1])};
    // The filling wants its outline clockwise on the screen (as the region picker draws it).
    float turn = 0;
    for (int j = 0; j < n; j++) { ImVec2 a = shape[j], b = shape[(j + 1) % n]; turn += a.x * b.y - b.x * a.y; }
    if (turn < 0) for (int j = 0; j < n / 2; j++) { ImVec2 t = shape[j]; shape[j] = shape[n - 1 - j]; shape[n - 1 - j] = t; }
    ImDrawList_AddConcavePolyFilled(draw, shape, n, 0xff4a3a2c);
    ImDrawList_AddPolyline(draw, shape, n, 0xff6f5a46, ImDrawFlags_Closed, 1);
  }
  server_world_scatter(points, count);
  for (int i = 0; i < count; i++) {
    float lat = fmaxf(WORLD_SOUTH, fminf(WORLD_NORTH, points[i].lat + server_world_dlat[i]));
    server_world_dots[i] = (ImVec2){WORLD_X(points[i].lon + server_world_dlon[i]), WORLD_Y(lat)};
  }
#undef WORLD_X
#undef WORLD_Y
  int hovered = -1;
  float best = 8 * 8;
  bool mouse_inside = mouse.x >= map_min.x && mouse.x <= map_max.x && mouse.y >= map_min.y && mouse.y <= map_max.y;
  if (hovered_map && mouse_inside && !(active && dragged))
    for (int i = 0; i < count; i++) {
      float dx = server_world_dots[i].x - mouse.x, dy = server_world_dots[i].y - mouse.y;
      if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; hovered = i; }
    }
  // A double click on the map itself (not on a server, which a quick second click would hit) shows the whole world.
  // Applied next frame: the dots of this one are placed already.
  if (hovered_map && hovered < 0 && igIsMouseDoubleClicked_Nil(0)) { server_world_zoom = 1; server_world_lon = 0; }
  float dot = fminf(6, 4.f + (server_world_zoom - 1) * .25f);
  double now = igGetTime();
  // The stations' places on screen; the selected one's links to its servers, under the dots, with a light running
  // along each from the station.
  for (int k = 0; k < server_world_station_count && k < SERVER_WORLD_STATIONS; k++)
    server_world_station_at[k] = (ImVec2){middle.x + (server_world_stations[k].lon - server_world_lon) * scale, middle.y - (fmaxf(WORLD_SOUTH, fminf(WORLD_NORTH, server_world_stations[k].lat)) - server_world_lat) * scale};
  server_world_spread_stations(server_world_dots, count, dot);
  if (server_world_station_selected >= server_world_station_count) server_world_station_selected = -1;
  if (server_world_station_selected >= 0) {
    const server_world_station* st = &server_world_stations[server_world_station_selected];
    ImVec2 from = server_world_station_at[server_world_station_selected];
    for (int k = 0; k < st->count; k++) {
      int i = st->servers[k];
      if (i < 0 || i >= count) continue;
      ImVec2 to = server_world_dots[i];
      ImDrawList_AddLine(draw, from, to, 0x50ffd040, 1.2f);
      float u = (float)fmod(now * .6 + k * .137, 1.0);
      ImDrawList_AddCircleFilled(draw, (ImVec2){from.x + (to.x - from.x) * u, from.y + (to.y - from.y) * u}, 2.2f, 0xd0ffe080, 8);
    }
  }
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < count; i++) {
      if ((pass == 1) != (points[i].on_top || i == hovered)) continue;
      float r = i == hovered ? dot + 1.5f : dot;
      ImDrawList_AddCircleFilled(draw, server_world_dots[i], r + 1.5f, 0xc0000000, 16);
      if (points[i].unofficial) {
        // A BattleDome: a bigger purple disc with a white "?".
        float big = r + 2.5f;
        ImDrawList_AddCircleFilled(draw, server_world_dots[i], big + 1, 0xc0000000, 20);
        ImDrawList_AddCircleFilled(draw, server_world_dots[i], big, points[i].color, 20);
        float size = big * 1.7f;
        ImVec2 q; ImFont_CalcTextSizeA(&q, igGetFont(), size, FLT_MAX, 0, "?", NULL, NULL);
        ImDrawList_AddText_FontPtr(draw, igGetFont(), size, (ImVec2){server_world_dots[i].x - q.x * .5f, server_world_dots[i].y - q.y * .5f}, 0xffffffff, "?", NULL, 0, NULL);
      } else
      ImDrawList_AddCircleFilled(draw, server_world_dots[i], r, points[i].color, 16);
      if (points[i].selected) ImDrawList_AddCircle(draw, server_world_dots[i], r + 3.5f, 0xffffffff, 20, 2);
      // A search result: a ring that grows and fades, twice a second, over a bright one.
      if (points[i].flash) {
        float u = (float)fmod(now * 1.6, 1.0);
        ImDrawList_AddCircle(draw, server_world_dots[i], r + 3 + u * 14, (ImU32)(230 * (1 - u)) << 24 | 0x0040f0ff, 24, 2.5f);
        ImDrawList_AddCircle(draw, server_world_dots[i], r + 2.5f, 0xff40f0ff, 20, 2);
      }
    }
  // The stations: a datacenter rack each (dark case, three server slots with lights), the selected one ringed.
  server_world_station_hovered = -1;
  for (int k = 0; k < server_world_station_count && k < SERVER_WORLD_STATIONS; k++) {
    ImVec2 c = server_world_station_at[k];
    float w = 11, h = 14;
    bool over = hovered < 0 && hovered_map && mouse_inside && fabsf(mouse.x - c.x) < w + 2 && fabsf(mouse.y - c.y) < h + 2;
    if (over) server_world_station_hovered = k;
    if (k == server_world_station_selected) ImDrawList_AddCircle(draw, c, h + 6, 0xc0ffd040, 32, 2);
    ImDrawList_AddRectFilled(draw, (ImVec2){c.x - w + 1, c.y - h + 2}, (ImVec2){c.x + w + 1, c.y + h + 2}, 0x80000000, 3, 0);
    ImDrawList_AddRectFilled(draw, (ImVec2){c.x - w, c.y - h}, (ImVec2){c.x + w, c.y + h}, over ? 0xff5a4a3a : 0xff3e3229, 3, 0);
    ImDrawList_AddRect(draw, (ImVec2){c.x - w, c.y - h}, (ImVec2){c.x + w, c.y + h}, 0xffa08a74, 3, 0, 1.2f);
    for (int slot = 0; slot < 3; slot++) {
      float y0 = c.y - h + 3 + slot * (h * 2 - 6) / 3, y1 = y0 + (h * 2 - 6) / 3 - 2;
      ImDrawList_AddRectFilled(draw, (ImVec2){c.x - w + 3, y0}, (ImVec2){c.x + w - 3, y1}, 0xff241c16, 1, 0);
      bool blink = fmod(now * (1.3 + slot * .4) + k, 1.0) < .55;
      ImDrawList_AddCircleFilled(draw, (ImVec2){c.x + w - 6, (y0 + y1) * .5f}, 1.6f, blink ? 0xff60ff60 : 0xff206020, 8);
      ImDrawList_AddLine(draw, (ImVec2){c.x - w + 5, (y0 + y1) * .5f}, (ImVec2){c.x + w - 10, (y0 + y1) * .5f}, 0xff6a5a4a, 1);
    }
  }
  // Zoomed in, the dots near the cursor carry the end of their address above them ("98:444": the address's last
  // number and the port), in their port's colour as the IPs list has it (444 diamond, 443 gold, 475 silver), fainter
  // further from the cursor.
  if (server_world_zoom >= 2.5f && hovered_map && mouse_inside && !(active && dragged)) {
    float label_reach = 55 + 6 * server_world_zoom;
    for (int i = 0; i < count; i++) {
      if (i == hovered || !points[i].label) continue;
      float dx = server_world_dots[i].x - mouse.x, dy = server_world_dots[i].y - mouse.y, d = sqrtf(dx * dx + dy * dy);
      if (d > label_reach) continue;
      const char* dot_at = strrchr(points[i].label, '.');
      const char* tail = dot_at ? dot_at + 1 : points[i].label;
      const char* colon = strrchr(points[i].label, ':');
      int port = colon ? atoi(colon + 1) : 0;
      ImU32 rgb = port == 444 ? 0xffffc759 : port == 443 ? 0xff3bbff2 : port == 475 ? 0xffdbccbd : 0xffe6e6e6;
      float alpha = d < label_reach * .5f ? 1 : 1 - (d - label_reach * .5f) / (label_reach * .5f);
      ImVec2 text;
      igCalcTextSize(&text, tail, NULL, false, -1);
      float scale = .8f;
      ImVec2 at = {server_world_dots[i].x - text.x * scale * .5f, server_world_dots[i].y - dot - 4 - text.y * scale};
      ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 2, at.y - 1}, (ImVec2){at.x + text.x * scale + 2, at.y + text.y * scale + 1}, (ImU32)(150 * alpha) << 24, 3, 0);
      ImDrawList_AddText_FontPtr(draw, igGetFont(), igGetFontSize() * scale, at, (rgb & 0x00ffffff) | (ImU32)(255 * alpha) << 24, tail, NULL, 0, NULL);
    }
  }
  if (hovered >= 0 && points[hovered].label) {
    ImVec2 text;
    igCalcTextSize(&text, points[hovered].label, NULL, false, -1);
    ImVec2 label = {server_world_dots[hovered].x + 10, server_world_dots[hovered].y - text.y * .5f};
    // Kept inside the map: to the dot's left near the right edge.
    if (label.x + text.x + 4 > map_max.x) label.x = server_world_dots[hovered].x - 10 - text.x;
    ImDrawList_AddRectFilled(draw, (ImVec2){label.x - 4, label.y - 2}, (ImVec2){label.x + text.x + 4, label.y + text.y + 2}, 0xd0000000, 4, 0);
    ImDrawList_AddText_Vec2(draw, label, 0xffffffff, points[hovered].label, NULL);
  }
  float line = igGetTextLineHeight(), y = map_max.y - (line + 2) * legend_count - 10, x = map_min.x + 10;
  for (int k = 0; k < legend_count; k++) {
    ImDrawList_AddCircleFilled(draw, (ImVec2){x + 5, y + line * .5f}, 4.5f, legend_colors[k], 16);
    ImDrawList_AddText_Vec2(draw, (ImVec2){x + 14, y}, 0xffd8d8d8, legend_texts[k], NULL);
    y += line + 2;
  }
  // The player's rough place: a map pin, its point on the place, a soft shadow under it, a red head with a white hole.
  server_world_pin_hovered = false;
  if (server_world_pin_on) {
    ImVec2 tip = {middle.x + (server_world_pin_lon - server_world_lon) * scale, middle.y - (fmaxf(WORLD_SOUTH, fminf(WORLD_NORTH, server_world_pin_lat)) - server_world_lat) * scale};
    // To the selected server: a line from the pin's point, and in its middle the live ping and the distance.
    for (int i = 0; i < count && (server_world_line_ping[0] || server_world_line_rest[0]); i++) {
      if (!points[i].selected) continue;
      ImVec2 to = server_world_dots[i];
      ImDrawList_AddLine(draw, tip, to, 0x60000000, 4);
      ImDrawList_AddLine(draw, tip, to, 0xe0ffffff, 1.6f);
      // The label in the middle of the part of the line on screen (the line cut to the map's view), none when
      // none of it is.
      float t0 = 0, t1 = 1, dx = to.x - tip.x, dy = to.y - tip.y;
      const float edge_p[4] = {-dx, dx, -dy, dy}, edge_q[4] = {tip.x - map_min.x, map_max.x - tip.x, tip.y - map_min.y, map_max.y - tip.y};
      bool seen_part = true;
      for (int e = 0; e < 4 && seen_part; e++) {
        if (fabsf(edge_p[e]) < 1e-6f) { if (edge_q[e] < 0) seen_part = false; continue; }
        float u = edge_q[e] / edge_p[e];
        if (edge_p[e] < 0) { if (u > t1) seen_part = false; else if (u > t0) t0 = u; }
        else { if (u < t0) seen_part = false; else if (u < t1) t1 = u; }
      }
      if (!seen_part) break;
      ImVec2 a, b;
      igCalcTextSize(&a, server_world_line_ping, NULL, false, -1);
      igCalcTextSize(&b, server_world_line_rest, NULL, false, -1);
      float half = (t0 + t1) * .5f;
      ImVec2 mid = {tip.x + dx * half, tip.y + dy * half}, at = {mid.x - (a.x + b.x) * .5f, mid.y - a.y * .5f};
      at.x = fmaxf(map_min.x + 8, fminf(map_max.x - a.x - b.x - 8, at.x));
      at.y = fmaxf(map_min.y + 6, fminf(map_max.y - a.y - 6, at.y));
      ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 6, at.y - 3}, (ImVec2){at.x + a.x + b.x + 6, at.y + a.y + 3}, 0xe0181210, 5, 0);
      ImDrawList_AddRect(draw, (ImVec2){at.x - 6, at.y - 3}, (ImVec2){at.x + a.x + b.x + 6, at.y + a.y + 3}, 0x60ffffff, 5, 0, 1);
      ImDrawList_AddText_Vec2(draw, at, server_world_line_color, server_world_line_ping, NULL);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + a.x, at.y}, 0xffe6e6e6, server_world_line_rest, NULL);
      break;
    }
    float r = 8, rise = 20;
    ImVec2 head = {tip.x, tip.y - rise};
    server_world_pin_head = head;
    ImDrawList_AddEllipseFilled(draw, (ImVec2){tip.x, tip.y + 1}, (ImVec2){r * .7f, r * .25f}, 0x80000000, 0, 16);
    ImDrawList_AddTriangleFilled(draw, (ImVec2){head.x - r * .82f, head.y + r * .55f}, (ImVec2){head.x + r * .82f, head.y + r * .55f}, tip, 0xff2c2cd9);
    ImDrawList_AddCircleFilled(draw, head, r, 0xff3a3aea, 24);
    ImDrawList_AddCircle(draw, head, r, 0xff1e1ea6, 24, 1.2f);
    ImDrawList_AddCircleFilled(draw, head, r * .38f, 0xffffffff, 16);
    float hx = mouse.x - head.x, hy = mouse.y - head.y;
    server_world_pin_hovered = hovered_map && mouse_inside && hovered < 0 && (hx * hx + hy * hy < r * r * 1.6f || (fabsf(mouse.x - tip.x) < r * .6f && mouse.y > head.y && mouse.y < tip.y));
  }
  if (hint && hint[0]) {
    ImVec2 text;
    igCalcTextSize(&text, hint, NULL, false, -1);
    ImDrawList_AddText_Vec2(draw, (ImVec2){map_max.x - text.x - 10, map_max.y - line - 8}, 0xa0d8d8d8, hint, NULL);
  }
  ImDrawList_PopClipRect(draw);
  // Single clicks (user, 2026-11-06): a server selects it and unselects the station; a station selects it (a second
  // click: unselects) and unselects the server; empty map unselects both. Holding the mouse to move the map is none.
  bool single = released_here && !dragged;
  if (hovered >= 0 && single) {
    if (clicked) *clicked = true;
    server_world_station_selected = -1;
  } else if (server_world_station_hovered >= 0 && single) {
    server_world_station_selected = server_world_station_selected == server_world_station_hovered ? -1 : server_world_station_hovered;
    server_world_unselect_server = true;
  } else if (single) {
    server_world_station_selected = -1;
    server_world_unselect_server = true;
  }
  if (hovered >= 0 && igIsMouseClicked_Bool(1, false) && right_clicked) *right_clicked = true;
  if (igIsMouseReleased_Nil(0)) dragged = false;
  if (hovered_map) igSetMouseCursor(active && dragged ? ImGuiMouseCursor_ResizeAll : hovered >= 0 || server_world_station_hovered >= 0 ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_Arrow);
  return hovered;
}
// Go to a point (the search's Go): zoomed in on its dot, in the middle of the view.
static void server_world_go(const server_world_point* points, int i) {
  server_world_zoom = 8;
  server_world_lon = points[i].lon + server_world_dlon[i];
  server_world_lat = points[i].lat + server_world_dlat[i];
}
// A five-pointed star centred on c, r its outer radius: filled (a favourite) or an outline.
static void server_world_star(ImDrawList* draw, ImVec2 c, float r, ImU32 color, bool filled) {
  ImVec2 p[10];
  for (int k = 0; k < 10; k++) {
    float a = -1.5707963f + k * 3.14159265f / 5, rr = k % 2 ? r * .45f : r;
    p[k] = (ImVec2){c.x + cosf(a) * rr, c.y + sinf(a) * rr + r * .08f};
  }
  if (filled) ImDrawList_AddConcavePolyFilled(draw, p, 10, color);
  ImDrawList_AddPolyline(draw, p, 10, color, ImDrawFlags_Closed, filled ? 1 : 1.6f);
}
#endif
