/*
 * File:   app/src/ui/gif_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-01]
 *
 * Notes:
 *  - GIF and picture loading; 2K still profile banners keep their size up to 1920 x 480 (picture atlas limit)
 */
// GIFs in chat. A GIF message is the text <gif>URL</gif>: the server keeps no picture, every client loads it
// from GIPHY's picture hosts itself. Here: loading and showing them, the picker (search and favorites).
#define GIF_SLOTS 96
#define GIF_FRAMES 16   // kept of one GIF; longer ones are thinned out
#define GIF_W 192       // a GIF is kept no bigger than this
#define GIF_H 128
#define GIF_LOADS 3     // at once
#define GIF_RESULTS 96
#define GIF_FAVORITES 100
#define GIF_FAVORITES_FILE "app/res/config/gif_favorites.cfg"
// state: 0 free, 1 waiting for a turn, 2 loading, 3 ready, 4 failed. Only the loader writes a loading one.
typedef struct gif_picture{char url[SOCIAL_TEXT];volatile long state;int w,h,frames,total,ends[GIF_FRAMES];uint32_t* pixels;double used;
  // A profile picture: the middle square of the GIF, at the size avatars have. A profile banner: the picture
  // (a PNG, or a GIF when it moves) at the banner's size.
  // A large picture: an enlarged Discord member's picture, up to 512 x 512.
  bool square,banner,large;
  // Sent along to the social server for an uploaded profile picture, "" for GIPHY.
  char token[65];}gif_picture;
static gif_picture gifs[GIF_SLOTS];static volatile long gif_loading;
typedef struct gif_result{char url[SOCIAL_TEXT],preview[SOCIAL_TEXT];}gif_result;
static gif_result gif_results[GIF_RESULTS];static int gif_result_count;static bool gif_more,gif_searched;
static char gif_query[64],gif_asked[64],gif_status[160];
static char gif_favorites[GIF_FAVORITES][SOCIAL_TEXT];static int gif_favorite_count;static bool gif_favorites_loaded;

// Only GIPHY's picture hosts, as the server allows them: https://media.giphy.com, media0 to media9, i.giphy.com.
static bool gif_address_allowed(const char* url){
  size_t length=strlen(url);if(length<24||length>=SOCIAL_TEXT-12||strncmp(url,"https://",8)||strcmp(url+length-4,".gif")||strstr(url,".."))return false;
  const char* host=url+8;const char* path=strchr(host,'/');if(!path)return false;
  size_t host_length=(size_t)(path-host);char name[24];if(host_length>=sizeof(name))return false;memcpy(name,host,host_length);name[host_length]=0;
  bool known=!strcmp(name,"i.giphy.com")||!strcmp(name,"media.giphy.com")||(host_length==16&&!strncmp(name,"media",5)&&isdigit((unsigned char)name[5])&&!strcmp(name+6,".giphy.com"));
  if(!known)return false;
  for(const char* c=path;*c;c++)if(!isalnum((unsigned char)*c)&&!strchr("_-./=",*c))return false;
  return true;
}
// A VIP member's uploaded profile picture, which the social server keeps: /v1/avatar-gif?user=<id>&v=<hash>.
// Profile banners too: /v1/profile-banner?user=<id>&v=<hash> (a PNG) and /v1/profile-banner-gif (its animation).
static bool gif_own_address(const char* url){
  static const char* const paths[4]={"/v1/avatar-gif?user=","/v1/profile-banner?user=","/v1/profile-banner-gif?user=","/v1/tag-gif?tag="};
  const char* c=NULL;
  for(int k=0;k<4&&!c;k++){char base[512];if(!social_remote_address(&service,paths[k],base,sizeof(base)))return false;size_t n=strlen(base);if(!strncmp(url,base,n))c=url+n;}
  if(!c)return false;if(!isdigit((unsigned char)*c))return false;while(isdigit((unsigned char)*c))c++;
  if(strncmp(c,"&v=",3))return false;c+=3;size_t hash=strspn(c,"0123456789abcdef");return hash>0&&hash<=32&&!c[hash];
}
// Discord invite cards use public CDN pictures; never attach the social token.
static bool discord_avatar_address(const char* url) {
  const char* base="https://cdn.discordapp.com/";
  if(strncmp(url,base,strlen(base)))return false;
  const char* path=url+strlen(base);
  if(strncmp(path,"avatars/",8)&&strncmp(path,"embed/avatars/",14))return false;
  if(strstr(path,"..")||!strstr(path,".png"))return false;
  for(const char* p=path;*p;p++)if(!isalnum((unsigned char)*p)&&!strchr("/_-.?=",*p))return false;
  return true;
}
// Where a profile's animated picture is loaded from: an uploaded one ("upload:" and its hash) from the
// social server, an older one from GIPHY.
static const char* gif_avatar_address(const social_profile* p,char* out,size_t size){
  if(strncmp(p->avatar_gif,"upload:",7))return p->avatar_gif;
  char path[96];snprintf(path,sizeof(path),"/v1/avatar-gif?user=%u&v=%.32s",p->id,p->avatar_gif+7);
  if(!social_remote_address(&service,path,out,size))out[0]=0;
  return out;
}
// The address a GIF message carries, or false when the text is not one.
static bool gif_message_address(const char* text,char* url,size_t size){
  size_t length=strlen(text);if(length<12||strncmp(text,"<gif>",5)||strcmp(text+length-6,"</gif>")||length-11>=size)return false;
  memcpy(url,text+5,length-11);url[length-11]=0;return gif_address_allowed(url);
}

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include "../social/social_https.h"
// Fits the frames into GIF_W x GIF_H and keeps at most GIF_FRAMES of them, each as long as the ones it stands for.
static bool gif_decode(gif_picture* g,const unsigned char* data,int length){
  int w=0,h=0,frames=0,components=0;int* delays=NULL;
  if(!stbi_info_from_memory(data,length,&w,&h,&components)||w<1||h<1||w>1024||h>1024)return false;
  // A still banner is a PNG: one frame.
  bool still=(g->banner||g->square||g->large)&&length>8&&!memcmp(data,"\x89PNG",4);
  unsigned char* all=still?stbi_load_from_memory(data,length,&w,&h,&components,4):stbi_load_gif_from_memory(data,length,&delays,&w,&h,&frames,&components,4);
  if(still)frames=1;
  if(!all||frames<1){stbi_image_free(all);stbi_image_free(delays);return false;}
  float scale=g->large?fminf(1,512.0f/fmaxf(w,h)):fminf(1,fminf((float)GIF_W/w,(float)GIF_H/h));int ow=(int)fmaxf(1,roundf(w*scale)),oh=(int)fmaxf(1,roundf(h*scale));
  // What of each frame is kept: all of it, or for a profile picture its middle square.
  int left=0,top=0,across=w,down=h;
  if(g->square){int side=w<h?w:h;left=(w-side)/2;top=(h-side)/2;across=down=side;ow=oh=64;}
  // A 2K still banner (SVIP, backend banners.go) keeps its size up to 1920 x 480, the atlas' limit.
  if(g->banner){ow=SOCIAL_BANNER_W;oh=SOCIAL_BANNER_H;if(still&&w>SOCIAL_BANNER_W&&w>=h*3){ow=w>1920?1920:w;oh=ow/4;}}
  int step=(frames+GIF_FRAMES-1)/GIF_FRAMES,kept=(frames+step-1)/step;
  uint32_t* pixels=malloc((size_t)kept*ow*oh*4);if(!pixels){stbi_image_free(all);stbi_image_free(delays);return false;}
  int total=0;
  for(int k=0;k<kept;k++){
    const unsigned char* source=all+(size_t)k*step*w*h*4;uint32_t* out=pixels+(size_t)k*ow*oh;
    for(int y=0;y<oh;y++){int y0=top+y*down/oh,y1=top+(y+1)*down/oh;if(y1<=y0)y1=y0+1;if(y1>h)y1=h;
      for(int x=0;x<ow;x++){int x0=left+x*across/ow,x1=left+(x+1)*across/ow;if(x1<=x0)x1=x0+1;if(x1>w)x1=w;
        unsigned r=0,gr=0,b=0,a=0;
        for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){const unsigned char* p=source+((size_t)j*w+i)*4;r+=p[0]*p[3];gr+=p[1]*p[3];b+=p[2]*p[3];a+=p[3];}
        unsigned count=(unsigned)((y1-y0)*(x1-x0));
        out[y*ow+x]=a?(r/a)|(gr/a)<<8|(b/a)<<16|(a/count)<<24:0;}}
    for(int f=k*step;f<(k+1)*step&&f<frames;f++)total+=delays&&delays[f]>=20?delays[f]:100;
    g->ends[k]=total;
  }
  stbi_image_free(all);stbi_image_free(delays);
  g->pixels=pixels;g->w=ow;g->h=oh;g->frames=kept;g->total=total;return true;
}
static DWORD WINAPI gif_worker(void* arg){
  gif_picture* g=arg;bool ok=false;social_https_job* job=social_https_begin(g->url,g->token,NULL);
  if(job){
    while(!InterlockedCompareExchange(&job->done,0,0))Sleep(15);
    if(job->status==200&&job->response&&job->length>16)ok=gif_decode(g,(const unsigned char*)job->response,(int)job->length);
    social_https_release(job);
  }
  InterlockedExchange(&g->state,ok?3:4);InterlockedDecrement(&gif_loading);return 0;
}
static void gif_start(gif_picture* g){
  InterlockedExchange(&g->state,2);InterlockedIncrement(&gif_loading);
  HANDLE thread=CreateThread(NULL,0,gif_worker,g,0,NULL);
  if(thread)CloseHandle(thread);else{InterlockedExchange(&g->state,4);InterlockedDecrement(&gif_loading);}
}
#else
static void gif_start(gif_picture* g){g->state=4;}
#endif
static void gif_drop(gif_picture* g){free(g->pixels);memset(g,0,sizeof(*g));}
// The picture of an address, loading it when it is new. NULL when there is no room for one more right now.
static void gif_pump(void);
static gif_picture* gif_get_kind_large(const char* url,bool square,bool banner,bool large){
  static int pumped;if(pumped!=igGetFrameCount()){pumped=igGetFrameCount();gif_pump();}
  double now=igGetTime();gif_picture* place=NULL;
  for(int i=0;i<GIF_SLOTS;i++){
    gif_picture* g=&gifs[i];
    if(g->state&&g->square==square&&g->banner==banner&&g->large==large&&!strcmp(g->url,url)){g->used=now;return g;}
    // A place for a new one: a free one, else the one longest unseen (never one still loading or just shown).
    if(!g->state){if(!place||place->state)place=g;}
    else if(g->state>=3&&now-g->used>3&&(!place||(place->state&&g->used<place->used)))place=g;
  }
  bool own=(square||banner)&&gif_own_address(url);
  if(!place||(!own&&!gif_address_allowed(url)&&!((square||large)&&discord_avatar_address(url))))return NULL;
  gif_drop(place);snprintf(place->url,sizeof(place->url),"%s",url);place->used=now;place->square=square;place->banner=banner;place->large=large;place->state=1;
  if(own)snprintf(place->token,sizeof(place->token),"%s",service.session.token);
  return place;
}
static gif_picture* gif_get_kind(const char* url,bool square,bool banner){return gif_get_kind_large(url,square,banner,false);}
static gif_picture* gif_get_as(const char* url,bool square){return gif_get_kind(url,square,false);}
static gif_picture* gif_get(const char* url){return gif_get_as(url,false);}
// A VIP member's profile banner across min..max: its animation when it has one and that is loaded, else the
// still banner. False while neither is there yet.
static bool profile_banner_draw(const social_profile* p,ImVec2 min,ImVec2 max){
  if(!igIsRectVisible_Vec2(min,max))return false;
  for(int moving=1;moving>=0;moving--){
    const char* name=moving?p->banner_gif:p->banner;if(strncmp(name,"upload:",7))continue;
    char path[96],url[SOCIAL_TEXT];snprintf(path,sizeof(path),"/v1/profile-banner%s?user=%u&v=%.16s",moving?"-gif":"",p->id,name+7);
    if(!social_remote_address(&service,path,url,sizeof(url)))continue;
    gif_picture* g=gif_get_kind(url,false,true);if(!g||g->state!=3)continue;
    int frame=0;if(g->frames>1&&g->total>0){int at=(int)fmod(igGetTime()*1000,g->total);while(frame<g->frames-1&&g->ends[frame]<=at)frame++;}
    size_t area=(size_t)g->w*g->h;ImDrawList* draw=igGetWindowDrawList();
    if(picture_atlas_draw(draw,g->pixels+frame*area,g->w,g->h,min,max,0)||picture_atlas_draw(draw,g->pixels,g->w,g->h,min,max,0))return true;
  }
  return false;
}
// A VIP member's animated profile picture, as a circle around center. False while it is not there (not
// loaded yet, failed, or out of sight): the caller then draws the still picture.
static bool gif_avatar_draw(const char* url,ImVec2 center,float radius){
  ImVec2 min={center.x-radius,center.y-radius},max={center.x+radius,center.y+radius};
  if(!igIsRectVisible_Vec2(min,max))return false;
  gif_picture* g=gif_get_as(url,true);if(!g||g->state!=3)return false;
  int frame=0;if(g->frames>1&&g->total>0){int at=(int)fmod(igGetTime()*1000,g->total);while(frame<g->frames-1&&g->ends[frame]<=at)frame++;}
  ImDrawList* draw=igGetWindowDrawList();size_t area=(size_t)g->w*g->h;
  if(picture_atlas_draw(draw,g->pixels+frame*area,g->w,g->h,min,max,radius))return true;
  // A frame new to the GPU is there from the next frame on: until then the one before it, or the first.
  int before=(frame+g->frames-1)%g->frames;
  return picture_atlas_draw(draw,g->pixels+before*area,g->w,g->h,min,max,radius)||picture_atlas_draw(draw,g->pixels,g->w,g->h,min,max,radius);
}
// Once a frame: gives waiting GIFs their turn and lets go of the ones nobody looked at for a minute.
static void gif_pump(void){
  double now=igGetTime();
  for(int i=0;i<GIF_SLOTS;i++){
    gif_picture* g=&gifs[i];
    if(g->state==1&&gif_loading<GIF_LOADS)gif_start(g);
    else if(g->state>=3&&now-g->used>60)gif_drop(g);
  }
}
// Draws the GIF fitted into min..max (moving when animated, else its first frame). False while it is not there yet.
static bool gif_draw(gif_picture* g,ImVec2 min,ImVec2 max,bool animated){
  if(!g||g->state!=3)return false;
  float scale=fminf((max.x-min.x)/g->w,(max.y-min.y)/g->h),w=g->w*scale,h=g->h*scale;
  ImVec2 a={roundf((min.x+max.x-w)*.5f),roundf((min.y+max.y-h)*.5f)},b={a.x+w,a.y+h};
  int frame=0;
  if(animated&&g->frames>1&&g->total>0){int at=(int)fmod(igGetTime()*1000,g->total);while(frame<g->frames-1&&g->ends[frame]<=at)frame++;}
  ImDrawList* draw=igGetWindowDrawList();size_t area=(size_t)g->w*g->h;
  // A frame new to the GPU is there from the next frame on: until then the one before it stays.
  if(picture_atlas_draw(draw,g->pixels+frame*area,g->w,g->h,a,b,4))return true;
  int before=(frame+g->frames-1)%g->frames;
  if(before!=frame)picture_atlas_draw(draw,g->pixels+before*area,g->w,g->h,a,b,4);
  return true;
}

static void gif_favorites_load(void){
  if(gif_favorites_loaded)return;gif_favorites_loaded=true;
  FILE* f=fopen(GIF_FAVORITES_FILE,"r");if(!f)return;
  char line[SOCIAL_TEXT+8];
  while(gif_favorite_count<GIF_FAVORITES&&fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n")]=0;if(gif_address_allowed(line))snprintf(gif_favorites[gif_favorite_count++],SOCIAL_TEXT,"%s",line);}
  fclose(f);
}
static int gif_favorite_index(const char* url){gif_favorites_load();for(int i=0;i<gif_favorite_count;i++)if(!strcmp(gif_favorites[i],url))return i;return -1;}
static void gif_favorite_toggle(const char* url){
  int at=gif_favorite_index(url);
  if(at>=0){memmove(gif_favorites[at],gif_favorites[at+1],(size_t)(gif_favorite_count-at-1)*SOCIAL_TEXT);gif_favorite_count--;}
  else if(gif_favorite_count<GIF_FAVORITES&&gif_address_allowed(url)){memmove(gif_favorites[1],gif_favorites[0],(size_t)gif_favorite_count*SOCIAL_TEXT);snprintf(gif_favorites[0],SOCIAL_TEXT,"%s",url);gif_favorite_count++;}
  else return;
  FILE* f=fopen(GIF_FAVORITES_FILE,"w");if(!f)return;
  for(int i=0;i<gif_favorite_count;i++)fprintf(f,"%s\n",gif_favorites[i]);
  fclose(f);
}
static void gif_star(ImDrawList* draw,ImVec2 middle,float radius,ImU32 color){
  ImVec2 points[10];for(int i=0;i<10;i++){float angle=-1.5708f+i*.62832f,r=i&1?radius*.45f:radius;points[i]=(ImVec2){middle.x+cosf(angle)*r,middle.y+sinf(angle)*r};}
  for(int i=0;i<10;i++)ImDrawList_AddTriangleFilled(draw,middle,points[i],points[(i+1)%10],color);
}
// One GIF as a button of the given size, with the favorite star in its corner while the mouse is on it.
// Returns 1 when the GIF itself was clicked, 2 when the star was.
static int gif_cell(const char* shown,const char* favorite,ImVec2 size,bool animate_always){
  ImVec2 min;igGetCursorScreenPos(&min);ImVec2 max={min.x+size.x,min.y+size.y};
  bool clicked=igInvisibleButton("##gif",size,0),hovered=igIsItemHovered(0),visible=igIsItemVisible();
  ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,min,max,0xff2a2622,4,0);
  gif_picture* g=visible?gif_get(shown):NULL;
  if(visible&&!gif_draw(g,min,max,animate_always||hovered)){
    const char* label=LocalizeText(g&&g->state==4?"TEXT_GIF_FAILED":"TEXT_GIF_LOADING");ImVec2 text;igCalcTextSize(&text,label,NULL,false,size.x-8);
    ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize(),(ImVec2){min.x+(size.x-text.x)*.5f,min.y+(size.y-text.y)*.5f},0xff9a948c,label,NULL,size.x-8,NULL);
  }
  if(!hovered)return 0;
  ImDrawList_AddRect(draw,min,max,0xffffffff,4,0,1);
  bool is_favorite=gif_favorite_index(favorite)>=0;ImVec2 star={max.x-15,min.y+15},mouse=igGetIO_Nil()->MousePos;
  bool on_star=fabsf(mouse.x-star.x)<=13&&fabsf(mouse.y-star.y)<=13;
  ImDrawList_AddCircleFilled(draw,star,12,0xc0000000,0);gif_star(draw,star,8.5f,is_favorite?0xff30c8ff:on_star?0xffffffff:0xffb0b0b0);
  if(on_star)igSetTooltip("%s",LocalizeText(is_favorite?"TEXT_GIF_FAVORITE_REMOVE":"TEXT_GIF_FAVORITE_ADD"));
  return clicked?on_star?2:1:0;
}
// A GIF message in a chat.
static void gif_message(const char* url){
  gif_picture* g=gif_get(url);ImVec2 size={160,90};if(g&&g->state==3)size=(ImVec2){(float)g->w,(float)g->h};
  if(gif_cell(url,url,size,true)==2)gif_favorite_toggle(url);
}

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* gif_search_job;static int gif_search_offset;
static void gif_search(const char* words,int offset){
  char address[512],path[256],encoded[200];
  mg_url_encode(words,strlen(words),encoded,sizeof(encoded));snprintf(path,sizeof(path),"/v1/gifs?q=%s&pos=%d",encoded,offset);
  if(gif_search_job||!social_remote_address(&service,path,address,sizeof(address))){if(!gif_search_job)snprintf(gif_status,sizeof(gif_status),"%s",LocalizeText("TEXT_GIF_SEARCH_UNAVAILABLE"));return;}
  gif_search_job=social_https_begin(address,service.session.token,NULL);
  if(!gif_search_job){snprintf(gif_status,sizeof(gif_status),"%s",LocalizeText("TEXT_GIF_SEARCH_UNAVAILABLE"));return;}
  gif_search_offset=offset;snprintf(gif_asked,sizeof(gif_asked),"%s",words);gif_status[0]=0;gif_searched=true;
  if(!offset)gif_result_count=0;
}
static void gif_search_collect(void){
  social_https_job* job=gif_search_job;if(!job||!InterlockedCompareExchange(&job->done,0,0))return;
  gif_search_job=NULL;gif_more=false;struct mg_str body=mg_str_n(job->response?job->response:"",job->length);
  if(job->status!=200){
    char* error=job->status?mg_json_get_str(body,"$.error"):NULL;
    snprintf(gif_status,sizeof(gif_status),"%s",error?LocalizeLegacyText(error):LocalizeText("TEXT_GIF_SEARCH_UNAVAILABLE"));mg_free(error);
  }else{
    int got=0;
    for(;got<64&&gif_result_count<GIF_RESULTS;got++){
      char path[40];snprintf(path,sizeof(path),"$.gifs[%d].url",got);char* url=mg_json_get_str(body,path);if(!url)break;
      snprintf(path,sizeof(path),"$.gifs[%d].preview",got);char* preview=mg_json_get_str(body,path);
      if(gif_address_allowed(url)){gif_result* r=&gif_results[gif_result_count++];snprintf(r->url,sizeof(r->url),"%s",url);snprintf(r->preview,sizeof(r->preview),"%s",preview&&gif_address_allowed(preview)?preview:url);}
      mg_free(url);mg_free(preview);
    }
    gif_more=got>=20&&gif_result_count<GIF_RESULTS;
    if(!gif_result_count)snprintf(gif_status,sizeof(gif_status),"%s",LocalizeText("TEXT_GIF_NO_RESULTS"));
  }
  social_https_release(job);
}
static bool gif_searching(void){return gif_search_job!=NULL;}
#else
static void gif_search(const char* words,int offset){(void)words;(void)offset;snprintf(gif_status,sizeof(gif_status),"%s",LocalizeText("TEXT_GIF_SEARCH_UNAVAILABLE"));gif_searched=true;}
static void gif_search_collect(void){}
static bool gif_searching(void){return false;}
#endif
#define GIF_PICKER_WIDTH 52.0f
// The GIF button of a chat's input and its popup: a search (what is trending until words are typed) and the
// favorites. True when a GIF was picked: chosen is then its address. tooltip: what the button is for here.
static bool gif_picker_body(char* chosen,size_t size,float room);
static bool gif_picker(char* chosen,size_t size,const char* tooltip){
  if(igButton(LocalizeLabel("TEXT_GIF"),(ImVec2){GIF_PICKER_WIDTH,0}))igOpenPopup_Str("##gif_picker",0);
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(tooltip));
  ImVec2 min,max;igGetItemRectMin(&min);igGetItemRectMax(&max);
  igSetNextWindowPos((ImVec2){max.x,min.y-4},ImGuiCond_Appearing,(ImVec2){1,1});
  if(!igBeginPopup("##gif_picker",0))return false;
  keep_popup_on_screen();
  bool picked=gif_picker_body(chosen,size,0);
  if(picked)igCloseCurrentPopup();
  igEndPopup();
  return picked;
}
// The GIF picker's content (search and favorites), in a popup or the chat picker's GIF tab; room: the height it may
// take (0: its own). True when a GIF was picked: chosen is then its address.
static bool gif_picker_body(char* chosen,size_t size,float room){
  gif_search_collect();
  if(!gif_searched&&!gif_searching())gif_search("",0);
  bool picked=false;const int columns=3;const ImVec2 cell={124,84};float width=columns*(cell.x+6)+igGetStyle()->ScrollbarSize,height=3*(cell.y+6)+20;
  if(room>0)height=fmaxf(cell.y+20,room-2*igGetFrameHeightWithSpacing()-igGetTextLineHeightWithSpacing()-12);
  if(igBeginTabBar("gif_tabs",0)){
    if(igBeginTabItem(LocalizeLabel("TEXT_GIF_TAB_SEARCH"),NULL,0)){
      igSetNextItemWidth(width-90);if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
      bool go=igInputTextWithHint("##gif_query",LocalizeText("TEXT_GIF_SEARCH_HINT"),gif_query,sizeof(gif_query),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
      igSameLine(0,6);igBeginDisabled(gif_searching());go|=igButton(LocalizeLabel("TEXT_GIF_SEARCH"),(ImVec2){84,0});igEndDisabled();
      if(go&&!gif_searching())gif_search(gif_query,0);
      ui_social_begin_child("gif_grid",(ImVec2){width,height},0,0);
      igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){6,6});
      for(int i=0;i<gif_result_count;i++){
        igPushID_Int(i);if(i%columns)igSameLine(0,6);
        int hit=gif_cell(gif_results[i].preview,gif_results[i].url,cell,false);
        if(hit==2)gif_favorite_toggle(gif_results[i].url);else if(hit==1){snprintf(chosen,size,"%s",gif_results[i].url);picked=true;}
        igPopID();
      }
      igPopStyleVar(1);
      if(gif_searching())igTextDisabled("%s",LocalizeText("TEXT_GIF_LOADING"));
      else if(gif_status[0]){igPushTextWrapPos(0);igTextDisabled("%s",gif_status);igPopTextWrapPos();}
      else if(gif_more&&igButton(LocalizeLabel("TEXT_GIF_MORE"),(ImVec2){-1,0}))gif_search(gif_asked,gif_result_count);
      igEndChild();
      igTextDisabled("%s",LocalizeText("TEXT_GIF_POWERED"));
      igEndTabItem();
    }
    if(igBeginTabItem(LocalizeLabel("TEXT_GIF_TAB_FAVORITES"),NULL,0)){
      gif_favorites_load();
      ui_social_begin_child("gif_favorites",(ImVec2){width,height+igGetFrameHeightWithSpacing()},0,0);
      igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){6,6});
      for(int i=0;i<gif_favorite_count;i++){
        igPushID_Int(i);if(i%columns)igSameLine(0,6);
        int hit=gif_cell(gif_favorites[i],gif_favorites[i],cell,false);
        if(hit==1){snprintf(chosen,size,"%s",gif_favorites[i]);picked=true;}
        igPopID();
        // Taken out last: the list this loop walks changes with it.
        if(hit==2){gif_favorite_toggle(gif_favorites[i]);break;}
      }
      igPopStyleVar(1);
      if(!gif_favorite_count){igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_GIF_NO_FAVORITES"));igPopTextWrapPos();}
      igEndChild();
      igTextDisabled("%s",LocalizeText("TEXT_GIF_POWERED"));
      igEndTabItem();
    }
    igEndTabBar();
  }
  return picked;
}

// A permanent VIP member's animated snake tag: /v1/tag-gif?tag=<id>&v=<hash>, 64 x 64, played here frame by frame.
static const uint32_t* tag_shown_pixels(const social_snake_tag* tag){
  if(!tag||!tag->has_picture||tag->deleted)return NULL;
  if(!strncmp(tag->animated,"upload:",7)){
    char path[96],url[SOCIAL_TEXT];snprintf(path,sizeof(path),"/v1/tag-gif?tag=%u&v=%.32s",tag->id,tag->animated+7);
    if(social_remote_address(&service,path,url,sizeof(url))){
      gif_picture* g=gif_get_as(url,true);
      if(g&&g->state==3&&g->w==TAG_SIDE&&g->h==TAG_SIDE){int frame=0;if(g->frames>1&&g->total>0){int at=(int)fmod(igGetTime()*1000,g->total);while(frame<g->frames-1&&g->ends[frame]<=at)frame++;}return g->pixels+(size_t)frame*TAG_PIXELS;}
    }
  }
  return tag->picture;
}
