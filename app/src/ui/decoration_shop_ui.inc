/*
 * File:   app/src/ui/decoration_shop_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-01
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - decoration shop; VIP 2 and up equip name fonts without buying (backend wearsFontFree)
 *  - the drawer's price is on its Buy button ("Buy Again" once owned), Buy and Equip centred
 *  - VIP frames and set items are locked while VIP is not running (vip_locked, backend vipItemLocked)
 */
// The decoration store and My Profile → Appearance (2026-11-28), the PC twin of the website's (app.js decorationStore,
// decorationDrawer, appearanceDecorations). Items are compact cards in a grid; the mouse on one shows a bigger preview
// in a tooltip; clicking one opens the preview drawer at the right edge of the screen: the player's own profile, card
// and picture wearing it, with Buy and Equip. A pack's drawer wears all of its decorations at once.
// Appearance lists the decorations the player owns, by kind, worn or taken off with a click; it came after the page
// itself, so it has its own New bubble (APPEARANCE_DECORATIONS), also counted on the page's navigation entry.
#define APPEARANCE_DECORATIONS_KEY "APPEARANCE_DECORATIONS"
#define DECO_CARD_W 128.f
#define DECO_CARD_H 112.f
static struct{int kind,id;}deco_drawer; // kind 1 an item, 2 a pack; id 0: closed

static bool deco_owned(const social_decoration* x){return x&&x->count>0;}
static bool deco_equipped(const social_snapshot* d,const social_decoration* x){return x&&x->category>=1&&x->category<=4&&d->equipped_decorations[x->category-1]==x->id;}
// A bigger preview in a tooltip, for the card the mouse is on.
static void deco_hover(const social_snapshot* d,const social_decoration* const* items,int count,const char* name){
  (void)d;igBeginTooltip();ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();
  float w=count>1?150:240,h=count>1?90:140;int columns=count>1?2:1;
  for(int i=0;i<count;i++){ImVec2 lo={at.x+(i%columns)*(w+6),at.y+(i/columns)*(h+6)},hi={lo.x+w,lo.y+h};
    ImDrawList_AddRectFilled(draw,lo,hi,0xff281c18,8,0);decoration_sample(draw,lo,hi,items[i]->id,items[i]->category,items[i]->variant,items[i]->palette);}
  int rows=(count+columns-1)/columns;igDummy((ImVec2){columns*w+(columns-1)*6,rows*h+(rows-1)*6});igTextUnformatted(name,NULL);igEndTooltip();
}
// Tiers (backend decoration_pricing.go): the chest rarity names and colours.
static const char* deco_tier_name(int tier){static const char* const n[4]={"Common","Rare","Epic","Legendary"};return tier>=1&&tier<=4?LocalizeLegacyText(n[tier-1]):"";}
static ImU32 deco_tier_color(int tier){static const ImU32 c[4]={0xffccc2b8,0xffffa34f,0xffff6bb8,0xff2eb0ff};return tier>=1&&tier<=4?c[tier-1]:0;}
// A small tier label on a preview's top-left corner.
static void deco_tier_tag(ImDrawList* draw,ImVec2 at,int tier){
  if(tier<1||tier>4)return;const char* name=deco_tier_name(tier);float size=igGetFontSize()*.8f;ImVec2 ts;igCalcTextSize(&ts,name,NULL,false,-1);ts.x*=.8f;ts.y*=.8f;
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+ts.x+8,at.y+ts.y+4},0xc0101010,4,0);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),size,(ImVec2){at.x+4,at.y+2},deco_tier_color(tier),name,NULL,0,NULL);
}
static void store_deco_open(int category); // store_ui.inc
// One card: the preview, the name and the price (or Owned / Equipped). True when clicked.
static bool deco_card(const social_snapshot* d,const social_decoration* const* items,int count,const char* name,const char* foot,ImU32 foot_color,bool selected,int id){
  igPushID_Int(id);ImVec2 at;igGetCursorScreenPos(&at);bool clicked=igInvisibleButton("##deco_card",(ImVec2){DECO_CARD_W,DECO_CARD_H},0);bool hovered=igIsItemHovered(0);igPopID();
  ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+DECO_CARD_W,at.y+DECO_CARD_H};
  ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32(igGetStyle()->Colors[hovered?ImGuiCol_ButtonHovered:ImGuiCol_ChildBg]),8,0);
  ImDrawList_AddRect(draw,at,end,selected?0xffffa04c:hovered?0x80ffffff:0x30ffffff,8,0,selected?2:1);
  ImVec2 lo={at.x+5,at.y+5},hi={end.x-5,at.y+66};ImDrawList_AddRectFilled(draw,lo,hi,0xff281c18,6,0);
  if(count==1){decoration_sample(draw,lo,hi,items[0]->id,items[0]->category,items[0]->variant,items[0]->palette);deco_tier_tag(draw,(ImVec2){lo.x+3,lo.y+3},items[0]->tier);}
  else for(int i=0;i<count&&i<4;i++){float w=(hi.x-lo.x-2)/2,h=(hi.y-lo.y-2)/2;ImVec2 a={lo.x+(i%2)*(w+2),lo.y+(i/2)*(h+2)};decoration_sample(draw,a,(ImVec2){a.x+w,a.y+h},items[i]->id,items[i]->category,items[i]->variant,items[i]->palette);}
  ImDrawList_PushClipRect(draw,(ImVec2){at.x+6,at.y},(ImVec2){end.x-6,end.y},true);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+7,at.y+71},igGetColorU32_Col(ImGuiCol_Text,1),name,NULL);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+7,at.y+71+igGetFontSize()+2},foot_color,foot,NULL);
  ImDrawList_PopClipRect(draw);
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);deco_hover(d,items,count,name);}
  return clicked;
}
static int deco_columns(void){ImVec2 room;igGetContentRegionAvail(&room);int n=(int)((room.x+8)/(DECO_CARD_W+8));return n<1?1:n;}
static void deco_foot(const social_snapshot* d,const social_decoration* x,char* out,size_t size,ImU32* color){
  if(deco_equipped(d,x)){snprintf(out,size,"%s",LocalizeLegacyText("Equipped"));*color=0xffffd0b4;}
  else if(deco_owned(x)&&x->vip_locked){snprintf(out,size,"%s",LocalizeText("TEXT_DECORATION_VIP_LOCKED"));*color=0xff7a7aff;}
  else if(deco_owned(x)){snprintf(out,size,"%s",LocalizeLegacyText("Owned"));*color=0xffc2f09f;}
  else{static const char* const needs[]={"","Verified","VIP","Permanent VIP"};char dn[24];snprintf(out,size,"%s %s%s%s",ui_dotted(x->price,dn,sizeof(dn)),LocalizeLegacyText(x->currency==SOCIAL_ITEM_CLAN_POINTS?"CP":"Scales"),x->requirement>0&&x->requirement<=3?" · ":"",x->requirement>0&&x->requirement<=3?LocalizeLegacyText(needs[x->requirement]):"");*color=0xff7ad2ff;}
}
// Generic groups (user, 2026-11-30): the decorations of a kind that are in no pack, shown on the Packs page as one
// group per kind. Not sold as a pack: a group's card opens its kind's page showing only those (deco_generic).
static int deco_generic;
static bool deco_in_pack(const social_snapshot* d,int id){for(size_t i=0;i<d->decoration_pack_count;i++)for(int k=0;k<4;k++)if(d->decoration_packs[i].items[k]==id)return true;return false;}
static bool deco_for_sale(const social_decoration* x){return x->available&&x->target!=SOCIAL_DECORATION_FOR_CLANS;}
static int deco_generic_items(const social_snapshot* d,int category,const social_decoration** out,int max){
  int n=0;for(size_t i=0;i<d->decoration_count;i++){const social_decoration* x=&d->decorations[i];if(x->category==category&&deco_for_sale(x)&&!deco_in_pack(d,x->id)){if(n<max&&out)out[n]=x;n++;}}return n;
}
static const char* deco_generic_name(int category){static const char* const n[4]={"Generic Avatars","Generic Cards","Generic Name Fonts","Generic Profiles"};return LocalizeLegacyText(n[(category-1)&3]);}
static void deco_generic_cards(const social_snapshot* d,int columns){
  int shown=0;for(int k=1;k<=4;k++)shown+=deco_generic_items(d,k,NULL,0)>0;if(!shown)return;
  igSpacing();igSeparatorText(LocalizeLegacyText("Generic"));
  igTextDisabled("%s",LocalizeLegacyText("Decorations that are in no pack, by kind. Bought one by one."));
  int n=0;for(int k=1;k<=4;k++){const social_decoration* items[4];int total=deco_generic_items(d,k,items,4);if(!total)continue;
    if(n%columns)igSameLine(0,8);n++;char foot[48];snprintf(foot,sizeof(foot),total==1?LocalizeLegacyText("%d item"):LocalizeLegacyText("%d items"),total);
    if(deco_card(d,items,total<4?total:4,deco_generic_name(k),foot,0xffb0b0b0,false,-k)){deco_generic=k;store_deco_open(k);}}
}
// The store's grid for one kind (category 1-4) or the packs (5).
static void deco_store_grid(const social_snapshot* d,int category){
  int columns=deco_columns(),n=0;
  if(category!=deco_generic)deco_generic=0;
  // Showing a generic group: say so, with the way back to the whole kind.
  if(deco_generic){igAlignTextToFramePadding();igTextColored((ImVec4){.8f,.8f,.85f,1},"%s",deco_generic_name(deco_generic));igSameLine(0,10);if(igSmallButton(LocalizeLegacyText("Show all")))deco_generic=0;igSpacing();}
  if(category==5){
    for(size_t i=0;i<d->decoration_pack_count;i++){const social_decoration_pack* x=&d->decoration_packs[i];const social_decoration* items[4];int count=0;
      for(int k=0;k<4;k++){const social_decoration* item=x->items[k]?decoration_find(d,x->items[k]):NULL;if(item)items[count++]=item;}
      if(!count)continue;if(n%columns)igSameLine(0,8);n++;
      char foot[48];char dn[24];snprintf(foot,sizeof(foot),"%s %s  ·  %d",ui_dotted(x->price,dn,sizeof(dn)),LocalizeLegacyText(x->currency==SOCIAL_ITEM_CLAN_POINTS?"CP":"Scales"),count);
      if(deco_card(d,items,count,x->name,foot,0xff7ad2ff,deco_drawer.kind==2&&deco_drawer.id==x->id,x->id)){bool same=deco_drawer.kind==2&&deco_drawer.id==x->id;deco_drawer.kind=same?0:2;deco_drawer.id=same?0:x->id;}}
    deco_generic_cards(d,columns);
  }else for(size_t i=0;i<d->decoration_count;i++){const social_decoration* x=&d->decorations[i];if(x->category!=category||!deco_for_sale(x)||(deco_generic&&deco_in_pack(d,x->id)))continue;
    if(n%columns)igSameLine(0,8);n++;char foot[48];ImU32 color;deco_foot(d,x,foot,sizeof(foot),&color);
    if(deco_card(d,&x,1,x->name,foot,color,deco_drawer.kind==1&&deco_drawer.id==x->id,x->id)){bool same=deco_drawer.kind==1&&deco_drawer.id==x->id;deco_drawer.kind=same?0:1;deco_drawer.id=same?0:x->id;}}
  if(!n)igTextDisabled("%s",LocalizeLegacyText("No decorations available"));
}

// ---- The drawer: the player's own profile, card and picture wearing the choice.
static void deco_wear(social_profile* p,const social_decoration* x){int k=x->category-1;if(k<0||k>3)return;p->decorations[k]=x->variant;p->decoration_colors[k][0]=x->palette[0];p->decoration_colors[k][1]=x->palette[1];p->decoration_ids[k]=x->id;}
static void deco_name(ImDrawList* draw,const social_profile* p,ImVec2 at,float size){
  ImFont* font=decoration_name_font(p->decorations[2]);if(!font)font=igGetFont();
  dfx_name_glow(draw,font,size,at,p->name,p->decoration_ids[2]);
  ImDrawList_AddText_FontPtr(draw,font,size,at,dfx_name_color(p->decoration_ids[2],igGetColorU32_Col(ImGuiCol_Text,1)),p->name,NULL,0,NULL);
}
// The chosen item or pack and its decorations; 0 when nothing (or something gone) is chosen.
static int deco_drawer_items(const social_snapshot* d,const social_decoration_pack** pack,const social_decoration** offer,const social_decoration* items[4]){
  int count=0;*pack=NULL;*offer=NULL;if(!deco_drawer.id)return 0;
  if(deco_drawer.kind==2){for(size_t i=0;i<d->decoration_pack_count;i++)if(d->decoration_packs[i].id==deco_drawer.id)*pack=&d->decoration_packs[i];
    if(*pack)for(int k=0;k<4;k++){const social_decoration* item=(*pack)->items[k]?decoration_find(d,(*pack)->items[k]):NULL;if(item)items[count++]=item;}}
  else if((*offer=decoration_find(d,deco_drawer.id)))items[count++]=*offer;
  return count;
}
static bool deco_drawer_open(const social_snapshot* d){
  const social_decoration_pack* pack;const social_decoration* offer;const social_decoration* items[4];
  if(!deco_drawer_items(d,&pack,&offer,items))deco_drawer.id=0;
  return deco_drawer.id!=0;
}
// Drawn as the store's right column (store_ui.inc), framed like the inventory's details: fixed beside the grid.
static void deco_drawer_draw(const social_snapshot* d){
  const social_decoration_pack* pack;const social_decoration* offer;const social_decoration* items[4];
  int count=deco_drawer_items(d,&pack,&offer,items);
  if(!count){deco_drawer.id=0;return;}
  static social_profile p;const social_profile* me=social_get_profile(d,d->self_id);
  if(me)p=*me;else{memset(&p,0,sizeof(p));snprintf(p.name,sizeof(p.name),"Vlither");}
  for(int i=0;i<count;i++)deco_wear(&p,items[i]);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
  if(ui_social_begin_child("deco_details",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0)){
    // The name, and the close button in the corner (as inventory_details).
    {const char* title=pack?pack->name:offer->name;float close=igGetFrameHeight();ImVec2 room;igGetContentRegionAvail(&room);
     ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.2f);
     igPushTextWrapPos(igGetCursorPosX()+room.x-close-6);igTextColored((ImVec4){.9f,.94f,1,1},"%s",title);igPopTextWrapPos();if(bold)igPopFont();
     ImVec2 after;igGetCursorPos(&after);igSetCursorPos((ImVec2){igGetCursorPosX()+room.x-close,igGetStyle()->WindowPadding.y});
     if(icon_button("##deco_details_close",0xea0f,close))deco_drawer.id=0;if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLOSE_7D9EB7AC"));igSetCursorPos(after);}
    igTextDisabled("%s",pack?LocalizeLegacyText("Pack"):decoration_category(offer->category));
    ImDrawList* draw=igGetWindowDrawList();ImVec2 room;
    // The profile.
    igGetContentRegionAvail(&room);ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+room.x,at.y+160};igDummy((ImVec2){room.x,160});
    ImDrawList_AddRectFilled(draw,at,end,0xff281a12,10,0);
    decoration_panel(draw,at,end,dfx_template(p.decoration_ids[3],p.decorations[3]),p.decoration_colors[3],true);dfx_panel(draw,at,end,p.decoration_ids[3],4,true);
    ImVec2 middle={(at.x+end.x)*.5f,at.y+58};draw_avatar(d,&p,middle,30);
    {ImFont* font=decoration_name_font(p.decorations[2]);if(!font)font=igGetFont();ImVec2 size;ImFont_CalcTextSizeA(&size,font,22,FLT_MAX,0,p.name,NULL,NULL);deco_name(draw,&p,(ImVec2){middle.x-size.x*.5f,at.y+96},22);}
    {char handle[48];snprintf(handle,sizeof(handle),"@%s",p.handle);ImVec2 size;igCalcTextSize(&size,handle,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){middle.x-size.x*.5f,at.y+126},igGetColorU32_Col(ImGuiCol_TextDisabled,1),handle,NULL);}
    dfx_panel(draw,at,end,p.decoration_ids[3],4,false);
    // The card, as lists show it.
    igSeparatorText(LocalizeLegacyText("Card"));igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);end=(ImVec2){at.x+room.x,at.y+56};igDummy((ImVec2){room.x,56});
    ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_ChildBg]),4,0);
    decoration_panel(draw,at,end,dfx_template(p.decoration_ids[1],p.decorations[1]),p.decoration_colors[1],false);dfx_panel(draw,at,end,p.decoration_ids[1],2,true);
    draw_avatar(d,&p,(ImVec2){at.x+26,at.y+28},20);deco_name(draw,&p,(ImVec2){at.x+54,at.y+8},igGetFontSize());
    ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+54,at.y+10+igGetFontSize()},igGetColorU32_Col(ImGuiCol_TextDisabled,1),LocalizeLegacyText("As others see you in lists"),NULL);
    dfx_panel(draw,at,end,p.decoration_ids[1],2,false);
    // The picture.
    igSeparatorText(LocalizeLegacyText("Picture"));igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);igDummy((ImVec2){room.x,120});
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+120},0xff281a12,10,0);draw_avatar(d,&p,(ImVec2){at.x+room.x*.5f,at.y+60},40);
    if(pack){igSeparatorText(LocalizeLegacyText("In this pack"));for(int i=0;i<count;i++)igBulletText("%s: %s%s%s",decoration_category(items[i]->category),items[i]->name,deco_owned(items[i])?"  · ":"",deco_owned(items[i])?LocalizeLegacyText("Owned"):"");
      if(pack->description[0]){igPushTextWrapPos(0);igTextDisabled("%s",pack->description);igPopTextWrapPos();}}
    else{const dfx_item* full=dfx_item_by_id(offer->id);if(full&&full->description[0]){igSpacing();igPushTextWrapPos(0);igTextDisabled("%s",full->description);igPopTextWrapPos();}}
    // Price, Buy and Equip.
    igSeparator();
    int price=pack?pack->price:offer->price,currency=pack?pack->currency:offer->currency,requirement=pack?pack->requirement:offer->requirement;bool eligible=pack?pack->can_buy:offer->can_buy;
    if(requirement>=1&&requirement<=3){static const char* const requirements[]={"Verified","VIP","Permanent VIP"};centered_heading(LocalizeLegacyText(requirements[requirement-1]),igGetStyle()->Colors[ImGuiCol_TextDisabled]);}
    const bool affordable=(currency==SOCIAL_ITEM_CLAN_POINTS?d->wallet.clan_points:d->self_points)>=price;
    bool owned=false;for(int i=0;i<count;i++)owned|=deco_owned(items[i]);
    // VIP 2 and up wear any name font without buying it (backend vip_levels.go wearsFontFree).
    bool free_font=!pack&&offer->category==3&&ui_social_vip_level()>=2;
    // The price sits on Buy, as on chests. Clan points have no glyph.
    char buy[96];const char* what=owned&&!pack?LocalizeText("TEXT_DECORATION_BUY_AGAIN"):LocalizeLegacyText(pack?"Buy pack":"Buy");
    if(currency==SOCIAL_ITEM_CLAN_POINTS)snprintf(buy,sizeof(buy),"%s - %d %s###deco_buy",what,price,LocalizeLegacyText("CP"));
    else{char glyph[5];emoji_utf8(0xe93b,glyph);snprintf(buy,sizeof(buy),"%s - %s %d###deco_buy",what,glyph,price);}
    bool on=!pack&&deco_equipped(d,offer);
    const char* equip=LocalizeLegacyText(pack?"Equip pack":on?"Remove":"Equip");
    bool show_equip=owned||free_font;
    center_row(action_width(buy)+(show_equip?igGetStyle()->ItemSpacing.x+action_width(equip):0));
    igBeginDisabled(!eligible||!affordable||!d->available);
    if(colored_action(buy,true)&&run((social_command){.action=SOCIAL_BUY_DECORATION,.item_id=deco_drawer.id,.team_id=currency,.value=price}))reward_fx_sent(SOCIAL_BUY_DECORATION,items[0]->id,false);
    igEndDisabled();
    if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)&&(!eligible||!affordable))igSetTooltip("%s",LocalizeLegacyText(!eligible?"This decoration is unavailable to you":"Not enough points for this reward"));
    if(show_equip){igSameLine(0,-1);igBeginDisabled(!d->available);
      if(pack){if(igButton(equip,(ImVec2){0,0}))run((social_command){.action=SOCIAL_EQUIP_DECORATION,.item_id=pack->id});}
      else{igBeginDisabled(offer->vip_locked&&!on);if(igButton(equip,(ImVec2){0,0}))run((social_command){.action=SOCIAL_EQUIP_DECORATION,.item_id=on?0:offer->id,.value=offer->category});igEndDisabled();
        if(offer->vip_locked&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_DECORATION_VIP_LOCKED_TIP"));}
      igEndDisabled();}
    // "Free with VIP 2" under the buttons, with that level's diamond.
    if(free_font&&!owned){
      const char* tip=LocalizeText("TEXT_VIP_FONT_FREE");float side=igGetTextLineHeight(),gap=4;ImVec2 size;igCalcTextSize(&size,tip,NULL,false,-1);
      igSpacing();center_row(side+gap+size.x);ImVec2 at;igGetCursorScreenPos(&at);
      ui_social_vip_gem(igGetWindowDrawList(),at.x,at.y,side,2);igDummy((ImVec2){side+gap,side});igSameLine(0,0);
      ImVec4 blue;igColorConvertU32ToFloat4(&blue,ui_social_vip_level_color(2));igTextColored(blue,"%s",tip);
    }
  }
  igEndChild();igPopStyleColor(1);
}

// ---- My Profile → Appearance: the owned decorations, by kind, as a local draft (user, 2026-11-28): clicking a card
// changes only the preview of the player's own profile; Apply in the footer (pinned under the page, whatever the zoom)
// wears the draft, Cancel throws it away. Leaving the page any way with changes not applied (another page, back to the
// profile, closing the window) asks once: Apply, Discard, or go back to editing (appearance_leave_check).
static int appearance_draft[4];static bool appearance_editing;static int appearance_drawn_frame=-100;static bool appearance_asking;
static void appearance_sync(const social_snapshot* d){if(!appearance_editing)memcpy(appearance_draft,d->equipped_decorations,sizeof(appearance_draft));}
static bool appearance_changed(const social_snapshot* d){for(int k=0;k<4;k++)if(appearance_draft[k]!=d->equipped_decorations[k])return true;return false;}
static void appearance_apply(const social_snapshot* d){
  for(int k=0;k<4;k++)if(appearance_draft[k]!=d->equipped_decorations[k])run((social_command){.action=SOCIAL_EQUIP_DECORATION,.item_id=(social_id)appearance_draft[k],.value=k+1});
  appearance_editing=false;
}
static void appearance_cancel(void){appearance_editing=false;}
static int appearance_decorations_new(void){return ui_settings_seen(APPEARANCE_DECORATIONS_KEY)?0:1;}
// The player's own card and picture wearing the draft.
static void appearance_preview(const social_snapshot* d){
  static social_profile p;const social_profile* me=social_get_profile(d,d->self_id);if(!me)return;p=*me;
  for(int k=0;k<4;k++){const social_decoration* x=appearance_draft[k]?decoration_find(d,appearance_draft[k]):NULL;
    if(x)deco_wear(&p,x);else{p.decorations[k]=0;p.decoration_ids[k]=0;p.decoration_colors[k][0]=p.decoration_colors[k][1]=0;}}
  ImDrawList* draw=igGetWindowDrawList();ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
  float h=96,w=fminf(room.x,520);ImVec2 lo={at.x+(room.x-w)*.5f,at.y},hi={lo.x+w,lo.y+h};igDummy((ImVec2){room.x,h});
  ImDrawList_AddRectFilled(draw,lo,hi,0xff281a12,10,0);
  decoration_panel(draw,lo,hi,dfx_template(p.decoration_ids[3],p.decorations[3]),p.decoration_colors[3],true);dfx_panel(draw,lo,hi,p.decoration_ids[3],4,true);
  draw_avatar(d,&p,(ImVec2){lo.x+52,lo.y+h*.5f},30);
  ImVec2 card={lo.x+100,lo.y+20},card_end={hi.x-14,lo.y+h-20};
  ImDrawList_AddRectFilled(draw,card,card_end,igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_ChildBg]),4,0);
  decoration_panel(draw,card,card_end,dfx_template(p.decoration_ids[1],p.decorations[1]),p.decoration_colors[1],false);dfx_panel(draw,card,card_end,p.decoration_ids[1],2,true);
  deco_name(draw,&p,(ImVec2){card.x+12,card.y+(card_end.y-card.y-igGetFontSize())*.5f},igGetFontSize());
  dfx_panel(draw,card,card_end,p.decoration_ids[1],2,false);dfx_panel(draw,lo,hi,p.decoration_ids[3],4,false);
}
static void appearance_decorations(const social_snapshot* d){
  appearance_drawn_frame=igGetFrameCount();appearance_sync(d);
  igSeparatorText(LocalizeLegacyText("Profile decorations"));
  if(!ui_settings_seen(APPEARANCE_DECORATIONS_KEY)){item_new_bubble(APPEARANCE_DECORATIONS_KEY);ui_settings_mark_seen(APPEARANCE_DECORATIONS_KEY);}
  int owned=0;for(size_t i=0;i<d->decoration_count;i++)owned+=deco_owned(&d->decorations[i]);
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeLegacyText(owned?"Your unlocked decorations. Click one to try it on: nothing changes for others until you press Apply.":"You have no decorations yet. Get some in the store under Rewards."));igPopTextWrapPos();
  if(owned)appearance_preview(d);
  for(int category=1;category<=4&&owned;category++){
    int n=0,columns=deco_columns();
    for(size_t i=0;i<d->decoration_count;i++){const social_decoration* x=&d->decorations[i];if(x->category!=category||!deco_owned(x))continue;
      if(!n)igTextDisabled("%s",decoration_category(category));
      if(n%columns)igSameLine(0,8);n++;bool on=appearance_draft[category-1]==x->id,worn=deco_equipped(d,x);
      if(x->vip_locked&&!on&&!worn){deco_card(d,&x,1,x->name,LocalizeText("TEXT_DECORATION_VIP_LOCKED"),0xff7a7aff,false,x->id);
        if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DECORATION_VIP_LOCKED_TIP"));continue;}
      const char* foot=on?(worn?"Equipped":"Will be worn"):(worn?"Will be taken off":"Wear");
      if(deco_card(d,&x,1,x->name,LocalizeLegacyText(foot),on?0xffffd0b4:worn?0xff7a7aff:0xffb0b0b0,on,x->id)){appearance_draft[category-1]=on?0:x->id;appearance_editing=true;}}}
  const char* label=LocalizeLegacyText("Open the decoration store");ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(label))*.5f));
  if(igButton(label,(ImVec2){0,0}))rewards_open(REWARDS_TAB_STORE);
}
// The footer under the Appearance page: Apply and Cancel, centred, enabled while the draft differs.
static float appearance_footer_height(void){return igGetFrameHeight()+igGetStyle()->ItemSpacing.y*3+2;}
static void appearance_footer(const social_snapshot* d){
  bool changed=appearance_editing&&appearance_changed(d);
  igSeparator();
  const char* apply=LocalizeLegacyText("Apply"),*cancel=LocalizeLegacyText("Cancel");float width=action_width(apply)+action_width(cancel)+8;
  ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
  igBeginDisabled(!changed||!d->available);if(colored_action(apply,true))appearance_apply(d);igEndDisabled();igSameLine(0,8);
  igBeginDisabled(!changed);if(igButton(cancel,(ImVec2){0,0}))appearance_cancel();igEndDisabled();
  if(changed){igSameLine(0,12);igTextColored((ImVec4){1,.8f,.35f,1},"%s",LocalizeLegacyText("Unsaved changes"));}
}
// Every frame, after My Profile: the page was left with changes not applied.
static void appearance_leave_check(void){
  const social_snapshot* d=social_service_get(&service);if(!d)return;
  if(appearance_editing&&!appearance_changed(d))appearance_editing=false;
  if(appearance_editing&&!appearance_asking&&appearance_drawn_frame<igGetFrameCount()-1){appearance_asking=true;igOpenPopup_Str("##appearance_leave",0);}
  if(!appearance_asking)return;
  ImGuiIO* io=igGetIO_Nil();igSetNextWindowPos((ImVec2){io->DisplaySize.x*.5f,io->DisplaySize.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
  if(igBeginPopupModal("##appearance_leave",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)){
    igTextUnformatted(LocalizeLegacyText("Apply your appearance changes?"),NULL);
    igTextDisabled("%s",LocalizeLegacyText("Your profile decorations were changed but not applied."));igSpacing();
    if(colored_action(LocalizeLegacyText("Apply"),true)){appearance_apply(d);appearance_asking=false;igCloseCurrentPopup();}igSameLine(0,8);
    if(colored_action(LocalizeLegacyText("Discard"),false)){appearance_cancel();appearance_asking=false;igCloseCurrentPopup();}igSameLine(0,8);
    if(igButton(LocalizeLegacyText("Back to editing"),(ImVec2){0,0})){raise_window(&my_profile_open);my_profile_settings=true;profile_settings_page=4;appearance_asking=false;igCloseCurrentPopup();}
    igEndPopup();}
  else appearance_asking=false;
  igPopStyleVar(1);
}
