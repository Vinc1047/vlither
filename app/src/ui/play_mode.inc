#include "singleplayer_config.inc"

static void title_play_mode_tooltip(int mode,bool beside_option){
 ImVec2 row_low={0},row_high={0},popup={0},popup_size={0};float wrap=igGetFontSize()*24;
 if(beside_option){
  igGetItemRectMin(&row_low);igGetItemRectMax(&row_high);igGetWindowPos(&popup);igGetWindowSize(&popup_size);
  ImGuiViewport* viewport=igGetMainViewport();float x=popup.x+popup_size.x+fmaxf(36,igGetFontSize()*1.5f);
  // Explicitly anchor to the row, never the moving mouse cursor. Wrap to the
  // available space on the right so ordinary desktop windows stay on-screen.
  wrap=fminf(wrap,fmaxf(100,viewport->WorkPos.x+viewport->WorkSize.x-x-igGetStyle()->WindowPadding.x*2-8));
  igSetNextWindowPos((ImVec2){x,row_low.y},ImGuiCond_Always,(ImVec2){0,0});
 }
 igBeginTooltip();igPushTextWrapPos(wrap);
 igTextUnformatted(LocalizeText(mode==1?"TEXT_PLAY_INCOGNITO_HINT":mode==2?"TEXT_PLAY_ANONYMOUS_HINT":mode==3?"TEXT_PLAY_AI_HINT":mode==4?"TEXT_PLAY_SINGLEPLAYER_HINT":mode==5?"TEXT_PLAY_PEPE_RUN_HINT":"TEXT_PLAY_NORMAL_HINT"),NULL);
 if(mode==3&&!ai_model_ready()){igSpacing();igTextColored((ImVec4){1,.65f,.25f,1},"%s",LocalizeText("TEXT_AI_NEED_MODEL"));}
 if(mode==1){igSpacing();igTextUnformatted(LocalizeText("TEXT_PLAY_INCOGNITO_CLAN"),NULL);}
 igPopTextWrapPos();
 if(beside_option){
  ImVec2 tip;igGetWindowPos(&tip);float a=popup.x+popup_size.x+8,b=tip.x-8,y=(row_low.y+row_high.y)*.5f;
  if(b>a+8){
   ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(igGetMainViewport());ImU32 color=igGetColorU32_Col(ImGuiCol_Text,.85f);float head=fminf(5,(b-a)*.22f);
   ImDrawList_AddLine(draw,(ImVec2){a,y},(ImVec2){b,y},color,1.5f);
   ImDrawList_AddLine(draw,(ImVec2){a,y},(ImVec2){a+head,y-head},color,1.5f);ImDrawList_AddLine(draw,(ImVec2){a,y},(ImVec2){a+head,y+head},color,1.5f);
   ImDrawList_AddLine(draw,(ImVec2){b,y},(ImVec2){b-head,y-head},color,1.5f);ImDrawList_AddLine(draw,(ImVec2){b,y},(ImVec2){b-head,y+head},color,1.5f);
  }
 }
 igEndTooltip();
}
static bool title_play_button(tenv* env,float width){
  user_settings* usrs=&env->usr->usrs;
  // Full-width split Play control: the selected mode is saved immediately. AI Controlled (3) is there only while
  // "Enable AI Training" is on (Debug Menu -> Experiments), and plays only with a trained model.
  bool ai_shown=usrs->ai_training_enabled;int modes=6;
  // Pepe Runner (5) only while the social server says it is on (pepe_run_available).
  bool pepe_shown=pepe_run_available();
  bool mode_new=(pepe_shown&&!ui_settings_seen("TEXT_PLAY_PEPE_RUN"))||!ui_settings_seen("TEXT_PLAY_SINGLEPLAYER")||!ui_settings_seen("TEXT_PLAY_MODE")||(ai_shown&&!ui_settings_seen("TEXT_PLAY_AI"));
  float mode_side=igGetFrameHeight(),badge_width=ui_settings_new_bubble_width();
  float dropdown_width=mode_side+(mode_new?badge_width+8:0);
  int mode=usrs->play_mode>=0&&usrs->play_mode<modes?usrs->play_mode:0;
  if(mode==3&&(!ai_shown||!ai_model_ready()))mode=0;
  if(mode==5&&!pepe_shown)mode=0;
  const char* mode_keys[]={"TEXT_PLAY_86B9FB70","TEXT_PLAY_INCOGNITO","TEXT_PLAY_ANONYMOUS","TEXT_PLAY_AI","TEXT_PLAY_SINGLEPLAYER","TEXT_PLAY_PEPE_RUN"};
  // Pepe Runner's icon is Pepe himself (drawn over the room these spaces keep), not an emoji.
  const char* mode_icons[]={"","\xF0\x9F\x95\xB5  ","\xF0\x9F\x94\x92  ","\xF0\x9F\xA4\x96  ","\xF0\x9F\x8E\xAE  ","      "};
  char play_label[192];snprintf(play_label,sizeof(play_label),"%s%s###selected_play",mode_icons[mode],LocalizeText(mode_keys[mode]));
  // An ordinary game with an activated clan names it: "<clan icon> Play - TAG".
  char clan_tag[64];
  if(mode==0&&ui_social_current_clan(clan_tag,sizeof(clan_tag),NULL,0))snprintf(play_label,sizeof(play_label),"\xee\xa5\xb2  %s - %s###selected_play",LocalizeText(mode_keys[mode]),clan_tag);
  bool play=igButton(play_label,(ImVec2){width-dropdown_width,0});
  if(mode==5){ImVec2 lo,hi,text;igGetItemRectMin(&lo);igGetItemRectMax(&hi);igCalcTextSize(&text,play_label,NULL,true,-1);float side=hi.y-lo.y,x=(lo.x+hi.x-text.x)*.5f;pepe_run_icon(igGetWindowDrawList(),(ImVec2){x,lo.y+1},(ImVec2){x+side-2,hi.y-1});}
  // AI Controlled first asks which style the AI plays (it can be switched in game too).
  if(play&&mode==4&&!usrs->singleplayer_skip_setup){play=false;igOpenPopup_Str("##singleplayer_options",0);}
  if(play&&mode==3){play=false;igOpenPopup_Str("##ai_style_choice",0);}
  // Only continuous hover of the main action counts. Returning from another
  // screen, moving onto the arrow, or changing modes starts a fresh delay.
  static double hover_from=-1;static int hover_mode=-1,hover_frame=-2;
  int frame=igGetFrameCount();
  if(igIsItemHovered(0)){
    if(hover_from<0||hover_mode!=mode||hover_frame!=frame-1)hover_from=igGetTime();
    hover_mode=mode;hover_frame=frame;
    if(igGetTime()-hover_from>=1.5)title_play_mode_tooltip(mode,false);
  }else{hover_from=-1;hover_mode=-1;}
  igSameLine(0,0);
  if(igButton("##play_mode",(ImVec2){dropdown_width,mode_side})){ui_settings_mark_seen("TEXT_PLAY_MODE");igOpenPopup_Str("##play_mode_options",0);}
  ImVec2 arrow_low,arrow_high;igGetItemRectMin(&arrow_low);igGetItemRectMax(&arrow_high);
  float cx=arrow_low.x+mode_side*.5f,cy=(arrow_low.y+arrow_high.y)*.5f,r=mode_side*.13f;
  ImDrawList_AddTriangleFilled(igGetWindowDrawList(),(ImVec2){cx-r,cy-r*.5f},(ImVec2){cx+r,cy-r*.5f},(ImVec2){cx,cy+r},igGetColorU32_Col(ImGuiCol_Text,1));
  if(mode_new)ui_settings_new_bubble_for(arrow_low.x+mode_side,arrow_low.y,mode_side, "TEXT_PLAY_MODE");
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_PLAY_MODE"));
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
  if(igIsPopupOpen_Str("##play_mode_options",0)){
    // Reserve the badge column before ImGui measures the popup. Drawing beyond
    // a Selectable's right edge does not grow its window and clips the pill.
    float widest=0;
    for(int i=0;i<modes;i++){
      if(i==3&&!ai_shown)continue;
      if(i==5&&!pepe_shown)continue;
      ImVec2 size;char label[192];snprintf(label,sizeof(label),"%s%s",mode_icons[i],LocalizeText(mode_keys[i]));
      igCalcTextSize(&size,label,NULL,false,-1);widest=fmaxf(widest,size.x);
    }
    ImVec2 inset=ui_social_window_padding((ImVec2){12,10});
    igSetNextWindowSize((ImVec2){widest+badge_width+24+inset.x*2,0},ImGuiCond_Always);
  }
  if(igBeginPopup("##play_mode_options",0)){
    igTextDisabled("%s",LocalizeText("TEXT_PLAY_MODE"));
    for(int i=0;i<modes;i++){
      if(i==3&&!ai_shown)continue;
      if(i==5&&!pepe_shown)continue;
      char label[192];snprintf(label,sizeof(label),"%s%s###play_mode_%d",mode_icons[i],LocalizeText(mode_keys[i]),i);
      bool off=i==3&&!ai_model_ready();
      bool chosen_now=igSelectable_Bool(label,mode==i,off?ImGuiSelectableFlags_Disabled:0,(ImVec2){0,0});
      if(i==5){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);float side=hi.y-lo.y;pepe_run_icon(igGetWindowDrawList(),(ImVec2){lo.x,lo.y},(ImVec2){lo.x+side,hi.y});}
      if(i==5&&chosen_now)ui_settings_mark_seen("TEXT_PLAY_PEPE_RUN");
      if(chosen_now){usrs->play_mode=i;usrs->play_mode_signature=0x504c5931;usrs->incognito=i==1;save_user_settings(usrs);ui_settings_mark_seen(i==3?"TEXT_PLAY_AI":i==4?"TEXT_PLAY_SINGLEPLAYER":"TEXT_PLAY_MODE");igCloseCurrentPopup();}
      const char* new_key=i==5?"TEXT_PLAY_PEPE_RUN":i==4?"TEXT_PLAY_SINGLEPLAYER":i==3?"TEXT_PLAY_AI":NULL;
      if(new_key&&!ui_settings_seen(new_key)){
        ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
        ui_settings_new_bubble_for(hi.x-badge_width-8,lo.y,hi.y-lo.y, new_key);
      }
      if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))title_play_mode_tooltip(i,true);
    }
    igEndPopup();
  }
  if(igBeginPopup("##ai_style_choice",0)){
    igTextDisabled("%s",LocalizeText("TEXT_AI_PICK_STYLE"));
    for(int s=0;s<AI_STYLES;s++)if(igSelectable_Bool(LocalizeLabel(ai_style_key(s)),usrs->ai_style==s,0,(ImVec2){0,0})){usrs->ai_style=s;save_user_settings(usrs);play=true;igCloseCurrentPopup();}
    igEndPopup();
  }
  if(igIsPopupOpen_Str("##singleplayer_options",0)){
    ImGuiViewport* viewport=igGetMainViewport();
    igSetNextWindowPos((ImVec2){viewport->WorkPos.x+viewport->WorkSize.x*.5f,viewport->WorkPos.y+viewport->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
    igSetNextWindowSize((ImVec2){fminf(480,viewport->WorkSize.x-32),0},ImGuiCond_Always);
  }
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,18}));
  igPushStyleVar_Float(ImGuiStyleVar_PopupRounding,10);
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
  if(igBeginPopupModal("##singleplayer_options",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoResize)){
    igTextColored((ImVec4){.4f,.83f,1,1},"\xF0\x9F\x8E\xAE  %s",LocalizeText("TEXT_SINGLEPLAYER_CONFIG_TITLE"));
    igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_PLAY_SINGLEPLAYER_HINT"),NULL);igPopTextWrapPos();
    igSpacing();singleplayer_config_controls(usrs);igSpacing();
    ImVec2 room;igGetContentRegionAvail(&room);float action=(room.x-igGetStyle()->ItemSpacing.x)*.5f;
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.08f,.34f,.20f,1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.12f,.48f,.28f,1});
    if(igButton(LocalizeText("TEXT_PLAY_86B9FB70"),(ImVec2){action,igGetFrameHeight()*1.3f})){
      save_user_settings(usrs);ui_settings_mark_seen("TEXT_SINGLEPLAYER_BOTS");ui_settings_mark_seen("TEXT_SINGLEPLAYER_SMARTNESS");ui_settings_mark_seen("SINGLEPLAYER_LIMIT_516");ui_settings_mark_seen("TEXT_SINGLEPLAYER_SKIP_SETUP");play=true;igCloseCurrentPopup();
    }
    igPopStyleColor(2);igSameLine(0,-1);
    if(igButton(LocalizeText("TEXT_CANCEL_19766ED6"),(ImVec2){action,igGetFrameHeight()*1.3f})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
    igEndPopup();
  }
  igPopStyleVar(3);
  igPopStyleVar(1);
  return play;
}
