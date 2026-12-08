/*
 * File:   app/src/ui/vip_levels_ui.inc
 * Author: Vinc1047
 * Added:  2026-12-01
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - VIP levels (VIP_LEVELS.md, backend vip_levels.go): the VIP tab of the Rewards Center (level pages with arrows,
 *    progress with the donate popup, the daily chest, SVIP name colours, the VIP Store), the perks of one player and
 *    the grid of all levels for VIP Bonuses (plus a dev-only one-level view), and the level-up window.
 *  - Extras lists go highest level first, each level's lines led by its diamond (user 2026-12-05). Included by social_ui.c after store_ui.inc (chest_fx_begin_daily),
 *    before vip_bonuses.inc.
 *  - vip_level_perks mirrors the backend's vipPerks: change them together. The points per level come from the
 *    server (wallet vip_level.ladder, devs may change it); vip_points_of falls back to the 2026-12-05 defaults.
 *  - The level-up window closes with SOCIAL_VIP_SEEN; vip_level_up_acked keeps it shut until the snapshot agrees.
 */

// Perks by level; index 0 is a verified player without VIP. fps 0: no limit.
static const struct {int party,music,fps,tags,save_that,clan_emoji;} vip_level_perks[8]={
  {3,16,60,3,30,0},{4,16,60,5,30,0},{6,64,120,5,30,0},{8,120,240,5,60,0},
  {10,120,240,6,120,1},{16,256,0,8,120,1},{24,256,0,12,180,2},{32,512,0,16,320,5},
};
static const char* const vip_level_extras[8]={NULL,"TEXT_VIP_LEVEL_EXTRA_1","TEXT_VIP_LEVEL_EXTRA_2","TEXT_VIP_LEVEL_EXTRA_3","TEXT_VIP_LEVEL_EXTRA_4","TEXT_VIP_LEVEL_EXTRA_5","TEXT_VIP_LEVEL_EXTRA_6","TEXT_VIP_LEVEL_EXTRA_7"};
// Points a level needs (1..7): the server's ladder.
static int vip_points_of(const social_snapshot* d,int level){
  static const int fallback[7]={100,500,1500,4000,7000,11000,16000};level=level<1?1:level>7?7:level;
  int n=d&&d->wallet.vip_level.known?d->wallet.vip_level.ladder[level-1]:0;return n>0?n:fallback[level-1];
}
#define VIP_PERK_ROWS 6

static int vip_level_clamp(int level){return level<0?0:level>7?7:level;}
static ImVec4 vip_level_vec4(int level){ImVec4 c;igColorConvertU32ToFloat4(&c,ui_social_vip_level_color(vip_level_clamp(level)));return c;}
static void vip_glow_text_in(ImDrawList* draw,ImVec2 at,const char* text,const char* end,bool effects,float phase,ImVec4 color); // vip_bonuses.inc

// One perk of a level as its label and value text; false when the level has none of it (clan emoji below SVIP).
static bool vip_perk_text(int level,int row,const char** label,char* value,size_t size){
  level=vip_level_clamp(level);
  switch(row){
    case 0:*label="TEXT_VIP_PERK_PARTY";snprintf(value,size,"%d",vip_level_perks[level].party);return true;
    case 1:*label="TEXT_VIP_PERK_MUSIC";snprintf(value,size,"%d",vip_level_perks[level].music);return true;
    case 2:*label="TEXT_VIP_PERK_RECORDING";if(vip_level_perks[level].fps)snprintf(value,size,LocalizeText("TEXT_VIP_PERK_FPS"),vip_level_perks[level].fps);else snprintf(value,size,"%s",LocalizeText("TEXT_VIP_PERK_UNLIMITED"));return true;
    case 3:*label="TEXT_VIP_PERK_TAGS";snprintf(value,size,"%d",vip_level_perks[level].tags);return true;
    case 4:*label="TEXT_VIP_PERK_SAVE_THAT";snprintf(value,size,LocalizeText("TEXT_VIP_PERK_SECONDS"),vip_level_perks[level].save_that);return true;
    case 5:*label="TEXT_VIP_PERK_CLAN_EMOJI";if(!vip_level_perks[level].clan_emoji)return false;snprintf(value,size,"+%d",vip_level_perks[level].clan_emoji);return true;
  }
  return false;
}

// A row of small cards, wrapped, every row centred (the last one too, user 2026-12-01).
typedef struct vip_card { const char* label; char value[48]; } vip_card;
static void vip_cards(const vip_card* cards,int count,int level,bool effects){
  if(count<=0)return;
  ImGuiStyle* style=igGetStyle();float width=igGetFontSize()*9.5f,gap=8,height=igGetFontSize()*2.6f+12;
  ImVec2 origin,room;igGetCursorScreenPos(&origin);igGetContentRegionAvail(&room);
  int per_row=(int)((room.x+gap)/(width+gap));if(per_row<1)per_row=1;
  ImDrawList* draw=igGetWindowDrawList();ImVec4 color=vip_level_vec4(level);
  int rows=(count+per_row-1)/per_row;
  for(int r=0;r<rows;r++){
    int first=r*per_row,in_row=count-first<per_row?count-first:per_row;
    float x=origin.x+(room.x-(in_row*width+(in_row-1)*gap))*.5f,y=origin.y+r*(height+gap);
    for(int i=0;i<in_row;i++){const vip_card* c=&cards[first+i];ImVec2 lo={x+i*(width+gap),y},hi={lo.x+width,lo.y+height};
      ImDrawList_AddRectFilled(draw,lo,hi,igGetColorU32_Col(ImGuiCol_FrameBg,1),6,0);
      ImDrawList_AddRect(draw,lo,hi,igColorConvertFloat4ToU32((ImVec4){color.x,color.y,color.z,.55f}),6,0,1);
      ImDrawList_AddText_Vec2(draw,(ImVec2){lo.x+10,lo.y+6},igGetColorU32_Col(ImGuiCol_TextDisabled,1),LocalizeText(c->label),NULL);
      vip_glow_text_in(draw,(ImVec2){lo.x+10,lo.y+8+igGetFontSize()},c->value,NULL,effects,lo.x*.3f,color);}
  }
  igDummy((ImVec2){room.x,rows*height+(rows-1)*gap});(void)style;
}

// Glowing text wrapped at the room left (a scrollbar never cuts it), a Dummy per line.
static void vip_glow_wrapped(const char* text,bool effects,ImVec4 color){
  ImVec2 room;igGetContentRegionAvail(&room);float width=fmaxf(room.x,igGetFontSize()*4);
  ImDrawList* draw=igGetWindowDrawList();const char* end=text+strlen(text);
  for(const char* line=text;line<end;){
    const char* cut=end;ImVec2 size;igCalcTextSize(&size,line,end,false,-1);
    if(size.x>width){cut=NULL;
      for(const char* p=line+1;p<=end;p++){if(p<end&&*p!=' ')continue;igCalcTextSize(&size,line,p,false,-1);if(size.x>width&&cut)break;cut=p;if(size.x>width)break;}}
    igCalcTextSize(&size,line,cut,false,-1);ImVec2 at;igGetCursorScreenPos(&at);igDummy(size);
    vip_glow_text_in(draw,at,line,cut,effects,at.y,color);
    line=cut;while(line<end&&*line==' ')line++;
  }
}
// One line of a level: its diamond, then the text wrapped in its colour. gem false: same level as the line above.
static void vip_extra_line(int level,const char* text,bool gem,bool effects){
  float side=igGetFontSize()*1.1f,indent=side+8;
  if(gem){ImVec2 at;igGetCursorScreenPos(&at);ui_social_vip_gem(igGetWindowDrawList(),at.x,at.y+(igGetTextLineHeight()-side)*.5f,side,level);}
  igIndent(indent);vip_glow_wrapped(text,effects,vip_level_vec4(level));igUnindent(indent);
}
// What a level adds to the numbers, with what the levels under it added: highest first. The frame line on top.
static void vip_extras_list(int level,bool effects){
  level=vip_level_clamp(level);
  for(int l=level;l>=1;l--){bool gem=true;
    if(l==level){vip_extra_line(l,LocalizeText("TEXT_VIP_LEVEL_SET"),true,effects);gem=false;}
    if(vip_level_extras[l])vip_extra_line(l,LocalizeText(vip_level_extras[l]),gem,effects);}
}
// Where the viewer stands with a level, short: the grid cards and the one-level view.
static void vip_level_state(int level,int own){
  char line[96];ImVec4 tint=vip_level_vec4(level);
  if(level==own)centered_heading(LocalizeText("TEXT_VIP_PAGE_CURRENT"),tint);
  else if(level<own){snprintf(line,sizeof(line),"\uea10 %s",LocalizeText("TEXT_VIP_PAGE_COMPLETE"));centered_heading(line,(ImVec4){.4f,1,.5f,1});}
  else centered_heading(LocalizeText(level==own+1?"TEXT_VIP_PAGE_NEXT":"TEXT_VIP_PAGE_LOCKED_SHORT"),(ImVec4){.5f,.53f,.58f,1});
}

// A level's perks as cards, values in its colour, then its extras (and those of the levels under it).
static void vip_level_perk_cards(int level,bool effects){
  vip_card cards[VIP_PERK_ROWS+1];int n=0;
  if(level>=4){cards[n].label="TEXT_VIP_PERK_TIME";snprintf(cards[n].value,sizeof(cards[n].value),"%s",LocalizeText("TEXT_VIP_PERK_FOREVER"));n++;}
  for(int row=0;row<VIP_PERK_ROWS;row++){const char* label;if(vip_perk_text(level,row,&label,cards[n].value,sizeof(cards[n].value))){cards[n].label=label;n++;}}
  vip_cards(cards,n,level,effects);
  vip_extras_list(level,effects);
}

// Every level as a card in a grid (V2), the viewer's own outlined: diamond, name, points, perks, what it adds.
static void vip_level_grid(const social_snapshot* d,int own,bool effects){
  ImVec2 room;igGetContentRegionAvail(&room);float gap=10,width=fmaxf(igGetFontSize()*13,200);
  int per_row=(int)((room.x+gap)/(width+gap));if(per_row<1)per_row=1;if(per_row>4)per_row=4;
  width=(room.x-gap*(per_row-1))/per_row;
  // Each row as tall as its tallest card was last frame, so wrapped extras are never cut off.
  static float measured[8];
  for(int level=1;level<=7;level++){
    int col=(level-1)%per_row,first=level-col;if(col)igSameLine(0,gap);
    float height=igGetFontSize()*(VIP_PERK_ROWS+12)+60;
    {float tallest=0;for(int l=first;l<first+per_row&&l<=7;l++)tallest=fmaxf(tallest,measured[l]);if(tallest>0)height=tallest;}
    ImVec4 tint=vip_level_vec4(level);bool reached=level<=own;
    igPushID_Int(level);igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){tint.x*.08f,tint.y*.08f,tint.z*.08f,.9f});
    igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){tint.x,tint.y,tint.z,level==own?.95f:.35f});
    igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);igPushStyleVar_Float(ImGuiStyleVar_ChildBorderSize,level==own?2:1);
    ui_social_begin_child("##vip_level_card",(ImVec2){width,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    {ImVec2 at,r;igGetCursorScreenPos(&at);igGetContentRegionAvail(&r);float gem=44;ui_social_vip_gem(igGetWindowDrawList(),at.x+(r.x-gem)*.5f,at.y+2,gem,level);igDummy((ImVec2){1,gem+6});}
    {const char* name=ui_social_vip_level_name(level);ImVec2 size;igCalcTextSize(&size,name,NULL,false,-1);center_row(size.x);ImVec2 at;igGetCursorScreenPos(&at);igDummy(size);
     vip_glow_text_in(igGetWindowDrawList(),at,name,NULL,effects,at.x,tint);}
    char line[96];snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_PAGE_POINTS"),vip_points_of(d,level));centered_heading(line,(ImVec4){.6f,.65f,.7f,1});
    vip_level_state(level,own);(void)reached;
    igSeparator();
    if(level>=4){igTextDisabled("%s",LocalizeText("TEXT_VIP_PERK_TIME"));igSameLine(0,-1);igTextColored(tint,"%s",LocalizeText("TEXT_VIP_PERK_FOREVER"));}
    for(int row=0;row<VIP_PERK_ROWS;row++){const char* label;char value[48];if(!vip_perk_text(level,row,&label,value,sizeof(value)))continue;
      igTextDisabled("%s",LocalizeText(label));igSameLine(0,-1);igTextColored(tint,"%s",value);}
    igSpacing();
    vip_extra_line(level,LocalizeText("TEXT_VIP_LEVEL_SET"),true,effects);
    if(vip_level_extras[level])vip_extra_line(level,LocalizeText(vip_level_extras[level]),false,effects);
    measured[level]=igGetCursorPosY()+igGetStyle()->WindowPadding.y;
    igEndChild();igPopStyleVar(2);igPopStyleColor(2);igPopID();
  }
}

// Dev test of another look (user 2026-12-05): the ladder one level at a time, arrows at the window's sides, the
// level's perk cards and every extra up to it below.
static bool vip_ladder_alt;static int vip_alt_page;
static void vip_level_single(int own,bool effects){
  if(vip_alt_page<1||vip_alt_page>7)vip_alt_page=own?own:1;
  int page=vip_alt_page;bool reached=page<=own;
  ImVec2 room,origin;igGetContentRegionAvail(&room);igGetCursorPos(&origin);float arrow=igGetFrameHeight()*1.2f,side=arrow+14;
  igSetCursorPos((ImVec2){origin.x+side,origin.y});
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});
  ui_social_begin_child("##vip_alt_page",(ImVec2){fmaxf(room.x-2*side,40),room.y},0,0);igPopStyleColor(1);
  {ImVec2 at,r;igGetCursorScreenPos(&at);igGetContentRegionAvail(&r);float gem=64;ui_social_vip_gem(igGetWindowDrawList(),at.x+(r.x-gem)*.5f,at.y+2,gem,page);igDummy((ImVec2){1,gem+8});}
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   if(bold)igPushFont(bold,bold->LegacySize*1.4f);else igPushFont(igGetFont(),igGetFontSize()*1.4f);
   const char* name=ui_social_vip_level_name(page);ImVec2 size;igCalcTextSize(&size,name,NULL,false,-1);center_row(size.x);
   ImVec2 at;igGetCursorScreenPos(&at);igDummy(size);vip_glow_text_in(igGetWindowDrawList(),at,name,NULL,effects&&reached,0,reached?vip_level_vec4(page):(ImVec4){.55f,.58f,.62f,1});igPopFont();}
  char line[96];snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_PAGE_POINTS"),vip_points_of(social_service_get(&service),page));centered_heading(line,(ImVec4){.55f,.6f,.66f,1});
  vip_level_state(page,own);
  {char dots[32]="";for(int l=1;l<=7;l++)strcat(dots,l==page?"\xe2\x97\x8f ":"\xe2\x97\x8b ");centered_heading(dots,(ImVec4){.5f,.55f,.6f,1});}
  igSpacing();
  vip_level_perk_cards(page,effects&&reached);
  igEndChild();
  float y=origin.y+(room.y-arrow*1.8f)*.4f;
  igSetCursorPos((ImVec2){origin.x,y});igBeginDisabled(page<=1);if(igArrowButtonEx("##vip_alt_prev",ImGuiDir_Left,(ImVec2){arrow,arrow*1.8f},0))vip_alt_page--;igEndDisabled();
  if(igIsItemHovered(0)&&page>1)igSetTooltip("%s",ui_social_vip_level_name(page-1));
  igSetCursorPos((ImVec2){origin.x+room.x-arrow,y});igBeginDisabled(page>=7);if(igArrowButtonEx("##vip_alt_next",ImGuiDir_Right,(ImVec2){arrow,arrow*1.8f},0))vip_alt_page++;igEndDisabled();
  if(igIsItemHovered(0)&&page<7)igSetTooltip("%s",ui_social_vip_level_name(page+1));
}

// The VIP tab (NEXT_FEATURE_SET_4.md V1): one level at a time, its diamond, status and perks big in the middle, arrows
// at the edges to the levels before (Complete) and after; the own progress line and donating below.
static int vip_page,vip_donate_custom=50;
static bool vip_bonuses_want_ladder; // vip_bonuses.inc: open on the ladder grid
static void vip_open_ladder(void){vip_bonuses_requested=true;vip_bonuses_player=0;vip_bonuses_want_ladder=true;}
// Under the diamond: where the viewer stands with this level.
static void vip_page_status(const social_snapshot* d,int page,int level,bool running){
  char line[192],left[48];time_t now=time(NULL);ImVec4 dim={.65f,.7f,.75f,1};
  if(page<level){snprintf(line,sizeof(line),"\uea10 %s",LocalizeText("TEXT_VIP_PAGE_COMPLETE"));dim=(ImVec4){.4f,1,.5f,1};}
  else if(page==level){
    if(level>=4)snprintf(line,sizeof(line),"%s",LocalizeText("TEXT_VIP_LEVEL_FOREVER"));
    else if(running)snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_LEVEL_TIME_LEFT"),gift_time_left(d->wallet.vip_until-now,left,sizeof(left)));
    else{snprintf(line,sizeof(line),"%s",LocalizeText("TEXT_VIP_LEVEL_ENDED"));dim=(ImVec4){1,.75f,.35f,1};}
  }
  else if(page==level+1){char dn[24];snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_PAGE_MORE"),ui_dotted(vip_points_of(d,page)-d->wallet.vip_level.points,dn,sizeof(dn)));}
  else snprintf(line,sizeof(line),"%s",LocalizeText("TEXT_VIP_PAGE_LOCKED"));
  centered_heading(line,dim);
}
// The own progress bar, the donate button centred under it (user 2026-12-05, was a "+" at the bar's end).
static void vip_donate_popup(const social_snapshot* d,const social_vip_level* v,int level);
static void vip_progress_bar(const social_snapshot* d,const social_vip_level* v,int level){
  char line[96],count[48];int from=level?vip_points_of(d,level):0;float share=v->next>from?(float)(v->points-from)/(float)(v->next-from):0;
  snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_LEVEL_TO"),ui_social_vip_level_name(level+1));igTextColored(vip_level_vec4(level+1),"%s",line);
  float h=igGetFrameHeight()*1.1f;
  {char a[16],b[16];snprintf(count,sizeof(count),"%s / %s",ui_dotted(v->points,a,sizeof(a)),ui_dotted(v->next,b,sizeof(b)));}
  ImVec4 bar=vip_level_vec4(level+1);igPushStyleColor_Vec4(ImGuiCol_PlotHistogram,bar);igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,h*.5f);
  igProgressBar(share<0?0:share>1?1:share,(ImVec2){-1,h},count);igPopStyleVar(1);igPopStyleColor(1);
  igSpacing();
  char add_label[96];snprintf(add_label,sizeof(add_label),"+  %s##vip_add",LocalizeText("TEXT_VIP_DONATE_ADD"));
  center_row(action_width(add_label));
  igBeginDisabled(!d->available);bool add=colored_action(add_label,true);igEndDisabled();
  if(add)igOpenPopup_Str("##vip_donate_popup",0);
  vip_donate_popup(d,v,level);
}
// Donating: the VIP items held (each donated on its own, the popup stays), then Scales: quick amounts, one up to
// the next level, a slider under them, what it makes, Donate / Cancel. Never past the top (or, on backends from
// before, the week).
static void vip_donate_popup(const social_snapshot* d,const social_vip_level* v,int level){
  float wide=igGetFontSize()*30;igSetNextWindowSize((ImVec2){wide,0},ImGuiCond_Always);
  if(!igBeginPopup("##vip_donate_popup",0))return;
  int room=v->uncapped?v->ladder[6]-v->points:v->week_cap-v->week,scales=(int)d->self_points;char line[192];
  igPushTextWrapPos(0);
  igTextColored(vip_level_vec4(level+1),"%s",LocalizeText("TEXT_VIP_DONATE_ADD"));
  snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_DONATE_SCALES"),scales);igTextDisabled("%s",line);
  if(!v->uncapped){snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_LEVEL_WEEK"),v->week,v->week_cap);igTextDisabled("%s",line);}
  if(room<=0){igTextColored((ImVec4){1,.75f,.35f,1},"%s",LocalizeText(v->uncapped?"TEXT_VIP_LEVEL_TOP":"TEXT_VIP_LEVEL_WEEK_FULL"));igPopTextWrapPos();
    const char* close=LocalizeText("TEXT_CLOSE_7D9EB7AC");center_row(action_width(close));if(igButton(close,(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();return;}
  // The VIP items held: one click donates one of them, the popup stays open for the next.
  bool items=false;for(int k=0;k<3;k++)items|=d->wallet.vip[k]>0;
  if(items){igSeparatorText(LocalizeText("TEXT_VIP_ITEMS"));
    const char* donate=LocalizeText("TEXT_VIP_DONATE_OWN");float side=igGetFrameHeight()*1.4f;
    for(int k=0;k<3;k++){if(d->wallet.vip[k]<1)continue;igPushID_Int(400+k);
      ImVec2 at;igGetCursorScreenPos(&at);char count[16];snprintf(count,sizeof(count),"x%d",d->wallet.vip[k]);
      igDummy((ImVec2){side,side});gift_item_picture(at,side,k+1,count);igSameLine(0,8);
      igBeginGroup();igTextColored(gift_item_color(k+1),"%s",gift_item_name(k+1));
      snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_ITEM_DONATES"),v->pack_points[k]);igTextDisabled("%s",line);igEndGroup();
      igSameLine(0,8);ImVec2 r;igGetContentRegionAvail(&r);float w=action_width(donate);if(r.x>w)igSetCursorPosX(igGetCursorPosX()+r.x-w);
      igSetCursorPosY(igGetCursorPosY()+(side-igGetFrameHeight())*.5f);
      igBeginDisabled(!d->available);
      if(colored_action(donate,true)&&run((social_command){.action=SOCIAL_USE_ITEM,.value=k+1}))reward_fx_sent(SOCIAL_USE_ITEM,k+1,true);
      igEndDisabled();igPopID();}
    igSeparatorText(LocalizeLegacyText("Scales"));}
  else igSeparator();
  // Quick picks, centred; the last one fills the bar to the next level.
  int picks[5]={10,50,100,500,v->next>v->points?v->next-v->points:0};char labels[5][64];float row=0;int shown=0;
  for(int i=0;i<5;i++){labels[i][0]=0;int n=picks[i];if(n<=0||n>room)continue;
    if(i==4)snprintf(labels[i],sizeof(labels[i]),LocalizeText("TEXT_VIP_LEVEL_TO"),ui_social_vip_level_name(level+1));else snprintf(labels[i],sizeof(labels[i]),"%d",n);
    row+=action_width(labels[i])+(shown++?igGetStyle()->ItemSpacing.x:0);}
  center_row(row);shown=0;
  for(int i=0;i<5;i++){if(!labels[i][0])continue;if(shown++)igSameLine(0,-1);
    char id[80];snprintf(id,sizeof(id),"%s##vip_pick_%d",labels[i],i);
    bool picked=vip_donate_custom==picks[i];if(picked)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.45f,.24f,1});
    if(igButton(id,(ImVec2){0,0}))vip_donate_custom=picks[i];if(picked)igPopStyleColor(1);}
  // The slider under them: any amount up to what fits and what the Scales pay for (Ctrl+click to type one).
  int most=scales>=1&&scales<room?scales:room;if(most<1)most=1;
  if(vip_donate_custom<1)vip_donate_custom=1;if(vip_donate_custom>room)vip_donate_custom=room;
  {int slid=vip_donate_custom>most?most:vip_donate_custom;igSetNextItemWidth(-1);
   igBeginDisabled(most<=1);if(igSliderInt("##vip_donate_slider",&slid,1,most,"%d",ImGuiSliderFlags_AlwaysClamp))vip_donate_custom=slid;igEndDisabled();
   if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_VIP_DONATE_SLIDER"));}
  // What it makes: the level after it and the VIP time it adds.
  int n=vip_donate_custom,after=v->points+n,after_level=level;for(int l=level+1;l<=7;l++)if(after>=vip_points_of(d,l))after_level=l;
  {float gem=igGetFontSize()*1.2f;ImVec2 at;igGetCursorScreenPos(&at);ui_social_vip_gem(igGetWindowDrawList(),at.x,at.y,gem,after_level?after_level:1);igDummy((ImVec2){gem,gem});igSameLine(0,8);
   snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_DONATE_AFTER"),after_level?ui_social_vip_level_name(after_level):"-",after);
   igTextColored(after_level>level?vip_level_vec4(after_level):(ImVec4){.75f,.8f,.85f,1},"%s",line);}
  if(v->point_time>0){char time_text[48];snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_DONATE_TIME"),gift_time_left((time_t)v->point_time*n,time_text,sizeof(time_text)));igTextDisabled("%s",line);}
  if(after_level>level&&after_level<4)igTextDisabled("%s",LocalizeText("TEXT_VIP_DONATE_LEVEL_WEEK"));
  if(v->bank>0){snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_LEVEL_BANK"),v->bank);igTextDisabled("%s",line);}
  igPopTextWrapPos();
  igSpacing();
  char confirm[80];snprintf(confirm,sizeof(confirm),LocalizeText("TEXT_VIP_DONATE_CONFIRM"),n);const char* cancel=LocalizeText("TEXT_CANCEL_19766ED6");
  center_row(action_width(confirm)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
  igBeginDisabled(!d->available||scales<n);
  if(colored_action(confirm,true)&&run((social_command){.action=SOCIAL_VIP_DONATE,.value=n}))igCloseCurrentPopup();
  igEndDisabled();
  if(scales<n&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_VIP_DONATE_SHORT"));
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();
}
// SVIP: the name's colour in chats, one of the level colours reached (B2, 2026-12-05: no free picker any more).
// corner: left aligned in the card's top-left, beside the diamond; else centred (narrow cards).
static float vip_name_colors_width(const social_profile* me,int level){
  static const int levels[4]={1,4,6,7};float swatch=igGetFrameHeight()*1.1f,spacing=igGetStyle()->ItemSpacing.x;int reached=0;
  for(int i=0;i<4;i++)if(levels[i]<=level)reached++;
  ImVec2 label;igCalcTextSize(&label,LocalizeText("TEXT_VIP_NAME_COLOR"),NULL,false,-1);(void)me;
  return fmaxf(label.x,reached*(swatch+spacing)+action_width(LocalizeText("TEXT_VIP_NAME_COLOR_RESET")));
}
static void vip_name_colors(const social_snapshot* d,const social_profile* me,int level,bool effects,bool corner){
  static const int levels[4]={1,4,6,7};float swatch=igGetFrameHeight()*1.1f,spacing=igGetStyle()->ItemSpacing.x;int reached=0;
  for(int i=0;i<4;i++)if(levels[i]<=level)reached++;
  const char* reset=LocalizeText("TEXT_VIP_NAME_COLOR_RESET");ImVec4 now_color;chat_svip_color(me,&now_color);
  if(corner)igTextColored((ImVec4){.65f,.7f,.75f,1},"%s",LocalizeText("TEXT_VIP_NAME_COLOR"));
  else{igSpacing();centered_heading(LocalizeText("TEXT_VIP_NAME_COLOR"),(ImVec4){.65f,.7f,.75f,1});center_row(reached*(swatch+spacing)+action_width(reset));}
  int picked=chat_svip_color_level(me->name_color);
  for(int i=0;i<4;i++){if(levels[i]>level)continue;ImVec4 c=vip_level_vec4(levels[i]);igPushID_Int(i);
    if(igColorButton("##vip_color",c,ImGuiColorEditFlags_NoTooltip|ImGuiColorEditFlags_NoBorder,(ImVec2){swatch,swatch})&&d->available){
      static const char* const codes[4]={"#2eb0f2","#f2b62e","#a35cf2","#e8304a"};run((social_command){.action=SOCIAL_VIP_NAME_COLOR,.code=codes[i]});}
    if(picked==levels[i]){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ImDrawList_AddRect(igGetWindowDrawList(),(ImVec2){lo.x-2,lo.y-2},(ImVec2){hi.x+2,hi.y+2},0xffffffff,4,0,2);}
    if(igIsItemHovered(0))igSetTooltip("%s",ui_social_vip_level_name(levels[i]));
    igPopID();igSameLine(0,-1);}
  igBeginDisabled(!me->name_color[0]||!d->available);if(igButton(LocalizeLabel("TEXT_VIP_NAME_COLOR_RESET"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_VIP_NAME_COLOR,.code=""});igEndDisabled();
  const char* sample=me->name[0]?me->name:me->handle;ImVec2 size;igCalcTextSize(&size,sample,NULL,false,-1);if(!corner)center_row(size.x);
  ImVec2 at;igGetCursorScreenPos(&at);igDummy(size);vip_glow_text_in(igGetWindowDrawList(),at,sample,NULL,effects,0,now_color);
}

// The daily chest (V4), always shown where the level's extras end: shaking and glowing while it waits, a click opens
// it; claimed it stays half open (fully open the lid swung over the extras) and does nothing (user 2026-12-05). Dim without VIP running.
static void vip_daily_crate(const social_snapshot* d,const social_vip_level* v,int perk){
  int squares=perk?v->daily_squares[perk-1]:0;bool ready=v->daily_ready&&perk&&squares;time_t now=time(NULL);char line[160];
  float size=igGetFontSize()*5,t=(float)igGetTime(),w=size*1.5f,h=size*1.5f;
  ImDrawList* draw=igGetWindowDrawList();
  center_row(w);ImVec2 at;igGetCursorScreenPos(&at);
  bool clicked=igInvisibleButton("##vip_daily_crate",(ImVec2){w,h},0)&&ready&&d->available;bool hovered=igIsItemHovered(0);
  ImVec2 c={at.x+w*.5f,at.y+size*1.05f};float shake=0,glow=.15f; // room on top for the opened lid and the rings
  if(ready){ImVec4 tint=vip_level_vec4(perk);float beat=.5f+.5f*sinf(t*3.2f),cycle=fmodf(t,1.8f);
    if(cycle<.45f&&!hovered)shake=sinf(cycle*48)*(1-cycle/.45f)*size*.04f;
    glow=hovered?1:.7f+.3f*beat;
    for(int k=6;k>=1;k--)ImDrawList_AddCircleFilled(draw,c,size*.32f+k*size*(.06f+.015f*beat),igColorConvertFloat4ToU32((ImVec4){tint.x,tint.y,tint.z,.055f*(7-k)}),40);
    if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);}
  chest_draw(draw,(ImVec2){c.x+shake,c.y},size,SOCIAL_CHEST_VIP,chest_daily_tier(squares?squares:1),ready||!perk?0:.55f,glow,perk?1:.4f,t);
  if(hovered&&perk&&squares){chest_tooltip_begin();igTextUnformatted(LocalizeText("TEXT_VIP_DAILY_ODDS"),NULL);
    for(int r=3;r>=0;r--){const int* o=v->daily_odds[perk-1];igTextColored(chest_rarity_color(r),"%s: %.1f%%",chest_rarity_name(r),o[r]/10.0);}
    chest_tooltip_end();}
  if(clicked&&run((social_command){.action=SOCIAL_VIP_DAILY}))chest_fx_begin_daily(d,perk,squares);
  snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_DAILY_CHEST"),ui_social_vip_level_name(perk?perk:1));centered_heading(line,perk?vip_level_vec4(perk):(ImVec4){.55f,.58f,.62f,1});
  if(perk&&squares){snprintf(line,sizeof(line),LocalizeText(squares>1?"TEXT_VIP_DAILY_CHEST_SQUARES":"TEXT_VIP_DAILY_CHEST_SQUARE"),squares);centered_heading(line,(ImVec4){.65f,.7f,.75f,1});}
  if(ready)centered_heading(LocalizeText("TEXT_VIP_DAILY_CLICK"),(ImVec4){.4f,1,.5f,1});
  else if(perk){char wait[48];snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_DAILY_DONE"),gift_time_left(v->day_end-now,wait,sizeof(wait)));centered_heading(line,(ImVec4){.55f,.6f,.66f,1});}
  else centered_heading(LocalizeText("TEXT_VIP_DAILY_HINT"),(ImVec4){.55f,.6f,.66f,1});
}

// VIP Store (user 2026-12-05): the level sets (vip_sets.go; the frame stays free on level-up) and the SVIP sticker
// packs as small cards side by side, each kind under its own heading. Locked ones are greyed with the level they need.
static void vip_store(const social_snapshot* d,const social_vip_level* v,int level){
  int sets=v->set_known?7:0,count=sets+v->pack_count;bool pass=level>=1&&level<=7&&v->pass_price[level]>0;
  if(!count&&!pass)return;
  igSeparatorText(LocalizeText("TEXT_VIP_STORE"));
  ImVec2 room;igGetContentRegionAvail(&room);float gap=8,width=fmaxf(igGetFontSize()*11,170);
  int per_row=(int)((room.x+gap)/(width+gap));if(per_row<1)per_row=1;width=(room.x-gap*(per_row-1))/per_row;
  float art=56,height=igGetTextLineHeightWithSpacing()+art+igGetFrameHeightWithSpacing()+igGetStyle()->ItemSpacing.y+2*igGetStyle()->WindowPadding.y;
  char line[128];
  // Level passes (user 2026-12-07): the own level and every level below it, never above. Bought to gift or trade,
  // a little cheaper than donating to the level.
  if(pass){
    igTextColored((ImVec4){.75f,.8f,.86f,1},"%s",LocalizeText("TEXT_VIP_STORE_PASSES"));item_new_bubble("VIP_STORE_PASS");
    for(int l=level;l>=1;l--){if(v->pass_price[l]<=0)continue;ImVec4 tint=vip_level_vec4(l);
      if((level-l)%per_row)igSameLine(0,gap);
      igPushID_Int(290+l);
      igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){tint.x*.07f,tint.y*.07f,tint.z*.07f,.9f});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){tint.x,tint.y,tint.z,.45f});
      igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,6);
      ui_social_begin_child("##vip_store_pass",(ImVec2){width,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
      {float gem=igGetFontSize();ImVec2 at;igGetCursorScreenPos(&at);ui_social_vip_gem(igGetWindowDrawList(),at.x,at.y+(igGetTextLineHeight()-gem)*.5f,gem,l);igDummy((ImVec2){gem,gem});igSameLine(0,6);}
      snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_PASS_NAME"),ui_social_vip_level_name(l));igTextColored(tint,"%s",line);
      {ImVec2 at,r;igGetCursorScreenPos(&at);igGetContentRegionAvail(&r);float gem=art*.8f;ImDrawList* draw=igGetWindowDrawList();
        ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+r.x,at.y+art},0xff281c18,5,0);ui_social_vip_gem(draw,at.x+(r.x-gem)*.5f,at.y+(art-gem)*.5f,gem,l);igDummy((ImVec2){r.x,art});}
      if(igIsItemHovered(0)){snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_STORE_PASS_HINT"),ui_social_vip_level_name(l));igSetTooltip("%s",line);}
      {char buy[64];snprintf(buy,sizeof(buy),LocalizeText("TEXT_VIP_STICKER_PACK_BUY"),v->pass_price[l]);
        igBeginDisabled(!d->available||d->self_points<v->pass_price[l]);
        if(colored_action(buy,true)&&run((social_command){.action=SOCIAL_VIP_PASS,.value=l}))ui_settings_mark_seen("VIP_STORE_PASS");
        igEndDisabled();}
      igEndChild();igPopStyleVar(1);igPopStyleColor(2);igPopID();}
    if(count)igSpacing();}
  for(int k=0;k<count;k++){
    bool set=k<sets;const social_sticker_pack* pack=set?NULL:&v->packs[k-sets];
    int for_level=set?k+1:pack->level,price=set?v->set_price[k+1]:pack->price;bool owned=set?v->set_owned[k+1]:pack->owned,locked=level<for_level;
    // Decorations and stickers apart: a heading where each kind starts, cards counted per kind for the rows.
    int index=set?k:k-sets;
    if(index==0){if(k)igSpacing();igTextColored((ImVec4){.75f,.8f,.86f,1},"%s",LocalizeText(set?"TEXT_VIP_STORE_SETS":"TEXT_VIP_STORE_STICKERS"));}
    else if(index%per_row)igSameLine(0,gap);
    ImVec4 tint=locked?(ImVec4){.5f,.53f,.58f,1}:vip_level_vec4(for_level);
    igPushID_Int(300+k);
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){tint.x*.07f,tint.y*.07f,tint.z*.07f,.9f});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){tint.x,tint.y,tint.z,locked?.2f:.45f});
    igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,6);
    ui_social_begin_child("##vip_store_card",(ImVec2){width,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    {float gem=igGetFontSize();ImVec2 at;igGetCursorScreenPos(&at);ui_social_vip_gem(igGetWindowDrawList(),at.x,at.y+(igGetTextLineHeight()-gem)*.5f,gem,for_level);igDummy((ImVec2){gem,gem});igSameLine(0,6);}
    snprintf(line,sizeof(line),LocalizeText(set?"TEXT_VIP_SET_NAME":"TEXT_VIP_STICKER_PACK_NAME"),ui_social_vip_level_name(for_level));igTextColored(tint,"%s",line);
    // The pictures: the set's card, name font and profile, or the pack's stickers.
    ImVec2 at,r;igGetCursorScreenPos(&at);igGetContentRegionAvail(&r);ImDrawList* draw=igGetWindowDrawList();
    if(set){float w=(r.x-8)/3;
      for(int part=0;part<3;part++){ImVec2 lo={at.x+part*(w+4),at.y},hi={lo.x+w,lo.y+art};ImDrawList_AddRectFilled(draw,lo,hi,0xff281c18,5,0);
        const social_decoration* x=decoration_find(d,11400+10*(part+1)+for_level);if(x)decoration_sample(draw,lo,hi,x->id,x->category,x->variant,x->palette);}}
    else{float s=fminf(art,(r.x-12)/4);
      for(int i=0;i<pack->count;i++){ImVec2 lo={at.x+i*(s+4),at.y+(art-s)*.5f};if(!sticker_draw(&pack->stickers[i],lo,s))ImDrawList_AddRectFilled(draw,lo,(ImVec2){lo.x+s,lo.y+s},0x30ffffff,6,0);}}
    if(locked)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+r.x,at.y+art},0xa0101010,5,0);
    igDummy((ImVec2){r.x,art});
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(set?"TEXT_VIP_SET_HINT":"TEXT_VIP_STICKER_PACK_HINT"));
    if(owned)igTextColored((ImVec4){.4f,1,.5f,1},"\uea10 %s",LocalizeText("TEXT_VIP_STORE_OWNED"));
    else if(locked){snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_STICKER_PACK_NEEDS"),ui_social_vip_level_name(for_level));igTextDisabled("%s",line);}
    else{char buy[64];snprintf(buy,sizeof(buy),LocalizeText("TEXT_VIP_STICKER_PACK_BUY"),price);
      igBeginDisabled(!d->available||d->self_points<price);
      if(colored_action(buy,true))run(set?(social_command){.action=SOCIAL_VIP_SET,.value=for_level}:(social_command){.action=SOCIAL_STICKER,.value=10,.item_id=(social_id)for_level});
      igEndDisabled();}
    igEndChild();igPopStyleVar(1);igPopStyleColor(2);igPopID();
  }
}

// The Rewards VIP tab's top card: the level pages, progress, donating, then the daily reward and level passes.
static void vip_upgrade_card(const social_snapshot* d){
  const social_vip_level* v=&d->wallet.vip_level;
  if(!v->known)return;
  ui_settings_mark_seen("VIP_LEVELS");
  bool effects=social_env&&social_env->usr->usrs.enhanced_visuals;time_t now=time(NULL);
  const social_profile* me=social_get_profile(d,d->self_id);bool running=me&&me->vip&&(d->wallet.vip_permanent||d->wallet.vip_until>now);
  int level=vip_level_clamp(v->level);
  static int paged_level=-1;if(paged_level!=level||vip_page<1||vip_page>7){vip_page=level?level:1;paged_level=level;}
  char line[192];
  rewards_card_begin("vip_upgrade");
  bool colors_in_corner=false;
  // The arrows at the edges, level with the diamond in the middle.
  {ImVec2 room,top;igGetContentRegionAvail(&room);igGetCursorScreenPos(&top);float gem=88,x0=igGetCursorPosX(),y0=igGetCursorPosY(),arrow=igGetFrameHeight();
   ImDrawList* draw=igGetWindowDrawList();ImVec4 tint=vip_level_vec4(vip_page);ImVec2 c={top.x+room.x*.5f,top.y+gem*.5f+4};
   float pulse=effects?.5f+.5f*sinf((float)igGetTime()*2.2f):.5f;bool locked=vip_page>level;
   // A locked level: grey diamond with a lock on it; clicking it shakes it (user 2026-12-05).
   static double vip_shake_at=-10;
   if(locked&&igIsWindowHovered(0)&&igIsMouseHoveringRect((ImVec2){c.x-gem*.5f,top.y+4},(ImVec2){c.x+gem*.5f,top.y+4+gem},true)){
     igSetMouseCursor(ImGuiMouseCursor_Hand);if(igIsMouseClicked_Bool(ImGuiMouseButton_Left,false))vip_shake_at=igGetTime();}
   float shake_t=(float)(igGetTime()-vip_shake_at);
   if(locked&&shake_t<.45f)c.x+=sinf(shake_t*55)*9*(1-shake_t/.45f);
   for(int k=5;k>=1;k--)ImDrawList_AddCircleFilled(draw,c,gem*.3f+k*(4+pulse*2),igColorConvertFloat4ToU32((ImVec4){tint.x,tint.y,tint.z,(locked?.02f:.05f)*(6-k)}),32);
   int gem_first=draw->VtxBuffer.Size;
   ui_social_vip_gem(draw,c.x-gem*.5f,top.y+4,gem,vip_page);
   if(locked){
     // Grey the diamond itself (as the locked chests do), then the lock in a dark badge on its lower half.
     for(int i=gem_first;i<draw->VtxBuffer.Size;i++){ImU32 col=draw->VtxBuffer.Data[i].col;unsigned g=((col&255)*3+(col>>8&255)*6+(col>>16&255))/10;g=g*7/10;draw->VtxBuffer.Data[i].col=(col&0xff000000u)|(g*0x010101u);}
     ImVec2 badge={c.x,top.y+4+gem*.62f};float r=gem*.22f;
     ImDrawList_AddCircleFilled(draw,badge,r,0xf0181410,32);ImDrawList_AddCircle(draw,badge,r,0xff9aa0a8,32,2);
     ImFont* face=igGetFont();float size=r*1.15f;ImFontBaked* baked=ImFont_GetFontBaked(face,size,-1);const ImFontGlyph* lock=ImFontBaked_FindGlyph(baked,0xe98f);
     if(lock&&lock->Visible){float half=.5f*size/baked->Size;ImFont_RenderChar(face,draw,size,(ImVec2){roundf(badge.x-(lock->X0+lock->X1)*half),roundf(badge.y-(lock->Y0+lock->Y1)*half)},0xffeeeeee,0xe98f,NULL);}
   }
   // Beside the diamond, clear of its rings (user 2026-12-05).
   arrow*=1.4f;float beside=gem*.5f+56,mid=x0+room.x*.5f,arrow_y=y0+(gem+8-arrow)*.5f;
   igSetCursorPos((ImVec2){mid-beside-arrow,arrow_y});
   igBeginDisabled(vip_page<=1);if(ui_social_theme_button("\uea44##vip_prev",(ImVec2){arrow,arrow}))vip_page--;igEndDisabled();
   if(igIsItemHovered(0)&&vip_page>1)igSetTooltip("%s",ui_social_vip_level_name(vip_page-1));
   igSetCursorPos((ImVec2){mid+beside,arrow_y});
   igBeginDisabled(vip_page>=7);if(ui_social_theme_button("\uea42##vip_next",(ImVec2){arrow,arrow}))vip_page++;igEndDisabled();
   if(igIsItemHovered(0)&&vip_page<7)igSetTooltip("%s",ui_social_vip_level_name(vip_page+1));
   // See All in the top-right corner, the name colours in the top-left when they fit beside the arrows.
   const char* all=LocalizeText("TEXT_VIP_SEE_ALL_LEVELS");float all_w=action_width(all);
   igSetCursorPos((ImVec2){x0+room.x-all_w,y0});if(ui_social_theme_button(all,(ImVec2){0,0}))vip_open_ladder();
   colors_in_corner=level>=4&&me&&x0+vip_name_colors_width(me,level)+16<mid-beside-arrow&&mid+beside+arrow+16<x0+room.x-all_w;
   if(colors_in_corner){igSetCursorPos((ImVec2){x0,y0});igBeginGroup();vip_name_colors(d,me,level,effects,true);igEndGroup();}
   igSetCursorPos((ImVec2){x0,y0+gem+12});}
  // The level's name, big and glowing, its points, where the viewer stands.
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   if(bold)igPushFont(bold,bold->LegacySize*1.7f);else igPushFont(igGetFont(),igGetFontSize()*1.7f);
   const char* name=ui_social_vip_level_name(vip_page);ImVec2 size;igCalcTextSize(&size,name,NULL,false,-1);center_row(size.x);
   ImVec2 at;igGetCursorScreenPos(&at);igDummy(size);vip_glow_text_in(igGetWindowDrawList(),at,name,NULL,effects&&vip_page<=level,0,vip_page<=level?vip_level_vec4(vip_page):(ImVec4){.55f,.58f,.62f,1});igPopFont();}
  snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_PAGE_POINTS"),vip_points_of(d,vip_page));centered_heading(line,(ImVec4){.55f,.6f,.66f,1});
  vip_page_status(d,vip_page,level,running);
  {char dots[32]="";for(int l=1;l<=7;l++)strcat(dots,l==vip_page?"\xe2\x97\x8f ":"\xe2\x97\x8b ");centered_heading(dots,(ImVec4){.5f,.55f,.6f,1});}
  igSpacing();
  vip_level_perk_cards(vip_page,effects&&vip_page<=level);
  igSpacing();igSpacing();
  vip_daily_crate(d,v,me&&running?(me->vip_level>0?me->vip_level:1):0);
  igSpacing();igSeparator();igSpacing();
  // The own progress to the next level, donating at its end.
  if(v->next>0)vip_progress_bar(d,v,level);
  else centered_heading(LocalizeText("TEXT_VIP_LEVEL_TOP"),vip_level_vec4(7));
  if(level==0){snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_LEVEL_NONE_HINT"),vip_points_of(d,1));centered_heading(line,(ImVec4){.65f,.7f,.75f,1});}
  if(level>=4&&me&&!colors_in_corner)vip_name_colors(d,me,level,effects,false);
  rewards_card_end();

  vip_store(d,v,level);

  // SVIP 3: the Decoration Studio on their own decorations and 3 packs (decoration_studio_ui.inc creator mode).
  if(level>=7){igSpacing();center_row(action_width(LocalizeText("TEXT_VIP_CREATOR_OPEN")));
    if(colored_action(LocalizeLabel("TEXT_VIP_CREATOR_OPEN"),true)){ds_creator=true;ds_open=true;if(ds.tab>2)ds.tab=0;ds.tab_request=1;ds.pack_open=false;}
    igTextDisabled("%s",LocalizeText("TEXT_VIP_CREATOR_HINT"));}

  // Level passes held.
  int passes=0;for(int k=0;k<7;k++)passes+=v->passes[k];
  if(passes){igSeparatorText(LocalizeText("TEXT_VIP_PASSES"));
    for(int k=0;k<7;k++){if(v->passes[k]<1)continue;igPushID_Int(100+k);rewards_card_begin("vip_pass");
      ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){40,40});ui_social_vip_gem(igGetWindowDrawList(),at.x+4,at.y+4,32,k+1);igSameLine(0,10);
      igBeginGroup();snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_PASS_NAME"),ui_social_vip_level_name(k+1));char count[16];snprintf(count,sizeof(count)," x%d",v->passes[k]);
      igTextColored(vip_level_vec4(k+1),"%s",line);igSameLine(0,0);igTextDisabled("%s",count);igTextDisabled("%s",LocalizeText(level>=k+1?"TEXT_VIP_PASS_REACHED":"TEXT_VIP_PASS_HINT"));igEndGroup();
      igSameLine(0,10);ImVec2 room;igGetContentRegionAvail(&room);float w=action_width(LocalizeText("TEXT_VIP_ACTIVATE"))+action_width(LocalizeText("TEXT_INVENTORY_GIFT"))+igGetStyle()->ItemSpacing.x;
      if(room.x>w)igSetCursorPosX(igGetCursorPosX()+room.x-w);float buttons_y=igGetCursorPosY()+(40-igGetFrameHeight())*.5f;igSetCursorPosY(buttons_y);
      igBeginDisabled(!d->available||level>=k+1);if(colored_action(LocalizeLabel("TEXT_VIP_ACTIVATE"),true))run((social_command){.action=SOCIAL_USE_ITEM,.value=SOCIAL_ITEM_VIP_PASS+k+1});igEndDisabled();
      igSameLine(0,-1);igSetCursorPosY(buttons_y);if(igButton(LocalizeLabel("TEXT_INVENTORY_GIFT"),(ImVec2){0,0}))gift_popup_open(SOCIAL_GLOBAL,0,SOCIAL_ITEM_VIP_PASS+k+1);
      rewards_card_end();igPopID();}}
}

// The level-up window: everything the levels since the last one shown unlocked, as old -> new.
static int vip_level_up_acked;
static void draw_vip_level_up(void){
  const social_snapshot* d=social_service_get(&service);
  if(!d||!d->available||!d->wallet.vip_level.known)return;
  int level=vip_level_clamp(d->wallet.vip_level.level),from=vip_level_clamp(d->wallet.vip_level.seen);
  if(level<=from||level<=vip_level_up_acked)return;
  bool effects=social_env&&social_env->usr->usrs.enhanced_visuals;
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(620,viewport->Size.x-60),0},ImGuiCond_Appearing);
  ImGuiStyle style=social_modern_begin();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));
  bool visible=igBegin("###vip_level_up",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if(visible){
    ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float gem=72;
    ui_social_vip_gem(igGetWindowDrawList(),at.x+(room.x-gem)*.5f,at.y+8,gem,level);igDummy((ImVec2){1,gem+18});
    centered_heading(LocalizeText("TEXT_VIP_LEVEL_UP"),(ImVec4){.65f,.7f,.75f,1});
    {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
     if(bold)igPushFont(bold,bold->LegacySize*1.6f);else igPushFont(igGetFont(),igGetFontSize()*1.6f);
     const char* name=ui_social_vip_level_name(level);ImVec2 size,r2,p;igCalcTextSize(&size,name,NULL,false,-1);igGetContentRegionAvail(&r2);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(r2.x-size.x)*.5f));
     igGetCursorScreenPos(&p);igDummy(size);vip_glow_text_in(igGetWindowDrawList(),p,name,NULL,effects,0,vip_level_vec4(level));igPopFont();}
    igSpacing();centered_heading(LocalizeText("TEXT_VIP_LEVEL_UP_UNLOCKED"),(ImVec4){.65f,.7f,.75f,1});igSpacing();
    // Each perk that changed, old -> new; VIP time when SVIP was crossed.
    vip_card cards[VIP_PERK_ROWS+1];int n=0;
    if(level>=4&&from<4){cards[n].label="TEXT_VIP_PERK_TIME";snprintf(cards[n].value,sizeof(cards[n].value),"%s",LocalizeText("TEXT_VIP_PERK_FOREVER"));n++;}
    for(int row=0;row<VIP_PERK_ROWS;row++){const char* label;char old_value[48],new_value[48];
      if(!vip_perk_text(level,row,&label,new_value,sizeof(new_value)))continue;
      if(!vip_perk_text(from,row,&label,old_value,sizeof(old_value)))snprintf(old_value,sizeof(old_value),"0");
      if(!strcmp(old_value,new_value))continue;
      cards[n].label=label;snprintf(cards[n].value,sizeof(cards[n].value),"%s \xe2\x86\x92 %s",old_value,new_value);n++;}
    vip_cards(cards,n,level,effects);
    vip_extra_line(level,LocalizeText("TEXT_VIP_LEVEL_SET_NEW"),true,effects);
    for(int l=level;l>from;l--)if(vip_level_extras[l])vip_extra_line(l,LocalizeText(vip_level_extras[l]),l!=level,effects);
    igSpacing();
    const char* close=LocalizeText("TEXT_CLOSE_7D9EB7AC");center_row(action_width(close));
    if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0})||(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))){
      vip_level_up_acked=level;run((social_command){.action=SOCIAL_VIP_SEEN,.value=level});}
  }
  igEnd();
  social_modern_end(style);
}
