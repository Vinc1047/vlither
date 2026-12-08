/*
 * File:   app/src/ui/vip_bonuses.inc
 * Author: Vinc1047
 * Added:  2026-11-22
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - Opened from a player's diamond: only that player's VIP level and perks (V3, no old bonus list), or every level
 *    as cards in a bigger window (V2, vip_level_grid). The VIP tab's "See All VIP Levels" opens the grid.
 *  - Devs get an "Alternate style" button on the ladder: one level at a time (vip_level_single), a test look.
 *  - Keep the lines in step with the limits they describe (backend vip_levels.go and the files below).
 */
// VIP Bonuses (2026-11-22, included by social_ui.c after rewards_center.inc): clicking the VIP diamond beside a
// player's name (draw_vip_badge with its tooltip) opens this popup with everything VIP members get, grouped, and for
// a player without VIP a button to the Rewards Center's store.
//
// Keep the lines in step with the limits they describe (help TEXT_HELP_A_4, backend chat_voice.go, chat_images.go,
// tag slots, party joiners): a changed limit is changed here too.

static const char* const vip_bonus_groups[5]={"TEXT_VIP_BONUS_GROUP_GAME","TEXT_VIP_BONUS_GROUP_CLIPS","TEXT_VIP_BONUS_GROUP_CHAT","TEXT_VIP_BONUS_GROUP_PROFILE","TEXT_VIP_BONUS_GROUP_PERMANENT"};
// level: the VIP level that brings it (the permanent group came with SVIP, animated tags with SVIP 1).
static const struct {int group;const char* key;int level;} vip_bonus_lines[]={
  {0,"TEXT_VIP_BONUS_FPS",1},{0,"TEXT_VIP_BONUS_QUALITY",1},{0,"TEXT_VIP_BONUS_SKIN_CLONE",1},{0,"TEXT_VIP_BONUS_PARTY",1},
  {1,"TEXT_VIP_BONUS_RECORDING",1},{1,"TEXT_VIP_BONUS_RECORDING_IDENTITY",1},{1,"TEXT_VIP_BONUS_KILLCAM",1},{1,"TEXT_VIP_BONUS_SAVE_THAT",1},{1,"TEXT_VIP_BONUS_CLIP_FPS",1},{1,"TEXT_VIP_BONUS_UPLOAD_QUEUE",1},
  {2,"TEXT_VIP_BONUS_HISTORY",1},{2,"TEXT_VIP_BONUS_IMAGES",1},{2,"TEXT_VIP_BONUS_VOICE",1},{2,"TEXT_VIP_BONUS_EFFECTS",1},{2,"TEXT_VIP_BONUS_STICKERS",1},
  {3,"TEXT_VIP_BONUS_AVATAR_GIF",1},{3,"TEXT_VIP_BONUS_BANNER",1},{3,"TEXT_VIP_BONUS_TAG_LIST",1},{3,"TEXT_VIP_BONUS_TAG_SLOTS",1},
  {4,"TEXT_VIP_BONUS_PERM_TAG_GIF",5},{4,"TEXT_VIP_BONUS_PERM_IMAGES",4},{4,"TEXT_VIP_BONUS_PERM_VOICE",4},{4,"TEXT_VIP_BONUS_PERM_PARTY",4},
};

// The look (user, 2026-11-23): the title and every number in the lines in the diamond blue of the :444 server
// addresses, with the same band of light moving across them (title_screen.c glow_text_at, here letter by letter in
// UTF-8 so accented titles work), and a soft blue glow behind the big diamond. Without the player's effects
// (enhanced_visuals) they are plain blue and still.
static const float vip_blue[3]={.35f,.78f,1};
// The same in any colour: a VIP level's (vip_levels_ui.inc).
static void vip_glow_text_in(ImDrawList* draw,ImVec2 at,const char* text,const char* end,bool effects,float phase,ImVec4 color){
  if(!end)end=text+strlen(text);ImU32 base=igColorConvertFloat4ToU32((ImVec4){color.x,color.y,color.z,1});
  if(!effects){ImDrawList_AddText_Vec2(draw,at,base,text,end);return;}
  ImU32 halo=igColorConvertFloat4ToU32((ImVec4){color.x,color.y,color.z,.16f});
  // halo spread follows the font: a fixed 1.4 px smeared the small extras lines
  float spread=fminf(1.4f,igGetFontSize()*.04f);
  for(int k=0;k<8;k++){float a=k*.7853982f;ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+cosf(a)*spread,at.y+sinf(a)*spread},halo,text,end);}
  ImVec2 size;igCalcTextSize(&size,text,end,false,-1);float band=fmodf((float)igGetTime()*70+phase,size.x+240)-80,x=0;
  // letters placed by the width of the text up to them: CalcTextSize rounds each single letter up, which drifted long lines off the halo
  for(const char* c=text;c<end;){const char* next=c+1;while(next<end&&((unsigned char)*next&0xc0)==0x80)next++;
    ImVec2 upto;igCalcTextSize(&upto,text,next,false,-1);float distance=fabsf((x+upto.x)*.5f-band),light=distance<26?1-distance/26:0;light*=light;
    ImVec4 shade={color.x+(1-color.x)*light,color.y+(1-color.y)*light,color.z+(1-color.z)*light,1};
    ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+x,at.y},igColorConvertFloat4ToU32(shade),c,next);x=upto.x;c=next;}
}
static void vip_glow_text(ImDrawList* draw,ImVec2 at,const char* text,const char* end,bool effects,float phase){
  vip_glow_text_in(draw,at,text,end,effects,phase,(ImVec4){vip_blue[0],vip_blue[1],vip_blue[2],1});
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
      ImVec2 at;igGetCursorScreenPos(&at);ui_social_vip_icon(at.x+2,at.y+(igGetTextLineHeight()-gem)*.5f,gem,vip_bonus_lines[i].level);
      igIndent(gem+12);vip_bonus_line(LocalizeText(vip_bonus_lines[i].key),effects);igUnindent(gem+12);}
    igSpacing();
  }
}
// A window of its own rather than an ImGui popup: opening one from the top level would close a popup the diamond was
// clicked in (a profile popup, a chat's member list). Close or Escape closes it.
static bool vip_bonuses_open,vip_bonuses_ladder;
static void draw_vip_bonuses_popup(void){
  static int drawn_frame=-1;if(drawn_frame==igGetFrameCount())return;drawn_frame=igGetFrameCount();
  bool appearing=false;if(vip_bonuses_requested){vip_bonuses_requested=false;appearing=true;vip_alt_page=0;vip_bonuses_open=true;vip_bonuses_ladder=vip_bonuses_want_ladder;vip_bonuses_want_ladder=false;}
  if(!vip_bonuses_open)return;
  ImGuiViewport* viewport=igGetMainViewport();
  // The grid of all levels wants room; one player's perks a narrow window. Resized when switching.
  static int sized_for=-1;bool grid_size=vip_bonuses_ladder&&!(vip_ladder_alt&&ui_social_is_developer());
  if(appearing||sized_for!=grid_size){sized_for=grid_size;
    ImVec2 size=grid_size?(ImVec2){fminf(igGetFontSize()*62,viewport->Size.x-60),fminf(igGetFontSize()*46,viewport->Size.y-60)}:(ImVec2){fminf(560,viewport->Size.x-60),fminf(igGetFontSize()*34,viewport->Size.y-60)};
    igSetNextWindowSize(size,ImGuiCond_Always);
    if(!appearing)igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});}
  ImGuiStyle style=social_modern_begin();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));
  if(appearing){igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});igSetNextWindowFocus();}
  bool visible=igBegin("###vip_bonuses_window",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings);
  igPopStyleVar(1);
  if(appearing)igBringWindowToDisplayFront(igGetCurrentWindow());
  if(!visible){igEnd();social_modern_end(style);return;}
  // Whose perks: the player whose diamond was clicked (their level), else the ladder. The diamond over the title.
  bool effects=social_env&&social_env->usr->usrs.enhanced_visuals;
  const social_snapshot* d=social_service_get(&service);const social_profile* me=d?social_get_profile(d,d->self_id):NULL;
  const social_profile* who=d&&vip_bonuses_player?social_get_profile(d,vip_bonuses_player):NULL;
  int who_level=who&&who->vip?(who->vip_level>0?who->vip_level:1):0,own=me&&me->vip?(me->vip_level>0?me->vip_level:1):0;
  bool perks=who_level>0&&!vip_bonuses_ladder;int shown=perks?who_level:own;
  ImVec4 tint=shown?vip_level_vec4(shown):(ImVec4){vip_blue[0],vip_blue[1],vip_blue[2],1};
  float badge=44;ImVec2 room,pos;igGetContentRegionAvail(&room);igGetCursorScreenPos(&pos);
  {ImVec2 c={pos.x+room.x*.5f,pos.y+badge*.5f};float pulse=effects?.5f+.5f*sinf((float)igGetTime()*2.6f):.5f;ImDrawList* draw=igGetWindowDrawList();
    for(int k=6;k>=1;k--){float r=badge*.32f+k*(4+pulse*2.5f);ImDrawList_AddCircleFilled(draw,c,r,igColorConvertFloat4ToU32((ImVec4){tint.x,tint.y,tint.z,(.05f+.03f*pulse)*(7-k)/6.f}),32);}}
  ui_social_vip_gem(igGetWindowDrawList(),pos.x+(room.x-badge)*.5f,pos.y,badge,shown);igDummy((ImVec2){1,badge+6});
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   if(bold)igPushFont(bold,bold->LegacySize*1.5f);else igPushFont(igGetFont(),igGetFontSize()*1.5f);
   char heading[160];if(perks)snprintf(heading,sizeof(heading),LocalizeText("TEXT_VIP_BONUSES_THEIR"),who->name);else snprintf(heading,sizeof(heading),"%s",LocalizeText("TEXT_VIP_BONUSES_TITLE"));
   {ImVec2 size,room,at;igCalcTextSize(&size,heading,NULL,false,-1);igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));
    igGetCursorScreenPos(&at);igDummy(size);vip_glow_text_in(igGetWindowDrawList(),at,heading,NULL,effects,0,tint);}igPopFont();}
  if(perks)centered_heading(ui_social_vip_level_name(who_level),vip_level_vec4(who_level));
  else centered_heading(LocalizeText("TEXT_VIP_BONUSES_SUBTITLE"),(ImVec4){.65f,.7f,.75f,1});
  igSpacing();
  // Their perks or the ladder, then everything VIP brings, scrolled; the buttons stay below.
  float buttons=igGetFrameHeightWithSpacing()+igGetStyle()->ItemSpacing.y*2;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});
  ui_social_begin_child("##vip_bonus_list",(ImVec2){0,-buttons},0,0);igPopStyleColor(1);
  if(perks)vip_level_perk_cards(who_level,effects);
  else if(vip_ladder_alt&&ui_social_is_developer())vip_level_single(own,effects);
  else vip_level_grid(d,own,effects);
  igEndChild();
  igSpacing();
  // Their perks <-> all levels; a player without VIP is led to the store; Close (or Escape) closes it.
  bool get=me&&!me->vip;
  const char* toggle=who_level?LocalizeText(perks?"TEXT_VIP_ALL_LEVELS":"TEXT_VIP_THEIR_PERKS"):NULL;
  const char* get_label=LocalizeText("TEXT_VIP_BONUSES_GET"),*close_label=LocalizeText("TEXT_CLOSE_7D9EB7AC");
  float spacing=igGetStyle()->ItemSpacing.x;
  const char* alt=!perks&&ui_social_is_developer()?LocalizeText(vip_ladder_alt?"TEXT_VIP_GRID_STYLE":"TEXT_VIP_ALT_STYLE"):NULL;
  center_row((toggle?action_width(toggle)+spacing:0)+(alt?action_width(alt)+spacing:0)+(get?action_width(get_label)+spacing:0)+action_width(close_label));
  if(alt){if(igButton(LocalizeLabel(vip_ladder_alt?"TEXT_VIP_GRID_STYLE":"TEXT_VIP_ALT_STYLE"),(ImVec2){0,0}))vip_ladder_alt=!vip_ladder_alt;
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_VIP_ALT_STYLE_HINT"));igSameLine(0,-1);}
  if(toggle){if(igButton(LocalizeLabel(perks?"TEXT_VIP_ALL_LEVELS":"TEXT_VIP_THEIR_PERKS"),(ImVec2){0,0}))vip_bonuses_ladder=!vip_bonuses_ladder;igSameLine(0,-1);}
  if(get){if(colored_action(LocalizeLabel("TEXT_VIP_BONUSES_GET"),true)){vip_bonuses_open=false;social_open=true;rewards_open(REWARDS_TAB_VIP);}igSameLine(0,-1);}
  if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))vip_bonuses_open=false;
  if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))vip_bonuses_open=false;
  igEnd();
  social_modern_end(style);
}
