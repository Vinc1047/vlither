// VIP Bonuses (2026-11-22, included by social_ui.c after rewards_center.inc): clicking the VIP diamond beside a
// player's name (draw_vip_badge with its tooltip) opens this popup with everything VIP members get, grouped, and for
// a player without VIP a button to the Rewards Center's store.
//
// Keep the lines in step with the limits they describe (help TEXT_HELP_A_4, backend chat_voice.go, chat_images.go,
// tag slots, party joiners): a changed limit is changed here too.

static const char* const vip_bonus_groups[5]={"TEXT_VIP_BONUS_GROUP_GAME","TEXT_VIP_BONUS_GROUP_CLIPS","TEXT_VIP_BONUS_GROUP_CHAT","TEXT_VIP_BONUS_GROUP_PROFILE","TEXT_VIP_BONUS_GROUP_PERMANENT"};
static const struct {int group;const char* key;} vip_bonus_lines[]={
  {0,"TEXT_VIP_BONUS_FPS"},{0,"TEXT_VIP_BONUS_QUALITY"},{0,"TEXT_VIP_BONUS_SKIN_CLONE"},{0,"TEXT_VIP_BONUS_PARTY"},
  {1,"TEXT_VIP_BONUS_RECORDING"},{1,"TEXT_VIP_BONUS_RECORDING_IDENTITY"},{1,"TEXT_VIP_BONUS_KILLCAM"},{1,"TEXT_VIP_BONUS_SAVE_THAT"},{1,"TEXT_VIP_BONUS_CLIP_FPS"},{1,"TEXT_VIP_BONUS_UPLOAD_QUEUE"},
  {2,"TEXT_VIP_BONUS_HISTORY"},{2,"TEXT_VIP_BONUS_IMAGES"},{2,"TEXT_VIP_BONUS_VOICE"},{2,"TEXT_VIP_BONUS_EFFECTS"},{2,"TEXT_VIP_BONUS_STICKERS"},
  {3,"TEXT_VIP_BONUS_AVATAR_GIF"},{3,"TEXT_VIP_BONUS_BANNER"},{3,"TEXT_VIP_BONUS_TAG_LIST"},{3,"TEXT_VIP_BONUS_TAG_SLOTS"},
  {4,"TEXT_VIP_BONUS_PERM_TAG_GIF"},{4,"TEXT_VIP_BONUS_PERM_IMAGES"},{4,"TEXT_VIP_BONUS_PERM_VOICE"},{4,"TEXT_VIP_BONUS_PERM_PARTY"},
};

// The look (user, 2026-11-23): the title and every number in the lines in the diamond blue of the :444 server
// addresses, with the same band of light moving across them (title_screen.c glow_text_at, here letter by letter in
// UTF-8 so accented titles work), and a soft blue glow behind the big diamond. Without the player's effects
// (enhanced_visuals) they are plain blue and still.
static const float vip_blue[3]={.35f,.78f,1};
static void vip_glow_text(ImDrawList* draw,ImVec2 at,const char* text,const char* end,bool effects,float phase){
  if(!end)end=text+strlen(text);ImU32 base=igColorConvertFloat4ToU32((ImVec4){vip_blue[0],vip_blue[1],vip_blue[2],1});
  if(!effects){ImDrawList_AddText_Vec2(draw,at,base,text,end);return;}
  ImU32 halo=igColorConvertFloat4ToU32((ImVec4){vip_blue[0],vip_blue[1],vip_blue[2],.16f});
  for(int k=0;k<8;k++){float a=k*.7853982f;ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+cosf(a)*1.4f,at.y+sinf(a)*1.4f},halo,text,end);}
  ImVec2 size;igCalcTextSize(&size,text,end,false,-1);float band=fmodf((float)igGetTime()*70+phase,size.x+240)-80,x=at.x;
  for(const char* c=text;c<end;){const char* next=c+1;while(next<end&&((unsigned char)*next&0xc0)==0x80)next++;
    ImVec2 one;igCalcTextSize(&one,c,next,false,-1);float distance=fabsf((x-at.x+one.x*.5f)-band),light=distance<26?1-distance/26:0;light*=light;
    ImVec4 shade={vip_blue[0]+(1-vip_blue[0])*light,vip_blue[1]+(1-vip_blue[1])*light,vip_blue[2]+(1-vip_blue[2])*light,1};
    ImDrawList_AddText_Vec2(draw,(ImVec2){x,at.y},igColorConvertFloat4ToU32(shade),c,next);x+=one.x;c=next;}
}
// A bonus line, wrapped at the column's width: its words with digits in them ("60", "3", "30") in the glowing blue.
static void vip_bonus_line(const char* text,bool effects){
  ImVec2 room;igGetContentRegionAvail(&room);float origin=igGetCursorPosX(),right=origin+room.x;bool line=false;size_t n=strlen(text);
  for(size_t at=0;at<n;){size_t end=at;bool space=text[at]==' ';while(end<n&&(text[end]==' ')==space)end++;
    ImVec2 size;igCalcTextSize(&size,text+at,text+end,false,-1);
    if(line&&igGetCursorPosX()+size.x>right){igNewLine();line=false;if(space){at=end;continue;}}
    bool number=false;for(size_t k=at;k<end;k++)if(text[k]>='0'&&text[k]<='9')number=true;
    if(number){ImVec2 pos;igGetCursorScreenPos(&pos);igDummy(size);vip_glow_text(igGetWindowDrawList(),pos,text+at,text+end,effects,pos.y*.6f);}
    else igTextUnformatted(text+at,text+end);
    igSameLine(0,0);line=true;at=end;}
  if(line)igNewLine();
}
// Every bonus, grouped, each with a small diamond. Also in an inventory VIP item's details (gifts_ui.inc).
static void vip_bonus_list(bool effects){
  float gem=igGetFontSize()*.8f;
  for(int g=0;g<5;g++){
    igSeparatorText(LocalizeText(vip_bonus_groups[g]));
    for(size_t i=0;i<sizeof(vip_bonus_lines)/sizeof(vip_bonus_lines[0]);i++){if(vip_bonus_lines[i].group!=g)continue;
      ImVec2 at;igGetCursorScreenPos(&at);draw_vip_badge((ImVec2){at.x+2,at.y+(igGetTextLineHeight()-gem)*.5f},gem,false);
      igIndent(gem+12);vip_bonus_line(LocalizeText(vip_bonus_lines[i].key),effects);igUnindent(gem+12);}
    igSpacing();
  }
}
// A window of its own rather than an ImGui popup: opening one from the top level would close a popup the diamond was
// clicked in (a profile popup, a chat's member list). Close or Escape closes it.
static bool vip_bonuses_open;
static void draw_vip_bonuses_popup(void){
  static int drawn_frame=-1;if(drawn_frame==igGetFrameCount())return;drawn_frame=igGetFrameCount();
  bool appearing=false;if(vip_bonuses_requested){vip_bonuses_requested=false;appearing=true;vip_bonuses_open=true;}
  if(!vip_bonuses_open)return;
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(560,viewport->Size.x-60),fminf(igGetFontSize()*40,viewport->Size.y-60)},ImGuiCond_Appearing);
  ImGuiStyle style=social_modern_begin();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));
  if(appearing){igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});igSetNextWindowFocus();}
  bool visible=igBegin("###vip_bonuses_window",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings);
  igPopStyleVar(1);
  if(appearing)igBringWindowToDisplayFront(igGetCurrentWindow());
  if(!visible){igEnd();social_modern_end(style);return;}
  // The diamond over a gold title, and what it is about.
  bool effects=social_env&&social_env->usr->usrs.enhanced_visuals;
  float badge=44;ImVec2 room,pos;igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);
  {ImVec2 c={pos.x+room.x*.5f,pos.y+badge*.5f};float pulse=effects?.5f+.5f*sinf((float)igGetTime()*2.6f):.5f;ImDrawList* draw=igGetWindowDrawList();
    for(int k=6;k>=1;k--){float r=badge*.32f+k*(4+pulse*2.5f);ImDrawList_AddCircleFilled(draw,c,r,igColorConvertFloat4ToU32((ImVec4){vip_blue[0],vip_blue[1],vip_blue[2],(.05f+.03f*pulse)*(7-k)/6.f}),32);}}
  draw_vip_badge((ImVec2){pos.x+(room.x-badge)*.5f,pos.y},badge,false);igDummy((ImVec2){1,badge+6});
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   if(bold)igPushFont(bold,bold->LegacySize*1.5f);else igPushFont(igGetFont(),igGetFontSize()*1.5f);
   {const char* title=LocalizeText("TEXT_VIP_BONUSES_TITLE");ImVec2 size,room,at;igCalcTextSize(&size,title,NULL,false,-1);igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));
    igGetCursorScreenPos(&at);igDummy(size);vip_glow_text(igGetWindowDrawList(),at,title,NULL,effects,0);}igPopFont();}
  centered_heading(LocalizeText("TEXT_VIP_BONUSES_SUBTITLE"),(ImVec4){.65f,.7f,.75f,1});
  igSpacing();
  // The bonuses, scrolled; the buttons stay below them.
  float buttons=igGetFrameHeightWithSpacing()+igGetStyle()->ItemSpacing.y*2;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});
  ui_social_begin_child("##vip_bonus_list",(ImVec2){0,-buttons},0,0);igPopStyleColor(1);
  vip_bonus_list(effects);
  igEndChild();
  igSpacing();
  // A player without VIP is led to the store; Close (or Escape) closes it.
  const social_snapshot* d=social_service_get(&service);const social_profile* me=d?social_get_profile(d,d->self_id):NULL;bool get=me&&!me->vip;
  const char* get_label=LocalizeText("TEXT_VIP_BONUSES_GET"),*close_label=LocalizeText("TEXT_CLOSE_7D9EB7AC");
  center_row((get?action_width(get_label)+igGetStyle()->ItemSpacing.x:0)+action_width(close_label));
  if(get){if(colored_action(LocalizeLabel("TEXT_VIP_BONUSES_GET"),true)){vip_bonuses_open=false;social_open=true;rewards_open(REWARDS_TAB_STORE);}igSameLine(0,-1);}
  if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))vip_bonuses_open=false;
  if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))vip_bonuses_open=false;
  igEnd();
  social_modern_end(style);
}
