/*
 * File:   app/src/ui/recycle_ui.inc
 * Author: Vinc1047
 * Added:  2026-11-30
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - Inventory recycling (backend recycle.go, action 250): Recycle at the top right turns every recyclable tile into a
 *    checkbox; the chosen ones go back for a tenth of their store price in Scales, however they were got.
 *  - Included by store_ui.inc after chests_ui.inc. gifts_ui.inc's inventory_tile calls recycle_tile (declared there),
 *    and the inventory calls recycle_flush after its tiles: the checkboxes go on top of the pictures.
 *  - Came after the Inventory itself: keyed New bubble INVENTORY_RECYCLE on the button, also led to by the tab.
 *  - A checked tile means the whole stack; the confirm window lets each stack be cut down first.
 */

#define RECYCLE_KEY "INVENTORY_RECYCLE"
#define RECYCLE_PICKS 256
typedef struct {int id,count;} recycle_pick;
static recycle_pick recycle_picks[RECYCLE_PICKS];static int recycle_pick_count;
static bool recycle_confirm_request;

// What a tile's item is worth in the store and how many are held; false for what cannot be recycled.
static bool recycle_item(const social_snapshot* d,int id,int* price,int* held){
  if(id>=SOCIAL_ITEM_VIP7&&id<=SOCIAL_ITEM_VIP_PERMANENT){*price=d->wallet.vip_cost[id-1];*held=d->wallet.vip[id-1];return true;}
  if(id==SOCIAL_ITEM_TAG_SLOT){*price=d->wallet.tag_slot_cost>0?d->wallet.tag_slot_cost:750;*held=d->wallet.tag_slot_items;return true;}
  // Choice crates are not recycled (backend recycle.go knows the shop's six kinds only).
  if(chest_pick(id)&&chest_pick_kind(id)==SOCIAL_CHEST_CHOICE)return false;
  if(chest_pick(id)){int k=chest_pick_kind(id),t=chest_pick_tier(id);*held=d->wallet.chests[k-1][t-1];
    // Not on sale any more: the backend pays as for a Bronze Scale chest.
    *price=d->wallet.chest_cost[k-1][t-1]>0?d->wallet.chest_cost[k-1][t-1]:k>SOCIAL_CHEST_COIN?d->wallet.chest_cost[SOCIAL_CHEST_COIN-1][0]:0;return true;}
  if(decoration_item(id)){const social_decoration* x=decoration_find(d,id);if(!x||x->currency!=SOCIAL_ITEM_QUEST_POINTS)return false;*price=x->price;*held=x->count;return true;}
  return false;
}
static void recycle_name(const social_snapshot* d,int id,char* out,size_t size){
  if(chest_pick(id)){chest_title(chest_pick_kind(id),chest_pick_tier(id),out,size);return;}
  if(decoration_item(id)){const social_decoration* x=decoration_find(d,id);snprintf(out,size,"%s",x?x->name:"?");return;}
  snprintf(out,size,"%s",gift_item_name(id));
}
static int recycle_find(int id){for(int i=0;i<recycle_pick_count;i++)if(recycle_picks[i].id==id)return i;return -1;}
static void recycle_toggle(const social_snapshot* d,int id){
  int i=recycle_find(id),price,held;
  if(i>=0){recycle_picks[i]=recycle_picks[--recycle_pick_count];return;}
  if(recycle_pick_count<RECYCLE_PICKS&&recycle_item(d,id,&price,&held)&&held>0)recycle_picks[recycle_pick_count++]=(recycle_pick){id,held};
}
// Halves of a point back for the picks, to the nearest half, as the backend works it out.
static int recycle_refund_halves(const social_snapshot* d){
  long total=0;for(int i=0;i<recycle_pick_count;i++){int price,held;if(recycle_item(d,recycle_picks[i].id,&price,&held))total+=(long)price*recycle_picks[i].count;}
  return (int)lround(total*.2);
}
// Picks no longer held (used, gifted, recycled) drop out; counts never above what is held.
static void recycle_sync(const social_snapshot* d){
  for(int i=0;i<recycle_pick_count;){int price,held;if(!recycle_item(d,recycle_picks[i].id,&price,&held)||held<1){recycle_picks[i]=recycle_picks[--recycle_pick_count];continue;}
    if(recycle_picks[i].count>held)recycle_picks[i].count=held;i++;}
}

// Called by inventory_tile while recycling: a click toggles the tile. Its checkbox is drawn by recycle_flush once
// every tile is drawn, since the callers paint the item's picture over the tile afterwards.
#define RECYCLE_BOXES 512
static struct {int id;ImVec2 at,end;} recycle_boxes[RECYCLE_BOXES];static int recycle_box_count;
static bool recycle_tile(int id,ImVec2 at,ImVec2 end,bool clicked){
  const social_snapshot* d=social_service_get(&service);int price,held;
  if(recycle_item(d,id,&price,&held)){if(clicked)recycle_toggle(d,id);}else id=0;
  if(recycle_box_count<RECYCLE_BOXES){recycle_boxes[recycle_box_count].id=id;recycle_boxes[recycle_box_count].at=at;recycle_boxes[recycle_box_count].end=end;recycle_box_count++;}
  return false;
}
// The checkboxes (top left), the picked frames, and a shade over what cannot be recycled.
static void recycle_flush(void){
  ImDrawList* draw=igGetWindowDrawList();float s=igGetFontSize()+4;
  for(int i=0;i<recycle_box_count;i++){ImVec2 at=recycle_boxes[i].at,end=recycle_boxes[i].end;
    if(!recycle_boxes[i].id){ImDrawList_AddRectFilled(draw,at,end,0xa0101010,8,0);continue;}
    bool on=recycle_find(recycle_boxes[i].id)>=0;ImVec2 lo={at.x+6,at.y+6},hi={at.x+6+s,at.y+6+s};
    if(on)ImDrawList_AddRect(draw,at,end,0xff4f62e8,8,0,2);
    ImDrawList_AddRectFilled(draw,lo,hi,on?0xff4f62e8:0xd0202020,4,0);ImDrawList_AddRect(draw,lo,hi,on?0xff8090ff:0xc0ffffff,4,0,1.5f);
    if(on){ImVec2 tick[3]={{lo.x+s*.22f,lo.y+s*.52f},{lo.x+s*.42f,lo.y+s*.72f},{lo.x+s*.78f,lo.y+s*.3f}};ImDrawList_AddPolyline(draw,tick,3,0xffffffff,0,2);}}
  recycle_box_count=0;
}

// The command's text for the picks: "kind:id:count" joined by commas. Returns how many lines.
static int recycle_text(char* text,size_t size){
  size_t used=0;text[0]=0;int lines=0;
  for(int i=0;i<recycle_pick_count&&lines<64;i++){int id=recycle_picks[i].id,n=recycle_picks[i].count;if(n<1)continue;char kind='d';int key=id;
    if(id>=SOCIAL_ITEM_VIP7&&id<=SOCIAL_ITEM_VIP_PERMANENT)kind='v';else if(id==SOCIAL_ITEM_TAG_SLOT){kind='s';key=0;}else if(chest_pick(id)){kind='c';key=chest_pick_kind(id)*10+chest_pick_tier(id);}
    int w=snprintf(text+used,size-used,"%s%c:%d:%d",lines?",":"",kind,key,n);if(w<0||(size_t)w>=size-used)break;used+=(size_t)w;lines++;}
  return lines;
}
static void recycle_send(void){
  char text[RECYCLE_PICKS*24];
  if(recycle_text(text,sizeof(text))&&run((social_command){.action=SOCIAL_RECYCLE,.text=text}))recycle_pick_count=0;
}

// The confirm window: each pick with how many go (all by default) and what comes back.
// An item's picture in the confirm window, as on its inventory tile.
static void recycle_item_art(const social_snapshot* d,ImDrawList* draw,ImVec2 lo,float side,int id){
  ImVec2 hi={lo.x+side,lo.y+side};
  if(chest_pick(id)){chest_draw(draw,(ImVec2){lo.x+side*.5f,lo.y+side*.5f},side*.85f,chest_pick_kind(id),chest_pick_tier(id),0,0,1,(float)igGetTime());return;}
  if(decoration_item(id)){const social_decoration* x=decoration_find(d,id);ImDrawList_AddRectFilled(draw,lo,hi,0xff281c18,6,0);
    if(x){float h=side*.62f;decoration_sample(draw,(ImVec2){lo.x,lo.y+(side-h)*.5f},(ImVec2){hi.x,lo.y+(side+h)*.5f},x->id,x->category,x->variant,x->palette);}return;}
  gift_item_picture_on(draw,lo,side,id,NULL,true);
}
// The confirm window (T4, 2026-12-05): one card per item in its tier colour, with its picture, how many and what it
// gives back, the total big under them, then a red Recycle and a grey Cancel.
static void recycle_confirm_popup(const social_snapshot* d){
  if(recycle_confirm_request){igOpenPopup_Str("##recycle_confirm",0);recycle_confirm_request=false;}
  float wide=igGetFontSize()*32;igSetNextWindowSize((ImVec2){wide,0},ImGuiCond_Always);
  if(!igBeginPopupModal("##recycle_confirm",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  recycle_sync(d);char glyph[5];emoji_utf8(0xe93b,glyph);
  centered_heading(LocalizeLegacyText("Recycle these items?"),(ImVec4){1,.88f,.5f,1});
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeLegacyText("They are gone for good. You get a tenth of their store price back in Scales."));igPopTextWrapPos();
  igSpacing();
  bool worn=false;float side=igGetFrameHeight()*1.7f,card=side+12,gap=6;
  float list=fminf(igGetFontSize()*20,(card+gap)*recycle_pick_count);
  ui_social_begin_child("##recycle_cards",(ImVec2){0,list},0,0);
  for(int i=0;i<recycle_pick_count;i++){int id=recycle_picks[i].id,price,held;if(!recycle_item(d,id,&price,&held))continue;char name[192];recycle_name(d,id,name,sizeof(name));
    igPushID_Int(id);ImDrawList* draw=igGetWindowDrawList();ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
    ImU32 tier=inventory_tier_color(d,id),rgb=tier?tier&0x00ffffffu:0x00ffffffu;
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+card},igGetColorU32_Col(ImGuiCol_ChildBg,1),8,0);
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+room.x,at.y+card},rgb|(tier?0x2a000000u:0x0c000000u),8,0);
    ImDrawList_AddRect(draw,at,(ImVec2){at.x+room.x,at.y+card},rgb|(tier?0x90000000u:0x30000000u),8,0,1.5f);
    recycle_item_art(d,draw,(ImVec2){at.x+6,at.y+6},side,id);
    // The name (in its tier's colour), then how many: a slider when there are several.
    igSetCursorScreenPos((ImVec2){at.x+side+16,at.y+6});igBeginGroup();
    ImVec4 color={.9f,.94f,1,1};if(tier)igColorConvertU32ToFloat4(&color,tier);
    igTextColored(color,"%s",name);
    if(decoration_item(id)){const social_decoration* x=decoration_find(d,id);if(x&&x->category>=1&&x->category<=4&&d->equipped_decorations[x->category-1]==id&&recycle_picks[i].count>=held){worn=true;igSameLine(0,6);igTextColored((ImVec4){1,.7f,.35f,1},"%s",LocalizeLegacyText("(worn)"));}}
    if(held>1){char format[48];snprintf(format,sizeof(format),"%%d / %d",held);igSetNextItemWidth(fminf(180,room.x*.4f));igSliderInt("##count",&recycle_picks[i].count,1,held,format,ImGuiSliderFlags_AlwaysClamp);
      if(igIsItemHovered(0)){char tip[64];snprintf(tip,sizeof(tip),LocalizeLegacyText("You have %d"),held);igSetTooltip("%s",tip);}}
    else igTextDisabled("x 1");
    igEndGroup();
    // What it gives back, on the right.
    {char back[24],text[48];points_text(price*recycle_picks[i].count*.1,back,sizeof(back));snprintf(text,sizeof(text),"+ %s %s",glyph,back);
     ImVec2 ts;igCalcTextSize(&ts,text,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+room.x-ts.x-12,at.y+(card-ts.y)*.5f},0xff66d1ff,text,NULL);}
    igSetCursorScreenPos((ImVec2){at.x,at.y+card+gap});igDummy((ImVec2){0,0});
    igPopID();}
  igEndChild();
  if(worn){igPushTextWrapPos(0);igTextColored((ImVec4){1,.7f,.35f,1},"%s",LocalizeLegacyText("Worn decorations you recycle every copy of are taken off."));igPopTextWrapPos();}
  igSpacing();
  // The total, big.
  char total[24],line[96];points_text(recycle_refund_halves(d)/2.0,total,sizeof(total));
  snprintf(line,sizeof(line),"%s %s %s",LocalizeText("TEXT_RECYCLE_BACK"),glyph,total);
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.25f);else igPushFont(igGetFont(),igGetFontSize()*1.25f);
   centered_heading(line,(ImVec4){1,.82f,.4f,1});igPopFont();}
  igSpacing();
  const char* recycle=LocalizeLegacyText("Recycle");const char* cancel=LocalizeText("TEXT_CANCEL_19766ED6");
  center_row(action_width(recycle)+action_width(cancel)+igGetStyle()->ItemSpacing.x);
  igBeginDisabled(!recycle_pick_count||!d->available);if(colored_action(recycle,false)){recycle_send();igCloseCurrentPopup();}igEndDisabled();
  igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
  igEndPopup();
}

// Every tile id the inventory shows that can be recycled (Select all).
static void recycle_select_all(const social_snapshot* d,int category){
  recycle_pick_count=0;
  if(category==0||category==2)for(int k=SOCIAL_ITEM_VIP7;k<=SOCIAL_ITEM_VIP_PERMANENT;k++)recycle_toggle(d,k);
  if(category==0)recycle_toggle(d,SOCIAL_ITEM_TAG_SLOT);
  if(category<=1)for(size_t i=0;i<d->decoration_count;i++)if(d->decorations[i].count>0)recycle_toggle(d,d->decorations[i].id);
  if(category==0||category==4)for(int k=1;k<=SOCIAL_CHEST_KINDS;k++)for(int t=1;t<=4;t++)recycle_toggle(d,CHEST_PICK(k,t));
}

// The row at the top right of the inventory: Recycle, or while recycling what is picked, Recycle (n) and Done.
static void recycle_bar(const social_snapshot* d,int category){
  recycle_sync(d);char glyph[5];emoji_utf8(0xe9ac,glyph);ImVec2 room;igGetContentRegionAvail(&room);const ImGuiStyle* style=igGetStyle();
  if(!inventory_recycling){
    char label[48];snprintf(label,sizeof(label),"%s %s",glyph,LocalizeLegacyText("Recycle"));float w=action_width(label);
    igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-w));
    if(ui_social_theme_button(label,(ImVec2){0,0})){inventory_recycling=true;inventory_pick=0;recycle_pick_count=0;ui_settings_mark_seen(RECYCLE_KEY);}
    if(igIsItemHovered(0))chest_tip("%s",LocalizeLegacyText("Pick items you no longer want:\nyou get a tenth of their store price back in Scales."));
    // The New bubble left of the button, so it stays inside the window.
    if(inventory_key_new(RECYCLE_KEY)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(lo.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,RECYCLE_KEY);}
    return;
  }
  char status[128],back[24];points_text(recycle_refund_halves(d)/2.0,back,sizeof(back));
  if(recycle_pick_count)snprintf(status,sizeof(status),LocalizeLegacyText("%d picked: %s Scales back"),recycle_pick_count,back);else snprintf(status,sizeof(status),"%s",LocalizeLegacyText("Pick the items to recycle"));
  char go[64];snprintf(go,sizeof(go),"%s %s",glyph,LocalizeLegacyText("Recycle..."));
  const char* all=LocalizeLegacyText("Select all"),*none=LocalizeLegacyText("Clear"),*done=LocalizeLegacyText("Done");
  float w=action_width(all)+action_width(none)+action_width(go)+action_width(done)+style->ItemSpacing.x*3;
  float x0=igGetCursorPosX();igAlignTextToFramePadding();igTextColored((ImVec4){1,.75f,.45f,1},"%s",status);
  igSameLine(0,-1);igSetCursorPosX(fmaxf(igGetCursorPosX(),x0+room.x-w));
  if(igButton(all,(ImVec2){0,0}))recycle_select_all(d,category);
  igSameLine(0,-1);igBeginDisabled(!recycle_pick_count);if(igButton(none,(ImVec2){0,0}))recycle_pick_count=0;igEndDisabled();
  igSameLine(0,-1);igBeginDisabled(!recycle_pick_count||!d->available);if(colored_action(go,false))recycle_confirm_request=true;igEndDisabled();
  igSameLine(0,-1);if(colored_action(done,true)){inventory_recycling=false;recycle_pick_count=0;}
}
