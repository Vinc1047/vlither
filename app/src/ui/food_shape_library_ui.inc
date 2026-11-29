static void food_shape_begin_edit(uint32_t id){editing_shape_id=id;requested=true;food_image_dispose(&imported_image);image_edit_requested=false;igCloseCurrentPopup();}
static void food_shape_library_popup(void){
 static uint32_t deleting;bool ask_delete=false;
 if(library_requested){library_requested=false;library_failed=false;igOpenPopup_Str(LocalizeLabel("TEXT_FOOD_LIBRARY_TITLE"),0);}
 ImVec2 center;ImGuiViewport_GetCenter(&center,igGetMainViewport());igSetNextWindowPos(center,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){720,560},ImGuiCond_Appearing);ImVec2 limit={fmaxf(1,igGetMainViewport()->WorkSize.x-16),fmaxf(1,igGetMainViewport()->WorkSize.y-16)};igSetNextWindowSizeConstraints((ImVec2){fminf(580,limit.x),fminf(390,limit.y)},limit,NULL,NULL);
 if(!igBeginPopupModal(LocalizeLabel("TEXT_FOOD_LIBRARY_TITLE"),NULL,ImGuiWindowFlags_NoSavedSettings))return;
 igTextColored((ImVec4){.55f,.8f,1,1},"%s",LocalizeText("TEXT_FOOD_LIBRARY_ABOUT"));int enabled=food_shape_library_enabled(),count=food_shape_library_count();igTextDisabled(LocalizeText("TEXT_FOOD_LIBRARY_COUNT"),enabled,count);
 if(!enabled)igTextColored((ImVec4){1,.75f,.4f,1},"%s",LocalizeText("TEXT_FOOD_LIBRARY_FALLBACK"));
 ImVec2 room;igGetContentRegionAvail(&room);float height=fmaxf(100,room.y-igGetFrameHeightWithSpacing()-34);
 igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){10,8});
 if(igBeginTable("##food_shape_library",4,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_ScrollY,(ImVec2){0,height},0)){
  igTableSetupScrollFreeze(0,1);igTableSetupColumn(LocalizeText("TEXT_FOOD_LIBRARY_ENABLED"),ImGuiTableColumnFlags_WidthFixed,60,0);igTableSetupColumn(LocalizeText("TEXT_FOOD_SHAPE_PREVIEW"),ImGuiTableColumnFlags_WidthFixed,86,0);igTableSetupColumn(LocalizeText("TEXT_FOOD_LIBRARY_NAME"),ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("##actions",ImGuiTableColumnFlags_WidthFixed,92,0);igTableHeadersRow();
  for(int i=0;i<count;i++){const food_shape_entry* entry=food_shape_library_get(i);if(!entry)continue;igPushID_Int(entry->id);igTableNextRow(0,82);igTableSetColumnIndex(0);bool checked=entry->enabled;if(igCheckbox("##enabled",&checked))library_failed=!food_shape_library_enable(entry->id,checked);
   igTableSetColumnIndex(1);ImVec2 at;igGetCursorScreenPos(&at);ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+72,at.y+72},0xff191613,6,0);draw_cells(igGetWindowDrawList(),entry->cells,at,72.f/N,0xff73d7ff);igDummy((ImVec2){72,72});
   igTableSetColumnIndex(2);igTextWrapped("%s",entry->name);igTableSetColumnIndex(3);float button=igGetFrameHeight()+4;
   if(ui_social_icon_button("##edit_shape",0xe905,(ImVec2){button,button}))food_shape_begin_edit(entry->id);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_FOOD_LIBRARY_EDIT"));igSameLine(0,6);
   igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.4f,1});if(ui_social_icon_button("##delete_shape",0xe9ac,(ImVec2){button,button})){deleting=entry->id;ask_delete=true;}igPopStyleColor(1);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_FOOD_LIBRARY_DELETE"));igPopID();
  }igEndTable();
 }igPopStyleVar(1);
 if(ask_delete)igOpenPopup_Str(LocalizeLabel("TEXT_FOOD_LIBRARY_DELETE_ASK"),0);
 if(igBeginPopupModal(LocalizeLabel("TEXT_FOOD_LIBRARY_DELETE_ASK"),NULL,ImGuiWindowFlags_AlwaysAutoResize)){
  const food_shape_entry* entry=food_shape_library_find(deleting);igText("%s",entry?entry->name:"");igTextUnformatted(LocalizeText("TEXT_FOOD_LIBRARY_DELETE_HINT"),NULL);
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.48f,.15f,.15f,1});if(igButton(LocalizeLabel("TEXT_FOOD_LIBRARY_DELETE"),(ImVec2){120,0})){library_failed=!food_shape_library_delete(deleting);saved_loaded=false;igCloseCurrentPopup();}igPopStyleColor(1);igSameLine(0,10);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){120,0}))igCloseCurrentPopup();igEndPopup();
 }
 if(library_failed)igTextColored((ImVec4){1,.45f,.4f,1},"%s",LocalizeText("TEXT_FOOD_SHAPE_SAVE_FAILED"));
 ImVec2 footer;igGetContentRegionAvail(&footer);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(footer.x-312)*.5f));
 igBeginDisabled(count>=FOOD_SHAPE_LIMIT);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.44f,.25f,1});if(igButton(LocalizeLabel("TEXT_FOOD_LIBRARY_ADD"),(ImVec2){180,0}))food_shape_begin_edit(0);igPopStyleColor(1);igEndDisabled();igSameLine(0,12);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){120,0}))igCloseCurrentPopup();igEndPopup();
}
