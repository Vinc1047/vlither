/*
 * File:   app/src/ui/client_data_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - per-account lists synced through /v1/client-data; included by social_ui.c after the older account prefs
 *  - each part is only sent and applied while Synchronization configuration (sync_config_ui.inc) has it on
 *  - log out / switch: pending changes go right away under the old token (client_data_leave); closing the window
 *    waits up to CLIENT_DATA_CLOSE_WAIT for them behind "Closing Vlither..." (ui_social_closing)
 */
// Each account's own lists, synced through the server (backend client_data.go, NEXT_FEATURE_SET_2.md C3/B5, 2026-11-23):
// saved skins (My Skins), recent skins, recent player names, favourite servers, the last player name typed and the
// last server chosen. Included by social_ui.c.
//
// - The last document merged with the server is kept per account (client_data_<id>.json in the player's folder). The
//   lists on this PC are compared with it: an item it lacks is new (now), one it has keeps its time (an item moved up
//   a recent list is new again), one gone from this PC is sent as removed (a tombstone). The server merges (newest
//   wins, lists combined) and answers the merged document, which then replaces this PC's lists.
// - Signing in or switching to another account: the previous account's lists are kept in its file, the new one's are
//   loaded from its file (or, on a PC that never kept one for any account, the lists already here become its own;
//   else it starts empty), then synced. A change is sent within 20 s, and every 5 minutes the document is sent anyway
//   so changes from the player's other PCs arrive.
// - An older server without /v1/client-data (404): the older account prefs sync (above) goes on alone.
#include <stdarg.h>
#define CLIENT_DATA_SYNC_EVERY 300
#define CLIENT_DATA_CHANGE_WAIT 20
#define CLIENT_DATA_SKINS 256
#define CLIENT_DATA_CLOSE_WAIT 2.5
static struct {
  social_id account; int supported; /* -1 unknown, 0 no, 1 yes */
  double checked, posted, changed_at; char* cache; size_t cache_length; char* sent; unsigned rejoin_sent;
  // No document kept yet: the name and server as they were then, at time 0, so the account's own win the first merge.
  char seed[512];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job;
#endif
} client_data={.supported=-1};

typedef struct { char* text; size_t length, cap; bool failed; } cd_buf;
static void cd_put(cd_buf* b,const char* text,size_t n){
  if(b->failed)return;if(b->length+n+1>b->cap){size_t cap=b->cap?b->cap*2:4096;while(cap<b->length+n+1)cap*=2;char* grown=realloc(b->text,cap);if(!grown){b->failed=true;return;}b->text=grown;b->cap=cap;}
  memcpy(b->text+b->length,text,n);b->length+=n;b->text[b->length]=0;
}
static void cd_text(cd_buf* b,const char* text){cd_put(b,text,strlen(text));}
static void cd_string(cd_buf* b,const char* text){char* q=mg_mprintf("%m",MG_ESC(text));if(!q){b->failed=true;return;}cd_text(b,q);mg_free(q);}
static void cd_printf(cd_buf* b,const char* fmt,...){char piece[128];va_list ap;va_start(ap,fmt);int n=vsnprintf(piece,sizeof(piece),fmt,ap);va_end(ap);if(n>0)cd_put(b,piece,(size_t)(n<(int)sizeof(piece)?n:(int)sizeof(piece)-1));}

static void client_data_path(social_id id,char* out,size_t size){snprintf(out,size,"client_data_%llu.json",(unsigned long long)id);}
static char* client_data_read(social_id id,size_t* length){
  char name[64];client_data_path(id,name,sizeof(name));FILE* f=userdata_fopen(name,"rb");if(!f)return NULL;
  fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);if(n<=0||n>4*1024*1024){fclose(f);return NULL;}
  char* text=malloc((size_t)n+1);if(!text){fclose(f);return NULL;}size_t got=fread(text,1,(size_t)n,f);fclose(f);text[got]=0;*length=got;return text;
}
static void client_data_write(social_id id,const char* text,size_t length){char name[64];client_data_path(id,name,sizeof(name));FILE* f=userdata_fopen(name,"wb");if(!f)return;fwrite(text,1,length,f);fclose(f);}
// Whether this PC kept a document for any account (so a new one starts empty rather than taking these lists).
static bool client_data_any_kept(void){
  for(unsigned s=0;s<ACCOUNT_SLOTS;s++){account_cards_load();if(account_cards[s].id&&account_cards[s].id!=client_data.account){size_t n;char* t=client_data_read(account_cards[s].id,&n);if(t){free(t);return true;}}}
  return false;
}

// ---- the lists on this PC
typedef struct { char key[300]; long long t; bool del; skin_sync_entry skin; char id[12], region[16]; } cd_item;
static void cd_skin_key(const skin_sync_entry* e,char* out,size_t size){if(e->custom)snprintf(out,size,"%s|%s",e->name,e->code);else snprintf(out,size,"%s|#%u",e->name,e->default_skin);}
// A cached list's items (live and removed), in its order.
static int cd_cache_list(struct mg_str doc,const char* path,cd_item* out,int max){
  struct mg_str list=mg_json_get_tok(doc,path),item;int n=0;if(!list.len)return 0;
  for(size_t next=0;n<max&&(next=mg_json_next(list,next,NULL,&item))>0;){
    char* k=mg_json_get_str(item,"$.k");if(!k)continue;cd_item* x=&out[n++];memset(x,0,sizeof(*x));snprintf(x->key,sizeof(x->key),"%s",k);mg_free(k);
    x->t=mg_json_get_long(item,"$.t",0);bool del=false;mg_json_get_bool(item,"$.del",&del);x->del=del;
    char* v;if((v=mg_json_get_str(item,"$.name"))){snprintf(x->skin.name,sizeof(x->skin.name),"%s",v);mg_free(v);}
    if((v=mg_json_get_str(item,"$.code"))){snprintf(x->skin.code,sizeof(x->skin.code),"%s",v);mg_free(v);}
    bool custom=false;mg_json_get_bool(item,"$.custom",&custom);x->skin.custom=custom;x->skin.default_skin=(unsigned char)mg_json_get_long(item,"$.def",0);
    long acc=mg_json_get_long(item,"$.acc",0);x->skin.accessory=acc<0||acc>255?NO_ACCESSORY:(unsigned char)acc;x->skin.created_at=mg_json_get_long(item,"$.created",0);
    if((v=mg_json_get_str(item,"$.id"))){snprintf(x->id,sizeof(x->id),"%s",v);mg_free(v);}
    if((v=mg_json_get_str(item,"$.region"))){snprintf(x->region,sizeof(x->region),"%s",v);mg_free(v);}
  }
  return n;
}
static const cd_item* cd_find(const cd_item* list,int n,const char* key,int* live_index){int live=0;for(int i=0;i<n;i++){if(!strcmp(list[i].key,key)){if(live_index)*live_index=live;return &list[i];}if(!list[i].del)live++;}return NULL;}
// One list of the document: this PC's items (in their order) against the cached ones. ordered: a recent list, where an
// item moved up is new again.
// removals false: a list turned back on in Synchronization configuration, merged once without removing anything.
static void cd_list(cd_buf* b,const char* name,const cd_item* local,int local_n,const cd_item* cache,int cache_n,bool ordered,bool skins,long long now,bool removals){
  cd_printf(b,"\"%s\":[",name);bool first=true;
  for(int i=0;i<local_n;i++){int at=0;const cd_item* old=cd_find(cache,cache_n,local[i].key,&at);bool same=old&&!old->del&&(!skins||(old->skin.accessory==local[i].skin.accessory&&!strcmp(old->skin.code,local[i].skin.code)));
    long long t=same&&(!ordered||i>=at)?old->t:now-i;
    if(!first)cd_text(b,",");first=false;cd_text(b,"{\"k\":");cd_string(b,local[i].key);cd_printf(b,",\"t\":%lld",t);
    if(skins){cd_text(b,",\"name\":");cd_string(b,local[i].skin.name);if(local[i].skin.custom){cd_text(b,",\"code\":");cd_string(b,local[i].skin.code);cd_text(b,",\"custom\":true");}else cd_printf(b,",\"def\":%u",local[i].skin.default_skin);
      cd_printf(b,",\"acc\":%d,\"created\":%lld",local[i].skin.accessory>=NO_ACCESSORY?-1:local[i].skin.accessory,local[i].skin.created_at);}
    if(local[i].id[0]){cd_text(b,",\"id\":");cd_string(b,local[i].id);}if(local[i].region[0]){cd_text(b,",\"region\":");cd_string(b,local[i].region);}
    cd_text(b,"}");}
  // Removed here: sent as removed; ones removed before are sent again as they were.
  for(int i=0;removals&&i<cache_n;i++){bool here=false;for(int k=0;k<local_n&&!here;k++)here=!strcmp(local[k].key,cache[i].key);if(here)continue;
    if(!first)cd_text(b,",");first=false;cd_text(b,"{\"k\":");cd_string(b,cache[i].key);cd_printf(b,",\"t\":%lld,\"del\":true}",cache[i].del?cache[i].t:now);}
  cd_text(b,"]");
}
static void cd_value(cd_buf* b,const char* name,const char* value,struct mg_str cache,long long now){
  if(!cache.len)cache=mg_str(client_data.seed);
  char path[32];snprintf(path,sizeof(path),"$.%s.v",name);char* old=cache.len?mg_json_get_str(cache,path):NULL;snprintf(path,sizeof(path),"$.%s.t",name);
  long long t=old&&!strcmp(old,value)?mg_json_get_long(cache,path,now):now;mg_free(old);
  cd_printf(b,"\"%s\":{\"v\":",name);cd_string(b,value);cd_printf(b,",\"t\":%lld}",t);
}
// This PC's lists as a document, against the cached one.
static char* client_data_build(const user_settings* usrs,size_t* length){
  static cd_item local[CLIENT_DATA_SKINS],cache[CLIENT_DATA_SKINS+200];static skin_sync_entry skins[CLIENT_DATA_SKINS];
  struct mg_str doc=client_data.cache?mg_str_n(client_data.cache,client_data.cache_length):mg_str_n("",0);long long now=(long long)time(NULL);
  // Only what Synchronization configuration lets through (sync_config_ui.inc); a missing part leaves the account's
  // copy alone on the server. A value turned back on is not sent: the account's comes here instead.
  unsigned on=sync_mask(),rejoin=sync_rejoin&on;
  cd_buf b={0};cd_text(&b,"{\"data\":{");
  if((on&SYNC_NICKNAME)&&!(rejoin&SYNC_NICKNAME)){cd_value(&b,"nickname",usrs->nickname,doc,now);cd_text(&b,",");}
  if((on&SYNC_SERVER)&&!(rejoin&SYNC_SERVER)){cd_value(&b,"server",usrs->ipv4,doc,now);cd_text(&b,",");}
  // Names and favourites from the account prefs' own JSON (title_screen.c).
  static char prefs[ACCOUNT_PREFS_SIZE];int n=0,cn;size_t plen=ui_title_screen_account_prefs(usrs,prefs,sizeof(prefs));struct mg_str p=mg_str_n(prefs,plen),list,item;
  list=mg_json_get_tok(p,"$.names");if(list.len)for(size_t next=0;n<MAX_RECENT_NAMES&&(next=mg_json_next(list,next,NULL,&item))>0;){char* v=mg_json_get_str(item,"$");if(v&&v[0]&&!cd_find(local,n,v,NULL)){memset(&local[n],0,sizeof(cd_item));snprintf(local[n++].key,sizeof(local[0].key),"%s",v);}mg_free(v);}
  if(on&SYNC_NAMES){cn=cd_cache_list(doc,"$.names",cache,MAX_RECENT_NAMES+200);cd_list(&b,"names",local,n,cache,cn,true,false,now,!(rejoin&SYNC_NAMES));cd_text(&b,",");}n=0;
  list=mg_json_get_tok(p,"$.favorites");if(list.len)for(size_t next=0;n<64&&(next=mg_json_next(list,next,NULL,&item))>0;){char* a=mg_json_get_str(item,"$.address");if(a&&!cd_find(local,n,a,NULL)){cd_item* x=&local[n++];memset(x,0,sizeof(*x));snprintf(x->key,sizeof(x->key),"%s",a);
    char* v=mg_json_get_str(item,"$.id");if(v){snprintf(x->id,sizeof(x->id),"%s",v);mg_free(v);}v=mg_json_get_str(item,"$.region");if(v){snprintf(x->region,sizeof(x->region),"%s",v);mg_free(v);}}mg_free(a);}
  if(on&SYNC_FAVORITES){cn=cd_cache_list(doc,"$.favorites",cache,64+200);cd_list(&b,"favorites",local,n,cache,cn,false,false,now,!(rejoin&SYNC_FAVORITES));cd_text(&b,",");}
  for(int pass=0;pass<2;pass++){bool recent=pass==1;unsigned bit=recent?SYNC_RECENT_SKINS:SYNC_SAVED_SKINS;if(!(on&bit))continue;int count=ui_skin_editor_sync_get(recent,skins,CLIENT_DATA_SKINS);n=0;
    for(int i=0;i<count;i++){cd_item x={0};x.skin=skins[i];cd_skin_key(&skins[i],x.key,sizeof(x.key));if(!cd_find(local,n,x.key,NULL))local[n++]=x;}
    cn=cd_cache_list(doc,recent?"$.recentSkins":"$.savedSkins",cache,CLIENT_DATA_SKINS+200);cd_list(&b,recent?"recentSkins":"savedSkins",local,n,cache,cn,recent,true,now,!(rejoin&bit));cd_text(&b,",");}
  if(!b.failed&&b.text[b.length-1]==',')b.text[--b.length]=0;
  cd_text(&b,"}}");
  if(b.failed){free(b.text);return NULL;}*length=b.length;return b.text;
}
// The account's document replaces this PC's lists.
static int cd_order_created(const void* a,const void* b){long long x=((const skin_sync_entry*)a)->created_at,y=((const skin_sync_entry*)b)->created_at;return x<y?-1:x>y;}
// Parts turned off in Synchronization configuration keep this PC's own.
static void client_data_apply(user_settings* usrs,struct mg_str doc){
  static cd_item items[CLIENT_DATA_SKINS+200];static skin_sync_entry skins[CLIENT_DATA_SKINS];static char prefs[ACCOUNT_PREFS_SIZE];
  unsigned on=sync_mask();size_t plen=ui_title_screen_account_prefs(usrs,prefs,sizeof(prefs));struct mg_str local=mg_str_n(prefs,plen),raw;
  char* v=(on&SYNC_SERVER)?mg_json_get_str(doc,"$.server.v"):NULL;if(v){if(strlen(v)<sizeof(usrs->ipv4)&&strspn(v,"0123456789.:")==strlen(v))snprintf(usrs->ipv4,sizeof(usrs->ipv4),"%s",v);mg_free(v);}
  // Names and favourites through the account prefs' JSON.
  cd_buf b={0};cd_text(&b,"{\"nickname\":");v=(on&SYNC_NICKNAME)?mg_json_get_str(doc,"$.nickname.v"):NULL;cd_string(&b,v?v:usrs->nickname);mg_free(v);
  cd_text(&b,",\"names\":");
  if(!(on&SYNC_NAMES)){raw=mg_json_get_tok(local,"$.names");cd_put(&b,raw.len?raw.buf:"[]",raw.len?raw.len:2);}
  else{cd_text(&b,"[");int n=cd_cache_list(doc,"$.names",items,MAX_RECENT_NAMES+200);bool first=true;for(int i=0;i<n;i++)if(!items[i].del){if(!first)cd_text(&b,",");first=false;cd_string(&b,items[i].key);}cd_text(&b,"]");}
  cd_text(&b,",\"favorites\":");
  if(!(on&SYNC_FAVORITES)){raw=mg_json_get_tok(local,"$.favorites");cd_put(&b,raw.len?raw.buf:"[]",raw.len?raw.len:2);}
  else{cd_text(&b,"[");int n=cd_cache_list(doc,"$.favorites",items,64+200);bool first=true;
  for(int i=0;i<n;i++)if(!items[i].del){if(!first)cd_text(&b,",");first=false;cd_text(&b,"{\"address\":");cd_string(&b,items[i].key);if(items[i].id[0]){cd_text(&b,",\"id\":");cd_string(&b,items[i].id);}if(items[i].region[0]){cd_text(&b,",\"region\":");cd_string(&b,items[i].region);}cd_text(&b,"}");}
  cd_text(&b,"]");}
  cd_text(&b,"}");if(!b.failed)ui_title_screen_apply_account_prefs(usrs,b.text,b.length);free(b.text);
  for(int pass=0;pass<2;pass++){bool recent=pass==1;if(!(on&(recent?SYNC_RECENT_SKINS:SYNC_SAVED_SKINS)))continue;int n=cd_cache_list(doc,recent?"$.recentSkins":"$.savedSkins",items,CLIENT_DATA_SKINS+200);int count=0;
    for(int i=0;i<n&&count<CLIENT_DATA_SKINS;i++)if(!items[i].del)skins[count++]=items[i].skin;
    // My Skins keep the order they were saved in; recent ones the newest first, as the server sends them.
    if(!recent)qsort(skins,(size_t)count,sizeof(skins[0]),cd_order_created);
    ui_skin_editor_sync_set(recent,skins,count);}
}
static void client_data_keep(social_id id,const char* text,size_t length){
  client_data.seed[0]=0;free(client_data.cache);client_data.cache=malloc(length+1);if(!client_data.cache){client_data.cache_length=0;return;}memcpy(client_data.cache,text,length);client_data.cache[length]=0;client_data.cache_length=length;
  if(id)client_data_write(id,text,length);
}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static void client_data_send(const user_settings* usrs){
  size_t length=0;char* body=client_data_build(usrs,&length);char url[512];if(!body)return;
  if(!social_remote_address(&service,"/v1/client-data",url,sizeof(url))){free(body);return;}
  client_data.job=social_https_begin(url,service.session.token,body);client_data.posted=igGetTime();free(client_data.sent);client_data.sent=body;
  client_data.rejoin_sent=sync_rejoin&sync_mask();
}
#endif
// Every frame (from the account prefs' poll).
static void client_data_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  const social_snapshot* d=social_service_get(&service);double now=igGetTime();
  if(client_data.job){if(!InterlockedCompareExchange(&client_data.job->done,0,0))return;
    social_https_job* j=client_data.job;client_data.job=NULL;
    if(j->status==404||j->status==405)client_data.supported=0;
    else if(j->status==200&&j->response&&social_env){struct mg_str body=mg_str_n(j->response,j->length);int length=0,at=mg_json_get(body,"$.data",&length);
      if(at>=0&&length>1&&j->response[at]=='{'&&client_data.account==d->self_id){client_data.supported=1;client_data_apply(&social_env->usr->usrs,mg_str_n(j->response+at,(size_t)length));client_data_keep(client_data.account,j->response+at,(size_t)length);sync_rejoin&=~client_data.rejoin_sent;}}
    social_https_release(j);return;}
  // Only while the session and the snapshot are the same account (a switch changes the session first).
  if(client_data.supported==0||!social_env||!d||!d->available||!d->self_id||!service.session.token[0]||service.session.user_id!=d->self_id)return;
  user_settings* usrs=&social_env->usr->usrs;
  if(client_data.account!=d->self_id){
    // The previous account keeps what is here as its own (sent at its next sign-in).
    if(client_data.account&&client_data.cache){size_t n;char* doc=client_data_build(usrs,&n);if(doc){struct mg_str body=mg_str_n(doc,n);int length=0,at=mg_json_get(body,"$.data",&length);if(at>=0)client_data_write(client_data.account,doc+at,(size_t)length);free(doc);}}
    social_id previous=client_data.account;client_data.account=d->self_id;free(client_data.cache);client_data.cache=NULL;client_data.cache_length=0;
    size_t n=0;char* kept=client_data_read(d->self_id,&n);
    // A switch loads the account's lists; at the game's start the lists here are its own already (changes made since
    // the last sync are found against its document and sent).
    if(kept){if(previous)client_data_apply(usrs,mg_str_n(kept,n));client_data.cache=kept;client_data.cache_length=n;}
    // An account this PC never kept lists for: the lists here become its own on a PC used by one account so far,
    // else it starts empty (they are the other account's).
    // The name in the input goes too, else the other account's would be sent as this one's.
    else if(previous||client_data_any_kept()){const char* empty="{\"nickname\":{\"v\":\"\",\"t\":0},\"names\":[],\"favorites\":[],\"savedSkins\":[],\"recentSkins\":[]}";client_data_apply(usrs,mg_str_n(empty,strlen(empty)));}
    // First sync without a kept document: sent with "now" they beat the name and server the account already has.
    client_data.seed[0]=0;
    if(!kept){char* seed=mg_mprintf("{\"nickname\":{\"v\":%m,\"t\":0},\"server\":{\"v\":%m,\"t\":0}}",MG_ESC(usrs->nickname),MG_ESC(usrs->ipv4));
      if(seed&&strlen(seed)<sizeof(client_data.seed))snprintf(client_data.seed,sizeof(client_data.seed),"%s",seed);mg_free(seed);}
    client_data_send(usrs);client_data.checked=now;return;
  }
  // A change: sent within CLIENT_DATA_CHANGE_WAIT seconds; and every CLIENT_DATA_SYNC_EVERY anyway.
  if(now-client_data.checked<5)return;client_data.checked=now;
  // Something turned back on: merged with the account's at once (a failed try waits like a change does).
  if((sync_rejoin&sync_mask())&&now-client_data.posted>=CLIENT_DATA_CHANGE_WAIT){client_data.changed_at=0;client_data_send(usrs);return;}
  size_t n=0;char* doc=client_data_build(usrs,&n);if(!doc)return;
  bool changed=!client_data.sent||strcmp(doc,client_data.sent);free(doc);
  if(changed&&!client_data.changed_at)client_data.changed_at=now;
  if((changed&&now-client_data.changed_at>=CLIENT_DATA_CHANGE_WAIT)||now-client_data.posted>=CLIENT_DATA_SYNC_EVERY){client_data.changed_at=0;client_data_send(usrs);}
#endif
}

// Whether this PC has something the account's server copy lacks (or a send is still on its way).
static bool client_data_pending(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!social_env||client_data.supported==0||!client_data.account||service.session.user_id!=client_data.account||!service.session.token[0])return false;
  if(client_data.job)return true;
  size_t n=0;char* doc=client_data_build(&social_env->usr->usrs,&n);if(!doc)return false;
  bool changed=!client_data.sent||strcmp(doc,client_data.sent);free(doc);return changed;
#else
  return false;
#endif
}
// Log out or a switch: changes made since the last sync go now, while the session is still the account's. The
// answer is not applied (the switch keeps this PC's lists in the account's file anyway).
static void client_data_leave(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!client_data_pending())return;
  if(client_data.job){social_https_release(client_data.job);client_data.job=NULL;}
  client_data_send(&social_env->usr->usrs);
  if(client_data.job){social_https_release(client_data.job);client_data.job=NULL;}
  client_data.changed_at=0;
#endif
}
// The window was closed: true while the last changes are still being sent, at most CLIENT_DATA_CLOSE_WAIT seconds.
// Never blocks, the frame loop keeps drawing "Closing Vlither..." meanwhile.
static struct{bool started,waiting;double until;}client_closing;
bool ui_social_closing(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  double now=(double)mg_millis()/1000.0;
  if(!client_closing.started){
    client_closing.started=true;client_closing.until=now+CLIENT_DATA_CLOSE_WAIT;
    if(!client_data_pending())return false;
    // A send already on its way is waited for when nothing changed since; else this PC's newest goes instead.
    size_t n=0;char* doc=client_data_build(&social_env->usr->usrs,&n);bool newer=doc&&(!client_data.sent||strcmp(doc,client_data.sent));free(doc);
    if(newer){if(client_data.job){social_https_release(client_data.job);client_data.job=NULL;}client_data_send(&social_env->usr->usrs);}
    client_closing.waiting=client_data.job!=NULL;
  }
  if(!client_closing.waiting)return false;
  if(now>=client_closing.until||!client_data.job||InterlockedCompareExchange(&client_data.job->done,0,0)){client_closing.waiting=false;return false;}
  return true;
#else
  return false;
#endif
}
void ui_social_closing_draw(void){
  if(!client_closing.waiting)return;
  ImGuiViewport* v=igGetMainViewport();ImDrawList* dl=igGetForegroundDrawList_ViewportPtr(v);
  ImDrawList_AddRectFilled(dl,v->Pos,(ImVec2){v->Pos.x+v->Size.x,v->Pos.y+v->Size.y},igGetColorU32_Vec4((ImVec4){0,0,0,.6f}),0,0);
  const char* text=LocalizeText("TEXT_CLOSING_VLITHER");ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);
  ImDrawList_AddText_Vec2(dl,(ImVec2){v->Pos.x+(v->Size.x-size.x)*.5f,v->Pos.y+(v->Size.y-size.y)*.5f},igGetColorU32_Vec4((ImVec4){1,1,1,1}),text,NULL);
}
