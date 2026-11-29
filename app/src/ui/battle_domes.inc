
// Separate BattleDome rankings; shares the public HTTP transport and server trend window.
typedef struct {int place;char name[128];unsigned account,reserved;double score;long long topScore,kills,deaths,longest,playtime;bool has_stats,score_known,ai;} battle_row; /* ai: played using the trained AI (AI_TRAINING.md) */
typedef struct {char server[80];long long updated;battle_row* rows;int count,total;} battle_card;
static struct {int region,period,offset,total,count,card_count;char server[80],date[16];bool loaded,failed,live,inline_live;double received,asked;long long now;social_https_job* job;battle_row rows[4096];battle_card cards[32];struct{char server[80];int limit;}expanded[32];int expanded_count;} battle={.region=1,.period=4,.live=true,.inline_live=true};
static int* battle_expansion(const char* server){for(int i=0;i<battle.expanded_count;i++)if(!strcmp(battle.expanded[i].server,server))return &battle.expanded[i].limit;if(battle.expanded_count==32)return NULL;int i=battle.expanded_count++;snprintf(battle.expanded[i].server,80,"%s",server);battle.expanded[i].limit=10;return &battle.expanded[i].limit;}
#ifndef BATTLE_REGION_FILE
#define BATTLE_REGION_FILE "app/res/user/battle-region.cfg"
#endif
static void battle_remember_region(void){ui_social_board_choose_region(battle.region);}
static void battle_initial_region(void){int own=ui_social_board_region();if(own<1||own>6)own=ui_social_self_region();if(own<1||own>6)own=1;if(own!=battle.region){battle.region=own;battle.server[0]=0;battle.live=battle.inline_live=true;battle.offset=0;forget(&battle.job);battle.loaded=false;}}
static void battle_request(void){
 forget(&battle.job);battle.asked=igGetTime();battle.failed=false;
 char encoded[240],limits[4096]="{",encoded_limits[12288],path[16384];size_t used=1;
 for(int i=0;i<battle.expanded_count;i++)used+=snprintf(limits+used,sizeof(limits)-used,"%s\"%s\":%d",i?",":"",battle.expanded[i].server,battle.expanded[i].limit);
 snprintf(limits+used,sizeof(limits)-used,"}");mg_url_encode(limits,strlen(limits),encoded_limits,sizeof(encoded_limits));mg_url_encode(battle.server,strlen(battle.server),encoded,sizeof(encoded));
 const char* periods[]={"day","week","month","calendar","all"};snprintf(path,sizeof(path),"/v1/battle-domes?region=%d&period=%s&server=%s&offset=0&date=%s&live=1&inline=1&limit=10&limits=%s",battle.region,periods[battle.period],encoded,battle.date,encoded_limits);battle.job=request(path,NULL);
}
static int battle_read_rows(struct mg_str j,const char* root,battle_row* rows,int maximum){
 int count=0;char path[180];for(int i=0;i<maximum;i++){snprintf(path,sizeof(path),"%s[%d].place",root,i);double place;if(!mg_json_get_num(j,path,&place))break;battle_row* row=&rows[count++];memset(row,0,sizeof(*row));row->place=place;
 #define BATTLE_NUM(field) snprintf(path,sizeof(path),"%s[%d]."#field,root,i);row->field=json_number(j,path)
 BATTLE_NUM(account);BATTLE_NUM(reserved);snprintf(path,sizeof(path),"%s[%d].score",root,i);mg_json_get_num(j,path,&row->score);BATTLE_NUM(topScore);BATTLE_NUM(kills);BATTLE_NUM(deaths);BATTLE_NUM(longest);BATTLE_NUM(playtime);
 snprintf(path,sizeof(path),"%s[%d].hasStats",root,i);mg_json_get_bool(j,path,&row->has_stats);snprintf(path,sizeof(path),"%s[%d].scoreKnown",root,i);mg_json_get_bool(j,path,&row->score_known);snprintf(path,sizeof(path),"%s[%d].ai",root,i);mg_json_get_bool(j,path,&row->ai);
 #undef BATTLE_NUM
 snprintf(path,sizeof(path),"%s[%d].name",root,i);json_text(j,path,row->name,sizeof(row->name));}return count;
}
static void battle_poll(void){
 int status;char* body=NULL;size_t length=0;if(!finished(&battle.job,&status,&body,&length))return;
 battle.failed=status!=200||!body;
 if(!battle.failed){
  struct mg_str j=mg_str_n(body,length);battle.loaded=true;battle.received=igGetTime();battle.now=json_number(j,"$.now");battle.total=json_number(j,"$.total");battle.count=battle_read_rows(j,"$.entries",battle.rows,4096);
  for(int i=0;i<battle.card_count;i++){free(battle.cards[i].rows);battle.cards[i].rows=NULL;}
  battle.card_count=0;
  for(int i=0;i<32;i++){
   char path[180],root[128];battle_card* card=&battle.cards[i];snprintf(path,sizeof(path),"$.servers[%d].serverKey",i);json_text(j,path,card->server,sizeof(card->server));if(!card->server[0])break;
   snprintf(root,sizeof(root),"$.servers[%d].top10",i);snprintf(path,sizeof(path),"$.servers[%d].lastUpdated",i);card->updated=json_number(j,path);snprintf(path,sizeof(path),"$.servers[%d].total",i);card->total=json_number(j,path);
   int count=0;double place;for(;count<1000000;count++){snprintf(path,sizeof(path),"%s[%d].place",root,count);if(!mg_json_get_num(j,path,&place))break;}
   card->rows=count?malloc((size_t)count*sizeof(battle_row)):NULL;card->count=card->rows?battle_read_rows(j,root,card->rows,count):0;battle.card_count++;
  }
 }
 free(body);
}
static void battle_duration(long long seconds,char* text,size_t size){seconds=seconds>0?seconds:0;if(seconds>=3600){if(seconds/60%60)snprintf(text,size,"%lldh %lldm %llds",seconds/3600,seconds/60%60,seconds%60);else snprintf(text,size,"%lldh %llds",seconds/3600,seconds%60);}else if(seconds>=60)snprintf(text,size,"%lldm %llds",seconds/60,seconds%60);else snprintf(text,size,"%llds",seconds);}
static void battle_table(tenv* env,const char* id,battle_row* rows,int count,bool live){
 if(igBeginTable(id,8,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){
 const char* labels[]={"#",LocalizeText("TEXT_PLAYER_RANKING_PLAYER"),LocalizeText(live?"TEXT_TOP_SCORES_SCORE":"TEXT_TOP_CLANS_POINTS"),"Top Score","Kills","Deaths","Longest Survival","Total Time"};for(int i=0;i<8;i++)igTableSetupColumn(labels[i],i==0?ImGuiTableColumnFlags_WidthFixed:ImGuiTableColumnFlags_WidthStretch,i==0?fmaxf(60,igGetFontSize()*3.6f):i==1?3:1,0);igTableHeadersRow();for(int i=0;i<count;i++){battle_row* row=&rows[i];igPushID_Int(i);float row_height=igGetTextLineHeight()*2+igGetStyle()->ItemSpacing.y+4;igTableNextRow(0,row_height);ui_social_ranking_place(env,row->place,8,row_height);igTableSetColumnIndex(1);ImVec4 name_color=row->place==1?(ImVec4){.94f,.81f,.45f,1}:row->place==2?(ImVec4){.83f,.88f,.94f,1}:row->place==3?(ImVec4){.87f,.65f,.49f,1}:(ImVec4){1,1,1,1};const char* name=row->name[0]?row->name:"Unnamed snake";ui_social_board_player_label(env,row->account,row->reserved,name,name_color);if(row->ai){igSameLine(0,8);igTextColored((ImVec4){.78f,.5f,1,1},"%s",LocalizeText("TEXT_BATTLE_AI_MARK"));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_BATTLE_AI_MARK_TOOLTIP"));}igTableSetColumnIndex(2);if(live&&!row->score_known)igTextDisabled("-");else igText(live?"%.0f":"%.2f",row->score);igTableSetColumnIndex(3);if(row->topScore>0)igTextColored((ImVec4){.55f,.8f,1,1},"%lld",row->topScore);else igTextDisabled("-");igTableSetColumnIndex(4);if(live&&!row->has_stats)igTextDisabled("-");else igTextColored((ImVec4){.45f,.85f,.55f,1},"%lld",row->kills);igTableSetColumnIndex(5);if(live&&!row->has_stats)igTextDisabled("-");else igTextColored((ImVec4){1,.55f,.45f,1},"%lld",row->deaths);igTableSetColumnIndex(6);char duration[64];if(live&&!row->has_stats)igTextDisabled("-");else{battle_duration(row->longest,duration,sizeof(duration));igTextUnformatted(duration,NULL);}igTableSetColumnIndex(7);if(live&&!row->has_stats)igTextDisabled("-");else{battle_duration(row->playtime,duration,sizeof(duration));igTextUnformatted(duration,NULL);}igPopID();}igEndTable();}
}
static void battle_centered_message(const char* key,ImVec4 color){
 const char* text=LocalizeText(key);ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,text,NULL,false,-1);
 igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-size.x)*.5f));igSetCursorPosY(igGetCursorPosY()+fmaxf(0,(room.y-size.y)*.5f));igTextColored(color,"%s",text);
}
static bool battle_filters(void){
 // BattleDomes have no periods: the All Time leaderboard and the live view only (period stays 4, "all").
 bool changed=false;float gap=igGetStyle()->ItemSpacing.x;ImVec2 room;battle.period=4;
 char labels[6][96];const char* regions[6];for(int i=0;i<6;i++){snprintf(labels[i],sizeof(labels[i]),"%s",ui_social_region_label(i+1));regions[i]=labels[i];}
 ImVec2 refresh;igCalcTextSize(&refresh,LocalizeText("TEXT_REFRESH"),NULL,false,-1);float controls=220+gap+refresh.x+igGetStyle()->FramePadding.x*2;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-controls)*.5f));int region=battle.region-1;igSetNextItemWidth(220);
 if(igCombo_Str_arr("##battle_region",&region,regions,6,-1)){battle.region=region+1;battle_remember_region();battle.server[0]=0;battle.live=battle.inline_live=true;changed=true;}igSameLine(0,gap);changed|=igButton(LocalizeLabel("TEXT_REFRESH"),(ImVec2){0,0});
 igSpacing();igSeparator();igSpacing();return changed;
}

// Keep navigation pending until all widgets for this frame have finished using the current data.
static float battle_button_width(const char* label){ImVec2 size;igCalcTextSize(&size,label,NULL,true,-1);return size.x+igGetStyle()->FramePadding.x*2;}
static void battle_center(float width){ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));}
static bool battle_button(const char* label,ImVec2 size,int tone){
 ImVec4 base=tone==2?(ImVec4){.66f,.32f,.10f,1}:tone==1?(ImVec4){.12f,.40f,.29f,1}:(ImVec4){.16f,.32f,.50f,1};
 igPushStyleColor_Vec4(ImGuiCol_Button,base);igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){base.x+.08f,base.y+.12f,base.z+.12f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){base.x+.04f,base.y+.06f,base.z+.06f,1});igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,5);
 bool clicked=igButton(label,size);igPopStyleVar(1);igPopStyleColor(3);return clicked;
}
static void battle_status(long long updated){
 long long age=updated?(long long)fmax(0,(double)(battle.now-updated)+igGetTime()-battle.received):-1;
 int kind=battle.failed?2:battle.job?1:age<0||age>=600?2:0;
 ImVec4 color=kind==0?(ImVec4){.4f,1,.45f,1}:kind==1?(ImVec4){1,.65f,.25f,1}:(ImVec4){1,.4f,.4f,1};ImU32 ink=igColorConvertFloat4ToU32(color);ImDrawList* draw=igGetWindowDrawList();ImVec2 at;igGetCursorScreenPos(&at);at.x+=7;at.y+=igGetTextLineHeight()*.5f;
 igDummy((ImVec2){18,igGetTextLineHeight()});igSameLine(0,6);igTextColored(color,"%s",battle.failed?"FAILED":kind==1?"REFRESHING":kind==0?"ONLINE":"OFFLINE");
 // Use the label's actual bounds, including the neighboring button's baseline padding.
 ImVec2 text_low,text_high;igGetItemRectMin(&text_low);igGetItemRectMax(&text_high);at.y=(text_low.y+text_high.y)*.5f+1;
 for(int r=11;r>=5;r-=2)ImDrawList_AddCircleFilled(draw,at,(float)r,(ink&0x00ffffff)|((ImU32)(r==5?255:20)<<24),20);
 igSameLine(0,10);
 if(age<0)igTextDisabled("Last update: never");else{char duration[64];battle_duration(age,duration,sizeof(duration));igTextDisabled("Last update: %s ago",duration);}
}
// The server header stays outside the player area in both modes.
static bool battle_live_card(tenv* env,battle_card* card,bool* more){
 bool ranked=!strcmp(card->server,battle.server),toggle=false;
 char label[180];snprintf(label,sizeof(label),"%s  %s",ranked?"\uea1c":"\ue99e",LocalizeLabel(ranked?"TEXT_BATTLE_LIVE":"TEXT_BATTLE_LEADERBOARD"));
 ImVec2 room;igGetContentRegionAvail(&room);float start=igGetCursorPosX(),button=battle_button_width(label);
 if(battle_button(card->server,(ImVec2){0,0},false))ui_server_stats_open(card->server);
 igSameLine(0,18);battle_status(card->updated);
 // Let the header wrap on narrow windows without covering the status.
 if(room.x>700){igSameLine(0,0);igSetCursorPosX(start+room.x-button);}
 toggle=battle_button(label,(ImVec2){button,0},ranked?1:2);igSpacing();
 float row=igGetTextLineHeight()*2+igGetStyle()->ItemSpacing.y+4;
 float height=ranked?fmaxf(250,igGetFrameHeight()+row*card->count+65):fmaxf(300,igGetFrameHeight()+row*card->count+25);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,6);igPushStyleColor_U32(ImGuiCol_ChildBg,0xff2b241c);igPushStyleColor_U32(ImGuiCol_Border,0xff4a3f35);
 if(ui_social_begin_child("##battle_players",(ImVec2){0,height},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar)){
  if(card->count)battle_table(env,"##battle_rows",card->rows,card->count,!ranked);
  else battle_centered_message("TEXT_BATTLE_EMPTY",(ImVec4){1,.68f,.28f,1});
  if(ranked&&card->count<card->total){const char* load="Show More";battle_center(battle_button_width(load));int* limit=battle_expansion(card->server);igBeginDisabled(!limit||*limit>=1000000||battle.job!=NULL);if(battle_button(load,(ImVec2){0,0},true)&&limit){*limit=(*limit+30)>1000000?1000000:*limit+30;*more=true;}igEndDisabled();}
 }
 igEndChild();igPopStyleColor(2);igPopStyleVar(2);igSpacing();igSpacing();return toggle;
}
static void battle_content(tenv* env){
 battle_initial_region();
 if(!battle.date[0]){time_t now=time(NULL);struct tm* utc=gmtime(&now);strftime(battle.date,sizeof(battle.date),"%Y-%m-%d",utc);}
 if(!battle.job&&igGetTime()-battle.asked>15)battle_request();
 if(!battle.loaded&&!battle.job&&!battle.failed)battle_request();battle_poll();
 igTextColored((ImVec4){1,.75f,.4f,1},"%s",LocalizeText("TEXT_BOARD_BATTLE_DOMES"));igSameLine(0,20);igTextDisabled("%s",LocalizeText("TEXT_BATTLE_SCORE_RULE"));
 if(battle_button(ICON_LINK "  Web link",(ImVec2){0,0},false)){ImGuiPlatformIO* platform=igGetPlatformIO_Nil();if(platform->Platform_OpenInShellFn)platform->Platform_OpenInShellFn(igGetCurrentContext(),"https://slither-social.com/battle-domes");}
 bool refresh=false,toggled=false;char selected[80]={0};
 if(battle_filters()){battle.offset=0;refresh=true;}
 if(!battle.loaded)battle_centered_message(battle.failed?"TEXT_BATTLE_FAILED":"TEXT_LOADING",battle.failed?(ImVec4){1,.4f,.35f,1}:(ImVec4){.65f,.7f,.75f,1});
 else if(!battle.card_count)battle_centered_message("TEXT_BATTLE_NO_SERVERS",(ImVec4){.65f,.7f,.75f,1});
 else{
  if(ui_social_begin_child("##battle_servers",(ImVec2){0,0},ImGuiChildFlags_AlwaysUseWindowPadding,0)){
   for(int i=0;i<battle.card_count;i++){battle_card* card=&battle.cards[i];igPushID_Str(card->server);
    if(battle_live_card(env,card,&refresh)){toggled=true;if(strcmp(battle.server,card->server))snprintf(selected,sizeof(selected),"%s",card->server);}
    igPopID();
   }
  }igEndChild();
 }
 // Defer requests until widgets have finished using the current response.
 if(toggled){snprintf(battle.server,sizeof(battle.server),"%s",selected);battle.live=battle.inline_live=true;refresh=true;}
 if(refresh)battle_request();
}

void ui_battle_domes(tenv* env){
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));
 if(ui_social_begin_child("##battle_page_content",(ImVec2){0,0},ImGuiChildFlags_AlwaysUseWindowPadding,0)){battle_content(env);ui_social_board_player_popups(env);}
 igEndChild();igPopStyleVar(1);
}
