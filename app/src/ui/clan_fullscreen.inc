// Alternate full-screen clan page for a clan's members (included by social_ui.c, after clan_section_body).
// It covers the whole game window: a hero with the banner, picture, name and tag, stat tiles that lead to their
// sections, the clan's section list down the left (clan_nav, wider) and the chosen section on the right, drawn
// by the same clan_section_body as the windowed dashboard.
//
// clan_fullscreen_view is chosen each time the clan page opens (clan_fullscreen_choose): full screen, unless the
// player is in an active game, where the windowed page opens so the game stays in view. The View button on both
// pages (clan_fullscreen_toggle) switches it for that opening; a game starting under the full-screen page drops it
// to the windowed one. The button carries the CLAN_FULLSCREEN_VIEW New bubble until acknowledged.
static bool clan_fullscreen_view;
static bool clan_fullscreen_in_game(void){
  return game_singleplayer_active()||(social_env&&(social_env->usr->gdata.conn!=DISCONNECTED||social_env->usr->gdata.curr_screen==PLAYING));
}
static void clan_fullscreen_choose(bool open,social_id team){
  static bool was_open,was_in_game;static social_id shown_team;bool in_game=clan_fullscreen_in_game();
  if(!open){was_open=false;return;}
  if(!was_open||team!=shown_team)clan_fullscreen_view=!in_game;
  else if(in_game&&!was_in_game)clan_fullscreen_view=false;
  was_open=true;shown_team=team;was_in_game=in_game;
}
static void clan_fullscreen_set(bool on){clan_fullscreen_view=on;}
static const char* clan_fullscreen_toggle_text(void){return LocalizeText(clan_fullscreen_view?"TEXT_CLAN_WINDOWED_VIEW":"TEXT_CLAN_FULLSCREEN_VIEW");}
// The switch between the windowed clan page and the full-screen one, with its New bubble beside it.
static void clan_fullscreen_toggle(void){
  char label[128];snprintf(label,sizeof(label),"%s###clan_fs_toggle",clan_fullscreen_toggle_text());
  if(igButton(label,(ImVec2){0,0})){ui_settings_mark_seen("CLAN_FULLSCREEN_VIEW");clan_fullscreen_set(!clan_fullscreen_view);}
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLAN_VIEW_TOOLTIP"));
  if(!ui_settings_seen("CLAN_FULLSCREEN_VIEW")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,"CLAN_FULLSCREEN_VIEW");}
}
// The switch's width, its New bubble included while it shows.
static float clan_fullscreen_toggle_width(void){
  return action_width(clan_fullscreen_toggle_text())+(ui_settings_seen("CLAN_FULLSCREEN_VIEW")?0:ui_settings_new_bubble_width()+4);
}
// The heading over the chosen section.
static const char* clan_fullscreen_section_key(int section,bool manager){
  switch(section){
    case CLAN_MEMBERS:case CLAN_MANAGE_MEMBERS:return "TEXT_MEMBERS_1044A4C0";
    case CLAN_STATS:return "TEXT_CLAN_STATS_TAB";
    case CLAN_EVENTS:return "TEXT_EVENT_TAB";
    case CLAN_STORE:return "TEXT_CLAN_STORE";
    case CLAN_DONORS:return "TEXT_CLAN_TOP_DONORS";
    case CLAN_SETTINGS:return manager?"TEXT_CLAN_SETTINGS_GENERAL":"TEXT_MANAGE_5A234448";
    case CLAN_OWNERSHIP:return "TEXT_OWNERSHIP_C7D3ACC8";
    case CLAN_INVITES:return "TEXT_OUTGOING_CLAN_INVITES";
    case CLAN_APPLICATIONS:return "TEXT_APPLICATIONS_98E33B0F";
    case CLAN_MAIL:return "TEXT_CLAN_MAIL";
    case CLAN_PRIVACY:return "TEXT_CLAN_SETTINGS_PRIVACY";
    case CLAN_APPEARANCE:return "TEXT_CLAN_SETTINGS_APPEARANCE";
    case CLAN_GAMEPLAY_TEAM:return "TEXT_CLAN_GAMEPLAY_TEAM";
    case CLAN_EMOJIS:return "TEXT_CLAN_EMOJIS";
    case CLAN_LEVEL:return "TEXT_CLAN_LEVEL_TAB";
  }
  return "TEXT_CLAN_BDA5CE1B";
}
// One stat tile on the hero: an icon, a big value and its name; clicking it shows section (when >=0).
// progress>=0 draws a thin bar along its bottom. Returns the tile's width.
static void clan_fullscreen_tile(ImVec2 at,ImVec2 size,ImWchar icon,const char* value,const char* name,ImVec4 accent,float progress,int section){
  ImDrawList* draw=igGetWindowDrawList();igSetCursorScreenPos(at);igPushID_Ptr(name);
  bool clicked=section>=0&&igInvisibleButton("##tile",size,0);if(section<0)igDummy(size);
  bool hovered=section>=0&&igIsItemHovered(0);igPopID();
  ImU32 ink=igColorConvertFloat4ToU32(accent);
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+size.x,at.y+size.y},hovered?0xd0302820:0xb0141010,10,0);
  ImDrawList_AddRect(draw,at,(ImVec2){at.x+size.x,at.y+size.y},(ink&0xffffff)|(hovered?0xc0000000:0x60000000),10,0,1.5f);
  float pad=12,font=igGetFontSize();char glyph[5]="";emoji_utf8(icon,glyph);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+pad,at.y+pad},ink,glyph,NULL);
  ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+size.x-4,at.y+size.y},true);
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
  if(bold)ImDrawList_AddText_FontPtr(draw,bold,font*1.45f,(ImVec2){at.x+pad+font+8,at.y+pad-font*.2f},0xffffffff,value,NULL,0,NULL);
  else ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+pad+font+8,at.y+pad},0xffffffff,value,NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+pad,at.y+size.y-pad-font-(progress>=0?6:0)},0xffb4bcc6,name,NULL);
  ImDrawList_PopClipRect(draw);
  if(progress>=0){float x0=at.x+pad,x1=at.x+size.x-pad,y=at.y+size.y-pad*.6f;progress=fminf(1,fmaxf(0,progress));
    ImDrawList_AddRectFilled(draw,(ImVec2){x0,y-3},(ImVec2){x1,y},0x40ffffff,2,0);ImDrawList_AddRectFilled(draw,(ImVec2){x0,y-3},(ImVec2){x0+(x1-x0)*progress,y},ink,2,0);}
  if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
  if(clicked)clan_section=section;
}
// What is shown enlarged over the page: 0 nothing, 1 the banner, 2 the picture.
static int clan_fs_zoom;
// The hero: the banner across the page under a dark fade, the picture, the name, the tag and level, a line about
// the clan, and the stat tiles on the right.
static void clan_fullscreen_hero(const social_snapshot* d,const social_team* team,const social_membership* me){
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float height=fminf(230,fmaxf(170,room.x/7));ImVec2 end={at.x+room.x,at.y+height};
  ImDrawList* draw=igGetWindowDrawList();ImVec4 accent=clan_tag_color(team);ImU32 ink=igColorConvertFloat4ToU32(accent);
  ImDrawList_PushClipRect(draw,at,end,true);
  if(team->has_banner)ImDrawList_AddRectFilled(draw,at,end,0xff1e1a16,12,0);
  // The banner as a cover: as wide as the page, cut to the hero's height around its middle.
  if(team->has_banner){float h=room.x*SOCIAL_BANNER_H/(float)SOCIAL_BANNER_W;if(h<height)h=height;float w=h*SOCIAL_BANNER_W/(float)SOCIAL_BANNER_H;
    draw_picture(team->banner,SOCIAL_BANNER_W,SOCIAL_BANNER_H,(ImVec2){at.x+(room.x-w)*.5f,at.y+(height-h)*.5f},(ImVec2){w,h});}
  else ImDrawList_AddRectFilledMultiColor(draw,at,end,(ink&0xffffff)|0x50000000,0x30100c0a,0x30100c0a,(ink&0xffffff)|0x30000000);
  if(team->has_banner){ImDrawList_AddRectFilledMultiColor(draw,at,end,0xe8100c0a,0x50100c0a,0x50100c0a,0xe8100c0a);
  ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){at.x,end.y-height*.45f},end,0x00100c0a,0x00100c0a,0xd0100c0a,0xd0100c0a);}
  else ImDrawList_AddRectFilledMultiColor(draw,at,end,0x90100c0a,0x20100c0a,0x20100c0a,0x90100c0a);
  ImDrawList_PopClipRect(draw);
  ImDrawList_AddRect(draw,at,end,(ink&0xffffff)|0x80000000,12,0,1.5f);
  clan_banner_frame(team,at,end);
  // The website link in the top right corner, as on the windowed page.
  corner_link_button("clan",(unsigned)team->id,(ImVec2){at.x-8,at.y+8},room.x);
  // The picture as it is, with no frame; a clan without one gets its tag on a dark plate.
  // The player's own Activate Clan checkbox sits below the picture: the two are centred together.
  const social_profile* self=social_get_profile(d,d->self_id);float check_h=self?igGetFrameHeight()+8:0;
  float side=fminf(112,height-56-check_h*.5f),pad=24;ImVec2 icon={at.x+pad,at.y+(height-side-check_h)*.5f};
  // Clicking the picture shows it enlarged (clan_fullscreen_zoom). The banner is checked at the end of the hero,
  // only where no label or control lies (labels[] and the items drawn over it).
  ImVec2 labels[5][2];int label_count=0;
  if(team->has_icon){igSetCursorScreenPos(icon);igSetNextItemAllowOverlap();if(igInvisibleButton("##clan_fs_icon",(ImVec2){side,side},0))clan_fs_zoom=2;if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);}
  if(team->has_icon)draw_picture(team->icon,64,64,icon,(ImVec2){side,side});
  else{ImDrawList_AddRectFilled(draw,icon,(ImVec2){icon.x+side,icon.y+side},0xc0201c18,13,0);char badge[24];snprintf(badge,sizeof(badge),"[%s]",team->tag[0]?team->tag:team->name);ImVec2 size;igCalcTextSize(&size,badge,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){icon.x+(side-size.x)*.5f,icon.y+(side-size.y)*.5f},ink,badge,NULL);}
  if(self){const char* text=LocalizeText("TEXT_ACTIVATE_CLAN");ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);
    float w=igGetFrameHeight()+igGetStyle()->ItemInnerSpacing.x+size.x;
    igSetCursorScreenPos((ImVec2){fmaxf(at.x+8,icon.x+(side-w)*.5f),icon.y+side+8});clan_activate_checkbox(self,team,me);}
  // The stat tiles: two rows of two on the right, as room allows.
  float tile_w=fminf(190,fmaxf(130,room.x*.11f)),tile_h=(height-pad*2-10)*.5f,gap=10;bool tiles=room.x>=side+pad*3+tile_w*2+gap+360;
  float text_right=tiles?end.x-pad-tile_w*2-gap-pad:end.x-pad;
  // Name, tag and level, then one line of facts, then who is playing.
  float x=icon.x+side+22,font=igGetFontSize();
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
  float name_size=font*2.1f,y=icon.y+2;
  ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){text_right,end.y},true);
  if(bold)ImDrawList_AddText_FontPtr(draw,bold,name_size,(ImVec2){x,y},0xffffffff,team->name,NULL,0,NULL);else ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},0xffffffff,team->name,NULL);
  {ImVec2 size;if(bold)ImFont_CalcTextSizeA(&size,bold,name_size,FLT_MAX,0,team->name,NULL,NULL);else igCalcTextSize(&size,team->name,NULL,false,-1);labels[label_count][0]=(ImVec2){x,y};labels[label_count++][1]=(ImVec2){x+size.x,y+size.y};}
  y+=name_size+6;
  char tag[40];snprintf(tag,sizeof(tag),team->tag_bracket||!team->tag[0]?"[%s]":"%s",team->tag[0]?team->tag:team->name);
  if(bold)ImDrawList_AddText_FontPtr(draw,bold,font*1.2f,(ImVec2){x,y},ink,tag,NULL,0,NULL);else ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},ink,tag,NULL);
  ImDrawList_PopClipRect(draw);
  {ImVec2 size;if(bold)ImFont_CalcTextSizeA(&size,bold,font*1.2f,FLT_MAX,0,tag,NULL,NULL);else igCalcTextSize(&size,tag,NULL,false,-1);labels[label_count][0]=(ImVec2){x,y};labels[label_count++][1]=(ImVec2){x+size.x,y+size.y};
   // The level pill leads to the Level section, as its tile does.
   igCalcTextSize(&size,tag,NULL,false,-1);igSetCursorScreenPos((ImVec2){x+size.x*1.2f+10,y+font*.1f});clan_level_pill(team->level);
   if(team->level>0&&!team->pending_review&&igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);if(igIsItemClicked(0))clan_section=CLAN_LEVEL;}}
  y+=font*1.2f+10;
  char facts[240],role[64];snprintf(role,sizeof(role),LocalizeText("TEXT_YOUR_ROLE_ADCF4C40"),role_label(me->role));
  if(team->region>0&&team->region<SOCIAL_REGIONS)snprintf(facts,sizeof(facts),"%s %s   \xc2\xb7   %s",region_globes[team->region],LocalizeText(region_names[team->region]),role);
  else snprintf(facts,sizeof(facts),"%s",role);
  ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){text_right,end.y},true);ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},0xffc8d0d8,facts,NULL);ImDrawList_PopClipRect(draw);
  {ImVec2 size;igCalcTextSize(&size,facts,NULL,false,-1);labels[label_count][0]=(ImVec2){x,y};labels[label_count++][1]=(ImVec2){x+size.x,y+size.y};}
  y+=font+8;
  if(team->pending_review){igSetCursorScreenPos((ImVec2){x,y});igTextColored((ImVec4){1,.65f,.25f,1},"%s",LocalizeText("TEXT_CLAN_PENDING_REVIEW"));igGetItemRectMin(&labels[label_count][0]);igGetItemRectMax(&labels[label_count++][1]);}
  else if(!social_is_suspended(me)){
    // draw_clan_playing centres itself in the room it is given: a group as wide as the text column.
    igSetCursorScreenPos((ImVec2){x,y});igBeginGroup();igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.45f,.9f,.55f,1});
    int count=0;for(size_t i=0;i<d->membership_count;i++){const social_membership* m=&d->memberships[i];if(m->team_id==team->id&&!social_is_suspended(m)&&user_playing_visible(d,social_get_profile(d,m->user_id)))count++;}
    if(count){char label[90];snprintf(label,sizeof(label),LocalizeText("TEXT_CLAN_MEMBER_CURRENTLY_PLAYING_021A4B81"),count,count==1?"":"s");ImVec2 size;igCalcTextSize(&size,label,NULL,false,-1);
      ImDrawList_AddCircleFilled(draw,(ImVec2){x+5,y+font*.5f},4,0xff60e070,0);igSetCursorScreenPos((ImVec2){x+14,y});
      if(igSelectable_Bool(label,false,0,size)){clan_servers_team=team->id;raise_window(&clan_servers_open);}if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);}
    igPopStyleColor(1);igEndGroup();
  }
  if(tiles){
    bool suspended=social_is_suspended(me);float tx=end.x-pad-tile_w*2-gap,ty=at.y+pad;char value[48];
    int members=team_members(d,team->id);
    if(team->member_limit>0)snprintf(value,sizeof(value),"%d / %d",members,team->member_limit);else snprintf(value,sizeof(value),"%d",members);
    clan_fullscreen_tile((ImVec2){tx,ty},(ImVec2){tile_w,tile_h},0xe972,value,LocalizeText("TEXT_MEMBERS_1044A4C0"),accent,-1,suspended?-1:CLAN_MEMBERS);
    snprintf(value,sizeof(value),"%d",team->level>0?team->level:0);
    float progress=team->next_xp>team->level_xp?(float)(team->xp-team->level_xp)/(float)(team->next_xp-team->level_xp):(team->level>0?1:-1);
    clan_fullscreen_tile((ImVec2){tx+tile_w+gap,ty},(ImVec2){tile_w,tile_h},0xe9d9,value,LocalizeText("TEXT_CLAN_LEVEL_TAB"),(ImVec4){.88f,.62f,.16f,1},progress,team->pending_review?-1:CLAN_LEVEL);
    snprintf(value,sizeof(value),"%d",clan_active_events(d,team->id));
    clan_fullscreen_tile((ImVec2){tx,ty+tile_h+gap},(ImVec2){tile_w,tile_h},0xe953,value,LocalizeText("TEXT_EVENT_TAB"),(ImVec4){.45f,.75f,1,1},-1,CLAN_EVENTS);
    snprintf(value,sizeof(value),fmod(team->stash,1)?"%.1f":"%.0f",team->stash);
    clan_fullscreen_tile((ImVec2){tx+tile_w+gap,ty+tile_h+gap},(ImVec2){tile_w,tile_h},0xe93a,value,LocalizeText("TEXT_CLAN_STORE"),(ImVec4){.45f,.9f,.55f,1},-1,suspended?-1:CLAN_STORE);
  }
  // The banner enlarges on a click anywhere on the hero but its labels and controls (the level pill, tiles,
  // website link and playing members are items, so any hovered item keeps the click).
  if(team->has_banner&&igIsWindowHovered(0)&&!igIsAnyItemHovered()&&igIsMouseHoveringRect(at,end,true)){
    bool on_label=false;for(int i=0;i<label_count;i++)if(igIsMouseHoveringRect(labels[i][0],labels[i][1],true))on_label=true;
    if(!on_label){igSetMouseCursor(ImGuiMouseCursor_Hand);if(igIsMouseClicked_Bool(0,false))clan_fs_zoom=1;}
  }
  igSetCursorScreenPos(at);igDummy((ImVec2){room.x,height});
}
// The enlarged banner or picture over a dimmed page. A click anywhere or Escape closes it.
// Returns whether it was shown this frame (its Escape must not also close the page).
static bool clan_fullscreen_zoom(const social_team* team){
  bool shown=clan_fs_zoom!=0;
  if(clan_fs_zoom==1&&!team->has_banner)clan_fs_zoom=0;if(clan_fs_zoom==2&&!team->has_icon)clan_fs_zoom=0;
  if(clan_fs_zoom&&!igIsPopupOpen_Str("##clan_fs_zoom",0))igOpenPopup_Str("##clan_fs_zoom",0);
  ImGuiViewport* viewport=igGetMainViewport();ImVec2 work=viewport->WorkSize;
  ImVec2 size=clan_fs_zoom==1?(ImVec2){fminf(work.x*.9f,(work.y*.8f)*SOCIAL_BANNER_W/SOCIAL_BANNER_H),0}:(ImVec2){fminf(work.x,work.y)*.6f,0};
  if(clan_fs_zoom==1)size.y=size.x*SOCIAL_BANNER_H/SOCIAL_BANNER_W;else size.y=size.x;
  igSetNextWindowPos((ImVec2){viewport->WorkPos.x+work.x*.5f,viewport->WorkPos.y+work.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igSetNextWindowSize(size,ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){0,0});igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize,0);igPushStyleColor_Vec4(ImGuiCol_PopupBg,(ImVec4){0,0,0,0});
  if(igBeginPopupModal("##clan_fs_zoom",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground)){
    ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+size.x,at.y+size.y};
    if(clan_fs_zoom==1){draw_picture(team->banner,SOCIAL_BANNER_W,SOCIAL_BANNER_H,at,size);clan_banner_frame(team,at,end);}
    else if(clan_fs_zoom==2)draw_picture(team->icon,64,64,at,size);
    igDummy(size);
    static int opened_frame;if(igIsWindowAppearing())opened_frame=igGetFrameCount();
    if(!clan_fs_zoom||(igGetFrameCount()>opened_frame&&(igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)||igIsMouseClicked_Bool(ImGuiMouseButton_Right,false)||igIsKeyPressed_Bool(ImGuiKey_Escape,false)))){clan_fs_zoom=0;igCloseCurrentPopup();}
    igEndPopup();
  }
  igPopStyleColor(1);igPopStyleVar(2);
  return shown;
}
// The whole page. Back (or Escape) closes it like the window's X; the test switch goes back to the window.
static void draw_clan_fullscreen(const social_snapshot* d,const social_team* team,const social_membership* me,bool* settings_visible){
  ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos(viewport->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(viewport->WorkSize,ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,14}));
  // Not raised when clicked: a profile or chat opened from the page stays over it. Raised once when it opens.
  static int shown_frame=-10;bool appearing=igGetFrameCount()>shown_frame+1;shown_frame=igGetFrameCount();
  bool visible=igBegin("##clan_fullscreen_page",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  igPopStyleVar(1);
  // One Social Theme background (and its animation) over the whole page; the panels on it are see-through,
  // so it is never painted again per panel or tab.
  if(visible)ui_social_theme_background();
  ImVec4 glass=igGetStyle()->Colors[ImGuiCol_WindowBg];glass.w=.45f;ImVec4 glass_card=glass;glass_card.w=.55f;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,glass);
  if(appearing){igBringWindowToDisplayFront(igGetCurrentWindow());igFocusWindow(igGetCurrentWindow(),0);}
  igPushStyleColor_Vec4(ImGuiCol_TabSelected,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);igPushStyleColor_Vec4(ImGuiCol_TabSelectedOverline,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);igPushStyleColor_Vec4(ImGuiCol_TabDimmedSelected,igGetStyle()->Colors[ImGuiCol_ButtonHovered]);
  if(visible){
    track_social_keyboard_focus();
    // The top bar: Back, the clan's name as a breadcrumb, and the view switch on the right.
    char back[128];snprintf(back,sizeof(back),"  %s###clan_fs_back",LocalizeText("TEXT_BACK_76900F1B"));
    if(igButton(back,(ImVec2){0,0}))dashboard_open=false;
    igSameLine(0,14);igAlignTextToFramePadding();igTextDisabled("%s  \xe2\x80\xba  %s",LocalizeText("TEXT_TEAM_DASHBOARD_F51E1464"),LocalizeText(clan_fullscreen_section_key(clan_section,me->role!=SOCIAL_MEMBER&&!social_is_suspended(me))));
    {float w=clan_fullscreen_toggle_width();igSameLine(0,8);ImVec2 room;igGetContentRegionAvail(&room);if(room.x>w)igSetCursorPosX(igGetCursorPosX()+room.x-w);clan_fullscreen_toggle();}
    igSpacing();
    clan_fullscreen_hero(d,team,me);
    igSpacing();igSpacing();
    // The section list on the left (wider than in the window), the chosen section in a card on the right.
    clan_nav_em=14;igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));clan_nav(d,team,me);igPopStyleVar(1);clan_nav_em=11;
    igSameLine(0,16);
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,glass_card);igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,16}));
    ui_social_begin_child("##clan_fs_section",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
    igPopStyleVar(2);igPopStyleColor(1);
    {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.3f);
     igTextUnformatted(LocalizeText(clan_fullscreen_section_key(clan_section,me->role!=SOCIAL_MEMBER&&!social_is_suspended(me))),NULL);if(bold)igPopFont();}
    igSeparator();igSpacing();
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});ui_social_begin_child("##clan_fs_section_body",(ImVec2){0,0},0,0);igPopStyleColor(1);
    clan_section_body(d,team,me,settings_visible);
    igEndChild();
    igEndChild();
    draw_clan_activation_popup();// The confirmation of the hero's Activate Clan checkbox.
    bool zoomed=clan_fullscreen_zoom(team);
    if(!zoomed&&!igIsPopupOpen_Str("",ImGuiPopupFlags_AnyPopupId)&&igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))dashboard_open=false;
  }
  igPopStyleColor(4);igEnd();
}
