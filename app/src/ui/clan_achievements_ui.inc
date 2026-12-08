/*
 * File:   app/src/ui/clan_achievements_ui.inc
 * Author: Vinc1047
 * Added:  2026-12-07
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - Clan achievements on the PC (feature set 4 K2/A6, backend clan_achievements.go, website twin in app.js).
 *  - A section of the Vlither clan page (members and visitors) and of the claimable clan page. Leader and admins
 *    get New / Edit / Delete, a stash slot and the members-only switch (action 263).
 *  - The whole section has one New key, CLAN_ACHIEVEMENTS (the website's too), seen once the section is drawn.
 *  - Included by social_ui.c after clan_decorations_ui.inc; data from clan_achievements_want (community_leaderboard.c).
 *  - DEV WIP since 2026-12-07 (not the Clan Member Card achievements the user meant): every way in is for developers
 *    only, and the section opens with a big DEV WIP label. The backend refuses others too.
 */
#define CLAN_ACH_KEY "CLAN_ACHIEVEMENTS"
static const ImVec4 clan_ach_colors[5]={{.45f,.5f,.56f,1},{.85f,.55f,.3f,1},{.78f,.82f,.88f,1},{1,.82f,.3f,1},{.5f,.88f,1,1}};
static const char* clan_ach_stage_name(int stage){static const char* const names[5]={"","TEXT_ACHIEVEMENT_TIER_BRONZE","TEXT_ACHIEVEMENT_TIER_SILVER","TEXT_ACHIEVEMENT_TIER_GOLD","TEXT_ACHIEVEMENT_TIER_DIAMOND"};return stage>0&&stage<5?LocalizeText(names[stage]):"-";}
static const char* clan_ach_metric(const clan_achievements* r,int metric){return metric>=0&&metric<r->metric_count?LocalizeLegacyText(r->metrics[metric]):"";}

// The editor: one achievement at a time (id 0 a new one), saved with action 263 value 1.
static struct { bool request; char key[16]; unsigned id; char name[40]; int metric, stages[4]; } clan_ach_edit;
static struct { bool request; char key[16]; unsigned id; } clan_ach_delete;
static double clan_ach_refresh_at;
// The answer is asked again a moment after a change, once the command has landed.
static void clan_ach_changed(void){clan_ach_refresh_at=igGetTime()+1.2;}
static unsigned clan_ach_team(const char* key){return key[0]=='t'?(unsigned)strtoul(key+1,NULL,10):0;}

static void clan_ach_pill(int stage,const char* tip){
  ImVec4 c=clan_ach_colors[stage<0||stage>4?0:stage];char text[32];snprintf(text,sizeof(text),"%s",stage?clan_ach_stage_name(stage):"-");
  ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);ImVec2 at;igGetCursorScreenPos(&at);float h=igGetTextLineHeight()+4;
  ImDrawList* draw=igGetWindowDrawList();ImU32 ink=igColorConvertFloat4ToU32(c);
  if(stage)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+size.x+14,at.y+h},(ink&0xffffff)|0x38000000,h*.5f,0);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+7,at.y+2},ink,text,NULL);
  igDummy((ImVec2){size.x+14,h});
  if(tip&&tip[0]&&igIsItemHovered(0))igSetTooltip("%s",tip);
}

static void clan_ach_editor_popup(const clan_achievements* r){
  if(clan_ach_edit.request){igOpenPopup_Str("##clan_ach_edit",0);clan_ach_edit.request=false;}
  if(!ui_glow_popup_begin("##clan_ach_edit",0))return;
  ui_glow_popup_text(LocalizeText(clan_ach_edit.id?"WEB_CLAN_ACH_EDIT":"WEB_CLAN_ACH_NEW"),(ImVec4){1,.88f,.5f,1});
  igTextDisabled("%s",LocalizeText("TEXT_NAME_DCD1D522"));igSetNextItemWidth(-1);igInputText("##clan_ach_name",clan_ach_edit.name,sizeof(clan_ach_edit.name),0,NULL,NULL);
  igTextDisabled("%s",LocalizeText("WEB_CLAN_ACH_COUNTS"));igSetNextItemWidth(-1);
  igBeginDisabled(clan_ach_edit.id!=0); // the backend keeps the metric of a saved one
  if(igBeginCombo("##clan_ach_metric",clan_ach_metric(r,clan_ach_edit.metric),0)){
    for(int m=0;m<r->metric_count;m++)if(igSelectable_Bool(clan_ach_metric(r,m),m==clan_ach_edit.metric,0,(ImVec2){0,0}))clan_ach_edit.metric=m;
    igEndCombo();}
  igEndDisabled();
  bool rising=clan_ach_edit.stages[0]>0;
  for(int i=0;i<4;i++){igPushID_Int(i);igTextColored(clan_ach_colors[i+1],"%s",clan_ach_stage_name(i+1));igSameLine(110,-1);igSetNextItemWidth(-1);
    igInputInt("##stage",&clan_ach_edit.stages[i],0,0,0);if(clan_ach_edit.stages[i]<0)clan_ach_edit.stages[i]=0;
    if(i&&clan_ach_edit.stages[i]>0&&(clan_ach_edit.stages[i]<=clan_ach_edit.stages[i-1]||!clan_ach_edit.stages[i-1]))rising=false;igPopID();}
  igPushTextWrapPos(igGetCursorPosX()+380);igTextDisabled("%s",LocalizeText("WEB_CLAN_ACH_STAGES_HINT"));igPopTextWrapPos();
  bool ok=rising&&clan_ach_edit.name[0];
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_SAVE_1509F561"),1,ok,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1){char code[96];snprintf(code,sizeof(code),"%d;%d;%d;%d;%d",clan_ach_edit.metric,clan_ach_edit.stages[0],clan_ach_edit.stages[1],clan_ach_edit.stages[2],clan_ach_edit.stages[3]);
    run((social_command){.action=SOCIAL_CLAN_ACHIEVEMENT,.team_id=clan_ach_team(clan_ach_edit.key),.value=1,.item_id=clan_ach_edit.id,.text=clan_ach_edit.name,.code=code});
    clan_ach_changed();igCloseCurrentPopup();}
  if(pressed==2||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  ui_glow_popup_end();
}
static void clan_ach_delete_popup(void){
  if(clan_ach_delete.request){igOpenPopup_Str("##clan_ach_delete",0);clan_ach_delete.request=false;}
  if(!ui_glow_popup_begin("##clan_ach_delete",0))return;
  ui_glow_popup_text(LocalizeText("WEB_CLAN_ACH_DELETE_CONFIRM"),(ImVec4){1,1,1,1});
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_DELETE_E2D0A549"),2,true,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1){run((social_command){.action=SOCIAL_CLAN_ACHIEVEMENT,.team_id=clan_ach_team(clan_ach_delete.key),.value=2,.item_id=clan_ach_delete.id});clan_ach_changed();igCloseCurrentPopup();}
  if(pressed==2||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  ui_glow_popup_end();
}

// One achievement as a card: its name, what it counts and its stages; Edit / Delete for leader and admins.
static void clan_ach_card(const clan_achievements* r,const clan_ach* a,float width){
  igPushID_Int((int)a->id);
  float line=igGetTextLineHeightWithSpacing(),height=line*3+igGetStyle()->WindowPadding.y*2+(r->can_edit?igGetFrameHeightWithSpacing():0);
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);
  ui_social_begin_child("##ach_card",(ImVec2){width,height},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  igTextColored((ImVec4){1,1,1,1},"%s",a->name);igTextDisabled("%s",clan_ach_metric(r,a->metric));
  for(int k=0;k<a->stage_count;k++){if(k)igSameLine(0,6);char tip[64],n[24];ui_dotted(a->stages[k],n,sizeof(n));snprintf(tip,sizeof(tip),"%s %s",clan_ach_stage_name(k+1),n);
    igTextColored(clan_ach_colors[k+1],"%s",n);if(igIsItemHovered(0))igSetTooltip("%s",tip);}
  if(r->can_edit){
    if(igSmallButton(LocalizeLabel("TEXT_EDIT_MESSAGE"))){clan_ach_edit.request=true;snprintf(clan_ach_edit.key,sizeof(clan_ach_edit.key),"%s",r->key);clan_ach_edit.id=a->id;
      snprintf(clan_ach_edit.name,sizeof(clan_ach_edit.name),"%s",a->name);clan_ach_edit.metric=a->metric;for(int k=0;k<4;k++)clan_ach_edit.stages[k]=k<a->stage_count?(int)a->stages[k]:0;}
    igSameLine(0,6);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.45f,1});
    if(igSmallButton(LocalizeLabel("TEXT_DELETE_E2D0A549"))){clan_ach_delete.request=true;snprintf(clan_ach_delete.key,sizeof(clan_ach_delete.key),"%s",r->key);clan_ach_delete.id=a->id;}
    igPopStyleColor(1);}
  igEndChild();igPopStyleVar(1);igPopID();
}

static void clan_ach_wip_label(void){
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=igGetFontSize()*3.2f;
  igDummy((ImVec2){room.x,h});ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+room.x,at.y+h};
  ImDrawList_AddRectFilled(draw,at,end,0x2e5c5cff,10,0);ImDrawList_AddRect(draw,at,end,0xff5c5cff,10,0,3);
  const char* text="DEV WIP";float scale=2.2f;ImFont* font=igGetFont();ImVec2 size;
  ImFont_CalcTextSizeA(&size,font,igGetFontSize()*scale,FLT_MAX,0,text,NULL,NULL);
  ImDrawList_AddText_FontPtr(draw,font,igGetFontSize()*scale,(ImVec2){at.x+(room.x-size.x)*.5f,at.y+(h-size.y)*.5f},0xff6b6bff,text,NULL,0,NULL);
  igSpacing();
}

static void draw_clan_achievements(const char* key){
  if(!ui_social_is_developer())return;
  clan_ach_wip_label();
  ui_settings_mark_seen(CLAN_ACH_KEY);
  if(clan_ach_refresh_at>0&&igGetTime()>=clan_ach_refresh_at){clan_ach_refresh_at=0;clan_achievements_invalidate();}
  const clan_achievements* r=clan_achievements_want(key,ui_social_token());
  if(strcmp(r->key,key)||!r->answered){centered_heading(LocalizeText("WEB_LOADING"),(ImVec4){.6f,.65f,.72f,1});return;}
  if(r->failed){centered_heading(LocalizeText("WEB_CLAN_ACH_UNAVAILABLE"),(ImVec4){1,.6f,.4f,1});return;}
  if(r->hidden&&!r->can_edit&&!r->count){igSpacing();centered_heading(LocalizeText("WEB_CLAN_ACH_HIDDEN"),(ImVec4){1,1,1,1});centered_heading(LocalizeText("WEB_CLAN_ACH_HIDDEN_HINT"),(ImVec4){.6f,.65f,.72f,1});return;}
  // Leader and admins: slots, New Achievement, a slot from the stash, members only.
  if(r->can_edit){
    char slots[96],a[16],b[16],buy[96];snprintf(a,sizeof(a),"%d",r->count);snprintf(b,sizeof(b),"%d",r->slots);snprintf(slots,sizeof(slots),LocalizeText("WEB_CLAN_ACH_SLOTS"),a,b);
    snprintf(a,sizeof(a),"%d",r->slot_cost);snprintf(buy,sizeof(buy),LocalizeText("WEB_CLAN_ACH_BUY_SLOT"),a);
    const char* fresh=LocalizeText("WEB_CLAN_ACH_NEW");const char* privacy=LocalizeText(r->hidden?"WEB_CLAN_ACH_SHOW_ALL":"TEXT_CLAN_EMOJI_MEMBERS_ONLY");
    ImVec2 ss;igCalcTextSize(&ss,slots,NULL,false,-1);float gap=igGetStyle()->ItemSpacing.x;
    center_row(ss.x+gap+action_width(fresh)+gap+action_width(buy)+gap+action_width(privacy));
    igAlignTextToFramePadding();igTextDisabled("%s",slots);igSameLine(0,-1);
    igBeginDisabled(r->count>=r->slots);
    if(colored_action(fresh,true)){clan_ach_edit.request=true;snprintf(clan_ach_edit.key,sizeof(clan_ach_edit.key),"%s",key);clan_ach_edit.id=0;clan_ach_edit.name[0]=0;clan_ach_edit.metric=0;memset(clan_ach_edit.stages,0,sizeof(clan_ach_edit.stages));}
    igEndDisabled();igSameLine(0,-1);
    igBeginDisabled(r->slots>=r->max_slots);
    if(igButton(buy,(ImVec2){0,0})){run((social_command){.action=SOCIAL_CLAN_ACHIEVEMENT,.team_id=clan_ach_team(key),.value=3});clan_ach_changed();}
    igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("WEB_CLAN_ACH_SLOT_TIP"));
    igSameLine(0,-1);
    if(igButton(privacy,(ImVec2){0,0})){run((social_command){.action=SOCIAL_CLAN_ACHIEVEMENT,.team_id=clan_ach_team(key),.value=4,.item_id=r->hidden?0:1});clan_ach_changed();}
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(r->hidden?"WEB_CLAN_ACH_SHOW_ALL_TIP":"WEB_CLAN_ACH_MEMBERS_TIP"));
    igSpacing();
  }
  // The achievements as cards, as many to a row as fit.
  if(!r->count)centered_heading(LocalizeText("WEB_CLAN_ACH_NONE"),(ImVec4){.6f,.65f,.72f,1});
  else{ImVec2 room;igGetContentRegionAvail(&room);float gap=10;int per=(int)((room.x+gap)/(230+gap));if(per<1)per=1;float width=(room.x-gap*(per-1))/per;
    for(int i=0;i<r->count;i++){if(i%per)igSameLine(0,gap);clan_ach_card(r,&r->list[i],width);}}
  igSpacing();
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(r->claimable?"WEB_CLAN_ACH_CLAIMABLE_NOTE":"WEB_CLAN_ACH_RULES_NOTE"));igPopTextWrapPos();
  igSpacing();igSeparator();igSpacing();
  // The players and the stage each reached, best first.
  if(!r->player_count)centered_heading(LocalizeText("WEB_CLAN_ACH_NOBODY"),(ImVec4){.6f,.65f,.72f,1});
  else if(r->count&&igBeginTable("##clan_ach_players",r->count+1,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_ScrollX|ImGuiTableFlags_ScrollY|ImGuiTableFlags_SizingFixedFit,(ImVec2){0,fminf(420,(r->player_count+1)*(igGetTextLineHeight()+10)+8)},0)){
    igTableSetupScrollFreeze(1,1);igTableSetupColumn(LocalizeText("TEXT_PLAYER_64AEE8C6"),ImGuiTableColumnFlags_WidthFixed,180,0);
    for(int i=0;i<r->count;i++)igTableSetupColumn(r->list[i].name,ImGuiTableColumnFlags_WidthFixed,110,0);
    igTableHeadersRow();
    for(int p=0;p<r->player_count;p++){const clan_ach_player* x=&r->players[p];igPushID_Int(p);igTableNextRow(0,0);igTableSetColumnIndex(0);
      if(x->account){if(igSelectable_Bool(x->name,false,0,(ImVec2){0,0}))open_profile(x->account);}
      else if(x->reserved)unclaimed_link(x->name,x->reserved,x->name,(ImVec4){.75f,.85f,1,1});
      else igTextUnformatted(x->name,NULL);
      for(int i=0;i<r->count;i++){igTableSetColumnIndex(i+1);char tip[96],n[24];ui_dotted(x->values[i],n,sizeof(n));snprintf(tip,sizeof(tip),"%s: %s",r->list[i].name,n);clan_ach_pill(x->stages[i],tip);}
      igPopID();}
    igEndTable();}
  clan_ach_editor_popup(r);clan_ach_delete_popup();
}

// A player's clan badges, for their profile: the stage pill, the achievement and the clan; former clans greyed.
static void draw_clan_badges(social_id account){
  if(!ui_social_is_developer())return;
  const clan_badges* b=clan_badges_want((unsigned)account,ui_social_token());
  if(b->account!=(unsigned)account||!b->count)return;
  igSpacing();igTextDisabled("%s",LocalizeText("WEB_CLAN_BADGES"));
  ImVec2 room;igGetContentRegionAvail(&room);float used=0;
  for(int i=0;i<b->count;i++){const clan_badge* x=&b->list[i];char text[128];snprintf(text,sizeof(text),"%s [%s]",x->name,x->tag);
    ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);ImVec2 pill;igCalcTextSize(&pill,clan_ach_stage_name(x->stage),NULL,false,-1);float w=size.x+pill.x+22;
    if(i&&used+w<room.x)igSameLine(0,10);else used=0;used+=w+10;
    igBeginGroup();if(x->former)igPushStyleVar_Float(ImGuiStyleVar_Alpha,.45f);
    char tip[160],n[24];ui_dotted(x->value,n,sizeof(n));snprintf(tip,sizeof(tip),"%s\n%s: %s%s%s",x->clan_name,x->name,n,x->former?"\n":"",x->former?LocalizeText("WEB_FORMER_CLAN"):"");
    clan_ach_pill(x->stage,tip);igSameLine(0,4);igAlignTextToFramePadding();igTextUnformatted(text,NULL);
    if(x->former)igPopStyleVar(1);igEndGroup();}
}
