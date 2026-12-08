// The account switcher (NEXT_FEATURE_SET.md C17, 2026-11-23): up to three accounts signed in on this PC, each a profile
// card with Log in (switch to it) and Log out, and Add account while fewer than three. It uses the sign-in slots the
// developers' Debug Accounts use (social_identity.c, a protected file per slot): slots 0..2 are a player's. One account
// always stays signed in (Log out is off on the last one), and logins and switches are 30 s apart (the server holds a
// login to it too, backend installs.go). In a game nothing switches: the game's results go to the account playing.
// A card's name and badges are remembered from when that account was signed in (account_cards.txt), since a switch
// is needed to ask the server about another account. One New bubble on the button, a new feature of its own.
static bool install_id(char out[33]);
#define ACCOUNT_SLOTS 3
#define ACCOUNT_SWITCH_GAP 30
#define ACCOUNT_CARDS_FILE "account_cards.txt"
#define ACCOUNTS_KEY "ACCOUNT_SWITCHER"
typedef struct account_card { social_id id; char name[64], handle[40]; bool vip, verified;
  // The profile picture (2026-11-23), kept in account_avatar_<slot>.bin beside the cards; else its colour and initial.
  bool has_avatar; uint64_t avatar_hash; uint32_t avatar[4096]; float color[3]; } account_card;
static account_card account_cards[ACCOUNT_SLOTS];
static bool account_cards_loaded, accounts_open;
static double accounts_last_switch = -1000;
// The install a login comes from, sent with the next password login only (remote_social_service.c): set by Add account.
extern char social_login_install[33];

static void account_avatar_file(unsigned slot,char* out,size_t size){snprintf(out,size,"account_avatar_%u.bin",slot);}
static void account_avatar_load(unsigned slot){
  char name[40];account_avatar_file(slot,name,sizeof(name));FILE* f=userdata_fopen(name,"rb");if(!f)return;account_card* c=&account_cards[slot];
  uint64_t hash=0;float color[3];if(fread(&hash,sizeof(hash),1,f)==1&&fread(color,sizeof(color),1,f)==1){memcpy(c->color,color,sizeof(color));if(hash&&fread(c->avatar,sizeof(c->avatar),1,f)==1){c->has_avatar=true;c->avatar_hash=hash;}}
  fclose(f);
}
static void account_avatar_save(unsigned slot){
  char name[40];account_avatar_file(slot,name,sizeof(name));FILE* f=userdata_fopen(name,"wb");if(!f)return;const account_card* c=&account_cards[slot];
  uint64_t hash=c->has_avatar?c->avatar_hash:0;fwrite(&hash,sizeof(hash),1,f);fwrite(c->color,sizeof(c->color),1,f);if(hash)fwrite(c->avatar,sizeof(c->avatar),1,f);fclose(f);
}
static void account_cards_load(void){
  if(account_cards_loaded)return;account_cards_loaded=true;for(unsigned s=0;s<ACCOUNT_SLOTS;s++)account_avatar_load(s);FILE* f=userdata_fopen(ACCOUNT_CARDS_FILE,"r");if(!f)return;
  char line[256];while(fgets(line,sizeof(line),f)){unsigned slot,vip,verified;unsigned long id;char handle[40]={0},name[64]={0};
    if(sscanf(line,"%u|%lu|%u|%u|%39[^|]|%63[^\n]",&slot,&id,&vip,&verified,handle,name)>=5&&slot<ACCOUNT_SLOTS){account_card* c=&account_cards[slot];c->id=(social_id)id;c->vip=vip;c->verified=verified;snprintf(c->handle,sizeof(c->handle),"%s",handle);snprintf(c->name,sizeof(c->name),"%s",name);}}
  fclose(f);
}
static void account_cards_save(void){
  FILE* f=userdata_fopen(ACCOUNT_CARDS_FILE,"w");if(!f)return;
  for(unsigned s=0;s<ACCOUNT_SLOTS;s++){const account_card* c=&account_cards[s];if(c->id)fprintf(f,"%u|%lu|%u|%u|%s|%s\n",s,(unsigned long)c->id,c->vip,c->verified,c->handle[0]?c->handle:"-",c->name);}
  fclose(f);
}
// The signed-in account's card, kept up to date.
static void account_cards_remember(const social_snapshot* d){
  account_cards_load();unsigned slot=service.debug_slot;if(slot>=ACCOUNT_SLOTS||!d->available||!d->self_id)return;
  const social_profile* me=social_get_profile(d,d->self_id);if(!me)return;account_card* c=&account_cards[slot];
  // The picture: saved when it changed.
  uint64_t hash=me->has_avatar?me->avatar_hash:0;if(hash!=(c->has_avatar?c->avatar_hash:0)||memcmp(c->color,me->avatar_color,sizeof(c->color))){
    c->has_avatar=me->has_avatar;c->avatar_hash=hash;if(me->has_avatar)memcpy(c->avatar,me->avatar,sizeof(c->avatar));memcpy(c->color,me->avatar_color,sizeof(c->color));account_avatar_save(slot);}
  if(c->id==me->id&&c->vip==me->vip&&c->verified==me->verified&&!strcmp(c->handle,me->handle)&&!strcmp(c->name,me->name))return;
  c->id=me->id;c->vip=me->vip;c->verified=me->verified;snprintf(c->handle,sizeof(c->handle),"%s",me->handle);snprintf(c->name,sizeof(c->name),"%s",me->name);account_cards_save();
}
static bool account_slot_signed_in(unsigned slot){social_session s;return social_identity_debug_read(slot,&s)&&s.user_id;}
static int accounts_signed_in(void){int n=0;for(unsigned s=0;s<ACCOUNT_SLOTS;s++)n+=account_slot_signed_in(s);return n;}
static int accounts_wait(void){double left=ACCOUNT_SWITCH_GAP-(igGetTime()-accounts_last_switch);return left>0?(int)ceil(left):0;}

// The button under the profile's cogwheel.
static void accounts_button(ImVec2 at,float side){
  ImVec2 back;igGetCursorScreenPos(&back);igSetCursorScreenPos(at);
  if(icon_button("##accounts",0xea43,side)){accounts_open=!accounts_open;}
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_ACCOUNTS_TIP"));
  if(!ui_settings_seen(ACCOUNTS_KEY))ui_settings_new_bubble_for(lo.x-ui_settings_new_bubble_width()-4,lo.y,hi.y-lo.y,ACCOUNTS_KEY);
  // Back where it was, with an empty item there: a card may end right after it (ImGui wants an item after a move).
  igSetCursorScreenPos(back);igDummy((ImVec2){0,0});
}
static void accounts_switch(unsigned slot){accounts_last_switch=igGetTime();debug_switch_account(slot);accounts_open=false;}
// One card: the picture's initial, name and @handle with their badges, Current, and the card's buttons.
static void account_card_draw(unsigned slot,bool current,bool in_game,int wait,int signed_in){
  const account_card* c=&account_cards[slot];igPushID_Int((int)slot);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,current?(ImVec4){.12f,.2f,.28f,1}:(ImVec4){.11f,.14f,.17f,1});igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
  ui_social_begin_child("##account_card",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
  ImVec2 at;igGetCursorScreenPos(&at);float r=igGetFontSize()*1.1f;ImDrawList* draw=igGetWindowDrawList();
  const char* name=c->name[0]?c->name:c->handle[0]?c->handle:"?";
  if(c->has_avatar)draw_picture_shape(c->avatar,64,64,at,(ImVec2){r*2,r*2},true);
  else{bool colored=c->color[0]||c->color[1]||c->color[2];ImDrawList_AddCircleFilled(draw,(ImVec2){at.x+r,at.y+r},r,colored?igColorConvertFloat4ToU32((ImVec4){c->color[0],c->color[1],c->color[2],1}):0xff8a5a46,24);
    char initial[8]={0};{size_t n=1;while(name[n]&&((unsigned char)name[n]&0xc0)==0x80)n++;memcpy(initial,name,n<7?n:7);}
    ImVec2 size;igCalcTextSize(&size,initial,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+r-size.x*.5f,at.y+r-size.y*.5f},0xffffffff,initial,NULL);}
  igSetCursorScreenPos((ImVec2){at.x+r*2+10,at.y});igBeginGroup();
  igTextUnformatted(name,NULL);
  if(c->verified){igSameLine(0,6);igTextColored((ImVec4){.35f,.7f,1,1},"%s","\xEE\xA8\x90");}
  if(c->vip){igSameLine(0,6);ImVec2 g;igGetCursorScreenPos(&g);float gem=igGetFontSize()*.85f;ui_social_vip_icon(g.x,g.y+2,gem,0);igDummy((ImVec2){gem,gem});}
  igTextDisabled("@%s",c->handle[0]?c->handle:"?");
  if(current){igSameLine(0,8);igTextColored((ImVec4){.45f,.8f,1,1},"%s",LocalizeText("TEXT_ACCOUNTS_CURRENT"));}
  igEndGroup();
  // Log in (another account), Log out (never the last one).
  const char* login=LocalizeLabel("TEXT_ACCOUNTS_LOGIN");const char* logout=LocalizeLabel("TEXT_ACCOUNTS_LOGOUT");
  // Measure the label actually drawn: with the countdown it is wider than plain Log in.
  char label[96];if(wait)snprintf(label,sizeof(label),"%s (%ds)###login",LocalizeText("TEXT_ACCOUNTS_LOGIN"),wait);else snprintf(label,sizeof(label),"%s",login);
  float row=(current?0:action_width(label)+igGetStyle()->ItemSpacing.x)+action_width(logout);ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-row));
  if(!current){
    igBeginDisabled(wait>0||in_game);if(colored_action(label,true))accounts_switch(slot);igEndDisabled();
    if(in_game&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_ACCOUNTS_IN_GAME"));igSameLine(0,-1);}
  igBeginDisabled(signed_in<=1||in_game);
  if(colored_action(logout,false)){social_identity_forget_real_slot(slot);memset(&account_cards[slot],0,sizeof(account_card));account_cards_save();account_avatar_save(slot);
    if(current){for(unsigned s=0;s<ACCOUNT_SLOTS;s++)if(s!=slot&&account_slot_signed_in(s)){accounts_switch(s);break;}}
    show_toast(LocalizeText("TEXT_LOGGED_OUT"),false);}
  igEndDisabled();if(signed_in<=1&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_ACCOUNTS_LAST_ONE"));
  igEndChild();igPopStyleVar(1);igPopStyleColor(1);igPopID();igDummy((ImVec2){0,4});
}
static void draw_accounts_window(void){
  if(!accounts_open||!social_env)return;
  ui_settings_mark_seen(ACCOUNTS_KEY);account_cards_load();
  bool in_game=social_env->usr->gdata.conn!=DISCONNECTED;int wait=accounts_wait(),signed_in=accounts_signed_in();
  ImGuiViewport* v=igGetMainViewport();igSetNextWindowPos((ImVec2){v->WorkPos.x+v->WorkSize.x*.5f,v->WorkPos.y+v->WorkSize.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  igSetNextWindowSize((ImVec2){440,0},ImGuiCond_Appearing);
  ImGuiStyle saved=ui_social_theme_begin();igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  char title[96];snprintf(title,sizeof(title),"%s###accounts_window",LocalizeText("TEXT_ACCOUNTS_TITLE"));
  if(igBegin(title,&accounts_open,ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize)){
    ui_social_theme_background();
    char count[64];snprintf(count,sizeof(count),LocalizeText("TEXT_ACCOUNTS_COUNT"),signed_in,ACCOUNT_SLOTS);centered_heading(count,(ImVec4){.65f,.7f,.75f,1});igSpacing();
    unsigned current=service.debug_slot;int free_slot=-1;
    for(unsigned s=0;s<ACCOUNT_SLOTS;s++){if(account_slot_signed_in(s)){if(!account_cards[s].id)snprintf(account_cards[s].handle,sizeof(account_cards[s].handle),"%s","?");account_card_draw(s,s==current,in_game,wait,signed_in);}else if(free_slot<0)free_slot=(int)s;}
    if(free_slot>=0){char add[96];if(wait)snprintf(add,sizeof(add),"+ %s (%ds)###add_account",LocalizeText("TEXT_ACCOUNTS_ADD"),wait);else snprintf(add,sizeof(add),"+ %s###add_account",LocalizeText("TEXT_ACCOUNTS_ADD"));
      ImVec2 room;igGetContentRegionAvail(&room);igBeginDisabled(wait>0||in_game);
      if(igButton(add,(ImVec2){room.x,igGetFrameHeight()*1.6f})){char id[33];if(install_id(id))snprintf(social_login_install,sizeof(social_login_install),"%s",id);accounts_switch((unsigned)free_slot);}
      igEndDisabled();if(in_game&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_ACCOUNTS_IN_GAME"));}
    else igTextDisabled("%s",LocalizeText("TEXT_ACCOUNTS_FULL"));
    if(igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))accounts_open=false;
  }
  igEnd();igPopStyleVar(1);ui_social_theme_end(saved);
}
