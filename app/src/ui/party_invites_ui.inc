// Create a Party and party invitations (backend party_invites.go, PARTY_INVITES_PLAN.md).
// - The button under the Top 10 (party_overlay_button): "Create a Party" in a game without a party, an active clan or
//   a clanmate of the activated clan on this server, or a clan event; "Party" once in one. One New bubble (PARTY_CREATE) covers the button and everything it opens.
// - The Party window: tabs Settings (max joiners, Public, Allow everyone to invite, Destroy party when host leaves),
//   Members (with Invite Players, Join Host and Leave Party) and Share; making a party shows the settings alone.
// - The Invite Players window: Recents | Friends | Other People | Invitations, each with a search, 20 at a time.
// - An invitation: a popup with Join / Reject on the title screen, a toast while in a game (the popup follows once the
//   game is over).

#include <ctype.h>
#define PARTY_BUBBLE_KEY "PARTY_CREATE"
#define PARTY_LIST_ROWS 400
typedef struct party_candidate {social_id id;char handle[33],name[64];bool online,in_game;int reason;time_t until;} party_candidate;
typedef struct party_candidate_list {
  party_candidate rows[PARTY_LIST_ROWS];int count;bool more,loaded,failed;char query[64];
  social_https_job* job;
} party_candidate_list;
static party_candidate_list party_lists[3];
static bool party_window_open,party_invite_window_open;
static char party_search[4][64];
static int party_form_cap=-1;static bool party_form_public,party_form_any_invite,party_form_destroy;static social_id party_form_for=(social_id)-1;
static social_id party_answering,party_joining;

// The joiners (the host not counted) this player's tier allows (backend partyTierCap).
static int party_tier_cap(const social_snapshot* d){const social_profile* me=social_get_profile(d,d->self_id);if(!me)return 3;if(me->vip&&d->wallet.vip_permanent)return 30;if(me->vip)return 12;if(me->verified)return 8;return 3;}
// A member of the player's activated clan in a game on this server now: then no Create a Party (a clanmate arriving later
// changes nothing for a party already made).
static bool party_clanmate_here(const tenv* env,const social_snapshot* d){for(size_t i=0;i<d->user_count;i++){const social_profile* p=&d->users[i];if(game_clanmate(d,p)&&clan_present(env,p))return true;}return false;}
static bool party_in_event(const social_snapshot* d){const social_profile* me=social_get_profile(d,d->self_id);return me&&me->event_server[0];}
static bool party_may_invite(const social_snapshot* d,const social_party* p){return p&&(p->host==d->self_id||p->any_invite);}
static int party_pending_invites(const social_snapshot* d,social_id party){int n=0;time_t now=time(NULL);for(size_t i=0;i<d->party_invite_count;i++)if(d->party_invites[i].party==party&&d->party_invites[i].status==0&&now<d->party_invites[i].expires)n++;return n;}
static const char* party_reason_text(int reason){
  switch(reason){case 1:return LocalizeText("TEXT_PARTY_REASON_MEMBER");case 2:return LocalizeText("TEXT_PARTY_REASON_OTHER_PARTY");case 3:return LocalizeText("TEXT_PARTY_REASON_EVENT");case 4:return LocalizeText("TEXT_PARTY_REASON_DISABLED");
    case 5:return LocalizeText("TEXT_PARTY_REASON_COOLDOWN");case 6:return LocalizeText("TEXT_PARTY_REASON_INVITED");case 7:return LocalizeText("TEXT_PARTY_REASON_FULL");case 9:return LocalizeText("TEXT_PARTY_REASON_NOT_ALLOWED");
    case 10:return LocalizeText("TEXT_PARTY_REASON_PRIVACY");case 11:return LocalizeText("TEXT_PARTY_REASON_BLOCKED");}
  return LocalizeText("TEXT_PARTY_REASON_UNAVAILABLE");}

static bool party_list_fetch(int tab,bool more){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  party_candidate_list* l=&party_lists[tab];if(l->job)return false;if(!more){l->count=0;l->more=false;}
  snprintf(l->query,sizeof(l->query),"%s",party_search[tab]);char q[200]={0};mg_url_encode(l->query,strlen(l->query),q,sizeof(q));
  char path[320],url[512];snprintf(path,sizeof(path),"/v1/party-candidates?tab=%d&from=%d&q=%s",tab,more?l->count:0,q);
  if(social_remote_address(&service,path,url,sizeof(url)))l->job=social_https_begin(url,ui_social_token(),NULL);l->loaded=true;l->failed=!l->job;return true;
#else
  (void)tab;(void)more;return false;
#endif
}
// Reads a finished /v1/party-candidates page into l (also used by the music room invitations).
static void party_list_receive(party_candidate_list* l,const char* search){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!l->job||!InterlockedCompareExchange(&l->job->done,0,0))return;
  if(strcmp(l->query,search)){l->count=0;l->more=false;l->loaded=false;}
  else if(l->job->status==200&&l->job->response){struct mg_str json=mg_str_n(l->job->response,l->job->length);struct mg_str list=mg_json_get_tok(json,"$.users"),e;
    for(size_t at=0;l->count<PARTY_LIST_ROWS&&(at=mg_json_next(list,at,NULL,&e))>0;){party_candidate* c=&l->rows[l->count];memset(c,0,sizeof(*c));double v=0;if(mg_json_get_num(e,"$.id",&v))c->id=(social_id)v;
      char* s=mg_json_get_str(e,"$.handle");if(s){snprintf(c->handle,sizeof(c->handle),"%s",s);mg_free(s);}s=mg_json_get_str(e,"$.name");if(s){snprintf(c->name,sizeof(c->name),"%s",s);mg_free(s);}
      mg_json_get_bool(e,"$.online",&c->online);mg_json_get_bool(e,"$.inGame",&c->in_game);c->reason=(int)mg_json_get_long(e,"$.reason",0);c->until=(time_t)mg_json_get_long(e,"$.until",0);if(c->id)l->count++;}
    bool more=false;mg_json_get_bool(json,"$.more",&more);l->more=more&&l->count<PARTY_LIST_ROWS;}
  else l->failed=true;
  social_https_release(l->job);l->job=NULL;
#else
  (void)l;(void)search;
#endif
}
static void party_lists_poll(void){for(int tab=0;tab<3;tab++)party_list_receive(&party_lists[tab],party_search[tab]);}

// Under the Top 10 and every list below it, centred on the Top 10: in a game without a party "Create a Party"
// (with its New bubble), in a party "Party". left: the Top 10's left edge.
static void party_overlay_button(tenv* env,float left){
  const social_snapshot* d=social_service_get(&service);if(!d->available||hidden_game)return;const social_profile* me=social_get_profile(d,d->self_id);if(!me||account_suspended(me))return;
  const social_party* party=user_party(d,d->self_id);
  bool playing=env->usr->gdata.curr_screen==PLAYING&&env->usr->gdata.conn==CONNECTED&&!game_singleplayer_active();
  if(!party&&(!playing||party_clanmate_here(env,d)||party_in_event(d)))return;
  // In a party the cogwheel on the party box opens its window (user, 2026-11-23): no button here any more.
  if(party)return;
  const char* label=LocalizeLabel(party?"TEXT_PARTY_BUTTON":"TEXT_CREATE_PARTY");
  ImVec2 window;igGetWindowSize(&window);float room=window.x-igGetStyle()->WindowPadding.x-left;ImVec2 text;igCalcTextSize(&text,label,NULL,true,-1);
  float width=igGetFrameHeight()+2+10+text.x+16;
  bool bubble=!party&&!ui_settings_seen(PARTY_BUBBLE_KEY);float bubble_width=bubble?ui_settings_new_bubble_width()+4:0;
  igDummy((ImVec2){1,4});igSetCursorPosX(left+fmaxf(0,(room-width-bubble_width)*.5f));
  // The members icon of the party chat tab, in the party list's light blue.
  char glyph[5];emoji_utf8(0xe972,glyph);
  if(hud_pill_button("##create_party",glyph,label,(ImVec4){.3f,.7f,1,1},width,0)){party_window_open=!party_window_open;if(party_window_open)ui_settings_mark_seen(PARTY_BUBBLE_KEY);}
  if(bubble){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,PARTY_BUBBLE_KEY);}
}

static void party_flag_tip(const char* key){if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(key));}
static int party_form_flags(void){return (party_form_public?SOCIAL_PARTY_FLAG_PUBLIC:0)|(party_form_any_invite?SOCIAL_PARTY_FLAG_ANY_INVITE:0)|(party_form_destroy?SOCIAL_PARTY_FLAG_DESTROY:0);}
static void centered_buttons_start(float width){ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));}

// The look of the other Social windows: the Social Theme around them, profile cards for every player (a click opens
// the profile) with their button at the card's right, sections in bordered cards, centred headings and buttons.
static void party_section_begin(const char* id,const char* heading){
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.10f,.12f,.14f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
  ui_social_begin_child(id,(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  if(heading){centered_heading(heading,(ImVec4){.9f,.94f,1,1});igSeparator();igDummy((ImVec2){0,2});}
}
static void party_section_end(void){igEndChild();igPopStyleVar(1);igPopStyleColor(1);igDummy((ImVec2){0,4});}
// A player's profile card, note after the handle, with one button at its right (NULL for none). True when it was
// pressed; disabled with tip as the reason it cannot be.
static bool party_card(const social_snapshot* d,social_id id,const char* fallback,const char* note,const char* button,bool green,bool enabled,const char* tip){
  const social_profile* p=social_get_profile(d,id);igPushID_Int((int)id);
  ImVec2 card_pos,room,after;igGetCursorScreenPos(&card_pos);igGetContentRegionAvail(&room);
  float width=button?action_width(button):0,height=fmaxf(54,igGetFontSize()*2+18);
  if(p){char subtitle[SOCIAL_TEXT];snprintf(subtitle,sizeof(subtitle),"@%s%s%s",p->handle,note&&note[0]?"  ·  ":"",note?note:"");
    member_controls_width=button?width+16:0;if(user_card(d,p,subtitle))open_profile(id);member_controls_width=0;}
  else{// Not known yet (asked for with the next snapshot): the card's shape with the name the list gave.
    ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,card_pos,(ImVec2){card_pos.x+room.x,card_pos.y+height},igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_ChildBg]),4,0);
    unclaimed_avatar((ImVec2){card_pos.x+26,card_pos.y+height*.5f},20);
    ImDrawList_AddText_Vec2(draw,(ImVec2){card_pos.x+54,card_pos.y+7},igGetColorU32_Col(ImGuiCol_Text,1),fallback&&fallback[0]?fallback:"?",NULL);
    if(note&&note[0])ImDrawList_AddText_Vec2(draw,(ImVec2){card_pos.x+54,card_pos.y+9+igGetFontSize()},igGetColorU32_Col(ImGuiCol_TextDisabled,1),note,NULL);
    igDummy((ImVec2){room.x,height});}
  igGetCursorScreenPos(&after);bool pressed=false;
  if(button){igSetCursorScreenPos((ImVec2){card_pos.x+room.x-width-8,card_pos.y+(height-igGetFrameHeight())*.5f});
    igBeginDisabled(!enabled);pressed=colored_action(button,green);igEndDisabled();
    if(!enabled&&tip&&tip[0]&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",tip);
    igSetCursorScreenPos(after);igDummy((ImVec2){0,2});}
  igPopID();return pressed;
}
static void party_window_frame(float width){
  ImGuiViewport* vp=igGetMainViewport();width=fminf(width,vp->WorkSize.x-32);
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+vp->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSizeConstraints((ImVec2){width,120},(ImVec2){width,fmaxf(200,vp->WorkSize.y-48)},NULL,NULL);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
}

static void draw_party_window(void){
  if(!party_window_open||!social_env)return;const social_snapshot* d=social_service_get(&service);if(!d->available){party_window_open=false;return;}
  const social_party* party=user_party(d,d->self_id);bool host=party&&party->host==d->self_id;int tier=party_tier_cap(d);
  if(!party&&(social_env->usr->gdata.curr_screen!=PLAYING||social_env->usr->gdata.conn!=CONNECTED)){party_window_open=false;return;}
  // The form follows the party's own settings whenever it changes hands or is new.
  social_id form_for=party?party->id:0;if(party_form_for!=form_for){party_form_for=form_for;party_form_cap=party&&party->cap>0?party->cap:tier;party_form_public=party&&party->is_public;party_form_any_invite=party&&party->any_invite;party_form_destroy=party&&party->destroy;}
  if(party_form_cap<1)party_form_cap=1;if(party_form_cap>tier)party_form_cap=tier;
  char title[160];if(party){const social_profile* h=social_get_profile(d,party->host);snprintf(title,sizeof(title),LocalizeText("TEXT_PARTY_TITLE"),h?h->handle:"unknown-user");}else snprintf(title,sizeof(title),"%s",LocalizeText("TEXT_CREATE_PARTY"));
  char name[200];snprintf(name,sizeof(name),"%s###party_window",title);
  ImGuiStyle saved=ui_social_theme_begin();party_window_frame(460);
  // Only the theme's own colour behind it (user, 2026-12-07): no theme animation.
  if(igBegin(name,&party_window_open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize)){
    // Settings | Members | Share once there is a party; making one shows the settings alone.
    bool tabs=party!=NULL,settings_tab=!tabs,members_tab=false,share_tab=false;
    if(tabs&&igBeginTabBar("##party_tabs",ImGuiTabBarFlags_None)){
      if(igBeginTabItem(LocalizeLabel("TEXT_PARTY_TAB_SETTINGS"),NULL,0)){settings_tab=true;igEndTabItem();}
      if(igBeginTabItem(LocalizeLabel("TEXT_PARTY_TAB_MEMBERS"),NULL,0)){members_tab=true;igEndTabItem();}
      // Sharing came later than the window: its bubble shows on the tab too, opening the tab does not clear it.
      bool share=igBeginTabItem(LocalizeLabel("TEXT_PARTY_TAB_SHARE"),NULL,0);
      if(!ui_settings_seen("PARTY_SHARE")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()+4,lo.y-igGetFontSize()*.5f,igGetFontSize(),"PARTY_SHARE");}
      if(share){share_tab=true;igEndTabItem();}
      igEndTabBar();igDummy((ImVec2){0,2});
    }
    // Settings: the host changes them (or the new party's); the others only see them.
    if(settings_tab){
      party_section_begin("##party_settings",LocalizeText("TEXT_PARTY_SETTINGS"));
      igBeginDisabled(party&&!host);
      char cap_format[64];snprintf(cap_format,sizeof(cap_format),LocalizeText("TEXT_PARTY_MAX_JOINERS_FORMAT"),tier);
      igSetNextItemWidth(-1);igSliderInt("##party_cap",&party_form_cap,1,tier,cap_format,ImGuiSliderFlags_AlwaysClamp);party_flag_tip("TEXT_PARTY_MAX_JOINERS_TIP");
      igCheckbox(LocalizeLabel("TEXT_PARTY_PUBLIC"),&party_form_public);party_flag_tip("TEXT_PARTY_PUBLIC_TIP");
      igCheckbox(LocalizeLabel("TEXT_PARTY_ANY_INVITE"),&party_form_any_invite);party_flag_tip("TEXT_PARTY_ANY_INVITE_TIP");
      igCheckbox(LocalizeLabel("TEXT_PARTY_DESTROY"),&party_form_destroy);party_flag_tip("TEXT_PARTY_DESTROY_TIP");
      igEndDisabled();
      igDummy((ImVec2){0,4});int cap=party_form_cap>=tier?0:party_form_cap;
      if(!party){const char* create=LocalizeLabel("TEXT_PARTY_CREATE_ACTION");centered_buttons_start(action_width(create));if(colored_action(create,true))run((social_command){.action=SOCIAL_PARTY_CREATE,.value=cap,.channel=(social_channel)party_form_flags()});}
      else if(host){bool changed=cap!=party->cap||party_form_public!=party->is_public||party_form_any_invite!=party->any_invite||party_form_destroy!=party->destroy;
        const char* save=LocalizeLabel("TEXT_PARTY_SAVE_SETTINGS");centered_buttons_start(action_width(save));igBeginDisabled(!changed);if(colored_action(save,true))run((social_command){.action=SOCIAL_PARTY_SETTINGS,.value=cap,.channel=(social_channel)party_form_flags()});igEndDisabled();}
      party_section_end();
    }
    if(members_tab){
      char heading[96];snprintf(heading,sizeof(heading),LocalizeText("TEXT_PARTY_MEMBER_COUNT"),(int)party->member_count-1,party->limit>0?party->limit:tier);
      party_section_begin("##party_members",heading);
      if(!host&&party->any_invite)centered_heading(LocalizeText("TEXT_PARTY_ANY_INVITE_ON"),(ImVec4){.6f,.85f,.6f,1});
      for(size_t i=0;i<party->member_count;i++){const social_party_member* m=&party->members[i];const social_profile* p=social_get_profile(d,m->user);
        bool elsewhere=p&&p->online&&p->server[0]&&strcmp(p->server,party->server);char note[160]="";
        if(m->user==party->host)snprintf(note,sizeof(note),"%s",LocalizeText("TEXT_PARTY_HOST_NOTE"));
        if(elsewhere){char where[128];snprintf(where,sizeof(where),LocalizeText("TEXT_PARTY_ELSEWHERE_NOTE"),p->server,m->wrong);snprintf(note+strlen(note),sizeof(note)-strlen(note),"%s%s",note[0]?"  ·  ":"",where);}
        else if(m->lobby_since)snprintf(note+strlen(note),sizeof(note)-strlen(note),"%s%s",note[0]?"  ·  ":"",LocalizeText("TEXT_PARTY_LOBBY"));
        bool kick=host&&m->user!=d->self_id;
        if(party_card(d,m->user,NULL,note,kick?LocalizeLabel("TEXT_PARTY_KICK"):NULL,false,true,NULL))run((social_command){.action=SOCIAL_PARTY_KICK,.user_id=m->user});}
      party_section_end();
      // Invite Players, Join Host (a member not on the host's server, out of a game), Leave Party: one centred row.
      const char* invite=LocalizeLabel("TEXT_PARTY_INVITE_PLAYERS");const char* join=LocalizeLabel("TEXT_PARTY_JOIN_HOST");const char* leave=LocalizeLabel(host&&(party->destroy||party->member_count<=1)?"TEXT_PARTY_LEAVE_END":"TEXT_PARTY_LEAVE");
      bool may_invite=party_may_invite(d,party);bool can_join=!host&&party->server[0]&&(social_env->usr->gdata.conn==DISCONNECTED||strcmp(social_env->usr->usrs.ipv4,party->server));
      float spacing=igGetStyle()->ItemSpacing.x,row=action_width(leave)+(may_invite?action_width(invite)+spacing:0)+(can_join?action_width(join)+spacing:0);
      centered_buttons_start(row);
      if(may_invite){if(ui_social_theme_button(invite,(ImVec2){0,0}))party_invite_window_open=true;igSameLine(0,-1);}
      if(can_join){igBeginDisabled(social_env->usr->gdata.conn!=DISCONNECTED||game_singleplayer_active());if(colored_action(join,true))join_social_server(party->server);igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)&&social_env->usr->gdata.conn!=DISCONNECTED)igSetTooltip("%s",LocalizeText("TEXT_PARTY_JOIN_HOST_TIP"));igSameLine(0,-1);}
      if(colored_action(leave,false)&&run((social_command){.action=SOCIAL_PARTY_LEAVE})){party_window_open=false;party_invite_window_open=false;}
    }
    // Share the party (backend party_cards.go): a card with a JOIN button in Global or Regional chat; in a private
    // chat from its + menu. Its own New bubble (a later addition to the party window).
    if(share_tab){
      party_section_begin("##party_share",LocalizeText("TEXT_PARTY_SHARE"));
      {const char* global=LocalizeLabel("TEXT_PARTY_SHARE_GLOBAL");const char* regional=LocalizeLabel("TEXT_PARTY_SHARE_REGIONAL");const social_profile* me=social_get_profile(d,d->self_id);bool region=me&&me->region>0;
        bool fresh=!ui_settings_seen("PARTY_SHARE");float bubble=fresh?ui_settings_new_bubble_width()+6:0;
        centered_buttons_start(action_width(global)+(region?action_width(regional)+igGetStyle()->ItemSpacing.x:0)+bubble);
        if(fresh){ImVec2 at;igGetCursorScreenPos(&at);ui_settings_new_bubble_for(at.x,at.y,igGetFrameHeight(),"PARTY_SHARE");igDummy((ImVec2){bubble-6,igGetFrameHeight()});igSameLine(0,6);}
        if(ui_social_theme_button(global,(ImVec2){0,0})){ui_settings_mark_seen("PARTY_SHARE");run((social_command){.action=SOCIAL_SHARE_PARTY,.channel=SOCIAL_GLOBAL});}
        if(region){igSameLine(0,-1);if(ui_social_theme_button(regional,(ImVec2){0,0})){ui_settings_mark_seen("PARTY_SHARE");run((social_command){.action=SOCIAL_SHARE_PARTY,.channel=SOCIAL_REGIONAL});}}
        igTextDisabled("%s",LocalizeText("TEXT_PARTY_SHARE_HINT"));}
      party_section_end();
    }
  }igEnd();igPopStyleVar(1);ui_social_theme_end(saved);
  if(!party_window_open)party_invite_window_open=false;
}

static void party_candidate_rows(const social_snapshot* d,int tab){
  party_candidate_list* l=&party_lists[tab];time_t now=time(NULL);
  if(!l->loaded)party_list_fetch(tab,false);
  if(!l->count){empty_state(LocalizeText(l->job?"TEXT_PARTY_LOADING":l->failed?"TEXT_PARTY_LOAD_FAILED":tab==0?"TEXT_PARTY_NO_RECENTS":tab==1?"TEXT_PARTY_NO_FRIENDS":"TEXT_PARTY_NO_PEOPLE"),0);return;}
  for(int i=0;i<l->count;i++){party_candidate* c=&l->rows[i];
    bool blocked=c->reason!=0&&!(c->reason==5&&c->until<=now);char tip[200];
    if(c->reason==5&&blocked){long left=(long)(c->until-now);snprintf(tip,sizeof(tip),LocalizeText("TEXT_PARTY_REASON_COOLDOWN_LEFT"),left/60,left%60);}else snprintf(tip,sizeof(tip),"%s",party_reason_text(c->reason));
    // Under the name: where they are, or why they cannot be invited.
    const char* note=blocked?party_reason_text(c->reason):LocalizeText(c->in_game?"TEXT_PARTY_IN_GAME":c->online?"TEXT_PARTY_ONLINE":"TEXT_PARTY_OFFLINE");
    char fallback[100];snprintf(fallback,sizeof(fallback),"%s",c->name[0]?c->name:c->handle);
    if(party_card(d,c->id,fallback,note,LocalizeLabel("TEXT_PARTY_INVITE"),true,!blocked,tip)&&run((social_command){.action=SOCIAL_PARTY_INVITE,.user_id=c->id}))c->reason=6;
    if(!blocked&&!c->online&&igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_PARTY_OFFLINE_TIP"));}
  if(l->more){igDummy((ImVec2){1,4});const char* more=LocalizeLabel("TEXT_PARTY_LOAD_MORE");centered_buttons_start(action_width(more));igBeginDisabled(l->job!=NULL);if(ui_social_theme_button(more,(ImVec2){0,0}))party_list_fetch(tab,true);igEndDisabled();}
}
static void party_invitation_rows(const social_snapshot* d,const social_party* party){
  time_t now=time(NULL);int shown=0;char needle[64];snprintf(needle,sizeof(needle),"%s",party_search[3]);for(char* c=needle;*c;c++)*c=(char)tolower((unsigned char)*c);
  for(size_t i=0;i<d->party_invite_count;i++){const social_party_invite* x=&d->party_invites[i];if(x->party!=party->id||x->status!=0||now>=x->expires)continue;
    const social_profile* p=social_get_profile(d,x->invitee);const char* handle=p?p->handle:"?";
    if(needle[0]){char lower[96];snprintf(lower,sizeof(lower),"%s %s",handle,p?p->name:"");for(char* c=lower;*c;c++)*c=(char)tolower((unsigned char)*c);if(!strstr(lower,needle))continue;}
    shown++;long left=(long)(x->expires-now);char note[160];snprintf(note,sizeof(note),LocalizeText("TEXT_PARTY_INVITE_LEFT"),left/60,left%60);
    if(x->inviter!=d->self_id){char by[96];snprintf(by,sizeof(by),LocalizeText("TEXT_PARTY_INVITED_BY"),name_of(d,x->inviter));snprintf(note+strlen(note),sizeof(note)-strlen(note),"  ·  %s",by);}
    bool may_cancel=party->host==d->self_id||x->inviter==d->self_id;
    igPushID_Int((int)x->id);if(party_card(d,x->invitee,handle,note,may_cancel?LocalizeLabel("TEXT_CANCEL_19766ED6"):NULL,false,true,NULL))run((social_command){.action=SOCIAL_PARTY_CANCEL_INVITE,.item_id=x->id});igPopID();}
  if(!shown)empty_state(LocalizeText("TEXT_PARTY_NO_INVITATIONS"),0);
}
static void draw_party_invite_window(void){
  if(!party_invite_window_open||!social_env)return;const social_snapshot* d=social_service_get(&service);const social_party* party=user_party(d,d->self_id);
  if(!d->available||!party_may_invite(d,party)){party_invite_window_open=false;return;}
  ImGuiViewport* vp=igGetMainViewport();float width=fminf(500,vp->WorkSize.x-32),height=fminf(560,vp->WorkSize.y-48);
  ImGuiStyle saved=ui_social_theme_begin();
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+vp->WorkSize.x*.5f,vp->WorkPos.y+vp->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){width,height},ImGuiCond_Appearing);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
  char name[160];snprintf(name,sizeof(name),"%s###party_invite_window",LocalizeText("TEXT_PARTY_INVITE_PLAYERS"));
  if(igBegin(name,&party_invite_window_open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
    ui_social_theme_background();
    char slots[96];snprintf(slots,sizeof(slots),LocalizeText("TEXT_PARTY_FREE_SLOTS"),(int)fmax(0,(party->limit>0?party->limit:party_tier_cap(d))-((int)party->member_count-1)-party_pending_invites(d,party->id)));centered_heading(slots,(ImVec4){.75f,.8f,.86f,1});
    if(igBeginTabBar("##party_invite_tabs",0)){
      const char* tabs[4]={"TEXT_PARTY_TAB_RECENTS","TEXT_PARTY_TAB_FRIENDS","TEXT_PARTY_TAB_OTHERS","TEXT_PARTY_TAB_INVITATIONS"};
      static double typed[3];
      static bool submit[3];
      for(int tab=0;tab<4;tab++){char label[96];if(tab==3){int open=party_pending_invites(d,party->id);if(open)snprintf(label,sizeof(label),"%s (%d)###party_tab_3",LocalizeText(tabs[3]),open);else snprintf(label,sizeof(label),"%s###party_tab_3",LocalizeText(tabs[3]));}else snprintf(label,sizeof(label),"%s",LocalizeLabel(tabs[tab]));
        if(!igBeginTabItem(label,NULL,0))continue;
        char id[32];snprintf(id,sizeof(id),"##party_search_%d",tab);igSetNextItemWidth(-1);
        if(igInputTextWithHint(id,LocalizeText(tab==2?"TEXT_PARTY_SEARCH_ALL":"TEXT_PARTY_SEARCH"),party_search[tab],sizeof(party_search[tab]),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL)&&tab<3)submit[tab]=true;
        // A search runs half a second after typing stops, or at once with Enter.
        if(tab<3){
          if(igIsItemEdited())typed[tab]=igGetTime();
          if(submit[tab]&&party_list_fetch(tab,false)){submit[tab]=false;typed[tab]=0;}
          if(!submit[tab]&&typed[tab]&&igGetTime()-typed[tab]>=.5&&
              (!strcmp(party_search[tab],party_lists[tab].query)||party_list_fetch(tab,false)))typed[tab]=0;
        }
        igDummy((ImVec2){0,2});
        if(ui_social_begin_child("##party_rows",(ImVec2){0,0},0,0)){if(tab<3)party_candidate_rows(d,tab);else party_invitation_rows(d,party);}igEndChild();
        igEndTabItem();}
      igEndTabBar();}
  }igEnd();igPopStyleVar(1);ui_social_theme_end(saved);
  if(!party_invite_window_open)for(int tab=0;tab<3;tab++)party_lists[tab].loaded=false;
}

// The oldest invitation still waiting for this player.
static const social_party_invite* party_waiting_invite(const social_snapshot* d){const social_party_invite* best=NULL;time_t now=time(NULL);
  for(size_t i=0;i<d->party_invite_count;i++){const social_party_invite* x=&d->party_invites[i];if(x->invitee==d->self_id&&x->status==0&&now<x->expires&&x->id!=party_answering&&(!best||x->created<best->created))best=x;}return best;}
// On the title screen (out of a game): the inviter's profile card, the host's server, the time left, Join or Reject.
static void draw_party_invite_popup(void){
  const social_snapshot* d=social_service_get(&service);if(!d->available||!social_env)return;
  if(social_env->usr->gdata.curr_screen==PLAYING||social_env->usr->gdata.conn!=DISCONNECTED||game_singleplayer_active())return;
  const social_party_invite* x=party_waiting_invite(d);if(!x)return;
  char server[96],timer[64];snprintf(server,sizeof(server),LocalizeText("TEXT_PLAY_HOST_SERVER"),x->server[0]?x->server:"-");
  long left=(long)(x->expires-time(NULL));snprintf(timer,sizeof(timer),LocalizeText("TEXT_PARTY_INVITE_TIMER"),left/60,left%60);
  ImGuiViewport* vp=igGetMainViewport();float width=fminf(380,vp->WorkSize.x-32);
  ImGuiStyle saved=ui_social_theme_begin();
  igSetNextWindowPos((ImVec2){vp->WorkPos.x+(vp->WorkSize.x-width)*.5f,vp->WorkPos.y+igGetStyle()->WindowPadding.y+igGetTextLineHeightWithSpacing()+8},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
  if(igBegin("##party_invite_popup",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize)){
    ui_social_theme_background();
    centered_heading(LocalizeText("TEXT_PARTY_INVITE_HEADING"),(ImVec4){.9f,.94f,1,1});igDummy((ImVec2){0,2});
    party_card(d,x->inviter,name_of(d,x->inviter),LocalizeText("TEXT_PARTY_INVITE_NOTE"),NULL,false,true,NULL);
    centered_heading(server,(ImVec4){.75f,.8f,.86f,1});centered_heading(timer,(ImVec4){1,.65f,.25f,1});igDummy((ImVec2){0,2});
    const char* join=LocalizeLabel("TEXT_JOIN_FD30FE68");const char* reject=LocalizeLabel("TEXT_REJECT_AB604A36");centered_buttons_start(action_width(join)+action_width(reject)+igGetStyle()->ItemSpacing.x);
    if(colored_action(join,true)&&run((social_command){.action=SOCIAL_PARTY_ANSWER,.item_id=x->id,.value=1})){party_answering=x->id;party_joining=x->id;}
    igSameLine(0,-1);if(colored_action(reject,false)&&run((social_command){.action=SOCIAL_PARTY_ANSWER,.item_id=x->id,.value=0}))party_answering=x->id;
  }igEnd();igPopStyleVar(1);ui_social_theme_end(saved);
}

// Toasts for invitations: one received in a game, and the answers to those this player sent; joins the host's
// server once a Join went through.
static void poll_party_invites(tenv* env){
  const social_snapshot* d=social_service_get(&service);if(!d->available)return;party_lists_poll();
  static struct{social_id id;int status;} seen[128];static size_t seen_count;static social_id owner;
  if(owner!=d->self_id){owner=d->self_id;seen_count=0;party_answering=party_joining=0;}
  if(party_answering&&service.feedback_revision&&service.feedback_error){static uint64_t error_seen;if(error_seen!=service.feedback_revision){error_seen=service.feedback_revision;party_answering=party_joining=0;}}
  for(size_t i=0;i<d->party_invite_count;i++){const social_party_invite* x=&d->party_invites[i];int* known=NULL;
    for(size_t j=0;j<seen_count;j++)if(seen[j].id==x->id){known=&seen[j].status;break;}
    if(!known){if(seen_count==128){memmove(seen,seen+1,127*sizeof(seen[0]));seen_count--;}seen[seen_count].id=x->id;seen[seen_count].status=-1;known=&seen[seen_count++].status;}
    if(*known==x->status)continue;int before=*known;*known=x->status;
    char text[200];
    if(x->invitee==d->self_id){
      if(x->status==0&&before==-1&&env->usr->gdata.curr_screen==PLAYING){snprintf(text,sizeof(text),LocalizeText("TEXT_PARTY_INVITE_TOAST"),name_of(d,x->inviter));show_toast(text,false);}
      if(x->status==1&&party_joining==x->id){party_joining=0;if(env->usr->gdata.conn==DISCONNECTED&&!game_singleplayer_active()){join_social_server(x->server);show_toast(LocalizeText("TEXT_PARTY_JOINED"),false);}}
    }else if(x->inviter==d->self_id&&before==0){
      if(x->status==1){snprintf(text,sizeof(text),LocalizeText("TEXT_PARTY_INVITE_ACCEPTED"),name_of(d,x->invitee));show_toast(text,false);}
      else if(x->status==2){snprintf(text,sizeof(text),LocalizeText("TEXT_PARTY_INVITE_REJECTED"),name_of(d,x->invitee));show_toast(text,true);}
      else if(x->status==3){snprintf(text,sizeof(text),LocalizeText("TEXT_PARTY_INVITE_EXPIRED"),name_of(d,x->invitee));show_toast(text,true);}
    }
  }
}
static void draw_party_windows(void){draw_party_window();draw_party_invite_window();draw_party_invite_popup();}
