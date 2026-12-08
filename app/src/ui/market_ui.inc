/*
 * File:   app/src/ui/market_ui.inc
 * Author: Vinc1047
 * Added:  2026-12-04
 * Last Edited by: Vinc1047 [2026-12-08]
 *
 * Notes:
 *  - Included by social_ui.c after the inventory and chest helpers.
 *  - 2026-12-06 layout: listings on the left, the picked one's details on the right; listing form is a
 *    give/get trade box. Notifications stay one column.
 *  - Notifications not read yet are highlighted; a click marks that one read (SOCIAL_MARKET_READ with its id).
 *    market_ui.read keeps the ones sent so the highlight goes at once, before the next snapshot.
 */
static const char* const market_key="INVENTORY_MARKET";
static int market_drawn_frame;
static struct {
  social_id account,id,pick;
  int action,give,want,page,tab,decision;
  bool auction;
  char give_amount[24],want_amount[24],hours[16],reason[961];
  social_id read[32];int read_next;
  int preview;float preview_y; // the item hovered in a picker list, shown big beside it
} market_ui;

static bool help_segment(const char* label,int found,bool searching,bool selected,float width,float height); // social_ui.c

// Status colours (ABGR): buy now green, bidding soon blue, auction amber, ended grey.
#define MARKET_GREEN 0xff9ae37fu
#define MARKET_BLUE 0xffffc48cu
#define MARKET_AMBER 0xff61c0ffu
#define MARKET_GREY 0xff99908au

static bool market_send(int op,social_id id,int other,int value,int64_t seconds,const char* text){
  return run((social_command){.action=SOCIAL_MARKET,.channel=(social_channel)op,.item_id=id,
    .user_id=other,.value=value,.duration_seconds=seconds,.text=text});
}

static bool market_button(const char* label){
  return igButton(LocalizeLegacyText(label),(ImVec2){0,0});
}

static void market_edit(int action,social_id id){
  market_ui.action=action;market_ui.id=id;market_ui.give=0;market_ui.want=SOCIAL_ITEM_QUEST_POINTS;
  market_ui.auction=false;
  snprintf(market_ui.give_amount,sizeof(market_ui.give_amount),"1");
  snprintf(market_ui.want_amount,sizeof(market_ui.want_amount),"1");
  snprintf(market_ui.hours,sizeof(market_ui.hours),"24");
  market_ui.reason[0]=0;
}

static bool market_bound_decoration(int id){return vip_level_item(id);}

static bool market_chest(int kind){return kind>SOCIAL_MARKET_CHEST&&kind<SOCIAL_MARKET_CHEST+70;}

static bool market_pack_held(const social_snapshot* d,const social_decoration_pack* p,bool owned){
  bool valid=false;
  for(int i=0;i<4;i++){
    int id=p->items[i];if(!id)continue;
    const social_decoration* item=decoration_find(d,id);
    if(!item||item->target==SOCIAL_DECORATION_FOR_CLANS||market_bound_decoration(id)||(owned&&item->count<1))return false;
    valid=true;
  }
  return valid;
}

static const social_decoration_pack* market_pack(const social_snapshot* d,int kind){
  for(size_t i=0;i<d->decoration_pack_count;i++)if(d->decoration_packs[i].id==kind)return &d->decoration_packs[i];
  return NULL;
}

// How many of an item the player holds. A pack: as many as its scarcest piece.
static double market_held(const social_snapshot* d,int kind){
  if(market_chest(kind)){int k=(kind-SOCIAL_MARKET_CHEST)/10,t=kind%10;return k>=1&&k<=SOCIAL_CHEST_KINDS&&t>=1&&t<=4?d->wallet.chests[k-1][t-1]:0;}
  const social_decoration_pack* p=market_pack(d,kind);
  if(p){int n=-1;for(int i=0;i<4;i++)if(p->items[i]){const social_decoration* x=decoration_find(d,p->items[i]);int c=x?x->count:0;if(n<0||c<n)n=c;}return n<0?0:n;}
  if(decoration_item(kind)){const social_decoration* x=decoration_find(d,kind);return x?x->count:0;}
  if(kind==SOCIAL_ITEM_QUEST_POINTS)return d->self_points;
  if(kind==SOCIAL_ITEM_CLAN_POINTS)return d->wallet.clan_points;
  return gift_unit_held(d,kind);
}

static const char* market_item_name(const social_snapshot* d,int kind,char* buf,size_t size){
  const social_decoration_pack* p=market_pack(d,kind);
  if(p)return p->name;
  const social_decoration* item=decoration_find(d,kind);
  if(item)return item->name;
  if(market_chest(kind)){
    chest_title((kind-SOCIAL_MARKET_CHEST)/10,kind%10,buf,size);
    return buf;
  }
  return kind?gift_item_name(kind):LocalizeLegacyText("Choose an item");
}

static const char* market_asset_name(const social_market_asset* a){return a->kind<10000?LocalizeLegacyText(a->name):a->name;}

static ImVec4 market_asset_color(const social_snapshot* d,int kind){
  if(market_chest(kind))return chest_tier_look(kind%10).light;
  const social_decoration* x=decoration_item(kind)?decoration_find(d,kind):NULL;
  if(x&&deco_tier_color(x->tier)){ImVec4 c;igColorConvertU32ToFloat4(&c,deco_tier_color(x->tier));return c;}
  if(market_pack(d,kind))return (ImVec4){.87f,.68f,1,1};
  return gift_item_color(kind);
}

// The item's picture in a side x side square: chests and decorations as the inventory draws them, a pack as its first
// decoration, everything else as its gift picture.
static void market_asset_picture(const social_snapshot* d,ImDrawList* draw,ImVec2 at,float side,int kind){
  ImVec2 end={at.x+side,at.y+side};
  if(market_chest(kind)){
    int k=(kind-SOCIAL_MARKET_CHEST)/10,t=kind%10;chest_look L=chest_tier_look(t);
    ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32((ImVec4){L.dark.x*.45f,L.dark.y*.45f,L.dark.z*.45f,1}),6,0);
    ImDrawList_AddRect(draw,at,end,igColorConvertFloat4ToU32((ImVec4){L.metal.x,L.metal.y,L.metal.z,.5f}),6,0,1);
    chest_draw(draw,(ImVec2){at.x+side*.5f,at.y+side*.55f},side*.72f,k,t,0,0,1,(float)igGetTime());
    return;
  }
  int id=kind;const social_decoration_pack* p=market_pack(d,kind);
  if(p)for(int i=0;i<4;i++)if(p->items[i]){id=p->items[i];break;}
  const social_decoration* x=decoration_item(id)?decoration_find(d,id):NULL;
  if(x&&x->category>=1&&x->category<=4){
    ImU32 tier=deco_tier_color(x->tier);float h=side*.62f;
    ImDrawList_AddRectFilled(draw,at,end,0xff281c18,6,0);
    decoration_sample(draw,(ImVec2){at.x,at.y+(side-h)*.5f},(ImVec2){end.x,at.y+(side+h)*.5f},x->id,x->category,x->variant,x->palette);
    ImDrawList_AddRect(draw,at,end,tier?(tier&0x00ffffffu)|0x90000000u:0x30ffffff,6,0,1);
    // A pack: a second frame peeking out behind.
    if(p)ImDrawList_AddRect(draw,(ImVec2){at.x+3,at.y-3},(ImVec2){end.x+3,end.y-3},0x50ffffff,6,0,1);
    return;
  }
  gift_item_picture_on(draw,at,side,kind,NULL,true);
}

// One item of a picker list: its picture, name and, for what the player gives, how many they have.
static void market_choice(const social_snapshot* d,int* chosen,int kind,const char* name,bool owned){
  float line=igGetTextLineHeight(),side=line+6;
  igPushID_Int(kind);
  ImVec2 at;igGetCursorScreenPos(&at);
  if(igSelectable_Bool("##choice",*chosen==kind,0,(ImVec2){0,side}))*chosen=kind;
  bool hovered=igIsItemHovered(0);ImVec2 hi;igGetItemRectMax(&hi);
  igPopID();
  ImDrawList* draw=igGetWindowDrawList();
  market_asset_picture(d,draw,at,side,kind);
  float right=hi.x-4;
  if(owned){char n[24],count[40];snprintf(count,sizeof(count),"x %s",points_text(market_held(d,kind),n,sizeof(n)));ImVec2 cs;igCalcTextSize(&cs,count,NULL,false,-1);
    right=hi.x-cs.x-6;ImDrawList_AddText_Vec2(draw,(ImVec2){right+2,at.y+(side-line)*.5f},igGetColorU32_Col(ImGuiCol_TextDisabled,1),count,NULL);right-=8;}
  ImDrawList_PushClipRect(draw,at,(ImVec2){right,at.y+side},true);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+side+8,at.y+(side-line)*.5f},igColorConvertFloat4ToU32(market_asset_color(d,kind)),name,NULL);
  ImDrawList_PopClipRect(draw);
  if(hovered){market_ui.preview=kind;market_ui.preview_y=at.y;}
}

// The hovered item big, left of the open picker list.
static void market_choice_preview(const social_snapshot* d,bool owned){
  if(!market_ui.preview)return;
  int kind=market_ui.preview;ImVec2 list;igGetWindowPos(&list);
  igSetNextWindowPos((ImVec2){list.x-8,market_ui.preview_y},ImGuiCond_Always,(ImVec2){1,0});
  igBeginTooltip();
  float side=96;ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){side,side});
  market_asset_picture(d,igGetWindowDrawList(),at,side,kind);
  char buf[161];igPushTextWrapPos(igGetCursorPosX()+fmaxf(side,180));
  igTextColored(market_asset_color(d,kind),"%s",market_item_name(d,kind,buf,sizeof(buf)));igPopTextWrapPos();
  if(owned){char n[24];igTextDisabled("%s %s",LocalizeLegacyText("You have"),points_text(market_held(d,kind),n,sizeof(n)));}
  igEndTooltip();
}

// A row of segments on a dark track, each as wide as its label. Returns the one clicked, or -1.
static int market_segments(const char* const* labels,int n,int selected,const int* bubbles,bool center){
  float h=igGetFrameHeight(),pad=igGetStyle()->FramePadding.x*2+10,w[8],width=0;
  for(int i=0;i<n&&i<8;i++){ImVec2 s;igCalcTextSize(&s,labels[i],NULL,true,-1);w[i]=s.x+pad+(bubbles&&bubbles[i]>0?12:0);width+=w[i];}
  if(center)center_row(width);
  ImVec2 at;igGetCursorScreenPos(&at);
  ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x-2,at.y-2},(ImVec2){at.x+width+2,at.y+h+2},0xff181512,10,0);
  int clicked=-1;
  for(int i=0;i<n&&i<8;i++){
    if(i)igSameLine(0,0);
    igPushID_Int(i);
    if(help_segment(labels[i],0,false,i==selected,w[i],h))clicked=i;
    igPopID();
    if(bubbles&&bubbles[i]>0){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);toolbar_bubble((ImVec2){hi.x-4,lo.y+2},bubbles[i]);}
  }
  return clicked;
}

// Buttons centred on one line. Returns the index clicked, or -1. green: 1 green, -1 red, 0 plain.
static int market_button_row(const char* const* labels,const int* green,const bool* enabled,int n){
  float width=0;for(int i=0;i<n;i++)width+=action_width(LocalizeLegacyText(labels[i]))+(i?igGetStyle()->ItemSpacing.x:0);
  center_row(width);int clicked=-1;
  for(int i=0;i<n;i++){
    if(i)igSameLine(0,-1);
    igBeginDisabled(enabled&&!enabled[i]);
    bool hit=green&&green[i]?colored_action(LocalizeLegacyText(labels[i]),green[i]>0):market_button(labels[i]);
    igEndDisabled();
    if(hit)clicked=i;
  }
  return clicked;
}

static void market_status(const social_market_listing* l,time_t now,char* out,size_t size,ImU32* color){
  char left[48];
  if(!l->start){*color=MARKET_GREEN;snprintf(out,size,"%s",LocalizeLegacyText("Buy now"));}
  else if(l->start>now){*color=MARKET_BLUE;snprintf(out,size,"%s %s",LocalizeLegacyText("Bidding starts in"),gift_time_left(l->start-now,left,sizeof(left)));}
  else if(l->end>now){*color=MARKET_AMBER;snprintf(out,size,"%s %s",LocalizeLegacyText("Bidding ends in"),gift_time_left(l->end-now,left,sizeof(left)));}
  else{*color=MARKET_GREY;snprintf(out,size,"%s",LocalizeLegacyText("Bidding ended"));}
}

static void market_picker(const social_snapshot* d,const char* label,int* chosen,bool owned){
  char buf[161];
  igPushID_Str(label);
  if(label[0])igTextUnformatted(LocalizeLegacyText(label),NULL);
  igSetNextItemWidth(-1);
  if(igBeginCombo("##asset",market_item_name(d,*chosen,buf,sizeof(buf)),ImGuiComboFlags_HeightLarge)){
    market_ui.preview=0;
    for(int i=1;i<=SOCIAL_ITEM_TAG_SLOT;i++)if(!owned||inventory_held(d,i))
      market_choice(d,chosen,i,gift_item_name(i),owned);
    for(int i=1;i<=7;i++){
      int id=SOCIAL_ITEM_VIP_PASS+i;
      if(!owned||inventory_held(d,id))market_choice(d,chosen,id,gift_item_name(id),owned);
    }
    for(int k=1;k<=SOCIAL_CHEST_KINDS;k++)for(int t=1;t<=4;t++){
      if(owned&&!d->wallet.chests[k-1][t-1])continue;
      int id=SOCIAL_MARKET_CHEST+k*10+t;
      market_choice(d,chosen,id,market_item_name(d,id,buf,sizeof(buf)),owned);
    }
    for(size_t i=0;i<d->decoration_pack_count;i++){
      const social_decoration_pack* p=&d->decoration_packs[i];
      if(market_pack_held(d,p,owned))market_choice(d,chosen,p->id,p->name,owned);
    }
    for(size_t i=0;i<d->decoration_count;i++){
      const social_decoration* item=&d->decorations[i];
      if(item->target==SOCIAL_DECORATION_FOR_CLANS||market_bound_decoration(item->id)||(owned&&item->count<1))continue;
      market_choice(d,chosen,item->id,item->name,owned);
    }
    market_choice_preview(d,owned);
    igEndCombo();
  }
  igPopID();
}

static void market_number(const char* label,char* buffer,size_t size){
  igPushID_Str(label);
  if(label[0])igTextUnformatted(LocalizeLegacyText(label),NULL);
  igSetNextItemWidth(-1);
  igInputText("##quantity",buffer,size,ImGuiInputTextFlags_CharsDecimal,NULL,NULL);
  igPopID();
}

static void market_centered_disabled(const char* text){
  ImVec2 size,room;igCalcTextSize(&size,text,NULL,false,-1);igGetContentRegionAvail(&room);
  // Too long for one line: wrapped, from the left.
  if(room.x<=size.x){igPushTextWrapPos(0);igTextDisabled("%s",text);igPopTextWrapPos();return;}
  igSetCursorPosX(igGetCursorPosX()+(room.x-size.x)*.5f);
  igTextDisabled("%s",text);
}

// One side of the trade box: its heading, the picture, the item and how many.
static void market_trade_side(const social_snapshot* d,const char* id,const char* heading,int* chosen,char* amount,size_t size,bool owned,float width){
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_FrameBg]);
  ui_social_begin_child(id,(ImVec2){width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  market_centered_disabled(LocalizeLegacyText(heading));
  float side=48;ImVec2 room;igGetContentRegionAvail(&room);
  igSetCursorPosX(igGetCursorPosX()+(room.x-side)*.5f);
  ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){side,side});ImDrawList* draw=igGetWindowDrawList();
  if(*chosen)market_asset_picture(d,draw,at,side,*chosen);
  else{ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},0x50ffffff,6,0,1);
    ImVec2 q;igCalcTextSize(&q,"?",NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+(side-q.x)*.5f,at.y+(side-q.y)*.5f},0x80ffffff,"?",NULL);}
  igSpacing();
  market_picker(d,"",chosen,owned);
  igTextDisabled("x");igSameLine(0,-1);market_number("",amount,size);
  // What the player gives: how many they have, red when the quantity asks for more.
  if(owned&&*chosen){
    double held=market_held(d,*chosen),want=strtod(amount,NULL);char n[24],line[64];
    snprintf(line,sizeof(line),"%s %s",LocalizeLegacyText("You have"),points_text(held,n,sizeof(n)));
    ImVec2 ts,room;igCalcTextSize(&ts,line,NULL,false,-1);igGetContentRegionAvail(&room);if(room.x>ts.x)igSetCursorPosX(igGetCursorPosX()+(room.x-ts.x)*.5f);
    if(want>held)igTextColored((ImVec4){1,.45f,.45f,1},"%s",line);else igTextDisabled("%s",line);
  }
  igEndChild();igPopStyleColor(1);
}

// Two arrows, one each way, in the middle of the gap between the trade box's sides.
static void market_trade_arrows(ImDrawList* draw,float x0,float x1,float mid){
  ImU32 ink=0xb0ffffff;float w=x1-x0,a=x0+w*.22f,b=x1-w*.22f,s=4;
  ImDrawList_AddLine(draw,(ImVec2){a,mid-5},(ImVec2){b,mid-5},ink,1.5f);
  ImDrawList_AddTriangleFilled(draw,(ImVec2){b+2,mid-5},(ImVec2){b-s,mid-5-s},(ImVec2){b-s,mid-5+s},ink);
  ImDrawList_AddLine(draw,(ImVec2){a,mid+5},(ImVec2){b,mid+5},ink,1.5f);
  ImDrawList_AddTriangleFilled(draw,(ImVec2){a-2,mid+5},(ImVec2){a+s,mid+5-s},(ImVec2){a+s,mid+5+s},ink);
}

static void market_post_form(const social_snapshot* d){
  rewards_card_begin("market_post");
  market_centered_disabled(LocalizeLegacyText("List an item"));
  igSpacing();
  const ImGuiStyle* style=igGetStyle();float gap=44;ImVec2 room;igGetContentRegionAvail(&room);
  float width=fminf(240,(room.x-gap-style->ItemSpacing.x*2)*.5f);
  center_row(width*2+gap+style->ItemSpacing.x*2);
  market_trade_side(d,"market_give","You give",&market_ui.give,market_ui.give_amount,sizeof(market_ui.give_amount),true,width);
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  igSameLine(0,-1);igDummy((ImVec2){gap,1});
  market_trade_arrows(igGetWindowDrawList(),hi.x+style->ItemSpacing.x,hi.x+style->ItemSpacing.x+gap,(lo.y+hi.y)*.5f);
  igSameLine(0,-1);
  market_trade_side(d,"market_want","You get",&market_ui.want,market_ui.want_amount,sizeof(market_ui.want_amount),false,width);
  igSpacing();
  // Fixed price or auction, and how long the bidding runs.
  const char* kinds[2]={LocalizeLegacyText("Fixed price"),LocalizeLegacyText("Auction")};
  {float track=0;for(int i=0;i<2;i++){ImVec2 s;igCalcTextSize(&s,kinds[i],NULL,true,-1);track+=s.x+style->FramePadding.x*2+10;}
   float hours=0;const char* unit=LocalizeLegacyText("hours");
   if(market_ui.auction){ImVec2 s;igCalcTextSize(&s,unit,NULL,false,-1);hours=style->ItemSpacing.x*2+60+s.x+style->ItemSpacing.x;}
   center_row(track+hours);
   int hit=market_segments(kinds,2,market_ui.auction,NULL,false);if(hit>=0)market_ui.auction=hit==1;
   if(market_ui.auction){igSameLine(0,style->ItemSpacing.x*2);igSetNextItemWidth(60);
     igInputText("##hours",market_ui.hours,sizeof(market_ui.hours),ImGuiInputTextFlags_CharsDecimal,NULL,NULL);
     if(igIsItemHovered(0))igSetTooltip("%s",LocalizeLegacyText("Bidding duration in hours"));
     igSameLine(0,-1);igAlignTextToFramePadding();igTextDisabled("%s",unit);}}
  int64_t seconds=0;
  if(market_ui.auction){
    char* end;
    int64_t hours=strtoll(market_ui.hours,&end,10);
    if(hours>0&&!*end&&hours<=INT64_MAX/3600)seconds=hours*3600;
    market_centered_disabled(LocalizeLegacyText("Bidding starts after 24 hours. The requested quantity is the buy-now price."));
  }
  igSpacing();
  const char* labels[2]={"Post listing","Cancel"};int green[2]={1,0};
  bool enabled[2]={market_ui.give&&market_ui.want&&(!market_ui.auction||seconds),true};
  int hit=market_button_row(labels,green,enabled,2);
  if(hit==0){
    char amount[50];snprintf(amount,sizeof(amount),"%s,%s",market_ui.give_amount,market_ui.want_amount);
    if(market_send(SOCIAL_MARKET_POST,market_ui.give,market_ui.want,0,seconds,amount))market_ui.action=0;
  }
  if(hit==1)market_ui.action=0;
  rewards_card_end();
}

// One listing in the left column: picture, name, status, and the price on the right.
static void market_list_row(const social_snapshot* d,const social_market_listing* l,time_t now){
  const ImGuiStyle* style=igGetStyle();float line=igGetTextLineHeight(),pad=6,pic=line*2+4,h=pic+pad*2;
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  igPushID_Int((int)l->id);
  bool clicked=igInvisibleButton("##market_row",(ImVec2){room.x,h},0),hovered=igIsItemHovered(0);
  igPopID();
  bool picked=market_ui.pick==l->id;ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+room.x,at.y+h};
  ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32(style->Colors[hovered?ImGuiCol_ButtonHovered:ImGuiCol_FrameBg]),8,0);
  ImDrawList_AddRect(draw,at,end,picked?0xffffa04c:hovered?0x80ffffff:0x30ffffff,8,0,picked?1.5f:1);
  market_asset_picture(d,draw,(ImVec2){at.x+pad,at.y+pad},pic,l->give.kind);
  // The price: what the seller wants, its amount and a small picture.
  float small=line+2;const char* price=l->has_bid?l->bid:l->want.amount;ImVec2 ps;igCalcTextSize(&ps,price,NULL,false,-1);
  float price_x=end.x-pad-small-4-ps.x,mid=(at.y+end.y)*.5f;
  ImDrawList_AddText_Vec2(draw,(ImVec2){price_x,mid-ps.y*.5f},igColorConvertFloat4ToU32(market_asset_color(d,l->want.kind)),price,NULL);
  market_asset_picture(d,draw,(ImVec2){end.x-pad-small,mid-small*.5f},small,l->want.kind);
  // Name and status, cut before the price.
  float x=at.x+pad+pic+8;
  ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){price_x-8,end.y},true);
  char name[200];
  if(strcmp(l->give.amount,"1"))snprintf(name,sizeof(name),"%s  x%s",market_asset_name(&l->give),l->give.amount);
  else snprintf(name,sizeof(name),"%s",market_asset_name(&l->give));
  ImDrawList_AddText_Vec2(draw,(ImVec2){x,mid-line-1},igColorConvertFloat4ToU32(market_asset_color(d,l->give.kind)),name,NULL);
  char status[128];ImU32 color;market_status(l,now,status,sizeof(status),&color);
  if(l->seller==d->self_id){size_t n=strlen(status);snprintf(status+n,sizeof(status)-n,"  -  %s",LocalizeLegacyText("Your listing"));}
  else if(l->starred){size_t n=strlen(status);snprintf(status+n,sizeof(status)-n,"  -  %s",LocalizeLegacyText("Starred"));}
  ImDrawList_AddText_Vec2(draw,(ImVec2){x,mid+1},color,status,NULL);
  ImDrawList_PopClipRect(draw);
  if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
  if(clicked&&!picked){market_ui.pick=l->id;if(market_ui.action!=SOCIAL_MARKET_POST)market_ui.action=0;}
}

// A label on the left and a value in the item's colour on the right, on a dark strip.
static void market_info_line(const char* label,const char* value,ImVec4 color){
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float h=igGetFrameHeight();
  ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+h},0xff181512,6,0);
  ImVec2 vs;igCalcTextSize(&vs,value,NULL,false,-1);float ty=at.y+(h-igGetTextLineHeight())*.5f;
  ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+room.x-vs.x-16,at.y+h},true);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+8,ty},igGetColorU32_Col(ImGuiCol_TextDisabled,1),label,NULL);
  ImDrawList_PopClipRect(draw);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+room.x-vs.x-8,ty},igColorConvertFloat4ToU32(color),value,NULL);
  igDummy((ImVec2){room.x,h});
}

// The picked listing: picture and name, prices, the auction's time, and what can be done with it.
static void market_details(const social_snapshot* d,const social_market_listing* l,time_t now){
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
  ui_social_begin_child("market_details",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  igPushID_Int((int)l->id);
  float side=56;ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){side,side});
  market_asset_picture(d,igGetWindowDrawList(),at,side,l->give.kind);
  igSameLine(0,10);igBeginGroup();
  {ImVec2 room;igGetContentRegionAvail(&room);
   ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.15f);
   igPushTextWrapPos(igGetCursorPosX()+room.x);igTextColored(market_asset_color(d,l->give.kind),"%s",market_asset_name(&l->give));igPopTextWrapPos();if(bold)igPopFont();}
  if(strcmp(l->give.amount,"1"))igText("x%s",l->give.amount);
  if(l->seller==d->self_id)igTextDisabled("%s",LocalizeLegacyText("Your listing"));else igTextDisabled("@%s",l->owner);
  igEndGroup();
  igSpacing();
  char value[220];
  snprintf(value,sizeof(value),"%s %s",l->want.amount,market_asset_name(&l->want));
  ImVec4 want=market_asset_color(d,l->want.kind);
  market_info_line(LocalizeLegacyText("Buy now for"),value,want);
  bool notice=l->start>now,open=l->start&&!notice&&l->end>now;
  if(l->start&&l->has_bid){
    snprintf(value,sizeof(value),"%s %s",l->bid,market_asset_name(&l->want));
    market_info_line(LocalizeLegacyText(l->leading?"Your leading bid":"Highest bid"),value,l->leading?(ImVec4){.5f,1,.6f,1}:want);
  }
  // The auction's clock: a bar while bidding runs, the date it starts or ends under it.
  if(l->start){
    char status[128],date[48]="";ImU32 color;market_status(l,now,status,sizeof(status),&color);
    time_t when=notice?l->start:l->end;struct tm* tm=localtime(&when);if(tm)strftime(date,sizeof(date),"%Y-%m-%d %H:%M",tm);
    igSpacing();
    if(open&&l->end>l->start){
      ImVec2 bar,room;igGetCursorScreenPos(&bar);igGetContentRegionAvail(&room);float f=(float)(now-l->start)/(float)(l->end-l->start);f=f<0?0:f>1?1:f;
      ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,bar,(ImVec2){bar.x+room.x,bar.y+5},0xff181512,3,0);
      ImDrawList_AddRectFilled(draw,bar,(ImVec2){bar.x+room.x*f,bar.y+5},MARKET_AMBER,3,0);igDummy((ImVec2){room.x,5});
    }
    ImVec4 c;igColorConvertU32ToFloat4(&c,color);
    {ImVec2 s,room;igCalcTextSize(&s,status,NULL,false,-1);igGetContentRegionAvail(&room);if(room.x>s.x)igSetCursorPosX(igGetCursorPosX()+(room.x-s.x)*.5f);igTextColored(c,"%s",status);}
    if(date[0])market_centered_disabled(date);
  }
  igSpacing();
  // What can be done: the seller cancels (not once bid on), everyone else buys, counters, stars or bids.
  if(market_ui.action&&market_ui.action!=SOCIAL_MARKET_POST&&market_ui.id==l->id){
    int op=market_ui.action,other=0;const char* amount=NULL;
    igSeparator();igSpacing();
    if(op==SOCIAL_MARKET_BUY){snprintf(value,sizeof(value),"%s %s %s?",LocalizeLegacyText("Buy now for"),l->want.amount,market_asset_name(&l->want));market_centered_disabled(value);}
    if(op==SOCIAL_MARKET_CANCEL)market_centered_disabled(LocalizeLegacyText("Cancel listing"));
    if(op==SOCIAL_MARKET_COUNTER){
      market_picker(d,"You offer",&market_ui.want,true);
      market_number("Offer quantity",market_ui.want_amount,sizeof(market_ui.want_amount));
      other=market_ui.want;amount=market_ui.want_amount;
    }
    if(op==SOCIAL_MARKET_BID){
      market_number("Bid quantity",market_ui.want_amount,sizeof(market_ui.want_amount));
      igTextWrapped("%s",LocalizeLegacyText("Your bid is held until you win or are outbid."));
      amount=market_ui.want_amount;
    }
    igSpacing();
    const char* labels[2]={"Confirm","Back"};int green[2]={op==SOCIAL_MARKET_CANCEL?-1:1,0};
    int hit=market_button_row(labels,green,NULL,2);
    if(hit==0&&market_send(op,l->id,other,0,0,amount))market_ui.action=0;
    if(hit==1)market_ui.action=0;
  }
  else if(l->seller==d->self_id){
    const char* labels[1]={"Cancel listing"};int green[1]={-1};bool enabled[1]={!l->has_bid};
    if(market_button_row(labels,green,enabled,1)==0)market_edit(SOCIAL_MARKET_CANCEL,l->id);
  }
  else if(!l->end||l->end>now){
    // Place bid leads while bidding runs; otherwise Buy now does.
    const char* labels[4];int green[4],ops[4],n=0;
    if(open){labels[n]="Place bid";green[n]=1;ops[n++]=SOCIAL_MARKET_BID;}
    labels[n]="Buy now";green[n]=open?0:1;ops[n++]=SOCIAL_MARKET_BUY;
    labels[n]="Counteroffer";green[n]=0;ops[n++]=SOCIAL_MARKET_COUNTER;
    if(notice||l->starred){labels[n]=l->starred?"Unstar":"Star";green[n]=0;ops[n++]=SOCIAL_MARKET_STAR;}
    int hit=market_button_row(labels,green,NULL,n);
    if(hit>=0){if(ops[hit]==SOCIAL_MARKET_STAR)market_send(SOCIAL_MARKET_STAR,l->id,0,!l->starred,0,NULL);else market_edit(ops[hit],l->id);}
  }
  igPopID();
  igEndChild();igPopStyleColor(1);
}

static bool market_read_sent(social_id id){for(int i=0;i<32;i++)if(id&&market_ui.read[i]==id)return true;return false;}

// An inked rubber stamp, tilted, centred on c: SOLD, BOUGHT. Drawn straight, then its vertices are rotated.
static void market_stamp(ImDrawList* draw,ImVec2 c,const char* text,ImU32 ink){
  ImFont* font=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
  if(!font)font=igGetFont();
  float size=igGetFontSize()*1.25f;ImVec2 ts;ImFont_CalcTextSizeA(&ts,font,size,FLT_MAX,0,text,NULL,NULL);
  float px=size*.55f,py=size*.22f;
  ImVec2 lo={c.x-ts.x*.5f-px,c.y-ts.y*.5f-py},hi={c.x+ts.x*.5f+px,c.y+ts.y*.5f+py};
  int first=draw->VtxBuffer.Size;
  ImDrawList_AddRectFilled(draw,lo,hi,(ink&0x00ffffff)|0x18000000,5,0);
  ImDrawList_AddRect(draw,lo,hi,ink,5,0,2.5f);
  ImDrawList_AddRect(draw,(ImVec2){lo.x+4,lo.y+4},(ImVec2){hi.x-4,hi.y-4},ink,3,0,1);
  ImDrawList_AddText_FontPtr(draw,font,size,(ImVec2){c.x-ts.x*.5f,c.y-ts.y*.5f},ink,text,NULL,0,NULL);
  float a=-.2f,cs=cosf(a),sn=sinf(a); // about -11 degrees
  for(int i=first;i<draw->VtxBuffer.Size;i++){
    ImVec2* v=&draw->VtxBuffer.Data[i].pos;float x=v->x-c.x,y=v->y-c.y;
    v->x=c.x+x*cs-y*sn;v->y=c.y+x*sn+y*cs;
  }
}

// A notification. Not read yet: blue and marked New until clicked. A finished trade: green, with what was sold or
// bought and what came back.
static void market_event_row(const social_snapshot* d,const social_market_event* e){
  bool fresh=e->fresh&&!market_read_sent(e->id),done=e->sold||e->bought;
  igPushID_Int((int)e->id);
  ImVec4 bg=igGetStyle()->Colors[ImGuiCol_ChildBg];int colors=1;
  if(fresh)bg=(ImVec4){.1f,.16f,.25f,1};else if(done)bg=(ImVec4){.09f,.16f,.11f,1};
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,bg);
  if(fresh||done){igPushStyleColor_Vec4(ImGuiCol_Border,fresh?(ImVec4){.3f,.62f,1,.9f}:(ImVec4){.35f,.8f,.45f,.7f});colors++;}
  ui_social_begin_child("market_event",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
  ImVec2 win,size;igGetWindowPos(&win);igGetWindowSize(&size);ImDrawList* draw=igGetWindowDrawList();
  float side=48;ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){side,side});
  market_asset_picture(d,draw,at,side,e->give.kind);
  igSameLine(0,10);igBeginGroup();
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize);
   if(e->sold)igTextColored((ImVec4){.45f,1,.55f,1},"%s",LocalizeLegacyText("Item sold"));
   else if(e->bought)igTextColored((ImVec4){.55f,.8f,1,1},"%s",LocalizeLegacyText("Item bought"));
   else igTextColored(e->review?(ImVec4){1,.75f,.35f,1}:(ImVec4){.4f,.85f,1,1},"%s",LocalizeLegacyText(e->status));
   if(bold)igPopFont();}
  // Who, the status when the title did not say it, and when.
  {char when[48]="";if(e->at)chest_ago(e->at,when,sizeof(when));
   bool any=false;
   if(e->handle[0]){igSameLine(0,8);igTextDisabled("@%s",e->handle);any=true;}
   if(done){igSameLine(0,8);igTextDisabled("%s%s",any?"- ":"",LocalizeLegacyText(e->status));}
   if(when[0]){igSameLine(0,8);igTextDisabled("- %s",when);}}
  const char* joint=e->sold?"sold for":e->bought?"bought for":e->review||e->withdraw?"Offered in return":"Price";
  igTextColored(market_asset_color(d,e->give.kind),"%s %s",e->give.amount,market_asset_name(&e->give));
  igSameLine(0,-1);igTextDisabled("%s",LocalizeLegacyText(joint));
  igSameLine(0,-1);igTextColored(market_asset_color(d,e->want.kind),"%s %s",e->want.amount,market_asset_name(&e->want));
  if(e->reason[0])igTextWrapped("%s",e->reason);
  igEndGroup();
  if(e->review){
    if(market_ui.action==SOCIAL_MARKET_REVIEW&&market_ui.id==e->id){
      igSetNextItemWidth(-1);
      igInputTextWithHint("##reason",LocalizeLegacyText("Reason"),market_ui.reason,sizeof(market_ui.reason),0,NULL,NULL);
      const char* labels[2]={market_ui.decision?"Confirm acceptance":"Confirm decline","Back"};
      int green[2]={market_ui.decision?1:-1,0};bool enabled[2]={market_ui.reason[0]!=0,true};
      int hit=market_button_row(labels,green,enabled,2);
      if(hit==0&&market_send(SOCIAL_MARKET_REVIEW,e->id,0,market_ui.decision,0,market_ui.reason))market_ui.action=0;
      if(hit==1)market_ui.action=0;
    }else{
      const char* labels[2]={"Accept","Decline"};int green[2]={1,-1};
      int hit=market_button_row(labels,green,NULL,2);
      if(hit>=0){market_edit(SOCIAL_MARKET_REVIEW,e->id);market_ui.decision=hit==0;}
    }
  }
  if(e->withdraw){const char* labels[1]={"Withdraw offer"};if(market_button_row(labels,NULL,NULL,1)==0)market_send(SOCIAL_MARKET_WITHDRAW,e->id,0,0,0,NULL);}
  if(done)market_stamp(draw,(ImVec2){win.x+size.x-(fresh?150:110),win.y+size.y*.5f},
    LocalizeLegacyText(e->sold?"SOLD":"BOUGHT"),e->sold?0xd84a3ad8:0xd8e0a040);
  // New: a pill in the corner; any click on the card marks it read.
  bool clicked=false;
  if(fresh){
    const char* text=LocalizeLegacyText("New");ImVec2 ts;igCalcTextSize(&ts,text,NULL,false,-1);
    ImVec2 hi={win.x+size.x-8,win.y+6},lo={hi.x-ts.x-14,hi.y};hi.y=lo.y+ts.y+4;
    ImDrawList_AddRectFilled(draw,lo,hi,0xff3a3ad9,(hi.y-lo.y)*.5f,0);ImDrawList_AddText_Vec2(draw,(ImVec2){lo.x+7,lo.y+2},0xffffffff,text,NULL);
    if(igIsWindowHovered(ImGuiHoveredFlags_ChildWindows)){
      if(!igIsAnyItemHovered()){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeLegacyText("Click to mark it read"));}
      clicked=igIsMouseClicked_Bool(ImGuiMouseButton_Left,false);
    }
  }
  igEndChild();igPopStyleColor(colors);igDummy((ImVec2){0,2});
  if(clicked&&market_send(SOCIAL_MARKET_READ,e->id,0,0,0,NULL)){market_ui.read[market_ui.read_next]=e->id;market_ui.read_next=(market_ui.read_next+1)%32;}
  igPopID();
}

static void market_request(int tab,int page){
  if(service.market_tab!=tab||service.market_page!=page){
    service.market_tab=tab;service.market_page=page;service.chat_dirty=true;
  }
}

// Right-aligns what comes next on this line, width wide.
static void market_align_right(float width){
  igSameLine(0,-1);ImVec2 room;igGetContentRegionAvail(&room);
  if(room.x>width)igSetCursorPosX(igGetCursorPosX()+room.x-width);
}

static void market_content(const social_snapshot* d){
  const social_market* m=&d->market;
  market_drawn_frame=igGetFrameCount();
  ui_social_begin_child("market_content",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  const char* names[4]={LocalizeLegacyText("Browse"),LocalizeLegacyText("My listings"),LocalizeLegacyText("Starred"),LocalizeLegacyText("Notifications")};
  int bubbles[4]={0,0,0,m->unread};
  int hit=market_segments(names,4,market_ui.tab,bubbles,true);
  if(hit>=0&&hit!=market_ui.tab){market_ui.tab=hit;market_ui.page=0;market_ui.action=0;market_ui.pick=0;}
  market_request(market_ui.tab+1,market_ui.page);
  if(!m->ready||m->tab!=market_ui.tab||m->page!=market_ui.page){
    igDummy((ImVec2){0,8});market_centered_disabled(LocalizeLegacyText(m->ready?"Loading Market...":"Waiting for Market data..."));
    igEndChild();return;
  }
  ui_settings_mark_seen(market_key);
  const ImGuiStyle* style=igGetStyle();
  if(m->tab<=1){
    int limit=m->limit>0?m->limit:3;
    char count[64];snprintf(count,sizeof(count),"%d / %d  %s",m->own,limit,LocalizeLegacyText("active listings"));
    ImVec2 cs;igCalcTextSize(&cs,count,NULL,false,-1);
    market_align_right(cs.x+style->ItemSpacing.x+action_width(LocalizeLegacyText("List an item")));
    igAlignTextToFramePadding();igTextDisabled("%s",count);igSameLine(0,-1);
    igBeginDisabled(m->own>=limit||market_ui.action==SOCIAL_MARKET_POST);
    if(colored_action(LocalizeLegacyText("List an item"),true))market_edit(SOCIAL_MARKET_POST,0);
    igEndDisabled();
  }
  if(m->tab==3&&m->updates){
    market_align_right(action_width(LocalizeLegacyText("Mark updates read")));
    if(market_button("Mark updates read"))market_send(SOCIAL_MARKET_READ,0,0,0,0,NULL);
  }
  igSpacing();
  if(market_ui.action==SOCIAL_MARKET_POST)market_post_form(d);
  if(!m->listing_count&&!m->event_count){
    igDummy((ImVec2){0,8});
    centered_heading(LocalizeLegacyText(m->tab==3?"No Market notifications.":"No listings on this page."),(ImVec4){.65f,.7f,.75f,1});
  }
  time_t now=time(NULL);
  // The picked listing must be on this page; the first one is picked when none is.
  const social_market_listing* picked=NULL;
  for(size_t i=0;i<m->listing_count;i++)if(m->listings[i].id==market_ui.pick)picked=&m->listings[i];
  if(!picked&&m->listing_count){picked=&m->listings[0];market_ui.pick=picked->id;}
  if(m->listing_count){
    ImVec2 whole;igGetContentRegionAvail(&whole);
    if(igBeginTable("##market_split",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){
      igTableSetupColumn("Listings",ImGuiTableColumnFlags_WidthStretch,0,0);
      igTableSetupColumn("Details",ImGuiTableColumnFlags_WidthFixed,fminf(380,fmaxf(260,whole.x*.42f)),0);
      igTableNextColumn();
      for(size_t i=0;i<m->listing_count;i++)market_list_row(d,&m->listings[i],now);
      igTableNextColumn();
      market_details(d,picked,now);
      igEndTable();
    }
  }
  for(size_t i=0;i<m->event_count;i++)market_event_row(d,&m->events[i]);
  // Pages: Previous, the page number, Next.
  if(m->page>0||m->more){
    char page[48];snprintf(page,sizeof(page),"%s %d",LocalizeLegacyText("Page"),m->page+1);ImVec2 ps;igCalcTextSize(&ps,page,NULL,false,-1);
    float width=action_width(LocalizeLegacyText("Previous page"))+action_width(LocalizeLegacyText("Next page"))+ps.x+style->ItemSpacing.x*4;
    igSpacing();center_row(width);
    igBeginDisabled(m->page<=0);if(market_button("Previous page")){market_ui.page--;market_ui.action=0;market_ui.pick=0;}igEndDisabled();
    igSameLine(0,style->ItemSpacing.x*2);igAlignTextToFramePadding();igTextDisabled("%s",page);
    igSameLine(0,style->ItemSpacing.x*2);
    igBeginDisabled(!m->more);if(market_button("Next page")){market_ui.page++;market_ui.action=0;market_ui.pick=0;}igEndDisabled();
  }
  igEndChild();
}

static void rewards_inventory_tab(const social_snapshot* d){
  ui_settings_mark_seen("REWARDS_INVENTORY_TAB");
  if(market_ui.account!=d->self_id){memset(&market_ui,0,sizeof(market_ui));market_ui.account=d->self_id;}
  if(!igBeginTabBar("##inventory_sections",0))return;
  if(igBeginTabItem(LocalizeLegacyText("Items"),NULL,0)){
    market_request(0,0);inventory_items_tab(d);igEndTabItem();
  }
  char title[80];snprintf(title,sizeof(title),"%s###inventory_market",LocalizeLegacyText("Market"));
  bool open=igBeginTabItem(title,NULL,0);
  ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
  if(inventory_market_unread(d))toolbar_bubble((ImVec2){hi.x-4,lo.y+2},d->market.unread);
  if(inventory_key_new(market_key))
    ui_settings_new_bubble_for(hi.x+5,lo.y-igGetFontSize()*.45f,igGetFontSize(),market_key);
  if(open){market_content(d);igEndTabItem();}
  igEndTabBar();
}
