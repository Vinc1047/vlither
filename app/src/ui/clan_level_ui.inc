// Clan levels (backend clan_levels.go). After each UTC day a clan earns XP from that day's valid points (a quarter of a
// day's XP from one member at most; full up to 2000, half up to 6000). Levels never drop. Some clan store items need a
// level (clan_store_level, as the server's clanStoreLevel); what was bought before stays. Level 20 frames the banner.
#define CLAN_LEVEL_MAX 30
#define CLAN_BANNER_FRAME_LEVEL 20
// The level a store item needs once bought. item as the server's ClanPurchase.Item (1 member slots, 2 skin slots, 3 the
// shorter event break, 4 emoji slots); limit: what the clan may hold once it is bought.
static int clan_store_level(int item,int limit){
  switch(item){
    case 1:return limit>50?15:limit>30?5:0;
    case 2:return limit>=3?18:limit==2?7:0;
    case 3:return 9;
    case 4:return limit>=25?22:limit>=13?12:limit>=7?3:0;
  }
  return 0;
}
static int clan_level_of(const social_team* t){return t->level>0?t->level:1;}
// The free member slots a level gives on top of the bought ones (the server's clanLevelMembers): +1 at 10, +2 at 20, +3 at 30.
static int clan_level_members(int level){return level>=30?6:level>=20?3:level>=10?1:0;}
// A small gold "Lv N" pill at the cursor, on the current line. Nothing for an older server (level 0).
static void clan_level_pill(int level){
  if(level<=0)return;
  char text[16];snprintf(text,sizeof(text),"Lv %d",level);ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);
  ImVec2 at;igGetCursorScreenPos(&at);float h=igGetTextLineHeight(),w=size.x+10;igDummy((ImVec2){w,h});
  ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+w,at.y+h},0xff2a9ee0,h*.5f,0);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+5,at.y},0xff102030,text,NULL);
  if(igIsItemHovered(0))igSetTooltip(LocalizeText("TEXT_CLAN_LEVEL_TIP"),level);
}
// How wide clan_level_pill draws.
static float clan_level_pill_width(const social_team* t){
  if(!t||t->level<=0)return 0;char text[16];snprintf(text,sizeof(text),"Lv %d",t->level);ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);return size.x+10;
}
// A level 20 clan's banner: a gold frame around it.
static void clan_banner_frame(const social_team* t,ImVec2 min,ImVec2 max){
  if(!t||t->level<CLAN_BANNER_FRAME_LEVEL)return;
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRect(draw,min,max,0xff2aa8f0,6,0,3);ImDrawList_AddRect(draw,(ImVec2){min.x+4,min.y+4},(ImVec2){max.x-4,max.y-4},0x9050d0ff,4,0,1);
}
// A store item the clan's level does not reach yet: its "Required Level X" in out; false when none is needed.
static bool clan_level_blocks(const social_team* t,int item,int limit,char* out,size_t size){
  int need=clan_store_level(item,limit);if(t->level<=0||need<=clan_level_of(t))return false;
  snprintf(out,size,LocalizeText("TEXT_CLAN_LEVEL_REQUIRED"),need);return true;
}
// The last 7 days' XP and how the clan played (backend ClanXPDay), in a window opened by clicking the XP bar. The
// graph came later than the section, with its own CLAN_XP_GRAPH bubble on the bar (and on the Level entry) until
// the bar is clicked.
static bool clan_xp_graph_open;
static void clan_xp_bar_click(const social_team* team){
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  bool hovered=igIsMouseHoveringRect(lo,hi,true)&&igIsWindowHovered(0);
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_CLAN_XP_GRAPH_TIP"));
    ImDrawList_AddRect(igGetWindowDrawList(),lo,hi,0x80ffffff,igGetStyle()->FrameRounding,0,1);}
  bool bubble=false;
  if(!ui_settings_seen("CLAN_XP_GRAPH")){ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_XP_GRAPH");bubble=ui_settings_new_bubble_clicked();}
  if(!bubble&&hovered&&igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)){clan_xp_graph_open=true;ui_settings_mark_seen("CLAN_XP_GRAPH");}
  (void)team;
}
static void clan_xp_graph_window(const social_team* team){
  if(clan_xp_graph_open){igOpenPopup_Str("##clan_xp_graph",0);clan_xp_graph_open=false;}
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));
  bool open=true;
  if(!igBeginPopupModal("##clan_xp_graph",&open,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize)){igPopStyleVar(1);return;}
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.2f);centered_heading(LocalizeText("TEXT_CLAN_XP_GRAPH_TITLE"),(ImVec4){1,.78f,.32f,1});if(bold)igPopFont();}
  igSpacing();
  int n=team->xp_day_count;
  if(n<=0){centered_heading(LocalizeText("TEXT_CLAN_XP_GRAPH_NONE"),(ImVec4){.65f,.7f,.75f,1});}
  else{
    long long top_xp=1,top_score=1,total_xp=0,total_score=0;int total_games=0;
    for(int i=0;i<n;i++){if(team->xp_days[i].xp>top_xp)top_xp=team->xp_days[i].xp;if(team->xp_days[i].score>top_score)top_score=team->xp_days[i].score;total_xp+=team->xp_days[i].xp;total_score+=team->xp_days[i].score;total_games+=team->xp_days[i].games;}
    // The bars: each day's XP (gold); the line: the points its clean games scored (blue), each on its own scale.
    float width=560,height=200,label=igGetTextLineHeight();
    ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){width,height+label*2+8});
    ImDrawList* draw=igGetWindowDrawList();float top=at.y+label+4,bottom=top+height-label,slot=width/n;
    for(int g=0;g<=4;g++){float y=bottom-(bottom-top)*g/4.f;ImDrawList_AddLine(draw,(ImVec2){at.x,y},(ImVec2){at.x+width,y},g?0x14ffffff:0x40ffffff,1);}
    int hovered=-1;ImVec2 mouse=igGetIO_Nil()->MousePos;
    ImVec2 points[7];
    for(int i=0;i<n;i++){float x0=at.x+slot*i,cx=x0+slot*.5f,bar=slot*.42f;
      float h=(bottom-top)*(float)team->xp_days[i].xp/(float)top_xp;bool over=mouse.x>=x0&&mouse.x<x0+slot&&mouse.y>=at.y&&mouse.y<bottom+label*2+8&&igIsWindowHovered(0);if(over)hovered=i;
      if(over)ImDrawList_AddRectFilled(draw,(ImVec2){x0+2,top},(ImVec2){x0+slot-2,bottom},0x10ffffff,4,0);
      ImDrawList_AddRectFilled(draw,(ImVec2){cx-bar*.5f,bottom-h},(ImVec2){cx+bar*.5f,bottom},over?0xff40b8ff:0xff2a9ee0,3,ImDrawFlags_RoundCornersTop);
      char value[32];snprintf(value,sizeof(value),"%lld",team->xp_days[i].xp);ImVec2 size;igCalcTextSize(&size,value,NULL,false,-1);
      ImDrawList_AddText_Vec2(draw,(ImVec2){cx-size.x*.5f,bottom-h-label-2},0xffd0e8ff,value,NULL);
      time_t day=(time_t)team->xp_days[i].day;struct tm when;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
      gmtime_s(&when,&day);
#else
      gmtime_r(&day,&when);
#endif
      char date[32];strftime(date,sizeof(date),"%a %d",&when);igCalcTextSize(&size,date,NULL,false,-1);
      ImDrawList_AddText_Vec2(draw,(ImVec2){cx-size.x*.5f,bottom+6},i==n-1?0xffffffff:0xffa0a8b0,date,NULL);
      points[i]=(ImVec2){cx,bottom-(bottom-top)*(float)team->xp_days[i].score/(float)top_score};}
    if(n>1)ImDrawList_AddPolyline(draw,points,n,0xffffb060,0,2.5f);
    for(int i=0;i<n;i++)ImDrawList_AddCircleFilled(draw,points[i],hovered==i?5:3.5f,0xffffb060,12);
    if(hovered>=0){char number[32];igBeginTooltip();
      igText(LocalizeText("TEXT_CLAN_XP_GRAPH_DAY_XP"),(int)team->xp_days[hovered].xp);
      igText(LocalizeText("TEXT_CLAN_XP_GRAPH_DAY_GAMES"),team->xp_days[hovered].games,team->xp_days[hovered].players);
      igText(LocalizeText("TEXT_CLAN_XP_GRAPH_DAY_POINTS"),points_text((double)team->xp_days[hovered].score,number,sizeof(number)));
      igEndTooltip();}
    // The legend, then the week's totals.
    {const char* a=LocalizeText("TEXT_CLAN_XP_GRAPH_XP"),*b=LocalizeText("TEXT_CLAN_XP_GRAPH_POINTS");ImVec2 sa,sb;igCalcTextSize(&sa,a,NULL,false,-1);igCalcTextSize(&sb,b,NULL,false,-1);
      float sq=label*.7f,w=sq+6+sa.x+24+sq+6+sb.x;ImVec2 c;igGetCursorScreenPos(&c);c.x+=fmaxf(0,(width-w)*.5f);igDummy((ImVec2){width,label});
      ImDrawList_AddRectFilled(draw,(ImVec2){c.x,c.y+(label-sq)*.5f},(ImVec2){c.x+sq,c.y+(label+sq)*.5f},0xff2a9ee0,2,0);ImDrawList_AddText_Vec2(draw,(ImVec2){c.x+sq+6,c.y},0xffd0d8e0,a,NULL);
      float bx=c.x+sq+6+sa.x+24;ImDrawList_AddLine(draw,(ImVec2){bx,c.y+label*.5f},(ImVec2){bx+sq,c.y+label*.5f},0xffffb060,2.5f);ImDrawList_AddText_Vec2(draw,(ImVec2){bx+sq+6,c.y},0xffd0d8e0,b,NULL);}
    igSpacing();
    char number[32],text[200];snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_XP_GRAPH_TOTALS"),(int)total_xp,total_games,points_text((double)total_score,number,sizeof(number)));
    centered_heading(text,(ImVec4){.85f,.88f,.92f,1});
  }
  igSpacing();
  const char* close=LocalizeText("TEXT_CLOSE_7D9EB7AC");center_row(action_width(close));
  if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  igEndPopup();igPopStyleVar(1);
}
// The dashboard's Level section: the level, the XP to the next one, the last day's XP, how XP is earned and what
// each level unlocks. The section came with the CLAN_LEVELS New bubble on its entry in the dashboard's list.
static void draw_clan_level(const social_team* team){
  char text[256];int level=clan_level_of(team);
  igSpacing();
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_LEVEL_TITLE"),level);if(bold)igPushFont(bold,bold->LegacySize*1.4f);centered_heading(text,(ImVec4){1,.78f,.32f,1});if(bold)igPopFont();}
  if(level<CLAN_LEVEL_MAX&&team->next_xp>team->level_xp){
    float part=(float)(team->xp-team->level_xp)/(float)(team->next_xp-team->level_xp);if(part<0)part=0;if(part>1)part=1;
    snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_LEVEL_PROGRESS"),(int)(team->xp-team->level_xp),(int)(team->next_xp-team->level_xp),level+1);
    igPushStyleColor_Vec4(ImGuiCol_PlotHistogram,(ImVec4){.95f,.68f,.2f,1});igProgressBar(part,(ImVec2){-1,igGetFrameHeight()+4},text);igPopStyleColor(1);
    clan_xp_bar_click(team);
  }else{centered_heading(LocalizeText("TEXT_CLAN_LEVEL_TOP"),(ImVec4){.85f,.88f,.92f,1});clan_xp_bar_click(team);}
  clan_xp_graph_window(team);
  snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_LEVEL_LAST_DAY"),(int)team->last_xp,(int)team->xp);centered_heading(text,(ImVec4){.65f,.7f,.75f,1});
  igSeparatorText(LocalizeText("TEXT_CLAN_LEVEL_HOW"));
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CLAN_LEVEL_HINT"));igPopTextWrapPos();
  igSeparatorText(LocalizeText("TEXT_CLAN_LEVEL_UNLOCKS"));
  static const struct{int level;const char* key;} unlocks[]={{3,"TEXT_CLAN_UNLOCK_EMOJI_12"},{5,"TEXT_CLAN_UNLOCK_MEMBERS_30"},{7,"TEXT_CLAN_UNLOCK_SKIN_2"},{9,"TEXT_CLAN_UNLOCK_PAUSE"},
    {10,"TEXT_CLAN_UNLOCK_FREE_MEMBERS_1"},{12,"TEXT_CLAN_UNLOCK_EMOJI_24"},{15,"TEXT_CLAN_UNLOCK_MEMBERS_50"},{18,"TEXT_CLAN_UNLOCK_SKIN_3"},
    {20,"TEXT_CLAN_UNLOCK_FREE_MEMBERS_2"},{20,"TEXT_CLAN_UNLOCK_FRAME"},{22,"TEXT_CLAN_UNLOCK_EMOJI_64"},{30,"TEXT_CLAN_UNLOCK_FREE_MEMBERS_3"}};
  if(igBeginTable("clan_level_unlocks",3,ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_RowBg,(ImVec2){0,0},0)){
    igTableSetupColumn("##state",ImGuiTableColumnFlags_WidthFixed,24,0);igTableSetupColumn("##level",ImGuiTableColumnFlags_WidthFixed,60,0);igTableSetupColumn("##what",ImGuiTableColumnFlags_WidthStretch,0,0);
    for(size_t i=0;i<sizeof(unlocks)/sizeof(unlocks[0]);i++){bool reached=level>=unlocks[i].level;igTableNextRow(0,0);
      igTableSetColumnIndex(0);if(reached)igTextColored((ImVec4){.4f,1,.5f,1},"\uea10");else igTextDisabled("");
      igTableSetColumnIndex(1);snprintf(text,sizeof(text),"Lv %d",unlocks[i].level);if(reached)igTextUnformatted(text,NULL);else igTextDisabled("%s",text);
      igTableSetColumnIndex(2);if(reached)igTextUnformatted(LocalizeText(unlocks[i].key),NULL);else igTextDisabled("%s",LocalizeText(unlocks[i].key));}
    igEndTable();}
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CLAN_LEVEL_KEEP"));igPopTextWrapPos();
}
