// The Likes of the notifications: everyone who liked something of the player's (a skin, a snake tag, an
// achievement, a ranking score), newest first. The server sends none of it by itself: the list is asked for
// when the player opens it, 25 entries at a time, and more on request.
#define LIKES_KEPT 400
typedef struct like_row{social_id id,user;char handle[32];int kind,place;time_t created;}like_row;
static like_row like_rows[LIKES_KEPT];static int like_row_count;static bool likes_more,likes_loaded,likes_wanted;static char likes_status[160];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* likes_job;
static void likes_fetch(social_id before){
  char path[64],address[512];snprintf(path,sizeof(path),"/v1/likes?before=%u",before);
  if(likes_job)return;
  if(!social_remote_address(&service,path,address,sizeof(address))||!(likes_job=social_https_begin(address,service.session.token,NULL))){snprintf(likes_status,sizeof(likes_status),"%s",LocalizeText("TEXT_LIKES_UNAVAILABLE"));likes_loaded=true;return;}
  likes_status[0]=0;if(!before)like_row_count=0;
}
static void likes_collect(void){
  social_https_job* job=likes_job;if(!job||!InterlockedCompareExchange(&job->done,0,0))return;
  likes_job=NULL;likes_loaded=true;likes_more=false;struct mg_str body=mg_str_n(job->response?job->response:"",job->length);
  if(job->status!=200)snprintf(likes_status,sizeof(likes_status),"%s",LocalizeText("TEXT_LIKES_UNAVAILABLE"));
  else{
    for(int k=0;k<25&&like_row_count<LIKES_KEPT;k++){
      char path[40];snprintf(path,sizeof(path),"$.likes[%d].id",k);long id=mg_json_get_long(body,path,0);if(!id)break;
      like_row* row=&like_rows[like_row_count++];*row=(like_row){.id=(social_id)id};
      snprintf(path,sizeof(path),"$.likes[%d].user",k);row->user=(social_id)mg_json_get_long(body,path,0);
      snprintf(path,sizeof(path),"$.likes[%d].kind",k);row->kind=(int)mg_json_get_long(body,path,0);
      snprintf(path,sizeof(path),"$.likes[%d].place",k);row->place=(int)mg_json_get_long(body,path,0);
      snprintf(path,sizeof(path),"$.likes[%d].created",k);row->created=(time_t)mg_json_get_long(body,path,0);
      snprintf(path,sizeof(path),"$.likes[%d].handle",k);char* handle=mg_json_get_str(body,path);if(handle){snprintf(row->handle,sizeof(row->handle),"%s",handle);mg_free(handle);}
    }
    mg_json_get_bool(body,"$.more",&likes_more);if(like_row_count>=LIKES_KEPT)likes_more=false;
  }
  social_https_release(job);
}
static bool likes_loading(void){return likes_job!=NULL;}
#else
static void likes_fetch(social_id before){(void)before;snprintf(likes_status,sizeof(likes_status),"%s",LocalizeText("TEXT_LIKES_UNAVAILABLE"));likes_loaded=true;}
static void likes_collect(void){}
static bool likes_loading(void){return false;}
#endif
// What was liked and where, as the row says it after the name.
static const char* like_text(int kind,int place){
  return LocalizeText(kind==1?"TEXT_LIKED_SKIN":kind==2?"TEXT_LIKED_TAG":kind==3?(place==3?"TEXT_LIKED_ACHIEVEMENT_CHAT":"TEXT_LIKED_ACHIEVEMENT_RANKING"):"TEXT_LIKED_SCORE");
}
// Asks for the list afresh the next time it is drawn: when its chip is clicked.
static void likes_open(void){likes_wanted=true;}
static void likes_list(const social_snapshot* d){
  likes_collect();
  if(likes_wanted&&!likes_loading()){likes_wanted=false;likes_loaded=false;likes_fetch(0);}
  ui_social_begin_child("like_items",(ImVec2){0,0},0,0);
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_LIKES_HINT"));igPopTextWrapPos();
  char previous_day[24]="";
  for(int i=0;i<like_row_count;i++){
    const like_row* row=&like_rows[i];day_separator(row->created,previous_day);igPushID_Int((int)row->id);
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.10f,.12f,.14f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,8}));
    ui_social_begin_child("like_row",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);
    // A heart, then who (their handle opens their profile; Someone for those who keep their likes to themselves).
    {ImVec2 at;igGetCursorScreenPos(&at);float h=igGetTextLineHeight(),r=h*.24f;ImVec2 c={at.x+h*.5f,at.y+h*.42f};ImDrawList* draw=igGetWindowDrawList();const ImU32 pink=0xff9973ff;
      ImDrawList_AddCircleFilled(draw,(ImVec2){c.x-r*.95f,c.y},r,pink,12);ImDrawList_AddCircleFilled(draw,(ImVec2){c.x+r*.95f,c.y},r,pink,12);
      ImDrawList_AddTriangleFilled(draw,(ImVec2){c.x-r*1.9f,c.y+r*.35f},(ImVec2){c.x+r*1.9f,c.y+r*.35f},(ImVec2){c.x,c.y+r*2.3f},pink);igDummy((ImVec2){h,h});igSameLine(0,8);}
    if(row->user&&row->handle[0]){char who[48];snprintf(who,sizeof(who),LocalizeText("TEXT__05820957"),row->handle);
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.7f,1,1});
      if(social_get_profile(d,row->user)){user_link(d,row->user,who);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);}
      else{ImVec2 size;igCalcTextSize(&size,who,NULL,false,-1);if(igSelectable_Bool(who,false,0,size))open_profile(row->user);}
      igPopStyleColor(1);
    }else igTextColored((ImVec4){.75f,.78f,.82f,1},"%s",LocalizeText("TEXT_LIKES_SOMEONE"));
    igSameLine(0,6);igTextUnformatted(like_text(row->kind,row->place),NULL);
    char stamp[32];date_text(row->created,stamp,sizeof(stamp));ImVec2 size,room;igCalcTextSize(&size,stamp,NULL,false,-1);igSameLine(0,10);igGetContentRegionAvail(&room);if(room.x>size.x)igSetCursorPosX(igGetCursorPosX()+room.x-size.x);igTextDisabled("%s",stamp);
    igEndChild();igPopStyleVar(1);igPopStyleColor(1);igPopID();
  }
  if(likes_loading())igTextDisabled("%s",LocalizeText("TEXT_GIF_LOADING"));
  else if(likes_status[0])igTextDisabled("%s",likes_status);
  else if(likes_loaded&&!like_row_count){igDummy((ImVec2){0,24});centered_heading(LocalizeText("TEXT_LIKES_EMPTY"),(ImVec4){.65f,.7f,.75f,1});}
  else if(likes_more&&igButton(LocalizeLabel("TEXT_LIKES_MORE"),(ImVec2){-1,0}))likes_fetch(like_rows[like_row_count-1].id);
  igEndChild();
}
