/*
 * File:   app/src/ui/store_ui.inc
 * Author: Vinc1047
 * Added:  2026-11-29
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - The Rewards Center's Store tab: a sidebar of sections (VIP, Chests, Decorations, Extras, the dev Chest Lab)
 *    and the chosen one beside it. Replaces the old stacked cards and the decorations dropdown.
 *  - Included by social_ui.c after reward_fx.inc; chests_ui.inc comes with it.
 *  - Top Up was its own Rewards tab until 2026-12-07; now an entry below Extras with the same keys
 *    (REWARDS_TOP_UP_TAB, TOP_UP_BOARD) and the claimable count on it and on the Store tab.
 *  - Chests is one sidebar entry (2026-12-07): every kind on one page in sections. STORE_PAGE_CHESTS+kind still works
 *    as a link target and scrolls to that kind.
 *  - New bubbles: STORE_CHESTS on the Chests entry (covers the chest page and the Lab), PROFILE_DECORATION and
 *    PROFILE_DECORATION_PACKS as before, TAG_SLOTS on Extras, REWARDS_STORE_VIP_TIMED on VIP. A page marks its key
 *    seen once it is drawn, never on the click that leads there.
 *  - Every sidebar entry has a glyph from the icon font (store_nav_icon); the tree lines start after it.
 *  - A clicked decoration shows in a third table column (deco_drawer_draw), not a floating window. A clicked chest
 *    tier uses the same column (chest_store_details), with its Buy, x5/x10, Reset Limit and Open buttons.
 */

enum {STORE_PAGE_VIP=0,STORE_PAGE_EXTRAS=1,STORE_PAGE_TOP_UP=2,STORE_PAGE_DECO=10,STORE_PAGE_CHESTS=20,STORE_PAGE_LAB=30};
static int store_page=STORE_PAGE_VIP,store_page_request=-1;
#include "chests_ui.inc"
#include "recycle_ui.inc"
#include "top_up_ui.inc"

// A compact store row: picture, name and a one-line hint, the price and Buy. True when Buy is clicked.
typedef void (*store_icon_fn)(ImDrawList* draw,ImVec2 at,float side,int arg);
static bool store_row(const social_snapshot* d,int id,store_icon_fn icon,int arg,const char* name,const char* hint,int cost,const char* new_key,bool enabled,const char* why){
  igPushID_Int(id);ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  const float h=46,side=34;ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+room.x,at.y+h};
  bool hovered=igIsMouseHoveringRect(at,end,true)&&igIsWindowHovered(ImGuiHoveredFlags_ChildWindows);
  ImDrawList_AddRectFilled(draw,at,end,hovered?0x30ffffff:0x14ffffff,8,0);
  icon(draw,(ImVec2){at.x+8,at.y+(h-side)*.5f},side,arg);
  const char* buy=LocalizeText("TEXT_STORE_BUY");float bw=action_width(buy);
  char price[24],glyph[5];emoji_utf8(0xe93b,glyph);{char dn[16];snprintf(price,sizeof(price),"%s %s",glyph,ui_dotted(cost,dn,sizeof(dn)));}ImVec2 ps;igCalcTextSize(&ps,price,NULL,false,-1);
  float right=end.x-8-bw,text_x=at.x+8+side+10,text_w=right-ps.x-18-text_x;
  ImDrawList_PushClipRect(draw,(ImVec2){text_x,at.y},(ImVec2){text_x+fmaxf(10,text_w),end.y},true);
  float line=igGetTextLineHeight();
  ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+h*.5f-line-1},igGetColorU32_Col(ImGuiCol_Text,1),name,NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){text_x,at.y+h*.5f+1},igGetColorU32_Col(ImGuiCol_TextDisabled,1),hint,NULL);
  ImDrawList_PopClipRect(draw);
  if(new_key&&!ui_settings_seen(new_key)){ImVec2 ns;igCalcTextSize(&ns,name,NULL,false,-1);ui_settings_new_bubble_for(text_x+fminf(ns.x,text_w)+6,at.y+h*.5f-line-1,line,new_key);}
  ImDrawList_AddText_Vec2(draw,(ImVec2){right-ps.x-12,at.y+(h-line)*.5f},d->self_points>=cost?0xff66d1ff:0xff7a8a99,price,NULL);
  if(hovered&&hint[0]&&igIsMouseHoveringRect((ImVec2){text_x,at.y},(ImVec2){right-ps.x-18,end.y},true))chest_tip("%s\n%s",name,hint);
  igSetCursorScreenPos((ImVec2){right,at.y+(h-igGetFrameHeight())*.5f});
  bool afford=d->self_points>=cost;
  igBeginDisabled(!afford||!enabled||!d->available);bool hit=colored_action(LocalizeLabel("TEXT_STORE_BUY"),true);igEndDisabled();
  if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){if(!afford)chest_tip(LocalizeText("TEXT_REWARD_NEEDS"),(int)ceil(cost-d->self_points));else if(!enabled&&why)chest_tip("%s",why);}
  igSetCursorScreenPos(at);igDummy((ImVec2){room.x,h});igDummy((ImVec2){0,0});
  igPopID();return hit;
}
// The old card titles carry the price ("45 Points: VIP for 7 days"): the row shows it apart, so it goes.
static void store_title(char* out,size_t size,const char* format,int cost){
  char full[160];snprintf(full,sizeof(full),format,cost);const char* rest=strstr(full,": ");snprintf(out,size,"%s",rest?rest+2:full);
  if(out[0]>='a'&&out[0]<='z')out[0]-=32;
}
static void store_icon_vip(ImDrawList* draw,ImVec2 at,float side,int kind){gift_item_picture_on(draw,at,side,kind,NULL,true);}
static void store_icon_tag(ImDrawList* draw,ImVec2 at,float side,int arg){(void)arg;gift_item_picture_on(draw,at,side,SOCIAL_ITEM_TAG_SLOT,NULL,true);}
static void store_icon_chest(ImDrawList* draw,ImVec2 at,float side,int arg){chest_draw(draw,(ImVec2){at.x+side*.5f,at.y+side*.55f},side*1.05f,arg/10,arg%10,0,0,1,(float)igGetTime());}

static void store_vip_page(const social_snapshot* d){
  static const char* const titles[3]={"TEXT_STORE_VIP7","TEXT_STORE_VIP30","TEXT_STORE_VIP_PERMANENT"};
  static const char* const hints[3]={"TEXT_STORE_VIP7_HINT","TEXT_STORE_VIP30_HINT","TEXT_STORE_VIP_PERMANENT_HINT"};
  igTextColored((ImVec4){.77f,.55f,1,1},"%s",LocalizeText("TEXT_REWARDS_VIP"));igTextDisabled("%s",LocalizeLegacyText("Bought into your inventory: use it when you like, or gift it."));igSpacing();
  for(int k=0;k<3;k++){int cost=d->wallet.vip_cost[k];if(cost<=0)continue;
    char title[96];store_title(title,sizeof(title),LocalizeText(titles[k]),cost);
    char hint[256];snprintf(hint,sizeof(hint),"%s",LocalizeText(hints[k]));for(char* c=hint;*c;c++)if(*c=='\n')*c=' ';
    if(store_row(d,k,store_icon_vip,k+1,title,hint,cost,k<2?"REWARDS_STORE_VIP_TIMED":NULL,true,NULL)&&run((social_command){.action=SOCIAL_CLAIM_REWARD,.value=k+2}))reward_fx_sent(SOCIAL_CLAIM_REWARD,k+1,false);}
  if(d->wallet.vip_cost[0]>0)ui_settings_mark_seen("REWARDS_STORE_VIP_TIMED");
  // The way to VIP chests.
  if(d->wallet.chest_cost[SOCIAL_CHEST_VIP-1][0]>0){igSpacing();igSeparatorText(LocalizeLegacyText("Feeling lucky?"));
    // Centred: the four chests, then the line and its button.
    const char* line=LocalizeLegacyText("VIP Chests can hold Permanent VIP."),*see=LocalizeLegacyText("See VIP Chests");ImVec2 ls,bs;igCalcTextSize(&ls,line,NULL,false,-1);igCalcTextSize(&bs,see,NULL,false,-1);
    float text_w=fmaxf(ls.x,bs.x+igGetStyle()->FramePadding.x*2);center_row(4*62+12+text_w);
    ImVec2 at;igGetCursorScreenPos(&at);
    for(int t=1;t<=4;t++){ImVec2 c={at.x+30+(t-1)*62,at.y+26};chest_draw(igGetWindowDrawList(),c,50,SOCIAL_CHEST_VIP,t,0,0,1,(float)igGetTime());}
    igDummy((ImVec2){4*62,52});igSameLine(0,12);igBeginGroup();igDummy((ImVec2){0,4});igTextUnformatted(line,NULL);
    if(igSmallButton(see))store_page_request=STORE_PAGE_CHESTS+SOCIAL_CHEST_VIP;igEndGroup();}
}
static void store_extras_page(const social_snapshot* d){
  const social_wallet* w=&d->wallet;
  igTextColored((ImVec4){.47f,.86f,.78f,1},"%s",LocalizeLegacyText("Extras"));igSpacing();
  if(w->tag_slot_cost>0){char title[96];store_title(title,sizeof(title),LocalizeText("TEXT_STORE_TAG_SLOT"),w->tag_slot_cost);
    char hint[192];snprintf(hint,sizeof(hint),LocalizeText("TEXT_STORE_TAG_SLOT_HINT"),w->tag_slots,w->tag_slots_max);
    if(store_row(d,10,store_icon_tag,0,title,hint,w->tag_slot_cost,"TAG_SLOTS",true,NULL)){ui_settings_clear_bubble("TAG_SLOTS");if(run((social_command){.action=SOCIAL_BUY_TAG_SLOT}))reward_fx_sent(SOCIAL_BUY_TAG_SLOT,SOCIAL_ITEM_TAG_SLOT,false);}
    igTextDisabled("%s",LocalizeText("TEXT_STORE_TAG_SLOT_INVENTORY"));}
}
static void store_deco_open(int category){store_page_request=STORE_PAGE_DECO+category;}
static void store_deco_page(const social_snapshot* d,int category){
  ui_settings_mark_seen("PROFILE_DECORATION");if(category==5)ui_settings_mark_seen("PROFILE_DECORATION_PACKS");
  igTextColored((ImVec4){.87f,.68f,1,1},"%s",category==5?LocalizeLegacyText("Packs"):decoration_category(category));
  igTextDisabled("%s",LocalizeLegacyText("Click a decoration to see it on your profile."));igSpacing();
  deco_store_grid(d,category);
}

// The sidebar. Decorations open their kinds under them as a tree; Chests is one page split by kind.
static int store_nav_index;
static float store_nav_icon_width(void){return igGetFontSize()*1.6f;}
static bool store_nav_entry(unsigned icon,const char* label,bool selected,int depth,bool last,const char* new_key,int count){
  const ImGuiStyle* style=igGetStyle();float indent=igGetFontSize()*1.3f;char id[32];snprintf(id,sizeof(id),"##store_nav_%d",store_nav_index++); // labels repeat (Avatar under Chests and Decorations)
  bool hit=igSelectable_Bool(id,selected,0,(ImVec2){0,igGetFrameHeight()});ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  ImDrawList* draw=igGetWindowDrawList();float mid=(lo.y+hi.y)*.5f,x=lo.x+style->FramePadding.x;
  if(depth){ImU32 line=0x70a0a0a0;float lx=x+indent*.35f;ImDrawList_AddLine(draw,(ImVec2){lx,lo.y-style->ItemSpacing.y},(ImVec2){lx,last?mid:hi.y},line,1);ImDrawList_AddLine(draw,(ImVec2){lx,mid},(ImVec2){lx+indent*.45f,mid},line,1);x+=indent;}
  if(icon){char g[5];emoji_utf8(icon,g);ImVec2 gs;igCalcTextSize(&gs,g,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){x+(igGetFontSize()*1.1f-gs.x)*.5f,mid-gs.y*.5f},igGetColorU32_Col(depth?ImGuiCol_TextDisabled:ImGuiCol_Text,1),g,NULL);}
  x+=store_nav_icon_width();
  ImDrawList_AddText_Vec2(draw,(ImVec2){x,mid-igGetFontSize()*.5f},igGetColorU32_Col(ImGuiCol_Text,1),label,NULL);
  if(new_key&&!ui_settings_seen(new_key))ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-2,lo.y+2,hi.y-lo.y-4,new_key);
  else if(count>0)toolbar_bubble((ImVec2){hi.x-12,lo.y+4},count);
  return hit;
}
static int store_chest_scroll;
// Top Up's New key (the old tab's, then its leaderboard button), or NULL. Only while the backend sends Top Up.
static const char* store_top_up_key(const social_snapshot* d){
  if(!d->wallet.top_up.known)return NULL;
  return !ui_settings_seen("REWARDS_TOP_UP_TAB")?"REWARDS_TOP_UP_TAB":d->wallet.top_up.board_known&&!ui_settings_seen("TOP_UP_BOARD")?"TOP_UP_BOARD":NULL;
}
static int store_chests_held(const social_snapshot* d,int kind){int n=0;for(int k=kind?kind:1;k<=(kind?kind:SOCIAL_CHEST_KINDS);k++)for(int t=0;t<4;t++)n+=d->wallet.chests[k-1][t];return n;}
static void rewards_store_tab(const social_snapshot* d){
  if(store_page_request>=0){store_page=store_page_request;store_page_request=-1;}
  // Links to one chest kind open the Chests page scrolled to its section.
  if(store_page>STORE_PAGE_CHESTS&&store_page<STORE_PAGE_LAB){store_chest_scroll=store_page-STORE_PAGE_CHESTS;store_page=STORE_PAGE_CHESTS;}
  bool chests=false;for(int k=0;k<SOCIAL_CHEST_KINDS;k++)chests|=d->wallet.chest_cost[k][0]>0;
  bool lab=chest_lab_allowed(d),decos=d->decoration_count>0;
  if(store_page>=STORE_PAGE_CHESTS&&store_page<STORE_PAGE_LAB&&!chests&&!lab)store_page=STORE_PAGE_VIP;
  if(store_page==STORE_PAGE_LAB&&!lab)store_page=STORE_PAGE_VIP;
  if(store_page==STORE_PAGE_TOP_UP&&!d->wallet.top_up.known)store_page=STORE_PAGE_VIP;
  if(store_page>=STORE_PAGE_DECO&&store_page<STORE_PAGE_CHESTS&&(!decos||(store_page==STORE_PAGE_DECO+5&&!d->decoration_pack_count)))store_page=STORE_PAGE_VIP;
  rewards_balance(d);igSpacing();
  // Glyphs: VIP diamond, chest box, decorations paint roller, extras plus, the Lab's flask; chest kinds and decoration kinds.
  static const unsigned top_icons[6]={0xe919,0xe95e,0xe90c,0xea0a,0xe9aa,0xe9a5},chest_icons[SOCIAL_CHEST_KINDS]={0xe919,0xe93b,0xe971,0xe93f,0xe923,0xe92e},deco_icons[5]={0xe971,0xe93f,0xea5c,0xe923,0xe92e};
  const char* deco_kinds[5]={LocalizeText("TEXT_DECO_AVATAR_TAB"),LocalizeLegacyText("Card"),LocalizeText("TEXT_DECO_NAME_TAB"),LocalizeText("TEXT_DECO_PROFILE_TAB"),LocalizeLegacyText("Packs")};
  const char* tops[6]={LocalizeText("TEXT_REWARDS_VIP"),LocalizeLegacyText("Chests"),LocalizeLegacyText("Decorations"),LocalizeLegacyText("Extras"),LocalizeLegacyText("Chest Lab"),LocalizeText("TEXT_REWARDS_TOP_UP")};
  const ImGuiStyle* style=igGetStyle();float widest=0,indent=igGetFontSize()*1.3f;
  for(int i=0;i<6;i++){ImVec2 s;igCalcTextSize(&s,tops[i],NULL,false,-1);widest=fmaxf(widest,s.x);}
  for(int k=0;k<5;k++){ImVec2 s;igCalcTextSize(&s,deco_kinds[k],NULL,false,-1);widest=fmaxf(widest,s.x+indent);}
  widest+=store_nav_icon_width();
  float sidebar=widest+ui_social_window_padding(style->WindowPadding).x*2+style->FramePadding.x*2+ui_settings_new_bubble_width()+8;
  // A decoration's details sit in a third column, fixed beside the grid like the inventory's.
  if(store_page<STORE_PAGE_DECO||store_page>=STORE_PAGE_CHESTS)deco_drawer.id=0;
  // The same column holds a picked chest tier's details and buttons (2026-12-08).
  if(store_page!=STORE_PAGE_CHESTS)chest_store_pick=0;
  ImVec2 whole;igGetContentRegionAvail(&whole);const bool chest_details=chest_store_pick!=0,details=chest_details||deco_drawer_open(d);
  if(!igBeginTable("##store_browser",details?3:2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0))return;
  igTableSetupColumn("Sections",ImGuiTableColumnFlags_WidthFixed,sidebar,0);igTableSetupColumn("Page",ImGuiTableColumnFlags_WidthStretch,0,0);
  if(details)igTableSetupColumn("Details",ImGuiTableColumnFlags_WidthFixed,fminf(380,fmaxf(260,whole.x*.3f)),0);
  igTableNextColumn();
  store_nav_index=0;
  ui_social_begin_child("store_nav",(ImVec2){sidebar,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
  if(store_nav_entry(top_icons[0],tops[0],store_page==STORE_PAGE_VIP,0,false,"REWARDS_STORE_VIP_TIMED",0))store_page=STORE_PAGE_VIP;
  if(chests||lab){bool in=store_page==STORE_PAGE_CHESTS;
    int reset_kind=chest_reset_kind(d);
    const char* chest_key=!ui_settings_seen("STORE_CHESTS")?"STORE_CHESTS":reset_kind?CHEST_RESET_KEY:!ui_settings_seen(CHEST_WINNERS_KEY)?CHEST_WINNERS_KEY:NULL;
    if(store_nav_entry(top_icons[1],tops[1],in,0,false,chest_key,in?0:store_chests_held(d,0))){store_page=STORE_PAGE_CHESTS;store_chest_scroll=reset_kind;
      // Straight to the locked tier, so its Reset Limit (and its New bubble) is in view.
      if(reset_kind)chest_store_pick=CHEST_PICK(reset_kind,chest_reset_tier(d,reset_kind));}}
  if(decos){bool fresh=!ui_settings_seen("PROFILE_DECORATION");
    if(store_nav_entry(top_icons[2],tops[2],false,0,false,fresh?"PROFILE_DECORATION":NULL,0))store_page=STORE_PAGE_DECO+1;
    int last=d->decoration_pack_count?5:4;
    for(int k=1;k<=last;k++)if(store_nav_entry(deco_icons[k-1],deco_kinds[k-1],store_page==STORE_PAGE_DECO+k,1,k==last,k==5&&!fresh?"PROFILE_DECORATION_PACKS":NULL,0))store_page=STORE_PAGE_DECO+k;}
  if(d->wallet.tag_slot_cost>0&&store_nav_entry(top_icons[3],tops[3],store_page==STORE_PAGE_EXTRAS,0,!lab,"TAG_SLOTS",0))store_page=STORE_PAGE_EXTRAS;
  if(d->wallet.top_up.known&&store_nav_entry(top_icons[5],tops[5],store_page==STORE_PAGE_TOP_UP,0,!lab,store_top_up_key(d),top_up_claimable(d)))store_page=STORE_PAGE_TOP_UP;
  if(lab){igSeparator();igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.6f,.35f,1});if(store_nav_entry(top_icons[4],tops[4],store_page==STORE_PAGE_LAB,0,true,NULL,0))store_page=STORE_PAGE_LAB;igPopStyleColor(1);
    if(igIsItemHovered(0))chest_tip("%s",LocalizeLegacyText("Developers: test chests without buying them."));}
  igEndChild();
  igTableNextColumn();
  ui_social_begin_child("store_page",(ImVec2){0,0},0,0);
  if(store_page==STORE_PAGE_VIP)store_vip_page(d);
  else if(store_page==STORE_PAGE_EXTRAS)store_extras_page(d);
  else if(store_page==STORE_PAGE_TOP_UP)store_top_up_page(d);
  else if(store_page>STORE_PAGE_DECO&&store_page<STORE_PAGE_CHESTS)store_deco_page(d,store_page-STORE_PAGE_DECO);
  else if(store_page==STORE_PAGE_CHESTS){ui_settings_mark_seen("STORE_CHESTS");chest_store_page(d,lab,chest_icons,&store_chest_scroll);}
  else if(store_page==STORE_PAGE_LAB){ui_settings_mark_seen("STORE_CHESTS");chest_lab_page(d);}
  igEndChild();
  if(details){igTableNextColumn();if(chest_details)chest_store_details(d);else deco_drawer_draw(d);}
  igEndTable();
}

// The inventory's chests (gifts_ui.inc calls these): a tile per kind and tier held, its details with Open and Share.
static int inventory_chest_tiles(const social_snapshot* d){
  int rows=0;
  for(int k=1;k<=SOCIAL_CHEST_KINDS;k++)for(int t=1;t<=4;t++){int held=d->wallet.chests[k-1][t-1];if(held<1)continue;rows++;
    // The kind as the name (tier coloured), the tier below it, and how many on the badge.
    ImVec2 lo,hi;int id=CHEST_PICK(k,t);bool clicked=inventory_tile(id,chest_kind_name(k),igColorConvertFloat4ToU32(chest_tier_look(t).light),chest_tier_name(t),&lo,&hi);bool hovered=igIsItemHovered(0);
    chest_draw(igGetWindowDrawList(),(ImVec2){(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f},(hi.x-lo.x)*.7f,k,t,hovered?.12f:0,hovered?.3f:0,1,(float)igGetTime());
    inventory_count_badge(lo,hi,held);
    if(hovered){char title[96],count[48];chest_title(k,t,title,sizeof(title));snprintf(count,sizeof(count),LocalizeText("TEXT_GIFT_IN_INVENTORY"),held);chest_tip("%s\n%s",title,count);}
    if(clicked)inventory_pick_toggle(id);}
  // Choice crates (Top Up, backend chest_extras.go), a later addition with their own New bubble.
  for(int t=1;t<=4;t++){int held=d->wallet.choice_crates[t-1];if(held<1)continue;rows++;
    ImVec2 lo,hi;int id=CHEST_PICK(SOCIAL_CHEST_CHOICE,t);bool clicked=inventory_tile(id,chest_kind_name(SOCIAL_CHEST_CHOICE),igColorConvertFloat4ToU32(chest_tier_look(t).light),chest_tier_name(t),&lo,&hi);bool hovered=igIsItemHovered(0);
    chest_draw(igGetWindowDrawList(),(ImVec2){(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f},(hi.x-lo.x)*.7f,SOCIAL_CHEST_CHOICE,t,hovered?.12f:0,hovered?.3f:0,1,(float)igGetTime());
    inventory_count_badge(lo,hi,held);
    if(inventory_key_new("CHOICE_CRATES"))ui_settings_new_bubble_for(lo.x+3,lo.y+3,igGetFontSize()+2,"CHOICE_CRATES");
    if(hovered){char title[96],count[48];chest_title(SOCIAL_CHEST_CHOICE,t,title,sizeof(title));snprintf(count,sizeof(count),LocalizeText("TEXT_GIFT_IN_INVENTORY"),held);chest_tip("%s\n%s\n%s",title,count,LocalizeText("TEXT_CHOICE_CRATE_HINT"));}
    if(clicked)inventory_pick_toggle(id);}
  return rows;
}
static bool inventory_chest_held(const social_snapshot* d,int id){
  int kind=chest_pick_kind(id),tier=chest_pick_tier(id);if(tier<1||tier>4)return false;
  if(kind==SOCIAL_CHEST_CHOICE)return d->wallet.choice_crates[tier-1]>0;
  return kind>=1&&kind<=SOCIAL_CHEST_KINDS&&d->wallet.chests[kind-1][tier-1]>0;
}
static void inventory_chest_body(const social_snapshot* d,int id);
// The details column for a chest, framed like the other items' (gifts_ui.inc inventory_details).
static void inventory_chest_details(const social_snapshot* d,int id){
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ImVec2 room;igGetContentRegionAvail(&room);
  ui_social_begin_child("inventory_details",(ImVec2){0,fmaxf(320,room.y-igGetTextLineHeightWithSpacing()*2)},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  float close=igGetFrameHeight();igGetContentRegionAvail(&room);char title[96];chest_title(chest_pick_kind(id),chest_pick_tier(id),title,sizeof(title));
  igPushTextWrapPos(igGetCursorPosX()+room.x-close-6);igTextColored(chest_tier_look(chest_pick_tier(id)).light,"%s",title);igPopTextWrapPos();
  ImVec2 after;igGetCursorPos(&after);igSetCursorPos((ImVec2){igGetCursorPosX()+room.x-close,igGetStyle()->WindowPadding.y});
  if(icon_button("##inventory_details_close",0xea0f,close))inventory_pick=0;if(igIsItemHovered(0))chest_tip("%s",LocalizeText("TEXT_CLOSE_7D9EB7AC"));igSetCursorPos(after);
  inventory_chest_body(d,id);
  igEndChild();igPopStyleColor(1);
}
static void inventory_chest_body(const social_snapshot* d,int id){
  if(chest_pick_kind(id)==SOCIAL_CHEST_CHOICE){chest_choice_body(d,chest_pick_tier(id));return;}
  int kind=chest_pick_kind(id),tier=chest_pick_tier(id),held=d->wallet.chests[kind-1][tier-1];
  ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float art=fminf(180,room.x*.7f);igDummy((ImVec2){room.x,art*.8f});
  chest_draw(igGetWindowDrawList(),(ImVec2){at.x+room.x*.5f,at.y+art*.42f},art,kind,tier,0,.2f+.1f*sinf((float)igGetTime()*2.5f),1,(float)igGetTime());
  char text[96];snprintf(text,sizeof(text),LocalizeText("TEXT_GIFT_IN_INVENTORY"),held);centered_heading(text,(ImVec4){1,.82f,.48f,1});
  const social_chest_info* info=chest_info(d);snprintf(text,sizeof(text),info->rolls[tier-1]>1?LocalizeLegacyText("%d squares, %d%% hit chance each"):LocalizeLegacyText("%d square, %d%% hit chance"),info->rolls[tier-1],(chest_hit(info,kind,tier)+5)/10);centered_heading(text,(ImVec4){.7f,.75f,.82f,1});
  igSpacing();
  static int amount=1;if(amount>held)amount=held;if(amount<1)amount=1;
  if(held>1){igGetContentRegionAvail(&room);igSetNextItemWidth(room.x);igSliderInt("##chest_amount",&amount,1,held>50?50:held,LocalizeLegacyText("Open %d"),0);}
  char one[48],all[48];snprintf(one,sizeof(one),held>1?LocalizeLegacyText("Open %d"):LocalizeLegacyText("Open"),amount);snprintf(all,sizeof(all),LocalizeLegacyText("Open all (%d)"),held>50?50:held);
  const char* share=LocalizeLegacyText("Share");int clicked;
  if(held>1){const char* labels[3]={one,all,share};bool enabled[3]={d->available,d->available,d->available},green[3]={true,true,false};
    const char* tips[3]={NULL,held>50?LocalizeLegacyText("Up to 50 at once."):NULL,LocalizeLegacyText("Show it off in a chat.")};
    inventory_detail_buttons(labels,enabled,green,tips,3,&clicked);}
  else{const char* labels[2]={one,share};bool enabled[2]={d->available,d->available},green[2]={true,false};const char* tips[2]={NULL,LocalizeLegacyText("Show it off in a chat.")};
    inventory_detail_buttons(labels,enabled,green,tips,2,&clicked);if(clicked==1)clicked=2;}
  if(clicked==0)chest_open_request(d,kind,tier,amount);
  if(clicked==1)chest_open_request(d,kind,tier,held>50?50:held);
  if(clicked==2)chest_share_open(kind,tier,held);
}
