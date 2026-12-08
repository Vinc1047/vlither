/*
 * File:   app/src/ui/death_replay_ui.inc
 * Author: Vinc1047
 * Added:  2026-11-23
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - included by social_ui.c; website twin is deathReplayDraw in website/public/app.js, keep the two alike
 *  - 2026-12-06 remaster (A12): bodies drawn as one tube each, the camera fits the victim and the killer and eases,
 *    the mouse wheel zooms on top of it
 */
// "Watch the death" on a ranking card (backend death_replays.go, NEXT_FEATURE_SET_2.md C1, 2026-11-23): the last
// seconds an observer saw before the card's snake died, drawn from its recording: every snake near the victim with
// its real skin colours and name, the victim and the killer marked, the moment of contact ringed in red at the end.
// Play / Pause, slow motion (1x, 0.5x, 0.25x) and a frame slider; the camera follows the victim. Included by
// social_ui.c.
#define DR_SNAKES 96
#define DR_FRAMES 48
#define DR_POINTS 48
typedef struct { int id; float x, y, ang, sc; int n; float pts[DR_POINTS][2]; } dr_body;
typedef struct { float t; int count; dr_body bodies[DR_SNAKES]; } dr_frame;
static struct {
  bool open, loaded, failed, playing; social_id card; char title[96]; double t, last_tick; int speed; /* 0 1x, 1 .5x, 2 .25x */
  float cam_x, cam_y, cam_span, zoom; bool cam_set;
  int victim, killer; float hit[2]; char victim_name[64], killer_name[64];
  int snake_count; struct { int id; char name[64], code[33]; } snakes[DR_SNAKES];
  int frame_count; dr_frame frames[DR_FRAMES];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job;
#endif
} death_replay;

static void death_replay_parse(const char* json,size_t length){
  struct mg_str body=mg_str_n(json,length),list,item;char* v;
  death_replay.victim=(int)mg_json_get_long(body,"$.victimId",0);death_replay.killer=(int)mg_json_get_long(body,"$.killerId",0);
  if((v=mg_json_get_str(body,"$.victim"))){snprintf(death_replay.victim_name,sizeof(death_replay.victim_name),"%s",v);mg_free(v);}
  if((v=mg_json_get_str(body,"$.killer"))){snprintf(death_replay.killer_name,sizeof(death_replay.killer_name),"%s",v);mg_free(v);}
  double hx=0,hy=0;mg_json_get_num(body,"$.hit[0]",&hx);mg_json_get_num(body,"$.hit[1]",&hy);death_replay.hit[0]=(float)hx;death_replay.hit[1]=(float)hy;
  death_replay.snake_count=0;list=mg_json_get_tok(body,"$.snakes");
  if(list.len)for(size_t next=0;death_replay.snake_count<DR_SNAKES&&(next=mg_json_next(list,next,NULL,&item))>0;){int k=death_replay.snake_count++;
    death_replay.snakes[k].id=(int)mg_json_get_long(item,"$.id",0);death_replay.snakes[k].name[0]=death_replay.snakes[k].code[0]=0;
    if((v=mg_json_get_str(item,"$.n"))){snprintf(death_replay.snakes[k].name,sizeof(death_replay.snakes[k].name),"%s",v);mg_free(v);}
    if((v=mg_json_get_str(item,"$.code"))){snprintf(death_replay.snakes[k].code,sizeof(death_replay.snakes[k].code),"%s",v);mg_free(v);}}
  death_replay.frame_count=0;list=mg_json_get_tok(body,"$.frames");
  if(list.len)for(size_t next=0;death_replay.frame_count<DR_FRAMES&&(next=mg_json_next(list,next,NULL,&item))>0;){
    dr_frame* f=&death_replay.frames[death_replay.frame_count++];f->t=(float)mg_json_get_long(item,"$.t",0)/1000.f;f->count=0;
    struct mg_str rows=mg_json_get_tok(item,"$.s"),row;
    if(rows.len)for(size_t r=0;f->count<DR_SNAKES&&(r=mg_json_next(rows,r,NULL,&row))>0;){dr_body* b=&f->bodies[f->count++];double x;
      b->id=(int)mg_json_get_long(row,"$[0]",0);mg_json_get_num(row,"$[1]",&x);b->x=(float)x;mg_json_get_num(row,"$[2]",&x);b->y=(float)x;
      b->ang=(float)mg_json_get_long(row,"$[3]",0)/1000.f;b->sc=(float)mg_json_get_long(row,"$[4]",1000)/1000.f;b->n=0;
      struct mg_str pts=mg_json_get_tok(row,"$[5]"),p;int k=0;float pair[2];
      if(pts.len)for(size_t q=0;b->n<DR_POINTS&&(q=mg_json_next(pts,q,NULL,&p))>0;){double value=0;mg_json_get_num(p,"$",&value);pair[k++]=(float)value;if(k==2){b->pts[b->n][0]=pair[0];b->pts[b->n][1]=pair[1];b->n++;k=0;}}}
  }
  death_replay.loaded=death_replay.frame_count>0;death_replay.failed=!death_replay.loaded;
  death_replay.t=death_replay.loaded?death_replay.frames[0].t:0;death_replay.playing=true;
}
static void death_replay_open(social_id card,const char* victim){
  memset(&death_replay,0,sizeof(death_replay));death_replay.open=true;death_replay.card=card;snprintf(death_replay.title,sizeof(death_replay.title),"%s",victim);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  char path[64],url[512];snprintf(path,sizeof(path),"/v1/death-replay?card=%llu",(unsigned long long)card);
  if(social_remote_address(&service,path,url,sizeof(url)))death_replay.job=social_https_begin(url,service.session.token,NULL);else death_replay.failed=true;
#else
  death_replay.failed=true;
#endif
}
static const dr_body* dr_find(const dr_frame* f,int id){for(int i=0;i<f->count;i++)if(f->bodies[i].id==id)return &f->bodies[i];return NULL;}
static const char* dr_code(int id){for(int i=0;i<death_replay.snake_count;i++)if(death_replay.snakes[i].id==id)return death_replay.snakes[i].code;return "";}
static const char* dr_name(int id){for(int i=0;i<death_replay.snake_count;i++)if(death_replay.snakes[i].id==id)return death_replay.snakes[i].name;return "";}
// A segment's colour: the skin code's letter (the game's colour groups).
static ImU32 dr_color(const char* code,int k,float alpha){
  size_t n=strlen(code);if(!n||!social_env)return igColorConvertFloat4ToU32((ImVec4){.55f,.55f,.55f,alpha});
  int cg=get_cg_id(&social_env->usr->gdata,code[k%n]);if(cg<0)return igColorConvertFloat4ToU32((ImVec4){.55f,.55f,.55f,alpha});
  vec3s c=social_env->usr->gdata.cg_colors[cg];return igColorConvertFloat4ToU32((ImVec4){c.x,c.y,c.z,alpha});
}
// The scene at time t (between two frames, each snake moved part of the way).
static void dr_at(const dr_body* p,const dr_body* q,float mix,float* x,float* y,float* sc){*x=p->x+(q->x-p->x)*mix;*y=p->y+(q->y-p->y)*mix;*sc=p->sc+(q->sc-p->sc)*mix;}
static void death_replay_scene(ImDrawList* draw,ImVec2 lo,ImVec2 hi,float t){
  int a=0;while(a+1<death_replay.frame_count&&death_replay.frames[a+1].t<=t)a++;int b=a+1<death_replay.frame_count?a+1:a;
  const dr_frame* fa=&death_replay.frames[a];const dr_frame* fb=&death_replay.frames[b];float span=fb->t-fa->t,mix=span>0?fminf(1,fmaxf(0,(t-fa->t)/span)):0;
  // The camera: on the victim (on the contact at the end), wide enough for its size and for the killer, eased.
  const dr_body* victim=dr_find(fa,death_replay.victim);const dr_body* killer=dr_find(fa,death_replay.killer);
  float tx=death_replay.hit[0],ty=death_replay.hit[1],vs=1;
  if(victim){const dr_body* q=dr_find(fb,victim->id);dr_at(victim,q?q:victim,mix,&tx,&ty,&vs);}
  if(a==death_replay.frame_count-1){tx=death_replay.hit[0];ty=death_replay.hit[1];}
  float want=480*fmaxf(1,vs*.9f);
  if(killer){const dr_body* q=dr_find(fb,killer->id);float kx,ky,ks;dr_at(killer,q?q:killer,mix,&kx,&ky,&ks);want=fmaxf(want,hypotf(kx-tx,ky-ty)*2.4f);}
  if(!death_replay.cam_set){death_replay.cam_x=tx;death_replay.cam_y=ty;death_replay.cam_span=want;death_replay.cam_set=true;}
  float ease=death_replay.playing?.12f:1;death_replay.cam_x+=(tx-death_replay.cam_x)*ease;death_replay.cam_y+=(ty-death_replay.cam_y)*ease;death_replay.cam_span+=(want-death_replay.cam_span)*.06f;
  float cx=death_replay.cam_x,cy=death_replay.cam_y;
  float w=hi.x-lo.x,h=hi.y-lo.y,zoom=fminf(w,h)/fmaxf(200,death_replay.cam_span)*(death_replay.zoom>0?death_replay.zoom:1);ImVec2 mid={(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f};
  ImDrawList_PushClipRect(draw,lo,hi,true);ImDrawList_AddRectFilled(draw,lo,hi,0xff15110e,6,0);
  // A grid for the motion to read against.
  float cell=120*zoom,ox=fmodf(-cx*zoom,cell),oy=fmodf(-cy*zoom,cell);
  for(float x=mid.x+ox-cell*20;x<hi.x;x+=cell)if(x>lo.x)ImDrawList_AddLine(draw,(ImVec2){x,lo.y},(ImVec2){x,hi.y},0x14ffffff,1);
  for(float y=mid.y+oy-cell*20;y<hi.y;y+=cell)if(y>lo.y)ImDrawList_AddLine(draw,(ImVec2){lo.x,y},(ImVec2){hi.x,y},0x14ffffff,1);
  for(int i=0;i<fa->count;i++){const dr_body* p=&fa->bodies[i];const dr_body* q=dr_find(fb,p->id);if(!q)q=p;
    float x,y,sc;dr_at(p,q,mix,&x,&y,&sc);float radius=fmaxf(2,sc*14.5f*zoom);const char* code=dr_code(p->id);
    int n=p->n<q->n?p->n:q->n;
    // One tube: a dark rim under the whole body, then the skin colours segment by segment from the tail.
    ImVec2 pts[DR_POINTS+1];pts[0]=(ImVec2){mid.x+(x-cx)*zoom,mid.y+(y-cy)*zoom};
    for(int k=0;k<n;k++){float px=x+(p->pts[k][0]+(q->pts[k][0]-p->pts[k][0])*mix),py=y+(p->pts[k][1]+(q->pts[k][1]-p->pts[k][1])*mix);pts[k+1]=(ImVec2){mid.x+(px-cx)*zoom,mid.y+(py-cy)*zoom};}
    if(n>0){ImDrawList_AddPolyline(draw,pts,n+1,0x99000000,ImDrawFlags_RoundCornersAll,radius*2+3);
      for(int k=n;k>0;k--){ImDrawList_AddLine(draw,pts[k],pts[k-1],dr_color(code,k,1),radius*2);ImDrawList_AddCircleFilled(draw,pts[k],radius,dr_color(code,k,1),16);}
      ImVec2 shine[DR_POINTS+1];for(int k=0;k<=n;k++)shine[k]=(ImVec2){pts[k].x-radius*.3f,pts[k].y-radius*.3f};
      ImDrawList_AddPolyline(draw,shine,n+1,0x18ffffff,0,fmaxf(1,radius*.5f));}
    ImVec2 head=pts[0];ImDrawList_AddCircleFilled(draw,head,radius*1.05f,dr_color(code,0,1),20);
    // Eyes, the way it faces.
    float ang=p->ang;for(int e=-1;e<=1;e+=2){ImVec2 eye={head.x+cosf(ang)*radius*.45f+cosf(ang+1.5708f)*e*radius*.45f,head.y+sinf(ang)*radius*.45f+sinf(ang+1.5708f)*e*radius*.45f};ImDrawList_AddCircleFilled(draw,eye,radius*.32f,0xffffffff,10);ImDrawList_AddCircleFilled(draw,(ImVec2){eye.x+cosf(ang)*radius*.12f,eye.y+sinf(ang)*radius*.12f},radius*.16f,0xff000000,8);}
    const char* name=dr_name(p->id);bool is_victim=p->id==death_replay.victim,is_killer=p->id==death_replay.killer;
    if(name[0]){ImVec2 size;igCalcTextSize(&size,name,NULL,false,-1);ImU32 ink=is_victim?0xff7070ff:is_killer?0xff40d0ff:0xd0ffffff;ImDrawList_AddText_Vec2(draw,(ImVec2){head.x-size.x*.5f,head.y-radius-size.y-4},ink,name,NULL);}
  }
  // The contact, ringed at the end.
  if(a>=death_replay.frame_count-2){ImVec2 hit={mid.x+(death_replay.hit[0]-cx)*zoom,mid.y+(death_replay.hit[1]-cy)*zoom};float pulse=.6f+.4f*sinf((float)igGetTime()*8);
    ImDrawList_AddCircle(draw,hit,18*zoom+10,igColorConvertFloat4ToU32((ImVec4){1,.25f,.25f,pulse}),32,3);}
  ImDrawList_PopClipRect(draw);
}
static void draw_death_replay(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(death_replay.job&&InterlockedCompareExchange(&death_replay.job->done,0,0)){social_https_job* j=death_replay.job;death_replay.job=NULL;
    if(j->status==200&&j->response)death_replay_parse(j->response,j->length);else death_replay.failed=true;social_https_release(j);}
#endif
  if(!death_replay.open)return;
  ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos((ImVec2){v->WorkPos.x+v->WorkSize.x*.5f,v->WorkPos.y+v->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(900,v->WorkSize.x-40),fminf(680,v->WorkSize.y-40)},ImGuiCond_Appearing);
  ImGuiStyle saved=ui_social_theme_begin();igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
  char title[160];snprintf(title,sizeof(title),"%s · %s###death_replay",LocalizeText("TEXT_DEATH_REPLAY_TITLE"),death_replay.title);
  if(igBegin(title,&death_replay.open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
    ui_social_theme_background();
    if(!death_replay.loaded){centered_heading(LocalizeText(death_replay.failed?"TEXT_DEATH_REPLAY_MISSING":"TEXT_LOADING"),(ImVec4){.65f,.7f,.75f,1});}
    else{
      float first=death_replay.frames[0].t,last=death_replay.frames[death_replay.frame_count-1].t;
      double now=igGetTime();if(death_replay.last_tick<=0)death_replay.last_tick=now;double step=now-death_replay.last_tick;death_replay.last_tick=now;
      static const float speeds[3]={1,.5f,.25f};
      if(death_replay.playing){death_replay.t+=step*speeds[death_replay.speed];if(death_replay.t>last+.8f)death_replay.t=first;}
      // Who and when.
      char line[200];snprintf(line,sizeof(line),LocalizeText("TEXT_DEATH_REPLAY_WHO"),death_replay.victim_name,death_replay.killer_name[0]?death_replay.killer_name:LocalizeText("TEXT_UNKNOWN_B764CDC0"));igTextDisabled("%s",line);
      ImVec2 room;igGetContentRegionAvail(&room);float controls=igGetFrameHeightWithSpacing()*1.6f;ImVec2 lo;igGetCursorScreenPos(&lo);ImVec2 hi={lo.x+room.x,lo.y+room.y-controls};
      death_replay_scene(igGetWindowDrawList(),lo,hi,(float)fmin(death_replay.t,last));igDummy((ImVec2){room.x,hi.y-lo.y});
      // The wheel zooms in and out on top of the camera's own framing.
      if(igIsItemHovered(0)){float wheel=igGetIO_Nil()->MouseWheel;if(wheel!=0){igSetKeyOwner(ImGuiKey_MouseWheelY,igGetItemID(),ImGuiInputFlags_LockThisFrame);float z=death_replay.zoom>0?death_replay.zoom:1;death_replay.zoom=fminf(4,fmaxf(.4f,z*(wheel>0?1.15f:1/1.15f)));}igSetTooltip("%s",LocalizeText("TEXT_DEATH_REPLAY_ZOOM_TIP"));}
      // Play / Pause, speed, the frame slider (seconds before the death).
      if(igButton(LocalizeLabel(death_replay.playing?"TEXT_DEATH_REPLAY_PAUSE":"TEXT_DEATH_REPLAY_PLAY"),(ImVec2){0,0}))death_replay.playing=!death_replay.playing;
      igSameLine(0,8);const char* speeds_text[3]={"1x","0.5x","0.25x"};igSetNextItemWidth(90);igCombo_Str_arr("##death_speed",&death_replay.speed,speeds_text,3,-1);
      if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DEATH_REPLAY_SPEED"));
      igSameLine(0,8);igSetNextItemWidth(-1);float shown=(float)fmin(death_replay.t,last);
      if(igSliderFloat("##death_time",&shown,first,last,"%.2f s",0)){death_replay.t=shown;death_replay.playing=false;}
    }
    if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))death_replay.open=false;
  }
  igEnd();igPopStyleVar(1);ui_social_theme_end(saved);
}
