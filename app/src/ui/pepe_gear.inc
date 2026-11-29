// Pepe Run (pepe_run.c): the vehicles and what flies in the lower stratosphere (pixel art, as the road), the pictures
// (tools/make_pepe_run_art2.py: the coin, weapons, rides, pets, the Patty Wagon, the kidnapper van, the broken-down
// family, hats and accessories cut from Pepe emojis), the wallet (coins, upgrades, rides, pets, the store, stats,
// daily challenges; saved with the account), and where on Pepe each thing goes in every frame of his sprites.
#include "pepe_art2.inc"
#include "pepe_art3.inc"
#include "pepe_rig.inc"

// ---- pixel art of the road -------------------------------------------------------------------------------------------
// A semi truck (facing right; drawn turned, as it drives at him).
static const char* const truck_art[] = {"eeeeeeeeeeeeeeeeeeeeeeeeeeeeeee...............", "elllllllslllllllslllllllsllllle...............", "elllllllslllllllslllllllsllllle..RRRRRRRR.....", "elllllllslllllllslllllllsllllle..RRRRRRRRRrrrr", "elllllllslllllllslllllllsllllle..rrRRRrRvvvvvr", "elllllllslllllllslllllllsllllle..rrRrRrRvvvvvr", "euuuuuuuuuuuuuuuuuuuuuuuuuuuuue..rrRrRrRvvvvvr", "euuuuuuuuuuuuuuuuuuuuuuuuuuuuue..rrRrRrRvvvvvr", "ellllllllllllllllllllllllllllle..rrRrRrrrrrrrw", "ellllllllllllllllllllllllllllle..rrRRRrrrrrrrs", "elllllllllllllllllllllllllllllennrrrrrrrrrrrrs", "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeennrrrrrrrrrrrrs", "nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn", "...nnn...nnn...........nnn.........nnn...nnn..", "..nnenn.nnenn.........nnenn.......nnenn.nnenn.", "...nnn...nnn...........nnn.........nnn...nnn.."};
#define TRUCK_ROWS 16
// An airliner (facing right; drawn turned, flying at him) and a bird's two wing beats.
static const char* const plane_art[] = {"uu............................", "uuu...........................", "ulllllllllllllllllllllllll....", "llvlvlvlvlvlvlvlvlvlvlvlvlll..", "llllllllllllllllllllllllllllvv", ".eeeeeeeelllllllllllllllllll..", "..........lluuuuuul...........", "............uuuuu............."};
#define PLANE_ROWS 8
static const char* const bird_up_art[] = {"x.....x", ".x...x.", "..xxx..", "...x..."};
static const char* const bird_down_art[] = {".......", "..xxx..", ".x...x.", "x.....x"};
// The Pepe Coin while its picture loads.
static const char* const coin_art[] = {"..ZZZZZ..", ".ZzzzzzZ.", "ZzzqqqzzZ", "ZzqqqqqzZ", "ZzqwqwqzZ", "ZzqqqqqzZ", "ZzzRRRzzZ", ".ZzzzzzZ.", "..ZZZZZ.."};
// The flag of a checkpoint.
static const char* const flag_art[] = {"nwnwnw", "wnwnwn", "nwnwnw", "wnwnwn", "k.....", "k.....", "k.....", "k.....", "k.....", "k....."};
// ---- pictures (any size, one frame) ----------------------------------------------------------------------------------
typedef struct picture { uint32_t* pixels; int w, h; bool loaded, failed; } picture;
static void picture_load(picture* p, const char* path) {
  if (p->loaded || p->failed) return;
  int w = 0, h = 0, n = 0;
  unsigned char* data = stbi_load(path, &w, &h, &n, 4);
  if (!data || w < 1 || h < 1 || w > 512 || h > 512) { stbi_image_free(data); p->failed = true; return; }
  p->pixels = (uint32_t*)data; p->w = w; p->h = h; p->loaded = true;
}
// The side-view art (tools/make_pepe_run_art3.py): pets and the ostrich as a body and a leg (the game walks them),
// the bicycle's frame and its wheel (the game turns it).
enum { PIC_COIN, PIC_KNIFE, PIC_MACHETE, PIC_PISTOL, PIC_UZI, PIC_RIFLE, PIC_SHIBA, PIC_SHIBA_LEG, PIC_DOGGO, PIC_DOGGO_LEG, PIC_KITTEN, PIC_KITTEN_LEG,
       PIC_BIKE_FRAME, PIC_BIKE_WHEEL, PIC_OSTRICH, PIC_OSTRICH_LEG,
       PIC_WAGON, PIC_VAN, PIC_FAMILY_CAR, PIC_FAMILY_LEFT, PIC_FAMILY_GRILL, PIC_FAMILY_RIGHT,
       PIC_HAT_FEDORA, PIC_HAT_COWBOY, PIC_HAT_VIKING, PIC_HAT_WIZARD, PIC_HAT_CROWN,
       PIC_ACC_SUNGLASSES, PIC_ACC_PARTYSHADES, PIC_ACC_MUSTACHE, PIC_ACC_HEADPHONES, PIC_ACC_BEARHOOD, PICS };
static picture pictures[PICS];
static picture* pic(int which) {
  static const char* const names[PICS] = {"pepe_coin", "weapon_knife", "weapon_machete", "weapon_pistol", "weapon_uzi", "weapon_rifle",
    "pet_shiba_body", "pet_shiba_leg", "pet_doggo_body", "pet_doggo_leg", "pet_kitten_body", "pet_kitten_leg", "bike_frame", "bike_wheel", "ostrich_body", "ostrich_leg",
    "wagon_side", "van_side", "family_car_side", "family_left", "family_grill", "family_right",
    "hat_fedora", "hat_cowboy", "hat_viking", "hat_wizard", "hat_crown", "acc_sunglasses", "acc_partyshades", "acc_mustache", "acc_headphones", "acc_bearhood"};
  char path[96];
  snprintf(path, sizeof(path), "app/res/minigame/%s.png", names[which]);
  picture_load(&pictures[which], path);
  return pictures[which].loaded ? &pictures[which] : NULL;
}
// A picture in lo..hi (turned: mirrored left to right), in the light of the hour. False while it is not there.
static bool pic_draw(ImDrawList* draw, int which, ImVec2 lo, ImVec2 hi, float alpha, bool turned) {
  picture* p = pic(which);
  if (!p) return false;
  ImU32 c = col(light.tint, alpha);
  if (turned) return picture_atlas_draw_quad(draw, p->pixels, p->w, p->h, (ImVec2){hi.x, lo.y}, lo, (ImVec2){lo.x, hi.y}, hi, c);
  return picture_atlas_draw_quad(draw, p->pixels, p->w, p->h, lo, (ImVec2){hi.x, lo.y}, hi, (ImVec2){lo.x, hi.y}, c);
}
// Its height for a width (or 1:1 while it loads).
static float pic_aspect(int which) { picture* p = pic(which); return p ? (float)p->h / p->w : 1; }
// A picture turned about a point (its grip): the point at at, the picture size wide, by angle (radians).
static bool pic_draw_turned(ImDrawList* draw, int which, ImVec2 at, float gx, float gy, float width, float angle, float alpha) {
  picture* p = pic(which);
  if (!p) return false;
  float height = width * p->h / p->w, c = cosf(angle), s = sinf(angle);
  ImVec2 corner[4]; float u[4] = {0, 1, 1, 0}, v[4] = {0, 0, 1, 1};
  for (int k = 0; k < 4; k++) { float dx = (u[k] - gx) * width, dy = (v[k] - gy) * height; corner[k] = (ImVec2){at.x + dx * c - dy * s, at.y + dx * s + dy * c}; }
  return picture_atlas_draw_quad(draw, p->pixels, p->w, p->h, corner[0], corner[1], corner[2], corner[3], col(light.tint, alpha));
}

// ---- the shop's things ---------------------------------------------------------------------------------------------------
// Upgrades, each with its levels: shoes (faster), pants (a little higher jumps), shirt (further jumps), hat (more
// coins), the weapon (knife -> machete -> pistol -> Uzi -> rifle), ammunition, jetpack fuel, the coin magnet.
enum { UPG_SHOES, UPG_PANTS, UPG_SHIRT, UPG_HAT, UPG_WEAPON, UPG_AMMO, UPG_FUEL, UPG_MAGNET, UPGRADES };
#define MAX_LEVELS 7
static const int upgrade_max[UPGRADES] = {5, 5, 5, 5, 4, 6, 7, 5};
static const int upgrade_price[UPGRADES][MAX_LEVELS] = {{100, 250, 500, 900, 1500}, {100, 250, 500, 900, 1500}, {120, 300, 600, 1000, 1600}, {80, 200, 400, 800, 1400},
  {150, 400, 900, 1600}, {100, 180, 300, 450, 650, 900}, {60, 120, 200, 320, 480, 700, 950}, {80, 180, 350, 600, 1000}};
static const float bonus_per_level[UPGRADES] = {.04f, .015f, .05f, .10f, 0, 0, 0, 0};
static const float magnet_reach[6] = {0, 40, 70, 100, 140, 180};
// The colours of each level: shoes, pants, shirt (the hats are pictures).
static const ImU32 shoe_colors[5] = {COL(120, 78, 40, 255), COL(220, 50, 60, 255), COL(60, 120, 230, 255), COL(240, 240, 240, 255), COL(250, 200, 50, 255)};
static const ImU32 pants_colors[5] = {COL(150, 110, 70, 255), COL(60, 90, 160, 255), COL(40, 40, 46, 255), COL(200, 40, 50, 255), COL(240, 190, 40, 255)};
static const ImU32 shirt_colors[5] = {COL(236, 236, 230, 255), COL(50, 90, 210, 255), COL(220, 50, 60, 255), COL(40, 160, 90, 255), COL(245, 195, 40, 255)};
static const int hat_pics[5] = {PIC_HAT_FEDORA, PIC_HAT_COWBOY, PIC_HAT_VIKING, PIC_HAT_WIZARD, PIC_HAT_CROWN};
// Weapons: knife, machete (melee: one stab, two cuts), pistol (1 shot, up to 3), Uzi and rifle (3 shots, up to 9).
enum { WEAPON_KNIFE, WEAPON_MACHETE, WEAPON_PISTOL, WEAPON_UZI, WEAPON_RIFLE, WEAPONS };
static const int weapon_pics[WEAPONS] = {PIC_KNIFE, PIC_MACHETE, PIC_PISTOL, PIC_UZI, PIC_RIFLE};
static const float weapon_grip[WEAPONS][2] = {{ART3_KNIFE}, {ART3_MACHETE}, {ART3_PISTOL}, {ART3_UZI}, {ART3_RIFLE}};
static const float weapon_length[WEAPONS] = {17, 24, 18, 21, 30};     // drawn this wide (units)
static const float weapon_range[WEAPONS] = {0, 0, 260, 320, 430};     // guns: how far ahead they shoot
static const float weapon_cooldown[WEAPONS] = {0, 0, .55f, .14f, .3f};
// Accessories (bought once each, worn one at a time; for the look): from Pepe emojis.
#define ACCESSORIES 5
static const int accessory_pics[ACCESSORIES] = {PIC_ACC_SUNGLASSES, PIC_ACC_PARTYSHADES, PIC_ACC_MUSTACHE, PIC_ACC_HEADPHONES, PIC_ACC_BEARHOOD};
static const int accessory_price[ACCESSORIES] = {150, 200, 200, 250, 300};
// Where each hat and accessory sits: the head's middle and top in it (fractions), the head's width (of its width).
static const float hat_anchor[5][3] = {{ANCHOR_HAT_FEDORA_HEAD}, {ANCHOR_HAT_COWBOY_HEAD}, {ANCHOR_HAT_VIKING_HEAD}, {ANCHOR_HAT_WIZARD_HEAD}, {ANCHOR_HAT_CROWN_HEAD}};
static const float accessory_anchor[ACCESSORIES][3] = {{ANCHOR_ACC_SUNGLASSES_HEAD}, {ANCHOR_ACC_PARTYSHADES_HEAD}, {ANCHOR_ACC_MUSTACHE_HEAD}, {ANCHOR_ACC_HEADPHONES_HEAD}, {ANCHOR_ACC_BEARHOOD_HEAD}};
// Rides (the power-up): the goose (all-round), the bicycle (fast, long), the ostrich (big jumps, kicks Joe away).
enum { RIDE_GOOSE, RIDE_BICYCLE, RIDE_OSTRICH, RIDES };
static const int ride_price[RIDES] = {0, 400, 600};
// Pets, each with a perk: the goose (saves him once a run), the shiba (barks Joe away), the doggo (fetches road
// coins), the kitten (more coins at checkpoints).
enum { PET_GOOSE, PET_SHIBA, PET_DOGGO, PET_KITTEN, PETS };
static const int pet_price[PETS] = {300, 450, 400, 350};
// The store: bought now, for the next run (a heart also right away after a fall).
enum { STORE_HEART, STORE_WEAPON, STORE_RIDE, STORE_JETPACK, STORE_ITEMS };
static const int store_price[STORE_ITEMS] = {120, 60, 100, 120};
static const int store_max[STORE_ITEMS] = {MAX_HEARTS, 1, 1, 1};
// Stats, kept with the account.
enum { STAT_RUNS, STAT_DISTANCE, STAT_JOES, STAT_ROOFS, STAT_CHECKPOINTS, STAT_ROAD_COINS, STAT_SECONDS, STAT_ESCAPES, STAT_PLANETS, STAT_SHOTS, STATS };
// Daily challenges: three a day (UTC), each a kind and a tier (its target and its coins).
enum { CH_ROAD_COINS, CH_JOES, CH_ROOFS, CH_SCORE, CH_CHECKPOINTS, CH_PLANETS, CH_ESCAPE, CH_SHOTS, CH_KINDS };
static const int challenge_base[CH_KINDS] = {40, 3, 3, 400, 5, 1, 1, 5};

// What he has. rev: the save's revision (newer wins between this game, the account and the website); account: whose.
static struct {
  int coins; long long earned; int level[UPGRADES];
  int accessory, accessories, ride, rides, pet, pets, stock[STORE_ITEMS]; bool shop_seen;
  long long stats[STATS];
  struct { int day, kind[3], tier[3], progress[3], done[3]; } daily;
  long long rev; unsigned account; bool dirty;
} wallet = {.accessory = -1, .rides = 1, .pet = -1};
static int price_of(int base) { return (int)fmaxf(1, roundf(base * tuning.price_scale)); }
static void wallet_changed(void) { wallet.rev++; wallet.dirty = true; }

// The wallet as JSON (flat: numbers and lists of numbers), and back.
static int wallet_json(char* out, int size) {
  int n = snprintf(out, size, "{\"coins\":%d,\"earned\":%lld,\"level\":[", wallet.coins, wallet.earned);
#define LIST(array, count) for (int i = 0; i < (count) && n < size; i++) n += snprintf(out + n, size - n, "%s%lld", i ? "," : "", (long long)(array)[i]);
  LIST(wallet.level, UPGRADES)
  n += snprintf(out + n, size - n, "],\"acc\":%d,\"accs\":%d,\"ride\":%d,\"rides\":%d,\"pet\":%d,\"pets\":%d,\"seen\":%d,\"stock\":[", wallet.accessory, wallet.accessories, wallet.ride, wallet.rides, wallet.pet, wallet.pets, wallet.shop_seen ? 1 : 0);
  LIST(wallet.stock, STORE_ITEMS)
  n += snprintf(out + n, size - n, "],\"stats\":[");
  LIST(wallet.stats, STATS)
  n += snprintf(out + n, size - n, "],\"day\":%d,\"dkind\":[", wallet.daily.day);
  LIST(wallet.daily.kind, 3)
  n += snprintf(out + n, size - n, "],\"dtier\":[");
  LIST(wallet.daily.tier, 3)
  n += snprintf(out + n, size - n, "],\"dprog\":[");
  LIST(wallet.daily.progress, 3)
  n += snprintf(out + n, size - n, "],\"ddone\":[");
  LIST(wallet.daily.done, 3)
#undef LIST
  if (n < size) n += snprintf(out + n, size - n, "]}");
  return n;
}
static bool json_number(const char* json, const char* key, long long* out) {
  char pattern[24]; snprintf(pattern, sizeof(pattern), "\"%s\":", key);
  const char* at = strstr(json, pattern);
  if (!at) return false;
  char* end; long long v = strtoll(at + strlen(pattern), &end, 10);
  if (end == at + strlen(pattern)) return false;
  *out = v; return true;
}
static int json_list(const char* json, const char* key, long long* out, int count) {
  char pattern[24]; snprintf(pattern, sizeof(pattern), "\"%s\":[", key);
  const char* at = strstr(json, pattern);
  if (!at) return 0;
  at += strlen(pattern);
  int n = 0;
  while (n < count && *at && *at != ']') { char* end; out[n++] = strtoll(at, &end, 10); if (end == at) break; at = end; while (*at == ',' || *at == ' ') at++; }
  return n;
}
static int clampi(long long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }
static void wallet_from_json(const char* json) {
  long long v, list[16];
  if (json_number(json, "coins", &v)) wallet.coins = clampi(v, 0, 2000000000);
  if (json_number(json, "earned", &v)) wallet.earned = v < 0 ? 0 : v;
  int n = json_list(json, "level", list, UPGRADES);
  for (int i = 0; i < n; i++) wallet.level[i] = clampi(list[i], 0, upgrade_max[i]);
  if (json_number(json, "accs", &v)) wallet.accessories = (int)(v & 31);
  if (json_number(json, "acc", &v)) wallet.accessory = clampi(v, -1, ACCESSORIES - 1);
  if (json_number(json, "rides", &v)) wallet.rides = (int)(v & 7) | 1;
  if (json_number(json, "ride", &v)) wallet.ride = clampi(v, 0, RIDES - 1);
  if (json_number(json, "pets", &v)) wallet.pets = (int)(v & 15);
  if (json_number(json, "pet", &v)) wallet.pet = clampi(v, -1, PETS - 1);
  if (json_number(json, "seen", &v)) wallet.shop_seen = v == 1;
  n = json_list(json, "stock", list, STORE_ITEMS);
  for (int i = 0; i < n; i++) wallet.stock[i] = clampi(list[i], 0, store_max[i]);
  n = json_list(json, "stats", list, STATS);
  for (int i = 0; i < n; i++) wallet.stats[i] = list[i] < 0 ? 0 : list[i];
  if (json_number(json, "day", &v)) wallet.daily.day = (int)v;
  n = json_list(json, "dkind", list, 3); for (int i = 0; i < n; i++) wallet.daily.kind[i] = clampi(list[i], 0, CH_KINDS - 1);
  n = json_list(json, "dtier", list, 3); for (int i = 0; i < n; i++) wallet.daily.tier[i] = clampi(list[i], 0, 2);
  n = json_list(json, "dprog", list, 3); for (int i = 0; i < n; i++) wallet.daily.progress[i] = clampi(list[i], 0, 1000000);
  n = json_list(json, "ddone", list, 3); for (int i = 0; i < n; i++) wallet.daily.done[i] = list[i] == 1;
  if (wallet.accessory >= 0 && !(wallet.accessories >> wallet.accessory & 1)) wallet.accessory = -1;
  if (!(wallet.rides >> wallet.ride & 1)) wallet.ride = RIDE_GOOSE;
  if (wallet.pet >= 0 && !(wallet.pets >> wallet.pet & 1)) wallet.pet = -1;
}

// ---- where things go on him ------------------------------------------------------------------------------------------
// For each frame of a sprite (or a picture), in its pixels: the top of his head and its middle and width, his brow
// (the lamp), his front hand (the weapon), his back (the jetpack), his feet (back, front), his body's top and height.
// eye_*: his eyes (their whites), lip_*: his lips (where a mustache goes); head_*: his head's box (to the bottom of
// his eyes), which hats sit on; the jetpack hangs behind his head.
typedef struct body_marks { float head_x, head_top, head_w, head_h, brow_x, brow_y, hand_x, hand_y, back_x, back_y, foot_x[2], foot_y[2], top, height;
                            float eye_x0, eye_x1, eye_y0, eye_y1, lip_x0, lip_x1, lip_y; bool found; } body_marks;
#define MAX_FRAMES 16
typedef struct dressed { uint32_t* pixels; int key; body_marks marks[MAX_FRAMES]; bool marked; } dressed;
static sprite material_masks[2][2];
static dressed dressings[2][2];  // [art set][run, duck]
static bool is_green(uint32_t p) { int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255, a = p >> 24; return a > 100 && g > r + 12 && g > b + 12; }
static bool is_body(uint32_t p) { int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255, a = p >> 24; return a > 100 && ((g > r + 12 && g > b + 12) || (b > r + 30 && b > g + 10)); }
// px: the frame's top left pixel; stride: pixels a row; w, h: its size.
static body_marks find_marks(const uint32_t* px, int stride, int w, int h) {
  body_marks m = {0};
  int x0 = w, x1 = -1, y0 = h, y1 = -1;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (is_green(px[y * stride + x])) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
  if (x1 < 0) return m;
  float H = (float)(y1 - y0 + 1);
  m.top = (float)y0; m.height = H; m.head_top = (float)y0;
  {double sum = 0; int n = 0, lo = w, hi = -1;
   for (int y = y0; y <= y0 + (int)(H * .12f); y++) for (int x = 0; x < w; x++) if (is_green(px[y * stride + x])) { sum += x; n++; }
   for (int y = y0 + (int)(H * .05f); y <= y0 + (int)(H * .25f); y++) for (int x = 0; x < w; x++) if (is_green(px[y * stride + x])) { if (x < lo) lo = x; if (x > hi) hi = x; }
   m.head_x = n ? (float)(sum / n) : (x0 + x1) * .5f; m.head_w = hi >= lo ? (float)(hi - lo + 1) : H * .4f;}
  m.brow_x = -1; m.hand_x = -1; m.back_x = 1e9f;
  for (int y = y0; y <= y1; y++) {
    float f = (y - y0) / H;
    for (int x = 0; x < w; x++) {
      if (!is_green(px[y * stride + x])) continue;
      if (f >= .1f && f <= .2f && x > m.brow_x) { m.brow_x = (float)x; m.brow_y = (float)y; }
      if (f >= .45f && f <= .72f && x > m.hand_x) { m.hand_x = (float)x; m.hand_y = (float)y; }
    }
  }
  // His eyes: the whites in the top of him; his lips: the red under them.
  int ex0 = w, ex1 = -1, ey0 = h, ey1 = -1, lx0 = w, lx1 = -1, ly0 = h;
  for (int y = y0; y <= y0 + (int)(H * .4f) && y < h; y++)
    for (int x = 0; x < w; x++) {
      uint32_t p = px[y * stride + x];
      int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255, a = p >> 24;
      if (a > 100 && r > 200 && g > 200 && b > 200) { if (x < ex0) ex0 = x; if (x > ex1) ex1 = x; if (y < ey0) ey0 = y; if (y > ey1) ey1 = y; }
    }
  for (int y = y0; y <= y0 + (int)(H * .5f) && y < h; y++)
    for (int x = 0; x < w; x++) {
      uint32_t p = px[y * stride + x];
      int r = p & 255, g = p >> 8 & 255, a = p >> 24;
      if (a > 100 && r > g + 40 && r > 120 && (ey1 < 0 || y > ey0)) { if (x < lx0) lx0 = x; if (x > lx1) lx1 = x; if (y < ly0) ly0 = y; }
    }
  if (ex1 < 0) { ex0 = (int)(m.head_x); ex1 = (int)(m.head_x + H * .15f); ey0 = (int)(y0 + H * .1f); ey1 = (int)(y0 + H * .2f); }
  if (lx1 < 0) { lx0 = ex0; lx1 = ex1; ly0 = (int)(ey1 + H * .06f); }
  m.eye_x0 = (float)ex0; m.eye_x1 = (float)ex1; m.eye_y0 = (float)ey0; m.eye_y1 = (float)ey1;
  m.lip_x0 = (float)lx0; m.lip_x1 = (float)lx1; m.lip_y = (float)ly0;
  // His head: down to the bottom of his eyes; its back is where the jetpack hangs; its front (by his eyes) the lamp.
  {int hl = w, hr = -1;
   for (int y = y0; y <= ey1 && y < h; y++) for (int x = 0; x < w; x++) if (is_green(px[y * stride + x])) { if (x < hl) hl = x; if (x > hr) hr = x; }
   if (hr < 0) { hl = x0; hr = x1; }
   if (ex1 > hr) hr = ex1;
   m.head_x = (hl + hr) * .5f; m.head_w = (float)(hr - hl + 1); m.head_h = (float)(ey1 - y0 + 1);
   m.back_x = (float)hl; m.back_y = ey1 + H * .08f;
   m.brow_x = (float)ex1; m.brow_y = (float)ey0;}
  float mid = (x0 + x1) * .5f;
  for (int k = 0; k < 2; k++) {
    m.foot_y[k] = -1;
    for (int y = y1; y >= y0 + (int)(H * .6f) && m.foot_y[k] < 0; y--) {
      double sum = 0; int n = 0;
      for (int x = k ? (int)mid : x0; x <= (k ? x1 : (int)mid); x++) if (is_green(px[y * stride + x])) { sum += x; n++; }
      if (n) { m.foot_y[k] = (float)y; m.foot_x[k] = (float)(sum / n); }
    }
    if (m.foot_y[k] < 0) { m.foot_y[k] = (float)y1; m.foot_x[k] = k ? x1 - H * .1f : x0 + H * .1f; }
  }
  m.found = true;
  return m;
}
// kind 0: running (shirt and pants), 1: on the goose (the rider's shirt). NULL while the sprite is not loaded.
static sprite dressed_sprites[2][2];
static sprite* sprite_dressed(int art, int kind, const body_marks** marks) {
  sprite* base = sprite_get(art, kind ? SP_DUCK : SP_RUN);
  if (!base) return NULL;
  dressed* d = &dressings[art][kind];
  if (!d->marked) {
    for (int f = 0; f < base->frames && f < MAX_FRAMES; f++) d->marks[f] = find_marks(sprite_frame(base, f), base->side, base->side, base->side);
    for (int f=0;f<base->frames && f<MAX_FRAMES;f++) {
      d->marks[f].head_x=pepe_rig[art][kind][f][0];
      d->marks[f].head_top=pepe_rig[art][kind][f][1];
      d->marks[f].head_w=pepe_rig[art][kind][f][2];
    }
    d->marked = true;
  }
  if (marks) *marks = d->marks;
  int key = 1 + wallet.level[UPG_SHIRT] * 64 + wallet.level[UPG_SHOES] * 8 + (kind ? 0 : wallet.level[UPG_PANTS]);
  if (wallet.level[UPG_SHIRT] == 0 && (kind || (wallet.level[UPG_PANTS] == 0 && wallet.level[UPG_SHOES] == 0))) return base;
  char mask_path[128];
  snprintf(mask_path, sizeof(mask_path), "app/res/minigame/%s_%s_materials.png", art ? "duck" : "classic", kind ? "duck" : "run");
  sprite* mask = &material_masks[art][kind]; sprite_load(mask, mask_path);
  if (!mask->loaded || mask->side != base->side || mask->frames != base->frames) return base;
  if (d->key != key || !d->pixels) {
    size_t bytes = (size_t)base->side * base->side * base->frames * 4;
    uint32_t* px = realloc(d->pixels, bytes);
    if (!px) return base;
    d->pixels = px;
    memcpy(px, base->pixels, bytes);
    for (int f = 0; f < base->frames && f < MAX_FRAMES; f++) {
      uint32_t* frame = px + (size_t)f * base->side * base->side;
      const body_marks* m = &d->marks[f];
      if (!m->found) continue;
      const uint32_t* material = sprite_frame(mask, f);
      for (int i = 0; i < base->side * base->side; i++) {
        int slot = (material[i] & 255) ? UPG_SHIRT : (material[i] >> 8 & 255) ? UPG_PANTS : (material[i] >> 16 & 255) ? UPG_SHOES : -1;
        if (slot < 0 || !wallet.level[slot] || (kind && slot != UPG_SHIRT)) continue;
        ImU32 color = slot == UPG_SHIRT ? shirt_colors[wallet.level[slot]-1] : slot == UPG_PANTS ? pants_colors[wallet.level[slot]-1] : shoe_colors[wallet.level[slot]-1];
        uint32_t old = frame[i];
        float shade = fminf(1.25f, fmaxf(.45f, ((old & 255) + (old >> 8 & 255) + (old >> 16 & 255)) / 285.f));
        frame[i] = (old & 0xff000000u) | (ImU32)fminf(255,(color & 255)*shade) | (ImU32)fminf(255,(color >> 8 & 255)*shade)<<8 | (ImU32)fminf(255,(color >> 16 & 255)*shade)<<16;
      }
    }
    d->key = key;
    dressed_sprites[art][kind] = *base;
    dressed_sprites[art][kind].pixels = px;
  }
  return &dressed_sprites[art][kind];
}

// ---- smooth (not pixel) drawing of the shoes ---------------------------------------------------------------------------
// A sneaker, toe to the right, its sole at y: rounded upper, white sole, a swoosh.
static void draw_shoe(ImDrawList* draw, float x, float y, float len, ImU32 color, float alpha) {
  ImU32 sole = COL(245, 245, 240, (int)(255 * alpha)), line = COL(30, 30, 34, (int)(200 * alpha));
  color = (color & 0x00ffffff) | (ImU32)(255 * alpha) << 24;
  float h = len * .45f;
  ImDrawList_AddRectFilled(draw, (ImVec2){x, y - h}, (ImVec2){x + len * .62f, y - h * .2f}, color, h * .45f, ImDrawFlags_RoundCornersTop);
  ImDrawList_AddRectFilled(draw, (ImVec2){x, y - h * .62f}, (ImVec2){x + len, y - h * .18f}, color, h * .4f, 0);
  ImDrawList_AddRectFilled(draw, (ImVec2){x - len * .03f, y - h * .24f}, (ImVec2){x + len * 1.02f, y}, sole, h * .2f, 0);
  ImDrawList_AddBezierQuadratic(draw, (ImVec2){x + len * .2f, y - h * .35f}, (ImVec2){x + len * .45f, y - h * .55f}, (ImVec2){x + len * .7f, y - h * .62f}, line, fmaxf(1, len * .06f), 8);
}
