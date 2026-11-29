// Gifts, the inventory, timed VIP and the daily quests (backend gifts.go, wallet.go, quests.go).
//
// A gift is sent from the gift box button beside a chat's input (or Gift in the inventory): VIP items (one for each
// claimer) or quest/clan points (one claimer takes them all, or 5 or 10 split them), a note, an expiry and where it
// goes. In the chat it is a card in the style of a shared clip, with Claim, or who claimed it.
// The Rewards page of My Profile gains Quests (daily, weekly, milestones), the timed VIP items in the store, the
// Inventory (Use and Gift) and the VIP page (status, time left, activating VIP items).

// Defined further down social_ui.c (tentative definitions: the same variables).
static int profile_settings_page;
static bool clan_store_focus;
// The Rewards page's tabs, and the one to bring forward next (-1 none).
enum {REWARDS_TAB_POINTS,REWARDS_TAB_QUESTS,REWARDS_TAB_STORE,REWARDS_TAB_INVENTORY,REWARDS_TAB_VIP};
static int rewards_tab_request=-1;
// The full-screen Rewards Center (rewards_center.inc) holds the tabs; opening Rewards from anywhere opens it.
static bool rewards_center_open;
static void rewards_center_entry(const social_snapshot* d);
static void rewards_open(int tab){raise_window(&my_profile_open);my_profile_settings=true;profile_settings_page=6;rewards_tab_request=tab;rewards_center_open=true;}
static void rewards_open_store(void){rewards_open(REWARDS_TAB_STORE);}

// New-feature discovery keys (registered in settings.c): the Rewards page's three new tabs, the timed VIP of the store,
// the chat's gift box button.
// The day runs (2026-11-22), added to the weekly quests later: each its own bubble on its card.
static const char* const quest_day_run_keys[3]={"QUEST_LOGIN_DAYS","QUEST_CHAT_DAYS","QUEST_PLAY_DAYS"};
static const char* const rewards_new_keys[]={"REWARDS_CENTER","REWARDS_QUESTS_TAB","REWARDS_INVENTORY_TAB","REWARDS_VIP_TAB","REWARDS_STORE_VIP_TIMED","TAG_SLOTS","PROFILE_DECORATION","QUEST_LOGIN_DAYS","QUEST_CHAT_DAYS","QUEST_PLAY_DAYS"};
// The Quests tab's bubble: the tab itself while new, then the first day run not seen yet.
static const char* quests_tab_new_key(void){if(!ui_settings_seen("REWARDS_QUESTS_TAB"))return "REWARDS_QUESTS_TAB";for(int i=0;i<3;i++)if(!ui_settings_seen(quest_day_run_keys[i]))return quest_day_run_keys[i];return NULL;}
static int rewards_discovery_count(void){int n=0;for(size_t i=0;i<sizeof(rewards_new_keys)/sizeof(rewards_new_keys[0]);i++)if(!ui_settings_seen(rewards_new_keys[i]))n++;return n;}
// A "New" bubble at the right of the last item until the key is seen; clicking the bubble clears it.
static void item_new_bubble(const char* key){if(ui_settings_seen(key))return;ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,key);}

// New items in the inventory (backend inventory_new.go): a count on each step of the way to them (the settings
// cogwheel, Rewards, Inventory, the item's row). Leaving the Inventory tab after it was shown, or clicking a row's
// bubble, marks them seen; opening the cogwheel or Rewards does not.
static int inventory_new_index(int kind){return kind>=SOCIAL_ITEM_VIP7&&kind<=SOCIAL_ITEM_VIP_PERMANENT?kind-1:kind==SOCIAL_ITEM_TAG_SLOT?3:-1;}
static int inventory_new_of(const social_snapshot* d,int kind){int i=inventory_new_index(kind);if(i>=0)return d->wallet.new_items[i];const social_decoration* x=decoration_find(d,kind);return x?x->fresh:0;}
static bool inventory_new_held(const social_snapshot* d,int i){return i<3?d->wallet.vip[i]>0:d->wallet.tag_slot_items>0;}
static int inventory_new_total(const social_snapshot* d){int n=0;for(int i=0;i<4;i++)if(inventory_new_held(d,i))n+=d->wallet.new_items[i]>0?d->wallet.new_items[i]:0;for(size_t i=0;i<d->decoration_count;i++)if(d->decorations[i].count>0)n+=d->decorations[i].fresh;return n;}
static int inventory_shown_frame,inventory_seen_mask;
static void inventory_seen_flush(const social_snapshot* d){
  if(!inventory_shown_frame||igGetFrameCount()-inventory_shown_frame<=1)return;
  inventory_shown_frame=0;if(d->available&&inventory_seen_mask)run((social_command){.action=SOCIAL_INVENTORY_SEEN,.value=-inventory_seen_mask});inventory_seen_mask=0;
}
static const social_gift* gift_by_id(const social_snapshot* d,social_id id){for(size_t i=0;i<d->gift_count;i++)if(d->gifts[i].id==id)return &d->gifts[i];return NULL;}
static bool gift_vip(int kind){return kind>=SOCIAL_ITEM_VIP7&&kind<=SOCIAL_ITEM_VIP_PERMANENT;}
// Items given one by one (VIP and snake tag slots), as against points.
static bool gift_unit(int kind){return gift_vip(kind)||kind==SOCIAL_ITEM_TAG_SLOT||decoration_item(kind);}
static const char* gift_item_name(int kind){
  static const char* const keys[]={"","TEXT_GIFT_ITEM_VIP7","TEXT_GIFT_ITEM_VIP30","TEXT_GIFT_ITEM_VIP_PERMANENT","TEXT_GIFT_ITEM_QUEST_POINTS","TEXT_GIFT_ITEM_CLAN_POINTS","TEXT_ITEM_TAG_SLOT"};
  if(decoration_item(kind))return LocalizeLegacyText("Profile Decoration");
  return LocalizeText(keys[kind>=1&&kind<=SOCIAL_ITEM_TAG_SLOT?kind:0]);
}
static ImVec4 gift_item_color(int kind){if(decoration_item(kind))return (ImVec4){.87f,.68f,1,1};return gift_vip(kind)?(ImVec4){.77f,.55f,1,1}:kind==SOCIAL_ITEM_TAG_SLOT?(ImVec4){.47f,.86f,.78f,1}:kind==SOCIAL_ITEM_QUEST_POINTS?(ImVec4){1,.82f,.4f,1}:(ImVec4){.42f,.84f,.8f,1};}
// The item's picture: a rounded tile in its colour with the VIP diamond, or the quest points coin (as the Points tab)
// or the clan points shield; a count in its corner when given.
// tile: false draws the item alone, without its tile (the reward animations' flying item, reward_fx.inc).
static void gift_item_picture_on(ImDrawList* draw,ImVec2 at,float side,int kind,const char* count,bool tile){
  ImVec4 c=gift_item_color(kind);
  if(tile){ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+side,at.y+side},igColorConvertFloat4ToU32((ImVec4){c.x*.3f,c.y*.3f,c.z*.3f,1}),6,0);
    ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},igColorConvertFloat4ToU32((ImVec4){c.x,c.y,c.z,.5f}),6,0,1);}
  if(gift_vip(kind))draw_vip_badge_on(draw,(ImVec2){at.x+side*.18f,at.y+side*.18f},side*.64f);
  else if(decoration_item(kind))decoration_avatar(draw,(ImVec2){at.x+side*.5f,at.y+side*.5f},side*.26f,9,NULL);
  else if(kind==SOCIAL_ITEM_TAG_SLOT){
    // A tag on its string, as the Snake Tags button draws it.
    ImU32 ink=igColorConvertFloat4ToU32(c);float x=at.x+side*.12f,y=at.y+side*.12f,s=side*.76f;
    ImVec2 a={x+s*.08f,y+s*.5f},b={x+s*.38f,y+s*.2f},cc={x+s*.92f,y+s*.2f},e={x+s*.92f,y+s*.8f},f={x+s*.38f,y+s*.8f};
    ImDrawList_PathLineTo(draw,a);ImDrawList_PathLineTo(draw,b);ImDrawList_PathLineTo(draw,cc);ImDrawList_PathLineTo(draw,e);ImDrawList_PathLineTo(draw,f);ImDrawList_PathStroke(draw,ink,ImDrawFlags_Closed,2);
    ImDrawList_AddCircleFilled(draw,(ImVec2){x+s*.36f,y+s*.5f},s*.07f,ink,0);
  }
  else{char glyph[5];emoji_utf8(kind==SOCIAL_ITEM_QUEST_POINTS?0xe93b:0xe9b4,glyph);float size=side*.5f;ImVec2 text;ImFont_CalcTextSizeA(&text,igGetFont(),size,FLT_MAX,0,glyph,NULL,NULL);
    ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){at.x+(side-text.x)*.5f,at.y+(side-text.y)*.5f},igColorConvertFloat4ToU32(c),glyph,NULL,0,NULL);}
  if(count&&count[0]){float size=igGetFontSize()*.75f;ImVec2 text;ImFont_CalcTextSizeA(&text,igGetFont(),size,FLT_MAX,0,count,NULL,NULL);ImVec2 max={at.x+side-2,at.y+side-2},min={max.x-text.x-6,max.y-text.y-2};
    ImDrawList_AddRectFilled(draw,min,max,0xc0000000,3,0);ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){min.x+3,min.y+1},0xffffffff,count,NULL,0,NULL);}
}
static void gift_item_picture(ImVec2 at,float side,int kind,const char* count){gift_item_picture_on(igGetWindowDrawList(),at,side,kind,count,true);}
// "6 d 23 h", "5 h 40 min", "12 min".
static const char* gift_time_left(int64_t seconds,char* out,size_t size){
  if(seconds<60)seconds=60;
  if(seconds>=86400)snprintf(out,size,LocalizeText("TEXT_GIFT_TIME_DAYS"),(int)(seconds/86400),(int)(seconds/3600%24));
  else if(seconds>=3600)snprintf(out,size,LocalizeText("TEXT_GIFT_TIME_HOURS"),(int)(seconds/3600),(int)(seconds/60%60));
  else snprintf(out,size,LocalizeText("TEXT_GIFT_TIME_MINUTES"),(int)(seconds/60));
  return out;
}

// "Claimed by @a, @b +3": each handle opens its profile.
static void gift_claimers(const social_snapshot* d,const social_gift* g){
  igTextDisabled("%s",LocalizeText("TEXT_GIFT_CLAIMED_BY"));
  size_t shown=g->claimer_count<3?g->claimer_count:3;
  for(size_t i=0;i<shown;i++){igSameLine(0,4);char handle[40];snprintf(handle,sizeof(handle),"@%s%s",g->claimers[g->claimer_count-1-i].handle,i+1<shown?",":"");igPushID_Int((int)i);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.65f,1,1});user_link(d,g->claimers[g->claimer_count-1-i].id,handle);igPopStyleColor(1);igPopID();}
  int more=g->claims-g->left-(int)shown;if(more>0){igSameLine(0,4);igTextDisabled("+%d",more);}
}

// The card under a message that carries a gift.
static void gift_card(const social_snapshot* d,const social_message* message){
  const social_gift* g=gift_by_id(d,message->gift);
  if(!g){igTextDisabled("%s",LocalizeText("TEXT_GIFT_GONE"));return;}
  igPushID_Int((int)g->id);
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
  // As wide as the message's text column (chat text wraps there too), so its lines are not cramped.
  float width=fmaxf(room.x-60,220),side=56,pad=8;
  // Its own splitter: the window's may already be split (a table).
  static ImDrawListSplitter* splitter;if(!splitter)splitter=ImDrawListSplitter_ImDrawListSplitter();
  ImDrawList* draw=igGetWindowDrawList();ImDrawListSplitter_Split(splitter,draw,2);ImDrawListSplitter_SetCurrentChannel(splitter,draw,1);
  igSetCursorScreenPos((ImVec2){at.x+pad,at.y+pad});ImVec2 picture;igGetCursorScreenPos(&picture);igDummy((ImVec2){side,side});
  char count[24]="";if(gift_unit(g->kind)){if(g->claims>1)snprintf(count,sizeof(count),"x%d",g->claims);}else snprintf(count,sizeof(count),"%d",g->each*g->claims);
  gift_item_picture(picture,side,g->kind,count);
  igSameLine(0,10);igBeginGroup();igPushTextWrapPos(igGetCursorPosX()+width-side-pad*2-10-(g->sponsored?70:0));
  igTextColored(gift_item_color(g->kind),"%s",g->decoration_name[0]?g->decoration_name:gift_item_name(g->kind));
  // What one claim gives, how many, and how long it stays open.
  char line[200],what[96],left[48];time_t now=time(NULL);
  if(gift_unit(g->kind))snprintf(what,sizeof(what),"%s",LocalizeText(g->claims>1?"TEXT_GIFT_ONE_EACH":"TEXT_GIFT_ONE_CLAIM"));
  else if(g->claims>1)snprintf(what,sizeof(what),LocalizeText("TEXT_GIFT_POINTS_EACH"),g->each);
  else snprintf(what,sizeof(what),LocalizeText("TEXT_GIFT_POINTS_ALL"),g->each);
  if(!g->ended&&g->left>0&&g->expires_at>now){char expires[64];snprintf(expires,sizeof(expires),LocalizeText("TEXT_GIFT_EXPIRES_IN"),gift_time_left(g->expires_at-now,left,sizeof(left)));snprintf(line,sizeof(line),"%s  ·  %s",what,expires);}
  else snprintf(line,sizeof(line),"%s",what);
  igTextDisabled("%s",line);
  if(g->note[0]){ImVec2 note_at;igGetCursorScreenPos(&note_at);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.86f,.89f,.92f,1});igIndent(8);igTextUnformatted(g->note,NULL);igUnindent(8);igPopStyleColor(1);
    ImVec2 note_end;igGetItemRectMax(&note_end);ImDrawList_AddLine(draw,(ImVec2){note_at.x+2,note_at.y+1},(ImVec2){note_at.x+2,note_end.y-1},0xff6a5a4a,2);}
  // The foot: Claim, or how it went.
  bool expired=g->ended||g->expires_at<=now;
  if(g->claims>1&&!expired&&g->left>0){char status[64];snprintf(status,sizeof(status),LocalizeText("TEXT_GIFT_LEFT"),g->left,g->claims);ImVec2 status_size;igCalcTextSize(&status_size,status,NULL,false,-1);
    // As wide as the card lets it (2026-11-23: a small fixed one before), the count after it.
    float bar=fmaxf(60,width-side-pad*2-10-(g->sponsored?70:0)-status_size.x-8);
    igProgressBar((float)(g->claims-g->left)/(float)g->claims,(ImVec2){bar,igGetTextLineHeight()*.6f},"");igSameLine(0,8);igTextDisabled("%s",status);}
  if(g->mine){igTextColored((ImVec4){.4f,1,.5f,1}," %s",LocalizeText("TEXT_GIFT_YOU_CLAIMED"));if(g->claims>1&&g->left==0){gift_claimers(d,g);}}
  else if(g->left==0&&g->claimer_count>0)gift_claimers(d,g);
  else if(expired)igTextColored((ImVec4){1,.45f,.45f,1},"%s",LocalizeText(g->sponsored?"TEXT_GIFT_EXPIRED":"TEXT_GIFT_EXPIRED_RETURNED"));
  else if(g->sender_id==d->self_id)igTextDisabled("%s",LocalizeText("TEXT_GIFT_YOURS"));
  else{
    bool verified=self_verified(d);char claim[64];
    if(!gift_unit(g->kind)&&g->claims>1)snprintf(claim,sizeof(claim),LocalizeText("TEXT_GIFT_CLAIM_POINTS"),g->each);else snprintf(claim,sizeof(claim),"%s",LocalizeText("TEXT_GIFT_CLAIM"));
    char label[96];snprintf(label,sizeof(label),"%s##claim_gift",claim);
    igBeginDisabled(!verified||!d->available||!g->can_claim);if(colored_action(label,true)&&run((social_command){.action=SOCIAL_CLAIM_GIFT,.item_id=g->id})&&decoration_item(g->kind))reward_fx_sent(SOCIAL_CLAIM_GIFT,g->kind,false);igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){if(!verified)igSetTooltip("%s",LocalizeText("TEXT_GIFT_VERIFY"));else if(!g->can_claim)igSetTooltip("%s",LocalizeLegacyText("You do not meet this decoration’s account requirement"));}
  }
  igPopTextWrapPos();igEndGroup();
  ImVec2 group_end;igGetItemRectMax(&group_end);
  float height=fmaxf(group_end.y,picture.y+side)-at.y+pad;
  ImDrawListSplitter_SetCurrentChannel(splitter,draw,0);
  ImVec2 max={at.x+width,at.y+height};bool hovered=igIsMouseHoveringRect(at,max,true);
  ImDrawList_AddRectFilled(draw,at,max,hovered?0xff3a2e24:0xff2b221b,8,0);
  ImDrawList_AddRect(draw,at,max,hovered?0xffffb060:0x40ffffff,8,0,1);
  if(g->sponsored){const char* text=LocalizeText("TEXT_GIFT_SPONSORED");float size=igGetFontSize()*.72f;ImVec2 t;ImFont_CalcTextSizeA(&t,igGetFont(),size,FLT_MAX,0,text,NULL,NULL);ImVec2 hi={max.x-6,at.y+6+t.y+4},lo={hi.x-t.x-12,at.y+6};
    ImDrawList_AddRectFilled(draw,lo,hi,0xff5c3a20,(hi.y-lo.y)*.5f,0);ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){lo.x+6,lo.y+2},0xffffc58c,text,NULL,0,NULL);}
  ImDrawListSplitter_Merge(splitter,draw);
  igSetCursorScreenPos((ImVec2){at.x,max.y});igDummy((ImVec2){width,2});
  igPopID();
}
// The line above the card: "Developer1 sent a gift! VIP Upgrade".
static void gift_message_line(const social_snapshot* d,const social_message* message){
  const social_gift* g=gift_by_id(d,message->gift);char line[160];snprintf(line,sizeof(line),LocalizeText("TEXT_GIFT_SENT_LINE"),name_of(d,message->sender_id));
  igTextUnformatted(line,NULL);if(!g)return;igSameLine(0,6);
  const char* name=g->decoration_name[0]?g->decoration_name:gift_item_name(g->kind);
  char what[196];if(gift_unit(g->kind)){if(g->claims>1)snprintf(what,sizeof(what),"%dx %s",g->claims,name);else snprintf(what,sizeof(what),"%s",name);}else snprintf(what,sizeof(what),"%d %s",g->each*g->claims,gift_item_name(g->kind));
  igTextColored(gift_item_color(g->kind),"%s",what);
}

// ---- The gift popup ----
static struct {
  bool request; social_channel channel; social_id target; int kind, amount, claims, expiry; bool sponsored; char note[404];
} gift_ui={.claims=0,.expiry=9};
static const int gift_expiry_seconds[10]={1800,3600,7200,21600,43200,86400,172800,259200,432000,604800};
static const char* const gift_expiry_keys[10]={"TEXT_GIFT_EXPIRY_30M","TEXT_GIFT_EXPIRY_1H","TEXT_GIFT_EXPIRY_2H","TEXT_GIFT_EXPIRY_6H","TEXT_GIFT_EXPIRY_12H","TEXT_GIFT_EXPIRY_1D","TEXT_GIFT_EXPIRY_2D","TEXT_GIFT_EXPIRY_3D","TEXT_GIFT_EXPIRY_5D","TEXT_GIFT_EXPIRY_7D"};
static const int gift_claim_counts[3]={1,5,10};
// Opens the popup the next time gift_popup is drawn: into this chat (a DM's player, a clan), with that item picked (0 any).
static void gift_popup_open(social_channel channel,social_id target,int kind){gift_ui.request=true;gift_ui.channel=channel;gift_ui.target=target;gift_ui.kind=kind;gift_ui.amount=1;if(decoration_item(kind))gift_ui.sponsored=false;ui_settings_mark_seen("CHAT_GIFT_BUTTON");}
// How many of an item the player can put in a gift.
static const char* gift_item_label(const social_snapshot* d,int kind){
  const social_decoration* offer=decoration_item(kind)?decoration_find(d,kind):NULL;
  return offer?offer->name:gift_item_name(kind);
}
static int gift_available(const social_snapshot* d,int kind){
  if(decoration_item(kind)){
    const social_decoration* offer=decoration_find(d,kind);
    return !offer?0:gift_ui.sponsored?(offer->available?d->wallet.sponsored_vip_left:0):offer->count;
  }
  if(gift_ui.sponsored)return gift_unit(kind)?d->wallet.sponsored_vip_left:d->wallet.sponsored_left<10000?d->wallet.sponsored_left:10000;
  if(gift_vip(kind))return d->wallet.vip[kind-1];
  if(kind==SOCIAL_ITEM_TAG_SLOT)return d->wallet.tag_slot_items;
  return (int)floor(kind==SOCIAL_ITEM_QUEST_POINTS?d->self_points:d->wallet.clan_points);
}
static const char* gift_destination(const social_snapshot* d,char* out,size_t size){
  if(gift_ui.channel==SOCIAL_GLOBAL)snprintf(out,size,"%s",LocalizeText("TEXT_GLOBAL_CHAT_A3337D96"));
  else if(gift_ui.channel==SOCIAL_REGIONAL)snprintf(out,size,"%s",LocalizeText("TEXT_REGIONAL_CHAT"));
  else if(gift_ui.channel==SOCIAL_PARTY)snprintf(out,size,"%s",LocalizeText("TEXT_PARTY_CHAT"));
  else if(gift_ui.channel==SOCIAL_TEAM){const social_team* t=social_get_team(d,gift_ui.target);snprintf(out,size,"%s: %s",LocalizeText("TEXT_TEAM_CHAT_8801E114"),t?(t->tag[0]?t->tag:t->name):"?");}
  else snprintf(out,size,"%s: @%s",LocalizeText("TEXT_PRIVATE_CHAT_11BBFF5F"),social_get_profile(d,gift_ui.target)?social_get_profile(d,gift_ui.target)->handle:"?");
  return out;
}
// The note: at most 100 characters on 10 lines, cut as it is typed.
static void gift_note_limit(char* note){
  int runes=0,lines=1;for(char* c=note;*c;c++){if(((unsigned char)*c&0xc0)!=0x80){if(runes==100){*c=0;break;}runes++;}if(*c=='\n'){if(lines==10){*c=0;break;}lines++;}}
}
static int gift_note_runes(const char* note){int n=0;for(;*note;note++)if(((unsigned char)*note&0xc0)!=0x80)n++;return n;}
static int gift_note_lines(const char* note){int n=1;for(;*note;note++)if(*note=='\n')n++;return n;}
static void gift_popup(const social_snapshot* d){
  if(gift_ui.request){gift_ui.request=false;igOpenPopup_Str("##gift_popup",0);}
  igSetNextWindowSizeConstraints((ImVec2){380,0},(ImVec2){520,FLT_MAX},NULL,NULL);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
  if(!igBeginPopup("##gift_popup",ImGuiWindowFlags_AlwaysAutoResize)){igPopStyleVar(1);return;}
  const social_profile* me=social_get_profile(d,d->self_id);bool admin=me&&me->community_role>=2;
  {char title[96],glyph[5];emoji_utf8(0xe99f,glyph);snprintf(title,sizeof(title),"%s  %s",glyph,LocalizeText("TEXT_GIFT_SEND_TITLE"));centered_heading(title,(ImVec4){.9f,.94f,1,1});}
  if(!admin)gift_ui.sponsored=false;
  else{const char* a=LocalizeText("TEXT_GIFT_SOURCE_INVENTORY"),*b=LocalizeText("TEXT_GIFT_SOURCE_SPONSORED");center_row(action_width(a)+action_width(b)+igGetStyle()->ItemSpacing.x);
    if(igRadioButton_Bool(a,!gift_ui.sponsored))gift_ui.sponsored=false;igSameLine(0,-1);if(igRadioButton_Bool(b,gift_ui.sponsored))gift_ui.sponsored=true;
    if(igIsItemHovered(0)){char tip[160];snprintf(tip,sizeof(tip),LocalizeText("TEXT_GIFT_SPONSORED_LEFT"),d->wallet.sponsored_vip_left,d->wallet.sponsored_left);igSetTooltip("%s",tip);}}
  igSpacing();
  // The items: the ones the player has (all of them, sponsored).
  int shown=0;if(gift_ui.kind&&gift_available(d,gift_ui.kind)<1)gift_ui.kind=0;
  ui_social_begin_child("gift_item_list",(ImVec2){0,145},ImGuiChildFlags_Borders,0);
  if(igBeginTable("##gift_items",2,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){
    for(size_t i=0;i<SOCIAL_ITEM_TAG_SLOT+d->decoration_count;i++){int kind=i<SOCIAL_ITEM_TAG_SLOT?(int)i+1:d->decorations[i-SOCIAL_ITEM_TAG_SLOT].id;int have=gift_available(d,kind);if(have<1)continue;if(!gift_ui.kind)gift_ui.kind=kind;
      igTableNextColumn();igPushID_Int(kind);ImVec2 at;igGetCursorScreenPos(&at);ImVec2 cell;igGetContentRegionAvail(&cell);
      if(igSelectable_Bool("##item",gift_ui.kind==kind,ImGuiSelectableFlags_NoAutoClosePopups,(ImVec2){cell.x,44})){if(gift_ui.kind!=kind)gift_ui.amount=1;gift_ui.kind=kind;}
      gift_item_picture((ImVec2){at.x+4,at.y+4},36,kind,NULL);
      ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+48,at.y+5},igColorConvertFloat4ToU32(gift_item_color(kind)),gift_item_label(d,kind),NULL);
      char have_text[64];if(gift_ui.sponsored)snprintf(have_text,sizeof(have_text),LocalizeText("TEXT_GIFT_SPONSORED_HAVE"),have);else snprintf(have_text,sizeof(have_text),LocalizeText(gift_unit(kind)?"TEXT_GIFT_IN_INVENTORY":"TEXT_GIFT_POINTS_AVAILABLE"),have);
      ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+48,at.y+5+igGetTextLineHeight()},0xff9ca8b0,have_text,NULL);
      igPopID();shown++;}
    igEndTable();}
  igEndChild();
  if(!shown){
    // Nothing to give: said in the middle, with the way to the store below it.
    igSpacing();centered_heading(LocalizeText("TEXT_GIFT_NOTHING"),(ImVec4){.65f,.7f,.75f,1});center_row(action_width(LocalizeText("TEXT_GIFT_OPEN_STORE")));
    if(igButton(LocalizeLabel("TEXT_GIFT_OPEN_STORE"),(ImVec2){0,0})){rewards_open(REWARDS_TAB_STORE);igCloseCurrentPopup();}
    igSpacing();center_row(action_width(LocalizeText("TEXT_CLOSE_7D9EB7AC")));if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))igCloseCurrentPopup();
    igEndPopup();igPopStyleVar(1);return;
  }
  int most=gift_available(d,gift_ui.kind);bool vip=gift_unit(gift_ui.kind);
  if(vip&&most>25)most=25;if(!vip&&most>10000)most=10000;
  if(gift_ui.amount<1)gift_ui.amount=1;if(gift_ui.amount>most)gift_ui.amount=most;
  igSpacing();
  if(igBeginTable("##gift_form",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){
    igTableSetupColumn("label",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("value",ImGuiTableColumnFlags_WidthStretch,0,0);
    #define GIFT_ROW(key) igTableNextRow(0,0);igTableSetColumnIndex(0);igAlignTextToFramePadding();igTextUnformatted(LocalizeText(key),NULL);igTableSetColumnIndex(1);igSetNextItemWidth(-1);
    GIFT_ROW("TEXT_GIFT_AMOUNT")
    if(vip){igBeginDisabled(most<=1);igSliderInt("##gift_amount",&gift_ui.amount,1,most>1?most:1,"%d",ImGuiSliderFlags_AlwaysClamp);igEndDisabled();}
    else{igInputInt("##gift_amount",&gift_ui.amount,1,10,0);if(gift_ui.amount<1)gift_ui.amount=1;if(gift_ui.amount>most)gift_ui.amount=most;}
    GIFT_ROW("TEXT_GIFT_CLAIMS")
    char each[128];
    if(vip){snprintf(each,sizeof(each),LocalizeText(gift_ui.amount==1?"TEXT_GIFT_VIP_ONE":"TEXT_GIFT_VIP_MANY"),gift_ui.amount,gift_item_label(d,gift_ui.kind));igAlignTextToFramePadding();igTextColored(gift_item_color(gift_ui.kind),"%s",each);}
    else{
      const char* options[3]={LocalizeText("TEXT_GIFT_CLAIMS_ONE"),LocalizeText("TEXT_GIFT_CLAIMS_FIVE"),LocalizeText("TEXT_GIFT_CLAIMS_TEN")};
      igSetNextItemWidth(170);igCombo_Str_arr("##gift_claims",&gift_ui.claims,options,3,3);
      int claims=gift_claim_counts[gift_ui.claims<0||gift_ui.claims>2?0:gift_ui.claims],per=gift_ui.amount/claims,rest=gift_ui.amount%claims;
      igSameLine(0,8);igAlignTextToFramePadding();
      if(per<1)igTextColored((ImVec4){1,.45f,.45f,1},LocalizeText("TEXT_GIFT_TOO_FEW"),claims);
      else if(claims==1){snprintf(each,sizeof(each),LocalizeText("TEXT_GIFT_ONE_GETS_ALL"),gift_ui.amount);igTextColored((ImVec4){1,.82f,.4f,1},"%s",each);}
      else{snprintf(each,sizeof(each),LocalizeText("TEXT_GIFT_PER_CLAIM"),per);igTextColored((ImVec4){1,.82f,.4f,1},"%s",each);if(rest){igSameLine(0,6);igTextDisabled(LocalizeText("TEXT_GIFT_REST_STAYS"),rest);}}
    }
    GIFT_ROW("TEXT_GIFT_EXPIRES")
    if(gift_ui.expiry<0||gift_ui.expiry>9)gift_ui.expiry=9;
    igSliderInt("##gift_expiry",&gift_ui.expiry,0,9,LocalizeText(gift_expiry_keys[gift_ui.expiry]),ImGuiSliderFlags_AlwaysClamp|ImGuiSliderFlags_NoInput);
    GIFT_ROW("TEXT_GIFT_SEND_TO")
    // Where it goes: this chat, global or regional chat, a clan's chat, or a private chat chosen from a second small menu.
    {char destination[128];gift_destination(d,destination,sizeof(destination));char label[160];snprintf(label,sizeof(label),"%s  ##gift_destination",destination);
      if(igButton(label,(ImVec2){-1,0}))igOpenPopup_Str("##gift_destinations",0);
      if(igBeginPopup("##gift_destinations",0)){
        if(igSelectable_Bool(LocalizeLabel("TEXT_GLOBAL_CHAT_A3337D96"),gift_ui.channel==SOCIAL_GLOBAL,0,(ImVec2){0,0})){gift_ui.channel=SOCIAL_GLOBAL;gift_ui.target=0;}
        if(me&&me->region&&igSelectable_Bool(LocalizeLabel("TEXT_REGIONAL_CHAT"),gift_ui.channel==SOCIAL_REGIONAL,0,(ImVec2){0,0})){gift_ui.channel=SOCIAL_REGIONAL;gift_ui.target=0;}
        for(size_t i=0;i<d->team_count;i++){const social_team* team=&d->teams[i];const social_membership* member=social_get_membership(d,team->id,d->self_id);if(!member||social_is_suspended(member)||team->pending_review)continue;
          igPushID_Int((int)team->id);char entry[128];snprintf(entry,sizeof(entry),"%s: %s",LocalizeText("TEXT_TEAM_CHAT_8801E114"),team->tag[0]?team->tag:team->name);
          if(igSelectable_Bool(entry,gift_ui.channel==SOCIAL_TEAM&&gift_ui.target==team->id,0,(ImVec2){0,0})){gift_ui.channel=SOCIAL_TEAM;gift_ui.target=team->id;}igPopID();}
        {const social_party* party=user_party(d,d->self_id);if(party&&igSelectable_Bool(LocalizeLabel("TEXT_PARTY_CHAT"),gift_ui.channel==SOCIAL_PARTY&&gift_ui.target==party->id,0,(ImVec2){0,0})){gift_ui.channel=SOCIAL_PARTY;gift_ui.target=party->id;}}
        if(igBeginMenu(LocalizeLabel("TEXT_PRIVATE_CHAT_11BBFF5F"),true)){int listed=0;
          for(size_t i=0;i<d->user_count;i++){const social_profile* p=&d->users[i];if(p->id==d->self_id||p->id==99999||own_block(d,p->id)||other_block(d,p->id)||!private_conversation_listed(d,p->id))continue;
            char entry[120];snprintf(entry,sizeof(entry),"%s (@%s)###gift_dm%u",p->name,p->handle,p->id);if(igSelectable_Bool(entry,gift_ui.channel==SOCIAL_DM&&gift_ui.target==p->id,0,(ImVec2){0,0})){gift_ui.channel=SOCIAL_DM;gift_ui.target=p->id;igCloseCurrentPopup();}listed++;}
          if(!listed)igTextDisabled("%s",LocalizeText("TEXT_GIFT_NO_PRIVATE_CHATS"));
          igEndMenu();}
        igEndPopup();}}
    GIFT_ROW("TEXT_GIFT_NOTE")
    igInputTextMultiline("##gift_note",gift_ui.note,sizeof(gift_ui.note),(ImVec2){-1,igGetTextLineHeight()*3+8},0,NULL,NULL);gift_note_limit(gift_ui.note);
    {char counter[64];snprintf(counter,sizeof(counter),LocalizeText("TEXT_GIFT_NOTE_COUNT"),gift_note_runes(gift_ui.note),gift_note_lines(gift_ui.note));igTextDisabled("%s",counter);}
    #undef GIFT_ROW
    igEndTable();}
  centered_heading(LocalizeText("TEXT_GIFT_ONCE_EACH"),(ImVec4){.55f,.6f,.66f,1});
  int claims=vip?gift_ui.amount:gift_claim_counts[gift_ui.claims<0||gift_ui.claims>2?0:gift_ui.claims];
  bool ok=gift_ui.kind&&gift_ui.amount>=1&&gift_ui.amount<=most&&(vip||gift_ui.amount>=claims)&&d->available;
  const char* send=LocalizeText("TEXT_GIFT_SEND"),*close=LocalizeText("TEXT_CLOSE_7D9EB7AC");center_row(action_width(send)+action_width(close)+igGetStyle()->ItemSpacing.x);
  igBeginDisabled(!ok);
  if(colored_action(LocalizeLabel("TEXT_GIFT_SEND"),true)){
    char code[16];snprintf(code,sizeof(code),gift_ui.sponsored?"%d;1":"%d",claims);
    if(send_chat_command((social_command){.action=SOCIAL_SEND_GIFT,.item_id=(social_id)gift_ui.kind,.value=gift_ui.amount,.code=code,.duration_seconds=gift_expiry_seconds[gift_ui.expiry],.text=gift_ui.note,.channel=gift_ui.channel,.user_id=gift_ui.target,.team_id=gift_ui.target})){gift_ui.note[0]=0;gift_ui.amount=1;igCloseCurrentPopup();}
  }
  igEndDisabled();igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();igPopStyleVar(1);
}
// The gift box button beside a chat's input. Its "New" bubble goes once the popup has been opened (it shows the feature).
static void gift_button(const social_snapshot* d,social_channel channel,social_id target){
  if(icon_button("##gift_button",0xe99f,igGetFrameHeight()))gift_popup_open(channel,target,0);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_GIFT_BUTTON_TOOLTIP"));
  if(!ui_settings_seen("CHAT_GIFT_BUTTON")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(lo.x-6,lo.y-igGetFontSize()*.55f,igGetFontSize(),"CHAT_GIFT_BUTTON");}
  gift_popup(d);
}

// ---- The Rewards page ----
static void rewards_card_begin(const char* id){igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child(id,(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);}
static void rewards_card_end(void){igEndChild();igPopStyleColor(1);igDummy((ImVec2){0,2});}
static void rewards_balance(const social_snapshot* d){
  char total[160],have[24],clan[24];snprintf(total,sizeof(total),LocalizeText("TEXT_REWARDS_BOTH_BALANCES"),points_text(d->self_points,have,sizeof(have)),points_text(d->wallet.clan_points,clan,sizeof(clan)));centered_heading(total,(ImVec4){.4f,.85f,1,1});
}
// A quest's goal in words, with its target.
static void quest_text(int kind,bool weekly,int target,char* out,size_t size){
  static const char* const daily[SOCIAL_QUEST_KINDS]={"","TEXT_QUEST_D_WARMUP","TEXT_QUEST_D_GROWER","TEXT_QUEST_D_BIG_GROWER","TEXT_QUEST_D_HUNTER","TEXT_QUEST_D_DOUBLE","TEXT_QUEST_D_TIME","TEXT_QUEST_D_SURVIVOR","TEXT_QUEST_D_TOP","TEXT_QUEST_D_DOME_KILLS","TEXT_QUEST_D_DOME_SCORE","TEXT_QUEST_D_CLAN_RUN"};
  static const char* const week[SOCIAL_WEEKLY_KINDS]={"TEXT_QUEST_W_REGULAR","TEXT_QUEST_W_CENTURION","TEXT_QUEST_W_BIG_SNAKE","TEXT_QUEST_W_CONSISTENT","TEXT_QUEST_W_DOME","TEXT_QUEST_W_LOGIN_DAYS","TEXT_QUEST_W_CHAT_DAYS","TEXT_QUEST_W_PLAY_DAYS"};
  const char* key=weekly?(kind>=0&&kind<SOCIAL_WEEKLY_KINDS?week[kind]:""):(kind>0&&kind<SOCIAL_QUEST_KINDS?daily[kind]:"");
  bool minutes=!weekly&&(kind==SOCIAL_QUEST_TIME||kind==SOCIAL_QUEST_SURVIVOR||kind==SOCIAL_QUEST_CLAN_RUN);
  if(!key[0]){snprintf(out,size,"?");return;}
  snprintf(out,size,LocalizeText(key),minutes?target/60:target);
}
static void quest_progress_text(const social_quest* q,bool weekly,char* out,size_t size){
  bool minutes=!weekly&&(q->kind==SOCIAL_QUEST_TIME||q->kind==SOCIAL_QUEST_SURVIVOR||q->kind==SOCIAL_QUEST_CLAN_RUN);
  if(minutes)snprintf(out,size,"%d / %d min",q->progress/60,q->target/60);else snprintf(out,size,"%d / %d",q->progress,q->target);
}
// Quests are drawn as compact tiles in a grid (1-3 columns by width): the goal
// wrapped on top, the reward and the progress figures below it, and a thin bar
// along the bottom. Milestones add a small tier medal and the tier's name.
typedef struct {
  char text[160],reward[48],progress[64];float share;ImVec4 bar;bool done,all_tiers,swap;int tier,slot,claim;const char* new_key;
} quest_tile_info;
static int quest_columns(float width){int n=(int)((width+8)/(300+8));return n<1?1:n>3?3:n;}
static void quest_tile_check(ImDrawList* draw,ImVec2 at,float size,ImU32 color){
  ImVec2 a={at.x+size*.15f,at.y+size*.55f},b={at.x+size*.42f,at.y+size*.8f},c={at.x+size*.88f,at.y+size*.25f};
  ImDrawList_AddLine(draw,a,b,color,2);ImDrawList_AddLine(draw,b,c,color,2);
}
static void quest_tile(const social_snapshot* d,const quest_tile_info* t,float width,float height){
  (void)d;const ImGuiStyle* style=igGetStyle();float bar_height=6;
  igPushID_Int(t->slot);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,style->Colors[ImGuiCol_ChildBg]);
  igPushStyleColor_Vec4(ImGuiCol_Border,t->done?(ImVec4){.4f,1,.5f,.55f}:style->Colors[ImGuiCol_Border]);
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,6);
  ui_social_begin_child("quest_tile",(ImVec2){width,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  ImDrawList* draw=igGetWindowDrawList();ImVec2 room;igGetContentRegionAvail(&room);float inner=room.x,line=igGetTextLineHeight();
  if(t->tier>=0){
    ImVec2 at;igGetCursorScreenPos(&at);achievement_icon(at,line,t->tier,false);igDummy((ImVec2){line,line});igSameLine(0,6);
    igTextColored(achievement_tier_color(t->tier),"%s",LocalizeText((const char*[]){"TEXT_QUEST_BRONZE","TEXT_QUEST_SILVER","TEXT_QUEST_GOLD","TEXT_QUEST_DIAMOND"}[t->tier&3]));
  }
  // Swap: the two-arrow loop in the top-right corner; the goal text wraps short of it.
  float side=igGetFrameHeight(),text_right=0;
  if(t->swap){float top=igGetCursorPosY(),start=igGetCursorPosX();igSetCursorPos((ImVec2){start+inner-side,top});
    if(icon_button("##quest_swap",0xea2e,side))run((social_command){.action=SOCIAL_SWAP_QUEST,.value=t->slot});
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_QUEST_SWAP_HINT"));
    igSetCursorPos((ImVec2){start,top});text_right=start+inner-side-6;}
  igPushTextWrapPos(text_right);igTextColored(t->done?(ImVec4){.75f,.8f,.85f,1}:(ImVec4){.93f,.95f,.97f,1},"%s",t->text);igPopTextWrapPos();
  // The bottom row: reward on the left; progress, Completed or Swap on the right.
  float frame=igGetFrameHeight();igSetCursorPosY(height-style->WindowPadding.y-bar_height-4-frame);
  float left=igGetCursorPosX();
  igAlignTextToFramePadding();
  if(t->all_tiers)igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_QUEST_ALL_TIERS"));
  else igTextColored(t->done?(ImVec4){.7f,.62f,.4f,1}:(ImVec4){1,.82f,.4f,1},"%s",t->reward);
  if(t->new_key)item_new_bubble(t->new_key);
  if(t->claim){
    // A finished quest whose points wait: a blue Claim button on the right.
    const char* label=LocalizeText("TEXT_REWARD_CLAIM");igSameLine(0,0);igSetCursorPosX(left+inner-action_width(label));
    igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.38f,.82f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.5f,1,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.08f,.3f,.68f,1});
    if(igButton(LocalizeLabel("TEXT_REWARD_CLAIM"),(ImVec2){0,0})&&run((social_command){.action=SOCIAL_CLAIM_REWARD,.value=t->claim}))reward_fx_sent(SOCIAL_CLAIM_REWARD,SOCIAL_ITEM_QUEST_POINTS,false);
    igPopStyleColor(3);
  }else if(t->done){
    const char* done=LocalizeText("TEXT_QUEST_DONE");ImVec2 size;igCalcTextSize(&size,done,NULL,false,-1);float w=line+4+size.x;
    igSameLine(0,0);igSetCursorPosX(left+inner-w);ImVec2 at;igGetCursorScreenPos(&at);
    quest_tile_check(draw,(ImVec2){at.x,at.y+(frame-line)*.5f},line,igColorConvertFloat4ToU32((ImVec4){.4f,1,.5f,1}));
    igSetCursorPosX(left+inner-size.x);igTextColored((ImVec4){.4f,1,.5f,1},"%s",done);
  }else{
    ImVec2 size;igCalcTextSize(&size,t->progress,NULL,false,-1);
    igSameLine(0,0);igSetCursorPosX(left+inner-size.x);igTextColored((ImVec4){.62f,.68f,.74f,1},"%s",t->progress);
  }
  // The thin progress bar.
  igSetCursorPosY(height-style->WindowPadding.y-bar_height);
  {ImVec2 at;igGetCursorScreenPos(&at);float share=t->share<0?0:t->share>1?1:t->share;ImVec2 end={at.x+inner,at.y+bar_height};
    ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32((ImVec4){1,1,1,.08f}),bar_height*.5f,0);
    if(share>0)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+fmaxf(bar_height,inner*share),end.y},igColorConvertFloat4ToU32(t->bar),bar_height*.5f,0);
    igDummy((ImVec2){inner,bar_height});}
  igEndChild();igPopStyleVar(1);igPopStyleColor(2);igPopID();
}
// A section's tiles in rows of equal height, sized for the longest goal text.
static void quest_grid(const social_snapshot* d,const quest_tile_info* tiles,int count){
  if(count<=0)return;
  const ImGuiStyle* style=igGetStyle();ImVec2 room;igGetContentRegionAvail(&room);float gap=8;int columns=quest_columns(room.x);
  float width=floorf((room.x-gap*(columns-1))/columns),wrap=width-ui_social_window_padding(style->WindowPadding).x*2-2,text=0;bool tiers=false;
  for(int i=0;i<count;i++){ImVec2 size;igCalcTextSize(&size,tiles[i].text,NULL,false,wrap-(tiles[i].swap?igGetFrameHeight()+6:0));if(size.y>text)text=size.y;if(tiles[i].tier>=0)tiers=true;}
  float line=igGetTextLineHeight(),pad=ui_social_window_padding(style->WindowPadding).y;
  float height=pad*2+(tiers?line+style->ItemSpacing.y:0)+text+style->ItemSpacing.y+igGetFrameHeight()+4+6+2;
  for(int i=0;i<count;i++){if(i%columns)igSameLine(0,gap);quest_tile(d,&tiles[i],width,height);}
  igDummy((ImVec2){0,4});
}
static void quest_tile_fill(const social_snapshot* d,const social_quest* q,bool weekly,int slot,quest_tile_info* t){
  memset(t,0,sizeof(*t));t->tier=-1;t->slot=slot+(weekly?100:0);t->done=q->done;
  char points[24];quest_text(q->kind,weekly,q->target,t->text,sizeof(t->text));snprintf(t->reward,sizeof(t->reward),LocalizeText("TEXT_QUEST_POINTS_REWARD"),points_text(q->points,points,sizeof(points)));
  quest_progress_text(q,weekly,t->progress,sizeof(t->progress));
  t->share=q->target>0?(float)q->progress/(float)q->target:0;if(q->done)t->share=1;
  t->bar=q->done?(ImVec4){.3f,.8f,.4f,1}:event_progress_color(q->progress,q->target);
  t->swap=!weekly&&!q->done&&!d->quests.swapped;
  if(t->swap)t->slot=slot;
  if(weekly&&q->kind>=SOCIAL_WEEKLY_LOGIN_DAYS&&q->kind<=SOCIAL_WEEKLY_PLAY_DAYS)t->new_key=quest_day_run_keys[q->kind-SOCIAL_WEEKLY_LOGIN_DAYS];
}
static void rewards_quests_tab(const social_snapshot* d){
  ui_settings_mark_seen("REWARDS_QUESTS_TAB");
  const social_quests* q=&d->quests;rewards_balance(d);
  if(!q->known){centered_heading(LocalizeText("TEXT_QUESTS_UNAVAILABLE"),(ImVec4){.65f,.7f,.75f,1});return;}
  if(!q->eligible)centered_heading(LocalizeText("TEXT_QUESTS_NOT_ELIGIBLE"),(ImVec4){1,.65f,.25f,1});
  centered_heading(LocalizeText("TEXT_QUESTS_RULES"),(ImVec4){.55f,.6f,.66f,1});
  time_t now=time(NULL);char left[48],heading[160],bonus[24];
  enum{QUEST_TILES_MAX=32};quest_tile_info tiles[QUEST_TILES_MAX];int n;
  snprintf(heading,sizeof(heading),LocalizeText("TEXT_QUESTS_DAILY_HEADING"),gift_time_left(q->day_ends-now,left,sizeof(left)));igSeparatorText(heading);
  n=0;for(size_t i=0;i<q->daily_count&&n<QUEST_TILES_MAX;i++)quest_tile_fill(d,&q->daily[i],false,(int)i,&tiles[n++]);
  quest_grid(d,tiles,n);
  snprintf(heading,sizeof(heading),LocalizeText(q->all_done?"TEXT_QUESTS_ALL_DONE":"TEXT_QUESTS_ALL_BONUS"),points_text(q->all_bonus,bonus,sizeof(bonus)));centered_heading(heading,q->all_done?(ImVec4){.4f,1,.5f,1}:(ImVec4){.85f,.88f,.92f,1});
  {char streak_bonus[24];snprintf(heading,sizeof(heading),LocalizeText("TEXT_QUESTS_STREAK"),q->streak,points_text(q->streak_bonus,streak_bonus,sizeof(streak_bonus)));centered_heading(heading,(ImVec4){.65f,.7f,.75f,1});}
  snprintf(heading,sizeof(heading),LocalizeText("TEXT_QUESTS_WEEKLY_HEADING"),gift_time_left(q->week_ends-now,left,sizeof(left)));igSeparatorText(heading);
  n=0;for(size_t i=0;i<q->weekly_count&&n<QUEST_TILES_MAX;i++)quest_tile_fill(d,&q->weekly[i],true,(int)i,&tiles[n++]);
  quest_grid(d,tiles,n);
  igSeparatorText(LocalizeText("TEXT_QUESTS_MILESTONES"));
  static const char* const names[SOCIAL_MILESTONE_KINDS]={"TEXT_QUEST_M_KILLS","TEXT_QUEST_M_PLAY","TEXT_QUEST_M_SCORE","TEXT_QUEST_M_TOP_DAYS","TEXT_QUEST_M_DOME","TEXT_QUEST_M_LOYAL"};
  n=0;for(size_t i=0;i<q->milestone_count&&n<QUEST_TILES_MAX;i++){const social_milestone_quest* m=&q->milestones[i];if(m->kind<0||m->kind>=SOCIAL_MILESTONE_KINDS||m->tiers<1)continue;
    quest_tile_info* t=&tiles[n++];memset(t,0,sizeof(*t));t->slot=200+(int)i;
    bool all=m->tier>=m->tiers;int next=all?m->tiers-1:m->tier;
    // Play time and the clan's days are counted in seconds: shown in hours and days.
    long long scale=m->kind==SOCIAL_MILESTONE_PLAY?3600:m->kind==SOCIAL_MILESTONE_LOYAL?86400:1;
    snprintf(t->text,sizeof(t->text),LocalizeText(names[m->kind]),(long long)(m->targets[next]/scale));
    t->tier=m->tiers==1?3:next;t->all_tiers=all;t->done=all;
    long long value=m->value<m->targets[next]?m->value:m->targets[next];
    {char p[16];snprintf(p,sizeof(p),"%d",m->points[next]);snprintf(t->reward,sizeof(t->reward),LocalizeText("TEXT_QUEST_POINTS_REWARD"),p);}
    snprintf(t->progress,sizeof(t->progress),"%lld / %lld",value/scale,(long long)(m->targets[next]/scale));
    t->share=all?1:m->targets[next]>0?(float)((double)value/(double)m->targets[next]):0;
    t->bar=all?(ImVec4){.3f,.8f,.4f,1}:achievement_tier_color(t->tier);}
  quest_grid(d,tiles,n);
}
// The store's VIP: 7 days, 30 days and for good; bought into the inventory.
static void rewards_store_vip(const social_snapshot* d){
  static const char* const titles[3]={"TEXT_STORE_VIP7","TEXT_STORE_VIP30","TEXT_STORE_VIP_PERMANENT"};
  static const char* const hints[3]={"TEXT_STORE_VIP7_HINT","TEXT_STORE_VIP30_HINT","TEXT_STORE_VIP_PERMANENT_HINT"};
  for(int k=0;k<3;k++){int cost=d->wallet.vip_cost[k];if(cost<=0)continue;
    igPushID_Int(k);rewards_card_begin("reward_vip");
    ImVec2 gem;igGetCursorScreenPos(&gem);igDummy((ImVec2){30,30});draw_vip_badge(gem,30,false);igSameLine(0,10);igBeginGroup();
    char title[96];snprintf(title,sizeof(title),LocalizeText(titles[k]),cost);igTextUnformatted(title,NULL);if(k<2)item_new_bubble("REWARDS_STORE_VIP_TIMED");
    igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(hints[k]));igPopTextWrapPos();igEndGroup();
    const char* buy=LocalizeText("TEXT_STORE_BUY");center_row(action_width(buy));
    igBeginDisabled(d->self_points<cost||!d->available);if(colored_action(LocalizeLabel("TEXT_STORE_BUY"),true)&&run((social_command){.action=SOCIAL_CLAIM_REWARD,.value=k+2}))reward_fx_sent(SOCIAL_CLAIM_REWARD,k+1,false);igEndDisabled();
    if(d->self_points<cost&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip(LocalizeText("TEXT_REWARD_NEEDS"),(int)ceil(cost-d->self_points));
    rewards_card_end();igPopID();}
  if(d->wallet.vip_cost[0]>0)ui_settings_mark_seen("REWARDS_STORE_VIP_TIMED");
}
// The store's tag slot: one more slot for a snake tag of the player's own (backend snake_tags.go), up to the most
// there can be. A later addition to the store: its own New bubble (TAG_SLOTS) until it, or the bubble, is clicked.
static void rewards_store_tag_slot(const social_snapshot* d){
  const social_wallet* w=&d->wallet;int cost=w->tag_slot_cost;if(cost<=0)return;
  rewards_card_begin("reward_tag_slot");
  ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){30,30});
  {ImDrawList* draw=igGetWindowDrawList();ImU32 ink=0xff78dcc8;float s=30;
    ImVec2 a={at.x+s*.08f,at.y+s*.5f},b={at.x+s*.38f,at.y+s*.2f},c={at.x+s*.92f,at.y+s*.2f},e={at.x+s*.92f,at.y+s*.8f},f={at.x+s*.38f,at.y+s*.8f};
    ImDrawList_PathLineTo(draw,a);ImDrawList_PathLineTo(draw,b);ImDrawList_PathLineTo(draw,c);ImDrawList_PathLineTo(draw,e);ImDrawList_PathLineTo(draw,f);ImDrawList_PathStroke(draw,ink,ImDrawFlags_Closed,2);
    ImDrawList_AddCircleFilled(draw,(ImVec2){at.x+s*.36f,at.y+s*.5f},s*.07f,ink,0);}
  igSameLine(0,10);igBeginGroup();
  char title[96];snprintf(title,sizeof(title),LocalizeText("TEXT_STORE_TAG_SLOT"),cost);igTextUnformatted(title,NULL);item_new_bubble("TAG_SLOTS");
  char hint[192];snprintf(hint,sizeof(hint),LocalizeText("TEXT_STORE_TAG_SLOT_HINT"),w->tag_slots,w->tag_slots_max);
  igPushTextWrapPos(0);igTextDisabled("%s",hint);igTextDisabled("%s",LocalizeText("TEXT_STORE_TAG_SLOT_INVENTORY"));igPopTextWrapPos();igEndGroup();
  const char* buy=LocalizeText("TEXT_STORE_BUY");center_row(action_width(buy));
  bool afford=d->self_points>=cost;
  // Bought into the inventory: it can always be bought (to gift), even with every slot already used.
  igBeginDisabled(!afford||!d->available);
  if(colored_action(LocalizeLabel("TEXT_STORE_BUY"),true)){ui_settings_clear_bubble("TAG_SLOTS");if(run((social_command){.action=SOCIAL_BUY_TAG_SLOT}))reward_fx_sent(SOCIAL_BUY_TAG_SLOT,SOCIAL_ITEM_TAG_SLOT,false);}
  igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){if(!afford)igSetTooltip(LocalizeText("TEXT_REWARD_NEEDS"),(int)ceil(cost-d->self_points));}
  rewards_card_end();
}
#include "decoration_shop_ui.inc"
static void rewards_store_decorations(const social_snapshot* d){
  if(!d->decoration_count)return;
  static int category=1;
  bool open=igCollapsingHeader_TreeNodeFlags(LocalizeLegacyText("Profile Decoration"),0);
  // Packs came after the shop: their own bubble (PROFILE_DECORATION_PACKS), shown here once the shop was seen, and
  // acknowledged only when the packs are shown.
  if(!ui_settings_seen("PROFILE_DECORATION"))item_new_bubble("PROFILE_DECORATION");
  else if(d->decoration_pack_count&&category!=5)item_new_bubble("PROFILE_DECORATION_PACKS");
  if(!open){deco_drawer.id=0;return;}
  ui_settings_mark_seen("PROFILE_DECORATION");
  if(category==5&&!d->decoration_pack_count)category=1;
  // The kinds as buttons, the packs last.
  for(int k=1;k<=5;k++){if(k==5&&!d->decoration_pack_count)break;if(k>1)igSameLine(0,4);
    igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[category==k?ImGuiCol_ButtonActive:ImGuiCol_Button]);
    if(igButton(k==5?LocalizeLegacyText("Packs"):decoration_category(k),(ImVec2){0,0}))category=k;igPopStyleColor(1);
    if(k==5&&category!=5)item_new_bubble("PROFILE_DECORATION_PACKS");}
  if(category==5)ui_settings_mark_seen("PROFILE_DECORATION_PACKS");
  igTextDisabled("%s",LocalizeLegacyText("Click a decoration to see it on your profile."));
  deco_store_grid(d,category);
  deco_drawer_draw(d);
}

// The inventory as compact tiles (user, 2026-11-28): two side by side when there is room, each with a small picture,
// the name, how many, and slim buttons on the right.
static int inventory_tile_index,inventory_tile_columns=1;static float inventory_tile_width;
static void inventory_tiles_begin(void){ImVec2 room;igGetContentRegionAvail(&room);inventory_tile_columns=room.x>=560?2:1;inventory_tile_width=(room.x-(inventory_tile_columns-1)*6)/inventory_tile_columns;inventory_tile_index=0;}
static void inventory_tile_begin(const char* id){
  if(inventory_tile_index%inventory_tile_columns)igSameLine(0,6);inventory_tile_index++;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,6}));
  igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){6,2});
  ui_social_begin_child(id,(ImVec2){inventory_tile_width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
}
static void inventory_tile_end(void){igEndChild();igPopStyleVar(2);igPopStyleColor(1);}
#define INVENTORY_PICTURE 32.f
// Slim buttons, right-aligned on the tile, level with the picture. labels: up to 2; returns the one clicked (-1 none).
static int inventory_tile_buttons(const char* const* labels,const bool* enabled,const char* const* tips,int n,float top){
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){7,2});
  float width=0;for(int i=0;i<n;i++){ImVec2 t;igCalcTextSize(&t,labels[i],NULL,true,-1);width+=t.x+14+(i?4:0);}
  // Beside the name when they fit, else on a line of their own under it; right-aligned either way.
  ImVec2 room;igSameLine(0,8);igGetContentRegionAvail(&room);float y=top+(INVENTORY_PICTURE-igGetFrameHeight())*.5f;
  if(room.x<width){igNewLine();y=igGetCursorPosY();igGetContentRegionAvail(&room);}
  float x=igGetCursorPosX()+fmaxf(0,room.x-width);int clicked=-1;
  for(int i=0;i<n;i++){ImVec2 t;igCalcTextSize(&t,labels[i],NULL,true,-1);igSetCursorPos((ImVec2){x,y});x+=t.x+14+4;
    igBeginDisabled(!enabled[i]);if(igButton(labels[i],(ImVec2){0,0}))clicked=i;igEndDisabled();
    if(tips&&tips[i]&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",tips[i]);}
  igPopStyleVar(1);return clicked;
}
static int rewards_inventory_decorations(const social_snapshot* d){
  int count=0;
  for(size_t i=0;i<d->decoration_count;i++){
    const social_decoration* x=&d->decorations[i];
    if(x->count<=0||x->category<1||x->category>4)continue;
    count++;
    igPushID_Int(x->id);inventory_tile_begin("owned_decoration");float top=igGetCursorPosY();
    ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){52,INVENTORY_PICTURE});
    ImDrawList_AddRectFilled(igGetWindowDrawList(),at,(ImVec2){at.x+52,at.y+INVENTORY_PICTURE},0xff281c18,5,0);
    decoration_sample(igGetWindowDrawList(),at,(ImVec2){at.x+52,at.y+INVENTORY_PICTURE},x->id,x->category,x->variant,x->palette);
    igSameLine(0,8);igBeginGroup();
    igTextUnformatted(x->name,NULL);
    if(x->fresh>0){igSameLine(0,6);char fresh[48];snprintf(fresh,sizeof(fresh),"+%d##decoration_seen",x->fresh);
      if(igSmallButton(fresh))run((social_command){.action=SOCIAL_INVENTORY_SEEN,.value=x->id});
      inventory_seen_mask|=16;
    }
    igTextDisabled("%s · %d",decoration_category(x->category),x->count);
    igEndGroup();
    const bool equipped=d->equipped_decorations[x->category-1]==x->id;
    const char* labels[2]={LocalizeLegacyText(equipped?"Remove":"Equip"),LocalizeLabel("TEXT_INVENTORY_GIFT")};bool on[2]={d->available,d->available&&self_verified(d)};
    int clicked=inventory_tile_buttons(labels,on,NULL,2,top);
    if(clicked==0)run((social_command){.action=SOCIAL_EQUIP_DECORATION,.item_id=equipped?0:x->id,.value=x->category});
    if(clicked==1)gift_popup_open(SOCIAL_GLOBAL,0,x->id);
    inventory_tile_end();igPopID();
  }
  return count;
}

// One tile of the inventory: the item, how many, Use and Gift.
static void inventory_row(const social_snapshot* d,int kind,const char* count,bool usable,bool giftable){
  igPushID_Int(kind);inventory_tile_begin("inventory_item");float top=igGetCursorPosY();
  ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){INVENTORY_PICTURE,INVENTORY_PICTURE});gift_item_picture(at,INVENTORY_PICTURE,kind,NULL);
  // How many of these are new: a count on the picture's corner; clicking it marks them seen.
  int fresh=inventory_new_of(d,kind);
  if(fresh>0){inventory_seen_mask|=1<<inventory_new_index(kind);ImVec2 corner={at.x+INVENTORY_PICTURE,at.y-2};toolbar_bubble(corner,fresh);ImVec2 mouse=igGetIO_Nil()->MousePos;float dx=mouse.x-corner.x,dy=mouse.y-corner.y-4;
    if(dx*dx+dy*dy<=100&&igIsWindowHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);char tip[96];snprintf(tip,sizeof(tip),LocalizeText("TEXT_INVENTORY_NEW_ITEMS"),fresh);igSetTooltip("%s",tip);if(igIsMouseClicked_Bool(0,false))run((social_command){.action=SOCIAL_INVENTORY_SEEN,.value=kind});}}
  igSameLine(0,10);
  igBeginGroup();igTextColored(gift_item_color(kind),"%s",gift_item_name(kind));igTextDisabled("%s",count);igEndGroup();
  const char* labels[2]={LocalizeLabel("TEXT_INVENTORY_USE"),LocalizeLabel("TEXT_INVENTORY_GIFT")};bool on[2]={usable,giftable};
  const char* tips[2]={LocalizeText(kind==SOCIAL_ITEM_TAG_SLOT?"TEXT_INVENTORY_USE_TAG_SLOT":gift_vip(kind)?"TEXT_INVENTORY_USE_VIP":kind==SOCIAL_ITEM_QUEST_POINTS?"TEXT_INVENTORY_USE_QUEST":"TEXT_INVENTORY_USE_CLAN"),NULL};
  int clicked=inventory_tile_buttons(labels,on,tips,2,top);
  if(clicked==0){
    if(kind==SOCIAL_ITEM_TAG_SLOT)run((social_command){.action=SOCIAL_USE_ITEM,.value=SOCIAL_ITEM_TAG_SLOT});
    else if(gift_vip(kind))rewards_tab_request=REWARDS_TAB_VIP;
    else if(kind==SOCIAL_ITEM_QUEST_POINTS)rewards_tab_request=REWARDS_TAB_STORE;
    else{const social_profile* me=social_get_profile(d,d->self_id);if(me&&me->active_team_id){team_id=me->active_team_id;clan_store_focus=true;raise_window(&dashboard_open);}else show_toast(LocalizeText("TEXT_INVENTORY_NO_CLAN"),true);}
  }
  if(clicked==1)gift_popup_open(SOCIAL_GLOBAL,0,kind);
  inventory_tile_end();igPopID();
}
static void rewards_inventory_tab(const social_snapshot* d){
  ui_settings_mark_seen("REWARDS_INVENTORY_TAB");inventory_shown_frame=igGetFrameCount();rewards_balance(d);
  igSpacing();
  static int category=0;
  int rows=0;char count[64];
  // New counts left on items no longer held are cleared once the inventory was shown.
  for(int i=0;i<4;i++)if(d->wallet.new_items[i]>0&&!inventory_new_held(d,i))inventory_seen_mask|=1<<i;
  // The category sidebar: as wide as its longest name, so no label is cut off.
  static const char* const categories[]={"All","Decoration","VIP","Currency"};
  const ImGuiStyle* style=igGetStyle();float pad=ui_social_window_padding(style->WindowPadding).x,widest=0;
  for(int i=0;i<4;i++){ImVec2 size;igCalcTextSize(&size,LocalizeLegacyText(categories[i]),NULL,true,-1);if(size.x>widest)widest=size.x;}
  float sidebar=widest+pad*2+style->FramePadding.x*2+4;
  if(!igBeginTable("##inventory_categories",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0))return;
  igTableSetupColumn("Category",ImGuiTableColumnFlags_WidthFixed,sidebar,0);
  igTableSetupColumn("Items",ImGuiTableColumnFlags_WidthStretch,0,0);
  igTableNextColumn();
  ui_social_begin_child("inventory_filters",(ImVec2){sidebar,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
  igPushStyleVar_Vec2(ImGuiStyleVar_SelectableTextAlign,(ImVec2){0,.5f});
  for(int i=0;i<4;i++)if(igSelectable_Bool(LocalizeLegacyText(categories[i]),category==i,0,(ImVec2){0,igGetFrameHeight()}))category=i;
  igPopStyleVar(1);
  igEndChild();
  igTableNextColumn();
  inventory_tiles_begin();
  if(category==0||category==2)for(int k=0;k<3;k++)if(d->wallet.vip[k]>0){snprintf(count,sizeof(count),LocalizeText("TEXT_GIFT_IN_INVENTORY"),d->wallet.vip[k]);inventory_row(d,k+1,count,true,true);rows++;}
  // Snake tag slots: Use adds one to the player's own (while there is room for one), Gift sends it on.
  if(category==0&&d->wallet.tag_slot_items>0){snprintf(count,sizeof(count),LocalizeText("TEXT_GIFT_IN_INVENTORY"),d->wallet.tag_slot_items);inventory_row(d,SOCIAL_ITEM_TAG_SLOT,count,d->wallet.tag_slots_buy,true);rows++;}
  char n[24];
  if((category==0||category==3)&&d->self_points>0){snprintf(count,sizeof(count),LocalizeText("TEXT_INVENTORY_POINTS"),points_text(d->self_points,n,sizeof(n)));inventory_row(d,SOCIAL_ITEM_QUEST_POINTS,count,true,d->self_points>=1);rows++;}
  if((category==0||category==3)&&d->wallet.clan_points>0){snprintf(count,sizeof(count),LocalizeText("TEXT_INVENTORY_POINTS"),points_text(d->wallet.clan_points,n,sizeof(n)));inventory_row(d,SOCIAL_ITEM_CLAN_POINTS,count,true,d->wallet.clan_points>=1);rows++;}
  if(category<=1)rows+=rewards_inventory_decorations(d);
  if(!rows){char empty[160];snprintf(empty,sizeof(empty),"%s",LocalizeText("TEXT_INVENTORY_EMPTY"));char* cut=strchr(empty,'\n');if(cut)*cut=0;
    igDummy((ImVec2){0,6});centered_heading(empty,(ImVec4){.65f,.7f,.75f,1});center_row(action_width(LocalizeText("TEXT_GIFT_OPEN_STORE")));if(igButton(LocalizeLabel("TEXT_GIFT_OPEN_STORE"),(ImVec2){0,0}))rewards_tab_request=REWARDS_TAB_STORE;}
  {char received[96];snprintf(received,sizeof(received),LocalizeText("TEXT_INVENTORY_RECEIVED"),d->wallet.received,d->wallet.receive_limit);igSpacing();centered_heading(received,(ImVec4){.55f,.6f,.66f,1});}
  igEndTable();
  gift_popup(d);
}
static void rewards_vip_tab(const social_snapshot* d){
  ui_settings_mark_seen("REWARDS_VIP_TAB");
  const social_profile* me=social_get_profile(d,d->self_id);bool vip=me&&me->vip;time_t now=time(NULL);
  rewards_card_begin("vip_status");
  ImVec2 gem;igGetCursorScreenPos(&gem);igDummy((ImVec2){48,48});draw_vip_badge(gem,48,false);igSameLine(0,12);igBeginGroup();
  if(vip&&d->wallet.vip_permanent){igTextColored((ImVec4){.77f,.55f,1,1},"%s",LocalizeText("TEXT_VIP_STATUS_PERMANENT"));igTextDisabled("%s",LocalizeText("TEXT_VIP_STATUS_PERMANENT_HINT"));}
  else if(vip&&d->wallet.vip_until>now){char left[48],date[64],line[160];struct tm* t=localtime(&d->wallet.vip_until);strftime(date,sizeof(date),"%Y-%m-%d %H:%M",t);
    igTextColored((ImVec4){.77f,.55f,1,1},"%s",LocalizeText("TEXT_VIP_STATUS_TIMED"));snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_STATUS_UNTIL"),date,gift_time_left(d->wallet.vip_until-now,left,sizeof(left)));igTextDisabled("%s",line);}
  else if(vip){igTextColored((ImVec4){.77f,.55f,1,1},"%s",LocalizeText("TEXT_VIP_STATUS_PERMANENT"));}
  else{igTextUnformatted(LocalizeText("TEXT_VIP_STATUS_NONE"),NULL);igTextDisabled("%s",LocalizeText("TEXT_VIP_STATUS_NONE_HINT"));}
  igEndGroup();rewards_card_end();
  igSeparatorText(LocalizeText("TEXT_VIP_ITEMS"));
  bool permanent=vip&&d->wallet.vip_permanent;int rows=0;
  for(int k=0;k<3;k++){if(d->wallet.vip[k]<1)continue;rows++;igPushID_Int(k);rewards_card_begin("vip_item");
    ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){40,40});char count[16];snprintf(count,sizeof(count),"x%d",d->wallet.vip[k]);gift_item_picture(at,40,k+1,count);igSameLine(0,10);
    igBeginGroup();igTextColored(gift_item_color(k+1),"%s",gift_item_name(k+1));igTextDisabled("%s",LocalizeText(k==2?"TEXT_VIP_ITEM_PERMANENT_HINT":vip&&!permanent?"TEXT_VIP_ITEM_ADDS":"TEXT_VIP_ITEM_STARTS"));igEndGroup();
    const char* activate=LocalizeText("TEXT_VIP_ACTIVATE"),*give=LocalizeText("TEXT_INVENTORY_GIFT");float width=action_width(activate)+action_width(give)+igGetStyle()->ItemSpacing.x;
    igSameLine(0,10);ImVec2 room;igGetContentRegionAvail(&room);if(room.x>width)igSetCursorPosX(igGetCursorPosX()+room.x-width);float buttons_y=igGetCursorPosY()+(40-igGetFrameHeight())*.5f;igSetCursorPosY(buttons_y);
    igBeginDisabled(permanent||!d->available);if(colored_action(LocalizeLabel("TEXT_VIP_ACTIVATE"),true)&&run((social_command){.action=SOCIAL_USE_ITEM,.value=k+1}))reward_fx_sent(SOCIAL_USE_ITEM,k+1,true);igEndDisabled();
    if(permanent&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_VIP_ALREADY_PERMANENT"));
    igSameLine(0,-1);igSetCursorPosY(buttons_y);if(igButton(LocalizeLabel("TEXT_INVENTORY_GIFT"),(ImVec2){0,0}))gift_popup_open(SOCIAL_GLOBAL,0,k+1);
    rewards_card_end();igPopID();}
  if(!rows){centered_heading(LocalizeText("TEXT_VIP_NO_ITEMS"),(ImVec4){.65f,.7f,.75f,1});center_row(action_width(LocalizeText("TEXT_GIFT_OPEN_STORE")));if(igButton(LocalizeLabel("TEXT_GIFT_OPEN_STORE"),(ImVec2){0,0}))rewards_tab_request=REWARDS_TAB_STORE;}
  gift_popup(d);
}
// A Rewards tab, brought forward when asked for, with its "New" bubble until it has been shown.
static bool rewards_tab(ImWchar icon,const char* key,int tab,const char* new_key){
  ImGuiTabItemFlags flags=rewards_tab_request==tab?ImGuiTabItemFlags_SetSelected:0;if(rewards_tab_request==tab)rewards_tab_request=-1;
  bool open=icon_tab(icon,key,flags);
  // The Inventory tab: how many new items wait in it.
  if(tab==REWARDS_TAB_INVENTORY){const social_snapshot* d=social_service_get(&service);int fresh=inventory_new_total(d);if(fresh>0){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+2},fresh);}}
  if(new_key&&!ui_settings_seen(new_key)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()+4,lo.y-igGetFontSize()*.5f,igGetFontSize(),new_key);}
  return open;
}
