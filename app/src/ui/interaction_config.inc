/*
 * File:   app/src/ui/interaction_config.inc
 * Author: Vinc1047
 * Added:  2026-12-07
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - The Interaction configurator (NEXT_FEATURE_SET_4.md R1, R2, R5, R6). Lives in social_ui.c for the snapshot
 *    (VIP level, sticker list) and the stickers; settings.c opens it from General -> Interface.
 *  - Edits a draft; Apply writes it to the settings. Keys above the VIP level are greyed and kept.
 *  - The same emoji may sit on several keys. SVIP keys may hold a sticker of the list, animated ones from SVIP 2.
 */

static struct { uint8_t slots[INTERACTION_SLOTS]; uint64_t stickers[INTERACTION_SLOTS]; int style; } interaction_draft;

// The level a key needs: 1-3 everyone, 4-5 VIP, 6-8 VIP 3, 9-0 SVIP.
static int interaction_slot_level(int slot) { return slot < 3 ? 0 : slot < 5 ? 1 : slot < 8 ? 3 : 4; }

static void interaction_choice_label(unsigned choice, char* label, size_t capacity) {
  if (!choice) {
    snprintf(label, capacity, "%s###interaction_0", LocalizeText("TEXT_INTERACTION_EMPTY"));
    return;
  }
  char glyph[5];
  emoji_utf8(interaction_emoji[choice], glyph);
  const char* name = emoji_name(interaction_emoji[choice]);
  snprintf(label, capacity, "%s  %s###interaction_%u", glyph, name ? name : "", choice);
}

static void interaction_slot_combo(const social_snapshot* d, int slot, int level) {
  char label[128];
  const social_sticker* current = interaction_slot_sticker(d, interaction_draft.stickers, slot);
  if (current) snprintf(label, sizeof(label), "%s###interaction_current", current->name[0] ? current->name : LocalizeText("TEXT_INTERACTION_STICKER"));
  else interaction_choice_label(interaction_draft.slots[slot], label, sizeof(label));
  igSetNextItemWidth(-1);
  if (!igBeginCombo("##reaction", label, ImGuiComboFlags_HeightLarge)) return;
  for (unsigned choice = 0; choice <= INTERACTION_REACTIONS; choice++) {
    interaction_choice_label(choice, label, sizeof(label));
    bool picked = !current && choice == interaction_draft.slots[slot];
    if (igSelectable_Bool(label, picked, 0, (ImVec2){0})) {
      interaction_draft.slots[slot] = (uint8_t)choice;
      interaction_draft.stickers[slot] = 0;
    }
    if (picked) igSetItemDefaultFocus();
  }
  // SVIP: the stickers of the list, drawn small beside their names.
  if (level >= 4) {
    igSeparatorText(LocalizeText("TEXT_INTERACTION_STICKERS"));
    item_new_bubble("INTERACTION_STICKERS");
    float side = igGetTextLineHeight() * 1.4f;
    int shown = 0;
    for (size_t i = 0; i < d->sticker_count; i++) {
      const social_sticker* st = &d->stickers[i];
      if (!st->mine || st->removed) continue;
      bool locked = st->animated && level < 6;
      igPushID_Int((int)st->id);
      igBeginDisabled(locked);
      ImVec2 at;
      igGetCursorScreenPos(&at);
      snprintf(label, sizeof(label), "##sticker");
      if (igSelectable_Bool(label, current == st, 0, (ImVec2){0, side})) {
        interaction_draft.stickers[slot] = st->id;
        ui_settings_mark_seen("INTERACTION_STICKERS");
      }
      if (locked && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s", LocalizeText("TEXT_INTERACTION_ANIMATED_LEVEL"));
      igEndDisabled();
      ImDrawList* draw = igGetWindowDrawList();
      sticker_draw_on(draw, st, at, side);
      ImDrawList_AddText_Vec2(draw, (ImVec2){at.x + side + 8, at.y + (side - igGetTextLineHeight()) * .5f}, locked ? 0x80ffffff : 0xffffffff,
                              st->name[0] ? st->name : LocalizeText("TEXT_INTERACTION_STICKER"), NULL);
      igPopID();
      shown++;
    }
    if (!shown) igTextDisabled("%s", LocalizeText("TEXT_INTERACTION_NO_STICKERS"));
  }
  igEndCombo();
}

void ui_social_interaction_config(user_settings* usrs, bool open) {
  const social_snapshot* d = social_service_get(&service);
  if (open) {
    memcpy(interaction_draft.slots, usrs->interaction_slots, sizeof(interaction_draft.slots));
    memcpy(interaction_draft.stickers, usrs->interaction_stickers, sizeof(interaction_draft.stickers));
    interaction_draft.style = usrs->interaction_style;
    igOpenPopup_Str("##interaction_settings", 0);
  }
  float width = fminf(640, igGetMainViewport()->WorkSize.x - 24);
  igSetNextWindowSize((ImVec2){width, 0}, ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding, ui_social_window_padding((ImVec2){16, 14}));
  if (igBeginPopup("##interaction_settings", ImGuiWindowFlags_NoSavedSettings)) {
    int level = interaction_vip_level(d), count = interaction_slot_count(d);
    igTextUnformatted(LocalizeText("TEXT_INTERACTION"), NULL);
    if (igIsItemVisible()) ui_settings_mark_seen("TEXT_INTERACTION");
    igTextWrapped("%s", LocalizeText("TEXT_INTERACTION_HELP"));
    {char line[160];snprintf(line, sizeof(line), LocalizeText("TEXT_INTERACTION_KEYS_LEVEL"), count);igTextColored((ImVec4){.55f, .8f, 1, 1}, "%s", line);}

    // Layout and its preview, like the Clan Signal Menu Style.
    const char* styles[] = {LocalizeText("TEXT_INTERACTION_GRID"), LocalizeText("TEXT_SIGNAL_STYLE_BAR")};
    igSetNextItemWidth(width * .38f);
    igCombo_Str_arr(LocalizeLabel("TEXT_INTERACTION_LAYOUT"), &interaction_draft.style, styles, INTERACTION_STYLES, -1);
    {ImVec2 room, at;
     igGetContentRegionAvail(&room);
     ImVec2 size = interaction_menu_size(interaction_draft.style, count, room.x, .8f);
     igGetCursorScreenPos(&at);
     interaction_menu_draw(igGetWindowDrawList(), (ImVec2){at.x + (room.x - size.x) * .5f, at.y + 4}, interaction_draft.style, interaction_draft.slots,
                           interaction_draft.stickers, d, count, room.x, .8f, false, LocalizeText("TEXT_INTERACTION"));
     igDummy((ImVec2){room.x, size.y + 8});}
    igSeparator();

    if (igBeginTable("##interaction_slots", 2, ImGuiTableFlags_SizingStretchSame, (ImVec2){0}, 0)) {
      for (int slot = 0; slot < INTERACTION_SLOTS; slot++) {
        igTableNextColumn();
        igPushID_Int(slot);
        bool locked = slot >= count;
        igBeginDisabled(locked);
        igAlignTextToFramePadding();
        igText("%d", interaction_slot_key(slot));
        igSameLine(0, 8);
        interaction_slot_combo(d, slot, level);
        igEndDisabled();
        if (locked && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
          char tip[128];
          snprintf(tip, sizeof(tip), LocalizeText("TEXT_INTERACTION_KEY_LOCKED"), ui_social_vip_level_name(interaction_slot_level(slot)));
          igSetTooltip("%s", tip);
        }
        igPopID();
      }
      igEndTable();
    }
    // Apply and Close, centred; Apply green.
    {const char* apply = LocalizeLabel("TEXT_INTERACTION_APPLY");const char* close = LocalizeLabel("TEXT_CLOSE_7D9EB7AC");
     float total = action_width(apply) + action_width(close) + igGetStyle()->ItemSpacing.x;ImVec2 room;igGetContentRegionAvail(&room);
     igSpacing();igSetCursorPosX(igGetCursorPosX() + fmaxf(0, (room.x - total) * .5f));
     if (colored_action(apply, true)) {
       memcpy(usrs->interaction_slots, interaction_draft.slots, sizeof(interaction_draft.slots));
       memcpy(usrs->interaction_stickers, interaction_draft.stickers, sizeof(interaction_draft.stickers));
       usrs->interaction_style = interaction_draft.style;
       save_user_settings(usrs);
       igCloseCurrentPopup();
     }
     igSameLine(0, -1);
     if (igButton(close, (ImVec2){0})) igCloseCurrentPopup();}
    igEndPopup();
  }
  igPopStyleVar(1);
}
