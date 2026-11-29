// Staff requests and warnings (backend staff_asks.go, actions 173-176).
// Players: the request dialog in the menus (Apply and Cancel; a forced one has no Cancel and comes back until
// it is done), and while they have active warnings a warning icon on the profile card beside the cogwheel that
// lists them with the counter to the ban limit. Staff: Send request / Issue warning in the user menu, and the
// Admin pages Warnings (flags first) and Staff requests.
#include "update_ui.h"

static bool my_warnings_open;
static social_id staff_sender_user;static bool staff_sender_warning;
static const int staff_ask_kinds[]={SOCIAL_ASK_RENAME,SOCIAL_ASK_AVATAR,SOCIAL_ASK_BANNER,SOCIAL_ASK_TAG_SKIN,SOCIAL_ASK_CLAN_NAME,SOCIAL_ASK_CLAN_OWNER,SOCIAL_ASK_RULES,SOCIAL_ASK_UPDATE,SOCIAL_ASK_SURVEY};
static const struct{int64_t seconds;const char* key;} warning_expiries[]={{0,"STAFF_NEVER_EXPIRES"},{86400,"STAFF_1_DAY"},{604800,"STAFF_7_DAYS"},{2592000,"STAFF_30_DAYS"},{7776000,"STAFF_90_DAYS"},{31536000,"STAFF_1_YEAR"}};
static const struct{int64_t seconds;const char* key;} ask_lapses[]={{0,"STAFF_LAPSE_NEVER"},{86400,"STAFF_1_DAY"},{259200,"STAFF_3_DAYS"},{604800,"STAFF_7_DAYS"},{2592000,"STAFF_30_DAYS"}};

static const char* staff_ask_kind_key(int kind){
  switch(kind){case SOCIAL_ASK_RENAME:return "STAFF_KIND_RENAME";case SOCIAL_ASK_AVATAR:return "STAFF_KIND_AVATAR";case SOCIAL_ASK_BANNER:return "STAFF_KIND_BANNER";
    case SOCIAL_ASK_TAG_SKIN:return "STAFF_KIND_TAG_SKIN";case SOCIAL_ASK_CLAN_NAME:return "STAFF_KIND_CLAN_NAME";case SOCIAL_ASK_CLAN_OWNER:return "STAFF_KIND_CLAN_OWNER";
    case SOCIAL_ASK_RULES:return "STAFF_KIND_RULES";case SOCIAL_ASK_WARNING:return "STAFF_KIND_WARNING";case SOCIAL_ASK_UPDATE:return "STAFF_KIND_UPDATE";case SOCIAL_ASK_SURVEY:return "STAFF_KIND_SURVEY";}
  return "STAFF_KIND_WARNING";
}
static const char* staff_ask_status_key(int status){static const char* keys[]={"STAFF_STATUS_PENDING","STAFF_STATUS_DONE","STAFF_STATUS_DECLINED","STAFF_STATUS_REPLACED","STAFF_STATUS_LAPSED","STAFF_STATUS_REMOVED"};return keys[status>=0&&status<6?status:0];}

// Client versions such as "2.96" and "2.96rs", by their numbers (as the server compares them).
static int staff_compare_versions(const char* a,const char* b){
  while(*a||*b){long x=0,y=0;
    while(*a>='0'&&*a<='9')x=x*10+(*a++-'0');while(*a&&*a!='.')a++;
    while(*b>='0'&&*b<='9')y=y*10+(*b++-'0');while(*b&&*b!='.')b++;
    if(x!=y)return x<y?-1:1;if(*a=='.')a++;if(*b=='.')b++;}
  return 0;
}
static void warning_expiry_text(const social_warning* w,char* out,size_t size){
  if(!w->expires){snprintf(out,size,"%s",LocalizeText("STAFF_NEVER_EXPIRES"));return;}
  char date[64];date_text(w->expires,date,sizeof(date));snprintf(out,size,LocalizeText("STAFF_EXPIRES_AT"),date);
}
static int warning_count_of(const social_snapshot* d,social_id user){int n=0;for(size_t i=0;i<d->all_warning_count;i++)if(d->all_warnings[i].user==user)n++;return n;}
static int open_warning_flags(const social_snapshot* d){int n=0;for(size_t i=0;i<d->warning_flag_count;i++)if(d->warning_flags[i].status==0)n++;return n;}

static void warning_card(const social_snapshot* d,const social_warning* w,bool manage){
  igPushID_Int((int)w->id);admin_card_begin("warning");
  ImVec2 at;igGetCursorScreenPos(&at);float size=igGetFontSize()*1.2f;draw_warning_triangle(igGetWindowDrawList(),at,size,0xff20b0ff);igDummy((ImVec2){size,size});igSameLine(0,8);
  igTextWrapped("%s",w->reason);
  char date[64],line[256];date_text(w->created,date,sizeof(date));
  if(w->actor&&social_get_profile(d,w->actor))snprintf(line,sizeof(line),LocalizeText("STAFF_WARNING_GIVEN_BY"),date,name_of(d,w->actor));else snprintf(line,sizeof(line),"%s",date);
  igTextDisabled("%s",line);
  char expiry[128];warning_expiry_text(w,expiry,sizeof(expiry));igTextColored(w->expires?(ImVec4){1,.72f,.3f,1}:(ImVec4){1,.4f,.4f,1},"%s",expiry);
  if(manage){
    if(igButton(LocalizeLabel("STAFF_MANAGE"),(ImVec2){0,0}))igOpenPopup_Str("##warning_manage",0);igSameLine(0,-1);
    if(colored_action(LocalizeLabel("STAFF_REMOVE"),false))run((social_command){.action=SOCIAL_WARNING,.value=3,.item_id=w->id});
    if(igBeginPopup("##warning_manage",0)){igTextUnformatted(LocalizeText("STAFF_CHANGE_EXPIRY"),NULL);igSeparator();
      for(size_t k=0;k<sizeof(warning_expiries)/sizeof(warning_expiries[0]);k++){char label[96];if(warning_expiries[k].seconds)snprintf(label,sizeof(label),LocalizeText("STAFF_FROM_NOW"),LocalizeText(warning_expiries[k].key));else snprintf(label,sizeof(label),"%s",LocalizeText(warning_expiries[k].key));
        if(igSelectable_Bool(label,false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_WARNING,.value=2,.item_id=w->id,.duration_seconds=warning_expiries[k].seconds});}
      igEndPopup();}
  }
  admin_card_end();igPopID();
}

// The profile card's warning icon, left of the cogwheel at x: shown while the player has active warnings.
static void my_warnings_button(const social_snapshot* d,ImVec2 at,float side){
  if(!d->warning_count)return;
  ImVec2 back;igGetCursorScreenPos(&back);igSetCursorScreenPos(at);
  bool clicked=igButton("##my_warnings",(ImVec2){side,side});bool hovered=igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
  float size=side*.62f;draw_warning_triangle(igGetWindowDrawList(),(ImVec2){at.x+(side-size)*.5f,at.y+(side-size)*.5f},size,hovered?0xff60d0ff:0xff20b0ff);
  if(hovered)igSetTooltip("%s",LocalizeText("STAFF_MY_WARNINGS_TIP"));
  if(clicked)my_warnings_open=!my_warnings_open;
  toolbar_bubble((ImVec2){at.x+side-2,at.y+2},(int)d->warning_count);
  igSetCursorScreenPos(back);
}

static void draw_my_warnings(void){
  if(!my_warnings_open)return;
  const social_snapshot* d=social_service_get(&service);
  igSetNextWindowSize((ImVec2){520,440},ImGuiCond_Appearing);
  if(begin_auxiliary(LocalizeLabel("STAFF_MY_WARNINGS"),&my_warnings_open)){
    for(size_t i=d->warning_count;i>0;i--)warning_card(d,&d->warnings[i-1],false);
    if(!d->warning_count)centered_heading(LocalizeText("STAFF_NO_WARNINGS"),(ImVec4){.65f,.7f,.75f,1});
    igSpacing();char counter[128];snprintf(counter,sizeof(counter),LocalizeText("STAFF_WARNING_COUNTER"),(int)d->warning_count,d->warning_limit,d->warning_limit);
    centered_heading(counter,(ImVec4){1,.72f,.3f,1});
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.68f,.72f,.77f,1});igTextWrapped("%s",LocalizeText("STAFF_WARNING_LIMIT_HINT"));igPopStyleColor(1);
  }
  igEnd();
}

// The dialog for the request staff sent the player: in the menus only, never during a game.
static void draw_staff_ask(tenv* env){
  const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
  static social_id shown,waiting,editing,update_sent;static double waiting_since;
  static char name[64],handle[24],clan_name[64],clan_tag[16],answer[301];static int choice=-1;static social_id owner_pick;static bool accepted;
  if(!d->available||!me||!me->ready||account_suspended(me)||strcmp(me->accepted_policy,d->policy_version)||pending_summon(d))return;
  const social_staff_ask* a=NULL;
  for(size_t i=0;i<d->staff_ask_count;i++){const social_staff_ask* x=&d->staff_asks[i];
    // A client update this version already meets answers itself.
    if(x->kind==SOCIAL_ASK_UPDATE&&staff_compare_versions(APP_VERSION,x->name)>=0){if(update_sent!=x->id){update_sent=x->id;run((social_command){.action=SOCIAL_STAFF_ASK_ANSWER,.item_id=x->id,.value=1,.text=APP_VERSION});}continue;}
    if(x->id==waiting&&igGetTime()-waiting_since<6)continue;
    if(x->id==editing&&social_open)continue;
    bool forced=x->forced||x->kind==SOCIAL_ASK_WARNING;
    if(!a||forced>(a->forced||a->kind==SOCIAL_ASK_WARNING)||(forced==(a->forced||a->kind==SOCIAL_ASK_WARNING)&&x->created<a->created))a=x;}
  if(!a||env->usr->gdata.conn!=DISCONNECTED)return;
  bool forced=a->forced||a->kind==SOCIAL_ASK_WARNING;
  if(shown!=a->id){shown=a->id;choice=-1;owner_pick=0;accepted=false;answer[0]=0;
    snprintf(name,sizeof(name),"%s",a->name[0]?a->name:me->name);snprintf(handle,sizeof(handle),"%s",a->handle[0]?a->handle:me->handle);
    const social_team* t=social_get_team(d,a->team);snprintf(clan_name,sizeof(clan_name),"%s",a->name[0]?a->name:t?t->name:"");snprintf(clan_tag,sizeof(clan_tag),"%s",a->handle[0]?a->handle:t?t->tag:"");}
  char title[160];snprintf(title,sizeof(title),"%s###staff_ask",LocalizeText(a->kind==SOCIAL_ASK_WARNING?"STAFF_WARNING_TITLE":staff_ask_kind_key(a->kind)));
  if(!igIsPopupOpen_Str("###staff_ask",0))igOpenPopup_Str("###staff_ask",0);
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){560,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,18}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});
  if(igBeginPopupModal(title,NULL,ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoMove)){
    igPushStyleColor_Vec4(ImGuiCol_Text,forced?(ImVec4){1,.72f,.3f,1}:(ImVec4){.68f,.72f,.77f,1});igTextWrapped("%s",LocalizeText(forced?"STAFF_FORCED_INTRO":"STAFF_REQUEST_INTRO"));igPopStyleColor(1);
    igTextDisabled("%s",LocalizeText("STAFF_REASON"));igTextWrapped("%s",a->reason);igSeparator();
    bool can_apply=true;const char* apply_key="STAFF_APPLY";social_command reply={.action=SOCIAL_STAFF_ASK_ANSWER,.item_id=a->id,.value=1};
    switch(a->kind){
      case SOCIAL_ASK_RENAME:
        if(a->fields&1){igTextUnformatted(LocalizeText("STAFF_NEW_NAME"),NULL);igSetNextItemWidth(-1);igInputText("##ask_name",name,sizeof(name),0,NULL,NULL);}
        if(a->fields&2){igTextUnformatted(LocalizeText("STAFF_NEW_HANDLE"),NULL);igSetNextItemWidth(-1);igInputText("##ask_handle",handle,sizeof(handle),0,NULL,NULL);}
        can_apply=(!(a->fields&1)||name[0])&&(!(a->fields&2)||strlen(handle)>=3);reply.text=name;reply.code=handle;break;
      case SOCIAL_ASK_AVATAR:case SOCIAL_ASK_BANNER:{
        bool avatar=a->kind==SOCIAL_ASK_AVATAR;
        igTextWrapped("%s",LocalizeText(a->forced?(avatar?"STAFF_AVATAR_RESET":"STAFF_BANNER_RESET"):(avatar?"STAFF_AVATAR_CHANGE":"STAFF_BANNER_CHANGE")));
        if(igButton(LocalizeLabel(avatar?"STAFF_OPEN_AVATAR":"STAFF_OPEN_BANNER"),(ImVec2){-1,0})){editing=a->id;social_open=true;raise_window(&my_profile_open);my_profile_settings=true;igCloseCurrentPopup();}
        can_apply=a->forced;apply_key=avatar?"STAFF_KEEP_DEFAULT":"STAFF_KEEP_NONE";break;}
      case SOCIAL_ASK_TAG_SKIN:
        igText("%s: %s",LocalizeText(a->fields==2?"STAFF_SKIN":"STAFF_SNAKE_TAG"),a->name);
        igTextWrapped("%s",LocalizeText(a->forced?"STAFF_TAG_REMOVED":"STAFF_TAG_REMOVE"));apply_key=a->forced?"STAFF_OK":"STAFF_REMOVE_IT";break;
      case SOCIAL_ASK_CLAN_NAME:
        igTextUnformatted(LocalizeText("STAFF_CLAN_NAME"),NULL);igSetNextItemWidth(-1);igInputText("##ask_clan_name",clan_name,sizeof(clan_name),0,NULL,NULL);
        igTextUnformatted(LocalizeText("STAFF_CLAN_TAG"),NULL);igSetNextItemWidth(-1);igInputText("##ask_clan_tag",clan_tag,sizeof(clan_tag),ImGuiInputTextFlags_CharsUppercase,NULL,NULL);
        can_apply=clan_name[0]&&strlen(clan_tag)>=2;reply.text=clan_name;reply.code=clan_tag;break;
      case SOCIAL_ASK_CLAN_OWNER:{
        const social_team* t=social_get_team(d,a->team);if(t)igText("[%s] %s",t->tag,t->name);
        if(a->expires){char date[64],line[160];date_text(a->expires,date,sizeof(date));snprintf(line,sizeof(line),LocalizeText("STAFF_OWNER_LAPSE"),date);igTextColored((ImVec4){1,.72f,.3f,1},"%s",line);}
        igTextUnformatted(LocalizeText("STAFF_NEW_OWNER"),NULL);
        ui_social_begin_child("##ask_owner",(ImVec2){0,160},ImGuiChildFlags_Borders,0);
        for(size_t i=0;i<d->membership_count;i++){const social_membership* m=&d->memberships[i];if(m->team_id!=a->team||m->user_id==d->self_id)continue;
          char label[128];snprintf(label,sizeof(label),"%s%s##owner%u",name_of(d,m->user_id),m->role==SOCIAL_ADMIN?LocalizeText("STAFF_ADMIN_SUFFIX"):"",m->user_id);
          if(igRadioButton_Bool(label,owner_pick==m->user_id))owner_pick=m->user_id;}
        igEndChild();can_apply=owner_pick!=0;reply.user_id=owner_pick;apply_key="STAFF_HAND_OVER";break;}
      case SOCIAL_ASK_RULES:
        ui_social_begin_child("##ask_rules",(ImVec2){0,220},ImGuiChildFlags_Borders,0);igTextWrapped("%s",d->policy_text);igEndChild();
        igCheckbox(LocalizeLabel("STAFF_ACCEPT_RULES"),&accepted);can_apply=accepted;apply_key="STAFF_ACCEPT";break;
      case SOCIAL_ASK_WARNING:{
        const social_warning* w=NULL;for(size_t i=0;i<d->warning_count;i++)if(d->warnings[i].id==a->item)w=&d->warnings[i];
        igTextColored((ImVec4){1,.6f,.3f,1},"%s",LocalizeText("STAFF_WARNING_RECEIVED"));
        if(w){char expiry[128];warning_expiry_text(w,expiry,sizeof(expiry));igTextDisabled("%s",expiry);}
        char counter[128];snprintf(counter,sizeof(counter),LocalizeText("STAFF_WARNING_COUNTER"),(int)d->warning_count,d->warning_limit,d->warning_limit);igTextUnformatted(counter,NULL);
        apply_key="STAFF_I_UNDERSTAND";break;}
      case SOCIAL_ASK_UPDATE:{
        char line[160];snprintf(line,sizeof(line),LocalizeText("STAFF_UPDATE_NEEDED"),a->name,APP_VERSION);igTextWrapped("%s",line);
        can_apply=false;if(igButton(LocalizeLabel("STAFF_UPDATE_NOW"),(ImVec2){-1,0})){ui_update_prompt();waiting=a->id;waiting_since=igGetTime()+600;igCloseCurrentPopup();}break;}
      case SOCIAL_ASK_SURVEY:
        if(a->option_count){for(int k=0;k<a->option_count;k++){char label[100];snprintf(label,sizeof(label),"%s##choice%d",a->options[k],k);if(igRadioButton_Bool(label,choice==k))choice=k;}can_apply=choice>=0;reply.channel=(social_channel)choice;}
        else{igTextUnformatted(LocalizeText("STAFF_YOUR_ANSWER"),NULL);igInputTextMultiline("##ask_answer",answer,sizeof(answer),(ImVec2){-1,90},0,NULL,NULL);can_apply=answer[0]!=0;reply.text=answer;}
        apply_key="STAFF_SEND";break;
    }
    igSpacing();
    bool decline=!forced,apply=a->kind!=SOCIAL_ASK_UPDATE&&(can_apply||a->kind!=SOCIAL_ASK_AVATAR&&a->kind!=SOCIAL_ASK_BANNER);
    float row=(decline?action_width(LocalizeText("STAFF_CANCEL")):0)+(apply?action_width(LocalizeText(apply_key)):0)+(decline&&apply?igGetStyle()->ItemSpacing.x:0);center_row(row);
    if(decline){if(igButton(LocalizeLabel("STAFF_CANCEL"),(ImVec2){0,0})){run((social_command){.action=SOCIAL_STAFF_ASK_ANSWER,.item_id=a->id,.value=2});waiting=a->id;waiting_since=igGetTime();igCloseCurrentPopup();}if(apply)igSameLine(0,-1);}
    if(apply){igBeginDisabled(!can_apply);if(igButton(LocalizeLabel(apply_key),(ImVec2){0,0})){run(reply);waiting=a->id;waiting_since=igGetTime();igCloseCurrentPopup();}igEndDisabled();}
    igEndPopup();
  }
  igPopStyleVar(2);
}

// Staff: Send request / Issue warning for the player chosen in the user menu.
static void draw_staff_sender(void){social_service_want(&service,SOCIAL_WANT_SKINS);
  if(!staff_sender_user)return;
  const social_snapshot* d=social_service_get(&service);const social_profile* p=social_get_profile(d,staff_sender_user);const social_profile* me=social_get_profile(d,d->self_id);
  if(!p||!me||me->community_role<=p->community_role){staff_sender_user=0;return;}
  static social_id for_user;static bool for_warning;static char reason[201],suggest_name[64],suggest_handle[16],version[25],options[501];static int kind=SOCIAL_ASK_RENAME,fields=1,lapse=0,expiry=3,item_pick=-1;static bool forced;
  if(for_user!=staff_sender_user||for_warning!=staff_sender_warning){for_user=staff_sender_user;for_warning=staff_sender_warning;reason[0]=suggest_name[0]=suggest_handle[0]=version[0]=options[0]=0;kind=SOCIAL_ASK_RENAME;fields=1;lapse=0;expiry=3;item_pick=-1;forced=false;}
  const social_membership* owned=NULL;for(size_t i=0;i<d->membership_count;i++)if(d->memberships[i].user_id==p->id&&d->memberships[i].role==SOCIAL_CREATOR)owned=&d->memberships[i];
  // The player's own snake tags and skins, for the Snake tag or skin request.
  struct{int kind;social_id id;const char* name;} own[64];int own_count=0;
  for(size_t i=0;i<d->tag_count&&own_count<64;i++)if(d->tags[i].creator_id==p->id&&!d->tags[i].deleted){own[own_count].kind=1;own[own_count].id=d->tags[i].id;own[own_count++].name=d->tags[i].name;}
  for(size_t i=0;i<d->skin_count&&own_count<64;i++)if(d->skins[i].creator_id==p->id){own[own_count].kind=2;own[own_count].id=d->skins[i].id;own[own_count++].name=d->skins[i].name;}
  bool open=true;char title[160];snprintf(title,sizeof(title),"%s###staff_sender",LocalizeText(staff_sender_warning?"STAFF_ISSUE_WARNING":"STAFF_SEND_REQUEST"));
  ImGuiViewport* viewport=igGetMainViewport();
  igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){520,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));
  if(igBegin(title,&open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
    igText("%s  @%s",p->name,p->handle);igSeparator();
    if(staff_sender_warning){
      igTextUnformatted(LocalizeText("STAFF_REASON"),NULL);igSetNextItemWidth(-1);igInputText("##warn_reason",reason,sizeof(reason),0,NULL,NULL);
      igTextUnformatted(LocalizeText("STAFF_EXPIRES"),NULL);igSetNextItemWidth(-1);
      if(igBeginCombo("##warn_expiry",LocalizeText(warning_expiries[expiry].key),0)){for(int k=0;k<(int)(sizeof(warning_expiries)/sizeof(warning_expiries[0]));k++)if(igSelectable_Bool(LocalizeText(warning_expiries[k].key),k==expiry,0,(ImVec2){0,0}))expiry=k;igEndCombo();}
      char counter[128];snprintf(counter,sizeof(counter),LocalizeText("STAFF_WARNING_COUNTER"),warning_count_of(d,p->id),d->warning_limit,d->warning_limit);igTextDisabled("%s",counter);
      igSpacing();center_row(action_width(LocalizeText("STAFF_ISSUE_WARNING")));igBeginDisabled(!reason[0]);
      if(colored_action(LocalizeLabel("STAFF_ISSUE_WARNING"),false)&&run((social_command){.action=SOCIAL_WARNING,.value=1,.user_id=p->id,.text=reason,.duration_seconds=warning_expiries[expiry].seconds}))open=false;
      igEndDisabled();
    } else {
      igTextUnformatted(LocalizeText("STAFF_REQUEST_KIND"),NULL);igSetNextItemWidth(-1);
      if(igBeginCombo("##ask_kind",LocalizeText(staff_ask_kind_key(kind)),0)){
        for(size_t k=0;k<sizeof(staff_ask_kinds)/sizeof(staff_ask_kinds[0]);k++){int option=staff_ask_kinds[k];
          bool usable=!((option==SOCIAL_ASK_CLAN_NAME||option==SOCIAL_ASK_CLAN_OWNER)&&!owned)&&!(option==SOCIAL_ASK_TAG_SKIN&&!own_count);
          if(igSelectable_Bool(LocalizeText(staff_ask_kind_key(option)),option==kind,usable?0:ImGuiSelectableFlags_Disabled,(ImVec2){0,0})){kind=option;if(kind==SOCIAL_ASK_CLAN_OWNER&&!lapse)lapse=3;if(kind==SOCIAL_ASK_SURVEY)forced=false;}}
        igEndCombo();}
      igTextUnformatted(LocalizeText("STAFF_REASON"),NULL);igSetNextItemWidth(-1);igInputText("##ask_reason",reason,sizeof(reason),0,NULL,NULL);
      if(kind==SOCIAL_ASK_RENAME){igRadioButton_IntPtr(LocalizeLabel("STAFF_FIELD_NAME"),&fields,1);igSameLine(0,-1);igRadioButton_IntPtr(LocalizeLabel("STAFF_FIELD_HANDLE"),&fields,2);igSameLine(0,-1);igRadioButton_IntPtr(LocalizeLabel("STAFF_FIELD_BOTH"),&fields,3);
        igSetNextItemWidth(-1);igInputTextWithHint("##suggest_name",LocalizeText("STAFF_SUGGEST_NAME"),suggest_name,sizeof(suggest_name),0,NULL,NULL);
        igSetNextItemWidth(-1);igInputTextWithHint("##suggest_handle",LocalizeText("STAFF_SUGGEST_HANDLE"),suggest_handle,sizeof(suggest_handle),0,NULL,NULL);}
      if(kind==SOCIAL_ASK_CLAN_NAME){igSetNextItemWidth(-1);igInputTextWithHint("##suggest_clan",LocalizeText("STAFF_SUGGEST_CLAN_NAME"),suggest_name,sizeof(suggest_name),0,NULL,NULL);
        igSetNextItemWidth(-1);igInputTextWithHint("##suggest_tag",LocalizeText("STAFF_SUGGEST_CLAN_TAG"),suggest_handle,sizeof(suggest_handle),ImGuiInputTextFlags_CharsUppercase,NULL,NULL);}
      if(kind==SOCIAL_ASK_CLAN_OWNER)igTextDisabled("%s",LocalizeText("STAFF_OWNER_HINT"));
      if(kind==SOCIAL_ASK_TAG_SKIN){if(item_pick<0||item_pick>=own_count)item_pick=0;char current[96];snprintf(current,sizeof(current),"%s: %s",LocalizeText(own_count&&own[item_pick].kind==2?"STAFF_SKIN":"STAFF_SNAKE_TAG"),own_count?own[item_pick].name:"");igSetNextItemWidth(-1);
        if(igBeginCombo("##ask_item",current,0)){for(int k=0;k<own_count;k++){char label[96];snprintf(label,sizeof(label),"%s: %s##own%d",LocalizeText(own[k].kind==2?"STAFF_SKIN":"STAFF_SNAKE_TAG"),own[k].name,k);if(igSelectable_Bool(label,k==item_pick,0,(ImVec2){0,0}))item_pick=k;}igEndCombo();}}
      if(kind==SOCIAL_ASK_UPDATE){igSetNextItemWidth(-1);igInputTextWithHint("##ask_version",LocalizeText("STAFF_LOWEST_VERSION"),version,sizeof(version),0,NULL,NULL);}
      if(kind==SOCIAL_ASK_SURVEY){igTextUnformatted(LocalizeText("STAFF_SURVEY_CHOICES"),NULL);igInputTextMultiline("##ask_options",options,sizeof(options),(ImVec2){-1,90},0,NULL,NULL);}
      if(kind!=SOCIAL_ASK_SURVEY){igCheckbox(LocalizeLabel("STAFF_FORCE_REQUEST"),&forced);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("STAFF_FORCE_TIP"));}
      igTextUnformatted(LocalizeText("STAFF_LAPSES_AFTER"),NULL);igSetNextItemWidth(-1);
      if(igBeginCombo("##ask_lapse",LocalizeText(ask_lapses[lapse].key),0)){for(int k=0;k<(int)(sizeof(ask_lapses)/sizeof(ask_lapses[0]));k++)if(igSelectable_Bool(LocalizeText(ask_lapses[k].key),k==lapse,0,(ImVec2){0,0}))lapse=k;igEndCombo();}
      char code[600]="";social_id item=0;
      if(kind==SOCIAL_ASK_RENAME||kind==SOCIAL_ASK_CLAN_NAME)snprintf(code,sizeof(code),"%s\n%s",suggest_name,suggest_handle);
      if(kind==SOCIAL_ASK_TAG_SKIN&&own_count){snprintf(code,sizeof(code),"%s",own[item_pick].kind==2?"skin":"tag");item=own[item_pick].id;}
      if(kind==SOCIAL_ASK_RENAME)item=(social_id)fields;
      if(kind==SOCIAL_ASK_UPDATE)snprintf(code,sizeof(code),"%s",version);
      if(kind==SOCIAL_ASK_SURVEY)snprintf(code,sizeof(code),"%s",options);
      igSpacing();center_row(action_width(LocalizeText("STAFF_SEND_REQUEST")));igBeginDisabled(!reason[0]||(kind==SOCIAL_ASK_UPDATE&&!version[0]));
      if(igButton(LocalizeLabel("STAFF_SEND_REQUEST"),(ImVec2){0,0})&&run((social_command){.action=SOCIAL_STAFF_ASK,.user_id=p->id,.team_id=owned?owned->team_id:0,.value=kind,.text=reason,.code=code,.item_id=item,.channel=(social_channel)(forced&&kind!=SOCIAL_ASK_SURVEY?1:0),.duration_seconds=ask_lapses[lapse].seconds}))open=false;
      igEndDisabled();
    }
  }
  igEnd();igPopStyleVar(1);
  if(!open)staff_sender_user=0;
}

// The user menu's two entries for staff, each with its own New bubble until used.
static void staff_user_menu_items(social_id selected){
  const char* keys[2]={"STAFF_SEND_REQUEST","STAFF_ISSUE_WARNING"};const char* bubbles[2]={"STAFF_SEND_REQUEST_NEW","STAFF_ISSUE_WARNING_NEW"};
  for(int i=0;i<2;i++){bool fresh=!ui_settings_seen(bubbles[i]);char label[160];snprintf(label,sizeof(label),"%s%s###staff_menu_%d",LocalizeText(keys[i]),fresh?"              ":"",i);
    if(igSelectable_Bool(label,false,0,(ImVec2){0,0})){ui_settings_mark_seen(bubbles[i]);staff_sender_user=selected;staff_sender_warning=i==1;}
    if(fresh){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);ImVec2 text;igCalcTextSize(&text,LocalizeText(keys[i]),NULL,false,-1);ui_settings_new_bubble_for(low.x+text.x+8,low.y,high.y-low.y,bubbles[i]);}}
}

// Admin → Warnings: the flagged players first (settle within 24 hours or a week's ban starts), then everyone with warnings.
static void warnings_admin(const social_snapshot* d){
  static social_id opened;time_t now=time(NULL);
  for(size_t i=0;i<d->warning_flag_count;i++){const social_warning_flag* f=&d->warning_flags[i];if(f->status!=0)continue;
    igPushID_Int((int)f->user+1000000);admin_card_begin("warning_flag");
    igTextColored((ImVec4){1,.45f,.35f,1},"%s",name_of(d,f->user));
    long left=(long)(f->deadline-now);if(left<0)left=0;char line[200];snprintf(line,sizeof(line),LocalizeText("STAFF_FLAG_LEFT"),warning_count_of(d,f->user),(int)(left/3600),(int)(left/60%60));igTextWrapped("%s",line);
    if(igButton(LocalizeLabel("STAFF_SHOW_WARNINGS"),(ImVec2){0,0}))opened=f->user;igSameLine(0,-1);
    if(colored_action(LocalizeLabel("STAFF_DISMISS"),true))run((social_command){.action=SOCIAL_WARNING_FLAG,.user_id=f->user,.value=1});igSameLine(0,-1);
    if(igButton(LocalizeLabel("STAFF_EXTEND"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_WARNING_FLAG,.user_id=f->user,.value=3});igSameLine(0,-1);
    if(colored_action(LocalizeLabel("STAFF_BAN_NOW"),false))run((social_command){.action=SOCIAL_WARNING_FLAG,.user_id=f->user,.value=2});
    admin_card_end();igPopID();}
  social_id users[SOCIAL_WARNINGS];int counts[SOCIAL_WARNINGS],user_count=0;
  for(size_t i=0;i<d->all_warning_count;i++){int at=-1;for(int k=0;k<user_count;k++)if(users[k]==d->all_warnings[i].user)at=k;if(at<0){at=user_count++;users[at]=d->all_warnings[i].user;counts[at]=0;}counts[at]++;}
  for(int a=0;a<user_count;a++)for(int b=a+1;b<user_count;b++)if(counts[b]>counts[a]){social_id u=users[a];int c=counts[a];users[a]=users[b];counts[a]=counts[b];users[b]=u;counts[b]=c;}
  if(!user_count)centered_heading(LocalizeText("STAFF_NO_WARNED_PLAYERS"),(ImVec4){.65f,.7f,.75f,1});
  for(int k=0;k<user_count;k++){igPushID_Int((int)users[k]);char counter[128];snprintf(counter,sizeof(counter),LocalizeText("STAFF_WARNING_COUNTER"),counts[k],d->warning_limit,d->warning_limit);
    const social_profile* p=social_get_profile(d,users[k]);
    if(p){if(user_card(d,p,counter))opened=opened==users[k]?0:users[k];}
    else{char label[160];snprintf(label,sizeof(label),"#%u  %s",users[k],counter);if(igSelectable_Bool(label,opened==users[k],0,(ImVec2){0,0}))opened=opened==users[k]?0:users[k];}
    if(opened==users[k]){igIndent(16);for(size_t i=d->all_warning_count;i>0;i--)if(d->all_warnings[i-1].user==users[k])warning_card(d,&d->all_warnings[i-1],true);
      if(igButton(LocalizeLabel("STAFF_ISSUE_WARNING"),(ImVec2){0,0})){staff_sender_user=users[k];staff_sender_warning=true;}igUnindent(16);}
    igPopID();}
}

// Admin → Staff requests: the recent requests and how each ended.
static void sent_asks_admin(const social_snapshot* d){
  int shown=0;
  for(size_t i=d->sent_ask_count;i>0;i--){const social_staff_ask* a=&d->sent_asks[i-1];if(a->kind==SOCIAL_ASK_WARNING)continue;shown++;
    igPushID_Int((int)a->id);admin_card_begin("sent_ask");
    igTextColored((ImVec4){.5f,.8f,1,1},"%s",LocalizeText(staff_ask_kind_key(a->kind)));
    if(a->forced){igSameLine(0,8);igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText("STAFF_FORCED"));}
    igSameLine(0,8);igTextColored(a->status==0?(ImVec4){1,.72f,.3f,1}:a->status==1?(ImVec4){.4f,1,.5f,1}:(ImVec4){.65f,.7f,.75f,1},"%s",LocalizeText(staff_ask_status_key(a->status)));
    igTextWrapped("%s",a->reason);
    char date[64],line[256];date_text(a->created,date,sizeof(date));snprintf(line,sizeof(line),LocalizeText("STAFF_SENT_LINE"),name_of(d,a->user),name_of(d,a->actor),date);igTextDisabled("%s",line);
    if(a->answer[0])igTextWrapped("%s",a->answer);
    admin_card_end();igPopID();}
  if(!shown)centered_heading(LocalizeText("STAFF_NO_SENT"),(ImVec4){.65f,.7f,.75f,1});
}
