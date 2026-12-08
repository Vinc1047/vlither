/*
 * File:   app/src/ui/music_rooms_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - included by social_ui.c; reads the music=1 snapshot part, commands go out one at a time (command_job)
 *  - invitations (backend music_invites.go): the in-game line takes no input until clicked once, keep it that way
 *  - a collection selects only as many songs as the queue has room for (queueSpace, -1 from older servers)
 *  - the in-game player sticks next to the top ten until dragged (mini_moved, per session; imgui ini is off)
 *  - nothing may scan the room snapshot every frame (music_pump reads it once per new snapshot, music_mini every 100 ms)
 */
size_t social_parse_censor(struct mg_str item,const char* text,social_censor* out,size_t capacity);
void social_json_localized(struct mg_str json,const char* field,char* out,size_t capacity);

// Music Rooms uses the Social snapshot and the same chat components as other rooms.
enum {
  MUSIC_CREATE=218, MUSIC_CLOSE, MUSIC_JOIN, MUSIC_CONTROL, MUSIC_QUEUE,
  MUSIC_REQUEST, MUSIC_SETTINGS, MUSIC_MODERATE, MUSIC_STAFF_CLOSE, MUSIC_CHAT=SOCIAL_MUSIC_CHAT
};
enum { MUSIC_REPORT_LISTED_ROOM=11 };
static struct {
  unsigned owner, room, host, track, notice, request, tab, detail_track, chat_edit, chat_reply, chat_jump;
  char chat_effect[16];
  bool seek_active, directory_public_room, directory_public_queue;
  bool queue_open, requests_open;
  double mini_activity, volume_until;
  bool focus_chat;
  bool chat_notification,chat_primed;
  unsigned chat_last_message;
  int chat_unread,chat_frame;
  social_id last_pending;
  bool mini_in_game, mini_faded, mini_moved;
  ImGuiID mini_move_id;
  ImVec2 mini_min, mini_max;
  int seek_ms;
  bool available, enabled, public_room, public_queue, playing, playlist, muted;
  int volume, queue_space;
  int64_t position, at, duration, clock;
  uint64_t round_trip, next_list, next_state, playlist_deadline;
  unsigned detail_action, detail_value, detail_item;
  char url[540], title[820], link[540], name[160], message[SOCIAL_TEXT], reason[805];
  char *snapshot, *list;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job *directory_job, *command_job;
#endif
} music_ui = {.volume=75, .queue_space=-1, .round_trip=UINT64_MAX};
// Shown once the command in flight went through (music invitations), and whom it invited.
static const char* music_command_toast;
static unsigned music_invited_user;
static void music_invite_sent(unsigned user);
static void music_invite_button(void);

enum { MUSIC_SOURCE_CUSTOM, MUSIC_SOURCE_TOP, MUSIC_SOURCE_CHOICES, MUSIC_SOURCE_DISCOVER, MUSIC_SOURCE_COUNT };
enum { MUSIC_PICK_LIMIT=100 };
static const char music_add_discovery[]="social.music_rooms.add_music";
static const char music_selection_discovery[]="social.music_rooms.selected_songs";
static const char music_choices_discovery[]="social.music_rooms.developers_choice";
static const char music_discover_discovery[]="social.music_rooms.discover";
static const char music_room_menu_discovery[]="social.music_rooms.room_menu";

typedef struct {
  char url[540],title[820],author[500],thumbnail[512];
  int64_t duration;
} music_pick_track;
static struct {
  unsigned room, source, response_source;
  int count[MUSIC_SOURCE_COUNT], next, selected_count;
  bool loaded[MUSIC_SOURCE_COUNT], started[MUSIC_SOURCE_COUNT], more, importing, imported;
  bool select_collection, requesting;
  music_pick_track tracks[MUSIC_SOURCE_COUNT][255];
  music_pick_track selected[MUSIC_PICK_LIMIT];
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  social_https_job* job;
#endif
} music_picker;

static void music_picker_reset(void);
static int music_pick_index(const char* url);

// The snapshot the chat and notice were last read from: they are read again only when a new one comes.
// (counted, not compared by address: a new snapshot can be given the old one's memory)
static unsigned music_revision,music_scanned=~0u;
static void music_reset_chat_notifications(void) {
  music_scanned=~0u;
  music_ui.chat_last_message=0;
  music_ui.chat_unread=0;
  music_ui.chat_frame=-10;
  music_ui.chat_notification=music_ui.chat_primed=false;
}

static unsigned music_id(struct mg_str json,const char* key) { return (unsigned)mg_json_get_long(json,key,0); }
static bool music_flag(struct mg_str json,const char* key) {
  bool value=false;
  mg_json_get_bool(json,key,&value);
  return value;
}
static void music_text(struct mg_str json,const char* key,char* out,size_t size) {
  char* text=mg_json_get_str(json,key);
  snprintf(out,size,"%s",text?text:"");
  mg_free(text);
}
static struct mg_str music_item(struct mg_str json,const char* array,int index) {
  char path[100];
  snprintf(path,sizeof(path),"%s[%d]",array,index);
  return mg_json_get_tok(json,path);
}
bool music_rooms_active(void) { return music_ui.room!=0; }
void music_rooms_clock(int64_t server_ms,uint64_t elapsed_ms) {
  if(server_ms<=0 || elapsed_ms>10000) return;
  if(elapsed_ms<=music_ui.round_trip || elapsed_ms-music_ui.round_trip<=100) {
    if(elapsed_ms<music_ui.round_trip) music_ui.round_trip=elapsed_ms;
    music_ui.clock=server_ms+(int64_t)elapsed_ms/2-(int64_t)mg_millis();
  }
}
void music_rooms_snapshot(const char* body,size_t length) {
  struct mg_str music=mg_json_get_tok(mg_str_n(body,length),"$.music");
  if(!music.len || music.buf[0]!='{') {
    music_picker_reset();
    music_reset_chat_notifications();
    music_ui.room=music_ui.track=0;
    music_ui.available=false;
    music_ui.clock=0;
    music_ui.round_trip=UINT64_MAX;
    free(music_ui.snapshot);
    music_ui.snapshot=NULL;
    return;
  }
  char* decoded=malloc(music.len+1);
  if(!decoded) return;
  memcpy(decoded,music.buf,music.len);
  decoded[music.len]=0;
  free(music_ui.snapshot);
  music_ui.snapshot=decoded;
  music_revision++;
  music_ui.available=true;
  music_ui.enabled=music_flag(music,"$.enabled");
  unsigned room=music_id(music,"$.room.id");
  if(room!=music_ui.room) {
    music_picker_reset();
    music_reset_chat_notifications();
    music_ui.tab=music_ui.detail_track=music_ui.chat_edit=music_ui.chat_reply=music_ui.chat_jump=0;
    music_ui.chat_effect[0]=0;
    music_ui.focus_chat=false;
    music_ui.volume_until=0;
    music_ui.seek_active=false;
    music_ui.queue_open=true;
    music_ui.requests_open=false;
    music_ui.mini_in_game=false;
    music_ui.next_list=0;
    music_ui.playlist=false;
    music_ui.message[0]=music_ui.link[0]=0;
  }
  music_ui.room=room;
  music_ui.host=music_id(music,"$.room.host");
  music_ui.public_room=music_flag(music,"$.room.publicRoom");
  music_ui.public_queue=music_flag(music,"$.room.publicQueue");
  music_ui.queue_space=(int)mg_json_get_long(music,"$.queueSpace",-1);
  unsigned track=music_id(music,"$.playback.track.id");
  if(track!=music_ui.track) music_ui.seek_active=false;
  music_ui.track=track;
  music_ui.position=mg_json_get_long(music,"$.playback.positionMs",0);
  double timestamp=0;
  mg_json_get_num(music,"$.playback.at",&timestamp);
  music_ui.at=(int64_t)timestamp;
  music_ui.playing=music_flag(music,"$.playback.playing");
  music_ui.duration=mg_json_get_long(music,"$.playback.track.duration",0);
  music_text(music,"$.playback.track.title",music_ui.title,sizeof(music_ui.title));
  music_text(music,"$.playback.track.url",music_ui.url,sizeof(music_ui.url));
  ui_social_comment_extras(music.buf,music.len);
}

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* music_http(const char* path,const char* body) {
  const char* token=ui_social_token();
  if(!token || !*token) return NULL;
  char origin[256],url[360];
  social_identity_server(origin,sizeof(origin));
  snprintf(url,sizeof(url),"%s%s",origin,path);
  return social_https_begin(url,token,body);
}
static bool music_done(social_https_job* job) {
  return job && InterlockedCompareExchange(&job->done,0,0);
}
static void music_forget(social_https_job** job) {
  if(!*job) return;
  InterlockedExchange(&(*job)->cancelled,1);
  social_https_release(*job);
  *job=NULL;
}
#endif

static void music_picker_reset(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  music_forget(&music_picker.job);
#endif
  music_picker.room=music_picker.source=0;
  music_picker.next=music_picker.selected_count=0;
  music_picker.more=music_picker.importing=music_picker.imported=false;
  music_picker.select_collection=music_picker.requesting=false;
  memset(music_picker.count,0,sizeof(music_picker.count));
  memset(music_picker.loaded,0,sizeof(music_picker.loaded));
  memset(music_picker.started,0,sizeof(music_picker.started));
  music_ui.playlist=false;
}

static bool music_picker_loading(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  return music_ui.playlist || music_picker.job!=NULL;
#else
  return music_ui.playlist;
#endif
}

static void music_picker_fetch(unsigned source,const char* text) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(music_picker.job || music_picker.room!=music_ui.room) return;
  char path[120]="/v1/music-tracks";
  char* body=NULL;
  if(source==MUSIC_SOURCE_CUSTOM) {
    body=mg_mprintf("{\"text\":%m}",MG_ESC(text));
    if(!body) return;
  } else if(source==MUSIC_SOURCE_TOP) {
    snprintf(path,sizeof(path),"/v1/music-tracks?source=top&offset=%d",music_picker.next);
  } else if(source==MUSIC_SOURCE_CHOICES) snprintf(path,sizeof(path),"/v1/music-tracks?source=choices");
  else snprintf(path,sizeof(path),"/v1/music-tracks?source=discover");
  music_picker.response_source=source;
  music_picker.started[source]=true;
  music_picker.job=music_http(path,body);
  mg_free(body);
#else
  (void)source;(void)text;
#endif
}

static void music_picker_pump(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!music_done(music_picker.job)) return;
  social_https_job* job=music_picker.job;
  struct mg_str json=mg_str_n(job->response?job->response:"",job->length);
  if(job->status==200) {
    unsigned source=music_picker.response_source;
    bool selection_full=false,queue_full=false;
    // A collection fills only the places left in the queue, the rest would be refused anyway.
    const int pick_max=music_ui.queue_space>=0&&music_ui.queue_space<MUSIC_PICK_LIMIT?music_ui.queue_space:MUSIC_PICK_LIMIT;
    music_picker.loaded[source]=true;
    if(source!=MUSIC_SOURCE_TOP) music_picker.count[source]=0;
    else {
      music_picker.next=(int)music_id(json,"$.next");
      music_picker.more=music_flag(json,"$.more");
    }
    for(int i=0;music_picker.count[source]<255;i++) {
      struct mg_str track=music_item(json,source==MUSIC_SOURCE_TOP?"$.entries":"$.tracks",i);
      if(!track.len) break;
      if(source==MUSIC_SOURCE_TOP) track=mg_json_get_tok(track,"$.track");
      music_pick_track* row=&music_picker.tracks[source][music_picker.count[source]];
      *row=(music_pick_track){0};
      music_text(track,"$.url",row->url,sizeof(row->url));
      music_text(track,"$.title",row->title,sizeof(row->title));
      music_text(track,"$.author",row->author,sizeof(row->author));
      music_text(track,"$.thumbnail",row->thumbnail,sizeof(row->thumbnail));
      row->duration=mg_json_get_long(track,"$.previewDuration",0);
      if(!row->url[0]) continue;
      music_picker.count[source]++;
      if(source==MUSIC_SOURCE_CUSTOM && music_picker.select_collection && music_pick_index(row->url)<0) {
        if(music_picker.selected_count<pick_max)
          music_picker.selected[music_picker.selected_count++]=*row;
        else if(pick_max<MUSIC_PICK_LIMIT) queue_full=true;
        else selection_full=true;
      }
    }
    if(queue_full) {
      char text[200];
      snprintf(text,sizeof(text),LocalizeText("TEXT_MUSIC_SELECTION_QUEUE_ROOM"),pick_max);
      show_toast(text,true);
    } else if(selection_full) show_toast(LocalizeText("TEXT_MUSIC_SELECTION_LIMIT"),true);
  } else {
    char error[400];
    social_json_localized(json,"error",error,sizeof(error));
    show_toast(error[0]?error:LocalizeText("TEXT_MUSIC_REQUEST_ERROR"),true);
  }
  music_picker.select_collection=false;
  music_forget(&music_picker.job);
#endif
}

static bool music_busy(void) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  return music_ui.command_job!=NULL;
#else
  return false;
#endif
}
static bool music_command_full(int action,unsigned value,unsigned item,unsigned player,int duration,const char* text,unsigned reply,const char* effect) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(music_busy()) return false;
  char* body=mg_mprintf("{\"action\":%d,\"team\":%u,\"value\":%u,\"item\":%u,\"user\":%u,\"duration\":%d,\"text\":%m,\"reply\":%u,\"effect\":%m}",
      action,music_ui.room,value,item,player,duration,MG_ESC(text?text:""),reply,MG_ESC(effect?effect:""));
  if(!body) return false;
  music_ui.command_job=music_http("/v1/command?emoji=1",body);
  mg_free(body);
  return music_busy();
#else
  (void)action;(void)value;(void)item;(void)player;(void)duration;(void)text;(void)reply;(void)effect;
  return false;
#endif
}

static bool music_command(int action,unsigned value,unsigned item,unsigned player,int duration,const char* text) {
  return music_command_full(action,value,item,player,duration,text,0,NULL);
}

static struct { unsigned room, track, action; int duration; } music_next_action;

void music_rooms_player_message(const char* body) {
  if(!music_ui.room) return;
  struct mg_str json=mg_str(body);
  char type[24];
  music_text(json,"$.type",type,sizeof(type));
  if(!strcmp(type,"expanded") && music_ui.playlist && music_id(json,"$.request")==music_ui.request) {
    struct mg_str links=mg_json_get_tok(json,"$.links");
    music_ui.playlist=false;
    if(links.len<=2 || links.len>65536) {
      show_toast(LocalizeText("TEXT_MUSIC_PLAYLIST_ERROR"),true);
      return;
    }
    char* text=mg_mprintf("%.*s",(int)links.len,links.buf);
    if(text) {
      music_picker.select_collection=music_flag(json,"$.collection");
      music_picker_fetch(MUSIC_SOURCE_CUSTOM,text);
    }
    mg_free(text);
    return;
  }
  unsigned track=music_id(json,"$.track");
  if(!track || track!=music_ui.track) return;
  const bool host=music_ui.host==ui_social_self_id();
  unsigned operation=0;
  int duration=0;
  if(!strcmp(type,"error")) {
    show_toast(LocalizeText("TEXT_MUSIC_TRACK_ERROR"),true);
    if(host) operation=6;
  } else if(!strcmp(type,"ended") && (host || music_ui.public_room)) operation=5;
  else if(!strcmp(type,"duration") && host && music_ui.duration==0) {
    operation=7;
    duration=(int)music_id(json,"$.duration");
  }
  if(operation && !music_command(MUSIC_CONTROL,operation,track,0,duration,NULL)) {
    music_next_action.room=music_ui.room;
    music_next_action.track=track;
    music_next_action.action=operation;
    music_next_action.duration=duration;
  }
}

static void music_chat_notifications(const social_snapshot* d,struct mg_str snapshot) {
  unsigned latest=music_ui.chat_last_message;
  int unread=0;
  const bool enabled=notification_enabled(d,0);
  for(int i=0;i<50;i++) {
    struct mg_str message=music_item(snapshot,"$.chat",i);
    if(!message.len) break;
    const unsigned id=music_id(message,"$.id");
    if(id>latest) latest=id;
    if(!music_ui.chat_primed || id<=music_ui.chat_last_message || !enabled || music_flag(message,"$.system")) continue;
    const unsigned author=music_id(message,"$.author");
    if(author && author!=d->self_id && !own_block(d,author) && !other_block(d,author)) unread++;
  }
  music_ui.chat_last_message=latest;
  music_ui.chat_primed=true;
  if(unread) {
    music_ui.chat_notification=true;
    if(music_ui.chat_frame<igGetFrameCount()-1)
      music_ui.chat_unread=music_ui.chat_unread+unread>99?99:music_ui.chat_unread+unread;
  }
  if(!enabled) music_ui.chat_unread=0;
}

static void music_pump(const social_snapshot* d) {
  music_picker_pump();
  if(music_ui.owner!=d->self_id && d->available) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    music_forget(&music_ui.directory_job);
    music_forget(&music_ui.command_job);
#endif
    free(music_ui.list);
    music_ui.list=NULL;
    music_ui.owner=d->self_id;
    music_ui.notice=0;
    music_ui.next_list=0;
    music_reset_chat_notifications();
  }
  if(!ui_social_token()[0]) {
    music_ui.room=music_ui.track=0;
    music_ui.available=false;
    music_reset_chat_notifications();
  }
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(music_done(music_ui.directory_job)) {
    social_https_job* job=music_ui.directory_job;
    if(job->status==200 && job->response) {
      free(music_ui.list);
      music_ui.list=job->response;
      job->response=NULL;
    }
    music_forget(&music_ui.directory_job);
  }
  if(music_done(music_ui.command_job)) {
    social_https_job* job=music_ui.command_job;
    if(job->status==200) {
      music_ui.next_list=0;
      service.want_fresh=true;
      if(music_command_toast) show_toast(LocalizeText(music_command_toast),false);
      if(music_invited_user) music_invite_sent(music_invited_user);
    } else {
      char message[500];
      struct mg_str json=mg_str_n(job->response?job->response:"",job->length);
      social_json_localized(json,"error",message,sizeof(message));
      show_toast(message[0]?message:LocalizeText("TEXT_MUSIC_REQUEST_ERROR"),true);
    }
    if(music_picker.importing) {
      music_picker.imported=job->status==200;
      if(music_picker.imported && music_picker.requesting)
        show_toast(LocalizeText("TEXT_MUSIC_REQUEST_SENT"),false);
      music_picker.importing=false;
      music_picker.requesting=false;
    }
    music_command_toast=NULL;
    music_invited_user=0;
    music_forget(&music_ui.command_job);
  }
#endif
  if(music_next_action.action && !music_busy()) {
    if(music_next_action.room==music_ui.room && music_next_action.track==music_ui.track)
      music_command(MUSIC_CONTROL,music_next_action.action,music_next_action.track,0,music_next_action.duration,NULL);
    music_next_action.action=0;
  }
  if(music_ui.playlist && mg_millis()>music_ui.playlist_deadline) {
    music_ui.playlist=false;
    show_toast(LocalizeText("TEXT_MUSIC_PLAYLIST_ERROR"),true);
  }
  // Each read walks the whole room snapshot (fifty times for the chat), so only a new snapshot is read:
  // doing it every frame was what still cost the game its frame rate in a music room.
  if(!notification_enabled(d,0)) music_ui.chat_unread=0;
  if(music_revision==music_scanned && music_ui.chat_primed==(music_ui.room && d->available)) return;
  music_scanned=music_revision;
  struct mg_str snapshot=mg_str(music_ui.snapshot?music_ui.snapshot:"");
  if(music_ui.room && d->available) music_chat_notifications(d,snapshot);
  unsigned notice=music_id(snapshot,"$.notice.id");
  if(notice && notice!=music_ui.notice) {
    char message[805];
    social_json_localized(mg_json_get_tok(snapshot,"$.notice"),"text",message,sizeof(message));
    music_ui.notice=notice;
    if(message[0]) show_toast(message,false);
  }
}
static bool music_button(const char* key) {
  return igButton(LocalizeLabel(key),(ImVec2){0,0});
}
static bool music_icon(const char* id,ImWchar icon,const char* label) {
  bool pressed=icon_button(id,icon,igGetFrameHeight());
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) igSetTooltip("%s",LocalizeText(label));
  return pressed;
}

static bool music_step_button(bool previous) {
  const float size=igGetFrameHeight();
  const bool pressed=igButton(previous?"##music_previous":"##music_skip",(ImVec2){size,size});
  if(igIsItemVisible()) {
    ImVec2 lo,hi;
    igGetItemRectMin(&lo);
    igGetItemRectMax(&hi);
    const float x=roundf((lo.x+hi.x)*.5f), y=roundf((lo.y+hi.y)*.5f);
    const float half=roundf(igGetFontSize()*.4f), bar=fmaxf(2,roundf(half*.32f));
    const float direction=previous?-1:1, edge=x+direction*half;
    const ImU32 ink=igGetColorU32_Col(ImGuiCol_Text,1);
    ImDrawList* draw=igGetWindowDrawList();
    ImDrawList_AddRectFilled(draw,(ImVec2){previous?edge:edge-bar,y-half},
        (ImVec2){previous?edge+bar:edge,y+half},ink,0,0);
    ImDrawList_AddTriangleFilled(draw,(ImVec2){x-direction*half,y-direction*half},
        (ImVec2){edge-direction*(bar+1),y},(ImVec2){x-direction*half,y+direction*half},ink);
  }
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    igSetTooltip("%s",LocalizeText(previous?"TEXT_MUSIC_PREVIOUS":"TEXT_MUSIC_SKIP"));
  return pressed;
}

static void music_center_button(const char* key) {
  ImVec2 area, label;
  igGetContentRegionAvail(&area);
  igCalcTextSize(&label,LocalizeText(key),NULL,false,0);
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(area.x-label.x-2*igGetStyle()->FramePadding.x)*.5f));
}

static void music_red(void) {
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.66f,.17f,.23f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.77f,.22f,.29f,1});
  igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.54f,.13f,.19f,1});
}

static bool music_room_options(bool* public_room,bool* public_queue) {
  bool changed=igCheckbox(LocalizeLabel("TEXT_MUSIC_PUBLIC_ROOM"),public_room);
  return igCheckbox(LocalizeLabel("TEXT_MUSIC_PUBLIC_QUEUE"),public_queue) || changed;
}

static void music_modes(struct mg_str room) {
  const bool public_room=music_flag(room,"$.publicRoom");
  if(public_room) igTextDisabled("%s",LocalizeText("TEXT_MUSIC_PUBLIC_ROOM"));
  if(music_flag(room,"$.publicQueue")) {
    if(public_room) igSameLine(0,8);
    igTextDisabled("%s",LocalizeText("TEXT_MUSIC_PUBLIC_QUEUE"));
  }
}

static void music_profile_link(unsigned id,const char* name,const char* handle) {
  char label[160];
  snprintf(label,sizeof(label),"%s%s",handle[0]?"@":"",handle[0]?handle:name);
  if(!id) igTextDisabled("%s",label);
  else if(igTextLink(label)) open_profile(id);
}

static void music_room_byline(struct mg_str room) {
  char name[100],handle[80],count[120];
  music_text(room,"$.hostName",name,sizeof(name));
  music_text(room,"$.hostHandle",handle,sizeof(handle));
  const unsigned listeners=music_id(room,"$.listeners");
  snprintf(count,sizeof(count),LocalizeText(listeners==1?"TEXT_MUSIC_LISTENER_ONE":"TEXT_MUSIC_LISTENER_COUNT"),listeners);
  music_profile_link(music_id(room,"$.host"),name,handle);
  igSameLine(0,5);
  igTextDisabled("· %s · %u/%u",count,listeners,music_id(room,"$.limit"));
}

static void music_detail(unsigned action,unsigned value,unsigned item);
static void music_details_popup(void);
static void music_track_popup(struct mg_str item,bool can_play);
static void music_listeners_view(struct mg_str snapshot,const social_snapshot* d,unsigned host_id,bool moderate);

static void music_track_link(const char* title,unsigned id,float width) {
  if(!id) {
    igTextWrapped("%s",title);
    return;
  }
  ImVec2 at,size;
  igGetCursorScreenPos(&at);
  igCalcTextSize(&size,title,NULL,false,0);
  const float line=igGetTextLineHeight(), right=at.x+fmaxf(1,fminf(size.x,width));
  if(igInvisibleButton("##music_track_link",(ImVec2){right-at.x,line},ImGuiButtonFlags_EnableNav)) {
    music_ui.detail_track=id;
    igOpenPopup_Str("##music_track_details",0);
  }
  const bool hover=igIsItemHovered(0);
  igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[hover?ImGuiCol_ButtonHovered:ImGuiCol_TextLink]);
  igRenderTextEllipsis(igGetWindowDrawList(),at,(ImVec2){right,at.y+line},right,title,NULL,NULL);
  igPopStyleColor(1);
  if(hover) {
    igSetMouseCursor(ImGuiMouseCursor_Hand);
    if(size.x>width && igIsItemHovered(ImGuiHoveredFlags_DelayNormal)) igSetTooltip("%s",title);
  }
}

static void music_directory_card(struct mg_str room,const social_snapshot* d,bool staff) {
  const unsigned id=music_id(room,"$.id"), host=music_id(room,"$.host");
  const unsigned listeners=music_id(room,"$.listeners"), limit=music_id(room,"$.limit");
  const bool can_join=(!limit || listeners<limit) && !music_busy();
  const bool show_modes=music_flag(room,"$.publicRoom") || music_flag(room,"$.publicQueue");
  char name[160],title[820];
  music_text(room,"$.name",name,sizeof(name));
  music_text(room,"$.title",title,sizeof(title));
  const float side=igGetFrameHeight(), gap=igGetStyle()->ItemSpacing.y;
  const ImVec2 padding=ui_social_window_padding(igGetStyle()->WindowPadding);
  const float height=padding.y*2+side+igGetTextLineHeightWithSpacing()*(2+(title[0]!=0)+show_modes);
  igPushID_Int((int)id);
  if(ui_social_begin_child("##music_room_card",(ImVec2){0,height},ImGuiChildFlags_Borders,
      ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)) {
    ImVec2 start,area;
    igGetCursorScreenPos(&start);
    igGetContentRegionAvail(&area);
    const ImVec2 dots={start.x+area.x-24,start.y};
    igSetCursorScreenPos(dots);
    const bool menu=chat_dots_button(dots,24,side) ||
        (igIsWindowHovered(0) && igIsMouseReleased_Nil(ImGuiMouseButton_Right));
    if(igIsItemHovered(0)) igSetTooltip("%s",LocalizeText("TEXT_MUSIC_ROOM_MENU"));
    if(!ui_settings_seen(music_room_menu_discovery) && igIsItemVisible())
      ui_settings_new_bubble_for(dots.x-ui_settings_new_bubble_width()-4,dots.y,side,music_room_menu_discovery);
    if(menu) igOpenPopup_Str("##music_room_menu",0);
    igSetCursorScreenPos(start);
    const float name_width=fmaxf(1,area.x-32-(ui_settings_seen(music_room_menu_discovery)?0:ui_settings_new_bubble_width()+4));
    ImDrawList* draw=igGetWindowDrawList();
    igRenderTextEllipsis(draw,start,(ImVec2){start.x+name_width,start.y+igGetTextLineHeight()},
        start.x+name_width,name,NULL,NULL);
    igDummy((ImVec2){name_width,igGetTextLineHeight()});
    music_room_byline(room);
    if(show_modes) music_modes(room);
    struct mg_str track=mg_json_get_tok(room,"$.track");
    if(title[0]) music_track_link(title,music_id(track,"$.id"),area.x);
    const char* join=limit && listeners>=limit?"TEXT_MUSIC_FULL":"TEXT_MUSIC_JOIN";
    ImVec2 next;
    igGetCursorScreenPos(&next);
    igSetCursorScreenPos((ImVec2){start.x+fmaxf(0,(area.x-action_width(LocalizeText(join)))*.5f),next.y});
    igBeginDisabled(!can_join);
    if(colored_action(LocalizeLabel(join),true)) music_command(MUSIC_JOIN,0,id,0,0,NULL);
    igEndDisabled();

    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,padding);
    if(igBeginPopup("##music_room_menu",0)) {
      if(igMenuItem_Bool(LocalizeLabel("TEXT_MUSIC_JOIN"),NULL,false,can_join))
        music_command(MUSIC_JOIN,0,id,0,0,NULL);
      const bool report=igMenuItem_Bool(LocalizeLabel("TEXT_MUSIC_REPORT"),NULL,false,!music_busy() && host!=d->self_id);
      const bool show_listeners=igMenuItem_Bool(LocalizeLabel("TEXT_MUSIC_SHOW_LISTENERS"),NULL,false,true);
      if(staff && igMenuItem_Bool(LocalizeLabel("TEXT_MUSIC_CLOSE"),NULL,false,!music_busy()))
        music_command(MUSIC_STAFF_CLOSE,0,id,0,0,NULL);
      igEndPopup();
      if(report) music_detail(MUSIC_CHAT,MUSIC_REPORT_LISTED_ROOM,id);
      if(show_listeners) igOpenPopup_Str("##music_directory_listeners",0);
    }
    if(igBeginPopup("##music_directory_listeners",0)) {
      igTextUnformatted(LocalizeText("TEXT_MUSIC_LISTENERS"),NULL);
      const float row=fmaxf(54,igGetFontSize()*2+18)+gap;
      const ImVec2 view=igGetMainViewport()->WorkSize;
      if(ui_social_begin_child("##music_directory_roster",(ImVec2){fminf(360,view.x-48),
          fminf(fminf(320,view.y*.6f),fmaxf(row, row*listeners)+padding.y*2)},0,0))
        music_listeners_view(room,d,host,false);
      igEndChild();
      igEndPopup();
    }
    igPopStyleVar(1);
    music_details_popup();
    music_track_popup(music_id(track,"$.id")==music_ui.detail_track?track:(struct mg_str){0},false);
  }
  igEndChild();
  igPopID();
}

static void music_directory(const social_snapshot* d,bool staff) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!music_ui.directory_job && music_ui.available && mg_millis()>=music_ui.next_list) {
    music_ui.directory_job=music_http("/v1/music-rooms",NULL);
    music_ui.next_list=mg_millis()+5000;
  }
#endif
  if(!music_ui.available || !music_ui.enabled) {
    igTextWrapped("%s",LocalizeText(music_ui.available?"TEXT_MUSIC_DISABLED":"TEXT_MUSIC_UNAVAILABLE"));
    return;
  }
  struct mg_str list=mg_str(music_ui.list?music_ui.list:"");
  const bool can_create=music_flag(list,"$.canCreate");
  ui_social_begin_child("##music_directory",(ImVec2){0,can_create?-igGetFrameHeightWithSpacing():0},
      ImGuiChildFlags_Borders,0);
  int i=0;
  for(;;i++) {
    struct mg_str room=music_item(list,"$.rooms",i);
    if(!room.len) break;
    music_directory_card(room,d,staff);
  }
  if(!i) {
    const char* label=LocalizeText(music_ui.list?"TEXT_MUSIC_NO_ROOMS":"TEXT_MUSIC_LOADING");
    ImVec2 space, size, start;
    igGetContentRegionAvail(&space);
    igCalcTextSize(&size,label,NULL,false,0);
    igGetCursorPos(&start);
    igSetCursorPos((ImVec2){start.x+fmaxf(0,(space.x-size.x)*.5f),start.y+fmaxf(0,(space.y-size.y)*.5f)});
    igTextDisabled("%s",label);
  }
  igEndChild();
  if(!can_create) return;
  // Create Room opens over the middle of the room list, where "No Rooms" sits
  ImVec2 list_lo, list_hi;
  igGetItemRectMin(&list_lo);
  igGetItemRectMax(&list_hi);
  music_center_button("TEXT_MUSIC_CREATE");
  igBeginDisabled(music_busy());
  if(music_button("TEXT_MUSIC_CREATE")) {
    music_ui.name[0]=0;
    music_ui.directory_public_room=music_ui.directory_public_queue=false;
    igOpenPopup_Str("##music_create",0);
  }
  igEndDisabled();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,8}));
  igSetNextWindowPos((ImVec2){(list_lo.x+list_hi.x)*.5f,(list_lo.y+list_hi.y)*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(igBeginPopup("##music_create",ImGuiWindowFlags_AlwaysAutoResize)) {
    igTextUnformatted(LocalizeText("TEXT_MUSIC_ENTER_NAME"),NULL);
    if(igIsWindowAppearing()) igSetKeyboardFocusHere(0);
    igSetNextItemWidth(fmaxf(180,igGetFontSize()*15));
    bool submit=igInputTextWithHint("##room_name",LocalizeText("TEXT_MUSIC_ROOM_NAME"),
        music_ui.name,sizeof(music_ui.name),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
    music_room_options(&music_ui.directory_public_room,&music_ui.directory_public_queue);
    igBeginDisabled(music_busy() || !music_ui.name[0]);
    submit|=music_button("TEXT_MUSIC_CREATE");
    if(submit && music_ui.name[0] && music_command(MUSIC_CREATE,
        (music_ui.directory_public_room?1:0)|(music_ui.directory_public_queue?2:0),0,0,0,music_ui.name))
      igCloseCurrentPopup();
    igEndDisabled();
    igEndPopup();
  }
  igPopStyleVar(1);
}

static void music_volume(float right,float y,float available) {
  const float side=igGetFrameHeight(),gap=4;
  const double now=igGetTime();
  const float slider=fminf(92,fmaxf(0,available-side-gap));
  const bool open=slider>=32 && (music_ui.volume_until>now || igGetActiveID()==igGetID_Str("##music_volume"));
  const float width=side+(open?slider+gap:0);
  igSetCursorScreenPos((ImVec2){right-width,y});
  if(music_icon("##music_mute",music_ui.muted || music_ui.volume==0?0xea2a:0xea26,
      music_ui.muted?"TEXT_MUSIC_UNMUTE":"TEXT_MUSIC_MUTE")) {
    music_ui.muted=!music_ui.muted;
    music_ui.volume_until=now+.25;
  }
  if(igIsItemHovered(0)) music_ui.volume_until=now+.25;
  if(!open) return;
  igSameLine(0,gap);
  igSetNextItemWidth(slider);
  if(igSliderInt("##music_volume",&music_ui.volume,0,100,"%d%%",ImGuiSliderFlags_NoInput) && music_ui.volume)
    music_ui.muted=false;
  if(igIsItemHovered(0) || igIsItemActive()) music_ui.volume_until=now+.25;
}

static void music_detail(unsigned action,unsigned value,unsigned item) {
  music_ui.detail_action=action;
  music_ui.detail_value=value;
  music_ui.detail_item=item;
  music_ui.reason[0]=0;
  igOpenPopup_Str("##music_reason",0);
}
static void music_details_popup(void) {
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,8}));
  if(igBeginPopup("##music_reason",0)) {
    igInputTextWithHint("##reason",LocalizeText("TEXT_MUSIC_REASON"),music_ui.reason,sizeof(music_ui.reason),0,NULL,NULL);
    if(music_button(music_ui.detail_action==MUSIC_REQUEST?"TEXT_MUSIC_DENY":"TEXT_MUSIC_REPORT") &&
        music_command((int)music_ui.detail_action,music_ui.detail_value,music_ui.detail_item,0,0,music_ui.reason)) igCloseCurrentPopup();
    igEndPopup();
  }
  igPopStyleVar(1);
}
static struct mg_str music_find_message(struct mg_str snapshot,unsigned id) {
  for(int i=0;i<50;i++) {
    struct mg_str message=music_item(snapshot,"$.chat",i);
    if(!message.len || music_id(message,"$.id")==id) return message;
  }
  return (struct mg_str){0};
}

static void music_react_send(const social_message* message,const char* emoji) {
  bool mine=false;
  for(size_t i=0;i<message->reaction_count;i++)
    if(!strcmp(message->reactions[i].emoji,emoji)) mine=message->reactions[i].mine;
  if(music_command(MUSIC_CHAT,mine?8:7,message->id,0,0,emoji) && !mine)
    react_recent_add(emoji);
}

static void music_react_view(social_message* message,struct mg_str json) {
  memset(message,0,sizeof(*message));
  message->id=music_id(json,"$.id");
  for(size_t i=0;i<SOCIAL_REACTIONS;i++) {
    struct mg_str item=music_item(json,"$.reactions",(int)i);
    if(!item.len) break;
    music_text(item,"$.emoji",message->reactions[i].emoji,sizeof(message->reactions[i].emoji));
    message->reactions[i].count=music_id(item,"$.count");
    message->reactions[i].mine=music_flag(item,"$.mine");
    for(unsigned k=0;k<3;k++) {
      char path[24];snprintf(path,sizeof(path),"$.users[%u]",k);
      unsigned user=music_id(item,path);
      if(user) message->reactions[i].users[message->reactions[i].user_count++]=user;
    }
    message->reaction_count++;
  }
}

static void music_system_message(struct mg_str message,const char* text) {
  const unsigned author=music_id(message,"$.author");
  char name[160],handle[80];
  music_text(message,"$.authorName",name,sizeof(name));
  music_text(message,"$.authorHandle",handle,sizeof(handle));
  const char* match=author && name[0]?strstr(text,name):NULL;
  if(!match) {
    centered_heading(text,(ImVec4){.75f,.75f,1,1});
    return;
  }
  char locale_id[64];
  music_text(message,"$.textLocale.id",locale_id,sizeof(locale_id));
  if(!strcmp(locale_id,"SERVER_MUSIC_PLAYING_BY")) {
    const char* next=match;
    while((next=strstr(next+strlen(name),name))) match=next;
  }
  const char* tail=match+strlen(name);
  char shown[160];
  snprintf(shown,sizeof(shown),"%s%s",handle[0]?"@":"",handle[0]?handle:name);
  ImVec2 prefix,actor,suffix,area;
  igCalcTextSize(&prefix,text,match,false,0);
  igCalcTextSize(&actor,shown,NULL,false,0);
  igCalcTextSize(&suffix,tail,NULL,false,0);
  igGetContentRegionAvail(&area);
  const float width=prefix.x+actor.x+suffix.x;
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(area.x-width)*.5f));
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.75f,.75f,1,1});
  if(match!=text) {
    igTextWrapped("%.*s",(int)(match-text),text);
    if(prefix.x+actor.x<=area.x) igSameLine(0,0);
  }
  igPushID_Int((int)music_id(message,"$.id"));
  music_profile_link(author,name,handle);
  igPopID();
  if(*tail) {
    if(width<=area.x) igSameLine(0,0);
    igTextWrapped("%s",tail);
  }
  igPopStyleColor(1);
}

static void music_chat_view(struct mg_str snapshot,bool host,bool staff,unsigned self,float room_footer) {
  const social_snapshot* d=social_service_get(&service);
  const uint64_t react_room=(UINT64_C(1)<<63)|music_ui.room;
  igPushID_Int((int)music_ui.room);
  const ImGuiID composer=igGetID_Str("##music_composer");
  const float footer=room_footer+igGetFrameHeightWithSpacing()*(music_ui.chat_edit||music_ui.chat_reply?2:1)+igGetStyle()->ItemSpacing.y;
  if(ui_social_begin_child("##music_chat_log",(ImVec2){0,-footer},0,0)) {
    music_ui.chat_frame=igGetFrameCount();
    music_ui.chat_unread=0;
  }
  char previous_day[24]="";
  bool bottom=igGetScrollY()>=igGetScrollMaxY()-10;
  bool chat_discovery=!ui_settings_seen("social.music_rooms.chat_actions");
  social_id latest_pending=0;
  size_t pending_index=0;
  bool history=true;
  for(int i=0;;i++) {
    struct mg_str message=history&&i<50?music_item(snapshot,"$.chat",i):mg_str("");
    const social_message* pending=NULL;
    if(!message.len){
      history=false;
      pending=social_pending_message(&service,pending_index++,true);
      if(!pending)break;
      if(pending->target_id!=music_ui.room)continue;
      latest_pending=pending->id;
    }
    unsigned id=pending?pending->id:music_id(message,"$.id");
    unsigned author=pending?pending->sender_id:music_id(message,"$.author");
    unsigned sticker=pending?pending->sticker:music_id(message,"$.sticker");
    char text[SOCIAL_TEXT*3], name[100], effect[24];
    if(pending)snprintf(text,sizeof(text),"%s",pending->text);
    else music_text(message,"$.text",text,sizeof(text));
    const time_t created=pending?pending->created_at:(time_t)mg_json_get_long(message,"$.created",0);
    day_separator(created,previous_day);
    if(music_flag(message,"$.system")) {
      social_json_localized(message,"text",text,sizeof(text));
      music_system_message(message,text);
      igSeparator();
      continue;
    }
    social_id row_id=social_post_row_id(&service,id,true);
    igPushID_Int((int)row_id);
    music_text(message,"$.authorName",name,sizeof(name));
    if(pending)snprintf(effect,sizeof(effect),"%s",pending->effect);
    else music_text(message,"$.effect",effect,sizeof(effect));
    const int64_t age=time(NULL)-created;
    ImVec2 row;
    igGetCursorScreenPos(&row);
    if(music_ui.chat_jump==id) {
      igSetScrollHereY(.45f);
      music_ui.chat_jump=0;
      bottom=false;
    }
    const social_profile* sender=social_get_profile(d,author);
    if(igInvisibleButton("##avatar",(ImVec2){36,36},0)) avatar_user=author;
    draw_avatar(d,sender,(ImVec2){row.x+16,row.y+16},16);
    igSameLine(0,8);
    ImVec2 text_pos,space;
    igGetCursorScreenPos(&text_pos);igGetContentRegionAvail(&space);
    const float body_width=fmaxf(1,space.x-60);
    igBeginGroup();
    igPushTextWrapPos(igGetCursorPosX()+body_width);
    char display[140],stamp[32];
    chat_display_name(d,author,display,sizeof(display));
    igPushStyleColor_Vec4(ImGuiCol_Text,chat_name_color(d,SOCIAL_GLOBAL,0,author));
    if(sender) global_user_link(d,author,display);
    else igTextUnformatted(name,NULL);
    igPopStyleColor(1);
    igSameLine(0,-1);
    date_text(created,stamp,sizeof(stamp));
    igTextDisabled("%s",stamp);
    if(pending){igSameLine(0,5);draw_pending_clock();}
    if(music_id(message,"$.edited")) {
      igSameLine(0,4);
      igTextDisabled("%s",LocalizeText("TEXT_MESSAGE_EDITED"));
    }
    const unsigned reply=pending?pending->reply.id:music_id(message,"$.reply");
    if(reply) {
      struct mg_str quote=music_find_message(snapshot,reply);
      social_message quoted={0};
      quoted.reply.id=reply;
      quoted.reply.deleted=!quote.len;
      if(quote.len) {
        quoted.reply.sender=music_id(quote,"$.author");
        music_text(quote,"$.text",quoted.reply.text,sizeof(quoted.reply.text));
        if(mg_json_get_tok(quote,"$.image.name").len) snprintf(quoted.reply.kind,sizeof(quoted.reply.kind),"image");
        else if(mg_json_get_tok(quote,"$.voice.name").len) snprintf(quoted.reply.kind,sizeof(quoted.reply.kind),"voice");
        else if(music_id(quote,"$.sticker")) snprintf(quoted.reply.kind,sizeof(quoted.reply.kind),"sticker");
        else if(!strncmp(quoted.reply.text,"<gif>",5)) snprintf(quoted.reply.kind,sizeof(quoted.reply.kind),"gif");
        quoted.reply.censor_count=social_parse_censor(quote,quoted.reply.text,quoted.reply.censor,SOCIAL_CENSORED);
      }
      if(draw_reply_quote(d,SOCIAL_GLOBAL,0,&quoted,body_width)) {
        music_ui.chat_jump=reply;
        bottom=false;
      }
    }
    social_censor censor[SOCIAL_CENSORED];
    size_t spans=social_parse_censor(message,text,censor,SOCIAL_CENSORED);
    social_message reacts;
    music_react_view(&reacts,message);
    struct mg_str image=mg_json_get_tok(message,"$.image"),voice=mg_json_get_tok(message,"$.voice");
    music_text(image,"$.name",reacts.image.name,sizeof(reacts.image.name));
    reacts.image.width=music_id(image,"$.width");
    reacts.image.height=music_id(image,"$.height");
    reacts.image.expires=music_id(image,"$.expires");
    music_text(voice,"$.name",reacts.voice.name,sizeof(reacts.voice.name));
    music_text(voice,"$.wave",reacts.voice.wave,sizeof(reacts.voice.wave));
    reacts.voice.duration=music_id(voice,"$.duration");
    reacts.voice.expires=music_id(voice,"$.expires");
    reacts.id=id;
    reacts.sender_id=author;
    reacts.created_at=created;
    reacts.sticker=sticker;
    snprintf(reacts.text,sizeof(reacts.text),"%.*s",(int)sizeof(reacts.text)-1,text);
    char gif[SOCIAL_TEXT];
    if(reacts.image.name[0]) chat_image_message(&reacts,body_width);
    else if(reacts.voice.name[0]) chat_voice_message(&reacts,body_width);
    else if(sticker) sticker_message(d,&reacts);
    else if(gif_message_address(text,gif,sizeof(gif))) gif_message(gif);
    else {
      uint64_t key=(uint64_t)row_id|UINT64_C(1)<<63;
      fx_begin(d,key,created,CHAT_FX_CLAN,author,effect);
      censor_begin(censor,spans,key);
      draw_rich_text(d,text,NULL,false,(link_source){author,0,-1},body_width);
      censor_end();
      fx_end();
    }
    if(!pending)reaction_chips(d,&reacts,react_room,!music_busy(),body_width,music_react_send);
    igPopTextWrapPos();
    igEndGroup();
    if(pending){igSeparator();igPopID();continue;}
    ImVec2 row_end;
    igGetCursorScreenPos(&row_end);
    const ImVec2 dots={text_pos.x+fmaxf(0,space.x-26),text_pos.y};
    igSetCursorScreenPos(dots);
    const bool row_hover=igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&
        igIsMouseHoveringRect(row,(ImVec2){text_pos.x+space.x,row_end.y},true);
    if(chat_dots_button(dots,24,igGetFrameHeight()) ||
        (row_hover && !igIsAnyItemHovered() && igIsMouseClicked_Bool(ImGuiMouseButton_Right,false)))
      igOpenPopup_Str("##music_message_menu",0);
    if(chat_discovery && igIsItemVisible()) {
      ui_settings_new_bubble_for(dots.x-ui_settings_new_bubble_width()-2,dots.y+2,igGetTextLineHeight(),"social.music_rooms.chat_actions");
      chat_discovery=false;
    }
    if(igBeginPopup("##music_message_menu",0)) {
      if(igSelectable_Bool(LocalizeLabel("TEXT_REACTION_ADD"),false,0,(ImVec2){0,0}))
        reaction_picker_open(&reacts,react_room,(ImVec2){dots.x+20,dots.y+igGetFrameHeight()});
      if(igSelectable_Bool(LocalizeLabel("TEXT_REPLY"),false,0,(ImVec2){0,0})) {
        music_ui.chat_reply=id;music_ui.chat_edit=0;music_ui.focus_chat=true;
      }
      if(igSelectable_Bool(LocalizeLabel("TEXT_COPY_MESSAGE"),false,0,(ImVec2){0,0})) {
        char plain[SOCIAL_TEXT*3];clan_emoji_plain(text,plain,sizeof(plain));igSetClipboardText(plain);
      }
      if(author==self && !sticker && !reacts.image.name[0] && !reacts.voice.name[0] && strncmp(text,"<gif>",5) && age<=3600 &&
          igSelectable_Bool(LocalizeLabel("TEXT_EDIT_MESSAGE"),false,0,(ImVec2){0,0})) {
        music_ui.chat_edit=id;music_ui.chat_reply=0;
        clan_emoji_plain(text,music_ui.message,sizeof(music_ui.message));
        music_ui.focus_chat=true;
      }
      if(author!=self && igSelectable_Bool(LocalizeLabel("TEXT_MUSIC_REPORT"),false,ImGuiSelectableFlags_NoAutoClosePopups,(ImVec2){0,0}))
        music_detail(MUSIC_CHAT,5,id);
      if((host||staff||(author==self&&age<=86400)) &&
          igSelectable_Bool(LocalizeLabel("TEXT_MUSIC_DELETE"),false,0,(ImVec2){0,0}))
        music_command(MUSIC_CHAT,2,id,0,0,NULL);
      music_details_popup();
      igEndPopup();
    }
    ImVec2 cursor;igGetCursorScreenPos(&cursor);
    igSetCursorScreenPos((ImVec2){row.x,fmaxf(row_end.y,cursor.y)});
    igSeparator();
    igPopID();
  }
  if(react_key==react_room) {
    social_message selected;
    music_react_view(&selected,music_find_message(snapshot,react_target));
    if(selected.id) reaction_picker(d,react_room,&selected,music_react_send);
  }
  if(bottom||latest_pending>music_ui.last_pending)igSetScrollHereY(1);
  music_ui.last_pending=latest_pending;
  igEndChild();
  const bool effects=!music_ui.chat_edit && fx_enabled() && fx_sender_vip(d,self);
  if(music_ui.chat_edit || music_ui.chat_reply) {
    char name[100]="";
    if(music_ui.chat_reply)
      music_text(music_find_message(snapshot,music_ui.chat_reply),"$.authorName",name,sizeof(name));
    igTextDisabled("%s %s",LocalizeText(music_ui.chat_edit?"TEXT_EDIT_MESSAGE":"TEXT_REPLY"),name);
    igSameLine(0,8);
    if(igSmallButton(LocalizeLabel("TEXT_CANCEL_19766ED6"))) {
      music_ui.chat_edit=music_ui.chat_reply=0;music_ui.message[0]=0;
    }
  }
  if(chat_voice_recording(composer)) {
    if(chat_voice_record_bar(composer)) music_ui.chat_reply=0;
    igPopID();
    return;
  }
  const social_profile* me=social_get_profile(d,self);
  const bool images=music_flag(snapshot,"$.chatImages");
  const bool voice=music_flag(snapshot,"$.chatVoice");
  const bool editing=music_ui.chat_edit!=0;
  const bool plus=!editing&&(images||voice||effects);
  const bool emoji=emoji_category_count()>0;
  const float side=igGetFrameHeight(), item=side+igGetStyle()->ItemSpacing.x;
  const bool disabled=music_busy() || social_chat_mute(d,self,SOCIAL_GLOBAL)!=NULL;
  static mention_picker_state picker;
  if(picker.id!=composer) {
    memset(&picker,0,sizeof(picker));
    picker.id=composer;
  }
  igBeginDisabled(disabled);
  igSetNextItemWidth((emoji||plus||editing)?-(emoji?item:0)-(plus?item:0)-(editing?70:0):-1);
  if(music_ui.focus_chat||picker.insert[0]) igSetKeyboardFocusHere(0);
  music_ui.focus_chat=false;
  int send=igInputText("##message",music_ui.message,sizeof(music_ui.message),
      ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_CallbackAlways|
      ImGuiInputTextFlags_CallbackHistory|ImGuiInputTextFlags_CallbackCompletion,mention_input_callback,&picker);
  ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);
  bool input_active=igIsItemActive();
  if(send&&picker.valid&&picker.ready&&picker.count&&!picker.dismissed) {
    mention_choose(&picker,d);
    send=0;
  }
  char gif[SOCIAL_TEXT],gif_text[SOCIAL_TEXT];
  social_id sticker=0;
  if(emoji) {
    igSameLine(0,-1);
    int picked=chat_picker(d,music_ui.message,&picker,!editing,SOCIAL_GLOBAL,0,0,disabled,&sticker,
        "social.music_rooms.chat_stickers",gif,sizeof(gif),side);
    if(picked==CHAT_PICKED_STICKER) send=3;
    else if(picked==CHAT_PICKED_GIF && snprintf(gif_text,sizeof(gif_text),"<gif>%s</gif>",gif)<(int)sizeof(gif_text)) send=2;
  }
  if(plus) {
    igSameLine(0,-1);
    bool open=chat_plus_button(side);
    if(igIsItemHovered(0)) igSetTooltip("%s",LocalizeText("TEXT_CHAT_PLUS_TIP"));
    ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    if(open) igOpenPopup_Str("##music_chat_plus_menu",0);
    if((images||voice)&&!ui_settings_seen("social.music_rooms.chat_media"))
      ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()*.5f,lo.y-6,12,"social.music_rooms.chat_media");
    igSetNextWindowPos((ImVec2){hi.x,lo.y-4},ImGuiCond_Appearing,(ImVec2){1,1});
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));
    if(igBeginPopup("##music_chat_plus_menu",0)) {
      if(effects) {
        fx_send_button(music_ui.chat_effect,sizeof(music_ui.chat_effect));
        igSameLine(0,10);igAlignTextToFramePadding();
        igTextUnformatted(LocalizeText("TEXT_CHAT_PLUS_EFFECT"),NULL);
      }
      if(images) {
        igBeginDisabled(!me||!me->vip);
        bool pick=icon_button("##chat_image_send",0xe90d,side);
        igSameLine(0,10);igAlignTextToFramePadding();
        pick|=igSelectable_Bool(LocalizeLabel("TEXT_CHAT_IMAGE_SEND"),false,0,(ImVec2){0,side});
        igEndDisabled();
        if(pick) {
          chat_image_pick(SOCIAL_GLOBAL,music_ui.room,music_ui.chat_reply,composer,true);
          igCloseCurrentPopup();
        }
      }
      if(voice) {
        igBeginDisabled(!me||(!me->verified&&!me->vip));
        bool record=icon_button("##chat_voice",0xe91e,side);
        igSameLine(0,10);igAlignTextToFramePadding();
        record|=igSelectable_Bool(LocalizeLabel("TEXT_CHAT_VOICE_ROW"),false,0,(ImVec2){0,side});
        igEndDisabled();
        if(record) {
          chat_voice_record_start(SOCIAL_GLOBAL,music_ui.room,music_ui.chat_reply,composer,true);
          igCloseCurrentPopup();
        }
      }
      igEndPopup();
    }
    igPopStyleVar(1);
  }
  if(editing) {
    igSameLine(0,-1);
    if(igButton(LocalizeLabel("TEXT_SAVE_1509F561"),(ImVec2){64,0})) send=1;
  }
  igEndDisabled();
  if(!disabled) draw_mention_picker(&picker,d,low,high,input_active);
  const char* text=send==1&&music_ui.message[0]?clan_emoji_send_text(d,music_ui.message):send==2?gif_text:NULL;
  const char* effect=effects?music_ui.chat_effect:NULL;
  if(send&&!disabled&&(send!=1||text)&&
      (editing?music_command_full(MUSIC_CHAT,6,music_ui.chat_edit,0,0,text,0,NULL):
       run((social_command){.action=SOCIAL_MUSIC_CHAT,.value=1,.team_id=music_ui.room,.item_id=sticker,
           .text=text,.reply_id=music_ui.chat_reply,.effect=effect}))) {
    if(send==1) music_ui.message[0]=0;
    music_ui.chat_edit=music_ui.chat_reply=0;
    music_ui.chat_effect[0]=0;
    music_ui.focus_chat=true;
  }
  if(chat_image_prompt(composer)) music_ui.chat_reply=0;
  igPopID();
}

static void music_time_text(char* out,size_t length,int64_t ms) {
  unsigned long seconds=(unsigned long)(ms>0?ms/1000:0);
  snprintf(out,length,"%lu:%02lu",seconds/60,seconds%60);
}

static int64_t music_position(uint64_t now) {
  int64_t position=music_ui.position;
  if(music_ui.playing && music_ui.clock) {
    int64_t elapsed=(int64_t)now+music_ui.clock-music_ui.at;
    if(elapsed>0) position+=elapsed;
  }
  return music_ui.duration>0 && position>music_ui.duration?music_ui.duration:position;
}

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static struct {
  char url[512];
  uint32_t pixels[160*90];
  uint64_t hash, used;
  bool ready;
} music_art_cache[16];
static social_https_job* music_art_job;
static unsigned music_art_slot;

static bool music_art_host(const char* url) {
  if(strncmp(url,"https://",8)) return false;
  struct mg_str h=mg_url_host(url);
  return (h.len==11 && !memcmp(h.buf,"i.ytimg.com",11)) ||
      (h.len==15 && !memcmp(h.buf,"img.youtube.com",15)) ||
      (h.len>11 && !memcmp(h.buf+h.len-11,".sndcdn.com",11));
}

static bool music_artwork(const char* url, ImVec2 at, ImVec2 end) {
  if(music_done(music_art_job)) {
    int w=0,h=0,c=0;
    const unsigned char* bytes=(const unsigned char*)music_art_job->response;
    int length=(int)music_art_job->length;
    bool valid=music_art_job->status==200 && bytes && stbi_info_from_memory(bytes,length,&w,&h,&c) &&
        w>0 && h>0 && w<=1024 && h<=1024;
    unsigned char* pixels=valid?stbi_load_from_memory(bytes,length,&w,&h,&c,4):NULL;
    if(pixels) {
      for(int y=0;y<90;y++) for(int x=0;x<160;x++)
        memcpy(&music_art_cache[music_art_slot].pixels[y*160+x],pixels+4*((y*h/90)*w+x*w/160),4);
      music_art_cache[music_art_slot].ready=true;
      stbi_image_free(pixels);
    }
    music_forget(&music_art_job);
  }
  if(!music_art_host(url)) return false;
  unsigned oldest=0;
  for(unsigned i=0;i<sizeof(music_art_cache)/sizeof(music_art_cache[0]);i++) {
    if(!strcmp(url,music_art_cache[i].url)) {
      music_art_cache[i].used=mg_millis();
      if(!music_art_cache[i].ready) return false;
      ImDrawList* draw=igGetWindowDrawList();
      if(igGetStyle()->Alpha<1)
        return picture_atlas_draw_quad(draw,music_art_cache[i].pixels,160,90,
            at,(ImVec2){end.x,at.y},end,(ImVec2){at.x,end.y},igGetColorU32_U32(0xffffffff,1));
      return picture_atlas_draw_cached(draw,music_art_cache[i].pixels,160,90,at,end,5,&music_art_cache[i].hash);
    }
    if(music_art_cache[i].used<music_art_cache[oldest].used) oldest=i;
  }
  if(!music_art_job && igIsRectVisible_Vec2(at,end)) {
    music_art_job=social_https_begin_limit(url,NULL,NULL,512*1024);
    if(music_art_job) {
      music_art_slot=oldest;
      music_art_cache[oldest].used=mg_millis();
      music_art_cache[oldest].ready=false;
      music_art_cache[oldest].hash=0;
      snprintf(music_art_cache[oldest].url,sizeof(music_art_cache[oldest].url),"%s",url);
    }
  }
  return false;
}
#endif

static void music_draw_art(const char* url, ImVec2 at, ImVec2 end) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(music_artwork(url,at,end)) return;
#else
  (void)url;
#endif
  ImDrawList_AddRectFilled(igGetWindowDrawList(),at,end,igGetColorU32_Col(ImGuiCol_FrameBg,1),5,0);
  ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+8,at.y+5},
      igGetColorU32_Col(ImGuiCol_TextDisabled,1),"♫",NULL);
}

static const char* music_playlist_path(struct mg_str snapshot) {
  return music_flag(snapshot,"$.playlistControls")?"$.playlist":"$.queue";
}

static struct mg_str music_find_track(struct mg_str snapshot,unsigned id) {
  // Only for the details popup: with it closed, nothing is searched (each lookup scans the whole room snapshot,
  // up to a hundred times, which every frame cost the game a third of its frame rate).
  if(!id || !igIsPopupOpen_Str("##music_track_details",0)) return (struct mg_str){0};
  struct mg_str track=mg_json_get_tok(snapshot,"$.playback.track");
  if(music_id(track,"$.id")==id) return track;
  for(int i=0;i<100;i++) {
    track=music_item(snapshot,music_playlist_path(snapshot),i);
    if(!track.len || music_id(track,"$.id")==id) return track;
  }
  return (struct mg_str){0};
}
static void music_track_popup(struct mg_str item,bool can_play) {
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,12}));
  if(igBeginPopup("##music_track_details",0)) {
    if(!item.len) igCloseCurrentPopup();
    else {
      char url[540], thumbnail[512], title[820], author[500], duration[24];
      music_text(item,"$.thumbnail",thumbnail,sizeof(thumbnail));
      music_text(item,"$.url",url,sizeof(url));
      music_text(item,"$.title",title,sizeof(title));
      music_text(item,"$.author",author,sizeof(author));
      int64_t length=mg_json_get_long(item,"$.duration",0);
      if(length<=0) length=mg_json_get_long(item,"$.previewDuration",0);
      music_time_text(duration,sizeof(duration),length);
      ImVec2 at;
      igGetCursorScreenPos(&at);
      music_draw_art(thumbnail,at,(ImVec2){at.x+256,at.y+144});
      igDummy((ImVec2){256,144});
      igPushTextWrapPos(310);
      ImVec2 title_at,title_size;
      igGetCursorScreenPos(&title_at);
      igCalcTextSize(&title_size,title,NULL,false,256);
      if(igInvisibleButton("##track_title_link",title_size,0)) {
        igCloseCurrentPopup();
        open_link_confirm(url,strlen(url),(link_source){.place=-1});
      }
      const bool title_hovered=igIsItemHovered(0);
      if(title_hovered) igSetMouseCursor(ImGuiMouseCursor_Hand);
      ImDrawList_AddText_FontPtr(igGetWindowDrawList(),igGetFont(),igGetFontSize(),title_at,
          igGetColorU32_Col(title_hovered?ImGuiCol_ButtonHovered:ImGuiCol_TextLink,1),title,NULL,256,NULL);
      igTextDisabled("%s",author[0]?author:LocalizeText("TEXT_MUSIC_DETAILS_UNAVAILABLE"));
      igText("%s  %s",LocalizeText("TEXT_MUSIC_DURATION"),length>0?duration:LocalizeText("TEXT_MUSIC_DETAILS_UNAVAILABLE"));
      igPopTextWrapPos();
      {
        igBeginDisabled(!can_play);
        music_center_button("TEXT_MUSIC_PLAY_NOW");
        if(music_button("TEXT_MUSIC_PLAY_NOW") && music_command(MUSIC_QUEUE,5,music_ui.detail_track,0,0,NULL))
          igCloseCurrentPopup();
        igEndDisabled();
      }
    }
    igEndPopup();
  }
  igPopStyleVar(1);
}

static float music_track_row_height(void) { return fmaxf(48,igGetTextLineHeight()*2+16); }

static bool music_track_card(struct mg_str track,float tools,bool active,int position) {
  char title[820], author[500], thumbnail[512];
  music_text(track,"$.title",title,sizeof(title));
  music_text(track,"$.author",author,sizeof(author));
  music_text(track,"$.thumbnail",thumbnail,sizeof(thumbnail));
  ImVec2 at, space;
  igGetCursorScreenPos(&at);
  igGetContentRegionAvail(&space);
  const float height=music_track_row_height();
  bool open=igInvisibleButton("##queued_track",(ImVec2){fmaxf(64,space.x-tools),height},0);
  if(!igIsItemVisible()) return open;
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+space.x,at.y+height},
      igGetColorU32_Col(active?ImGuiCol_HeaderActive:igIsItemHovered(0)?ImGuiCol_HeaderHovered:ImGuiCol_FrameBg,1),8,0);
  if(active)
    ImDrawList_AddRect(draw,(ImVec2){at.x+1,at.y+1},(ImVec2){at.x+space.x-1,at.y+height-1},
        igGetColorU32_Col(ImGuiCol_SliderGrabActive,1),7,0,2);
  music_draw_art(thumbnail,(ImVec2){at.x+6,at.y+6},(ImVec2){at.x+64,at.y+height-6});
  ImDrawList_PushClipRect(draw,(ImVec2){at.x+70,at.y},(ImVec2){at.x+space.x-tools-5,at.y+height},true);
  char numbered[850];
  snprintf(numbered,sizeof(numbered),"#%d  %s",position,title);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+72,at.y+6},igGetColorU32_Col(ImGuiCol_Text,1),numbered,NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+72,at.y+8+igGetTextLineHeight()},igGetColorU32_Col(ImGuiCol_TextDisabled,1),author,NULL);
  ImDrawList_PopClipRect(draw);
  return open;
}

static void music_load_custom(void) {
  if(!music_ui.link[0]) return;
  if(!music_player_ready()) {
    show_toast(LocalizeText("TEXT_MUSIC_LOADING"),false);
    return;
  }
  char* payload=mg_mprintf("{\"type\":\"expand\",\"url\":%m,\"request\":%u}",MG_ESC(music_ui.link),++music_ui.request);
  if(payload) {
    music_ui.playlist=true;
    music_ui.playlist_deadline=mg_millis()+13000;
    music_player_post(payload);
  }
  mg_free(payload);
}

static int music_pick_index(const char* url) {
  for(int i=0;i<music_picker.selected_count;i++)
    if(!strcmp(url,music_picker.selected[i].url)) return i;
  return -1;
}

static void music_pick_remove(int index) {
  const int remaining=--music_picker.selected_count-index;
  if(remaining) memmove(&music_picker.selected[index],&music_picker.selected[index+1],
      (size_t)remaining*sizeof(music_picker.selected[0]));
}

static bool music_import_picks(bool may_queue) {
  char selection[65536]="[";
  size_t used=1;
  for(int i=0;i<music_picker.selected_count;i++) {
    const music_pick_track* row=&music_picker.selected[i];
    char* entry=mg_mprintf("%s{\"url\":%m,\"duration\":%lld}",i?",":"",MG_ESC(row->url),(long long)row->duration);
    if(!entry) return false;
    const size_t length=strlen(entry);
    if(length>=sizeof(selection)-used-2) { mg_free(entry);return false; }
    memcpy(selection+used,entry,length);
    mg_free(entry);
    used+=length;
  }
  selection[used++]=']';
  selection[used]=0;
  if(!music_picker.selected_count || !music_command(may_queue?MUSIC_QUEUE:MUSIC_REQUEST,7,0,0,0,selection)) return false;
  music_picker.importing=true;
  music_picker.requesting=!may_queue;
  return true;
}

static void music_picker_badge(const char* key) {
  if(ui_settings_seen(key)) return;
  ImVec2 lo,hi;
  igGetItemRectMin(&lo);
  igGetItemRectMax(&hi);
  ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,key);
}

static const char* music_picker_discovery(void) {
  if(!ui_settings_seen(music_add_discovery)) return music_add_discovery;
  if(!ui_settings_seen(music_selection_discovery)) return music_selection_discovery;
  if(!ui_settings_seen(music_discover_discovery)) return music_discover_discovery;
  return NULL;
}

static void music_pick_text(const music_pick_track* row,ImVec2 at,float right) {
  if(right<=at.x) return;
  ImDrawList* draw=igGetWindowDrawList();
  const float line=igGetTextLineHeight();
  igRenderTextEllipsis(draw,at,(ImVec2){right,at.y+line},right,row->title,NULL,NULL);
  if(row->author[0]) {
    at.y+=line+2;
    igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[ImGuiCol_TextDisabled]);
    igRenderTextEllipsis(draw,at,(ImVec2){right,at.y+line},right,row->author,NULL,NULL);
    igPopStyleColor(1);
  }
}

static bool music_pick_catalog_row(const music_pick_track* row,bool selected) {
  ImVec2 at,space;
  igGetCursorScreenPos(&at);
  igGetContentRegionAvail(&space);
  const float height=music_track_row_height(), center=at.y+height*.5f;
  const bool hit=igInvisibleButton("##include_track",(ImVec2){space.x,height},ImGuiButtonFlags_EnableNav);
  if(!igIsItemVisible()) return hit;
  ImDrawList* draw=igGetWindowDrawList();
  const bool hovered=igIsItemHovered(0);
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+space.x,at.y+height},
      igGetColorU32_Col(hovered?ImGuiCol_HeaderHovered:selected?ImGuiCol_Header:ImGuiCol_FrameBg,1),8,0);
  const float y=roundf(center), x=at.x+15;
  const ImU32 ink=igGetColorU32_Col(selected?ImGuiCol_CheckMark:ImGuiCol_TextDisabled,1);
  ImDrawList_AddRect(draw,(ImVec2){x-7,y-7},(ImVec2){x+7,y+7},ink,3,0,1);
  if(selected) {
    ImDrawList_AddLine(draw,(ImVec2){x-4,y},(ImVec2){x-1,y+3},ink,1.6f);
    ImDrawList_AddLine(draw,(ImVec2){x-1,y+3},(ImVec2){x+4,y-3},ink,1.6f);
  }
  music_draw_art(row->thumbnail,(ImVec2){at.x+30,center-17},(ImVec2){at.x+90,center+17});
  music_pick_text(row,(ImVec2){at.x+100,at.y+7},at.x+space.x-8);
  if(igIsItemHovered(ImGuiHoveredFlags_DelayNormal)) igSetTooltip("%s",row->title);
  return hit;
}

static bool music_pick_trash(const music_pick_track* row,float side) {
  const bool hit=igButton("##remove_pick",(ImVec2){side,side});
  if(igIsItemVisible()) {
    ImVec2 lo,hi;
    igGetItemRectMin(&lo);
    igGetItemRectMax(&hi);
    const float x=roundf((lo.x+hi.x)*.5f), y=roundf((lo.y+hi.y)*.5f);
    const ImU32 ink=igGetColorU32_Col(ImGuiCol_Text,1);
    ImDrawList* draw=igGetWindowDrawList();
    ImDrawList_AddLine(draw,(ImVec2){x-6,y-4},(ImVec2){x+6,y-4},ink,1.5f);
    ImDrawList_AddRect(draw,(ImVec2){x-2,y-7},(ImVec2){x+2,y-4},ink,1,0,1.25f);
    ImDrawList_AddRect(draw,(ImVec2){x-4,y-4},(ImVec2){x+4,y+6},ink,2,ImDrawFlags_RoundCornersBottom,1.5f);
    ImDrawList_AddLine(draw,(ImVec2){x,y-1},(ImVec2){x,y+3},ink,1);
  }
  if(igIsItemHovered(0)) igSetTooltip("%s\n%s",LocalizeText("TEXT_MUSIC_REMOVE"),row->title);
  return hit;
}

static void music_selected_panel(float width,float height) {
  igBeginGroup();
  igTextUnformatted(LocalizeText("TEXT_MUSIC_SELECTED_SONGS"),NULL);
  music_picker_badge(music_selection_discovery);
  const float header=igGetTextLineHeightWithSpacing();
  ui_social_begin_child("##music_selected",(ImVec2){width,fmaxf(1,height-header)},ImGuiChildFlags_Borders,0);
  if(!music_picker.selected_count)
    igTextDisabled("%s",LocalizeText("TEXT_MUSIC_NO_SELECTION"));
  int remove=-1;
  for(int i=0;i<music_picker.selected_count;i++) {
    const music_pick_track* row=&music_picker.selected[i];
    igPushID_Str(row->url);
    ImVec2 at,space;
    igGetCursorScreenPos(&at);
    igGetContentRegionAvail(&space);
    const float row_height=music_track_row_height(), side=igGetFrameHeight();
    igDummy((ImVec2){space.x,row_height});
    if(igIsItemVisible()) {
      ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+space.x,at.y+row_height},
          igGetColorU32_Col(ImGuiCol_FrameBg,1),8,0);
      music_pick_text(row,(ImVec2){at.x+8,at.y+7},at.x+space.x-side-14);
      igSameLine(0,0);
      igSetCursorScreenPos((ImVec2){at.x+space.x-side-6,at.y+(row_height-side)*.5f});
      if(music_pick_trash(row,side)) remove=i;
    }
    igPopID();
  }
  if(remove>=0) music_pick_remove(remove);
  igEndChild();
  igEndGroup();
}

static void music_catalog_panel(float width,float height) {
  const unsigned source=music_picker.source;
  const bool loading=music_picker_loading();
  const bool more=source==MUSIC_SOURCE_TOP&&music_picker.more;
  if(source!=MUSIC_SOURCE_CUSTOM && !music_picker.loaded[source] && !music_picker.started[source] && !loading)
    music_picker_fetch(source,NULL);
  const bool refresh=source==MUSIC_SOURCE_DISCOVER && music_picker.started[source];
  igBeginGroup();
  if(source==MUSIC_SOURCE_CUSTOM) {
    ImVec2 label;
    igCalcTextSize(&label,LocalizeText("TEXT_MUSIC_LOAD"),NULL,false,0);
    const float load_width=label.x+2*igGetStyle()->FramePadding.x+6;
    igSetNextItemWidth(fmaxf(1,width-load_width));
    const bool enter=igInputTextWithHint("##music_link",LocalizeText("TEXT_MUSIC_LINK"),music_ui.link,sizeof(music_ui.link),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
    igSameLine(0,6);
    igBeginDisabled(loading||!music_ui.link[0]);
    const bool load=music_button("TEXT_MUSIC_LOAD");
    igEndDisabled();
    if((load||enter) && !loading) music_load_custom();
  }
  igPushID_Int((int)source);
  const int control_rows=(source==MUSIC_SOURCE_CUSTOM)+(more||refresh);
  ui_social_begin_child("##music_preview",(ImVec2){width,fmaxf(1,height-control_rows*igGetFrameHeightWithSpacing())},ImGuiChildFlags_Borders,0);
  if(music_picker_loading()) igTextDisabled("%s",LocalizeText("TEXT_MUSIC_LOADING"));
  if(music_picker.loaded[source] && !music_picker.count[source])
    igTextDisabled("%s",LocalizeText("TEXT_MUSIC_NO_TRACKS"));
  for(int i=0;i<music_picker.count[source];i++) {
    const music_pick_track* row=&music_picker.tracks[source][i];
    const int index=music_pick_index(row->url);
    igPushID_Int(i);
    if(music_pick_catalog_row(row,index>=0)) {
      if(index>=0) music_pick_remove(index);
      else if(music_picker.selected_count<MUSIC_PICK_LIMIT) music_picker.selected[music_picker.selected_count++]=*row;
      else show_toast(LocalizeText("TEXT_MUSIC_SELECTION_LIMIT"),true);
    }
    igPopID();
  }
  igEndChild();
  igPopID();
  if(more||refresh) {
    igBeginDisabled(music_picker_loading());
    if(music_button(more?"TEXT_MUSIC_LOAD_MORE":"TEXT_MUSIC_DISCOVER_REFRESH")) music_picker_fetch(source,NULL);
    igEndDisabled();
  }
  igEndGroup();
}

static void music_add_popup(bool may_queue,const char* popup) {
  const ImGuiViewport* view=igGetMainViewport();
  igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},
      ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){fminf(960,view->WorkSize.x-24),fminf(650,view->WorkSize.y-24)},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,12}));
  if(igBeginPopupModal(popup,NULL,ImGuiWindowFlags_NoSavedSettings)) {
    const char* labels[MUSIC_SOURCE_COUNT]={"TEXT_MUSIC_CUSTOM_URL","TEXT_MUSIC_TOP_SONGS","TEXT_MUSIC_DEVELOPERS_CHOICE","TEXT_MUSIC_DISCOVER"};
    igBeginDisabled(music_picker.importing);
    ImVec2 tabs_at,tabs_area;
    igGetCursorScreenPos(&tabs_at);
    igGetContentRegionAvail(&tabs_area);
    if(igBeginTabBar("##music_sources",ImGuiTabBarFlags_FittingPolicyScroll)) {
      for(unsigned source=0;source<MUSIC_SOURCE_COUNT;source++) {
        const char* key=source==MUSIC_SOURCE_DISCOVER?music_discover_discovery:
            source==MUSIC_SOURCE_CHOICES?music_choices_discovery:NULL;
        const bool fresh=key && !ui_settings_seen(key);
        const float badge_width=fresh?ui_settings_new_bubble_width():0;
        if(fresh) {
          ImVec2 label_size;
          igCalcTextSize(&label_size,LocalizeText(labels[source]),NULL,false,0);
          igSetNextItemWidth(label_size.x+2*igGetStyle()->FramePadding.x+badge_width+6);
        }
        const bool open=igBeginTabItem(LocalizeLabel(labels[source]),NULL,0);
        if(fresh && igIsItemVisible()) {
          ImVec2 lo,hi;
          igGetItemRectMin(&lo);
          igGetItemRectMax(&hi);
          const float x=hi.x-badge_width-igGetStyle()->FramePadding.x;
          if(x>=tabs_at.x && hi.x<=tabs_at.x+tabs_area.x)
            ui_settings_new_bubble_for(x,lo.y,hi.y-lo.y,key);
        }
        if(open) {
          if(music_picker.source!=source && !music_picker.loaded[source] && !music_picker_loading())
            music_picker.started[source]=false;
          music_picker.source=source;
          igEndTabItem();
        }
      }
      igEndTabBar();
    }
    const float gap=10, spacing=igGetStyle()->ItemSpacing.y;
    ImVec2 area;
    igGetContentRegionAvail(&area);
    const bool stacked=area.x<540;
    const float height=fmaxf(1,area.y-igGetFrameHeightWithSpacing());
    const float catalog_height=stacked?fmaxf(1,(height-spacing)*.58f):height;
    const float selected_width=stacked?area.x:fminf(330,area.x*.36f);
    music_catalog_panel(stacked?area.x:area.x-selected_width-gap,catalog_height);
    if(!stacked) igSameLine(0,gap);
    music_selected_panel(selected_width,stacked?fmaxf(1,height-catalog_height-spacing):height);
    igEndDisabled();

    const float padding=2*igGetStyle()->FramePadding.x;
    ImVec2 ok,cancel;
    const char* confirm=may_queue?"TEXT_MUSIC_IMPORT_OK":"TEXT_MUSIC_SEND_REQUEST";
    igCalcTextSize(&ok,LocalizeText(confirm),NULL,false,0);
    igCalcTextSize(&cancel,LocalizeText("TEXT_CANCEL_19766ED6"),NULL,false,0);
    const float ok_width=fmaxf(80,ok.x+padding),cancel_width=fmaxf(80,cancel.x+padding);
    igGetContentRegionAvail(&area);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(area.x-ok_width-cancel_width-gap)*.5f));
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.14f,.47f,.27f,1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.17f,.57f,.34f,1});
    igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.11f,.39f,.23f,1});
    igBeginDisabled(!music_picker.selected_count||music_busy()||music_picker_loading());
    const bool accept=igButton(LocalizeLabel(confirm),(ImVec2){ok_width,0});
    igEndDisabled();
    igPopStyleColor(3);
    if(accept) music_import_picks(may_queue);
    igSameLine(0,gap);
    igBeginDisabled(music_picker.importing);
    const bool cancelled=igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){cancel_width,0});
    igEndDisabled();
    if(cancelled || music_picker.imported) {
      music_picker_reset();
      igCloseCurrentPopup();
    }
    igEndPopup();
  }
  igPopStyleVar(1);
}

static bool music_remove_icon(float size) {
  const bool click=igInvisibleButton("##music_remove",(ImVec2){size,size},0);
  ImVec2 lo;
  igGetItemRectMin(&lo);
  const float x=lo.x+size*.5f,y=lo.y+size*.5f,r=size*.29f;
  const ImU32 ink=igGetColorU32_Vec4((ImVec4){1,igIsItemHovered(0)?.36f:.18f,.23f,1});
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddLine(draw,(ImVec2){x-r,y-r},(ImVec2){x+r,y+r},ink,2);
  ImDrawList_AddLine(draw,(ImVec2){x+r,y-r},(ImVec2){x-r,y+r},ink,2);
  return click;
}

static void music_queue_view(struct mg_str snapshot,bool host) {
  igTextUnformatted(LocalizeText("TEXT_MUSIC_QUEUE"),NULL);
  bool may_queue=host || music_ui.public_queue;
  const bool playlist_controls=music_flag(snapshot,"$.playlistControls");
  const bool can_play=playlist_controls && (host || music_ui.public_room);
  if(host && music_item(snapshot,music_playlist_path(snapshot),0).len) {
    igSameLine(0,12);
    if(music_button("TEXT_MUSIC_CLEAR")) music_command(MUSIC_QUEUE,4,0,0,0,NULL);
  }
  igSameLine(0,12);
  const char* add=may_queue?"TEXT_MUSIC_ADD_MUSIC":"TEXT_MUSIC_REQUEST_SONGS";
  char popup[150];
  snprintf(popup,sizeof(popup),"%s###music_picker",LocalizeText(add));
  if(music_button(add)) {
    music_picker_reset();
    music_picker.room=music_ui.room;
    music_ui.link[0]=0;
    igOpenPopup_Str(popup,0);
  }
  if(!may_queue && igIsItemHovered(0)) igSetTooltip("%s",LocalizeText("TEXT_MUSIC_HOST_QUEUE"));
  const char* picker_new=music_picker_discovery();
  if(picker_new) music_picker_badge(picker_new);
  const unsigned pending=music_id(snapshot,"$.myRequests");
  if(pending) {
    igSameLine(0,picker_new?ui_settings_new_bubble_width()+10:10);
    igAlignTextToFramePadding();
    igTextDisabled(LocalizeText("TEXT_MUSIC_REQUEST_PENDING"),pending);
  }
  music_add_popup(may_queue,popup);
  ui_social_begin_child("##music_queue_scroll",(ImVec2){0,0},ImGuiChildFlags_Borders,0);
  for(int i=0;i<100;i++) {
    struct mg_str track=music_item(snapshot,music_playlist_path(snapshot),i);
    if(!track.len) break;
    unsigned id=music_id(track,"$.id");
    igPushID_Int((int)id);
    const bool active=id && id==music_ui.track;
    const bool up=i>0;
    const bool down=music_item(snapshot,music_playlist_path(snapshot),i+1).len;
    const float side=igGetFrameHeight(), remove_side=fmaxf(12,side*.72f), gap=4;
    const float tools=6+(host?2*(side+gap):0)+(can_play?side+gap:0)+(may_queue?remove_side+gap:0);
    ImVec2 row, space;
    igBeginGroup();
    igGetCursorScreenPos(&row);igGetContentRegionAvail(&space);
    const bool details=music_track_card(track,tools,active,i+1);
    if(i==0 && igIsItemVisible() && !ui_settings_seen("social.music_rooms.track_details")) {
      ImVec2 lo,hi;
      igGetItemRectMin(&lo);igGetItemRectMax(&hi);
      ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-8,lo.y+6,19,"social.music_rooms.track_details");
    }
    float x=row.x+space.x-tools+gap;
    const float y=row.y+music_track_row_height()*.5f;
    if(host) {
      igSetCursorScreenPos((ImVec2){x,y-side*.5f});
      igBeginDisabled(!up);
      if(igArrowButton("##move_up",ImGuiDir_Up)) music_command(MUSIC_QUEUE,playlist_controls?6:3,id,0,playlist_controls?-1:i-1,NULL);
      if(igIsItemHovered(0)) igSetTooltip("%s",LocalizeText("TEXT_MUSIC_UP"));
      igEndDisabled();
      x+=side+gap;
    }
    if(can_play) {
      igSetCursorScreenPos((ImVec2){x,y-side*.5f});
      if(music_icon("##queue_play_now",0xea1c,"TEXT_MUSIC_PLAY_NOW")) music_command(MUSIC_QUEUE,5,id,0,0,NULL);
      if(i==0 && igIsItemVisible() && !ui_settings_seen("social.music_rooms.play_now"))
        ui_settings_new_bubble_for(x+side*.5f,y-side*.6f,14,"social.music_rooms.play_now");
      x+=side+gap;
    }
    if(host) {
      igSetCursorScreenPos((ImVec2){x,y-side*.5f});
      igBeginDisabled(!down);
      if(igArrowButton("##move_down",ImGuiDir_Down)) music_command(MUSIC_QUEUE,playlist_controls?6:3,id,0,playlist_controls?1:i+1,NULL);
      if(igIsItemHovered(0)) igSetTooltip("%s",LocalizeText("TEXT_MUSIC_DOWN"));
      igEndDisabled();
      x+=side+gap;
    }
    if(may_queue) {
      igSetCursorScreenPos((ImVec2){x,y-remove_side*.5f});
      igBeginDisabled(active);
      if(music_remove_icon(remove_side)) music_command(MUSIC_QUEUE,2,id,0,0,NULL);
      if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        igSetTooltip("%s",LocalizeText(active?"TEXT_MUSIC_NOW":"TEXT_MUSIC_REMOVE"));
      igEndDisabled();
    }
    igEndGroup();
    igPopID();
    if(details) { music_ui.detail_track=id; igOpenPopup_Str("##music_track_details",0); }
  }
  music_track_popup(music_find_track(snapshot,music_ui.detail_track),can_play);
  igEndChild();
}
static void music_requests_view(struct mg_str snapshot) {
  int pending=0;
  while(music_item(snapshot,"$.requests",pending).len) pending++;
  igTextDisabled("%s (%d)",LocalizeText("TEXT_MUSIC_REQUESTS"),pending);
  for(int i=0;i<pending;i++) {
    struct mg_str request=music_item(snapshot,"$.requests",i);
    unsigned id=music_id(request,"$.id");
    char requester[100];
    music_text(request,"$.name",requester,sizeof(requester));
    igPushID_Int((int)id);
    igTextUnformatted(requester,NULL);
    for(int j=0;j<24;j++) {
      struct mg_str track=music_item(request,"$.tracks",j);
      if(!track.len) break;
      char title[820];
      music_text(track,"$.title",title,sizeof(title));
      igBullet();
      igTextWrapped("%s",title);
    }
    if(music_button("TEXT_MUSIC_APPROVE")) music_command(MUSIC_REQUEST,2,id,0,0,NULL);
    igSameLine(0,8);
    if(music_button("TEXT_MUSIC_DENY")) music_detail(MUSIC_REQUEST,3,id);
    music_details_popup();
    igPopID();
  }
}

// The bars follow the player's real sound (music_audio.c); without it, or while nothing plays, they rest low.
static void music_visualizer(bool stepped) {
  ImVec2 at, avail;
  igGetCursorScreenPos(&at);
  igGetContentRegionAvail(&avail);
  const float width=fminf(avail.x,500), height=45;
  if(width<35) return;
  igSetCursorScreenPos((ImVec2){at.x+(avail.x-width)*.5f,at.y});
  igGetCursorScreenPos(&at);
  igDummy((ImVec2){width,height});
  static float levels[MUSIC_AUDIO_BANDS];
  static double taken;
  const double now=igGetTime();
  const bool playing=music_ui.track && music_ui.playing;
  // In a game a new picture every 100 ms is plenty.
  if(!stepped || now-taken>=.1 || now<taken) {
    taken=now;
    music_audio_levels(playing?music_player_process():0,levels);
  }
  ImDrawList* draw=igGetWindowDrawList();
  const float pitch=width/MUSIC_AUDIO_BANDS, rest=fmaxf(3,height*.07f);
  const float mid=at.y+height*.5f;
  const ImU32 ink=igGetColorU32_Col(ImGuiCol_SliderGrab,1);
  for(int i=0;i<MUSIC_AUDIO_BANDS;i++) {
    const float bar=fmaxf(rest,height*(playing?levels[i]:0));
    ImDrawList_AddRectFilled(draw,(ImVec2){at.x+i*pitch,mid-bar*.5f},
        (ImVec2){at.x+i*pitch+pitch*.58f,mid+bar*.5f},ink,3,0);
  }
}

static void music_playhead(bool control,bool show_new) {
  const int current=(int)music_position(mg_millis());
  const int maximum=music_ui.duration>0?(int)music_ui.duration:(current>0?current:1);
  if(!music_ui.seek_active) music_ui.seek_ms=current;
  const bool allowed=control && music_ui.track && !music_busy();
  igSetNextItemWidth(-1);
  const ImVec2 padding=igGetStyle()->FramePadding;
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){padding.x,0});
  igPushStyleColor_Vec4(ImGuiCol_FrameBg,(ImVec4){0,0,0,0});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgHovered,(ImVec4){0,0,0,0});
  igPushStyleColor_Vec4(ImGuiCol_FrameBgActive,(ImVec4){0,0,0,0});
  igPushStyleColor_Vec4(ImGuiCol_SliderGrab,(ImVec4){0,0,0,0});
  igPushStyleColor_Vec4(ImGuiCol_SliderGrabActive,(ImVec4){0,0,0,0});
  igBeginDisabled(!allowed || music_ui.duration<=0);
  igSliderInt("##music_playhead",&music_ui.seek_ms,0,maximum,"",ImGuiSliderFlags_AlwaysClamp|ImGuiSliderFlags_NoInput);
  const bool hovered=igIsItemHovered(0);
  if(!control && music_ui.track && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    igSetTooltip("%s",LocalizeText("TEXT_MUSIC_HOST_CONTROLS"));
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  music_ui.seek_active=igIsItemActive();
  if(igIsItemDeactivatedAfterEdit() && allowed)
    music_command(MUSIC_CONTROL,3,music_ui.track,0,music_ui.seek_ms,NULL);
  igEndDisabled();
  igPopStyleColor(5);
  igPopStyleVar(1);
  const float y=(lo.y+hi.y)*.5f, radius=hovered || music_ui.seek_active?5:4;
  const float x=lo.x+radius+(hi.x-lo.x-2*radius)*((float)music_ui.seek_ms/maximum);
  ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,(ImVec2){lo.x,y-2},(ImVec2){hi.x,y+2},igGetColorU32_Col(ImGuiCol_Border,1),2,0);
  ImU32 fill=igGetColorU32_Col(ImGuiCol_SliderGrabActive,1);
  if(music_ui.track) {
    ImDrawList_AddRectFilled(draw,(ImVec2){lo.x,y-2},(ImVec2){x,y+2},fill,2,0);
    ImDrawList_AddCircleFilled(draw,(ImVec2){x,y},radius,fill,16);
  }
  char left[24],right[24],time_label[58];
  music_time_text(left,sizeof(left),music_ui.seek_active?music_ui.seek_ms:current);
  music_time_text(right,sizeof(right),music_ui.duration);
  snprintf(time_label,sizeof(time_label),"%s / %s",left,music_ui.duration>0?right:"–:––");
  ImVec2 row,area,stamp;
  igGetCursorScreenPos(&row);
  igGetContentRegionAvail(&area);
  igCalcTextSize(&stamp,time_label,NULL,false,0);
  igSetCursorScreenPos((ImVec2){row.x+fmaxf(0,(area.x-stamp.x)*.5f),row.y});
  igTextDisabled("%s",time_label);
  igGetCursorScreenPos(&row);
  igGetContentRegionAvail(&area);
  float used=0;
  igBeginGroup();
  if(control) {
    igBeginDisabled(!allowed);
    if(music_step_button(true))
      music_command(MUSIC_CONTROL,8,music_ui.track,0,0,NULL);
    if(show_new && !ui_settings_seen("social.music_rooms.previous_track")) {
      ImVec2 lo,hi;
      igGetItemRectMin(&lo);igGetItemRectMax(&hi);
      ui_settings_new_bubble_for(hi.x-6,lo.y-6,14,"social.music_rooms.previous_track");
    }
    igSameLine(0,4);
    if(music_icon("##music_pause",music_ui.playing?0xea1d:0xea1c,music_ui.playing?"TEXT_MUSIC_PAUSE":"TEXT_MUSIC_PLAY"))
      music_command(MUSIC_CONTROL,music_ui.playing?2:1,music_ui.track,0,0,NULL);
    igSameLine(0,4);
    if(music_step_button(false))
      music_command(MUSIC_CONTROL,4,music_ui.track,0,0,NULL);
    igEndDisabled();
    used=3*(igGetFrameHeight()+4);
  }
  music_volume(row.x+area.x,row.y,area.x-used);
  igEndGroup();
}

static void music_queued_by(struct mg_str track) {
  const unsigned id=music_id(track,"$.queuedBy");
  if(!id) return;
  char handle[80],name[100];
  music_text(track,"$.queuedByHandle",handle,sizeof(handle));
  snprintf(name,sizeof(name),"%s",name_of(social_service_get(&service),id));
  music_profile_link(id,name,handle);
}

static void music_now_playing(struct mg_str snapshot,bool host) {
  ImVec2 at, space;
  igGetCursorScreenPos(&at);
  igGetContentRegionAvail(&space);
  const float side=igGetFrameHeight(), spacing=igGetStyle()->ItemSpacing.x;
  igSetCursorScreenPos((ImVec2){at.x+fmaxf(0,space.x-side-(host?side+spacing:0)),at.y});
  if(music_icon("##music_queue_toggle",0xe9bb,"TEXT_MUSIC_QUEUE")) {
    music_ui.queue_open=!music_ui.queue_open;
    if(music_ui.queue_open) music_ui.requests_open=false;
  }
  const char* key="social.music_rooms.track_details";
  const bool new_details=!ui_settings_seen(key);
  const bool new_choice=music_item(snapshot,"$.choices",0).len && !ui_settings_seen(music_choices_discovery);
  const bool new_play=music_flag(snapshot,"$.playlistControls") && !ui_settings_seen("social.music_rooms.play_now");
  const char* picker_new=music_picker_discovery();
  if(!music_ui.queue_open && (new_details || new_choice || new_play || picker_new)) {
    ImVec2 lo, hi;
    igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    ui_settings_new_bubble_for(hi.x-6,lo.y-5,14,picker_new?picker_new:new_details?key:new_play?"social.music_rooms.play_now":music_choices_discovery);
  }
  if(host) {
    igSameLine(0,spacing);
    if(music_icon("##music_requests_toggle",0xe951,"TEXT_MUSIC_REQUESTS")) {
      music_ui.requests_open=!music_ui.requests_open;
      if(music_ui.requests_open) music_ui.queue_open=false;
    }
    unsigned pending=0;
    while(music_item(snapshot,"$.requests",(int)pending).len) pending++;
    if(pending) {
      ImVec2 hi, lo;
      igGetItemRectMax(&hi);igGetItemRectMin(&lo);
      toolbar_bubble((ImVec2){hi.x-4,lo.y+4},pending);
    }
  }
  igSetCursorScreenPos(at);
  const float width=fmaxf(1,space.x-(side+spacing)*(host?2:1));
  struct mg_str track=mg_json_get_tok(snapshot,"$.playback.track");
  igPushTextWrapPos(igGetCursorPosX()+width);
  if(!music_ui.track) igTextDisabled("%s",LocalizeText("TEXT_MUSIC_NO_TRACK"));
  else {
    char author[500];
    music_text(track,"$.author",author,sizeof(author));
    igTextDisabled("%s",LocalizeText("TEXT_MUSIC_NOW"));
    const unsigned requester=music_id(track,"$.queuedBy");
    ImVec2 now_label;
    igGetItemRectSize(&now_label);
    const float left=fmaxf(1,width-now_label.x-5);
    if(requester) {
      char handle[80], byline[120];
      music_text(track,"$.queuedByHandle",handle,sizeof(handle));
      snprintf(byline,sizeof(byline),"· %s%s",handle[0]?"@":"",handle[0]?handle:name_of(social_service_get(&service),requester));
      ImVec2 label;
      igCalcTextSize(&label,byline,NULL,false,0);
      const bool inline_byline=left>label.x+90;
      igSameLine(0,5);
      music_track_link(music_ui.title,music_ui.track,inline_byline?left-label.x-12:left);
      if(inline_byline) {
        igSameLine(0,5);
        igTextDisabled("·");
        igSameLine(0,5);
      }
      music_queued_by(track);
    } else {
      igSameLine(0,5);
      music_track_link(music_ui.title,music_ui.track,left);
    }
    if(author[0]) igTextDisabled("%s",author);
  }
  igPopTextWrapPos();
  ImVec2 cursor;
  igGetCursorScreenPos(&cursor);
  igSetCursorScreenPos((ImVec2){at.x,fmaxf(cursor.y,at.y+side+spacing)});
  music_visualizer(false);
  music_playhead(host||music_ui.public_room,true);
  igBeginDisabled(music_busy());
  if(music_ui.track && !host && music_button("TEXT_MUSIC_REPORT_TRACK")) music_detail(MUSIC_CHAT,4,music_ui.track);
  music_details_popup();
  igEndDisabled();
  music_track_popup(music_find_track(snapshot,music_ui.detail_track),
      music_flag(snapshot,"$.playlistControls") && (host || music_ui.public_room));
#ifdef __ANDROID__
  // No WebView2 on a phone: the room's chat and list work, the music plays on PC.
  igTextWrapped("%s",LocalizeText("TEXT_MUSIC_PLAYER_PHONE"));
#else
  if(music_player_failed()) igTextWrapped("%s",LocalizeText("TEXT_MUSIC_PLAYER_ERROR"));
#endif
}

static void music_listeners_view(struct mg_str snapshot,const social_snapshot* d,unsigned host_id,bool moderate) {
  for(int i=0;i<100;i++) {
    struct mg_str member=music_item(snapshot,"$.members",i);
    if(!member.len) break;
    unsigned id=music_id(member,"$.id");
    const social_profile* player=social_get_profile(d,id);
    social_profile fallback={.id=id};
    if(!player) {
      music_text(member,"$.name",fallback.name,sizeof(fallback.name));
      music_text(member,"$.handle",fallback.handle,sizeof(fallback.handle));
      player=&fallback;
    }
    igPushID_Int((int)id);
    const bool actions=moderate && id!=d->self_id;
    const float gap=8, kick=action_width(LocalizeText("TEXT_MUSIC_KICK")), ban=action_width(LocalizeText("TEXT_MUSIC_BAN"));
    const float controls=kick+ban+gap;
    ImVec2 at, area;
    igGetCursorScreenPos(&at);
    igGetContentRegionAvail(&area);
    member_controls_width=actions?controls+gap:0;
    if(player==&fallback) member_card_name=fallback.name;
    if(user_card_base(d,player,id==host_id?LocalizeText("TEXT_MUSIC_HOST"):NULL,NULL,0)) open_profile(id);
    if(player==&fallback) member_card_name=NULL;
    member_controls_width=0;
    if(actions) {
      ImVec2 next;
      igGetCursorScreenPos(&next);
      igSetCursorScreenPos((ImVec2){at.x+area.x-controls-gap,
          at.y+(fmaxf(54,igGetFontSize()*2+18)-igGetFrameHeight())*.5f});
      igBeginDisabled(music_busy());
      if(music_button("TEXT_MUSIC_KICK")) music_command(MUSIC_MODERATE,1,0,id,0,NULL);
      igSameLine(0,gap);
      if(music_button("TEXT_MUSIC_BAN")) music_command(MUSIC_MODERATE,2,0,id,0,NULL);
      igEndDisabled();
      // ImGui 1.92 asserts (abort) on a bare SetCursorScreenPos at EndChild, so close it with a Dummy.
      igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){igGetStyle()->ItemSpacing.x,4});
      igSetCursorScreenPos((ImVec2){next.x,next.y-4});
      igDummy((ImVec2){0,0});
      igPopStyleVar(1);
    }
    igPopID();
  }
}

static void music_room_tabs(struct mg_str snapshot,unsigned listeners) {
  const char* labels[]={LocalizeText("TEXT_MUSIC_PLAYER_TAB"),LocalizeText("TEXT_MUSIC_CHAT_TAB"),NULL};
  char count[120];
  snprintf(count,sizeof(count),"%s (%u)",LocalizeText("TEXT_MUSIC_LISTENERS"),listeners);
  labels[2]=count;
  ImVec2 space;
  igGetContentRegionAvail(&space);
  float total=12+6*igGetStyle()->FramePadding.x;
  for(unsigned i=0;i<3;i++) {
    ImVec2 label;
    igCalcTextSize(&label,labels[i],NULL,false,0);
    total+=label.x;
  }
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(space.x-total)*.5f));
  for(unsigned i=0;i<3;i++) {
    if(i) igSameLine(0,6);
    char button[155];
    snprintf(button,sizeof(button),"%s###music_tab_%u",labels[i],i);
    bool selected=i==music_ui.tab;
    if(selected) igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_HeaderActive]);
    if(igButton(button,(ImVec2){0,0})) {
      music_ui.seek_active=false;
      music_ui.tab=i;
      if(i==0) {
        music_ui.queue_open=true;
        music_ui.requests_open=false;
      }
    }
    if(selected) igPopStyleColor(1);
    const char* picker_new=music_picker_discovery();
    const char* discovery=i==0?(picker_new?picker_new:
        (music_ui.host==ui_social_self_id() || music_ui.public_room) && !ui_settings_seen("social.music_rooms.previous_track")?
        "social.music_rooms.previous_track":
        !ui_settings_seen("social.music_rooms.track_details")?
        "social.music_rooms.track_details":music_flag(snapshot,"$.playlistControls")&&!ui_settings_seen("social.music_rooms.play_now")?
        "social.music_rooms.play_now":music_item(snapshot,"$.choices",0).len?"social.music_rooms.developers_choice":NULL):
        i==1?(!ui_settings_seen("social.music_rooms.chat_actions")?"social.music_rooms.chat_actions":
        !ui_settings_seen("social.music_rooms.chat_stickers")?"social.music_rooms.chat_stickers":
        (music_flag(snapshot,"$.chatImages") || music_flag(snapshot,"$.chatVoice"))?"social.music_rooms.chat_media":NULL):NULL;
    if(i==1 && music_ui.tab!=1 && music_ui.chat_unread) tab_bubble(music_ui.chat_unread);
    else if(discovery && music_ui.tab!=i && !ui_settings_seen(discovery)) {
      ImVec2 lo,hi;
      igGetItemRectMin(&lo);igGetItemRectMax(&hi);
      ui_settings_new_bubble_for(hi.x-5,lo.y-5,14,discovery);
    }
  }
}

static void music_room_page(const social_snapshot* d) {
  struct mg_str snapshot=mg_str(music_ui.snapshot?music_ui.snapshot:"");
  unsigned self=d->self_id;
  const social_profile* me=social_get_profile(d,self);
  const bool staff=me && me->community_role>0;
  const bool host=music_ui.host==self;
  igSpacing();
  igSeparator();
  igSpacing();
  if(!music_rooms_active()) { music_directory(d,staff); return; }
  char name[160];
  music_text(snapshot,"$.room.name",name,sizeof(name));
  if(host) {
    ImVec2 at, room;
    igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
    const float side=igGetFrameHeight();
    igSetCursorScreenPos((ImVec2){at.x+room.x-side,at.y});
    if(icon_button("##music_room_settings",0xe994,side)) igOpenPopup_Str("##music_settings",0);
    if(igIsItemHovered(0)) igSetTooltip("%s",LocalizeText("TEXT_MUSIC_SETTINGS"));
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,8}));
    if(igBeginPopup("##music_settings",0)) {
      bool public_room=music_ui.public_room, public_queue=music_ui.public_queue;
      igBeginDisabled(music_busy());
      if(music_room_options(&public_room,&public_queue)) music_command(MUSIC_SETTINGS,(public_room?1:0)|(public_queue?2:0),0,0,0,NULL);
      igEndDisabled();igEndPopup();
    }
    igPopStyleVar(1);
    igSetCursorScreenPos(at);
    igPushTextWrapPos(igGetCursorPosX()+fmaxf(1,room.x-side-8));
    igTextUnformatted(name,NULL);
    igPopTextWrapPos();
  } else igTextWrapped("%s",name);
  music_room_byline(mg_json_get_tok(snapshot,"$.room"));
  music_modes(mg_json_get_tok(snapshot,"$.room"));
  igSameLine(0,8);
  music_invite_button();
  if(!host) {
    igSameLine(0,8);
    if(music_button("TEXT_MUSIC_REPORT_ROOM")) music_detail(MUSIC_CHAT,3,0);
    music_details_popup();
  }
  music_room_tabs(snapshot,music_id(snapshot,"$.room.listeners"));
  igPushID_Int((int)music_ui.tab);
  const float footer=igGetFrameHeightWithSpacing();
  if(music_ui.tab==1) music_chat_view(snapshot,host,staff,self,footer);
  else {
    if(ui_social_begin_child("##music_tab_contents",(ImVec2){0,-footer},ImGuiChildFlags_Borders,0)) {
      if(music_ui.tab==0) {
        music_now_playing(snapshot,host);
        igSpacing();
        if(music_ui.queue_open) music_queue_view(snapshot,host);
        if(host && music_ui.requests_open) {
          igBeginDisabled(music_busy());
          music_requests_view(snapshot);
          igEndDisabled();
        }
      } else music_listeners_view(snapshot,d,music_ui.host,host);
    }
    igEndChild();
  }
  igPopID();
  music_center_button("TEXT_MUSIC_LEAVE");
  music_red();
  igBeginDisabled(music_busy());
  if(music_button("TEXT_MUSIC_LEAVE")) music_command(host?MUSIC_CLOSE:MUSIC_JOIN,0,0,0,0,NULL);
  igEndDisabled();
  igPopStyleColor(3);
}

static void music_mini(tenv* env) {
  if(!music_rooms_active()) return;
  const bool in_game=env->usr->gdata.curr_screen==PLAYING && env->usr->gdata.conn==CONNECTED;
  if(social_open && social_page==7 && social_window_frame==igGetFrameCount()) return;
  const double now=igGetTime();
  if(in_game && !music_ui.mini_in_game) music_ui.mini_activity=now;
  music_ui.mini_in_game=in_game;
  // Faded out in a game, the player takes no mouse input at all (hovering it or boosting over it goes to the
  // game); only a click on where it is brings it back.
  if(in_game && music_ui.mini_faded && igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)) {
    ImVec2 mouse=igGetIO_Nil()->MousePos;
    if(mouse.x>=music_ui.mini_min.x && mouse.x<music_ui.mini_max.x && mouse.y>=music_ui.mini_min.y && mouse.y<music_ui.mini_max.y)
      music_ui.mini_activity=now;
  }
  music_ui.mini_faded=in_game && now-music_ui.mini_activity>3;
  const float alpha=in_game ? 1.f-.88f*fminf(1,fmaxf(0,(float)(now-music_ui.mini_activity-3)*4)) : 1.f;

  // What the player shows is read from the room's snapshot at most every 100 ms: each read scans the JSON.
  struct mg_str snapshot=mg_str(music_ui.snapshot?music_ui.snapshot:"");
  static struct { double at; const char* snapshot; char title[250], thumbnail[512], queued_handle[80]; unsigned queued; } mini;
  if(now-mini.at>=.1 || now<mini.at || mini.snapshot!=music_ui.snapshot) {
    mini.at=now; mini.snapshot=music_ui.snapshot;
    char handle[90], owner[100];
    music_text(snapshot,"$.room.hostHandle",handle,sizeof(handle));
    if(handle[0]) snprintf(owner,sizeof(owner),"@%s",handle);
    else music_text(snapshot,"$.room.hostName",owner,sizeof(owner));
    const char* args[]={owner};
    LocalizeServerText(mini.title,sizeof(mini.title),"TEXT_MUSIC_OWNER_ROOM",args,1);
    struct mg_str track=mg_json_get_tok(snapshot,"$.playback.track");
    music_text(track,"$.thumbnail",mini.thumbnail,sizeof(mini.thumbnail));
    mini.queued=music_id(track,"$.queuedBy");
    music_text(track,"$.queuedByHandle",mini.queued_handle,sizeof(mini.queued_handle));
  }
  char label[280];
  snprintf(label,sizeof(label),"%s###%s",mini.title,in_game?"music_mini_game":"music_mini");
  const bool host=music_ui.host==ui_social_self_id();
  ImGuiViewport* viewport=igGetMainViewport();
  const float width=265;
  ImVec2 start={viewport->WorkPos.x+viewport->WorkSize.x-width-15,viewport->WorkPos.y+85};
  if(in_game) {
    float board_x,board_y;
    if(ui_overlay_top10_anchor(&board_x,&board_y)) start=(ImVec2){board_x-width-12,board_y};
    else start=(ImVec2){start.x-igGetFontSize()*24,viewport->WorkPos.y+8};
  }
  start.x=fmaxf(viewport->WorkPos.x+8,start.x);
  start.y=fmaxf(viewport->WorkPos.y+8,start.y);
  // In a game it follows the top ten (window resizes too) until the player drags it somewhere. The move id is
  // last frame's, so the drag is caught before this frame's position would undo it.
  if(in_game && music_ui.mini_move_id && igGetActiveID()==music_ui.mini_move_id) music_ui.mini_moved=true;
  igSetNextWindowPos(start,in_game && !music_ui.mini_moved?ImGuiCond_Always:ImGuiCond_FirstUseEver,(ImVec2){0,0});
  igSetNextWindowSize((ImVec2){width,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,8}));
  igPushStyleVar_Float(ImGuiStyleVar_Alpha,alpha*igGetStyle()->Alpha);
  if(igBegin(label,NULL,ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_AlwaysAutoResize|
      ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoNav|(music_ui.mini_faded?ImGuiWindowFlags_NoInputs:0))) {
    if(in_game) music_ui.mini_move_id=igGetID_Str("#MOVE");
    if(music_ui.track) {
      ImVec2 at;
      igGetCursorScreenPos(&at);
      music_draw_art(mini.thumbnail,at,(ImVec2){at.x+44,at.y+32});
      igDummy((ImVec2){44,32});
      igSameLine(0,8);
      ImVec2 area;
      igGetContentRegionAvail(&area);
      music_track_link(music_ui.title,music_ui.track,area.x);
      if(mini.queued) {
        char name[100];
        snprintf(name,sizeof(name),"%s",name_of(social_service_get(&service),mini.queued));
        music_profile_link(mini.queued,name,mini.queued_handle);
      }
      music_track_popup(music_find_track(snapshot,music_ui.detail_track),false);
    }
    music_visualizer(in_game);
    if(music_ui.track) music_playhead(host||music_ui.public_room,false);
    else music_playhead(false,false);
    music_center_button("TEXT_MUSIC_LEAVE");
    music_red();
    igBeginDisabled(music_busy());
    if(music_button("TEXT_MUSIC_LEAVE")) music_command(host?MUSIC_CLOSE:MUSIC_JOIN,0,0,0,0,NULL);
    igEndDisabled();
    igPopStyleColor(3);
  }
  // Shown, hovering or using it keeps it from fading; once faded only a click brings it back (above).
  if(in_game && !music_ui.mini_faded && (igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) ||
      (igIsWindowFocused(ImGuiFocusedFlags_None) && igIsMouseDown_Nil(ImGuiMouseButton_Left))))
    music_ui.mini_activity=now;
  {ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);music_ui.mini_min=pos;music_ui.mini_max=(ImVec2){pos.x+size.x,pos.y+size.y};}
  igEnd();
  igPopStyleVar(2);
}

static void music_sync(void) {
  if(!music_rooms_active()) return;
  uint64_t now=mg_millis();
  if(now<music_ui.next_state || !music_player_ready()) return;
  music_ui.next_state=now+500;
  const int64_t position=music_position(now);
  char track[690]="null";
  if(music_ui.track) {
    char* json=mg_mprintf("{\"id\":%u,\"url\":%m}",music_ui.track,MG_ESC(music_ui.url));
    if(json) snprintf(track,sizeof(track),"%s",json);
    mg_free(json);
  }
  char payload[1300];
  snprintf(payload,sizeof(payload),
      "{\"type\":\"state\",\"track\":%s,\"action\":\"%u/%lld/%lld/%d\",\"position\":%lld,\"playing\":%s,\"host\":%s,\"volume\":%d}",
      track,music_ui.track,(long long)music_ui.at,(long long)music_ui.position,music_ui.playing,
      (long long)position,music_ui.playing?"true":"false",music_ui.host==ui_social_self_id()?"true":"false",
      music_ui.muted?0:music_ui.volume);
  music_player_post(payload);
}

// Invitations (backend music_invites.go). Invite in a room opens a window to send the room to players or share it in
// Global / Regional chat. An invitation is a card at the top of the menus; in a game it is only a slim line that lets
// the mouse through to the game (no hover, no clicks) until it is clicked once.
static const char music_invite_discovery[]="social.music_rooms.invite";
static struct {
  bool open;
  unsigned room, armed, answered[8], shown;
  int answered_next;
  party_candidate_list lists[2]; // Friends, Everyone: party-candidates tab 1 and 2
  char search[2][64];
  double typed[2], armed_at, shown_at;
  social_id sent[64];
  unsigned sent_count;
  ImVec2 line_min, line_max;
} music_invite;

typedef struct {
  unsigned id, room, from;
  int listeners, limit;
  int64_t expires;
  char name[160], title[250], from_name[64], from_handle[40];
} music_invitation;

static void music_note_glyph(ImDrawList* draw,float x,float y,ImU32 ink) {
  ImDrawList_AddLine(draw,(ImVec2){x+6,y+5},(ImVec2){x+6,y+14},ink,2);
  ImDrawList_AddLine(draw,(ImVec2){x+15,y+2},(ImVec2){x+15,y+11},ink,2);
  ImDrawList_AddLine(draw,(ImVec2){x+6,y+5},(ImVec2){x+15,y+2},ink,2.5f);
  ImDrawList_AddCircleFilled(draw,(ImVec2){x+4,y+15},2.8f,ink,12);
  ImDrawList_AddCircleFilled(draw,(ImVec2){x+13,y+12},2.8f,ink,12);
}

static bool music_invite_send(unsigned value,unsigned item,unsigned user,int channel,unsigned reply,const char* toast) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(music_busy()) return false;
  char* body=mg_mprintf("{\"action\":%d,\"team\":%u,\"value\":%u,\"item\":%u,\"user\":%u,\"channel\":%d,\"reply\":%u}",
      SOCIAL_MUSIC_INVITE,music_ui.room,value,item,user,channel,reply);
  if(!body) return false;
  music_ui.command_job=music_http("/v1/command",body);
  mg_free(body);
  if(!music_busy()) return false;
  music_command_toast=toast;
  music_invited_user=value==1?user:0;
  return true;
#else
  (void)value;(void)item;(void)user;(void)channel;(void)reply;(void)toast;
  return false;
#endif
}

// The + menu of Global, Regional and private chats (social_ui.c).
static bool music_share(int channel,social_id user,social_id reply) {
  return music_rooms_active() && music_invite_send(2,0,(unsigned)user,channel,(unsigned)reply,"TEXT_MUSIC_SHARED");
}

static void music_invite_fetch(int list,bool more) {
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  party_candidate_list* l=&music_invite.lists[list];
  if(l->job) return;
  if(!more) { l->count=0; l->more=false; }
  snprintf(l->query,sizeof(l->query),"%s",music_invite.search[list]);
  char q[200]={0},path[320];
  mg_url_encode(l->query,strlen(l->query),q,sizeof(q));
  snprintf(path,sizeof(path),"/v1/party-candidates?tab=%d&from=%d&q=%s",list+1,more?l->count:0,q);
  l->job=music_http(path,NULL);
  l->loaded=true;
  l->failed=!l->job;
#else
  (void)list;(void)more;
#endif
}

static void music_invite_open(void) {
  if(music_invite.room!=music_ui.room) music_invite.sent_count=0;
  music_invite.open=true;
  music_invite.room=music_ui.room;
  for(int i=0;i<2;i++) music_invite.lists[i].loaded=false;
}

static void music_invite_button(void) {
  const bool clicked=music_button("TEXT_MUSIC_INVITE");
  ImVec2 lo,hi;
  igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  if(igIsItemHovered(0)) igSetTooltip("%s",LocalizeText("TEXT_MUSIC_INVITE_TIP"));
  if(!ui_settings_seen(music_invite_discovery))
    ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()*.5f,lo.y-6,12,music_invite_discovery);
  if(clicked) { ui_settings_mark_seen(music_invite_discovery); music_invite_open(); }
}

static void music_invite_sent(unsigned user) {
  if(music_invite.sent_count<64) music_invite.sent[music_invite.sent_count++]=user;
}
static bool music_invite_was_sent(social_id id) {
  for(unsigned i=0;i<music_invite.sent_count;i++) if(music_invite.sent[i]==id) return true;
  return false;
}
static bool music_room_member(social_id id) {
  struct mg_str snapshot=mg_str(music_ui.snapshot?music_ui.snapshot:"");
  for(int i=0;i<100;i++) {
    struct mg_str member=music_item(snapshot,"$.members",i);
    if(!member.len) break;
    if(music_id(member,"$.id")==id) return true;
  }
  return false;
}

static void music_invite_rows(const social_snapshot* d,int list) {
  party_candidate_list* l=&music_invite.lists[list];
  if(!l->loaded) music_invite_fetch(list,false);
  if(!l->count) {
    empty_state(LocalizeText(l->job?"TEXT_PARTY_LOADING":l->failed?"TEXT_PARTY_LOAD_FAILED":list==0?"TEXT_PARTY_NO_FRIENDS":"TEXT_PARTY_NO_PEOPLE"),0);
    return;
  }
  for(int i=0;i<l->count;i++) {
    party_candidate* c=&l->rows[i];
    const bool sent=music_invite_was_sent(c->id), inside=music_room_member(c->id);
    const char* note=LocalizeText(inside?"TEXT_MUSIC_INVITE_INSIDE":c->in_game?"TEXT_PARTY_IN_GAME":c->online?"TEXT_PARTY_ONLINE":"TEXT_PARTY_OFFLINE");
    char fallback[100];
    snprintf(fallback,sizeof(fallback),"%s",c->name[0]?c->name:c->handle);
    const char* button=LocalizeLabel(sent?"TEXT_MUSIC_INVITE_SENT":"TEXT_MUSIC_INVITE_SEND");
    if(party_card(d,c->id,fallback,note,button,true,!sent&&!inside&&!music_busy(),NULL))
      music_invite_send(1,0,(unsigned)c->id,0,0,"TEXT_MUSIC_INVITE_SENT_TOAST");
  }
  if(l->more) {
    igDummy((ImVec2){1,4});
    const char* more=LocalizeLabel("TEXT_PARTY_LOAD_MORE");
    centered_buttons_start(action_width(more));
    igBeginDisabled(l->job!=NULL);
    if(ui_social_theme_button(more,(ImVec2){0,0})) music_invite_fetch(list,true);
    igEndDisabled();
  }
}

static void music_invite_share_tab(void) {
  igDummy((ImVec2){0,4});
  centered_heading(LocalizeText("TEXT_MUSIC_SHARE_HINT"),(ImVec4){.75f,.8f,.86f,1});
  igDummy((ImVec2){0,8});
  const char* global=LocalizeLabel("TEXT_MUSIC_SHARE_GLOBAL");
  const char* regional=LocalizeLabel("TEXT_MUSIC_SHARE_REGIONAL");
  centered_buttons_start(fmaxf(action_width(global),action_width(regional)));
  igBeginDisabled(music_busy());
  if(ui_social_theme_button(global,(ImVec2){fmaxf(action_width(global),action_width(regional)),0}))
    music_invite_send(2,0,0,SOCIAL_GLOBAL,0,"TEXT_MUSIC_SHARED");
  centered_buttons_start(fmaxf(action_width(global),action_width(regional)));
  if(ui_social_theme_button(regional,(ImVec2){fmaxf(action_width(global),action_width(regional)),0}))
    music_invite_send(2,0,0,SOCIAL_REGIONAL,0,"TEXT_MUSIC_SHARED");
  igEndDisabled();
  igDummy((ImVec2){0,6});
  centered_heading(LocalizeText("TEXT_MUSIC_SHARE_DM_HINT"),(ImVec4){.6f,.65f,.72f,1});
}

static void music_invite_window(void) {
  for(int i=0;i<2;i++) party_list_receive(&music_invite.lists[i],music_invite.search[i]);
  if(!music_invite.open) return;
  if(!music_rooms_active() || music_invite.room!=music_ui.room) { music_invite.open=false; return; }
  const social_snapshot* d=social_service_get(&service);
  if(!d->available) return;
  ImGuiViewport* vp=igGetMainViewport();
  const float width=fminf(460,vp->WorkSize.x-32), height=fminf(540,vp->WorkSize.y-48);
  ImGuiStyle saved=ui_social_theme_begin();
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+vp->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){width,height},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
  char title[160];
  snprintf(title,sizeof(title),"%s###music_invite_window",LocalizeText("TEXT_MUSIC_INVITE_TITLE"));
  if(igBegin(title,&music_invite.open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)) {
    ui_social_theme_background();
    char name[160];
    music_text(mg_str(music_ui.snapshot?music_ui.snapshot:""),"$.room.name",name,sizeof(name));
    centered_heading(name,(ImVec4){.9f,.94f,1,1});
    if(igBeginTabBar("##music_invite_tabs",0)) {
      const char* tabs[]={"TEXT_PARTY_TAB_FRIENDS","TEXT_MUSIC_INVITE_EVERYONE","TEXT_MUSIC_INVITE_TAB_CHATS"};
      for(int tab=0;tab<3;tab++) {
        if(!igBeginTabItem(LocalizeLabel(tabs[tab]),NULL,0)) continue;
        if(tab==2) music_invite_share_tab();
        else {
          char id[32];
          snprintf(id,sizeof(id),"##music_invite_search_%d",tab);
          igSetNextItemWidth(-1);
          bool submit=igInputTextWithHint(id,LocalizeText(tab==1?"TEXT_PARTY_SEARCH_ALL":"TEXT_PARTY_SEARCH"),music_invite.search[tab],
              sizeof(music_invite.search[tab]),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
          // Same as the party window: a search runs half a second after typing stops, or at once with Enter.
          if(igIsItemEdited()) music_invite.typed[tab]=igGetTime();
          if(submit || (music_invite.typed[tab] && igGetTime()-music_invite.typed[tab]>=.5)) {
            if(!music_invite.lists[tab].job) { music_invite_fetch(tab,false); music_invite.typed[tab]=0; }
          }
          igDummy((ImVec2){0,2});
          if(ui_social_begin_child("##music_invite_rows",(ImVec2){0,0},0,0)) music_invite_rows(d,tab);
          igEndChild();
        }
        igEndTabItem();
      }
      igEndTabBar();
    }
  }
  igEnd();
  igPopStyleVar(1);
  ui_social_theme_end(saved);
  if(!music_invite.open) for(int i=0;i<2;i++) music_invite.lists[i].loaded=false;
}

static bool music_invitation_answered(unsigned id) {
  for(int i=0;i<8;i++) if(music_invite.answered[i]==id) return true;
  return false;
}
static void music_invitation_answer(unsigned id) {
  music_invite.answered[music_invite.answered_next]=id;
  music_invite.answered_next=(music_invite.answered_next+1)%8;
  music_invite.armed=0;
}

// The newest invitation still waiting, not the room the player is in.
static bool music_waiting_invitation(music_invitation* out) {
  struct mg_str snapshot=mg_str(music_ui.snapshot?music_ui.snapshot:"");
  const int64_t now=(int64_t)time(NULL);
  bool found=false;
  for(int i=0;i<8;i++) {
    struct mg_str item=music_item(snapshot,"$.invites",i);
    if(!item.len) break;
    unsigned id=music_id(item,"$.id"), room=music_id(item,"$.room");
    int64_t expires=mg_json_get_long(item,"$.expires",0);
    if(!id || room==music_ui.room || expires<=now || music_invitation_answered(id)) continue;
    memset(out,0,sizeof(*out));
    out->id=id;out->room=room;out->from=music_id(item,"$.from");out->expires=expires;
    out->listeners=(int)mg_json_get_long(item,"$.listeners",0);
    out->limit=(int)mg_json_get_long(item,"$.limit",0);
    music_text(item,"$.name",out->name,sizeof(out->name));
    music_text(item,"$.title",out->title,sizeof(out->title));
    music_text(item,"$.fromName",out->from_name,sizeof(out->from_name));
    music_text(item,"$.fromHandle",out->from_handle,sizeof(out->from_handle));
    found=true;
  }
  return found;
}

static void music_invitation_buttons(const music_invitation* x) {
  const char* join=LocalizeLabel("TEXT_MUSIC_INVITE_JOIN");
  const char* decline=LocalizeLabel("TEXT_MUSIC_INVITE_DECLINE");
  centered_buttons_start(action_width(join)+action_width(decline)+igGetStyle()->ItemSpacing.x);
  igBeginDisabled(music_busy());
  if(colored_action(join,true) && music_command(MUSIC_JOIN,0,x->room,0,0,NULL)) music_invitation_answer(x->id);
  // Joining another room leaves the one the player hosts, which closes it.
  if(music_rooms_active() && music_ui.host==ui_social_self_id() && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    igSetTooltip("%s",LocalizeText("TEXT_MUSIC_INVITE_HOST_WARN"));
  igSameLine(0,-1);
  if(colored_action(decline,false) && music_invite_send(3,x->id,0,0,0,NULL)) music_invitation_answer(x->id);
  igEndDisabled();
}

// Menus: the inviter's card, the room, what plays, the time left, Join / Decline.
static void music_invitation_card(const social_snapshot* d,const music_invitation* x) {
  ImGuiViewport* vp=igGetMainViewport();
  const float width=fminf(380,vp->WorkSize.x-32);
  ImGuiStyle saved=ui_social_theme_begin();
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+(vp->WorkSize.x-width)*.5f,vp->WorkPos.y+igGetStyle()->WindowPadding.y+igGetTextLineHeightWithSpacing()+8},ImGuiCond_Always,(ImVec2){0,0});
  igSetNextWindowSize((ImVec2){width,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
  if(igBegin("##music_invitation",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoFocusOnAppearing)) {
    ui_social_theme_background();
    centered_heading(LocalizeText("TEXT_MUSIC_INVITATION"),(ImVec4){.9f,.94f,1,1});
    igDummy((ImVec2){0,2});
    party_card(d,x->from,x->from_name,LocalizeText("TEXT_MUSIC_INVITE_NOTE"),NULL,false,true,NULL);
    centered_heading(x->name,(ImVec4){1,1,1,1});
    if(x->title[0]) {
      char playing[300];
      snprintf(playing,sizeof(playing),LocalizeText("TEXT_MUSIC_CARD_PLAYING"),x->title);
      centered_heading(playing,(ImVec4){.75f,.8f,.86f,1});
    }
    char line[120];
    const long left=(long)(x->expires-(int64_t)time(NULL));
    snprintf(line,sizeof(line),LocalizeText("TEXT_MUSIC_INVITE_STATUS"),x->listeners,x->limit,left/60,left%60);
    centered_heading(line,(ImVec4){1,.65f,.25f,1});
    igDummy((ImVec2){0,2});
    music_invitation_buttons(x);
  }
  igEnd();
  igPopStyleVar(1);
  ui_social_theme_end(saved);
}

// In a game: one slim line at the top. Until it is clicked it takes no input at all, so steering or boosting over
// it never answers it; a click arms it for a few seconds and shows Join / Decline.
static void music_invitation_line(const music_invitation* x) {
  const double now=igGetTime();
  if(x->id!=music_invite.shown) { music_invite.shown=x->id; music_invite.shown_at=now; music_invite.armed=0; }
  bool armed=music_invite.armed==x->id;
  if(!armed && igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)) {
    ImVec2 mouse=igGetIO_Nil()->MousePos;
    if(mouse.x>=music_invite.line_min.x && mouse.x<music_invite.line_max.x && mouse.y>=music_invite.line_min.y && mouse.y<music_invite.line_max.y) {
      music_invite.armed=x->id;
      music_invite.armed_at=now;
      armed=true;
    }
  }
  if(armed && now-music_invite.armed_at>5) { music_invite.armed=0; armed=false; }
  const float alpha=armed?1.f:now-music_invite.shown_at<8?.9f:.55f;
  ImGuiViewport* vp=igGetMainViewport();
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+8},ImGuiCond_Always,(ImVec2){.5f,0});
  igSetNextWindowBgAlpha(.75f);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,6}));
  igPushStyleVar_Float(ImGuiStyleVar_Alpha,alpha*igGetStyle()->Alpha);
  igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,8);
  if(igBegin("##music_invitation_line",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize|
      ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoNav|(armed?0:ImGuiWindowFlags_NoInputs))) {
    ImVec2 at;
    igGetCursorScreenPos(&at);
    const float line=igGetFrameHeight();
    music_note_glyph(igGetWindowDrawList(),at.x,at.y+(line-18)*.5f,igGetColorU32_Col(ImGuiCol_Text,1));
    igDummy((ImVec2){18,line});
    igSameLine(0,8);
    char from[64], text[400];
    if(x->from_handle[0]) snprintf(from,sizeof(from),"@%s",x->from_handle);
    else snprintf(from,sizeof(from),"%s",x->from_name);
    snprintf(text,sizeof(text),LocalizeText("TEXT_MUSIC_INVITED_GAME"),from,x->name);
    igAlignTextToFramePadding();
    igTextUnformatted(text,NULL);
    igSameLine(0,10);
    if(armed) {
      if(igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) music_invite.armed_at=now;
      igBeginDisabled(music_busy());
      if(colored_action(LocalizeLabel("TEXT_MUSIC_INVITE_JOIN"),true) && music_command(MUSIC_JOIN,0,x->room,0,0,NULL)) music_invitation_answer(x->id);
      igSameLine(0,-1);
      if(colored_action(LocalizeLabel("TEXT_MUSIC_INVITE_DECLINE"),false) && music_invite_send(3,x->id,0,0,0,NULL)) music_invitation_answer(x->id);
      igEndDisabled();
    } else {
      igAlignTextToFramePadding();
      igTextDisabled("%s",LocalizeText("TEXT_MUSIC_INVITE_CLICK"));
    }
    ImVec2 pos,size;
    igGetWindowPos(&pos);igGetWindowSize(&size);
    music_invite.line_min=pos;
    music_invite.line_max=(ImVec2){pos.x+size.x,pos.y+size.y};
  }
  igEnd();
  igPopStyleVar(4);
}

static void music_invitations(tenv* env) {
  music_invite_window();
  const social_snapshot* d=social_service_get(&service);
  music_invitation x;
  if(!d->available || !music_ui.enabled || !music_waiting_invitation(&x)) { music_invite.armed=0; return; }
  if(env->usr->gdata.curr_screen==PLAYING) { music_invitation_line(&x); return; }
  // One invitation card at a time: a party invitation goes first.
  if(party_waiting_invite(d) && env->usr->gdata.conn==DISCONNECTED) return;
  music_invitation_card(d,&x);
}

// A music room shared in a chat, as it is now, with JOIN.
static void music_chat_card(const social_snapshot* d,const social_message* m) {
  const bool closed=!strcmp(m->music_card.state,"closed"), full=!strcmp(m->music_card.state,"full"), inside=m->music_card.inside;
  igPushID_Int((int)m->id);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,8}));
  ImVec2 room;
  igGetContentRegionAvail(&room);
  ui_social_begin_child("##music_card",(ImVec2){fminf(360,room.x),0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  ImVec2 at;
  igGetCursorScreenPos(&at);
  music_note_glyph(igGetWindowDrawList(),at.x,at.y-2,igGetColorU32_Col(ImGuiCol_TextDisabled,1));
  igSetCursorScreenPos((ImVec2){at.x+24,at.y});
  igTextDisabled("%s",LocalizeText("TEXT_MUSIC_CARD_KIND"));
  igTextWrapped("%s",m->music_card.name);
  const social_profile* host=social_get_profile(d,m->music_card.host);
  char by[120], owner[64];
  if(host) snprintf(owner,sizeof(owner),"@%s",host->handle);
  else if(m->music_card.host_handle[0]) snprintf(owner,sizeof(owner),"@%s",m->music_card.host_handle);
  else snprintf(owner,sizeof(owner),"%s",name_of(d,m->music_card.host));
  const char* args[]={owner};
  LocalizeServerText(by,sizeof(by),"TEXT_MUSIC_OWNER_ROOM",args,1);
  igTextDisabled("%s",by);
  if(!closed && m->music_card.title[0]) {
    char playing[300];
    snprintf(playing,sizeof(playing),LocalizeText("TEXT_MUSIC_CARD_PLAYING"),m->music_card.title);
    igTextWrapped("%s",playing);
  }
  char count[96];
  if(closed) snprintf(count,sizeof(count),"%s",LocalizeText("TEXT_MUSIC_CARD_CLOSED"));
  else if(full) snprintf(count,sizeof(count),"%s",LocalizeText("TEXT_MUSIC_CARD_FULL"));
  else snprintf(count,sizeof(count),LocalizeText("TEXT_MUSIC_CARD_COUNT"),m->music_card.listeners,m->music_card.limit);
  igTextColored(closed||full?(ImVec4){1,.45f,.45f,1}:(ImVec4){.75f,.85f,.95f,1},"%s",count);
  igDummy((ImVec2){0,2});
  igBeginDisabled(closed||full||inside||music_busy());
  if(colored_action(LocalizeLabel(inside?"TEXT_MUSIC_CARD_INSIDE":"TEXT_MUSIC_INVITE_JOIN"),true))
    music_command(MUSIC_JOIN,0,(unsigned)m->music_card.id,0,0,NULL);
  igEndDisabled();
  igEndChild();
  igPopStyleVar(1);
  igPopStyleColor(1);
  igPopID();
}
