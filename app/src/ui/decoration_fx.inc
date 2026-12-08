/*
 * File:   app/src/ui/decoration_fx.inc
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-01]
 *
 * Notes:
 *  - decoration designs, drawn like the website; items and packs carry creator/sharing for SVIP 3 packs
 */
// Decoration Studio designs (backend decoration_studio.go) drawn by the PC client: artwork layers, particle emitters,
// glow, colour washes and name colours. The website draws the same designs with the same numbers
// (website/public/decoration-fx.mjs): particles are worked out from the time alone, so both show the same thing and
// nothing is kept per profile. Keep the two in step. The one difference: Glow (additive) blending is drawn as a
// normal blend here.
//
// The catalog (every decoration with its design, the packs and the art library) comes from GET /v1/decorations,
// asked again when the snapshot's decoration_revision changes. Artwork comes from /v1/decoration-art?h=<hash> and is
// kept in DFX_ART_CACHE.
#define DFX_COL32(r,g,b,a) (((ImU32)(a)<<24)|((ImU32)(b)<<16)|((ImU32)(g)<<8)|(ImU32)(r))
#define DFX_LAYERS 8
#define DFX_PARTICLES 8
#define DFX_ART_SLOTS 48
#define DFX_ART_SIDE 256
#define DFX_ART_CACHE "app/res/user/cache/decoration-art"
typedef struct dfx_layer{char art[17];float x,y,scale,rot,opacity,speed,amount;int tint,blend,anim;bool behind;}dfx_layer;
// Chain lightning (backend decoration_studio.go DecorationChain).
typedef struct dfx_chain{int target,links,color,glow_color,segments;float distance,chance,rate,hold,width,glow,jag,branch;}dfx_chain;
typedef struct dfx_particle{
  char art[17];int shape,emit,color,color_end,blend,max;
  float rate,life,life_var,speed,speed_var,dir,spread,gravity,drag,size,size_end,size_var,alpha,alpha_end,fade_in,spin,wobble;
  bool outward,behind,has_chain;dfx_chain chain;
}dfx_particle;
typedef struct dfx_design{
  bool base;int glow,background,background2,text,text2,text_glow;float glow_size,glow_pulse,bg_alpha;
  int layer_count,particle_count;dfx_layer layers[DFX_LAYERS];dfx_particle particles[DFX_PARTICLES];
}dfx_design;
typedef struct dfx_item{int id,category,template_id,currency,price,requirement,target,palette[2];unsigned creator;bool available,has_design;char name[161],description[401];dfx_design design;}dfx_item;
typedef struct dfx_pack{int id,items[4],currency,price,requirement,sharing;unsigned creator;bool available;char name[161],description[401];}dfx_pack;
typedef struct dfx_art{char hash[17],name[161];int w,h;long long created;}dfx_art;
static struct{int revision,asked;bool loaded;dfx_item* items;int item_count;dfx_pack* packs;int pack_count;dfx_art* art;int art_count;double failed_at;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job;
#endif
}dfx_cat={.revision=-1,.asked=-1};

static double dfx_num(struct mg_str j,const char* path,double fallback){double v;return mg_json_get_num(j,path,&v)?v:fallback;}
static bool dfx_bool(struct mg_str j,const char* path){bool v=false;mg_json_get_bool(j,path,&v);return v;}
static void dfx_str(struct mg_str j,const char* path,char* out,size_t size){out[0]=0;char* s=mg_json_get_str(j,path);if(s){snprintf(out,size,"%s",s);free(s);}}

static void dfx_parse_design(struct mg_str j,dfx_design* d){
  memset(d,0,sizeof(*d));d->base=dfx_bool(j,"$.base");
  d->glow=(int)dfx_num(j,"$.glow",0);d->glow_size=(float)dfx_num(j,"$.glowSize",0);d->glow_pulse=(float)dfx_num(j,"$.glowPulse",0);
  d->background=(int)dfx_num(j,"$.background",0);d->background2=(int)dfx_num(j,"$.background2",0);d->bg_alpha=(float)dfx_num(j,"$.bgAlpha",0);
  d->text=(int)dfx_num(j,"$.text",0);d->text2=(int)dfx_num(j,"$.text2",0);d->text_glow=(int)dfx_num(j,"$.textGlow",0);
  struct mg_str list=mg_json_get_tok(j,"$.layers"),key,item;int off=0;
  while(list.len&&d->layer_count<DFX_LAYERS&&(off=mg_json_next(list,off,&key,&item))>0){dfx_layer* l=&d->layers[d->layer_count++];
    dfx_str(item,"$.art",l->art,sizeof(l->art));l->x=(float)dfx_num(item,"$.x",0);l->y=(float)dfx_num(item,"$.y",0);l->scale=(float)dfx_num(item,"$.scale",1);l->rot=(float)dfx_num(item,"$.rot",0);
    l->opacity=(float)dfx_num(item,"$.opacity",1);l->tint=(int)dfx_num(item,"$.tint",0);l->blend=(int)dfx_num(item,"$.blend",0);l->anim=(int)dfx_num(item,"$.anim",0);
    l->speed=(float)dfx_num(item,"$.speed",1);l->amount=(float)dfx_num(item,"$.amount",1);l->behind=dfx_bool(item,"$.behind");}
  list=mg_json_get_tok(j,"$.particles");off=0;
  while(list.len&&d->particle_count<DFX_PARTICLES&&(off=mg_json_next(list,off,&key,&item))>0){dfx_particle* p=&d->particles[d->particle_count++];
    p->shape=(int)dfx_num(item,"$.shape",0);dfx_str(item,"$.art",p->art,sizeof(p->art));p->emit=(int)dfx_num(item,"$.emit",0);
    p->rate=(float)dfx_num(item,"$.rate",0);p->life=(float)dfx_num(item,"$.life",1);p->life_var=(float)dfx_num(item,"$.lifeVar",0);
    p->speed=(float)dfx_num(item,"$.speed",0);p->speed_var=(float)dfx_num(item,"$.speedVar",0);p->dir=(float)dfx_num(item,"$.dir",0);p->spread=(float)dfx_num(item,"$.spread",0);
    p->gravity=(float)dfx_num(item,"$.gravity",0);p->drag=(float)dfx_num(item,"$.drag",0);p->size=(float)dfx_num(item,"$.size",1);p->size_end=(float)dfx_num(item,"$.sizeEnd",p->size);
    p->size_var=(float)dfx_num(item,"$.sizeVar",0);p->color=(int)dfx_num(item,"$.color",0);p->color_end=(int)dfx_num(item,"$.colorEnd",0);
    p->alpha=(float)dfx_num(item,"$.alpha",1);p->alpha_end=(float)dfx_num(item,"$.alphaEnd",0);p->fade_in=(float)dfx_num(item,"$.fadeIn",0);
    p->spin=(float)dfx_num(item,"$.spin",0);p->wobble=(float)dfx_num(item,"$.wobble",0);p->blend=(int)dfx_num(item,"$.blend",0);p->max=(int)dfx_num(item,"$.max",1);
    p->outward=dfx_bool(item,"$.outward");p->behind=dfx_bool(item,"$.behind");
    struct mg_str chain=mg_json_get_tok(item,"$.chain");
    if(chain.len&&chain.buf[0]=='{'){dfx_chain* c=&p->chain;p->has_chain=true;c->target=(int)dfx_num(chain,"$.target",-1);c->distance=(float)dfx_num(chain,"$.distance",60);c->links=(int)dfx_num(chain,"$.links",3);
      c->chance=(float)dfx_num(chain,"$.chance",.6);c->rate=(float)dfx_num(chain,"$.rate",4);c->hold=(float)dfx_num(chain,"$.hold",.4);c->width=(float)dfx_num(chain,"$.width",1);c->glow=(float)dfx_num(chain,"$.glow",0);
      c->color=(int)dfx_num(chain,"$.color",0);c->glow_color=(int)dfx_num(chain,"$.glowColor",0);c->jag=(float)dfx_num(chain,"$.jag",.5);c->segments=(int)dfx_num(chain,"$.segments",6);c->branch=(float)dfx_num(chain,"$.branch",0);}}
}
static void dfx_parse_item(struct mg_str item,dfx_item* x){
  memset(x,0,sizeof(*x));x->id=(int)dfx_num(item,"$.id",0);x->category=(int)dfx_num(item,"$.category",1);x->template_id=(int)dfx_num(item,"$.template",0);
  x->currency=(int)dfx_num(item,"$.currency",4);x->price=(int)dfx_num(item,"$.price",0);x->requirement=(int)dfx_num(item,"$.requirement",0);x->target=(int)dfx_num(item,"$.target",0);x->creator=(unsigned)dfx_num(item,"$.creator",0);
  x->palette[0]=(int)dfx_num(item,"$.palette[0]",0);x->palette[1]=(int)dfx_num(item,"$.palette[1]",0);x->available=dfx_bool(item,"$.available");
  dfx_str(item,"$.name",x->name,sizeof(x->name));dfx_str(item,"$.description",x->description,sizeof(x->description));
  struct mg_str design=mg_json_get_tok(item,"$.design");if(design.len&&design.buf[0]=='{'){x->has_design=true;dfx_parse_design(design,&x->design);}
}
static int dfx_count(struct mg_str list){int n=0,off=0;struct mg_str k,v;while(list.len&&(off=mg_json_next(list,off,&k,&v))>0)n++;return n;}
static void dfx_parse_catalog(const char* body,size_t length){
  struct mg_str j=mg_str_n(body,length),k,v;
  struct mg_str items=mg_json_get_tok(j,"$.decorations"),packs=mg_json_get_tok(j,"$.packs"),art=mg_json_get_tok(j,"$.art");
  int ni=dfx_count(items),np=dfx_count(packs),na=dfx_count(art),off;
  dfx_item* xi=ni?calloc((size_t)ni,sizeof(dfx_item)):NULL;dfx_pack* xp=np?calloc((size_t)np,sizeof(dfx_pack)):NULL;dfx_art* xa=na?calloc((size_t)na,sizeof(dfx_art)):NULL;
  if((ni&&!xi)||(np&&!xp)||(na&&!xa)){free(xi);free(xp);free(xa);return;}
  off=0;for(int i=0;i<ni&&(off=mg_json_next(items,off,&k,&v))>0;i++)dfx_parse_item(v,&xi[i]);
  off=0;for(int i=0;i<np&&(off=mg_json_next(packs,off,&k,&v))>0;i++){dfx_pack* p=&xp[i];p->id=(int)dfx_num(v,"$.id",0);p->currency=(int)dfx_num(v,"$.currency",4);p->price=(int)dfx_num(v,"$.price",0);
    p->requirement=(int)dfx_num(v,"$.requirement",0);p->creator=(unsigned)dfx_num(v,"$.creator",0);p->sharing=(int)dfx_num(v,"$.sharing",0);p->available=dfx_bool(v,"$.available");dfx_str(v,"$.name",p->name,sizeof(p->name));dfx_str(v,"$.description",p->description,sizeof(p->description));
    for(int s=0;s<4;s++){char path[16];snprintf(path,sizeof(path),"$.items[%d]",s);p->items[s]=(int)dfx_num(v,path,0);}}
  off=0;for(int i=0;i<na&&(off=mg_json_next(art,off,&k,&v))>0;i++){dfx_art* a=&xa[i];dfx_str(v,"$.hash",a->hash,sizeof(a->hash));dfx_str(v,"$.name",a->name,sizeof(a->name));
    a->w=(int)dfx_num(v,"$.w",0);a->h=(int)dfx_num(v,"$.h",0);a->created=(long long)dfx_num(v,"$.created",0);}
  free(dfx_cat.items);free(dfx_cat.packs);free(dfx_cat.art);
  dfx_cat.items=xi;dfx_cat.item_count=ni;dfx_cat.packs=xp;dfx_cat.pack_count=np;dfx_cat.art=xa;dfx_cat.art_count=na;
  dfx_cat.revision=(int)dfx_num(j,"$.revision",0);dfx_cat.loaded=true;
}
// Once a frame: asks for the catalog when the snapshot's revision moved (or force), and takes the answer in.
static void dfx_sync(int revision,bool force){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  static int frame=-1;if(!force&&frame==igGetFrameCount())return;frame=igGetFrameCount();
  if(dfx_cat.job){
    if(!InterlockedCompareExchange(&dfx_cat.job->done,0,0))return;
    if(dfx_cat.job->status==200&&dfx_cat.job->response)dfx_parse_catalog(dfx_cat.job->response,dfx_cat.job->length);else dfx_cat.failed_at=igGetTime();
    social_https_release(dfx_cat.job);dfx_cat.job=NULL;return;
  }
  if(!force&&(revision==dfx_cat.revision||(revision==dfx_cat.asked&&igGetTime()-dfx_cat.failed_at<30)))return;
  char url[512];if(!social_remote_address(&service,"/v1/decorations",url,sizeof(url)))return;
  dfx_cat.asked=revision;dfx_cat.job=social_https_begin(url,service.session.token,NULL);
#else
  (void)revision;(void)force;
#endif
}
static const dfx_item* dfx_item_by_id(int id){for(int i=0;i<dfx_cat.item_count;i++)if(dfx_cat.items[i].id==id)return &dfx_cat.items[i];return NULL;}
static const dfx_design* dfx_design_of(int id){const dfx_item* x=id?dfx_item_by_id(id):NULL;return x&&x->has_design?&x->design:NULL;}

// ---- Artwork: loaded once from /v1/decoration-art, kept on disk, fitted into DFX_ART_SIDE.
typedef struct dfx_picture{char hash[17],url[512],token[65];volatile long state;double used;int w,h;uint32_t* pixels;}dfx_picture;
static dfx_picture dfx_pictures[DFX_ART_SLOTS];static volatile long dfx_art_loading;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static bool dfx_art_decode(dfx_picture* p,const unsigned char* data,int length){
  int w=0,h=0,c=0;unsigned char* all=stbi_load_from_memory(data,length,&w,&h,&c,4);
  if(!all||w<1||h<1||w>2048||h>2048){stbi_image_free(all);return false;}
  float scale=fminf(1,(float)DFX_ART_SIDE/(w>h?w:h));int ow=(int)fmaxf(1,roundf(w*scale)),oh=(int)fmaxf(1,roundf(h*scale));
  uint32_t* out=malloc((size_t)ow*oh*4);if(!out){stbi_image_free(all);return false;}
  for(int y=0;y<oh;y++){int y0=y*h/oh,y1=(y+1)*h/oh;if(y1<=y0)y1=y0+1;
    for(int x=0;x<ow;x++){int x0=x*w/ow,x1=(x+1)*w/ow;if(x1<=x0)x1=x0+1;unsigned r=0,g=0,b=0,a=0;
      for(int jj=y0;jj<y1;jj++)for(int ii=x0;ii<x1;ii++){const unsigned char* q=all+((size_t)jj*w+ii)*4;r+=q[0]*q[3];g+=q[1]*q[3];b+=q[2]*q[3];a+=q[3];}
      unsigned count=(unsigned)((y1-y0)*(x1-x0));out[y*ow+x]=a?(r/a)|(g/a)<<8|(b/a)<<16|(a/count)<<24:0;}}
  stbi_image_free(all);p->pixels=out;p->w=ow;p->h=oh;return true;
}
static DWORD WINAPI dfx_art_worker(void* arg){
  dfx_picture* p=arg;bool ok=false;char path[96];snprintf(path,sizeof(path),DFX_ART_CACHE "/%s.png",p->hash);
  FILE* f=fopen(path,"rb");
  if(f){fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);if(size>8&&size<=(4<<20)){unsigned char* data=malloc((size_t)size);if(data){if(fread(data,1,(size_t)size,f)==(size_t)size)ok=dfx_art_decode(p,data,(int)size);free(data);}}fclose(f);}
  if(!ok){social_https_job* job=social_https_begin(p->url,p->token,NULL);
    if(job){while(!InterlockedCompareExchange(&job->done,0,0))Sleep(15);
      if(job->status==200&&job->response&&job->length>8&&job->length<=(4u<<20)&&dfx_art_decode(p,(const unsigned char*)job->response,(int)job->length)){
        ok=true;CreateDirectoryA("app/res/user",NULL);CreateDirectoryA("app/res/user/cache",NULL);CreateDirectoryA(DFX_ART_CACHE,NULL);
        char temp[104];snprintf(temp,sizeof(temp),"%s.part",path);FILE* out=fopen(temp,"wb");
        if(out){bool written=fwrite(job->response,1,job->length,out)==job->length;fclose(out);if(!written||!MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING))DeleteFileA(temp);}}
      social_https_release(job);}}
  InterlockedExchange(&p->state,ok?3:4);InterlockedDecrement(&dfx_art_loading);return 0;
}
static void dfx_art_start(dfx_picture* p){
  InterlockedExchange(&p->state,2);InterlockedIncrement(&dfx_art_loading);
  HANDLE thread=CreateThread(NULL,0,dfx_art_worker,p,0,NULL);
  if(thread)CloseHandle(thread);else{InterlockedExchange(&p->state,4);InterlockedDecrement(&dfx_art_loading);}
}
#else
static void dfx_art_start(dfx_picture* p){p->state=4;}
#endif
// The artwork's pixels, loading them when new; NULL until they are there.
static dfx_picture* dfx_art_get(const char* hash){
  static int pumped;double now=igGetTime();
  if(pumped!=igGetFrameCount()){pumped=igGetFrameCount();
    for(int i=0;i<DFX_ART_SLOTS;i++){dfx_picture* p=&dfx_pictures[i];if(p->state==1&&dfx_art_loading<2)dfx_art_start(p);else if(p->state>=3&&now-p->used>120){free(p->pixels);memset(p,0,sizeof(*p));}}}
  if(!hash||strlen(hash)!=16)return NULL;
  dfx_picture* place=NULL;
  for(int i=0;i<DFX_ART_SLOTS;i++){dfx_picture* p=&dfx_pictures[i];
    if(p->state&&!strcmp(p->hash,hash)){p->used=now;return p->state==3?p:NULL;}
    if(!p->state&&(!place||place->state))place=p;else if(p->state>=3&&now-p->used>3&&(!place||(place->state&&p->used<place->used)))place=p;}
  if(!place)return NULL;
  char path[64];snprintf(path,sizeof(path),"/v1/decoration-art?h=%s",hash);
  free(place->pixels);memset(place,0,sizeof(*place));if(!social_remote_address(&service,path,place->url,sizeof(place->url)))return NULL;
  snprintf(place->hash,sizeof(place->hash),"%s",hash);snprintf(place->token,sizeof(place->token),"%s",service.session.token);place->used=now;place->state=1;
  return NULL;
}

// ---- The numbers both clients share.
static uint32_t dfx_seed(int e,int s,int c,int k){return ((uint32_t)(e+1)*0x9e3779b1u)^((uint32_t)(s+1)*0x85ebca77u)^((uint32_t)(c+1)*0xc2b2ae3du)^((uint32_t)(k+1)*0x27d4eb2fu);}
static double dfx_mix(uint32_t h){h=(h^(h>>16))*0x7feb352du;h=(h^(h>>15))*0x846ca68bu;return (double)(h^(h>>16))/4294967296.0;}
static void dfx_rgb(int c,float out[3]){unsigned v=c>=1&&c<=0x1000000?(unsigned)c-1:0xffffffu;out[0]=(float)(v>>16&255);out[1]=(float)(v>>8&255);out[2]=(float)(v&255);}
static ImU32 dfx_col(const float rgb[3],float alpha){int a=(int)(fmaxf(0,fminf(1,alpha))*255+.5f);return DFX_COL32((int)rgb[0],(int)rgb[1],(int)rgb[2],a);}
static ImU32 dfx_color(int c,float alpha){float rgb[3];dfx_rgb(c,rgb);return dfx_col(rgb,alpha);}
typedef struct dfx_box{float cx,cy,hw,hh,r;}dfx_box;

static void dfx_quad(ImDrawList* draw,const dfx_picture* pic,ImVec2 c,float w,float h,float rot,ImU32 color){
  float cs=cosf(rot),sn=sinf(rot),hx=w*.5f,hy=h*.5f;ImVec2 q[4];const float sx[4]={-1,1,1,-1},sy[4]={-1,-1,1,1};
  for(int i=0;i<4;i++){float x=sx[i]*hx,y=sy[i]*hy;q[i]=(ImVec2){c.x+x*cs-y*sn,c.y+x*sn+y*cs};}
  picture_atlas_draw_quad(draw,pic->pixels,pic->w,pic->h,q[0],q[1],q[2],q[3],color);
}
static void dfx_shape(ImDrawList* draw,const dfx_particle* p,ImVec2 at,float size,float rot,float dir,ImU32 ink,const float rgb[3],float alpha){
  float cs=cosf(rot),sn=sinf(rot);
  switch(p->shape){
    case 1:{ImVec2 pts[10];for(int i=0;i<10;i++){float a=-1.5707963f+i*.62831853f+rot,r=i&1?size*.45f:size;pts[i]=(ImVec2){at.x+cosf(a)*r,at.y+sinf(a)*r};}
      for(int i=0;i<10;i++)ImDrawList_AddTriangleFilled(draw,at,pts[i],pts[(i+1)%10],ink);break;}
    case 2:{float l=size*1.5f,dx=cosf(dir)*l,dy=sinf(dir)*l;ImDrawList_AddLine(draw,(ImVec2){at.x-dx,at.y-dy},(ImVec2){at.x+dx,at.y+dy},ink,fmaxf(1,size*.5f));break;}
    case 3:ImDrawList_AddCircle(draw,at,size,ink,0,fmaxf(1,size*.3f));break;
    case 4:{float r=size*.5f;ImVec2 l={at.x+(-r*.9f)*cs-(-r*.35f)*sn,at.y+(-r*.9f)*sn+(-r*.35f)*cs},rr={at.x+(r*.9f)*cs-(-r*.35f)*sn,at.y+(r*.9f)*sn+(-r*.35f)*cs};
      ImDrawList_AddCircleFilled(draw,l,r,ink,0);ImDrawList_AddCircleFilled(draw,rr,r,ink,0);
      ImVec2 a={at.x+(-size*1.35f)*cs-(-size*.05f)*sn,at.y+(-size*1.35f)*sn+(-size*.05f)*cs},b={at.x+(size*1.35f)*cs-(-size*.05f)*sn,at.y+(size*1.35f)*sn+(-size*.05f)*cs},c={at.x-(size*.9f)*sn,at.y+(size*.9f)*cs};
      ImDrawList_AddTriangleFilled(draw,a,b,c,ink);break;}
    case 5:case 7:{float k=p->shape==5?.8f:1;ImVec2 q[4];
      for(int i=0;i<4;i++){float a=rot+(p->shape==5?.7853982f:0)+i*1.5707963f,r=p->shape==5?size*k*1.41421f:(i&1?size*.65f:size);q[i]=(ImVec2){at.x+cosf(a-(p->shape==7?1.5707963f:0))*r,at.y+sinf(a-(p->shape==7?1.5707963f:0))*r};}
      ImDrawList_AddQuadFilled(draw,q[0],q[1],q[2],q[3],ink);break;}
    case 6:{dfx_picture* pic=dfx_art_get(p->art);if(pic){float m=(float)(pic->w>pic->h?pic->w:pic->h),k=size*2/m;
      float tint[3]={255,255,255};if(p->color)memcpy(tint,rgb,sizeof(tint));dfx_quad(draw,pic,at,pic->w*k,pic->h*k,rot,dfx_col(tint,alpha));}break;}
    case 8:for(int i=0;i<3;i++){float a=rot+i*1.0471976f;ImDrawList_AddLine(draw,(ImVec2){at.x-cosf(a)*size,at.y-sinf(a)*size},(ImVec2){at.x+cosf(a)*size,at.y+sinf(a)*size},ink,fmaxf(1,size*.18f));}break;
    default:ImDrawList_AddCircleFilled(draw,at,size,ink,0);
  }
}
// Every particle of emitter e alive at time t (decoration-fx.mjs particlesAt), at most cap, into out.
#define DFX_MAX_POINTS 200
typedef struct dfx_pt{double x,y;float size,rot,dir,a,rgb[3];}dfx_pt;
static int dfx_particles_at(const dfx_particle* p,int e,dfx_box box,double t,bool round,dfx_pt* out,int cap){
  int count=0;if(!(p->rate>0))return 0;
  double life=fmax(.1,p->life);int n=(int)fmin(fmax(1,p->max),ceil(p->rate*life));double period=n/(double)p->rate,S=fmin(2.5,fmin(box.hw,box.hh)/50);
  float c0[3],c1[3];dfx_rgb(p->color,c0);dfx_rgb(p->color_end?p->color_end:p->color,c1);
  for(int k=0;k<n&&count<cap;k++){
    double local=t-k/(double)p->rate;if(local<0)continue;int cycle=(int)floor(local/period);double age=local-cycle*period;
    #define FXR(i) dfx_mix(dfx_seed(e,k,cycle,i))
    double lk=fmin(period,life*(1-p->life_var*FXR(1)));if(age>lk)continue;double u=age/lk,a0=FXR(2)*6.283185307179586;
    double ox,oy;
    switch(p->emit){
      case 0:if(round){ox=box.cx+cos(a0)*box.r;oy=box.cy+sin(a0)*box.r;}else{double w=box.hw*2,h=box.hh*2,d=FXR(2)*(w+h)*2;
        if(d<w){ox=box.cx-box.hw+d;oy=box.cy-box.hh;}else if(d<w+h){ox=box.cx+box.hw;oy=box.cy-box.hh+(d-w);}else if(d<2*w+h){ox=box.cx+box.hw-(d-w-h);oy=box.cy+box.hh;}else{ox=box.cx-box.hw;oy=box.cy+box.hh-(d-2*w-h);}}break;
      case 1:if(round){double d=sqrt(FXR(3))*box.r;ox=box.cx+cos(a0)*d;oy=box.cy+sin(a0)*d;}else{ox=box.cx+(FXR(2)*2-1)*box.hw;oy=box.cy+(FXR(3)*2-1)*box.hh;}break;
      case 2:ox=box.cx;oy=box.cy;break;
      case 3:ox=box.cx+(FXR(2)*2-1)*box.hw;oy=box.cy-box.hh;break;
      case 4:ox=box.cx+(FXR(2)*2-1)*box.hw;oy=box.cy+box.hh;break;
      case 5:ox=FXR(3)<.5?box.cx-box.hw:box.cx+box.hw;oy=box.cy+(FXR(2)*2-1)*box.hh;break;
      default:{double m=fmin(box.hw,box.hh),rad=round?box.r:m,a=a0+age*p->speed*S/fmax(1,rad)*(FXR(5)<.5?1:-1);
        ox=box.cx+cos(a)*rad*(round?1:box.hw/m);oy=box.cy+sin(a)*rad*(round?1:box.hh/m);}
    }
    double x=ox,y=oy,dir=0;
    if(p->emit!=6){
      double base=p->outward?atan2(oy-box.cy,ox-box.cx):p->dir*3.141592653589793/180;
      dir=base+(FXR(4)-.5)*p->spread*3.141592653589793/180;
      double speed=p->speed*(1-p->speed_var*FXR(5))*S,travel=p->drag>0?(1-exp(-p->drag*age))/p->drag:age;
      x+=cos(dir)*speed*travel;y+=sin(dir)*speed*travel+.5*p->gravity*S*age*age;
    }
    if(p->wobble)x+=sin(age*6+FXR(6)*6.2832)*p->wobble*S*.5;
    double size=(p->size+(p->size_end-p->size)*u)*(1-p->size_var*FXR(7))*S;
    double alpha=p->alpha+(p->alpha_end-p->alpha)*u;if(p->fade_in>0&&u<p->fade_in)alpha*=u/p->fade_in;
    double rot=(FXR(8)*360+p->spin*age)*3.141592653589793/180;
    #undef FXR
    float rgb[3]={(float)(int)(c0[0]+(c1[0]-c0[0])*u),(float)(int)(c0[1]+(c1[1]-c0[1])*u),(float)(int)(c0[2]+(c1[2]-c0[2])*u)};
    float a=(float)fmax(0,fmin(1,alpha));if(p->blend)a=fminf(1,a*1.15f);
    dfx_pt* q=&out[count++];q->x=x;q->y=y;q->size=(float)size;q->rot=(float)rot;q->dir=(float)dir;q->a=a;memcpy(q->rgb,rgb,sizeof(rgb));
  }
  return count;
}
// Chain lightning (decoration-fx.mjs boltsAt): each bolt's points (segments+1, then a branch of 4 or none) at time t.
#define DFX_MAX_BOLT 17
typedef struct dfx_bolt{double pts[DFX_MAX_BOLT][2],branch[4][2];int n;bool has_branch;float alpha;}dfx_bolt;
static int dfx_bolts_at(const dfx_chain* c,int e,const dfx_pt* src,int ns,const dfx_pt* dst,int nd,bool same,double t,double S,dfx_bolt* out,int cap){
  double rate=c->rate>0?c->rate:4,hold=c->hold>0?c->hold:.4;int tick=(int)floor(t*rate);double phase=t*rate-tick;if(phase>hold)return 0;
  double fade=1-phase/hold,reach=(c->distance>0?c->distance:60)*S;int limit=c->links>0?c->links:3,E=e+100,links=0;
  for(int i=0;i<ns&&links<limit&&links<cap;i++){
    if(dfx_mix(dfx_seed(E,i,tick,20))>=c->chance)continue;
    int best=-1;double bd=reach*reach;
    for(int j=0;j<nd;j++){if(same&&j==i)continue;double dx=dst[j].x-src[i].x,dy=dst[j].y-src[i].y,d=dx*dx+dy*dy;if(d<=bd){bd=d;best=j;}}
    if(best<0)continue;
    dfx_bolt* b=&out[links++];int n=c->segments<2?2:c->segments>16?16:c->segments;double ax=src[i].x,ay=src[i].y,dx=dst[best].x-ax,dy=dst[best].y-ay,len=hypot(dx,dy);if(len==0)len=1;
    double nx=-dy/len,ny=dx/len,jag=c->jag*len*.35;b->n=n+1;b->alpha=(float)fade;b->pts[0][0]=ax;b->pts[0][1]=ay;
    for(int s=1;s<n;s++){double off=(dfx_mix(dfx_seed(E,i*64+best%64,tick,30+s))-.5)*2*jag;b->pts[s][0]=ax+dx*s/n+nx*off;b->pts[s][1]=ay+dy*s/n+ny*off;}
    b->pts[n][0]=dst[best].x;b->pts[n][1]=dst[best].y;b->has_branch=false;
    if(dfx_mix(dfx_seed(E,i,tick,60))<c->branch){int k=1+(int)floor(dfx_mix(dfx_seed(E,i,tick,61))*(n-1));double ox=b->pts[k][0],oy=b->pts[k][1],ang=atan2(dy,dx)+(dfx_mix(dfx_seed(E,i,tick,62))-.5)*2.2,bl=len*.35;
      b->has_branch=true;b->branch[0][0]=ox;b->branch[0][1]=oy;
      for(int s=1;s<=3;s++){double off=(dfx_mix(dfx_seed(E,i,tick,62+s))-.5)*jag*.6;b->branch[s][0]=ox+cos(ang)*bl*s/3-sin(ang)*off;b->branch[s][1]=oy+sin(ang)*bl*s/3+cos(ang)*off;}}
  }
  return links;
}
static void dfx_polyline(ImDrawList* draw,const double (*pts)[2],int n,ImU32 ink,float width){
  ImVec2 v[DFX_MAX_BOLT];for(int i=0;i<n&&i<DFX_MAX_BOLT;i++)v[i]=(ImVec2){(float)pts[i][0],(float)pts[i][1]};
  ImDrawList_AddPolyline(draw,v,n,ink,0,width);
}
static void dfx_bolts_draw(ImDrawList* draw,const dfx_chain* c,const dfx_bolt* bolts,int count,double S){
  int color=c->color?c->color:0x1000000,glow=c->glow_color?c->glow_color:color;float width=(float)fmax(.6,(c->width>0?c->width:1)*S);
  for(int i=0;i<count;i++){const dfx_bolt* b=&bolts[i];
    for(int pass=0;pass<2;pass++){const double (*pts)[2]=pass?b->branch:b->pts;int n=pass?4:b->n;float thin=pass?.6f:1;if(pass&&!b->has_branch)continue;
      // The glow as wide faint lines under the core.
      if(c->glow>0)for(int g=3;g>=1;g--)dfx_polyline(draw,pts,n,dfx_color(glow,b->alpha*.16f),(float)((c->width+c->glow*.35*g)*S)*thin);
      dfx_polyline(draw,pts,n,dfx_color(color,b->alpha),width*thin);}}
}
// One layer at time t (decoration-fx.mjs layerAt).
static void dfx_layer_draw(ImDrawList* draw,const dfx_layer* l,dfx_box box,double t){
  dfx_picture* pic=dfx_art_get(l->art);if(!pic)return;
  double base=fmin(box.hw,box.hh)*2,s=l->speed,A=l->amount;double x=box.cx+l->x*box.hw,y=box.cy+l->y*box.hh,scale=l->scale,rot=l->rot,opacity=l->opacity;
  switch(l->anim){
    case 1:rot+=t*s*60;break;
    case 2:scale*=1+.15*A*sin(t*s*6.283185307179586);break;
    case 3:y+=sin(t*s*6.283185307179586)*.08*A*base;break;
    case 4:opacity*=1-A*.5*(.5+.5*sin(t*s*17)*sin(t*s*7.3));break;
    case 5:rot+=sin(t*s*6.283185307179586)*20*A;break;
    case 6:{double a=t*s*3.141592653589793;x+=cos(a)*A*box.hw;y+=sin(a)*A*box.hh;break;}
  }
  double aspect=(double)pic->w/pic->h,side=scale*base,w=aspect>=1?side:side*aspect,h=aspect>=1?side/aspect:side;
  float tint[3]={255,255,255};if(l->tint)dfx_rgb(l->tint,tint);
  dfx_quad(draw,pic,(ImVec2){(float)x,(float)y},(float)w,(float)h,(float)(rot*3.141592653589793/180),dfx_col(tint,(float)fmax(0,fmin(1,opacity))));
}
// Draws a design (kind: 1 avatar, 2 card, 3 name, 4 profile) into box: the part behind the content, or the rest.
static void dfx_draw_at(ImDrawList* draw,const dfx_design* d,dfx_box box,int kind,bool behind,double t){
  if(!d)return;bool round=kind==1;float S=fminf(2.5f,fminf(box.hw,box.hh)/50);
  ImVec2 lo={box.cx-box.hw,box.cy-box.hh},hi={box.cx+box.hw,box.cy+box.hh};
  if(behind){
    if(d->background&&d->bg_alpha>0&&!round){ImU32 a=dfx_color(d->background,d->bg_alpha),b=dfx_color(d->background2?d->background2:d->background,d->bg_alpha);ImDrawList_AddRectFilledMultiColor(draw,lo,hi,a,a,b,b);}
    if(d->glow&&d->glow_size>0){float pulse=1-d->glow_pulse*(.5f+.5f*sinf((float)t*2.4f)),size=d->glow_size*S;const int steps=8;
      for(int i=0;i<steps;i++){float f=(i+.5f)/steps,alpha=.7f*pulse*(1-f)*(1-f);
        if(round)ImDrawList_AddCircle(draw,(ImVec2){box.cx,box.cy},box.r*.92f+size*f,dfx_color(d->glow,alpha),0,fmaxf(1,size/steps+1));
        else{float g=size*f*.5f;ImDrawList_AddRect(draw,(ImVec2){lo.x-g,lo.y-g},(ImVec2){hi.x+g,hi.y+g},dfx_color(d->glow,alpha*.8f),4+g,0,fmaxf(1,size/steps+1));}}}
  }
  for(int i=0;i<d->layer_count;i++)if(d->layers[i].behind==behind)dfx_layer_draw(draw,&d->layers[i],box,t);
  static dfx_pt points[DFX_PARTICLES][DFX_MAX_POINTS];int counts[DFX_PARTICLES]={0};
  for(int i=0;i<d->particle_count;i++)counts[i]=dfx_particles_at(&d->particles[i],i,box,t,round,points[i],DFX_MAX_POINTS);
  for(int i=0;i<d->particle_count;i++){const dfx_particle* p=&d->particles[i];if(p->behind!=behind)continue;
    for(int k=0;k<counts[i];k++){const dfx_pt* q=&points[i][k];if(q->a<=0)continue;dfx_shape(draw,p,(ImVec2){(float)q->x,(float)q->y},q->size,q->rot,q->dir,dfx_col(q->rgb,q->a),q->rgb,q->a);}}
  for(int i=0;i<d->particle_count;i++){const dfx_particle* p=&d->particles[i];if(!p->has_chain||p->behind!=behind)continue;
    int target=p->chain.target>=0&&p->chain.target<d->particle_count?p->chain.target:i;dfx_bolt bolts[40];
    int n=dfx_bolts_at(&p->chain,i,points[i],counts[i],points[target],counts[target],target==i,t,S,bolts,40);dfx_bolts_draw(draw,&p->chain,bolts,n,S);}
}
// Tests fix the time to compare pictures (negative: the real time).
static double dfx_time_override=-1;
static void dfx_draw(ImDrawList* draw,const dfx_design* d,dfx_box box,int kind,bool behind){dfx_draw_at(draw,d,box,kind,behind,dfx_time_override>=0?dfx_time_override:igGetTime());}
// The hooks the profile drawing calls (social_ui.c): a design over an avatar, a card, a profile, and a name's colour.
static void dfx_avatar(ImDrawList* draw,ImVec2 center,float radius,int id,bool behind){const dfx_design* d=dfx_design_of(id);if(d)dfx_draw(draw,d,(dfx_box){center.x,center.y,radius,radius,radius},1,behind);}
static void dfx_panel(ImDrawList* draw,ImVec2 lo,ImVec2 hi,int id,int kind,bool behind){
  const dfx_design* d=dfx_design_of(id);if(!d||hi.x<=lo.x||hi.y<=lo.y)return;
  ImDrawList_PushClipRect(draw,(ImVec2){lo.x-24,lo.y-24},(ImVec2){hi.x+24,hi.y+24},true);
  dfx_draw(draw,d,(dfx_box){(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f,(hi.x-lo.x)*.5f,(hi.y-lo.y)*.5f,fminf(hi.x-lo.x,hi.y-lo.y)*.5f},kind,behind);
  ImDrawList_PopClipRect(draw);
}
// A profile effect over the whole profile window (user, 2026-11-28: not only its banner). The wash, glow and back
// layers go under everything in the window; the particles and front layers go over its cards, on the foreground,
// while the window is the one in front and no popup is open (else under the cards, so they never cover another window).
static void dfx_profile_window(int id){
  const dfx_design* d=dfx_design_of(id);if(!d)return;
  ImGuiWindow* root=igGetCurrentWindow()->RootWindow;if(!root)return;
  ImVec2 lo={root->InnerRect.Min.x+2,root->InnerRect.Min.y+2},hi={root->InnerRect.Max.x-2,root->InnerRect.Max.y-2};
  if(hi.x-lo.x<40||hi.y-lo.y<40)return;
  dfx_panel(root->DrawList,lo,hi,id,4,true);
  bool front=igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&!igIsPopupOpen_Str("",ImGuiPopupFlags_AnyPopup);
  ImDrawList* over=front?igGetForegroundDrawList_WindowPtr(root):root->DrawList;
  ImDrawList_PushClipRect(over,lo,hi,false);dfx_panel(over,lo,hi,id,4,false);ImDrawList_PopClipRect(over);
}
// A template is drawn under a design only when its Base is on (name fonts always keep their font).
static int dfx_template(int id,int variant){const dfx_design* d=dfx_design_of(id);return d&&!d->base?0:variant;}
// The name's colour for a design (fallback when it has none) and its glow, drawn first.
static ImU32 dfx_name_color(int id,ImU32 fallback){const dfx_design* d=dfx_design_of(id);return d&&d->text?dfx_color(d->text,1):fallback;}
static void dfx_name_glow(ImDrawList* draw,ImFont* font,float size,ImVec2 at,const char* text,int id){
  const dfx_design* d=dfx_design_of(id);if(!d||!d->text_glow)return;
  for(int i=0;i<8;i++){float a=i*.7853982f;ImDrawList_AddText_FontPtr(draw,font,size,(ImVec2){at.x+cosf(a)*1.6f,at.y+sinf(a)*1.6f},dfx_color(d->text_glow,.35f),text,NULL,0,NULL);}
}
