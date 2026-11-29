// Shared game configs and skins in chats (backend config_cards.go, NEXT_FEATURE_SET.md C5 and C16, 2026-11-23).
//
// The chat's + menu has Share Config (VIP members: one of their own saved presets, never the game's; a popup first
// lists, with red crosses, what is not shared) and Share Skin (anyone: a skin of My Skins or the one worn). A config
// goes out as the game's preset data with everything personal set back to the defaults (settings_preset_shareable);
// the server keeps it once by its hash, so the same unchanged preset is uploaded once (shared_config_known). A shared
// config shows as a card with Save (a preset of the player's own) and Preview (the settings preview, nothing saved);
// a skin as a card with its preview, Load in Editor and Copy Code.

#define SHARE_KNOWN_FILE "shared_configs.txt"
#define SHARE_KNOWN_MAX 64
static int share_kind; // 0 none, 1 config, 2 skin
static social_channel share_channel; static social_id share_target, share_reply; static uint64_t share_chat;
static int share_preset = -1; static char share_name[49];
static char share_skin_name[64], share_skin_code[256]; static int share_skin_default = -1, share_skin_accessory = -1;
// Where the skin comes from (a dropdown at the top, 2026-11-23): the one worn, the player's Skin Repository skins, the
// saved ones (My Skins) or the recent ones; the picked row of that list, and a repository skin's id (its card then
// carries the repository item, backend skin_card_users.go).
enum { SHARE_SKIN_CURRENT, SHARE_SKIN_PUBLISHED, SHARE_SKIN_SAVED, SHARE_SKIN_RECENT, SHARE_SKIN_SOURCES };
static int share_skin_source, share_skin_pick = -1; static social_id share_skin_item; static int share_open_frame;
#define SHARE_POPUP_WIDTH 460
static char share_known[SHARE_KNOWN_MAX][65]; static int share_known_count; static bool share_known_loaded;
static char share_pending_hash[65];

// The hashes the server was sent the settings of (kept in the player's folder): those are shared by hash alone.
static void share_known_load(void){
  if(share_known_loaded)return;share_known_loaded=true;FILE* f=userdata_fopen(SHARE_KNOWN_FILE,"r");if(!f)return;
  char line[80];while(share_known_count<SHARE_KNOWN_MAX&&fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n")]=0;if(strlen(line)==64)snprintf(share_known[share_known_count++],65,"%s",line);}
  fclose(f);
}
static bool share_known_has(const char* hash){share_known_load();for(int i=0;i<share_known_count;i++)if(!strcmp(share_known[i],hash))return true;return false;}
static void share_known_save(void){FILE* f=userdata_fopen(SHARE_KNOWN_FILE,"w");if(!f)return;for(int i=0;i<share_known_count;i++)fprintf(f,"%s\n",share_known[i]);fclose(f);}
static void share_known_set(const char* hash,bool known){
  share_known_load();int at=-1;for(int i=0;i<share_known_count;i++)if(!strcmp(share_known[i],hash))at=i;
  if(known&&at<0){if(share_known_count==SHARE_KNOWN_MAX){memmove(share_known[0],share_known[1],sizeof(share_known[0])*(SHARE_KNOWN_MAX-1));share_known_count--;}snprintf(share_known[share_known_count++],65,"%s",hash);}
  if(!known&&at>=0){memmove(share_known[at],share_known[at+1],sizeof(share_known[0])*(size_t)(share_known_count-at-1));share_known_count--;}
  share_known_save();
}
// The server answers this when it no longer keeps a config sent by hash alone: it is sent whole the next time.
static void share_known_check_error(void){
  if(share_pending_hash[0]&&strstr(service.error,"share it again")){share_known_set(share_pending_hash,false);share_pending_hash[0]=0;}
}

// The JSON the server keeps (backend normalizeSharedConfig, preset form), exactly as it spells it, and its hash.
static char* share_config_json(const user_settings* s,char hash[65]){
  size_t room=(sizeof(*s)+2)/3*4+8;char* b64=malloc(room);if(!b64)return NULL;
  size_t n=mg_base64_encode((const unsigned char*)s,sizeof(*s),b64,room);b64[n]=0;
  char* json=mg_mprintf("{\"data\":\"%s\",\"format\":\"vlither-preset-1\",\"size\":%u}",b64,(unsigned)sizeof(*s));free(b64);
  if(!json)return NULL;
  mg_sha256_ctx ctx;unsigned char digest[32];mg_sha256_init(&ctx);mg_sha256_update(&ctx,(const unsigned char*)json,strlen(json));mg_sha256_final(digest,&ctx);
  for(int i=0;i<32;i++)snprintf(hash+i*2,3,"%02x",digest[i]);
  return json;
}

static void share_open(int kind,social_channel channel,social_id target,social_id reply,uint64_t chat){
  share_kind=kind;share_channel=channel;share_target=target;share_reply=reply;share_chat=chat;share_preset=-1;share_name[0]=0;
  share_skin_name[0]=share_skin_code[0]=0;share_skin_default=-1;share_skin_accessory=-1;share_skin_source=SHARE_SKIN_CURRENT;share_skin_pick=-1;share_skin_item=0;
  share_open_frame=igGetCurrentContext()?igGetFrameCount():0;settings_presets_refresh();
}
static void share_config_send(void){
  if(!social_env||share_preset<0)return;user_settings* clean=malloc(sizeof(user_settings));if(!clean)return;
  if(!settings_preset_shareable(share_preset,clean)){free(clean);show_toast(LocalizeText("TEXT_SHARE_CONFIG_FAILED"),true);return;}
  char hash[65];char* json=share_config_json(clean,hash);free(clean);if(!json)return;
  bool known=share_known_has(hash);char name[49];snprintf(name,sizeof(name),"%s",share_name[0]?share_name:settings_preset_name(share_preset));
  snprintf(share_pending_hash,sizeof(share_pending_hash),"%s",hash);
  if(send_chat_command((social_command){.action=SOCIAL_SHARE_CONFIG,.channel=share_channel,.user_id=share_target,.team_id=share_target,.reply_id=share_reply,.text=name,.code=hash,.asset=known?NULL:json})){
    share_known_set(hash,true);share_kind=0;}
  mg_free(json);
}
static void share_skin_send(void){
  if(!social_env)return;const user_settings* u=&social_env->usr->usrs;
  bool worn=share_skin_source==SHARE_SKIN_CURRENT;const char* code=worn?(u->custom_skin?u->skin_code:""):share_skin_code;
  if(!code[0]){show_toast(LocalizeText("TEXT_SHARE_SKIN_DEFAULT"),true);return;}
  int accessory=worn?(u->accessory<NUM_ACCESSORIES?u->accessory:-1):share_skin_accessory;
  char name[49];snprintf(name,sizeof(name),"%s",share_name[0]?share_name:worn?LocalizeText("TEXT_SHARE_SKIN_WORN"):share_skin_name);
  // A repository skin goes as its item (item_id; an older server shares the code alone).
  social_id item=share_skin_source==SHARE_SKIN_PUBLISHED?share_skin_item:0;
  if(send_chat_command((social_command){.action=SOCIAL_SHARE_SKIN,.channel=share_channel,.user_id=share_target,.team_id=share_target,.reply_id=share_reply,.item_id=item,.text=name,.asset=code,.value=accessory>=0?accessory:0}))share_kind=0;
}

// One row of the skin list: its name; picking it fills the code, name and accessory.
static void share_skin_row(int index,const char* name,const char* code,int accessory,social_id item){
  igPushID_Int(index);bool picked=share_skin_pick==index;
  if(igSelectable_Bool(name[0]?name:"?",picked,0,(ImVec2){0,0})){share_skin_pick=index;share_skin_item=item;share_skin_accessory=accessory;
    snprintf(share_skin_code,sizeof(share_skin_code),"%s",code);snprintf(share_skin_name,sizeof(share_skin_name),"%s",name);snprintf(share_name,sizeof(share_name),"%s",name);}
  igPopID();
}
// The skin part: the source dropdown, the list of that source (fixed height), and the picked skin's preview.
static bool share_skin_choice(void){
  const user_settings* u=&social_env->usr->usrs;const social_snapshot* d=social_service_get(&service);
  const char* sources[SHARE_SKIN_SOURCES]={LocalizeText("TEXT_SHARE_SKIN_CURRENT"),LocalizeText("TEXT_SHARE_SKIN_PUBLISHED"),LocalizeText("TEXT_SHARE_SKIN_SAVED_LIST"),LocalizeText("TEXT_SHARE_SKIN_RECENT")};
  igSetNextItemWidth(-1);
  if(igCombo_Str_arr("##share_skin_source",&share_skin_source,sources,SHARE_SKIN_SOURCES,-1)){share_skin_pick=-1;share_skin_item=0;share_skin_code[0]=share_skin_name[0]=share_name[0]=0;share_skin_accessory=-1;}
  if(share_skin_source!=SHARE_SKIN_CURRENT){
    ui_social_begin_child("##share_skin_list",(ImVec2){0,igGetTextLineHeightWithSpacing()*6+8},ImGuiChildFlags_Borders,0);int rows=0;
    if(share_skin_source==SHARE_SKIN_PUBLISHED){social_service_want(&service,SOCIAL_WANT_SKINS);
      for(size_t i=0;i<d->skin_count;i++)if(d->skins[i].creator_id==d->self_id){const social_skin* k=&d->skins[i];share_skin_row(rows++,k->name,k->code,k->accessory>=0&&k->accessory<NUM_ACCESSORIES?k->accessory:-1,k->id);}}
    else{bool recent=share_skin_source==SHARE_SKIN_RECENT;int count=recent?ui_skin_editor_recent_count():ui_skin_editor_saved_count();
      for(int i=0;i<count;i++){char name[64],code[256];int accessory=-1;if(ui_skin_editor_skin_entry(social_env,recent,i,name,sizeof(name),code,sizeof(code),&accessory))share_skin_row(rows++,name,code,accessory,0);}}
    if(!rows)igTextDisabled("%s",LocalizeText("TEXT_SHARE_SKIN_EMPTY"));
    igEndChild();
  }
  bool worn=share_skin_source==SHARE_SKIN_CURRENT;const char* code=worn?(u->custom_skin?u->skin_code:""):share_skin_code;
  igDummy((ImVec2){0,4});
  // The preview's row keeps its height, so the window does not jump when a skin is picked.
  ImVec2 start;igGetCursorPos(&start);float row=36;
  if(code[0])ui_social_skin_preview_accessory(social_env,code,-1,worn?(u->accessory<NUM_ACCESSORIES?u->accessory:NO_ACCESSORY):(share_skin_accessory>=0?share_skin_accessory:NO_ACCESSORY),1);
  else igTextDisabled("%s",LocalizeText(worn?"TEXT_SHARE_SKIN_DEFAULT":"TEXT_SHARE_SKIN_PICK"));
  ImVec2 end;igGetCursorPos(&end);if(end.y-start.y<row)igDummy((ImVec2){0,row-(end.y-start.y)});
  return code[0]!=0;
}
// The share popup: what to share, its name, and (configs) what stays on this computer. Share and Cancel centred below.
// A fixed width (no jumping when the choice changes), always in front, and a click outside it closes it.
static void draw_share_popup(void){
  share_known_check_error();
  if(!share_kind||!social_env)return;bool open=true;
  ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos((ImVec2){v->WorkPos.x+v->WorkSize.x*.5f,v->WorkPos.y+v->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSizeConstraints((ImVec2){SHARE_POPUP_WIDTH,0},(ImVec2){SHARE_POPUP_WIDTH,v->WorkSize.y-40},NULL,NULL);
  if(igGetFrameCount()<=share_open_frame+1)igSetNextWindowFocus();
  ImGuiStyle saved=ui_social_theme_begin();igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  const char* title=LocalizeText(share_kind==1?"TEXT_SHARE_CONFIG_TITLE":"TEXT_SHARE_SKIN_TITLE");char name[96];snprintf(name,sizeof(name),"%s###share_popup",title);
  if(igBegin(name,&open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize)){
    bool popup_open=igIsPopupOpen_ID(0,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
    if(!popup_open)igBringWindowToDisplayFront(igGetCurrentWindow());
    ui_social_theme_background();bool ready=false;
    if(share_kind==1){
      igTextDisabled("%s",LocalizeText("TEXT_SHARE_CONFIG_PICK"));
      int own=0;for(int i=0;i<settings_presets_count();i++){if(settings_preset_builtin(i))continue;own++;igPushID_Int(i);
        if(igSelectable_Bool(settings_preset_name(i),share_preset==i,0,(ImVec2){0,0})){share_preset=i;snprintf(share_name,sizeof(share_name),"%s",settings_preset_name(i));}igPopID();}
      if(!own)igTextWrapped("%s",LocalizeText("TEXT_SHARE_CONFIG_NONE"));
      ready=share_preset>=0;
    }else ready=share_skin_choice();
    igDummy((ImVec2){0,4});igTextDisabled("%s",LocalizeText("TEXT_SHARE_NAME"));igSetNextItemWidth(-1);igInputTextWithHint("##share_name",LocalizeText("TEXT_SHARE_NAME_HINT"),share_name,sizeof(share_name),0,NULL,NULL);
    if(share_kind==1){igDummy((ImVec2){0,4});igSeparator();igTextColored((ImVec4){1,.55f,.55f,1},"%s",LocalizeText("TEXT_SHARE_NOT_SHARED"));
      static const char* const kept[]={"TEXT_SHARE_KEPT_BACKGROUNDS","TEXT_SHARE_KEPT_WINDOW","TEXT_SHARE_KEPT_IDENTITY","TEXT_SHARE_KEPT_ACCOUNT","TEXT_SHARE_KEPT_LISTS","TEXT_SHARE_KEPT_SKINS","TEXT_SHARE_KEPT_CURSOR","TEXT_SHARE_KEPT_SOCIAL"};
      for(size_t k=0;k<sizeof(kept)/sizeof(kept[0]);k++)igText("\xE2\x9D\x8C %s",LocalizeText(kept[k]));
      igTextDisabled("%s",LocalizeText("TEXT_SHARE_EVERYTHING_ELSE"));}
    igDummy((ImVec2){0,6});
    const char* share=LocalizeLabel("TEXT_SHARE_ACTION");const char* cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(share)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
    igBeginDisabled(!ready);if(colored_action(share,true)){if(share_kind==1)share_config_send();else share_skin_send();}igEndDisabled();
    igSameLine(0,-1);if(igButton(cancel,(ImVec2){0,0}))share_kind=0;
    if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))share_kind=0;
    // A click outside closes it (not the click that opened it, nor one in its dropdown).
    if(igGetFrameCount()>share_open_frame+1&&!popup_open&&igIsMouseClicked_Bool(0,false)&&!igIsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByPopup|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))share_kind=0;
  }
  igEnd();igPopStyleVar(1);ui_social_theme_end(saved);if(!open)share_kind=0;
}

// ---- The cards in a chat ----
// A shared config's settings, fetched for Save or Preview: one fetch at a time.
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* share_fetch_job;
#endif
static char share_fetch_hash[65],share_fetch_name[49];static int share_fetch_mode; // 1 save, 2 chat preview, 3 repository preview
static void share_fetch_start(const char* hash,const char* name,int mode){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(share_fetch_job){show_toast(LocalizeText("TEXT_SHARE_CONFIG_BUSY"),false);return;}
  char path[128],url[512];snprintf(path,sizeof(path),"/v1/config?h=%s",hash);
  if(!social_remote_address(&service,path,url,sizeof(url)))return;
  share_fetch_job=social_https_begin(url,ui_social_token(),NULL);snprintf(share_fetch_hash,sizeof(share_fetch_hash),"%s",hash);snprintf(share_fetch_name,sizeof(share_fetch_name),"%s",name);share_fetch_mode=mode;
#else
  (void)hash;(void)name;(void)mode;
#endif
}
// The settings out of the server's answer: the preset form's data, at most this version's size (an older, shorter one
// keeps the defaults for what it lacks; settings_preset_from_shared checks them all).
static bool share_config_decode(const char* json,size_t length,user_settings* out){
  struct mg_str all=mg_str_n(json,length);char* format=mg_json_get_str(all,"$.settings.format");bool ok=format&&!strcmp(format,"vlither-preset-1");if(format)mg_free(format);if(!ok)return false;
  char* data=mg_json_get_str(all,"$.settings.data");if(!data)return false;
  size_t room=strlen(data)*3/4+4;char* raw=malloc(room);if(!raw){mg_free(data);return false;}
  size_t n=mg_base64_decode(data,strlen(data),raw,room);mg_free(data);
  long size=mg_json_get_long(all,"$.settings.size",0);
  if(n<64||(long)n!=size){free(raw);return false;}
  user_settings_default(out);memcpy(out,raw,n<sizeof(*out)?n:sizeof(*out));free(raw);
  return true;
}
static void share_fetch_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!share_fetch_job||!InterlockedCompareExchange(&share_fetch_job->done,0,0)||!social_env)return;
  user_settings* shared=malloc(sizeof(user_settings));
  bool ok=shared&&share_fetch_job->status==200&&share_fetch_job->response&&share_config_decode(share_fetch_job->response,share_fetch_job->length,shared);
  if(!ok)show_toast(LocalizeText("TEXT_SHARE_CONFIG_GONE"),true);
  else if(share_fetch_mode==1){char saved_as[64]="";if(settings_preset_import(share_fetch_name,shared,&social_env->usr->usrs,saved_as,sizeof(saved_as))){char text[160];snprintf(text,sizeof(text),LocalizeText("TEXT_SHARE_CONFIG_SAVED"),saved_as);show_toast(text,false);}else show_toast(LocalizeText("TEXT_SHARE_CONFIG_FAILED"),true);}
  else if((share_fetch_mode==2||share_fetch_mode==3)&&social_env->usr->gdata.conn==DISCONNECTED){
    if(share_fetch_mode==2)social_open=false;
    game_showcase_start_shared(social_env,shared);
  }
  free(shared);social_https_release(share_fetch_job);share_fetch_job=NULL;
#endif
}
static void share_card_begin(const social_message* m,const char* kind,const char* title){
  igPushID_Int((int)m->id);igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,8}));
  ImVec2 room;igGetContentRegionAvail(&room);
  ui_social_begin_child("##share_card",(ImVec2){fminf(380,room.x),0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  igTextDisabled("%s",LocalizeText(kind));igPushTextWrapPos(0);igTextUnformatted(title,NULL);igPopTextWrapPos();
}
static void share_card_end(void){igEndChild();igPopStyleVar(1);igPopStyleColor(1);igPopID();}
static void config_chat_card(const social_message* m){
  share_card_begin(m,"TEXT_CONFIG_CARD_KIND",m->config_card.name);igDummy((ImVec2){0,2});
  bool busy=false;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  busy=share_fetch_job!=NULL;
#endif
  igBeginDisabled(busy);
  if(colored_action(LocalizeLabel("TEXT_CONFIG_CARD_SAVE"),true))share_fetch_start(m->config_card.hash,m->config_card.name,1);
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CONFIG_CARD_SAVE_TIP"));
  igSameLine(0,-1);bool playing=social_env&&social_env->usr->gdata.conn!=DISCONNECTED;
  igBeginDisabled(playing);if(igButton(LocalizeLabel("TEXT_CONFIG_CARD_PREVIEW"),(ImVec2){0,0}))share_fetch_start(m->config_card.hash,m->config_card.name,2);igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(playing?"TEXT_CONFIG_CARD_PREVIEW_IN_GAME":"TEXT_CONFIG_CARD_PREVIEW_TIP"));
  igEndDisabled();
  share_card_end();
}
static bool layout_chat_card(const social_message* message) {
  game_layout received;
  char name[GAME_LAYOUT_NAME_SIZE];
  if (!game_layout_read_message(message->text, &received, name)) return false;
  const char* title = name[0] ? name : LocalizeText("TEXT_LAYOUT_SHARED");
  share_card_begin(message, "TEXT_LAYOUT_CARD_KIND", title);
  igDummy((ImVec2){0, 2});
  bool preview_available = social_env && ui_game_layout_available(social_env);
  igBeginDisabled(!preview_available);
  if (igButton(LocalizeLabel("TEXT_CONFIG_CARD_PREVIEW"), (ImVec2){0, 0}))
    ui_game_layout_open(social_env, &received);
  igEndDisabled();
  if (!preview_available && igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    igSetTooltip("%s", LocalizeText("TEXT_LAYOUT_PREVIEW_IN_GAME"));
  igSameLine(0, -1);
  if (colored_action(LocalizeLabel("TEXT_CONFIG_CARD_SAVE"), true)) {
    char saved_as[GAME_LAYOUT_NAME_SIZE], toast[160];
    const char* preset = game_layout_name_valid(title) ? title : "Shared game layout";
    if (game_layout_preset_import(preset, &received, saved_as)) {
      ui_settings_mark_seen("TEXT_LAYOUT_CARD_SAVE");
      snprintf(toast, sizeof(toast), LocalizeText("TEXT_PRESET_SAVED"), saved_as);
      show_toast(toast, false);
    } else show_toast(LocalizeText("TEXT_LAYOUT_SAVE_FAILED"), true);
  }
  if (!ui_settings_seen("TEXT_LAYOUT_CARD_SAVE")) {
    ImVec2 low, high;
    igGetItemRectMin(&low);
    igGetItemRectMax(&high);
    ui_settings_new_bubble_for(high.x + 5, low.y, high.y - low.y, "TEXT_LAYOUT_CARD_SAVE");
  }
  share_card_end();
  return true;
}

// A skin card's Load in Editor / Copy Code: one use of the shared code (backend skin_card_users.go counts it once a
// minute per player, and not while the player wears that code already).
static void skin_card_use(const social_message* m){
  if(!social_env)return;const user_settings* u=&social_env->usr->usrs;const char* worn=u->custom_skin?u->skin_code:"";
  if(strcmp(worn,m->skin_card.code))run((social_command){.action=SOCIAL_SKIN_USE,.value=4,.asset=m->skin_card.code,.text=worn});
}
// Opens the Skin Repository at a skin (its name searched).
static void skin_repository_show(social_id item,const char* name){
  if(!social_env)return;game_data* g=&social_env->usr->gdata;if(g->curr_screen==PLAYING)return;
  snprintf(skin_search,sizeof(skin_search),"%s",name);skin_mine_only=false;social_open=false;
  if(g->curr_screen!=SKIN_REPOSITORY){repository_return=g->curr_screen;g->curr_screen=SKIN_REPOSITORY;}(void)item;
}
// A shared skin: "SKIN · name · 12 Users" on one row, the preview as wide as the card, a repository skin's author and
// likes, then Load in Editor, Copy Code and (repository skins) Show in Repo on one row.
static void skin_chat_card(const social_message* m){
  igPushID_Int((int)m->id);igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,8}));
  ImVec2 room;igGetContentRegionAvail(&room);
  ui_social_begin_child("##share_card",(ImVec2){fminf(380,room.x),0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  igTextDisabled("%s \xC2\xB7",LocalizeText("TEXT_SKIN_CARD_KIND"));igSameLine(0,6);igPushTextWrapPos(0);igTextUnformatted(m->skin_card.name,NULL);igPopTextWrapPos();
  if(m->skin_card.users>0){char users[48];snprintf(users,sizeof(users),LocalizeText(m->skin_card.users==1?"TEXT_SKIN_CARD_USER":"TEXT_SKIN_CARD_USERS"),m->skin_card.users);igSameLine(0,6);igTextDisabled("\xC2\xB7 %s",users);}
  if(social_env){igDummy((ImVec2){0,2});igGetContentRegionAvail(&room);int repeat=(int)ceilf((room.x-22)/160.f);if(repeat<1)repeat=1;
    ui_social_skin_preview_accessory(social_env,m->skin_card.code,-1,m->skin_card.accessory>0&&m->skin_card.accessory<NUM_ACCESSORIES?m->skin_card.accessory:NO_ACCESSORY,repeat);}
  const social_snapshot* d=social_service_get(&service);
  if(m->skin_card.item){int likes=m->skin_card.likes;for(size_t i=0;i<d->skin_count;i++)if(d->skins[i].id==m->skin_card.item){likes=d->skins[i].upvotes;}
    igTextDisabled("%s",LocalizeText("TEXT_SKIN_CARD_BY"));igSameLine(0,4);user_link(d,m->skin_card.author,name_of(d,m->skin_card.author));
    char like_text[48];snprintf(like_text,sizeof(like_text),LocalizeText("TEXT_SKIN_CARD_LIKES"),likes);igSameLine(0,8);igTextColored((ImVec4){.45f,.9f,.55f,1},"%s",like_text);
  }
  igDummy((ImVec2){0,2});
  bool playing=social_env&&social_env->usr->gdata.curr_screen==PLAYING;
  igBeginDisabled(playing);
  if(colored_action(LocalizeLabel("TEXT_LOAD_IN_EDITOR_DE189164"),true)&&social_env){skin_card_use(m);user_settings* u=&social_env->usr->usrs;snprintf(u->skin_code,sizeof(u->skin_code),"%s",m->skin_card.code);u->custom_skin=true;
    if(m->skin_card.accessory>0&&m->skin_card.accessory<NUM_ACCESSORIES)u->accessory=(uint8_t)m->skin_card.accessory;social_open=false;social_env->usr->gdata.curr_screen=SKIN_EDITOR;}
  igEndDisabled();if(playing&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_SKIN_CARD_IN_GAME"));
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_SKIN_CARD_COPY"),(ImVec2){0,0})){skin_card_use(m);igSetClipboardText(m->skin_card.code);show_toast(LocalizeText("TEXT_SKIN_CARD_COPIED"),false);}
  if(m->skin_card.item){igSameLine(0,-1);igBeginDisabled(playing);
    if(igButton(LocalizeLabel("TEXT_SKIN_CARD_SHOW_IN_REPO"),(ImVec2){0,0}))skin_repository_show(m->skin_card.item,m->skin_card.name);igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(playing?"TEXT_SKIN_CARD_IN_GAME":"TEXT_SKIN_CARD_SHOW_IN_REPO_TIP"));}
  share_card_end();
}
