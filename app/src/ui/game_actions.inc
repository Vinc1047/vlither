enum { GAME_ACTION_EDITOR_COUNT=GAME_ACTION_COUNT+NUM_HOTKEYS+8 };
static bool game_actions_open;
static user_settings game_actions_draft;
static int game_actions_selected;
static bool game_actions_default_conflict;
static hotkey* game_actions_item(user_settings* s,int index){
 if(index<GAME_ACTION_COUNT)return s->game_actions+index;
 index-=GAME_ACTION_COUNT;if(index<NUM_HOTKEYS)return s->hotkeys+index;
 hotkey* extra[]={&s->head_marker_hotkey,&s->chat_hotkey,&s->save_that_hotkey,&s->team_menu_hotkey,&s->clone_skin_hotkey,&s->record_hotkey,&s->reverse_steering_hotkey,&s->interaction_hotkey};return extra[index-NUM_HOTKEYS];
}
static const char* game_actions_name(user_settings* s,int index){
 const char* controls[]={"TEXT_ACTION_BOOST","TEXT_ACTION_BOOST_KEY","TEXT_ACTION_BOOST_ALT","TEXT_ACTION_ZOOM_IN","TEXT_ACTION_ZOOM_IN_KEY","TEXT_ACTION_ZOOM_OUT","TEXT_ACTION_ZOOM_OUT_KEY"};
 const char* extra[]={"TEXT_HEAD_MARKER_1C233112","TEXT_CHATS_EF5B4049","TEXT_HOTKEY_SAVE_THAT","TEXT_HOTKEY_CLAN_SIGNALS","TEXT_HOTKEY_CLONE_SKIN","TEXT_HOTKEY_RECORDING","TEXT_HOTKEY_REVERSE_STEERING","TEXT_INTERACTION"};
 if(index<GAME_ACTION_COUNT)return LocalizeText(controls[index]);if(index<GAME_ACTION_COUNT+NUM_HOTKEYS)return LocalizeLegacyText(game_actions_item(s,index)->description);return LocalizeText(extra[index-GAME_ACTION_COUNT-NUM_HOTKEYS]);
}
static int game_actions_fixed(int index){
 if(index<GAME_ACTION_COUNT)return index>=GAME_ACTION_ZOOM_IN?2:0;
 index-=GAME_ACTION_COUNT;if(index<NUM_HOTKEYS)return index==HOTKEY_HUD||index==HOTKEY_RESTART||index==HOTKEY_QUIT?1:0;
 index-=NUM_HOTKEYS;return index==1?1:(index>=2&&index<=5)||index==7?2:0;
}
static int game_actions_default_key(int index){
 if(index<GAME_ACTION_COUNT)return user_settings_action_default(index);
 const int keys[]={GLFW_KEY_H,GLFW_KEY_Q,GLFW_KEY_W,GLFW_KEY_R,GLFW_KEY_T,GLFW_KEY_Z,GLFW_KEY_0,GLFW_KEY_9,GLFW_KEY_G,GLFW_KEY_I,GLFW_KEY_C,GLFW_KEY_X,GLFW_KEY_O,GLFW_KEY_V,GLFW_KEY_B,GLFW_KEY_P};return keys[index-GAME_ACTION_COUNT];
}
static int game_actions_default_mode(int index){return index<GAME_ACTION_COUNT||index==GAME_ACTION_COUNT+HOTKEY_ASSIST||index==GAME_ACTION_COUNT+HOTKEY_RESTART||index==GAME_ACTION_COUNT+HOTKEY_QUIT?1:0;}
static bool game_actions_restore(user_settings* s,int index){
 hotkey* hk=game_actions_item(s,index);int key=game_actions_default_key(index);if(user_settings_binding_used(s,hk,key))return false;hk->key=key;hk->mode=game_actions_default_mode(index);return true;
}
static void game_actions_begin(user_settings* s){game_actions_draft=*s;game_actions_selected=0;game_actions_default_conflict=false;game_actions_open=true;}
static void game_actions_commit(user_settings* s){
 for(int i=0;i<GAME_ACTION_EDITOR_COUNT;i++){hotkey* to=game_actions_item(s,i),*from=game_actions_item(&game_actions_draft,i);to->key=from->key;to->mode=from->mode;}
 s->game_actions_signature=GAME_ACTIONS_SIGNATURE;save_user_settings(s);game_actions_open=false;
}
static void game_actions_window(tenv* env){
 user_settings* s=&game_actions_draft;hotkey* selected=game_actions_item(s,game_actions_selected);
 bool enabled=selected!=&s->reverse_steering_hotkey||!REVERSE_STEERING_DEV_ONLY||ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_REVERSE_STEERING)==1;
 if(ui_social_begin_child("##game_actions_window",(ImVec2){0,0},ImGuiChildFlags_None,0)){
  ui_settings_mark_seen("TEXT_CONFIGURE_GAME_ACTIONS");
  char back[128];snprintf(back,sizeof(back),"\uea38  %s###actions_back",LocalizeText("TEXT_BACK_76900F1B"));if(igButton(back,(ImVec2){110,0}))game_actions_commit(&env->usr->usrs);
  igSameLine(0,18);igTextUnformatted(LocalizeText("TEXT_CONFIGURE_GAME_ACTIONS"),NULL);igSeparator();
  ImVec2 room;igGetContentRegionAvail(&room);float footer=igGetFrameHeight()*3+24,list_width=fminf(265,fmaxf(180,room.x*.23f));ImVec2 line_start={0};
  if(ui_social_begin_child("##game_action_list",(ImVec2){list_width,fmaxf(120,room.y-footer)},ImGuiChildFlags_Borders,0)){
   for(int i=0;i<GAME_ACTION_EDITOR_COUNT;i++){igPushID_Int(i);if(igSelectable_Bool(game_actions_name(s,i),i==game_actions_selected,0,(ImVec2){0,igGetFrameHeight()})){game_actions_selected=i;game_actions_default_conflict=false;}
    if(i==game_actions_selected&&igIsItemVisible()){ImVec2 a,b;igGetItemRectMin(&a);igGetItemRectMax(&b);line_start=(ImVec2){b.x,(a.y+b.y)*.5f};}igPopID();}
  }igEndChild();igSameLine(0,12);
  selected=game_actions_item(s,game_actions_selected);enabled=selected!=&s->reverse_steering_hotkey||!REVERSE_STEERING_DEV_ONLY||ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_REVERSE_STEERING)==1;
  ImVec2 target={0};
  if(ui_social_begin_child("##game_action_keyboard",(ImVec2){0,fmaxf(120,room.y-footer)},ImGuiChildFlags_Borders,ImGuiWindowFlags_HorizontalScrollbar)){
   igAlignTextToFramePadding();igTextUnformatted(game_actions_name(s,game_actions_selected),NULL);igSameLine(0,16);igSetNextItemWidth(200);igBeginDisabled(!enabled);hotkey_mode_control("##action_mode",selected,game_actions_fixed(game_actions_selected));igSeparator();
   ImVec2 board_room;igGetContentRegionAvail(&board_room);hotkey_board_embedded=true;int before=selected->key;hotkey_board(s,selected,fmaxf(650,board_room.x));hotkey_board_embedded=false;if(before!=selected->key)game_actions_default_conflict=false;target=hotkey_selected_center;igEndDisabled();
  }igEndChild();
  if(line_start.x&&target.x){ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(igGetMainViewport());ImVec2 p,z;igGetWindowPos(&p);igGetWindowSize(&z);ImDrawList_PushClipRect(draw,p,(ImVec2){p.x+z.x,p.y+z.y},true);ImDrawList_AddLine(draw,line_start,target,0x66ffffff,1.f);ImDrawList_PopClipRect(draw);}
  const char* footer_labels[]={LocalizeLabel("TEXT_ACTION_APPLY_CHANGES"),LocalizeLabel("TEXT_CANCEL_19766ED6"),LocalizeLabel("TEXT_ACTION_RESTORE_DEFAULT"),LocalizeLabel("TEXT_ACTION_CLEAR_BINDING")};float footer_width=24;for(int i=0;i<4;i++)footer_width+=hotkey_button_width(footer_labels[i]);ImVec2 footer_room;igGetContentRegionAvail(&footer_room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(footer_room.x-footer_width)*.5f));
  if(igButton(footer_labels[0],(ImVec2){hotkey_button_width(footer_labels[0]),0}))game_actions_commit(&env->usr->usrs);igSameLine(0,8);
  if(igButton(footer_labels[1],(ImVec2){hotkey_button_width(footer_labels[1]),0}))game_actions_open=false;igSameLine(0,8);igBeginDisabled(!enabled);
  if(igButton(footer_labels[2],(ImVec2){hotkey_button_width(footer_labels[2]),0}))game_actions_default_conflict=!game_actions_restore(s,game_actions_selected);igEndDisabled();
  igSameLine(0,8);igBeginDisabled(!enabled||selected->key<0);if(igButton(footer_labels[3],(ImVec2){hotkey_button_width(footer_labels[3]),0})){selected->key=-1;game_actions_default_conflict=false;}igEndDisabled();
  if(game_actions_default_conflict){igPushTextWrapPos(0);igTextColored((ImVec4){1,.65f,.25f,1},"%s",LocalizeText("TEXT_ACTION_DEFAULT_TAKEN"));igPopTextWrapPos();}
 }igEndChild();
}
