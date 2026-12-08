// Chat message effects (backend chat_effects.go): trigger words in chat messages and comments play a short
// animation where they stand (chat_effects.h finds them). Included by social_ui.c.
// - The trigger list comes from the server (GET /v1/chat-effects, every 10 minutes) and is kept in
//   app/res/user/chat_effects.json, so it is there before the server answers.
// - An effect plays once, the first time its message is drawn on screen, for a second or three, then the text sits
//   still. Messages older than the list's max_age_minutes never play.
// - Only the trigger moves; particles start at it and stay inside the chat panel (the window's clip).
// - A trigger's cooldown counts per chat window; combo_count plays of one trigger within combo_seconds make the next
//   one bigger.
// - VIP-only triggers play only when the sender is a VIP member; VIP senders get gold particles (vip_gold).
// - A VIP member may also send a message with an effect of its own (Send with effect): it plays over the whole
//   message.
// - Settings (My Profile → Region & Language): Message effects on/off and Reduce motion (a soft glow only).
#include "chat_effects.h"
#define CHAT_FX_FILE "app/res/user/chat_effects.json"
static chat_fx_config fx_config;
static char fx_version[40];
static bool fx_file_read;
// What the text being drawn is: set by the chat and comment drawers around draw_rich_text, off for anything else.
typedef struct fx_context { bool on; uint64_t key; long long created; unsigned chat; bool vip; const char* whole; } fx_context;
static fx_context fx_now;

static void fx_parse(const char* body,size_t length,bool save){
  struct mg_str json=mg_str_n(body,length),config=mg_json_get_tok(json,"$.config"),list,item;
  if(!config.len)return;
  char* version=mg_json_get_str(json,"$.version");
  if(version&&!strcmp(version,fx_version)&&fx_config.loaded){mg_free(version);return;}
  static chat_fx_config next;chat_fx_clear(&next);
  double v=0;
  if(mg_json_get_num(config,"$.max_per_message",&v)&&v>=1&&v<=10)next.max_per_message=(int)v;
  if(mg_json_get_num(config,"$.max_age_minutes",&v)&&v>=1)next.max_age_minutes=(int)v;
  if(mg_json_get_num(config,"$.combo_count",&v)&&v>=1)next.combo_count=(int)v;
  if(mg_json_get_num(config,"$.combo_seconds",&v)&&v>0)next.combo_seconds=(float)v;
  mg_json_get_bool(config,"$.vip_gold",&next.vip_gold);
  list=mg_json_get_tok(config,"$.triggers");
  for(size_t at=0;(at=mg_json_next(list,at,NULL,&item))>0;){
    char* effect=mg_json_get_str(item,"$.effect");int kind=effect?chat_fx_kind(effect):-1;mg_free(effect);
    chat_fx_trigger* t=chat_fx_add_trigger(&next,kind);if(!t)continue;
    mg_json_get_bool(item,"$.vip",&t->vip);
    if(mg_json_get_num(item,"$.cooldown",&v)&&v>=0)t->cooldown=(float)v;
    if(mg_json_get_num(item,"$.size",&v)&&v>=.5&&v<=2)t->size=(float)v;
    if(mg_json_get_num(item,"$.speed",&v)&&v>=.5&&v<=2)t->speed=(float)v;
    char* s=mg_json_get_str(item,"$.color");if(s&&strlen(s)==7&&s[0]=='#'){t->color=(unsigned)strtoul(s+1,NULL,16);t->has_color=true;}mg_free(s);
    s=mg_json_get_str(item,"$.from");t->from=chat_fx_day(s);mg_free(s);s=mg_json_get_str(item,"$.to");t->to=chat_fx_day(s);mg_free(s);
    struct mg_str chats=mg_json_get_tok(item,"$.chats"),one;
    if(chats.len>2){t->chats=0;for(size_t c=0;(c=mg_json_next(chats,c,NULL,&one))>0;){char* name=mg_json_get_str(one,"$");if(name)t->chats|=chat_fx_chat_bit(name);mg_free(name);}}
    struct mg_str words=mg_json_get_tok(item,"$.words"),word;
    for(size_t w=0;(w=mg_json_next(words,w,NULL,&word))>0;){char* text=mg_json_get_str(word,"$");if(text)chat_fx_add_word(&next,t,text);mg_free(text);}
    if(!t->word_count)next.trigger_count--;
  }
  next.loaded=true;fx_config=next;snprintf(fx_version,sizeof(fx_version),"%s",version?version:"");mg_free(version);
  if(save){FILE* f=fopen(CHAT_FX_FILE,"wb");if(f){fwrite(body,1,length,f);fclose(f);}}
}
static void fx_read_file(void){
  if(fx_file_read)return;fx_file_read=true;
  FILE* f=fopen(CHAT_FX_FILE,"rb");if(!f)return;
  fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
  if(n>0&&n<=262144){char* body=malloc((size_t)n);if(body&&fread(body,1,(size_t)n,f)==(size_t)n)fx_parse(body,(size_t)n,false);free(body);}
  fclose(f);
}
// Every frame (ui_social_render): the list asked for at start and every 10 minutes.
static struct{social_https_job* job;double asked;}fx_fetch;
static void fx_poll(void){
  fx_read_file();
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(fx_fetch.job&&InterlockedCompareExchange(&fx_fetch.job->done,0,0)){
    social_https_job* j=fx_fetch.job;fx_fetch.job=NULL;
    if(j->status==200&&j->response)fx_parse(j->response,j->length,true);
    social_https_release(j);
  }
  double now=igGetTime();
  if(!fx_fetch.job&&(!fx_fetch.asked||now-fx_fetch.asked>600)){
    char url[512];fx_fetch.asked=now;
    if(social_remote_address(&service,"/v1/chat-effects",url,sizeof(url)))fx_fetch.job=social_https_begin(url,NULL,NULL);
  }
#endif
}
static bool fx_enabled(void){return social_env&&social_env->usr->usrs.chat_effects&&fx_config.loaded;}
static unsigned fx_chat_of(social_channel channel){return channel==SOCIAL_TEAM||channel==SOCIAL_PARTY?CHAT_FX_CLAN:channel==SOCIAL_DM?CHAT_FX_DM:channel==SOCIAL_STAFF||channel==SOCIAL_TICKET?CHAT_FX_STAFF:CHAT_FX_GLOBAL;}
static int fx_today(void){time_t now=time(NULL);struct tm* t=gmtime(&now);return t?(t->tm_mon+1)*100+t->tm_mday:0;}
static bool fx_sender_vip(const social_snapshot* d,social_id sender){const social_profile* p=sender&&sender!=99999?social_get_profile(d,sender):NULL;return p&&p->vip;}
static void fx_begin(const social_snapshot* d,uint64_t key,long long created,unsigned chat,social_id sender,const char* whole){
  fx_now=(fx_context){0};if(!fx_enabled()||!d)return;
  fx_now=(fx_context){true,key,created,chat,fx_sender_vip(d,sender),whole&&whole[0]?whole:NULL};
}
static void fx_end(void){fx_now.on=false;}

// Which plays were decided: once per trigger (key), the first time it is on screen.
#define FX_PLAYS 1024
typedef struct fx_play { uint64_t key; double start; unsigned char mode; /* 0 quiet, 1 plays, 2 plays bigger */ } fx_play;
static fx_play fx_plays[FX_PLAYS];
static int fx_play_next;
static fx_play* fx_play_find(uint64_t key){for(int i=0;i<FX_PLAYS;i++)if(fx_plays[i].key==key)return &fx_plays[i];return NULL;}
// Per chat window and trigger: when it played last and the recent times, for cooldowns and combos.
typedef struct fx_recent { ImGuiID chat; int trigger; double last,times[8]; int count; } fx_recent;
static fx_recent fx_recents[64];
static fx_recent* fx_recent_of(ImGuiID chat,int trigger){
  fx_recent* oldest=&fx_recents[0];
  for(int i=0;i<64;i++){if(fx_recents[i].chat==chat&&fx_recents[i].trigger==trigger)return &fx_recents[i];if(fx_recents[i].last<oldest->last)oldest=&fx_recents[i];}
  memset(oldest,0,sizeof(*oldest));oldest->chat=chat;oldest->trigger=trigger;oldest->last=-1e9;return oldest;
}
static float fx_duration(int effect){
  switch(effect){case CHAT_FX_SLOT:return 1.7f;case CHAT_FX_CONFETTI:return 2.1f;case CHAT_FX_HEARTS:return 2.2f;case CHAT_FX_BALLOONS:return 3.4f;case CHAT_FX_SNOW:return 3.f;
   case CHAT_FX_FIREWORKS:return 2.8f;case CHAT_FX_ZZZ:return 2.4f;case CHAT_FX_SUN:return 2.2f;case CHAT_FX_CROWN:return 2.2f;case CHAT_FX_SNAKE:return 2.6f;case CHAT_FX_COINS:return 1.9f;
   case CHAT_FX_HAZE:return 2.6f;case CHAT_FX_SHOCKWAVE:return 1.2f;case CHAT_FX_SPARKLE:return 1.7f;case CHAT_FX_ORBS:return 1.9f;default:return 1.5f;}
}
#define FX_REPLAY_GAP 10
static int fx_playing_count(double now){int n=0;for(int i=0;i<FX_PLAYS;i++)if(fx_plays[i].mode&&now-fx_plays[i].start<3.5)n++;return n;}
// The play of a trigger at key: decided when it is first seen. *elapsed: seconds since it began; NULL when quiet or over.
static const fx_play* fx_play_of(uint64_t key,int trigger,float cooldown,float duration,bool visible,float* elapsed){
  double now=igGetTime();fx_play* p=fx_play_find(key);
  if(!p){
    if(!visible)return NULL;
    p=&fx_plays[fx_play_next];fx_play_next=(fx_play_next+1)%FX_PLAYS;p->key=key;p->start=now;p->mode=0;
    bool fresh=!fx_now.created||fx_now.created>=(long long)time(NULL)-(long long)fx_config.max_age_minutes*60;
    if(fresh&&fx_playing_count(now)<6){
      if(trigger<0)p->mode=1;
      else{fx_recent* r=fx_recent_of(igGetID_Str("##chat_fx"),trigger);
        // Every sighting counts for a combo, even one held back by the cooldown.
        if(r->count==8){memmove(r->times,r->times+1,7*sizeof(double));r->count--;}r->times[r->count++]=now;
        int recent=0;for(int i=0;i<r->count;i++)if(now-r->times[i]<=fx_config.combo_seconds)recent++;
        bool combo=fx_config.combo_count>1&&recent>=fx_config.combo_count;
        if(combo||now-r->last>=cooldown){p->mode=combo?2:1;r->last=now;if(combo)r->count=0;}}
    }
  }
  if(!p->mode)return NULL;
  float t=(float)(now-p->start);
  // Played again 10 s after it ended while it stays on screen and new enough (2026-11-23).
  if(t>=duration){bool fresh=!fx_now.created||fx_now.created>=(long long)time(NULL)-(long long)fx_config.max_age_minutes*60;
    if(t<duration+FX_REPLAY_GAP||!visible||!fresh||fx_playing_count(now)>=6)return NULL;p->start=now;t=0;}
  *elapsed=t;return p;
}

// Drawing.
static float fx_hash(uint64_t seed,int i,int k){uint64_t x=seed^((uint64_t)(i+1)*0x9E3779B97F4A7C15ull)^((uint64_t)(k+1)*0xC2B2AE3D27D4EB4Full);x^=x>>33;x*=0xff51afd7ed558ccdull;x^=x>>33;x*=0xc4ceb9fe1a85ec53ull;x^=x>>33;return (float)(x>>40)/16777216.f;}
static ImU32 fx_rgb(unsigned rgb,float alpha){int a=(int)(fminf(1,fmaxf(0,alpha))*255);return ((ImU32)a<<24)|((ImU32)(rgb&255)<<16)|((ImU32)((rgb>>8)&255)<<8)|(ImU32)((rgb>>16)&255);}
static ImU32 fx_fade(ImU32 c,float alpha){int a=(int)(((c>>24)&255)*fminf(1,fmaxf(0,alpha)));return (c&0x00ffffff)|((ImU32)a<<24);}
static ImU32 fx_mix(ImU32 a,ImU32 b,float t){t=fminf(1,fmaxf(0,t));ImU32 out=0;for(int s=0;s<32;s+=8){float x=(float)((a>>s)&255),y=(float)((b>>s)&255);out|=(ImU32)(x+(y-x)*t)<<s;}return out;}
static ImU32 fx_hue(float h,float alpha){float r,g,b;igColorConvertHSVtoRGB(h-floorf(h),.75f,1,&r,&g,&b);return igColorConvertFloat4ToU32((ImVec4){r,g,b,alpha});}
static float fx_ease(float x){x=fminf(1,fmaxf(0,x));return x*x*(3-2*x);}
static const unsigned fx_party[]={0xff5c7a,0xffc94d,0x5ce1ff,0x7dff8a,0xc47dff,0xff9a4d};
static const unsigned fx_gold[]={0xffd34d,0xffe27a,0xf5b82e,0xfff1b0,0xe0a020,0xffcf40};
typedef struct fx_draw_args { ImDrawList* dl; ImFont* font; float font_size; ImVec2 pos,size; const char* s; const char* e; ImU32 ink;
 int effect; float t,p,amp,scale; bool combo,gold,has_color; unsigned color; uint64_t seed; } fx_draw_args;
static unsigned fx_palette(const fx_draw_args* a,int i){return a->gold?fx_gold[i%6]:a->has_color&&i%3==0?a->color:fx_party[i%6];}
// Each character: moved (dx, dy), scaled about its middle, in its colour; ch, when given, drawn in its place.
typedef struct fx_glyph { float dx,dy,scale; ImU32 ink; char ch[5]; bool hidden; } fx_glyph;
static void fx_glyphs(const fx_draw_args* a,void (*shape)(const fx_draw_args*,int,int,fx_glyph*)){
  int count=0;for(const char* c=a->s;c<a->e;){size_t bytes;chat_fx_decode(a->s,(size_t)(c-a->s),(size_t)(a->e-a->s),&bytes);c+=bytes;count++;}
  float x=a->pos.x;int i=0;
  for(const char* c=a->s;c<a->e;i++){
    size_t bytes;chat_fx_decode(a->s,(size_t)(c-a->s),(size_t)(a->e-a->s),&bytes);
    ImVec2 w;ImFont_CalcTextSizeA(&w,a->font,a->font_size,FLT_MAX,0,c,c+bytes,NULL);
    fx_glyph g={0,0,1,a->ink,{0},false};shape(a,i,count,&g);
    if(!g.hidden&&!(bytes==1&&c[0]==' ')){
      float fs=a->font_size*g.scale;ImVec2 at={x+g.dx+w.x*(1-g.scale)*.5f,a->pos.y+g.dy+a->size.y*(1-g.scale)*.5f};
      if(g.ch[0])ImDrawList_AddText_FontPtr(a->dl,a->font,fs,at,g.ink,g.ch,NULL,0,NULL);
      else ImDrawList_AddText_FontPtr(a->dl,a->font,fs,at,g.ink,c,c+bytes,0,NULL);
    }
    x+=w.x;c+=bytes;
  }
}
static float fx_env(const fx_draw_args* a){return powf(1-a->p,1.2f);}
static void fx_shape_bounce(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)n;g->dy=-a->amp*fmaxf(0,sinf(a->t*2*3.14159f*2.2f+(i%2)*3.14159f))*fx_env(a);}
static void fx_shape_wave(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)n;g->dy=-a->amp*fmaxf(0,sinf(a->t*2*3.14159f*1.6f-i*.6f))*fx_env(a);}
static void fx_shape_wobble(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)n;float e=fx_env(a);g->dx=a->amp*.25f*sinf(a->t*19+i*1.7f)*e;g->dy=a->amp*.4f*sinf(a->t*31+i*1.3f)*e;}
static void fx_shape_shake(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)i;(void)n;g->dx=a->amp*.3f*sinf(a->t*88)*fx_env(a);}
static void fx_shape_pop(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)n;float at=a->t-i*.07f;if(at<0){g->hidden=true;return;}float k=fminf(1,at/.25f);g->scale=1+.5f*a->scale*(1-k)*(1-k);g->ink=fx_fade(a->ink,k*1.5f);}
static void fx_shape_droop(const fx_draw_args* a,int i,int n,fx_glyph* g){g->dy=a->amp*.9f*(n>1?(float)i/(n-1):1)*sinf(3.14159f*a->p);}
static void fx_shape_sink(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)i;(void)n;float k=sinf(3.14159f*a->p);g->dy=a->amp*.45f*k;g->ink=fx_mix(a->ink,fx_fade(0xff8c8c8c,(float)((a->ink>>24)&255)/255),k);}
static void fx_shape_grow(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)i;(void)n;g->scale=1+.35f*a->scale*sinf(3.14159f*a->p);}
static void fx_shape_flash(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)i;(void)n;if(a->p<.75f)g->ink=((int)(a->t/.14f))%2?fx_rgb(0x4d7dff,1):fx_rgb(0xff4d4d,1);}
static void fx_shape_shimmer(const fx_draw_args* a,int i,int n,fx_glyph* g){float band=-.25f+1.5f*a->p,x=n>1?(float)i/(n-1):.5f,k=fmaxf(0,1-fabsf(x-band)/.22f);g->ink=fx_mix(a->ink,fx_rgb(a->has_color?a->color:0xfff6c8,1),k);g->dy=-k*a->amp*.12f;}
static void fx_shape_rainbow(const fx_draw_args* a,int i,int n,fx_glyph* g){float back=fx_ease((a->p-.75f)/.25f);g->ink=fx_mix(fx_hue((float)i/(n>0?n:1)*.8f+a->t*.9f,1),a->ink,back);}
static void fx_shape_fade(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)i;(void)n;g->ink=fx_fade(a->ink,1-.85f*sinf(3.14159f*a->p));}
static void fx_shape_frost(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)n;float on=fx_ease((a->t-i*.06f)/.2f)*(1-fx_ease((a->p-.7f)/.3f));g->ink=fx_mix(a->ink,fx_rgb(a->has_color?a->color:0xa8e8ff,1),on);}
static void fx_shape_glitch(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)n;if(a->p>.7f)return;int step=(int)(a->t/.06f);
  if(fx_hash(a->seed,i,step)<.45f&&a->e-a->s<64){static const char pool[]="#%&@$*!?01<>/\\";g->ch[0]=pool[(int)(fx_hash(a->seed,i,step+999)*14)%14];g->ch[1]=0;}
  g->dx=(fx_hash(a->seed,i,step+77)-.5f)*a->amp*.4f;g->ink=fx_hash(a->seed,i,step+5)<.3f?fx_rgb(fx_hash(a->seed,i,step+6)<.5f?0x45f0ff:0xff45d6,1):a->ink;}
static void fx_shape_slot(const fx_draw_args* a,int i,int n,fx_glyph* g){(void)n;float stop=.25f+i*.28f;unsigned gold=0xffcf40;
  if(a->t<stop){int step=(int)(a->t/.05f);const char* c=a->s;for(int k=0;k<i&&c<a->e;k++){size_t b;chat_fx_decode(a->s,(size_t)(c-a->s),(size_t)(a->e-a->s),&b);c+=b;}
    if(c<a->e&&*c>='0'&&*c<='9'){g->ch[0]=(char)('0'+(int)(fx_hash(a->seed,i,step)*10)%10);g->ch[1]=0;}
    g->dy=(fx_hash(a->seed,i,step+3)-.5f)*a->amp*.5f;g->ink=fx_fade(fx_rgb(gold,1),.8f);}
  else{float k=fminf(1,(a->t-stop)/.2f);g->dy=-a->amp*.3f*(1-k)*sinf(k*3.14159f);g->ink=fx_mix(fx_rgb(gold,1),a->ink,fx_ease((a->p-.75f)/.25f));}}
// The text, turned by angle about its middle (69 turns over and back).
static void fx_text_turned(const fx_draw_args* a,float angle){
  int first=a->dl->VtxBuffer.Size;ImDrawList_AddText_FontPtr(a->dl,a->font,a->font_size,a->pos,a->ink,a->s,a->e,0,NULL);
  float c=cosf(angle),s=sinf(angle),cx=a->pos.x+a->size.x*.5f,cy=a->pos.y+a->size.y*.5f;
  for(int v=first;v<a->dl->VtxBuffer.Size;v++){ImDrawVert* p=&a->dl->VtxBuffer.Data[v];float x=p->pos.x-cx,y=p->pos.y-cy;p->pos.x=cx+x*c-y*s;p->pos.y=cy+x*s+y*c;}
}
static void fx_halo(const fx_draw_args* a,ImU32 color,float radius){
  for(int k=0;k<8;k++){float ang=k*3.14159f/4;ImDrawList_AddText_FontPtr(a->dl,a->font,a->font_size,(ImVec2){a->pos.x+cosf(ang)*radius,a->pos.y+sinf(ang)*radius},color,a->s,a->e,0,NULL);}
}
static void fx_heart(ImDrawList* dl,ImVec2 c,float r,ImU32 col){
  ImDrawList_AddCircleFilled(dl,(ImVec2){c.x-r*.5f,c.y-r*.25f},r*.55f,col,12);ImDrawList_AddCircleFilled(dl,(ImVec2){c.x+r*.5f,c.y-r*.25f},r*.55f,col,12);
  ImDrawList_AddTriangleFilled(dl,(ImVec2){c.x-r*1.02f,c.y-r*.05f},(ImVec2){c.x+r*1.02f,c.y-r*.05f},(ImVec2){c.x,c.y+r*1.05f},col);
}
static void fx_star(ImDrawList* dl,ImVec2 c,float r,ImU32 col){
  ImVec2 up={c.x,c.y-r},down={c.x,c.y+r},left={c.x-r,c.y},right={c.x+r,c.y};float w=r*.22f;
  ImDrawList_AddQuadFilled(dl,up,(ImVec2){c.x+w,c.y},down,(ImVec2){c.x-w,c.y},col);ImDrawList_AddQuadFilled(dl,left,(ImVec2){c.x,c.y-w},right,(ImVec2){c.x,c.y+w},col);
}
// Particles: worked out from the time alone (no state), so they move with the text as the chat scrolls.
static void fx_particles(const fx_draw_args* a,ImVec2 low,ImVec2 high){
  ImDrawList* dl=a->dl;float t=a->t,p=a->p,k=a->scale;int more=a->combo?2:1;ImVec2 mid={(low.x+high.x)*.5f,(low.y+high.y)*.5f};
  // Particles fade out sooner (gone at 80%) and fall less far (2026-11-23); bursts start anywhere along the text, not all
  // in its middle.
  float top=dl->_CmdHeader.ClipRect.y,fade=1-fx_ease((p-.45f)/.35f),span=fmaxf(0,high.x-low.x-8);
  switch(a->effect){
  case CHAT_FX_CONFETTI:for(int i=0;i<18*more;i++){float vx=(fx_hash(a->seed,i,0)-.5f)*120*k,vy=-(55+fx_hash(a->seed,i,1)*70)*k,x=low.x+4+fx_hash(a->seed,i,7)*span+vx*t,y=mid.y+vy*t+70*t*t,ang=fx_hash(a->seed,i,2)*6+t*(4+fx_hash(a->seed,i,3)*6),w=3.5f*k,h=2*k,c=cosf(ang),s=sinf(ang);
    ImDrawList_AddQuadFilled(dl,(ImVec2){x-w*c+h*s,y-w*s-h*c},(ImVec2){x+w*c+h*s,y+w*s-h*c},(ImVec2){x+w*c-h*s,y+w*s+h*c},(ImVec2){x-w*c-h*s,y-w*s+h*c},fx_rgb(fx_palette(a,i),fade));}break;
  case CHAT_FX_HEARTS:for(int i=0;i<6*more;i++){float d=fx_hash(a->seed,i,0)*.6f,lt=t-d;if(lt<0)continue;float x=mid.x+(fx_hash(a->seed,i,1)-.5f)*(high.x-low.x+20)+sinf(lt*4+i)*6,y=low.y-lt*38*k,r=(4+fx_hash(a->seed,i,2)*3)*k;
    fx_heart(dl,(ImVec2){x,y},r,fx_rgb(a->gold?0xffcf40:a->has_color?a->color:(i%2?0xff5c8a:0xff3355),fade*fminf(1,lt*4)));}break;
  case CHAT_FX_BALLOONS:for(int i=0;i<6*more;i++){float d=fx_hash(a->seed,i,0)*.8f,lt=t-d;if(lt<0)continue;float travel=fmaxf(80,high.y-top+40),x=mid.x+(fx_hash(a->seed,i,1)-.5f)*(high.x-low.x+80)+sinf(lt*2+i)*5,y=high.y+10-lt*travel/2.4f,r=7*k;
    ImU32 col=fx_rgb(fx_palette(a,i),.92f*fade);ImDrawList_AddBezierQuadratic(dl,(ImVec2){x,y+r*1.2f},(ImVec2){x+4,y+r*2.2f},(ImVec2){x-2,y+r*3.3f},fx_fade(0xffd0d0d0,fade*.8f),1,8);
    ImDrawList_AddEllipseFilled(dl,(ImVec2){x,y},(ImVec2){r,r*1.2f},col,0,20);ImDrawList_AddCircleFilled(dl,(ImVec2){x-r*.35f,y-r*.45f},r*.25f,fx_fade(0xffffffff,.45f*fade),8);}break;
  case CHAT_FX_SNOW:for(int i=0;i<16*more;i++){float x=mid.x+(fx_hash(a->seed,i,0)-.5f)*(high.x-low.x+90)+sinf(t*2+i)*5,y=low.y-30+fmodf(fx_hash(a->seed,i,1)*40+t*26,70);
    ImDrawList_AddCircleFilled(dl,(ImVec2){x,y},(1.2f+fx_hash(a->seed,i,2)*1.6f)*k,fx_fade(a->has_color?fx_rgb(a->color,1):0xffffffff,.85f*fade),8);}break;
  case CHAT_FX_FIREWORKS:for(int r=0;r<3*more;r++){float launch=r*.35f,lt=t-launch;if(lt<0)continue;ImVec2 start={mid.x+(fx_hash(a->seed,r,0)-.5f)*(high.x-low.x+60),low.y},burst={start.x+(fx_hash(a->seed,r,1)-.5f)*30,low.y-(45+fx_hash(a->seed,r,2)*45)*k};
    if(lt<.45f){float q=lt/.45f;ImVec2 now={start.x+(burst.x-start.x)*q,start.y+(burst.y-start.y)*q};ImDrawList_AddLine(dl,(ImVec2){now.x,now.y+5},now,fx_rgb(0xfff1b0,.9f),1.5f);continue;}
    float bt=lt-.45f,life=fmaxf(0,1-bt/1.1f);for(int s=0;s<14;s++){float ang=s*6.2832f/14+fx_hash(a->seed,r,3),v=(32+fx_hash(a->seed,r*20+s,4)*14)*k;
     ImVec2 at={burst.x+cosf(ang)*v*bt,burst.y+sinf(ang)*v*bt+30*bt*bt};ImDrawList_AddCircleFilled(dl,at,1.6f*k,fx_rgb(fx_palette(a,r*3+s%2),life),6);}}break;
  case CHAT_FX_ZZZ:for(int i=0;i<3*more;i++){float lt=t-i*.45f;if(lt<0)continue;float q=lt/1.4f;if(q>1)continue;
    ImDrawList_AddText_FontPtr(dl,a->font,a->font_size*(.7f+q*.6f)*k,(ImVec2){high.x+2+q*18+i*3,low.y-q*26},fx_rgb(a->has_color?a->color:0xb8c8ff,1-q),"z",NULL,0,NULL);}break;
  case CHAT_FX_SUN:{float rise=fx_ease(p/.4f),r=a->size.y*.75f*k;ImVec2 c={mid.x,high.y+r*.4f-rise*(r*1.3f)};ImU32 col=fx_rgb(a->has_color?a->color:0xffc94d,.55f*fade);
    for(int s=0;s<10;s++){float ang=s*.6283f+t*.8f;ImDrawList_AddLine(dl,(ImVec2){c.x+cosf(ang)*r*1.25f,c.y+sinf(ang)*r*1.25f},(ImVec2){c.x+cosf(ang)*r*1.7f,c.y+sinf(ang)*r*1.7f},col,2);}
    ImDrawList_AddCircleFilled(dl,c,r,col,24);}break;
  case CHAT_FX_CROWN:{float drop=fx_ease(p/.3f),bounce=p>.3f&&p<.5f?sinf((p-.3f)/.2f*3.14159f)*3:0,w=fminf(a->size.y*1.2f,a->size.x)*k,h=w*.6f;
    ImVec2 base={low.x+(high.x-low.x-w)*.5f,low.y-h*.35f-(1-drop)*30-bounce};ImU32 col=fx_rgb(a->has_color?a->color:0xffcf40,fade);
    ImDrawList_AddRectFilled(dl,(ImVec2){base.x,base.y+h*.55f},(ImVec2){base.x+w,base.y+h*.8f},col,1,0);
    for(int s=0;s<3;s++){float x=base.x+w*(s/2.f);ImDrawList_AddTriangleFilled(dl,(ImVec2){fmaxf(base.x,x-w*.22f),base.y+h*.56f},(ImVec2){fminf(base.x+w,x+w*.22f),base.y+h*.56f},(ImVec2){x,base.y},col);ImDrawList_AddCircleFilled(dl,(ImVec2){x,base.y},1.8f*k,fx_rgb(0xff5c7a,fade),6);}}break;
  case CHAT_FX_SNAKE:{float span=(high.x-low.x)+60,head=low.x-30+span*fx_ease(p/.85f),y=high.y+1;unsigned one=a->has_color?a->color:a->gold?0xffcf40:0x5ce07a,two=a->gold?0xfff1b0:0xffe14d;
    for(int s=11;s>=0;s--){float x=head-s*5*k;if(x<low.x-30)continue;ImDrawList_AddCircleFilled(dl,(ImVec2){x,y+sinf(x*.18f-t*6)*2.5f},(s?3.2f:3.8f)*k,fx_rgb(s%2?two:one,fade),10);}
    ImDrawList_AddCircleFilled(dl,(ImVec2){head+1.5f,y+sinf(head*.18f-t*6)*2.5f-1.2f},1.1f,fx_fade(0xff000000,fade),6);}break;
  case CHAT_FX_COINS:for(int i=0;i<8*more;i++){float vx=(fx_hash(a->seed,i,0)-.5f)*80*k,vy=-(75+fx_hash(a->seed,i,1)*45)*k,x=low.x+4+fx_hash(a->seed,i,7)*span+vx*t,y=mid.y+vy*t+110*t*t,r=3.6f*k,turn=fabsf(cosf(t*9+i));
    ImDrawList_AddEllipseFilled(dl,(ImVec2){x,y},(ImVec2){fmaxf(.6f,r*turn),r},fx_rgb(0xffcf40,fade),0,12);ImDrawList_AddEllipseFilled(dl,(ImVec2){x,y},(ImVec2){fmaxf(.3f,r*.55f*turn),r*.55f},fx_rgb(0xfff1b0,fade),0,10);}break;
  case CHAT_FX_HAZE:for(int i=0;i<10*more;i++){float d=fx_hash(a->seed,i,0)*.8f,lt=t-d;if(lt<0)continue;float q=fminf(1,lt/1.6f),x=mid.x+(fx_hash(a->seed,i,1)-.5f)*(high.x-low.x+30)+sinf(lt*1.5f+i)*6,y=mid.y-q*30;
    ImDrawList_AddCircleFilled(dl,(ImVec2){x,y},(4+q*9)*k,fx_rgb(a->has_color?a->color:0x7dff8a,.22f*(1-q)*fade),14);}break;
  case CHAT_FX_SHOCKWAVE:for(int r=0;r<2*more;r++){float q=(t-r*.18f)/.9f;if(q<0||q>1)continue;ImDrawList_AddCircle(dl,mid,(6+q*55)*k,fx_rgb(a->has_color?a->color:0xfff1b0,(1-q)*.85f),32,2.5f*(1-q)+.5f);}break;
  case CHAT_FX_SPARKLE:for(int i=0;i<8*more;i++){float d=fx_hash(a->seed,i,0)*.9f,lt=t-d;if(lt<0||lt>.7f)continue;float x=low.x-8+fx_hash(a->seed,i,1)*(high.x-low.x+16),y=low.y-6+fx_hash(a->seed,i,2)*(high.y-low.y+12);
    fx_star(dl,(ImVec2){x,y},(2+4*sinf(lt/.7f*3.14159f))*k,fx_rgb(a->gold?0xffe27a:a->has_color?a->color:0xfff6c8,1));}break;
  case CHAT_FX_ORBS:for(int i=0;i<14*more;i++){float ang=fx_hash(a->seed,i,0)*6.2832f,v=(40+fx_hash(a->seed,i,1)*50)*k,d=(1-expf(-t*2.6f))/2.6f;ImVec2 at={low.x+4+fx_hash(a->seed,i,7)*span+cosf(ang)*v*d,mid.y+sinf(ang)*v*d};
    ImU32 col=a->gold?fx_rgb(fx_gold[i%6],fade):fx_hue(fx_hash(a->seed,i,2),fade);ImDrawList_AddCircleFilled(dl,at,4.5f*k,fx_fade(col,.25f),10);ImDrawList_AddCircleFilled(dl,at,2.2f*k,col,8);}break;
  }
}
static bool fx_is_particles(int effect){return effect>=CHAT_FX_CONFETTI;}
// One trigger (or a whole message's text) at pos, size big, playing for t of duration.
static void fx_draw(ImDrawList* dl,ImVec2 pos,ImVec2 size,const char* s,const char* e,int effect,const chat_fx_trigger* trigger,bool combo,float t,float duration,uint64_t seed){
  fx_draw_args a={dl,igGetFont(),igGetFontSize(),pos,size,s,e,igGetColorU32_Col(ImGuiCol_Text,1),effect,t,fminf(1,t/duration),0,1,combo,fx_now.vip&&fx_config.vip_gold,trigger&&trigger->has_color,trigger?trigger->color:0,seed};
  a.scale=(trigger?trigger->size:1)*(combo?1.5f:1);a.amp=a.font_size*.32f*a.scale;
  ImVec2 high={pos.x+size.x,pos.y+size.y};
  // Reduce motion: only a soft glow.
  if(social_env->usr->usrs.chat_effects_reduce){if(s)fx_halo(&a,fx_rgb(a.has_color?a.color:0xfff1b0,.18f*sinf(3.14159f*a.p)),1.5f);if(s)ImDrawList_AddText_FontPtr(dl,a.font,a.font_size,pos,a.ink,s,e,0,NULL);return;}
  bool behind=effect==CHAT_FX_SUN||effect==CHAT_FX_HAZE;
  if(behind)fx_particles(&a,pos,high);
  if(s)switch(effect){
   case CHAT_FX_BOUNCE:fx_glyphs(&a,fx_shape_bounce);break;case CHAT_FX_WAVE:fx_glyphs(&a,fx_shape_wave);break;case CHAT_FX_WOBBLE:fx_glyphs(&a,fx_shape_wobble);break;
   case CHAT_FX_SHAKE:fx_glyphs(&a,fx_shape_shake);break;case CHAT_FX_POP:fx_glyphs(&a,fx_shape_pop);break;case CHAT_FX_DROOP:fx_glyphs(&a,fx_shape_droop);break;
   case CHAT_FX_SINK:fx_glyphs(&a,fx_shape_sink);break;case CHAT_FX_GROW:fx_glyphs(&a,fx_shape_grow);
    {float swipe=fminf(1,a.p*2.2f);ImDrawList_AddLine(dl,(ImVec2){pos.x,high.y},(ImVec2){pos.x+size.x*swipe,high.y},fx_rgb(a.has_color?a.color:0xff4d4d,1-fx_ease((a.p-.6f)/.4f)),2);}break;
   case CHAT_FX_FLASH:fx_glyphs(&a,fx_shape_flash);break;case CHAT_FX_SHIMMER:fx_glyphs(&a,fx_shape_shimmer);break;case CHAT_FX_RAINBOW:fx_glyphs(&a,fx_shape_rainbow);break;
   case CHAT_FX_SLOT:fx_glyphs(&a,fx_shape_slot);break;case CHAT_FX_FADE:fx_glyphs(&a,fx_shape_fade);break;
   case CHAT_FX_FROST:fx_halo(&a,fx_rgb(a.has_color?a.color:0xa8e8ff,.22f*sinf(3.14159f*a.p)),1.5f);fx_glyphs(&a,fx_shape_frost);break;
   case CHAT_FX_GLITCH:fx_glyphs(&a,fx_shape_glitch);break;
   case CHAT_FX_GLOW:{float k=sinf(3.14159f*a.p);ImU32 glow=fx_rgb(a.has_color?a.color:a.gold?0xffcf40:0xfff1b0,1);fx_halo(&a,fx_fade(glow,.28f*k),2);ImDrawList_AddText_FontPtr(dl,a.font,a.font_size,pos,fx_mix(a.ink,glow,k*.7f),s,e,0,NULL);}break;
   case CHAT_FX_FLIP:{float turn=a.p<.35f?fx_ease(a.p/.35f):a.p<.6f?1:1-fx_ease((a.p-.6f)/.35f);fx_text_turned(&a,turn*3.14159f);
    if(a.p>.3f&&a.p<.7f){for(int i=0;i<3;i++)fx_star(dl,(ImVec2){high.x+3+i*5,pos.y+2+i*4},(2.5f-i*.5f)*a.scale,fx_rgb(0xfff6c8,1));}}break;
   // Particles: the text shines a little while they fly.
   default:{float k=sinf(3.14159f*fminf(1,a.p*1.5f));ImDrawList_AddText_FontPtr(dl,a.font,a.font_size,pos,fx_mix(a.ink,fx_rgb(fx_palette(&a,0),1),k*.35f),s,e,0,NULL);}break;
  }
  if(!behind&&fx_is_particles(effect))fx_particles(&a,pos,high);
}
static uint64_t fx_mix_key(uint64_t key,uint64_t part){key^=part+0x9E3779B97F4A7C15ull+(key<<6)+(key>>2);return key;}
// A trigger found in the text being drawn: drawn at the cursor (the caller wrapped the line), playing or still.
static void fx_span(const char* s,const char* e,const chat_fx_match* m){
  const chat_fx_trigger* t=&fx_config.triggers[m->trigger];
  ImVec2 size;igCalcTextSize(&size,s,e,false,-1);ImVec2 pos;igGetCursorScreenPos(&pos);
  bool visible=igIsRectVisible_Vec2(pos,(ImVec2){pos.x+size.x,pos.y+size.y});
  igDummy(size);ImDrawList* dl=igGetWindowDrawList();
  float duration=fx_duration(t->effect)/t->speed,elapsed=0;uint64_t key=fx_mix_key(fx_mix_key(fx_now.key,m->start),(uint64_t)m->trigger+1);
  const fx_play* play=visible?fx_play_of(key,m->trigger,t->cooldown,duration,visible,&elapsed):NULL;
  if(play)fx_draw(dl,pos,size,s,e,t->effect,t,play->mode==2,elapsed,duration,key);
  else ImDrawList_AddText_Vec2(dl,pos,igGetColorU32_Col(ImGuiCol_Text,1),s,e);
}
// Which bytes of text no trigger may use: links, mentions, clan emojis, :name: codes and server IDs.
static int fx_find(const char* text,size_t length,const social_message* message,bool server_ids,chat_fx_match* out,int max){
  if(!fx_now.on||!length||length>=SOCIAL_TEXT*2)return 0;
  unsigned char blocked[SOCIAL_TEXT*2];memset(blocked,0,length);
  bool links=chat_has_links(text);
  for(size_t at=0;at<length;at++){
    chat_link link;size_t stop=at;char name[33];social_id emoji;unsigned id;
    if(links&&(text[at]=='['||text[at]=='h'||text[at]=='H')&&chat_link_at(text,at,length,&link))stop=link.end;
    else if(text[at]=='<'&&clan_emoji_token(text,at,length,name,&emoji,&stop)){}
    else if(server_ids&&chat_server_id_at(text,at,&id,&stop)){}
    else if(text[at]=='@'){stop=at+1;while(stop<length&&(isalnum((unsigned char)text[stop])||text[stop]=='_'||text[stop]=='.'||text[stop]=='-'))stop++;}
    else if(text[at]==':'){size_t k=at+1;while(k<length&&k-at<34&&(isalnum((unsigned char)text[k])||text[k]=='_'))k++;if(k<length&&text[k]==':'&&k>at+1)stop=k+1;}
    if(stop>at){memset(blocked+at,1,stop-at);at=stop-1;}
  }
  if(message)for(size_t k=0;k<message->mention_count;k++){int s=message->mentions[k].start,n=message->mentions[k].length;if(s>=0&&n>0&&(size_t)(s+n)<=length)memset(blocked+s,1,(size_t)n);}
  censor_block(blocked,length);
  return chat_fx_find(&fx_config,text,length,blocked,fx_now.chat,fx_now.vip,fx_today(),out,max);
}
// Send with effect: a VIP member's effect for the whole message, drawn over the text from low to high.
static void fx_whole(ImVec2 low,ImVec2 high){
  if(!fx_now.on||!fx_now.whole)return;int effect=chat_fx_kind(fx_now.whole);if(effect<0)return;
  ImVec2 size={high.x-low.x,high.y-low.y};if(size.x<=0||size.y<=0)return;
  bool visible=igIsRectVisible_Vec2(low,high);float duration=fx_duration(effect),elapsed=0;uint64_t key=fx_mix_key(fx_now.key,0xEFFEC7);
  const fx_play* play=fx_play_of(key,-1,0,duration,visible,&elapsed);
  if(play)fx_draw(igGetWindowDrawList(),low,size,NULL,NULL,effect,NULL,false,elapsed,duration,key);
}
// Send with effect: the VIP diamond beside a chat's input; the effect picked goes with the next message sent.
static const char* const fx_send_kinds[]={"confetti","hearts","balloons","snow","fireworks","coins","sparkle","shockwave","rainbow","glow"};
static void fx_effect_label(const char* kind,char* out,size_t size){char key[48];snprintf(key,sizeof(key),"TEXT_CHAT_FX_%s",kind);for(char* c=key;*c;c++)*c=(char)toupper((unsigned char)*c);snprintf(out,size,"%s",LocalizeText(key));}
static void fx_send_button(char* picked,size_t size){
  float side=igGetFrameHeight();bool on=picked[0]!=0;
  if(on)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.85f,.62f,.12f,.75f});
  bool open=igButton("##send_effect",(ImVec2){side,side});if(on)igPopStyleColor(1);
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);float icon=side*.62f;ui_social_vip_icon(lo.x+(side-icon)*.5f,lo.y+(side-icon)*.5f,icon,1);
  if(!ui_settings_seen("CHAT_SEND_EFFECT"))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()*.5f,lo.y-6,12,"CHAT_SEND_EFFECT");
  if(igIsItemHovered(0)){char name[64]="";if(on)fx_effect_label(picked,name,sizeof(name));char tip[256];snprintf(tip,sizeof(tip),"%s%s%s",LocalizeText("TEXT_CHAT_SEND_EFFECT"),on?"\n":"",name);igSetTooltip("%s",tip);}
  if(open){ui_settings_mark_seen("CHAT_SEND_EFFECT");igOpenPopup_Str("##send_effect_menu",0);}
  if(igBeginPopup("##send_effect_menu",0)){
    if(igSelectable_Bool(LocalizeLabel("TEXT_CHAT_SEND_EFFECT_NONE"),!on,0,(ImVec2){0,0}))picked[0]=0;
    for(size_t i=0;i<sizeof(fx_send_kinds)/sizeof(*fx_send_kinds);i++){char name[64];fx_effect_label(fx_send_kinds[i],name,sizeof(name));igPushID_Int((int)i);
      if(igSelectable_Bool(name,!strcmp(picked,fx_send_kinds[i]),0,(ImVec2){0,0}))snprintf(picked,size,"%s",fx_send_kinds[i]);igPopID();}
    igEndPopup();
  }
}
