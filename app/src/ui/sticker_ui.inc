/*
 * File:   app/src/ui/sticker_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-07
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - sticker_draw_on draws on any draw list (sticker reactions over snake heads use the foreground one).
 */
// Stickers (backend stickers.go). A sticker is a picture of up to 512 px a player sends as a chat message of its own
// (the message's text, "Sent a sticker", is what older clients show). Each player has a list: the ones they made and
// the ones they added from a message ("Add to my stickers", when its maker made it Public), up to the snapshot's
// sticker_limit. A VIP member may make animated ones (a GIF of up to 2 MB and 3 seconds). When VIP runs out a list
// over its limit cannot be changed until VIP is back; sending from it goes on.
// Pictures are loaded once from /v1/sticker?h=<hash> and kept in STICKER_CACHE; shown at most STICKER_SIDE px.
#define STICKER_SLOTS 24
#define STICKER_SIDE 128
#define STICKER_FRAMES 16
#define STICKER_LOADS 2
#define STICKER_CACHE "app/res/user/cache/stickers"
// state: 0 free, 1 waiting for a turn, 2 loading, 3 ready, 4 failed. Only the loader writes a loading one.
typedef struct sticker_picture{char hash[17],url[512],token[65];bool animated;volatile long state;double used;int w,h,frames,total,ends[STICKER_FRAMES];uint32_t* pixels;}sticker_picture;
static sticker_picture sticker_pictures[STICKER_SLOTS];static volatile long sticker_loading;

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// Fits each kept frame into STICKER_SIDE (averaging, so edges stay soft), at most STICKER_FRAMES of them.
static bool sticker_decode(sticker_picture* p,const unsigned char* data,int length){
  int w=0,h=0,frames=1,components=0;int* delays=NULL;unsigned char* all;
  bool gif=length>6&&!memcmp(data,"GIF8",4);
  all=gif?stbi_load_gif_from_memory(data,length,&delays,&w,&h,&frames,&components,4):stbi_load_from_memory(data,length,&w,&h,&components,4);
  if(!all||w<1||h<1||w>1024||h>1024||frames<1){stbi_image_free(all);stbi_image_free(delays);return false;}
  float scale=fminf(1,(float)STICKER_SIDE/(w>h?w:h));int ow=(int)fmaxf(1,roundf(w*scale)),oh=(int)fmaxf(1,roundf(h*scale));
  int step=(frames+STICKER_FRAMES-1)/STICKER_FRAMES,kept=(frames+step-1)/step,total=0;
  uint32_t* pixels=malloc((size_t)kept*ow*oh*4);if(!pixels){stbi_image_free(all);stbi_image_free(delays);return false;}
  for(int k=0;k<kept;k++){const unsigned char* source=all+(size_t)k*step*w*h*4;uint32_t* out=pixels+(size_t)k*ow*oh;
    for(int y=0;y<oh;y++){int y0=y*h/oh,y1=(y+1)*h/oh;if(y1<=y0)y1=y0+1;
      for(int x=0;x<ow;x++){int x0=x*w/ow,x1=(x+1)*w/ow;if(x1<=x0)x1=x0+1;unsigned r=0,g=0,b=0,a=0;
        for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){const unsigned char* q=source+((size_t)j*w+i)*4;r+=q[0]*q[3];g+=q[1]*q[3];b+=q[2]*q[3];a+=q[3];}
        unsigned count=(unsigned)((y1-y0)*(x1-x0));out[y*ow+x]=a?(r/a)|(g/a)<<8|(b/a)<<16|(a/count)<<24:0;}}
    for(int f=k*step;f<(k+1)*step&&f<frames;f++)total+=delays&&delays[f]>=20?delays[f]:100;
    p->ends[k]=total;}
  stbi_image_free(all);stbi_image_free(delays);
  p->pixels=pixels;p->w=ow;p->h=oh;p->frames=kept;p->total=total;return true;
}
static DWORD WINAPI sticker_worker(void* arg){
  sticker_picture* p=arg;bool ok=false;char path[96];snprintf(path,sizeof(path),STICKER_CACHE "/%s%s",p->hash,p->animated?".gif":".png");
  FILE* f=fopen(path,"rb");
  if(f){fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);if(size>8&&size<=(3<<20)){unsigned char* data=malloc((size_t)size);if(data){if(fread(data,1,(size_t)size,f)==(size_t)size)ok=sticker_decode(p,data,(int)size);free(data);}}fclose(f);}
  if(!ok){social_https_job* job=social_https_begin(p->url,p->token,NULL);
    if(job){while(!InterlockedCompareExchange(&job->done,0,0))Sleep(15);
      if(job->status==200&&job->response&&job->length>8&&job->length<=(3u<<20)&&sticker_decode(p,(const unsigned char*)job->response,(int)job->length)){
        ok=true;CreateDirectoryA("app/res/user",NULL);CreateDirectoryA("app/res/user/cache",NULL);CreateDirectoryA(STICKER_CACHE,NULL);
        char temp[104];snprintf(temp,sizeof(temp),"%s.part",path);FILE* out=fopen(temp,"wb");
        if(out){bool written=fwrite(job->response,1,job->length,out)==job->length;fclose(out);if(!written||!MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING))DeleteFileA(temp);}}
      social_https_release(job);}}
  InterlockedExchange(&p->state,ok?3:4);InterlockedDecrement(&sticker_loading);return 0;
}
static void sticker_start(sticker_picture* p){
  InterlockedExchange(&p->state,2);InterlockedIncrement(&sticker_loading);
  HANDLE thread=CreateThread(NULL,0,sticker_worker,p,0,NULL);
  if(thread)CloseHandle(thread);else{InterlockedExchange(&p->state,4);InterlockedDecrement(&sticker_loading);}
}
#else
static void sticker_start(sticker_picture* p){p->state=4;}
#endif
static void sticker_drop(sticker_picture* p){free(p->pixels);memset(p,0,sizeof(*p));}
// The picture of a sticker, loading it when it is new; NULL when there is no room right now.
static sticker_picture* sticker_get(const social_sticker* st){
  static int pumped;double now=igGetTime();
  if(pumped!=igGetFrameCount()){pumped=igGetFrameCount();
    for(int i=0;i<STICKER_SLOTS;i++){sticker_picture* p=&sticker_pictures[i];
      if(p->state==1&&sticker_loading<STICKER_LOADS)sticker_start(p);
      else if(p->state>=3&&now-p->used>90)sticker_drop(p);}}
  if(strlen(st->hash)!=16)return NULL;
  sticker_picture* place=NULL;
  for(int i=0;i<STICKER_SLOTS;i++){sticker_picture* p=&sticker_pictures[i];
    if(p->state&&!strcmp(p->hash,st->hash)){p->used=now;return p;}
    if(!p->state){if(!place||place->state)place=p;}
    else if(p->state>=3&&now-p->used>3&&(!place||(place->state&&p->used<place->used)))place=p;}
  if(!place)return NULL;
  char path[64];snprintf(path,sizeof(path),"/v1/sticker?h=%s",st->hash);
  sticker_drop(place);if(!social_remote_address(&service,path,place->url,sizeof(place->url)))return NULL;
  snprintf(place->hash,sizeof(place->hash),"%s",st->hash);snprintf(place->token,sizeof(place->token),"%s",service.session.token);place->animated=st->animated;place->used=now;place->state=1;
  return place;
}
// Draws a sticker fitted into a square of side at at (moving when animated). False while it is not there yet.
static bool sticker_draw_on(ImDrawList* draw,const social_sticker* st,ImVec2 at,float side);
static bool sticker_draw(const social_sticker* st,ImVec2 at,float side){
  ImVec2 max={at.x+side,at.y+side};if(!igIsRectVisible_Vec2(at,max))return true;
  return sticker_draw_on(igGetWindowDrawList(),st,at,side);
}
// The same on any draw list (reactions over snake heads use the foreground one).
static bool sticker_draw_on(ImDrawList* draw,const social_sticker* st,ImVec2 at,float side){
  sticker_picture* p=sticker_get(st);if(!p||p->state!=3)return false;
  float scale=fminf(side/p->w,side/p->h),w=p->w*scale,h=p->h*scale;ImVec2 a={roundf(at.x+(side-w)*.5f),roundf(at.y+(side-h)*.5f)},b={a.x+w,a.y+h};
  int frame=0;if(p->frames>1&&p->total>0){int t=(int)fmod(igGetTime()*1000,p->total);while(frame<p->frames-1&&p->ends[frame]<=t)frame++;}
  size_t area=(size_t)p->w*p->h;
  if(picture_atlas_draw(draw,p->pixels+frame*area,p->w,p->h,a,b,0))return true;
  int before=(frame+p->frames-1)%p->frames;picture_atlas_draw(draw,p->pixels+before*area,p->w,p->h,a,b,0);return true;
}
// The stickers a comment section's answer holds (ui_social_comment_extras), for the ones not in the snapshot.
static social_sticker sticker_extra[48];static int sticker_extra_count,sticker_extra_next;
static void sticker_learn(const social_sticker* x){
  for(int i=0;i<sticker_extra_count;i++)if(sticker_extra[i].id==x->id){sticker_extra[i]=*x;return;}
  if(sticker_extra_count<48){sticker_extra[sticker_extra_count++]=*x;return;}
  sticker_extra[sticker_extra_next]=*x;sticker_extra_next=(sticker_extra_next+1)%48;
}
static const social_sticker* sticker_by_id(const social_snapshot* d,social_id id){
  if(!id)return NULL;
  if(d)for(size_t i=0;i<d->sticker_count;i++)if(d->stickers[i].id==id)return &d->stickers[i];
  for(int i=0;i<sticker_extra_count;i++)if(sticker_extra[i].id==id)return &sticker_extra[i];
  return NULL;
}
static int stickers_mine(const social_snapshot* d){int n=0;for(size_t i=0;i<d->sticker_count;i++)n+=d->stickers[i].mine;return n;}
// Favorites: the star in a sticker's top right corner while the mouse is on it (in a chat and in the picker), filled
// yellow on a favorite. Public stickers only (backend stickers.go); they show in the picker's Favorites tab, which
// carries the CHAT_STICKER_FAVORITES New bubble (added after stickers) until it is opened.
#define STICKER_FAVORITES_KEY "CHAT_STICKER_FAVORITES"
static void sticker_star_glyph(ImDrawList* draw,ImVec2 middle,float radius,ImU32 color){
  ImVec2 points[10];for(int i=0;i<10;i++){float angle=-1.5708f+i*.62832f,r=i&1?radius*.45f:radius;points[i]=(ImVec2){middle.x+cosf(angle)*r,middle.y+sinf(angle)*r};}
  for(int i=0;i<10;i++)ImDrawList_AddTriangleFilled(draw,middle,points[i],points[(i+1)%10],color);
}
// Draws the star of a hovered sticker shown in min..max; true when the mouse is on the star.
// The star's round button sits 2 px from the sticker's top and right edges (radius 11, so its middle is 13 px in).
#define STICKER_STAR_INSET 13.f
static bool sticker_star(const social_sticker* st,ImVec2 min,ImVec2 max){
  ImDrawList* draw=igGetWindowDrawList();ImVec2 star={max.x-STICKER_STAR_INSET,min.y+STICKER_STAR_INSET},mouse=igGetIO_Nil()->MousePos;
  bool on=fabsf(mouse.x-star.x)<=12&&fabsf(mouse.y-star.y)<=12;
  // A five-point star reaches r above its middle but only .81 r below, so it is lowered by .095 r to sit in the
  // button's optical middle.
  ImDrawList_AddCircleFilled(draw,star,11,0xc0000000,0);sticker_star_glyph(draw,(ImVec2){star.x,star.y+8*.095f},8,st->fav?0xff30c8ff:on?0xffffffff:0xffb0b0b0);
  if(on)igSetTooltip("%s",LocalizeText(st->fav?"TEXT_STICKER_FAVORITE_REMOVE":"TEXT_STICKER_FAVORITE_ADD"));
  return on;
}
// The star clicked: off the favorites, or onto them when the sticker is public (else a short error).
static void sticker_favorite_toggle(const social_sticker* st){
  if(st->fav){run((social_command){.action=SOCIAL_STICKER,.item_id=st->id,.value=SOCIAL_STICKER_UNFAVORITE});return;}
  if(!st->is_public){show_toast(LocalizeText("TEXT_STICKER_FAVORITE_NOT_PUBLIC"),true);return;}
  run((social_command){.action=SOCIAL_STICKER,.item_id=st->id,.value=SOCIAL_STICKER_FAVORITE});
}
// A sticker message: the picture (or "Sticker removed"), with the favorite star while the mouse is on it.
// Also a sticker comment's (key: an ID for it).
static void sticker_show(const social_sticker* st,social_id key){
  if(!st||st->removed||!st->hash[0]){igTextDisabled("%s",LocalizeText("TEXT_STICKER_REMOVED"));return;}
  float side=STICKER_SIDE;ImVec2 at;igGetCursorScreenPos(&at);igPushID_Int((int)key);bool clicked=igInvisibleButton("##sticker",(ImVec2){side,side},0);igPopID();
  bool hot=igIsItemHovered(0);
  if(!sticker_draw(st,at,side))ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+side,at.y+side},0x14ffffff,8,0);
  if(hot){bool on_star=sticker_star(st,at,(ImVec2){at.x+side,at.y+side});if(on_star&&clicked)sticker_favorite_toggle(st);else if(!on_star&&st->name[0])igSetTooltip("%s",st->name);}
}
static void sticker_message(const social_snapshot* d,const social_message* m){sticker_show(sticker_by_id(d,m->sticker),m->id);}

// ---- The sticker creator: a picture fitted into 512 px, its background taken off when asked (what touches a corner
// and is close in colour to it, by a tolerance), seen on a checkerboard. A VIP member's GIF can stay animated (sent
// as it is, so without background removal).
#define STICKER_WORK 512
#define STICKER_PREVIEW 256
static struct{bool open,requested,remove,keep_animation,is_gif,make_public;int w,h,tolerance;uint32_t* original;uint32_t* work;uint32_t preview[STICKER_PREVIEW*STICKER_PREVIEW];int pw,ph;char name[33];char* gif_base64;bool dirty;} sticker_make={.remove=true,.tolerance=40,.make_public=true};
static void sticker_make_free(void){free(sticker_make.original);free(sticker_make.work);free(sticker_make.gif_base64);sticker_make.original=sticker_make.work=NULL;sticker_make.gif_base64=NULL;sticker_make.w=sticker_make.h=0;}
// The work picture again from the original, with the background removed when asked; then the preview.
static void sticker_make_render(void){
  if(!sticker_make.original)return;size_t n=(size_t)sticker_make.w*sticker_make.h;memcpy(sticker_make.work,sticker_make.original,n*4);
  if(sticker_make.remove){int w=sticker_make.w,h=sticker_make.h,tol=sticker_make.tolerance;unsigned char* seen=calloc(n,1);unsigned char* queued=calloc(n,1);int* stack=malloc(n*sizeof(int));
    // A pixel goes on the stack at most once per corner (queued), so the stack never holds more than n entries.
    if(seen&&queued&&stack){int corners[4][2]={{0,0},{w-1,0},{0,h-1},{w-1,h-1}};
      for(int c=0;c<4;c++){uint32_t base=sticker_make.work[corners[c][1]*w+corners[c][0]];if(!(base>>24))continue;int r=base&255,g=(base>>8)&255,b=(base>>16)&255;size_t top=0;unsigned char pass=(unsigned char)(c+1);int start=corners[c][1]*w+corners[c][0];if(seen[start]||queued[start]==pass)continue;queued[start]=pass;stack[top++]=start;
        while(top){int k=stack[--top];if(seen[k])continue;uint32_t px=sticker_make.work[k];int dist=abs((int)(px&255)-r)+abs((int)((px>>8)&255)-g)+abs((int)((px>>16)&255)-b);if(dist>tol*3)continue;seen[k]=1;
          unsigned alpha=px>>24;alpha=dist>tol*2?alpha*(unsigned)(dist-tol*2)/(unsigned)tol:0;sticker_make.work[k]=(px&0xffffff)|alpha<<24;
          int x=k%w,y=k/w;int next[4]={x>0?k-1:-1,x<w-1?k+1:-1,y>0?k-w:-1,y<h-1?k+w:-1};
          for(int i=0;i<4;i++){int q=next[i];if(q<0||seen[q]||queued[q]==pass)continue;queued[q]=pass;stack[top++]=q;}}}}
    free(seen);free(queued);free(stack);}
  float scale=fminf(1,(float)STICKER_PREVIEW/(sticker_make.w>sticker_make.h?sticker_make.w:sticker_make.h));sticker_make.pw=(int)fmaxf(1,roundf(sticker_make.w*scale));sticker_make.ph=(int)fmaxf(1,roundf(sticker_make.h*scale));
  for(int y=0;y<sticker_make.ph;y++)for(int x=0;x<sticker_make.pw;x++)sticker_make.preview[y*sticker_make.pw+x]=sticker_make.work[(y*sticker_make.h/sticker_make.ph)*sticker_make.w+x*sticker_make.w/sticker_make.pw];
  sticker_make.dirty=false;
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// A picture chosen from the computer: fitted into 512 px; a GIF's bytes are kept too, for keeping it animated.
static void sticker_make_choose(void){
  wchar_t path[1024]={0},filter[256]={0};LocalizeNativeText("TEXT_IMAGE_FILE_TYPE_GIF",filter,200);size_t index=wcslen(filter)+1;wcscpy(filter+index,L"*.png;*.jpg;*.jpeg;*.gif");
  OPENFILENAMEW dlg={0};dlg.lStructSize=sizeof(dlg);dlg.lpstrFile=path;dlg.nMaxFile=1024;dlg.lpstrFilter=filter;dlg.Flags=OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!native_open_file(&dlg))return;
  FILE* f=_wfopen(path,L"rb");if(!f)return;fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
  if(size<=0||size>16*1024*1024){fclose(f);show_toast(LocalizeText("TEXT_STICKER_FILE_TOO_LARGE"),true);return;}
  unsigned char* raw=malloc((size_t)size);if(!raw){fclose(f);return;}bool read=fread(raw,1,(size_t)size,f)==(size_t)size;fclose(f);if(!read){free(raw);return;}
  int w=0,h=0,components=0;unsigned char* pixels=stbi_load_from_memory(raw,(int)size,&w,&h,&components,4);
  if(!pixels||w<1||h<1||w>8192||h>8192){stbi_image_free(pixels);free(raw);show_toast(LocalizeText("TEXT_STICKER_FILE_TYPES"),true);return;}
  sticker_make_free();sticker_make.is_gif=size>6&&!memcmp(raw,"GIF8",4);sticker_make.keep_animation=false;
  if(sticker_make.is_gif&&size<=2*1024*1024){sticker_make.gif_base64=malloc(4*((size_t)size+2)/3+1);if(sticker_make.gif_base64)mg_base64_encode(raw,(size_t)size,sticker_make.gif_base64,4*((size_t)size+2)/3+1);}
  free(raw);
  float scale=fminf(1,(float)STICKER_WORK/(w>h?w:h));int ow=(int)fmaxf(1,roundf(w*scale)),oh=(int)fmaxf(1,roundf(h*scale));
  sticker_make.original=malloc((size_t)ow*oh*4);sticker_make.work=malloc((size_t)ow*oh*4);
  if(!sticker_make.original||!sticker_make.work){stbi_image_free(pixels);sticker_make_free();return;}
  for(int y=0;y<oh;y++){int y0=y*h/oh,y1=(y+1)*h/oh;if(y1<=y0)y1=y0+1;for(int x=0;x<ow;x++){int x0=x*w/ow,x1=(x+1)*w/ow;if(x1<=x0)x1=x0+1;unsigned r=0,g=0,b=0,a=0;
    for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){const unsigned char* q=pixels+((size_t)j*w+i)*4;r+=q[0]*q[3];g+=q[1]*q[3];b+=q[2]*q[3];a+=q[3];}
    unsigned count=(unsigned)((y1-y0)*(x1-x0));sticker_make.original[y*ow+x]=a?(r/a)|(g/a)<<8|(b/a)<<16|(a/count)<<24:0;}}
  stbi_image_free(pixels);sticker_make.w=ow;sticker_make.h=oh;sticker_make.dirty=true;
}
#else
static void sticker_make_choose(void){show_toast(LocalizeText("TEXT_IMAGE_PICKER_IS_CURRENTLY_AVAILABLE_IN_THE_WINDOWS_BUI_F933F8BE"),true);}
#endif
static void sticker_png_append(void* context,void* data,int size){
  struct{unsigned char* bytes;size_t length,room;bool failed;}* out=context;if(out->failed||size<=0)return;
  if(out->length+(size_t)size>out->room){size_t room=(out->length+size)*2;unsigned char* more=realloc(out->bytes,room);if(!more){out->failed=true;return;}out->bytes=more;out->room=room;}
  memcpy(out->bytes+out->length,data,(size_t)size);out->length+=(size_t)size;
}
// The picture to upload, as base64: the GIF as it is when it stays animated, else the work picture as a PNG.
static char* sticker_make_encode(void){
  if(sticker_make.keep_animation&&sticker_make.gif_base64){char* copy=malloc(strlen(sticker_make.gif_base64)+1);if(copy)strcpy(copy,sticker_make.gif_base64);return copy;}
  if(!sticker_make.work)return NULL;
  struct{unsigned char* bytes;size_t length,room;bool failed;} out={0};
  bool written=stbi_write_png_to_func(sticker_png_append,&out,sticker_make.w,sticker_make.h,4,sticker_make.work,sticker_make.w*4)&&!out.failed;
  char* encoded=written?malloc(4*(out.length+2)/3+1):NULL;if(encoded)mg_base64_encode(out.bytes,out.length,encoded,4*(out.length+2)/3+1);
  free(out.bytes);return encoded;
}
static void sticker_checkerboard(ImVec2 at,float side){
  ImDrawList* draw=igGetWindowDrawList();float cell=side/16;
  for(int i=0;i<16;i++)for(int j=0;j<16;j++)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+i*cell,at.y+j*cell},(ImVec2){at.x+(i+1)*cell,at.y+(j+1)*cell},(i+j)%2?0xff50443a:0xff3c322a,0,0);
}
static void sticker_creator(const social_snapshot* d){
  if(sticker_make.requested){sticker_make.requested=false;sticker_make_free();sticker_make.name[0]=0;sticker_make.make_public=true;igOpenPopup_Str("##sticker_creator",0);}
  ImGuiViewport* view=igGetMainViewport();igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  if(!igBeginPopupModal("##sticker_creator",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)){igPopStyleVar(1);return;}
  centered_heading(LocalizeText("TEXT_STICKER_CREATE"),(ImVec4){.9f,.94f,1,1});igSpacing();
  if(sticker_make.dirty)sticker_make_render();
  const social_profile* me=social_get_profile(d,d->self_id);bool vip=me&&me->vip;
  ImVec2 at;igGetCursorScreenPos(&at);sticker_checkerboard(at,STICKER_PREVIEW);
  if(sticker_make.original){bool animated=sticker_make.keep_animation;float scale=fminf((float)STICKER_PREVIEW/sticker_make.pw,(float)STICKER_PREVIEW/sticker_make.ph);(void)animated;
    float w=sticker_make.pw*scale,h=sticker_make.ph*scale;ImVec2 a={at.x+(STICKER_PREVIEW-w)*.5f,at.y+(STICKER_PREVIEW-h)*.5f};
    picture_atlas_draw(igGetWindowDrawList(),sticker_make.preview,sticker_make.pw,sticker_make.ph,a,(ImVec2){a.x+w,a.y+h},0);}
  igDummy((ImVec2){STICKER_PREVIEW,STICKER_PREVIEW});igSameLine(0,16);
  igBeginGroup();igPushItemWidth(240);
  if(igButton(LocalizeLabel(sticker_make.original?"TEXT_CLAN_EMOJI_PICTURE_CHANGE":"TEXT_CLAN_EMOJI_PICTURE"),(ImVec2){0,0}))sticker_make_choose();
  igBeginDisabled(sticker_make.keep_animation);
  if(igCheckbox(LocalizeLabel("TEXT_STICKER_REMOVE_BACKGROUND"),&sticker_make.remove))sticker_make.dirty=true;
  igBeginDisabled(!sticker_make.remove);igTextDisabled("%s",LocalizeText("TEXT_STICKER_TOLERANCE"));if(igSliderInt("##sticker_tolerance",&sticker_make.tolerance,5,120,"%d",0))sticker_make.dirty=true;igEndDisabled();
  igEndDisabled();
  if(sticker_make.is_gif&&sticker_make.gif_base64){igBeginDisabled(!vip);igCheckbox(LocalizeLabel("TEXT_STICKER_KEEP_ANIMATION"),&sticker_make.keep_animation);igEndDisabled();if(!vip){igPushTextWrapPos(igGetCursorPosX()+240);igTextDisabled("%s",LocalizeText("TEXT_STICKER_ANIMATED_VIP"));igPopTextWrapPos();}}
  igTextDisabled("%s",LocalizeText("TEXT_STICKER_NAME"));igInputText("##sticker_name",sticker_make.name,sizeof(sticker_make.name),0,NULL,NULL);
  igCheckbox(LocalizeLabel("TEXT_STICKER_PUBLIC"),&sticker_make.make_public);
  igPopItemWidth();igEndGroup();
  igSpacing();const char* create=LocalizeText("TEXT_STICKER_CREATE_BUTTON"),*cancel=LocalizeText("TEXT_CANCEL_19766ED6");center_row(action_width(create)+igGetStyle()->ItemSpacing.x+action_width(cancel));
  igBeginDisabled(!sticker_make.original);
  if(colored_action(LocalizeLabel("TEXT_STICKER_CREATE_BUTTON"),true)){char* asset=sticker_make_encode();
    if(asset&&run((social_command){.action=SOCIAL_STICKER,.value=SOCIAL_STICKER_MAKE,.asset=asset,.text=sticker_make.name,.channel=sticker_make.make_public?1:0})){sticker_make_free();igCloseCurrentPopup();}
    free(asset);}
  igEndDisabled();igSameLine(0,-1);
  if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false)){sticker_make_free();igCloseCurrentPopup();}
  igEndPopup();igPopStyleVar(1);
}

// ---- Explore (GET /v1/sticker-explore, backend stickers.go): every public sticker, top rated first (stars plus the
// different players who sent it, its maker counted in neither), a page of 48 at a time. A click sends one (any public
// sticker may be sent), its star works as anywhere. Added after Favorites: the CHAT_STICKER_EXPLORE New bubble (on the
// sticker button once the earlier ones are seen, and on the tab) until the tab is shown.
#define STICKER_EXPLORE_KEY "CHAT_STICKER_EXPLORE"
#define STICKER_EXPLORE_MAX 240
static social_sticker sticker_explore[STICKER_EXPLORE_MAX];static int sticker_explore_favs[STICKER_EXPLORE_MAX],sticker_explore_senders[STICKER_EXPLORE_MAX];
static int sticker_explore_count,sticker_explore_next;static bool sticker_explore_failed,sticker_explore_asked;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* sticker_explore_job;
#endif
static bool sticker_explore_loading(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  return sticker_explore_job!=NULL;
#else
  return false;
#endif
}
// Asks for the page from pos (0: the list again from the top).
static void sticker_explore_load(int pos){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(sticker_explore_job)return;
  char path[64],url[512];snprintf(path,sizeof(path),"/v1/sticker-explore?pos=%d",pos);
  if(!pos){sticker_explore_count=0;sticker_explore_next=0;}
  sticker_explore_failed=false;sticker_explore_asked=true;
  if(!social_remote_address(&service,path,url,sizeof(url))||!(sticker_explore_job=social_https_begin(url,ui_social_token(),NULL)))sticker_explore_failed=true;
#else
  (void)pos;sticker_explore_failed=true;
#endif
}
static void sticker_explore_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!sticker_explore_job||!InterlockedCompareExchange(&sticker_explore_job->done,0,0))return;
  if(sticker_explore_job->status==200&&sticker_explore_job->response){struct mg_str json=mg_str_n(sticker_explore_job->response,sticker_explore_job->length),list=mg_json_get_tok(json,"$.stickers"),e;
    for(size_t at=0;sticker_explore_count<STICKER_EXPLORE_MAX&&(at=mg_json_next(list,at,NULL,&e))>0;){
      social_sticker x={0};double v=0;if(mg_json_get_num(e,"$.id",&v))x.id=(social_id)v;v=0;if(mg_json_get_num(e,"$.owner",&v))x.owner=(social_id)v;
      char* t=mg_json_get_str(e,"$.name");if(t){snprintf(x.name,sizeof(x.name),"%s",t);mg_free(t);}t=mg_json_get_str(e,"$.hash");if(t){snprintf(x.hash,sizeof(x.hash),"%s",t);mg_free(t);}
      mg_json_get_bool(e,"$.animated",&x.animated);mg_json_get_bool(e,"$.public",&x.is_public);mg_json_get_bool(e,"$.mine",&x.mine);mg_json_get_bool(e,"$.own",&x.own);mg_json_get_bool(e,"$.fav",&x.fav);
      if(!x.id||strlen(x.hash)!=16)continue;
      bool known=false;for(int i=0;i<sticker_explore_count&&!known;i++)known=sticker_explore[i].id==x.id;if(known)continue;
      int k=sticker_explore_count++;sticker_explore[k]=x;sticker_explore_favs[k]=(int)mg_json_get_long(e,"$.favs",0);sticker_explore_senders[k]=(int)mg_json_get_long(e,"$.senders",0);}
    sticker_explore_next=sticker_explore_count<STICKER_EXPLORE_MAX?(int)mg_json_get_long(json,"$.next",0):0;}
  else sticker_explore_failed=true;
  social_https_release(sticker_explore_job);sticker_explore_job=NULL;
#endif
}

// ---- The composer's sticker button: the player's list (a click sends one), Manage (Public, Remove) and Create, and
// the Favorites tab. It carries the CHAT_STICKERS New bubble until it is opened.
static bool sticker_manage;
// One sticker of the picker as a button, with the favorite star in its corner while the mouse is on it (not while
// managing). Returns 1 when the sticker was clicked, 2 when its star was.
// A saved or starred sticker its maker made private (backend stickers.go, 2026-11-18): it stays in the lists, greyed
// out with a lock, and cannot be sent until it is public again. Its star still works.
static bool sticker_locked(const social_sticker* st){return st&&!st->own&&!st->is_public&&!st->removed;}
static int sticker_cell(const social_sticker* st,float cell,bool manage){
  ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+cell,at.y+cell};bool clicked=false;
  if(manage)igDummy((ImVec2){cell,cell});else clicked=igInvisibleButton("##send",(ImVec2){cell,cell},0);
  bool hot=!manage&&igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,end,hot?0x30ffffff:0x10ffffff,8,0);
  if(!sticker_draw(st,(ImVec2){at.x+6,at.y+6},cell-12))ImDrawList_AddRectFilled(draw,(ImVec2){at.x+6,at.y+6},(ImVec2){at.x+cell-6,at.y+cell-6},0x14ffffff,6,0);
  if(st->animated)ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+4,at.y+3},0xffffffff,"GIF",NULL);
  bool locked=sticker_locked(st);
  if(locked){char glyph[5];emoji_utf8(0xe98f,glyph);ImDrawList_AddRectFilled(draw,at,end,0xa0181818,8,0);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+6,end.y-igGetFontSize()-5},0xffd0d0d0,glyph,NULL);}
  if(!hot)return 0;
  bool on_star=sticker_star(st,at,end);
  if(!on_star&&locked)igSetTooltip(st->name[0]?"%s\n%s":"%s%s",st->name,LocalizeText("TEXT_STICKER_LOCKED"));
  else if(!on_star&&st->name[0])igSetTooltip("%s",st->name);
  return clicked?on_star?2:locked?0:1:0;
}
// A sticker clicked in the picker: sent in the chat, or, for a comment composer (picked given), handed back.
static bool sticker_choose(social_id id,social_channel channel,social_id target,social_id reply,social_id* picked){
  if(picked){*picked=id;return true;}
  return send_chat_command((social_command){.action=SOCIAL_SEND_STICKER,.item_id=id,.channel=channel,.team_id=target,.user_id=target,.reply_id=reply});
}
// picked: a comment composer's (the sticker clicked lands there instead of being sent); key: the New bubble of the
// section the button was added to later (NULL in the chats: CHAT_STICKERS and its children).
static bool sticker_picker_body(const social_snapshot* d,social_channel channel,social_id target,social_id reply,bool disabled,social_id* picked);
static bool sticker_button(const social_snapshot* d,social_channel channel,social_id target,social_id reply,bool disabled,social_id* picked,const char* key){
  float side=igGetFrameHeight();bool sent=false;
  igBeginDisabled(disabled);if(ui_social_icon_button("##sticker_open",0xe90d,(ImVec2){side,side})){igOpenPopup_Str("##sticker_picker",0);ui_settings_mark_seen(key?key:"CHAT_STICKERS");sticker_manage=false;sticker_explore_asked=false;}igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_STICKERS"));
  {ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    if(key){if(!ui_settings_seen(key))ui_settings_new_bubble_for(lo.x-ui_settings_new_bubble_width()-2,lo.y,hi.y-lo.y,key);}
    else if(!ui_settings_seen("CHAT_STICKERS"))ui_settings_new_bubble_for(lo.x-ui_settings_new_bubble_width()-2,lo.y,hi.y-lo.y,"CHAT_STICKERS");
    // The way to the Favorites tab, added later: opening the picker does not acknowledge it, the tab shown does.
    else if(!ui_settings_seen(STICKER_FAVORITES_KEY))ui_settings_new_bubble_for(lo.x-ui_settings_new_bubble_width()-2,lo.y,hi.y-lo.y,STICKER_FAVORITES_KEY);
    else if(!ui_settings_seen(STICKER_EXPLORE_KEY))ui_settings_new_bubble_for(lo.x-ui_settings_new_bubble_width()-2,lo.y,hi.y-lo.y,STICKER_EXPLORE_KEY);
    igSetNextWindowPos((ImVec2){hi.x,lo.y-4},ImGuiCond_Appearing,(ImVec2){1,1});}
  if(igBeginPopup("##sticker_picker",0)){keep_popup_on_screen();sent=sticker_picker_body(d,channel,target,reply,disabled,picked);igEndPopup();}
  return sent;
}
// The sticker picker's content (My stickers, Favorites, Explore), in a popup or the chat picker's Stickers tab. True
// when one was sent (or, with picked, chosen: *picked is then its id). Picking one closes the popup it is in.
static bool sticker_picker_body(const social_snapshot* d,social_channel channel,social_id target,social_id reply,bool disabled,social_id* picked){
  bool sent=false;
  {
    if(igBeginTabBar("sticker_tabs",0)){
    if(igBeginTabItem(LocalizeLabel("TEXT_STICKERS_TAB_MINE"),NULL,0)){
    int mine=stickers_mine(d),limit=d->sticker_limit>0?d->sticker_limit:2;bool frozen=mine>limit;char text[160];
    snprintf(text,sizeof(text),LocalizeText("TEXT_STICKERS_COUNT"),mine,limit);igTextDisabled("%s",text);
    if(frozen){igPushTextWrapPos(igGetFontSize()*22);igTextColored((ImVec4){1,.78f,.3f,1},"%s",LocalizeText("TEXT_STICKERS_FROZEN"));igPopTextWrapPos();}
    igBeginDisabled(mine>=limit);if(colored_action(LocalizeLabel("TEXT_STICKER_CREATE"),true)){sticker_make.requested=true;igCloseCurrentPopup();}igEndDisabled();
    if(mine>=limit&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_STICKERS_FULL"));
    if(mine){igSameLine(0,-1);if(igButton(LocalizeLabel(sticker_manage?"TEXT_STICKERS_DONE":"TEXT_STICKERS_MANAGE"),(ImVec2){0,0}))sticker_manage=!sticker_manage;}
    igSeparator();
    if(!mine){igPushTextWrapPos(igGetFontSize()*22);igTextDisabled("%s",LocalizeText("TEXT_STICKERS_NONE"));igPopTextWrapPos();}
    float cell=84;int shown=0;
    for(size_t i=0;i<d->sticker_count;i++){const social_sticker* st=&d->stickers[i];if(!st->mine||st->removed)continue;
      igPushID_Int((int)st->id);if(shown%4)igSameLine(0,6);shown++;
      igBeginGroup();int hit=sticker_cell(st,cell,sticker_manage);
      if(hit==2)sticker_favorite_toggle(st);else if(hit==1&&!disabled){sent=sticker_choose(st->id,channel,target,reply,picked);igCloseCurrentPopup();}
      if(sticker_manage){igBeginDisabled(frozen);
        if(st->own){bool pub=st->is_public;if(igCheckbox(LocalizeLabel("TEXT_CLAN_EMOJI_PUBLIC"),&pub))run((social_command){.action=SOCIAL_STICKER,.item_id=st->id,.value=pub?SOCIAL_STICKER_PUBLIC:SOCIAL_STICKER_PRIVATE});}
        if(colored_action(LocalizeLabel("TEXT_STICKER_DROP"),false))run((social_command){.action=SOCIAL_STICKER,.item_id=st->id,.value=SOCIAL_STICKER_DROP});
        igEndDisabled();}
      igEndGroup();igPopID();}
    igEndTabItem();}
    // Favorites: public stickers starred anywhere; a click sends one, its star takes it off. One made private since
    // stays here greyed out (sticker_cell).
    bool favorites=igBeginTabItem(LocalizeLabel("TEXT_STICKERS_TAB_FAVORITES"),NULL,0);
    if(!ui_settings_seen(STICKER_FAVORITES_KEY)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()+4,lo.y-igGetFontSize()*.5f,igGetFontSize(),STICKER_FAVORITES_KEY);}
    if(favorites){ui_settings_mark_seen(STICKER_FAVORITES_KEY);float cell=84;int shown=0;
      for(size_t i=0;i<d->sticker_count;i++){const social_sticker* st=&d->stickers[i];if(!st->fav||st->removed)continue;
        igPushID_Int((int)st->id);if(shown%4)igSameLine(0,6);shown++;
        int hit=sticker_cell(st,cell,false);
        if(hit==2)sticker_favorite_toggle(st);else if(hit==1&&!disabled){sent=sticker_choose(st->id,channel,target,reply,picked);igCloseCurrentPopup();}
        igPopID();}
      if(!shown){igPushTextWrapPos(igGetFontSize()*22);igTextDisabled("%s",LocalizeText("TEXT_STICKERS_FAVORITES_NONE"));igPopTextWrapPos();}
      igEndTabItem();}
    // Explore: loaded again each time the picker is opened on it; a scrolling grid with Show more at its end.
    bool explore=igBeginTabItem(LocalizeLabel("TEXT_STICKERS_TAB_EXPLORE"),NULL,0);
    if(!ui_settings_seen(STICKER_EXPLORE_KEY)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()+4,lo.y-igGetFontSize()*.5f,igGetFontSize(),STICKER_EXPLORE_KEY);}
    sticker_explore_poll();
    if(explore){ui_settings_mark_seen(STICKER_EXPLORE_KEY);if(!sticker_explore_asked)sticker_explore_load(0);
      float cell=84,gap=6,width=4*cell+3*gap+igGetStyle()->ScrollbarSize+4;
      igPushTextWrapPos(igGetCursorPosX()+width);igTextDisabled("%s",LocalizeText("TEXT_STICKERS_EXPLORE_HINT"));igPopTextWrapPos();
      if(igBeginChild_Str("##sticker_explore",(ImVec2){width,4*cell+3*igGetStyle()->ItemSpacing.y+8},ImGuiChildFlags_None,0)){int shown=0;
        for(int i=0;i<sticker_explore_count;i++){social_sticker* st=&sticker_explore[i];
          igPushID_Int((int)st->id);if(shown%4)igSameLine(0,gap);shown++;
          int hit=sticker_cell(st,cell,false);
          if(hit==0&&igIsItemHovered(0)){bool on_star=false;ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ImVec2 mouse=igGetIO_Nil()->MousePos;on_star=fabsf(mouse.x-(hi.x-STICKER_STAR_INSET))<=12&&fabsf(mouse.y-(lo.y+STICKER_STAR_INSET))<=12;
            if(!on_star){char stats[160];snprintf(stats,sizeof(stats),LocalizeText("TEXT_STICKER_EXPLORE_STATS"),sticker_explore_favs[i],sticker_explore_senders[i]);igSetTooltip(st->name[0]?"%s\n%s":"%s%s",st->name,stats);}}
          if(hit==2){sticker_favorite_toggle(st);if(!st->own)sticker_explore_favs[i]+=st->fav?-1:1;if(sticker_explore_favs[i]<0)sticker_explore_favs[i]=0;st->fav=!st->fav;}
          else if(hit==1&&!disabled){sent=sticker_choose(st->id,channel,target,reply,picked);igCloseCurrentPopup();}
          igPopID();}
        if(sticker_explore_loading())igTextDisabled("%s",LocalizeText("TEXT_STICKERS_EXPLORE_LOADING"));
        else if(sticker_explore_failed)igTextColored((ImVec4){1,.78f,.3f,1},"%s",LocalizeText("TEXT_STICKERS_EXPLORE_FAILED"));
        else if(!shown)igTextDisabled("%s",LocalizeText("TEXT_STICKERS_EXPLORE_NONE"));
        else if(sticker_explore_next){const char* more=LocalizeText("TEXT_STICKERS_EXPLORE_MORE");center_row(action_width(more));if(igButton(LocalizeLabel("TEXT_STICKERS_EXPLORE_MORE"),(ImVec2){0,0}))sticker_explore_load(sticker_explore_next);}}
      igEndChild();
      igEndTabItem();}
    igEndTabBar();}
  }
  return sent;
}
