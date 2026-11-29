// Shared by General -> Presets and the bottom of General -> All.
// Loading is deferred until the settings page has finished drawing its tables.
static int settings_presets_list(int* delete_index, int* preview_index,int* benchmark_index) {
  static int pending_load = -1;
  int pending_delete = *delete_index;
  int load = -1;
  if (igIsWindowAppearing()) settings_presets_refresh();
  ImGuiStyle* style = igGetStyle();
  ImVec2 load_size, delete_size, preview_size;
  igCalcTextSize(&preview_size, LocalizeText("TEXT_PRESET_PREVIEW"), NULL, false, -1);
  ImVec2 benchmark_size;igCalcTextSize(&benchmark_size,LocalizeText("TEXT_PRESET_BENCHMARK"),NULL,false,-1);
  float preview_width = fmaxf(100, fmaxf(preview_size.x,benchmark_size.x) + style->FramePadding.x * 2 + 16);
  igCalcTextSize(&load_size, LocalizeText("TEXT_PRESET_LOAD_ACTION"), NULL, false, -1);
  igCalcTextSize(&delete_size, LocalizeText("TEXT_DELETE_E2D0A549"), NULL, false, -1);
  float load_width = fmaxf(72, load_size.x + style->FramePadding.x * 2 + 16);
  float delete_width = fmaxf(72, delete_size.x + style->FramePadding.x * 2 + 16);
  igTextDisabled("%s",LocalizeText("TEXT_PRESET_BENCHMARK"));if(!setting_seen("PRESET_BENCHMARK")){ImVec2 at;igGetItemRectMax(&at);ui_settings_new_bubble_for(at.x+8,at.y-igGetTextLineHeight(),igGetTextLineHeight(), "PRESET_BENCHMARK");}igSpacing();
  // Cell padding keeps the actions clear of each other and of the list's right edge.
  igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding, (ImVec2){12, 9});
  if (igBeginTable("##presets", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX,
                   (ImVec2){0, 0}, 0)) {
    igTableSetupColumn("##preview", ImGuiTableColumnFlags_WidthFixed, preview_width, 0);
    igTableSetupColumn("##description", ImGuiTableColumnFlags_WidthStretch, 1, 0);
    igTableSetupColumn("##delete", ImGuiTableColumnFlags_WidthFixed, delete_width, 0);
    igTableSetupColumn("##load", ImGuiTableColumnFlags_WidthFixed, load_width, 0);
    // The storage layer supplies Default first, then the remaining built-ins and saved presets.
    for (int i = 0; i < settings_presets_count(); i++) {
      igPushID_Int(i);
      igTableNextRow(ImGuiTableRowFlags_None, 0);
      igTableSetColumnIndex(0);
      if (igButton(LocalizeLabel("TEXT_PRESET_PREVIEW"), (ImVec2){preview_width, 0})) *preview_index = i;
      if (igButton(LocalizeLabel("TEXT_PRESET_BENCHMARK"), (ImVec2){preview_width, 0})) *benchmark_index = i;
      float last_fps=settings_benchmark_last_fps(settings_preset_name(i));if(last_fps>0)igTextColored((ImVec4){.5f,.85f,.6f,1},"%.0f FPS",last_fps);
      igTableSetColumnIndex(1);
      igPushStyleColor_Vec4(ImGuiCol_Text, settings_preset_builtin(i) ? (ImVec4){.4f, 1, .5f, 1} : style->Colors[ImGuiCol_Text]);
      igTextWrapped("%s", settings_preset_name(i));
      igPopStyleColor(1);
      const char* new_key = settings_preset_new_key(i);
      if (new_key && !setting_seen(new_key)) {
        ImVec2 room;
        igGetContentRegionAvail(&room);
        if (room.x >= new_bubble_width()) {
          ImVec2 at; igGetCursorScreenPos(&at);
          ui_settings_new_bubble_for(at.x, at.y, igGetTextLineHeight(), new_key);
          igDummy((ImVec2){new_bubble_width(), igGetTextLineHeight()});
        }
      }
      const char* hint = settings_preset_hint(i);
      igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){.65f, .7f, .75f, 1});
      igTextWrapped("%s", hint ? hint : LocalizeText("TEXT_PRESET_OWN"));
      igPopStyleColor(1);
      igTableSetColumnIndex(2);
      if (settings_preset_deletable(i)) {
        igPushStyleColor_Vec4(ImGuiCol_Text, (ImVec4){1, .4f, .4f, 1});
        igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.32f, .08f, .08f, 1});
        igPushStyleColor_Vec4(ImGuiCol_ButtonHovered, (ImVec4){.55f, .15f, .15f, 1});
        if (igButton(LocalizeLabel("TEXT_DELETE_E2D0A549"), (ImVec2){delete_width, 0})) pending_delete = i;
        igPopStyleColor(3);
      }
      igTableSetColumnIndex(3);
      if (igButton(LocalizeLabel("TEXT_PRESET_LOAD_ACTION"), (ImVec2){load_width, 0})) pending_load = i;
      igPopID();
    }
    igEndTable();
  }
  igPopStyleVar(1);
  // Open outside the row ID scope so the confirmation stays stable across frames.
  if (pending_delete >= 0 && !igIsPopupOpen_Str("###preset_delete_confirm", 0))
    igOpenPopup_Str("###preset_delete_confirm", 0);
  char title[160];
  snprintf(title, sizeof(title), "%s###preset_delete_confirm", LocalizeText("TEXT_PRESET_DELETE_HINT"));
  ImGuiViewport* viewport = igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f},
                     ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  if (ui_glow_popup_begin(title, 0)) {
    if (pending_delete >= 0 && pending_delete < settings_presets_count() && settings_preset_deletable(pending_delete)) {
      char question[160];
      snprintf(question, sizeof(question), LocalizeText("TEXT_PRESET_DELETE_ASK"), settings_preset_name(pending_delete));
      ui_glow_popup_text(question, (ImVec4){1, .72f, .3f, 1});
      int answer = ui_glow_popup_buttons(GLOW_KEY("TEXT_DELETE_E2D0A549"), 2, true, GLOW_KEY("TEXT_CANCEL_19766ED6"));
      if (answer == 1 && !settings_preset_delete(pending_delete)) ui_social_notify(LocalizeText("TEXT_PRESET_DELETE_FAILED"), true);
      if (answer || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) { pending_delete = -1; igCloseCurrentPopup(); }
      if (ui_dismiss_popup_outside()) pending_delete = -1;
    } else { pending_delete = -1; igCloseCurrentPopup(); }
    ui_glow_popup_end();
  }
  if (pending_load >= 0 && !igIsPopupOpen_Str("###preset_load_confirm", 0))
    igOpenPopup_Str("###preset_load_confirm", 0);
  snprintf(title, sizeof(title), "%s###preset_load_confirm", LocalizeText("TEXT_PRESET_LOAD"));
  igSetNextWindowPos((ImVec2){viewport->Pos.x + viewport->Size.x * .5f, viewport->Pos.y + viewport->Size.y * .5f},
                     ImGuiCond_Appearing, (ImVec2){.5f, .5f});
  if (ui_glow_popup_begin(title, 0)) {
    if (pending_load >= 0 && pending_load < settings_presets_count()) {
      char question[160];
      snprintf(question, sizeof(question), LocalizeText("TEXT_PRESET_LOAD_ASK"), settings_preset_name(pending_load));
      ui_glow_popup_text(question, (ImVec4){1, 1, 1, 1});
      ui_glow_popup_text(LocalizeText("TEXT_PRESET_LOAD_WARNING"), (ImVec4){1, .72f, .3f, 1});
      int answer = ui_glow_popup_buttons(GLOW_KEY("TEXT_PRESET_LOAD_ACTION"), 1, true, GLOW_KEY("TEXT_CANCEL_19766ED6"));
      if (answer == 1) load = pending_load;
      if (answer || igIsKeyPressed_Bool(ImGuiKey_Escape, false)) { pending_load = -1; igCloseCurrentPopup(); }
      if (ui_dismiss_popup_outside()) pending_load = -1;
    } else { pending_load = -1; igCloseCurrentPopup(); }
    ui_glow_popup_end();
  }
  *delete_index = pending_delete;
  return load;
}
