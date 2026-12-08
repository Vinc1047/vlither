/*
 * File:   app/src/ui/top_up_ui.inc
 * Author: Vinc1047
 * Added:  2026-11-30
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - The store's Top Up page (backend topup.go; its own Rewards tab until 2026-12-07): Scales spent in the store fill a daily and a monthly bar,
 *    top down; clicking a reached milestone claims the available rewards in that bar (action 251).
 *  - Newer backends (top_up.choice) give Choice crates: claims send code "choice", steps show Choice crates.
 *  - Included by store_ui.inc after chests_ui.inc (chest_draw, chest_reward_icon).
 *  - The page has one New key, REWARDS_TOP_UP_TAB, marked seen once the page is drawn. The leaderboard button (T1,
 *    2026-12-07) came later and has its own, TOP_UP_BOARD, shown on the sidebar entry until the button is clicked.
 *  - The claimed rewards fly into the Inventory tab (reward_fx.inc) once the backend says OK.
 */

static int top_up_claimable_in(const social_top_up_step* steps,int count,int spent,unsigned claimed){
  int n=0;for(int i=0;i<count;i++)if(spent>=steps[i].need&&!(claimed&(1u<<i)))n++;return n;
}
static int top_up_claimable(const social_snapshot* d){
  const social_top_up* u=&d->wallet.top_up;if(!u->known)return 0;
  return top_up_claimable_in(u->day,u->day_count,u->day_spent,u->day_claimed)+top_up_claimable_in(u->month,u->month_count,u->month_spent,u->month_claimed);
}

// "5h 12m" or "12d 3h" until t.
static void top_up_left(time_t t,char* out,size_t size){
  long left=(long)(t-time(NULL));if(left<60)left=60;
  if(left>=86400)snprintf(out,size,"%ldd %ldh",left/86400,left/3600%24);else if(left>=3600)snprintf(out,size,"%ldh %ldm",left/3600,left/60%60);else snprintf(out,size,"%ldm",left/60);
}

// A glyph in a rounded square (decorations, packs).
static void top_up_glyph_tile(ImDrawList* draw,ImVec2 at,float side,unsigned glyph,ImVec4 color,float alpha){
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+side,at.y+side},rfx_u32((ImVec4){color.x*.3f,color.y*.3f,color.z*.3f,1},alpha),6,0);
  ImDrawList_AddRect(draw,at,(ImVec2){at.x+side,at.y+side},rfx_u32(color,.6f*alpha),6,0,1);
  char g[5];emoji_utf8(glyph,g);float fs=side*.5f;ImVec2 gs;ImFont_CalcTextSizeA(&gs,igGetFont(),fs,FLT_MAX,0,g,NULL,NULL);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),fs,(ImVec2){at.x+(side-gs.x)*.5f,at.y+(side-gs.y)*.5f},rfx_u32(color,alpha),g,NULL,0,NULL);
}
static void top_up_amount(ImDrawList* draw,ImVec2 corner,int amount,float alpha){
  char n[16];snprintf(n,sizeof(n),"x%d",amount);float fs=fmaxf(10,igGetFontSize()*.8f);ImVec2 ts;ImFont_CalcTextSizeA(&ts,igGetFont(),fs,FLT_MAX,0,n,NULL,NULL);
  ImVec2 lo={corner.x-ts.x-6,corner.y-ts.y-1};ImDrawList_AddRectFilled(draw,lo,corner,rfx_u32((ImVec4){0,0,0,1},.75f*alpha),3,0);
  ImDrawList_AddText_FontPtr(draw,igGetFont(),fs,(ImVec2){lo.x+3,lo.y},rfx_u32((ImVec4){1,1,1,1},alpha),n,NULL,0,NULL);
}
// What a milestone gives, as pictures from x along the middle line y. bob lifts them a little (claimable). Returns the width.
static float top_up_step_icons(ImDrawList* draw,float x,float y,float side,const social_top_up_step* s,int chest_kind,float alpha,float bob){
  float start=x,gap=side*.22f;y-=bob;
  for(int t=0;t<4;t++){if(s->chests[t]<1)continue;
    chest_draw(draw,(ImVec2){x+side*.5f,y+side*.06f},side*1.05f,chest_kind,t+1,0,0,alpha,(float)igGetTime());
    if(s->chests[t]>1)top_up_amount(draw,(ImVec2){x+side+4,y+side*.5f},s->chests[t],alpha);x+=side+gap;}
  if(s->scales>0){ImVec2 at={x,y-side*.5f};gift_item_picture_on(draw,at,side,SOCIAL_ITEM_QUEST_POINTS,NULL,true);
    char n[16];snprintf(n,sizeof(n),"%d",s->scales);float fs=fmaxf(10,side*.3f);ImVec2 ts;ImFont_CalcTextSizeA(&ts,igGetFont(),fs,FLT_MAX,0,n,NULL,NULL);
    ImVec2 bmax={at.x+side-2,at.y+side-2},bmin={bmax.x-ts.x-6,bmax.y-ts.y-1};ImDrawList_AddRectFilled(draw,bmin,bmax,rfx_u32((ImVec4){0,0,0,1},.7f*alpha),3,0);
    ImDrawList_AddText_FontPtr(draw,igGetFont(),fs,(ImVec2){bmin.x+3,bmin.y},rfx_u32((ImVec4){1,.85f,.4f,1},alpha),n,NULL,0,NULL);x+=side+gap;}
  if(s->decorations>0){top_up_glyph_tile(draw,(ImVec2){x,y-side*.5f},side,0xe90c,(ImVec4){.87f,.68f,1,1},alpha);
    if(s->decorations>1)top_up_amount(draw,(ImVec2){x+side-2,y+side*.5f-2},s->decorations,alpha);x+=side+gap;}
  if(s->packs>0){top_up_glyph_tile(draw,(ImVec2){x,y-side*.5f},side,0xe92e,chest_rarity_color(2),alpha);
    if(s->packs>1)top_up_amount(draw,(ImVec2){x+side-2,y+side*.5f-2},s->packs,alpha);x+=side+gap;}
  return x-start;
}
// The milestone's rewards as flying items (reward_fx.inc), five chests per tier at most.
static void top_up_step_batch(const social_top_up_step* s,int chest_kind,rfx_batch* b){
  *b=(rfx_batch){0};
  for(int t=0;t<4;t++)for(int k=0;k<s->chests[t]&&k<5&&b->count<RFX_BATCH_ITEMS;k++)b->items[b->count++]=(rfx_item){.chest=chest_kind*8+t+1};
  if(s->scales>0&&b->count<RFX_BATCH_ITEMS)b->items[b->count++]=(rfx_item){.kind=SOCIAL_ITEM_QUEST_POINTS};
  if(s->decorations>0&&b->count<RFX_BATCH_ITEMS)b->items[b->count++]=(rfx_item){.glyph=0xe90c,.color=igColorConvertFloat4ToU32((ImVec4){.87f,.68f,1,1})};
  if(s->packs>0&&b->count<RFX_BATCH_ITEMS)b->items[b->count++]=(rfx_item){.glyph=0xe92e,.color=igColorConvertFloat4ToU32(chest_rarity_color(2))};
}
static void top_up_step_tip(const social_top_up_step* s,int chest_kind,bool claimed,bool reached,int spent){
  chest_tooltip_begin();
  char glyph[5];emoji_utf8(0xe93b,glyph);{char dn[24];igTextColored((ImVec4){1,.85f,.4f,1},LocalizeLegacyText("Spend %s %s in the store"),glyph,ui_dotted(s->need,dn,sizeof(dn)));}
  for(int t=0;t<4;t++)if(s->chests[t]>0){char title[96];chest_title(chest_kind,t+1,title,sizeof(title));igText("%d x %s",s->chests[t],title);}
  if(s->scales>0)igText("%d %s",s->scales,LocalizeLegacyText("Scales"));
  if(s->decorations>0)igText(LocalizeLegacyText(s->decorations>1?"%d Common decorations":"%d Common decoration"),s->decorations);
  if(s->packs>0)igText(LocalizeLegacyText(s->packs>1?"%d decoration packs":"%d decoration pack"),s->packs);
  igSpacing();
  if(claimed)igTextDisabled("%s",LocalizeLegacyText("Claimed"));
  else if(reached)igTextColored((ImVec4){.4f,1,.5f,1},"%s",LocalizeText("TEXT_TOP_UP_CLAIM_AVAILABLE"));
  else{char dn[24];igTextDisabled(LocalizeLegacyText("%s more Scales to go"),ui_dotted(s->need-spent,dn,sizeof(dn)));}
  chest_tooltip_end();
}

// One bar: the milestones top down, the fill up to what was spent, a card per milestone beside it.
static void top_up_bar(const social_snapshot* d,const char* id,const social_top_up_step* steps,int count,int spent,unsigned claimed,int monthly,float height){
  if(count<1)return;
  const float row=78,top=14,lead=24,bar_w=10,node_r=12,side=40;ImDrawList* draw;
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});
  ui_social_begin_child(id,(ImVec2){0,height},0,0);
  draw=igGetWindowDrawList();
  ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
  float t=(float)igGetTime();
  // Need labels on the left, the bar, then the cards.
  char glyph[5];emoji_utf8(0xe93b,glyph);char widest[24];{char dn[24];snprintf(widest,sizeof(widest),"%s %s",glyph,ui_dotted(steps[count-1].need,dn,sizeof(dn)));}ImVec2 ws;igCalcTextSize(&ws,widest,NULL,false,-1);
  float bar_x=at.x+ws.x+22,card_x=bar_x+node_r+14,card_r=at.x+room.x-6;
  float y0=at.y+top,ys[SOCIAL_TOP_UP_STEPS];for(int i=0;i<count;i++)ys[i]=at.y+top+lead+row*(i+.5f);
  // Where the fill ends: between the milestone before and the next one, in proportion.
  float fill=y0;
  if(spent>=steps[count-1].need)fill=ys[count-1];
  else for(int i=0;i<count;i++)if(spent<steps[i].need){int from=i?steps[i-1].need:0;float py=i?ys[i-1]:y0;fill=py+(ys[i]-py)*(float)(spent-from)/(float)(steps[i].need-from>0?steps[i].need-from:1);break;}
  ImDrawList_AddRectFilled(draw,(ImVec2){bar_x-bar_w*.5f,y0},(ImVec2){bar_x+bar_w*.5f,ys[count-1]},0xff2a2420,bar_w*.5f,0);
  if(fill>y0+1){ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){bar_x-bar_w*.5f+1,y0},(ImVec2){bar_x+bar_w*.5f-1,fill},0xff40d0ff,0xff40d0ff,0xff2090ff,0xff2090ff);
    // A shine running down the filled part.
    float s=fmodf(t*.6f,1.f),sy=y0+(fill-y0)*s;ImDrawList_AddRectFilled(draw,(ImVec2){bar_x-bar_w*.5f+1,fmaxf(y0,sy-10)},(ImVec2){bar_x+bar_w*.5f-1,fminf(fill,sy+10)},0x60ffffff,3,0);
    ImDrawList_AddCircleFilled(draw,(ImVec2){bar_x,fill},bar_w*.75f,0xff60e0ff,16);}
  // Choice crates (S11, backend chest_extras.go): the chests are Choice crates, the decoration steps Bronze ones.
  bool choice=d->wallet.top_up.choice;int chest_kind=choice?SOCIAL_CHEST_CHOICE:d->wallet.top_up.chest_kind;
  for(int i=0;i<count;i++){social_top_up_step shown=steps[i];if(choice){shown.chests[0]+=shown.decorations;shown.decorations=0;}
    const social_top_up_step* s=&shown;bool reached=spent>=s->need,done=(claimed&(1u<<i))!=0,ready=reached&&!done;float y=ys[i];
    igPushID_Int(i);
    // The need, beside its node.
    char need[24];{char dn[16];snprintf(need,sizeof(need),"%s %s",glyph,ui_dotted(s->need,dn,sizeof(dn)));}ImVec2 ns;igCalcTextSize(&ns,need,NULL,false,-1);
    ImDrawList_AddText_Vec2(draw,(ImVec2){bar_x-node_r-8-ns.x,y-ns.y*.5f},reached?0xff66d1ff:0xff7a8a99,need,NULL);
    // The node: gold when reached, a tick once claimed.
    ImDrawList_AddCircleFilled(draw,(ImVec2){bar_x,y},node_r,reached?0xff2fb8f0:0xff3a3430,24);ImDrawList_AddCircle(draw,(ImVec2){bar_x,y},node_r,reached?0xff9ae8ff:0xff6a6058,24,2);
    if(done){char tick[5];emoji_utf8(0xea10,tick);ImVec2 ts;igCalcTextSize(&ts,tick,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){bar_x-ts.x*.5f,y-ts.y*.5f},0xffffffff,tick,NULL);}
    // The card.
    ImVec2 lo={card_x,y-row*.5f+5},hi={card_r,y+row*.5f-5};
    igSetCursorScreenPos(lo);igInvisibleButton("##top_up_step",(ImVec2){fmaxf(1,hi.x-lo.x),hi.y-lo.y},0);bool hovered=igIsItemHovered(0),clicked=igIsItemClicked(0);
    float pulse=.5f+.5f*sinf(t*4+i);
    if(ready){rfx_glow(draw,(ImVec2){(lo.x+hi.x)*.5f,y},(hi.y-lo.y)*.9f,(ImVec4){1,.75f,.25f,1},.35f+.25f*pulse);
      ImDrawList_AddRectFilled(draw,lo,hi,rfx_u32((ImVec4){.35f,.25f,.08f,1},.85f),10,0);ImDrawList_AddRect(draw,lo,hi,rfx_u32((ImVec4){1,.8f,.3f,1},.6f+.4f*pulse),10,0,2+pulse);}
    else ImDrawList_AddRectFilled(draw,lo,hi,done?0x10ffffff:hovered?0x22ffffff:0x16ffffff,10,0);
    float alpha=done?.4f:reached?1:.7f;
    float used=top_up_step_icons(draw,lo.x+14,y,side,s,chest_kind,alpha,ready?3*fabsf(sinf(t*3+i)):0);
    // On the right: Claim, Claimed or how much is left.
    char right[64];ImU32 ink;
    if(done){snprintf(right,sizeof(right),"%s",LocalizeLegacyText("Claimed"));ink=0xff8a9aa8;}
    else if(reached){snprintf(right,sizeof(right),"%s",LocalizeLegacyText("Claim"));ink=0xff80ff66;}
    else{char dn[24];snprintf(right,sizeof(right),LocalizeLegacyText("%s more"),ui_dotted(s->need-spent,dn,sizeof(dn)));ink=0xff7a8a99;}
    ImVec2 rs;igCalcTextSize(&rs,right,NULL,false,-1);
    if(hi.x-14-rs.x>lo.x+14+used)ImDrawList_AddText_Vec2(draw,(ImVec2){hi.x-14-rs.x,y-rs.y*.5f},ink,right,NULL);
    if(ready)toolbar_bubble((ImVec2){hi.x-4,lo.y-2},1);
    if(hovered){igSetMouseCursor(ready?ImGuiMouseCursor_Hand:ImGuiMouseCursor_Arrow);top_up_step_tip(s,chest_kind,done,reached,spent);}
    if(clicked&&ready&&d->available&&run((social_command){.action=SOCIAL_TOP_UP_CLAIM,.item_id=(social_id)monthly,.value=i,.code=choice?"choice":NULL})){
      social_top_up_step rewards={0};
      for(int j=0;j<count;j++){
        if(spent<steps[j].need||(claimed&(1u<<j)))continue;
        for(int tier=0;tier<4;tier++)rewards.chests[tier]+=steps[j].chests[tier];
        rewards.scales+=steps[j].scales;
        if(choice)rewards.chests[0]+=steps[j].decorations;else rewards.decorations+=steps[j].decorations;
        rewards.packs+=steps[j].packs;
      }
      rfx_batch batch;top_up_step_batch(&rewards,chest_kind,&batch);
      reward_fx_queue(SOCIAL_TOP_UP_CLAIM,0,&batch,false,(ImVec2){lo.x+14+side*.5f,y});}
    igPopID();}
  igSetCursorScreenPos(at);igDummy((ImVec2){room.x,top*2+lead+row*count});
  // First time shown: scroll to where the fill is.
  static bool scrolled[2];if(!scrolled[monthly&1]){scrolled[monthly&1]=true;igSetScrollY_Float(fmaxf(0,fill-at.y-height*.4f));}
  igEndChild();igPopStyleColor(1);
}

static void top_up_column(const social_snapshot* d,int monthly,float height){
  const social_top_up* u=&d->wallet.top_up;int spent=monthly?u->month_spent:u->day_spent;char left[32],glyph[5],line[128];
  top_up_left(monthly?u->month_end:u->day_end,left,sizeof(left));emoji_utf8(0xe93b,glyph);
  igTextColored(monthly?(ImVec4){1,.69f,.18f,1}:(ImVec4){.4f,.85f,1,1},"%s",LocalizeLegacyText(monthly?"Monthly":"Daily"));
  igSameLine(0,10);{char dn[24];snprintf(line,sizeof(line),LocalizeLegacyText(monthly?"%s %s spent this month":"%s %s spent today"),glyph,ui_dotted(spent,dn,sizeof(dn)));}igTextUnformatted(line,NULL);
  snprintf(line,sizeof(line),LocalizeLegacyText("Starts again in %s"),left);igTextDisabled("%s",line);
  ImVec2 room;igGetContentRegionAvail(&room);
  top_up_bar(d,monthly?"##top_up_month":"##top_up_day",monthly?u->month:u->day,monthly?u->month_count:u->day_count,spent,monthly?u->month_claimed:u->day_claimed,monthly,fmaxf(200,fminf(height,room.y)));
}

// Top Up leaderboard (T1, backend topup_board.go): most Scales spent today, this month and in total. A later
// addition to the tab, so its button has its own New key (TOP_UP_BOARD).
#define TOP_UP_BOARD_KEY "TOP_UP_BOARD"
static bool top_up_board_request;
static void top_up_board_popup(const social_snapshot* d){
  if(top_up_board_request){igOpenPopup_Str("##top_up_board",0);top_up_board_request=false;}
  igSetNextWindowSize((ImVec2){520,0},ImGuiCond_Appearing);
  if(!igBeginPopupModal("##top_up_board",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar))return;
  const social_top_up* u=&d->wallet.top_up;
  centered_heading(LocalizeText("TEXT_TOP_UP_BOARD"),(ImVec4){1,.82f,.4f,1});
  centered_heading(LocalizeText("TEXT_TOP_UP_BOARD_HINT"),(ImVec4){.7f,.75f,.82f,1});igSpacing();
  static const char* const tabs[3]={"TEXT_TOP_UP_BOARD_TODAY","TEXT_TOP_UP_BOARD_MONTH","TEXT_TOP_UP_BOARD_TOTAL"};
  if(igBeginTabBar("##top_up_board_tabs",0)){
    for(int b=0;b<3;b++){char label[96];snprintf(label,sizeof(label),"%s###top_up_board_%d",LocalizeText(tabs[b]),b);
      if(!igBeginTabItem(label,NULL,0))continue;
      int n=u->board_count[b];float row=igGetFrameHeight();char glyph[5];emoji_utf8(0xe93b,glyph);
      if(!n){igSpacing();centered_heading(LocalizeText("TEXT_TOP_UP_BOARD_EMPTY"),(ImVec4){.55f,.6f,.66f,1});igSpacing();}
      else{ui_social_begin_child("##top_up_board_list",(ImVec2){500,(n<10?n:10)*(row+igGetStyle()->ItemSpacing.y)+16},ImGuiChildFlags_Borders,0);
        for(int i=0;i<n;i++){const social_top_up_leader* x=&u->board[b][i];igPushID_Int(i);
          static const ImVec4 medal[3]={{1,.82f,.3f,1},{.78f,.82f,.88f,1},{.86f,.58f,.36f,1}};
          igAlignTextToFramePadding();igTextColored(i<3?medal[i]:(ImVec4){.6f,.65f,.72f,1},"%2d.",i+1);igSameLine(0,10);
          if(x->name[0])igTextUnformatted(x->name,NULL);else igTextDisabled("%s",LocalizeText("TEXT_CHEST_WINNER_ANONYMOUS"));
          char spent[40],dn[24];snprintf(spent,sizeof(spent),"%s %s",glyph,ui_dotted(x->spent,dn,sizeof(dn)));ImVec2 ss;igCalcTextSize(&ss,spent,NULL,false,-1);
          igSameLine(0,-1);ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-ss.x-4));
          igTextColored((ImVec4){1,.82f,.4f,1},"%s",spent);igPopID();}
        igEndChild();}
      igEndTabItem();}
    igEndTabBar();}
  igSpacing();igPushTextWrapPos(igGetCursorPosX()+500);igTextDisabled("%s",LocalizeText("TEXT_CHEST_WINNERS_PRIVACY"));igPopTextWrapPos();igSpacing();
  const char* close=LocalizeText("TEXT_CLOSE_7D9EB7AC");center_row(action_width(close));
  if(igButton(close,(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
  igEndPopup();
}
static void top_up_board_button(const social_snapshot* d){
  if(!d->wallet.top_up.board_known)return;
  const char* label=LocalizeText("TEXT_TOP_UP_BOARD");bool fresh=!ui_settings_seen(TOP_UP_BOARD_KEY);
  float w=action_width(label)+(fresh?ui_settings_new_bubble_width()+4:0);center_row(w);
  if(igButton(label,(ImVec2){0,0})){top_up_board_request=true;ui_settings_mark_seen(TOP_UP_BOARD_KEY);}
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_TOP_UP_BOARD_HINT"));
  if(fresh){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,TOP_UP_BOARD_KEY);}
}

// The store shows the balance above its sidebar already.
static void store_top_up_page(const social_snapshot* d){
  ui_settings_mark_seen("REWARDS_TOP_UP_TAB");
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TOP_UP_CLAIM_HINT"));igPopTextWrapPos();
  top_up_board_button(d);top_up_board_popup(d);
  igSpacing();
  ImVec2 room;igGetContentRegionAvail(&room);float h=room.y-4;
  if(room.x>=620&&igBeginTable("##top_up_columns",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_BordersInnerV,(ImVec2){0,0},0)){
    igTableSetupColumn("Daily",ImGuiTableColumnFlags_WidthStretch,.42f,0);igTableSetupColumn("Monthly",ImGuiTableColumnFlags_WidthStretch,.58f,0);
    igTableNextColumn();top_up_column(d,0,h);igTableNextColumn();top_up_column(d,1,h);igEndTable();}
  else if(igBeginTabBar("##top_up_period",0)){
    for(int monthly=0;monthly<2;monthly++){
      char label[96];snprintf(label,sizeof(label),"%s###top_up_%d",LocalizeLegacyText(monthly?"Monthly":"Daily"),monthly);
      if(igBeginTabItem(label,NULL,0)){
        igGetContentRegionAvail(&room);
        top_up_column(d,monthly,room.y);
        igEndTabItem();
      }
    }
    igEndTabBar();
  }
}
