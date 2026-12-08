/*
 * File:   app/src/ui/gifts_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - gifts, inventory and the Rewards VIP tab; VIP items are points packs, level passes are items 21..27
 *  - 2026-12-08 Quests tab: the weekly points bar under the daily one (one card), daily quests left and weekly right
 *    when the page is wide enough (quest_split_min), stacked below that.
 */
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
static const char* const rewards_new_keys[]={"REWARDS_CENTER","REWARDS_QUESTS_TAB","REWARDS_INVENTORY_TAB","REWARDS_VIP_TAB","REWARDS_STORE_VIP_TIMED","TAG_SLOTS","PROFILE_DECORATION","QUEST_LOGIN_DAYS","QUEST_CHAT_DAYS","QUEST_PLAY_DAYS","STORE_CHESTS","INVENTORY_RECYCLE","INVENTORY_MARKET","REWARDS_TOP_UP_TAB","VIP_LEVELS","TOP_UP_BOARD"};
// The Quests tab's bubble: the tab itself while new, then the first day run not seen yet.
static const char* quests_tab_new_key(void){if(!ui_settings_seen("REWARDS_QUESTS_TAB"))return "REWARDS_QUESTS_TAB";for(int i=0;i<3;i++)if(!ui_settings_seen(quest_day_run_keys[i]))return quest_day_run_keys[i];
  static const char* const later[]={"QUEST_DAILY_SIX","QUEST_DAILY_BAR","QUEST_ACH_SCALES","QUEST_WEEKLY_BAR"};for(int i=0;i<4;i++)if(!ui_settings_seen(later[i]))return later[i];return NULL;}
// Muted (the default): no new counts or New bubbles for the inventory anywhere, inside it or on the way to it.
static bool inventory_muted(void){return !social_env||!social_env->usr->usrs.inventory_unmuted;}
// The mute toggle at the top right of the Rewards Center: red while muted, green while on.
static void inventory_mute_button(float side){
  bool muted=inventory_muted();ImVec2 at;igGetCursorScreenPos(&at);
  bool clicked=igInvisibleButton("##inventory_mute",(ImVec2){side,side},0),hovered=igIsItemHovered(0),held=igIsItemActive();
  ImVec4 c=muted?(ImVec4){1,.38f,.35f,1}:(ImVec4){.35f,.9f,.5f,1};ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+side,at.y+side};
  ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32((ImVec4){c.x*.3f,c.y*.3f,c.z*.3f,held?1:hovered?.95f:.8f}),side*.25f,0);
  ImDrawList_AddRect(draw,at,end,igColorConvertFloat4ToU32((ImVec4){c.x,c.y,c.z,hovered?1:.7f}),side*.25f,0,1.5f);
  char glyph[5];emoji_utf8(muted?0xea2a:0xea26,glyph);float fs=side*.55f;ImVec2 ts;ImFont_CalcTextSizeA(&ts,igGetFont(),fs,FLT_MAX,0,glyph,NULL,NULL);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),fs,(ImVec2){at.x+(side-ts.x)*.5f,at.y+(side-ts.y)*.5f},igColorConvertFloat4ToU32(c),glyph,NULL,0,NULL);
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText(muted?"TEXT_INVENTORY_MUTED_TIP":"TEXT_INVENTORY_UNMUTED_TIP"));}
  if(clicked&&social_env){social_env->usr->usrs.inventory_unmuted=muted;save_user_settings(&social_env->usr->usrs);}
}
static bool inventory_key(const char* key){return !strcmp(key,"REWARDS_INVENTORY_TAB")||!strcmp(key,"INVENTORY_RECYCLE")||!strcmp(key,"INVENTORY_MARKET");}
static int rewards_discovery_count(void){int n=0;for(size_t i=0;i<sizeof(rewards_new_keys)/sizeof(rewards_new_keys[0]);i++)if(!ui_settings_seen(rewards_new_keys[i])&&!(inventory_muted()&&inventory_key(rewards_new_keys[i])))n++;return n;}
// A "New" bubble at the right of the last item until the key is seen; clicking the bubble clears it.
static void item_new_bubble(const char* key){if(ui_settings_seen(key))return;ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,key);}

// New items in the inventory (backend inventory_new.go): a count on each step of the way to them (the settings
// cogwheel, Rewards, Inventory, the item's row). Leaving the Inventory tab after it was shown, or clicking a row's
// bubble, marks them seen; opening the cogwheel or Rewards does not.
static int inventory_new_index(int kind){return kind>=SOCIAL_ITEM_VIP7&&kind<=SOCIAL_ITEM_VIP_PERMANENT?kind-1:kind==SOCIAL_ITEM_TAG_SLOT?3:-1;}
static int inventory_new_of(const social_snapshot* d,int kind){int i=inventory_new_index(kind);if(i>=0)return d->wallet.new_items[i];const social_decoration* x=decoration_find(d,kind);return x?x->fresh:0;}
static bool inventory_new_held(const social_snapshot* d,int i){return i<3?d->wallet.vip[i]>0:d->wallet.tag_slot_items>0;}
static int inventory_market_unread(const social_snapshot* d){return inventory_muted()?0:d->market.unread;}
static bool inventory_key_new(const char* key){return !inventory_muted()&&!ui_settings_seen(key);}
static int inventory_new_total(const social_snapshot* d){if(inventory_muted())return 0;int n=0;for(int i=0;i<4;i++)if(inventory_new_held(d,i))n+=d->wallet.new_items[i]>0?d->wallet.new_items[i]:0;for(size_t i=0;i<d->decoration_count;i++)if(d->decorations[i].count>0)n+=d->decorations[i].fresh;return n;}
static int inventory_shown_frame,inventory_seen_mask;
static void inventory_seen_flush(const social_snapshot* d){
  if(!inventory_shown_frame||igGetFrameCount()-inventory_shown_frame<=1)return;
  inventory_shown_frame=0;if(d->available&&inventory_seen_mask)run((social_command){.action=SOCIAL_INVENTORY_SEEN,.value=-inventory_seen_mask});inventory_seen_mask=0;
}
static const social_gift* gift_by_id(const social_snapshot* d,social_id id){for(size_t i=0;i<d->gift_count;i++)if(d->gifts[i].id==id)return &d->gifts[i];return NULL;}
static bool gift_vip(int kind){return kind>=SOCIAL_ITEM_VIP7&&kind<=SOCIAL_ITEM_VIP_PERMANENT;}
// A VIP level pass (backend vip_levels.go): SOCIAL_ITEM_VIP_PASS+level.
static bool gift_pass(int kind){return kind>SOCIAL_ITEM_VIP_PASS&&kind<=SOCIAL_ITEM_VIP_PASS+7;}
// Items given one by one (VIP packs, level passes and snake tag slots), as against points.
static bool gift_unit(int kind){return gift_vip(kind)||kind==SOCIAL_ITEM_TAG_SLOT||gift_pass(kind)||decoration_item(kind);}
// How many of a unit item (not decorations) the player holds.
static int gift_unit_held(const social_snapshot* d,int kind){
  if(gift_vip(kind))return d->wallet.vip[kind-1];
  if(gift_pass(kind))return d->wallet.vip_level.passes[kind-SOCIAL_ITEM_VIP_PASS-1];
  return kind==SOCIAL_ITEM_TAG_SLOT?d->wallet.tag_slot_items:0;
}
static const char* gift_item_name(int kind){
  static const char* const keys[]={"","TEXT_GIFT_ITEM_VIP7","TEXT_GIFT_ITEM_VIP30","TEXT_GIFT_ITEM_VIP_PERMANENT","TEXT_GIFT_ITEM_QUEST_POINTS","TEXT_GIFT_ITEM_CLAN_POINTS","TEXT_ITEM_TAG_SLOT"};
  if(decoration_item(kind))return LocalizeLegacyText("Profile Decoration");
  if(gift_pass(kind)){static char names[7][48];char* name=names[kind-SOCIAL_ITEM_VIP_PASS-1];snprintf(name,48,LocalizeText("TEXT_VIP_PASS_NAME"),ui_social_vip_level_name(kind-SOCIAL_ITEM_VIP_PASS));return name;}
  return LocalizeText(keys[kind>=1&&kind<=SOCIAL_ITEM_TAG_SLOT?kind:0]);
}
static ImVec4 gift_item_color(int kind){if(decoration_item(kind))return (ImVec4){.87f,.68f,1,1};
  if(gift_pass(kind)){ImVec4 c;igColorConvertU32ToFloat4(&c,ui_social_vip_level_color(kind-SOCIAL_ITEM_VIP_PASS));return c;}return gift_vip(kind)?(ImVec4){.77f,.55f,1,1}:kind==SOCIAL_ITEM_TAG_SLOT?(ImVec4){.47f,.86f,.78f,1}:kind==SOCIAL_ITEM_QUEST_POINTS?(ImVec4){1,.82f,.4f,1}:(ImVec4){.42f,.84f,.8f,1};}
// The item's picture: a rounded tile in its colour with the VIP diamond, or the quest points coin (as the Points tab)
// or the clan points shield; a count in its corner when given.
// tile: false draws the item alone, without its tile (the reward animations' flying item, reward_fx.inc).
static void gift_item_picture_on(ImDrawList* draw,ImVec2 at,float side,int kind,const char* count,bool tile){
  if(side<1)return;
  ImVec4 c=gift_item_color(kind);
  if(tile){ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+side,at.y+side},igColorConvertFloat4ToU32((ImVec4){c.x*.3f,c.y*.3f,c.z*.3f,1}),6,0);
    ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},igColorConvertFloat4ToU32((ImVec4){c.x,c.y,c.z,.5f}),6,0,1);}
  if(gift_vip(kind))draw_vip_badge_on(draw,(ImVec2){at.x+side*.18f,at.y+side*.18f},side*.64f);
  else if(gift_pass(kind))ui_social_vip_gem(draw,at.x+side*.18f,at.y+side*.18f,side*.64f,kind-SOCIAL_ITEM_VIP_PASS);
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
  if(gift_vip(kind)||gift_pass(kind)||kind==SOCIAL_ITEM_TAG_SLOT)return gift_unit_held(d,kind);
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
  static const char* const daily[SOCIAL_QUEST_KINDS]={"","TEXT_QUEST_D_WARMUP","TEXT_QUEST_D_GROWER","TEXT_QUEST_D_BIG_GROWER","TEXT_QUEST_D_HUNTER","TEXT_QUEST_D_DOUBLE","TEXT_QUEST_D_TIME","TEXT_QUEST_D_SURVIVOR","TEXT_QUEST_D_TOP","TEXT_QUEST_D_DOME_KILLS","TEXT_QUEST_D_DOME_SCORE","TEXT_QUEST_D_CLAN_RUN",
    "TEXT_QUEST_D_OPEN_GAME","TEXT_QUEST_D_CHATTER","TEXT_QUEST_D_RAMPAGE","TEXT_QUEST_D_GIANT","TEXT_QUEST_D_PLAYER"};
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
// The daily quests as rows (QU2, 2026-12-07): the kind's icon, the goal with "(1 / 1)", the Scales and daily points,
// then a big green CLAIM, a tick once claimed, or the swap loop. Icons are the game's own (score, kills, time...).
static void chest_draw(ImDrawList* draw,ImVec2 c,float size,int kind,int tier,float open,float glow,float alpha,float t);
static void chest_title(int kind,int tier,char* out,size_t size);
static const unsigned quest_icons[SOCIAL_QUEST_KINDS]={0,0xe953,0xe99e,0xe99e,0xeaeb,0xeaeb,0xe952,0xe952,0xe9d9,0xeaeb,0xe99e,0xe952,0xe93b,0xe93b,0xeaeb,0xe99e,0xe953};
static ImU32 quest_icon_color(unsigned glyph){return glyph==0xe99e?0xff59d6ff:glyph==0xeaeb?0xff6161f2:glyph==0xe952?0xffffb059:glyph==0xe9d9?0xffb0b0b0:0xffffd966;}
// The daily points bar as drawn (quest_points_bar): a claimed quest flies to its fill's tip (reward_fx.inc), and the
// fill holds at hold_points until it lands, then grows to the new total.
static struct {float x0,x1,y,shown;int top,frame,hold_points;double hold_until;} quest_bar_fx;
static void reward_fx_quest_sent(int from_points,int add);
static bool quest_claim_button(const char* id,const char* label,float width){
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.62f,.26f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.22f,.75f,.33f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.12f,.5f,.2f,1});
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,1,1,1});igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,6);
  char full[96];snprintf(full,sizeof(full),"%s##%s",label,id);bool clicked=igButton(full,(ImVec2){width,igGetFrameHeight()*1.3f});
  igPopStyleVar(1);igPopStyleColor(4);return clicked;
}
// Weekly quests and day runs as rows too (2026-12-08), beside the daily ones.
static const unsigned quest_week_icons[SOCIAL_WEEKLY_KINDS]={0xe953,0xeaeb,0xe99e,0xe953,0xeaeb,0xe953,0xe93b,0xe952};
static void quest_row(const social_snapshot* d,const social_quest* q,int slot,bool weekly){
  const ImGuiStyle* style=igGetStyle();float line=igGetTextLineHeight(),frame=igGetFrameHeight(),height=frame*1.3f+style->WindowPadding.y*2+4;
  bool waiting=!weekly&&q->claim,done=q->done&&!waiting;
  igPushID_Int(slot+(weekly?100:0));
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,waiting?(ImVec4){.08f,.2f,.1f,.9f}:style->Colors[ImGuiCol_ChildBg]);
  igPushStyleColor_Vec4(ImGuiCol_Border,waiting?(ImVec4){.4f,1,.5f,.7f}:done?(ImVec4){.4f,1,.5f,.3f}:style->Colors[ImGuiCol_Border]);
  igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,6);
  ui_social_begin_child("quest_row",(ImVec2){0,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  ImDrawList* draw=igGetWindowDrawList();ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float inner_h=room.y,mid=at.y+inner_h*.5f,icon=fminf(inner_h,line*2.2f);
  // The icon tile.
  unsigned glyph=weekly?(q->kind>=0&&q->kind<SOCIAL_WEEKLY_KINDS?quest_week_icons[q->kind]:0xe93b):q->kind>0&&q->kind<SOCIAL_QUEST_KINDS?quest_icons[q->kind]:0xe93b;char g[8];emoji_utf8(glyph,g);
  ImDrawList_AddRectFilled(draw,(ImVec2){at.x,mid-icon*.5f},(ImVec2){at.x+icon,mid+icon*.5f},0x30ffffff,6,0);
  {float fs=icon*.55f;ImVec2 ts;ImFont_CalcTextSizeA(&ts,igGetFont(),fs,FLT_MAX,0,g,NULL,NULL);ImDrawList_AddText_FontPtr(draw,igGetFont(),fs,(ImVec2){at.x+(icon-ts.x)*.5f,mid-ts.y*.5f},done?0x80ffffff:quest_icon_color(glyph),g,NULL,0,NULL);}
  // The right block: rewards, then the action.
  char scales[48],points[24],pts[48],progress[64],text[160];points_text(q->points,points,sizeof(points));snprintf(scales,sizeof(scales),LocalizeText("TEXT_QUEST_POINTS_REWARD"),points);
  int bar_points=weekly?q->week:q->day;
  snprintf(pts,sizeof(pts),LocalizeText(weekly?"TEXT_QUEST_WEEK_POINTS":"TEXT_QUEST_DAY_POINTS"),bar_points);
  float action=fmaxf(igGetFontSize()*6.5f,100);ImVec2 ss,ps;igCalcTextSize(&ss,scales,NULL,false,-1);igCalcTextSize(&ps,pts,NULL,false,-1);
  float reward_w=fmaxf(ss.x,bar_points?ps.x:0),right=at.x+room.x,action_x=right-action,reward_x=action_x-12-reward_w;
  ImDrawList_AddText_Vec2(draw,(ImVec2){reward_x+reward_w-ss.x,bar_points?mid-line:mid-line*.5f},done?0xff6a9eb3:0xff66d1ff,scales,NULL);
  if(bar_points)ImDrawList_AddText_Vec2(draw,(ImVec2){reward_x+reward_w-ps.x,mid},done?0xff8a8a8a:weekly?0xffffa0c8:0xffffc080,pts,NULL);
  // The goal and its progress, kept clear of the right block; a thin bar under them.
  quest_text(q->kind,weekly,q->target,text,sizeof(text));quest_progress_text(q,weekly,progress,sizeof(progress));
  float text_x=at.x+icon+10,text_r=reward_x-10;
  igPushClipRect((ImVec2){text_x,at.y},(ImVec2){text_r,at.y+inner_h},true);
  ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,mid-line-2},done?0xffc8c0b8:0xfff7f2ee,text,NULL);
  {char p[80];snprintf(p,sizeof(p),"(%s)",progress);ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,mid+2},0xffbdada0,p,NULL);}
  igPopClipRect();
  {float share=q->target>0?(float)q->progress/(float)q->target:0;if(q->done)share=1;share=share<0?0:share>1?1:share;float bar_w=fminf(text_r-text_x,igGetFontSize()*12),bar_y=mid+line+4;
    ImVec2 pt;igCalcTextSize(&pt,progress,NULL,false,-1);float bx=text_x+pt.x+line;if(bx+bar_w>text_r)bar_w=fmaxf(0,text_r-bx);
    if(bar_w>20){ImDrawList_AddRectFilled(draw,(ImVec2){bx,mid+line*.5f},(ImVec2){bx+bar_w,mid+line*.5f+5},0x14ffffff,3,0);
      if(share>0)ImDrawList_AddRectFilled(draw,(ImVec2){bx,mid+line*.5f},(ImVec2){bx+fmaxf(5,bar_w*share),mid+line*.5f+5},igColorConvertFloat4ToU32(q->done?(ImVec4){.3f,.8f,.4f,1}:event_progress_color(q->progress,q->target)),3,0);}
    (void)bar_y;}
  // The action.
  igSetCursorScreenPos((ImVec2){action_x,mid-frame*.65f});
  if(waiting){char id[16];snprintf(id,sizeof(id),"claim%d",slot);
    if(quest_claim_button(id,LocalizeText("TEXT_QUEST_CLAIM_BIG"),action)&&run((social_command){.action=SOCIAL_CLAIM_QUEST,.value=slot}))reward_fx_quest_sent(d->quests.day_points,q->day);}
  else if(q->done){const char* label=LocalizeText(q->claimed?"TEXT_QUEST_CLAIMED":"TEXT_QUEST_DONE");ImVec2 ls;igCalcTextSize(&ls,label,NULL,false,-1);
    ImVec2 c={action_x+(action-ls.x-line-4)*.5f,mid-line*.5f};quest_tile_check(draw,c,line,0xff80ff66);ImDrawList_AddText_Vec2(draw,(ImVec2){c.x+line+4,c.y},0xff80ff66,label,NULL);}
  else if(!weekly&&!q->fixed&&!d->quests.swapped){igSetCursorScreenPos((ImVec2){right-frame,mid-frame*.5f});
    if(icon_button("##quest_swap",0xea2e,frame))run((social_command){.action=SOCIAL_SWAP_QUEST,.value=slot});
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_QUEST_SWAP_HINT"));}
  // Done/claimed rows only draw, so the cursor move above needs an item or EndChild asserts (ImGui 1.92).
  igDummy((ImVec2){0,0});
  igEndChild();igPopStyleVar(1);igPopStyleColor(2);igPopID();
}
// One points bar: the fill and its steps. The daily one (QU5) eases with quest_bar_fx while a claimed quest flies to
// it; the weekly one (2026-12-08) is filled by finished weekly quests and claims its steps with Value 100+step.
static void quest_bar_line(const social_quest_chest* chests,size_t count,int have,bool week){
  ImDrawList* draw=igGetWindowDrawList();ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float side=fmaxf(34,igGetFontSize()*2.4f),pad=side*.6f,bar_y=at.y+side*.5f+6,x0=at.x+pad,x1=at.x+room.x-pad,t=(float)igGetTime();
  int top=chests[count-1].points>0?chests[count-1].points:1;float shown=(float)have;
  if(!week){int want=have;if(t<quest_bar_fx.hold_until&&quest_bar_fx.hold_points<want)want=quest_bar_fx.hold_points;
   if(igGetFrameCount()-quest_bar_fx.frame>1)quest_bar_fx.shown=(float)want;else quest_bar_fx.shown+=((float)want-quest_bar_fx.shown)*fminf(1,igGetIO_Nil()->DeltaTime*6);
   quest_bar_fx.x0=x0;quest_bar_fx.x1=x1;quest_bar_fx.y=bar_y;quest_bar_fx.top=top;quest_bar_fx.frame=igGetFrameCount();shown=quest_bar_fx.shown;}
  float fill=x0+(x1-x0)*fminf(1,shown/(float)top);
  ImDrawList_AddRectFilled(draw,(ImVec2){x0,bar_y-4},(ImVec2){x1,bar_y+4},0xff2a2420,4,0);
  if(fill>x0+1){if(week)ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){x0,bar_y-3},(ImVec2){fill,bar_y+3},0xffff7050,0xffffa0c8,0xffffa0c8,0xffff7050);
    else ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){x0,bar_y-3},(ImVec2){fill,bar_y+3},0xff2090ff,0xff40d0ff,0xff40d0ff,0xff2090ff);}
  for(size_t i=0;i<count;i++){const social_quest_chest* c=&chests[i];bool reached=have>=c->points,ready=reached&&!c->claimed;
    float x=x0+(x1-x0)*(float)c->points/(float)top;ImVec2 center={x,bar_y};
    igPushID_Int((week?100:0)+(int)i);igSetCursorScreenPos((ImVec2){x-side*.5f,bar_y-side*.5f});igInvisibleButton("##quest_step",(ImVec2){side,side},0);
    bool hovered=igIsItemHovered(0);
    if(ready){float pulse=.5f+.5f*sinf(t*4+(float)i);for(int k=4;k>=1;k--)ImDrawList_AddCircleFilled(draw,center,side*.7f*k/4.f,igColorConvertFloat4ToU32((ImVec4){1,.8f,.3f,.08f+.06f*pulse}),24);}
    float alpha=c->claimed?.35f:reached?1:.6f,bob=ready?sinf(t*5)*2:0;
    if(c->chest>0)chest_draw(draw,(ImVec2){x,bar_y-bob},side*.95f,c->kind,c->chest,c->claimed?.9f:0,ready?.6f:0,alpha,t);
    else{ImVec2 lo={x-side*.4f,bar_y-side*.4f-bob};gift_item_picture_on(draw,lo,side*.8f,SOCIAL_ITEM_QUEST_POINTS,NULL,true);
      char n[16];snprintf(n,sizeof(n),"%d",c->scales);ImVec2 ns;igCalcTextSize(&ns,n,NULL,false,-1);ImVec2 bmax={lo.x+side*.8f,lo.y+side*.8f},bmin={bmax.x-ns.x-6,bmax.y-ns.y-1};
      ImDrawList_AddRectFilled(draw,bmin,bmax,0xb0000000,3,0);ImDrawList_AddText_Vec2(draw,(ImVec2){bmin.x+3,bmin.y},0xff66d9ff,n,NULL);}
    if(c->claimed){char tick[8];emoji_utf8(0xea10,tick);ImDrawList_AddText_Vec2(draw,(ImVec2){x+side*.2f,bar_y-side*.5f},0xff80ff66,tick,NULL);}
    {char n[16];snprintf(n,sizeof(n),"%d",c->points);ImVec2 ns;igCalcTextSize(&ns,n,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){x-ns.x*.5f,bar_y+side*.5f+2},reached?(week?0xffffa0c8:0xff66d1ff):0xff7a8a99,n,NULL);}
    if(hovered){igBeginTooltip();
      if(c->chest>0){char title[96];chest_title(c->kind,c->chest,title,sizeof(title));igText("%s",title);}
      else igText("%d %s",c->scales,LocalizeText("TEXT_QUEST_SCALES"));
      if(c->claimed)igTextDisabled("%s",LocalizeText("TEXT_QUEST_CLAIMED"));
      else if(ready)igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_QUEST_DAY_STEP_READY"));
      else igTextDisabled(LocalizeText(week?"TEXT_QUEST_WEEK_STEP_MORE":"TEXT_QUEST_DAY_STEP_MORE"),c->points-have);
      igEndTooltip();}
    if(ready&&igIsItemClicked(0)&&run((social_command){.action=SOCIAL_QUEST_CHEST,.value=(week?100:0)+(int)i})){reward_fx_sent(SOCIAL_QUEST_CHEST,SOCIAL_ITEM_QUEST_POINTS,false);if(week)ui_settings_mark_seen("QUEST_WEEKLY_BAR");}
    igPopID();}
  igSetCursorScreenPos((ImVec2){at.x,bar_y+side*.5f+igGetTextLineHeight()+6});igDummy((ImVec2){room.x,2});
}
// The points card: the daily bar, and under it the weekly one when the backend sends it.
static void quest_points_bar(const social_quests* q){
  if(q->chest_count<1)return;
  rewards_card_begin("quest_points_bar");
  char line[128];snprintf(line,sizeof(line),LocalizeText("TEXT_QUEST_DAY_POINTS_HEADING"),q->day_points);
  igTextColored((ImVec4){1,.75f,.5f,1},"%s",line);item_new_bubble("QUEST_DAILY_BAR");
  igSameLine(0,12);igTextDisabled("%s",LocalizeText("TEXT_QUEST_DAY_POINTS_HINT"));
  quest_bar_line(q->chests,q->chest_count,q->day_points,false);
  if(q->week_chest_count){igDummy((ImVec2){0,4});
    snprintf(line,sizeof(line),LocalizeText("TEXT_QUEST_WEEK_POINTS_HEADING"),q->week_points);
    igTextColored((ImVec4){.78f,.63f,1,1},"%s",line);item_new_bubble("QUEST_WEEKLY_BAR");
    igSameLine(0,12);igTextDisabled("%s",LocalizeText("TEXT_QUEST_WEEK_POINTS_HINT"));
    quest_bar_line(q->week_chests,q->week_chest_count,q->week_points,true);}
  rewards_card_end();
}
// Achievement Scales (QU3): what unlocked achievements left to claim, in one go.
static void quest_achievement_scales(const social_quests* q){
  char line[160],tiers[96];snprintf(tiers,sizeof(tiers),LocalizeText("TEXT_QUEST_ACH_TIERS"),q->ach_tiers[0],q->ach_tiers[1],q->ach_tiers[2],q->ach_tiers[3]);
  if(q->ach_scales<=0){if(q->ach_tiers[3]>0)centered_heading(tiers,(ImVec4){.55f,.6f,.66f,1});return;}
  rewards_card_begin("quest_ach_scales");
  char amount[24];snprintf(line,sizeof(line),LocalizeText("TEXT_QUEST_ACH_WAITING"),points_text(q->ach_scales,amount,sizeof(amount)));
  igAlignTextToFramePadding();igTextColored((ImVec4){1,.82f,.4f,1},"%s",line);item_new_bubble("QUEST_ACH_SCALES");
  igSameLine(0,10);igTextDisabled("%s",tiers);
  {ImVec2 room;igGetContentRegionAvail(&room);float w=fmaxf(igGetFontSize()*6.5f,100);igSameLine(0,0);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-w-igGetCursorPosX()+igGetStyle()->WindowPadding.x));
    if(quest_claim_button("ach",LocalizeText("TEXT_QUEST_CLAIM_BIG"),w)&&run((social_command){.action=SOCIAL_CLAIM_ACHIEVEMENT_SCALES})){ui_settings_mark_seen("QUEST_ACH_SCALES");reward_fx_sent(SOCIAL_CLAIM_ACHIEVEMENT_SCALES,SOCIAL_ITEM_QUEST_POINTS,false);}}
  rewards_card_end();
}
// Below this many font sizes of width the daily and weekly quests stack instead of sitting side by side.
static const float quest_split_min=52;
static void rewards_quests_tab(const social_snapshot* d){
  ui_settings_mark_seen("REWARDS_QUESTS_TAB");
  const social_quests* q=&d->quests;rewards_balance(d);
  if(!q->known){centered_heading(LocalizeText("TEXT_QUESTS_UNAVAILABLE"),(ImVec4){.65f,.7f,.75f,1});return;}
  if(!q->eligible)centered_heading(LocalizeText("TEXT_QUESTS_NOT_ELIGIBLE"),(ImVec4){1,.65f,.25f,1});
  centered_heading(LocalizeText("TEXT_QUESTS_RULES"),(ImVec4){.55f,.6f,.66f,1});
  time_t now=time(NULL);char left[48],heading[160],bonus[24];
  enum{QUEST_TILES_MAX=32};quest_tile_info tiles[QUEST_TILES_MAX];int n;
  quest_points_bar(q);
  // Daily quests on the left, weekly on the right (user, 2026-12-08); a narrow page stacks them as before.
  ImVec2 room;igGetContentRegionAvail(&room);
  bool split=q->chest_count&&room.x>=igGetFontSize()*quest_split_min&&igBeginTable("quest_split",2,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0);
  if(split){igTableNextRow(0,0);igTableSetColumnIndex(0);}
  snprintf(heading,sizeof(heading),LocalizeText("TEXT_QUESTS_DAILY_HEADING"),gift_time_left(q->day_ends-now,left,sizeof(left)));igSeparatorText(heading);
  // Older backends send three and no Claim: their tiles stay.
  if(q->chest_count){for(size_t i=0;i<q->daily_count;i++){quest_row(d,&q->daily[i],(int)i,false);if(i==3&&!ui_settings_seen("QUEST_DAILY_SIX")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(lo.x-6,lo.y-igGetFontSize()*.55f,igGetFontSize(),"QUEST_DAILY_SIX");}}}
  else{n=0;for(size_t i=0;i<q->daily_count&&n<QUEST_TILES_MAX;i++)quest_tile_fill(d,&q->daily[i],false,(int)i,&tiles[n++]);quest_grid(d,tiles,n);}
  quest_achievement_scales(q);
  snprintf(heading,sizeof(heading),LocalizeText(q->all_done?"TEXT_QUESTS_ALL_DONE":"TEXT_QUESTS_ALL_BONUS"),points_text(q->all_bonus,bonus,sizeof(bonus)));centered_heading(heading,q->all_done?(ImVec4){.4f,1,.5f,1}:(ImVec4){.85f,.88f,.92f,1});
  {char streak_bonus[24];snprintf(heading,sizeof(heading),LocalizeText("TEXT_QUESTS_STREAK"),q->streak,points_text(q->streak_bonus,streak_bonus,sizeof(streak_bonus)));centered_heading(heading,(ImVec4){.65f,.7f,.75f,1});}
  if(split)igTableSetColumnIndex(1);
  snprintf(heading,sizeof(heading),LocalizeText("TEXT_QUESTS_WEEKLY_HEADING"),gift_time_left(q->week_ends-now,left,sizeof(left)));igSeparatorText(heading);
  // With the weekly bar the weekly quests are rows like the daily ones; the day runs keep their own bubbles.
  if(q->week_chest_count){for(size_t i=0;i<q->weekly_count;i++){const social_quest* w=&q->weekly[i];quest_row(d,w,(int)i,true);
      if(w->kind>=SOCIAL_WEEKLY_LOGIN_DAYS&&w->kind<=SOCIAL_WEEKLY_PLAY_DAYS){const char* key=quest_day_run_keys[w->kind-SOCIAL_WEEKLY_LOGIN_DAYS];
        if(!ui_settings_seen(key)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(lo.x-6,lo.y-igGetFontSize()*.55f,igGetFontSize(),key);}}}}
  else{n=0;for(size_t i=0;i<q->weekly_count&&n<QUEST_TILES_MAX;i++)quest_tile_fill(d,&q->weekly[i],true,(int)i,&tiles[n++]);quest_grid(d,tiles,n);}
  if(split)igEndTable();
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
#include "decoration_shop_ui.inc"

// The inventory as a grid of square tiles (user, 2026-11-29): ten to a row, each a big picture with the name and
// how many under it. Clicking one opens its details in a column on the right (inventory_details), which pushes the
// categories and the grid to the left; clicking it again, or the close button, puts it away.
#define INVENTORY_COLUMNS 10
#define INVENTORY_GAP 8.f
static int inventory_tile_index,inventory_tile_columns=INVENTORY_COLUMNS;static float inventory_tile_side;
// The item shown in the details column: a SOCIAL_ITEM_* or a decoration ID, 0 for none.
static int inventory_pick;
static void inventory_tiles_begin(void){
  ImVec2 room;igGetContentRegionAvail(&room);int columns=INVENTORY_COLUMNS;
  // A narrow window gets fewer columns, so a tile never gets too small to read.
  while(columns>1&&(room.x-(columns-1)*INVENTORY_GAP)/columns<76)columns--;
  // The table column has no width on its first frame: never a tile under 76 px (a zero side crashed the font atlas).
  inventory_tile_columns=columns;inventory_tile_side=fmaxf(76,floorf((room.x-(columns-1)*INVENTORY_GAP)/columns));inventory_tile_index=0;
}
// Recycling (recycle_ui.inc, included later): every tile gets a checkbox and a click picks it instead.
static bool inventory_recycling;
static bool recycle_tile(int id,ImVec2 at,ImVec2 end,bool clicked);
static void recycle_bar(const social_snapshot* d,int category);
static void recycle_confirm_popup(const social_snapshot* d);
static void recycle_flush(void);
// A tile's background takes its tier's colour (T3, 2026-12-05): decorations by their tier, VIP items by their size,
// tag slots as Legendary, chests by their metal, VIP passes by their level. 0: no tier.
static bool chest_pick(int id);
static ImU32 inventory_tier_color(const social_snapshot* d,int id){
  if(chest_pick(id)){static const ImU32 metal[4]={0xff4d80cc,0xffdbccbf,0xff4dc7ff,0xffffd973};int t=(id-30000)%10;return t>=1&&t<=4?metal[t-1]:0;}
  if(decoration_item(id)){const social_decoration* x=decoration_find(d,id);return x?deco_tier_color(x->tier):0;}
  if(id>=SOCIAL_ITEM_VIP7&&id<=SOCIAL_ITEM_VIP_PERMANENT)return deco_tier_color(id+1);
  if(id==SOCIAL_ITEM_TAG_SLOT)return deco_tier_color(4);
  // No tier of their own: VIP passes take their VIP level's colour, points their item colour.
  if(gift_pass(id))return ui_social_vip_level_color(id-SOCIAL_ITEM_VIP_PASS);
  if(id==SOCIAL_ITEM_QUEST_POINTS||id==SOCIAL_ITEM_CLAN_POINTS)return igColorConvertFloat4ToU32(gift_item_color(id));
  return 0;
}
// One tile: its frame, the name and the count. The picture goes in art_lo..art_hi. True when clicked.
static bool inventory_tile(int id,const char* name,ImU32 name_color,const char* count,ImVec2* art_lo,ImVec2* art_hi){
  if(inventory_tile_index%inventory_tile_columns)igSameLine(0,INVENTORY_GAP);inventory_tile_index++;
  float side=inventory_tile_side,line=igGetTextLineHeight(),art=side-12,height=6+art+4+line*2+6;
  igPushID_Int(id);ImVec2 at;igGetCursorScreenPos(&at);bool clicked=igInvisibleButton("##inventory_tile",(ImVec2){side,height},0),hovered=igIsItemHovered(0);igPopID();
  ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+side,at.y+height};
  ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32(igGetStyle()->Colors[hovered?ImGuiCol_ButtonHovered:ImGuiCol_ChildBg]),8,0);
  ImU32 tier=inventory_tier_color(social_service_get(&service),id);
  if(tier)ImDrawList_AddRectFilled(draw,at,end,(tier&0x00ffffffu)|(hovered?0x48000000u:0x30000000u),8,0);
  ImDrawList_AddRect(draw,at,end,inventory_pick==id?0xffffa04c:hovered?0x80ffffff:tier?(tier&0x00ffffffu)|0x90000000u:0x30ffffff,8,0,inventory_pick==id||tier?1.5f:1);
  *art_lo=(ImVec2){at.x+6,at.y+6};*art_hi=(ImVec2){at.x+6+art,at.y+6+art};
  // The name and the count, centred and cut to the tile.
  ImDrawList_PushClipRect(draw,(ImVec2){at.x+4,at.y},(ImVec2){end.x-4,end.y},true);
  const char* lines[2]={name,count};ImU32 colors[2]={name_color,igGetColorU32_Col(ImGuiCol_TextDisabled,1)};
  for(int k=0;k<2;k++){ImVec2 size;igCalcTextSize(&size,lines[k],NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+fmaxf(4,(side-size.x)*.5f),at.y+6+art+4+line*k},colors[k],lines[k],NULL);}
  ImDrawList_PopClipRect(draw);
  if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
  if(inventory_recycling)clicked=recycle_tile(id,at,end,clicked);
  return clicked;
}
// The red count of new ones on the tile's corner.
static void inventory_tile_fresh(ImVec2 art_hi,ImVec2 art_lo,int fresh){if(fresh>0&&!inventory_muted())toolbar_bubble((ImVec2){art_hi.x+2,art_lo.y-2},fresh);}
static void inventory_pick_toggle(int kind){inventory_pick=inventory_pick==kind?0:kind;}
// How many are held, as "x 2" under the picture: the tile's second line is too short for it (user, 2026-11-30).
static void inventory_count_badge(ImVec2 art_lo,ImVec2 art_hi,int n){
  if(n<1)return;char text[24];snprintf(text,sizeof(text),"x %d",n);ImDrawList* draw=igGetWindowDrawList();ImVec2 ts;igCalcTextSize(&ts,text,NULL,false,-1);
  ImVec2 lo={(art_lo.x+art_hi.x-ts.x)*.5f-6,art_hi.y-ts.y-6},hi={lo.x+ts.x+12,art_hi.y-2};
  ImDrawList_AddRectFilled(draw,lo,hi,0xd0141414,(hi.y-lo.y)*.5f,0);ImDrawList_AddRect(draw,lo,hi,0x50ffffff,(hi.y-lo.y)*.5f,0,1);
  ImDrawList_AddText_Vec2(draw,(ImVec2){lo.x+6,lo.y+2},igGetColorU32_Col(ImGuiCol_Text,1),text,NULL);
}
// kind: one decoration kind (1-4), 0 for all.
static int rewards_inventory_decorations(const social_snapshot* d,int kind){
  int count=0;
  for(size_t i=0;i<d->decoration_count;i++){
    const social_decoration* x=&d->decorations[i];
    if(x->count<=0||x->category<1||x->category>4||(kind&&x->category!=kind))continue;
    count++;char line[48];snprintf(line,sizeof(line),"%s",decoration_category(x->category));
    ImVec2 lo,hi;bool clicked=inventory_tile(x->id,x->name,igGetColorU32_Col(ImGuiCol_Text,1),line,&lo,&hi);bool hovered=igIsItemHovered(0);
    // A decoration is wider than tall: its sample sits in the middle of the square.
    float h=(hi.x-lo.x)*.62f;ImVec2 a={lo.x,lo.y+(hi.y-lo.y-h)*.5f},b={hi.x,a.y+h};ImDrawList* draw=igGetWindowDrawList();
    ImDrawList_AddRectFilled(draw,lo,hi,0xff281c18,6,0);decoration_sample(draw,a,b,x->id,x->category,x->variant,x->palette);
    // Worn: a green tick in the top-left corner.
    if(d->equipped_decorations[x->category-1]==x->id){ImVec2 c={lo.x+10,lo.y+10};ImDrawList_AddCircleFilled(draw,c,8,0xff4fb04f,16);
      ImVec2 tick[3]={{c.x-4,c.y},{c.x-1,c.y+3},{c.x+4,c.y-3}};ImDrawList_AddPolyline(draw,tick,3,0xffffffff,0,2);}
    // VIP ended: dimmed with a red label until it runs again.
    if(x->vip_locked){const char* label=LocalizeText("TEXT_DECORATION_VIP_LOCKED");ImVec2 ts;igCalcTextSize(&ts,label,NULL,false,-1);ImDrawList_AddRectFilled(draw,lo,hi,0x90000000,6,0);
      ImDrawList_AddText_Vec2(draw,(ImVec2){(lo.x+hi.x-ts.x)*.5f,lo.y+4},0xff7a7aff,label,NULL);}
    inventory_count_badge(lo,hi,x->count);
    if(x->fresh>0)inventory_seen_mask|=16;
    inventory_tile_fresh(hi,lo,x->fresh);
    if(hovered)deco_hover(d,&x,1,x->name);
    if(clicked){inventory_pick_toggle(x->id);if(x->fresh>0)run((social_command){.action=SOCIAL_INVENTORY_SEEN,.value=x->id});}
  }
  return count;
}
// One tile of the inventory: the item and how many; its menu has Use and Gift.
static void inventory_row(const social_snapshot* d,int kind,const char* count,bool usable,bool giftable){
  // VIP items and tag slots: the number goes on the badge, the line says what it is. Points keep their amount.
  int held=gift_unit_held(d,kind);
  const char* line=held>0?(kind==SOCIAL_ITEM_TAG_SLOT?LocalizeLegacyText("Use or gift"):gift_vip(kind)?LocalizeText("TEXT_INVENTORY_DONATE_OR_GIFT"):LocalizeLegacyText("Activate or gift")):count;
  ImVec2 lo,hi;bool clicked=inventory_tile(kind,gift_item_name(kind),igColorConvertFloat4ToU32(gift_item_color(kind)),line,&lo,&hi);bool hovered=igIsItemHovered(0);
  gift_item_picture((ImVec2){lo.x+(hi.x-lo.x)*.1f,lo.y+(hi.y-lo.y)*.1f},(hi.x-lo.x)*.8f,kind,NULL);
  inventory_count_badge(lo,hi,held);
  int fresh=inventory_new_of(d,kind);
  if(fresh>0)inventory_seen_mask|=1<<inventory_new_index(kind);
  inventory_tile_fresh(hi,lo,fresh);
  if(hovered){char tip[96]="";if(fresh>0)snprintf(tip,sizeof(tip),LocalizeText("TEXT_INVENTORY_NEW_ITEMS"),fresh);igSetTooltip("%s\n%s%s%s",gift_item_name(kind),count,tip[0]?"\n":"",tip);}
  (void)usable;(void)giftable;
  if(clicked){inventory_pick_toggle(kind);if(fresh>0)run((social_command){.action=SOCIAL_INVENTORY_SEEN,.value=kind});}
}
// VIP items donate VIP points when used (backend vipPackPoints); at the top of the ladder they cannot.
static int vip_item_points(const social_snapshot* d,int kind){static const int old[3]={60,200,1500};int k=kind-SOCIAL_ITEM_VIP7;if(k<0||k>2)return 0;return d->wallet.vip_level.pack_points[k]>0?d->wallet.vip_level.pack_points[k]:old[k];}
static ImVec4 vip_color_vec4(int level){ImVec4 c;igColorConvertU32ToFloat4(&c,ui_social_vip_level_color(level<1?1:level>7?7:level));return c;}
static bool vip_at_top(const social_snapshot* d){
  if(d->wallet.vip_level.known)return d->wallet.vip_level.points>=d->wallet.vip_level.ladder[6];
  const social_profile* me=social_get_profile(d,d->self_id);return me&&me->vip&&d->wallet.vip_permanent;}
// The player's VIP status in two lines: what it is and until when. The VIP tab and an inventory VIP item's details.
static void vip_status_text(const social_snapshot* d){
  const social_profile* me=social_get_profile(d,d->self_id);bool vip=me&&me->vip;time_t now=time(NULL);
  if(vip&&d->wallet.vip_permanent){igTextColored((ImVec4){.77f,.55f,1,1},"%s",LocalizeText("TEXT_VIP_STATUS_PERMANENT"));igTextDisabled("%s",LocalizeText("TEXT_VIP_STATUS_PERMANENT_HINT"));}
  else if(vip&&d->wallet.vip_until>now){char left[48],date[64],line[160];struct tm* t=localtime(&d->wallet.vip_until);strftime(date,sizeof(date),"%Y-%m-%d %H:%M",t);
    igTextColored((ImVec4){.77f,.55f,1,1},"%s",LocalizeText("TEXT_VIP_STATUS_TIMED"));snprintf(line,sizeof(line),LocalizeText("TEXT_VIP_STATUS_UNTIL"),date,gift_time_left(d->wallet.vip_until-now,left,sizeof(left)));igTextDisabled("%s",line);}
  else if(vip){igTextColored((ImVec4){.77f,.55f,1,1},"%s",LocalizeText("TEXT_VIP_STATUS_PERMANENT"));}
  else{igTextUnformatted(LocalizeText("TEXT_VIP_STATUS_NONE"),NULL);igTextDisabled("%s",LocalizeText("TEXT_VIP_STATUS_NONE_HINT"));}
}
static void vip_bonus_list(bool effects); // vip_bonuses.inc
// Chests in the inventory (store_ui.inc, included later).
static bool chest_pick(int id);
static int inventory_chest_tiles(const social_snapshot* d);
static bool inventory_chest_held(const social_snapshot* d,int id);
static void inventory_chest_details(const social_snapshot* d,int id);
static int store_chests_held(const social_snapshot* d,int kind);
static void chest_statement_footer(void);
// Whether the player still holds the item (the details close when the last one is used or gifted).
static bool inventory_held(const social_snapshot* d,int kind){
  if(chest_pick(kind))return inventory_chest_held(d,kind);
  if(decoration_item(kind)){const social_decoration* x=decoration_find(d,kind);return x&&x->count>0;}
  if(gift_vip(kind)||gift_pass(kind)||kind==SOCIAL_ITEM_TAG_SLOT)return gift_unit_held(d,kind)>0;
  if(kind==SOCIAL_ITEM_QUEST_POINTS)return d->self_points>0;
  return kind==SOCIAL_ITEM_CLAN_POINTS&&d->wallet.clan_points>0;
}
// A row of buttons, centred.
static void inventory_detail_buttons(const char* const* labels,const bool* enabled,const bool* green,const char* const* tips,int n,int* clicked){
  float width=0;for(int i=0;i<n;i++)width+=action_width(labels[i])+(i?igGetStyle()->ItemSpacing.x:0);center_row(width);*clicked=-1;
  for(int i=0;i<n;i++){if(i)igSameLine(0,-1);igBeginDisabled(!enabled[i]);bool hit=green[i]?colored_action(labels[i],true):igButton(labels[i],(ImVec2){0,0});igEndDisabled();
    if(hit)*clicked=i;if(tips&&tips[i]&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",tips[i]);}
}
// A decoration's previews, in sub tabs (user, 2026-11-29): Packs (the packs it is in, each with Equip pack, which wears
// every one of the pack's decorations the player owns), then Avatar, Card and Profile, the player's own picture, card
// and profile wearing it. The tab of its own kind is chosen when the item is opened.
static void inventory_decoration_preview(const social_snapshot* d,const social_decoration* x){
  static int opened_for;bool choose=opened_for!=x->id;opened_for=x->id;
  static social_profile p;const social_profile* me=social_get_profile(d,d->self_id);
  if(me)p=*me;else{memset(&p,0,sizeof(p));snprintf(p.name,sizeof(p.name),"Vlither");}
  deco_wear(&p,x);
  // Fonts show on the card, where names are seen most.
  const int own=x->category==1?1:x->category==4?3:2;
  if(!igBeginTabBar("##inventory_deco_tabs",0))return;
  ImDrawList* draw=igGetWindowDrawList();ImVec2 room,at;
  const char* names[4]={LocalizeLegacyText("Packs"),LocalizeText("TEXT_DECO_AVATAR_TAB"),LocalizeLegacyText("Card"),LocalizeText("TEXT_DECO_PROFILE_TAB")};
  for(int tab=0;tab<4;tab++){
    char label[96];snprintf(label,sizeof(label),"%s###inventory_deco_tab%d",names[tab],tab);
    if(!igBeginTabItem(label,NULL,choose&&tab==own?ImGuiTabItemFlags_SetSelected:0))continue;
    igSpacing();igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
    if(tab==0){
      int shown=0;
      for(size_t i=0;i<d->decoration_pack_count;i++){const social_decoration_pack* pack=&d->decoration_packs[i];bool in=false;for(int k=0;k<4;k++)in|=pack->items[k]==x->id;if(!in)continue;
        shown++;igPushID_Int(pack->id);igSeparatorText(pack->name);
        // Its decorations side by side, a tick on those the player owns.
        int owned=0,count=0;for(int k=0;k<4;k++)if(pack->items[k])count++;
        float gap=6,w=count?(room.x-(count-1)*gap)/count:room.x,h=fminf(56,w*.6f);igGetCursorScreenPos(&at);int slot=0;
        for(int k=0;k<4;k++){const social_decoration* item=pack->items[k]?decoration_find(d,pack->items[k]):NULL;if(!item)continue;
          ImVec2 lo={at.x+slot*(w+gap),at.y},hi={lo.x+w,lo.y+h};slot++;
          ImDrawList_AddRectFilled(draw,lo,hi,0xff281c18,6,0);decoration_sample(draw,lo,hi,item->id,item->category,item->variant,item->palette);
          if(item->count>0){owned++;ImVec2 c={hi.x-9,lo.y+9};ImDrawList_AddCircleFilled(draw,c,7,0xff4fb04f,16);ImVec2 tick[3]={{c.x-3.5f,c.y},{c.x-1,c.y+2.5f},{c.x+3.5f,c.y-2.5f}};ImDrawList_AddPolyline(draw,tick,3,0xffffffff,0,2);}
          if(igIsMouseHoveringRect(lo,hi,true))igSetTooltip("%s: %s",decoration_category(item->category),item->name);}
        igDummy((ImVec2){room.x,h});
        char line[96];snprintf(line,sizeof(line),"%d / %d %s",owned,count,LocalizeLegacyText("Owned"));centered_heading(line,(ImVec4){.65f,.7f,.75f,1});
        const char* equip=LocalizeLegacyText("Equip pack");center_row(action_width(equip));
        igBeginDisabled(!owned||!d->available);if(colored_action(equip,true))run((social_command){.action=SOCIAL_EQUIP_DECORATION,.item_id=pack->id});igEndDisabled();
        if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_INVENTORY_EQUIP_PACK_TIP"));
        igPopID();}
      if(!shown)centered_heading(LocalizeText("TEXT_INVENTORY_NO_PACK"),(ImVec4){.65f,.7f,.75f,1});
    }else if(tab==1){
      float h=150;ImVec2 end={at.x+room.x,at.y+h};igDummy((ImVec2){room.x,h});
      ImDrawList_AddRectFilled(draw,at,end,0xff281a12,10,0);draw_avatar(d,&p,(ImVec2){(at.x+end.x)*.5f,(at.y+end.y)*.5f},48);
    }else if(tab==2){
      float h=64;ImVec2 end={at.x+room.x,at.y+h};igDummy((ImVec2){room.x,h});
      ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_ChildBg]),4,0);
      decoration_panel(draw,at,end,dfx_template(p.decoration_ids[1],p.decorations[1]),p.decoration_colors[1],false);dfx_panel(draw,at,end,p.decoration_ids[1],2,true);
      draw_avatar(d,&p,(ImVec2){at.x+30,at.y+h*.5f},22);
      ImDrawList_PushClipRect(draw,at,end,true);deco_name(draw,&p,(ImVec2){at.x+60,at.y+12},igGetFontSize());
      ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+60,at.y+14+igGetFontSize()},igGetColorU32_Col(ImGuiCol_TextDisabled,1),LocalizeLegacyText("As others see you in lists"),NULL);ImDrawList_PopClipRect(draw);
      dfx_panel(draw,at,end,p.decoration_ids[1],2,false);
    }else{
      float h=180;ImVec2 end={at.x+room.x,at.y+h};igDummy((ImVec2){room.x,h});
      ImDrawList_AddRectFilled(draw,at,end,0xff281a12,10,0);
      decoration_panel(draw,at,end,dfx_template(p.decoration_ids[3],p.decorations[3]),p.decoration_colors[3],true);dfx_panel(draw,at,end,p.decoration_ids[3],4,true);
      ImVec2 middle={(at.x+end.x)*.5f,at.y+62};draw_avatar(d,&p,middle,32);
      {ImFont* font=decoration_name_font(p.decorations[2]);if(!font)font=igGetFont();ImVec2 size;ImFont_CalcTextSizeA(&size,font,22,FLT_MAX,0,p.name,NULL,NULL);deco_name(draw,&p,(ImVec2){middle.x-size.x*.5f,at.y+104},22);}
      {char handle[48];snprintf(handle,sizeof(handle),"@%s",p.handle);ImVec2 size;igCalcTextSize(&size,handle,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){middle.x-size.x*.5f,at.y+136},igGetColorU32_Col(ImGuiCol_TextDisabled,1),handle,NULL);}
      dfx_panel(draw,at,end,p.decoration_ids[3],4,false);
    }
    igEndTabItem();
  }
  igEndTabBar();
}
// The details column: the item's picture (a decoration on the player's own profile), how many, what it is, and the
// buttons that fit it. A VIP item also shows the player's VIP status and every VIP bonus.
static void inventory_details(const social_snapshot* d){
  if(chest_pick(inventory_pick)){inventory_chest_details(d,inventory_pick);return;}
  int kind=inventory_pick;const social_decoration* x=decoration_item(kind)?decoration_find(d,kind):NULL;char text[256],n[24];
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
  ImVec2 room;igGetContentRegionAvail(&room);
  ui_social_begin_child("inventory_details",(ImVec2){0,fmaxf(320,room.y-igGetTextLineHeightWithSpacing()*2)},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  // The name, and the close button in the corner.
  {const char* name=x?x->name:gift_item_name(kind);ImVec4 color=x?(ImVec4){.9f,.94f,1,1}:gift_item_color(kind);
   float close=igGetFrameHeight();igGetContentRegionAvail(&room);
   ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.2f);
   igPushTextWrapPos(igGetCursorPosX()+room.x-close-6);igTextColored(color,"%s",name);igPopTextWrapPos();if(bold)igPopFont();
   ImVec2 after;igGetCursorPos(&after);igSetCursorPos((ImVec2){igGetCursorPosX()+room.x-close,igGetStyle()->WindowPadding.y});
   if(icon_button("##inventory_details_close",0xea0f,close))inventory_pick=0;if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLOSE_7D9EB7AC"));igSetCursorPos(after);}
  if(x)igTextDisabled("%s",decoration_category(x->category));
  igSpacing();
  // The picture.
  igGetContentRegionAvail(&room);
  if(x){ImVec2 at;igGetCursorScreenPos(&at);float h=fminf(140,room.x*.5f);ImVec2 end={at.x+room.x,at.y+h};igDummy((ImVec2){room.x,h});
    ImDrawList_AddRectFilled(igGetWindowDrawList(),at,end,0xff281c18,8,0);decoration_sample(igGetWindowDrawList(),at,end,x->id,x->category,x->variant,x->palette);
    igSpacing();inventory_decoration_preview(d,x);}
  else{float side=fminf(112,room.x*.5f);ImVec2 at;igSetCursorPosX(igGetCursorPosX()+(room.x-side)*.5f);igGetCursorScreenPos(&at);igDummy((ImVec2){side,side});gift_item_picture(at,side,kind,NULL);}
  igSpacing();
  // How many.
  if(x)snprintf(text,sizeof(text),LocalizeText("TEXT_GIFT_IN_INVENTORY"),x->count);
  else if(kind==SOCIAL_ITEM_QUEST_POINTS)snprintf(text,sizeof(text),LocalizeText("TEXT_INVENTORY_SCALES"),points_text(d->self_points,n,sizeof(n)));
  else if(kind==SOCIAL_ITEM_CLAN_POINTS)snprintf(text,sizeof(text),LocalizeText("TEXT_INVENTORY_POINTS"),points_text(d->wallet.clan_points,n,sizeof(n)));
  else snprintf(text,sizeof(text),LocalizeText("TEXT_GIFT_IN_INVENTORY"),gift_unit_held(d,kind));
  centered_heading(text,(ImVec4){1,.82f,.48f,1});
  igSpacing();
  // What it is.
  igPushTextWrapPos(0);
  if(x){const dfx_item* full=dfx_item_by_id(x->id);igTextUnformatted(full&&full->description[0]?full->description:LocalizeText("TEXT_INVENTORY_DESC_DECORATION"),NULL);
    if(d->equipped_decorations[x->category-1]==x->id)igTextColored((ImVec4){.7f,.82f,1,1},"%s",LocalizeLegacyText("Equipped"));
    else if(x->vip_locked)igTextColored((ImVec4){1,.48f,.48f,1},"%s",LocalizeText("TEXT_DECORATION_VIP_LOCKED_TIP"));}
  else if(gift_vip(kind)){igTextUnformatted(LocalizeText("TEXT_INVENTORY_DESC_VIP"),NULL);snprintf(text,sizeof(text),LocalizeText("TEXT_VIP_ITEM_DONATES"),vip_item_points(d,kind));igTextDisabled("%s",text);}
  else if(kind==SOCIAL_ITEM_TAG_SLOT){snprintf(text,sizeof(text),LocalizeText("TEXT_STORE_TAG_SLOT_HINT"),d->wallet.tag_slots,d->wallet.tag_slots_max);igTextUnformatted(text,NULL);}
  else if(gift_pass(kind))igTextUnformatted(LocalizeText(d->wallet.vip_level.level>=kind-SOCIAL_ITEM_VIP_PASS?"TEXT_VIP_PASS_REACHED":"TEXT_VIP_PASS_HINT"),NULL);
  else igTextUnformatted(LocalizeText(kind==SOCIAL_ITEM_QUEST_POINTS?"TEXT_INVENTORY_DESC_QUEST":"TEXT_INVENTORY_DESC_CLAN"),NULL);
  igPopTextWrapPos();
  igSpacing();
  // The buttons that fit it.
  // VIP level frames and sets (backend vipFrameItem) stay with the player who reached the level.
  int clicked;const bool can_gift=d->available&&(!x||self_verified(d))&&!(x&&vip_level_item(x->id));
  if(x){const bool on=d->equipped_decorations[x->category-1]==x->id;
    const char* labels[2]={LocalizeLegacyText(on?"Remove":"Equip"),LocalizeLabel("TEXT_INVENTORY_GIFT")};bool enabled[2]={d->available&&(on||!x->vip_locked),can_gift},green[2]={!on,false};
    const char* tips[2]={x->vip_locked&&!on?LocalizeText("TEXT_DECORATION_VIP_LOCKED_TIP"):NULL,NULL};
    inventory_detail_buttons(labels,enabled,green,tips,2,&clicked);
    if(clicked==0)run((social_command){.action=SOCIAL_EQUIP_DECORATION,.item_id=on?0:x->id,.value=x->category});
    if(clicked==1)gift_popup_open(SOCIAL_GLOBAL,0,x->id);}
  else if(gift_pass(kind)){bool reached=d->wallet.vip_level.level>=kind-SOCIAL_ITEM_VIP_PASS;
    const char* labels[2]={LocalizeLabel("TEXT_VIP_ACTIVATE"),LocalizeLabel("TEXT_INVENTORY_GIFT")};bool enabled[2]={!reached&&d->available,d->available},green[2]={true,false};
    const char* tips[2]={reached?LocalizeText("TEXT_VIP_PASS_REACHED"):NULL,NULL};
    inventory_detail_buttons(labels,enabled,green,tips,2,&clicked);
    if(clicked==0&&run((social_command){.action=SOCIAL_USE_ITEM,.value=kind}))reward_fx_sent(SOCIAL_USE_ITEM,kind,true);
    if(clicked==1)gift_popup_open(SOCIAL_GLOBAL,0,kind);}
  else if(gift_vip(kind)){bool top=vip_at_top(d);
    const char* labels[2]={LocalizeLabel("TEXT_VIP_DONATE_OWN"),LocalizeLabel("TEXT_INVENTORY_GIFT")};bool enabled[2]={!top&&d->available,d->available},green[2]={true,false};
    const char* tips[2]={top?LocalizeText(d->wallet.vip_level.known?"TEXT_VIP_LEVEL_TOP":"TEXT_VIP_ALREADY_PERMANENT"):NULL,NULL};
    inventory_detail_buttons(labels,enabled,green,tips,2,&clicked);
    if(clicked==0&&run((social_command){.action=SOCIAL_USE_ITEM,.value=kind}))reward_fx_sent(SOCIAL_USE_ITEM,kind,true);
    if(clicked==1)gift_popup_open(SOCIAL_GLOBAL,0,kind);}
  else{const bool tag=kind==SOCIAL_ITEM_TAG_SLOT;double points=kind==SOCIAL_ITEM_QUEST_POINTS?d->self_points:d->wallet.clan_points;
    const char* labels[2]={LocalizeLabel("TEXT_INVENTORY_USE"),LocalizeLabel("TEXT_INVENTORY_GIFT")};bool enabled[2]={tag?d->wallet.tag_slots_buy&&d->available:true,d->available&&(tag||points>=1)},green[2]={true,false};
    const char* tips[2]={LocalizeText(tag?"TEXT_INVENTORY_USE_TAG_SLOT":kind==SOCIAL_ITEM_QUEST_POINTS?"TEXT_INVENTORY_USE_QUEST":"TEXT_INVENTORY_USE_CLAN"),NULL};
    inventory_detail_buttons(labels,enabled,green,tips,2,&clicked);
    if(clicked==0){
      if(tag)run((social_command){.action=SOCIAL_USE_ITEM,.value=SOCIAL_ITEM_TAG_SLOT});
      else if(kind==SOCIAL_ITEM_QUEST_POINTS)rewards_tab_request=REWARDS_TAB_STORE;
      else{const social_profile* me=social_get_profile(d,d->self_id);if(me&&me->active_team_id){team_id=me->active_team_id;clan_store_focus=true;raise_window(&dashboard_open);}else show_toast(LocalizeText("TEXT_INVENTORY_NO_CLAN"),true);}}
    if(clicked==1)gift_popup_open(SOCIAL_GLOBAL,0,kind);}
  // VIP: the status and everything it brings.
  // VIP levels: where one of these takes the player. Older backends: the old status and bonus list.
  if(gift_vip(kind)&&d->wallet.vip_level.known&&!vip_at_top(d)){const social_vip_level* v=&d->wallet.vip_level;int after=v->points+vip_item_points(d,kind),lvl=0;
    for(int l=1;l<=7;l++)if(after>=v->ladder[l-1])lvl=l;
    igSpacing();snprintf(text,sizeof(text),LocalizeText("TEXT_VIP_DONATE_AFTER"),lvl?ui_social_vip_level_name(lvl):"-",after);
    igPushTextWrapPos(0);igTextColored(lvl>v->level?vip_color_vec4(lvl):(ImVec4){.75f,.8f,.85f,1},"%s",text);igPopTextWrapPos();}
  else if(gift_vip(kind)&&!d->wallet.vip_level.known){igSpacing();igSeparatorText(LocalizeText("TEXT_VIP_BONUSES_TITLE"));vip_status_text(d);igSpacing();vip_bonus_list(social_env&&social_env->usr->usrs.enhanced_visuals);}
  igEndChild();igPopStyleColor(1);
}
static void inventory_items_tab(const social_snapshot* d){
  inventory_shown_frame=igGetFrameCount();rewards_balance(d);
  static int category=0;
  recycle_bar(d,category);
  int rows=0;char count[64];
  // New counts left on items no longer held are cleared once the inventory was shown.
  for(int i=0;i<4;i++)if(d->wallet.new_items[i]>0&&!inventory_new_held(d,i))inventory_seen_mask|=1<<i;
  // The category sidebar: as wide as its longest name, so no label is cut off.
  static const char* const categories[]={"All","Decoration","VIP","Currency","Chests"};
  // Chests (2026-11-29) came later: shown while there are some, with their own bubble (INVENTORY_CHESTS).
  const int category_count=store_chests_held(d,0)>0?5:4;if(category>=category_count)category=0;
  // Decoration opens its kinds under it as a tree (user, 2026-11-29): Decoration itself lists them all, a kind only
  // its own. Choosing another category folds them away again.
  static int deco_kind;if(category!=1)deco_kind=0;
  const char* kinds[4]={LocalizeText("TEXT_DECO_AVATAR_TAB"),LocalizeLegacyText("Card"),LocalizeText("TEXT_DECO_NAME_TAB"),LocalizeText("TEXT_DECO_PROFILE_TAB")};
  const ImGuiStyle* style=igGetStyle();float pad=ui_social_window_padding(style->WindowPadding).x,widest=0,indent=igGetFontSize()*1.3f;
  for(int i=0;i<category_count;i++){ImVec2 size;igCalcTextSize(&size,LocalizeLegacyText(categories[i]),NULL,true,-1);if(size.x+(i==4?ui_settings_new_bubble_width()+6:0)>widest)widest=size.x+(i==4?ui_settings_new_bubble_width()+6:0);}
  if(category==1)for(int i=0;i<4;i++){ImVec2 size;igCalcTextSize(&size,kinds[i],NULL,true,-1);if(size.x+indent>widest)widest=size.x+indent;}
  float sidebar=widest+pad*2+style->FramePadding.x*2+4;
  if(inventory_pick&&!inventory_held(d,inventory_pick))inventory_pick=0;
  ImVec2 whole;igGetContentRegionAvail(&whole);const bool details=inventory_pick!=0;
  if(!igBeginTable("##inventory_categories",details?3:2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0))return;
  igTableSetupColumn("Category",ImGuiTableColumnFlags_WidthFixed,sidebar,0);
  igTableSetupColumn("Items",ImGuiTableColumnFlags_WidthStretch,0,0);
  if(details)igTableSetupColumn("Details",ImGuiTableColumnFlags_WidthFixed,fminf(360,fmaxf(240,whole.x*.34f)),0);
  igTableNextColumn();
  ui_social_begin_child("inventory_filters",(ImVec2){sidebar,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
  igPushStyleVar_Vec2(ImGuiStyleVar_SelectableTextAlign,(ImVec2){0,.5f});
  for(int i=0;i<category_count;i++){
    if(igSelectable_Bool(LocalizeLegacyText(categories[i]),category==i&&!(i==1&&deco_kind),0,(ImVec2){0,igGetFrameHeight()})){category=i;deco_kind=0;}
    if(i==4){if(category==4)ui_settings_mark_seen("INVENTORY_CHESTS");else if(!inventory_muted())item_new_bubble("INVENTORY_CHESTS");}
    if(i!=1||category!=1)continue;
    for(int k=1;k<=4;k++){
      char label[96];snprintf(label,sizeof(label),"##inventory_kind%d",k);ImVec2 lo,hi;
      if(igSelectable_Bool(label,deco_kind==k,0,(ImVec2){0,igGetFrameHeight()}))deco_kind=k;
      igGetItemRectMin(&lo);igGetItemRectMax(&hi);
      // The tree: a line down from Decoration, a branch to each kind, the last one ending in a corner.
      ImDrawList* draw=igGetWindowDrawList();ImU32 line=0x70a0a0a0;float x=lo.x+style->FramePadding.x+indent*.35f,mid=(lo.y+hi.y)*.5f;
      ImDrawList_AddLine(draw,(ImVec2){x,lo.y-style->ItemSpacing.y},(ImVec2){x,k==4?mid:hi.y},line,1);ImDrawList_AddLine(draw,(ImVec2){x,mid},(ImVec2){x+indent*.45f,mid},line,1);
      ImDrawList_AddText_Vec2(draw,(ImVec2){lo.x+style->FramePadding.x+indent,mid-igGetFontSize()*.5f},igGetColorU32_Col(ImGuiCol_Text,1),kinds[k-1],NULL);}
  }
  igPopStyleVar(1);
  igEndChild();
  igTableNextColumn();
  // The items scroll on their own (T3): the details column beside them stays in view.
  ui_social_begin_child("inventory_items_scroll",(ImVec2){0,fmaxf(320,whole.y)},0,0);
  inventory_tiles_begin();
  if(category==0||category==2)for(int k=0;k<3;k++)if(d->wallet.vip[k]>0){snprintf(count,sizeof(count),LocalizeText("TEXT_GIFT_IN_INVENTORY"),d->wallet.vip[k]);inventory_row(d,k+1,count,true,true);rows++;}
  if(category==0||category==2)for(int k=0;k<7;k++)if(d->wallet.vip_level.passes[k]>0){snprintf(count,sizeof(count),LocalizeText("TEXT_GIFT_IN_INVENTORY"),d->wallet.vip_level.passes[k]);inventory_row(d,SOCIAL_ITEM_VIP_PASS+k+1,count,d->wallet.vip_level.level<k+1,true);rows++;}
  // Snake tag slots: Use adds one to the player's own (while there is room for one), Gift sends it on.
  if(category==0&&d->wallet.tag_slot_items>0){snprintf(count,sizeof(count),LocalizeText("TEXT_GIFT_IN_INVENTORY"),d->wallet.tag_slot_items);inventory_row(d,SOCIAL_ITEM_TAG_SLOT,count,d->wallet.tag_slots_buy,true);rows++;}
  char n[24];
  if((category==0||category==3)&&d->self_points>0){snprintf(count,sizeof(count),LocalizeText("TEXT_INVENTORY_SCALES"),points_text(d->self_points,n,sizeof(n)));inventory_row(d,SOCIAL_ITEM_QUEST_POINTS,count,true,d->self_points>=1);rows++;}
  if((category==0||category==3)&&d->wallet.clan_points>0){snprintf(count,sizeof(count),LocalizeText("TEXT_INVENTORY_POINTS"),points_text(d->wallet.clan_points,n,sizeof(n)));inventory_row(d,SOCIAL_ITEM_CLAN_POINTS,count,true,d->wallet.clan_points>=1);rows++;}
  if(category<=1)rows+=rewards_inventory_decorations(d,category==1?deco_kind:0);
  if(category==0||category==4)rows+=inventory_chest_tiles(d);
  if(inventory_recycling)recycle_flush();
  if(!rows){char empty[160];snprintf(empty,sizeof(empty),"%s",LocalizeText("TEXT_INVENTORY_EMPTY"));char* cut=strchr(empty,'\n');if(cut)*cut=0;
    igDummy((ImVec2){0,6});centered_heading(empty,(ImVec4){.65f,.7f,.75f,1});center_row(action_width(LocalizeText("TEXT_GIFT_OPEN_STORE")));if(igButton(LocalizeLabel("TEXT_GIFT_OPEN_STORE"),(ImVec2){0,0}))rewards_tab_request=REWARDS_TAB_STORE;}
  // Global chat gifts today and the day limit (backend gifts.go); 0: no limit, nothing to show.
  if(d->wallet.receive_limit>0){char received[128];snprintf(received,sizeof(received),LocalizeText("TEXT_INVENTORY_RECEIVED"),d->wallet.received,d->wallet.receive_limit);igSpacing();centered_heading(received,(ImVec4){.55f,.6f,.66f,1});}
  // The chests' "just for fun" statement at the bottom, pulsing a little (T6).
  chest_statement_footer();
  igEndChild();
  if(details){igTableNextColumn();inventory_details(d);}
  igEndTable();
  gift_popup(d);recycle_confirm_popup(d);
}
static void vip_upgrade_card(const social_snapshot* d); // vip_levels_ui.inc
static void rewards_vip_tab(const social_snapshot* d){
  ui_settings_mark_seen("REWARDS_VIP_TAB");
  const social_profile* me=social_get_profile(d,d->self_id);bool vip=me&&me->vip;
  // VIP levels (backend vip_levels.go); an older backend sends none: the old status card.
  if(d->wallet.vip_level.known)vip_upgrade_card(d);
  else{rewards_card_begin("vip_status");
  ImVec2 gem;igGetCursorScreenPos(&gem);igDummy((ImVec2){48,48});draw_vip_badge(gem,48,false);igSameLine(0,12);igBeginGroup();
  vip_status_text(d);
  igEndGroup();rewards_card_end();}
  igSeparatorText(LocalizeText("TEXT_VIP_ITEMS"));
  // Points packs can always be donated now (vip_levels.go) except at the top.
  bool permanent=vip_at_top(d);int rows=0;(void)vip;
  for(int k=0;k<3;k++){if(d->wallet.vip[k]<1)continue;rows++;igPushID_Int(k);rewards_card_begin("vip_item");
    ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){40,40});char count[16];snprintf(count,sizeof(count),"x%d",d->wallet.vip[k]);gift_item_picture(at,40,k+1,count);igSameLine(0,10);
    {char what[96];snprintf(what,sizeof(what),LocalizeText("TEXT_VIP_ITEM_DONATES"),vip_item_points(d,k+1));
     igBeginGroup();igTextColored(gift_item_color(k+1),"%s",gift_item_name(k+1));igTextDisabled("%s",what);igEndGroup();}
    const char* activate=LocalizeText("TEXT_VIP_DONATE_OWN"),*give=LocalizeText("TEXT_INVENTORY_GIFT");float width=action_width(activate)+action_width(give)+igGetStyle()->ItemSpacing.x;
    igSameLine(0,10);ImVec2 room;igGetContentRegionAvail(&room);if(room.x>width)igSetCursorPosX(igGetCursorPosX()+room.x-width);float buttons_y=igGetCursorPosY()+(40-igGetFrameHeight())*.5f;igSetCursorPosY(buttons_y);
    igBeginDisabled(permanent||!d->available);if(colored_action(LocalizeLabel("TEXT_VIP_DONATE_OWN"),true)&&run((social_command){.action=SOCIAL_USE_ITEM,.value=k+1}))reward_fx_sent(SOCIAL_USE_ITEM,k+1,true);igEndDisabled();
    if(permanent&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(d->wallet.vip_level.known?"TEXT_VIP_LEVEL_TOP":"TEXT_VIP_ALREADY_PERMANENT"));
    igSameLine(0,-1);igSetCursorPosY(buttons_y);if(igButton(LocalizeLabel("TEXT_INVENTORY_GIFT"),(ImVec2){0,0}))gift_popup_open(SOCIAL_GLOBAL,0,k+1);
    rewards_card_end();igPopID();}
  if(!rows){centered_heading(LocalizeText("TEXT_VIP_NO_ITEMS"),(ImVec4){.65f,.7f,.75f,1});center_row(action_width(LocalizeText("TEXT_GIFT_OPEN_STORE")));if(igButton(LocalizeLabel("TEXT_GIFT_OPEN_STORE"),(ImVec2){0,0}))rewards_tab_request=REWARDS_TAB_STORE;}
  gift_popup(d);
}
// Where the Inventory tab button was last drawn: reward animations fly into it (reward_fx.inc).
static struct {ImVec2 lo,hi;int frame;} rewards_inventory_tab_rect;
// A Rewards tab, brought forward when asked for, with its "New" bubble until it has been shown.
static bool rewards_tab(ImWchar icon,const char* key,int tab,const char* new_key){
  ImGuiTabItemFlags flags=rewards_tab_request==tab?ImGuiTabItemFlags_SetSelected:0;if(rewards_tab_request==tab)rewards_tab_request=-1;
  bool open=icon_tab(icon,key,flags);
  // The Inventory tab: how many new items wait in it.
  if(tab==REWARDS_TAB_INVENTORY){igGetItemRectMin(&rewards_inventory_tab_rect.lo);igGetItemRectMax(&rewards_inventory_tab_rect.hi);rewards_inventory_tab_rect.frame=igGetFrameCount();}
  if(tab==REWARDS_TAB_INVENTORY){const social_snapshot* d=social_service_get(&service);int fresh=inventory_new_total(d)+inventory_market_unread(d)+inventory_key_new("INVENTORY_MARKET");if(fresh>0){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+2},fresh);}}
  if(new_key&&!ui_settings_seen(new_key)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()+4,lo.y-igGetFontSize()*.5f,igGetFontSize(),new_key);}
  return open;
}
