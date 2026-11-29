// Pictures VIP members send in chats (backend chat_images.go). A picture message's text, "Sent an image", is what
// older clients show; Message.Image names the file, its size and when the server deletes it (7 days after it was
// sent, 60 days for a permanent VIP member). Sending: the + menu's Image row (chat_plus_menu in social_ui.c) picks a
// PNG, JPEG, GIF or WebP file of up to 3 MB; the server compresses it.
// Pictures are loaded from /v1/chat-image?n=<name>, kept as they came in CHAT_IMAGE_CACHE until they expire (Save to
// disk copies that file), and shown fitted into CHAT_IMAGE_SHOW_W x CHAT_IMAGE_SHOW_H, from pixels fitted into
// CHAT_IMAGE_SIDE. In the picture's top right corner: the timer (hover: how
// long until it is deleted) and Save to disk, with the game's own glyphs (play time 0xe952, the download arrow 0xe960
// of the snake tag editor's Import).
#define CHAT_IMAGE_SLOTS 12
#define CHAT_IMAGE_SIDE 480
#define CHAT_IMAGE_FRAMES 24
#define CHAT_IMAGE_LOADS 2
#define CHAT_IMAGE_SHOW_W 340.f
#define CHAT_IMAGE_SHOW_H 260.f
#define CHAT_IMAGE_MAX_BYTES (3*1024*1024)
#define CHAT_IMAGE_CACHE "app/res/user/cache/chat-images"
// state: 0 free, 1 waiting for a turn, 2 loading, 3 ready, 4 failed. Only the loader writes a loading one.
typedef struct chat_picture{char name[96],url[512],token[65];volatile long state;double used;int max_side,w,h,frames,total,ends[CHAT_IMAGE_FRAMES];uint64_t hashes[CHAT_IMAGE_FRAMES];uint32_t* pixels;}chat_picture;
static chat_picture chat_pictures[CHAT_IMAGE_SLOTS];static volatile long chat_picture_loading;
// When a picture's name says it is deleted (backend chat_images.go: "<owner>-<expires>-<w>x<h>-<key>.<ext>"), 0 when it is no name.
static time_t chat_image_expiry(const char* name){unsigned long long owner=0,expires=0;int used=0;if(sscanf(name,"%llu-%llu-%n",&owner,&expires,&used)!=2||!used)return 0;return (time_t)expires;}
static bool chat_image_name_ok(const char* name){
  size_t n=strlen(name);if(n<40||n>=96||!chat_image_expiry(name))return false;
  for(size_t i=0;i<n;i++){char c=name[i];if(!(c>='0'&&c<='9')&&!(c>='a'&&c<='f')&&c!='-'&&c!='x'&&c!='.'&&c!='j'&&c!='p'&&c!='n'&&c!='g'&&c!='i')return false;}
  const char* ext=strrchr(name,'.');return ext&&(!strcmp(ext,".jpg")||!strcmp(ext,".png")||!strcmp(ext,".gif"));
}

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// Fits each kept frame into the requested image size, averaging when downsampling.
static bool chat_picture_decode(chat_picture* p,const unsigned char* data,int length){
  int w=0,h=0,frames=1,components=0;int* delays=NULL;unsigned char* all;
  bool gif=length>6&&!memcmp(data,"GIF8",4);
  all=gif?stbi_load_gif_from_memory(data,length,&delays,&w,&h,&frames,&components,4):stbi_load_from_memory(data,length,&w,&h,&components,4);
  if(!all||w<1||h<1||w>4096||h>4096||frames<1){stbi_image_free(all);stbi_image_free(delays);return false;}
  float scale=fminf(1,(float)p->max_side/(w>h?w:h));int ow=(int)fmaxf(1,roundf(w*scale)),oh=(int)fmaxf(1,roundf(h*scale));
  int step=(frames+CHAT_IMAGE_FRAMES-1)/CHAT_IMAGE_FRAMES,kept=(frames+step-1)/step,total=0;
  uint32_t* pixels=malloc((size_t)kept*ow*oh*4);if(!pixels){stbi_image_free(all);stbi_image_free(delays);return false;}
  for(int k=0;k<kept;k++){const unsigned char* source=all+(size_t)k*step*w*h*4;uint32_t* out=pixels+(size_t)k*ow*oh;
    if(ow==w&&oh==h)memcpy(out,source,(size_t)w*h*4);
    else for(int y=0;y<oh;y++){int y0=y*h/oh,y1=(y+1)*h/oh;if(y1<=y0)y1=y0+1;
      for(int x=0;x<ow;x++){int x0=x*w/ow,x1=(x+1)*w/ow;if(x1<=x0)x1=x0+1;unsigned long long r=0,g=0,b=0,a=0;
        for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){const unsigned char* q=source+((size_t)j*w+i)*4;r+=q[0]*q[3];g+=q[1]*q[3];b+=q[2]*q[3];a+=q[3];}
        unsigned count=(unsigned)((y1-y0)*(x1-x0));out[y*ow+x]=a?(uint32_t)(r/a)|(uint32_t)(g/a)<<8|(uint32_t)(b/a)<<16|(uint32_t)(a/count)<<24:0;}}
    for(int f=k*step;f<(k+1)*step&&f<frames;f++)total+=delays&&delays[f]>=20?delays[f]:100;
    p->ends[k]=total;}
  stbi_image_free(all);stbi_image_free(delays);
  p->pixels=pixels;p->w=ow;p->h=oh;p->frames=kept;p->total=total;memset(p->hashes,0,sizeof(p->hashes));return true;
}
static void chat_image_cache_path(const char* name,char* out,size_t size){snprintf(out,size,CHAT_IMAGE_CACHE "/%s",name);}
static DWORD WINAPI chat_picture_worker(void* arg){
  chat_picture* p=arg;bool ok=false;char path[160];chat_image_cache_path(p->name,path,sizeof(path));
  FILE* f=fopen(path,"rb");
  if(f){fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);if(size>8&&size<=8*1024*1024){unsigned char* data=malloc((size_t)size);if(data){if(fread(data,1,(size_t)size,f)==(size_t)size)ok=chat_picture_decode(p,data,(int)size);free(data);}}fclose(f);}
  if(!ok){social_https_job* job=social_https_begin(p->url,p->token,NULL);
    if(job){while(!InterlockedCompareExchange(&job->done,0,0))Sleep(15);
      if(job->status==200&&job->response&&job->length>8&&job->length<=8u*1024*1024&&chat_picture_decode(p,(const unsigned char*)job->response,(int)job->length)){
        ok=true;CreateDirectoryA("app/res/user",NULL);CreateDirectoryA("app/res/user/cache",NULL);CreateDirectoryA(CHAT_IMAGE_CACHE,NULL);
        char temp[168];snprintf(temp,sizeof(temp),"%s.part",path);FILE* out=fopen(temp,"wb");
        if(out){bool written=fwrite(job->response,1,job->length,out)==job->length;fclose(out);if(!written||!MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING))DeleteFileA(temp);}}
      social_https_release(job);}}
  InterlockedExchange(&p->state,ok?3:4);InterlockedDecrement(&chat_picture_loading);return 0;
}
static void chat_picture_start(chat_picture* p){
  InterlockedExchange(&p->state,2);InterlockedIncrement(&chat_picture_loading);
  HANDLE thread=CreateThread(NULL,0,chat_picture_worker,p,0,NULL);
  if(thread)CloseHandle(thread);else{InterlockedExchange(&p->state,4);InterlockedDecrement(&chat_picture_loading);}
}
// Once per run: the kept pictures that expired are deleted (nothing is kept past the server's own deletion).
static void chat_image_cache_sweep(void){
  static bool swept;if(swept)return;swept=true;
  WIN32_FIND_DATAA found;HANDLE h=FindFirstFileA(CHAT_IMAGE_CACHE "/*",&found);if(h==INVALID_HANDLE_VALUE)return;time_t now=time(NULL);
  do{if(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;time_t expires=chat_image_expiry(found.cFileName);
    if(!expires||expires<=now){char path[400];snprintf(path,sizeof(path),CHAT_IMAGE_CACHE "/%s",found.cFileName);DeleteFileA(path);}}while(FindNextFileA(h,&found));
  FindClose(h);
}
#else
static void chat_picture_start(chat_picture* p){p->state=4;}
static void chat_image_cache_sweep(void){}
#endif
static void chat_picture_drop(chat_picture* p){free(p->pixels);memset(p,0,sizeof(*p));}
// The picture named, loading it when it is new; NULL when there is no room right now.
static chat_picture* chat_picture_get_path(const char* name,const char* path,int max_side);
static chat_picture* chat_picture_get(const char* name){
  if(!chat_image_name_ok(name)){chat_picture_get_path(NULL,NULL,CHAT_IMAGE_SIDE);return NULL;}
  char path[160];snprintf(path,sizeof(path),"/v1/chat-image?n=%s",name);return chat_picture_get_path(name,path,CHAT_IMAGE_SIDE);
}
// Any picture of the server by its route (the Config Repository's screenshots too): name is its cache file's.
static chat_picture* chat_picture_get_path(const char* name,const char* path,int max_side){
  static int pumped;double now=igGetTime();
  if(pumped!=igGetFrameCount()){pumped=igGetFrameCount();chat_image_cache_sweep();
    for(int i=0;i<CHAT_IMAGE_SLOTS;i++){chat_picture* p=&chat_pictures[i];
      if(p->state==1&&chat_picture_loading<CHAT_IMAGE_LOADS)chat_picture_start(p);
      else if(p->state>=3&&now-p->used>90)chat_picture_drop(p);}}
  if(!name||!path)return NULL;
  chat_picture* place=NULL;
  for(int i=0;i<CHAT_IMAGE_SLOTS;i++){chat_picture* p=&chat_pictures[i];
    if(p->state&&!strcmp(p->name,name)){
      if(p->max_side==max_side){p->used=now;return p;}
      if(p->state<3)return NULL; // A second resolution reuses the file once the first load completes.
    }
    if(!p->state){if(!place||place->state)place=p;}
    else if(p->state>=3&&now-p->used>3&&(!place||(place->state&&p->used<place->used)))place=p;}
  if(!place)return NULL;
  chat_picture_drop(place);if(!social_remote_address(&service,path,place->url,sizeof(place->url)))return NULL;
  snprintf(place->name,sizeof(place->name),"%s",name);snprintf(place->token,sizeof(place->token),"%s",service.session.token);place->max_side=max_side;place->used=now;place->state=1;
  return place;
}
// "5 h 12 min": how long until t.
static void chat_image_time_left(time_t until,char* out,size_t size){
  long long s=(long long)(until-time(NULL));if(s<0)s=0;
  if(s>=86400)snprintf(out,size,"%lld d %lld h",s/86400,s/3600%24);
  else if(s>=3600)snprintf(out,size,"%lld h %lld min",s/3600,s/60%60);
  else if(s>=60)snprintf(out,size,"%lld min",s/60);
  else snprintf(out,size,"%lld s",s);
}
// A round dark chip with a glyph in it, at its middle; true when clicked. Its own button over the picture's.
static bool chat_image_chip(const char* id,ImVec2 middle,float radius,unsigned icon,bool enabled){
  igSetCursorScreenPos((ImVec2){middle.x-radius,middle.y-radius});igSetNextItemAllowOverlap();
  bool clicked=igInvisibleButton(id,(ImVec2){radius*2,radius*2},0)&&enabled;bool hot=igIsItemHovered(0);
  ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddCircleFilled(draw,middle,radius,hot&&enabled?0xe0303030:0xb0181818,20);
  char text[4]={(char)(0xe0|(icon>>12)),(char)(0x80|((icon>>6)&63)),(char)(0x80|(icon&63)),0};
  float size=radius*1.15f;ImVec2 glyph;igCalcTextSize(&glyph,text,NULL,false,-1);float k=size/fmaxf(1,igGetFontSize());
  ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){roundf(middle.x-glyph.x*k*.5f),roundf(middle.y-glyph.y*k*.5f)},enabled?(hot?0xffffffff:0xffe0e0e0):0xff808080,text,NULL,0,NULL);
  if(hot&&enabled)igSetMouseCursor(ImGuiMouseCursor_Hand);
  return clicked;
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// Save to disk: the file as it came from the server, where the player says.
static void chat_image_save(const char* name){
  char from[160];chat_image_cache_path(name,from,sizeof(from));
  if(GetFileAttributesA(from)==INVALID_FILE_ATTRIBUTES){show_toast(LocalizeText("TEXT_CHAT_IMAGE_SAVE_FAILED"),true);return;}
  const char* ext=strrchr(name,'.');wchar_t path[1024]={0};swprintf(path,1024,L"vlither-image%hs",ext?ext:".jpg");
  wchar_t filter[64]={0};swprintf(filter,60,L"%hs",ext?ext+1:"jpg");size_t index=wcslen(filter)+1;swprintf(filter+index,20,L"*%hs",ext?ext:".jpg");
  OPENFILENAMEW dlg={0};dlg.lStructSize=sizeof(dlg);dlg.lpstrFile=path;dlg.nMaxFile=1024;dlg.lpstrFilter=filter;dlg.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
  if(!native_save_file(&dlg))return;
  wchar_t source[160];MultiByteToWideChar(CP_UTF8,0,from,-1,source,160);
  bool ok=CopyFileW(source,path,FALSE)!=0;show_toast(LocalizeText(ok?"TEXT_CHAT_IMAGE_SAVED":"TEXT_CHAT_IMAGE_SAVE_FAILED"),!ok);
}
#else
static void chat_image_save(const char* name){(void)name;show_toast(LocalizeText("TEXT_CHAT_IMAGE_SAVE_FAILED"),true);}
#endif
// A picture message: the picture fitted into the room (a grey box while it loads, a note once it expired), with the
// timer and Save to disk in its top right corner.
static void chat_image_message(const social_message* m,float room){
  if(m->image.expires<=time(NULL)){igTextDisabled("%s",LocalizeText("TEXT_CHAT_IMAGE_EXPIRED"));return;}
  float iw=(float)(m->image.width>0?m->image.width:4),ih=(float)(m->image.height>0?m->image.height:3);
  float scale=fminf(fminf(fminf(room,CHAT_IMAGE_SHOW_W)/iw,CHAT_IMAGE_SHOW_H/ih),1);float w=fmaxf(48,roundf(iw*scale)),h=fmaxf(36,roundf(ih*scale));
  ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+w,at.y+h};
  igPushID_Int((int)m->id);
  ImDrawList* draw=igGetWindowDrawList();
  if(igIsRectVisible_Vec2(at,end)){
    chat_picture* p=chat_picture_get(m->image.name);bool drawn=false;
    if(p&&p->state==3){int frame=0;if(p->frames>1&&p->total>0){int t=(int)fmod(igGetTime()*1000,p->total);while(frame<p->frames-1&&p->ends[frame]<=t)frame++;}
      size_t area=(size_t)p->w*p->h;drawn=picture_atlas_draw_cached(draw,p->pixels+frame*area,p->w,p->h,at,end,6,&p->hashes[frame]);
      if(!drawn&&p->frames>1){int before=(frame+p->frames-1)%p->frames;drawn=picture_atlas_draw_cached(draw,p->pixels+before*area,p->w,p->h,at,end,6,&p->hashes[before]);}}
    if(!drawn){ImDrawList_AddRectFilled(draw,at,end,0x14ffffff,6,0);
      if(p&&p->state==4){const char* failed=LocalizeText("TEXT_CHAT_IMAGE_FAILED");ImVec2 size;igCalcTextSize(&size,failed,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+fmaxf(4,(w-size.x)*.5f),at.y+(h-size.y)*.5f},igGetColorU32_Col(ImGuiCol_TextDisabled,1),failed,NULL);}}
    // The corner: Save to disk at the right, the timer left of it.
    float r=11,pad=4;ImVec2 save={end.x-pad-r,at.y+pad+r},timer={save.x-2*r-4,save.y};
    bool ready=p&&p->state==3;
    if(chat_image_chip("##chat_image_timer",timer,r,0xe952,true)){}
    if(igIsItemHovered(0)){char left[48],tip[96];chat_image_time_left(m->image.expires,left,sizeof(left));snprintf(tip,sizeof(tip),LocalizeText("TEXT_CHAT_IMAGE_DELETED_IN"),left);igSetTooltip("%s",tip);}
    if(chat_image_chip("##chat_image_save",save,r,0xe960,ready))chat_image_save(m->image.name);
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CHAT_IMAGE_SAVE"));
    igSetCursorScreenPos(at);
  }
  // The picture's room, the last item: the corner buttons above were laid over it first.
  igDummy((ImVec2){w,h});
  igPopID();
}
// ---- The upload prompt (PC; user, 2026-11-21): the Image row of the + menu picks a PNG, JPEG, GIF or WebP file of
// up to 3 MB, and this window shows it before it goes, with a brush and shapes to draw over it (Brush, Line, Arrow,
// Circle, Rectangle; filled or not), a colour, a size, Undo and Clear. Send: the file as it was picked when nothing
// was drawn; else the picture with the drawing painted in at its own size (fitted into 2560 px as the server keeps it),
// as JPEG, or PNG when it has transparency, made smaller until it fits 3 MB. The server compresses it as any other.
// What is drawn is kept as strokes in the picture's pixels and drawn over the preview (the picture atlas holds 512
// px) on screen; they are painted into the picture only on Send. A WebP file cannot be drawn on (it is sent as it
// is); an animated GIF drawn on goes as a still picture (its first frame).
enum{CI_BRUSH,CI_LINE,CI_ARROW,CI_CIRCLE,CI_RECT,CI_TOOLS};
#define CI_OPS 256
#define CI_POINTS 20000
#define CI_WORK 2560
#define CI_PREVIEW 512
typedef struct ci_op{int tool,first,count;uint32_t color;float width;bool fill;}ci_op; // points: ci.points[first..first+count)
static struct{bool request,music;ImGuiID owner;social_channel channel;social_id target,reply;
  unsigned char* raw;size_t raw_size;bool gif,alpha;
  uint32_t* pixels;int w,h; // the picture, fitted into CI_WORK; NULL when it cannot be drawn on (WebP)
  uint32_t preview[CI_PREVIEW*CI_PREVIEW];int pw,ph;uint64_t preview_hash;
  ci_op ops[CI_OPS];int op_count;ImVec2 points[CI_POINTS];int point_count;bool drawing;
  int tool;float color[3];float width;bool fill;bool sent;
}ci={.tool=CI_BRUSH,.color={1,.23f,.23f},.width=6};
static void ci_free(void){free(ci.raw);free(ci.pixels);ci.raw=NULL;ci.pixels=NULL;ci.raw_size=0;ci.w=ci.h=ci.pw=ci.ph=0;ci.op_count=ci.point_count=0;ci.drawing=false;ci.preview_hash=0;}
// src w x h fitted into side (averaging), into out; its size in *ow, *oh.
static void ci_fit(const uint32_t* src,int w,int h,int side,uint32_t* out,int* ow,int* oh){
  float scale=fminf(1,(float)side/(w>h?w:h));int fw=(int)fmaxf(1,roundf(w*scale)),fh=(int)fmaxf(1,roundf(h*scale));
  for(int y=0;y<fh;y++){int y0=y*h/fh,y1=(y+1)*h/fh;if(y1<=y0)y1=y0+1;
    for(int x=0;x<fw;x++){int x0=x*w/fw,x1=(x+1)*w/fw;if(x1<=x0)x1=x0+1;unsigned long long r=0,g=0,b=0,a=0;
      for(int j=y0;j<y1;j++)for(int i=x0;i<x1;i++){uint32_t q=src[(size_t)j*w+i];unsigned qa=q>>24;r+=(q&255)*qa;g+=(q>>8&255)*qa;b+=(q>>16&255)*qa;a+=qa;}
      unsigned count=(unsigned)((y1-y0)*(x1-x0));out[y*fw+x]=a?(uint32_t)(r/a)|(uint32_t)(g/a)<<8|(uint32_t)(b/a)<<16|(uint32_t)(a/count)<<24:0;}}
  *ow=fw;*oh=fh;
}
// ---- Painting a stroke into pixels (on Send). cover: how much of the colour goes over a pixel (its edge is smooth).
static void ci_blend(uint32_t* px,int w,int h,int x,int y,uint32_t color,float cover){
  if(x<0||y<0||x>=w||y>=h||cover<=0)return;if(cover>1)cover=1;uint32_t* d=&px[(size_t)y*w+x];uint32_t o=*d;
  float k=cover;unsigned r=(unsigned)((o&255)*(1-k)+(color&255)*k+.5f),g=(unsigned)((o>>8&255)*(1-k)+(color>>8&255)*k+.5f),b=(unsigned)((o>>16&255)*(1-k)+(color>>16&255)*k+.5f);
  unsigned a=(unsigned)((o>>24)+(255-(o>>24))*k+.5f);*d=r|g<<8|b<<16|(a>255?255:a)<<24;
}
// A thick line from a to b with round ends, of radius r.
static void ci_segment(uint32_t* px,int w,int h,ImVec2 a,ImVec2 b,float r,uint32_t color){
  int x0=(int)floorf(fminf(a.x,b.x)-r-1),x1=(int)ceilf(fmaxf(a.x,b.x)+r+1),y0=(int)floorf(fminf(a.y,b.y)-r-1),y1=(int)ceilf(fmaxf(a.y,b.y)+r+1);
  if(x0<0)x0=0;if(y0<0)y0=0;if(x1>w-1)x1=w-1;if(y1>h-1)y1=h-1;
  float dx=b.x-a.x,dy=b.y-a.y,len2=dx*dx+dy*dy;
  for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){float px_=x+.5f,py=y+.5f,t=len2>0?((px_-a.x)*dx+(py-a.y)*dy)/len2:0;if(t<0)t=0;if(t>1)t=1;
    float ex=px_-(a.x+t*dx),ey=py-(a.y+t*dy),dist=sqrtf(ex*ex+ey*ey);float cover=r+.5f-dist;if(cover>0){uint32_t* d=&px[(size_t)y*w+x];
      // A pixel already this colour from a joint of the same stroke is not darkened again at the edge.
      if(*d!=(color|0xff000000u))ci_blend(px,w,h,x,y,color,cover);}}
}
static void ci_ellipse(uint32_t* px,int w,int h,ImVec2 c,float rx,float ry,float r,uint32_t color,bool fill){
  rx=fabsf(rx);ry=fabsf(ry);if(rx<.5f&&ry<.5f)return;
  if(fill){int x0=(int)floorf(c.x-rx-1),x1=(int)ceilf(c.x+rx+1),y0=(int)floorf(c.y-ry-1),y1=(int)ceilf(c.y+ry+1);if(x0<0)x0=0;if(y0<0)y0=0;if(x1>w-1)x1=w-1;if(y1>h-1)y1=h-1;
    for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){float nx=(x+.5f-c.x)/fmaxf(rx,.5f),ny=(y+.5f-c.y)/fmaxf(ry,.5f),q=sqrtf(nx*nx+ny*ny);float cover=(1-q)*fminf(rx,ry)+.5f;if(cover>0)ci_blend(px,w,h,x,y,color,cover);}
    return;}
  int n=(int)fmaxf(32,fminf(256,(rx+ry)*.5f));ImVec2 last={c.x+rx,c.y};
  for(int i=1;i<=n;i++){float t=6.2831853f*i/n;ImVec2 p={c.x+cosf(t)*rx,c.y+sinf(t)*ry};ci_segment(px,w,h,last,p,r,color);last=p;}
}
// The arrow head's two strokes at b, pointing from a: as long as 4 widths (at least 12 px), 30 degrees out.
static void ci_arrow_head(ImVec2 a,ImVec2 b,float width,ImVec2* left,ImVec2* right){
  float dx=b.x-a.x,dy=b.y-a.y,len=sqrtf(dx*dx+dy*dy);if(len<1){*left=*right=b;return;}dx/=len;dy/=len;float size=fmaxf(12,width*4);
  float c=.866f,s=.5f;*left=(ImVec2){b.x-size*(dx*c-dy*s),b.y-size*(dy*c+dx*s)};*right=(ImVec2){b.x-size*(dx*c+dy*s),b.y-size*(dy*c-dx*s)};
}
static void ci_paint(uint32_t* px,int w,int h,const ci_op* op){
  const ImVec2* p=ci.points+op->first;float r=op->width*.5f;
  if(op->tool==CI_BRUSH){if(op->count==1)ci_segment(px,w,h,p[0],p[0],r,op->color);for(int i=1;i<op->count;i++)ci_segment(px,w,h,p[i-1],p[i],r,op->color);return;}
  if(op->count<2)return;ImVec2 a=p[0],b=p[1];
  if(op->tool==CI_LINE||op->tool==CI_ARROW){ci_segment(px,w,h,a,b,r,op->color);if(op->tool==CI_ARROW){ImVec2 l,rr;ci_arrow_head(a,b,op->width,&l,&rr);ci_segment(px,w,h,b,l,r,op->color);ci_segment(px,w,h,b,rr,r,op->color);}return;}
  if(op->tool==CI_CIRCLE){ci_ellipse(px,w,h,(ImVec2){(a.x+b.x)*.5f,(a.y+b.y)*.5f},(b.x-a.x)*.5f,(b.y-a.y)*.5f,r,op->color,op->fill);return;}
  ImVec2 lo={fminf(a.x,b.x),fminf(a.y,b.y)},hi={fmaxf(a.x,b.x),fmaxf(a.y,b.y)};
  if(op->fill){for(int y=(int)fmaxf(0,floorf(lo.y));y<(int)fminf(h,ceilf(hi.y));y++)for(int x=(int)fmaxf(0,floorf(lo.x));x<(int)fminf(w,ceilf(hi.x));x++)ci_blend(px,w,h,x,y,op->color,1);return;}
  ci_segment(px,w,h,lo,(ImVec2){hi.x,lo.y},r,op->color);ci_segment(px,w,h,(ImVec2){hi.x,lo.y},hi,r,op->color);ci_segment(px,w,h,hi,(ImVec2){lo.x,hi.y},r,op->color);ci_segment(px,w,h,(ImVec2){lo.x,hi.y},lo,r,op->color);
}
// ---- Drawing a stroke on screen, over the preview (at, scale: where the picture's pixel 0,0 is, screen px per pixel).
static void ci_show(ImDrawList* draw,const ci_op* op,ImVec2 at,float scale){
  const ImVec2* p=ci.points+op->first;float t=fmaxf(1,op->width*scale);ImU32 col=op->color|0xff000000u;
  #define CI_S(q) ((ImVec2){at.x+(q).x*scale,at.y+(q).y*scale})
  if(op->tool==CI_BRUSH){if(op->count==1){ImDrawList_AddCircleFilled(draw,CI_S(p[0]),t*.5f,col,16);return;}
    ImVec2 pts[512];for(int i=0;i<op->count;){int n=0;int start=i?i-1:0;for(int k=start;k<op->count&&n<512;k++,n++)pts[n]=CI_S(p[k]);ImDrawList_AddPolyline(draw,pts,n,col,ImDrawFlags_RoundCornersAll,t);i=start+n;if(i>=op->count)break;}
    return;}
  if(op->count<2)return;ImVec2 a=CI_S(p[0]),b=CI_S(p[1]);
  if(op->tool==CI_LINE||op->tool==CI_ARROW){ImDrawList_AddLine(draw,a,b,col,t);if(op->tool==CI_ARROW){ImVec2 l,r;ci_arrow_head(p[0],p[1],op->width,&l,&r);ImDrawList_AddLine(draw,b,CI_S(l),col,t);ImDrawList_AddLine(draw,b,CI_S(r),col,t);}}
  else if(op->tool==CI_CIRCLE){ImVec2 c={(a.x+b.x)*.5f,(a.y+b.y)*.5f},rad={fabsf(b.x-a.x)*.5f,fabsf(b.y-a.y)*.5f};if(op->fill)ImDrawList_AddEllipseFilled(draw,c,rad,col,0,64);else ImDrawList_AddEllipse(draw,c,rad,col,0,64,t);}
  else{ImVec2 lo={fminf(a.x,b.x),fminf(a.y,b.y)},hi={fmaxf(a.x,b.x),fmaxf(a.y,b.y)};if(op->fill)ImDrawList_AddRectFilled(draw,lo,hi,col,0,0);else ImDrawList_AddRect(draw,lo,hi,col,0,0,t);}
  #undef CI_S
}
static void ci_png_append(void* context,void* data,int size){sticker_png_append(context,data,size);}
// The file to send: as picked when nothing was drawn, else the painted picture (NULL when it cannot be made to fit).
static unsigned char* ci_result(size_t* size){
  if(!ci.op_count||!ci.pixels){unsigned char* copy=malloc(ci.raw_size);if(copy){memcpy(copy,ci.raw,ci.raw_size);*size=ci.raw_size;}return copy;}
  uint32_t* work=malloc((size_t)ci.w*ci.h*4);if(!work)return NULL;memcpy(work,ci.pixels,(size_t)ci.w*ci.h*4);
  for(int i=0;i<ci.op_count;i++)ci_paint(work,ci.w,ci.h,&ci.ops[i]);
  int w=ci.w,h=ci.h;unsigned char* out=NULL;
  for(int attempt=0;attempt<5&&!out;attempt++){
    struct{unsigned char* bytes;size_t length,room;bool failed;} file={0};
    bool written=ci.alpha?stbi_write_png_to_func(ci_png_append,&file,w,h,4,work,w*4):stbi_write_jpg_to_func(ci_png_append,&file,w,h,4,work,92);
    if(written&&!file.failed&&file.length<=CHAT_IMAGE_MAX_BYTES){out=file.bytes;*size=file.length;break;}
    free(file.bytes);
    // Too large: three quarters the size, and try again.
    int nw=(int)fmaxf(1,w*.75f),nh=(int)fmaxf(1,h*.75f);uint32_t* smaller=malloc((size_t)(nw+2)*(nh+2)*4);if(!smaller)break;int fw,fh;ci_fit(work,w,h,(nw>nh?nw:nh),smaller,&fw,&fh);free(work);work=smaller;w=fw;h=fh;}
  free(work);return out;
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
// The Image row: a file picked; the prompt opens over the chat it was picked in (owner).
static void chat_image_pick(social_channel channel,social_id target,social_id reply,ImGuiID owner,bool music){
  wchar_t path[1024]={0},filter[256]={0};LocalizeNativeText("TEXT_CHAT_IMAGE_FILE_TYPE",filter,200);size_t index=wcslen(filter)+1;wcscpy(filter+index,L"*.png;*.jpg;*.jpeg;*.gif;*.webp");
  OPENFILENAMEW dlg={0};dlg.lStructSize=sizeof(dlg);dlg.lpstrFile=path;dlg.nMaxFile=1024;dlg.lpstrFilter=filter;dlg.Flags=OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  if(!native_open_file(&dlg))return;
  FILE* f=_wfopen(path,L"rb");if(!f)return;fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
  if(size<=0||size>CHAT_IMAGE_MAX_BYTES){fclose(f);show_toast(LocalizeText("TEXT_CHAT_IMAGE_TOO_LARGE"),true);return;}
  unsigned char* raw=malloc((size_t)size);if(!raw){fclose(f);return;}bool read=fread(raw,1,(size_t)size,f)==(size_t)size;fclose(f);
  bool webp=read&&size>12&&!memcmp(raw,"RIFF",4)&&!memcmp(raw+8,"WEBP",4);
  bool known=read&&size>12&&(!memcmp(raw,"\x89PNG",4)||!memcmp(raw,"\xff\xd8\xff",3)||!memcmp(raw,"GIF8",4)||webp);
  if(!known){free(raw);if(read)show_toast(LocalizeText("TEXT_CHAT_IMAGE_TYPES"),true);return;}
  ci_free();ci.raw=raw;ci.raw_size=(size_t)size;ci.gif=!memcmp(raw,"GIF8",4);ci.alpha=!memcmp(raw,"\x89PNG",4)||ci.gif;
  ci.channel=channel;ci.music=music;ci.target=target;ci.reply=reply;ci.owner=owner;ci.request=true;
  if(!webp){int w=0,h=0,c=0;unsigned char* px=stbi_load_from_memory(raw,(int)size,&w,&h,&c,4);
    if(px&&w>0&&h>0&&w<=16384&&h<=16384){
      // Transparency only when some pixel uses it (a PNG or GIF without any is sent as JPEG once drawn on).
      if(ci.alpha){bool any=false;for(size_t i=0,n=(size_t)w*h;i<n&&!any;i++)any=px[i*4+3]!=255;ci.alpha=any;}
      // Room for the fitted picture (ci_fit rounds its size, so one pixel more each way).
      float fit=fminf(1,(float)CI_WORK/(w>h?w:h));int fw,fh;uint32_t* work=malloc((size_t)(w*fit+2)*(size_t)(h*fit+2)*4);
      if(work){ci_fit((const uint32_t*)px,w,h,CI_WORK,work,&fw,&fh);ci.pixels=work;ci.w=fw;ci.h=fh;ci_fit(work,fw,fh,CI_PREVIEW,ci.preview,&ci.pw,&ci.ph);}}
    stbi_image_free(px);}
}
#else
static void chat_image_pick(social_channel channel,social_id target,social_id reply,ImGuiID owner,bool music){(void)channel;(void)target;(void)reply;(void)owner;(void)music;show_toast(LocalizeText("TEXT_IMAGE_PICKER_IS_CURRENTLY_AVAILABLE_IN_THE_WINDOWS_BUI_F933F8BE"),true);}
#endif
// The prompt, drawn by the chat whose + menu picked the file (owner); true once its picture was sent.
static bool chat_image_prompt(ImGuiID owner){
  if(ci.owner!=owner||!ci.raw)return false;
  const char* title=LocalizeLabel("TEXT_CHAT_IMAGE_SEND");char id[160];snprintf(id,sizeof(id),"%s###chat_image_prompt",title);
  if(ci.request){ci.request=false;igOpenPopup_Str(id,0);}
  ImGuiViewport* view=igGetMainViewport();igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
  bool open=igBeginPopupModal(id,NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);igPopStyleVar(1);
  if(!open){if(!igIsPopupOpen_Str(id,0)&&!ci.request)ci_free();return false;}
  bool sent=false,close=false;float spacing=igGetStyle()->ItemSpacing.x;
  if(ci.pixels){
    // The tools: what a drag draws, filled or not, its colour and size; Undo and Clear.
    static const char* const tool_names[CI_TOOLS]={"TEXT_FOOD_TOOL_BRUSH","TEXT_FOOD_TOOL_LINE","TEXT_CHAT_IMAGE_ARROW","TEXT_FOOD_TOOL_CIRCLE","TEXT_FOOD_TOOL_RECTANGLE"};
    static const char* const tool_hints[CI_TOOLS]={"TEXT_FOOD_TOOL_BRUSH_HINT","TEXT_FOOD_TOOL_LINE_HINT","TEXT_CHAT_IMAGE_ARROW_HINT","TEXT_FOOD_TOOL_RECTANGLE_HINT","TEXT_FOOD_TOOL_RECTANGLE_HINT"};
    for(int t=0;t<CI_TOOLS;t++){if(t)igSameLine(0,spacing);bool on=ci.tool==t;if(on)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonActive]);
      igPushID_Int(t);if(igButton(LocalizeText(tool_names[t]),(ImVec2){0,0}))ci.tool=t;igPopID();if(on)igPopStyleColor(1);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(tool_hints[t]));}
    igSameLine(0,spacing*2);igBeginDisabled(ci.tool!=CI_CIRCLE&&ci.tool!=CI_RECT);igCheckbox(LocalizeLabel("TEXT_CHAT_IMAGE_FILLED"),&ci.fill);igEndDisabled();
    static const uint32_t palette[]={0xff3b3bff,0xff2a9cff,0xff36d6ff,0xff4fd34f,0xffffb03a,0xffd060c0,0xffffffff,0xff000000};
    for(size_t k=0;k<sizeof(palette)/sizeof(*palette);k++){if(k)igSameLine(0,4);igPushID_Int((int)k+100);ImVec2 at;igGetCursorScreenPos(&at);float side=igGetFrameHeight();
      if(igInvisibleButton("##swatch",(ImVec2){side,side},0)){ci.color[0]=(palette[k]&255)/255.f;ci.color[1]=(palette[k]>>8&255)/255.f;ci.color[2]=(palette[k]>>16&255)/255.f;}
      bool chosen=(uint32_t)igColorConvertFloat4ToU32((ImVec4){ci.color[0],ci.color[1],ci.color[2],1})==palette[k];
      ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+side,at.y+side},palette[k],4,0);ImDrawList_AddRect(igGetWindowDrawList(),at,(ImVec2){at.x+side,at.y+side},chosen?0xffffffff:0x80808080,4,0,chosen?2.5f:1);igPopID();}
    igSameLine(0,4);igColorEdit3("##chat_image_color",ci.color,ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_NoLabel);
    igSameLine(0,spacing*2);igSetNextItemWidth(130);igSliderFloat("##chat_image_size",&ci.width,1,40,LocalizeText("TEXT_CHAT_IMAGE_SIZE"),0);
    igSameLine(0,spacing*2);igBeginDisabled(!ci.op_count);if(igButton(LocalizeLabel("TEXT_FOOD_SHAPE_UNDO"),(ImVec2){0,0})||igIsKeyChordPressed_Nil(ImGuiMod_Ctrl|ImGuiKey_Z)){if(ci.op_count){ci.op_count--;ci.point_count=ci.ops[ci.op_count].first;ci.drawing=false;}}
    igSameLine(0,spacing);if(igButton(LocalizeLabel("TEXT_FOOD_SHAPE_CLEAR"),(ImVec2){0,0})){ci.op_count=ci.point_count=0;ci.drawing=false;}igEndDisabled();
    // The picture, as big as the preview allows (and the screen), the strokes over it; a drag draws.
    float scale_fit=fminf(1.25f,fminf((view->WorkSize.x-120)/ci.pw,(view->WorkSize.y-260)/ci.ph));float dw=fmaxf(64,ci.pw*scale_fit),dh=fmaxf(48,ci.ph*scale_fit);
    {ImVec2 room;igGetContentRegionAvail(&room);if(room.x>dw)igSetCursorPosX(igGetCursorPosX()+(room.x-dw)*.5f);}
    ImVec2 at;igGetCursorScreenPos(&at);igInvisibleButton("##chat_image_canvas",(ImVec2){dw,dh},0);bool hot=igIsItemHovered(0),held=igIsItemActive();
    ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+dw,at.y+dh},0xff202020,0,0);
    if(!picture_atlas_draw_cached(draw,ci.preview,ci.pw,ci.ph,at,(ImVec2){at.x+dw,at.y+dh},0,&ci.preview_hash))ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+dw,at.y+dh},0x20ffffff,0,0);
    float scale=dw/ci.w;ImVec2 mouse=igGetIO_Nil()->MousePos;ImVec2 pixel={fminf(fmaxf((mouse.x-at.x)/scale,0),(float)ci.w),fminf(fmaxf((mouse.y-at.y)/scale,0),(float)ci.h)};
    if(hot)igSetMouseCursor(ImGuiMouseCursor_Arrow);
    if(igIsItemActivated()&&ci.op_count<CI_OPS&&ci.point_count+2<CI_POINTS){
      ci_op* op=&ci.ops[ci.op_count++];*op=(ci_op){.tool=ci.tool,.first=ci.point_count,.count=ci.tool==CI_BRUSH?1:2,.color=igColorConvertFloat4ToU32((ImVec4){ci.color[0],ci.color[1],ci.color[2],1}),.width=ci.width/scale,.fill=ci.fill&&(ci.tool==CI_CIRCLE||ci.tool==CI_RECT)};
      ci.points[ci.point_count++]=pixel;if(op->count==2)ci.points[ci.point_count++]=pixel;ci.drawing=true;}
    if(ci.drawing&&ci.op_count){ci_op* op=&ci.ops[ci.op_count-1];
      if(held){if(op->tool==CI_BRUSH){ImVec2 last=ci.points[op->first+op->count-1];float dx=(pixel.x-last.x)*scale,dy=(pixel.y-last.y)*scale;if(dx*dx+dy*dy>=4&&ci.point_count<CI_POINTS){ci.points[ci.point_count++]=pixel;op->count++;}}else ci.points[op->first+1]=pixel;}
      else ci.drawing=false;}
    ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+dw,at.y+dh},true);for(int i=0;i<ci.op_count;i++)ci_show(draw,&ci.ops[i],at,scale);ImDrawList_PopClipRect(draw);
    if(ci.gif&&ci.op_count){ImVec2 window;igGetWindowPos(&window);igPushTextWrapPos(at.x-window.x+dw);igTextColored((ImVec4){1,.78f,.3f,1},"%s",LocalizeText("TEXT_CHAT_IMAGE_GIF_STILL"));igPopTextWrapPos();}
  }else{igPushTextWrapPos(igGetFontSize()*24);igTextDisabled("%s",LocalizeText("TEXT_CHAT_IMAGE_NO_EDIT"));igPopTextWrapPos();}
  // Send and Cancel, centred.
  igSpacing();const char* send=LocalizeLabel("TEXT_SEND_F6F4688F"),*cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(send)+spacing+action_width(cancel));
  if(colored_action(send,true)){size_t size=0;unsigned char* file=ci_result(&size);
    if(!file)show_toast(LocalizeText("TEXT_CHAT_IMAGE_TOO_LARGE"),true);
    else{size_t room=4*(size+2)/3+1;char* encoded=malloc(room);if(encoded){mg_base64_encode(file,size,encoded,room);
        sent=send_chat_command((social_command){.action=ci.music?SOCIAL_MUSIC_CHAT:SOCIAL_SEND_IMAGE,.value=ci.music?9:0,.item_id=ci.target,.channel=ci.channel,.team_id=ci.target,.user_id=ci.target,.asset=encoded,.reply_id=ci.reply});free(encoded);
        if(sent){show_toast(LocalizeText("TEXT_CHAT_IMAGE_SENDING"),false);close=true;}}
      free(file);}}
  igSameLine(0,spacing);if(igButton(cancel,(ImVec2){0,0})||(igIsKeyPressed_Bool(ImGuiKey_Escape,false)&&!ci.drawing))close=true;
  if(close){igCloseCurrentPopup();ci_free();}
  igEndPopup();return sent;
}
