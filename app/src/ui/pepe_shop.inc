// Pepe Run (pepe_run.c): the shop over the game, after a fall and from the title. Its tabs: Outfit (shoes, pants,
// shirt, hat, accessories), Gear (the weapon, ammunition, jetpack fuel, the coin magnet), Rides, Pets, Store (for the
// next run), Daily (the day's three challenges) and Stats. Paid in Pepe Coins. Drawn in the Social theme.

static ImGuiStyle (*theme_begin_hook)(void);
static void (*theme_end_hook)(ImGuiStyle);
void pepe_run_set_theme(ImGuiStyle (*begin)(void), void (*end)(ImGuiStyle)) { theme_begin_hook = begin; theme_end_hook = end; }
// The Social theme, or (with none, as in the tests) a dark one of the same shape.
static ImGuiStyle shop_style_begin(void) {
  if (theme_begin_hook) return theme_begin_hook();
  ImGuiStyle saved = *igGetStyle(), *s = igGetStyle();
  s->WindowRounding = 12; s->ChildRounding = 9; s->FrameRounding = 6; s->TabRounding = 6; s->GrabRounding = 5;
  s->WindowPadding = (ImVec2){14, 12}; s->FramePadding = (ImVec2){10, 6}; s->ItemSpacing = (ImVec2){9, 8}; s->ChildBorderSize = 1;
  s->Colors[ImGuiCol_WindowBg] = (ImVec4){.07f, .09f, .12f, .97f}; s->Colors[ImGuiCol_ChildBg] = (ImVec4){.11f, .13f, .17f, .9f};
  s->Colors[ImGuiCol_Border] = (ImVec4){.24f, .28f, .34f, 1}; s->Colors[ImGuiCol_Text] = (ImVec4){.93f, .94f, .96f, 1}; s->Colors[ImGuiCol_TextDisabled] = (ImVec4){.58f, .62f, .68f, 1};
  s->Colors[ImGuiCol_Button] = (ImVec4){.18f, .23f, .31f, 1}; s->Colors[ImGuiCol_ButtonHovered] = (ImVec4){.25f, .42f, .62f, 1}; s->Colors[ImGuiCol_ButtonActive] = (ImVec4){.3f, .5f, .72f, 1};
  s->Colors[ImGuiCol_Tab] = (ImVec4){.16f, .2f, .27f, 1}; s->Colors[ImGuiCol_TabHovered] = (ImVec4){.25f, .42f, .62f, 1}; s->Colors[ImGuiCol_TabSelected] = (ImVec4){.22f, .38f, .58f, 1};
  s->Colors[ImGuiCol_TabSelectedOverline] = (ImVec4){.4f, .7f, 1, 1};
  return saved;
}
static void shop_style_end(ImGuiStyle saved) { if (theme_begin_hook && theme_end_hook) theme_end_hook(saved); else *igGetStyle() = saved; }

// ---- icons: smooth shapes and the pictures ----------------------------------------------------------------------------
static void icon_tee(ImDrawList* d, ImVec2 c, float r, ImU32 color) {
  ImVec2 p[10] = {{c.x - r * .35f, c.y - r * .8f}, {c.x - r, c.y - r * .45f}, {c.x - r * .75f, c.y}, {c.x - r * .5f, c.y - r * .15f}, {c.x - r * .5f, c.y + r * .8f},
                  {c.x + r * .5f, c.y + r * .8f}, {c.x + r * .5f, c.y - r * .15f}, {c.x + r * .75f, c.y}, {c.x + r, c.y - r * .45f}, {c.x + r * .35f, c.y - r * .8f}};
  ImDrawList_AddConcavePolyFilled(d, p, 10, color);
  ImDrawList_AddPolyline(d, p, 10, COL(0, 0, 0, 90), ImDrawFlags_Closed, 1.2f);
  ImDrawList_AddBezierQuadratic(d, p[0], (ImVec2){c.x, c.y - r * .45f}, p[9], COL(0, 0, 0, 110), 1.4f, 10);
}
static void icon_pants(ImDrawList* d, ImVec2 c, float r, ImU32 color) {
  ImVec2 p[7] = {{c.x - r * .6f, c.y - r * .8f}, {c.x + r * .6f, c.y - r * .8f}, {c.x + r * .7f, c.y + r * .85f}, {c.x + r * .15f, c.y + r * .85f}, {c.x, c.y - r * .1f}, {c.x - r * .15f, c.y + r * .85f}, {c.x - r * .7f, c.y + r * .85f}};
  ImDrawList_AddConcavePolyFilled(d, p, 7, color);
  ImDrawList_AddPolyline(d, p, 7, COL(0, 0, 0, 90), ImDrawFlags_Closed, 1.2f);
  ImDrawList_AddLine(d, (ImVec2){c.x - r * .6f, c.y - r * .55f}, (ImVec2){c.x + r * .6f, c.y - r * .55f}, COL(0, 0, 0, 90), 1.2f);
}
static void icon_jetpack(ImDrawList* d, ImVec2 c, float r) {
  for (int k = -1; k <= 1; k += 2) {
    ImDrawList_AddRectFilled(d, (ImVec2){c.x + k * r * .32f - r * .28f, c.y - r * .7f}, (ImVec2){c.x + k * r * .32f + r * .28f, c.y + r * .45f}, COL(200, 206, 214, 255), r * .25f, 0);
    ImDrawList_AddRectFilled(d, (ImVec2){c.x + k * r * .32f - r * .28f, c.y - r * .2f}, (ImVec2){c.x + k * r * .32f + r * .28f, c.y - r * .05f}, COL(220, 50, 60, 255), 0, 0);
    ImDrawList_AddTriangleFilled(d, (ImVec2){c.x + k * r * .32f - r * .18f, c.y + r * .45f}, (ImVec2){c.x + k * r * .32f + r * .18f, c.y + r * .45f}, (ImVec2){c.x + k * r * .32f, c.y + r * .95f}, COL(255, 150, 40, 255));
  }
}
static void icon_magnet(ImDrawList* d, ImVec2 c, float r) {
  ImDrawList_PathArcTo(d, c, r * .55f, 0, PI_F, 24);
  ImDrawList_PathStroke(d, COL(220, 50, 60, 255), 0, r * .38f);
  for (int k = -1; k <= 1; k += 2) ImDrawList_AddRectFilled(d, (ImVec2){c.x + k * r * .55f - r * .19f, c.y - r * .55f}, (ImVec2){c.x + k * r * .55f + r * .19f, c.y}, COL(220, 50, 60, 255), 0, 0);
  for (int k = -1; k <= 1; k += 2) ImDrawList_AddRectFilled(d, (ImVec2){c.x + k * r * .55f - r * .19f, c.y - r * .75f}, (ImVec2){c.x + k * r * .55f + r * .19f, c.y - r * .5f}, COL(210, 214, 220, 255), 0, 0);
}
static void icon_pic(ImDrawList* d, int which, ImVec2 c, float r) {
  float a = pic_aspect(which), w = a > 1 ? r * 2 / a : r * 2, h = w * a;
  pic_draw(d, which, (ImVec2){c.x - w * .5f, c.y - h * .5f}, (ImVec2){c.x + w * .5f, c.y + h * .5f}, 1, false);
}
static void icon_goose(ImDrawList* d, ImVec2 c, float r, int kind) { sprite_draw(d, sprite_get(run.art, kind), (int)(igGetTime() * 8), (ImVec2){c.x - r, c.y - r}, (ImVec2){c.x + r, c.y + r}, 1); }

// A button with a coin and the price on it; greyed out without the coins. True when bought (and paid).
static bool coin_button(const char* id, int price, float width) {
  char label[48]; snprintf(label, sizeof(label), "      %d##%s", price, id);
  bool can = wallet.coins >= price;
  if (!can) igBeginDisabled(true);
  igPushStyleColor_Vec4(ImGuiCol_Button, can ? (ImVec4){.16f, .5f, .28f, 1} : igGetStyle()->Colors[ImGuiCol_Button]);
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.2f, .62f, .34f, 1});
  bool hit = igButton(label, (ImVec2){width, 0});
  igPopStyleColor(2);
  ImVec2 lo, hi; igGetItemRectMin(&lo); igGetItemRectMax(&hi);
  ImVec2 t; igCalcTextSize(&t, label, NULL, true, -1);
  float r = (hi.y - lo.y) * .3f;
  draw_coin(igGetWindowDrawList(), (ImVec2){(lo.x + hi.x - t.x) * .5f + r + 2, (lo.y + hi.y) * .5f}, r);
  if (!can) igEndDisabled();
  if (hit && can) { wallet.coins -= price; return true; }
  return false;
}
static void centred_text(const char* text, bool disabled, float width) {
  ImVec2 t; igCalcTextSize(&t, text, NULL, false, -1);
  igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (width - t.x) * .5f));
  if (disabled) igTextDisabled("%s", text); else igTextUnformatted(text, NULL);
}
static void small_text(const char* text, bool disabled, float width) {
  igPushFont(igGetFont(), igGetFontSize() * .88f);
  ImVec2 t; igCalcTextSize(&t, text, NULL, false, width);
  float x = igGetCursorPosX();
  if (t.x < width) igSetCursorPosX(x + (width - t.x) * .5f);
  igPushTextWrapPos(x + width);
  if (disabled) igTextDisabled("%s", text); else igTextUnformatted(text, NULL);
  igPopTextWrapPos();
  igPopFont();
}
// Dots: the levels bought (of max), at the right end of the card's title row.
static void level_pips(int level, int max, float inner) {
  ImVec2 lo; igGetItemRectMin(&lo);
  float gap = 10, r = 3.2f, width = gap * (max - 1) + 2 * r;
  ImDrawList* d = igGetWindowDrawList();
  for (int i = 0; i < max; i++) {
    ImVec2 c = {lo.x + inner - width + r + i * gap, lo.y + igGetFontSize() * .5f};
    if (i < level) ImDrawList_AddCircleFilled(d, c, r, COL(255, 206, 70, 255), 10);
    else ImDrawList_AddCircle(d, c, r, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), 10, 1.2f);
  }
}
static void buy_effect(void) { run.flash = .4f; wallet_changed(); save(); }

// A card: its title (and level dots), an icon area (its centre and radius out), then its lines and its button at the
// bottom (the caller's, after card_bottom).
static float card_inner;
static bool card_begin(const char* id, float w, float h, const char* title, int level, int max, ImVec2* icon_c, float* icon_r) {
  if (!igBeginChild_Str(id, (ImVec2){w, h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) { igEndChild(); return false; }
  card_inner = w - igGetStyle()->WindowPadding.x * 2;
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing, (ImVec2){igGetStyle()->ItemSpacing.x, 3});  // until card_bottom
  igTextUnformatted(title, NULL);
  if (max > 0) level_pips(level, max, card_inner);
  float r = fminf(card_inner * .42f, fmaxf(8, (h - igGetStyle()->WindowPadding.y * 2 - igGetFrameHeight() - igGetFontSize() * 3.3f - 16) * .5f));
  ImVec2 at; igGetCursorScreenPos(&at);
  *icon_c = (ImVec2){at.x + card_inner * .5f, at.y + r + 2}; *icon_r = r;
  ImDrawList_AddCircleFilled(igGetWindowDrawList(), *icon_c, r * 1.12f, COL(205, 212, 225, 50), 28);
  igDummy((ImVec2){card_inner, r * 2 + 6});
  return true;
}
// The card's button: always at its bottom, inside it (whatever is above).
static void card_bottom(float h) { igPopStyleVar(1); igSetCursorPosY(h - igGetStyle()->WindowPadding.y - igGetFrameHeight()); }
static bool plain_button(const char* label, bool enabled) {
  if (!enabled) igBeginDisabled(true);
  bool hit = igButton(label, (ImVec2){card_inner, 0});
  if (!enabled) igEndDisabled();
  return hit && enabled;
}

// ---- Outfit and Gear: upgrades ------------------------------------------------------------------------------------------
static const char* const upgrade_names[UPGRADES] = {"TEXT_PEPE_ITEM_SHOES", "TEXT_PEPE_ITEM_PANTS", "TEXT_PEPE_ITEM_SHIRT", "TEXT_PEPE_ITEM_HAT", "TEXT_PEPE_ITEM_WEAPON", "TEXT_PEPE_ITEM_AMMO", "TEXT_PEPE_ITEM_FUEL", "TEXT_PEPE_ITEM_MAGNET"};
// What a level gives, as text.
static void upgrade_text(int item, int level, char* out, size_t size) {
  float b = bonus_per_level[item] * level * 100;
  switch (item) {
    case UPG_PANTS: snprintf(out, size, LocalizeText("TEXT_PEPE_BONUS_PANTS"), b); break;
    case UPG_SHOES: snprintf(out, size, LocalizeText("TEXT_PEPE_BONUS_SHOES"), (int)roundf(b)); break;
    case UPG_SHIRT: snprintf(out, size, LocalizeText("TEXT_PEPE_BONUS_SHIRT"), (int)roundf(b)); break;
    case UPG_HAT: snprintf(out, size, LocalizeText("TEXT_PEPE_BONUS_HAT"), (int)roundf(b)); break;
    case UPG_WEAPON: { char key[32]; snprintf(key, sizeof(key), "TEXT_PEPE_WEAPON_%d", level); snprintf(out, size, "%s", LocalizeText(key)); break; }
    case UPG_AMMO: snprintf(out, size, LocalizeText("TEXT_PEPE_BONUS_AMMO"), 1 + (level < 2 ? level : 2), 3 + level); break;
    case UPG_FUEL: snprintf(out, size, LocalizeText("TEXT_PEPE_BONUS_FUEL"), tuning.jet_fuel * (1 + level)); break;
    default: snprintf(out, size, LocalizeText("TEXT_PEPE_BONUS_MAGNET"), (int)magnet_reach[level]); break;
  }
}
static void upgrade_icon(ImDrawList* d, int item, int level, ImVec2 c, float r) {
  int shown = level < 1 ? 1 : level;
  switch (item) {
    case UPG_SHOES: draw_shoe(d, c.x - r * .8f, c.y + r * .45f, r * 1.6f, shoe_colors[shown - 1], 1); break;
    case UPG_PANTS: icon_pants(d, c, r * .8f, pants_colors[shown - 1]); break;
    case UPG_SHIRT: icon_tee(d, c, r * .8f, shirt_colors[shown - 1]); break;
    case UPG_HAT: icon_pic(d, hat_pics[shown - 1], c, r * .9f); break;
    case UPG_WEAPON: icon_pic(d, weapon_pics[level], c, r * .95f); break;
    case UPG_AMMO: icon_pic(d, weapon_pics[wallet.level[UPG_WEAPON] >= WEAPON_PISTOL ? wallet.level[UPG_WEAPON] : WEAPON_PISTOL], c, r * .8f); break;
    case UPG_FUEL: icon_jetpack(d, c, r * .8f); break;
    default: icon_magnet(d, c, r * .8f); break;
  }
}
static void upgrade_card(int item, float w, float h) {
  char id[32], text[96];
  snprintf(id, sizeof(id), "##pepe_upg_%d", item);
  int level = wallet.level[item], max = upgrade_max[item];
  ImVec2 c; float r;
  if (!card_begin(id, w, h, LocalizeText(upgrade_names[item]), item == UPG_WEAPON ? level + 1 : level, item == UPG_WEAPON ? max + 1 : max, &c, &r)) return;
  // The next level's look (the hat, the weapon) or the one he has.
  upgrade_icon(igGetWindowDrawList(), item, level < max ? level + 1 : level, c, r);
  upgrade_text(item, level, text, sizeof(text));
  bool none = !level && item != UPG_WEAPON && item != UPG_FUEL;
  small_text(none ? LocalizeText("TEXT_PEPE_SHOP_NONE") : text, none, card_inner);
  if (level < max && igIsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
    char next[96]; upgrade_text(item, level + 1, next, sizeof(next));
    igSetTooltip("%s %s", LocalizeText("TEXT_PEPE_SHOP_THEN"), next);
  }
  card_bottom(h);
  snprintf(id, sizeof(id), "upg%d", item);
  if (level >= max) plain_button(LocalizeLabel("TEXT_PEPE_SHOP_MAX"), false);
  else if (coin_button(id, price_of(upgrade_price[item][level]), card_inner)) { wallet.level[item]++; buy_effect(); }
  igEndChild();
}
// The accessory card: look through them, buy one, wear it.
static void accessory_card(float w, float h) {
  ImVec2 c; float r;
  if (!card_begin("##pepe_acc", w, h, LocalizeText("TEXT_PEPE_ITEM_ACCESSORY"), 0, 0, &c, &r)) return;
  int style = run.hair_view % ACCESSORIES;
  icon_pic(igGetWindowDrawList(), accessory_pics[style], c, r * .95f);
  float bh = igGetFrameHeight();
  ImVec2 back; igGetCursorScreenPos(&back);
  igSetCursorScreenPos((ImVec2){c.x - card_inner * .5f, c.y - bh * .5f});
  if (igArrowButton("##acc_prev", ImGuiDir_Left)) run.hair_view = (style + ACCESSORIES - 1) % ACCESSORIES;
  igSetCursorScreenPos((ImVec2){c.x + card_inner * .5f - bh, c.y - bh * .5f});
  if (igArrowButton("##acc_next", ImGuiDir_Right)) run.hair_view = (style + 1) % ACCESSORIES;
  igSetCursorScreenPos(back);
  char key[40]; snprintf(key, sizeof(key), "TEXT_PEPE_ACC_%d", style);
  small_text(LocalizeText(key), false, card_inner);
  card_bottom(h);
  if (wallet.accessories >> style & 1) {
    bool worn = wallet.accessory == style;
    if (plain_button(LocalizeLabel(worn ? "TEXT_PEPE_SHOP_TAKE_OFF" : "TEXT_PEPE_SHOP_WEAR"), true)) { wallet.accessory = worn ? -1 : style; buy_effect(); }
  } else if (coin_button("acc", price_of(accessory_price[style]), card_inner)) { wallet.accessories |= 1 << style; wallet.accessory = style; buy_effect(); }
  igEndChild();
}

// ---- Rides and Pets: bought once, one chosen ----------------------------------------------------------------------------
static void choice_card(const char* id, float w, float h, const char* title, const char* perk, bool owned, bool chosen, int price, void (*icon)(ImDrawList*, ImVec2, float, int), int which, int* chosen_slot, int* owned_bits) {
  ImVec2 c; float r;
  if (!card_begin(id, w, h, title, 0, 0, &c, &r)) return;
  icon(igGetWindowDrawList(), c, r, which);
  small_text(perk, true, card_inner);
  card_bottom(h);
  if (owned) { if (plain_button(LocalizeLabel(chosen ? "TEXT_PEPE_SHOP_CHOSEN" : "TEXT_PEPE_SHOP_CHOOSE"), !chosen)) { *chosen_slot = which; buy_effect(); } }
  else if (coin_button(id + 2, price_of(price), card_inner)) { *owned_bits |= 1 << which; *chosen_slot = which; buy_effect(); }
  igEndChild();
}
// The rides and pets as icons, put together from their parts (standing).
static void icon_parts(ImDrawList* d, ImVec2 c, float r, int body, int leg, const float* hips, int legs, float leg_frac) {
  float w = r * 1.9f, h = w * pic_aspect(body), len = leg_frac * h, lw = len / pic_aspect(leg), total = h * hips[legs == 2 ? 2 : 2] + len * .95f;
  float x0 = c.x - w * .5f, top = c.y - total * .5f;
  for (int l = 0; l < legs; l++) pic_draw_turned(d, leg, (ImVec2){x0 + hips[l % 2] * w + (l / 2) * 2, top + hips[2] * h}, .5f, .05f, lw, (l % 2 ? .15f : -.15f), 1);
  pic_draw(d, body, (ImVec2){x0, top}, (ImVec2){x0 + w, top + h}, 1, false);
}
static void ride_icon(ImDrawList* d, ImVec2 c, float r, int ride) {
  if (ride == RIDE_GOOSE) { icon_goose(d, c, r * 1.1f, SP_DUCK); return; }
  if (ride == RIDE_OSTRICH) { static const float hips[3] = {.32f, .44f, .617f}; icon_parts(d, c, r, PIC_OSTRICH, PIC_OSTRICH_LEG, hips, 2, .467f); return; }
  float w = r * 1.9f, h = w * 90 / 140, x0 = c.x - w * .5f, y0 = c.y - h * .5f, wr = .2f * w;
  for (int k = 0; k < 2; k++) pic_draw_turned(d, PIC_BIKE_WHEEL, (ImVec2){x0 + (k ? .786f : .214f) * w, y0 + .689f * h}, .5f, .5f, wr * 2, (float)igGetTime() * 3, 1);
  pic_draw(d, PIC_BIKE_FRAME, (ImVec2){x0, y0}, (ImVec2){x0 + w, y0 + h}, 1, false);
}
static void pet_icon(ImDrawList* d, ImVec2 c, float r, int pet) {
  if (pet == PET_GOOSE) { icon_goose(d, c, r, SP_GOOSE); return; }
  static const float hips[3][4] = {{ART3_SHIBA}, {ART3_DOGGO}, {ART3_KITTEN}};
  int k = pet - PET_SHIBA;
  icon_parts(d, c, r, PIC_SHIBA + k * 2, PIC_SHIBA + k * 2 + 1, hips[k], 4, hips[k][3]);
}

// ---- Store: for the next run -------------------------------------------------------------------------------------------
static void store_card(int k, float w, float h, bool dead) {
  static const char* const names[STORE_ITEMS] = {"TEXT_PEPE_STORE_HEART", "TEXT_PEPE_STORE_WEAPON", "TEXT_PEPE_STORE_RIDE", "TEXT_PEPE_STORE_JETPACK"};
  static const char* const hints[STORE_ITEMS] = {"TEXT_PEPE_STORE_HEART_HINT", "TEXT_PEPE_STORE_WEAPON_HINT", "TEXT_PEPE_STORE_RIDE_HINT", "TEXT_PEPE_STORE_JETPACK_HINT"};
  char id[32], text[96];
  snprintf(id, sizeof(id), "##pepe_store_%d", k);
  ImVec2 c; float r;
  if (!card_begin(id, w, h, LocalizeText(names[k]), 0, 0, &c, &r)) return;
  ImDrawList* d = igGetWindowDrawList();
  if (k == STORE_HEART) { float px = r * 1.3f / 7; pixel_art(d, heart_art, 6, c.x - 3.5f * px, c.y - 3 * px, px, 1, 0, 0); }
  else if (k == STORE_WEAPON) icon_pic(d, weapon_pics[wallet.level[UPG_WEAPON]], c, r * .95f);
  else if (k == STORE_RIDE) ride_icon(d, c, r, wallet.ride);
  else icon_jetpack(d, c, r * .8f);
  small_text(LocalizeText(hints[k]), true, card_inner);
  // Bought hearts are for the next new run only (never to get up from this fall).
  int have = wallet.stock[k];
  (void)dead;
  snprintf(text, sizeof(text), LocalizeText("TEXT_PEPE_STORE_READY"), have, store_max[k]);
  small_text(text, false, card_inner);
  card_bottom(h);
  snprintf(id, sizeof(id), "store%d", k);
  if (have >= store_max[k]) plain_button(LocalizeLabel("TEXT_PEPE_SHOP_MAX"), false);
  else if (coin_button(id, price_of(store_price[k]), card_inner)) {
    wallet.stock[k]++;
    buy_effect();
  }
  igEndChild();
}
// Pepe in his outfit, running in place, and what it gives him.
static void outfit_preview(float w, float h) {
  if (!igBeginChild_Str("##pepe_preview", (ImVec2){w, h}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) { igEndChild(); return; }
  float inner = w - igGetStyle()->WindowPadding.x * 2, side = fminf(inner, h * .48f);
  ImVec2 at; igGetCursorScreenPos(&at);
  const body_marks* marks = NULL;
  sprite* sp = sprite_dressed(run.art, 0, &marks);
  if (sp && marks) {
    int f = (int)(igGetTime() * 10) % sp->frames;
    float s = side / PEPE_SIZE;
    ImVec2 o = {at.x + (inner - side) * .5f, at.y + side * .4f};
    pose p = {.sp = sp, .kind = 0, .frame = f, .picture = -1, .x0 = 0, .y0 = 0, .size = PEPE_SIZE, .w = PEPE_SIZE, .h = PEPE_SIZE, .unit = PEPE_SIZE / sp->side, .m = f < MAX_FRAMES && marks[f].found ? &marks[f] : NULL};
    light_at(10);
    ImDrawList_AddRectFilled(igGetWindowDrawList(), (ImVec2){o.x, o.y + side * .92f}, (ImVec2){o.x + side, o.y + side}, COL(90, 160, 70, 120), 3, 0);
    sprite_draw(igGetWindowDrawList(), sp, f, o, (ImVec2){o.x + side, o.y + side}, 1);
    draw_outfit(igGetWindowDrawList(), o, s, &p);
  }
  igDummy((ImVec2){inner, side * 1.4f + 2});
  char text[96];
  for (int i = 0; i <= UPG_HAT; i++) if (wallet.level[i]) { upgrade_text(i, wallet.level[i], text, sizeof(text)); small_text(text, true, inner); }
  igEndChild();
}

// ---- Daily and Stats -----------------------------------------------------------------------------------------------------
static void daily_tab(float h) {
  daily_refresh();
  ImVec2 avail; igGetContentRegionAvail(&avail);
  float row = fminf(54, (h - igGetFontSize() * 1.6f) / 3 - 4);
  for (int i = 0; i < 3; i++) {
    char id[24], key[40], text[128];
    snprintf(id, sizeof(id), "##pepe_daily_%d", i);
    if (!igBeginChild_Str(id, (ImVec2){avail.x, row}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) { igEndChild(); continue; }
    ImDrawList* d = igGetWindowDrawList();
    snprintf(key, sizeof(key), "TEXT_PEPE_DAILY_%d", wallet.daily.kind[i]);
    int target = challenge_target(i), progress = wallet.daily.progress[i] < target ? wallet.daily.progress[i] : target;
    snprintf(text, sizeof(text), LocalizeText(key), target);
    ImVec2 lo; igGetCursorScreenPos(&lo);
    float inner = avail.x - igGetStyle()->WindowPadding.x * 2, bar_w = inner * .3f, reward_w = 74;
    igTextUnformatted(text, NULL);
    // Its progress bar, and its coins (a tick once done).
    float bx = lo.x + inner - bar_w - reward_w, by = lo.y + igGetFontSize() * .5f - 3;
    ImDrawList_AddRectFilled(d, (ImVec2){bx, by}, (ImVec2){bx + bar_w, by + 7}, COL(0, 0, 0, 90), 4, 0);
    ImDrawList_AddRectFilled(d, (ImVec2){bx, by}, (ImVec2){bx + bar_w * progress / (float)target, by + 7}, wallet.daily.done[i] ? COL(110, 210, 120, 255) : COL(255, 206, 70, 255), 4, 0);
    char amount[32]; snprintf(amount, sizeof(amount), "%d/%d", progress, target);
    ImDrawList_AddText_Vec2(d, (ImVec2){bx, by + 9}, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), amount, NULL);
    float rx = lo.x + inner - reward_w + 10, r = igGetFontSize() * .45f;
    draw_coin(d, (ImVec2){rx + r, lo.y + igGetFontSize() * .5f}, r);
    if (wallet.daily.done[i]) snprintf(amount, sizeof(amount), "%s", LocalizeText("TEXT_PEPE_DAILY_CLAIMED"));
    else snprintf(amount, sizeof(amount), "+%d", challenge_reward(i));
    ImDrawList_AddText_Vec2(d, (ImVec2){rx + r * 2 + 4, lo.y}, wallet.daily.done[i] ? COL(110, 210, 120, 255) : COL(255, 214, 90, 255), amount, NULL);
    igEndChild();
  }
  // When new ones come.
  int left = 86400 - (int)(time(NULL) % 86400);
  char line[96]; snprintf(line, sizeof(line), LocalizeText("TEXT_PEPE_DAILY_NEXT"), left / 3600, left / 60 % 60);
  centred_text(line, true, avail.x);
}
static void stats_tab(void) {
  static const char* const keys[STATS] = {"TEXT_PEPE_STAT_RUNS", "TEXT_PEPE_STAT_DISTANCE", "TEXT_PEPE_STAT_JOES", "TEXT_PEPE_STAT_ROOFS", "TEXT_PEPE_STAT_CHECKPOINTS", "TEXT_PEPE_STAT_ROAD_COINS", "TEXT_PEPE_STAT_TIME", "TEXT_PEPE_STAT_ESCAPES", "TEXT_PEPE_STAT_PLANETS", "TEXT_PEPE_STAT_SHOTS"};
  if (!igBeginTable("##pepe_stats", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame, (ImVec2){0, 0}, 0)) return;
  for (int i = 0; i < STATS + 2; i++) {
    if (i % 2 == 0) igTableNextRow(0, 0);
    igTableNextColumn();
    char value[48];
    const char* label;
    if (i == STATS) { label = LocalizeText("TEXT_PEPE_STAT_BEST"); snprintf(value, sizeof(value), "%d", (int)run.top); }
    else if (i == STATS + 1) { label = LocalizeText("TEXT_PEPE_STAT_EARNED"); snprintf(value, sizeof(value), "%lld", wallet.earned); }
    else { label = LocalizeText(keys[i]); if (i == STAT_SECONDS) snprintf(value, sizeof(value), "%lldh %02lldm", wallet.stats[i] / 3600, wallet.stats[i] / 60 % 60); else snprintf(value, sizeof(value), "%lld", wallet.stats[i]); }
    igTextDisabled("%s", label);
    igTableNextColumn();
    igTextUnformatted(value, NULL);
  }
  igEndTable();
}

enum { SHOP_NOTHING, SHOP_REVIVE, SHOP_RESTART, SHOP_CLOSE };
enum { TAB_OUTFIT, TAB_GEAR, TAB_RIDES, TAB_PETS, TAB_STORE, TAB_DAILY, TAB_STATS, TABS };
static int shop_tab_request = -1;  // a tab to show (the tests), -1: as the player left it
// The shop's card over the box min..max: the title (dead: GAME OVER, with this run's score and coins), the coins,
// the tabs, and the buttons to go on.
static int shop(ImVec2 min, ImVec2 max, bool dead, bool* revive_pressed) {
  if (!wallet.shop_seen) { wallet.shop_seen = true; wallet_changed(); }
  ImGuiStyle saved = shop_style_begin();
  float W = fminf(max.x - min.x - 16, 1100), H = fminf(max.y - min.y - 12, 520);
  ImVec2 lo = {(min.x + max.x - W) * .5f, (min.y + max.y - H) * .5f};
  // Leave the pet and fallen character visible while the death shop is open.
  if (dead && wallet.pet >= 0 && !(wallet.pet == PET_GOOSE && run.pet_used)) {
    if (max.x-min.x >= 1100) { W=fminf(W,max.x-min.x-240);lo.x=max.x-W-8; }
    else { H=fminf(H,fmaxf(180,max.y-min.y-90));lo.y=min.y+8; }
  }
  ImVec2 hi = {lo.x + W, lo.y + H};
  ImDrawList* back = igGetWindowDrawList();
  ImDrawList_AddRectFilled(back, min, max, COL(0, 0, 0, 90), 0, 0);
  ImDrawList_AddRectFilled(back, lo, hi, igGetColorU32_Col(ImGuiCol_WindowBg, 1), igGetStyle()->WindowRounding, 0);
  ImDrawList_AddRect(back, lo, hi, igGetColorU32_Col(ImGuiCol_Border, 1), igGetStyle()->WindowRounding, 0, 1);
  int action = SHOP_NOTHING;
  igSetCursorScreenPos(lo);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, (ImVec2){14, 10});
  bool open = igBeginChild_Str("##pepe_shop", (ImVec2){W, H}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
  igPopStyleVar(1);
  if (open) {
    ImDrawList* draw = igGetWindowDrawList();
    // The title and the coins.
    igPushFont(igGetFont(), igGetFontSize() * 1.3f);
    igTextUnformatted(LocalizeText(dead ? "TEXT_PEPE_RUN_GAME_OVER" : "TEXT_PEPE_SHOP"), NULL);
    char coins[24]; snprintf(coins, sizeof(coins), "%d", wallet.coins);
    ImVec2 t; igCalcTextSize(&t, coins, NULL, false, -1);
    float r = t.y * .45f;
    ImVec2 avail; igGetContentRegionAvail(&avail);
    ImVec2 title_lo; igGetItemRectMin(&title_lo);
    float right = title_lo.x + avail.x;
    draw_coin(draw, (ImVec2){right - t.x - r - 6, title_lo.y + t.y * .5f}, r);
    ImDrawList_AddText_Vec2(draw, (ImVec2){right - t.x, title_lo.y}, COL(255, 214, 90, 255), coins, NULL);
    igPopFont();
    {
      // This run (after a fall), or whether the coins are kept with the account, beside the title.
      char line[128];
      if (dead) snprintf(line, sizeof(line), LocalizeText("TEXT_PEPE_SHOP_RUN"), (int)run.score, (int)run.top, run.run_coins);
      else snprintf(line, sizeof(line), "%s", LocalizeText(wallet.account ? "TEXT_PEPE_SHOP_SYNCED" : "TEXT_PEPE_SHOP_LOCAL"));
      ImVec2 lt; igCalcTextSize(&lt, line, NULL, false, -1);
      ImVec2 title_hi; igGetItemRectMax(&title_hi);
      ImDrawList_AddText_Vec2(draw, (ImVec2){title_hi.x + 14, title_hi.y - lt.y - 2}, igGetColorU32_Col(ImGuiCol_TextDisabled, 1), line, NULL);
    }
    float bottom = igGetFrameHeight() + igGetStyle()->ItemSpacing.y + 2, gap = igGetStyle()->ItemSpacing.x;
    static const char* const tab_keys[TABS] = {"TEXT_PEPE_SHOP_TAB_OUTFIT", "TEXT_PEPE_SHOP_TAB_GEAR", "TEXT_PEPE_SHOP_TAB_RIDES", "TEXT_PEPE_SHOP_TAB_PETS", "TEXT_PEPE_SHOP_TAB_STORE", "TEXT_PEPE_SHOP_TAB_DAILY", "TEXT_PEPE_SHOP_TAB_STATS"};
    daily_refresh();
    int daily_left = 0; for (int i = 0; i < 3; i++) daily_left += !wallet.daily.done[i];
    if (igBeginTabBar("##pepe_shop_tabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
      for (int tab = 0; tab < TABS; tab++) {
        // The Daily tab shows how many of today's are left.
        char label[64];
        if (tab == TAB_DAILY && daily_left) snprintf(label, sizeof(label), "%s (%d)###tab%d", LocalizeText(tab_keys[tab]), daily_left, tab);
        else snprintf(label, sizeof(label), "%s###tab%d", LocalizeText(tab_keys[tab]), tab);
        if (!igBeginTabItem(label, NULL, shop_tab_request == tab ? ImGuiTabItemFlags_SetSelected : 0)) continue;
        igGetContentRegionAvail(&avail);
        float h = fmaxf(64, avail.y - bottom);
        if (tab == TAB_OUTFIT) {
          float pw = fminf(220, avail.x * .23f), cw = (avail.x - pw - gap * 5) / 5;
          outfit_preview(pw, h);
          for (int i = UPG_SHOES; i <= UPG_HAT; i++) { igSameLine(0, gap); upgrade_card(i, cw, h); }
          igSameLine(0, gap); accessory_card(cw, h);
        } else if (tab == TAB_GEAR) {
          float cw = (avail.x - gap * 3) / 4;
          for (int i = UPG_WEAPON; i <= UPG_MAGNET; i++) { if (i > UPG_WEAPON) igSameLine(0, gap); upgrade_card(i, cw, h); }
        } else if (tab == TAB_RIDES) {
          float cw = (avail.x - gap * 2) / 3;
          static const char* const names[RIDES] = {"TEXT_PEPE_RIDE_0", "TEXT_PEPE_RIDE_1", "TEXT_PEPE_RIDE_2"}, *const perks[RIDES] = {"TEXT_PEPE_RIDE_PERK_0", "TEXT_PEPE_RIDE_PERK_1", "TEXT_PEPE_RIDE_PERK_2"};
          for (int i = 0; i < RIDES; i++) { char id[24]; snprintf(id, sizeof(id), "##ride%d", i); if (i) igSameLine(0, gap); choice_card(id, cw, h, LocalizeText(names[i]), LocalizeText(perks[i]), wallet.rides >> i & 1, wallet.ride == i, ride_price[i], ride_icon, i, &wallet.ride, &wallet.rides); }
        } else if (tab == TAB_PETS) {
          float cw = (avail.x - gap * 3) / 4;
          static const char* const names[PETS] = {"TEXT_PEPE_PET_0", "TEXT_PEPE_PET_1", "TEXT_PEPE_PET_2", "TEXT_PEPE_PET_3"}, *const perks[PETS] = {"TEXT_PEPE_PET_PERK_0", "TEXT_PEPE_PET_PERK_1", "TEXT_PEPE_PET_PERK_2", "TEXT_PEPE_PET_PERK_3"};
          for (int i = 0; i < PETS; i++) { char id[24]; snprintf(id, sizeof(id), "##pet%d", i); if (i) igSameLine(0, gap); choice_card(id, cw, h, LocalizeText(names[i]), LocalizeText(perks[i]), wallet.pets >> i & 1, wallet.pet == i, pet_price[i], pet_icon, i, &wallet.pet, &wallet.pets); }
        } else if (tab == TAB_STORE) {
          float cw = (avail.x - gap * (STORE_ITEMS - 1)) / STORE_ITEMS;
          for (int k = 0; k < STORE_ITEMS; k++) { if (k) igSameLine(0, gap); store_card(k, cw, h, dead); }
        } else if (tab == TAB_DAILY) daily_tab(h);
        else {
          if (igBeginChild_Str("##pepe_stats_box", (ImVec2){avail.x, h}, ImGuiChildFlags_None, 0)) stats_tab();
          igEndChild();
        }
        igEndTabItem();
      }
      igEndTabBar();
      shop_tab_request = -1;
    }
    // The buttons, centred: after a fall Revive (with its heart) and Restart; from the menu, Back.
    igGetContentRegionAvail(&avail);
    ImVec2 at; igGetCursorScreenPos(&at);
    float cx = at.x + avail.x * .5f, y = at.y;
    if (dead) {
      char revive_label[96];
      snprintf(revive_label, sizeof(revive_label), "      %s (%d)##pepe_revive", LocalizeText("TEXT_PEPE_RUN_REVIVE"), run.hearts);
      const char* restart = LocalizeLabel("TEXT_PEPE_RUN_RESTART");
      if (run.hearts > 0) {
        float left = cx - (button_width(revive_label) + 10 + button_width(restart)) * .5f;
        igSetCursorScreenPos((ImVec2){left, y});
        igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.55f, .16f, .24f, 1});
        igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.68f, .2f, .3f, 1});
        if (igButton(revive_label, (ImVec2){0, 0})) action = SHOP_REVIVE;
        igPopStyleColor(2);
        ImVec2 blo, bhi; igGetItemRectMin(&blo); igGetItemRectMax(&bhi);
        float pixel = (bhi.y - blo.y) * .11f;
        pixel_art(draw, heart_art, 6, blo.x + igGetStyle()->FramePadding.x, (blo.y + bhi.y) * .5f - 3 * pixel, pixel, 1, 0, 0);
        igSetCursorScreenPos((ImVec2){bhi.x + 10, y});
        if (igButton(restart, (ImVec2){0, 0})) action = SHOP_RESTART;
      } else if (buttons(&restart, 1, cx, y) == 0) action = SHOP_RESTART;
      if (revive_pressed) *revive_pressed = run.hearts > 0;
    } else {
      const char* label = LocalizeLabel("TEXT_PEPE_SHOP_BACK");
      if (buttons(&label, 1, cx, y) == 0) action = SHOP_CLOSE;
    }
  }
  igEndChild();
  shop_style_end(saved);
  return action;
}
// The red NEW pill beside a button until the shop has been opened once.
static void new_pill(ImVec2 lo, ImVec2 hi) {
  if (wallet.shop_seen) return;
  const char* text = LocalizeText("TEXT_PEPE_SHOP_NEW");
  ImVec2 t; igCalcTextSize(&t, text, NULL, false, -1);
  ImVec2 a = {hi.x - t.x * .5f - 6, lo.y - t.y * .5f - 2}, b = {a.x + t.x + 10, a.y + t.y + 4};
  ImDrawList* draw = igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw, a, b, COL(220, 40, 50, 255), (b.y - a.y) * .5f, 0);
  ImDrawList_AddText_Vec2(draw, (ImVec2){a.x + 5, a.y + 2}, COL(255, 255, 255, 255), text, NULL);
}
