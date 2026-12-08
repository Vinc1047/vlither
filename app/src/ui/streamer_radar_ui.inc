// Streamer Radar (every player; developer-only until 2026-11-22): finds a streamer on the map from their live stream. The window
// (Streamers → Streamer Radar, or the [Streamer Radar] button above the minimap while one is running) picks the
// stream and where its minimap is in the picture; streamer_radar.c plays it hidden and reads the minimap's dot; the
// marker on this game's minimap shows where they are. See docs/STREAMER_RADAR_UI.md.
#include "streamer_radar.h"
typedef struct { int source; char selected_url[128], custom_url[256]; } streamer_radar_draft;
static streamer_radar_draft radar_draft;
static bool radar_open_requested, radar_window_open,radar_selecting;
static bool radar_auto_pending,radar_auto_unknown,radar_change_requested;
// The running stream: whose it is, for the in-game button and marker.
static char radar_channel[48], radar_platform[8];

static void radar_new_bubble(const char* key){
 if(!ui_settings_seen(key)){ImVec2 end;igGetItemRectMax(&end);float width=ui_settings_new_bubble_width();
  if(end.x+8+width>igGetCurrentWindow()->WorkRect.Max.x){ImVec2 at;igGetCursorScreenPos(&at);ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),key);igDummy((ImVec2){width,igGetFrameHeight()});}
  else ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(),key);
 }
}
// Open to every player since 2026-11-22 (it was a developer tool, community_role >= 3, before).
// Signed in only (2026-11-29). Never on Android: there is no WebView2 to play the stream in.
#ifdef __ANDROID__
static bool radar_allowed(const social_snapshot* d){(void)d;return false;}
#else
static bool radar_allowed(const social_snapshot* d){return d&&d->available&&service.session.user_id;}
#endif
static radar_region radar_region_of(const user_settings* s){return (radar_region){s->radar_corner,s->radar_size,s->radar_x,s->radar_y,s->radar_custom_size,s->radar_dot_custom?s->radar_dot[0]<<16|s->radar_dot[1]<<8|s->radar_dot[2]:-1};}
// Picking the dot's colour: the next click on the minimap preview takes it.
static bool radar_picking;
// Each streamer's own setup (where their minimap is, its size, their dot's colour), in streamer-radar.cfg among the
// account's files: taken when the radar starts on them, kept as it is changed. A streamer without one starts from the
// last setup used (user_settings). Keyed by channel (a YouTube live link changes with every broadcast), or by the
// link itself for a pasted one.
#define RADAR_PROFILES 128
#define RADAR_PROFILE_FILE "streamer-radar.cfg"
typedef struct { char key[160]; int corner; float size,x,y,custom_size; int dot_custom; int dot[3]; } radar_profile;
static radar_profile radar_profiles[RADAR_PROFILES];static int radar_profile_count;static bool radar_profiles_loaded;
static char radar_profile_now[160];static radar_profile radar_profile_seen;static double radar_profile_changed;
static void radar_profiles_load(void){
 if(radar_profiles_loaded)return;radar_profiles_loaded=true;radar_profile_count=0;
 FILE* f=userdata_fopen(RADAR_PROFILE_FILE,"r");if(!f)return;
 radar_profile p;while(radar_profile_count<RADAR_PROFILES&&fscanf(f,"%159s %d %f %f %f %f %d %d %d %d",p.key,&p.corner,&p.size,&p.x,&p.y,&p.custom_size,&p.dot_custom,&p.dot[0],&p.dot[1],&p.dot[2])==10){
  if(p.corner<0||p.corner>=RADAR_CORNERS||!(p.size>=.05f&&p.size<=.6f)||!(p.custom_size>=.05f&&p.custom_size<=.6f)||!(p.x>=0&&p.x<=1)||!(p.y>=0&&p.y<=1))continue;
  for(int c=0;c<3;c++)p.dot[c]=p.dot[c]<0?0:p.dot[c]>255?255:p.dot[c];radar_profiles[radar_profile_count++]=p;}
 fclose(f);
}
static void radar_profiles_save(void){
 FILE* f=userdata_fopen(RADAR_PROFILE_FILE,"w");if(!f)return;
 for(int i=0;i<radar_profile_count;i++){const radar_profile* p=&radar_profiles[i];fprintf(f,"%s %d %.4f %.4f %.4f %.4f %d %d %d %d\n",p->key,p->corner,p->size,p->x,p->y,p->custom_size,p->dot_custom,p->dot[0],p->dot[1],p->dot[2]);}
 fclose(f);
}
static radar_profile* radar_profile_find(const char* key){for(int i=0;i<radar_profile_count;i++)if(!strcmp(radar_profiles[i].key,key))return &radar_profiles[i];return NULL;}
static void radar_profile_key(const social_stream* st,const char* url,char* out,size_t size){
 if(st)snprintf(out,size,"%s:%s",st->platform,st->channel_url[0]?st->channel_url:st->channel);else snprintf(out,size,"link:%s",url);
 for(char* c=out;*c;c++)if((unsigned char)*c<=' ')*c='_';
}
static radar_profile radar_profile_of(const user_settings* s){radar_profile p={0};p.corner=s->radar_corner;p.size=s->radar_size;p.x=s->radar_x;p.y=s->radar_y;p.custom_size=s->radar_custom_size;p.dot_custom=s->radar_dot_custom;for(int c=0;c<3;c++)p.dot[c]=s->radar_dot[c];return p;}
static bool radar_profile_same(const radar_profile* a,const radar_profile* b){return a->corner==b->corner&&a->size==b->size&&a->x==b->x&&a->y==b->y&&a->custom_size==b->custom_size&&a->dot_custom==b->dot_custom&&!memcmp(a->dot,b->dot,sizeof(a->dot));}
// The setup now in use, written for the streamer it belongs to.
static void radar_profile_flush(const user_settings* s){
 if(!radar_profile_now[0]||!s||radar_auto_unknown)return;radar_profiles_load();
 radar_profile p=radar_profile_of(s);snprintf(p.key,sizeof(p.key),"%s",radar_profile_now);
 radar_profile* kept=radar_profile_find(p.key);
 if(!kept){if(radar_profile_count==RADAR_PROFILES){memmove(radar_profiles,radar_profiles+1,sizeof(radar_profile)*(RADAR_PROFILES-1));radar_profile_count--;}kept=&radar_profiles[radar_profile_count++];}
 *kept=p;radar_profiles_save();radar_profile_seen=p;radar_profile_changed=0;
}
// Starting on a streamer: their saved setup, if they have one, becomes the one in use.
static bool radar_profile_take(user_settings* s,const char* key){
 radar_profiles_load();snprintf(radar_profile_now,sizeof(radar_profile_now),"%s",key);
 const radar_profile* p=radar_profile_find(key);
 if(p){s->radar_corner=p->corner;s->radar_size=p->size;s->radar_x=p->x;s->radar_y=p->y;s->radar_custom_size=p->custom_size;s->radar_dot_custom=p->dot_custom!=0;for(int c=0;c<3;c++)s->radar_dot[c]=(unsigned char)p->dot[c];save_user_settings(s);}
 radar_profile_seen=radar_profile_of(s);radar_profile_changed=0;return p!=NULL;
}
// Once a frame while it runs: a changed setup is written a second after the last change (not during a drag).
static void radar_profile_follow(const user_settings* s){
 if(!radar_profile_now[0]||!s)return;radar_profile now=radar_profile_of(s);
 if(!radar_profile_same(&now,&radar_profile_seen)){radar_auto_unknown=false;radar_profile_seen=now;radar_profile_changed=igGetTime();}
 if(radar_profile_changed>0&&igGetTime()-radar_profile_changed>1&&!igIsAnyItemActive())radar_profile_flush(s);
}
static const social_stream* radar_stream(const social_snapshot* d,const char* url){for(size_t i=0;i<d->stream_count;i++)if(url[0]&&!strcmp(d->streams[i].url,url))return &d->streams[i];return NULL;}
// The running streamer's server: read off their stream (most show it as text), else their Vlither profile's (only a
// linked player who shows it), else NULL. *read: it came from the stream.
static const char* radar_their_server(const social_snapshot* d,bool* read){
 const streamer_radar_result* r=streamer_radar_get();if(read)*read=r->server[0]!=0;if(r->server[0])return r->server;
 const social_stream* st=radar_stream(d,streamer_radar_url());return st&&st->server[0]?st->server:NULL;
}
// "a.b.c.d:port" or "[v6]:port" split into host and port (0 without one).
static void radar_split_server(const char* text,char* host,size_t size,int* port){
 snprintf(host,size,"%s",text);*port=0;char* colon=host[0]=='['?strstr(host,"]:"):strrchr(host,':');
 if(colon&&(host[0]=='['||!strchr(host,':')||colon==strrchr(host,':'))){if(host[0]=='[')colon++;*port=atoi(colon+1);*colon=0;}
}
// Whether the running streamer plays where this game does: 1 yes, 0 on another server, -1 not known. The same host and,
// when both are known, the same port.
static int radar_same_server(const tenv* env,const social_snapshot* d,const char** theirs){
 const char* server=radar_their_server(d,NULL);if(theirs)*theirs=server;
 if(!server||!env||!env->usr||env->usr->gdata.conn!=CONNECTED)return -1;
 char a[64],b[64];int pa,pb;radar_split_server(server,a,sizeof(a),&pa);radar_split_server(env->usr->usrs.ipv4,b,sizeof(b),&pb);
 return !strcasecmp(a,b)&&(!pa||!pb||pa==pb);
}
static ImVec4 radar_state_color(int state){
 switch(state){case RADAR_TRACKING:return (ImVec4){.35f,1,.5f,1};case RADAR_SEARCHING:case RADAR_LOADING:case RADAR_STARTING:return (ImVec4){1,.75f,.3f,1};
  case RADAR_FAILED:return (ImVec4){1,.4f,.4f,1};default:return (ImVec4){.6f,.65f,.7f,1};}
}
static const char* radar_state_text(const streamer_radar_result* r){
 static const char* const states[]={"TEXT_RADAR_STATE_OFF","TEXT_RADAR_STATE_STARTING","TEXT_RADAR_STATE_LOADING","TEXT_RADAR_STATE_SEARCHING","TEXT_RADAR_STATE_TRACKING","TEXT_RADAR_STATE_FAILED"};
 static const char* const errors[]={"TEXT_RADAR_STATE_FAILED","TEXT_RADAR_ERROR_LINK","TEXT_RADAR_ERROR_WEBVIEW","TEXT_RADAR_ERROR_READ","TEXT_RADAR_ERROR_NO_VIDEO"};
 if(r->state==RADAR_FAILED)return LocalizeText(errors[r->error>=0&&r->error<5?r->error:0]);
 return LocalizeText(states[r->state>=0&&r->state<6?r->state:0]);
}
// A coloured dot, then the state, then what it knows: how sure, how late, and whether it is this server.
static void radar_status(const tenv* env,const social_snapshot* d){
 const streamer_radar_result* r=streamer_radar_get();ImVec4 color=radar_state_color(r->state);
 ImVec2 at;igGetCursorScreenPos(&at);float line=igGetTextLineHeight();
 ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){at.x+6,at.y+line*.5f},5,igColorConvertFloat4ToU32(color),16);igDummy((ImVec2){14,line});igSameLine(0,6);
 igTextColored(color,"%s",radar_state_text(r));
 if(streamer_radar_running()&&radar_channel[0]){igSameLine(0,8);igTextColored((ImVec4){.55f,.8f,1,1},"%s",radar_channel);}
 if(r->state==RADAR_TRACKING||r->state==RADAR_SEARCHING){
  char text[128];
  if(r->found){snprintf(text,sizeof(text),LocalizeText("TEXT_RADAR_CONFIDENCE"),(int)lroundf(r->confidence*100));igTextDisabled("%s",text);igSameLine(0,12);}
  if(r->behind>=0)snprintf(text,sizeof(text),LocalizeText("TEXT_RADAR_DELAY"),r->behind);else snprintf(text,sizeof(text),"%s",LocalizeText("TEXT_RADAR_DELAY_UNKNOWN"));
  igTextDisabled("%s",text);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RADAR_DELAY_HINT"));
 }
 if(streamer_radar_running()){const char* theirs=NULL;int same=radar_same_server(env,d,&theirs);char text[200];bool read=false;radar_their_server(d,&read);
  // Where their server came from, then whether it is this one.
  if(theirs){snprintf(text,sizeof(text),LocalizeText(read?"TEXT_RADAR_SERVER_READ":"TEXT_RADAR_SERVER_PROFILE"),theirs);igTextDisabled("%s",text);igSameLine(0,10);}
  if(same==1)igTextColored((ImVec4){.35f,1,.5f,1},"%s",LocalizeText("TEXT_RADAR_SERVER_SAME"));
  else if(same==0){snprintf(text,sizeof(text),LocalizeText("TEXT_RADAR_SERVER_OTHER"),theirs);igTextColored((ImVec4){1,.55f,.35f,1},"%s",text);}
  else if(theirs)igTextDisabled("%s",LocalizeText("TEXT_RADAR_SERVER_NOT_PLAYING"));
  else igTextDisabled("%s",LocalizeText(streamer_radar_get()->can_read_server||streamer_radar_get()->state<RADAR_SEARCHING?"TEXT_RADAR_SERVER_UNKNOWN":"TEXT_RADAR_SERVER_NO_READER"));
 }
}
// A picture that changes a few times a second: drawn from the GPU once it is there, the one before until then.
typedef struct { uint32_t* shown; int w,h; bool has; } radar_picture;
static radar_picture radar_crop_picture,radar_frame_picture;
static void radar_picture_draw(radar_picture* p,const uint32_t* latest,bool has_latest,int w,int h,ImVec2 min,ImVec2 max,float rounding){
 ImDrawList* draw=igGetWindowDrawList();
 if(!p->shown){p->shown=calloc((size_t)w*h,sizeof(uint32_t));p->w=w;p->h=h;if(!p->shown)return;}
 if(has_latest&&picture_atlas_draw(draw,latest,w,h,min,max,rounding)){memcpy(p->shown,latest,(size_t)w*h*sizeof(uint32_t));p->has=true;return;}
 if(p->has)picture_atlas_draw(draw,p->shown,w,h,min,max,rounding);
}
static void radar_square(const user_settings* s,float aspect,float* rx,float* ry,float* rw,float* rh);
// Their minimap as the radar reads it: round, with a ring where it found their dot. Dragging it moves the square read
// (the picture follows the mouse, finer than in the whole picture); the wheel over it changes the minimap's size.
static ImVec4 radar_preview_rect; // where it was last drawn: x, y, size (tests press on it)
static void radar_preview(float size,user_settings* s){
 const streamer_radar_result* r=streamer_radar_get();ImVec2 at;igGetCursorScreenPos(&at);radar_preview_rect=(ImVec4){at.x,at.y,size,0};
 igInvisibleButton("##radar_preview",(ImVec2){size,size},0);bool clicked=igIsItemClicked(ImGuiMouseButton_Left);
 static bool dragged,pick_gesture;
 if(igIsItemActivated()){dragged=false;pick_gesture=radar_picking;}
 // Picking: the clicked place's colour, as the brightest pixel within two of it (a click rarely hits a 3-pixel dot dead on).
 if(radar_picking&&igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
 if(radar_picking&&clicked&&s&&radar_crop_picture.has){ImVec2 mouse=igGetIO_Nil()->MousePos;int cx=(int)((mouse.x-at.x)/size*RADAR_CROP),cy=(int)((mouse.y-at.y)/size*RADAR_CROP),best=-1,bright=-1;
  for(int y=cy-2;y<=cy+2;y++)for(int x=cx-2;x<=cx+2;x++){if(x<0||y<0||x>=RADAR_CROP||y>=RADAR_CROP)continue;uint32_t p=radar_crop_picture.shown[y*RADAR_CROP+x];int v=(int)fmaxf(fmaxf(p&255,p>>8&255),p>>16&255);if(v>bright){bright=v;best=y*RADAR_CROP+x;}}
  if(best>=0){uint32_t p=radar_crop_picture.shown[best];s->radar_dot[0]=p&255;s->radar_dot[1]=p>>8&255;s->radar_dot[2]=p>>16&255;s->radar_dot_custom=true;save_user_settings(s);}
  radar_picking=false;}
 if(!radar_picking&&s&&streamer_radar_running()){ImGuiIO* io=igGetIO_Nil();float aspect=r->video_w>0&&r->video_h>0?(float)r->video_w/r->video_h:16.f/9;
  bool dragging=!pick_gesture&&igIsItemActive()&&igIsMouseDragging(ImGuiMouseButton_Left,-1);
  bool center_click=!pick_gesture&&igIsItemDeactivated()&&igIsMouseReleased_Nil(ImGuiMouseButton_Left)&&igIsItemHovered(0)&&!dragged;
  if((dragging||center_click)&&s->radar_corner!=RADAR_CORNER_CUSTOM){float rx,ry,rw,rh;radar_square(s,aspect,&rx,&ry,&rw,&rh);s->radar_custom_size=s->radar_size;s->radar_x=rx+rw*.5f;s->radar_y=ry+rh*.5f;s->radar_corner=RADAR_CORNER_CUSTOM;}
  if(dragging){dragged=true;float side=s->radar_custom_size;
   s->radar_x=fmaxf(0,fminf(1,s->radar_x-io->MouseDelta.x/size*side/aspect*.35f));s->radar_y=fmaxf(0,fminf(1,s->radar_y-io->MouseDelta.y/size*side*.35f));ui_settings_mark_seen("STREAMER_RADAR_POSITION");}
  if(center_click){float side=s->radar_custom_size;s->radar_x=fmaxf(0,fminf(1,s->radar_x+((io->MousePos.x-at.x)/size-.5f)*side/aspect));s->radar_y=fmaxf(0,fminf(1,s->radar_y+((io->MousePos.y-at.y)/size-.5f)*side));ui_settings_mark_seen("STREAMER_RADAR_POSITION");}
  if(igIsItemHovered(0)&&io->MouseWheel!=0){float* side=s->radar_corner==RADAR_CORNER_CUSTOM?&s->radar_custom_size:&s->radar_size;*side=fmaxf(.05f,fminf(.6f,*side*(1-io->MouseWheel*.005f)));ui_settings_mark_seen("STREAMER_RADAR_SIZE");}
  if(igIsItemActive())igSetMouseCursor(ImGuiMouseCursor_ResizeAll);else if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
  if(igIsItemDeactivated())save_user_settings(s);}
 ImDrawList* draw=igGetWindowDrawList();ImVec2 center={at.x+size*.5f,at.y+size*.5f};
 ImDrawList_AddCircleFilled(draw,center,size*.5f,igGetColorU32_Col(ImGuiCol_FrameBg,1),64);
 if(streamer_radar_running()&&(r->has_crop||radar_crop_picture.has))radar_picture_draw(&radar_crop_picture,r->crop,r->has_crop,RADAR_CROP,RADAR_CROP,at,(ImVec2){at.x+size,at.y+size},size*.5f);
 else{const char* empty=LocalizeText("TEXT_RADAR_NO_FRAME");ImVec2 text;igCalcTextSize(&text,empty,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){center.x-text.x*.5f,center.y-text.y*.5f},igGetColorU32_Col(ImGuiCol_TextDisabled,1),empty,NULL);}
 ImDrawList_AddCircle(draw,center,size*.5f,igGetColorU32_Col(ImGuiCol_Border,1),64,2);
 if(streamer_radar_running()&&r->found){ImVec2 dot={center.x+r->x*size*.5f,center.y+r->y*size*.5f};
  ImDrawList_AddCircle(draw,dot,9,0xff8c46ff,24,2.5f);ImDrawList_AddLine(draw,(ImVec2){dot.x-14,dot.y},(ImVec2){dot.x-6,dot.y},0xff8c46ff,2);ImDrawList_AddLine(draw,(ImVec2){dot.x+6,dot.y},(ImVec2){dot.x+14,dot.y},0xff8c46ff,2);
  ImDrawList_AddLine(draw,(ImVec2){dot.x,dot.y-14},(ImVec2){dot.x,dot.y-6},0xff8c46ff,2);ImDrawList_AddLine(draw,(ImVec2){dot.x,dot.y+6},(ImVec2){dot.x,dot.y+14},0xff8c46ff,2);}
 if(radar_picking)ImDrawList_AddCircle(draw,center,size*.5f+3,0xff40d0ff,64,2);
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(radar_picking?"TEXT_RADAR_DOT_PICK_HINT":streamer_radar_running()?"TEXT_RADAR_PREVIEW_DRAG_HINT":"TEXT_RADAR_PREVIEW_HINT"));
}
// The square the radar reads, as shares of the picture (x, y, width, height), from the settings.
static void radar_square(const user_settings* s,float aspect,float* rx,float* ry,float* rw,float* rh){
 bool custom=s->radar_corner==RADAR_CORNER_CUSTOM;float side=custom?s->radar_custom_size:s->radar_size,m=.012f;
 *rw=side/aspect;*rh=side;
 if(custom){*rx=s->radar_x-*rw*.5f;*ry=s->radar_y-side*.5f;}
 else{*rx=s->radar_corner==RADAR_CORNER_BOTTOM_RIGHT||s->radar_corner==RADAR_CORNER_TOP_RIGHT?1-*rw-m/aspect:m/aspect;*ry=s->radar_corner<=RADAR_CORNER_BOTTOM_LEFT?1-side-m:m;}
}
// The whole picture, with that square on it. The square is dragged with the mouse (a click elsewhere puts it there);
// moving it from a corner makes the place Custom, with the same size.
static void radar_frame_picker(user_settings* s,float width){
 static ImVec2 grab;
 const streamer_radar_result* r=streamer_radar_get();float height=width*9/16;ImVec2 at;igGetCursorScreenPos(&at);
 float aspect=r->video_w>0&&r->video_h>0?(float)r->video_w/r->video_h:16.f/9;
 igInvisibleButton("##radar_frame",(ImVec2){width,height},0);
 ImVec2 mouse=igGetIO_Nil()->MousePos;float u=(mouse.x-at.x)/width,v=(mouse.y-at.y)/height,rx,ry,rw,rh;
 radar_square(s,aspect,&rx,&ry,&rw,&rh);bool inside=u>=rx&&u<=rx+rw&&v>=ry&&v<=ry+rh;
 if(igIsItemActivated()){
  if(s->radar_corner!=RADAR_CORNER_CUSTOM){s->radar_custom_size=s->radar_size;s->radar_x=rx+rw*.5f;s->radar_y=ry+rh*.5f;s->radar_corner=RADAR_CORNER_CUSTOM;}
  grab=inside?(ImVec2){u-(rx+rw*.5f),v-(ry+rh*.5f)}:(ImVec2){0,0};ui_settings_mark_seen("STREAMER_RADAR_POSITION");
 }
 if(igIsItemActive()){s->radar_x=fmaxf(0,fminf(1,u-grab.x));s->radar_y=fmaxf(0,fminf(1,v-grab.y));igSetMouseCursor(ImGuiMouseCursor_ResizeAll);radar_square(s,aspect,&rx,&ry,&rw,&rh);}
 else if(igIsItemHovered(0)){igSetMouseCursor(inside?ImGuiMouseCursor_ResizeAll:ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_RADAR_CUSTOM_HINT"));}
 if(igIsItemDeactivated())save_user_settings(s);
 ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+width,at.y+height};
 ImDrawList_AddRectFilled(draw,at,end,igGetColorU32_Col(ImGuiCol_FrameBg,1),6,0);
 if(streamer_radar_running()&&(r->has_frame||radar_frame_picture.has))radar_picture_draw(&radar_frame_picture,r->frame,r->has_frame,RADAR_FRAME_W,RADAR_FRAME_H,at,end,6);
 else{const char* empty=LocalizeText("TEXT_RADAR_NO_FRAME");ImVec2 text;igCalcTextSize(&text,empty,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+(width-text.x)*.5f,at.y+(height-text.y)*.5f},igGetColorU32_Col(ImGuiCol_TextDisabled,1),empty,NULL);}
 ImDrawList_AddRect(draw,at,end,igGetColorU32_Col(ImGuiCol_Border,1),6,0,1);
 ImVec2 low={at.x+rx*width,at.y+ry*height},high={at.x+(rx+rw)*width,at.y+(ry+rh)*height};
 ImDrawList_PushClipRect(draw,at,end,true);
 ImDrawList_AddRectFilled(draw,low,high,igIsItemActive()?0x308c46ff:0x158c46ff,3,0);
 ImDrawList_AddRect(draw,low,high,0xff8c46ff,3,0,2);ImDrawList_AddCircle(draw,(ImVec2){(low.x+high.x)*.5f,(low.y+high.y)*.5f},(high.x-low.x)*.5f,0x998c46ff,40,1.5f);
 ImDrawList_PopClipRect(draw);
}
// One live stream to pick: its round picture, title, platform and channel, outlined when it is the chosen one.
static bool radar_stream_card(const social_stream* st,bool chosen,bool running){
 igPushID_Str(st->url);ImVec2 pos,row,title_size,channel_size;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&row);
 float line=igGetTextLineHeight(),radius=18,text_x=pos.x+radius*2+18,wrap=fmaxf(40,row.x-radius*2-28);
 const char* title=st->title[0]?st->title:st->channel;char channel[160];snprintf(channel,sizeof(channel),"%s · %s",!strcmp(st->platform,"twitch")?"Twitch":"YouTube",st->channel);
 igCalcTextSize(&title_size,title,NULL,false,wrap);igCalcTextSize(&channel_size,channel,NULL,false,wrap);
 float height=fmaxf(48,title_size.y+channel_size.y+16+(running?line+4:0));
 bool clicked=igInvisibleButton("##radar_stream_card",(ImVec2){fmaxf(1,row.x),height},0),over=igIsItemHovered(0);if(over){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s\n%s",title,channel);}
 ImDrawList* draw=igGetWindowDrawList();ImVec2 end={pos.x+row.x,pos.y+height};
 ImDrawList_AddRectFilled(draw,pos,end,igGetColorU32_Col(ImGuiCol_FrameBg,over||chosen?.9f:.55f),9,0);ImDrawList_AddRect(draw,pos,end,chosen?0xff8c46ff:igGetColorU32_Col(ImGuiCol_Border,1),9,0,chosen?2:1);
 stream_thumbnail(st,(ImVec2){pos.x+8+radius,pos.y+height*.5f},radius);
 ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){text_x,pos.y+6},0xffffffff,title,NULL,wrap,NULL);
 ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){text_x,pos.y+10+title_size.y},0xffffcc8c,channel,NULL,wrap,NULL);
 if(running)ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){text_x,pos.y+height-line-5},igColorConvertFloat4ToU32(radar_state_color(streamer_radar_get()->state)),radar_state_text(streamer_radar_get()),NULL,wrap,NULL);
 igPopID();return clicked;
}
// A card as the profile's: the theme's panel colour, a border, padding; width 0 fills the row.
static void radar_card_begin(const char* id,float width){
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
 ui_social_begin_child(id,(ImVec2){width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
}
static void radar_card_end(void){igEndChild();igPopStyleVar(1);igPopStyleColor(1);}
// The entry in the Streamers window.
static void streamer_radar_entry(const social_snapshot* d){
 if(!radar_allowed(d))return;
 char label[160];snprintf(label,sizeof(label),"\xF0\x9F\x93\xA1 %s###radar_entry",LocalizeText("TEXT_STREAMER_RADAR"));
 if(igButton(label,(ImVec2){0,0})){ui_settings_mark_seen("TEXT_STREAMER_RADAR");radar_open_requested=true;}
 radar_new_bubble(!ui_settings_seen("TEXT_STREAMER_RADAR")?"TEXT_STREAMER_RADAR":"STREAMER_RADAR_CHANGE");
 if(streamer_radar_running()){igSameLine(0,10);igAlignTextToFramePadding();const streamer_radar_result* r=streamer_radar_get();igTextColored(radar_state_color(r->state),"%s",radar_state_text(r));if(radar_channel[0]){igSameLine(0,6);igTextColored((ImVec4){.55f,.8f,1,1},"%s",radar_channel);}}
 igSpacing();
}
static void radar_start_selected(const social_snapshot* d){
 if(!social_env)return;
 const social_stream* st=radar_draft.source==0?radar_stream(d,radar_draft.selected_url):NULL;
 const char* url=radar_draft.source==0?radar_draft.selected_url:radar_draft.custom_url;
 // The streamer before keeps what was last set for them; this one gets theirs.
 radar_profile_flush(&social_env->usr->usrs);
 char key[160];radar_profile_key(st,url,key,sizeof(key));bool known=radar_profile_take(&social_env->usr->usrs,key);radar_auto_unknown=!known;radar_auto_pending=false;
 if(!social_env->wnd)return;
 const char* platform=st?st->platform:streamer_radar_platform(url);
 snprintf(radar_channel,sizeof(radar_channel),"%s",st?st->channel:"");snprintf(radar_platform,sizeof(radar_platform),"%s",platform?platform:"");
 radar_crop_picture.has=radar_frame_picture.has=false;
 streamer_radar_set_region(radar_region_of(&social_env->usr->usrs));
 if(streamer_radar_start(social_env->wnd->handle,platform?platform:"",url)){radar_selecting=false;if(!known){streamer_radar_auto_detect();radar_auto_pending=true;}}
}
static void radar_source_panel(const social_snapshot* d,bool wide){
  igTextColored((ImVec4){.5f,.8f,1,1},"%s",LocalizeText("TEXT_RADAR_SOURCE"));
  for(int i=0;i<2;i++){if(i)profile_action_continue(action_width(LocalizeText("TEXT_RADAR_CUSTOM")));bool on=radar_draft.source==i;if(on)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonActive]);
   if(igSmallButton(LocalizeText(i?"TEXT_RADAR_CUSTOM":"TEXT_RADAR_SELECT"))){radar_draft.source=i;ui_settings_mark_seen("STREAMER_RADAR_SOURCE");}if(on)igPopStyleColor(1);
   if(i==1)radar_new_bubble("STREAMER_RADAR_SOURCE");}
  igSpacing();
  if(radar_draft.source==0){
   int listed=0;for(size_t i=0;i<d->stream_count;i++)if(!strcmp(d->streams[i].platform,"youtube")||!strcmp(d->streams[i].platform,"twitch"))listed++;
   if(!listed){igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RADAR_NO_STREAMS"));igPopTextWrapPos();}
   else{
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RADAR_PICK"));igPopTextWrapPos();radar_new_bubble("STREAMER_RADAR_STREAM");
    ImVec2 available;igGetContentRegionAvail(&available);float list_height=fmaxf(100,available.y-12);
    ui_social_begin_child("##radar_streams",(ImVec2){0,list_height},0,0);
    for(int platform=0;platform<2;platform++){
      const char* kind=platform?"youtube":"twitch";bool heading=false;
      for(size_t i=0;i<d->stream_count;i++){const social_stream* st=&d->streams[i];if(strcmp(st->platform,kind))continue;
        if(!heading){heading=true;igTextColored(platform?(ImVec4){1,.22f,.22f,1}:(ImVec4){.64f,.38f,1,1},"%s",platform?"YOUTUBE":"TWITCH");igSeparator();}
        if(radar_stream_card(st,!strcmp(st->url,radar_draft.selected_url),streamer_radar_running()&&!strcmp(st->url,streamer_radar_url()))){snprintf(radar_draft.selected_url,sizeof(radar_draft.selected_url),"%s",st->url);ui_settings_mark_seen("STREAMER_RADAR_STREAM");}
      }
    }
    igEndChild();
   }
   // A chosen stream that went offline keeps its link, shown under the list.
   if(radar_draft.selected_url[0]&&!radar_stream(d,radar_draft.selected_url)){igPushTextWrapPos(0);igTextDisabled("%s",radar_draft.selected_url);igPopTextWrapPos();}
  }else{
   igTextUnformatted(LocalizeText("TEXT_RADAR_URL"),NULL);igSetNextItemWidth(-48);
   igInputTextWithHint("##radar_url","https://www.youtube.com/watch?v=...",radar_draft.custom_url,sizeof(radar_draft.custom_url),0,NULL,NULL);
   if(igIsItemActivated())ui_settings_mark_seen("STREAMER_RADAR_URL");radar_new_bubble("STREAMER_RADAR_URL");
   if(radar_draft.custom_url[0]&&!streamer_radar_platform(radar_draft.custom_url)){igPushTextWrapPos(0);igTextColored((ImVec4){1,.55f,.35f,1},"%s",LocalizeText("TEXT_RADAR_ERROR_LINK"));igPopTextWrapPos();}
  }
}
static void radar_setup_panel(user_settings* settings){
  // The colour of their dot: white unless picked from the preview (some mods colour it).
  if(settings){
   igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_RADAR_DOT"),NULL);igSameLine(0,8);
   {ImVec2 at;igGetCursorScreenPos(&at);float side=igGetFrameHeight();ImU32 color=settings->radar_dot_custom?0xff000000u|settings->radar_dot[2]<<16|settings->radar_dot[1]<<8|settings->radar_dot[0]:0xffffffff;
    ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+side,at.y+side},color,4,0);ImDrawList_AddRect(igGetWindowDrawList(),at,(ImVec2){at.x+side,at.y+side},igGetColorU32_Col(ImGuiCol_Border,1),4,0,1);igDummy((ImVec2){side,side});}
   igSameLine(0,8);igTextDisabled("%s",settings->radar_dot_custom?LocalizeText("TEXT_RADAR_DOT_PICKED"):LocalizeText("TEXT_RADAR_DOT_WHITE"));
   igBeginDisabled(!streamer_radar_running()||!radar_crop_picture.has);
   // Pushed and popped by the same flag: the click below changes radar_picking in between.
   bool highlighted=radar_picking;if(highlighted)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonActive]);
   if(igButton(LocalizeText(radar_picking?"TEXT_RADAR_DOT_PICKING":"TEXT_RADAR_DOT_PICK"),(ImVec2){0,0})){radar_picking=!radar_picking;ui_settings_mark_seen("STREAMER_RADAR_DOT");}
   if(highlighted)igPopStyleColor(1);
   igEndDisabled();
   if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(streamer_radar_running()?"TEXT_RADAR_DOT_PICK_HINT":"TEXT_RADAR_DOT_NEEDS_STREAM"));
   radar_new_bubble("STREAMER_RADAR_DOT");
   if(settings->radar_dot_custom){igSameLine(0,-1);if(igButton(LocalizeText("TEXT_RADAR_DOT_RESET"),(ImVec2){0,0})){settings->radar_dot_custom=false;settings->radar_dot[0]=settings->radar_dot[1]=settings->radar_dot[2]=255;save_user_settings(settings);}}
   if(!streamer_radar_running())radar_picking=false;
   igSpacing();
  }
  if(settings){
   static const char* const corners[RADAR_CORNERS]={"TEXT_RADAR_CORNER_BR","TEXT_RADAR_CORNER_BL","TEXT_RADAR_CORNER_TR","TEXT_RADAR_CORNER_TL","TEXT_RADAR_CORNER_CUSTOM"};
   igTextUnformatted(LocalizeText("TEXT_RADAR_POSITION"),NULL);
   if(streamer_radar_running()&&radar_profile_now[0]&&!radar_auto_unknown){igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_RADAR_SAVED_FOR_STREAMER"));igPopTextWrapPos();if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RADAR_SAVED_FOR_STREAMER_HINT"));}
   igSetNextItemWidth(-48);
   int corner=settings->radar_corner>=0&&settings->radar_corner<RADAR_CORNERS?settings->radar_corner:0;
   if(igBeginCombo("##radar_corner",LocalizeText(corners[corner]),0)){ui_settings_mark_seen("STREAMER_RADAR_POSITION");
    for(int i=0;i<RADAR_CORNERS;i++)if(igSelectable_Bool(LocalizeText(corners[i]),corner==i,0,(ImVec2){0,0})){settings->radar_corner=i;save_user_settings(settings);}
    igEndCombo();}
   radar_new_bubble("STREAMER_RADAR_POSITION");
   float* size=settings->radar_corner==RADAR_CORNER_CUSTOM?&settings->radar_custom_size:&settings->radar_size;float percent=*size*100;
   igTextUnformatted(LocalizeText("TEXT_RADAR_SIZE"),NULL);igSetNextItemWidth(-48);
   if(igSliderFloat("##radar_size",&percent,5,60,"%.0f%%",ImGuiSliderFlags_AlwaysClamp)){*size=percent/100;ui_settings_mark_seen("STREAMER_RADAR_SIZE");}
   if(igIsItemDeactivatedAfterEdit())save_user_settings(settings);
   if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RADAR_SIZE_HINT"));
   radar_new_bubble("STREAMER_RADAR_SIZE");
  }
}
static void radar_guidance_panel(user_settings* settings){
  if(settings){if(igCheckbox(LocalizeText("TEXT_RADAR_ARROW"),&settings->radar_arrow)){save_user_settings(settings);ui_settings_mark_seen("STREAMER_RADAR_ARROW");}
   if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RADAR_ARROW_HINT"));radar_new_bubble("STREAMER_RADAR_ARROW");
   if(settings->radar_arrow){igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_RADAR_ARROW_SIZE"),NULL);igSetNextItemWidth(-1);
    float percent=settings->radar_arrow_size*100;if(igSliderFloat("##radar_arrow_size",&percent,10,200,"%.0f%%",ImGuiSliderFlags_AlwaysClamp)){settings->radar_arrow_size=percent/100;ui_settings_mark_seen("STREAMER_RADAR_ARROW_SIZE");}
    if(igIsItemDeactivatedAfterEdit())save_user_settings(settings);radar_new_bubble("STREAMER_RADAR_ARROW_SIZE");}}
}
static void radar_live_views(user_settings* settings){
 ImVec2 room;igGetContentRegionAvail(&room);bool split=room.x>=660;
 if(split){igBeginTable("##radar_live_views",2,ImGuiTableFlags_SizingStretchSame, (ImVec2){0,0},0);igTableNextColumn();}
 igTextColored((ImVec4){.55f,.8f,1,1},"%s",LocalizeText("TEXT_RADAR_PREVIEW"));igSpacing();
 ImVec2 inner;igGetContentRegionAvail(&inner);float size=fminf(320,fmaxf(64,inner.x-16));
 igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(inner.x-size)*.5f));radar_preview(size,settings);
 if(split)igTableNextColumn();else igSpacing();
 igPushTextWrapPos(0);igTextColored((ImVec4){.55f,.8f,1,1},"%s",LocalizeText("TEXT_RADAR_WHOLE_PICTURE"));igPopTextWrapPos();
 igGetContentRegionAvail(&inner);float width=fmaxf(64,fminf(inner.x,560));
 if(settings){igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(inner.x-width)*.5f));radar_frame_picker(settings,width);}
 if(split)igEndTable();
}
// Use it fairly (user, 2026-11-23, when the radar became everyone's): before the first use a player agrees, in a popup
// with the rules in a box and OK / Cancel centred below it, to use the radar to find and play alongside streamers and
// never to harass, follow or snipe them or their viewers. Remembered per player (radar_agreement.txt holds the version
// agreed to); a new version of the rules asks again.
#define RADAR_AGREEMENT_VERSION 1
#define RADAR_AGREEMENT_FILE "radar_agreement.txt"
static bool radar_agreement_open;
static int radar_agreed_version=-1;
static bool radar_agreed(void){if(radar_agreed_version<0){radar_agreed_version=0;FILE* f=userdata_fopen(RADAR_AGREEMENT_FILE,"r");if(f){int v=0;if(fscanf(f,"%d",&v)==1)radar_agreed_version=v;fclose(f);}}return radar_agreed_version>=RADAR_AGREEMENT_VERSION;}
static void radar_agree(void){radar_agreed_version=RADAR_AGREEMENT_VERSION;FILE* f=userdata_fopen(RADAR_AGREEMENT_FILE,"w");if(f){fprintf(f,"%d\n",RADAR_AGREEMENT_VERSION);fclose(f);}}
static void radar_agreement_popup(void){
 if(!radar_agreement_open)return;
 ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos((ImVec2){v->WorkPos.x+v->WorkSize.x*.5f,v->WorkPos.y+v->WorkSize.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
 igSetNextWindowSize((ImVec2){fminf(520,v->WorkSize.x-40),0},ImGuiCond_Always);
 ImGuiStyle saved=ui_social_theme_begin();igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,16}));
 char title[96];snprintf(title,sizeof(title),"%s###radar_agreement",LocalizeText("TEXT_RADAR_AGREEMENT_TITLE"));
 bool open=true;
 if(igBegin(title,&open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_AlwaysAutoResize)){
  ui_social_theme_background();igBringWindowToDisplayFront(igGetCurrentWindow());
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.08f,.1f,.12f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
  ui_social_begin_child("##radar_rules",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  igPushTextWrapPos(0);igTextUnformatted(LocalizeText("TEXT_RADAR_AGREEMENT_TEXT"),NULL);igPopTextWrapPos();
  igEndChild();igPopStyleVar(1);igPopStyleColor(1);igDummy((ImVec2){0,6});
  const char* ok=LocalizeLabel("TEXT_RADAR_AGREEMENT_OK");const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(ok)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
  if(colored_action(ok,true)){radar_agree();radar_agreement_open=false;radar_open_requested=true;}
  igSameLine(0,-1);if(igButton(cancel,(ImVec2){0,0}))radar_agreement_open=false;
  if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))radar_agreement_open=false;
 }
 igEnd();igPopStyleVar(1);ui_social_theme_end(saved);if(!open)radar_agreement_open=false;
}
static void draw_streamer_radar(void){
 const social_snapshot* d=social_service_get(&service);
 // Permissions are checked every frame (open to everyone now; kept as the one place to gate it again).
 if(!radar_allowed(d)){if(streamer_radar_running())streamer_radar_stop();radar_open_requested=radar_window_open=false;return;}
 user_settings* settings=social_env?&social_env->usr->usrs:NULL;
 const streamer_radar_result* detected=streamer_radar_get();
 if(settings&&radar_auto_pending&&detected->detection==RADAR_DETECT_FOUND){settings->radar_corner=RADAR_CORNER_CUSTOM;settings->radar_x=detected->detected_region.x;settings->radar_y=detected->detected_region.y;settings->radar_custom_size=detected->detected_region.custom_size;radar_auto_pending=radar_auto_unknown=false;save_user_settings(settings);radar_profile_flush(settings);}
 else if(radar_auto_pending&&detected->detection==RADAR_DETECT_FAILED)radar_auto_pending=false;
 if(settings)streamer_radar_set_region(radar_region_of(settings));
 if(streamer_radar_running())radar_profile_follow(settings);
 streamer_radar_previews(radar_window_open,radar_window_open);
 streamer_radar_tick();
 // The first time: the fair-use agreement before the radar opens (radar_agreement_popup).
 if(radar_open_requested&&!radar_agreed()){radar_open_requested=false;radar_agreement_open=true;}
 radar_agreement_popup();
 if(radar_open_requested){radar_open_requested=false;radar_window_open=true;raise_window(&radar_window_open);}
 if(!radar_window_open)return;
 if(radar_selecting&&radar_change_requested){ui_settings_mark_seen("STREAMER_RADAR_CHANGE");radar_change_requested=false;}
 char title[128];snprintf(title,sizeof(title),"%s###streamer_radar",LocalizeText("TEXT_STREAMER_RADAR"));
 {ImGuiViewport* vp=igGetMainViewport();ImVec2 view=vp->WorkSize,limit={fmaxf(1,view.x-24),fmaxf(1,view.y-24)};igSetNextWindowSize((ImVec2){fminf(1140,limit.x),fminf(800,limit.y)},ImGuiCond_Appearing);igSetNextWindowSizeConstraints((ImVec2){fminf(740,limit.x),fminf(500,limit.y)},limit,NULL,NULL);
 }
 radar_profile before=settings?radar_profile_of(settings):(radar_profile){0};
 if(begin_auxiliary(title,&radar_window_open)){
  // Clamp after begin_auxiliary, which supplies its own opening position.
  if(!social_open&&!(igGetCurrentWindow()->Flags&ImGuiWindowFlags_NoSavedSettings)){ImGuiViewport* vp=igGetMainViewport();ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);
   ImVec2 clamped={fmaxf(vp->WorkPos.x+12,fminf(pos.x,vp->WorkPos.x+vp->WorkSize.x-size.x-12)),fmaxf(vp->WorkPos.y+12,fminf(pos.y,vp->WorkPos.y+vp->WorkSize.y-size.y-12))};
   if(clamped.x!=pos.x||clamped.y!=pos.y)igSetWindowPos_Vec2(clamped,ImGuiCond_Always);}

  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,6);igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,8});
  radar_card_begin("##radar_overview",0);
  igPushFont(igGetFont(),igGetFontSize()*1.2f);igTextUnformatted(LocalizeText("TEXT_STREAMER_RADAR"),NULL);igPopFont();igSameLine(0,10);igTextDisabled("(?)");if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RADAR_HINT"));
  igPushTextWrapPos(0);radar_status(social_env,d);igPopTextWrapPos();igSpacing();
  bool picker=!streamer_radar_running()||radar_selecting;
  if(!picker){if(igButton(LocalizeText("TEXT_RADAR_CHANGE_STREAM"),(ImVec2){0,0})){radar_selecting=true;radar_change_requested=true;}radar_new_bubble("STREAMER_RADAR_CHANGE");
  igSpacing();igBeginDisabled(!streamer_radar_running());
  if(igButton(LocalizeText("TEXT_RADAR_AUTO_DETECT"),(ImVec2){0,0})){streamer_radar_auto_detect();radar_auto_pending=true;ui_settings_mark_seen("STREAMER_RADAR_AUTO_DETECT");}
  igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_RADAR_AUTO_HINT"));radar_new_bubble("STREAMER_RADAR_AUTO_DETECT");
  int detection=streamer_radar_get()->detection;
  if(detection!=RADAR_DETECT_IDLE){igSameLine(0,12);igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(detection==RADAR_DETECT_SEARCHING?"TEXT_RADAR_AUTO_SEARCHING":detection==RADAR_DETECT_FOUND?"TEXT_RADAR_AUTO_FOUND":"TEXT_RADAR_AUTO_FAILED"));igPopTextWrapPos();}

  }
  radar_card_end();igSpacing();
  ImVec2 room;igGetContentRegionAvail(&room);float footer=(room.x<600?2:1)*igGetFrameHeightWithSpacing()+18;
  ui_social_begin_child("##radar_body",(ImVec2){0,fmaxf(1,room.y-footer)},0,0);
  if(picker){radar_source_panel(d,true);}
  else{
   radar_live_views(settings);igSpacing();igSeparator();
   if(igCollapsingHeader_TreeNodeFlags(LocalizeText("TEXT_RADAR_FINE_TUNE"),0))radar_setup_panel(settings);
   if(igCollapsingHeader_TreeNodeFlags(LocalizeText("TEXT_RADAR_GUIDANCE"),0))radar_guidance_panel(settings);
  }
  igEndChild();igSpacing();
  // Start, switch to the chosen streamer, or stop; centred.
  const char* url=radar_draft.source==0?radar_draft.selected_url:radar_draft.custom_url;
  bool can_start=url[0]&&(radar_draft.source==0?radar_stream(d,url)!=NULL||streamer_radar_platform(url):streamer_radar_platform(url)!=NULL);
  bool running=streamer_radar_running(),same=running&&!picker;
  const char* action=!running?"TEXT_RADAR_START":same?"TEXT_RADAR_STOP":"TEXT_RADAR_SWITCH";
  float width=action_width(LocalizeText(action))+(running&&!same?action_width(LocalizeText("TEXT_RADAR_STOP"))+igGetStyle()->ItemSpacing.x:0)+action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC"))+igGetStyle()->ItemSpacing.x;
  igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
  igBeginDisabled(!same&&!can_start);
  if(colored_action(LocalizeText(action),!same)){if(same){radar_profile_flush(settings);streamer_radar_stop();radar_profile_now[0]=0;}else radar_start_selected(d);ui_settings_mark_seen("STREAMER_RADAR_START");}
  igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(same?"TEXT_RADAR_STOP_HINT":"TEXT_RADAR_START_HINT"));
  radar_new_bubble("STREAMER_RADAR_START");
  if(running&&!same){profile_action_continue(action_width(LocalizeText("TEXT_RADAR_STOP")));if(colored_action(LocalizeText("TEXT_RADAR_STOP"),false)){radar_profile_flush(settings);streamer_radar_stop();radar_profile_now[0]=0;}}
  profile_action_continue(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")));if(igButton(LocalizeText("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))radar_window_open=false;
  if(settings){radar_profile after=radar_profile_of(settings);if(radar_auto_pending&&!radar_profile_same(&before,&after)){streamer_radar_cancel_auto_detect();radar_auto_pending=radar_auto_unknown=false;}}
  igPopStyleVar(3);
 }igEnd();
}

// A speaker, drawn into a size-tall square around centre: red with a cross when muted, white with sound waves moving
// out of it while their stream has real sound (speech, music), grey when it is quiet or only static.
static void radar_speaker(ImDrawList* draw,ImVec2 centre,float size,bool muted,bool sounding){
 ImU32 color=muted?0xff4a4aff:sounding?0xffffffff:0xff9a9a9a;float u=size/16;
 ImVec2 body[6]={{centre.x-7*u,centre.y-2.5f*u},{centre.x-4*u,centre.y-2.5f*u},{centre.x,centre.y-6*u},{centre.x,centre.y+6*u},{centre.x-4*u,centre.y+2.5f*u},{centre.x-7*u,centre.y+2.5f*u}};
 ImDrawList_AddConcavePolyFilled(draw,body,6,color);
 if(muted){ImDrawList_AddLine(draw,(ImVec2){centre.x+2.5f*u,centre.y-3*u},(ImVec2){centre.x+8*u,centre.y+3*u},color,1.8f*u);ImDrawList_AddLine(draw,(ImVec2){centre.x+8*u,centre.y-3*u},(ImVec2){centre.x+2.5f*u,centre.y+3*u},color,1.8f*u);return;}
 // Two arcs; while it sounds they pulse outwards one after the other.
 for(int k=0;k<2;k++){float t=(float)igGetTime()*6-k*1.2f,glow=sounding?.45f+.55f*fmaxf(0,sinf(t)):.55f;
  ImU32 arc=(color&0x00ffffff)|((ImU32)(255*glow)<<24);ImDrawList_PathArcTo(draw,(ImVec2){centre.x+.5f*u,centre.y},(3.5f+k*3.2f)*u,-0.9f,0.9f,12);ImDrawList_PathStroke(draw,arc,0,1.6f*u);}
}
// The [Streamer Radar] button above the minimap while a radar runs: opens the window (switch streamer, adjust, stop).
// Its right end, past a thin line, is a speaker in the same button: a click there mutes or unmutes their stream.
// Uses the rendered minimap's rectangle, converted from framebuffer into ImGui coordinates.
static void streamer_radar_minimap_button(tenv* env){
 if(!radar_allowed(social_service_get(&service)))return;
 if(!env||!env->ctx||!env->usr||!env->usr->r||env->usr->gdata.curr_screen!=PLAYING||env->usr->gdata.conn!=CONNECTED)return;
 // The inactive shortcut is compact and translucent, and remains available without a minimap.
 if(!streamer_radar_running()||env->usr->r->global.minimap_circ[2]<=0){
  ImGuiViewport* vp=igGetMainViewport();ImVec2 label;igCalcTextSize(&label,LocalizeText("TEXT_STREAMER_RADAR"),NULL,false,-1);
  bool fresh=!ui_settings_seen("STREAMER_RADAR_SHORTCUT");float bubble=fresh?ui_settings_new_bubble_width()+8:0;
  float width=fminf(vp->Size.x-16,igGetFrameHeight()+12+label.x+16+bubble+16),height=fmaxf(igGetStyle()->WindowMinSize.y,igGetFrameHeight()+22);
  const float* m=env->usr->r->global.minimap_circ;float x=vp->Pos.x+vp->Size.x-width-8,y=vp->Pos.y+vp->Size.y-height-8;
  if(m[2]>0&&env->ctx->size[0]>0&&env->ctx->size[1]>0&&env->usr->r->global.minimap_opacity>0){float sx=vp->Size.x/env->ctx->size[0],sy=vp->Size.y/env->ctx->size[1];x=vp->Pos.x+(m[0]+m[2]*.5f)*sx-width*.5f;y=vp->Pos.y+m[1]*sy-height-((env->usr->usrs.classic_minimap||user_settings_classic_look(&env->usr->usrs))?igGetFontSize()*2+12:10);}
  x=fmaxf(vp->Pos.x+8,fminf(x,vp->Pos.x+vp->Size.x-width-8));y=fmaxf(vp->Pos.y+8,y);
  igSetNextWindowPos((ImVec2){x,y},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width,height},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){8,8});igPushStyleVar_Float(ImGuiStyleVar_Alpha,igGetStyle()->Alpha*(streamer_radar_running()?1:.8f));
  if(igBegin("##stream_radar_shortcut",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoMove)){
   if(hud_pill_button("##radar_shortcut","\xF0\x9F\x93\xA1",LocalizeText("TEXT_STREAMER_RADAR"),(ImVec4){1,.42f,.62f,1},width-16,bubble)){ui_settings_mark_seen("STREAMER_RADAR_SHORTCUT");radar_open_requested=true;}
   if(fresh){ImVec2 hi,lo;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-4,lo.y,hi.y-lo.y,"STREAMER_RADAR_SHORTCUT");}
   if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_RADAR_SHORTCUT_HINT"));
  }igEnd();igPopStyleVar(2);return;
 }
 const float* map=env->usr->r->global.minimap_circ;if(map[2]<=0||env->ctx->size[0]<=0||env->ctx->size[1]<=0)return;
 ImGuiViewport* vp=igGetMainViewport();float sx=vp->Size.x/env->ctx->size[0],sy=vp->Size.y/env->ctx->size[1];
 const float speaker=igGetFrameHeight()+10;
 ImVec2 label;igCalcTextSize(&label,LocalizeText("TEXT_STREAMER_RADAR"),NULL,false,-1);bool fresh=!ui_settings_seen("STREAMER_RADAR_SHORTCUT");{ImVec2 extra;igCalcTextSize(&extra,LocalizeText("TEXT_RADAR_ELSEWHERE"),NULL,false,-1);label.x+=extra.x+24;}
 float width=fmaxf(label.x+56+speaker+(fresh?ui_settings_new_bubble_width()+12:0),map[2]*sx),height=igGetFrameHeight()+16+(ui_settings_seen("STREAMER_RADAR_SOUND")?0:igGetFrameHeight());
 float x=vp->Pos.x+(map[0]+map[2]*.5f)*sx-width*.5f;
 float gap=(env->usr->usrs.classic_minimap||user_settings_classic_look(&env->usr->usrs))?igGetFontSize()*2+12:10;
 float y=vp->Pos.y+map[1]*sy-height-gap;
 x=fmaxf(vp->Pos.x+8,fminf(x,vp->Pos.x+vp->Size.x-width-8));y=fmaxf(vp->Pos.y+8,y);
 igSetNextWindowPos((ImVec2){x,y},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width,height},ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){8,8});
 if(igBegin("##stream_radar_shortcut",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoMove)){
  // Room above the button for the speaker's New bubble while it is new.
  if(!ui_settings_seen("STREAMER_RADAR_SOUND"))igDummy((ImVec2){1,igGetFrameHeight()-igGetStyle()->ItemSpacing.y});
  // Why there may be no marker, on the button itself: they are on another server.
  const char* theirs=NULL;bool elsewhere=radar_same_server(env,social_service_get(&service),&theirs)==0;
  char caption[200];snprintf(caption,sizeof(caption),"    %s%s%s%s###radar_shortcut",LocalizeText("TEXT_STREAMER_RADAR"),elsewhere?" · ":"",elsewhere?LocalizeText("TEXT_RADAR_ELSEWHERE"):"",fresh?"        ":"");
  // The caption centred in the part left of the speaker.
  igPushStyleVar_Vec2(ImGuiStyleVar_ButtonTextAlign,(ImVec2){.5f*(width-16-speaker)/fmaxf(1,width-16),.5f});
  // The same dark glass and pink rim as the idle shortcut (hud_pill_button).
  igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,igGetFrameHeight()*.5f);igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize,1.2f);
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.06f,.07f,.1f,.78f});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.1f,.08f,.12f,.9f});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.2f,.1f,.15f,.95f});igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){1,.42f,.62f,.6f});
  bool clicked=igButton(caption,(ImVec2){-1,0});igPopStyleColor(4);igPopStyleVar(3);
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);const streamer_radar_result* r=streamer_radar_get();ImDrawList* draw=igGetWindowDrawList();
  ImVec2 mouse=igGetIO_Nil()->MousePos;bool on_speaker=mouse.x>=hi.x-speaker&&mouse.x<=hi.x&&mouse.y>=lo.y&&mouse.y<=hi.y;
  if(clicked){if(on_speaker){streamer_radar_set_muted(!streamer_radar_muted());ui_settings_mark_seen("STREAMER_RADAR_SOUND");}else{ui_settings_mark_seen("STREAMER_RADAR_SHORTCUT");radar_open_requested=true;}}
  // Its state as a dot at the start of the button: green tracking, orange searching, red stopped.
  ImDrawList_AddCircleFilled(draw,(ImVec2){lo.x+14,(lo.y+hi.y)*.5f},5,elsewhere?0xff3399ff:igColorConvertFloat4ToU32(radar_state_color(r->state)),16);
  // The speaker end: a thin line before it, a lighter patch under the mouse.
  if(on_speaker&&igIsItemHovered(0))ImDrawList_AddRectFilled(draw,(ImVec2){hi.x-speaker,lo.y},hi,0x22ffffff,(hi.y-lo.y)*.5f,ImDrawFlags_RoundCornersRight);
  ImDrawList_AddLine(draw,(ImVec2){hi.x-speaker,lo.y+4},(ImVec2){hi.x-speaker,hi.y-4},igGetColorU32_Col(ImGuiCol_Border,1),1);
  radar_speaker(draw,(ImVec2){hi.x-speaker*.5f,(lo.y+hi.y)*.5f},hi.y-lo.y-6,streamer_radar_muted(),r->audio==RADAR_AUDIO_SOUND);
  if(fresh)ui_settings_new_bubble_for(hi.x-speaker-ui_settings_new_bubble_width()-8,lo.y,hi.y-lo.y,"STREAMER_RADAR_SHORTCUT");
  if(!ui_settings_seen("STREAMER_RADAR_SOUND"))ui_settings_new_bubble_for(hi.x-speaker*.5f-ui_settings_new_bubble_width()*.5f,lo.y-igGetFrameHeight()-2,igGetFrameHeight(),"STREAMER_RADAR_SOUND");
  if(igIsItemHovered(0)){
   if(on_speaker){const char* hint=LocalizeText(streamer_radar_muted()?"TEXT_RADAR_SOUND_UNMUTE":"TEXT_RADAR_SOUND_MUTE");const char* heard=r->audio==RADAR_AUDIO_SOUND?LocalizeText("TEXT_RADAR_SOUND_TALKING"):r->audio==RADAR_AUDIO_QUIET?LocalizeText("TEXT_RADAR_SOUND_QUIET"):"";
    char tip[256];snprintf(tip,sizeof(tip),"%s%s%s",hint,heard[0]?"\n":"",heard);igSetTooltip("%s",tip);}
   else{char where[240]="",tip[480];if(elsewhere){bool read=false;radar_their_server(social_service_get(&service),&read);char from[160];snprintf(from,sizeof(from),LocalizeText(read?"TEXT_RADAR_SERVER_READ":"TEXT_RADAR_SERVER_PROFILE"),theirs);snprintf(where,sizeof(where),"%s\n%s",from,LocalizeText("TEXT_RADAR_SERVER_OTHER"));}
    snprintf(tip,sizeof(tip),"%s%s%s%s%s\n%s",radar_channel,radar_channel[0]?": ":"",radar_state_text(r),where[0]?"\n":"",where,LocalizeText("TEXT_RADAR_SHORTCUT_HINT"));igSetTooltip("%s",tip);}}
 }igEnd();igPopStyleVar(1);
}

// An arrow on the screen towards the streamer (Streamer Radar's "On-screen arrow"): the direction from this player's
// place on the minimap to theirs, in the shared tracker_arrow's style. It fades out as they come near, where the
// minimap is too coarse to point at them; like the marker, not shown when they are known to be on another server.
static void streamer_radar_screen_arrow(tenv* env){
 const streamer_radar_result* r=streamer_radar_get();
 if(!streamer_radar_running()||!r->found||!env||!env->usr||!env->usr->usrs.radar_arrow||env->usr->gdata.curr_screen!=PLAYING||env->usr->gdata.conn!=CONNECTED||env->usr->gdata.data.flux_grd<=0)return;
 const social_snapshot* d=social_service_get(&service);if(!radar_same_server(env,d,NULL))return;
 const game_data* g=&env->usr->gdata;float mx=(g->data.view_xx-g->data.grd)/g->data.flux_grd,my=(g->data.view_yy-g->data.grd)/g->data.flux_grd;
 float dx=r->x-mx,dy=r->y-my,distance=sqrtf(dx*dx+dy*dy)*g->data.flux_grd;
 // Glides to each new direction (readings come four times a second, and jump by a minimap pixel): its angle and
 // fade follow the reading's at a rate, turning the short way round.
 static float shown_angle,shown_alpha;static double shown_at;double now=igGetTime();float step=(float)fmin(.25,now-shown_at);bool fresh=now-shown_at>1;shown_at=now;
 float want=atan2f(dy,dx),want_alpha=fminf(1,fmaxf(0,(distance-500)/700)),blend=fresh?1:1-expf(-step*6);
 float turn=want-shown_angle;while(turn>(float)M_PI)turn-=2*(float)M_PI;while(turn<-(float)M_PI)turn+=2*(float)M_PI;
 shown_angle+=turn*blend;shown_alpha+=(want_alpha-shown_alpha)*(fresh?1:1-expf(-step*4));
 if(shown_alpha<=.01f)return;
 char label[96];snprintf(label,sizeof(label),"%s",radar_channel[0]?radar_channel:LocalizeText("TEXT_STREAMER_RADAR"));
 tracker_arrow(igGetForegroundDrawList_ViewportPtr(igGetMainViewport()),igGetMainViewport(),cosf(shown_angle),sinf(shown_angle),0xff8c46ff,label,shown_alpha,env->usr->usrs.radar_arrow_size);
}
// Where the streamer is, on this game's minimap: a pulsing ring with their name. Not drawn when their server is known
// to be another; a "?" after the name when it is not known. Their minimap and this one show the same circle.
static void streamer_radar_minimap_marker(tenv* env){
 const streamer_radar_result* r=streamer_radar_get();
 if(!streamer_radar_running()||!r->found||!env||!env->ctx||!env->usr||!env->usr->r||env->usr->gdata.curr_screen!=PLAYING||env->usr->gdata.conn!=CONNECTED||env->usr->r->global.minimap_opacity<=0||env->usr->gdata.data.flux_grd<=0)return;
 const social_snapshot* d=social_service_get(&service);int same=radar_same_server(env,d,NULL);if(!same)return;
 float size=env->usr->r->global.minimap_circ[2];if(size<=0||env->ctx->size[0]<=0||env->ctx->size[1]<=0)return;
 // Their minimap and this one show the same circle (the playable map, flux_grd), so their -1..1 is this one's; a reading
 // a little outside it (their minimap's rim) is put on the edge.
 const float* map=env->usr->r->global.minimap_circ;
 float nx=r->x,ny=r->y,reach=sqrtf(nx*nx+ny*ny);if(reach>1){nx/=reach;ny/=reach;}
 ImGuiViewport* vp=igGetMainViewport();ImVec2 dot={minimap_project_axis(map[0],size,nx,env->ctx->size[0],vp->Pos.x,vp->Size.x),minimap_project_axis(map[1],map[3],ny,env->ctx->size[1],vp->Pos.y,vp->Size.y)};
 ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(vp);float pulse=.5f+.5f*sinf((float)igGetTime()*5);ImU32 alpha=same==1?255:170;
 ImDrawList_AddCircle(draw,dot,7+pulse*4,(ImU32)((alpha*(1-pulse*.6f)))<<24|0x8c46ff,24,2);
 ImDrawList_AddCircleFilled(draw,dot,4,alpha<<24|0x8c46ff,16);ImDrawList_AddCircle(draw,dot,4,alpha<<24|0xffffff,16,1);
 char name[64];snprintf(name,sizeof(name),"%s%s",radar_channel[0]?radar_channel:LocalizeText("TEXT_STREAMER_RADAR"),same==1?"":" ?");
 float small=igGetFontSize()*.8f;ImVec2 text;ImFont_CalcTextSizeA(&text,igGetFont(),small,FLT_MAX,0,name,NULL,NULL);
 ImVec2 at={dot.x-text.x*.5f,dot.y-14-text.y};ImDrawList_AddRectFilled(draw,(ImVec2){at.x-4,at.y-1},(ImVec2){at.x+text.x+4,at.y+text.y+1},0xa0000000,4,0);
 ImDrawList_AddText_FontPtr(draw,igGetFont(),small,at,alpha<<24|0xffffff,name,NULL,0,NULL);
}

// The party's Streamer Radar (backend party_cards.go, 2026-11-23). The host's client passes where the radar sees the
// streamer (their minimap's -1..1, sent as 0..1) to the party about four times a second, or an empty position while searching;
// every other member draws that dot on their own minimap while they play on the host's server, with the streamer's
// name, and the party box says "Following <streamer>".
static const social_party* party_radar_of(const social_snapshot* d){
 const social_party* p=user_party(d,d->self_id);
 if(!p||!p->radar_channel[0]||!p->radar_at||time(NULL)-p->radar_at>=15)return NULL;return p;
}
static void party_radar_relay(tenv* env){
 static uint64_t last_ms;static bool sharing,had_position;
 const social_snapshot* d=social_service_get(&service);const social_party* party=user_party(d,d->self_id);
 bool host=party&&party->host==d->self_id;const streamer_radar_result* r=streamer_radar_get();
 bool on=host&&streamer_radar_running()&&radar_channel[0]&&env&&env->usr&&env->usr->gdata.conn==CONNECTED;
 if(!on){if(sharing&&host)run((social_command){.action=SOCIAL_PARTY_RADAR,.value=0});sharing=false;return;}
 uint64_t now=mg_millis();if(sharing&&had_position==r->found&&now-last_ms<(r->found?250:5000))return;
 last_ms=now;sharing=true;had_position=r->found;
 char who[96],where[48]="";snprintf(who,sizeof(who),"%s:%s",radar_platform[0]?radar_platform:"twitch",radar_channel);
 if(r->found){float x=fminf(1,fmaxf(0,(r->x+1)*.5f)),y=fminf(1,fmaxf(0,(r->y+1)*.5f));snprintf(where,sizeof(where),"%.4f,%.4f",x,y);}
 run((social_command){.action=SOCIAL_PARTY_RADAR,.value=1,.text=who,.code=where});
}
static void party_radar_marker(tenv* env){
 if(!env||!env->ctx||!env->usr||!env->usr->r||env->usr->gdata.curr_screen!=PLAYING||env->usr->gdata.conn!=CONNECTED||env->usr->r->global.minimap_opacity<=0||env->usr->gdata.data.flux_grd<=0)return;
 const social_snapshot* d=social_service_get(&service);const social_party* p=party_radar_of(d);if(!p||p->host==d->self_id)return;
 if(strcmp(p->server,env->usr->usrs.ipv4))return;
 float size=env->usr->r->global.minimap_circ[2];if(size<=0||env->ctx->size[0]<=0||env->ctx->size[1]<=0)return;
 const float* map=env->usr->r->global.minimap_circ;
 float nx=(float)p->radar_x*2-1,ny=(float)p->radar_y*2-1,reach=sqrtf(nx*nx+ny*ny);if(reach>1){nx/=reach;ny/=reach;}
 ImGuiViewport* vp=igGetMainViewport();ImVec2 dot={minimap_project_axis(map[0],size,nx,env->ctx->size[0],vp->Pos.x,vp->Size.x),minimap_project_axis(map[1],map[3],ny,env->ctx->size[1],vp->Pos.y,vp->Size.y)};
 ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(vp);float pulse=.5f+.5f*sinf((float)igGetTime()*5);
 ImDrawList_AddCircle(draw,dot,7+pulse*4,(ImU32)(255*(1-pulse*.6f))<<24|0x8c46ff,24,2);
 ImDrawList_AddCircleFilled(draw,dot,4,0xff8c46ff,16);ImDrawList_AddCircle(draw,dot,4,0xffffffff,16,1);
 float small=igGetFontSize()*.8f;ImVec2 text;ImFont_CalcTextSizeA(&text,igGetFont(),small,FLT_MAX,0,p->radar_channel,NULL,NULL);
 ImVec2 at={dot.x-text.x*.5f,dot.y-14-text.y};ImDrawList_AddRectFilled(draw,(ImVec2){at.x-4,at.y-1},(ImVec2){at.x+text.x+4,at.y+text.y+1},0xa0000000,4,0);
 ImDrawList_AddText_FontPtr(draw,igGetFont(),small,at,0xffffffff,p->radar_channel,NULL,0,NULL);
}
// A streamer's page, from where the radar follows them.
static void party_radar_open(const char* platform,const char* channel){
 if(!channel||!channel[0])return;char url[200];
 if(platform&&!strcmp(platform,"youtube"))snprintf(url,sizeof(url),!strncmp(channel,"UC",2)&&strlen(channel)==24?"https://www.youtube.com/channel/%s/live":"https://www.youtube.com/@%s/live",channel);
 else snprintf(url,sizeof(url),"https://www.twitch.tv/%s",channel);
 open_stream_url(url);
}
