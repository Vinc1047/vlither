#include <time.h>
#include "seasonal_theme.h"
// Local, versioned theme preferences; independent of account and gameplay settings.
#define SOCIAL_THEME_STOPS 64
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;} social_theme_config_v1;
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;} social_theme_config_v2;
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;} social_theme_config_v3;
// Version 4: a colour effect (an accent or an animation, see background_fx.h) over the background.
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;background_fx fx;} social_theme_config_v4;
// Version 5: the Blob animation's settings.
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;background_fx fx;background_blob blob;} social_theme_config_v5;
// Version 6: the Galaxy animation's settings.
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;background_fx fx;background_blob blob;background_galaxy galaxy;} social_theme_config_v6;
// Version 7: how the cursor stirs the Galaxy.
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;background_fx fx;background_blob blob;background_galaxy galaxy;background_smoke smoke;} social_theme_config_v7;
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;background_fx fx;background_blob blob;background_galaxy galaxy;background_smoke smoke;seasonal_theme_v1 special;} social_theme_config_v8;
// Version 9: automatic calendar (twelve entities). Version 10: spider eggs, surfers and holiday weeks.
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;background_fx fx;background_blob blob;background_galaxy galaxy;background_smoke smoke;seasonal_theme_v9 special;} social_theme_config_v9;
typedef struct {unsigned version;int mode,count;ImVec4 background,button,highlight,text,stops[SOCIAL_THEME_STOPS];bool vertical;float zoom,pan_x,pan_y;ImVec4 controls;float edge_space;background_fx fx;background_blob blob;background_galaxy galaxy;background_smoke smoke;seasonal_theme special;} social_theme_config;
_Static_assert(offsetof(social_theme_config,special)==sizeof(social_theme_config_v7),"Theme v7 migration must preserve its entire prefix");
_Static_assert(offsetof(social_theme_config,special)+sizeof(seasonal_theme_v1)==sizeof(social_theme_config_v8),"Theme v8 migration must preserve manual seasonal preferences");
_Static_assert(offsetof(social_theme_config_v9,special)==offsetof(social_theme_config,special),"Theme v9 migration copies the same prefix");
float social_edge_space=8;
static social_theme_config social_theme,social_theme_draft;
static bool social_theme_loaded,social_theme_open;static unsigned social_theme_image_revision;
static unsigned char* social_theme_image;static int social_theme_image_w,social_theme_image_h;
static unsigned char* social_theme_draft_image;static int social_theme_draft_w,social_theme_draft_h;
static uint32_t social_theme_pixels[512*320];static uint64_t social_theme_hash;
static ImVec4 theme_rgb(unsigned rgb){return (ImVec4){(rgb>>16&255)/255.f,(rgb>>8&255)/255.f,(rgb&255)/255.f,1};}
static social_theme_config theme_defaults(void){social_theme_config c={.version=3,.edge_space=8,.mode=1,.count=2,.background={25/255.f,28/255.f,33/255.f,1},.button={36/255.f,41/255.f,46/255.f,1},.highlight={29/255.f,95/255.f,168/255.f,1},.text={1,1,1,1},.controls={36/255.f,41/255.f,46/255.f,1},.zoom=1,.pan_x=.5f,.pan_y=.5f};c.stops[0]=c.background;c.stops[1]=theme_rgb(0x203d61);c.version=10;c.special=seasonal_default();background_fx_theme_default(&c.fx);background_blob_theme_default(&c.blob);background_galaxy_default(&c.galaxy);background_smoke_default(&c.smoke);return c;}
static bool theme_valid(const social_theme_config* c){if(c->version!=10||!seasonal_valid(&c->special)||!background_smoke_valid(&c->smoke)||!background_fx_valid(&c->fx)||!background_blob_valid(&c->blob)||!background_galaxy_valid(&c->galaxy)||!isfinite(c->edge_space)||c->edge_space<8||c->edge_space>40||c->mode<0||c->mode>2||c->count<2||c->count>SOCIAL_THEME_STOPS||!isfinite(c->zoom)||c->zoom<1||c->zoom>8||!isfinite(c->pan_x)||!isfinite(c->pan_y)||c->pan_x<0||c->pan_x>1||c->pan_y<0||c->pan_y>1)return false;const ImVec4* colors[]={&c->background,&c->button,&c->highlight,&c->text,&c->controls};for(int i=0;i<5+c->count;i++){const float* v=(const float*)(i<5?colors[i]:&c->stops[i-5]);for(int j=0;j<4;j++)if(!isfinite(v[j])||v[j]<0||v[j]>1)return false;}return true;}
static void theme_render_image(const social_theme_config* c,const unsigned char* image,int w,int h,uint32_t* out){
 if(!image||w<1||h<1)return;float cw=fminf(w,h*1.6f)/c->zoom,ch=cw/1.6f,cx=cw*.5f+(w-cw)*c->pan_x,cy=ch*.5f+(h-ch)*c->pan_y;
 for(int y=0;y<320;y++)for(int x=0;x<512;x++){int sx=(int)(cx+(x/511.f-.5f)*cw),sy=(int)(cy+(y/319.f-.5f)*ch);sx=sx<0?0:sx>=w?w-1:sx;sy=sy<0?0:sy>=h?h-1:sy;uint32_t pixel;memcpy(&pixel,image+4*((size_t)sy*w+sx),4);out[y*512+x]=pixel|0xff000000;}
}
static void theme_load(void){if(social_theme_loaded)return;social_theme_loaded=true;social_theme=theme_defaults();FILE* f=userdata_fopen("social-theme.cfg","rb");if(f){social_theme_config c;if(fread(&c,1,sizeof(c),f)==sizeof(c)&&theme_valid(&c))social_theme=c;else{
  // An older version: what it has over the defaults, which give it what came later.
  rewind(f);social_theme_config_v9 old={0};size_t got=fread(&old,1,sizeof(old),f);c=theme_defaults();
  // Version 9 keeps its prefix; its twelve counts and calendar fields move into the larger seasonal block.
  if(got==sizeof(old)&&old.version==9){memcpy(&c,&old,offsetof(social_theme_config_v9,special));c.special.theme=old.special.theme;c.special.motion=old.special.motion;c.special.decorations=old.special.decorations;c.special.speed=old.special.speed;for(int i=0;i<SPECIAL_ENTITIES_LEGACY;i++)c.special.count[i]=old.special.count[i];c.special.automatic=old.special.automatic;c.special.hemisphere=old.special.hemisphere;}
  else if(got>=sizeof(social_theme_config_v8)&&old.version==8)memcpy(&c,&old,sizeof(social_theme_config_v8));
  else if(got>=sizeof(social_theme_config_v7)&&old.version==7)memcpy(&c,&old,sizeof(social_theme_config_v7));
  else if(got>=sizeof(social_theme_config_v6)&&old.version==6)memcpy(&c,&old,sizeof(social_theme_config_v6));
  else if(got>=sizeof(social_theme_config_v5)&&old.version==5)memcpy(&c,&old,sizeof(social_theme_config_v5));
  else if(got>=sizeof(social_theme_config_v4)&&old.version==4)memcpy(&c,&old,sizeof(social_theme_config_v4));
  else if(got>=sizeof(social_theme_config_v3)&&old.version==3)memcpy(&c,&old,sizeof(social_theme_config_v3));
  else if(got>=sizeof(social_theme_config_v2)&&old.version==2)memcpy(&c,&old,sizeof(social_theme_config_v2));
  else if(got>=sizeof(social_theme_config_v1)&&old.version==1)memcpy(&c,&old,sizeof(social_theme_config_v1));
  c.version=10;if(old.version>=1&&old.version<=9&&theme_valid(&c))social_theme=c;}fclose(f);}social_edge_space=social_theme.edge_space;f=userdata_fopen("social-theme.png","rb");if(f){int channels,w,h;if(stbi_info_from_file(f,&w,&h,&channels)&&w>0&&h>0&&w<=8192&&h<=8192&&(int64_t)w*h<=16777216){rewind(f);social_theme_image=stbi_load_from_file(f,&social_theme_image_w,&social_theme_image_h,&channels,4);}fclose(f);}theme_render_image(&social_theme,social_theme_image,social_theme_image_w,social_theme_image_h,social_theme_pixels);}
static bool theme_replace_file(const char* temporary,const char* path){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 return MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 return rename(temporary,path)==0;
#endif
}
static bool theme_save_config(const social_theme_config* c){char path[USERDATA_PATH_MAX],tmp[USERDATA_PATH_MAX];if(!userdata_path(path,sizeof(path),"social-theme.cfg")||!userdata_path(tmp,sizeof(tmp),"social-theme.cfg.tmp"))return false;FILE* f=fopen(tmp,"wb");if(!f)return false;bool ok=fwrite(c,1,sizeof(*c),f)==sizeof(*c);ok=fclose(f)==0&&ok;return ok&&theme_replace_file(tmp,path);}
static ImVec4 theme_mix(ImVec4 a,ImVec4 b,float t){return (ImVec4){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};}
static seasonal_theme seasonal_active;
static int seasonal_local_south(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 char country[4]={0};GetLocaleInfoA(LOCALE_USER_DEFAULT,LOCALE_SISO3166CTRYNAME,country,sizeof(country));return seasonal_southern_country(country);
#else
 const char* locale=getenv("LC_ALL");if(!locale||!*locale)locale=getenv("LANG");const char* region=locale?strchr(locale,'_'):NULL;return region&&seasonal_southern_country(region+1);
#endif
}
static seasonal_theme seasonal_resolve(const seasonal_theme* source){seasonal_theme c=*source;if(c.automatic){time_t now=time(NULL);struct tm* local=localtime(&now);if(local)c.theme=seasonal_for_date(local->tm_year+1900,local->tm_mon+1,local->tm_mday,c.hemisphere==2||(c.hemisphere==0&&seasonal_local_south()));}return c;}
static int social_theme_depth;
static seasonal_rect seasonal_buttons[256];
static int seasonal_button_count,seasonal_button_frame=-1,seasonal_spider_frame=-1;
// Clickable decorations. Props (pumpkins, eggs, spider egg sacs) sit on window edges and keep their lifecycle per
// window ID and slot; creatures roam the whole screen. Hit targets use this frame's clipped positions.
typedef struct {uint64_t key;int frame;seasonal_life life;} seasonal_prop;
typedef struct {ImVec2 p;seasonal_life* life;} seasonal_hit;
typedef struct {seasonal_creature c;float ttl;int fleeing;} seasonal_loose;
static seasonal_prop seasonal_props[192];
static seasonal_hit seasonal_hits[256];
static int seasonal_hit_count,seasonal_hit_frame=-1;
static seasonal_creature seasonal_spiders[6],seasonal_bunnies[6],seasonal_surfers[4];
static int seasonal_spider_count,seasonal_bunny_count,seasonal_surfer_count,seasonal_loose_count,seasonal_scared,seasonal_last_theme=-1;
static seasonal_loose seasonal_loose_list[24];
static double seasonal_last_kill=-1e9;
static social_theme_config theme_effective(const social_theme_config* source){social_theme_config c=*source;c.special=seasonal_resolve(&source->special);if(c.special.theme){const unsigned* p=seasonal_palettes[c.special.theme];c.mode=1;c.count=2;c.background=theme_rgb(p[0]);c.stops[0]=c.background;c.stops[1]=theme_rgb(p[1]);c.button=theme_rgb(p[2]);c.highlight=theme_rgb(p[3]);c.controls=c.button;c.text=theme_rgb(p[4]);}return c;}
static void seasonal_frame_buttons(void){int frame=igGetFrameCount();if(frame!=seasonal_button_frame){seasonal_button_count=0;seasonal_button_frame=frame;}}
// Preserve a caller's button wrapper (including UI input harnesses) around the primitive implementation.
#pragma push_macro("igButton")
#undef igButton
bool ui_social_theme_button(const char* label,ImVec2 size){bool hit=igButton(label,size);if(social_theme_depth>0&&seasonal_active.theme&&igIsItemVisible()){
 seasonal_frame_buttons();ImVec2 a,b;igGetItemRectMin(&a);igGetItemRectMax(&b);ImVec2 lo,hi;ImDrawList_GetClipRectMin(&lo,igGetWindowDrawList());ImDrawList_GetClipRectMax(&hi,igGetWindowDrawList());ImVec2 ca={fmaxf(a.x,lo.x),fmaxf(a.y,lo.y)},cb={fminf(b.x,hi.x),fminf(b.y,hi.y)};if(ca.x<cb.x&&ca.y<cb.y&&seasonal_button_count<256)seasonal_buttons[seasonal_button_count++]=(seasonal_rect){ca,cb};seasonal_button_paint(igGetWindowDrawList(),a,b,&seasonal_active);
 }return hit;}
#pragma pop_macro("igButton")
// Holidays on by default: a holiday week swaps the saved theme in and later restores it (see seasonal_apply_holiday).
static void seasonal_holiday_tick(void){
 static time_t checked;time_t now=time(NULL);if(now==checked)return;checked=now;struct tm* local=localtime(&now);if(!local)return;
 seasonal_theme before=social_theme.special;seasonal_apply_holiday(&social_theme.special,local->tm_year+1900,local->tm_mon+1,local->tm_mday);
 if(memcmp(&before,&social_theme.special,sizeof(before)))theme_save_config(&social_theme);
}
// Summer's surfers ride the biggest themed window, found during the previous frame.
static ImGuiID seasonal_pool_id,seasonal_pool_next;static float seasonal_pool_area;
static void seasonal_frame_hits(void){int frame=igGetFrameCount();if(frame!=seasonal_hit_frame){seasonal_hit_count=0;seasonal_hit_frame=frame;seasonal_pool_id=seasonal_pool_next;seasonal_pool_next=0;seasonal_pool_area=0;}}
static seasonal_life* seasonal_prop_life(uint64_t key){
 int frame=igGetFrameCount()+1,free_slot=-1,oldest=0;
 for(int i=0;i<(int)(sizeof(seasonal_props)/sizeof(seasonal_props[0]));i++){if(seasonal_props[i].frame&&seasonal_props[i].key==key){seasonal_props[i].frame=frame;return &seasonal_props[i].life;}if(!seasonal_props[i].frame&&free_slot<0)free_slot=i;if(seasonal_props[i].frame<seasonal_props[oldest].frame)oldest=i;}
 int i=free_slot>=0?free_slot:oldest;seasonal_props[i]=(seasonal_prop){key,frame,seasonal_life_new(0)};return &seasonal_props[i].life;
}
static bool seasonal_point_visible(ImDrawList* draw,ImVec2 p){ImVec2 a,b;ImDrawList_GetClipRectMin(&a,draw);ImDrawList_GetClipRectMax(&b,draw);return p.x>=a.x&&p.x<=b.x&&p.y>=a.y&&p.y<=b.y;}
static float seasonal_respawn(int seed){return 4+seasonal_hash(seed+(int)igGetTime())*2.5f;}
static void seasonal_spawn_loose(ImVec2 p,int type){if(seasonal_loose_count>=(int)(sizeof(seasonal_loose_list)/sizeof(seasonal_loose_list[0])))return;seasonal_loose* l=&seasonal_loose_list[seasonal_loose_count++];*l=(seasonal_loose){0};l->c.pos=p;l->c.type=type;l->c.lane=seasonal_loose_count*7;l->c.life=seasonal_life_new(0);l->c.life.kind=type;if(type==SEASON_KIND_SPIDER){l->fleeing=1;l->ttl=3.5f;l->c.velocity=(ImVec2){(seasonal_hash(seasonal_loose_count)-.5f)*240,40};}}
static void seasonal_creatures_fill(seasonal_creature* list,int* have,int want,int type,ImVec2 screen);
// Surfers on the window's water: velocity.x is how far along the window, angle the board's tilt. They paddle in
// from off the left edge, ride to the right, and start again after a pause.
static void seasonal_paint_surfers(ImDrawList* draw,ImVec2 a,ImVec2 b,const seasonal_theme* c,float dt){
 seasonal_creatures_fill(seasonal_surfers,&seasonal_surfer_count,c->count[ENTITY_SURFERS],SEASON_KIND_SURFER,(ImVec2){0,0});
 float t=c->motion?(float)fmod(igGetTime()*c->speed,10000):0,w=b.x-a.x,h=b.y-a.y;
 for(int i=0;i<seasonal_surfer_count;i++){seasonal_creature* s=&seasonal_surfers[i];
  if(s->life.phase==SEASON_PHASE_GONE)s->velocity.x=-60-seasonal_hash((int)(igGetTime()*5)+s->lane)*400;
  float scale,alpha,death;if(!seasonal_life_step(&s->life,dt,seasonal_respawn(i+80),&scale,&alpha,&death))continue;
  if(death>=0){seasonal_surfer(draw,s->pos,1,1-death,death,s->angle,1,0,t);continue;}
  s->velocity.x+=s->speed*dt;if(s->velocity.x>w+60)s->velocity.x=-60-seasonal_hash((int)(igGetTime()*5)+s->lane)*400;
  #define SURFACE(X) (b.y-h*.18f+sinf(t*1.6f+(X)*.07f)*2.2f+sinf(((X)-a.x)*.03f+t*2.2f+s->lane)*3)
  float x=a.x+s->velocity.x;s->pos=(ImVec2){x,SURFACE(x)};s->angle=atan2f(SURFACE(x+6)-SURFACE(x-6),12);
  #undef SURFACE
  seasonal_surfer(draw,s->pos,scale,alpha,0,s->angle,.5f+.5f*sinf(t*3.1f+s->lane),sinf(t*2.3f+s->lane*2),t);
  if(seasonal_point_visible(draw,s->pos)&&seasonal_hit_count<256)seasonal_hits[seasonal_hit_count++]=(seasonal_hit){s->pos,&s->life};
 }
}
// Window-edge props, drawn into the window's own draw list so overlapping windows cover them. Eggs stand in leaning
// groups along the bottom, spider sacs hang in groups from the top, pumpkins sit in a row.
static void seasonal_paint_props(ImDrawList* draw,ImGuiID id,ImVec2 a,ImVec2 b){
 const seasonal_theme* c=&seasonal_active;if(!social_theme_depth||!c->decorations)return;
 seasonal_frame_hits();float dt=c->motion?fminf(.05f,igGetIO_Nil()->DeltaTime)*c->speed:0,w=b.x-a.x,h=b.y-a.y;
 if(c->theme==SPECIAL_SUMMER){if(w>200&&h>150&&w*h>seasonal_pool_area){seasonal_pool_area=w*h;seasonal_pool_next=id;}if(id==seasonal_pool_id)seasonal_paint_surfers(draw,a,b,c,dt);return;}
 if(c->theme!=SPECIAL_HALLOWEEN&&c->theme!=SPECIAL_EASTER)return;
 const int kinds[2]={c->theme==SPECIAL_HALLOWEEN?SEASON_KIND_PUMPKIN:SEASON_KIND_EGG,c->theme==SPECIAL_HALLOWEEN?SEASON_KIND_SPIDEREGG:-1};
 for(int k=0;k<2;k++){int kind=kinds[k];if(kind<0)continue;int n=c->count[kind==SEASON_KIND_PUMPKIN?ENTITY_PUMPKINS:kind==SEASON_KIND_EGG?ENTITY_EGGS:ENTITY_SPIDEREGGS];
  seasonal_egg_slot slots[16];if(n>16)n=16;
  for(int j=0;j<n;j++)slots[j]=(seasonal_egg_slot){{a.x+25+(w-50)*(j+.5f)/n,b.y-14},{0,0},0,1,0};
  if(kind==SEASON_KIND_EGG)seasonal_egg_clusters(n,a.x,w,b.y-2,10,0,(int)id,slots);
  else if(kind==SEASON_KIND_SPIDEREGG)seasonal_egg_clusters(n,a.x,w,a.y+10,7,1,(int)id,slots);
  // Eggs resting on top of a group are drawn first, behind the ones they lean on.
  for(int pass=0;pass<2;pass++)for(int j=0;j<n;j++){
   seasonal_egg_slot* e=&slots[j];if(e->behind!=(pass==0))continue;ImVec2 p=e->pos;
   seasonal_life* life=seasonal_prop_life(((uint64_t)id<<16)|((uint64_t)kind<<8)|(uint64_t)j);life->kind=kind;int before=life->phase;float scale,alpha,death;
   int visible=seasonal_life_step(life,dt,seasonal_respawn(j+kind*13),&scale,&alpha,&death);
   if(before==SEASON_PHASE_DYING&&life->phase==SEASON_PHASE_GONE&&kind!=SEASON_KIND_PUMPKIN)seasonal_spawn_loose(p,kind==SEASON_KIND_EGG?SEASON_KIND_CHICK:SEASON_KIND_SPIDER);
   if(!visible)continue;
   if(kind==SEASON_KIND_PUMPKIN){if(death>=0)seasonal_pumpkin_burst(draw,p,death,j);else seasonal_pumpkin(draw,p,13,scale,alpha);}
   else if(kind==SEASON_KIND_SPIDEREGG){ImDrawList_AddLine(draw,(ImVec2){e->anchor.x,a.y},e->anchor,seasonal_color(0xe2d7ec,.44f),1);seasonal_spider_egg(draw,p,7*e->scale,death>=0?1:scale,death>=0?1-death*.3f:alpha,death>=0?death:0,e->angle);}
   else{seasonal_egg(draw,p,10*e->scale,j,death>=0?1:scale,death>=0?1-death:alpha,e->angle);if(death>=0)ImDrawList_AddLine(draw,(ImVec2){p.x-5,p.y-death*4},(ImVec2){p.x+5,p.y+death*4},seasonal_color(0x2a2033,.67f),1.2f);}
   if(death<0&&seasonal_point_visible(draw,p)&&seasonal_hit_count<256)seasonal_hits[seasonal_hit_count++]=(seasonal_hit){p,life};
  }}
}
static void seasonal_creatures_fill(seasonal_creature* list,int* have,int want,int type,ImVec2 screen){
 while(*have<want){seasonal_creature* s=&list[*have];*s=(seasonal_creature){0};s->type=type;s->lane=*have;(void)screen;s->life=seasonal_life_new(0);s->life.kind=type;if(type==SEASON_KIND_SURFER){s->velocity.x=-60-seasonal_hash(*have+3)*500;s->pos=(ImVec2){-100,-100};s->speed=45+seasonal_hash(*have+5)*30;}(*have)++;}
 if(*have>want)*have=want;
}
static void seasonal_draw_creatures(void){
 const seasonal_theme* c=&seasonal_active;int frame=igGetFrameCount();if(!social_theme_depth||seasonal_spider_frame==frame)return;seasonal_spider_frame=frame;
 if(c->theme!=seasonal_last_theme){seasonal_last_theme=c->theme;seasonal_spider_count=seasonal_bunny_count=seasonal_surfer_count=seasonal_loose_count=0;seasonal_scared=0;memset(seasonal_props,0,sizeof(seasonal_props));}
 ImGuiIO* io=igGetIO_Nil();if(!c->theme||!c->motion||io->AppFocusLost)return;seasonal_frame_buttons();seasonal_frame_hits();
 float dt=fminf(.05f,io->DeltaTime)*c->speed,time=igGetTime()*c->speed;ImVec2 screen=io->DisplaySize,mouse=io->MousePos;ImDrawList* fg=igGetForegroundDrawList_ViewportPtr(NULL);
 if(seasonal_scared&&igGetTime()-seasonal_last_kill>15)seasonal_scared=0;
 seasonal_creatures_fill(seasonal_spiders,&seasonal_spider_count,c->theme==SPECIAL_HALLOWEEN?c->count[ENTITY_SPIDERS]:0,SEASON_KIND_SPIDER,screen);
 seasonal_creatures_fill(seasonal_bunnies,&seasonal_bunny_count,c->theme==SPECIAL_EASTER?c->count[ENTITY_BUNNIES]:0,SEASON_KIND_BUNNY,screen);
 // A click that no widget took: kill the nearest live decoration under the cursor.
 if(io->MouseClicked[0]&&!igIsAnyItemHovered()){
  seasonal_life* best=NULL;float best_d=22;
  #define SEASONAL_TRY(P,L) do{float dd=hypotf((P).x-mouse.x,(P).y-mouse.y);if(dd<best_d&&((L)->phase==SEASON_PHASE_ALIVE||(L)->phase==SEASON_PHASE_GROW)){best_d=dd;best=(L);}}while(0)
  for(int i=0;i<seasonal_hit_count;i++)SEASONAL_TRY(seasonal_hits[i].p,seasonal_hits[i].life);
  for(int i=0;i<seasonal_spider_count;i++)if(seasonal_spiders[i].hide<.5f)SEASONAL_TRY(seasonal_spiders[i].pos,&seasonal_spiders[i].life);
  for(int i=0;i<seasonal_bunny_count;i++)if(seasonal_bunnies[i].hide<.5f)SEASONAL_TRY(seasonal_bunnies[i].pos,&seasonal_bunnies[i].life);
  for(int i=0;i<seasonal_loose_count;i++)SEASONAL_TRY(seasonal_loose_list[i].c.pos,&seasonal_loose_list[i].c.life);
  #undef SEASONAL_TRY
  if(best){seasonal_life_kill(best);if(best->kind==SEASON_KIND_BUNNY||best->kind==SEASON_KIND_CHICK){seasonal_scared=1;seasonal_last_kill=igGetTime();}}
 }
 float scale,alpha,death;
 for(int i=0;i<seasonal_spider_count;i++){seasonal_creature* s=&seasonal_spiders[i];if(!seasonal_life_step(&s->life,dt,seasonal_respawn(i),&scale,&alpha,&death))continue;if(death<0)seasonal_creature_step(s,mouse,screen,seasonal_buttons,seasonal_button_count,dt,time,0,0);seasonal_spider body={s->pos,s->velocity,s->hide,s->angle};seasonal_spider_paint_ex(fg,&body,time,scale,death>=0?1-death:alpha*(1-s->hide),death>=0?fminf(1,death*2.2f):0);}
 for(int i=0;i<seasonal_bunny_count;i++){seasonal_creature* s=&seasonal_bunnies[i];if(!seasonal_life_step(&s->life,dt,seasonal_respawn(i+40),&scale,&alpha,&death))continue;if(death>=0){seasonal_bunny(fg,s->pos,9,1+death*.3f,1-death,seasonal_scared);continue;}seasonal_creature_step(s,mouse,screen,seasonal_buttons,seasonal_button_count,dt,time,1,seasonal_scared);seasonal_bunny(fg,s->pos,9,scale,alpha*(1-s->hide),seasonal_scared);}
 for(int i=seasonal_loose_count-1;i>=0;i--){seasonal_loose* l=&seasonal_loose_list[i];int visible=seasonal_life_step(&l->c.life,dt,0,&scale,&alpha,&death);
  int remove=!visible||l->c.life.phase==SEASON_PHASE_GONE;
  if(!remove&&l->fleeing&&death<0){l->c.pos.x+=l->c.velocity.x*dt;l->c.pos.y+=l->c.velocity.y*dt;l->c.angle=atan2f(l->c.velocity.y,l->c.velocity.x)+1.5707963f;l->ttl-=dt;remove=l->ttl<=0||l->c.pos.x<-20||l->c.pos.x>screen.x+20||l->c.pos.y>screen.y+20;}
  if(remove){seasonal_loose_list[i]=seasonal_loose_list[--seasonal_loose_count];continue;}
  if(l->c.type==SEASON_KIND_SPIDER){seasonal_spider body={l->c.pos,l->c.velocity,0,l->c.angle};seasonal_spider_paint_ex(fg,&body,time,1,death>=0?1-death:1,death>=0?fminf(1,death*2):0);}
  else{if(death<0)seasonal_creature_step(&l->c,mouse,screen,seasonal_buttons,seasonal_button_count,dt,time,1,seasonal_scared);seasonal_chick(fg,l->c.pos,7,death>=0?1:scale,death>=0?1-death:alpha*(1-l->c.hide),death>=0);}
 }
}
static void theme_paint_base(const social_theme_config* c,ImDrawList* draw,ImVec2 min,ImVec2 max,const uint32_t* pixels,uint64_t* hash){
 ImDrawList_AddRectFilled(draw,min,max,igColorConvertFloat4ToU32(c->background),0,0);
 if(c->mode==1){for(int i=0;i<c->count-1;i++){float a=i/(float)(c->count-1),b=(i+1)/(float)(c->count-1);ImVec2 lo=min,hi=max;if(c->vertical){lo.y=min.y+(max.y-min.y)*a;hi.y=min.y+(max.y-min.y)*b;}else{lo.x=min.x+(max.x-min.x)*a;hi.x=min.x+(max.x-min.x)*b;}ImU32 first=igColorConvertFloat4ToU32(c->stops[i]),last=igColorConvertFloat4ToU32(c->stops[i+1]);ImDrawList_AddRectFilledMultiColor(draw,lo,hi,first,c->vertical?first:last,last,c->vertical?last:first);}}
 if(c->mode==2&&pixels){float scale=fmaxf((max.x-min.x)/512,(max.y-min.y)/320);ImVec2 lo={(min.x+max.x-512*scale)*.5f,(min.y+max.y-320*scale)*.5f},hi={lo.x+512*scale,lo.y+320*scale};ImDrawList_PushClipRect(draw,min,max,true);picture_atlas_draw_cached(draw,pixels,512,320,lo,hi,0,hash);ImDrawList_PopClipRect(draw);}
}
static void theme_paint(const social_theme_config* source,ImDrawList* draw,ImVec2 min,ImVec2 max,const uint32_t* pixels,uint64_t* hash){social_theme_config c=theme_effective(source);theme_paint_base(&c,draw,min,max,pixels,hash);if(c.special.theme)seasonal_panel_paint(draw,min,max,&c.special,igGetTime());else background_fx_paint(draw,min,max,&c.fx,&c.blob,&c.galaxy,&c.smoke,igGetTime());}
void ui_social_theme_background(void){theme_load();ImGuiWindow* window=igGetCurrentWindow();ImVec2 min={window->InnerRect.Min.x,window->InnerRect.Min.y},max={window->InnerRect.Max.x,window->InnerRect.Max.y};ImDrawList* draw=igGetWindowDrawList();ImDrawList_PushClipRect(draw,min,max,true);theme_paint(&social_theme,draw,min,max,social_theme_image?social_theme_pixels:NULL,&social_theme_hash);seasonal_paint_props(draw,window->ID,min,max);ImDrawList_PopClipRect(draw);}
ImGuiStyle ui_social_theme_begin(void){
 theme_load();seasonal_holiday_tick();social_theme_depth++;social_theme_config effective=theme_effective(&social_theme);const social_theme_config* palette=&effective;seasonal_active=effective.special;ImGuiStyle saved=*igGetStyle(),*s=igGetStyle();
 s->WindowRounding=12;s->ChildRounding=9;s->PopupRounding=10;s->FrameRounding=6;s->TabRounding=6;s->GrabRounding=5;s->ScrollbarRounding=7;
 s->WindowBorderSize=1;s->ChildBorderSize=1;s->PopupBorderSize=1;
 s->WindowPadding=ui_social_window_padding((ImVec2){16,14});s->FramePadding=(ImVec2){10,6};s->ItemSpacing=(ImVec2){9,9};s->ItemInnerSpacing=(ImVec2){8,5};s->CellPadding=(ImVec2){9,7};s->ScrollbarSize=13;
 ImVec4 bg=palette->background,button=palette->button,hi=palette->highlight,white={1,1,1,1};
 s->Colors[ImGuiCol_WindowBg]=bg;s->Colors[ImGuiCol_ChildBg]=palette->mode?(ImVec4){bg.x,bg.y,bg.z,.65f}:bg;s->Colors[ImGuiCol_PopupBg]=bg;s->Colors[ImGuiCol_Border]=theme_mix(bg,palette->text,.18f);
 s->Colors[ImGuiCol_TitleBg]=bg;s->Colors[ImGuiCol_TitleBgActive]=hi;s->Colors[ImGuiCol_TitleBgCollapsed]=bg;
 s->Colors[ImGuiCol_Text]=palette->text;s->Colors[ImGuiCol_TextDisabled]=theme_mix(bg,palette->text,.55f);
 s->Colors[ImGuiCol_FrameBg]=palette->controls;s->Colors[ImGuiCol_FrameBgHovered]=button;s->Colors[ImGuiCol_FrameBgActive]=button;
 s->Colors[ImGuiCol_Button]=button;s->Colors[ImGuiCol_ButtonHovered]=hi;s->Colors[ImGuiCol_ButtonActive]=theme_mix(button,white,.15f);
 s->Colors[ImGuiCol_Header]=button;s->Colors[ImGuiCol_HeaderHovered]=hi;s->Colors[ImGuiCol_HeaderActive]=button;
 s->Colors[ImGuiCol_Tab]=button;s->Colors[ImGuiCol_TabHovered]=hi;s->Colors[ImGuiCol_TabSelected]=hi;s->Colors[ImGuiCol_TabDimmed]=button;s->Colors[ImGuiCol_TabDimmedSelected]=hi;s->Colors[ImGuiCol_TabSelectedOverline]=hi;s->Colors[ImGuiCol_TabDimmedSelectedOverline]=hi;
 s->Colors[ImGuiCol_CheckMark]=palette->text;s->Colors[ImGuiCol_SliderGrab]=hi;s->Colors[ImGuiCol_SliderGrabActive]=theme_mix(hi,white,.15f);s->Colors[ImGuiCol_Separator]=theme_mix(bg,palette->text,.2f);s->Colors[ImGuiCol_TableHeaderBg]=hi;s->Colors[ImGuiCol_TableRowBgAlt]=(ImVec4){1,1,1,.035f};
 return saved;
}
void ui_social_theme_end(ImGuiStyle saved){seasonal_draw_creatures();if(social_theme_depth>0)social_theme_depth--;*igGetStyle()=saved;}
bool ui_social_theme_title_begin(ImGuiStyle* saved){theme_load();seasonal_holiday_tick();seasonal_theme c=seasonal_resolve(&social_theme.special);if(!c.theme)return false;*saved=ui_social_theme_begin();return true;}
void ui_social_theme_title_background(void){ImVec2 a={0,0},b=igGetIO_Nil()->DisplaySize;theme_paint(&social_theme,igGetWindowDrawList(),a,b,NULL,&social_theme_hash);}
static ImGuiStyle social_modern_begin(void){return ui_social_theme_begin();}
static void social_modern_end(ImGuiStyle saved){ui_social_theme_end(saved);}
static void theme_edit_begin(void){if(!social_theme_open){theme_load();social_theme_draft=social_theme;social_theme_image_revision++;stbi_image_free(social_theme_draft_image);social_theme_draft_image=NULL;if(social_theme_image){size_t bytes=(size_t)social_theme_image_w*social_theme_image_h*4;social_theme_draft_image=malloc(bytes);if(social_theme_draft_image)memcpy(social_theme_draft_image,social_theme_image,bytes);}social_theme_draft_w=social_theme_image_w;social_theme_draft_h=social_theme_image_h;social_theme_open=true;}}
