/*
 * File:   app/src/ui/clan_decorations_ui.inc
 * Author: Vinc1047
 * Added:  2026-11-29
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - Clan decorations (backend clan_decorations.go): the same catalog as profile decorations, bought for the clan
 *    from its stash by owners and admins, one copy each, worn one per kind. Included by social_ui.c after gifts_ui.inc.
 *  - Clan → Decorations is a new section: one New bubble (CLAN_DECORATIONS) on its nav entry, seen once the
 *    section is drawn, never on the click.
 *  - The clan's icon picks up the avatar effect and its cards the card effect through clan_icon(); the header, the
 *    full-screen hero and the name font are drawn here (clan_deco_*).
 */
#define CLAN_DECORATIONS_KEY "CLAN_DECORATIONS"

static bool clan_deco_owned(const social_team* t,int id){for(int i=0;i<t->decoration_stock_count;i++)if(t->decoration_stock[i]==id)return true;return false;}
// Clans pay more than players (backend economy.go); older servers send no clanPrice.
static int clan_decoration_price(const social_decoration* x){return x->clan_price>0?x->clan_price:x->price;}
static bool clan_deco_for_clans(const social_decoration* x){return x&&x->target!=SOCIAL_DECORATION_FOR_PLAYERS&&x->category>=1&&x->category<=4;}

// The page effect (kind 4) over a header or hero: behind before its contents, the design's front layer after.
static void clan_deco_backdrop(ImDrawList* draw,ImVec2 lo,ImVec2 hi,const social_team* t,bool behind){
  if(!t->decoration_ids[3])return;
  ImDrawList_PushClipRect(draw,lo,hi,true);
  if(behind)decoration_panel(draw,lo,hi,dfx_template(t->decoration_ids[3],t->decorations[3]),t->decoration_colors[3],true);
  dfx_panel(draw,lo,hi,t->decoration_ids[3],4,behind);
  ImDrawList_PopClipRect(draw);
}
// The avatar effect around a clan picture drawn on its own (not through draw_avatar).
static void clan_deco_ring(ImDrawList* draw,ImVec2 center,float radius,const social_team* t,bool behind){
  if(!t->decoration_ids[0])return;
  if(behind){dfx_avatar(draw,center,radius,t->decoration_ids[0],true);return;}
  decoration_avatar(draw,center,radius,dfx_template(t->decoration_ids[0],t->decorations[0]),t->decoration_colors[0]);
  dfx_avatar(draw,center,radius,t->decoration_ids[0],false);
}
// The clan's name font (kind 3), NULL for the usual one.
static ImFont* clan_deco_font(const social_team* t){return t->decoration_ids[2]?decoration_name_font(t->decorations[2]):NULL;}
static void clan_deco_name(ImDrawList* draw,ImFont* fallback,float size,ImVec2 at,const char* text,ImU32 color,const social_team* t){
  ImFont* font=clan_deco_font(t);if(!font)font=fallback?fallback:igGetFont();
  if(t->decoration_ids[2])dfx_name_glow(draw,font,size,at,text,t->decoration_ids[2]);
  ImDrawList_AddText_FontPtr(draw,font,size,at,t->decoration_ids[2]?dfx_name_color(t->decoration_ids[2],color):color,text,NULL,0,NULL);
}

// ---- Clan → Decorations: a preview of the clan wearing the choice, the kinds as buttons and the grid.
static int clan_deco_pick,clan_deco_kind=1;static social_id clan_deco_team;
static void clan_deco_wear(social_team* t,const social_decoration* x){
  int k=x->category-1;t->decorations[k]=x->variant;t->decoration_ids[k]=x->id;t->decoration_colors[k][0]=x->palette[0];t->decoration_colors[k][1]=x->palette[1];
}
static void clan_deco_preview(const social_snapshot* d,const social_team* t){
  ImDrawList* draw=igGetWindowDrawList();ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);
  float h=104,w=fminf(room.x,560);ImVec2 lo={at.x+(room.x-w)*.5f,at.y},hi={lo.x+w,lo.y+h};igDummy((ImVec2){room.x,h});
  ImDrawList_AddRectFilled(draw,lo,hi,0xff281a12,10,0);
  clan_deco_backdrop(draw,lo,hi,t,true);
  social_profile icon=clan_icon(t);avatar_hide_presence=true;draw_avatar(d,&icon,(ImVec2){lo.x+54,lo.y+h*.5f},32);avatar_hide_presence=false;
  // The clan's card, as lists show it, wearing the card effect.
  ImVec2 card={lo.x+104,lo.y+22},card_end={hi.x-14,lo.y+h-22};
  ImDrawList_AddRectFilled(draw,card,card_end,igColorConvertFloat4ToU32(igGetStyle()->Colors[ImGuiCol_ChildBg]),4,0);
  decoration_panel(draw,card,card_end,dfx_template(t->decoration_ids[1],t->decorations[1]),t->decoration_colors[1],false);dfx_panel(draw,card,card_end,t->decoration_ids[1],2,true);
  char title[100];snprintf(title,sizeof(title),"[%s] %s",t->tag[0]?t->tag:t->name,t->name);
  ImDrawList_PushClipRect(draw,card,card_end,true);
  clan_deco_name(draw,NULL,igGetFontSize()*1.15f,(ImVec2){card.x+12,card.y+(card_end.y-card.y-igGetFontSize()*1.15f)*.5f},title,igGetColorU32_Col(ImGuiCol_Text,1),t);
  ImDrawList_PopClipRect(draw);
  dfx_panel(draw,card,card_end,t->decoration_ids[1],2,false);
  clan_deco_backdrop(draw,lo,hi,t,false);
}
static void draw_clan_decorations(const social_snapshot* d,const social_team* team,const social_membership* me){
  ui_settings_mark_seen(CLAN_DECORATIONS_KEY);
  if(clan_deco_team!=team->id){clan_deco_team=team->id;clan_deco_pick=0;}
  bool admin=me->role>=SOCIAL_ADMIN&&!social_is_suspended(me);char text[200],number[24];
  igSpacing();
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeLegacyText("Profile decorations for the clan: its picture, its card in lists, its name and its page. Bought once with the clan stash, worn by the whole clan."));igPopTextWrapPos();
  // The preview wears what the clan wears, with the chosen card tried on.
  static social_team shown;shown=*team;
  const social_decoration* pick=clan_deco_pick?decoration_find(d,clan_deco_pick):NULL;if(pick&&!clan_deco_for_clans(pick)){pick=NULL;clan_deco_pick=0;}
  if(pick)clan_deco_wear(&shown,pick);
  clan_deco_preview(d,&shown);
  // The chosen one: what it is, its price, and Buy / Wear / Take off.
  if(pick){
    bool owned=clan_deco_owned(team,pick->id),worn=team->equipped_decorations[pick->category-1]==pick->id;
    igSpacing();snprintf(text,sizeof(text),"%s  \xc2\xb7  %s",pick->name,decoration_category(pick->category));centered_heading(text,(ImVec4){.9f,.94f,1,1});
    const char* buy=LocalizeLegacyText("Buy for the clan"),*wear=LocalizeLegacyText(worn?"Take off":"Wear");
    float width=owned?action_width(wear):action_width(buy);center_row(width);
    if(!owned){
      const char* blocked=!admin?"Only clan owners and admins can buy decorations for the clan":!pick->available?"This decoration is unavailable to you":team->stash<clan_decoration_price(pick)?"The clan stash does not hold enough points":NULL;
      igBeginDisabled(blocked!=NULL||!d->available);
      if(colored_action(buy,true))run((social_command){.action=SOCIAL_BUY_CLAN_DECORATION,.team_id=team->id,.item_id=pick->id,.value=clan_decoration_price(pick)});
      igEndDisabled();if(blocked&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeLegacyText(blocked));
      snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_STASH_TEXT"),points_text(team->stash,number,sizeof(number)));
      char line[260];char dn[24];snprintf(line,sizeof(line),"%s %s  \xc2\xb7  %s",ui_dotted(clan_decoration_price(pick),dn,sizeof(dn)),LocalizeLegacyText("CP"),text);centered_heading(line,(ImVec4){1,.82f,.48f,1});
    }else{
      igBeginDisabled(!admin||!d->available);
      if(colored_action(wear,!worn))run((social_command){.action=SOCIAL_EQUIP_CLAN_DECORATION,.team_id=team->id,.item_id=worn?0:pick->id,.value=pick->category});
      igEndDisabled();if(!admin&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeLegacyText("Only clan owners and admins can change the clan's decorations"));
    }
  }
  igSpacing();
  // The kinds as buttons, centred.
  {float width=0;for(int k=1;k<=4;k++)width+=action_width(decoration_category(k))+(k>1?4:0);center_row(width);
   for(int k=1;k<=4;k++){if(k>1)igSameLine(0,4);igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[clan_deco_kind==k?ImGuiCol_ButtonActive:ImGuiCol_Button]);
     if(igButton(decoration_category(k),(ImVec2){0,0}))clan_deco_kind=k;igPopStyleColor(1);}}
  igSpacing();
  int columns=deco_columns(),n=0;
  for(size_t i=0;i<d->decoration_count;i++){const social_decoration* x=&d->decorations[i];
    if(x->category!=clan_deco_kind||!clan_deco_for_clans(x))continue;
    bool owned=clan_deco_owned(team,x->id),worn=team->equipped_decorations[x->category-1]==x->id;if(!x->available&&!owned)continue;
    if(n%columns)igSameLine(0,8);n++;char foot[48];ImU32 color;
    if(worn){snprintf(foot,sizeof(foot),"%s",LocalizeLegacyText("Equipped"));color=0xffffd0b4;}
    else if(owned){snprintf(foot,sizeof(foot),"%s",LocalizeLegacyText("Owned"));color=0xffc2f09f;}
    else{{char dn[24];snprintf(foot,sizeof(foot),"%s %s",ui_dotted(clan_decoration_price(x),dn,sizeof(dn)),LocalizeLegacyText("CP"));}color=0xff7ad2ff;}
    if(deco_card(d,&x,1,x->name,foot,color,clan_deco_pick==x->id,x->id))clan_deco_pick=clan_deco_pick==x->id?0:x->id;}
  if(!n)centered_heading(LocalizeLegacyText("No decorations available"),(ImVec4){.65f,.7f,.75f,1});
}
