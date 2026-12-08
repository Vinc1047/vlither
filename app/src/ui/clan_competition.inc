/*
 * File:   app/src/ui/clan_competition.inc
 * Author: Vinc1047
 * Added:  before 2026-12-07
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - The Clan Member Card window (backend clan_competition.go), included by social_ui.c.
 *  - 2026-12-07: also for claimable clans (clan_comp.clan "c<id>", always public) and for visitors of a Vlither clan
 *    that made its cards public (team->public_cards). The developers' member achievements (backend
 *    member_achievements.go) follow the six built-in medals: index CLAN_COMP_MEDALS and up.
 *  - New keys: CLAN_MEMBER_CARD (members), CLAN_CARDS_VISIT (visitors), CLAN_CLAIMABLE_CARDS (claimable clan page),
 *    each seen once a card or the standings are shown from that way in.
 */
enum {CLAN_COMP_MEDALS=6, CLAN_COMP_CUSTOM=40, CLAN_COMP_ALL=CLAN_COMP_MEDALS+CLAN_COMP_CUSTOM, CLAN_COMP_MATCHES=20, CLAN_COMP_MOMENTS=12, CLAN_COMP_ROWS=256};

typedef struct {
  char key[16], name[96], handle[36];
  social_id account, reserved;
  bool active;
  int64_t joined;
  int role, week, week_best, week_rank, season, season_rank, total, total_rank, best, best_rank, games, average;
  int medals[CLAN_COMP_MEDALS];
  long long extra[CLAN_COMP_CUSTOM]; // the member achievements' values, read for the card's own player only
} clan_comp_player;

// A member achievement made by the developers; metric as the backend's memberAchievementMetrics.
typedef struct { unsigned id; char name[48], desc[136]; int metric; long long param, goals[4]; } clan_comp_custom;

typedef struct { int score, points, medal, tier; int64_t at; bool weekly; } clan_comp_activity;

static struct {
  bool loaded, failed;
  social_id team, viewer;
  char key[16];
  // A claimable clan's key ("c5", empty for a Vlither clan), with its colour, tag and name from the answer's about.
  char clan[16], tag[24], name[96];
  ImVec4 color;
  bool member, claimable;
  int custom_count;
  clan_comp_custom custom[CLAN_COMP_CUSTOM];
  int selected, tab, weekly_count, tracked_count, match_count, moment_count;
  int64_t clan_score;
  int goals[CLAN_COMP_MEDALS][4];
  clan_comp_player player, weekly[CLAN_COMP_ROWS], tracked[CLAN_COMP_ROWS];
  clan_comp_activity matches[CLAN_COMP_MATCHES], moments[CLAN_COMP_MOMENTS];
} clan_comp;

// The Members list's claimable accounts (the clan's unclaimed players), fetched apart from the card, kept a minute.
static struct {
  social_id team, viewer;
  int64_t at;
  int count;
  clan_comp_player rows[CLAN_COMP_ROWS];
} clan_claimables;

static const char* const clan_comp_names[]={
  "TEXT_CLAN_COMP_CHAMPION","TEXT_CLAN_COMP_MASS","TEXT_CLAN_COMP_MACHINE",
  "TEXT_CLAN_COMP_REGULAR","TEXT_CLAN_COMP_ON_FIRE","TEXT_CLAN_COMP_CONSISTENCY"
};
static const char* const clan_comp_desc[]={
  "TEXT_CLAN_COMP_CHAMPION_DESC","TEXT_CLAN_COMP_MASS_DESC","TEXT_CLAN_COMP_MACHINE_DESC",
  "TEXT_CLAN_COMP_REGULAR_DESC","TEXT_CLAN_COMP_ON_FIRE_DESC","TEXT_CLAN_COMP_CONSISTENCY_DESC"
};
static const char* const clan_comp_tiers[]={
  "TEXT_ACHIEVEMENT_TIER_BRONZE","TEXT_ACHIEVEMENT_TIER_SILVER","TEXT_ACHIEVEMENT_TIER_GOLD","TEXT_ACHIEVEMENT_TIER_DIAMOND"
};

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* clan_comp_job;
static unsigned clan_comp_generation, clan_comp_requested;

static long clan_comp_number(struct mg_str json,const char* base,const char* field){
  char key[96];
  snprintf(key,sizeof(key),"%s.%s",base,field);
  return mg_json_get_long(json,key,0);
}

static int64_t clan_comp_time(struct mg_str json,const char* base,const char* field){
  char key[96];
  double value=0;
  snprintf(key,sizeof(key),"%s.%s",base,field);
  mg_json_get_num(json,key,&value);
  return (int64_t)value;
}

static void clan_comp_string(struct mg_str json,const char* base,const char* field,char* out,size_t size){
  char key[96];
  snprintf(key,sizeof(key),"%s.%s",base,field);
  char* value=mg_json_get_str(json,key);
  snprintf(out,size,"%s",value?value:"");
  if(value)mg_free(value);
}

static bool clan_comp_read_player(struct mg_str json,const char* base,clan_comp_player* p){
  clan_comp_string(json,base,"key",p->key,sizeof(p->key));
  if(!p->key[0])return false;
  clan_comp_string(json,base,"name",p->name,sizeof(p->name));
  clan_comp_string(json,base,"handle",p->handle,sizeof(p->handle));
  p->account=(social_id)clan_comp_time(json,base,"account");
  p->reserved=(social_id)clan_comp_time(json,base,"reserved");
  p->joined=clan_comp_time(json,base,"joined");
  p->role=clan_comp_number(json,base,"role");
  char key[96];
  snprintf(key,sizeof(key),"%s.active",base);
  mg_json_get_bool(json,key,&p->active);
  p->week=clan_comp_number(json,base,"week");
  p->week_best=clan_comp_number(json,base,"weekBest");
  p->week_rank=clan_comp_number(json,base,"weekRank");
  p->season=clan_comp_number(json,base,"season");
  p->season_rank=clan_comp_number(json,base,"seasonRank");
  p->total=clan_comp_number(json,base,"total");
  p->total_rank=clan_comp_number(json,base,"totalRank");
  p->best=clan_comp_number(json,base,"best");
  p->best_rank=clan_comp_number(json,base,"bestRank");
  p->games=clan_comp_number(json,base,"games");
  p->average=clan_comp_number(json,base,"average");
  for(int i=0;i<CLAN_COMP_MEDALS;i++){
    snprintf(key,sizeof(key),"%s.medals[%d]",base,i);
    p->medals[i]=mg_json_get_long(json,key,0);
  }
  return true;
}

static int clan_comp_read_list(struct mg_str json,const char* list,clan_comp_player* rows){
  for(int i=0;i<CLAN_COMP_ROWS;i++){
    char base[48];
    snprintf(base,sizeof(base),"$.%s[%d]",list,i);
    if(!clan_comp_read_player(json,base,&rows[i]))return i;
  }
  return CLAN_COMP_ROWS;
}

static int clan_comp_read_activity(struct mg_str json,const char* list,clan_comp_activity* rows,int count){
  for(int i=0;i<count;i++){
    char base[48],kind[12];
    snprintf(base,sizeof(base),"$.%s[%d]",list,i);
    rows[i].at=clan_comp_time(json,base,"at");
    if(!rows[i].at)return i;
    rows[i].score=clan_comp_number(json,base,"score");
    rows[i].points=clan_comp_number(json,base,"points");
    clan_comp_string(json,base,"kind",kind,sizeof(kind));
    rows[i].weekly=!strcmp(kind,"weekly");
    rows[i].medal=!strcmp(kind,"medal")?clan_comp_number(json,base,"medal"):-1;
    rows[i].tier=clan_comp_number(json,base,"tier");
    if(!strcmp(kind,"custom")){
      unsigned id=(unsigned)clan_comp_number(json,base,"achievement");
      rows[i].medal=-2;
      for(int c=0;c<clan_comp.custom_count;c++)if(clan_comp.custom[c].id==id)rows[i].medal=CLAN_COMP_MEDALS+c;
    }
  }
  return count;
}

static void clan_comp_read_custom(struct mg_str json){
  clan_comp.custom_count=0;
  for(int i=0;i<CLAN_COMP_CUSTOM;i++){
    char base[48];snprintf(base,sizeof(base),"$.achievements[%d]",i);
    clan_comp_custom* a=&clan_comp.custom[clan_comp.custom_count];
    a->id=(unsigned)clan_comp_time(json,base,"id");
    if(!a->id)break;
    clan_comp_string(json,base,"name",a->name,sizeof(a->name));
    clan_comp_string(json,base,"desc",a->desc,sizeof(a->desc));
    a->metric=clan_comp_number(json,base,"metric");
    a->param=clan_comp_time(json,base,"param");
    for(int j=0;j<4;j++){char path[64];snprintf(path,sizeof(path),"%s.goals[%d]",base,j);double v=0;mg_json_get_num(json,path,&v);a->goals[j]=(long long)v;}
    clan_comp.custom_count++;
  }
}

static void clan_comp_poll(void){
  social_https_job* job=clan_comp_job;
  if(job&&InterlockedCompareExchange(&job->done,0,0)){
    clan_comp_job=NULL;
    if(clan_comp_requested==clan_comp_generation){
      clan_comp.loaded=true;
      clan_comp.failed=job->status!=200;
      if(!clan_comp.failed){
        struct mg_str json=mg_str_n(job->response?job->response:"",job->length);
        clan_comp_read_custom(json);
        clan_comp.failed=clan_comp.key[0]&&!clan_comp_read_player(json,"$.player",&clan_comp.player);
        for(int i=0;i<clan_comp.custom_count&&clan_comp.key[0];i++){
          char path[48];snprintf(path,sizeof(path),"$.player.extra[%d]",i);double v=0;mg_json_get_num(json,path,&v);clan_comp.player.extra[i]=(long long)v;
        }
        clan_comp.clan_score=clan_comp_time(json,"$","clanScore");
        clan_comp_string(json,"$.about","tag",clan_comp.tag,sizeof(clan_comp.tag));
        clan_comp_string(json,"$.about","name",clan_comp.name,sizeof(clan_comp.name));
        // an older backend has no about: only members got this far then
        clan_comp.member=true;mg_json_get_bool(json,"$.about.member",&clan_comp.member);
        mg_json_get_bool(json,"$.about.claimable",&clan_comp.claimable);
        if(!clan_comp.key[0]){
          clan_comp.weekly_count=clan_comp_read_list(json,"weekly",clan_comp.weekly);
          clan_comp.tracked_count=clan_comp_read_list(json,"tracked",clan_comp.tracked);
        }else{
          clan_comp.match_count=clan_comp_read_activity(json,"matches",clan_comp.matches,CLAN_COMP_MATCHES);
          clan_comp.moment_count=clan_comp_read_activity(json,"moments",clan_comp.moments,CLAN_COMP_MOMENTS);
          for(int medal=0;medal<CLAN_COMP_MEDALS;medal++)for(int i=0;i<4;i++){
            char path[56];
            snprintf(path,sizeof(path),"$.goals[%d][%d]",medal,i);
            clan_comp.goals[medal][i]=mg_json_get_long(json,path,0);
          }
        }
      }
    }
    social_https_release(job);
  }
  if(!clan_comp_open||clan_comp.loaded||clan_comp_job)return;
  char path[128],url[512];
  if(clan_comp.clan[0])snprintf(path,sizeof(path),"/v1/clan-competition?clan=%s&player=%s&custom=1",clan_comp.clan,clan_comp.key);
  else snprintf(path,sizeof(path),"/v1/clan-competition?team=%u&player=%s&custom=1",clan_comp.team,clan_comp.key);
  clan_comp_requested=clan_comp_generation;
  if(social_remote_address(&service,path,url,sizeof(url)))clan_comp_job=social_https_begin(url,service.session.token,NULL);
  if(!clan_comp_job)clan_comp.loaded=clan_comp.failed=true;
}

static social_https_job* clan_claimables_job;
static social_id clan_claimables_job_team;

static void clan_claimables_poll(social_id team){
  social_https_job* job=clan_claimables_job;
  if(job&&InterlockedCompareExchange(&job->done,0,0)){
    clan_claimables_job=NULL;
    // an older backend sends no claimable list: nothing shown then
    if(job->status==200&&clan_claimables_job_team==clan_claimables.team&&clan_claimables.viewer==service.session.user_id){
      struct mg_str json=mg_str_n(job->response?job->response:"",job->length);
      clan_claimables.count=clan_comp_read_list(json,"claimable",clan_claimables.rows);
    }
    social_https_release(job);
  }
  if(clan_claimables.team!=team||clan_claimables.viewer!=service.session.user_id){
    memset(&clan_claimables,0,sizeof(clan_claimables));
    clan_claimables.team=team;
    clan_claimables.viewer=service.session.user_id;
  }
  int64_t now=(int64_t)time(NULL);
  if(clan_claimables_job||now-clan_claimables.at<60)return;
  clan_claimables.at=now;
  char path[96],url[512];
  snprintf(path,sizeof(path),"/v1/clan-competition?team=%u",team);
  clan_claimables_job_team=team;
  if(social_remote_address(&service,path,url,sizeof(url)))clan_claimables_job=social_https_begin(url,service.session.token,NULL);
}
#else
static void clan_comp_poll(void){clan_comp.loaded=clan_comp.failed=true;}
static void clan_claimables_poll(social_id team){(void)team;}
#endif

// clan: a claimable clan's key ("c5") with its colour, NULL for the Vlither clan team.
static void clan_comp_open_in(social_id team,const char* clan,ImVec4 color,const char* key){
  char player[16],claimable[16];
  snprintf(player,sizeof(player),"%s",key?key:"");
  snprintf(claimable,sizeof(claimable),"%s",clan?clan:"");
  memset(&clan_comp,0,sizeof(clan_comp));
  snprintf(clan_comp.key,sizeof(clan_comp.key),"%s",player);
  snprintf(clan_comp.clan,sizeof(clan_comp.clan),"%s",claimable);
  clan_comp.color=color;
  clan_comp.team=team;
  clan_comp.viewer=service.session.user_id;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  clan_comp_generation++;
#endif
  raise_window(&clan_comp_open);
  // in front of the window it was opened from (ui_social_front_after_clips), and kept there over the leaderboard
  clan_comp_front_until=igGetFrameCount()+2;
  clan_comp_keep_front=social_env&&social_env->usr->gdata.curr_screen==COMMUNITY_BOARDS;
}
static void clan_comp_open_player(social_id team,const char* key){clan_comp_open_in(team,NULL,(ImVec4){0},key);}
// Back to the standings of the clan already open (Vlither or claimable).
static void clan_comp_reopen(const char* key){
  if(clan_comp.clan[0]){char clan[16];snprintf(clan,sizeof(clan),"%s",clan_comp.clan);clan_comp_open_in(0,clan,clan_comp.color,key);}
  else clan_comp_open_player(clan_comp.team,key);
}


// ---- Drawing ------------------------------------------------------------------------------------------------
// The card follows the clan page's look (clan_fullscreen.inc tiles): rounded tiles in the card colour with a
// faint outline in the clan's colour, a bold value over a muted name, thin progress bars, and the achievement
// medals and tier colours of achievement_ui.inc. Text uses the theme's own colours so light themes still read.

static ImFont* clan_comp_bold(void){
  return social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
}
static ImVec2 clan_comp_size(const char* text,float scale,bool bold){
  ImVec2 size;ImFont* font=bold?clan_comp_bold():NULL;if(!font)font=igGetFont();
  ImFont_CalcTextSizeA(&size,font,igGetFontSize()*scale,FLT_MAX,0,text,NULL,NULL);
  return size;
}
static void clan_comp_text(ImDrawList* draw,ImVec2 at,float scale,bool bold,ImU32 color,const char* text){
  ImFont* font=bold?clan_comp_bold():NULL;if(!font)font=igGetFont();
  ImDrawList_AddText_FontPtr(draw,font,igGetFontSize()*scale,(ImVec2){roundf(at.x),roundf(at.y)},color,text,NULL,0,NULL);
}
static ImU32 clan_comp_ink(void){return igGetColorU32_Col(ImGuiCol_Text,1);}
static ImU32 clan_comp_muted(void){return igGetColorU32_Col(ImGuiCol_TextDisabled,1);}
static ImU32 clan_comp_alpha(ImVec4 color,float alpha){color.w=alpha;return igColorConvertFloat4ToU32(color);}
// 1398702 -> 1,398,702
static void clan_comp_format(long long value,char* out,size_t size){
  char digits[32];snprintf(digits,sizeof(digits),"%lld",value<0?-value:value);
  size_t n=strlen(digits),o=0;if(!size)return;
  if(value<0&&o+1<size)out[o++]='-';
  for(size_t i=0;i<n&&o+1<size;i++){if(i&&(n-i)%3==0&&o+2<size)out[o++]=',';out[o++]=digits[i];}
  out[o]=0;
}
// The claimable page's inline list draws rows with its own clan's colour while the window may show another clan.
static const ImVec4* clan_comp_accent_for;
static ImVec4 clan_comp_accent(void){
  if(clan_comp_accent_for)return *clan_comp_accent_for;
  if(clan_comp.clan[0])return clan_comp.color;
  return clan_tag_color(social_get_team(social_service_get(&service),clan_comp.team));
}
// A tile's background: the card colour, a little lighter while hovered or chosen.
static ImU32 clan_comp_tile_bg(bool lit){
  ImVec4 base=igGetStyle()->Colors[ImGuiCol_ChildBg];
  if(base.w<.15f)base=(ImVec4){.15f,.18f,.21f,.92f};
  if(lit){ImVec4 to=igGetStyle()->Colors[ImGuiCol_Text];base.x+=(to.x-base.x)*.07f;base.y+=(to.y-base.y)*.07f;base.z+=(to.z-base.z)*.07f;base.w=fmaxf(base.w,.92f);}
  return igColorConvertFloat4ToU32(base);
}
static void clan_comp_tile_frame(ImVec2 at,ImVec2 end,ImVec4 accent,bool lit,bool selected){
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,end,clan_comp_tile_bg(lit||selected),9,0);
  ImDrawList_AddRect(draw,at,end,clan_comp_alpha(selected?social_theme.highlight:accent,selected?.95f:lit?.55f:.28f),9,0,selected?2:1.2f);
}
// A thin rounded bar; fill 0..1.
static void clan_comp_bar(ImVec2 at,float width,float height,float fill,ImVec4 color){
  ImDrawList* draw=igGetWindowDrawList();fill=fminf(1,fmaxf(0,fill));
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+width,at.y+height},clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_TextDisabled],.22f),height*.5f,0);
  if(fill>0)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+fmaxf(height,width*fill),at.y+height},igColorConvertFloat4ToU32(color),height*.5f,0);
}
static void clan_comp_glyph(ImDrawList* draw,ImVec2 at,float scale,ImU32 color,ImWchar icon){
  char glyph[5]="";emoji_utf8(icon,glyph);clan_comp_text(draw,at,scale,false,color,glyph);
}
// A small rounded label in a colour, placed like a widget.
static void clan_comp_pill(const char* text,ImVec4 color){
  ImVec2 size=clan_comp_size(text,.86f,false),at;igGetCursorScreenPos(&at);
  float h=igGetTextLineHeight()+4,w=size.x+16;igDummy((ImVec2){w,h});
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+w,at.y+h},clan_comp_alpha(color,.16f),h*.5f,0);
  ImDrawList_AddRect(draw,at,(ImVec2){at.x+w,at.y+h},clan_comp_alpha(color,.55f),h*.5f,0,1);
  clan_comp_text(draw,(ImVec2){at.x+8,at.y+(h-size.y)*.5f},.86f,false,igColorConvertFloat4ToU32(color),text);
}
static ImVec4 clan_comp_rank_color(int rank){
  return rank==1?achievement_tier_color(2):rank==2?achievement_tier_color(1):rank==3?achievement_tier_color(0):social_theme.highlight;
}
// The round place badge of a standings row: gold, silver and bronze for the first three.
static void clan_comp_rank_badge(ImDrawList* draw,ImVec2 center,float radius,int rank){
  char text[16];if(rank>0)snprintf(text,sizeof(text),"%d",rank);else snprintf(text,sizeof(text),"-");
  bool podium=rank>=1&&rank<=3;ImVec4 color=clan_comp_rank_color(rank);
  if(podium){ImDrawList_AddCircleFilled(draw,center,radius,igColorConvertFloat4ToU32(color),32);ImDrawList_AddCircle(draw,center,radius,0x50ffffff,32,1.5f);}
  else{ImDrawList_AddCircleFilled(draw,center,radius,clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_TextDisabled],.16f),32);}
  float scale=rank>=100?.75f:.9f;ImVec2 size=clan_comp_size(text,scale,true);
  clan_comp_text(draw,(ImVec2){center.x-size.x*.5f,center.y-size.y*.5f},scale,true,podium?0xff16120e:clan_comp_ink(),text);
}
// A player's picture, or a disc with the first letter for a name without an account.
static void clan_comp_avatar(const social_snapshot* d,const clan_comp_player* p,ImVec2 center,float radius){
  const social_profile* profile=p->account?social_get_profile(d,p->account):NULL;
  if(profile){draw_avatar(d,profile,center,radius);return;}
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddCircleFilled(draw,center,radius,clan_comp_alpha(clan_comp_accent(),.35f),32);
  char letter[2]={(char)toupper((unsigned char)(p->name[0]?p->name[0]:'?')),0};
  float scale=radius/igGetFontSize()*1.05f;ImVec2 size=clan_comp_size(letter,scale,true);
  clan_comp_text(draw,(ImVec2){center.x-size.x*.5f,center.y-size.y*.5f},scale,true,clan_comp_ink(),letter);
}

// One standings row: place, picture, name and a detail line, the value on the right. Returns true when clicked.
static bool clan_comp_row(const social_snapshot* d,const clan_comp_player* p,int rank,int value,const char* value_label,const char* detail){
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float font=igGetFontSize(),h=fmaxf(54,font*2+22);ImVec2 end={at.x+room.x,at.y+h};
  igPushID_Str(p->key);bool clicked=igInvisibleButton("##row",(ImVec2){room.x,h},0);bool hovered=igIsItemHovered(0);igPopID();
  ImDrawList* draw=igGetWindowDrawList();bool self=p->account&&p->account==d->self_id;
  clan_comp_tile_frame(at,end,clan_comp_accent(),hovered,self);
  if(rank>=1&&rank<=3)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+1,at.y+8},(ImVec2){at.x+4,end.y-8},igColorConvertFloat4ToU32(clan_comp_rank_color(rank)),2,0);
  float mid=at.y+h*.5f,x=at.x+14;
  if(rank>=0){clan_comp_rank_badge(draw,(ImVec2){x+14,mid},14,rank);x+=40;}
  clan_comp_avatar(d,p,(ImVec2){x+18,mid},18);x+=48;
  char number[32];clan_comp_format(value,number,sizeof(number));
  ImVec2 vsize=clan_comp_size(number,1.2f,true),lsize=clan_comp_size(value_label,.8f,false);float vw=fmaxf(vsize.x,lsize.x);
  float right=end.x-16;
  clan_comp_text(draw,(ImVec2){right-vsize.x,mid-vsize.y+2},1.2f,true,rank>=1&&rank<=3?igColorConvertFloat4ToU32(clan_comp_rank_color(rank)):clan_comp_ink(),number);
  clan_comp_text(draw,(ImVec2){right-lsize.x,mid+3},.8f,false,clan_comp_muted(),value_label);
  ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){right-vw-12,end.y},true);
  clan_comp_text(draw,(ImVec2){x,mid-font-1},1,true,clan_comp_ink(),p->name);
  if(detail&&detail[0])clan_comp_text(draw,(ImVec2){x,mid+3},.86f,false,clan_comp_muted(),detail);
  ImDrawList_PopClipRect(draw);
  if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
  return clicked;
}

static void clan_comp_draw_rows(const social_snapshot* d,const clan_comp_player* rows,int count,bool weekly){
  igPushID_Str(weekly?"weekly_standings":"tracked_players");
  for(int i=0;i<count;i++){
    const clan_comp_player* p=&rows[i];
    char detail[128],best[32];
    if(weekly){clan_comp_format(p->week_best,best,sizeof(best));snprintf(detail,sizeof(detail),"%s  %s",LocalizeText("TEXT_CLAN_COMP_BEST"),best);}
    else if(!p->account)snprintf(detail,sizeof(detail),"%s",LocalizeText("TEXT_CLAN_COMP_CLAIMABLE"));
    else snprintf(detail,sizeof(detail),"%s",p->role>=0?role_label((social_role)p->role):"");
    if(clan_comp_row(d,p,weekly?p->week_rank:p->total_rank,weekly?p->week:p->total,
        LocalizeText(weekly?"TEXT_CLAN_PERIOD_WEEK":"TEXT_CLAN_COMP_OVERALL"),detail)){
      clan_comp_reopen(p->key);
      break;
    }
  }
  igPopID();
}

// The line over both views: back to the standings (on a player's card), the clan, and its all-time score.
static bool clan_comp_top_bar(const social_snapshot* d){
  bool back=false;const social_team* team=clan_comp.clan[0]?NULL:social_get_team(d,clan_comp.team);ImVec4 accent=clan_comp_accent();
  if(clan_comp.key[0]){
    char label[128];snprintf(label,sizeof(label),"  %s###clan_comp_back",LocalizeText("TEXT_CLAN_COMP_WEEKLY"));
    back=igButton(label,(ImVec2){0,0});igSameLine(0,14);
  }
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float line=igGetFrameHeight();igDummy((ImVec2){room.x,line});
  ImDrawList* draw=igGetWindowDrawList();
  char score[32],tag[48]="";clan_comp_format(clan_comp.clan_score,score,sizeof(score));
  const char* caption=LocalizeText("TEXT_CLAN_COMP_CLAN_SCORE");
  ImVec2 ssize=clan_comp_size(score,1.15f,true),csize=clan_comp_size(caption,.85f,false);
  float right=at.x+room.x;
  clan_comp_text(draw,(ImVec2){right-ssize.x,at.y+(line-ssize.y)*.5f},1.15f,true,igColorConvertFloat4ToU32(accent),score);
  clan_comp_text(draw,(ImVec2){right-ssize.x-csize.x-10,at.y+(line-csize.y)*.5f},.85f,false,clan_comp_muted(),caption);
  // a claimable clan is not in the snapshot: its tag and name came with the answer
  const char* tag_text=team?team->tag:clan_comp.tag;const char* name_text=team?team->name:clan_comp.name;
  if(team||clan_comp.tag[0]){
    float limit=right-ssize.x-csize.x-24;
    snprintf(tag,sizeof(tag),"[%s]",tag_text[0]?tag_text:"?");
    ImVec2 tsize=clan_comp_size(tag,1.05f,true);
    ImDrawList_PushClipRect(draw,at,(ImVec2){fmaxf(at.x,limit),at.y+line},true);
    clan_comp_text(draw,(ImVec2){at.x,at.y+(line-tsize.y)*.5f},1.05f,true,igColorConvertFloat4ToU32(accent),tag);
    clan_comp_text(draw,(ImVec2){at.x+tsize.x+8,at.y+(line-igGetFontSize())*.5f},1,false,clan_comp_ink(),name_text);
    ImDrawList_PopClipRect(draw);
  }
  igSpacing();
  return back;
}

// The player's head: picture, name and @handle (open the profile), role and status, and the season place.
static void clan_comp_hero(const social_snapshot* d,const clan_comp_player* p){
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float font=igGetFontSize(),h=fmaxf(104,font*4.4f+40),radius=fminf(34,h*.5f-14);ImVec2 end={at.x+room.x,at.y+h};
  ImDrawList* draw=igGetWindowDrawList();ImVec4 accent=clan_comp_accent();
  ImDrawList_AddRectFilled(draw,at,end,clan_comp_tile_bg(false),11,0);
  ImDrawList_AddRectFilledMultiColor(draw,at,(ImVec2){at.x+room.x*.55f,end.y},clan_comp_alpha(accent,.20f),clan_comp_alpha(accent,0),clan_comp_alpha(accent,0),clan_comp_alpha(accent,.20f));
  ImDrawList_AddRect(draw,at,end,clan_comp_alpha(accent,.45f),11,0,1.5f);
  ImVec2 center={at.x+20+radius,at.y+h*.5f};
  ImDrawList_AddCircle(draw,center,radius+3,clan_comp_alpha(accent,.7f),48,2);
  clan_comp_avatar(d,p,center,radius);
  // The season place on the right.
  const char* caption=LocalizeText("TEXT_CLAN_COMP_SEASON_RANK");char place[32];
  if(p->season_rank)snprintf(place,sizeof(place),"#%d",p->season_rank);else snprintf(place,sizeof(place),"%s",LocalizeText("TEXT_CLAN_COMP_UNRANKED"));
  float place_scale=p->season_rank?1.9f:1.1f;
  ImVec2 csize=clan_comp_size(caption,.85f,false),psize=clan_comp_size(place,place_scale,true);
  float block=fmaxf(csize.x,psize.x),right=end.x-20,top=at.y+(h-csize.y-psize.y-2)*.5f;
  clan_comp_text(draw,(ImVec2){right-csize.x,top},.85f,false,clan_comp_muted(),caption);
  clan_comp_text(draw,(ImVec2){right-psize.x,top+csize.y+2},place_scale,true,p->season_rank?igColorConvertFloat4ToU32(clan_comp_rank_color(p->season_rank)):clan_comp_muted(),place);
  // Name and handle.
  float x=center.x+radius+18,limit=right-block-16,y=at.y+14;
  char handle[48]="";if(p->account&&p->handle[0])snprintf(handle,sizeof(handle),"@%s",p->handle);
  ImVec2 nsize=clan_comp_size(p->name,1.35f,true),hsize=clan_comp_size(handle,.92f,false);
  if(p->account){
    igSetCursorScreenPos((ImVec2){x,y});
    if(igInvisibleButton("##competition_profile",(ImVec2){fmaxf(1,fminf(limit-x,fmaxf(nsize.x,hsize.x))),nsize.y+hsize.y+2},0)){
      if(social_get_profile(d,p->account))open_profile(p->account);
      else{char url[96];snprintf(url,sizeof(url),"https://slither-social.com/player/%u",p->account);open_external_link(url);}
    }
    if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);ImDrawList_AddLine(draw,(ImVec2){x,y+nsize.y},(ImVec2){fminf(limit,x+nsize.x),y+nsize.y},clan_comp_ink(),1);}
  }
  ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){fmaxf(x,limit),end.y},true);
  clan_comp_text(draw,(ImVec2){x,y},1.35f,true,clan_comp_ink(),p->name);
  if(handle[0])clan_comp_text(draw,(ImVec2){x,y+nsize.y+2},.92f,false,clan_comp_muted(),handle);
  ImDrawList_PopClipRect(draw);
  // Role, status and joining date as small labels.
  igSetCursorScreenPos((ImVec2){x,y+nsize.y+(handle[0]?hsize.y:0)+10});
  igBeginGroup();
  bool first=true;
  if(p->role>=0){ImVec4 color=p->role==SOCIAL_CREATOR?achievement_tier_color(2):p->role==SOCIAL_ADMIN?(ImVec4){.45f,.75f,1,1}:igGetStyle()->Colors[ImGuiCol_TextDisabled];clan_comp_pill(role_label((social_role)p->role),color);first=false;}
  if(p->active){if(!first)igSameLine(0,6);clan_comp_pill(LocalizeText("TEXT_CLAN_COMP_ACTIVE"),(ImVec4){.45f,.9f,.55f,1});first=false;}
  if(!p->account){if(!first)igSameLine(0,6);clan_comp_pill(LocalizeText("TEXT_CLAN_COMP_CLAIMABLE"),(ImVec4){1,.65f,.25f,1});first=false;}
  if(p->joined){
    char date[48],joined[96];date_text((time_t)p->joined,date,sizeof(date));snprintf(joined,sizeof(joined),"%s  %s",LocalizeText("TEXT_CLAN_COMP_JOINED"),date);
    ImVec2 now;igGetCursorScreenPos(&now);ImVec2 jsize=clan_comp_size(joined,.86f,false);
    if(!first){igSameLine(0,10);igGetCursorScreenPos(&now);if(now.x+jsize.x>limit){igNewLine();igGetCursorScreenPos(&now);}}
    igDummy((ImVec2){jsize.x,igGetTextLineHeight()+4});
    clan_comp_text(draw,(ImVec2){now.x,now.y+(igGetTextLineHeight()+4-jsize.y)*.5f},.86f,false,clan_comp_muted(),joined);
  }
  igEndGroup();
  igSetCursorScreenPos((ImVec2){at.x,end.y+10});igDummy((ImVec2){0,0});
}

// A figure tile: an icon, a name, a big value and, under it, a place (rank>0), "Unranked" (rank 0) or nothing
// (rank<0); progress>=0 draws a bar along the bottom instead.
static void clan_comp_stat_tile(ImVec2 at,ImVec2 size,ImWchar icon,const char* name,const char* value,int rank,float progress,ImVec4 accent){
  ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+size.x,at.y+size.y};
  igSetCursorScreenPos(at);igDummy(size);bool hovered=igIsItemHovered(0);
  clan_comp_tile_frame(at,end,accent,hovered,false);
  float pad=12,font=igGetFontSize();
  if(icon)clan_comp_glyph(draw,(ImVec2){end.x-pad-font,at.y+pad},1,clan_comp_alpha(accent,.85f),icon);
  ImDrawList_PushClipRect(draw,at,(ImVec2){end.x-pad-(icon?font+4:0),end.y},true);
  clan_comp_text(draw,(ImVec2){at.x+pad,at.y+pad},.86f,false,clan_comp_muted(),name);
  ImDrawList_PopClipRect(draw);
  ImDrawList_PushClipRect(draw,at,(ImVec2){end.x-4,end.y},true);
  clan_comp_text(draw,(ImVec2){at.x+pad,at.y+pad+font+2},1.45f,true,clan_comp_ink(),value);
  if(progress>=0)clan_comp_bar((ImVec2){at.x+pad,end.y-pad-4},size.x-pad*2,4,progress,accent);
  else if(rank>0){char place[24];snprintf(place,sizeof(place),"#%d",rank);clan_comp_text(draw,(ImVec2){at.x+pad,end.y-pad-font},1,true,igColorConvertFloat4ToU32(clan_comp_rank_color(rank)),place);}
  else if(rank==0)clan_comp_text(draw,(ImVec2){at.x+pad,end.y-pad-font},.9f,false,clan_comp_muted(),LocalizeText("TEXT_CLAN_COMP_UNRANKED"));
  ImDrawList_PopClipRect(draw);
}
// Lays count tiles out in rows of up to columns; the caller fills each from its index.
typedef struct{ImVec2 origin;float width,height,gap;int columns,count;} clan_comp_grid;
static clan_comp_grid clan_comp_grid_begin(int count,int columns,float height){
  clan_comp_grid g;igGetCursorScreenPos(&g.origin);ImVec2 room;igGetContentRegionAvail(&room);
  g.gap=10;g.columns=columns<1?1:columns;g.count=count;g.height=height;g.width=(room.x-g.gap*(g.columns-1))/g.columns;
  return g;
}
static ImVec2 clan_comp_grid_cell(const clan_comp_grid* g,int i){
  return (ImVec2){g->origin.x+(i%g->columns)*(g->width+g->gap),g->origin.y+(i/g->columns)*(g->height+g->gap)};
}
static void clan_comp_grid_end(const clan_comp_grid* g){
  int rows=(g->count+g->columns-1)/g->columns;
  igSetCursorScreenPos((ImVec2){g->origin.x,g->origin.y+rows*(g->height+g->gap)});igDummy((ImVec2){0,0});
}
static int clan_comp_columns(int wide,int narrow,float em){
  ImVec2 room;igGetContentRegionAvail(&room);return room.x>igGetFontSize()*em?wide:narrow;
}

// The recent match scores as bars, the best one gold, with the average as a dashed line.
static void clan_comp_score_chart(const clan_comp_player* p){
  int n=clan_comp.match_count;if(!n)return;
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float h=118,top=at.y+16,bottom=at.y+h-4;igDummy((ImVec2){room.x,h});bool area=igIsItemHovered(0);
  ImDrawList* draw=igGetWindowDrawList();ImVec4 accent=clan_comp_accent();
  int peak=p->best;for(int i=0;i<n;i++)if(clan_comp.matches[i].score>peak)peak=clan_comp.matches[i].score;if(peak<1)peak=1;
  float gap=5,bw=fminf(34,(room.x-gap*(n-1))/n),x0=at.x+(room.x-(bw*n+gap*(n-1)))*.5f;
  ImVec2 mouse;igGetMousePos(&mouse);
  ImDrawList_AddLine(draw,(ImVec2){at.x,bottom},(ImVec2){at.x+room.x,bottom},clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_TextDisabled],.35f),1);
  for(int i=0;i<n;i++){
    const clan_comp_activity* m=&clan_comp.matches[i];
    float x=x0+i*(bw+gap),bh=fmaxf(3,(bottom-top)*m->score/(float)peak);
    bool best=m->score>=p->best&&p->best>0,hover=area&&mouse.x>=x-gap*.5f&&mouse.x<x+bw+gap*.5f;
    ImVec4 color=best?achievement_tier_color(2):accent;
    ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){x,bottom-bh},(ImVec2){x+bw,bottom},
      clan_comp_alpha(color,hover?1:.9f),clan_comp_alpha(color,hover?1:.9f),clan_comp_alpha(color,hover?.7f:.35f),clan_comp_alpha(color,hover?.7f:.35f));
    if(hover){
      char score[32],date[48];clan_comp_format(m->score,score,sizeof(score));date_text((time_t)m->at,date,sizeof(date));
      igSetTooltip("%s\n%s  +%d",score,date,m->points);
    }
  }
  if(p->average>0){
    float y=bottom-(bottom-top)*p->average/(float)peak;ImU32 ink=clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_Text],.6f);
    for(float x=at.x;x<at.x+room.x;x+=10)ImDrawList_AddLine(draw,(ImVec2){x,y},(ImVec2){fminf(x+5,at.x+room.x),y},ink,1);
    char avg[32],label[96];clan_comp_format(p->average,avg,sizeof(avg));snprintf(label,sizeof(label),"%s  %s",LocalizeText("TEXT_CLAN_COMP_AVERAGE"),avg);
    ImVec2 size=clan_comp_size(label,.8f,false);float ly=fmaxf(at.y,y-size.y-2);
    ImDrawList_AddRectFilled(draw,(ImVec2){at.x+room.x-size.x-8,ly-1},(ImVec2){at.x+room.x,ly+size.y+1},clan_comp_tile_bg(false),4,0);
    clan_comp_text(draw,(ImVec2){at.x+room.x-size.x-4,ly},.8f,false,clan_comp_ink(),label);
  }
}

static void clan_comp_overview(const clan_comp_player* p){
  static const char* const labels[]={"TEXT_CLAN_PERIOD_WEEK","TEXT_CLAN_COMP_SEASON","TEXT_CLAN_COMP_OVERALL","TEXT_CLAN_COMP_BEST"};
  static const ImWchar icons[]={0xe953,0xe99e,0xe952,0xe9d9};
  int ranks[]={p->week_rank,p->season_rank,p->total_rank,p->best_rank};
  int values[]={p->week,p->season,p->total,p->best};
  ImVec4 accent=clan_comp_accent();float font=igGetFontSize();
  clan_comp_grid g=clan_comp_grid_begin(4,clan_comp_columns(4,2,34),font*3.4f+26);
  for(int i=0;i<4;i++){
    char value[32];clan_comp_format(values[i],value,sizeof(value));
    clan_comp_stat_tile(clan_comp_grid_cell(&g,i),(ImVec2){g.width,g.height},icons[i],LocalizeText(i==2&&p->joined?"TEXT_CLAN_COMP_SINCE":labels[i]),value,ranks[i],-1,accent);
  }
  clan_comp_grid_end(&g);
  if(!p->games){
    igDummy((ImVec2){0,14});
    centered_heading(LocalizeText("TEXT_CLAN_COMP_NO_MATCHES"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);
    return;
  }
  igSpacing();
  if(clan_comp.match_count){
    profile_card_begin("##competition_recent");
    igSeparatorText(LocalizeText("TEXT_CLAN_COMP_RECENT_SCORES"));
    clan_comp_score_chart(p);
    profile_card_end();
  }
  igSeparatorText(LocalizeText("TEXT_CLAN_COMP_MEMBERSHIP"));
  static const char* const names[]={"TEXT_CLAN_COMP_REGULAR_DESC","TEXT_CLAN_COMP_AVERAGE","TEXT_CLAN_COMP_HUNDRED"};
  static const ImWchar marks[]={0xe952,0xe99e,0xe9d9};
  int figures[]={p->games,p->average,p->medals[2]};
  g=clan_comp_grid_begin(3,clan_comp_columns(3,1,26),font*2.6f+24);
  for(int i=0;i<3;i++){
    char value[32];clan_comp_format(figures[i],value,sizeof(value));
    clan_comp_stat_tile(clan_comp_grid_cell(&g,i),(ImVec2){g.width,g.height},marks[i],LocalizeText(names[i]),value,-1,-1,accent);
  }
  clan_comp_grid_end(&g);
}

// A small check mark, for a tier already reached.
static void clan_comp_check(ImDrawList* draw,ImVec2 center,float size,ImU32 color){
  ImVec2 points[3]={{center.x-size*.45f,center.y},{center.x-size*.1f,center.y+size*.35f},{center.x+size*.5f,center.y-size*.35f}};
  ImDrawList_AddPolyline(draw,points,3,color,0,size*.22f);
}

// Medal i: the six built-in ones, then the developers' member achievements.
static int clan_comp_medal_count(void){return CLAN_COMP_MEDALS+clan_comp.custom_count;}
static const char* clan_comp_medal_name(int i){return i<CLAN_COMP_MEDALS?LocalizeText(clan_comp_names[i]):clan_comp.custom[i-CLAN_COMP_MEDALS].name;}
static long long clan_comp_medal_value(const clan_comp_player* p,int i){return i<CLAN_COMP_MEDALS?p->medals[i]:p->extra[i-CLAN_COMP_MEDALS];}
static long long clan_comp_medal_goal(int i,int tier){return i<CLAN_COMP_MEDALS?clan_comp.goals[i][tier]:clan_comp.custom[i-CLAN_COMP_MEDALS].goals[tier];}
static void clan_comp_medal_desc(int i,char* out,size_t size){
  if(i<CLAN_COMP_MEDALS){snprintf(out,size,"%s",LocalizeText(clan_comp_desc[i]));return;}
  const clan_comp_custom* a=&clan_comp.custom[i-CLAN_COMP_MEDALS];
  if(a->desc[0]){snprintf(out,size,"%s",a->desc);return;}
  // what it counts, from the metric: "%s" is the N of the two with one
  static const char* const hints[]={"TEXT_CLAN_CARD_METRIC_GAMES","TEXT_CLAN_CARD_METRIC_POINTS","TEXT_CLAN_CARD_METRIC_SCORE","TEXT_CLAN_CARD_METRIC_BEST",
    "TEXT_CLAN_CARD_METRIC_OVER","TEXT_CLAN_CARD_METRIC_WINS","TEXT_CLAN_CARD_METRIC_WEEK_MOST","TEXT_CLAN_CARD_METRIC_WEEKS"};
  char n[32];clan_comp_format(a->param,n,sizeof(n));
  snprintf(out,size,LocalizeText(hints[a->metric>=0&&a->metric<8?a->metric:0]),n);
}
static ImWchar clan_comp_medal_icon(int i){return i<CLAN_COMP_MEDALS?0xe9d9:0xe99e;}

static void clan_comp_achievements(const clan_comp_player* p){
  int total=clan_comp_medal_count(),earned[CLAN_COMP_ALL]={0},medals=0,tiers=0;
  for(int i=0;i<total;i++){
    while(earned[i]<4&&clan_comp_medal_goal(i,earned[i])>0&&clan_comp_medal_value(p,i)>=clan_comp_medal_goal(i,earned[i]))earned[i]++;
    if(earned[i])medals++;
    tiers+=earned[i];
  }
  if(clan_comp.selected>=total)clan_comp.selected=0;
  float font=igGetFontSize();
  // Summary: medals and tiers, each with its bar.
  {
    clan_comp_grid g=clan_comp_grid_begin(2,2,font*2.6f+30);
    char value[32];
    snprintf(value,sizeof(value),"%d / %d",medals,total);
    clan_comp_stat_tile(clan_comp_grid_cell(&g,0),(ImVec2){g.width,g.height},0xe9d9,LocalizeText("TEXT_CLAN_COMP_MEDALS"),value,-1,medals/(float)total,achievement_tier_color(2));
    snprintf(value,sizeof(value),"%d / %d",tiers,total*4);
    clan_comp_stat_tile(clan_comp_grid_cell(&g,1),(ImVec2){g.width,g.height},0xe99e,LocalizeText("TEXT_CLAN_COMP_TIERS"),value,-1,tiers/(float)(total*4),achievement_tier_color(3));
    clan_comp_grid_end(&g);
  }
  // Almost There: the three medals closest to their next tier.
  int close[3]={-1,-1,-1};
  for(int slot=0;slot<3;slot++){
    float best_ratio=0;
    for(int i=0;i<total;i++){
      long long value=clan_comp_medal_value(p,i);
      if(earned[i]==4||!value||i==close[0]||i==close[1])continue;
      long long goal=clan_comp_medal_goal(i,earned[i]);
      if(goal&&(float)value/goal>best_ratio){close[slot]=i;best_ratio=(float)value/goal;}
    }
  }
  if(close[0]>=0){
    profile_card_begin("##competition_almost");
    igSeparatorText(LocalizeText("TEXT_CLAN_COMP_ALMOST"));
    for(int slot=0;slot<3&&close[slot]>=0;slot++){
      int i=close[slot];long long goal=clan_comp_medal_goal(i,earned[i]),value=clan_comp_medal_value(p,i);
      ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=font+22;
      igPushID_Int(i);if(igInvisibleButton("##almost",(ImVec2){room.x,h},0))clan_comp.selected=i;bool hovered=igIsItemHovered(0);igPopID();
      ImDrawList* draw=igGetWindowDrawList();
      if(hovered){ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+h},clan_comp_tile_bg(true),6,0);igSetMouseCursor(ImGuiMouseCursor_Hand);}
      float medal=h-6;achievement_medal((ImVec2){at.x+4,at.y+3},medal,earned[i],false);
      float x=at.x+medal+14;char count[64],a[28],b[28];clan_comp_format(value,a,sizeof(a));clan_comp_format(goal,b,sizeof(b));snprintf(count,sizeof(count),"%s / %s",a,b);
      ImVec2 csize=clan_comp_size(count,.86f,false);
      clan_comp_text(draw,(ImVec2){x,at.y+3},1,true,clan_comp_ink(),clan_comp_medal_name(i));
      clan_comp_text(draw,(ImVec2){at.x+room.x-csize.x-6,at.y+3},.86f,false,clan_comp_muted(),count);
      clan_comp_bar((ImVec2){x,at.y+h-9},at.x+room.x-6-x,5,(float)value/goal,achievement_tier_color(earned[i]));
    }
    profile_card_end();
  }
  // Every medal: the six built-in ones, then the member achievements.
  int columns=clan_comp_columns(3,2,30);
  clan_comp_grid g=clan_comp_grid_begin(total,columns,fmaxf(80,font*3+36));
  for(int i=0;i<total;i++){
    ImVec2 at=clan_comp_grid_cell(&g,i),end={at.x+g.width,at.y+g.height};
    igSetCursorScreenPos(at);igPushID_Int(i);
    if(igInvisibleButton("##medal",(ImVec2){g.width,g.height},0))clan_comp.selected=i;
    bool hovered=igIsItemHovered(0);igPopID();
    if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
    ImVec4 tone=earned[i]?achievement_tier_color(earned[i]-1):igGetStyle()->Colors[ImGuiCol_TextDisabled];
    clan_comp_tile_frame(at,end,tone,hovered,clan_comp.selected==i);
    ImDrawList* draw=igGetWindowDrawList();
    float side=fminf(46,g.height-24);ImVec2 pos={at.x+12,at.y+(g.height-side)*.5f};
    if(earned[i])achievement_icon(pos,side,earned[i]-1,false);
    else{achievement_medal(pos,side,0,true);achievement_lock((ImVec2){pos.x+side*.5f,pos.y+side*.5f},false);}
    float x=pos.x+side+12,y=at.y+(g.height-(font*2+12))*.5f;
    ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){end.x-8,end.y},true);
    clan_comp_text(draw,(ImVec2){x,y},1,true,clan_comp_ink(),clan_comp_medal_name(i));
    if(earned[i])clan_comp_text(draw,(ImVec2){x,y+font+2},.88f,false,igColorConvertFloat4ToU32(achievement_tier_color(earned[i]-1)),LocalizeText(clan_comp_tiers[earned[i]-1]));
    else clan_comp_text(draw,(ImVec2){x,y+font+2},.88f,false,clan_comp_muted(),LocalizeText("TEXT_CLAN_COMP_LOCKED"));
    for(int j=0;j<4;j++){
      ImVec2 pip={x+j*15,y+font*2+8};
      ImU32 color=j<earned[i]?igColorConvertFloat4ToU32(achievement_tier_color(j)):clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_TextDisabled],.35f);
      ImDrawList_AddRectFilled(draw,pip,(ImVec2){pip.x+12,pip.y+4},color,2,0);
    }
    ImDrawList_PopClipRect(draw);
    // the member achievements carry a small star in the corner, apart from the built-in six
    if(i>=CLAN_COMP_MEDALS)clan_comp_glyph(draw,(ImVec2){end.x-font-8,at.y+6},.8f,clan_comp_alpha(achievement_tier_color(2),.8f),clan_comp_medal_icon(i));
  }
  clan_comp_grid_end(&g);
  // The chosen medal: what it counts, its four tiers, and the way to the next.
  int i=clan_comp.selected;long long value=clan_comp_medal_value(p,i);
  char desc[256];clan_comp_medal_desc(i,desc,sizeof(desc));
  profile_card_begin("##competition_medal_progress");
  {
    ImVec2 at;igGetCursorScreenPos(&at);float side=52;
    igDummy((ImVec2){side,side});
    if(earned[i])achievement_icon(at,side,earned[i]-1,false);else achievement_medal(at,side,0,true);
    igSameLine(0,14);igBeginGroup();
    ImVec2 t;igGetCursorScreenPos(&t);ImVec2 nsize=clan_comp_size(clan_comp_medal_name(i),1.25f,true);
    igDummy(nsize);clan_comp_text(igGetWindowDrawList(),t,1.25f,true,clan_comp_ink(),clan_comp_medal_name(i));
    igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[ImGuiCol_TextDisabled]);igTextWrapped("%s",desc);igPopStyleColor(1);
    igEndGroup();
  }
  igSpacing();
  {
    // The ladder: four steps joined by a line, coloured up to the tier reached.
    ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
    float h=font*2+36,step=room.x/4;igDummy((ImVec2){room.x,h});
    ImDrawList* draw=igGetWindowDrawList();float ny=at.y+10;
    for(int j=0;j<3;j++){
      ImVec2 a={at.x+step*(j+.5f)+11,ny},b={at.x+step*(j+1.5f)-11,ny};
      ImDrawList_AddLine(draw,a,b,j+1<earned[i]?igColorConvertFloat4ToU32(achievement_tier_color(j+1)):clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_TextDisabled],.35f),3);
    }
    for(int j=0;j<4;j++){
      ImVec2 c={at.x+step*(j+.5f),ny};bool done=j<earned[i];ImVec4 color=achievement_tier_color(j);
      if(done){ImDrawList_AddCircleFilled(draw,c,9,igColorConvertFloat4ToU32(color),24);clan_comp_check(draw,c,9,0xff16120e);}
      else ImDrawList_AddCircle(draw,c,8,clan_comp_alpha(color,j==earned[i]?.95f:.45f),24,2);
      const char* name=LocalizeText(clan_comp_tiers[j]);char goal[32];clan_comp_format(clan_comp_medal_goal(i,j),goal,sizeof(goal));
      ImVec2 ts=clan_comp_size(name,.86f,false),gs=clan_comp_size(goal,1,true);
      clan_comp_text(draw,(ImVec2){c.x-ts.x*.5f,ny+16},.86f,false,done||j==earned[i]?igColorConvertFloat4ToU32(color):clan_comp_muted(),name);
      clan_comp_text(draw,(ImVec2){c.x-gs.x*.5f,ny+18+ts.y},1,true,done?clan_comp_ink():clan_comp_muted(),goal);
    }
  }
  if(earned[i]<4&&clan_comp_medal_goal(i,earned[i])>0){
    long long next=clan_comp_medal_goal(i,earned[i]);
    ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=font+10;igDummy((ImVec2){room.x,h});
    clan_comp_bar(at,room.x,h,(float)value/next,achievement_tier_color(earned[i]));
    char a[28],b[28],text[64];clan_comp_format(value,a,sizeof(a));clan_comp_format(next,b,sizeof(b));snprintf(text,sizeof(text),"%s / %s",a,b);
    ImVec2 size=clan_comp_size(text,.9f,true);
    clan_comp_text(igGetWindowDrawList(),(ImVec2){at.x+(room.x-size.x)*.5f,at.y+(h-size.y)*.5f},.9f,true,value*2>=next?0xff16120e:clan_comp_ink(),text);
  }else if(earned[i]==4)centered_heading(LocalizeText("TEXT_CLAN_COMP_DIAMOND"),achievement_tier_color(3));
  profile_card_end();
}

static void clan_comp_activity_panel(void){
  float font=igGetFontSize();ImVec4 accent=clan_comp_accent();
  profile_card_begin("##competition_moments");
  igSeparatorText(LocalizeText("TEXT_CLAN_COMP_MOMENTS"));
  if(!clan_comp.moment_count){igSpacing();centered_heading(LocalizeText("TEXT_CLAN_COMP_NO_MOMENTS"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);igSpacing();}
  for(int i=0;i<clan_comp.moment_count;i++){
    const clan_comp_activity* row=&clan_comp.moments[i];
    if(row->medal==-2)continue; // a member achievement since deleted
    ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=font*2+16,side=h-12;
    igDummy((ImVec2){room.x,h});ImDrawList* draw=igGetWindowDrawList();
    if(i)ImDrawList_AddLine(draw,(ImVec2){at.x,at.y-igGetStyle()->ItemSpacing.y*.5f},(ImVec2){at.x+room.x,at.y-igGetStyle()->ItemSpacing.y*.5f},clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_TextDisabled],.18f),1);
    ImVec2 icon={at.x+2,at.y+6};ImVec2 center={icon.x+side*.5f,icon.y+side*.5f};
    const char* title;char detail[64]="";ImU32 detail_color=clan_comp_muted();
    bool medal=row->medal>=0&&row->medal<clan_comp_medal_count()&&row->tier>=0&&row->tier<4;
    if(row->weekly){
      ImVec4 gold=achievement_tier_color(2);ImDrawList_AddCircleFilled(draw,center,side*.5f,clan_comp_alpha(gold,.22f),32);
      ImVec2 g=clan_comp_size("",1.1f,false);clan_comp_glyph(draw,(ImVec2){center.x-g.x*.5f,center.y-g.y*.5f},1.1f,igColorConvertFloat4ToU32(gold),0xe99e);
      title=LocalizeText("TEXT_CLAN_COMP_CHAMPION");
    }else if(medal){
      achievement_icon(icon,side,row->tier,false);
      title=clan_comp_medal_name(row->medal);snprintf(detail,sizeof(detail),"%s",LocalizeText(clan_comp_tiers[row->tier]));detail_color=igColorConvertFloat4ToU32(achievement_tier_color(row->tier));
    }else{
      ImDrawList_AddCircleFilled(draw,center,side*.5f,clan_comp_alpha(accent,.22f),32);
      ImVec2 g=clan_comp_size("",1.1f,false);clan_comp_glyph(draw,(ImVec2){center.x-g.x*.5f,center.y-g.y*.5f},1.1f,igColorConvertFloat4ToU32(accent),0xe9d9);
      title=LocalizeText("TEXT_CLAN_COMP_PERSONAL_BEST");clan_comp_format(row->score,detail,sizeof(detail));
    }
    char date[48];date_text((time_t)row->at,date,sizeof(date));ImVec2 dsize=clan_comp_size(date,.86f,false);
    float x=icon.x+side+12,right=at.x+room.x-dsize.x-12;
    clan_comp_text(draw,(ImVec2){at.x+room.x-dsize.x,at.y+(h-dsize.y)*.5f},.86f,false,clan_comp_muted(),date);
    ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){fmaxf(x,right),at.y+h},true);
    float y=detail[0]?at.y+(h-font*2-4)*.5f:at.y+(h-font)*.5f;
    clan_comp_text(draw,(ImVec2){x,y},1,true,clan_comp_ink(),title);
    if(detail[0])clan_comp_text(draw,(ImVec2){x,y+font+4},.9f,false,detail_color,detail);
    ImDrawList_PopClipRect(draw);
  }
  profile_card_end();
  profile_card_begin("##competition_matches");
  igSeparatorText(LocalizeText("TEXT_CLAN_COMP_RECENT_MATCHES"));
  if(!clan_comp.match_count){igSpacing();centered_heading(LocalizeText("TEXT_CLAN_COMP_NO_MATCHES"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);igSpacing();}
  int best=0;for(int i=0;i<clan_comp.match_count;i++)if(clan_comp.matches[i].score>best)best=clan_comp.matches[i].score;
  for(int i=clan_comp.match_count-1,n=0;i>=0;i--,n++){
    const clan_comp_activity* row=&clan_comp.matches[i];
    ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=font+14;
    igDummy((ImVec2){room.x,h});ImDrawList* draw=igGetWindowDrawList();
    if(!(n&1))ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+h},clan_comp_alpha(igGetStyle()->Colors[ImGuiCol_Text],.04f),6,0);
    char score[32],points[24],date[48];clan_comp_format(row->score,score,sizeof(score));snprintf(points,sizeof(points),"+%d",row->points);date_text((time_t)row->at,date,sizeof(date));
    bool top=row->score==best&&best>0;
    float y=at.y+(h-font)*.5f;
    if(top)clan_comp_glyph(draw,(ImVec2){at.x+8,y},1,igColorConvertFloat4ToU32(achievement_tier_color(2)),0xe9d9);
    clan_comp_text(draw,(ImVec2){at.x+8+font+8,y},1,true,top?igColorConvertFloat4ToU32(achievement_tier_color(2)):clan_comp_ink(),score);
    ImVec2 ps=clan_comp_size(points,.9f,true);float px=at.x+room.x*.5f;
    ImDrawList_AddRectFilled(draw,(ImVec2){px-6,at.y+3},(ImVec2){px+ps.x+6,at.y+h-3},clan_comp_alpha(social_theme.highlight,.25f),(h-6)*.5f,0);
    clan_comp_text(draw,(ImVec2){px,at.y+(h-ps.y)*.5f},.9f,true,clan_comp_ink(),points);
    ImVec2 ds=clan_comp_size(date,.86f,false);clan_comp_text(draw,(ImVec2){at.x+room.x-ds.x-8,at.y+(h-ds.y)*.5f},.86f,false,clan_comp_muted(),date);
  }
  profile_card_end();
}

// Members: the clan's claimable accounts between Online and Offline. A card opens the Clan Member Card; what they
// earn there moves to the account that claims them. Added after the Members list, so with its own New bubble.
static void clan_claimable_cards(const social_snapshot* d,social_id clan){
  clan_claimables_poll(clan);
  if(clan_claimables.team!=clan||!clan_claimables.count)return;
  const char* heading=LocalizeText("TEXT_CLAN_CLAIMABLE_SECTION");
  igSeparatorText(heading);
  if(!ui_settings_seen("CLAN_CLAIMABLE_MEMBERS")){
    ImVec2 lo,hi,size;igGetItemRectMin(&lo);igGetItemRectMax(&hi);igCalcTextSize(&size,heading,NULL,true,-1);
    ui_settings_new_bubble_for(lo.x+igGetStyle()->SeparatorTextPadding.x+size.x+8,lo.y,hi.y-lo.y,"CLAN_CLAIMABLE_MEMBERS");
  }
  for(int i=0;i<clan_claimables.count;i++){
    const clan_comp_player* p=&clan_claimables.rows[i];
    // drawn as a member's card, with the unclaimed avatar (as the tracked players of reserved_ui.inc)
    social_profile icon={0};
    snprintf(icon.name,sizeof(icon.name),"%s",p->name);
    snprintf(icon.handle,sizeof(icon.handle),"unknown-user");
    char detail[160];
    snprintf(detail,sizeof(detail),LocalizeText("TEXT_CLAN_CLAIMABLE_DETAIL"),p->total);
    member_card_name=p->name;member_card_unknown_avatar=true;
    igPushID_Str(p->key);
    bool clicked=user_card(d,&icon,detail);
    igPopID();
    member_card_name=NULL;member_card_unknown_avatar=false;
    if(clicked){clan_comp_open_player(clan,p->key);break;}
  }
}

// The claimable clan page's Member Cards section (clan_info_modern.inc): the weekly standings button and every
// tracked player, each opening their card. Fetched apart from the window, kept a minute.
static struct {
  char key[16];
  social_id viewer;
  int64_t at;
  bool loaded, failed;
  int count;
  clan_comp_player rows[CLAN_COMP_ROWS];
} clan_cards_list;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* clan_cards_job;
static char clan_cards_job_key[16];
#endif

static void clan_cards_list_poll(const char* key){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job=clan_cards_job;
  if(job&&InterlockedCompareExchange(&job->done,0,0)){
    clan_cards_job=NULL;
    if(!strcmp(clan_cards_job_key,clan_cards_list.key)&&clan_cards_list.viewer==service.session.user_id){
      clan_cards_list.loaded=true;clan_cards_list.failed=job->status!=200;
      if(!clan_cards_list.failed){
        struct mg_str json=mg_str_n(job->response?job->response:"",job->length);
        clan_cards_list.count=clan_comp_read_list(json,"tracked",clan_cards_list.rows);
      }
    }
    social_https_release(job);
  }
#endif
  if(strcmp(clan_cards_list.key,key)||clan_cards_list.viewer!=service.session.user_id){
    memset(&clan_cards_list,0,sizeof(clan_cards_list));
    snprintf(clan_cards_list.key,sizeof(clan_cards_list.key),"%s",key);
    clan_cards_list.viewer=service.session.user_id;
  }
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  int64_t now=(int64_t)time(NULL);
  if(clan_cards_job||now-clan_cards_list.at<60)return;
  clan_cards_list.at=now;
  char path[96],url[512];
  snprintf(path,sizeof(path),"/v1/clan-competition?clan=%s",key);
  snprintf(clan_cards_job_key,sizeof(clan_cards_job_key),"%s",key);
  if(social_remote_address(&service,path,url,sizeof(url)))clan_cards_job=social_https_begin(url,service.session.token,NULL);
  if(!clan_cards_job)clan_cards_list.loaded=clan_cards_list.failed=true;
#else
  clan_cards_list.loaded=clan_cards_list.failed=true;
#endif
}

static void clan_claimable_member_cards(const social_snapshot* d,unsigned claimable,ImVec4 color){
  char key[16];snprintf(key,sizeof(key),"c%u",claimable);
  clan_cards_list_poll(key);
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CLAN_CARDS_CLAIMABLE_HINT"));igPopTextWrapPos();
  igSpacing();
  {char label[128];snprintf(label,sizeof(label),"\xee\xa6\x9e  %s###claimable_cards_weekly",LocalizeText("TEXT_CLAN_COMP_WEEKLY"));
   ImVec2 room;igGetContentRegionAvail(&room);float w=action_width(label);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-w)*.5f));
   if(igButton(label,(ImVec2){0,0}))clan_comp_open_in(0,key,color,NULL);}
  igSpacing();
  igSeparatorText(LocalizeText("TEXT_CLAN_COMP_TRACKED"));
  if(!clan_cards_list.loaded){igSpacing();centered_heading(LocalizeText("TEXT_LOADING"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);return;}
  if(clan_cards_list.failed||!clan_cards_list.count){igSpacing();centered_heading(LocalizeText(clan_cards_list.failed?"TEXT_PROFILE_UNAVAILABLE_B0762FB0":"TEXT_CLAN_COMP_NO_MATCHES"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);return;}
  clan_comp_accent_for=&color;
  igPushID_Str("claimable_cards");
  for(int i=0;i<clan_cards_list.count;i++){
    const clan_comp_player* p=&clan_cards_list.rows[i];
    const char* detail=p->account?"":LocalizeText("TEXT_CLAN_COMP_CLAIMABLE");
    if(clan_comp_row(d,p,p->total_rank,p->total,LocalizeText("TEXT_CLAN_COMP_OVERALL"),detail)){clan_comp_open_in(0,key,color,p->key);break;}
  }
  igPopID();
  clan_comp_accent_for=NULL;
}

static void clan_comp_standings(const social_snapshot* d){
  igSeparatorText(LocalizeText("TEXT_CLAN_COMP_WEEKLY"));
  igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[ImGuiCol_TextDisabled]);igTextWrapped("%s",LocalizeText("TEXT_CLAN_COMP_TIE"));igPopStyleColor(1);
  igSpacing();
  if(!clan_comp.weekly_count){igDummy((ImVec2){0,10});centered_heading(LocalizeText("TEXT_CLAN_COMP_NO_MATCHES"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);igDummy((ImVec2){0,10});}
  clan_comp_draw_rows(d,clan_comp.weekly,clan_comp.weekly_count,true);
  if(clan_comp.tracked_count&&!clan_comp.key[0]){
    igSpacing();igSeparatorText(LocalizeText("TEXT_CLAN_COMP_TRACKED"));
    clan_comp_draw_rows(d,clan_comp.tracked,clan_comp.tracked_count,false);
  }
}

static void draw_clan_competition(void){
  const social_snapshot* d=social_service_get(&service);
  const social_membership* viewer=social_get_membership(d,clan_comp.team,d->self_id);
  const social_team* team=social_get_team(d,clan_comp.team);
  // Members, anyone when the clan made its cards public, and anyone at all for a claimable clan.
  bool allowed=clan_comp.clan[0]||(viewer&&!social_is_suspended(viewer))||(!viewer&&team&&team->public_cards);
  if(clan_comp_open&&(clan_comp.viewer!=service.session.user_id||!allowed))clan_comp_open=false;
  clan_comp_poll();
  if(!clan_comp_open)return;
  ImGuiViewport* vp=igGetMainViewport();
  igSetNextWindowSize((ImVec2){fminf(700,vp->WorkSize.x-16),fminf(680,vp->WorkSize.y-16)},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,12}));
  bool visible=begin_auxiliary(LocalizeLabel("TEXT_CLAN_COMP_CARD"),&clan_comp_open);
  igPopStyleVar(1);
  if(visible){
    if(!clan_comp.loaded){igDummy((ImVec2){0,30});centered_heading(LocalizeText("TEXT_LOADING"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);}
    else if(clan_comp.failed){
      igDummy((ImVec2){0,30});
      centered_heading(LocalizeText("TEXT_PROFILE_UNAVAILABLE_B0762FB0"),igGetStyle()->Colors[ImGuiCol_TextDisabled]);
      igSpacing();center_row(action_width(LocalizeText("TEXT_CLAN_COMP_RETRY")));
      if(igButton(LocalizeLabel("TEXT_CLAN_COMP_RETRY"),(ImVec2){0,0}))clan_comp.loaded=clan_comp.failed=false;
    }else{
      // Shown now, so the New bubble of the way in (Members and the Weekly standings button; a public clan's
      // visitor; the claimable clan page) is done with.
      if(clan_comp.clan[0])ui_settings_mark_seen("CLAN_CLAIMABLE_CARDS");
      else if(!clan_comp.member)ui_settings_mark_seen("CLAN_CARDS_VISIT");
      else{
        ui_settings_mark_seen("CLAN_MEMBER_CARD");
        if(clan_comp.key[0]=='r'&&!clan_comp.player.account)ui_settings_mark_seen("CLAN_CLAIMABLE_MEMBERS");
      }
      bool back=clan_comp_top_bar(d);
      if(!clan_comp.key[0])clan_comp_standings(d);
      else{
        const clan_comp_player* p=&clan_comp.player;
        clan_comp_hero(d,p);
        if(igBeginTabBar("##competition_tabs",0)){
          if(icon_tab(0xe99e,"TEXT_CLAN_COMP_OVERVIEW",0)){igSpacing();clan_comp_overview(p);igEndTabItem();}
          if(icon_tab(0xe9d9,"TEXT_CLAN_COMP_ACHIEVEMENTS",0)){igSpacing();clan_comp_achievements(p);igEndTabItem();}
          if(icon_tab(0xe952,"TEXT_CLAN_COMP_ACTIVITY",0)){igSpacing();clan_comp_activity_panel();igEndTabItem();}
          igEndTabBar();
        }
      }
      if(back)clan_comp_reopen(NULL);
    }
  }
  igEnd();
}
