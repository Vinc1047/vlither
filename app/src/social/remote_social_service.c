/*
 * File:   app/src/social/remote_social_service.c
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - talks to the backend: commands, snapshots, JSON parsing; send new fields only when used (old backends)
 *  - the picture cache (img_cache) is shared by every running client, in the accounts' hidden data folder
 */
#include "../ui/music_rooms.h"
#include "../localization.h"
#include "social_service.h"
// Set by the account switcher (ui/accounts_ui.inc) for the next password login: the install it comes from (backend installs.go).
char social_login_install[33];
#include "../external/mongoose.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "social_https.h"
#include "build_check.h"
#include "game_result_outbox.h"
#include "../network/server_address.h"
#include "score_flags.h"
#include "../userdata.h"
#include <external/stb/stb_image.h>
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <direct.h>
#else
#include <glob.h>
#include <sys/stat.h>
#endif

// Poll-driven HTTP: no blocking I/O or mutation retries on the render path.
// ---- pictures: avatars, clan icons, banners and snake tags are kept in img_cache between runs
enum {PICTURE_AVATAR,PICTURE_ICON,PICTURE_BANNER,PICTURE_STREAM,PICTURE_TAG};
// The biggest picture, a banner, in bytes.
#define PICTURE_BYTES (SOCIAL_BANNER_W*SOCIAL_BANNER_H*4)
// Pictures asked from the server with one snapshot, and picture files opened for one.
#define PICTURE_NEEDS 24
#define PICTURE_READS 96
typedef struct clan_setting {social_id team;int action,value,server_value;uint64_t requested,resolved,sent;int sent_value;bool server_known;} clan_setting;
enum { REQUEST_PARTNER_SPECTATOR = 11 };
typedef struct remote_state {
  struct mg_mgr mgr; struct mg_connection* connection; social_service* service;
  char result_path[GAME_RESULT_PATH_MAX],result_failed[GAME_RESULT_PATH_MAX];uint64_t result_retry;
  char url[192]; char* queue[32]; int actions[32]; unsigned head, count;
  bool decoration_command;
  struct { const char* body; social_message message; bool music; } pending[33];
  size_t pending_count;
  social_id pending_id;
  struct { social_id server, local; bool music; } post_rows[128];
  size_t next_post_row;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* https;
#endif
  bool secure;
  bool client_started;char client_instance[65];
  char* signup_body;int signup_kind;social_action signup_action;
  clan_setting settings[SOCIAL_TEAMS*2];int sent_setting;int action_channel;
  social_id avatar_wanted,avatar_sent,avatar_loaded;char* avatar_original;
  bool stream_wanted,stream_sent,stream_loaded; // the slot holds a stream preview, not an avatar
  // A linked site's icon for the link confirmation (/v1/link-preview): the host asked for, sent, answered, and its PNG in base64.
  char icon_wanted[256],icon_sent[256],icon_loaded[256];char* icon_image;
  uint64_t privacy_requested,privacy_resolved,privacy_sent;
  unsigned privacy_value,privacy_sent_value,server_privacy;bool server_privacy_known;
  uint64_t active_requested,active_sent,active_resolved;
  social_id active_value,active_sent_value,server_active;int64_t server_active_changed;bool server_active_known;
 social_id delivery_acked,delivery_sent,claim_announcement_sent;
  uint64_t next_poll, deadline, last_snapshot; int kind, action; unsigned command_burst; bool identity_failed, saw_response, refresh;
  social_id spectator_wanted, spectator_sent;
  bool spectator_pending, spectator_failed;
  social_snapshot* spectator_view;
  char etag[40];bool full_snapshot;int directory_region,directory_offset;
  // Pictures the last snapshot named by a hash this client has no copy of, as the next request's need= list,
  // and the one asked before it. The rest counts the picture files opened for one snapshot.
  char need[PICTURE_NEEDS*26],need_asked[PICTURE_NEEDS*26];int need_count,cache_reads;bool reads_left;
} remote_state;
// The proof waiting for the next presence report (social_set_seen_proof).
static char* seen_proof;
static void copy(char* out,size_t cap,const char* in) {
  size_t i=0;for(;in&&in[i]&&i+1<cap;i++){unsigned char c=in[i];out[i]=c>=32||c=='\n'||c=='\t'?(char)c:'?';}
  if(in&&in[i]){size_t begin=i;while(begin&&((unsigned char)out[begin-1]&0xc0)==0x80)begin--;if(begin&&((unsigned char)out[begin-1]&0x80))i=begin-1;}out[i]=0;
}
// A name as shown: without the spaces before or after it (the server keeps it as it is).
static void trim_shown(char* text){size_t start=0,n=strlen(text);while(text[start]==' ')start++;while(n>start&&text[n-1]==' ')n--;memmove(text,text+start,n-start);text[n-start]=0;}
static void jt(struct mg_str j,const char* path,char* out,size_t cap){char* str=mg_json_get_str(j,path);copy(out,cap,str);mg_free(str);}
static void jt_document(struct mg_str j,const char* path,char* out,size_t cap){char* str=mg_json_get_str(j,path);snprintf(out,cap,"%s",str?str:"");mg_free(str);}
void social_json_localized(struct mg_str j,const char* field,char* out,size_t cap){
  char path[96],id[96];snprintf(path,sizeof(path),"$.%sLocale.id",field);jt(j,path,id,sizeof(id));
  if(!id[0]){snprintf(path,sizeof(path),"$.%s",field);jt(j,path,out,cap);char english[2048];snprintf(english,sizeof(english),"%s",out);copy(out,cap,LocalizeLegacyText(english));return;}
  char storage[16][SOCIAL_TEXT];const char* args[16];size_t n=0;
  for(;n<16;n++){snprintf(path,sizeof(path),"$.%sLocale.args[%zu]",field,n);if(!mg_json_get_tok(j,path).len)break;jt(j,path,storage[n],sizeof(storage[n]));args[n]=storage[n];}
  if(n&&!strcmp(id,"SERVER_ACHIEVEMENT_UNLOCKED"))args[0]=LocalizeLegacyText(storage[0]);
  LocalizeServerText(out,cap,id,args,n);
}
// A full 32-bit id. mg_json_get_long cannot carry one on Windows, where long
// is 32 bits: every value from 2^31 up comes out as the same number.
static social_id json_id(struct mg_str j,const char* path){double value=0;return mg_json_get_num(j,path,&value)&&value>=0&&value<=4294967295.0?(social_id)value:0;}
// The bytes of the picture being read: as the server sent it, or as a file of the picture cache holds it.
static unsigned char picture_data[PICTURE_BYTES+4];
// FNV-1a, as the server names a picture.
static uint64_t picture_hash(const unsigned char* data,size_t bytes){uint64_t hash=14695981039346656037ull;for(size_t i=0;i<bytes;i++)hash=(hash^data[i])*1099511628211ull;return hash;}
// Those bytes as the pixels the interface draws: 64 x 64, a banner 512 x 128. Pictures from when they were
// stored smaller (half that, a banner also a quarter or an eighth) are enlarged. A banner may also come as a
// PNG (the server keeps new ones so), scaled to its size.
static bool picture_pixels(int kind,const unsigned char* data,size_t bytes,uint32_t* pixels){
  int w=kind==PICTURE_BANNER?SOCIAL_BANNER_W:64,h=kind==PICTURE_BANNER?SOCIAL_BANNER_H:64,scale=0;
  if(kind==PICTURE_BANNER&&bytes>8&&!memcmp(data,"\x89PNG",4)){
    int pw=0,ph=0,pc=0;if(!stbi_info_from_memory(data,(int)bytes,&pw,&ph,&pc)||pw<1||ph<1||pw>2048||ph>2048)return false;
    unsigned char* image=stbi_load_from_memory(data,(int)bytes,&pw,&ph,&pc,4);if(!image)return false;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)memcpy(&pixels[y*w+x],image+4*((size_t)(y*ph/h)*pw+x*pw/w),4);
    stbi_image_free(image);return true;
  }
  for(int step=1;step<=(kind==PICTURE_BANNER?8:2);step*=2)if(bytes==(size_t)(w/step)*(h/step)*4)scale=step;
  if(!scale)return false;
  if(scale==1){memcpy(pixels,data,bytes);return true;}
  for(int y=0;y<h;y++)for(int x=0;x<w;x++)memcpy(&pixels[y*w+x],data+4*((y/scale)*(w/scale)+x/scale),4);
  return true;
}
// Reads the picture at path into picture_data. Returns its bytes, 0 when the value is no picture.
static size_t json_picture(struct mg_str j,const char* path){
  char* str=mg_json_get_str(j,path);if(!str)return 0;
  size_t n=strlen(str),bytes=0;if(n>=4&&str[0]!='#'&&n<=(PICTURE_BYTES+2)/3*4)bytes=mg_base64_decode(str,n,(char*)picture_data,sizeof(picture_data));
  mg_free(str);return bytes;
}
// The picture cache sits in the hidden data folder of the accounts (userdata.h), one for every install and
// account on this machine, so several running clients share it. Falls back to app/res when that folder is missing.
// The cache of older builds in app/res/img_cache is moved over once (a picture already there is dropped).
static void picture_cache_adopt(const char* dir){
#if !defined(VLITHER_USERDATA_LOCAL)
  char from[USERDATA_PATH_MAX],to[USERDATA_PATH_MAX];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  WIN32_FIND_DATAA found;HANDLE search=FindFirstFileA("app/res/img_cache/*",&found);
  if(search!=INVALID_HANDLE_VALUE){do{
    if(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;
    snprintf(from,sizeof(from),"app/res/img_cache/%s",found.cFileName);snprintf(to,sizeof(to),"%s/%s",dir,found.cFileName);
    if(rename(from,to))remove(from);
  }while(FindNextFileA(search,&found));FindClose(search);}
  _rmdir("app/res/img_cache");
#else
  glob_t found;if(!glob("app/res/img_cache/*",0,NULL,&found)){for(size_t i=0;i<found.gl_pathc;i++){
    const char* name=strrchr(found.gl_pathv[i],'/');snprintf(to,sizeof(to),"%s%s",dir,name);
    snprintf(from,sizeof(from),"%s",found.gl_pathv[i]);if(rename(from,to))remove(from);
  }globfree(&found);}
  rmdir("app/res/img_cache");
#endif
#else
  (void)dir;
#endif
}
static const char* picture_cache(void){
  static char dir[USERDATA_PATH_MAX];
  if(dir[0])return dir;
  // built aside and copied last, so a second thread never sees half a path
  char base[USERDATA_PATH_MAX-16],made[USERDATA_PATH_MAX];
  if(!userdata_dir(base,sizeof(base)))snprintf(made,sizeof(made),"app/res/img_cache");
  else{
    snprintf(made,sizeof(made),"%simg_cache",base);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    _mkdir(made);
#else
    mkdir(made,0755);
#endif
    picture_cache_adopt(made);
  }
  memcpy(dir,made,sizeof(dir));
  return dir;
}
// img_cache/id_100026_profilepic_<hash>: one file a picture, holding the bytes the hash was made of.
static const char* picture_kind(int kind){return kind==PICTURE_AVATAR?"profilepic":kind==PICTURE_ICON?"clanicon":kind==PICTURE_TAG?"snaketag":"clanbanner";}
static void picture_file(char* out,size_t cap,int kind,social_id id,uint64_t hash){snprintf(out,cap,"%s/id_%u_%s_%016llx",picture_cache(),id,picture_kind(kind),(unsigned long long)hash);}
static bool picture_cache_load(int kind,social_id id,uint64_t hash,uint32_t* pixels){
  char path[USERDATA_PATH_MAX];picture_file(path,sizeof(path),kind,id,hash);
  FILE* f=fopen(path,"rb");if(!f)return false;
  size_t bytes=fread(picture_data,1,sizeof(picture_data),f);fclose(f);
  // A file that is not what its name says is thrown away, and the picture downloaded again.
  if(picture_hash(picture_data,bytes)!=hash||!picture_pixels(kind,picture_data,bytes,pixels)){remove(path);return false;}
  return true;
}
// Keeps a picture that arrived, in place of the one the same player or clan had before.
static void picture_cache_store(int kind,social_id id,uint64_t hash,const unsigned char* data,size_t bytes){
  char path[USERDATA_PATH_MAX],older[USERDATA_PATH_MAX],part[USERDATA_PATH_MAX+24];picture_file(path,sizeof(path),kind,id,hash);
  FILE* f=fopen(path,"rb");if(f){fclose(f);return;}
  const char* cache=picture_cache();
  snprintf(older,sizeof(older),"%s/id_%u_%s_*",cache,id,picture_kind(kind));
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  _mkdir(cache);
  WIN32_FIND_DATAA found;HANDLE search=FindFirstFileA(older,&found);
  if(search!=INVALID_HANDLE_VALUE){do{snprintf(older,sizeof(older),"%s/%s",cache,found.cFileName);remove(older);}while(FindNextFileA(search,&found));FindClose(search);}
#else
  mkdir(cache,0755);
  glob_t found;if(!glob(older,0,NULL,&found)){for(size_t i=0;i<found.gl_pathc;i++)remove(found.gl_pathv[i]);globfree(&found);}
#endif
  // Written under another name first: another running client may be storing the same picture.
  snprintf(part,sizeof(part),"%s.%08x.part",path,(unsigned)(mg_millis()*2654435761u^(uintptr_t)&f));
  f=fopen(part,"wb");if(!f)return;
  bool written=fwrite(data,1,bytes,f)==bytes;
  if(fclose(f)||!written||rename(part,path))remove(part);
}
// One picture of a snapshot, as pixels. The server sends
//   the picture itself: new to this client, or asked for with need=;
//   "#" and its hash:   the copy held in memory or in the picture cache is used when it has that hash,
//                       and the picture is asked for with the next snapshot when there is none;
//   "=":                (stream previews, and servers from before the hashes) unchanged, the copy held is used.
// held is that copy from the snapshot before, with its hash.
static bool kept_picture(remote_state* r,struct mg_str item,const char* path,int kind,social_id id,uint32_t* pixels,uint64_t* hash,const uint32_t* held,uint64_t held_hash,size_t bytes){
  uint64_t none=0;if(!hash)hash=&none;
  *hash=0;
  size_t got=json_picture(item,path);
  if(got){
    if(!picture_pixels(kind,picture_data,got,pixels))return false;
    if(kind!=PICTURE_STREAM){*hash=picture_hash(picture_data,got);picture_cache_store(kind,id,*hash,picture_data,got);}
    return true;
  }
  int length=0,offset=mg_json_get(item,path,&length);
  if(offset<0)return false;
  const char* text=item.buf+offset;
  if(length==3&&!memcmp(text,"\"=\"",3)){
    if(held){memcpy(pixels,held,bytes);*hash=held_hash;return true;}
    if(r)r->full_snapshot=true;
    return false;
  }
  if(length!=19||text[1]!='#'||kind==PICTURE_STREAM)return false;
  char digits[17];memcpy(digits,text+2,16);digits[16]=0;
  uint64_t wanted=strtoull(digits,NULL,16);
  if(held&&held_hash==wanted){memcpy(pixels,held,bytes);*hash=wanted;return true;}
  if(r&&r->cache_reads<PICTURE_READS){
    r->cache_reads++;
    if(picture_cache_load(kind,id,wanted,pixels)){*hash=wanted;return true;}
    if(r->need_count<PICTURE_NEEDS){size_t used=strlen(r->need);snprintf(r->need+used,sizeof(r->need)-used,"%s%c%u",used?",":"",kind==PICTURE_AVATAR?'u':kind==PICTURE_ICON?'i':kind==PICTURE_TAG?'t':'b',id);r->need_count++;}
    else r->reads_left=true;
  } else if(r)r->reads_left=true;
  // Until the new picture is here the one before it stays.
  if(held){memcpy(pixels,held,bytes);*hash=held_hash;return true;}
  return false;
}
#include "clan_marker_cache.inc"

// After a snapshot: pictures still missing are asked for right away, as long as each round brings some.
static void pictures_follow_up(remote_state* r){
  bool stuck=r->need[0]&&!strcmp(r->need,r->need_asked);
  snprintf(r->need_asked,sizeof(r->need_asked),"%s",r->need);
  // More files to look at than one snapshot may open: the same snapshot is asked for again.
  if(r->reads_left)r->etag[0]=0;
  if((r->need[0]&&!stuck)||r->reads_left)r->refresh=true;
}
static void feedback(remote_state* r,const char* message,bool error) {
  if(r->decoration_command){
    r->service->decoration_feedback_revision++;
    r->service->decoration_feedback_error=error;
  }
 if(r->action==SOCIAL_SEND_ANNOUNCEMENT){r->service->announcement_feedback_revision++;r->service->announcement_feedback_error=error;copy(r->service->announcement_feedback,sizeof(r->service->announcement_feedback),message);}
  social_service* s=r->service;copy(s->feedback,sizeof(s->feedback),message);s->feedback_error=error;s->feedback_action=r->action;s->feedback_announcement_id=r->claim_announcement_sent;s->feedback_revision++;
  s->feedback_quiet=r->action==SOCIAL_SKIN_USE||r->action==SOCIAL_BUY_CHEST||r->action==SOCIAL_OPEN_CHEST||r->action==SOCIAL_INVENTORY_SEEN||r->action==SOCIAL_SEND_MESSAGE||r->action==SOCIAL_SEND_STAFF_MESSAGE||r->action==SOCIAL_MUSIC_CHAT||r->action==SOCIAL_VOTE_SKIN||r->action==SOCIAL_VOTE_MILESTONE||r->action==SOCIAL_MARK_READ||r->action==SOCIAL_AWAY_SEEN||r->action==SOCIAL_VOTE_ACHIEVEMENT||r->action==SOCIAL_SHARE_ACHIEVEMENT||r->action==SOCIAL_SHARE_CLIP||r->action==SOCIAL_FINISH_GAME||r->action==SOCIAL_REPORT_KILL||r->action==SOCIAL_VOTE_STREAM||r->action==SOCIAL_VOTE_TAG||r->action==SOCIAL_SET_TAG_LOOK||r->action==SOCIAL_WEAR_TAG;
  if(error)copy(s->error,sizeof(s->error),message);
}
static void privacy_apply(social_snapshot* snapshot,unsigned value){
  for(size_t i=0;i<snapshot->user_count;i++)if(snapshot->users[i].id==snapshot->self_id){
    social_profile* p=&snapshot->users[i];p->hidden_fields=value;p->friend_tracking=(value&128)!=0;p->share_milestones=(value&256)!=0;break;
  }
}
static void privacy_resolve(remote_state* r,bool success){
  if(r->privacy_sent>r->privacy_resolved)r->privacy_resolved=r->privacy_sent;
  if(success){r->server_privacy=r->privacy_sent_value;r->server_privacy_known=true;}
  else if(r->privacy_requested==r->privacy_resolved&&r->server_privacy_known)privacy_apply(&r->service->cache,r->server_privacy);
}
static void active_clan_apply(social_snapshot* snapshot,social_id clan,int64_t changed){
 for(size_t i=0;i<snapshot->user_count;i++)if(snapshot->users[i].id==snapshot->self_id){snapshot->users[i].active_team_id=clan;snapshot->users[i].active_changed=changed;break;}
}
static void active_clan_resolve(remote_state* r,bool success,struct mg_str response){
 if(r->active_sent>r->active_resolved)r->active_resolved=r->active_sent;
 if(success){r->server_active=mg_json_get_tok(response,"$.activeTeam").len?json_id(response,"$.activeTeam"):r->active_sent_value;r->server_active_known=true;double changed=0;if(mg_json_get_num(response,"$.activeChanged",&changed))r->server_active_changed=(int64_t)changed;}
 r->service->active_clan_pending=r->active_requested>r->active_resolved;
 if(!r->service->active_clan_pending&&r->server_active_known)active_clan_apply(&r->service->cache,r->server_active,r->server_active_changed);
}
static bool clan_setting_action(int action){return action==SOCIAL_SET_CLAN_PRIVACY||action==SOCIAL_SET_INVITE_POLICY||action==SOCIAL_SET_TEAM_COLOR;}
static int clan_setting_value(const social_team* team,int action){if(action==SOCIAL_SET_TEAM_COLOR)return team->has_tag_color?(int)team->tag_color:0xc0badb;return action==SOCIAL_SET_INVITE_POLICY?team->members_can_invite:(team->private_clan?1:0)|(team->hide_members?2:0);}
static void clan_setting_apply(social_snapshot* snapshot,const clan_setting* setting,int value){for(size_t i=0;i<snapshot->team_count;i++){social_team* team=&snapshot->teams[i];if(team->id!=setting->team)continue;if(setting->action==SOCIAL_SET_TEAM_COLOR){team->tag_color=(uint32_t)value;team->has_tag_color=true;}else if(setting->action==SOCIAL_SET_INVITE_POLICY)team->members_can_invite=value!=0;else{team->private_clan=(value&1)!=0;team->hide_members=(value&2)!=0;}break;}}
static int clan_setting_slot(remote_state* r,social_id team,int action){int available=-1;for(int i=0;i<SOCIAL_TEAMS*2;i++){clan_setting* setting=&r->settings[i];if(setting->team==team&&setting->action==action)return i;if(!setting->team||(setting->requested==setting->resolved&&available<0))available=i;}if(available<0)return -1;clan_setting* setting=&r->settings[available];memset(setting,0,sizeof(*setting));setting->team=team;setting->action=action;const social_team* current=social_get_team(&r->service->cache,team);if(current){setting->server_value=clan_setting_value(current,action);setting->server_known=true;}return available;}
static void clan_setting_resolve(remote_state* r,bool success){if(r->sent_setting<0||r->sent_setting>=SOCIAL_TEAMS*2)return;clan_setting* setting=&r->settings[r->sent_setting];setting->resolved=setting->sent;if(success){setting->server_value=setting->sent_value;setting->server_known=true;}else if(setting->requested==setting->resolved&&setting->server_known)clan_setting_apply(&r->service->cache,setting,setting->server_value);}
static void parse_directory_profile(social_service* s,struct mg_str item,social_profile* p){
#define N(field) mg_json_get_long(item,"$." field,0)
#define T(field,out) jt(item,"$." field,out,sizeof(out))
p->id=json_id(item,"$.id");T("name",p->name);trim_shown(p->name);T("handle",p->handle);T("server",p->server);
    p->aka_count=0;for(int k=0;k<3;k++){char path[16];snprintf(path,sizeof(path),"$.aka[%d]",k);char* name=mg_json_get_str(item,path);if(!name)break;copy(p->aka[k],sizeof(p->aka[k]),name);mg_free(name);p->aka_count++;}
    mg_json_get_bool(item,"$.achievementsRevoked",&p->achievements_revoked);p->has_best_flags=score_flags_parse(item,"$.bestFlags",&p->best_flags);mg_json_get_bool(item,"$.online",&p->online);p->session_started=N("session");T("country",p->country);p->total_play_time=N("totalPlayTime");p->battledome_time=N("battleDomeTime");p->last_online=N("lastOnline");p->kills=N("kills");p->score=N("score");p->best_score=N("bestScore");p->total_kills=N("totalKills");p->best_kills=N("bestKills");p->deaths=N("deaths");p->battledome_kills=N("battleDomeKills");p->battledome_deaths=N("battleDomeDeaths");p->longest_session=N("longestSession");p->hidden_fields=N("hidden");p->active_team_id=N("activeTeam");
    p->active_changed=N("activeChanged");p->avatar_color[0]=.25f+(p->id%3)*.2f;p->avatar_color[1]=.4f;p->avatar_color[2]=.7f;
    for(int k=0;k<4;k++){char path[28];snprintf(path,sizeof(path),"$.decorations[%d]",k);p->decorations[k]=(int)mg_json_get_long(item,path,0);
      for(int j=0;j<2;j++){snprintf(path,sizeof(path),"$.decorationColors[%d][%d]",k,j);p->decoration_colors[k][j]=(int)mg_json_get_long(item,path,0);}
      snprintf(path,sizeof(path),"$.decorationIds[%d]",k);p->decoration_ids[k]=(int)mg_json_get_long(item,path,0);}
    T("acceptedPolicy",p->accepted_policy);T("avatarGif",p->avatar_gif);T("banner",p->banner);T("bannerGif",p->banner_gif);T("bannerColor",p->banner_color);T("accent",p->accent);T("nameColor",p->name_color);mg_json_get_bool(item,"$.bannerUseColor",&p->banner_use_color);T("snakeName",p->snake_name);T("banReason",p->ban_reason);p->ban_until=N("banUntil");p->ban_actor=N("banActor");{const social_profile* held=social_get_profile(&s->cache,p->id);p->has_avatar=kept_picture(s->state,item,"$.avatar",PICTURE_AVATAR,p->id,p->avatar,&p->avatar_hash,held&&held->has_avatar?held->avatar:NULL,held?held->avatar_hash:0,sizeof(p->avatar));}mg_json_get_bool(item,"$.friendTracking",&p->friend_tracking);mg_json_get_bool(item,"$.shareMilestones",&p->share_milestones);mg_json_get_bool(item,"$.botMode",&p->bot_mode);
    mg_json_get_bool(item,"$.ready",&p->ready);mg_json_get_bool(item,"$.verified",&p->verified);mg_json_get_bool(item,"$.streamLinkRevoked",&p->stream_link_revoked);mg_json_get_bool(item,"$.noLinks",&p->no_links);mg_json_get_bool(item,"$.vip",&p->vip);p->vip_glow=(int)N("vipGlow");p->vip_level=(int)N("vipLevel");mg_json_get_bool(item,"$.regionChampion",&p->region_champion);p->score_50k=(int)N("score50k");p->score_100k=(int)N("score100k");p->score_300k=(int)N("score300k");mg_json_get_bool(item,"$.globalChampion",&p->global_champion);p->dev_features=(unsigned)N("devFeatures");p->dm=(int)N("dm");if(p->dm<0||p->dm>SOCIAL_DM_NOBODY)p->dm=0;p->region=(int)N("region");if(p->region<0||p->region>=SOCIAL_REGIONS)p->region=0;
    T("event",p->event_server);p->signal=(int)N("signal");{double at=0;mg_json_get_num(item,"$.signalAt",&at);p->signal_at=(long long)at;}
    mg_json_get_bool(item,"$.incognito",&p->incognito);if(p->incognito){T("realSkin",p->real_skin);p->real_default_skin=N("realDefaultSkin");p->real_accessory=N("realAccessory");}T("twitch",p->twitch);T("youtube",p->youtube);p->community_role=N("communityRole");p->created_at=N("created");p->tag=N("tag");p->snake_id=N("snakeId");p->position_at=N("positionAt");
    // A Discord dummy's Discord information (backend chat_bridge_inbound.go).
    {struct mg_str dc=mg_json_get_tok(item,"$.discord");p->discord=dc.len>2;p->discord_role_count=0;
     if(p->discord){jt(dc,"$.user",p->discord_user,sizeof(p->discord_user));jt(dc,"$.username",p->discord_username,sizeof(p->discord_username));jt(dc,"$.avatar",p->discord_avatar,sizeof(p->discord_avatar));p->discord_joined=mg_json_get_long(dc,"$.joined",0);p->discord_level=(int)mg_json_get_long(dc,"$.level",0);p->discord_linked=(social_id)mg_json_get_long(dc,"$.linked",0);mg_json_get_bool(dc,"$.booster",&p->discord_booster);mg_json_get_bool(dc,"$.muted",&p->discord_muted);
      struct mg_str roles=mg_json_get_tok(dc,"$.roles"),role;for(size_t at=0;roles.buf&&p->discord_role_count<8&&(at=mg_json_next(roles,at,NULL,&role))>0;){int k=p->discord_role_count++;jt(role,"$.name",p->discord_roles[k],sizeof(p->discord_roles[k]));p->discord_role_colors[k]=(uint32_t)mg_json_get_long(role,"$.color",0);}}}
    double n=0;mg_json_get_num(item,"$.x",&n);p->x=(float)n;n=0;mg_json_get_num(item,"$.y",&n);p->y=(float)n;n=0;mg_json_get_num(item,"$.radius",&n);p->map_radius=(float)n;
#undef N
#undef T
}
static int directory_profile_index(const social_service* s,social_id id){if(!id)return -1;size_t slot=((uint32_t)id*2654435761u)&(SOCIAL_DIRECTORY_HASH-1);for(size_t checked=0;checked<SOCIAL_DIRECTORY_HASH;checked++,slot=(slot+1)&(SOCIAL_DIRECTORY_HASH-1)){if(!s->directory_hash_ids[slot])return -1;if(s->directory_hash_ids[slot]==id)return s->directory_hash_slots[slot];}return -1;}
static bool directory_add(social_service* s,social_id id){if(directory_profile_index(s,id)>=0)return true;if(s->directory_count>=SOCIAL_DIRECTORY_USERS)return false;if(s->directory_count==s->directory_capacity){size_t capacity=s->directory_capacity?s->directory_capacity*2:32;social_profile* profiles=realloc(s->directory_profiles,capacity*sizeof(*profiles));if(!profiles)return false;s->directory_profiles=profiles;s->directory_capacity=capacity;}size_t index=s->directory_count++,slot=((uint32_t)id*2654435761u)&(SOCIAL_DIRECTORY_HASH-1);s->directory_ids[index]=id;memset(s->directory_profiles+index,0,sizeof(*s->directory_profiles));s->directory_profiles[index].id=id;while(s->directory_hash_ids[slot])slot=(slot+1)&(SOCIAL_DIRECTORY_HASH-1);s->directory_hash_ids[slot]=id;s->directory_hash_slots[slot]=(uint16_t)index;s->cache.directory_users=s->directory_profiles;s->cache.directory_user_count=s->directory_count;return true;}
static void cache_directory_profile(social_service* s,social_snapshot* d,const social_profile* profile){int index=directory_profile_index(s,profile->id);if(index>=0)s->directory_profiles[index]=*profile;for(size_t i=0;i<d->user_count;i++)if(d->users[i].id==profile->id){d->users[i]=*profile;break;}d->directory_users=s->directory_profiles;d->directory_user_count=s->directory_count;}
// The snapshot's top-level fields, found in one pass. Looking each one up by its path walked the whole
// document again from the start: some 110 lookups a snapshot made each one cost 60-250 ms of a frame.
#define TOP_FIELDS 256
static struct { const char* buf; size_t count; bool complete; struct { struct mg_str key, val; } f[TOP_FIELDS]; } top_index;
static void top_index_build(struct mg_str json){
  top_index.buf=json.buf;top_index.count=0;top_index.complete=true;struct mg_str key,val;
  for(size_t next=0;(next=mg_json_next(json,next,&key,&val))>0;){
    if(key.len>=2){key.buf++;key.len-=2;}
    bool seen=false;for(size_t i=0;i<top_index.count&&!seen;i++)seen=top_index.f[i].key.len==key.len&&!memcmp(top_index.f[i].key.buf,key.buf,key.len);
    if(seen)continue;
    if(top_index.count==TOP_FIELDS){top_index.complete=false;break;}
    top_index.f[top_index.count].key=key;top_index.f[top_index.count].val=val;top_index.count++;
  }
}
// "$.policy.version": the key is "policy", looked for within it is "$.version".
static size_t top_key_length(const char* path){size_t n=0;while(path[2+n]&&path[2+n]!='.'&&path[2+n]!='[')n++;return n;}
static bool top_indexed(struct mg_str json,const char* path){return top_index.complete&&json.buf==top_index.buf&&path[0]=='$'&&path[1]=='.';}
static struct mg_str top_value(struct mg_str json,const char* path){
  if(!top_indexed(json,path))return json;
  size_t n=top_key_length(path);
  for(size_t i=0;i<top_index.count;i++)if(top_index.f[i].key.len==n&&!memcmp(top_index.f[i].key.buf,path+2,n))return top_index.f[i].val;
  return mg_str_n("",0);
}
static const char* top_rest(struct mg_str json,const char* path){
  if(!top_indexed(json,path))return path;
  const char* rest=path+2+top_key_length(path);if(!*rest)return "$";
  static char paths[8][192];static int turn;char* out=paths[turn++&7];snprintf(out,sizeof(paths[0]),"$%s",rest);return out;
}
#define J(path) top_value(json,path),top_rest(json,path)
// The censored words of a message, a quote or a comment (backend chat_censor.go): "censor" [{start,length}], bytes of text.
size_t social_parse_censor(struct mg_str item,const char* text,social_censor* out,size_t max){
  size_t count=0,length=strlen(text);
  for(size_t k=0;k<max;k++){char path[40];snprintf(path,sizeof(path),"$.censor[%zu]",k);struct mg_str span=mg_json_get_tok(item,path);if(!span.len)break;
    long start=mg_json_get_long(span,"$.start",-1),n=mg_json_get_long(span,"$.length",0);if(start<0||n<1||(size_t)(start+n)>length)continue;out[count].start=(int)start;out[count].length=(int)n;count++;}
  return count;
}
// Walks each array once; looking every element up by index rescans the document.
#define LOOP(section,limit) for(struct mg_str list=mg_json_get_tok(J("$." section)),*once=&list;once;once=NULL)for(size_t i=0,next=0;i<(limit)&&(next=mg_json_next(list,next,NULL,&item))>0;i++){
#define N(field) mg_json_get_long(item,"$." field,0)
#define T(field,out) jt(item,"$." field,out,sizeof(out))
static void parse_reports(social_snapshot* d, struct mg_str json) {
  struct mg_str item;
  LOOP("reports",SOCIAL_REPORTS)
    social_report* r=&d->reports[d->report_count++];*r=(social_report){.id=N("id"),.reporter=json_id(item,"$.reporter"),.sender=N("sender"),.message=N("message"),.target=N("target"),.channel=N("channel"),.created_at=N("created")};T("text",r->text);T("reason",r->reason);mg_json_get_bool(item,"$.closed",&r->closed);
    mg_json_get_bool(item,"$.resolved",&r->resolved);
    mg_json_get_bool(item,"$.payout",&r->payout);r->payout_coins=(int)N("payoutCoins");r->payout_cents=(int)N("payoutCents");r->payout_due=(time_t)N("payoutDue");r->payout_instant=(int)N("payoutInstant");jt(item,"$.payoutInstantReason",r->payout_instant_reason,sizeof(r->payout_instant_reason));jt(item,"$.payoutLevel",r->payout_level,sizeof(r->payout_level));mg_json_get_bool(item,"$.payoutWithheld",&r->payout_withheld);
    r->summoned=N("summoned");r->summon_at=N("summonAt");mg_json_get_bool(item,"$.summonAnswered",&r->summon_answered);
    T("dispute",r->dispute);
  }
}

static void parse_partner_dashboard(social_snapshot* d, struct mg_str json) {
  struct mg_str item;
 jt(J("$.partnerDiscordURL"),d->partner_discord_url,sizeof(d->partner_discord_url));
 LOOP("partnerDiscordInvites",SOCIAL_USERS)
 size_t k=d->partner_discord_invite_count++;T("user",d->partner_discord_invites[k].user);T("name",d->partner_discord_invites[k].name);T("displayName",d->partner_discord_invites[k].display_name);T("avatar",d->partner_discord_invites[k].avatar);d->partner_discord_invites[k].joined=N("joined");d->partner_discord_invites[k].messages=N("messages");mg_json_get_bool(item,"$.present",&d->partner_discord_invites[k].present);mg_json_get_bool(item,"$.qualified",&d->partner_discord_invites[k].qualified);mg_json_get_bool(item,"$.claimed",&d->partner_discord_invites[k].claimed);mg_json_get_bool(item,"$.rejoined",&d->partner_discord_invites[k].rejoined);d->partner_discord_invites[k].ghost=(social_id)N("ghost");
 }
  LOOP("partnerInvites",SOCIAL_USERS)
    size_t k=d->partner_invite_count++;d->partner_invites[k].user=json_id(item,"$.user");d->partner_invites[k].created_at=N("created");mg_json_get_bool(item,"$.verified",&d->partner_invites[k].verified);mg_json_get_bool(item,"$.flagged",&d->partner_invites[k].flagged);mg_json_get_bool(item,"$.denied",&d->partner_invites[k].denied);mg_json_get_bool(item,"$.claimed",&d->partner_invites[k].claimed);mg_json_get_bool(item,"$.discordReady",&d->partner_invites[k].discord_ready);mg_json_get_bool(item,"$.discordClaimed",&d->partner_invites[k].discord_claimed);mg_json_get_num(item,"$.claimable",&d->partner_invites[k].claimable);
    d->partner_invites[k].weekly_play_week=mg_json_get_long(item,"$.weeklyPlay.week",0);
    d->partner_invites[k].weekly_play_seconds=mg_json_get_long(item,"$.weeklyPlay.seconds",0);
    d->partner_invites[k].weekly_play_target=mg_json_get_long(item,"$.weeklyPlay.target",0);
    mg_json_get_bool(item,"$.weeklyPlay.claimed",&d->partner_invites[k].weekly_play_claimed);
  }
  mg_json_get_bool(J("$.selfPartner"),&d->self_partner);d->self_partner_retry_at=mg_json_get_long(J("$.selfPartnerRetryAt"),0);jt(J("$.selfPartnerCode"),d->self_partner_code,sizeof(d->self_partner_code));jt(J("$.selfPartnerLink"),d->self_partner_link,sizeof(d->self_partner_link));d->self_partner_entry_until=mg_json_get_long(J("$.selfPartnerEntryUntil"),0);d->self_referred_by_partner=(social_id)mg_json_get_long(J("$.selfReferredByPartner"),0);mg_json_get_num(J("$.selfPartnerCoins"),&d->self_partner_coins);mg_json_get_num(J("$.selfPartnerCoinsEarned"),&d->self_partner_coins_earned);
  {mg_json_get_bool(J("$.selfPartnerLocked"),&d->partner_terms.locked);d->partner_terms.version=(int)mg_json_get_long(J("$.selfPartnerTerms.version"),0);d->partner_terms.accepted_at=mg_json_get_long(J("$.selfPartnerTerms.acceptedAt"),0);
   d->partner_terms.coins_per_invite=(int)mg_json_get_long(J("$.selfPartnerTerms.coinsPerInvite"),10);d->partner_terms.discord_bonus_halves=(int)mg_json_get_long(J("$.selfPartnerTerms.discordBonusHalves"),5);
   d->partner_terms.discord_group_size=(int)mg_json_get_long(J("$.selfPartnerTerms.discordGroupSize"),5);d->partner_terms.discord_group_coins=(int)mg_json_get_long(J("$.selfPartnerTerms.discordGroupCoins"),10);
   for(int k=0;k<SOCIAL_PARTNER_OFFERS;k++){char path[64];snprintf(path,sizeof(path),"$.selfPartnerTerms.offers[%d].coins",k);long coins=mg_json_get_long(J(path),0);if(coins<=0)break;
     d->partner_terms.offers[k].coins=(int)coins;snprintf(path,sizeof(path),"$.selfPartnerTerms.offers[%d].cents",k);d->partner_terms.offers[k].cents=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.selfPartnerTerms.offers[%d].limit",k);d->partner_terms.offers[k].limit=(int)mg_json_get_long(J(path),0);d->partner_terms.offer_count=k+1;}
   for(int k=0;k<4;k++){char path[64];snprintf(path,sizeof(path),"$.selfPartnerTerms.levels[%d].name",k);char name[12]={0};jt(J(path),name,sizeof(name));if(!name[0])break;
     snprintf(d->partner_terms.levels[k].name,sizeof(d->partner_terms.levels[k].name),"%s",name);snprintf(path,sizeof(path),"$.selfPartnerTerms.levels[%d].invites",k);d->partner_terms.levels[k].invites=(int)mg_json_get_long(J(path),0);
     snprintf(path,sizeof(path),"$.selfPartnerTerms.levels[%d].cents100",k);d->partner_terms.levels[k].cents100=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.selfPartnerTerms.levels[%d].bonus",k);d->partner_terms.levels[k].bonus=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.selfPartnerTerms.levels[%d].streamCoinsPerHour",k);mg_json_get_num(J(path),&d->partner_terms.levels[k].stream_coins_per_hour);d->partner_terms.level_count=k+1;}
   for(int k=0;k<4;k++){char path[64];snprintf(path,sizeof(path),"$.selfPartnerTerms.items[%d].kind",k);char kind[8]={0};jt(J(path),kind,sizeof(kind));if(!kind[0])break;
     snprintf(d->partner_terms.items[k].kind,sizeof(d->partner_terms.items[k].kind),"%s",kind);snprintf(path,sizeof(path),"$.selfPartnerTerms.items[%d].coins",k);d->partner_terms.items[k].coins=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.selfPartnerTerms.items[%d].amount",k);d->partner_terms.items[k].amount=(int)mg_json_get_long(J(path),0);d->partner_terms.item_count=k+1;}
   d->partner_terms.min_redeem=(int)mg_json_get_long(J("$.selfPartnerTerms.minRedeem"),0);d->partner_terms.stream_coins_per_hour=(int)mg_json_get_long(J("$.selfPartnerTerms.streamCoinsPerHour"),0);d->partner_terms.stream_hours_per_day=(int)mg_json_get_long(J("$.selfPartnerTerms.streamHoursPerDay"),0);d->partner_terms.stream_min_viewers=(int)mg_json_get_long(J("$.selfPartnerTerms.streamMinViewers"),0);
   if(d->partner_terms.coins_per_invite<=0)d->partner_terms.coins_per_invite=10;}
  {d->partner_refresh.version=(int)mg_json_get_long(J("$.selfPartnerRefresh.version"),0);jt(J("$.selfPartnerRefresh.token"),d->partner_refresh.token,sizeof(d->partner_refresh.token));d->partner_refresh.has=d->partner_refresh.version>0&&strlen(d->partner_refresh.token)==64;
   for(int group=0;group<2;group++){int limit=group?16:128;for(int k=0;k<limit;k++){char path[96];const char* list=group?"estimates":"rows";typeof(d->partner_refresh.rows[0])* row=group?&d->partner_refresh.estimates[k]:&d->partner_refresh.rows[k];
     snprintf(path,sizeof(path),"$.selfPartnerRefresh.%s[%d].label",list,k);jt(J(path),row->label,sizeof(row->label));if(!row->label[0])break;
     snprintf(path,sizeof(path),"$.selfPartnerRefresh.%s[%d].name",list,k);jt(J(path),row->name,sizeof(row->name));
     snprintf(path,sizeof(path),"$.selfPartnerRefresh.%s[%d].before",list,k);jt(J(path),row->before,sizeof(row->before));
     snprintf(path,sizeof(path),"$.selfPartnerRefresh.%s[%d].after",list,k);jt(J(path),row->after,sizeof(row->after));
     if(group)d->partner_refresh.estimate_count=k+1;else d->partner_refresh.row_count=k+1;}}}
  {double level_index=-2;d->partner_stats.has=mg_json_get_num(J("$.selfPartnerStats.levelIndex"),&level_index);
   if(d->partner_stats.has){jt(J("$.selfPartnerStats.level"),d->partner_stats.level,sizeof(d->partner_stats.level));jt(J("$.selfPartnerStats.nextLevel"),d->partner_stats.next_level,sizeof(d->partner_stats.next_level));d->partner_stats.level_index=(int)level_index;
     d->partner_stats.cents100=(int)mg_json_get_long(J("$.selfPartnerStats.cents100"),0);d->partner_stats.next_invites=(int)mg_json_get_long(J("$.selfPartnerStats.nextInvites"),0);d->partner_stats.verified=(int)mg_json_get_long(J("$.selfPartnerStats.verified"),0);d->partner_stats.pending=(int)mg_json_get_long(J("$.selfPartnerStats.pending"),0);
     d->partner_stats.worth_cents=(int)mg_json_get_long(J("$.selfPartnerStats.worthCents"),0);d->partner_stats.window_paid=(int)mg_json_get_long(J("$.selfPartnerStats.windowPaid"),0);d->partner_stats.window_limit=(int)mg_json_get_long(J("$.selfPartnerStats.windowLimit"),0);d->partner_stats.window_reset=(time_t)mg_json_get_long(J("$.selfPartnerStats.windowReset"),0);
     d->partner_stats.stream_today=(int)mg_json_get_long(J("$.selfPartnerStats.streamToday"),0);d->partner_stats.stream_cap=(int)mg_json_get_long(J("$.selfPartnerStats.streamCap"),0);
     mg_json_get_num(J("$.selfPartnerStats.coins.invites"),&d->partner_stats.from_invites);mg_json_get_num(J("$.selfPartnerStats.coins.discord"),&d->partner_stats.from_discord);mg_json_get_num(J("$.selfPartnerStats.coins.streaming"),&d->partner_stats.from_streaming);mg_json_get_num(J("$.selfPartnerStats.coins.levels"),&d->partner_stats.from_levels);mg_json_get_num(J("$.selfPartnerStats.coins.gifted"),&d->partner_stats.from_gifted);mg_json_get_num(J("$.selfPartnerStats.coins.spent"),&d->partner_stats.spent);}}
  {double at=0;d->partner_stream.has=mg_json_get_num(J("$.selfPartnerStream.checkedAt"),&at);
   if(d->partner_stream.has){bool* flags[]={&d->partner_stream.linked,&d->partner_stream.live,&d->partner_stream.title,&d->partner_stream.link,&d->partner_stream.viewers_ok,&d->partner_stream.in_game,&d->partner_stream.bot_off,&d->partner_stream.focused,&d->partner_stream.active,&d->partner_stream.real_input,&d->partner_stream.earning,&d->partner_stream.capped};
     const char* names[]={"$.selfPartnerStream.linked","$.selfPartnerStream.live","$.selfPartnerStream.title","$.selfPartnerStream.link","$.selfPartnerStream.viewersOk","$.selfPartnerStream.inGame","$.selfPartnerStream.botOff","$.selfPartnerStream.focused","$.selfPartnerStream.active","$.selfPartnerStream.realInput","$.selfPartnerStream.earning","$.selfPartnerStream.capped"};
     for(int k=0;k<12;k++)mg_json_get_bool(J(names[k]),flags[k]);mg_json_get_num(J("$.selfPartnerStream.viewers"),&d->partner_stream.viewers);d->partner_stream.today=(int)mg_json_get_long(J("$.selfPartnerStream.today"),0);d->partner_stream.cap=(int)mg_json_get_long(J("$.selfPartnerStream.cap"),0);}}
  mg_json_get_bool(J("$.selfPartnerBanned"),&d->self_partner_banned);
  for(int k=0;k<SOCIAL_PARTNER_OFFERS;k++){char path[40];snprintf(path,sizeof(path),"$.selfPartnerRedeemed[%d]",k);d->self_partner_redeemed[k]=(int)mg_json_get_long(J(path),0);}
  jt(J("$.partnerCurrency.code"),d->partner_currency.code,sizeof(d->partner_currency.code));{double rate=0;mg_json_get_num(J("$.partnerCurrency.rate"),&rate);d->partner_currency.rate=rate;}d->partner_currency.at=mg_json_get_long(J("$.partnerCurrency.at"),0);
}

static bool parse_partner_spectator(remote_state* r, struct mg_str json) {
  if (json_id(json, "$.self") != r->spectator_sent) return false;
  social_snapshot* d = calloc(1, sizeof(*d));
  if (!d) return false;
  top_index_build(json);
  d->self_id = r->spectator_sent;
  d->partner_spectator = true;
  parse_partner_dashboard(d, json);
  parse_reports(d, json);
  if (!d->self_partner) { free(d); return false; }
  struct mg_str item;
  LOOP("users",SOCIAL_USERS)
    social_profile* p = &d->users[d->user_count++];
    p->id = json_id(item, "$.id");
    T("name",p->name); trim_shown(p->name);
    T("handle",p->handle);
    p->avatar_color[0] = .25f; p->avatar_color[1] = .4f; p->avatar_color[2] = .55f;
  }
  r->spectator_view = d;
  return true;
}

static void parse_market_asset(struct mg_str row,const char* path,social_market_asset* asset) {
  struct mg_str value=mg_json_get_tok(row,path);
  asset->kind=(int)mg_json_get_long(value,"$.kind",0);
  jt(value,"$.amount",asset->amount,sizeof(asset->amount));
  jt(value,"$.name",asset->name,sizeof(asset->name));
}

static bool parse_snapshot(social_service* s,struct mg_str json,int64_t interaction_now) {
  // One spare snapshot kept for good: a fresh 44 MB one per update made the game stutter for ~30 ms each time.
  static social_snapshot* spare;if(!spare)spare=malloc(sizeof(*spare));if(!spare)return false;social_snapshot* d=spare;memset(d,0,sizeof(*d));top_index_build(json);const char* limit_keys[]={"clan_picture","clan_banner","player_picture","player_banner","snake_tag"};for(int i=0;i<5;i++){char path[80];snprintf(path,sizeof(path),"$.uploadLimits.%s",limit_keys[i]);d->upload_limits[i]=(int)json_id(J(path));if(d->upload_limits[i]<=0)d->upload_limits[i]=(i==0||i==4)?262144:1048576;}
  jt(J("$.systemUpdate.id"),d->system_update_id,sizeof(d->system_update_id));d->system_update_until=(time_t)mg_json_get_long(J("$.systemUpdate.until"),0);
  {bool custom=false;mg_json_get_bool(J("$.systemUpdate.custom"),&custom);if(custom)jt(J("$.systemUpdate.message"),d->system_update_message,sizeof(d->system_update_message));}
  mg_json_get_bool(J("$.screenshotPreview"),&d->screenshot_preview);
  jt(J("$.discordInvite"),d->discord_invite,sizeof(d->discord_invite));snprintf(d->clan_tag_symbols,sizeof(d->clan_tag_symbols),"!~");{char symbols[17]={0};if(mg_json_get(J("$.clanTagSymbols"),NULL)>=0){jt(J("$.clanTagSymbols"),symbols,sizeof(symbols));snprintf(d->clan_tag_symbols,sizeof(d->clan_tag_symbols),"%s",symbols);}}mg_json_get_bool(J("$.betaTester"),&d->beta_tester);for(int i=0;i<SOCIAL_DIRECTORY_USERS;i++){char path[48];snprintf(path,sizeof(path),"$.betaTesters[%d]",i);social_id id=json_id(J(path));if(!id)break;d->beta_testers[d->beta_tester_count++]=id;}
  d->self_id=mg_json_get_long(J("$.self"),0);d->revision=(uint64_t)mg_json_get_long(J("$.revision"),0);
  if(d->self_id!=s->session.user_id)return false;
  // Another account: the players fetched for the one before are not this one's to see.
  if(s->cache.self_id&&s->cache.self_id!=d->self_id)social_wanted_clear(&s->wanted);
  d->skin_total=(size_t)mg_json_get_long(J("$.skinTotal"),0);
  jt(J("$.selfEmail"),d->self_email,sizeof(d->self_email));mg_json_get_bool(J("$.selfPassword"),&d->self_password);d->self_identifier_count=0;for(int k=0;k<3;k++){char path[32];snprintf(path,sizeof(path),"$.selfIdentifiers[%d]",k);char* name=mg_json_get_str(J(path));if(!name)break;copy(d->self_identifiers[k],sizeof(d->self_identifiers[k]),name);mg_free(name);d->self_identifier_count++;}d->self_identifier_exact=0;for(int k=0;k<8;k++){char path[40];snprintf(path,sizeof(path),"$.selfIdentifiersExact[%d]",k);char* name=mg_json_get_str(J(path));if(!name)break;for(int i=0;i<d->self_identifier_count;i++)if(!strcmp(d->self_identifiers[i],name))d->self_identifier_exact|=1u<<i;mg_free(name);}
  d->self_locked_count=0;for(int k=0;k<8;k++){char path[40];snprintf(path,sizeof(path),"$.selfLockedNames[%d]",k);char* name=mg_json_get_str(J(path));if(!name)break;copy(d->self_locked[k],sizeof(d->self_locked[k]),name);mg_free(name);d->self_locked_count++;}{double v=0;d->away_games=mg_json_get_num(J("$.away.games"),&v)?(int)v:0;d->away_total=mg_json_get_num(J("$.away.total"),&v)?(long long)v:0;d->away_best=mg_json_get_num(J("$.away.best"),&v)?(int)v:0;
   d->away_list_count=0;for(int k=0;k<(int)(sizeof(d->away_list)/sizeof(d->away_list[0]));k++){char path[48];snprintf(path,sizeof(path),"$.away.list[%d].t",k);if(!mg_json_get_num(J(path),&v))break;
     d->away_list[k].at=(time_t)v;snprintf(path,sizeof(path),"$.away.list[%d].score",k);d->away_list[k].score=mg_json_get_num(J(path),&v)?(int)v:0;
     snprintf(path,sizeof(path),"$.away.list[%d].ip",k);jt(J(path),d->away_list[k].ip,sizeof(d->away_list[k].ip));snprintf(path,sizeof(path),"$.away.list[%d].nick",k);jt(J(path),d->away_list[k].nick,sizeof(d->away_list[k].nick));d->away_list_count=k+1;}}mg_json_get_bool(J("$.emailEnabled"),&d->email_enabled);mg_json_get_bool(J("$.expiryEnabled"),&d->expiry_enabled);
  jt(J("$.policy.version"),d->policy_version,sizeof(d->policy_version));jt_document(J("$.policy.text"),d->policy_text,sizeof(d->policy_text));d->staff_online=mg_json_get_long(J("$.staffOnline"),0);d->chat_assistant=(social_id)mg_json_get_long(J("$.chatAssistant"),0);
  struct mg_str item;if(s->state){remote_state* r=s->state;r->full_snapshot=false;r->need[0]=0;r->need_count=0;r->cache_reads=0;r->reads_left=false;}
  mg_json_get_bool(J("$.interactionReady"),&d->interaction_ready);
  if(interaction_now>0) {
    jt(J("$.interaction.server"),d->interaction_server,sizeof(d->interaction_server));
    d->interaction_snake=json_id(J("$.interaction.snake"));
    d->interaction_session=(int64_t)mg_json_get_long(J("$.interaction.session"),0);
    uint64_t received=mg_millis();
    LOOP("interaction.reactions",SOCIAL_INTERACTION_REACTIONS)
      double sent=0;
      if(!mg_json_get_num(item,"$.at",&sent))continue;
      double remaining=SOCIAL_INTERACTION_DURATION_MS-(interaction_now-sent);
      if(!(remaining>0&&remaining<=SOCIAL_INTERACTION_DURATION_MS))continue;
      d->interactions[d->interaction_count++]=(social_interaction_reaction){
        .snake=json_id(item,"$.snake"),.kind=(int)N("kind"),.expires=received+(uint64_t)remaining,.sticker=json_id(item,"$.sticker")};
      {social_interaction_reaction* r=&d->interactions[d->interaction_count-1];jt(item,"$.hash",r->hash,sizeof(r->hash));mg_json_get_bool(item,"$.animated",&r->animated);}
    }
  }
  LOOP("users",SOCIAL_USERS)
    social_profile* p=&d->users[d->user_count++];parse_directory_profile(s,item,p);
  }
  if(s->directory_count){social_profile* temporary=calloc(1,sizeof(*temporary));if(temporary){LOOP("users",65535) social_id id=N("id");if(directory_profile_index(s,id)<0)continue;const social_profile* base=NULL;for(size_t k=0;k<d->user_count;k++)if(d->users[k].id==id){base=d->users+k;break;}if(base)cache_directory_profile(s,d,base);else{memset(temporary,0,sizeof(*temporary));parse_directory_profile(s,item,temporary);cache_directory_profile(s,d,temporary);} }free(temporary);}}
  d->directory_users=s->directory_profiles;d->directory_user_count=s->directory_count;
  LOOP("teams",SOCIAL_TEAMS)
    social_team* t=&d->teams[d->team_count++];t->id=N("id");T("name",t->name);T("tag",t->tag);T("skin",t->skin);T("bannerColor",t->banner_color);mg_json_get_bool(item,"$.bannerUseColor",&t->banner_use_color);mg_json_get_bool(item,"$.membersCanInvite",&t->members_can_invite);
    long tag_color=mg_json_get_long(item,"$.tagColor",-1);t->has_tag_color=tag_color>=0&&tag_color<=16777215;t->tag_color=t->has_tag_color?(uint32_t)tag_color:0xc0badb;
    {const social_team* held=social_get_team(&s->cache,t->id);t->has_icon=kept_picture(s->state,item,"$.icon",PICTURE_ICON,t->id,t->icon,&t->icon_hash,held&&held->has_icon?held->icon:NULL,held?held->icon_hash:0,sizeof(t->icon));t->has_banner=kept_picture(s->state,item,"$.banner",PICTURE_BANNER,t->id,t->banner,&t->banner_hash,held&&held->has_banner?held->banner:NULL,held?held->banner_hash:0,sizeof(t->banner));}
    mg_json_get_bool(item,"$.private",&t->private_clan);mg_json_get_bool(item,"$.hideMembers",&t->hide_members);T("trackTags",t->track_tags);mg_json_get_bool(item,"$.tagBracket",&t->tag_bracket);t->track_bracket=N("trackBracket");T("claimedTag",t->claimed_tag);T("claimedName",t->claimed_name);mg_json_get_bool(item,"$.revealInsights",&t->reveal_insights);mg_json_get_bool(item,"$.publicCards",&t->public_cards);t->region=N("region");mg_json_get_bool(item,"$.pending",&t->pending_review);t->owner=N("owner");t->member_count=N("memberCount");t->stash=N("stash");{double half=-1;mg_json_get_num(item,"$.stashHalf",&half);if(half>=0)t->stash=half/2;}t->slots=N("slots");t->member_limit=N("memberLimit");
    t->event_pause_hours=N("eventPauseHours");{double at=0;mg_json_get_num(item,"$.nextEventAt",&at);t->next_event_at=(long long)at;}
    t->skin_count=0;t->skin_limit=N("skinLimit");if(t->skin_limit<1)t->skin_limit=1;
    for(int k=0;k<5;k++){char path[32];snprintf(path,sizeof(path),"$.skins[%d]",k);jt(item,path,t->skins[k],sizeof(t->skins[k]));if(!t->skins[k][0])break;t->skin_count=k+1;}
    if(!t->skin_count&&t->skin[0]){snprintf(t->skins[0],sizeof(t->skins[0]),"%s",t->skin);t->skin_count=1;}
    t->donor_count=0;for(int k=0;k<10;k++){char path[40];snprintf(path,sizeof(path),"$.donors[%d].user",k);long user=mg_json_get_long(item,path,0);if(user<=0)break;snprintf(path,sizeof(path),"$.donors[%d].points",k);t->donors[k].user=(social_id)user;t->donors[k].points=(double)mg_json_get_long(item,path,0);{double half=-1;snprintf(path,sizeof(path),"$.donors[%d].half",k);mg_json_get_num(item,path,&half);if(half>=0)t->donors[k].points=half/2;}t->donor_count=k+1;}
    t->purchase_count=0;for(int k=0;k<30;k++){char path[48];snprintf(path,sizeof(path),"$.purchases[%d].by",k);long by=mg_json_get_long(item,path,0);if(by<=0)break;
      double at=0;snprintf(path,sizeof(path),"$.purchases[%d].at",k);mg_json_get_num(item,path,&at);t->purchases[k].by=(social_id)by;t->purchases[k].at=(long long)at;
      snprintf(path,sizeof(path),"$.purchases[%d].item",k);t->purchases[k].item=(int)mg_json_get_long(item,path,0);snprintf(path,sizeof(path),"$.purchases[%d].amount",k);t->purchases[k].amount=(int)mg_json_get_long(item,path,0);
      snprintf(path,sizeof(path),"$.purchases[%d].cost",k);t->purchases[k].cost=(int)mg_json_get_long(item,path,0);t->purchase_count=k+1;}
    t->emoji_limit=N("emojiLimit");t->emoji_slot_cost=N("emojiSlotCost");t->emoji_count=0;
    for(int k=0;k<4;k++){char path[40];snprintf(path,sizeof(path),"$.equippedDecorations[%d]",k);t->equipped_decorations[k]=(int)mg_json_get_long(item,path,0);
      snprintf(path,sizeof(path),"$.decorations[%d]",k);t->decorations[k]=(int)mg_json_get_long(item,path,0);snprintf(path,sizeof(path),"$.decorationIds[%d]",k);t->decoration_ids[k]=(int)mg_json_get_long(item,path,0);
      for(int j=0;j<2;j++){snprintf(path,sizeof(path),"$.decorationColors[%d][%d]",k,j);t->decoration_colors[k][j]=(int)mg_json_get_long(item,path,0);}}
    {struct mg_str list=mg_json_get_tok(item,"$.decorationStock"),x;t->decoration_stock_count=0;
      for(size_t at=0;t->decoration_stock_count<SOCIAL_CLAN_DECORATIONS&&list.buf&&(at=mg_json_next(list,at,NULL,&x))>0;){int id=(int)mg_json_get_long(x,"$.id",0);if(id&&mg_json_get_long(x,"$.count",0)>0)t->decoration_stock[t->decoration_stock_count++]=id;}}
    {struct mg_str br=mg_json_get_tok(item,"$.discordBridge");t->bridge_status[0]=t->bridge_server[0]=t->bridge_channel[0]=0;t->bridge_since=0;t->bridge_by=t->bridge_requested_by=0;
     if(br.len>2){jt(br,"$.status",t->bridge_status,sizeof(t->bridge_status));jt(br,"$.server",t->bridge_server,sizeof(t->bridge_server));jt(br,"$.channel",t->bridge_channel,sizeof(t->bridge_channel));double at=0;mg_json_get_num(br,"$.since",&at);t->bridge_since=(long long)at;t->bridge_by=(social_id)mg_json_get_long(br,"$.by",0);t->bridge_requested_by=(social_id)mg_json_get_long(br,"$.requestedBy",0);}}
    t->level=(int)N("level");{double v=0;mg_json_get_num(item,"$.xp",&v);t->xp=(long long)v;v=0;mg_json_get_num(item,"$.lastXp",&v);t->last_xp=(long long)v;v=0;mg_json_get_num(item,"$.levelXp",&v);t->level_xp=(long long)v;v=0;mg_json_get_num(item,"$.nextXp",&v);t->next_xp=(long long)v;}
    {struct mg_str days=mg_json_get_tok(item,"$.xpDays"),x;t->xp_day_count=0;
      for(size_t at=0;t->xp_day_count<7&&days.buf&&(at=mg_json_next(days,at,NULL,&x))>0;){double v=0;int k=t->xp_day_count++;
        mg_json_get_num(x,"$.day",&v);t->xp_days[k].day=(long long)v;v=0;mg_json_get_num(x,"$.xp",&v);t->xp_days[k].xp=(long long)v;v=0;mg_json_get_num(x,"$.score",&v);t->xp_days[k].score=(long long)v;
        v=0;mg_json_get_num(x,"$.games",&v);t->xp_days[k].games=(int)v;v=0;mg_json_get_num(x,"$.players",&v);t->xp_days[k].players=(int)v;}}
    {struct mg_str list=mg_json_get_tok(item,"$.emojis"),e;for(size_t at=0;t->emoji_count<SOCIAL_CLAN_EMOJIS&&(at=mg_json_next(list,at,NULL,&e))>0;){social_clan_emoji* x=&t->emojis[t->emoji_count];memset(x,0,sizeof(*x));x->id=json_id(e,"$.id");x->team=t->id;jt(e,"$.name",x->name,sizeof(x->name));jt(e,"$.hash",x->hash,sizeof(x->hash));copy(x->tag,sizeof(x->tag),t->tag);mg_json_get_bool(e,"$.public",&x->is_public);if(x->id&&x->name[0]&&strlen(x->hash)==16)t->emoji_count++;}}
  }
  // Stickers (backend stickers.go).
  d->sticker_count=0;d->sticker_limit=(int)mg_json_get_long(J("$.stickerLimit"),0);
  LOOP("stickers",SOCIAL_STICKERS)
    social_sticker* x=&d->stickers[d->sticker_count];memset(x,0,sizeof(*x));x->id=json_id(item,"$.id");x->owner=json_id(item,"$.owner");T("name",x->name);T("hash",x->hash);
    mg_json_get_bool(item,"$.animated",&x->animated);mg_json_get_bool(item,"$.public",&x->is_public);mg_json_get_bool(item,"$.removed",&x->removed);mg_json_get_bool(item,"$.mine",&x->mine);mg_json_get_bool(item,"$.own",&x->own);mg_json_get_bool(item,"$.fav",&x->fav);
    if(x->id)d->sticker_count++;
  }
  // The clan emojis in the messages (a client that draws them asks with emoji=1).
  d->emoji_ref_count=0;
  {char c[8]="";jt(J("$.censorChar"),c,sizeof(c));if(c[0])snprintf(d->censor_char,sizeof(d->censor_char),"%s",c);}
  LOOP("emojis",SOCIAL_EMOJI_REFS)
    social_clan_emoji* x=&d->emoji_refs[d->emoji_ref_count];memset(x,0,sizeof(*x));x->id=json_id(item,"$.id");x->team=json_id(item,"$.team");T("name",x->name);T("hash",x->hash);T("tag",x->tag);mg_json_get_bool(item,"$.public",&x->is_public);if(x->id&&x->name[0]&&strlen(x->hash)==16)d->emoji_ref_count++;
  }
  jt(J("$.selfStream"),d->self_stream,sizeof(d->self_stream));
  jt(J("$.selfTwitch"),d->self_twitch,sizeof(d->self_twitch));jt(J("$.selfTwitchState"),d->self_twitch_state,sizeof(d->self_twitch_state));mg_json_get_bool(J("$.twitchLinking"),&d->twitch_linking);mg_json_get_bool(J("$.youtubeLinking"),&d->youtube_linking);mg_json_get_bool(J("$.selfTesting"),&d->self_testing);d->chat_history=(int)mg_json_get_long(J("$.chatHistory"),0);jt(J("$.selfYoutube"),d->self_youtube,sizeof(d->self_youtube));mg_json_get_bool(J("$.selfTwitchServer"),&d->self_twitch_server);mg_json_get_bool(J("$.selfTwitchHidden"),&d->self_twitch_hidden);
  LOOP("streams",SOCIAL_STREAMS)
    social_stream* st=&d->streams[d->stream_count++];T("platform",st->platform);T("channel",st->channel);T("title",st->title);T("url",st->url);T("channelUrl",st->channel_url);st->viewers=N("viewers");st->likes=N("likes");st->user=N("user");st->id=json_id(item,"$.id");st->owner=N("owner");T("server",st->server);st->up=N("up");st->down=N("down");st->vote=N("vote");
    {const social_stream* held=NULL;for(size_t k=0;k<s->cache.stream_count;k++)if(s->cache.streams[k].id==st->id&&s->cache.streams[k].has_thumbnail)held=&s->cache.streams[k];st->has_thumbnail=kept_picture(s->state,item,"$.thumbnail",PICTURE_STREAM,st->id,st->thumbnail,NULL,held?held->thumbnail:NULL,0,sizeof(st->thumbnail));}
  }
  LOOP("playRequests",128)
    social_play_request* p=&d->play_requests[d->play_request_count++];p->id=N("id");p->requester=N("requester");p->recipient=N("recipient");p->created=N("created");p->expires=N("expires");p->connect_by=N("connectBy");p->status=N("status");T("server",p->server);
  }
  LOOP("achievementCatalog",64)
    social_achievement_definition* a=&d->achievement_catalog[d->achievement_catalog_count++];T("id",a->id);T("title",a->title);T("description",a->description);T("kind",a->kind);a->tier=N("tier");a->target=N("target");a->seconds=N("seconds");
  }
  LOOP("achievements",2560)
    social_achievement* a=&d->achievements[d->achievement_count++];a->id=N("id");a->user=N("user");T("definition",a->definition);a->progress=N("progress");a->unlocked=N("unlocked");a->up=N("upvotes");a->down=N("downvotes");a->my_vote=N("myVote");mg_json_get_bool(item,"$.activity",&a->activity);mg_json_get_bool(item,"$.revoked",&a->revoked);
  }
  LOOP("achievementActivity",128)
    social_achievement* a=&d->achievement_activity[d->achievement_activity_count++];a->id=N("id");a->user=N("user");T("definition",a->definition);a->progress=N("progress");a->unlocked=N("unlocked");a->up=N("upvotes");a->down=N("downvotes");a->my_vote=N("myVote");mg_json_get_bool(item,"$.activity",&a->activity);mg_json_get_bool(item,"$.revoked",&a->revoked);
  }
  d->play_cooldown_count=0;LOOP("playCooldowns",16)
    d->play_cooldowns[d->play_cooldown_count++]=(social_play_cooldown){N("host"),N("until")};
  }
  LOOP("parties",32)
    social_party* p=&d->parties[d->party_count++];p->id=N("id");p->host=N("host");T("server",p->server);T("previous",p->previous);
    mg_json_get_bool(item,"$.open",&p->open);mg_json_get_bool(item,"$.public",&p->is_public);mg_json_get_bool(item,"$.anyInvite",&p->any_invite);mg_json_get_bool(item,"$.destroy",&p->destroy);p->cap=N("cap");p->limit=N("limit");T("radarPlatform",p->radar_platform);T("radarChannel",p->radar_channel);{double v=0;if(mg_json_get_num(item,"$.radarX",&v))p->radar_x=v;v=0;if(mg_json_get_num(item,"$.radarY",&v))p->radar_y=v;}p->radar_at=(time_t)N("radarAt");
    for(size_t j=0;j<SOCIAL_PARTY_MEMBERS;j++){char path[48];snprintf(path,sizeof(path),"$.members[%zu]",j);struct mg_str member=mg_json_get_tok(item,path);if(!member.len)break;social_party_member* m=&p->members[p->member_count++];m->user=mg_json_get_long(member,"$.user",0);m->lobby_since=mg_json_get_long(member,"$.lobbySince",0);mg_json_get_bool(member,"$.joining",&m->joining);m->wrong=(int)mg_json_get_long(member,"$.wrong",0);}
  }
  LOOP("partyInvites",SOCIAL_PARTY_INVITES)
    social_party_invite* x=&d->party_invites[d->party_invite_count++];x->id=N("id");x->party=N("party");x->inviter=N("inviter");x->invitee=N("invitee");T("server",x->server);x->created=N("created");x->expires=N("expires");x->resolved=N("resolved");x->status=N("status");
  }
  LOOP("memberships",SOCIAL_MEMBERSHIPS)
    d->memberships[d->membership_count++]=(social_membership){N("team"),N("user"),N("role"),N("suspended")};
  }
  LOOP("clanMarkers",SOCIAL_MEMBERSHIPS)
    social_clan_marker* marker=&d->clan_markers[d->clan_marker_count++];
    marker->team_id=json_id(item,"$.team");marker->user_id=json_id(item,"$.user");marker->color=N("color");marker->kind=N("kind");T("emoji",marker->emoji);
    const social_clan_marker* held=NULL;for(size_t k=0;k<s->cache.clan_marker_count;k++)if(s->cache.clan_markers[k].team_id==marker->team_id&&s->cache.clan_markers[k].user_id==marker->user_id){held=&s->cache.clan_markers[k];break;}
    marker->has_image=marker_kept_picture(s->state,item,marker,held);

  }
  LOOP("friends",SOCIAL_REQUESTS)
    d->friends[d->friend_count++]=(social_friendship){N("first"),N("second")};
  }
  LOOP("requests",SOCIAL_REQUESTS)
    d->requests[d->request_count++]=(social_request){.id=N("id"),.actor_id=N("actor"),.recipient_id=N("recipient"),.team_id=N("team"),.type=N("type"),.created_at=N("created"),.feature=(int)N("feature"),.clan=N("clan"),.ticket_id=N("ticket")};T("handle",d->requests[d->request_count-1].handle);T("reason",d->requests[d->request_count-1].reason);T("tags",d->requests[d->request_count-1].tags);T("tagsBefore",d->requests[d->request_count-1].tags_before);mg_json_get_bool(item,"$.bracket",&d->requests[d->request_count-1].bracket);T("link",d->requests[d->request_count-1].link);d->requests[d->request_count-1].subject_id=N("subject");d->requests[d->request_count-1].message_id=N("message");
  }
  // More messages than fit: the oldest are the ones left out.
  size_t message_skip=0;{struct mg_str all=mg_json_get_tok(J("$.messages"));size_t sent=0,at=0;while((at=mg_json_next(all,at,NULL,&item))>0)sent++;if(sent>SOCIAL_MESSAGES)message_skip=sent-SOCIAL_MESSAGES;}
  LOOP("messages",SOCIAL_MESSAGES+message_skip)
    if(i<message_skip)continue;
    social_id achievement=N("achievement"),tag_invite=N("tagInvite"),gift=N("gift");
    social_message* m=&d->messages[d->message_count++];*m=(social_message){.id=N("id"),.sender_id=N("sender"),.target_id=N("target"),.channel=N("channel"),.created_at=N("created"),.read_by=N("readBy"),.read_total=N("readTotal")};T("text",m->text);mg_json_get_bool(item,"$.read",&m->read);mg_json_get_bool(item,"$.recipientRead",&m->recipient_read);mg_json_get_bool(item,"$.delivered",&m->delivered);
    {struct mg_str card=mg_json_get_tok(item,"$.clip");if(card.len){char* v=mg_json_get_str(card,"$.key");if(v){snprintf(m->clip.key,sizeof(m->clip.key),"%s",v);mg_free(v);}v=mg_json_get_str(card,"$.title");if(v){snprintf(m->clip.title,sizeof(m->clip.title),"%s",v);mg_free(v);}v=mg_json_get_str(card,"$.victim");if(v){snprintf(m->clip.victim,sizeof(m->clip.victim),"%s",v);mg_free(v);}double x=0;if(mg_json_get_num(card,"$.seconds",&x))m->clip.seconds=(float)x;m->clip.score=(int)mg_json_get_long(card,"$.score",0);m->clip.width=(int)mg_json_get_long(card,"$.width",0);m->clip.height=(int)mg_json_get_long(card,"$.height",0);m->clip.owner=(social_id)mg_json_get_long(card,"$.owner",0);}}
    m->achievement=achievement;m->tag_invite=tag_invite;m->gift=gift;{struct mg_str chest=mg_json_get_tok(item,"$.chest");if(chest.len){m->chest_card.kind=(int)mg_json_get_long(chest,"$.kind",0);m->chest_card.tier=(int)mg_json_get_long(chest,"$.tier",0);m->chest_card.count=(int)mg_json_get_long(chest,"$.count",1);
      // A shared opening: kept apart (the newest SOCIAL_CHEST_SHARES), the card only needs its tally.
      struct mg_str list=mg_json_get_tok(chest,"$.items");if(list.len>2){m->chest_card.opened=true;m->chest_card.best=-1;
        if(d->chest_share_count==SOCIAL_CHEST_SHARES){memmove(d->chest_shares,d->chest_shares+1,sizeof(d->chest_shares[0])*(SOCIAL_CHEST_SHARES-1));d->chest_share_count--;}
        social_chest_share* sh=&d->chest_shares[d->chest_share_count++];social_chest_open* o=&sh->open;sh->message_id=m->id;
        *o=(social_chest_open){.kind=m->chest_card.kind,.tier=m->chest_card.tier,.count=m->chest_card.count};int offset=0;struct mg_str key,x;
        while((offset=mg_json_next(list,offset,&key,&x))>0&&o->item_count<SOCIAL_CHEST_ITEMS){social_chest_reward* r=&o->items[o->item_count++];
          *r=(social_chest_reward){.kind=(int)mg_json_get_long(x,"$.kind",0),.amount=(int)mg_json_get_long(x,"$.amount",1),.rarity=(int)mg_json_get_long(x,"$.rarity",0),.chest=(int)mg_json_get_long(x,"$.chest",0)};mg_json_get_bool(x,"$.dup",&r->dup);mg_json_get_bool(x,"$.miss",&r->miss);
          if(!r->miss){m->chest_card.hits++;if(r->rarity>m->chest_card.best)m->chest_card.best=r->rarity;}}
        m->chest_card.squares=o->item_count;}}}m->sticker=json_id(item,"$.sticker");{struct mg_str picture=mg_json_get_tok(item,"$.image");if(picture.len){jt(picture,"$.name",m->image.name,sizeof(m->image.name));m->image.width=(int)json_id(picture,"$.width");m->image.height=(int)json_id(picture,"$.height");m->image.expires=(time_t)json_id(picture,"$.expires");}}{struct mg_str voice=mg_json_get_tok(item,"$.voice");if(voice.len){jt(voice,"$.name",m->voice.name,sizeof(m->voice.name));m->voice.duration=(int)json_id(voice,"$.duration");jt(voice,"$.wave",m->voice.wave,sizeof(m->voice.wave));m->voice.expires=(time_t)json_id(voice,"$.expires");}}mg_json_get_bool(item,"$.system",&m->system);mg_json_get_bool(item,"$.moderation",&m->moderation);if(m->system){m->system_localized=mg_json_get_tok(item,"$.textLocale.id").len>0;m->moderation=m->moderation||strstr(m->text," Has been Permanently Muted")||strstr(m->text," Has been muted for ")||strstr(m->text," Has been Permanently Banned")||strstr(m->text," Has been banned for ");social_json_localized(item,"text",m->text,sizeof(m->text));}
    for(size_t k=0;k<16;k++){char path[40];snprintf(path,sizeof(path),"$.mentions[%zu]",k);struct mg_str mention=mg_json_get_tok(item,path);if(!mention.len)break;int start=mg_json_get_long(mention,"$.start",-1),length=mg_json_get_long(mention,"$.length",0);if(start<0||length<1||(size_t)start+length>strlen(m->text))continue;size_t index=m->mention_count++;m->mentions[index].user=mg_json_get_long(mention,"$.user",0);m->mentions[index].start=start;m->mentions[index].length=length;}
    for(size_t k=0;k<SOCIAL_REACTIONS;k++){char path[40];snprintf(path,sizeof(path),"$.reactions[%zu]",k);struct mg_str r=mg_json_get_tok(item,path);if(!r.len)break;size_t index=m->reaction_count++;jt(r,"$.emoji",m->reactions[index].emoji,sizeof(m->reactions[index].emoji));m->reactions[index].count=(unsigned)mg_json_get_long(r,"$.count",0);mg_json_get_bool(r,"$.mine",&m->reactions[index].mine);for(size_t u=0;u<3;u++){snprintf(path,sizeof(path),"$.users[%zu]",u);if(!mg_json_get_tok(r,path).len)break;m->reactions[index].users[m->reactions[index].user_count++]=json_id(r,path);}if(!m->reactions[index].emoji[0]||!m->reactions[index].count)m->reaction_count--;}
    m->staff_actor=json_id(item,"$.staffActor");
    {struct mg_str card=mg_json_get_tok(item,"$.config");if(card.len){jt(card,"$.hash",m->config_card.hash,sizeof(m->config_card.hash));jt(card,"$.name",m->config_card.name,sizeof(m->config_card.name));}}
    {struct mg_str card=mg_json_get_tok(item,"$.skin");if(card.len){jt(card,"$.code",m->skin_card.code,sizeof(m->skin_card.code));jt(card,"$.name",m->skin_card.name,sizeof(m->skin_card.name));m->skin_card.accessory=(int)mg_json_get_long(card,"$.accessory",0);m->skin_card.users=(int)mg_json_get_long(card,"$.users",0);m->skin_card.likes=(int)mg_json_get_long(card,"$.likes",0);m->skin_card.item=(social_id)mg_json_get_long(card,"$.item",0);m->skin_card.author=(social_id)mg_json_get_long(card,"$.author",0);}}
    {struct mg_str card=mg_json_get_tok(item,"$.partyView");if(card.len){m->party_card.id=json_id(card,"$.id");m->party_card.host=json_id(card,"$.host");m->party_card.count=(int)mg_json_get_long(card,"$.count",0);m->party_card.limit=(int)mg_json_get_long(card,"$.limit",0);jt(card,"$.state",m->party_card.state,sizeof(m->party_card.state));jt(card,"$.server",m->party_card.server,sizeof(m->party_card.server));jt(card,"$.following",m->party_card.following,sizeof(m->party_card.following));jt(card,"$.platform",m->party_card.platform,sizeof(m->party_card.platform));mg_json_get_bool(card,"$.musicRoom",&m->party_card.music_room);}}
    {struct mg_str card=mg_json_get_tok(item,"$.musicView");if(card.len){m->music_card.id=json_id(card,"$.id");m->music_card.host=json_id(card,"$.host");m->music_card.listeners=(int)mg_json_get_long(card,"$.listeners",0);m->music_card.limit=(int)mg_json_get_long(card,"$.limit",0);jt(card,"$.state",m->music_card.state,sizeof(m->music_card.state));jt(card,"$.name",m->music_card.name,sizeof(m->music_card.name));jt(card,"$.title",m->music_card.title,sizeof(m->music_card.title));jt(card,"$.hostHandle",m->music_card.host_handle,sizeof(m->music_card.host_handle));mg_json_get_bool(card,"$.inside",&m->music_card.inside);}}
    {struct mg_str last=mg_json_get_tok(item,"$.lastReact");if(last.len){m->last_react.user=json_id(last,"$.user");jt(last,"$.emoji",m->last_react.emoji,sizeof(m->last_react.emoji));m->last_react.at=(time_t)mg_json_get_long(last,"$.at",0);}}
    jt(item,"$.effect",m->effect,sizeof(m->effect));jt(item,"$.lang",m->lang,sizeof(m->lang));m->edited=(time_t)N("edited");m->censor_count=social_parse_censor(item,m->text,m->censor,SOCIAL_CENSORED);
    {struct mg_str quote=mg_json_get_tok(item,"$.reply");if(quote.len){m->reply.id=json_id(quote,"$.id");m->reply.sender=json_id(quote,"$.sender");jt(quote,"$.kind",m->reply.kind,sizeof(m->reply.kind));jt(quote,"$.text",m->reply.text,sizeof(m->reply.text));mg_json_get_bool(quote,"$.deleted",&m->reply.deleted);m->reply.censor_count=social_parse_censor(quote,m->reply.text,m->reply.censor,SOCIAL_CENSORED);}}
    for(size_t k=0;k<SOCIAL_USERS;k++){char path[40];snprintf(path,sizeof(path),"$.readers[%zu]",k);if(!mg_json_get_tok(item,path).len)break;m->readers[m->reader_count++]=mg_json_get_long(item,path,0);}
  }
  LOOP("notifications",SOCIAL_NOTIFICATIONS)
    social_notification* n=&d->notices[d->notice_count++];*n=(social_notification){.id=N("id"),.recipient_id=N("recipient"),.actor_id=N("actor"),.team_id=N("team"),.related_id=N("related"),.type=N("type"),.created_at=N("created")};social_json_localized(item,"text",n->payload,sizeof(n->payload));mg_json_get_bool(item,"$.read",&n->read);
    // Told from the server's own English text, which is sent whatever the language shown.
    {char english[160];jt(item,"$.text",english,sizeof(english));n->denied=strstr(english,"has been denied")||strstr(english,"closed (unresolved)")||strstr(english,"declined");}
  }
  LOOP("skins",SOCIAL_SKINS)
    social_skin* skin=&d->skins[d->skin_count++];*skin=(social_skin){.id=N("id"),.creator_id=N("creator"),.created_at=N("created"),.upvotes=N("upvotes"),.downvotes=N("downvotes"),.popularity=N("popularity"),.my_vote=N("myVote"),.accessory=(int)N("accessory")-1,.tag=N("tag"),.ntl_tag=(int)N("ntlTag")-1,.users=(int)N("users")};T("name",skin->name);T("code",skin->code);
  }
  LOOP("tags",SOCIAL_TAGS)
    social_snake_tag* tag=&d->tags[d->tag_count++];tag->id=N("id");tag->creator_id=N("creator");tag->created_at=N("created");tag->access=(int)N("access")&3;tag->users=(int)N("users");T("name",tag->name);
    mg_json_get_bool(item,"$.private",&tag->private_tag);mg_json_get_bool(item,"$.deleted",&tag->deleted);mg_json_get_bool(item,"$.held",&tag->held);mg_json_get_bool(item,"$.canAdd",&tag->can_add);mg_json_get_bool(item,"$.pending",&tag->pending);
    tag->replaces=N("replaces");T("animated",tag->animated);tag->rotation=(int)N("rotation");tag->scale=(int)N("scale");tag->distance=(int)N("distance");if(tag->rotation<0||tag->rotation>359)tag->rotation=0;if(tag->scale<50||tag->scale>250)tag->scale=SOCIAL_TAG_SCALE;if(tag->distance<15||tag->distance>80)tag->distance=SOCIAL_TAG_DISTANCE;
    tag->upvotes=(int)N("upvotes");tag->downvotes=(int)N("downvotes");tag->my_vote=(int)N("myVote");
    {const social_snake_tag* held=social_get_tag(&s->cache,tag->id);tag->has_picture=kept_picture(s->state,item,"$.picture",PICTURE_TAG,tag->id,tag->picture,&tag->picture_hash,held&&held->has_picture?held->picture:NULL,held?held->picture_hash:0,sizeof(tag->picture));}
  }
  LOOP("rankerClans",512)
    size_t k=d->ranker_clan_count++;T("key",d->ranker_clans[k].key);T("name",d->ranker_clans[k].name);T("tag",d->ranker_clans[k].tag);
  }
  LOOP("rankers",SOCIAL_RANKERS)
    T("clan",d->rankers[d->ranker_count].clan);T("name",d->rankers[d->ranker_count].name);T("server",d->rankers[d->ranker_count].server);d->rankers[d->ranker_count].score=(int)N("score");d->ranker_count++;
  }
  LOOP("observers",SOCIAL_OBSERVERS)
    mg_json_get_bool(item,"$.aiV2",&d->observers[d->observer_count].ai_v2);mg_json_get_bool(item,"$.squad",&d->observers[d->observer_count].squad);mg_json_get_bool(item,"$.ai",&d->observers[d->observer_count].ai);mg_json_get_bool(item,"$.test",&d->observers[d->observer_count].test);d->observers[d->observer_count].slot=(int)N("slot");
    T("nick",d->observers[d->observer_count].name);T("server",d->observers[d->observer_count].server);d->observers[d->observer_count].rank=(int)N("rank");d->observers[d->observer_count].score=(int)N("score");d->observers[d->observer_count].ping=(int)N("ping");{double v=0;mg_json_get_num(item,"$.x",&v);d->observers[d->observer_count].x=(float)v;v=0;mg_json_get_num(item,"$.y",&v);d->observers[d->observer_count].y=(float)v;}d->observer_count++;
  }
  {struct mg_str list=mg_json_get_tok(J("$.partners"));size_t at=0;while(d->partner_count<SOCIAL_USERS&&(at=mg_json_next(list,at,NULL,&item))>0){social_id value=json_id(item,"$");if(value)d->partners[d->partner_count++]=value;}}
  LOOP("reserved",SOCIAL_RESERVED)
    social_reserved* r=&d->reserved[d->reserved_count++];r->id=N("id");r->region=(int)N("region");T("name",r->name);T("baseName",r->base_name);r->kills=(int)N("kills");r->deaths=(int)N("deaths");r->best_score=(int)N("bestScore");r->has_best_flags=score_flags_parse(item,"$.bestFlags",&r->best_flags);
    r->score_50k=(int)N("score50k");r->score_100k=(int)N("score100k");r->score_300k=(int)N("score300k");r->play_time=N("playTime");r->created_at=N("created");mg_json_get_bool(item,"$.claimed",&r->claimed);mg_json_get_bool(item,"$.banned",&r->banned);mg_json_get_bool(item,"$.static",&r->static_name);
    for(int k=0;k<SOCIAL_RESERVED_TRIGGERS;k++){char path[32];snprintf(path,sizeof(path),"$.triggers[%d]",k);if(!mg_json_get_tok(item,path).len)break;jt(item,path,r->triggers[k],sizeof(r->triggers[k]));r->trigger_count++;}
  }
  LOOP("announcements",SOCIAL_ANNOUNCEMENTS)
    social_announcement* a=&d->announcements[d->announcement_count++];*a=(social_announcement){.id=N("id"),.sender_id=N("sender"),.created_at=N("created"),.color=(int)N("color"),.audience=(int)N("audience"),.score=(int)N("score"),.kills=(int)N("kills"),.minutes=(int)N("minutes"),.recipients=(int)N("recipients"),.claims=(int)N("claims")};
    social_json_localized(item,"title",a->title,sizeof(a->title));social_json_localized(item,"text",a->text,sizeof(a->text));T("achievement",a->achievement);a->points=(int)N("points");a->quest_points=(int)N("questPoints");a->stash=(int)N("stash");mg_json_get_bool(item,"$.vip",&a->vip);a->vip_items=(int)N("vipItems");for(int k=0;k<8;k++){char path[24];snprintf(path,sizeof(path),"$.decorations[%d]",k);int id=(int)mg_json_get_long(item,path,0);if(!id)break;a->decorations[a->decoration_count++]=id;}mg_json_get_bool(item,"$.undoable",&a->undoable);mg_json_get_bool(item,"$.undone",&a->undone);mg_json_get_bool(item,"$.partner",&a->partner);a->partner_coins=(int)N("partnerCoins");a->weekly_partner_halves=(int)N("weeklyPartnerHalves");mg_json_get_bool(item,"$.mine",&a->mine);mg_json_get_bool(item,"$.completed",&a->completed);mg_json_get_bool(item,"$.claimed",&a->claimed);mg_json_get_bool(item,"$.removal",&a->removal);
    if(a->color<0||a->color>=SOCIAL_ANNOUNCEMENT_COLORS)a->color=0;if(a->audience<0||a->audience>=SOCIAL_ANNOUNCEMENT_AUDIENCES)a->audience=0;
  }
  // The Notice Board (backend notice_board.go): each notice's title and text in English, Portuguese and Spanish.
  d->notice_board_seen=(social_id)mg_json_get_long(J("$.noticeBoardSeen"),0);
  LOOP("boardNotices",SOCIAL_BOARD_NOTICES)
    social_board_notice* n=&d->board_notices[d->board_notice_count++];memset(n,0,sizeof(*n));n->id=N("id");n->author=N("author");n->created=(time_t)N("created");n->edited=(time_t)N("edited");mg_json_get_bool(item,"$.notForYou",&n->not_for_you);
    {static const char* clients[]=SOCIAL_NOTICE_CLIENT_NAMES;static const char* targets[]=SOCIAL_NOTICE_TARGET_NAMES;for(int k=0;k<8;k++){char path[24],name[24];snprintf(path,sizeof(path),"$.clients[%d]",k);name[0]=0;jt(item,path,name,sizeof(name));for(int b=0;b<5;b++)if(name[0]&&!strcmp(name,clients[b]))n->clients|=1u<<b;snprintf(path,sizeof(path),"$.targets[%d]",k);name[0]=0;jt(item,path,name,sizeof(name));for(int b=0;b<8;b++)if(name[0]&&!strcmp(name,targets[b]))n->targets|=1u<<b;}}
    T("title.en",n->title[0]);T("title.br",n->title[1]);T("title.cl",n->title[2]);T("text.en",n->text[0]);T("text.br",n->text[1]);T("text.cl",n->text[2]);
  }
  LOOP("clanMails",SOCIAL_CLAN_MAILS)
    social_clan_mail* m=&d->clan_mails[d->clan_mail_count++];*m=(social_clan_mail){.id=N("id"),.team_id=N("team"),.stash_claimed_by=N("stashClaimedBy"),.event_id=N("event"),.created_at=N("created"),.stash_claimed_at=N("stashClaimedAt"),.kind=(int)N("kind"),.stash=(int)N("stash")};
    mg_json_get_bool(item,"$.canClaim",&m->can_claim);social_json_localized(item,"title",m->title,sizeof(m->title));social_json_localized(item,"text",m->text,sizeof(m->text));
  }
  LOOP("tagInvites",SOCIAL_TAG_INVITES)
    social_tag_invite* invite=&d->tag_invites[d->tag_invite_count++];*invite=(social_tag_invite){.id=N("id"),.tag_id=N("tag"),.creator_id=N("creator"),.limit=(int)N("limit"),.used=(int)N("used")};mg_json_get_bool(item,"$.redeemed",&invite->redeemed);
  }
  // Gifts in the messages (backend gifts.go), the wallet (wallet.go) and the quests (quests.go).
  // The clan-only ones come in a list of their own (backend clan_decorations.go), into the same array.
#define DECORATION_ITEM \
    social_decoration* x=&d->decorations[d->decoration_count++]; \
    *x=(social_decoration){.id=N("id"),.category=N("category"),.variant=N("template"),.currency=N("currency"),.price=N("price"),.requirement=N("requirement"),.target=N("target"),.tier=N("tier"),.clan_price=N("clanPrice")}; \
    x->palette[0]=(int)mg_json_get_long(item,"$.palette[0]",0);x->palette[1]=(int)mg_json_get_long(item,"$.palette[1]",0); \
    T("name",x->name);mg_json_get_bool(item,"$.available",&x->available);mg_json_get_bool(item,"$.canBuy",&x->can_buy);mg_json_get_bool(item,"$.designed",&x->designed);mg_json_get_bool(item,"$.vipLocked",&x->vip_locked);
  LOOP("decorations",SOCIAL_DECORATIONS) DECORATION_ITEM }
  {size_t players=d->decoration_count;LOOP("clanDecorations",SOCIAL_DECORATIONS-players) DECORATION_ITEM }}
#undef DECORATION_ITEM
  LOOP("decorationPacks",SOCIAL_DECORATION_PACKS)
    social_decoration_pack* x=&d->decoration_packs[d->decoration_pack_count++];
    *x=(social_decoration_pack){.id=N("id"),.currency=N("currency"),.price=N("price"),.requirement=N("requirement")};
    for(int k=0;k<4;k++){char path[16];snprintf(path,sizeof(path),"$.items[%d]",k);x->items[k]=(int)mg_json_get_long(item,path,0);}
    T("name",x->name);T("description",x->description);mg_json_get_bool(item,"$.canBuy",&x->can_buy);
  }
  d->decoration_revision=(int)mg_json_get_long(J("$.decorationRevision"),0);
  for(int k=0;k<4;k++){char path[32];snprintf(path,sizeof(path),"$.equippedDecorations[%d]",k);d->equipped_decorations[k]=(int)mg_json_get_long(J(path),0);}
  {struct mg_str stock=mg_json_get_tok(J("$.decorationStock"));
    int offset=0;struct mg_str key,item;
    while((offset=mg_json_next(stock,offset,&key,&item))>0){
      int id=N("id");
      for(size_t i=0;i<d->decoration_count;i++)if(d->decorations[i].id==id){d->decorations[i].count=N("count");d->decorations[i].fresh=N("new");break;}
    }
  }
  {struct mg_str market=top_value(json,"$.market");social_market* m=&d->market;
   m->ready=market.len>0;m->tab=(int)mg_json_get_long(market,"$.tab",-1);m->page=(int)mg_json_get_long(market,"$.page",0);
   m->own=(int)mg_json_get_long(market,"$.own",0);m->limit=(int)mg_json_get_long(market,"$.limit",3);m->unread=(int)mg_json_get_long(market,"$.unread",0);m->updates=(int)mg_json_get_long(market,"$.updates",0);
   mg_json_get_bool(market,"$.more",&m->more);}
  LOOP("market.listings",SOCIAL_MARKET_PAGE)
    social_market_listing* l=&d->market.listings[d->market.listing_count++];
    l->id=json_id(item,"$.id");l->seller=json_id(item,"$.seller");
    double at=0;mg_json_get_num(item,"$.start",&at);l->start=(time_t)at;
    at=0;mg_json_get_num(item,"$.end",&at);l->end=(time_t)at;
    social_id leader=json_id(item,"$.leader");l->leading=leader==d->self_id;
    jt(item,"$.owner",l->owner,sizeof(l->owner));jt(item,"$.bid",l->bid,sizeof(l->bid));l->has_bid=l->bid[0]&&strcmp(l->bid,"0")!=0;mg_json_get_bool(item,"$.starred",&l->starred);
    parse_market_asset(item,"$.give",&l->give);parse_market_asset(item,"$.want",&l->want);
  }
  LOOP("market.events",SOCIAL_MARKET_PAGE)
    social_market_event* e=&d->market.events[d->market.event_count++];
    e->id=json_id(item,"$.id");mg_json_get_bool(item,"$.review",&e->review);mg_json_get_bool(item,"$.withdraw",&e->withdraw);
    mg_json_get_bool(item,"$.new",&e->fresh);mg_json_get_bool(item,"$.sold",&e->sold);mg_json_get_bool(item,"$.bought",&e->bought);
    {double at=0;mg_json_get_num(item,"$.at",&at);e->at=(time_t)at;}
    jt(item,"$.handle",e->handle,sizeof(e->handle));jt(item,"$.status",e->status,sizeof(e->status));jt(item,"$.reason",e->reason,sizeof(e->reason));
    parse_market_asset(item,"$.give",&e->give);parse_market_asset(item,"$.want",&e->want);
  }
  LOOP("gifts",SOCIAL_GIFTS)
    social_gift* g=&d->gifts[d->gift_count++];*g=(social_gift){.id=N("id"),.sender_id=N("sender"),.kind=(int)N("kind"),.each=(int)N("each"),.claims=(int)N("claims"),.left=(int)N("left"),.created_at=N("created"),.expires_at=N("expires")};
    T("decorationName",g->decoration_name);g->can_claim=true;mg_json_get_bool(item,"$.canClaim",&g->can_claim);
    T("note",g->note);mg_json_get_bool(item,"$.sponsored",&g->sponsored);mg_json_get_bool(item,"$.ended",&g->ended);mg_json_get_bool(item,"$.mine",&g->mine);
    for(int k=0;k<10;k++){char path[40];snprintf(path,sizeof(path),"$.claimers[%d]",k);struct mg_str c=mg_json_get_tok(item,path);if(!c.len)break;g->claimers[k].id=(social_id)mg_json_get_long(c,"$.id",0);jt(c,"$.handle",g->claimers[k].handle,sizeof(g->claimers[k].handle));g->claimer_count++;}
  }
  {social_wallet* w=&d->wallet;mg_json_get_num(J("$.wallet.clanPoints"),&w->clan_points);mg_json_get_num(J("$.wallet.clanPointsEarned"),&w->clan_points_earned);
    for(int k=0;k<3;k++){char path[40];snprintf(path,sizeof(path),"$.wallet.vip[%d]",k);w->vip[k]=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.wallet.vipCost[%d]",k);w->vip_cost[k]=(int)mg_json_get_long(J(path),0);}
    w->vip_until=(time_t)mg_json_get_long(J("$.wallet.vipUntil"),0);mg_json_get_bool(J("$.wallet.vipPermanent"),&w->vip_permanent);
    {struct mg_str v=mg_json_get_tok(J("$.wallet.vipLevel"));memset(&w->vip_level,0,sizeof(w->vip_level));
     if(v.len){w->vip_level.known=true;
      w->vip_level.level=(int)mg_json_get_long(v,"$.level",0);w->vip_level.points=(int)mg_json_get_long(v,"$.points",0);w->vip_level.next=(int)mg_json_get_long(v,"$.next",0);
      w->vip_level.week=(int)mg_json_get_long(v,"$.week",0);w->vip_level.week_cap=(int)mg_json_get_long(v,"$.weekCap",0);w->vip_level.bank=(int)mg_json_get_long(v,"$.bank",0);
      w->vip_level.seen=(int)mg_json_get_long(v,"$.seen",0);w->vip_level.point_time=(int)mg_json_get_long(v,"$.pointTime",0);mg_json_get_bool(v,"$.dailyReady",&w->vip_level.daily_ready);
      w->vip_level.week_end=(time_t)mg_json_get_long(v,"$.weekEnd",0);w->vip_level.day_end=(time_t)mg_json_get_long(v,"$.dayEnd",0);
      for(int k=0;k<7;k++){char path[24];snprintf(path,sizeof(path),"$.passes[%d]",k);w->vip_level.passes[k]=(int)mg_json_get_long(v,path,0);}
      {static const int old_points[3]={60,200,1500};for(int k=0;k<3;k++){char path[24];snprintf(path,sizeof(path),"$.packPoints[%d]",k);w->vip_level.pack_points[k]=(int)mg_json_get_long(v,path,old_points[k]);}}
      // The ladder and the daily chest (2026-12-05); backends from before send neither: the old ladder, no chest table.
      {static const int old_ladder[7]={60,300,900,2250,3600,5400,8000};mg_json_get_bool(v,"$.uncapped",&w->vip_level.uncapped);
       for(int k=0;k<7;k++){char path[40];snprintf(path,sizeof(path),"$.ladder[%d]",k);w->vip_level.ladder[k]=(int)mg_json_get_long(v,path,old_ladder[k]);
        snprintf(path,sizeof(path),"$.daily.squares[%d]",k);w->vip_level.daily_squares[k]=(int)mg_json_get_long(v,path,0);
        for(int r=0;r<4;r++){snprintf(path,sizeof(path),"$.daily.odds[%d][%d]",k,r);w->vip_level.daily_odds[k][r]=(int)mg_json_get_long(v,path,0);}
        for(int r=0;r<2;r++){snprintf(path,sizeof(path),"$.daily.scales[%d][%d]",k,r);w->vip_level.daily_scales[k][r]=(int)mg_json_get_long(v,path,0);}}}
      for(int k=0;k<7;k++){char path[24];snprintf(path,sizeof(path),"$.sets[%d]",k);struct mg_str set=mg_json_get_tok(v,path);if(!set.len)break;
        int l=(int)mg_json_get_long(set,"$.level",0);if(l<1||l>7)continue;w->vip_level.set_known=true;w->vip_level.set_price[l]=(int)mg_json_get_long(set,"$.price",0);mg_json_get_bool(set,"$.owned",&w->vip_level.set_owned[l]);}
      for(int k=0;k<7;k++){char path[24];snprintf(path,sizeof(path),"$.passPrices[%d]",k);w->vip_level.pass_price[k+1]=(int)mg_json_get_long(v,path,0);}
      for(int k=0;k<4;k++){char path[48];snprintf(path,sizeof(path),"$.stickerPacks[%d]",k);struct mg_str pack=mg_json_get_tok(v,path);if(!pack.len)break;
        social_sticker_pack* p=&w->vip_level.packs[w->vip_level.pack_count++];p->level=(int)mg_json_get_long(pack,"$.level",0);p->price=(int)mg_json_get_long(pack,"$.price",0);mg_json_get_bool(pack,"$.owned",&p->owned);
        for(int i=0;i<4;i++){snprintf(path,sizeof(path),"$.stickers[%d]",i);struct mg_str st=mg_json_get_tok(pack,path);if(!st.len)break;social_sticker* x=&p->stickers[p->count++];
          x->id=json_id(st,"$.id");x->owner=json_id(st,"$.owner");jt(st,"$.name",x->name,sizeof(x->name));jt(st,"$.hash",x->hash,sizeof(x->hash));mg_json_get_bool(st,"$.animated",&x->animated);}}}}
    w->received=(int)mg_json_get_long(J("$.wallet.received"),0);w->receive_limit=(int)mg_json_get_long(J("$.wallet.receiveLimit"),0);w->sponsored_left=(int)mg_json_get_long(J("$.wallet.sponsoredLeft"),0);w->sponsored_vip_left=(int)mg_json_get_long(J("$.wallet.sponsoredVipLeft"),0);
    w->tag_slots=(int)mg_json_get_long(J("$.wallet.tagSlots"),1);w->tag_slots_bought=(int)mg_json_get_long(J("$.wallet.tagSlotsBought"),0);w->tag_slots_max=(int)mg_json_get_long(J("$.wallet.tagSlotsMax"),1);w->tag_slot_cost=(int)mg_json_get_long(J("$.wallet.tagSlotCost"),0);mg_json_get_bool(J("$.wallet.tagSlotsBuy"),&w->tag_slots_buy);w->tag_slot_items=(int)mg_json_get_long(J("$.wallet.tagSlotItems"),0);
    for(int k=0;k<4;k++){char path[40];snprintf(path,sizeof(path),"$.wallet.newItems[%d]",k);w->new_items[k]=(int)mg_json_get_long(J(path),0);}
    for(int k=0;k<SOCIAL_CHEST_KINDS;k++)for(int t=0;t<4;t++){char path[48];snprintf(path,sizeof(path),"$.wallet.chests[%d][%d]",k,t);w->chests[k][t]=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.wallet.chestCost[%d][%d]",k,t);w->chest_cost[k][t]=(int)mg_json_get_long(J(path),0);}
    {struct mg_str info=mg_json_get_tok(J("$.wallet.chestInfo"));social_chest_info* c=&w->chest_info;memset(c,0,sizeof(*c));
     if(info.len){c->known=true;c->vip_points=(int)mg_json_get_long(info,"$.vipPoints",0);c->jackpot_scales=(int)mg_json_get_long(info,"$.jackpotScales",0);
      for(int t=0;t<4;t++){char path[40];snprintf(path,sizeof(path),"$.rolls[%d]",t);c->rolls[t]=(int)mg_json_get_long(info,path,1);snprintf(path,sizeof(path),"$.floor[%d]",t);c->floor[t]=(int)mg_json_get_long(info,path,0);snprintf(path,sizeof(path),"$.hit[%d]",t);c->hit[t]=(int)mg_json_get_long(info,path,1000);snprintf(path,sizeof(path),"$.ultra[%d]",t);c->ultra[t]=(int)mg_json_get_long(info,path,0);snprintf(path,sizeof(path),"$.vipUltra[%d]",t);c->vip_ultra[t]=(int)mg_json_get_long(info,path,0);snprintf(path,sizeof(path),"$.vipLegendary[%d]",t);c->vip_legendary[t]=(int)mg_json_get_long(info,path,0);snprintf(path,sizeof(path),"$.vipMythic[%d]",t);c->vip_mythic[t]=(int)mg_json_get_long(info,path,0);snprintf(path,sizeof(path),"$.coinJackpot[%d]",t);c->coin_jackpot[t]=(int)mg_json_get_long(info,path,0);snprintf(path,sizeof(path),"$.coinHit[%d]",t);c->coin_hit[t]=(int)mg_json_get_long(info,path,0);
       for(int r=0;r<4;r++){snprintf(path,sizeof(path),"$.odds[%d][%d]",t,r);c->odds[t][r]=(int)mg_json_get_long(info,path,0);snprintf(path,sizeof(path),"$.packOdds[%d][%d]",t,r);c->pack_odds[t][r]=(int)mg_json_get_long(info,path,0);}
       for(int k=0;k<2;k++){snprintf(path,sizeof(path),"$.coins[%d][%d]",t,k);c->coins[t][k]=(int)mg_json_get_long(info,path,0);}}}}
    for(int t=0;t<4;t++){char path[40];snprintf(path,sizeof(path),"$.wallet.chestBought[%d]",t);w->chest_bought[t]=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.wallet.chestLimit[%d]",t);w->chest_limit[t]=(int)mg_json_get_long(J(path),0);}
    for(int t=0;t<4;t++){char path[40];snprintf(path,sizeof(path),"$.wallet.chestResetCost[%d]",t);w->chest_reset_cost[t]=(int)mg_json_get_long(J(path),0);}
    for(int k=0;k<SOCIAL_CHEST_KINDS;k++)for(int t=0;t<4;t++){char path[56];snprintf(path,sizeof(path),"$.wallet.chestKindBought[%d][%d]",k,t);w->chest_kind_bought[k][t]=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.wallet.chestKindLimit[%d][%d]",k,t);w->chest_kind_limit[k][t]=(int)mg_json_get_long(J(path),0);}
    w->chest_free=false;mg_json_get_bool(J("$.wallet.chestFree"),&w->chest_free);w->chest_day_end=(time_t)mg_json_get_long(J("$.wallet.chestDayEnd"),0);
    for(int k=0;k<SOCIAL_CHEST_KINDS;k++){char path[56];snprintf(path,sizeof(path),"$.wallet.chestGuaranteeRarity[%d]",k);w->chest_guarantee_rarity[k]=(int)mg_json_get_long(J(path),0);
      for(int t=0;t<4;t++){snprintf(path,sizeof(path),"$.wallet.chestPity[%d][%d]",k,t);w->chest_pity[k][t]=(int)mg_json_get_long(J(path),0);}}
    for(int t=0;t<4;t++){char path[48];snprintf(path,sizeof(path),"$.wallet.chestGuaranteeEvery[%d]",t);w->chest_guarantee_every[t]=(int)mg_json_get_long(J(path),0);snprintf(path,sizeof(path),"$.wallet.choiceCrates[%d]",t);w->choice_crates[t]=(int)mg_json_get_long(J(path),0);
      w->choice_option_count[t]=0;snprintf(path,sizeof(path),"$.wallet.choiceOptions[%d]",t);struct mg_str list=mg_json_get_tok(J(path));int offset=0;struct mg_str key,item;
      while(list.len&&(offset=mg_json_next(list,offset,&key,&item))>0&&w->choice_option_count[t]<SOCIAL_CHOICE_OPTIONS){social_chest_reward* x=&w->choice_options[t][w->choice_option_count[t]++];memset(x,0,sizeof(*x));
        x->kind=(int)mg_json_get_long(item,"$.kind",0);x->amount=(int)mg_json_get_long(item,"$.amount",0);x->rarity=(int)mg_json_get_long(item,"$.rarity",0);}}
    {w->chest_winner_count=0;struct mg_str list=mg_json_get_tok(J("$.wallet.chestWinners"));int offset=0;struct mg_str key,item;
     while(list.len&&(offset=mg_json_next(list,offset,&key,&item))>0&&w->chest_winner_count<SOCIAL_CHEST_WINNERS){social_chest_winner* x=&w->chest_winners[w->chest_winner_count++];memset(x,0,sizeof(*x));
       x->user=json_id(item,"$.user");jt(item,"$.name",x->name,sizeof(x->name));x->kind=(int)mg_json_get_long(item,"$.kind",0);x->tier=(int)mg_json_get_long(item,"$.tier",0);x->rarity=(int)mg_json_get_long(item,"$.rarity",0);
       x->item=(int)mg_json_get_long(item,"$.item",0);x->amount=(int)mg_json_get_long(item,"$.amount",0);x->at=(time_t)mg_json_get_long(item,"$.at",0);}}
    {struct mg_str top=mg_json_get_tok(J("$.wallet.topUp"));social_top_up* u=&w->top_up;u->known=top.len>0;u->day_count=u->month_count=0;u->claim.item_count=0;
     if(top.len){u->day_spent=(int)mg_json_get_long(top,"$.daySpent",0);u->month_spent=(int)mg_json_get_long(top,"$.monthSpent",0);u->chest_kind=(int)mg_json_get_long(top,"$.chestKind",SOCIAL_CHEST_PACK);u->choice=false;mg_json_get_bool(top,"$.choice",&u->choice);
      {struct mg_str board=mg_json_get_tok(top,"$.board");u->board_known=board.len>0;static const char* const lists[3]={"$.today","$.month","$.total"};
       for(int b=0;b<3;b++){u->board_count[b]=0;struct mg_str list=board.len?mg_json_get_tok(board,lists[b]):(struct mg_str){0};int offset=0;struct mg_str key,item;
        while(list.len&&(offset=mg_json_next(list,offset,&key,&item))>0&&u->board_count[b]<SOCIAL_TOP_UP_LEADERS){social_top_up_leader* x=&u->board[b][u->board_count[b]++];memset(x,0,sizeof(*x));
         x->user=json_id(item,"$.user");jt(item,"$.name",x->name,sizeof(x->name));x->spent=(int)mg_json_get_long(item,"$.spent",0);}}}
      u->day_claimed=(unsigned)mg_json_get_long(top,"$.dayClaimed",0);u->month_claimed=(unsigned)mg_json_get_long(top,"$.monthClaimed",0);u->day_end=(time_t)mg_json_get_long(top,"$.dayEnd",0);u->month_end=(time_t)mg_json_get_long(top,"$.monthEnd",0);
      for(int m=0;m<2;m++){struct mg_str list=mg_json_get_tok(top,m?"$.monthly":"$.daily");int offset=0;struct mg_str key,item;social_top_up_step* steps=m?u->month:u->day;int* count=m?&u->month_count:&u->day_count;
       while(list.len&&(offset=mg_json_next(list,offset,&key,&item))>0&&*count<SOCIAL_TOP_UP_STEPS){social_top_up_step* s=&steps[(*count)++];memset(s,0,sizeof(*s));
        s->need=(int)mg_json_get_long(item,"$.need",0);s->scales=(int)mg_json_get_long(item,"$.scales",0);s->decorations=(int)mg_json_get_long(item,"$.decorations",0);s->packs=(int)mg_json_get_long(item,"$.packs",0);
        for(int t=0;t<4;t++){char path[24];snprintf(path,sizeof(path),"$.chests[%d]",t);s->chests[t]=(int)mg_json_get_long(item,path,0);}}}
      struct mg_str claim=mg_json_get_tok(top,"$.claim");social_chest_open* o=&u->claim;o->seq=0;
      if(claim.len){o->seq=(int)mg_json_get_long(claim,"$.seq",0);o->kind=(int)mg_json_get_long(claim,"$.kind",0);o->tier=(int)mg_json_get_long(claim,"$.tier",0);
       struct mg_str list=mg_json_get_tok(claim,"$.items");int offset=0;struct mg_str key,item;
       while(list.len&&(offset=mg_json_next(list,offset,&key,&item))>0&&o->item_count<SOCIAL_CHEST_ITEMS){social_chest_reward* x=&o->items[o->item_count++];memset(x,0,sizeof(*x));
        x->kind=(int)mg_json_get_long(item,"$.kind",0);x->amount=(int)mg_json_get_long(item,"$.amount",0);x->rarity=(int)mg_json_get_long(item,"$.rarity",0);mg_json_get_bool(item,"$.dup",&x->dup);}}}}
    {struct mg_str open=mg_json_get_tok(J("$.wallet.chestOpen"));social_chest_open* o=&w->chest_open;o->seq=0;o->item_count=0;
     if(open.len){o->seq=(int)mg_json_get_long(open,"$.seq",0);o->kind=(int)mg_json_get_long(open,"$.kind",0);o->tier=(int)mg_json_get_long(open,"$.tier",0);o->count=(int)mg_json_get_long(open,"$.count",0);
      o->daily=(int)mg_json_get_long(open,"$.daily",0);o->squares=(int)mg_json_get_long(open,"$.squares",0);
      struct mg_str list=mg_json_get_tok(open,"$.items");int offset=0;struct mg_str key,item;
      while(list.len&&(offset=mg_json_next(list,offset,&key,&item))>0&&o->item_count<SOCIAL_CHEST_ITEMS){social_chest_reward* x=&o->items[o->item_count++];
       *x=(social_chest_reward){.kind=(int)mg_json_get_long(item,"$.kind",0),.amount=(int)mg_json_get_long(item,"$.amount",1),.rarity=(int)mg_json_get_long(item,"$.rarity",0),.chest=(int)mg_json_get_long(item,"$.chest",0)};mg_json_get_bool(item,"$.dup",&x->dup);mg_json_get_bool(item,"$.miss",&x->miss);mg_json_get_bool(item,"$.sure",&x->sure);}}}}
  {struct mg_str quests=mg_json_get_tok(J("$.quests"));social_quests* q=&d->quests;if(quests.len){q->known=true;
    mg_json_get_bool(quests,"$.eligible",&q->eligible);mg_json_get_bool(quests,"$.swapped",&q->swapped);mg_json_get_bool(quests,"$.allDone",&q->all_done);q->streak=(int)mg_json_get_long(quests,"$.streak",0);
    mg_json_get_num(quests,"$.allBonus",&q->all_bonus);mg_json_get_num(quests,"$.streakBonus",&q->streak_bonus);q->day_ends=(time_t)mg_json_get_long(quests,"$.dayEnds",0);q->week_ends=(time_t)mg_json_get_long(quests,"$.weekEnds",0);
    q->day_points=(int)mg_json_get_long(quests,"$.dayPoints",0);q->all_points=(int)mg_json_get_long(quests,"$.allPoints",0);mg_json_get_num(quests,"$.achScales",&q->ach_scales);
    for(int t=0;t<4;t++){char path[24];snprintf(path,sizeof(path),"$.achTiers[%d]",t);mg_json_get_num(quests,path,&q->ach_tiers[t]);}
    q->week_points=(int)mg_json_get_long(quests,"$.weekPoints",0);
    for(int w=0;w<2;w++)for(size_t k=0;k<SOCIAL_QUEST_CHESTS;k++){char path[32];snprintf(path,sizeof(path),w?"$.weekChests[%zu]":"$.dayChests[%zu]",k);struct mg_str e=mg_json_get_tok(quests,path);if(!e.len)break;
      social_quest_chest* c=w?&q->week_chests[q->week_chest_count++]:&q->chests[q->chest_count++];*c=(social_quest_chest){.points=(int)mg_json_get_long(e,"$.points",0),.scales=(int)mg_json_get_long(e,"$.scales",0),.chest=(int)mg_json_get_long(e,"$.chest",0),.kind=(int)mg_json_get_long(e,"$.kind",0)};mg_json_get_bool(e,"$.claimed",&c->claimed);}
    for(int list=0;list<2;list++){social_quest* out=list?q->weekly:q->daily;size_t* count=list?&q->weekly_count:&q->daily_count;size_t most=list?SOCIAL_WEEKLY_KINDS:SOCIAL_DAILY_QUESTS;
      for(size_t k=0;k<most;k++){char path[40];snprintf(path,sizeof(path),"$.%s[%zu]",list?"weekly":"daily",k);struct mg_str e=mg_json_get_tok(quests,path);if(!e.len)break;
        social_quest* x=&out[(*count)++];x->kind=(int)mg_json_get_long(e,"$.kind",0);x->progress=(int)mg_json_get_long(e,"$.progress",0);x->target=(int)mg_json_get_long(e,"$.target",1);mg_json_get_num(e,"$.points",&x->points);mg_json_get_bool(e,"$.done",&x->done);
        x->day=(int)mg_json_get_long(e,"$.day",0);x->week=(int)mg_json_get_long(e,"$.week",0);mg_json_get_bool(e,"$.claim",&x->claim);mg_json_get_bool(e,"$.claimed",&x->claimed);mg_json_get_bool(e,"$.fixed",&x->fixed);}}
    for(size_t k=0;k<SOCIAL_MILESTONE_KINDS;k++){char path[40];snprintf(path,sizeof(path),"$.milestones[%zu]",k);struct mg_str e=mg_json_get_tok(quests,path);if(!e.len)break;
      social_milestone_quest* m=&q->milestones[q->milestone_count++];m->kind=(int)mg_json_get_long(e,"$.kind",0);m->tier=(int)mg_json_get_long(e,"$.tier",0);{double v=0;mg_json_get_num(e,"$.value",&v);m->value=(long long)v;}
      for(int t=0;t<4;t++){char sub[24];snprintf(sub,sizeof(sub),"$.targets[%d]",t);struct mg_str target=mg_json_get_tok(e,sub);if(!target.len)break;double v=0;mg_json_get_num(e,sub,&v);m->targets[t]=(long long)v;snprintf(sub,sizeof(sub),"$.points[%d]",t);m->points[t]=(int)mg_json_get_long(e,sub,0);m->tiers=t+1;}}
  }}
  LOOP("wornTags",SOCIAL_WORN_TAGS)
    d->worn_tags[d->worn_tag_count].snake=json_id(item,"$.snake");d->worn_tags[d->worn_tag_count].tag=N("tag");d->worn_tag_count++;
  }
  LOOP("blocks",SOCIAL_BLOCKS)
    d->blocks[d->block_count++]=(social_block){N("owner"),N("target")};
  }
  LOOP("mutes",SOCIAL_MUTES)
    social_mute* m=&d->mutes[d->mute_count++];*m=(social_mute){.user=N("user"),.actor=N("actor"),.scope=N("scope"),.until=N("until")};T("reason",m->reason);
  }
  d->warning_limit=(int)mg_json_get_long(J("$.warningLimit"),6);
  #define STAFF_ASK(out) {social_staff_ask* a=out;*a=(social_staff_ask){.id=N("id"),.user=N("user"),.team=N("team"),.actor=N("actor"),.item=N("item"),.kind=(int)N("kind"),.fields=(int)N("fields"),.status=(int)N("status"),.created=N("created"),.expires=N("expires"),.answered=N("answered")}; \
    mg_json_get_bool(item,"$.forced",&a->forced);T("reason",a->reason);T("name",a->name);T("handle",a->handle);T("answer",a->answer); \
    for(int k=0;k<6;k++){char path[24];snprintf(path,sizeof(path),"$.options[%d]",k);if(!mg_json_get_tok(item,path).len)break;jt(item,path,a->options[k],sizeof(a->options[k]));a->option_count=k+1;}}
  LOOP("staffAsks",SOCIAL_STAFF_ASKS) STAFF_ASK(&d->staff_asks[d->staff_ask_count++]) }
  LOOP("sentAsks",SOCIAL_SENT_ASKS) STAFF_ASK(&d->sent_asks[d->sent_ask_count++]) }
  #undef STAFF_ASK
  LOOP("warnings",64)
    social_warning* w=&d->warnings[d->warning_count++];*w=(social_warning){.id=N("id"),.user=N("user"),.actor=N("actor"),.created=N("created"),.expires=N("expires")};T("reason",w->reason);
  }
  LOOP("allWarnings",SOCIAL_WARNINGS)
    social_warning* w=&d->all_warnings[d->all_warning_count++];*w=(social_warning){.id=N("id"),.user=N("user"),.actor=N("actor"),.created=N("created"),.expires=N("expires")};T("reason",w->reason);
  }
  LOOP("warningFlags",SOCIAL_WARNING_FLAGS)
    d->warning_flags[d->warning_flag_count++]=(social_warning_flag){.user=N("user"),.created=N("created"),.deadline=N("deadline"),.count=(int)N("count"),.status=(int)N("status")};
  }
  parse_reports(d, json);
  LOOP("submissions",SOCIAL_SKINS)
    social_submission* p=&d->submissions[d->submission_count++];p->id=N("id");p->creator=N("creator");p->created=N("created");p->status=N("status");p->accessory=(int)N("accessory")-1;p->tag=N("tag");p->ntl_tag=(int)N("ntlTag")-1;T("name",p->name);T("code",p->code);T("reason",p->reason);
  }
  jt(J("$.selfReferral"),d->self_referral,sizeof(d->self_referral));
  parse_partner_dashboard(d, json);
  LOOP("partnerReviews",256)
    d->partner_reviews[d->partner_review_count].partner=json_id(item,"$.partner");d->partner_reviews[d->partner_review_count].user=json_id(item,"$.user");d->partner_reviews[d->partner_review_count].created=(time_t)mg_json_get_long(item,"$.created",0);
    jt(item,"$.status",d->partner_reviews[d->partner_review_count].status,sizeof(d->partner_reviews[d->partner_review_count].status));d->partner_reviews[d->partner_review_count].score=(int)mg_json_get_long(item,"$.score",0);d->partner_reviews[d->partner_review_count].reasons=(int)mg_json_get_long(item,"$.reasons",0);
    mg_json_get_bool(item,"$.cleared",&d->partner_reviews[d->partner_review_count].cleared);d->partner_review_count++;
  }
d->self_invites=(int)mg_json_get_long(J("$.selfInvites"),0);d->self_points_earned=d->self_points=0;mg_json_get_num(J("$.selfPointsEarned"),&d->self_points_earned);mg_json_get_num(J("$.selfPoints"),&d->self_points);d->self_quests=(int)mg_json_get_long(J("$.selfQuests"),0);
  LOOP("referrals",SOCIAL_USERS)
    d->referrals[d->referral_count].user=json_id(item,"$.user");d->referrals[d->referral_count++].by=json_id(item,"$.by");
  }
  LOOP("fakes",64)
    d->fakes[d->fake_count].snake=json_id(item,"$.snake");d->fakes[d->fake_count].kind=N("kind");{double n=0;mg_json_get_num(item,"$.seenAt",&n);d->fakes[d->fake_count].seen=n>0;d->fakes[d->fake_count].seen_at=n;n=0;mg_json_get_num(item,"$.x",&n);d->fakes[d->fake_count].x=(float)n;n=0;mg_json_get_num(item,"$.y",&n);d->fakes[d->fake_count].y=(float)n;}d->fake_count++;
  }
  LOOP("events",128)
    social_event* e=&d->events[d->event_count++];e->id=json_id(item,"$.id");e->team=json_id(item,"$.team");e->creator=json_id(item,"$.creator");
    {double n=0;mg_json_get_num(item,"$.start",&n);e->start=(long long)n;n=0;mg_json_get_num(item,"$.duration",&n);e->duration=(long long)n;}
    T("server",e->server);e->status=N("status");e->count=N("count");e->tier=N("tier");e->repeat=N("repeat");{double n=0;mg_json_get_num(item,"$.ended",&n);e->ended=(long long)n;}mg_json_get_bool(item,"$.public",&e->is_public);
    {double n=0;mg_json_get_num(item,"$.mine",&n);e->attended=(long long)n;n=0;mg_json_get_num(item,"$.need",&n);e->attendance_needed=(long long)n;}mg_json_get_bool(item,"$.missed",&e->missed);e->paused=false;mg_json_get_bool(item,"$.paused",&e->paused);e->late=false;mg_json_get_bool(item,"$.late",&e->late);
    {double half=0;mg_json_get_num(item,"$.rewardHalf",&half);e->reward=half/2;e->rewarded_count=0;e->rewarded=false;
      for(int k=0;k<256;k++){char path[32];snprintf(path,sizeof(path),"$.rewarded[%d]",k);long user=mg_json_get_long(item,path,0);if(user<=0)break;e->rewarded_count++;if((social_id)user==d->self_id)e->rewarded=true;}}
    for(int k=0;k<SOCIAL_EVENT_GOALS;k++){char path[40];snprintf(path,sizeof(path),"$.goals[%d]",k);struct mg_str goal=mg_json_get_tok(item,path);if(!goal.len)break;e->goals[k].kind=(int)mg_json_get_long(goal,"$.kind",0);e->goals[k].target=(int)mg_json_get_long(goal,"$.target",0);e->goals[k].enemy=json_id(goal,"$.enemy");e->goals[k].progress=(int)mg_json_get_long(goal,"$.progress",0);mg_json_get_bool(goal,"$.done",&e->goals[k].done);e->goal_count=k+1;}
    for(int k=0;k<SOCIAL_EVENT_PEOPLE;k++){char path[40];snprintf(path,sizeof(path),"$.joined[%d]",k);if(!mg_json_get_tok(item,path).len)break;e->joined[e->joined_count++]=json_id(item,path);}
    for(int k=0;k<SOCIAL_EVENT_PEOPLE;k++){char path[40];snprintf(path,sizeof(path),"$.present[%d]",k);if(!mg_json_get_tok(item,path).len)break;e->present[e->present_count++]=json_id(item,path);}
  }
  LOOP("milestones",128)
    social_milestone* p=&d->milestones[d->milestone_count++];p->id=N("id");p->user=N("user");p->score=N("score");p->created=N("created");p->up=N("upvotes");p->down=N("downvotes");p->my_vote=N("myVote");T("snakeName",p->snake_name);T("server",p->server);mg_json_get_bool(item,"$.ended",&p->ended);mg_json_get_bool(item,"$.killedAnonymous",&p->killed_anonymous);mg_json_get_bool(item,"$.deathReplay",&p->death_replay);p->killed_user=N("killedUser");T("killedName",p->killed_name);T("killedHandle",p->killed_handle);T("killedReservedName",p->killed_reserved);p->killed_reserved_id=N("killedReserved");p->reserved=N("reserved");T("reservedName",p->reserved_name);p->owner_user=N("ownerUser");T("ownerHandle",p->owner_handle);p->flagged=score_flags_parse(item,"$.flags",&p->flags);
  }
#undef LOOP
#undef N
#undef T
  if(!social_get_profile(d,d->self_id))return false;
  remote_state* remote=s->state;
  if(remote){
    const social_profile* own=social_get_profile(d,d->self_id);remote->server_active=own->active_team_id;remote->server_active_changed=own->active_changed;remote->server_active_known=true;
    if(remote->active_requested>remote->active_resolved)active_clan_apply(d,remote->active_value,own->active_changed);
  }
  if(remote){jt(J("$.etag"),remote->etag,sizeof(remote->etag));remote->server_privacy=social_get_profile(d,d->self_id)->hidden_fields;remote->server_privacy_known=true;
    if(remote->privacy_requested>remote->privacy_resolved)privacy_apply(d,remote->privacy_value);
    for(int i=0;i<SOCIAL_TEAMS*2;i++){clan_setting* setting=&remote->settings[i];if(!setting->team)continue;const social_team* team=social_get_team(d,setting->team);if(!team)continue;setting->server_value=clan_setting_value(team,setting->action);setting->server_known=true;if(setting->requested>setting->resolved)clan_setting_apply(d,setting,setting->value);}
  }
  long cooldown=mg_json_get_long(J("$.globalCooldownSeconds"),0);if(cooldown>0&&cooldown<=5){uint64_t until=mg_millis()+(uint64_t)cooldown*1000;if(until>s->global_chat_cooldown_until)s->global_chat_cooldown_until=until;}s->connecting=false;
  // Slim snapshots: the sections the server left out, kept as they were (the skins until the repository is
  // open again, the reserved accounts until an admin opens their page).
  {struct mg_str kept=mg_json_get_tok(J("$.kept"));struct mg_str name;for(size_t next=0;kept.len&&(next=mg_json_next(kept,next,NULL,&name))>0;){
    if(name.len==7&&!memcmp(name.buf,"\"skins\"",7)){d->skin_count=s->cache.skin_count;memcpy(d->skins,s->cache.skins,d->skin_count*sizeof(d->skins[0]));}
    else if(name.len==10&&!memcmp(name.buf,"\"reserved\"",10)){d->reserved_count=s->cache.reserved_count;memcpy(d->reserved,s->cache.reserved,d->reserved_count*sizeof(d->reserved[0]));}}}
  // The players asked for (users=) are kept beside the snapshot, as long as they are shown.
  {social_wanted* w=&s->wanted;
   if(w->count&&!w->profiles)w->profiles=calloc(SOCIAL_WANTED,sizeof(*w->profiles));
   for(size_t k=0;w->profiles&&k<w->count;k++){if(!w->asked[k])continue;for(size_t i=0;i<d->user_count;i++)if(d->users[i].id==w->ids[k]){w->profiles[k]=d->users[i];w->have[k]=true;break;}}
   d->wanted=w;}
  d->available=true;copy(d->status,sizeof(d->status),LocalizeText("TEXT_SOCIAL_SERVICE_CONNECTED_3675CA30"));s->cache=*d;return true;
}
static void finish_partner_spectator(remote_state* r, int status, struct mg_str body) {
  if (r->spectator_pending && r->spectator_sent == r->spectator_wanted) {
    r->spectator_failed = status != 200 || !parse_partner_spectator(r, body);
    r->spectator_pending = false;
  }
}
const social_message* social_pending_message(const social_service* s,size_t index,bool music) {
  const remote_state* r=s->provider==&social_remote_provider?s->state:NULL;
  for(size_t i=0;r&&i<r->pending_count;i++)
    if(r->pending[i].music==music && index--==0)return &r->pending[i].message;
  return NULL;
}

social_id social_post_row_id(const social_service* s,social_id id,bool music) {
  const remote_state* r=s->provider==&social_remote_provider?s->state:NULL;
  if(r&&id)for(size_t i=0;i<sizeof(r->post_rows)/sizeof(r->post_rows[0]);i++)
    if(r->post_rows[i].server==id&&r->post_rows[i].music==music)return r->post_rows[i].local;
  return id;
}

static void keep_post_row(remote_state* r,social_id id,social_id local,bool music) {
  if(!id||!local)return;
  size_t i=r->next_post_row++%(sizeof(r->post_rows)/sizeof(r->post_rows[0]));
  r->post_rows[i].server=id;
  r->post_rows[i].local=local;
  r->post_rows[i].music=music;
}

static social_id pending_drop(remote_state* r,const char* body) {
  for(size_t i=0;i<r->pending_count;i++)if(r->pending[i].body==body){
    social_id local=r->pending[i].message.id;
    r->pending_count--;
    memmove(r->pending+i,r->pending+i+1,(r->pending_count-i)*sizeof(r->pending[0]));
    return local;
  }
  return 0;
}

static void pending_add(remote_state* r,const social_command* c,const char* body) {
  bool music=c->action==SOCIAL_MUSIC_CHAT;
  bool image=c->action==SOCIAL_SEND_IMAGE||(music&&c->value==9);
  bool voice=c->action==SOCIAL_SEND_VOICE||(music&&c->value==10);
  if(!(image||voice||(music&&c->value==1)||c->action==SOCIAL_SEND_MESSAGE||
       c->action==SOCIAL_SEND_STAFF_MESSAGE||c->action==SOCIAL_SEND_TICKET_MESSAGE||
       c->action==SOCIAL_SEND_STICKER))return;
  if(r->pending_count>=sizeof(r->pending)/sizeof(r->pending[0]))return;
  const social_snapshot* d=&r->service->cache;
  size_t i=r->pending_count++;
  r->pending[i].body=body;
  r->pending[i].music=music;
  social_message* m=&r->pending[i].message;
  const social_profile* self=social_get_profile(d,d->self_id);
  bool staff=c->as_staff||(self&&self->community_role>0&&
      (c->action==SOCIAL_SEND_TICKET_MESSAGE||(c->action==SOCIAL_SEND_STAFF_MESSAGE&&c->user_id!=d->self_id)));
  *m=(social_message){.id=++r->pending_id,.sender_id=staff?99999:d->self_id,.staff_actor=staff?d->self_id:0,
    .channel=c->channel,.created_at=time(NULL),
    .sticker=(c->action==SOCIAL_SEND_STICKER||(music&&c->value==1))?c->item_id:0};
  if(music||c->channel==SOCIAL_TEAM||c->channel==SOCIAL_PARTY)m->target_id=c->team_id;
  else if(c->channel==SOCIAL_TICKET)m->target_id=c->item_id;
  else if(c->channel==SOCIAL_DM||c->channel==SOCIAL_STAFF)m->target_id=c->user_id;
  copy(m->text,sizeof(m->text),image?LocalizeText("TEXT_REPLY_KIND_IMAGE"):voice?LocalizeText("TEXT_REPLY_KIND_VOICE"):c->text?c->text:"");
  if(c->effect)copy(m->effect,sizeof(m->effect),c->effect);
  if(music)m->reply.id=c->reply_id;
  else if(c->reply_id)for(size_t j=0;j<d->message_count;j++){
    const social_message* quote=&d->messages[j];
    if(quote->id!=c->reply_id)continue;
    m->reply.id=quote->id;
    m->reply.sender=quote->sender_id;
    copy(m->reply.text,sizeof(m->reply.text),quote->text);
    if(quote->sticker)copy(m->reply.kind,sizeof(m->reply.kind),"sticker");
    else if(!strncmp(quote->text,"<gif>",5))copy(m->reply.kind,sizeof(m->reply.kind),"gif");
    memcpy(m->reply.censor,quote->censor,sizeof(m->reply.censor));
    m->reply.censor_count=quote->censor_count;
    break;
  }
}

static void event(struct mg_connection* c,int ev,void* data) {
  remote_state* r=c->fn_data;social_service* s=r->service;
  if(ev==MG_EV_HTTP_MSG){
    struct mg_http_message* h=data;r->saw_response=true;int status=mg_http_status(h);
    if (r->kind == REQUEST_PARTNER_SPECTATOR) {
      finish_partner_spectator(r, status, h->body);
      c->is_closing = 1;
      return;
    }
    social_id local_id=r->kind==2?pending_drop(r,NULL):0;
    if(r->kind==2&&r->action==SOCIAL_SET_PRIVACY)privacy_resolve(r,status>=200&&status<300);
    if(r->kind==2&&r->action==SOCIAL_SET_ACTIVE_TEAM)active_clan_resolve(r,status>=200&&status<300,h->body);
    if(r->kind==2&&clan_setting_action(r->action))clan_setting_resolve(r,status>=200&&status<300);
    if(r->kind==2&&(r->action==SOCIAL_SEND_MESSAGE||r->action==SOCIAL_SHARE_ACHIEVEMENT)&&(r->action_channel==SOCIAL_GLOBAL||r->action_channel==SOCIAL_REGIONAL)&&status==429){long seconds=mg_json_get_long(h->body,"$.cooldownSeconds",5);if(seconds<1||seconds>5)seconds=5;s->global_chat_cooldown_until=mg_millis()+(uint64_t)seconds*1000;unsigned keep=0,total=r->count;for(unsigned i=0;i<total;i++){unsigned slot=(r->head+i)%32;if((r->actions[slot]==SOCIAL_SEND_MESSAGE||r->actions[slot]==SOCIAL_SHARE_ACHIEVEMENT)&&(mg_json_get_long(mg_str(r->queue[slot]),"$.channel",0)==SOCIAL_GLOBAL||mg_json_get_long(mg_str(r->queue[slot]),"$.channel",0)==SOCIAL_REGIONAL)){pending_drop(r,r->queue[slot]);mg_free(r->queue[slot]);continue;}unsigned dest=(r->head+keep++)%32;r->queue[dest]=r->queue[slot];r->actions[dest]=r->actions[slot];}r->count=keep;}
    // Refused because the mobile app holds the account; any answer that is not this refusal ends it.
    if(r->kind==1||r->kind==2){char device[16];jt(h->body,"$.inUse",device,sizeof(device));s->in_use_elsewhere=status==423&&device[0];}
    // Not the signed release while the server refuses those: same idea, until an answer that is not this refusal.
    if(r->kind<=2){bool unofficial=false;mg_json_get_bool(h->body,"$.unofficialClient",&unofficial);s->unofficial_client=status==403&&unofficial;}
    if(status>=200&&status<300){
      if(r->kind==2){
        if(r->action==SOCIAL_WEAR_TAG&&mg_json_get_tok(h->body,"$.wornTag").len){for(size_t i=0;i<s->cache.user_count;i++)if(s->cache.users[i].id==s->cache.self_id)s->cache.users[i].tag=json_id(h->body,"$.wornTag");}
        if(r->action==SOCIAL_DELETE_MESSAGE){social_id deleted=json_id(h->body,"$.deletedMessage");if(deleted)for(size_t i=0;i<s->cache.message_count;i++)if(s->cache.messages[i].id==deleted){memmove(s->cache.messages+i,s->cache.messages+i+1,(s->cache.message_count-i-1)*sizeof(social_message));s->cache.message_count--;break;}}
        // An edited message (backend message_edit.go): its new text at once, before the next snapshot.
        if(r->action==SOCIAL_EDIT_MESSAGE){struct mg_str raw=mg_json_get_tok(h->body,"$.editedMessage");social_id id=raw.len?json_id(raw,"$.id"):0;for(size_t i=0;id&&i<s->cache.message_count;i++)if(s->cache.messages[i].id==id){social_message* m=&s->cache.messages[i];jt_document(raw,"$.text",m->text,sizeof(m->text));m->edited=(time_t)mg_json_get_long(raw,"$.edited",(long)time(NULL));jt(raw,"$.lang",m->lang,sizeof(m->lang));m->censor_count=social_parse_censor(raw,m->text,m->censor,SOCIAL_CENSORED);m->mention_count=0;for(size_t k=0;k<16;k++){char path[40];snprintf(path,sizeof(path),"$.mentions[%zu]",k);struct mg_str mention=mg_json_get_tok(raw,path);if(!mention.len)break;int start=mg_json_get_long(mention,"$.start",-1),length=mg_json_get_long(mention,"$.length",0);if(start<0||length<1||(size_t)start+length>strlen(m->text))continue;size_t index=m->mention_count++;m->mentions[index].user=mg_json_get_long(mention,"$.user",0);m->mentions[index].start=start;m->mentions[index].length=length;}break;}}
        if(r->action==SOCIAL_MUSIC_CHAT&&mg_json_get_tok(h->body,"$.music").len){
          keep_post_row(r,json_id(h->body,"$.sentMusicMessage"),local_id,true);
          music_rooms_snapshot(h->body.buf,h->body.len);
        }
        {struct mg_str raw=mg_json_get_tok(h->body,"$.sentMessage");if(raw.len){social_id id=json_id(raw,"$.id");keep_post_row(r,id,local_id,false);bool exists=false;for(size_t i=0;i<s->cache.message_count;i++)exists|=s->cache.messages[i].id==id;if(id&&!exists){if(s->cache.message_count==SOCIAL_MESSAGES){memmove(s->cache.messages,s->cache.messages+1,(SOCIAL_MESSAGES-1)*sizeof(social_message));s->cache.message_count--;}social_message* m=&s->cache.messages[s->cache.message_count++];memset(m,0,sizeof(*m));m->id=id;m->sender_id=json_id(raw,"$.sender");m->target_id=json_id(raw,"$.target");m->channel=mg_json_get_long(raw,"$.channel",0);m->created_at=mg_json_get_long(raw,"$.created",0);
          m->staff_actor=json_id(raw,"$.staffActor");m->sticker=json_id(raw,"$.sticker");
          jt(raw,"$.image.name",m->image.name,sizeof(m->image.name));
          m->image.width=json_id(raw,"$.image.width");m->image.height=json_id(raw,"$.image.height");m->image.expires=json_id(raw,"$.image.expires");
          jt(raw,"$.voice.name",m->voice.name,sizeof(m->voice.name));jt(raw,"$.voice.wave",m->voice.wave,sizeof(m->voice.wave));
          m->voice.duration=json_id(raw,"$.voice.duration");m->voice.expires=json_id(raw,"$.voice.expires");
          jt_document(raw,"$.text",m->text,sizeof(m->text));jt(raw,"$.effect",m->effect,sizeof(m->effect));jt(raw,"$.lang",m->lang,sizeof(m->lang));m->censor_count=social_parse_censor(raw,m->text,m->censor,SOCIAL_CENSORED);struct mg_str quote=mg_json_get_tok(raw,"$.reply");if(quote.len){m->reply.id=json_id(quote,"$.id");m->reply.sender=json_id(quote,"$.sender");jt(quote,"$.kind",m->reply.kind,sizeof(m->reply.kind));jt(quote,"$.text",m->reply.text,sizeof(m->reply.text));mg_json_get_bool(quote,"$.deleted",&m->reply.deleted);m->reply.censor_count=social_parse_censor(quote,m->reply.text,m->reply.censor,SOCIAL_CENSORED);}
          // The clan emojis in it, for drawing it before the next snapshot.
          struct mg_str list=mg_json_get_tok(h->body,"$.emojis"),e;for(size_t at=0;s->cache.emoji_ref_count<SOCIAL_EMOJI_REFS&&(at=mg_json_next(list,at,NULL,&e))>0;){social_id eid=json_id(e,"$.id");bool known=false;for(size_t k=0;k<s->cache.emoji_ref_count;k++)known|=s->cache.emoji_refs[k].id==eid;if(known||!eid)continue;social_clan_emoji* x=&s->cache.emoji_refs[s->cache.emoji_ref_count];memset(x,0,sizeof(*x));x->id=eid;x->team=json_id(e,"$.team");jt(e,"$.name",x->name,sizeof(x->name));jt(e,"$.hash",x->hash,sizeof(x->hash));mg_json_get_bool(e,"$.public",&x->is_public);if(x->name[0]&&strlen(x->hash)==16)s->cache.emoji_ref_count++;}}}}
      }

      if(r->kind==2&&r->action==SOCIAL_UPDATE_PRESENCE){bool uncounted=false;mg_json_get_bool(h->body,"$.uncounted",&uncounted);s->uncounted_game=uncounted;}
      if(r->kind==6){char message[256];social_json_localized(h->body,"message",message,sizeof(message));
        // A proxy that does not forward this route answers 200 without a message.
        if(message[0])feedback(r,message,false);else feedback(r,LocalizeText("SERVER_EMAIL_LOGIN_IS_NOT_AVAILABLE_ON_THIS_SERVER_YET_A14F1B45"),true);
      } else if(r->kind==0||r->kind==7||r->kind==8){
        memset(s->invite_code,0,sizeof(s->invite_code));s->invite_required=false;
        s->session.user_id=mg_json_get_long(h->body,"$.user",0);jt(h->body,"$.token",s->session.token,sizeof(s->session.token));
        if(s->session.user_id<100000||strlen(s->session.token)!=64||!social_identity_save_real_slot(&s->session,s->debug_slot)){
          r->identity_failed=true;s->connecting=false;copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_COULD_NOT_SAVE_REAL_ACCOUNT_CHECK_SESSION_FILE_PERMISS_88CDB676"));feedback(r,s->cache.status,true);
        }else {r->identity_failed=false;s->auth_required=false;r->client_started=false;r->etag[0]=0;r->refresh=true;feedback(r,LocalizeText("TEXT_ACTION_COMPLETED_30833CF2"),false);}
      } else if(r->kind==5){r->client_started=true;r->refresh=true;
      } else if(r->kind==4){
        jt(h->body,"$.policy.version",s->cache.policy_version,sizeof(s->cache.policy_version));jt_document(h->body,"$.policy.text",s->cache.policy_text,sizeof(s->cache.policy_text));
        bool valid=s->cache.policy_version[0]&&mg_json_get_bool(h->body,"$.inviteRequired",&s->invite_required)&&mg_json_get_bool(h->body,"$.registrationOpen",&s->cache.registration_open);
        s->email_login=false;mg_json_get_bool(h->body,"$.emailLogin",&s->email_login);
        s->cache.available=valid;s->connecting=false;copy(s->cache.status,sizeof(s->cache.status),LocalizeText(valid?"TEXT_SOCIAL_SERVICE_CONNECTED_3675CA30":"TEXT_SIGNUP_METADATA_INVALID"));
      } else if(r->kind==10){free(r->icon_image);r->icon_image=mg_json_get_str(h->body,"$.image");if(r->icon_image&&strlen(r->icon_image)>65536){free(r->icon_image);r->icon_image=NULL;}snprintf(r->icon_loaded,sizeof(r->icon_loaded),"%s",r->icon_sent);
      } else if(r->kind==3){free(r->avatar_original);r->avatar_original=mg_json_get_str(h->body,"$.image");r->avatar_loaded=r->avatar_sent,r->stream_loaded=r->stream_sent;if(r->avatar_original&&strlen(r->avatar_original)>349528){free(r->avatar_original);r->avatar_original=NULL;}}
      else if(r->kind==9){if(r->directory_region==s->directory_region&&r->directory_offset==s->directory_offset){for(int i=0;i<30;i++){char path[48];snprintf(path,sizeof(path),"$.ids[%d]",i);social_id id=json_id(h->body,path);if(!id)break;if(!directory_add(s,id))break;}s->directory_total=(size_t)json_id(h->body,"$.total");s->directory_offset=(int)json_id(h->body,"$.next");s->directory_ready=true;struct mg_str list=mg_json_get_tok(h->body,"$.users"),item;social_profile* profile=calloc(1,sizeof(*profile));if(profile){for(size_t next=0;(next=mg_json_next(list,next,NULL,&item))>0;){memset(profile,0,sizeof(*profile));parse_directory_profile(s,item,profile);if(profile->id)cache_directory_profile(s,&s->cache,profile);}free(profile);}}}
      else if(r->kind==1){
        int64_t snapshot_now=0;
        const struct mg_str* server_time=mg_http_get_header(h,"X-Vlither-Music-Time");
        if(server_time){
          char stamp[32];
          snprintf(stamp,sizeof(stamp),"%.*s",(int)server_time->len,server_time->buf);
          snapshot_now=strtoll(stamp,NULL,10);
          music_rooms_clock(snapshot_now,mg_millis()+30000-r->deadline);
        }
        bool unchanged=false;if(h->body.len<64)mg_json_get_bool(h->body,"$.unchanged",&unchanged);
        // Nothing changed for this viewer; a cache lost to an error is fetched again in full.
        if(unchanged){if(!s->cache.available)r->etag[0]=0;s->connecting=false;}
        else if((music_rooms_snapshot(h->body.buf,h->body.len),!parse_snapshot(s,h->body,snapshot_now))){s->connecting=false;s->cache.available=false;copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_INVALID_SERVER_SNAPSHOT_81018709"));}
        else pictures_follow_up(r);}
else if(r->action==SOCIAL_ACK_DELIVERY){r->delivery_acked=r->delivery_sent;}
else if(r->action==SOCIAL_DELETE_ACCOUNT){
  social_identity_forget_real_slot(s->debug_slot);
  memset(&s->session,0,sizeof(s->session));memset(&s->cache,0,sizeof(s->cache));
  r->identity_failed=true;r->refresh=false;
  copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_ACCOUNT_DELETED"));
  feedback(r,s->cache.status,false);
}
else if(r->action==SOCIAL_SEARCH_USERS){char query[64];jt_document(h->body,"$.query",query,sizeof(query));if(!strcmp(query,s->search_query)){s->search_pending=false;size_t offset=(size_t)mg_json_get_long(h->body,"$.offset",0);s->search_total=mg_json_get_long(h->body,"$.total",0);if(offset==0)s->search_count=0;if(offset==s->search_count){for(size_t k=0;k<10&&s->search_count<SOCIAL_USERS;k++){char p[32];snprintf(p,sizeof(p),"$.ids[%zu]",k);if(!mg_json_get_tok(h->body,p).len)break;s->search_ids[s->search_count++]=mg_json_get_long(h->body,p,0);}}}}
      else if(r->action!=SOCIAL_DELETE_MESSAGE&&r->action!=SOCIAL_ACK_DELIVERY&&r->action!=SOCIAL_UPDATE_PRESENCE&&r->action!=SOCIAL_MARK_CHAT_READ){char message[128];social_json_localized(h->body,"message",message,sizeof(message));feedback(r,message[0]?message:LocalizeText("TEXT_ACTION_COMPLETED_30833CF2"),false);}
    }else{
      if(r->kind!=3)s->connecting=false;
      if(r->kind==0&&r->secure){bool required=false;mg_json_get_bool(h->body,"$.inviteRequired",&required);char raw_error[128];jt(h->body,"$.error",raw_error,sizeof(raw_error));s->invite_required=required||!strcmp(raw_error,"A valid invite code is required")||!strcmp(raw_error,"Invite code is invalid, expired or exhausted");}
      if(r->action==SOCIAL_SEARCH_USERS)s->search_pending=false;
      char message[256];social_json_localized(h->body,"error",message,sizeof(message));if(!message[0])snprintf(message,sizeof(message),LocalizeText("TEXT_SOCIAL_SERVER_RETURNED_HTTP_D8D30957"),status);
      if(r->kind==0||r->kind==6||r->kind==7||r->kind==8||(r->kind==2&&r->action!=SOCIAL_ACK_DELIVERY&&r->action!=SOCIAL_UPDATE_PRESENCE&&r->action!=SOCIAL_MARK_CHAT_READ))feedback(r,message,true);
      if((r->kind!=2&&r->kind!=3&&r->kind!=6&&r->kind!=7&&r->kind!=8&&r->kind!=10)||status==401){s->cache.available=false;copy(s->cache.status,sizeof(s->cache.status),message);}
      if(status==401){r->identity_failed=true;s->auth_required=true;}
    }
    if(r->result_path[0]){if(status>=200&&status<300){remove(r->result_path);r->result_failed[0]=0;r->result_retry=0;}else{snprintf(r->result_failed,sizeof(r->result_failed),"%s",r->result_path);r->result_retry=mg_millis()+10000;}r->result_path[0]=0;}
    // Presence and delivery marks change nothing this client shows; the regular poll is enough.
    if(r->kind==2){if(r->action!=SOCIAL_UPDATE_PRESENCE&&r->action!=SOCIAL_ACK_DELIVERY&&r->action!=SOCIAL_MARK_CHAT_READ)r->refresh=true;if(r->action==SOCIAL_SET_AVATAR&&status<300){r->avatar_loaded=0;free(r->avatar_original);r->avatar_original=NULL;}}
    if(r->kind==3)r->avatar_loaded=r->avatar_sent,r->stream_loaded=r->stream_sent;
    if(r->kind==10)snprintf(r->icon_loaded,sizeof(r->icon_loaded),"%s",r->icon_sent);
    if(r->kind==1)r->last_snapshot=mg_millis();
    if(r->kind==9)s->directory_pending=false;
    r->next_poll=mg_millis()+(status>=300?3000:r->kind==4?10000:r->kind==1?500:0);c->is_closing=1;
  }else if(ev==MG_EV_POLL){if(mg_millis()>r->deadline)c->is_closing=1;}
  else if(ev==MG_EV_READ){if(c->recv.len>8388608)c->is_closing=1;}
  else if(ev==MG_EV_CLOSE){
    if (r->kind == REQUEST_PARTNER_SPECTATOR) {
      if (!r->saw_response) finish_partner_spectator(r, 0, mg_str(""));
      r->connection = NULL;
      return;
    }
    if(r->kind==2&&!r->saw_response)pending_drop(r,NULL);
    if(r->result_path[0]){snprintf(r->result_failed,sizeof(r->result_failed),"%s",r->result_path);r->result_path[0]=0;r->result_retry=mg_millis()+10000;}

    if(!r->saw_response&&r->kind==2&&clan_setting_action(r->action)){clan_setting_resolve(r,false);r->refresh=true;}
    if(!r->saw_response&&r->kind!=3&&r->kind!=10)s->connecting=false;
    if(!r->saw_response&&r->kind==2&&r->action==SOCIAL_SET_ACTIVE_TEAM){active_clan_resolve(r,false,mg_str("{}"));r->refresh=true;}
    if(!r->saw_response&&r->kind==2&&r->action==SOCIAL_SET_PRIVACY){privacy_resolve(r,false);r->refresh=true;}
    if(!r->saw_response&&r->kind==0&&r->secure) s->invite_required=true;
    if(!r->saw_response&&r->kind==3)r->avatar_loaded=r->avatar_sent,r->stream_loaded=r->stream_sent;
    if(!r->saw_response&&r->kind==10)snprintf(r->icon_loaded,sizeof(r->icon_loaded),"%s",r->icon_sent);
    if(!r->saw_response&&r->kind!=3&&r->kind!=10){s->cache.available=false;copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_SOCIAL_SERVER_UNREACHABLE_OR_HTTPS_VERIFICATION_FAILED_1F6A80A4"));r->next_poll=mg_millis()+3000;if(r->kind==2&&r->action!=SOCIAL_ACK_DELIVERY&&r->action!=SOCIAL_UPDATE_PRESENCE&&r->action!=SOCIAL_MARK_CHAT_READ)feedback(r,LocalizeText("TEXT_RESPONSE_LOST_ACTION_MAY_HAVE_COMPLETED_REFRESH_BEFORE_68F423CF"),true);}
    if(!r->saw_response&&r->kind==0&&r->secure)copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_ENROLLMENT_RESPONSE_LOST_CODE_MAY_HAVE_BEEN_USED_CONTA_9233602A"));
    r->connection=NULL;
  }
}
static void request(remote_state* r,int kind,const char* body) {
  if(kind==1)r->command_burst=0;
  else if(kind==2){
    r->command_burst++;
    for(size_t i=0;i<r->pending_count;i++)if(r->pending[i].body==body){r->pending[i].body=NULL;break;}
  }
  r->claim_announcement_sent=kind==2&&r->action==SOCIAL_CLAIM_ANNOUNCEMENT?json_id(mg_str(body),"$.item"):0;
  long decoration_value=kind==2&&r->action==SOCIAL_DEV_CONFIG?mg_json_get_long(mg_str(body),"$.value",0):0;
  r->decoration_command=kind==2&&(r->action==SOCIAL_UPLOAD_DECORATION_ART||(decoration_value>=90&&decoration_value<=93));
  if((kind==0||kind==1)&&!r->service->cache.available)r->service->connecting=true;
  if(kind==2&&r->action==SOCIAL_SET_ACTIVE_TEAM){r->active_sent=r->active_requested;r->active_sent_value=json_id(mg_str(body),"$.team");}
  r->sent_setting=-1;if(kind==2){r->action_channel=(int)mg_json_get_long(mg_str(body),"$.channel",0);if(clan_setting_action(r->action)){social_id team=mg_json_get_long(mg_str(body),"$.team",0);for(int i=0;i<SOCIAL_TEAMS*2;i++)if(r->settings[i].team==team&&r->settings[i].action==r->action){r->sent_setting=i;r->settings[i].sent=r->settings[i].requested;r->settings[i].sent_value=(int)mg_json_get_long(mg_str(body),"$.value",0);break;}}}
  if(kind==3){free(r->avatar_original);r->avatar_original=NULL;r->avatar_loaded=0;}
  if(kind==2&&r->action==SOCIAL_SET_PRIVACY){r->privacy_sent=r->privacy_requested;r->privacy_sent_value=(unsigned)mg_json_get_long(mg_str(body),"$.value",0);}
  char avatar_path[64];snprintf(avatar_path,sizeof(avatar_path),r->stream_sent?"/v1/stream-thumbnail?id=%u":"/v1/avatar?user=%u",r->avatar_sent);
  // Messages in pages, when the interface asks for that: so many of each conversation, and more of one.
  char pages[64]="";if(r->service->chat_page>0){if(r->service->chat_depth>r->service->chat_page)snprintf(pages,sizeof(pages),"&msgs=%d&chat=%d.%u.%d",r->service->chat_page,r->service->chat_channel,r->service->chat_target,r->service->chat_depth);else snprintf(pages,sizeof(pages),"&msgs=%d",r->service->chat_page);}
  // pic=3: banners as the server keeps them (512 x 128 PNGs, or older raw ones). hashes=1: pictures by their hash, and in full only the ones named in need=.
  char snapshot_path[1024];snprintf(snapshot_path,sizeof(snapshot_path),"/v1/snapshot?have=%s&etag=%s%s%s&pic=3&hashes=1&emoji=1&censor=1&party=1&partychat=1&music=1&interaction=1%s%s",r->client_instance,r->full_snapshot?"":r->etag,r->full_snapshot?"&full=1":"",pages,r->need[0]?"&need=":"",r->need);
  size_t market_at=strlen(snapshot_path);
  snprintf(snapshot_path+market_at,sizeof(snapshot_path)-market_at,"&market=%d&marketPage=%d",r->service->market_tab-1,r->service->market_page);
  // slim=1 (backend snapshot_slim.go): the players this one has to do with, those shown besides (users=),
  // and the sections of the pages open (want=). The whole address stays within the 768 characters a
  // secure request carries (social_https.h).
  if(kind==1){static const char* const sections[SOCIAL_WANT_COUNT]={"skins","reserved","reports","submissions"};
   social_service* service=r->service;size_t used=strlen(snapshot_path);used+=(size_t)snprintf(snapshot_path+used,sizeof(snapshot_path)-used,"&slim=1");bool first=true;
   for(int k=0;k<SOCIAL_WANT_COUNT;k++)if(social_service_wanted(service,(social_want)k)){used+=(size_t)snprintf(snapshot_path+used,sizeof(snapshot_path)-used,"%s%s",first?"&want=":",",sections[k]);first=false;}
   service->want_fresh=false;
   size_t limit=760,taken=strlen(r->url)+used+7;
   if(taken+8<limit){char users[512];size_t room=limit-taken;if(room>sizeof(users))room=sizeof(users);social_wanted_list(&service->wanted,users,room,64);if(users[0])snprintf(snapshot_path+used,sizeof(snapshot_path)-used,"&users=%s",users);}}
  if(kind==10){free(r->icon_image);r->icon_image=NULL;r->icon_loaded[0]=0;}
  char icon_path[300];snprintf(icon_path,sizeof(icon_path),"/v1/link-preview?host=%s",r->icon_sent);
  char directory_path[128];if(kind==9){r->directory_region=r->service->directory_region;r->directory_offset=r->service->directory_offset;snprintf(directory_path,sizeof(directory_path),"/v1/user-page?region=%d&offset=%d&limit=30",r->directory_region,r->directory_offset);}
  char spectator_path[64];
  snprintf(spectator_path, sizeof(spectator_path), "/v1/partner-spectator?user=%u", r->spectator_sent);
  bool get = kind==1 || kind==3 || kind==4 || kind==9 || kind==10 || kind==REQUEST_PARTNER_SPECTATOR;
    const char* path=kind==REQUEST_PARTNER_SPECTATOR?spectator_path:kind==10?icon_path:kind==9?directory_path:kind==5?"/v1/client":kind==4?"/v1/register":kind==3?avatar_path:kind==0?"/v1/register":kind==1?snapshot_path:kind==6?"/v1/login/request":kind==7?"/v1/login/confirm":kind==8?"/v1/login/password":r->action==SOCIAL_SET_PASSWORD?"/v1/password":"/v1/command?censor=1";
  char url[2304];snprintf(url,sizeof(url),"%s%s",r->url,path);r->kind=kind;r->saw_response=false;r->deadline=mg_millis()+30000;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(r->secure){r->https=social_https_begin_invited(url,r->service->session.token,get?NULL:body?body:"",kind==0?r->service->invite_code:"");if(!r->https){if(kind==2)pending_drop(r,NULL);if(r->decoration_command)feedback(r,LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),true);if(kind==REQUEST_PARTNER_SPECTATOR)finish_partner_spectator(r, 0, mg_str(""));r->next_poll=mg_millis()+3000;if(kind==0)r->service->invite_required=true;if(kind==3)r->avatar_loaded=r->avatar_sent,r->stream_loaded=r->stream_sent;if(kind==10)snprintf(r->icon_loaded,sizeof(r->icon_loaded),"%s",r->icon_sent);}return;}
#endif
  r->connection=mg_http_connect(&r->mgr,url,event,r);
  if(!r->connection){if(kind==2)pending_drop(r,NULL);if(r->decoration_command)feedback(r,LocalizeText("TEXT_SOCIAL_ACTION_UNAVAILABLE"),true);if(kind==REQUEST_PARTNER_SPECTATOR)finish_partner_spectator(r, 0, mg_str(""));r->next_poll=mg_millis()+3000;if(kind==3)r->avatar_loaded=r->avatar_sent,r->stream_loaded=r->stream_sent;if(kind==10)snprintf(r->icon_loaded,sizeof(r->icon_loaded),"%s",r->icon_sent);return;}
  struct mg_str host=mg_url_host(r->url);
  mg_printf(r->connection,"%s %s HTTP/1.1\r\nHost: %.*s:%u\r\nAuthorization: Bearer %s\r\nX-Vlither-Partner: 2\r\nX-Vlither-Device: %s\r\nX-Vlither-Build: %s\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: %llu\r\n\r\n%s",get?"GET":"POST",path,(int)host.len,host.buf,mg_url_port(r->url),r->service->session.token,social_device_id(),build_check_kind(),(unsigned long long)(body?strlen(body):0),body?body:"");
}
static bool start(social_service* s,const social_session* session) {
  game_result_migrate();
  s->connecting=false;s->global_chat_cooldown_until=0;
  (void)session;s->invite_required=false;memset(s->invite_code,0,sizeof(s->invite_code));remote_state* r=calloc(1,sizeof(*r));if(!r)return false;s->state=r;r->service=s;r->pending_id=0x80000000u;mg_mgr_init(&r->mgr);
  unsigned char nonce[32];mg_random(nonce,sizeof(nonce));for(size_t i=0;i<sizeof(nonce);i++)snprintf(r->client_instance+i*2,3,"%02x",nonce[i]);
  social_identity_server(r->url,sizeof(r->url));
  // Bare origin only. Reject credentials, whitespace, query, fragments and paths.
  r->secure=!strncmp(r->url,"https://",8);
  bool valid=social_endpoint_valid(r->url);
  if(!valid){
    r->identity_failed=true;copy(s->cache.status,sizeof(s->cache.status),"Use an HTTPS origin, or http://127.0.0.1:PORT for local testing");return false;
  }
#if !defined(_WIN32) && !defined(VLITHER_WIN32_API)
  if(r->secure){r->identity_failed=true;copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_REMOTE_HTTPS_CURRENTLY_REQUIRES_THE_WINDOWS_BUILD_BCA4BFA5"));return false;}
#endif
  s->connecting=true;
  s->invite_required=false;copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_CONNECTING_TO_SOCIAL_SERVER_82BA225A"));return true;
}
static void remote_poll(social_service* s) {
  remote_state* r=s->state;if(!r)return;mg_mgr_poll(&r->mgr,0);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(r->https){
    social_https_job* job=r->https;
    if(!InterlockedCompareExchange(&job->done,0,0))return;
    struct mg_connection fake={0};fake.fn_data=r;
    if(job->status){
      struct mg_http_message h={0};char status[4],stamp[32];
      snprintf(status,sizeof(status),"%d",job->status);h.uri=mg_str(status);
      h.body=mg_str_n(job->response?job->response:"",job->length);
      if(r->kind==1&&job->music_time>0){
        snprintf(stamp,sizeof(stamp),"%lld",(long long)job->music_time);
        h.headers[0]=(struct mg_http_header){mg_str("X-Vlither-Music-Time"),mg_str(stamp)};
      }
      event(&fake,MG_EV_HTTP_MSG,&h);
    }
    event(&fake,MG_EV_CLOSE,NULL);
    if(!job->status&&r->kind==1){if(job->error==ERROR_WINHTTP_TIMEOUT)copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_SOCIAL_SLOW_TIMEOUT"));else if(job->error==ERROR_WINHTTP_SECURE_FAILURE)copy(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_SOCIAL_TLS_ERROR"));else snprintf(s->cache.status,sizeof(s->cache.status),LocalizeText("TEXT_SOCIAL_NETWORK_ERROR"),(unsigned long)job->error);}
    r->https=NULL;social_https_release(job);
  }
#endif
  // A deeper page of a chat was asked for: fetched now, not at the next round.
  if(s->chat_dirty&&!r->connection){s->chat_dirty=false;r->next_poll=0;}
  if(s->auth_required&&r->signup_body&&!r->connection){char* body=r->signup_body;r->signup_body=NULL;r->action=r->signup_action;request(r,r->signup_kind,body);mg_free(body);return;}
  if(r->identity_failed||r->connection||mg_millis()<r->next_poll)return;
  if(!s->session.user_id){if(r->signup_body){char* body=r->signup_body;r->signup_body=NULL;r->action=r->signup_action;request(r,r->signup_kind,body);mg_free(body);}else request(r,4,NULL);return;}
  if(!r->client_started){char body[128];snprintf(body,sizeof(body),"{\"instance\":\"%s\",\"closing\":false}",r->client_instance);request(r,5,body);return;}
  if (r->spectator_pending && s->cache.available) {
    r->spectator_sent = r->spectator_wanted;
    request(r, REQUEST_PARTNER_SPECTATOR, NULL);
    return;
  }
  if(s->directory_pending){request(r,9,NULL);return;}
  // Final results survive response loss and process restarts. Retry only these
  // immutable, server-deduplicated reports, scoped to the same endpoint/account.
  if(s->cache.available&&mg_millis()>=r->result_retry&&(!r->count||r->actions[r->head]==SOCIAL_UPDATE_PRESENCE)){
   char* body=NULL;bool found=game_result_next(r->url,s->session.user_id,r->result_failed,r->result_path,sizeof(r->result_path),&body);
   if(!found&&r->result_failed[0]){r->result_failed[0]=0;found=game_result_next(r->url,s->session.user_id,NULL,r->result_path,sizeof(r->result_path),&body);}
   if(found){r->action=SOCIAL_FINISH_GAME;r->result_retry=mg_millis()+1000;request(r,2,body);free(body);return;}r->result_path[0]=0;r->result_retry=mg_millis()+3000;
  }
  // Drain queued background updates before requesting another forced picture snapshot.
  // Retrying unreadable pictures must never starve game presence or delivery/read receipts.
  if(r->refresh&&!r->count){r->refresh=false;request(r,1,NULL);return;}
  // Background traffic must not starve incoming invitations or update warnings.
  unsigned snapshot_interval=s->quiet?(s->interaction_nearby?1500u:5000u):500u;
  if(s->cache.available&&r->command_burst>=3&&mg_millis()-r->last_snapshot>=snapshot_interval){request(r,1,NULL);return;}
  if(r->count&&s->cache.available){char* body=r->queue[r->head];r->action=r->actions[r->head];r->head=(r->head+1)%32;r->count--;request(r,2,body);mg_free(body);}
  else if(r->avatar_wanted&&(r->avatar_wanted!=r->avatar_loaded||r->stream_wanted!=r->stream_loaded)&&s->cache.available){r->avatar_sent=r->avatar_wanted;r->stream_sent=r->stream_wanted;request(r,3,NULL);}
  else if(r->icon_wanted[0]&&strcmp(r->icon_wanted,r->icon_loaded)&&s->cache.available){snprintf(r->icon_sent,sizeof(r->icon_sent),"%s",r->icon_wanted);request(r,10,NULL);}
  else {social_id latest=0;for(size_t i=0;i<s->cache.message_count;i++)if(s->cache.messages[i].id>latest)latest=s->cache.messages[i].id;
   if(s->cache.available&&latest>r->delivery_acked){char body[80];snprintf(body,sizeof(body),"{\"action\":%d,\"item\":%u}",SOCIAL_ACK_DELIVERY,latest);r->action=SOCIAL_ACK_DELIVERY;r->delivery_sent=latest;request(r,2,body);}
   // Idle refresh: twice a second while social is on screen, every five seconds during a quiet game.
   else if(mg_millis()-r->last_snapshot>=snapshot_interval||((s->wanted.fresh||s->want_fresh)&&mg_millis()-r->last_snapshot>=400))request(r,1,NULL);}

}
static bool execute(social_service* s,const social_command* c) {
  remote_state* r=s->state;int privacy_slot=-1;
  if((!s->session.user_id||s->auth_required)&&c->action!=SOCIAL_FINISH_GAME){
    int kind=c->action==SOCIAL_CREATE_ACCOUNT?0:c->action==SOCIAL_REQUEST_LOGIN_CODE?6:c->action==SOCIAL_LOGIN?7:c->action==SOCIAL_LOGIN_PASSWORD?8:-1;
    if(!r||kind<0||r->signup_body||((r->kind==0||r->kind==6||r->kind==7||r->kind==8)&&(r->connection
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
       ||r->https
#endif
    )))return false;
    char* signup=kind==0?mg_mprintf("{\"explicit\":true,\"name\":%m,\"handle\":%m,\"policy\":%m,\"streamer\":%s}",MG_ESC(c->text?c->text:""),MG_ESC(c->code?c->code:""),MG_ESC(s->cache.policy_version),c->value?"true":"false")
      :kind==6?mg_mprintf("{\"email\":%m}",MG_ESC(c->text?c->text:""))
      :kind==8&&social_login_install[0]?mg_mprintf("{\"handle\":%m,\"password\":%m,\"install\":%m}",MG_ESC(c->text?c->text:""),MG_ESC(c->secret?c->secret:""),MG_ESC(social_login_install))
      :kind==8?mg_mprintf("{\"handle\":%m,\"password\":%m}",MG_ESC(c->text?c->text:""),MG_ESC(c->secret?c->secret:""))
      :mg_mprintf("{\"email\":%m,\"code\":%m}",MG_ESC(c->text?c->text:""),MG_ESC(c->code?c->code:""));
    if(signup&&kind==0&&c->secret&&c->secret[0]&&strlen(signup)>1){signup[strlen(signup)-1]=0;char* with_password=mg_mprintf("%s,\"password\":%m}",signup,MG_ESC(c->secret));mg_free(signup);signup=with_password;}
    if(signup&&kind==0&&c->asset&&c->asset[0]&&strlen(signup)>1){signup[strlen(signup)-1]=0;char* with_referral=mg_mprintf("%s,\"referral\":%m}",signup,MG_ESC(c->asset));mg_free(signup);signup=with_referral;}
    if(!signup)return false;r->signup_body=signup;r->signup_kind=kind;r->signup_action=c->action;r->next_poll=0;return true;
  }
  if(r&&clan_setting_action(c->action))for(unsigned i=0;i<r->count;i++){unsigned slot=(r->head+i)%32;if(r->actions[slot]==c->action&&mg_json_get_long(mg_str(r->queue[slot]),"$.team",0)==c->team_id){privacy_slot=(int)slot;break;}}
  if(r&&c->action==SOCIAL_SET_PRIVACY)for(unsigned i=0;i<r->count;i++){unsigned slot=(r->head+i)%32;if(r->actions[slot]==SOCIAL_SET_PRIVACY){privacy_slot=(int)slot;break;}}
  if(r&&c->action==SOCIAL_SET_ACTIVE_TEAM)for(unsigned i=0;i<r->count;i++){unsigned slot=(r->head+i)%32;if(r->actions[slot]==SOCIAL_SET_ACTIVE_TEAM){privacy_slot=(int)slot;break;}}
  // Rapid tag changes retain only the latest unsent choice.
  if(r&&c->action==SOCIAL_WEAR_TAG)for(unsigned i=0;i<r->count;i++){unsigned slot=(r->head+i)%32;if(r->actions[slot]==SOCIAL_WEAR_TAG){privacy_slot=(int)slot;break;}}
  // A presence report still waiting is replaced by the newer one.
  if(r&&c->action==SOCIAL_UPDATE_PRESENCE)for(unsigned i=0;i<r->count;i++){unsigned slot=(r->head+i)%32;if(r->actions[slot]==SOCIAL_UPDATE_PRESENCE){privacy_slot=(int)slot;break;}}
  // So is a party radar position (backend party_cards.go): only the newest matters.
  if(r&&c->action==SOCIAL_PARTY_RADAR)for(unsigned i=0;i<r->count;i++){unsigned slot=(r->head+i)%32;if(r->actions[slot]==SOCIAL_PARTY_RADAR){privacy_slot=(int)slot;break;}}
  if(!r||(r->count==32&&privacy_slot<0&&(c->action!=SOCIAL_FINISH_GAME||!c->presence.game_id[0]))){copy(s->error,sizeof(s->error),LocalizeText("TEXT_SOCIAL_REQUEST_QUEUE_IS_FULL_57647564"));return false;}
  if(c->action==SOCIAL_SET_PRIVACY&&(c->value<0||c->value>134217727)){copy(s->error,sizeof(s->error),LocalizeText("TEXT_INVALID_PRIVACY_VALUE"));return false;}
  int setting_slot=-1;if(clan_setting_action(c->action)){if(c->value<0||c->value>(c->action==SOCIAL_SET_TEAM_COLOR?16777215:c->action==SOCIAL_SET_INVITE_POLICY?1:3))return false;setting_slot=clan_setting_slot(r,c->team_id,c->action);if(setting_slot<0)return false;}
  // One waiting read mark per conversation, not one for all of them.
  if(c->action==SOCIAL_MARK_CHAT_READ){for(unsigned i=0;i<r->count;i++){unsigned slot=(r->head+i)%32;if(r->actions[slot]!=c->action)continue;struct mg_str queued=mg_str(r->queue[slot]);if(mg_json_get_long(queued,"$.channel",-1)==c->channel&&json_id(queued,"$.user")==c->user_id&&json_id(queued,"$.team")==c->team_id)return true;}}
  // A password has an endpoint of its own, never a command number.
  if(c->action==SOCIAL_SET_PASSWORD){char* secret=mg_mprintf("{\"current\":%m,\"password\":%m}",MG_ESC(c->code?c->code:""),MG_ESC(c->secret?c->secret:""));if(!secret)return false;unsigned i=(r->head+r->count++)%32;r->queue[i]=secret;r->actions[i]=c->action;r->next_poll=0;return true;}
  // "reply" only on a reply: a backend from before replies (backend replies.go) refuses fields it does not know.
  char reply[128]="";if(c->reply_id)snprintf(reply,sizeof(reply),",\"reply\":%u",c->reply_id);
  // "effect" only when one was picked, for the same reason (backend chat_effects.go): a name of letters only.
  if((c->action==SOCIAL_SEND_ANNOUNCEMENT||c->action==SOCIAL_UNDO_ANNOUNCEMENT)&&c->confirm_all){size_t n=strlen(reply);snprintf(reply+n,sizeof(reply)-n,",\"confirmAll\":true");}
  if(c->as_staff){size_t n=strlen(reply);snprintf(reply+n,sizeof(reply)-n,",\"asStaff\":true");}
  if(c->effect&&c->effect[0]&&strlen(c->effect)<16){bool letters=true;for(const char* e=c->effect;*e;e++)letters&=*e>='a'&&*e<='z';if(letters){size_t n=strlen(reply);snprintf(reply+n,sizeof(reply)-n,",\"effect\":\"%s\"",c->effect);}}
  char presence_server[sizeof(c->presence.server)];copy(presence_server,sizeof(presence_server),c->presence.server);
  if(c->action==SOCIAL_FINISH_GAME)server_address_trim(presence_server,sizeof(presence_server));
  char* body=mg_mprintf("{\"action\":%d,\"user\":%u,\"team\":%u,\"item\":%u,\"channel\":%d,\"value\":%d,\"duration\":%lld,\"text\":%m,\"code\":%m,\"asset\":%m%s,\"presence\":{\"snakeName\":%m,\"server\":%m,\"session\":%lld,\"kills\":%d,\"score\":%d,\"bestScore\":%d,\"totalKills\":%d,\"bestKills\":%d,\"deaths\":%d,\"longestSession\":%lld,\"snakeId\":%u,\"x\":%f,\"y\":%f,\"radius\":%f,\"botMode\":%s,\"aiControlled\":%s,\"anonymous\":%s,\"serverPlayers\":%d,\"seenSnakes\":%d,\"seenBots\":%d,\"fifthScore\":%d}}",c->action,c->user_id,c->team_id,c->item_id,c->channel,c->value,(long long)c->duration_seconds,MG_ESC(c->text?c->text:""),MG_ESC(c->code?c->code:""),MG_ESC(c->asset?c->asset:""),reply,MG_ESC(c->presence.snake_name),MG_ESC(presence_server),(long long)c->presence.session_started,c->presence.kills,c->presence.score,c->presence.best_score,c->presence.total_kills,c->presence.best_kills,c->presence.deaths,(long long)c->presence.longest_session,c->presence.snake_id,(double)c->presence.x,(double)c->presence.y,(double)c->presence.map_radius,c->presence.bot_mode?"true":"false",c->presence.ai_controlled?"true":"false",c->presence.anonymous?"true":"false",c->presence.server_players,c->presence.seen_snakes,c->presence.seen_bots,c->presence.fifth_score);
  // Only incognito games carry the extra fields, so every other report is unchanged for servers that predate them.
  if(body&&c->action==SOCIAL_FINISH_GAME&&c->presence.game_id[0]){
   body[strlen(body)-2]=0;char* final=mg_mprintf("%s,\"gameId\":%m,\"gameDied\":%s,\"gameSeconds\":%lld}}",body,MG_ESC(c->presence.game_id),c->presence.game_died?"true":"false",(long long)c->presence.game_seconds);mg_free(body);
   bool saved=final&&game_result_save(r->url,c->user_id?c->user_id:s->session.user_id,c->presence.game_id,final);mg_free(final);if(saved){r->result_retry=0;r->next_poll=0;}return saved;
  }

  if(body&&(c->action==SOCIAL_UPDATE_PRESENCE||c->action==SOCIAL_REPORT_KILL)&&c->presence.incognito&&strlen(body)>2){body[strlen(body)-2]=0;char* combined=mg_mprintf("%s,\"incognito\":true,\"realSkin\":%m,\"realDefaultSkin\":%d,\"realAccessory\":%d}}",body,MG_ESC(c->presence.real_skin),c->presence.real_default_skin,c->presence.real_accessory);mg_free(body);body=combined;}
  if(body&&c->action==SOCIAL_UPDATE_PRESENCE&&strlen(body)>2){body[strlen(body)-2]=0;char* combined=seen_proof?mg_mprintf("%s,\"topCount\":%d,\"seenProof\":%s}}",body,c->presence.top_count,seen_proof):mg_mprintf("%s,\"topCount\":%d}}",body,c->presence.top_count);mg_free(body);body=combined;free(seen_proof);seen_proof=NULL;}
  if(body&&c->action==SOCIAL_UPDATE_PRESENCE&&c->presence.stream_check&&strlen(body)>2){body[strlen(body)-2]=0;char* combined=mg_mprintf("%s,\"streamCheck\":{\"focused\":%s,\"idle\":%d,\"injected\":%d}}}",body,c->presence.stream_focused?"true":"false",c->presence.stream_idle,c->presence.stream_injected);mg_free(body);body=combined;}
  if(body&&c->action==SOCIAL_UPDATE_PRESENCE&&c->presence.domination&&strlen(body)>2){body[strlen(body)-2]=0;char* combined=mg_mprintf("%s,\"domination\":true}}",body);mg_free(body);body=combined;}
  if(body&&c->action==SOCIAL_UPDATE_PRESENCE&&c->presence.interaction_client){
    body[strlen(body)-2]=0;
    // The sticker only with a sticker reaction: older backends refuse fields they do not know.
    char* combined=c->presence.interaction_kind==SOCIAL_INTERACTION_STICKER&&c->presence.interaction_sticker
      ?mg_mprintf("%s,\"interactionClient\":true,\"interactionKind\":%d,\"interactionToken\":%lld,\"interactionSticker\":%llu}}",
        body,c->presence.interaction_kind,c->presence.interaction_token,(unsigned long long)c->presence.interaction_sticker)
      :mg_mprintf("%s,\"interactionClient\":true,\"interactionKind\":%d,\"interactionToken\":%lld}}",
        body,c->presence.interaction_kind,c->presence.interaction_token);
    mg_free(body);body=combined;
  }
  if(body&&c->action==SOCIAL_UPDATE_PRESENCE&&c->presence.signal&&strlen(body)>2){body[strlen(body)-2]=0;char* combined=mg_mprintf("%s,\"signal\":%d,\"signalToken\":%lld,\"signalTarget\":%u}}",body,c->presence.signal,c->presence.signal_token,c->presence.signal_target);mg_free(body);body=combined;}
  if(body&&c->action==SOCIAL_SAVE_CLAN_SETTINGS){body[strlen(body)-1]=0;char* combined=mg_mprintf("%s,\"settingsFlags\":%d}",body,c->settings_flags);mg_free(body);body=combined;}
  if(!body){copy(s->error,sizeof(s->error),LocalizeText("TEXT_SOCIAL_REQUEST_ALLOCATION_FAILED_5E6A7929"));return false;}
  if(c->action==SOCIAL_SET_ACTIVE_TEAM){
   const social_profile* p=social_get_profile(&s->cache,s->cache.self_id);
   if(!s->active_clan_pending&&p){r->server_active=p->active_team_id;r->server_active_changed=p->active_changed;r->server_active_known=true;}
   r->active_requested++;r->active_value=c->team_id;s->active_clan_pending=true;
   active_clan_apply(&s->cache,c->team_id,p?p->active_changed:0);
  }
  if(c->action==SOCIAL_SET_PRIVACY){r->privacy_requested++;r->privacy_value=(unsigned)c->value;privacy_apply(&s->cache,r->privacy_value);}
  if(setting_slot>=0){clan_setting* setting=&r->settings[setting_slot];setting->requested++;setting->value=c->value;clan_setting_apply(&s->cache,setting,c->value);}
  if(privacy_slot>=0){mg_free(r->queue[privacy_slot]);r->queue[privacy_slot]=body;}
  else {
    // User actions precede background presence/read receipts; preserve user-action order.
    unsigned at=r->count;
    if(c->action!=SOCIAL_UPDATE_PRESENCE&&c->action!=SOCIAL_ACK_DELIVERY&&c->action!=SOCIAL_MARK_CHAT_READ){
      for(unsigned n=0;n<r->count;n++){int a=r->actions[(r->head+n)%32];if(a==SOCIAL_UPDATE_PRESENCE||a==SOCIAL_ACK_DELIVERY||a==SOCIAL_MARK_CHAT_READ){at=n;break;}}
    }
    for(unsigned n=r->count;n>at;n--){unsigned to=(r->head+n)%32,from=(r->head+n-1)%32;r->queue[to]=r->queue[from];r->actions[to]=r->actions[from];}
    unsigned i=(r->head+at)%32;r->count++;r->queue[i]=body;r->actions[i]=c->action;
    pending_add(r,c,body);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    // A read-only refresh may be slow; never make a click wait for it. Mutating requests are never cancelled/replayed.
    if(at==0&&c->action!=SOCIAL_UPDATE_PRESENCE&&c->action!=SOCIAL_ACK_DELIVERY&&c->action!=SOCIAL_MARK_CHAT_READ&&r->https&&(r->kind==1||r->kind==3)){InterlockedExchange(&r->https->cancelled,1);social_https_release(r->https);r->https=NULL;r->refresh=true;}
#endif
  }
  r->next_poll=0;return true;
}
static void goodbye_event(struct mg_connection* c,int ev,void* data){(void)data;if(ev==MG_EV_HTTP_MSG)c->is_closing=1;else if(ev==MG_EV_CLOSE)*(bool*)c->fn_data=true;}
static void goodbye(remote_state* r){
 if(!r->client_started||!r->service->session.user_id||r->identity_failed)return;
 char url[256],body[128];snprintf(url,sizeof(url),"%s/v1/client",r->url);snprintf(body,sizeof(body),"{\"instance\":\"%s\",\"closing\":true}",r->client_instance);uint64_t deadline=mg_millis()+1000;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 if(r->secure){social_https_job* job=social_https_begin_invited(url,r->service->session.token,body,"");if(job){while(!InterlockedCompareExchange(&job->done,0,0)&&mg_millis()<deadline)Sleep(10);social_https_release(job);}return;}
#endif
 struct mg_mgr mgr;mg_mgr_init(&mgr);bool done=false;struct mg_connection* c=mg_http_connect(&mgr,url,goodbye_event,&done);
 if(c){struct mg_str host=mg_url_host(url);mg_printf(c,"POST /v1/client HTTP/1.1\r\nHost: %.*s:%u\r\nAuthorization: Bearer %s\r\nX-Vlither-Build: %s\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: %llu\r\n\r\n%s",(int)host.len,host.buf,mg_url_port(url),r->service->session.token,build_check_kind(),(unsigned long long)strlen(body),body);while(!done&&mg_millis()<deadline)mg_mgr_poll(&mgr,10);}
 mg_mgr_free(&mgr);
}
static void stop(social_service* s){remote_state* r=s->state;if(!r)return;
  music_rooms_snapshot("",0);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(r->https){InterlockedExchange(&r->https->cancelled,1);social_https_release(r->https);}
#endif
  mg_mgr_free(&r->mgr);goodbye(r);for(unsigned i=0;i<r->count;i++)mg_free(r->queue[(r->head+i)%32]);mg_free(r->signup_body);free(r->avatar_original);free(r->icon_image);free(r->spectator_view);free(r);s->state=NULL;s->active_clan_pending=false;memset(s->invite_code,0,sizeof(s->invite_code));s->invite_required=false;}
void social_remote_watch_partner(social_service* s, social_id user) {
  if (s->provider != &social_remote_provider || !s->state) return;
  remote_state* r = s->state;
  free(r->spectator_view);
  r->spectator_view = NULL;
  r->spectator_wanted = user;
  r->spectator_pending = user != 0;
  r->spectator_failed = false;
  if (user) r->next_poll = 0;
}

const social_snapshot* social_remote_partner_view(social_service* s, social_id user, bool* failed) {
  remote_state* r = s->provider == &social_remote_provider ? s->state : NULL;
  *failed = !r || user != r->spectator_wanted || r->spectator_failed;
  return *failed ? NULL : r->spectator_view;
}

const char* social_remote_avatar(social_service* s,social_id user){
  if(!s->state)return NULL;remote_state* r=s->state;
  r->avatar_wanted=user;r->stream_wanted=false;if(!user)return NULL;
  return r->avatar_loaded==user&&!r->stream_loaded?r->avatar_original:NULL;
}
const char* social_remote_stream_picture(social_service* s,social_id stream){
  if(!s->state)return NULL;remote_state* r=s->state;
  r->avatar_wanted=stream;r->stream_wanted=true;if(!stream)return NULL;
  return r->avatar_loaded==stream&&r->stream_loaded?r->avatar_original:NULL;
}
// The icon of a linked site, by its host (letters, digits, dots and dashes only): NULL while it is fetched, "" when the
// site has none (or it could not be fetched), else a 64 x 64 PNG in base64. One host at a time, the last one asked for.
const char* social_remote_link_icon(social_service* s,const char* host){
  if(!s->state||!host)return NULL;remote_state* r=s->state;
  for(const char* c=host;*c;c++)if(!isalnum((unsigned char)*c)&&*c!='.'&&*c!='-')return "";
  if(!host[0]||strlen(host)>=sizeof(r->icon_wanted))return "";
  snprintf(r->icon_wanted,sizeof(r->icon_wanted),"%s",host);
  if(strcmp(r->icon_loaded,host))return NULL;
  return r->icon_image?r->icon_image:"";
}
const social_provider social_remote_provider={start,remote_poll,execute,stop};
void social_set_seen_proof(const char* json){free(seen_proof);seen_proof=json&&json[0]?strdup(json):NULL;}
bool social_remote_address(social_service* s,const char* path,char* out,size_t size){
  if(s->provider!=&social_remote_provider||!s->state)return false;remote_state* r=s->state;
  if(!r->secure||!s->session.token[0])return false;
  return snprintf(out,size,"%s%s",r->url,path)<(int)size;
}
