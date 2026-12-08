/*
 * File:   app/src/ui/rewards_center.inc
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - Rewards Center overview tiles
 *  - The inventory mute toggle sits at the header's top right (inventory_mute_button, gifts_ui.inc)
 */
// The Rewards Center (2026-11-22, included by social_ui.c after clan_fullscreen.inc): a full-screen window over the
// whole game window holding the Rewards tabs (Points, Quests, Store, Inventory, VIP). My Profile's Rewards page now
// shows only a centred "Rewards Center" button that opens it; rewards_open (gifts_ui.inc) opens it straight away.
//
// Discovery: one "New" bubble (REWARDS_CENTER, settings.c) on that button, counted on the cogwheel and the Rewards
// page of the settings navigation. Clicking Rewards in the navigation does not clear it; opening the center does.

// The page's button: centred in the Rewards page, with the counts of what waits inside (quests to claim, new items,
// later additions not seen yet) and its own "New" bubble.
static void rewards_center_entry(const social_snapshot* d){
  ImVec2 room;igGetContentRegionAvail(&room);
  char label[128],icon[5];emoji_utf8(0xe99f,icon);snprintf(label,sizeof(label),"%s  %s###rewards_center_open",icon,LocalizeText("TEXT_REWARDS_CENTER"));
  ImVec2 text;igCalcTextSize(&text,label,strstr(label,"###"),true,-1);
  ImVec2 size={fmaxf(text.x+igGetStyle()->FramePadding.x*2+36,igGetFontSize()*12),igGetFrameHeight()*1.8f};
  float hint_height=igGetTextLineHeightWithSpacing()*2;
  float top=fmaxf(0,(room.y-size.y-hint_height-10)*.5f);igSetCursorPosY(igGetCursorPosY()+top);
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.38f,.82f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.5f,1,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.08f,.3f,.68f,1});
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,10);
  bool open=igButton(label,size);
  igPopStyleVar(1);igPopStyleColor(3);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_REWARDS_CENTER_HINT"));
  // What waits inside, apart from the center itself (its own bubble below).
  int waiting=claimable_quests(d)+top_up_claimable(d)+inventory_new_total(d)+rewards_discovery_count()-!ui_settings_seen("REWARDS_CENTER");
  {ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+4},waiting);}
  item_new_bubble("REWARDS_CENTER");
  igSpacing();
  {const char* hint=LocalizeText("TEXT_REWARDS_CENTER_HINT");ImVec2 hint_size;igCalcTextSize(&hint_size,hint,NULL,false,-1);
   igGetContentRegionAvail(&room);if(room.x>hint_size.x)igSetCursorPosX(igGetCursorPosX()+(room.x-hint_size.x)*.5f);igTextDisabled("%s",hint);}
  if(open)rewards_center_open=true;
}

// One tile of the center's header: an icon, a value and its name. Clicking it brings tab forward.
static void rewards_center_tile(ImVec2 at,ImVec2 size,ImWchar icon,const char* value,const char* name,ImVec4 accent,int tab,int count){
  ImDrawList* draw=igGetWindowDrawList();igSetCursorScreenPos(at);igPushID_Int(tab);
  bool clicked=igInvisibleButton("##rewards_tile",size,0);bool hovered=igIsItemHovered(0);igPopID();
  ImU32 ink=igColorConvertFloat4ToU32(accent);
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+size.x,at.y+size.y},hovered?0xd0302820:0xb0141010,10,0);
  ImDrawList_AddRect(draw,at,(ImVec2){at.x+size.x,at.y+size.y},(ink&0xffffff)|(hovered?0xc0000000:0x60000000),10,0,1.5f);
  float pad=12,font=igGetFontSize();char glyph[5]="";emoji_utf8(icon,glyph);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+pad,at.y+pad},ink,glyph,NULL);
  ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+size.x-4,at.y+size.y},true);
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
  if(bold)ImDrawList_AddText_FontPtr(draw,bold,font*1.45f,(ImVec2){at.x+pad+font+8,at.y+pad-font*.2f},0xffffffff,value,NULL,0,NULL);
  else ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+pad+font+8,at.y+pad},0xffffffff,value,NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+pad,at.y+size.y-pad-font},0xffb4bcc6,name,NULL);
  ImDrawList_PopClipRect(draw);
  if(count>0)toolbar_bubble((ImVec2){at.x+size.x-4,at.y+4},count);
  if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
  if(clicked)rewards_tab_request=tab;
}

// The header: the title and a line of tiles (quest points, clan points, inventory, VIP) that lead to their tabs.
static void rewards_center_header(const social_snapshot* d){
  ImVec2 top,span;igGetCursorScreenPos(&top);igGetContentRegionAvail(&span);
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   char icon[5],title[128];emoji_utf8(0xe99f,icon);snprintf(title,sizeof(title),"%s  %s",icon,LocalizeText("TEXT_REWARDS_CENTER"));
   if(bold)igPushFont(bold,bold->LegacySize*1.6f);igTextColored((ImVec4){1,.85f,.35f,1},"%s",title);if(bold)igPopFont();}
  // The inventory's mute toggle in the top-right corner, level with the title.
  {ImVec2 after,lo,hi;igGetCursorScreenPos(&after);igGetItemRectMin(&lo);igGetItemRectMax(&hi);float side=fmaxf(hi.y-lo.y,igGetFrameHeight());
   igSetCursorScreenPos((ImVec2){top.x+span.x-side,lo.y+(hi.y-lo.y-side)*.5f});inventory_mute_button(side);igSetCursorScreenPos(after);}
  igTextDisabled("%s",LocalizeText("TEXT_REWARDS_CENTER_HINT"));
  igSpacing();
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  const float gap=12;int columns=room.x>=760?4:2;float width=(room.x-gap*(columns-1))/columns,height=igGetFontSize()*2.2f+30;
  const social_profile* me=social_get_profile(d,d->self_id);bool vip=me&&me->vip;time_t now=time(NULL);
  char quest[24],clan[24],items[24],vip_left[48];points_text(d->self_points,quest,sizeof(quest));points_text(d->wallet.clan_points,clan,sizeof(clan));
  int item_count=d->wallet.vip[0]+d->wallet.vip[1]+d->wallet.vip[2]+d->wallet.tag_slot_items;for(int k=0;k<7;k++)item_count+=d->wallet.vip_level.passes[k];snprintf(items,sizeof(items),"%d",item_count);
  if(vip&&(d->wallet.vip_permanent||d->wallet.vip_until<=now))snprintf(vip_left,sizeof(vip_left),"\xe2\x88\x9e");
  else if(vip)gift_time_left(d->wallet.vip_until-now,vip_left,sizeof(vip_left));
  else snprintf(vip_left,sizeof(vip_left),"%s",LocalizeText("TEXT_REWARDS_CENTER_NO_VIP"));
  struct {ImWchar icon;const char* value;const char* name;ImVec4 accent;int tab,count;} tiles[4]={
    {0xe93b,quest,LocalizeText("TEXT_REWARDS_CENTER_QUEST_POINTS"),(ImVec4){.4f,.85f,1,1},REWARDS_TAB_POINTS,claimable_quests(d)},
    {0xe93a,clan,LocalizeText("TEXT_CLAN_POINTS_TITLE"),(ImVec4){.93f,.76f,.3f,1},REWARDS_TAB_STORE,0},
    {0xe95c,items,LocalizeText("TEXT_REWARDS_CENTER_ITEMS"),(ImVec4){.4f,1,.5f,1},REWARDS_TAB_INVENTORY,inventory_new_total(d)},
    {0xe919,vip_left,LocalizeText("TEXT_REWARDS_VIP"),(ImVec4){.77f,.55f,1,1},REWARDS_TAB_VIP,0},
  };
  for(int i=0;i<4;i++){int row=i/columns,col=i%columns;
    rewards_center_tile((ImVec2){at.x+col*(width+gap),at.y+row*(height+gap)},(ImVec2){width,height},tiles[i].icon,tiles[i].value,tiles[i].name,tiles[i].accent,tiles[i].tab,tiles[i].count);}
  int rows=(4+columns-1)/columns;igSetCursorScreenPos(at);igDummy((ImVec2){room.x,rows*height+(rows-1)*gap});
}

// The whole window. Back (or Escape) closes it and leaves My Profile's Rewards page behind it.
static void draw_rewards_center(void){
  if(!rewards_center_open)return;
  const social_snapshot* d=social_service_get(&service);
  if(!social_get_profile(d,d->self_id)){rewards_center_open=false;return;}
  ImGuiStyle style=social_modern_begin();
  ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos(viewport->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(viewport->WorkSize,ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,14}));
  // Not raised when clicked: a popup or window opened from it (a gift, a profile) stays over it. Raised once when it opens.
  static int shown_frame=-10;bool appearing=igGetFrameCount()>shown_frame+1;shown_frame=igGetFrameCount();
  bool visible=igBegin("##rewards_center_page",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  igPopStyleVar(1);
  if(visible)ui_social_theme_background();
  ImVec4 glass=igGetStyle()->Colors[ImGuiCol_WindowBg];glass.w=.55f;
  if(appearing){igBringWindowToDisplayFront(igGetCurrentWindow());igFocusWindow(igGetCurrentWindow(),0);}
  if(visible){
    track_social_keyboard_focus();
    // Shown: the center's own bubble goes (the page button and the counts on the way to it).
    ui_settings_mark_seen("REWARDS_CENTER");
    char back[128];snprintf(back,sizeof(back),"  %s###rewards_center_back",LocalizeText("TEXT_BACK_76900F1B"));
    if(igButton(back,(ImVec2){0,0}))rewards_center_open=false;
    igSameLine(0,14);igAlignTextToFramePadding();igTextDisabled("%s  \xe2\x80\xba  %s",LocalizeText("TEXT_MY_PROFILE_991BFA01"),LocalizeText("TEXT_REWARDS_CENTER"));
    igSpacing();igSpacing();
    rewards_center_header(d);
    igSpacing();igSpacing();
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,glass);igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,16}));
    ui_social_begin_child("##rewards_center_tabs",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
    igPopStyleVar(2);igPopStyleColor(1);
    rewards_center_tabs(d);
    igEndChild();
    if(!igIsPopupOpen_Str("",ImGuiPopupFlags_AnyPopupId)&&igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))rewards_center_open=false;
  }
  igEnd();social_modern_end(style);
}
