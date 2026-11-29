// On-demand activity charts. Histograms are seconds, UTC hours / Monday-first weekdays.
typedef struct {char server[80];int64_t seconds,hours[24],days[7];} activity_server;
static struct {social_id user,viewer;bool open,servers,loaded,failed;int64_t since,total,hours[24],days[7];activity_server rows[256];int count;} activity;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static double activity_fetched=-1000;
static social_https_job* activity_job;static social_id activity_requested,activity_requested_viewer;
static void activity_collect(void){
 social_https_job* job=activity_job;if(!job||!InterlockedCompareExchange(&job->done,0,0))return;activity_job=NULL;
 if(activity_requested==activity.user&&activity_requested_viewer==activity.viewer){activity.loaded=true;activity_fetched=igGetTime();activity.failed=job->status!=200;activity.count=0;activity.total=0;
  if(!activity.failed){struct mg_str j=mg_str_n(job->response?job->response:"",job->length);activity.since=mg_json_get_long(j,"$.since",0);activity.total=mg_json_get_long(j,"$.seconds",0);
   for(int i=0;i<24;i++){char key[64];snprintf(key,sizeof(key),"$.hours[%d]",i);activity.hours[i]=mg_json_get_long(j,key,0);}for(int i=0;i<7;i++){char key[64];snprintf(key,sizeof(key),"$.days[%d]",i);activity.days[i]=mg_json_get_long(j,key,0);}
   for(int i=0;i<256;i++){char key[80];snprintf(key,sizeof(key),"$.servers[%d].server",i);char* server=mg_json_get_str(j,key);if(!server)break;activity_server* row=&activity.rows[activity.count++];memset(row,0,sizeof(*row));snprintf(row->server,sizeof(row->server),"%s",server);mg_free(server);snprintf(key,sizeof(key),"$.servers[%d].seconds",i);row->seconds=mg_json_get_long(j,key,0);
    for(int h=0;h<24;h++){snprintf(key,sizeof(key),"$.servers[%d].hours[%d]",i,h);row->hours[h]=mg_json_get_long(j,key,0);}for(int h=0;h<7;h++){snprintf(key,sizeof(key),"$.servers[%d].days[%d]",i,h);row->days[h]=mg_json_get_long(j,key,0);}
   }
  }
 }social_https_release(job);
}
static void activity_prepare(social_id user){
 activity_collect();social_id viewer=service.session.user_id;
 if(activity.user!=user||activity.viewer!=viewer){activity.user=user;activity.viewer=viewer;activity.loaded=false;activity.failed=false;activity.count=0;activity.total=activity.since=0;memset(activity.hours,0,sizeof(activity.hours));memset(activity.days,0,sizeof(activity.days));}
 if(activity.loaded&&igGetTime()-activity_fetched>60)activity.loaded=false;
 if(!activity.loaded&&!activity_job){char path[96],url[512];snprintf(path,sizeof(path),"/v1/profile-activity?user=%u",user);activity_requested=user;activity_requested_viewer=viewer;if(social_remote_address(&service,path,url,sizeof(url)))activity_job=social_https_begin(url,service.session.token,NULL);if(!activity_job){activity.loaded=activity.failed=true;}}
}
#else
static void activity_prepare(social_id user){activity.user=user;activity.loaded=activity.failed=true;}
#endif
static const char* activity_favorite_server(social_id user){return activity.user==user&&activity.count&&activity.rows[0].server[0]?activity.rows[0].server:"-";}
static void activity_open(social_id user,bool servers){raise_window(&activity.open);activity.servers=servers;activity_prepare(user);}
static void activity_plot(const char* id,const int64_t* values,int count,float height){
 ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float width=fmaxf(60,room.x),base=at.y+height-24,left=at.x+4,span=width-8,cell=span/count;int64_t peak=1;
 for(int i=0;i<count;i++)if(values[i]>peak)peak=values[i];
 igInvisibleButton(id,(ImVec2){width,height},0);ImDrawList* draw=igGetWindowDrawList();
 ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+width,at.y+height},igGetColorU32_Col(ImGuiCol_FrameBg,1),8,0);
 for(int i=0;i<=3;i++){float y=at.y+12+(height-36)*i/3;ImDrawList_AddLine(draw,(ImVec2){left,y},(ImVec2){left+span,y},igGetColorU32_Col(ImGuiCol_Border,.5f),1);}
 char top_label[48];duration(peak,top_label,sizeof(top_label));ImDrawList_AddText_Vec2(draw,(ImVec2){left+4,at.y+3},igGetColorU32_Col(ImGuiCol_TextDisabled,1),top_label,NULL);
 static const char* days[]={"Mon","Tue","Wed","Thu","Fri","Sat","Sun"};
 for(int i=0;i<count;i++){float x=left+cell*i,h=(height-40)*(double)values[i]/peak;ImDrawList_AddRectFilled(draw,(ImVec2){x+2,base-fmaxf(1,h)},(ImVec2){x+cell-2,base},igGetColorU32_Vec4(theme_mix(social_theme.highlight,social_theme.text,.20f)),3,ImDrawFlags_RoundCornersTop);
  if(count==7||i%4==0){char hour[8];snprintf(hour,sizeof(hour),"%02d",i);ImDrawList_AddText_Vec2(draw,(ImVec2){x+2,base+5},igGetColorU32_Col(ImGuiCol_TextDisabled,1),count==7?days[i]:hour,NULL);}
 }
 if(igIsItemHovered(0)){int i=(int)((igGetIO_Nil()->MousePos.x-left)/cell);i=i<0?0:i>=count?count-1:i;char played[48];duration(values[i],played,sizeof(played));if(count==24)igSetTooltip("%02d:00 - %02d:00 UTC\n%s",i,(i+1)%24,played);else igSetTooltip("%s\n%s",days[i],played);}
}
static void draw_profile_activity(void){
 if(!activity.open)return;
 const social_snapshot* snapshot=social_service_get(&service);const social_profile* target=social_get_profile(snapshot,activity.user);
 if(activity.user!=snapshot->self_id&&(!target||target->hidden_fields&(SOCIAL_HIDE_ONLINE|SOCIAL_HIDE_SERVER|SOCIAL_HIDE_STATS|SOCIAL_HIDE_SESSION))){activity.open=false;return;}
 activity_prepare(activity.user);
 ImGuiViewport* vp=igGetMainViewport();igSetNextWindowSize((ImVec2){fminf(860,vp->WorkSize.x-20),fminf(720,vp->WorkSize.y-80)},ImGuiCond_Appearing);
 if(begin_auxiliary(LocalizeLabel("TEXT_ACTIVITY_TITLE"),&activity.open)){
  const social_profile* p=social_get_profile(snapshot,activity.user);
  profile_card_begin("##activity_identity");
  ImVec2 avatar;igGetCursorScreenPos(&avatar);igDummy((ImVec2){40,40});if(p)draw_avatar(snapshot,p,(ImVec2){avatar.x+20,avatar.y+20},20);
  igSameLine(0,12);igBeginGroup();igTextColored((ImVec4){.42f,.84f,.8f,1},"%s",p?p->name:"");igTextDisabled("@%s",p?p->handle:"");igEndGroup();
  igSpacing();igTextWrapped("%s",LocalizeText("TEXT_ACTIVITY_HINT"));
  profile_card_end();
  for(int view=0;view<2;view++){
   if(view)igSameLine(0,8);
   bool selected=activity.servers==(bool)view;
   if(selected)igPushStyleColor_Vec4(ImGuiCol_Button,social_theme.highlight);
   if(igButton(LocalizeLabel(view?"TEXT_ACTIVITY_SERVERS":"TEXT_ACTIVITY_HOURS"),(ImVec2){0,0}))activity.servers=(bool)view;
   if(selected)igPopStyleColor(1);
  }
  igSpacing();
  if(!activity.loaded||activity.failed||!activity.total){
   profile_card_begin("##activity_status");igSpacing();
   if(!activity.loaded)igTextDisabled("%s",LocalizeText("TEXT_LOADING"));
   else if(activity.failed)igTextWrapped("%s",LocalizeText("TEXT_ACTIVITY_PRIVATE"));
   else centered_heading(LocalizeText("TEXT_ACTIVITY_EMPTY"),(ImVec4){1,.7f,.35f,1});
   igSpacing();profile_card_end();
  }else if(!activity.servers){
   char total[48];duration(activity.total,total,sizeof(total));int peak=0;for(int h=1;h<24;h++)if(activity.hours[h]>activity.hours[peak])peak=h;
   profile_card_begin("##activity_summary");
   igTextDisabled("%s",LocalizeText("TEXT_ACTIVITY_RECORDED"));igText("%s",total);
   igSpacing();igTextDisabled("%s",LocalizeText("TEXT_ACTIVITY_PEAK_HOUR"));igText("%02d:00 - %02d:00 UTC",peak,(peak+1)%24);
   profile_card_end();
   profile_card_begin("##activity_hour_card");igTextColored((ImVec4){.42f,.84f,.8f,1},"%s",LocalizeText("TEXT_ACTIVITY_HOURS"));igSpacing();activity_plot("##activity_hours",activity.hours,24,190);profile_card_end();
   profile_card_begin("##activity_day_card");igTextColored((ImVec4){.42f,.84f,.8f,1},"%s",LocalizeText("TEXT_ACTIVITY_DAYS"));igSpacing();activity_plot("##activity_days",activity.days,7,150);profile_card_end();
  }else{
   for(int i=0;i<activity.count&&i<3;i++){
    activity_server* row=&activity.rows[i];igPushID_Int(i);profile_card_begin("##server_activity_card");
    char total[48];duration(row->seconds,total,sizeof(total));
    igAlignTextToFramePadding();igTextColored((ImVec4){1,.75f,.4f,1},"#%d",i+1);igSameLine(0,10);
    if(igButton(row->server,(ImVec2){0,0}))ui_server_stats_open(row->server);
    igSpacing();igText("%s",total);igSameLine(0,12);igTextDisabled("%.1f%% %s",100.0*row->seconds/activity.total,LocalizeText("TEXT_ACTIVITY_SERVER_SHARE"));
    activity_plot("##server_hours",row->hours,24,150);profile_card_end();igPopID();
   }
  }
 }igEnd();
}
