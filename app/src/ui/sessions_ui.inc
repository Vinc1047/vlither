// My Profile -> Active Sessions (the backend's sessions.go): where the account is signed in, at most one of
// each kind (this PC client, a PC browser, a phone browser, the mobile app), each with when it was last online
// and a Log out for every one but this. The server sends none of it by itself: the list is asked for while
// My Profile is open (its count is the toolbar button's bubble) and whenever the window opens.
#define SESSION_KINDS 5
typedef struct session_row{int kind;long long started,seen;char agent[64],country[4];bool current;}session_row;
static session_row session_rows[SESSION_KINDS];static int session_row_count;
static bool sessions_loaded,sessions_wanted;static long long sessions_now,sessions_fetched;static double sessions_asked=-1000;static char sessions_status[160];
static social_id sessions_owner;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* sessions_job;
// logout: the kind to sign out (backend: POST /v1/sessions/logout), or -2 to only list them.
static void sessions_fetch(int logout){
  char address[512];if(sessions_job)return;
  char body[32];snprintf(body,sizeof(body),"{\"kind\":%d}",logout);
  if(!social_remote_address(&service,logout>=0?"/v1/sessions/logout":"/v1/sessions",address,sizeof(address))||!(sessions_job=social_https_begin(address,service.session.token,logout>=0?body:NULL))){snprintf(sessions_status,sizeof(sessions_status),"%s",LocalizeText("TEXT_SESSIONS_UNAVAILABLE"));sessions_loaded=true;return;}
  sessions_asked=igGetTime();
}
static void sessions_collect(void){
  social_https_job* job=sessions_job;if(!job||!InterlockedCompareExchange(&job->done,0,0))return;
  sessions_job=NULL;sessions_loaded=true;struct mg_str body=mg_str_n(job->response?job->response:"",job->length);
  if(job->status!=200){char* error=mg_json_get_str(body,"$.error");snprintf(sessions_status,sizeof(sessions_status),"%s",error?error:LocalizeText("TEXT_SESSIONS_UNAVAILABLE"));if(error)mg_free(error);}
  else{
    sessions_status[0]=0;session_row_count=0;
    for(int k=0;k<SESSION_KINDS;k++){
      char path[40];snprintf(path,sizeof(path),"$.sessions[%d].kind",k);long kind=mg_json_get_long(body,path,-1);if(kind<0||kind>=SESSION_KINDS)break;
      session_row* row=&session_rows[session_row_count++];*row=(session_row){.kind=(int)kind};
      snprintf(path,sizeof(path),"$.sessions[%d].started",k);row->started=mg_json_get_long(body,path,0);
      snprintf(path,sizeof(path),"$.sessions[%d].seen",k);row->seen=mg_json_get_long(body,path,0);
      snprintf(path,sizeof(path),"$.sessions[%d].current",k);mg_json_get_bool(body,path,&row->current);
      snprintf(path,sizeof(path),"$.sessions[%d].agent",k);char* text=mg_json_get_str(body,path);if(text){snprintf(row->agent,sizeof(row->agent),"%s",text);mg_free(text);}
      snprintf(path,sizeof(path),"$.sessions[%d].country",k);text=mg_json_get_str(body,path);if(text){snprintf(row->country,sizeof(row->country),"%s",text);mg_free(text);}
    }
    sessions_now=mg_json_get_long(body,"$.now",(long)time(NULL));sessions_fetched=(long long)time(NULL);
  }
  social_https_release(job);
}
static bool sessions_loading(void){return sessions_job!=NULL;}
#else
static void sessions_fetch(int logout){(void)logout;snprintf(sessions_status,sizeof(sessions_status),"%s",LocalizeText("TEXT_SESSIONS_UNAVAILABLE"));sessions_loaded=true;sessions_asked=igGetTime();}
static void sessions_collect(void){}
static bool sessions_loading(void){return false;}
#endif
// Once a frame while My Profile shows: the answer is read, and the list asked again every 30 seconds.
static void sessions_poll(const social_snapshot* d){
  if(sessions_owner!=d->self_id){sessions_owner=d->self_id;session_row_count=0;sessions_loaded=false;sessions_asked=-1000;}
  sessions_collect();
  if(!sessions_loading()&&(sessions_wanted||igGetTime()-sessions_asked>30)){sessions_wanted=false;sessions_fetch(-2);}
}
// Now (green), Just now, Today, Yesterday, This week, then a count of days.
static void session_last_online(const session_row* row,char* out,size_t size,bool* now){
  long long at=sessions_now+((long long)time(NULL)-sessions_fetched),age=at-row->seen;*now=row->current||age<60;
  if(*now){snprintf(out,size,"%s",LocalizeText("TEXT_SESSION_NOW"));return;}
  if(age<600){snprintf(out,size,"%s",LocalizeText("TEXT_SESSION_JUST_NOW"));return;}
  time_t a=(time_t)at,b=(time_t)row->seen;struct tm today=*localtime(&a),then=*localtime(&b);
  today.tm_hour=today.tm_min=today.tm_sec=0;then.tm_hour=then.tm_min=then.tm_sec=0;today.tm_isdst=then.tm_isdst=-1;
  long days=(long)((mktime(&today)-mktime(&then)+43200)/86400);
  if(days<=0)snprintf(out,size,"%s",LocalizeText("TEXT_SESSION_TODAY"));
  else if(days==1)snprintf(out,size,"%s",LocalizeText("TEXT_SESSION_YESTERDAY"));
  else if(days<7)snprintf(out,size,"%s",LocalizeText("TEXT_SESSION_THIS_WEEK"));
  else snprintf(out,size,LocalizeText("TEXT_SESSION_DAYS_AGO"),(int)days);
}
// The toolbar button of My Profile: a monitor, with the number of sessions as its bubble.
static bool sessions_requested;
static void sessions_toolbar_button(float side){
  if(icon_button("##profile_sessions",0xe956,side)){sessions_requested=true;sessions_wanted=true;}
  ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SESSIONS_TOOLTIP"));
  toolbar_bubble((ImVec2){max.x-2,min.y+2},session_row_count);
}
static void sessions_popup(const social_snapshot* d){
  sessions_poll(d);
  if(sessions_requested){sessions_requested=false;igOpenPopup_Str("##active_sessions",0);}
  ImGuiViewport* view=igGetMainViewport();igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){480,0},ImGuiCond_Always);
  if(!igBeginPopup("##active_sessions",0))return;
  centered_heading(LocalizeText("TEXT_SESSIONS_TITLE"),(ImVec4){.55f,.82f,1,1});igSeparator();
  static const char* const names[SESSION_KINDS]={"TEXT_SESSION_PC_CLIENT","TEXT_SESSION_PC_WEB","TEXT_SESSION_MOBILE_WEB","TEXT_SESSION_MOBILE_APP","TEXT_SESSION_EXTENSION"};
  static const ImWchar icons[SESSION_KINDS]={0xe956,0xe957,0xe958,0xe959,0xe957};
  if(!session_row_count)centered_heading(sessions_loading()||!sessions_loaded?"...":sessions_status[0]?sessions_status:LocalizeText("TEXT_SESSIONS_NONE"),(ImVec4){.65f,.7f,.75f,1});
  ImGuiStyle* style=igGetStyle();float line=igGetTextLineHeight(),height=line*3+style->ItemSpacing.y*2+style->WindowPadding.y*2;
  for(int i=0;i<session_row_count;i++){
    const session_row* row=&session_rows[i];igPushID_Int(row->kind);
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,row->current?(ImVec4){.10f,.20f,.13f,1}:(ImVec4){.11f,.14f,.17f,1});
    igPushStyleColor_Vec4(ImGuiCol_Border,row->current?(ImVec4){.3f,.75f,.4f,.6f}:(ImVec4){.25f,.3f,.35f,1});
    ui_social_begin_child("session",(ImVec2){0,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);
    float right;{ImVec2 room;igGetContentRegionAvail(&room);right=igGetCursorPosX()+room.x;}
    // The device's icon, large, on the left.
    {ImVec2 at;igGetCursorScreenPos(&at);char glyph[5];emoji_utf8(icons[row->kind],glyph);ImFont* font=igGetFont();float size=igGetFontSize()*2;
     ImDrawList_AddText_FontPtr(igGetWindowDrawList(),font,size,(ImVec2){at.x+2,at.y+(line*3+style->ItemSpacing.y*2-size)*.5f},row->current?0xff80e090:0xffd0c8c0,glyph,NULL,0,NULL);
     igDummy((ImVec2){size+6,1});igSameLine(0,8);}
    igBeginGroup();
    igTextUnformatted(LocalizeText(names[row->kind]),NULL);
    if(row->current){igSameLine(0,8);igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_SESSION_THIS_DEVICE"));}
    {char where[96];if(row->country[0]&&strcmp(row->country,"ZZ"))snprintf(where,sizeof(where),"%s \xc2\xb7 %s",row->agent[0]?row->agent:LocalizeText("TEXT_SESSION_UNKNOWN_DEVICE"),row->country);else snprintf(where,sizeof(where),"%s",row->agent[0]?row->agent:LocalizeText("TEXT_SESSION_UNKNOWN_DEVICE"));igTextDisabled("%s",where);}
    {char seen[64];bool now;session_last_online(row,seen,sizeof(seen),&now);igTextDisabled("%s",LocalizeText("TEXT_SESSION_LAST_ONLINE"));igSameLine(0,4);igTextColored(now?(ImVec4){.4f,1,.5f,1}:(ImVec4){.85f,.88f,.92f,1},"%s",seen);
     if(row->started){char stamp[40];date_text((time_t)row->started,stamp,sizeof(stamp));igSameLine(0,10);igTextDisabled(LocalizeText("TEXT_SESSION_SIGNED_IN"),stamp);}}
    igEndGroup();
    // Log out, on the right, for every session but this one.
    if(!row->current){const char* label=LocalizeText("TEXT_SESSION_LOG_OUT");float width=action_width(label);
      igSameLine(0,0);igSetCursorPos((ImVec2){right-width,(height-igGetFrameHeight())*.5f});
      igBeginDisabled(sessions_loading());if(colored_action(LocalizeLabel("TEXT_SESSION_LOG_OUT"),false))sessions_fetch(row->kind);igEndDisabled();}
    igEndChild();igPopStyleColor(2);igPopID();
  }
  if(sessions_status[0]&&session_row_count)centered_verification_text(sessions_status,(ImVec4){1,.45f,.45f,1});
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_SESSIONS_ABOUT"));igPopTextWrapPos();
  if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){-1,0}))igCloseCurrentPopup();
  igEndPopup();
}
