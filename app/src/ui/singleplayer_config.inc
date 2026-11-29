// Shared controls keep the Play dialog and Settings > General > Singleplayer in sync.
static void singleplayer_config_label(const char* key) {
  float badge = ui_settings_seen(key) ? 0 : ui_settings_new_bubble_width() + 8;
  ImVec2 room, at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
  igPushTextWrapPos(igGetCursorPosX()+fmaxf(40,room.x-badge));
  igTextUnformatted(LocalizeText(!strcmp(key,"SINGLEPLAYER_LIMIT_516")?"TEXT_SINGLEPLAYER_BOTS":key),NULL);igPopTextWrapPos();
  if(igIsItemClicked(0))ui_settings_mark_seen(key);
  if(badge){
    ImVec2 hi;igGetItemRectMax(&hi);
    ui_settings_new_bubble_for(at.x+room.x-badge+8,at.y,igGetTextLineHeight(), key);
    // Submit the reserved right-hand space to the layout, not just the draw list.
    igSameLine(0,0);igDummy((ImVec2){fmaxf(0,at.x+room.x-hi.x),igGetTextLineHeight()});
  }
}
static void singleplayer_config_controls(user_settings* settings) {
  bool changed=false;
  ImVec2 room;igGetContentRegionAvail(&room);
  ImVec2 inset=ui_social_window_padding(igGetStyle()->WindowPadding),size;
  float text_width=fmaxf(40,room.x-inset.x*2-4),labels_height=0;
  const char* keys[]={"TEXT_SINGLEPLAYER_BOTS","TEXT_SINGLEPLAYER_SMARTNESS","TEXT_SINGLEPLAYER_SKIP_SETUP"};
  for(int i=0;i<3;i++){
    float reserve=ui_settings_seen(keys[i])?0:ui_settings_new_bubble_width()+8;
    igCalcTextSize(&size,LocalizeText(keys[i]),NULL,false,fmaxf(40,text_width-reserve));labels_height+=size.y;
  }
  igCalcTextSize(&size,LocalizeText("TEXT_SINGLEPLAYER_SETTINGS_HINT"),NULL,false,text_width);
  // Explicit measured height avoids a first-frame auto-size child clipping its
  // controls while the parent popup is also measuring itself.
  float height=inset.y*2+labels_height+igGetFrameHeight()*3+size.y+igGetStyle()->ItemSpacing.y*11+2;
  height=fminf(height,igGetMainViewport()->WorkSize.y*.65f);
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);
  if(ui_social_begin_child("##singleplayer_controls",(ImVec2){room.x,height},ImGuiChildFlags_Borders,0)){
    singleplayer_config_label("SINGLEPLAYER_LIMIT_516");
    igSetNextItemWidth(-1);
    if(igSliderInt("##practice_count",&settings->singleplayer_bots,1,515,"%d",ImGuiSliderFlags_AlwaysClamp)){
      changed=true;ui_settings_mark_seen("TEXT_SINGLEPLAYER_BOTS");ui_settings_mark_seen("SINGLEPLAYER_LIMIT_516");
    }
    igSpacing();singleplayer_config_label("TEXT_SINGLEPLAYER_SMARTNESS");
    const char* levels[]={LocalizeText("TEXT_SINGLEPLAYER_EASY"),LocalizeText("TEXT_SINGLEPLAYER_BALANCED"),LocalizeText("TEXT_SINGLEPLAYER_SMART")};
    igSetNextItemWidth(-1);
    if(igCombo_Str_arr("##practice_smartness",&settings->singleplayer_smartness,levels,3,-1)){
      changed=true;ui_settings_mark_seen("TEXT_SINGLEPLAYER_SMARTNESS");
    }
    igSpacing();igSeparator();igSpacing();
    singleplayer_config_label("TEXT_SINGLEPLAYER_SKIP_SETUP");
    if(igCheckbox(LocalizeLabel("TEXT_SINGLEPLAYER_SKIP_CHECKBOX"),&settings->singleplayer_skip_setup)){
      changed=true;ui_settings_mark_seen("TEXT_SINGLEPLAYER_SKIP_SETUP");
    }
    igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[ImGuiCol_TextDisabled]);
    igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_SINGLEPLAYER_SETTINGS_HINT"),NULL);igPopTextWrapPos();igPopStyleColor(1);
  }
  igEndChild();igPopStyleVar(1);
  if(changed){settings->singleplayer_signature=0x53504c31;save_user_settings(settings);}
}

// Settings edits configuration without launching a game.
static void singleplayer_settings_popup(user_settings* settings){
 if(!igIsPopupOpen_Str("##singleplayer_settings",0))return;
 ImGuiViewport* viewport=igGetMainViewport();
 igSetNextWindowPos((ImVec2){viewport->WorkPos.x+viewport->WorkSize.x*.5f,viewport->WorkPos.y+viewport->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
 igSetNextWindowSize((ImVec2){fminf(480,viewport->WorkSize.x-32),0},ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,18}));
 igPushStyleVar_Float(ImGuiStyleVar_PopupRounding,10);
 igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
 if(igBeginPopupModal("##singleplayer_settings",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoResize)){
  igTextColored((ImVec4){.4f,.83f,1,1},"%s",LocalizeText("TEXT_SINGLEPLAYER_CONFIG_TITLE"));
  igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_PLAY_SINGLEPLAYER_HINT"),NULL);igPopTextWrapPos();igSpacing();
  singleplayer_config_controls(settings);igSpacing();
  if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){-1,igGetFrameHeight()*1.3f})||igIsKeyPressed_Bool(ImGuiKey_Escape,false)){
   ui_settings_mark_seen("TEXT_SINGLEPLAYER_BOTS");ui_settings_mark_seen("SINGLEPLAYER_LIMIT_516");ui_settings_mark_seen("TEXT_SINGLEPLAYER_SMARTNESS");ui_settings_mark_seen("TEXT_SINGLEPLAYER_SKIP_SETUP");
   igCloseCurrentPopup();
  }
  igEndPopup();
 }
 igPopStyleVar(3);
}
