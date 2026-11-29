#include <stdlib.h>
#include "../localization.h"
#include "social_service.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
uint64_t mg_millis(void); // mongoose.c; its header would bring in the system poll() macro
const social_snapshot* social_service_get(const social_service* s) { return &s->cache; }
bool social_blocked_by(const social_snapshot* d,social_id owner,social_id target){for(size_t i=0;i<d->block_count;i++)if(d->blocks[i].owner==owner&&d->blocks[i].target==target)return true;return false;}
const social_mute* social_chat_mute(const social_snapshot* d,social_id user,social_channel ch){if(ch==SOCIAL_TICKET)return NULL;if(ch==SOCIAL_STAFF)ch=SOCIAL_DM;if(ch==SOCIAL_REGIONAL)ch=SOCIAL_GLOBAL;if(ch==SOCIAL_PARTY)ch=SOCIAL_TEAM;for(size_t i=0;i<d->mute_count;i++){const social_mute* m=&d->mutes[i];if(m->user==user&&(m->scope&(1<<ch))&&(m->until==(time_t)-1||m->until>time(NULL)))return m;}return NULL;}
bool social_same_clan(const social_snapshot* d,social_id a,social_id b){for(size_t i=0;i<d->membership_count;i++){const social_membership* m=&d->memberships[i];if(m->user_id==a&&!social_is_suspended(m)){const social_membership* other=social_get_membership(d,m->team_id,b);if(other&&!social_is_suspended(other))return true;}}return false;}
bool social_field_visible(const social_profile* p,social_id viewer,social_private_field field) {
  return p && (p->id==viewer || !(p->hidden_fields & field));
}
// A player looked up who is not in the snapshot: kept in the table, the longest unseen making room.
static size_t wanted_note(social_wanted* w,social_id id){
  uint64_t now=mg_millis();
  for(size_t i=0;i<w->count;i++)if(w->ids[i]==id){w->looked[i]=now;return i;}
  size_t slot=w->count;
  if(slot==SOCIAL_WANTED){slot=0;for(size_t i=1;i<w->count;i++)if(w->looked[i]<w->looked[slot])slot=i;}else w->count++;
  w->ids[slot]=id;w->looked[slot]=now;w->asked[slot]=0;w->have[slot]=false;w->fresh=true;
  return slot;
}
const social_profile* social_get_profile(const social_snapshot* s, social_id id) {
  for (size_t i = 0; i < s->user_count; i++) if (s->users[i].id == id) return &s->users[i];
  for(size_t i=0;s->directory_users&&i<s->directory_user_count;i++)if(s->directory_users[i].id==id)return &s->directory_users[i];
  // Ids below 100000 are no players' (99999 is the staff's own).
  if(!s->wanted||id<100000)return NULL;
  size_t slot=wanted_note(s->wanted,id);
  return s->wanted->have[slot]&&s->wanted->profiles?&s->wanted->profiles[slot]:NULL;
}
const social_team* social_get_team(const social_snapshot* s, social_id id) {
  for (size_t i = 0; i < s->team_count; i++) if (s->teams[i].id == id) return &s->teams[i];
  return NULL;
}
const social_snake_tag* social_get_tag(const social_snapshot* s, social_id id) {
  for (size_t i = 0; id && i < s->tag_count; i++) if (s->tags[i].id == id) return &s->tags[i];
  return NULL;
}
const social_membership* social_get_membership(const social_snapshot* s, social_id team, social_id user) {
  for (size_t i = 0; i < s->membership_count; i++) if (s->memberships[i].team_id == team && s->memberships[i].user_id == user) return &s->memberships[i];
  return NULL;
}
bool social_is_suspended(const social_membership* m) { return m && (m->suspended_until == (time_t)-1 || m->suspended_until > time(NULL)); }
bool social_are_friends(const social_snapshot* s, social_id a, social_id b) {
  for (size_t i = 0; i < s->friend_count; i++) if ((s->friends[i].first == a && s->friends[i].second == b) || (s->friends[i].first == b && s->friends[i].second == a)) return true;
  return false;
}
bool social_can_manage(const social_snapshot* s, social_id team, social_id actor, social_id target, social_action action) {
  const social_membership *a = social_get_membership(s, team, actor), *b = social_get_membership(s, team, target);
  if (!a || social_is_suspended(a) || a->role == SOCIAL_MEMBER) return false;
  if (action == SOCIAL_ACCEPT_REQUEST || action == SOCIAL_REJECT_REQUEST) return true;
  if (!b || b->role == SOCIAL_CREATOR || actor == target) return false;
  if (action == SOCIAL_PROMOTE_ADMIN || action == SOCIAL_DEMOTE_ADMIN) return a->role == SOCIAL_CREATOR;
  return a->role == SOCIAL_CREATOR || b->role == SOCIAL_MEMBER;
}
bool social_can_invite(const social_snapshot* s, social_id team, social_id actor) {
  const social_membership* m = social_get_membership(s, team, actor); const social_team* t = social_get_team(s, team);
  return m && t && !social_is_suspended(m) && (m->role != SOCIAL_MEMBER || t->members_can_invite);
}
void social_service_reset_directory(social_service* s,int region){s->directory_region=region;s->directory_count=s->directory_total=0;s->directory_offset=0;s->directory_ready=false;s->directory_pending=false;memset(s->directory_hash_ids,0,sizeof(s->directory_hash_ids));s->cache.directory_users=s->directory_profiles;s->cache.directory_user_count=0;}
void social_service_restart(social_service* s) {
  s->endpoint_developer=false;
  if (s->provider) s->provider->stop(s);
  free(s->directory_profiles);s->directory_profiles=NULL;s->directory_capacity=0;social_service_reset_directory(s,0);
  memset(&s->cache, 0, sizeof(s->cache)); s->error[0] = 0; social_wanted_clear(&s->wanted);
  s->connecting=false;s->global_chat_cooldown_until=0;
  s->search_count=s->search_total=0;s->search_query[0]=0;s->search_pending=false;
  s->provider = &social_remote_provider;
  s->debug_slot=social_identity_debug_slot();
  if (!social_identity_debug_read(s->debug_slot,&s->session)) { snprintf(s->cache.status,sizeof(s->cache.status),"%s",LocalizeText("TEXT_SOCIAL_IDENTITY_UNAVAILABLE_ABE793E1")); return; }
  s->provider->start(s, &s->session);
}
void social_service_init(social_service* s) { memset(s, 0, sizeof(*s)); social_service_restart(s); }
bool social_service_can_set_endpoint(const social_service* s) {
 const social_profile* me=s->cache.available?social_get_profile(&s->cache,s->cache.self_id):NULL;
 return me?me->community_role>=3:s->endpoint_developer;
}
bool social_service_set_endpoint(social_service* s,const char* origin) {
 if(!social_service_can_set_endpoint(s)){snprintf(s->error,sizeof(s->error),"%s",LocalizeText("TEXT_SOCIAL_ENDPOINT_DEVELOPER_ONLY"));return false;}
 if(!social_endpoint_valid(origin)){snprintf(s->error,sizeof(s->error),"%s",LocalizeText("TEXT_SOCIAL_ENDPOINT_INVALID"));return false;}
 if(!social_identity_set_server(origin)){snprintf(s->error,sizeof(s->error),"%s",LocalizeText("TEXT_SOCIAL_ENDPOINT_SAVE_FAILED"));return false;}
 social_service_restart(s);s->endpoint_developer=true;return true;
}
void social_service_poll(social_service* s) {
 if (s->provider) s->provider->poll(s);
 if(s->cache.available){const social_profile* me=social_get_profile(&s->cache,s->cache.self_id);if(me)s->endpoint_developer=me->community_role>=3;}
}
void social_service_want(social_service* s,social_want section){if(section<0||section>=SOCIAL_WANT_COUNT)return;uint64_t now=mg_millis();if(s->want_until[section]<now)s->want_fresh=true;s->want_until[section]=now+3000;}
bool social_service_wanted(const social_service* s,social_want section){return section>=0&&section<SOCIAL_WANT_COUNT&&s->want_until[section]>=mg_millis();}
// Asked for while shown: those never asked for at once, the others every 15 seconds; none that went unseen for 10.
void social_wanted_list(social_wanted* w,char* out,size_t size,int max){
  uint64_t now=mg_millis();size_t used=0;int listed=0;if(size)out[0]=0;
  for(size_t i=0;i<w->count&&listed<max;i++){
    if(now-w->looked[i]>10000||(w->asked[i]&&now-w->asked[i]<15000))continue;
    int n=snprintf(out+used,size-used,"%s%u",listed?",":"",w->ids[i]);if(n<0||(size_t)n>=size-used)break;
    used+=(size_t)n;listed++;w->asked[i]=now;
  }
  w->fresh=false;
}
void social_wanted_clear(social_wanted* w){social_profile* keep=w->profiles;memset(w,0,sizeof(*w));w->profiles=keep;}
void social_service_destroy(social_service* s) { if (s->provider) s->provider->stop(s); s->provider = NULL;free(s->wanted.profiles);social_wanted_clear(&s->wanted);s->wanted.profiles=NULL;free(s->directory_profiles);s->directory_profiles=NULL;s->directory_capacity=0;social_service_reset_directory(s,0); }
bool social_service_execute(social_service* s, const social_command* c) {
  s->error[0] = 0; if (!s->cache.available&&!(s->auth_required&&(c->action==SOCIAL_REQUEST_LOGIN_CODE||c->action==SOCIAL_LOGIN||c->action==SOCIAL_LOGIN_PASSWORD))) { snprintf(s->error,sizeof(s->error),"%s",LocalizeText("TEXT_SOCIAL_SERVICE_IS_OFFLINE_EF882A10")); return false; }
  return s->provider->execute(s, c);
}
