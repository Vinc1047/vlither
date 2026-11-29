// Handle change requests: a player asks the community admins for another handle (theirs cannot be changed
// otherwise); an admin accepts it or denies it with a reason.
static const social_request* handle_request_own(const social_snapshot* d){
  for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_HANDLE_REQUEST&&d->requests[i].actor_id==d->self_id)return &d->requests[i];
  return NULL;
}
static int handle_requests_waiting(const social_snapshot* d){
  int n=0;for(size_t i=0;i<d->request_count;i++)if(d->requests[i].type==SOCIAL_HANDLE_REQUEST&&own_decidable(d,&d->requests[i]))n++;
  return n;
}
static bool handle_fits(const char* handle){
  size_t length=strlen(handle);if(length<3||length>SOCIAL_HANDLE_LIMIT)return false;
  for(size_t k=0;k<length;k++)if(!isalnum((unsigned char)handle[k])&&handle[k]!='_')return false;
  return true;
}
// My Profile: the player's own @handle is a link (profile_header) that opens this popup, to ask the community
// admins for another handle: the current one, the request still waiting if there is one, and the new one.
static bool handle_request_wanted;
static void handle_request_open(void){handle_request_wanted=true;}
static void handle_request_popup(const social_snapshot* d,const social_profile* p){
  static char wanted[SOCIAL_HANDLE_LIMIT+1];
  // Opened and drawn under the same name: the modal's title.
  const char* title=LocalizeLabel("TEXT_HANDLE_CHANGE_TITLE");
  if(handle_request_wanted){handle_request_wanted=false;wanted[0]=0;igOpenPopup_Str(title,0);}
  ImGuiViewport* view=igGetMainViewport();igSetNextWindowPos((ImVec2){view->WorkPos.x+view->WorkSize.x*.5f,view->WorkPos.y+view->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){430,0},ImGuiCond_Always);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  bool open=igBeginPopupModal(title,NULL,ImGuiWindowFlags_NoResize|ImGuiWindowFlags_AlwaysAutoResize);
  igPopStyleVar(1);
  if(!open)return;
  const social_request* waiting=handle_request_own(d);char line[160];
  // The current handle, large and centred, as the thing the request changes.
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
   snprintf(line,sizeof(line),"@%s",p->handle);if(bold)igPushFont(bold,bold->LegacySize*1.25f);centered_heading(line,(ImVec4){.55f,.82f,1,1});if(bold)igPopFont();}
  if(waiting){snprintf(line,sizeof(line),LocalizeText("TEXT_HANDLE_WAITING"),waiting->handle);centered_heading(line,(ImVec4){1,.72f,.3f,1});}
  igSpacing();igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_HANDLE_REQUEST_ABOUT"));igPopTextWrapPos();igSpacing();
  igSetNextItemWidth(-1);if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
  bool entered=igInputTextWithHint("##wanted_handle",LocalizeText("TEXT_UNIQUE_HANDLE_4FEB3140"),wanted,sizeof(wanted),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
  for(char* c=wanted;*c;c++)*c=(char)tolower((unsigned char)*c);
  bool fits=handle_fits(wanted)&&strcmp(wanted,p->handle);
  if(fits)igTextColored((ImVec4){.4f,1,.5f,1}," %s",LocalizeText("TEXT_ACCOUNT_HANDLE_OK"));
  else igTextColored(wanted[0]?(ImVec4){1,.72f,.3f,1}:(ImVec4){.65f,.7f,.75f,1},"%s",LocalizeText("TEXT_HANDLE_3_24_LETTERS_DIGITS_OR_UNDERSCORES_8277AEE5"));
  igSpacing();
  igBeginDisabled(!fits);
  if((colored_action(LocalizeLabel(waiting?"TEXT_HANDLE_REQUEST_AGAIN":"TEXT_HANDLE_REQUEST_SEND"),true)||entered)&&fits){run((social_command){.action=SOCIAL_REQUEST_HANDLE,.code=wanted});igCloseCurrentPopup();}
  igEndDisabled();
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  igEndPopup();
}
// The admins' tab: each request with who asks, the handle they have and the one they want.
static void handle_requests_admin(const social_snapshot* d){
  static char reason[128];static social_id reason_for;bool any=false;
  for(size_t i=0;i<d->request_count;i++){
    const social_request* r=&d->requests[i];const social_profile* asking=social_get_profile(d,r->actor_id);
    if(r->type!=SOCIAL_HANDLE_REQUEST||!own_decidable(d,r)||!asking)continue;
    any=true;igPushID_Int((int)r->id);admin_card_begin("handle_request");
    user_link(d,asking->id,name_of(d,asking->id));
    char change[120];snprintf(change,sizeof(change),"@%s  \xe2\x86\x92  @%s",asking->handle,r->handle);
    igSameLine(0,12);igTextColored((ImVec4){.55f,.82f,1,1},"%s",change);
    char stamp[32];date_text(r->created_at,stamp,sizeof(stamp));igSameLine(0,12);igTextDisabled("%s",stamp);
    // One reason box at a time: typing in another request's starts afresh.
    char* typed=reason_for==r->id?reason:"";char local[128];snprintf(local,sizeof(local),"%s",typed);
    igSetNextItemWidth(-1);if(igInputTextWithHint("##handle_reason",LocalizeText("TEXT_HANDLE_DENY_REASON"),local,sizeof(local),0,NULL,NULL)){reason_for=r->id;snprintf(reason,sizeof(reason),"%s",local);}
    if(colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"),true))run((social_command){.action=SOCIAL_ACCEPT_REQUEST,.item_id=r->id});
    igSameLine(0,-1);bool has_reason=reason_for==r->id&&reason[strspn(reason," ")];
    igBeginDisabled(!has_reason);
    if(colored_action(LocalizeLabel("TEXT_DENY_05A2D733"),false)&&run((social_command){.action=SOCIAL_REJECT_REQUEST,.item_id=r->id,.text=reason})){reason[0]=0;reason_for=0;}
    igEndDisabled();
    if(!has_reason&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_HANDLE_DENY_NEEDS_REASON"));
    admin_card_end();igPopID();
  }
  if(!any)centered_heading(LocalizeText("TEXT_HANDLE_NO_REQUESTS"),(ImVec4){.65f,.7f,.75f,1});
}
