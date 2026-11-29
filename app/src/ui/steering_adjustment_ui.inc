static bool steering_adjustment_requested;
static void steering_adjustment_button(void){
 bool unlocked=ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_STEERING_ADJUSTMENT)==1;
 if(!unlocked)igPushStyleVar_Float(ImGuiStyleVar_Alpha,igGetStyle()->Alpha*igGetStyle()->DisabledAlpha);
 if(igButton(LocalizeLabel("TEXT_STEERING_OPEN"),(ImVec2){-1,0})){if(unlocked)steering_adjustment_requested=true;else developer_lock_requested=SOCIAL_DEV_FEATURE_STEERING_ADJUSTMENT;}
 if(!unlocked)igPopStyleVar(1);
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(unlocked?"TEXT_STEERING_ABOUT":"TEXT_DEVELOPER_FEATURE_TOOLTIP"));
}
static void steering_adjustment_slider(const char* label,const char* id,float* value,float low,float high,const char* format,const char* hint){
 igTextUnformatted(LocalizeText(label),NULL);igSetNextItemWidth(-1);igSliderFloat(id,value,low,high,format,ImGuiSliderFlags_AlwaysClamp);
 igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(hint));igPopTextWrapPos();igSpacing();
}
static void steering_adjustment_page(user_settings* s){
 if(steering_adjustment_requested){steering_adjustment_requested=false;igOpenPopup_Str("##steering_adjustment",0);}
 ImGuiViewport* vp=igGetMainViewport();ImVec2 middle;ImGuiViewport_GetCenter(&middle,vp);igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){fminf(580,vp->WorkSize.x-24),fminf(670,vp->WorkSize.y-24)},ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,8});
 if(igBeginPopupModal("##steering_adjustment",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize)){
  if(ui_social_dev_feature_state(SOCIAL_DEV_FEATURE_STEERING_ADJUSTMENT)!=1)igCloseCurrentPopup();
  else{
   ui_settings_mark_seen("TEXT_STEERING_ADJUSTMENT");
   igTextColored((ImVec4){.6f,.8f,1,1},"%s",LocalizeText("TEXT_STEERING_ADJUSTMENT"));igSeparator();
   ImVec2 room;igGetContentRegionAvail(&room);ui_social_begin_child("##steering_options",(ImVec2){0,fmaxf(1,room.y-igGetFrameHeightWithSpacing()-12)},0,0);
   igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_STEERING_ABOUT"));igPopTextWrapPos();igSpacing();
   igCheckbox(LocalizeLabel("TEXT_STEERING_AVOID"),&s->steering_avoid);
   igCheckbox(LocalizeLabel("TEXT_STEERING_MOUSE"),&s->steering_mouse);
   igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_STEERING_MOUSE_HINT"));igPopTextWrapPos();igSeparator();
   igCheckbox(LocalizeLabel("TEXT_STEERING_ASSIST"),&s->steering_assist);
   igCheckbox(LocalizeLabel("TEXT_STEERING_NORMAL"),&s->steering_normal);igSeparator();
   steering_adjustment_slider("TEXT_STEERING_LOOKAHEAD","##steering_horizon",&s->steering_horizon,.15f,1.5f,"%.2f s","TEXT_STEERING_LOOKAHEAD_HINT");
   steering_adjustment_slider("TEXT_STEERING_CLEARANCE","##steering_margin",&s->steering_margin,0,25,"%.1f","TEXT_STEERING_CLEARANCE_HINT");
   steering_adjustment_slider("TEXT_STEERING_ANGLE","##steering_angle",&s->steering_max_angle,10,150,"%.0f deg","TEXT_STEERING_ANGLE_HINT");
   steering_adjustment_slider("TEXT_STEERING_SMOOTH","##steering_smoothing",&s->steering_smoothing,0,1,"%.2f","TEXT_STEERING_SMOOTH_HINT");
   igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_STEERING_LIMITS"));igPopTextWrapPos();igEndChild();igSeparator();
   if(igButton(LocalizeLabel("TEXT_REVERSE_DEFAULTS"),(ImVec2){0,0}))user_settings_steering_default(s);
   igSameLine(0,10);if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  }igEndPopup();
 }igPopStyleVar(2);
}
