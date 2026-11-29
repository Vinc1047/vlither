// Pepe Run's scenes (included by pepe_run.c): the Meadow it starts in, then Desert, City, Highway and Farmland, one
// after another at random once the road has run for a long while (tuning.scene_distance). Each has its own ground,
// its own things by the road (the same kinds of hazard: two small ones to jump, a tall one, a box to run over, a pit
// and a creature that comes at him), its own background, and how hilly it is.
// The cellar is the kidnapper van's dungeon: a scene of its own, never one the road changes into.
enum { SCENE_MEADOW, SCENE_DESERT, SCENE_CITY, SCENE_HIGHWAY, SCENE_FARM, SCENES, SCENE_CELLAR = SCENES, ALL_SCENES };
static const char* const cactus_art[] = {"..q....", "..qQ...", "q.qQ...", "qQqQ..q", "qQqQ.qQ", "qqqQ.qQ", ".qqQqqQ", "..qQqq.", "..qQ...", "..qQ...", "..qQ...", "..qQ...", "..qQ...", ".DDDD.."};
static const char* const skull_art[] = {".wwwww..", "wwwwwww.", "wnwwnww.", "wwwwwww.", ".wnwnw..", ".wwwww.."};
static const char* const bush_art[] = {"..b..b....", ".b.bb.b.b.", "b.bbbbb.b.", ".bbKbbbb..", "..bbKbb...", "...KKK...."};
static const char* const sandstone_art[] = {"dddddddddddd", "dDdddddddDdd", "dddddDdddddd", "DDDDDDDDDDDD", "dddDddddddDd", "dddddddDdddd", "ddDddddddddd", "DDDDDDDDDDDD"};
static const char* const hydrant_art[] = {"..rr..", ".rrrr.", "..rr..", "rrrrrr", ".rrrr.", ".rRrr.", ".rrrr.", ".rRrr.", ".rrrr.", "RRRRRR"};
static const char* const bag_art[] = {"....nn....", "...nen....", "..nnnnn...", ".nnennnn..", "nnnnnnenn.", "nennnnnnn.", ".nnnnnnn.."};
static const char* const dumpster_art[] = {".QQQQQQQQQQQQQQ.", "QQQQQQQQQQQQQQQQ", "qqqqqqqqqqqqqqqq", "qQqqqqqqqqqqqqQq", "qqqqqqqqqqqqqqqq", "qqqqqqqqqqqqqqqq", "qQqqqqqqqqqqqqQq", "qqqqqqqqqqqqqqqq", "qqqqqqqqqqqqqqqq", ".nn..........nn.", ".nn..........nn."};
static const char* const pigeon_art[] = {"....ll..", "...lnly.", ".lllll..", "lleeel..", ".llll...", "..y.y..."};
static const char* const tire_art[] = {"..nnnn..", ".nnnnnn.", "nnneennn", "nne..enn", "nne..enn", "nnneennn", ".nnnnnn.", "..nnnn.."};
static const char* const barrier_art[] = {"wwrrwwrrwwrrww", "wwrrwwrrwwrrww", "rrwwrrwwrrwwrr", "rrwwrrwwrrwwrr", ".e..........e.", ".e..........e.", ".e..........e.", "eee........eee"};
static const char* const car_art[] = {"......rrrrrrrrrr..........", ".....rvvvvrvvvvvr.........", "....rvvvvvrvvvvvvr........", "..rrrrrrrrrrrrrrrrrrrrr...", ".rrrrrrrrrrrrrrrrrrrrrrrr.", "rrwrrrrrrrrrrrrrrrrrrrrrwr", "rrrrrrrrrrrrrrrrrrrrrrrrrr", "rrrrnnnrrrrrrrrrrrnnnrrrrr", "...nnenn..........nnenn...", "...nelen..........nelen...", "....nnn............nnn...."};
static const char* const pumpkin_art[] = {"....Q....", "..oo.oo..", ".ooaoaoo.", "oooaooaoo", "oooaooaoo", ".ooaoaoo.", "..ooooo.."};
static const char* const fence_art[] = {"c....c....c...", "cc...cc...cc..", "cccccccccccccc", "cK...cK...cK..", "cccccccccccccc", "cK...cK...cK..", "cK...cK...cK..", "cK...cK...cK..", "cK...cK...cK.."};
static const char* const hay_art[] = {"..hhhhhhhhhh..", ".hHhhhhhhhHhh.", "hhhhhHhhhhhhhh", "hhKhhhhhhhKhhh", "hhhhhhhHhhhhhh", "hhhHhhhhhhhhHh", "hhKhhhhhhhKhhh", "hhhhhhHhhhhhhh", ".hhhHhhhhhhhh.", "..HHHHHHHHHH.."};
static const char* const chicken_art[] = {"..rr....", ".wwww...", ".wnwwy..", "..wwww..", "wwwwwww.", "wwwwwww.", ".wwwww..", "..y.y..."};

// One thing by the road: its art (rows tall, columns wide), or a creature's.
typedef struct scene_art { const char* const* rows; int count; } scene_art;
#define ART(a) {a, (int)(sizeof(a) / sizeof(a[0]))}
typedef struct scene {
  const char* name;
  scene_art small1, small2, tall, box;   // two small ones to jump, a tall one, a box to run over
  rgb grass, grass_light, dirt, dirt_dark, pit;  // the ground's top, its specks, the earth under it, the pit's fill
  float hills;                            // how hilly (1 the Meadow's), 0: flat
  float creature_speed;                   // its creature: how fast it comes at him (Joe comes everywhere)
} scene;
// The cellar (the kidnapper's dungeon): a barrel, bones, an iron spike rack, a cage to run over.
static const char* const barrel_art[] = {".KKKKKK.", "KccccccK", "eeeeeeee", "KccccccK", "KccccccK", "eeeeeeee", "KccccccK", ".KKKKKK."};
static const char* const bones_art[] = {"w......w", "ww....ww", ".wwwwww.", "ww....ww", "w......w"};
static const char* const spikes_art[] = {"..l...l...l..", ".lsl.lsl.lsl.", ".lsl.lsl.lsl.", "lslllslllslll", "eeeeeeeeeeeee", "e...e...e...e", "eeeeeeeeeeeee"};
static const char* const cage_art[] = {"eeeeeeeeeeee", "e.e.e.e.e.ee", "e.e.e.e.e.ee", "e.e.e.e.e.ee", "e.e.e.e.e.ee", "e.e.e.e.e.ee", "e.e.e.e.e.ee", "e.e.e.e.e.ee", "eeeeeeeeeeee"};
static const char* const rat_art[] = {"......gg..", ".gggggggwg", "gggggggggn", "nggggggg..", "..g...g..."};
static const char* const door_art[] = {"KKKKKKKKKK", "KccKccKccK", "KccKccKccK", "KccKccKccK", "KccKccKccK", "KccKccKzcK", "KccKccKccK", "KccKccKccK", "KccKccKccK", "KccKccKccK", "KKKKKKKKKK"};

static const scene scenes[ALL_SCENES] = {
  {"Meadow", ART(banana_art), ART(rock_art), ART(cone_art), ART(crate_art), {104, 178, 74}, {150, 214, 104}, {178, 132, 86}, {140, 100, 62}, {60, 140, 220}, 1, 0},
  {"Desert", ART(skull_art), ART(bush_art), ART(cactus_art), ART(sandstone_art), {232, 206, 150}, {200, 170, 110}, {214, 180, 120}, {180, 146, 92}, {170, 130, 70}, 1.25f, 120},
  {"City", ART(bag_art), ART(cone_art), ART(hydrant_art), ART(dumpster_art), {170, 170, 176}, {200, 200, 206}, {80, 82, 88}, {60, 62, 68}, {26, 26, 30}, 0, 70},
  {"Highway", ART(tire_art), ART(cone_art), ART(barrier_art), ART(car_art), {62, 64, 70}, {240, 220, 90}, {52, 54, 60}, {40, 42, 46}, {20, 20, 24}, 0, 260},
  {"Farmland", ART(pumpkin_art), ART(rock_art), ART(fence_art), ART(hay_art), {120, 170, 70}, {160, 200, 100}, {130, 90, 55}, {104, 70, 42}, {110, 80, 50}, .8f, 140},
  {"Cellar", ART(barrel_art), ART(bones_art), ART(spikes_art), ART(cage_art), {78, 72, 66}, {104, 96, 88}, {46, 42, 40}, {30, 28, 26}, {14, 12, 18}, 0, 180},
};

// The background of a scene (behind the road, going by at a third of its pace), alpha fading it in and out at
// a change of scene. min: the world's origin; width: the view in units.
static void scene_backdrop(ImDrawList* draw, int which, ImVec2 min, float s, float width, float alpha) {
  if (alpha <= 0 || which == SCENE_MEADOW) return;
  float pace = .3f, horizon = GROUND;
  int a = (int)(255 * alpha);
  // From behind him to past the right edge: what comes into view is there before it does (no popping in).
  float spacing = which == SCENE_CITY ? 60 : which == SCENE_HIGHWAY ? 160 : 260;
  for (int k = -2 - (int)(view_behind / spacing); k < 3 + (int)((width + 120) / spacing); k++) {
    float base = floorf(run.dist * pace / spacing) + k;
    unsigned h = (unsigned)(int)base * 2654435761u + (unsigned)which * 97u;
    float x = base * spacing - run.dist * pace + (h % 40), sx = min.x + x * s;
    if (x > width + 120 || x < -view_behind - 160) continue;
    switch (which) {
      case SCENE_DESERT: {
        // Mesas far off, and now and then a cactus nearer.
        float w = 90 + h % 80, tall = 22 + (h >> 8) % 30;
        ImVec2 q[4] = {{sx, min.y + horizon * s}, {sx + 14 * s, min.y + (horizon - tall) * s}, {sx + (w - 14) * s, min.y + (horizon - tall) * s}, {sx + w * s, min.y + horizon * s}};
        ImDrawList_AddConvexPolyFilled(draw, q, 4, tinted(COL(204, 140, 100, a / 2)));
        if (h % 3 == 0) pixel_art(draw, cactus_art, 14, sx + (w + 20) * s, min.y + (horizon - 14 * 1.4f) * s, 1.4f * s, alpha * .7f, 0, 0);
        break;
      }
      case SCENE_CITY: {
        // The skyline: towers of all heights, their windows lit at night.
        float w = 34 + h % 22, tall = 40 + (h >> 7) % 70;
        ImVec2 lo = {sx, min.y + (horizon - tall) * s}, hi = {sx + w * s, min.y + horizon * s};
        ImDrawList_AddRectFilled(draw, lo, hi, tinted(COL(70 + h % 30, 76 + h % 30, 92 + h % 30, a * 3 / 4)), 0, 0);
        for (float wy = 6; wy < tall - 6; wy += 9)
          for (float wx = 5; wx < w - 6; wx += 8) {
            unsigned lit = (unsigned)(wx * 7 + wy * 13) + h;
            if (lit % 3) continue;
            ImU32 c = light.night > .3f ? COL(255, 220, 130, (int)(a * light.night * .9f)) : COL(160, 200, 230, a / 3);
            ImDrawList_AddRectFilled(draw, (ImVec2){lo.x + wx * s, lo.y + wy * s}, (ImVec2){lo.x + (wx + 3) * s, lo.y + (wy + 4) * s}, c, 0, 0);
          }
        break;
      }
      case SCENE_HIGHWAY: {
        // Lamp posts along the road, their lamps on at night; a sign board now and then.
        float top = horizon - 70;
        ImDrawList_AddRectFilled(draw, (ImVec2){sx, min.y + top * s}, (ImVec2){sx + 2 * s, min.y + horizon * s}, tinted(COL(90, 96, 104, a)), 0, 0);
        ImDrawList_AddRectFilled(draw, (ImVec2){sx, min.y + top * s}, (ImVec2){sx + 14 * s, min.y + (top + 2) * s}, tinted(COL(90, 96, 104, a)), 0, 0);
        ImDrawList_AddRectFilled(draw, (ImVec2){sx + 11 * s, min.y + (top + 2) * s}, (ImVec2){sx + 15 * s, min.y + (top + 4) * s}, light.night > .3f ? COL(255, 236, 160, a) : COL(200, 200, 200, a), 0, 0);
        if (light.night > .3f) ImDrawList_AddCircleFilled(draw, (ImVec2){sx + 13 * s, min.y + (top + 8) * s}, 14 * s, COL(255, 230, 150, (int)(40 * light.night * alpha)), 20);
        if (h % 4 == 0) { ImDrawList_AddRectFilled(draw, (ImVec2){sx + 40 * s, min.y + (horizon - 52) * s}, (ImVec2){sx + 80 * s, min.y + (horizon - 36) * s}, tinted(COL(40, 120, 70, a)), 2 * s, 0);
                          ImDrawList_AddRectFilled(draw, (ImVec2){sx + 58 * s, min.y + (horizon - 36) * s}, (ImVec2){sx + 61 * s, min.y + horizon * s}, tinted(COL(90, 96, 104, a)), 0, 0); }
        break;
      }
      case SCENE_FARM: {
        // A barn, a silo, a windmill turning.
        int kind = h % 3;
        if (kind == 0) {
          ImDrawList_AddRectFilled(draw, (ImVec2){sx, min.y + (horizon - 34) * s}, (ImVec2){sx + 46 * s, min.y + horizon * s}, tinted(COL(170, 50, 40, a)), 0, 0);
          ImDrawList_AddTriangleFilled(draw, (ImVec2){sx - 4 * s, min.y + (horizon - 34) * s}, (ImVec2){sx + 50 * s, min.y + (horizon - 34) * s}, (ImVec2){sx + 23 * s, min.y + (horizon - 52) * s}, tinted(COL(120, 34, 28, a)));
          ImDrawList_AddRectFilled(draw, (ImVec2){sx + 17 * s, min.y + (horizon - 18) * s}, (ImVec2){sx + 29 * s, min.y + horizon * s}, tinted(COL(240, 230, 210, a)), 0, 0);
        } else if (kind == 1) {
          ImDrawList_AddRectFilled(draw, (ImVec2){sx, min.y + (horizon - 50) * s}, (ImVec2){sx + 16 * s, min.y + horizon * s}, tinted(COL(180, 186, 190, a)), 0, 0);
          ImDrawList_AddCircleFilled(draw, (ImVec2){sx + 8 * s, min.y + (horizon - 50) * s}, 8 * s, tinted(COL(150, 156, 160, a)), 16);
        } else {
          ImVec2 hub = {sx + 10 * s, min.y + (horizon - 52) * s};
          ImDrawList_AddTriangleFilled(draw, (ImVec2){sx + 4 * s, min.y + horizon * s}, (ImVec2){sx + 16 * s, min.y + horizon * s}, hub, tinted(COL(230, 230, 230, a)));
          float turn = (float)igGetTime() * .8f;
          for (int b = 0; b < 4; b++) { float ang = turn + b * PI_F * .5f; ImDrawList_AddLine(draw, hub, (ImVec2){hub.x + cosf(ang) * 20 * s, hub.y + sinf(ang) * 20 * s}, tinted(COL(240, 240, 240, a)), 3 * s); }
        }
        break;
      }
    }
  }
}
