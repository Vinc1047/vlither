// The Game Config Repository (backend config_repo.go, NEXT_FEATURE_SET_2.md C9, 2026-11-23): game configs players
// uploaded (one of their own presets, as a shared config) with a title, a description and up to five screenshots.
// A full-screen page like the Skin Repository and the Snake Tags: Back and the title, then search, sorting, Mine only
// and Upload (with how many the player may still share), then the cards side by side: the screenshots (arrows when
// there are more), the title, the author, the description, likes / dislikes and uses, and Save (a preset of the
// player's own, counted as a use) and Preview (the settings preview, nothing saved), Report, and Delete for the
// author and staff. Upload limits are the server's (permanent VIP 25, VIP 10, verified 3); a player who is not
// verified is asked to verify by email first. Opened from the Social window's button beside the other repositories
// (its New bubble: CONFIG_REPOSITORY, one for the whole new feature).
// The card's cogwheel (2026-11-24, for its author and staff): the author sets Public / Private and changes the
// screenshots (every change made in the editor, then Apply sends them all at once; the server allows one change every
// 10 minutes); the author and staff delete, asked to confirm first. Part of the feature's first release: covered by
// its one CONFIG_REPOSITORY bubble.
// Clicking a screenshot enlarges it (a dark lightbox over the page, the same arrows to step through them); clicking
// anywhere else on a card (highlighted while hovered) opens the config full-screen: its screenshots on top, its
// details and buttons, then the settings it sets (config_diff.inc) beside the player's own (2026-11-24).
// Included by social_ui.c.
#define CONFIG_REPO_KEY "CONFIG_REPOSITORY"
#define CONFIG_REPO_READ_KEY "CONFIG_REPO_READ_MORE"
#define CONFIG_REPO_EDIT_KEY "CONFIG_REPO_EDIT_DETAILS"
#define CONFIG_REPO_SHARE_KEY "CONFIG_REPO_SHARE"
#define CONFIG_REPO_DESCRIPTION_BYTES (500*4+1)
#define CONFIG_REPO_PREVIEW_PIXELS 1440
#define CONFIG_REPO_FLASH_SECONDS 2.4
#define CONFIG_REPO_MAX 600
#define CONFIG_REPO_SHOT_BYTES (1536*1024)
typedef struct config_repo_item { social_id id, author; char title[64], description[CONFIG_REPO_DESCRIPTION_BYTES], hash[65], shots[5][72]; int shot_count, likes, dislikes, uses, my_vote, reports; time_t created, shots_next; bool private_item; } config_repo_item;
static struct {
  bool open, loaded, mine_only, upload_open, verify_ask; int sort, limit, used, count, shown_shot[CONFIG_REPO_MAX]; double asked; char search[64];
  config_repo_item items[CONFIG_REPO_MAX];
  // The upload form: a preset of the player's own, title, description and screenshots (base64 of the files).
  int preset; char title[49], description[CONFIG_REPO_DESCRIPTION_BYTES]; char* shots[5]; int shot_count; bool sending;
  int preview_pixels;
  social_id edit_item, share_item, share_recipient;
  bool edit_requested, share_requested, edit_sending;
  int share_destination;
  char edit_title[49], edit_description[CONFIG_REPO_DESCRIPTION_BYTES], share_search[64];
  bool share_search_started;
  double share_search_at;
  float list_scroll, detail_scroll;
  bool restore_list, restore_detail, preview_pending;
  social_id last_visited;
  double flash_until;
  social_id report_item; char report_reason[201]; social_id delete_item;
  // The screenshot editor: each entry a screenshot the config keeps (its id) or a new one (base64 of the file).
  social_id shots_item; bool shots_open, shots_changed; int shots_count; char shots_kept[5][72]; char* shots_new[5];
  // The hovered card (from the frame before), the enlarged screenshot's config, and the config opened full-screen with
  // its settings (fetched by hash, made ready like a loaded preset: settings_preset_from_shared).
  social_id hover_id, lightbox_id, detail_id; bool lightbox_open, detail_only_mine, detail_failed; user_settings* detail_settings; char detail_hash[65];
  social_https_job* list_job; social_https_job* upload_job; social_https_job* shots_job; social_https_job* detail_job; social_https_job* edit_job;
} config_repo={.preset=-1,.preview_pixels=CONFIG_REPO_PREVIEW_PIXELS};
enum { CONFIG_SORT_NEWEST, CONFIG_SORT_LIKED, CONFIG_SORT_USED, CONFIG_SORT_NAME, CONFIG_SORTS };

static void config_repo_shots_close(void){
  for(int i=0;i<5;i++){free(config_repo.shots_new[i]);config_repo.shots_new[i]=NULL;}config_repo.shots_count=0;config_repo.shots_item=0;config_repo.shots_open=false;config_repo.shots_changed=false;
}
static void config_repo_shots_edit(const config_repo_item* x){
  config_repo_shots_close();config_repo.shots_item=x->id;config_repo.shots_count=x->shot_count;
  for(int i=0;i<x->shot_count;i++)snprintf(config_repo.shots_kept[i],sizeof(config_repo.shots_kept[i]),"%s",x->shots[i]);
  config_repo.shots_open=true;
}
static config_repo_item* config_repo_find(social_id id){
  for(int i=0;i<config_repo.count;i++)if(config_repo.items[i].id==id)return &config_repo.items[i];
  return NULL;
}

static const char* config_repo_discovery(bool can_edit){
  if(!ui_settings_seen(CONFIG_REPO_KEY))return CONFIG_REPO_KEY;
  if(!ui_settings_seen(CONFIG_REPO_SHARE_KEY))return CONFIG_REPO_SHARE_KEY;
  if(!ui_settings_seen(CONFIG_REPO_READ_KEY))return CONFIG_REPO_READ_KEY;
  if(can_edit&&!ui_settings_seen(CONFIG_REPO_EDIT_KEY))return CONFIG_REPO_EDIT_KEY;
  return NULL;
}

static void config_repo_item_bubble(const char* key){
  static int frames[3];
  int* frame=&frames[!strcmp(key,CONFIG_REPO_EDIT_KEY)?0:!strcmp(key,CONFIG_REPO_SHARE_KEY)?1:2];
  if(ui_settings_seen(key)||!igIsItemVisible()||*frame==igGetFrameCount())return;
  *frame=igGetFrameCount();
  ImVec2 lo,hi;
  igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width(),lo.y-8,12,key);
}

static void config_repo_parse(const char* json,size_t length){
  struct mg_str body=mg_str_n(json,length),list=mg_json_get_tok(body,"$.items"),item;
  long preview_pixels=mg_json_get_long(body,"$.previewPixels",CONFIG_REPO_PREVIEW_PIXELS);
  config_repo.preview_pixels=preview_pixels>=480&&preview_pixels<=1920?(int)preview_pixels:CONFIG_REPO_PREVIEW_PIXELS;
  config_repo.limit=(int)mg_json_get_long(body,"$.limit",0);config_repo.used=(int)mg_json_get_long(body,"$.used",0);int n=0;
  if(list.len)for(size_t next=0;n<CONFIG_REPO_MAX&&(next=mg_json_next(list,next,NULL,&item))>0;){
    config_repo_item* x=&config_repo.items[n];memset(x,0,sizeof(*x));char* v;
    x->id=(social_id)mg_json_get_long(item,"$.id",0);x->author=(social_id)mg_json_get_long(item,"$.author",0);x->created=(time_t)mg_json_get_long(item,"$.created",0);
    x->likes=(int)mg_json_get_long(item,"$.likes",0);x->dislikes=(int)mg_json_get_long(item,"$.dislikes",0);x->uses=(int)mg_json_get_long(item,"$.uses",0);
    x->my_vote=(int)mg_json_get_long(item,"$.myVote",0);x->reports=(int)mg_json_get_long(item,"$.reports",0);x->shots_next=(time_t)mg_json_get_long(item,"$.shotsNext",0);mg_json_get_bool(item,"$.private",&x->private_item);
    if((v=mg_json_get_str(item,"$.title"))){snprintf(x->title,sizeof(x->title),"%s",v);mg_free(v);}
    if((v=mg_json_get_str(item,"$.description"))){snprintf(x->description,sizeof(x->description),"%s",v);mg_free(v);}
    if((v=mg_json_get_str(item,"$.hash"))){snprintf(x->hash,sizeof(x->hash),"%s",v);mg_free(v);}
    struct mg_str shots=mg_json_get_tok(item,"$.shots"),shot;
    if(shots.len)for(size_t k=0;x->shot_count<5&&(k=mg_json_next(shots,k,NULL,&shot))>0;){char* id=mg_json_get_str(shot,"$");if(id&&strlen(id)<sizeof(x->shots[0]))snprintf(x->shots[x->shot_count++],sizeof(x->shots[0]),"%s",id);mg_free(id);}
    if(x->id&&x->hash[0]){if(config_repo.shown_shot[n]>=x->shot_count)config_repo.shown_shot[n]=0;n++;}
  }
  config_repo.count=n;config_repo.loaded=true;
}
static void config_repo_refresh(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(config_repo.list_job||!service.session.token[0])return;char url[512];
  if(social_remote_address(&service,"/v1/config-repo",url,sizeof(url))){config_repo.list_job=social_https_begin(url,service.session.token,NULL);config_repo.asked=igGetTime();}
#endif
}
static void config_repo_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(config_repo.list_job&&InterlockedCompareExchange(&config_repo.list_job->done,0,0)){social_https_job* j=config_repo.list_job;config_repo.list_job=NULL;
    if(j->status==200&&j->response)config_repo_parse(j->response,j->length);social_https_release(j);}
  if(config_repo.upload_job&&InterlockedCompareExchange(&config_repo.upload_job->done,0,0)){social_https_job* j=config_repo.upload_job;config_repo.upload_job=NULL;config_repo.sending=false;
    if(j->status==200){show_toast(LocalizeText("TEXT_CONFIG_REPO_UPLOADED"),false);config_repo.upload_open=false;for(int i=0;i<config_repo.shot_count;i++){free(config_repo.shots[i]);config_repo.shots[i]=NULL;}config_repo.shot_count=0;config_repo.title[0]=config_repo.description[0]=0;config_repo.preset=-1;config_repo_refresh();}
    else{char* error=j->response?mg_json_get_str(mg_str_n(j->response,j->length),"$.error"):NULL;show_toast(error?error:LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),true);mg_free(error);}
    social_https_release(j);}
  if(config_repo.edit_job&&InterlockedCompareExchange(&config_repo.edit_job->done,0,0)){
    social_https_job* j=config_repo.edit_job;
    config_repo.edit_job=NULL;config_repo.edit_sending=false;
    struct mg_str body=j->response?mg_str_n(j->response,j->length):mg_str("");
    if(j->status==200){
      config_repo_item* x=config_repo_find(config_repo.edit_item);
      char* title=mg_json_get_str(body,"$.title");
      char* description=mg_json_get_str(body,"$.description");
      if(x&&title&&description){
        snprintf(x->title,sizeof(x->title),"%s",title);
        snprintf(x->description,sizeof(x->description),"%s",description);
      }
      mg_free(title);mg_free(description);
      config_repo.edit_item=0;
      // A list request made before the edit can still contain the old description.
      if(config_repo.list_job){social_https_release(config_repo.list_job);config_repo.list_job=NULL;}
      config_repo_refresh();
      show_toast(LocalizeText("TEXT_CONFIG_REPO_DETAILS_SAVED"),false);
    }else{
      char* error=mg_json_get_str(body,"$.error");
      show_toast(error?error:LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),true);
      mg_free(error);
    }
    social_https_release(j);
  }
  if(config_repo.shots_job&&InterlockedCompareExchange(&config_repo.shots_job->done,0,0)){social_https_job* j=config_repo.shots_job;config_repo.shots_job=NULL;
    if(j->status==200){show_toast(LocalizeText("TEXT_CONFIG_REPO_SHOTS_SAVED"),false);config_repo_shots_close();config_repo_refresh();}
    else{struct mg_str body=j->response?mg_str_n(j->response,j->length):mg_str("");long next=mg_json_get_long(body,"$.next",0);
      if(next)for(int i=0;i<config_repo.count;i++)if(config_repo.items[i].id==config_repo.shots_item)config_repo.items[i].shots_next=(time_t)next;
      char* error=j->response?mg_json_get_str(body,"$.error"):NULL;show_toast(error?error:LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),true);mg_free(error);}
    social_https_release(j);}
#endif
}
// The full-screen view of a config: its settings asked for once per config opened.
static void config_repo_detail_open(const config_repo_item* x){
  config_repo.last_visited=x->id;
  config_repo.detail_id=x->id;
  config_repo.detail_scroll=0;config_repo.restore_detail=true;
  if(!strcmp(config_repo.detail_hash,x->hash)&&(config_repo.detail_settings||!config_repo.detail_failed))return;
  config_repo.detail_failed=false;
  free(config_repo.detail_settings);config_repo.detail_settings=NULL;snprintf(config_repo.detail_hash,sizeof(config_repo.detail_hash),"%s",x->hash);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(config_repo.detail_job){social_https_release(config_repo.detail_job);config_repo.detail_job=NULL;}
  char path[128],url[512];snprintf(path,sizeof(path),"/v1/config?h=%s",x->hash);
  if(social_remote_address(&service,path,url,sizeof(url)))config_repo.detail_job=social_https_begin(url,ui_social_token(),NULL);
  config_repo.detail_failed=config_repo.detail_job==NULL;
#else
  config_repo.detail_failed=true;
#endif
}
static void config_repo_detail_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!config_repo.detail_job||!InterlockedCompareExchange(&config_repo.detail_job->done,0,0))return;social_https_job* j=config_repo.detail_job;config_repo.detail_job=NULL;
  user_settings* shared=malloc(sizeof(user_settings));user_settings* ready=malloc(sizeof(user_settings));
  if(shared&&ready&&social_env&&j->status==200&&j->response&&share_config_decode(j->response,j->length,shared)){settings_preset_from_shared(shared,&social_env->usr->usrs,ready);config_repo.detail_settings=ready;ready=NULL;}
  else config_repo.detail_failed=true;
  free(shared);free(ready);social_https_release(j);
#endif
}
static void config_repo_back_to_list(void){
  config_repo.detail_id=0;
  config_repo.restore_list=true;
  config_repo.flash_until=igGetTime()+CONFIG_REPO_FLASH_SECONDS;
}

static void config_repo_edit_apply(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(config_repo.edit_job||!config_repo.edit_item)return;
  cd_buf body={0};
  char id[48];
  snprintf(id,sizeof(id),"{\"id\":%u,\"title\":",(unsigned)config_repo.edit_item);
  cd_text(&body,id);
  cd_string(&body,config_repo.edit_title);
  cd_text(&body,",\"description\":");
  cd_string(&body,config_repo.edit_description);
  cd_text(&body,"}");
  char url[512];
  if(!body.failed&&social_remote_address(&service,"/v1/config-repo/details",url,sizeof(url)))
    config_repo.edit_job=social_https_begin(url,service.session.token,body.text);
  config_repo.edit_sending=config_repo.edit_job!=NULL;
  if(!config_repo.edit_sending)show_toast(LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),true);
  free(body.text);
#endif
}

// Sends every change of the screenshot editor at once: {"id":…,"shots":["<kept id>"|"<base64>",…]}.
static void config_repo_shots_apply(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(config_repo.shots_job||!config_repo.shots_item)return;
  cd_buf b={0};char head[48];snprintf(head,sizeof(head),"{\"id\":%u,\"shots\":[",(unsigned)config_repo.shots_item);cd_text(&b,head);
  for(int i=0;i<config_repo.shots_count;i++){if(i)cd_text(&b,",");cd_text(&b,"\"");cd_text(&b,config_repo.shots_new[i]?config_repo.shots_new[i]:config_repo.shots_kept[i]);cd_text(&b,"\"");}cd_text(&b,"]}");
  char url[512];if(!b.failed&&social_remote_address(&service,"/v1/config-repo/shots",url,sizeof(url)))config_repo.shots_job=social_https_begin(url,service.session.token,b.text);
  free(b.text);
#endif
}
static void config_repo_upload(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(config_repo.upload_job||config_repo.preset<0)return;user_settings* clean=malloc(sizeof(user_settings));if(!clean)return;
  if(!settings_preset_shareable(config_repo.preset,clean)){free(clean);show_toast(LocalizeText("TEXT_SHARE_CONFIG_FAILED"),true);return;}
  char hash[65];char* settings=share_config_json(clean,hash);free(clean);if(!settings)return;
  // {"title":…,"description":…,"settings":"<the preset's JSON>","shots":["<base64>",…]}
  cd_buf b={0};cd_text(&b,"{\"title\":");cd_string(&b,config_repo.title);cd_text(&b,",\"description\":");cd_string(&b,config_repo.description);
  cd_text(&b,",\"settings\":");cd_string(&b,settings);cd_text(&b,",\"shots\":[");for(int i=0;i<config_repo.shot_count;i++){if(i)cd_text(&b,",");cd_text(&b,"\"");cd_text(&b,config_repo.shots[i]);cd_text(&b,"\"");}cd_text(&b,"]}");
  mg_free(settings);char url[512];
  if(!b.failed&&social_remote_address(&service,"/v1/config-repo/upload",url,sizeof(url))){config_repo.upload_job=social_https_begin(url,service.session.token,b.text);config_repo.sending=config_repo.upload_job!=NULL;}
  free(b.text);
#endif
}
static bool config_repo_matches(const social_snapshot* d,const config_repo_item* x){
  if(config_repo.mine_only&&x->author!=d->self_id)return false;
  return !config_repo.search[0]||contains_case_insensitive(x->title,config_repo.search)||contains_case_insensitive(x->description,config_repo.search)||contains_case_insensitive(name_of(d,x->author),config_repo.search);
}
static int config_repo_order_key;
static int config_repo_order(const void* a,const void* b){
  const config_repo_item* x=&config_repo.items[*(const int*)a],*y=&config_repo.items[*(const int*)b];int by=0;
  if(config_repo_order_key==CONFIG_SORT_LIKED)by=(y->likes-y->dislikes)-(x->likes-x->dislikes);
  else if(config_repo_order_key==CONFIG_SORT_USED)by=y->uses-x->uses;
  else if(config_repo_order_key==CONFIG_SORT_NAME){by=strcasecmp(x->title,y->title);}
  if(by)return by;return x->created>y->created?-1:x->created<y->created;
}
// The screenshots: the one shown fills the box (kept in proportion), arrows step through them.
static void config_repo_shots(int index,const config_repo_item* x,float width,float height,bool enlarge){
  ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+width,at.y+height};ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,end,0xff1a1612,6,0);
  if(!x->shot_count){const char* none=LocalizeText("TEXT_CONFIG_REPO_NO_SHOTS");ImVec2 size;igCalcTextSize(&size,none,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+(width-size.x)*.5f,at.y+(height-size.y)*.5f},0xff8a8a8a,none,NULL);igDummy((ImVec2){width,height});return;}
  int shown=config_repo.shown_shot[index]%x->shot_count;
  if(igIsRectVisible_Vec2(at,end)){char path[160];snprintf(path,sizeof(path),"/v1/config-repo/shot?id=%s",x->shots[shown]);chat_picture* p=chat_picture_get_path(x->shots[shown],path,config_repo.preview_pixels);
    if(p&&p->state==3&&p->w>0&&p->h>0){float scale=fminf(width/p->w,height/p->h);float w=p->w*scale,h=p->h*scale;ImVec2 lo={at.x+(width-w)*.5f,at.y+(height-h)*.5f};
      picture_atlas_draw_cached(draw,p->pixels,p->w,p->h,lo,(ImVec2){lo.x+w,lo.y+h},6,&p->hashes[0]);}
    else{const char* text=LocalizeText(p&&p->state==4?"TEXT_CHAT_IMAGE_FAILED":"TEXT_LOADING");ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+(width-size.x)*.5f,at.y+(height-size.y)*.5f},0xff8a8a8a,text,NULL);}}
  // The picture itself enlarges (the arrows drawn after it take their own clicks).
  if(enlarge){igSetNextItemAllowOverlap();if(igInvisibleButton("##shot_view",(ImVec2){width,height},0)){config_repo.lightbox_id=x->id;config_repo.lightbox_open=true;}
    if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);ImDrawList_AddRect(draw,at,end,0x90ffffff,6,0,1.5f);igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_ENLARGE"));}}
  else igDummy((ImVec2){width,height});
  if(x->shot_count>1){ImVec2 back;igGetCursorScreenPos(&back);float side=igGetFrameHeight();
    igSetCursorScreenPos((ImVec2){at.x+4,at.y+(height-side)*.5f});if(ui_social_icon_button("##shot_prev",0xea40,(ImVec2){side,side}))config_repo.shown_shot[index]=(shown+x->shot_count-1)%x->shot_count;
    igSetCursorScreenPos((ImVec2){end.x-side-4,at.y+(height-side)*.5f});if(ui_social_icon_button("##shot_next",0xea3c,(ImVec2){side,side}))config_repo.shown_shot[index]=(shown+1)%x->shot_count;
    char count[16];snprintf(count,sizeof(count),"%d / %d",shown+1,x->shot_count);ImVec2 size;igCalcTextSize(&size,count,NULL,false,-1);
    ImDrawList_AddRectFilled(draw,(ImVec2){end.x-size.x-14,end.y-size.y-8},(ImVec2){end.x-4,end.y-4},0xb0000000,4,0);ImDrawList_AddText_Vec2(draw,(ImVec2){end.x-size.x-9,end.y-size.y-6},0xffffffff,count,NULL);
    igSetCursorScreenPos(back);}
}
// The card's (and the full-screen view's) details and buttons: author, description, uses, Save and Preview, the
// cogwheel or Report, and the likes at the right.
static void config_repo_description(const config_repo_item* x,bool compact){
  if(!x->description[0])return;
  const char* start=x->description;
  const char* end=start+strlen(start);
  const char* cut=end;
  ImVec2 room, text_size;
  igGetContentRegionAvail(&room);
  float width=fmaxf(1,room.x),line=igGetTextLineHeight();
  igCalcTextSize(&text_size,start,end,false,width);
  if(compact&&text_size.y>4*line){
    cut=start;
    for(int row=0;row<4&&cut<end;row++){
      const char* newline=memchr(cut,'\n',(size_t)(end-cut));
      const char* line_end=newline?newline:end;
      const char* wrapped=ImFont_CalcWordWrapPosition(igGetFont(),igGetFontSize(),cut,line_end,width);
      cut=wrapped;
      if(row<3){
        while(cut<line_end&&(*cut==' '||*cut=='\t'))cut++;
        if(cut==line_end&&newline)cut++;
      }
    }
  }
  igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[ImGuiCol_TextDisabled]);
  igPushTextWrapPos(0);
  igTextUnformatted(start,cut);
  igPopTextWrapPos();
  igPopStyleColor(1);
  if(cut<end){
    if(igSmallButton(LocalizeLabel("TEXT_CONFIG_REPO_READ_MORE"))){
      config_repo_detail_open(x);
      ui_settings_mark_seen(CONFIG_REPO_READ_KEY);
    }
    config_repo_item_bubble(CONFIG_REPO_READ_KEY);
  }
}

static void config_repo_details(const social_snapshot* d,int index,bool compact){
  const config_repo_item* x=&config_repo.items[index];const social_profile* me=social_get_profile(d,d->self_id);bool mine=x->author==d->self_id,staff=me&&me->community_role>=2;ImVec2 room;
  igTextDisabled("%s",LocalizeText("TEXT_SKIN_CARD_BY"));igSameLine(0,4);user_link(d,x->author,name_of(d,x->author));
  if(mine&&x->private_item){igSameLine(0,8);igTextColored((ImVec4){1,.8f,.35f,1},"%s",LocalizeText("TEXT_CONFIG_REPO_PRIVATE"));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_PRIVATE_TIP"));}
  if(staff&&x->reports){igSameLine(0,8);igTextColored((ImVec4){1,.5f,.3f,1},LocalizeText("TEXT_CONFIG_REPO_REPORTED"),x->reports);}
  config_repo_description(x,compact);
  char uses[48];snprintf(uses,sizeof(uses),LocalizeText(x->uses==1?"TEXT_SKIN_CARD_USER":"TEXT_SKIN_CARD_USERS"),x->uses);igTextDisabled("%s",uses);
  // Save and Preview (as a shared config card), then Report / Delete; likes small at the right.
  bool busy=false,playing=social_env&&social_env->usr->gdata.conn!=DISCONNECTED;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  busy=share_fetch_job!=NULL;
#endif
  const char* save=LocalizeLabel("TEXT_CONFIG_CARD_SAVE");
  const char* preview=LocalizeLabel("TEXT_CONFIG_CARD_PREVIEW");
  const char* share=LocalizeLabel("TEXT_SHARE_ACTION");
  int icons=(mine||staff)+!mine;
  center_row(action_width(save)+action_width(preview)+action_width(share)+icons*igGetFrameHeight()+
             (2+icons)*igGetStyle()->ItemSpacing.x);
  igBeginDisabled(busy);
  if(colored_action(save,true)){share_fetch_start(x->hash,x->title,1);if(!mine)run((social_command){.action=SOCIAL_CONFIG_REPO_USE,.item_id=x->id});}
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CONFIG_CARD_SAVE_TIP"));
  igSameLine(0,-1);igBeginDisabled(playing);
  if(igButton(preview,(ImVec2){0,0})){
    share_fetch_start(x->hash,x->title,3);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    config_repo.preview_pending=share_fetch_job!=NULL;
#endif
    config_repo.last_visited=x->id;
  }
  igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(playing?"TEXT_CONFIG_CARD_PREVIEW_IN_GAME":"TEXT_CONFIG_CARD_PREVIEW_TIP"));
  igEndDisabled();
  igSameLine(0,-1);
  igBeginDisabled(x->private_item||!d->available);
  if(igButton(share,(ImVec2){0,0})){
    config_repo.share_item=x->id;
    config_repo.share_destination=0;
    config_repo.share_recipient=0;
    config_repo.share_search[0]=0;
    config_repo.share_requested=true;
    ui_settings_mark_seen(CONFIG_REPO_SHARE_KEY);
  }
  if(x->private_item&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_SHARE_PRIVATE"));
  igEndDisabled();
  if(!x->private_item)config_repo_item_bubble(CONFIG_REPO_SHARE_KEY);
  // The cogwheel (author and staff): visibility and editing for the author, Delete for both.
  if(mine||staff){igSameLine(0,-1);if(ui_social_icon_button("##config_cog",0xe994,(ImVec2){igGetFrameHeight(),igGetFrameHeight()}))igOpenPopup_Str("##config_cog_menu",0);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_MANAGE"));
    if(mine&&!igIsPopupOpen_Str("##config_cog_menu",0))config_repo_item_bubble(CONFIG_REPO_EDIT_KEY);
    if(igBeginPopup("##config_cog_menu",0)){
      if(mine){igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_VISIBILITY"));
        for(int v=0;v<2;v++){bool on=x->private_item==(v==1);if(igSelectable_Bool(LocalizeLabel(v?"TEXT_CONFIG_REPO_PRIVATE":"TEXT_CONFIG_REPO_PUBLIC"),on,0,(ImVec2){0,0})&&!on&&run((social_command){.action=SOCIAL_CONFIG_REPO_PRIVACY,.item_id=x->id,.value=v}))config_repo.items[index].private_item=v==1;
          if(v&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_PRIVATE_TIP"));}
        igSeparator();
        igBeginDisabled(config_repo.edit_sending);
        if(igSelectable_Bool(LocalizeLabel("TEXT_CONFIG_REPO_EDIT_DETAILS"),false,0,(ImVec2){0,0})){
          config_repo.edit_item=x->id;
          snprintf(config_repo.edit_title,sizeof(config_repo.edit_title),"%s",x->title);
          snprintf(config_repo.edit_description,sizeof(config_repo.edit_description),"%s",x->description);
          config_repo.edit_requested=true;
          ui_settings_mark_seen(CONFIG_REPO_EDIT_KEY);
        }
        igEndDisabled();
        config_repo_item_bubble(CONFIG_REPO_EDIT_KEY);
        if(igSelectable_Bool(LocalizeLabel("TEXT_CONFIG_REPO_EDIT_SHOTS"),false,0,(ImVec2){0,0}))config_repo_shots_edit(x);igSeparator();}
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.4f,1});if(igSelectable_Bool(LocalizeLabel("TEXT_CONFIG_REPO_DELETE"),false,0,(ImVec2){0,0}))config_repo.delete_item=x->id;igPopStyleColor(1);
      igEndPopup();}}
  if(!mine){igSameLine(0,-1);if(ui_social_icon_button("##config_report",0xea07,(ImVec2){igGetFrameHeight(),igGetFrameHeight()})){config_repo.report_item=x->id;config_repo.report_reason[0]=0;}if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_REPORT_B6CE788D"));}
  {char like[48],dislike[48];snprintf(like,sizeof(like),"+ %d###like",x->likes);snprintf(dislike,sizeof(dislike),"- %d###dislike",x->dislikes);
    float small=igGetFontSize()*.82f;igPushFont(igGetFont(),small);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){6,1});
    ImVec2 a,b;igCalcTextSize(&a,like,NULL,true,-1);igCalcTextSize(&b,dislike,NULL,true,-1);float pair=a.x+b.x+28;igGetContentRegionAvail(&room);if(room.x>pair)igSetCursorPosX(igGetCursorPosX()+room.x-pair);
    bool allowed=!mine&&self_verified(d)&&d->available;igBeginDisabled(!allowed);
    skin_vote_width=0;if(skin_vote_button(like,true,x->my_vote==1)){config_repo_item* w=&config_repo.items[index];int value=w->my_vote==1?0:1;if(w->my_vote==1)w->likes--;else{if(w->my_vote==-1)w->dislikes--;w->likes++;}w->my_vote=value;run((social_command){.action=SOCIAL_CONFIG_REPO_VOTE,.item_id=x->id,.value=value});}
    igSameLine(0,4);if(skin_vote_button(dislike,false,x->my_vote==-1)){config_repo_item* w=&config_repo.items[index];int value=w->my_vote==-1?0:-1;if(w->my_vote==-1)w->dislikes--;else{if(w->my_vote==1)w->likes--;w->dislikes++;}w->my_vote=value;run((social_command){.action=SOCIAL_CONFIG_REPO_VOTE,.item_id=x->id,.value=value});}
    igEndDisabled();igPopStyleVar(1);igPopFont();}
}
static void config_repo_card(const social_snapshot* d,int index,float width){
  const config_repo_item* x=&config_repo.items[index];bool lit=config_repo.hover_id==x->id;
  igPushID_Int((int)x->id);igPushStyleColor_Vec4(ImGuiCol_ChildBg,lit?(ImVec4){.12f,.15f,.2f,1}:(ImVec4){.09f,.11f,.14f,1});igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);
  ui_social_begin_child("##config_card",(ImVec2){width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  ImVec2 room;igGetContentRegionAvail(&room);config_repo_shots(index,x,room.x,room.x*9/16,true);
  igTextColored((ImVec4){.55f,.85f,1,1},"%s",x->title);
  config_repo_details(d,index,true);
  // A click on the card itself (not on one of its buttons, links or the picture) opens it full-screen.
  bool hovered=igIsWindowHovered(ImGuiHoveredFlags_ChildWindows),on_item=igIsAnyItemHovered();
  if(hovered&&!on_item&&igIsMouseClicked_Bool(0,false))config_repo_detail_open(x);
  igEndChild();
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  if(hovered){config_repo.hover_id=x->id;ImDrawList_AddRect(igGetWindowDrawList(),lo,hi,0xffffc062,8,0,2);if(!on_item)igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_OPEN_TIP"));}
  else if(lit)config_repo.hover_id=0;
  if(config_repo.last_visited==x->id&&igGetTime()<config_repo.flash_until){
    ImDrawList_AddRect(igGetWindowDrawList(),lo,hi,0xff70df80,8,0,2.5f);
    if(config_repo.restore_list&&!igIsItemVisible())igSetScrollHereY(.5f);
  }
  igPopStyleVar(1);igPopStyleColor(1);igPopID();
}
// The lightbox: the screenshot as large as the screen allows over a dimmed page, the same arrows, a click outside the
// picture or Escape closes it.
static void config_repo_lightbox(void){
  if(config_repo.lightbox_open&&!igIsPopupOpen_Str("##config_repo_lightbox",0)){igOpenPopup_Str("##config_repo_lightbox",0);config_repo.lightbox_open=false;}
  ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos(v->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(v->WorkSize,ImGuiCond_Always);
  igPushStyleColor_Vec4(ImGuiCol_PopupBg,(ImVec4){0,0,0,.82f});igPushStyleColor_Vec4(ImGuiCol_ModalWindowDimBg,(ImVec4){0,0,0,.4f});
  bool shown=igBeginPopupModal("##config_repo_lightbox",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
  igPopStyleColor(2);if(!shown)return;
  int index=-1;for(int i=0;i<config_repo.count;i++)if(config_repo.items[i].id==config_repo.lightbox_id)index=i;
  if(index<0||!config_repo.items[index].shot_count||igIsKeyPressed_Bool(ImGuiKey_Escape,false)){config_repo.lightbox_id=0;igCloseCurrentPopup();igEndPopup();return;}
  const config_repo_item* x=&config_repo.items[index];
  float w=v->WorkSize.x*.9f,h=v->WorkSize.y*.86f;if(w>h*16/9)w=h*16/9;else h=w*9/16;
  igSetCursorScreenPos((ImVec2){v->WorkPos.x+(v->WorkSize.x-w)*.5f,v->WorkPos.y+(v->WorkSize.y-h)*.5f});
  ImVec2 at;igGetCursorScreenPos(&at);config_repo_shots(index,x,w,h,false);
  igSetCursorScreenPos((ImVec2){at.x,at.y-igGetTextLineHeightWithSpacing()-4});igTextColored((ImVec4){.55f,.85f,1,1},"%s",x->title);
  float side=igGetFrameHeight()*1.2f;igSetCursorScreenPos((ImVec2){v->WorkPos.x+v->WorkSize.x-side-16,v->WorkPos.y+16});
  bool close=ui_social_icon_button("##lightbox_close",0xea0f,(ImVec2){side,side});if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLOSE_7D9EB7AC"));
  if(x->shot_count>1){int shown_at=config_repo.shown_shot[index]%x->shot_count;
    if(igIsKeyPressed_Bool(ImGuiKey_LeftArrow,false))config_repo.shown_shot[index]=(shown_at+x->shot_count-1)%x->shot_count;
    if(igIsKeyPressed_Bool(ImGuiKey_RightArrow,false))config_repo.shown_shot[index]=(shown_at+1)%x->shot_count;}
  ImVec2 mouse;igGetMousePos(&mouse);bool inside=mouse.x>=at.x&&mouse.x<=at.x+w&&mouse.y>=at.y&&mouse.y<=at.y+h;
  if(close||(!inside&&!igIsAnyItemHovered()&&igIsMouseClicked_Bool(0,false))){config_repo.lightbox_id=0;igCloseCurrentPopup();}
  igEndPopup();
}
// The full-screen view of one config: Back, its screenshots large on top, its details and buttons, then the settings
// it sets beside the player's own.
static void config_repo_detail(const social_snapshot* d){
  config_repo_detail_poll();
  int index=-1;for(int i=0;i<config_repo.count;i++)if(config_repo.items[i].id==config_repo.detail_id)index=i;
  if(index<0){config_repo_back_to_list();return;}
  const config_repo_item* x=&config_repo.items[index];
  if(config_repo.restore_detail){
    igSetNextWindowScroll((ImVec2){0,config_repo.detail_scroll});
    config_repo.restore_detail=false;
  }
  ui_social_begin_child("##config_detail",(ImVec2){0,0},0,0);
  config_repo.detail_scroll=igGetScrollY();
  igPushID_Int((int)x->id);
  ImVec2 room;igGetContentRegionAvail(&room);ImGuiViewport* v=igGetMainViewport();
  float w=fminf(room.x,980),h=w*9/16;if(h>v->WorkSize.y*.5f){h=v->WorkSize.y*.5f;w=h*16/9;}
  igSetCursorPosX(igGetCursorPosX()+(room.x-w)*.5f);config_repo_shots(index,x,w,h,true);
  igDummy((ImVec2){0,6});
  float column=fminf(room.x,980);igSetCursorPosX(igGetCursorPosX()+(room.x-column)*.5f);
  ui_social_begin_child("##config_detail_body",(ImVec2){column,0},ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar);
  igPushFont(igGetFont(),igGetFontSize()*1.25f);igTextColored((ImVec4){.55f,.85f,1,1},"%s",x->title);igPopFont();
  config_repo_details(d,index,false);
  igDummy((ImVec2){0,8});igSeparatorText(LocalizeText("TEXT_CONFIG_DIFF_TITLE"));
  if(config_repo.detail_settings&&social_env){
    igCheckbox(LocalizeLabel("TEXT_CONFIG_DIFF_ONLY_MINE"),&config_repo.detail_only_mine);
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CONFIG_DIFF_LEGEND"));igPopTextWrapPos();
    ImVec2 count_at;igGetCursorPos(&count_at);igDummy((ImVec2){0,igGetTextLineHeightWithSpacing()});
    int differ=config_diff_table(config_repo.detail_settings,&social_env->usr->usrs,config_repo.detail_only_mine);
    ImVec2 back;igGetCursorPos(&back);igSetCursorPos(count_at);
    char count[96];if(differ==1)snprintf(count,sizeof(count),"%s",LocalizeText("TEXT_CONFIG_DIFF_COUNT_ONE"));else if(differ)snprintf(count,sizeof(count),LocalizeText("TEXT_CONFIG_DIFF_COUNT"),differ);else snprintf(count,sizeof(count),"%s",LocalizeText("TEXT_CONFIG_DIFF_SAME"));
    igTextColored(differ?(ImVec4){1,.75f,.35f,1}:(ImVec4){.45f,.95f,.6f,1},"%s",count);igSetCursorPos(back);
  }
  else igTextDisabled("%s",LocalizeText(config_repo.detail_failed?"TEXT_CONFIG_DIFF_FAILED":"TEXT_CONFIG_DIFF_LOADING"));
  igDummy((ImVec2){0,12});
  igEndChild();igPopID();igEndChild();
}
// The upload form, in a popup over the page.
static void config_repo_upload_popup(const social_snapshot* d){
  if(config_repo.upload_open&&!igIsPopupOpen_Str("##config_repo_upload",0)){igOpenPopup_Str("##config_repo_upload",0);settings_presets_refresh();}
  ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSizeConstraints((ImVec2){520,0},(ImVec2){520,igGetMainViewport()->WorkSize.y-60},NULL,NULL);
  if(!ui_glow_popup_begin("##config_repo_upload",ImGuiWindowFlags_NoTitleBar)){config_repo.upload_open=false;return;}
  ui_glow_popup_text(LocalizeText("TEXT_CONFIG_REPO_UPLOAD_TITLE"),(ImVec4){.4f,.9f,.55f,1});
  char left[96];snprintf(left,sizeof(left),LocalizeText("TEXT_CONFIG_REPO_LIMIT"),config_repo.used,config_repo.limit);ui_glow_popup_text(left,(ImVec4){.65f,.7f,.75f,1});
  igTextDisabled("%s",LocalizeText("TEXT_SHARE_CONFIG_PICK"));
  ui_social_begin_child("##config_presets",(ImVec2){0,igGetTextLineHeightWithSpacing()*5+8},ImGuiChildFlags_Borders,0);int own=0;
  for(int i=0;i<settings_presets_count();i++){if(settings_preset_builtin(i))continue;own++;igPushID_Int(i);if(igSelectable_Bool(settings_preset_name(i),config_repo.preset==i,0,(ImVec2){0,0})){config_repo.preset=i;if(!config_repo.title[0])snprintf(config_repo.title,sizeof(config_repo.title),"%s",settings_preset_name(i));}igPopID();}
  if(!own)igTextWrapped("%s",LocalizeText("TEXT_SHARE_CONFIG_NONE"));igEndChild();
  igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_FIELD_TITLE"));igSetNextItemWidth(-1);igInputText("##config_title",config_repo.title,sizeof(config_repo.title),0,NULL,NULL);
  igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_FIELD_DESCRIPTION"));igInputTextMultiline("##config_description",config_repo.description,sizeof(config_repo.description),(ImVec2){-1,igGetTextLineHeight()*4},0,NULL,NULL);
  char shots[96];snprintf(shots,sizeof(shots),LocalizeText("TEXT_CONFIG_REPO_SHOTS"),config_repo.shot_count);igTextDisabled("%s",shots);
  for(int i=0;i<config_repo.shot_count;i++){igPushID_Int(i);char line[64];snprintf(line,sizeof(line),LocalizeText("TEXT_CONFIG_REPO_SHOT_N"),i+1,(int)(strlen(config_repo.shots[i])*3/4/1024));igBulletText("%s",line);igSameLine(0,8);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.3f,.3f,1});if(igSmallButton("X")){free(config_repo.shots[i]);memmove(&config_repo.shots[i],&config_repo.shots[i+1],sizeof(char*)*(size_t)(config_repo.shot_count-i-1));config_repo.shot_count--;config_repo.shots[config_repo.shot_count]=NULL;igPopStyleColor(1);igPopID();break;}igPopStyleColor(1);igPopID();}
  igBeginDisabled(config_repo.shot_count>=5);if(igButton(LocalizeLabel("TEXT_CONFIG_REPO_ADD_SHOT"),(ImVec2){0,0})){choose_image_bytes=CONFIG_REPO_SHOT_BYTES;char* shot=choose_image_limit(false,0);choose_image_bytes=0;if(shot)config_repo.shots[config_repo.shot_count++]=shot;}igEndDisabled();
  igDummy((ImVec2){0,4});
  bool ready=config_repo.preset>=0&&config_repo.title[strspn(config_repo.title," ")]&&
    igImTextCountCharsFromUtf8(config_repo.description,NULL)<=500&&!config_repo.sending&&config_repo.used<config_repo.limit;
  const char* send=LocalizeLabel(config_repo.sending?"TEXT_CONFIG_REPO_SENDING":"TEXT_CONFIG_REPO_UPLOAD");const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(send)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
  igBeginDisabled(!ready);if(colored_action(send,true))config_repo_upload();igEndDisabled();igSameLine(0,-1);
  if(igButton(cancel,(ImVec2){0,0})){config_repo.upload_open=false;igCloseCurrentPopup();}
  (void)d;ui_glow_popup_end();
}
static void config_repo_edit_popup(ImVec2 middle){
  if(config_repo.edit_requested){
    igOpenPopup_Str("##config_repo_edit",0);
    config_repo.edit_requested=false;
  }
  igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSizeConstraints((ImVec2){400,0},(ImVec2){460,igGetMainViewport()->WorkSize.y-40},NULL,NULL);
  if(!ui_glow_popup_begin("##config_repo_edit",ImGuiWindowFlags_NoTitleBar))return;
  if(!config_repo_find(config_repo.edit_item)){
    igCloseCurrentPopup();
    ui_glow_popup_end();
    return;
  }
  ui_glow_popup_text(LocalizeText("TEXT_CONFIG_REPO_EDIT_DETAILS"),(ImVec4){.4f,.9f,.55f,1});
  igBeginDisabled(config_repo.edit_sending);
  igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_FIELD_TITLE"));
  igSetNextItemWidth(-1);igInputText("##edit_title",config_repo.edit_title,sizeof(config_repo.edit_title),0,NULL,NULL);
  igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_FIELD_DESCRIPTION"));
  igInputTextMultiline("##edit_description",config_repo.edit_description,sizeof(config_repo.edit_description),
                       (ImVec2){-1,igGetTextLineHeight()*6},0,NULL,NULL);
  const char* apply=LocalizeLabel(config_repo.edit_sending?"TEXT_CONFIG_REPO_SENDING":"TEXT_CONFIG_REPO_APPLY");
  const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");
  center_row(action_width(apply)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
  bool ready=config_repo.edit_title[strspn(config_repo.edit_title," \t")]!=0&&
    igImTextCountCharsFromUtf8(config_repo.edit_description,NULL)<=500;
  igBeginDisabled(!ready);
  if(colored_action(apply,true))config_repo_edit_apply();
  igEndDisabled();igSameLine(0,-1);
  if(igButton(cancel,(ImVec2){0,0})){config_repo.edit_item=0;igCloseCurrentPopup();}
  igEndDisabled();
  ui_glow_popup_end();
}

static void config_repo_share_recipient(const social_snapshot* d,const social_profile* p){
  if(!p||p->id==d->self_id||own_block(d,p->id)||other_block(d,p->id)||account_suspended(p))return;
  if(p->dm!=SOCIAL_DM_EVERYONE&&
      (!(p->dm&SOCIAL_DM_FRIENDS)||!social_are_friends(d,d->self_id,p->id))&&
      (!(p->dm&SOCIAL_DM_CLAN)||!social_same_clan(d,d->self_id,p->id)))return;
  char label[128];
  snprintf(label,sizeof(label),"%s%s%s###recipient",p->name,p->handle[0]?" @":"",p->handle);
  igPushID_Int((int)p->id);
  if(igSelectable_Bool(label,config_repo.share_recipient==p->id,0,(ImVec2){0,0}))config_repo.share_recipient=p->id;
  igPopID();
}

static void config_repo_share_dm(const social_snapshot* d){
  igSetNextItemWidth(-1);
  if(igInputTextWithHint("##share_search",LocalizeText("TEXT_SEARCH_NAME_HANDLE_OR_USER_ID_0E62301E"),
                         config_repo.share_search,sizeof(config_repo.share_search),0,NULL,NULL)){
    config_repo.share_recipient=0;
    config_repo.share_search_started=false;
    config_repo.share_search_at=igGetTime()+.25;
  }
  bool search=config_repo.share_search[0]!=0;
  if(search&&!config_repo.share_search_started&&igGetTime()>=config_repo.share_search_at){
    config_repo.share_search_started=run((social_command){.action=SOCIAL_SEARCH_USERS,.text=config_repo.share_search});
    if(config_repo.share_search_started){
      service.search_count=service.search_total=0;
      service.search_pending=true;
      snprintf(service.search_query,sizeof(service.search_query),"%s",config_repo.share_search);
    }
  }
  ui_social_begin_child("##share_recipients",(ImVec2){0,igGetTextLineHeightWithSpacing()*7},
                        ImGuiChildFlags_Borders,0);
  if(search){
    if(!config_repo.share_search_started||service.search_pending)igTextDisabled("%s",LocalizeText("TEXT_SEARCHING_78C9D9F6"));
    else if(!strcmp(service.search_query,config_repo.share_search)){
      for(size_t i=0;i<service.search_count;i++)config_repo_share_recipient(d,social_get_profile(d,service.search_ids[i]));
      if(!service.search_count)igTextDisabled("%s",LocalizeText("TEXT_NO_USERS_MATCHING_QUERY_FOUND_4E236806"));
      if(service.search_count<service.search_total&&igButton(LocalizeLabel("TEXT_LOAD_MORE_10_C35272E7"),(ImVec2){0,0}))
        service.search_pending=run((social_command){.action=SOCIAL_SEARCH_USERS,.text=config_repo.share_search,.value=(int)service.search_count});
    }
  }else{
    for(size_t i=0;i<d->friend_count;i++){
      const social_friendship* f=&d->friends[i];
      social_id id=f->first==d->self_id?f->second:f->first;
      config_repo_share_recipient(d,social_get_profile(d,id));
    }
  }
  igEndChild();
}

static void config_repo_share_popup(const social_snapshot* d,ImVec2 middle){
  if(config_repo.share_requested){
    igOpenPopup_Str("##config_repo_share",0);
    config_repo.share_requested=false;
    config_repo.share_search_started=false;
  }
  igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSizeConstraints((ImVec2){400,0},(ImVec2){460,igGetMainViewport()->WorkSize.y-40},NULL,NULL);
  if(!ui_glow_popup_begin("##config_repo_share",ImGuiWindowFlags_NoTitleBar))return;
  const config_repo_item* x=config_repo_find(config_repo.share_item);
  if(!x||x->private_item){igCloseCurrentPopup();ui_glow_popup_end();return;}
  ui_glow_popup_text(x->title,(ImVec4){.55f,.85f,1,1});
  const char* destinations[]={LocalizeText("TEXT_GLOBAL_CHAT_A3337D96"),LocalizeText("TEXT_REGIONAL_CHAT"),
    LocalizeText("TEXT_TEAM_CHAT_8801E114"),LocalizeText("TEXT_DIRECT_MESSAGES_C61CA1C3")};
  const social_channel channels[]={SOCIAL_GLOBAL,SOCIAL_REGIONAL,SOCIAL_TEAM,SOCIAL_DM};
  igTextDisabled("%s",LocalizeText("TEXT_GIFT_SEND_TO"));
  igSetNextItemWidth(-1);
  if(igCombo_Str_arr("##share_destination",&config_repo.share_destination,destinations,4,-1))config_repo.share_recipient=0;
  social_channel channel=channels[config_repo.share_destination];
  bool ready=d->available;
  if(channel==SOCIAL_REGIONAL&&!region_of_self(d)){
    igTextWrapped("%s",LocalizeText("TEXT_REGIONAL_CHAT_NEEDS_REGION"));
    ready=false;
  }
  if(channel==SOCIAL_TEAM){
    bool found=false;
    for(size_t i=0;i<d->team_count;i++){
      const social_team* team=&d->teams[i];
      const social_membership* member=social_get_membership(d,team->id,d->self_id);
      if(!member||social_is_suspended(member))continue;
      found=true;
      igPushID_Int((int)team->id);
      if(igSelectable_Bool(team->name,config_repo.share_recipient==team->id,0,(ImVec2){0,0}))config_repo.share_recipient=team->id;
      igPopID();
    }
    if(!found)igTextWrapped("%s",LocalizeText("TEXT_JOIN_A_CLAN_TO_USE_TEAM_CHAT_DAF99E17"));
    ready=ready&&found&&config_repo.share_recipient;
  }
  if(channel==SOCIAL_DM){
    config_repo_share_dm(d);
    ready=ready&&config_repo.share_recipient;
  }
  const char* share=LocalizeLabel("TEXT_SHARE_ACTION");
  const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");
  center_row(action_width(share)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
  igBeginDisabled(!ready);
  if(colored_action(share,true)){
    social_id target=config_repo.share_recipient;
    if(send_chat_command((social_command){.action=SOCIAL_SHARE_CONFIG,.item_id=x->id,.channel=channel,
        .team_id=channel==SOCIAL_TEAM?target:0,.user_id=channel==SOCIAL_DM?target:0}))igCloseCurrentPopup();
    else show_toast(LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),true);
  }
  igEndDisabled();igSameLine(0,-1);
  if(igButton(cancel,(ImVec2){0,0}))igCloseCurrentPopup();
  ui_glow_popup_end();
}

static void config_repo_dialogs(const social_snapshot* d){
  // Not verified: asked to verify first.
  if(config_repo.verify_ask){config_repo.verify_ask=false;igOpenPopup_Str("##config_repo_verify",0);}
  ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(ui_glow_popup_begin("##config_repo_verify",ImGuiWindowFlags_NoTitleBar)){ui_glow_popup_text(LocalizeText("TEXT_CONFIG_REPO_VERIFY"),(ImVec4){1,.75f,.35f,1});
    const char* verify=LocalizeLabel("TEXT_CONFIG_REPO_VERIFY_NOW");const char* ok=LocalizeLabel("TEXT_OK_565339BC");center_row(action_width(verify)+action_width(ok)+igGetStyle()->ItemSpacing.x);
    if(colored_action(verify,true)){igCloseCurrentPopup();config_repo.open=false;request_verification();}igSameLine(0,-1);if(igButton(ok,(ImVec2){0,0}))igCloseCurrentPopup();ui_glow_popup_end();}
  if(config_repo.report_item){igOpenPopup_Str("##config_repo_report",0);}
  igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(ui_glow_popup_begin("##config_repo_report",ImGuiWindowFlags_NoTitleBar)){ui_glow_popup_text(LocalizeText("TEXT_CONFIG_REPO_REPORT"),(ImVec4){1,.7f,.4f,1});
    igSetNextItemWidth(-1);igInputTextWithHint("##config_report_reason",LocalizeText("TEXT_CONFIG_REPO_REPORT_HINT"),config_repo.report_reason,sizeof(config_repo.report_reason),0,NULL,NULL);
    bool reason=config_repo.report_reason[strspn(config_repo.report_reason," ")]!=0;const char* send=LocalizeLabel("TEXT_REPORT_B6CE788D");const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(send)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
    igBeginDisabled(!reason);if(colored_action(send,false)){run((social_command){.action=SOCIAL_CONFIG_REPO_REPORT,.item_id=config_repo.report_item,.text=config_repo.report_reason});config_repo.report_item=0;igCloseCurrentPopup();}igEndDisabled();
    igSameLine(0,-1);if(igButton(cancel,(ImVec2){0,0})){config_repo.report_item=0;igCloseCurrentPopup();}ui_glow_popup_end();}
  if(config_repo.delete_item){igOpenPopup_Str("##config_repo_delete",0);}
  igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(ui_glow_popup_begin("##config_repo_delete",ImGuiWindowFlags_NoTitleBar)){ui_glow_popup_text(LocalizeText("TEXT_CONFIG_REPO_DELETE_ASK"),(ImVec4){1,.5f,.5f,1});
    const char* yes=LocalizeLabel("TEXT_DELETE_E2D0A549");const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(yes)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
    if(colored_action(yes,false)){if(run((social_command){.action=SOCIAL_CONFIG_REPO_DELETE,.item_id=config_repo.delete_item})){for(int i=0;i<config_repo.count;i++)if(config_repo.items[i].id==config_repo.delete_item){memmove(&config_repo.items[i],&config_repo.items[i+1],sizeof(config_repo_item)*(size_t)(config_repo.count-i-1));config_repo.count--;break;}config_repo.used=config_repo.used>0?config_repo.used-1:0;}config_repo.delete_item=0;igCloseCurrentPopup();}
    igSameLine(0,-1);if(igButton(cancel,(ImVec2){0,0})){config_repo.delete_item=0;igCloseCurrentPopup();}ui_glow_popup_end();}
  // The screenshot editor: remove, reorder and add, then Apply sends every change at once.
  if(config_repo.shots_open&&!igIsPopupOpen_Str("##config_repo_shots",0))igOpenPopup_Str("##config_repo_shots",0);
  igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSizeConstraints((ImVec2){460,0},(ImVec2){460,igGetMainViewport()->WorkSize.y-60},NULL,NULL);
  if(ui_glow_popup_begin("##config_repo_shots",ImGuiWindowFlags_NoTitleBar)){
    const config_repo_item* x=NULL;for(int i=0;i<config_repo.count;i++)if(config_repo.items[i].id==config_repo.shots_item)x=&config_repo.items[i];
    if(!x){config_repo_shots_close();igCloseCurrentPopup();ui_glow_popup_end();return;}
    ui_glow_popup_text(LocalizeText("TEXT_CONFIG_REPO_EDIT_SHOTS"),(ImVec4){.4f,.9f,.55f,1});ui_glow_popup_text(x->title,(ImVec4){.55f,.85f,1,1});
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_EDIT_SHOTS_HINT"));igPopTextWrapPos();
    const float thumb_h=igGetFrameHeight()*2.2f,thumb_w=thumb_h*16/9,side=igGetFrameHeight();ImDrawList* draw=igGetWindowDrawList();
    for(int i=0;i<config_repo.shots_count;i++){igPushID_Int(i);ImVec2 at;igGetCursorScreenPos(&at);ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+thumb_w,at.y+thumb_h},0xff1a1612,4,0);
      if(!config_repo.shots_new[i]){char path[160];snprintf(path,sizeof(path),"/v1/config-repo/shot?id=%s",config_repo.shots_kept[i]);chat_picture* p=chat_picture_get_path(config_repo.shots_kept[i],path,config_repo.preview_pixels);
        if(p&&p->state==3&&p->w>0&&p->h>0){float scale=fminf(thumb_w/p->w,thumb_h/p->h);float w=p->w*scale,h=p->h*scale;ImVec2 lo={at.x+(thumb_w-w)*.5f,at.y+(thumb_h-h)*.5f};picture_atlas_draw_cached(draw,p->pixels,p->w,p->h,lo,(ImVec2){lo.x+w,lo.y+h},4,&p->hashes[0]);}}
      igDummy((ImVec2){thumb_w,thumb_h});igSameLine(0,10);igBeginGroup();
      char line[96];if(config_repo.shots_new[i])snprintf(line,sizeof(line),LocalizeText("TEXT_CONFIG_REPO_SHOT_NEW"),i+1,(int)(strlen(config_repo.shots_new[i])*3/4/1024));else snprintf(line,sizeof(line),LocalizeText("TEXT_CONFIG_REPO_SHOT_KEPT"),i+1);
      igText("%s",line);int move=0;
      igBeginDisabled(i==0);if(ui_social_icon_button("##shot_up",0xea40,(ImVec2){side,side}))move=-1;igEndDisabled();igSameLine(0,4);
      igBeginDisabled(i==config_repo.shots_count-1);if(ui_social_icon_button("##shot_down",0xea3c,(ImVec2){side,side}))move=1;igEndDisabled();igSameLine(0,4);
      igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.4f,1});bool drop=ui_social_icon_button("##shot_drop",0xe9ac,(ImVec2){side,side});igPopStyleColor(1);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DELETE_E2D0A549"));
      igEndGroup();igPopID();
      if(move){int j=i+move;char kept[72];char* fresh=config_repo.shots_new[i];memcpy(kept,config_repo.shots_kept[i],sizeof(kept));memcpy(config_repo.shots_kept[i],config_repo.shots_kept[j],sizeof(kept));memcpy(config_repo.shots_kept[j],kept,sizeof(kept));
        config_repo.shots_new[i]=config_repo.shots_new[j];config_repo.shots_new[j]=fresh;config_repo.shots_changed=true;break;}
      if(drop){free(config_repo.shots_new[i]);for(int k=i;k<config_repo.shots_count-1;k++){memcpy(config_repo.shots_kept[k],config_repo.shots_kept[k+1],sizeof(config_repo.shots_kept[k]));config_repo.shots_new[k]=config_repo.shots_new[k+1];}
        config_repo.shots_count--;config_repo.shots_new[config_repo.shots_count]=NULL;config_repo.shots_kept[config_repo.shots_count][0]=0;config_repo.shots_changed=true;break;}}
    if(!config_repo.shots_count)igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_NO_SHOTS"));
    char count[96];snprintf(count,sizeof(count),LocalizeText("TEXT_CONFIG_REPO_SHOTS"),config_repo.shots_count);igTextDisabled("%s",count);
    igBeginDisabled(config_repo.shots_count>=5);if(igButton(LocalizeLabel("TEXT_CONFIG_REPO_ADD_SHOT"),(ImVec2){0,0})){choose_image_bytes=CONFIG_REPO_SHOT_BYTES;char* shot=choose_image_limit(false,0);choose_image_bytes=0;
      if(shot){config_repo.shots_kept[config_repo.shots_count][0]=0;config_repo.shots_new[config_repo.shots_count++]=shot;config_repo.shots_changed=true;}}igEndDisabled();
    long wait=(long)(x->shots_next-time(NULL));if(wait>0){char text[128];snprintf(text,sizeof(text),LocalizeText("TEXT_CONFIG_REPO_SHOTS_WAIT"),(int)((wait+59)/60));igTextColored((ImVec4){1,.75f,.35f,1},"%s",text);}
    igDummy((ImVec2){0,4});bool sending=false;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    sending=config_repo.shots_job!=NULL;
#endif
    const char* apply=LocalizeLabel(sending?"TEXT_CONFIG_REPO_SENDING":"TEXT_CONFIG_REPO_APPLY");const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(apply)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
    igBeginDisabled(!config_repo.shots_changed||sending||wait>0);if(colored_action(apply,true))config_repo_shots_apply();igEndDisabled();igSameLine(0,-1);
    igBeginDisabled(sending);if(igButton(cancel,(ImVec2){0,0})){config_repo_shots_close();igCloseCurrentPopup();}igEndDisabled();
    ui_glow_popup_end();}
  else if(config_repo.shots_open&&!config_repo.shots_item)config_repo.shots_open=false;
  config_repo_edit_popup(middle);
  config_repo_share_popup(d,middle);
  config_repo_lightbox();
}
static void draw_config_repo(void){
  config_repo_poll();
  if(!config_repo.open)return;const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
  if(!me){config_repo.open=false;return;}
  ui_settings_mark_seen(CONFIG_REPO_KEY);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(config_repo.preview_pending&&!share_fetch_job){
    config_repo.preview_pending=false;
    if(config_repo.detail_id)config_repo.restore_detail=true;
    else config_repo_back_to_list();
  }
#endif
  if(!config_repo.loaded&&!config_repo.list_job&&igGetTime()-config_repo.asked>5)config_repo_refresh();
  ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos(v->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(v->WorkSize,ImGuiCond_Always);
  ImGuiStyle saved=ui_social_theme_begin();igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
  char title[96];snprintf(title,sizeof(title),"%s###config_repo_page",LocalizeText("TEXT_CONFIG_REPO_TITLE"));
  bool shown=igBegin(title,NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar);
  igPopStyleVar(1);
  if(shown){
    if(!igIsPopupOpen_ID(0,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel))igBringWindowToDisplayFront(igGetCurrentWindow());
    ui_social_theme_background();track_social_keyboard_focus();
    char back_label[96],back_text[80];snprintf(back_text,sizeof(back_text),"  %s",LocalizeText("TEXT_BACK_76900F1B"));snprintf(back_label,sizeof(back_label),"%s###config_repo_back",back_text);
    // Back (and Escape) leave a config opened full-screen for the list first, then the page.
    bool detail=config_repo.detail_id!=0;bool popup=igIsPopupOpen_ID(0,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
    if(igButton(back_label,(ImVec2){action_width(back_text)+32,0})){if(detail)config_repo_back_to_list();else config_repo.open=false;}igSameLine(0,12);igAlignTextToFramePadding();igText("%s",LocalizeText("TEXT_CONFIG_REPO_TITLE"));
    if(!popup&&!ui_social_game_keyboard_captured()&&igIsKeyPressed_Bool(ImGuiKey_Escape,false)){if(detail)config_repo_back_to_list();else config_repo.open=false;}
    if(detail){igSeparator();config_repo_detail(d);}
    if(!detail){
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CONFIG_REPO_HINT"));igPopTextWrapPos();igSeparator();
    // The toolbar: search, sorting, Mine only, Refresh, Upload.
    {ImVec2 room;igGetContentRegionAvail(&room);const char* sorts[CONFIG_SORTS]={LocalizeText("TEXT_TAG_SORT_NEWEST"),LocalizeText("TEXT_TAG_SORT_LIKED"),LocalizeText("TEXT_TAG_SORT_USED"),LocalizeText("TEXT_TAG_SORT_NAME")};
      char upload[96];snprintf(upload,sizeof(upload),"%s (%d/%d)###config_upload",LocalizeText("TEXT_CONFIG_REPO_UPLOAD"),config_repo.used,config_repo.limit);
      float upload_width=action_width(upload)+8;igSetNextItemWidth(fmaxf(160,room.x*.35f));igInputTextWithHint("##config_search",LocalizeText("TEXT_CONFIG_REPO_SEARCH"),config_repo.search,sizeof(config_repo.search),0,NULL,NULL);
      igSameLine(0,8);igSetNextItemWidth(180);igCombo_Str_arr("##config_sort",&config_repo.sort,sorts,CONFIG_SORTS,-1);
      igSameLine(0,8);igCheckbox(LocalizeLabel("TEXT_CONFIG_REPO_MINE"),&config_repo.mine_only);
      igSameLine(0,8);igBeginDisabled(config_repo.list_job!=NULL);if(igButton(LocalizeLabel("TEXT_REFRESH_0E916101"),(ImVec2){0,0}))config_repo_refresh();igEndDisabled();
      igSameLine(0,0);igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(8,room.x-upload_width));
      if(colored_action(upload,true)){if(!self_verified(d))config_repo.verify_ask=true;else config_repo.upload_open=true;}
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CONFIG_REPO_UPLOAD_TIP"));}
    // The cards, as many side by side as fit.
    if(config_repo.restore_list)igSetNextWindowScroll((ImVec2){0,config_repo.list_scroll});
    ui_social_begin_child("##config_cards",(ImVec2){0,0},0,0);
    config_repo.list_scroll=igGetScrollY();
    static int order[CONFIG_REPO_MAX];int n=0;for(int i=0;i<config_repo.count;i++)if(config_repo_matches(d,&config_repo.items[i]))order[n++]=i;
    config_repo_order_key=config_repo.sort;qsort(order,(size_t)n,sizeof(order[0]),config_repo_order);
    ImVec2 room;igGetContentRegionAvail(&room);const float gap=10,wanted=340;int columns=(int)((room.x+gap)/(wanted+gap));if(columns<1)columns=1;float card=(room.x-gap*(columns-1))/columns;
    for(int k=0;k<n;k++){if(k%columns)igSameLine(0,gap);config_repo_card(d,order[k],card);}
    config_repo.restore_list=false;
    if(!n)centered_heading(LocalizeText(!config_repo.loaded?"TEXT_LOADING":config_repo.search[0]||config_repo.mine_only?"TEXT_TAG_REPO_NO_MATCH":"TEXT_CONFIG_REPO_EMPTY"),(ImVec4){.65f,.7f,.75f,1});
    igEndChild();
    }
    config_repo_upload_popup(d);config_repo_dialogs(d);
  }
  igEnd();ui_social_theme_end(saved);
}
static void config_repo_show(void){config_repo.open=true;config_repo.loaded=false;config_repo.detail_id=0;config_repo.preview_pending=false;config_repo_refresh();}
