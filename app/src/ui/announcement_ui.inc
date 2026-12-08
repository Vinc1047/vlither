/*
 * File:   app/src/ui/announcement_ui.inc
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - included by social_ui.c; backend announcements.go. Claimed reward notices fold to their header (C4) and the
 *    server stops sending them a day after the claim.
 */
static float announcement_reward_below;
static const char* const announcement_vip_keys[]={"ANNOUNCE_VIP7_ITEM","ANNOUNCE_VIP30_ITEM","ANNOUNCE_VIP_PERMANENT_ITEM"};
static const char* announcement_vip_discovery(void){
  for(int k=0;k<3;k++)if(!ui_settings_seen(announcement_vip_keys[k]))return "ANNOUNCE_VIP_ITEMS";
  return NULL;
}
static bool announcement_undo_discovery(const social_snapshot* d){
  if(ui_settings_seen("ANNOUNCE_UNDO"))return false;
  for(size_t i=0;i<d->announcement_count;i++)if(d->announcements[i].undoable)return true;
  return false;
}
static int announcement_undo_badge_frame=-1;
// Announcements: notifications a community admin sends to many players at once, with a header, a text, a colour
// and, when something went wrong, rewards to claim. Here: the card a player sees, and the admin's tab.
static ImVec4 announcement_color(int color){
  static const ImVec4 colors[SOCIAL_ANNOUNCEMENT_COLORS]={{.35f,.65f,1,1},{.95f,.38f,.38f,1},{.42f,.88f,.48f,1},{1,.64f,.22f,1},{.74f,.54f,1,1}};
  return colors[color<0||color>=SOCIAL_ANNOUNCEMENT_COLORS?0:color];
}
static bool announcement_rewards(const social_announcement* a){return !a->removal&&(a->score>0||a->kills>0||a->minutes>0||a->vip||a->vip_items||a->partner||a->partner_coins>0||a->weekly_partner_halves>0||a->points>0||a->quest_points>0||a->stash>0||a->achievement[0]||a->decoration_count>0);}
// A removal (backend announcementRemoval): negative amounts, taken from every recipient when it is sent. A draft is one
// as soon as one of its amounts is negative.
static bool announcement_removal(const social_announcement* a){return a->removal||a->score<0||a->kills<0||a->minutes<0||a->points<0||a->quest_points<0||a->stash<0;}
// One reward: its icon and what it gives. They follow each other on a line and wrap. The icons are the
// game's own: a glyph of the icon font (the ones the statistics carry), or with glyph 0 the VIP diamond
// (medal < 0) or an achievement's medal of that tier.
static void announcement_reward(ImWchar icon,int medal,ImU32 color,const char* text,float* line_end,bool* first,rfx_batch* claim){
  if(claim&&claim->count<RFX_BATCH_ITEMS)claim->items[claim->count++]=(rfx_item){.glyph=icon,.medal=medal,.color=color};
  char glyph[5]="";ImVec2 icon_size={igGetTextLineHeight(),igGetTextLineHeight()},text_size;
  if(icon){emoji_utf8(icon,glyph);igCalcTextSize(&icon_size,glyph,NULL,false,-1);}
  igCalcTextSize(&text_size,text,NULL,false,-1);
  float width=icon_size.x+4+text_size.x+20;
  if(!*first){igSameLine(0,0);if(igGetCursorPosX()+width>*line_end)igNewLine();}
  *first=false;
  ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();
  ImDrawList_AddRectFilled(draw,(ImVec2){at.x,at.y},(ImVec2){at.x+width-8,at.y+igGetTextLineHeight()+8},(color&0x00ffffff)|0x26000000,6,0);
  if(icon)ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+6,at.y+4},color,glyph,NULL);
  else if(medal<0)draw_vip_badge((ImVec2){at.x+6,at.y+4},icon_size.y,false);
  else achievement_medal((ImVec2){at.x+6,at.y+4},icon_size.y,medal,false);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+6+icon_size.x+4,at.y+4},0xffffffff,text,NULL);
  igDummy((ImVec2){width,igGetTextLineHeight()+10});
}
static void announcement_reward_list(const social_snapshot* d,const social_announcement* a,rfx_batch* claim){
  char text[160];bool first=true;ImVec2 room;igGetContentRegionAvail(&room);float line_end=igGetCursorPosX()+room.x;
  // A removal's amounts are negative: the same labels with their + turned into a minus.
  #define REWARD_NUMBER(value,icon,color,key) if(value>0||value<0&&announcement_removal(a)){snprintf(text,sizeof(text),LocalizeText(key),value<0?-value:value);if(value<0&&text[0]=='+')text[0]='-';announcement_reward(icon,0,color,text,&line_end,&first,claim);}
  REWARD_NUMBER(a->score,0xe99e,0xff59d6ff,"TEXT_ANNOUNCE_REWARD_SCORE")   // as Best score
  REWARD_NUMBER(a->kills,0xeaeb,0xff6161f2,"TEXT_ANNOUNCE_REWARD_KILLS")   // as Total kills
  REWARD_NUMBER(a->minutes,0xe952,0xffffb059,"TEXT_ANNOUNCE_REWARD_TIME")  // as Total time played
  if(a->vip&&!a->vip_items)announcement_reward(0,-1,0xffffc864,LocalizeText("TEXT_ANNOUNCE_REWARD_VIP"),&line_end,&first,claim);
  for(int k=0;k<3;k++)if(a->vip_items&(1<<k))announcement_reward(0,-1,0xffffc864,gift_item_name(SOCIAL_ITEM_VIP7+k),&line_end,&first,claim);
  if(a->partner)announcement_reward(0xe972,0,0xfff0c040,LocalizeText("TEXT_ANNOUNCE_REWARD_PARTNER"),&line_end,&first,claim); // as the Partner Program tab
  if(a->partner_coins>0||a->weekly_partner_halves>0){
    int halves=2*a->partner_coins+a->weekly_partner_halves;
    char amount[24];snprintf(amount,sizeof(amount),"%d%s",halves/2,halves%2?".5":"");
    snprintf(text,sizeof(text),LocalizeText("WEB_ANNOUNCE_PARTNER_COINS"),amount);
    announcement_reward(0,2,0xfff0c040,text,&line_end,&first,claim);
  }
  REWARD_NUMBER(a->quest_points,0xe93b,0xffffd166,"TEXT_ANNOUNCE_REWARD_QUEST_POINTS") // as the Points tab of Rewards
  REWARD_NUMBER(a->points,0xe93a,0xff7ae06b,"TEXT_ANNOUNCE_REWARD_POINTS") // clan points: as the Clan Store
  REWARD_NUMBER(a->stash,0xe93a,0xff38a3ff,"TEXT_ANNOUNCE_REWARD_STASH")   // as the Clan Store
  #undef REWARD_NUMBER
  if(a->achievement[0]){const social_achievement_definition* definition=d?achievement_definition(d,a->achievement):NULL;
    snprintf(text,sizeof(text),LocalizeText("TEXT_ANNOUNCE_REWARD_ACHIEVEMENT"),definition?achievement_text(definition,false):a->achievement);
    announcement_reward(0,definition?definition->tier:0,0xffff8abd,text,&line_end,&first,claim);} // the achievement's own medal
  // Profile decorations and packs (decoration_studio.go), by name from the decoration catalog (decoration_fx.inc).
  for(int k=0;k<a->decoration_count;k++){const char* name=NULL;const dfx_item* x=dfx_item_by_id(a->decorations[k]);if(x)name=x->name;
    for(int i=0;i<dfx_cat.pack_count&&!name;i++)if(dfx_cat.packs[i].id==a->decorations[k])name=dfx_cat.packs[i].name;
    if(x)snprintf(text,sizeof(text),"%s",name);else if(name)snprintf(text,sizeof(text),"%s: %s",LocalizeLegacyText("Pack"),name);else snprintf(text,sizeof(text),"%s #%d",LocalizeLegacyText("Profile Decoration"),a->decorations[k]);
    announcement_reward(0xe90c,0,0xffffaadd,text,&line_end,&first,claim);}
}
static const char* announcement_audience(int audience){
  static const char* names[SOCIAL_ANNOUNCEMENT_AUDIENCES]={"TEXT_ANNOUNCE_ALL","TEXT_ANNOUNCE_SELECTED","TEXT_ANNOUNCE_CLAN_ADMINS","TEXT_ANNOUNCE_VIP","TEXT_ANNOUNCE_VERIFIED","TEXT_ANNOUNCE_UNVERIFIED","TEXT_ANNOUNCE_CLAN_OWNERS"};
  return LocalizeText(names[audience<0||audience>=SOCIAL_ANNOUNCEMENT_AUDIENCES?0:audience]);
}
// mode: 0 the player's own card (Claim, Dismiss), 1 the admin's list (who got it, Delete), 2 the preview of one being written.

static int unclaimed_reward_count(const social_snapshot* d){int count=0;for(size_t i=0;i<d->announcement_count;i++)if(d->announcements[i].mine&&!d->announcements[i].claimed&&announcement_rewards(&d->announcements[i]))count++;return count;}
static void notification_gift_badge(void){
 if(!unclaimed_reward_count(social_service_get(&service)))return;ImVec2 at;igGetItemRectMax(&at);float s=igGetFontSize(),y=at.y-igGetFrameHeight()-s*.3f+sinf((float)igGetTime()*3)*2,x=at.x-s*.4f;ImDrawList* d=igGetWindowDrawList();ImU32 c=0xff5fdcff;
 ImDrawList_AddRectFilled(d,(ImVec2){x,y+5},(ImVec2){x+s,y+s},c,2,0);ImDrawList_AddRectFilled(d,(ImVec2){x-2,y+2},(ImVec2){x+s+2,y+6},c,1,0);ImDrawList_AddLine(d,(ImVec2){x+s*.5f,y+2},(ImVec2){x+s*.5f,y+s},0xff3a3151,2);ImDrawList_AddCircle(d,(ImVec2){x+s*.3f,y},s*.22f,c,12,1.5f);ImDrawList_AddCircle(d,(ImVec2){x+s*.7f,y},s*.22f,c,12,1.5f);
}
static float reward_claim_position;
static void reward_scroll_hint(float target){
 if(target<0)return;ImVec2 window,size;igGetWindowPos(&window);igGetWindowSize(&size);char label[180];snprintf(label,sizeof(label),"%s##reward_below",LocalizeText("TEXT_REWARDS_BELOW"));float width=action_width(label)+24;ImVec2 cursor,at;igGetCursorScreenPos(&cursor);at=(ImVec2){window.x+(size.x-width)*.5f,window.y+size.y-igGetFrameHeight()-16+sinf((float)igGetTime()*4)*5};igSetCursorScreenPos(at);if(igButton(label,(ImVec2){width,0}))igSetScrollY_Float(fmaxf(0,target-size.y*.35f));float x=at.x+width-12,y=at.y+igGetFrameHeight()*.5f;ImDrawList_AddTriangleFilled(igGetWindowDrawList(),(ImVec2){x-4,y-2},(ImVec2){x+4,y-2},(ImVec2){x,y+3},0xffffffff);igSetCursorScreenPos(cursor);igDummy((ImVec2){0,0});
}
static bool announcement_translatable(const social_announcement* a){
  return a->mine&&a->sender_id!=99999&&(a->title[0]||a->text[0]);
}
static bool announcement_translation_new(const social_snapshot* d){
  if(ui_settings_seen("ANNOUNCEMENT_TRANSLATE"))return false;
  for(size_t i=0;i<d->announcement_count;i++)if(announcement_translatable(&d->announcements[i]))return true;
  return false;
}
static void announcement_card(const social_announcement* a,int mode){
  bool removal=announcement_removal(a);ImVec4 color=announcement_color(removal?1:a->color);bool rewards=announcement_rewards(a)&&!removal;
  igPushID_Int((int)a->id);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.09f+color.x*.07f,.10f+color.y*.07f,.12f+color.z*.07f,1});
  igPushStyleColor_Vec4(ImGuiCol_Border,(ImVec4){color.x,color.y,color.z,.85f});
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,10}));
  ui_social_begin_child("announcement",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  igPopStyleColor(1);
  // Claimed rewards fold to their header (C4): a click on it opens or folds it again. The server puts it away a day
  // after the claim.
  bool folds=mode==0&&rewards&&a->claimed;ImGuiStorage* storage=igGetStateStorage();ImGuiID open_key=igGetID_Str("open");
  bool collapsed=folds&&!ImGuiStorage_GetBool(storage,open_key,false);
  igPushTextWrapPos(0);
  igTextColored(color,"%s%s",folds?(collapsed?"+ ":"- "):"",a->title[0]?a->title:LocalizeText("TEXT_ANNOUNCE_HEADER"));
  if(folds){if(igIsItemHovered(0)){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_ANNOUNCE_FOLD_TIP"));}if(igIsItemClicked(0))ImGuiStorage_SetBool(storage,open_key,collapsed);}
  if(!collapsed){if(removal)igTextColored(color,"%s",a->text);else igTextUnformatted(a->text,NULL);}
  igPopTextWrapPos();
  if(mode==0&&!collapsed&&announcement_translatable(a)){
    char source[sizeof(a->title)+sizeof(a->text)+1];
    snprintf(source,sizeof(source),"%s%s%s",a->title,a->title[0]&&a->text[0]?"\n\n":"",a->text);
    notice_translation(social_service_get(&service),a->id,source,"","ANNOUNCEMENT_TRANSLATE",(link_source){0});
  }
  rfx_batch claim_fx={0};
  if((rewards||removal)&&!collapsed){
    igTextColored(removal?color:(ImVec4){1,.84f,.35f,1},"%s",LocalizeText(removal?"TEXT_ANNOUNCE_REMOVED":"TEXT_ANNOUNCE_REWARDS"));
    announcement_reward_list(social_service_get(&service),a,mode==0&&rewards&&!a->claimed&&reward_fx_enabled()?&claim_fx:NULL);
  }
  if(mode==1){char sent[200];snprintf(sent,sizeof(sent),LocalizeText("TEXT_ANNOUNCE_SENT_TO"),announcement_audience(a->audience),a->recipients,a->claims);igTextDisabled("%s",sent);}
  if(mode!=2){
    igAlignTextToFramePadding();char stamp[32];date_text(a->created_at,stamp,sizeof(stamp));igTextDisabled("%s",stamp);
    if(mode==0){
      const char* claim=LocalizeText(a->claimed?"TEXT_ANNOUNCE_CLAIMED":"TEXT_ANNOUNCE_CLAIM");const char* dismiss=LocalizeText("TEXT_ANNOUNCE_DISMISS");
      float width=action_width(dismiss)+(rewards?action_width(claim)+igGetStyle()->ItemSpacing.x:0);
      igSameLine(0,-1);ImVec2 room;igGetContentRegionAvail(&room);if(room.x>width)igSetCursorPosX(igGetCursorPosX()+room.x-width);
      if(rewards){
        igBeginDisabled(a->claimed);
        if(colored_action(LocalizeLabel(a->claimed?"TEXT_ANNOUNCE_CLAIMED":"TEXT_ANNOUNCE_CLAIM"),true)&&
            run((social_command){.action=SOCIAL_CLAIM_ANNOUNCEMENT,.item_id=a->id}))reward_fx_mail_sent(a->id,&claim_fx);
        igEndDisabled();
        if(!a->claimed){ImVec2 at;igGetItemRectMin(&at);reward_claim_position=at.y;}
        igSameLine(0,-1);
      }
      // Rewards still waiting are not thrown away by accident: they are claimed first.
      igBeginDisabled(rewards&&!a->claimed);
      if(igButton(LocalizeLabel("TEXT_ANNOUNCE_DISMISS"),(ImVec2){0,0}))run((social_command){.action=SOCIAL_DISMISS_ANNOUNCEMENT,.item_id=a->id});
      igEndDisabled();
      if(rewards&&!a->claimed&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_ANNOUNCE_CLAIM_FIRST"));
    }else if(!a->weekly_partner_halves){
      const char* remove=LocalizeText("TEXT_ANNOUNCE_DELETE");
      bool show_undo=a->sender_id&&a->sender_id!=99999&&!a->undone;
      bool undo_new=show_undo&&a->undoable&&announcement_undo_badge_frame!=igGetFrameCount()&&!ui_settings_seen("ANNOUNCE_UNDO");
      float width=action_width(remove);
      if(show_undo)width+=action_width(LocalizeText("TEXT_ANNOUNCE_UNDO"))+8+(undo_new?ui_settings_new_bubble_width()+6:0);
      if(a->undone)width+=action_width(LocalizeText("TEXT_ANNOUNCE_UNDONE"))+8;
      igSameLine(0,-1);ImVec2 room;igGetContentRegionAvail(&room);if(room.x>width)igSetCursorPosX(igGetCursorPosX()+room.x-width);
      if(colored_action(LocalizeLabel("TEXT_ANNOUNCE_DELETE"),false))igOpenPopup_Str("##delete_announcement",0);
      if(igBeginPopup("##delete_announcement",0)){
        igTextUnformatted(LocalizeText("TEXT_ANNOUNCE_DELETE_CONFIRM"),NULL);
        if(colored_action(LocalizeLabel("TEXT_ANNOUNCE_DELETE"),false)){run((social_command){.action=SOCIAL_DELETE_ANNOUNCEMENT,.item_id=a->id});igCloseCurrentPopup();}
        igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
        igEndPopup();
      }
      if(show_undo){
        igSameLine(0,8);
        igBeginDisabled(!a->undoable);
        if(colored_action(LocalizeLabel("TEXT_ANNOUNCE_UNDO"),false))igOpenPopup_Str("##undo_announcement",0);
        igEndDisabled();
        if(!a->undoable&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_ANNOUNCE_UNDO_UNAVAILABLE"));
        if(undo_new&&igIsItemVisible()){item_new_bubble("ANNOUNCE_UNDO");announcement_undo_badge_frame=igGetFrameCount();}
        if(ui_glow_popup_begin("##undo_announcement",0)){
          ui_settings_mark_seen("ANNOUNCE_UNDO");
          const char* confirm=a->removal?"TEXT_ANNOUNCE_UNDO_REMOVAL":"TEXT_ANNOUNCE_UNDO_CONFIRM";
          ui_glow_popup_text(LocalizeText(confirm),announcement_color(1));
          ui_glow_popup_text(a->title,igGetStyle()->Colors[ImGuiCol_Text]);
          int choice=ui_glow_popup_buttons(GLOW_KEY("TEXT_ANNOUNCE_UNDO"),2,a->undoable,GLOW_KEY("TEXT_CANCEL_19766ED6"));
          if(choice==1)run((social_command){.action=SOCIAL_UNDO_ANNOUNCEMENT,.item_id=a->id,.confirm_all=true});
          if(choice||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
          ui_glow_popup_end();
        }
      }else if(a->undone){
        igSameLine(0,8);igTextDisabled("%s",LocalizeText("TEXT_ANNOUNCE_UNDONE"));
      }
    }
  }
  igEndChild();igPopStyleVar(1);igPopStyleColor(1);igPopID();
}
// The viewer's own announcements still waiting for them: unclaimed rewards, or one not put away yet.
static int announcements_waiting(const social_snapshot* d){
  int n=0;for(size_t i=0;i<d->announcement_count;i++){const social_announcement* a=&d->announcements[i];if(a->mine&&!(announcement_rewards(a)&&a->claimed))n++;}
  return n;
}
static bool announcements_mine(const social_snapshot* d){
  bool any=false;for(size_t i=0;i<d->announcement_count;i++)if(d->announcements[i].mine){reward_claim_position=-1;announcement_card(&d->announcements[i],0);ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);if(reward_claim_position>pos.y+size.y-24&&announcement_reward_below<0)announcement_reward_below=reward_claim_position-pos.y+igGetScrollY();any=true;}
  return any;
}
// The admin's tab: write one, see it as the players will, send it; below, the ones sent so far.
// The notices sent, grouped by when (newest first): Today, Yesterday, each day of the week before, then one group a
// month; notices whose rewards everyone took (completed) in a Completed group at the end. Each group's header says how
// many it holds and how many still have rewards to claim; only Today starts open, and a closed group is not drawn.
// "Only unclaimed" leaves out the notices with nothing to claim; Jump to date opens one group and scrolls to it.
static int announcement_group(time_t created,time_t now,char* label,size_t size){
  struct tm day=*localtime(&created),today=*localtime(&now);
  struct tm start=today;start.tm_hour=start.tm_min=start.tm_sec=0;time_t midnight=mktime(&start);
  int days=created>=midnight?0:(int)((midnight-created)/86400)+1;
  if(days==0){snprintf(label,size,"%s",LocalizeText("TEXT_TODAY_2B065C7C"));return 0;}
  if(days==1){snprintf(label,size,"%s",LocalizeText("TEXT_YESTERDAY"));return 1;}
  if(days<7){strftime(label,size,"%d.%m.%Y",&day);return days;}
  char key[24];snprintf(key,sizeof(key),"TEXT_MONTH_%d",day.tm_mon+1);snprintf(label,size,"%s %d",LocalizeText(key),day.tm_year+1900);
  return 100+(today.tm_year-day.tm_year)*12+today.tm_mon-day.tm_mon;}
static void announcement_groups(const social_snapshot* d){
  static bool only_open;static int open_groups[64],open_count=-1,jump_group=-1;
  if(open_count<0){open_groups[0]=0;open_count=1;}
  #define GROUP_COMPLETED 100000
  time_t now=time(NULL);
  // The groups there are, in order, with their counts.
  int keys[64];char labels[64][48];int counts[64],waiting[64],groups=0;
  for(int pass=0;pass<2;pass++)for(size_t i=0;i<d->announcement_count;i++){const social_announcement* a=&d->announcements[i];
    if(pass==0&&a->completed||pass==1&&!a->completed)continue;
    char label[48];int key=a->completed?GROUP_COMPLETED:announcement_group(a->created_at,now,label,sizeof(label));if(a->completed)snprintf(label,sizeof(label),"%s",LocalizeText("TEXT_ANNOUNCE_COMPLETED"));
    int g=0;while(g<groups&&keys[g]!=key)g++;if(g==groups){if(groups==64)continue;keys[g]=key;snprintf(labels[g],sizeof(labels[g]),"%s",label);counts[g]=waiting[g]=0;groups++;}
    counts[g]++;if(announcement_rewards(a)&&!a->completed)waiting[g]++;}
  // Added to the list later: each control has its New bubble (and the Announcements page its parent one).
  if(igCheckbox(LocalizeLabel("TEXT_ANNOUNCE_ONLY_OPEN"),&only_open))ui_settings_mark_seen("ANNOUNCE_ONLY_OPEN");item_new_bubble("ANNOUNCE_ONLY_OPEN");
  igSameLine(0,ui_settings_seen("ANNOUNCE_ONLY_OPEN")?16:16+ui_settings_new_bubble_width());igSetNextItemWidth(220);
  bool jump_open=igBeginCombo("##announce_jump",LocalizeText("TEXT_ANNOUNCE_JUMP"),0);if(!jump_open)item_new_bubble("ANNOUNCE_JUMP");
  if(jump_open){ui_settings_mark_seen("ANNOUNCE_JUMP");for(int g=0;g<groups;g++){char item[96];snprintf(item,sizeof(item),"%s (%d)##jump_%d",labels[g],counts[g],g);if(igSelectable_Bool(item,false,0,(ImVec2){0,0})){jump_group=keys[g];bool there=false;for(int k=0;k<open_count;k++)there|=open_groups[k]==keys[g];if(!there&&open_count<64)open_groups[open_count++]=keys[g];}}igEndCombo();}
  igSameLine(0,ui_settings_seen("ANNOUNCE_JUMP")?8:8+ui_settings_new_bubble_width());if(igButton(LocalizeLabel("TEXT_ANNOUNCE_COLLAPSE_ALL"),(ImVec2){0,0})){open_count=0;ui_settings_mark_seen("ANNOUNCE_COLLAPSE_ALL");}item_new_bubble("ANNOUNCE_COLLAPSE_ALL");
  for(int g=0;g<groups;g++){
    if(only_open&&!waiting[g])continue;
    bool open=false;for(int k=0;k<open_count;k++)open|=open_groups[k]==keys[g];
    char header[160];snprintf(header,sizeof(header),LocalizeText("TEXT_ANNOUNCE_GROUP"),labels[g],counts[g],waiting[g]);
    char id[176];snprintf(id,sizeof(id),"%s###announce_group_%d",header,keys[g]);
    igSetNextItemOpen(open,ImGuiCond_Always);
    if(jump_group==keys[g]){igSetScrollHereY(0);jump_group=-1;}
    bool shown=igCollapsingHeader_TreeNodeFlags(id,0);
    if(shown!=open){if(shown){if(open_count<64)open_groups[open_count++]=keys[g];}else{for(int k=0;k<open_count;k++)if(open_groups[k]==keys[g]){open_groups[k]=open_groups[--open_count];break;}}}
    if(!shown)continue;
    for(size_t i=0;i<d->announcement_count;i++){const social_announcement* a=&d->announcements[i];char label[48];
      int key=a->completed?GROUP_COMPLETED:announcement_group(a->created_at,now,label,sizeof(label));if(key!=keys[g])continue;
      if(only_open&&(!announcement_rewards(a)||a->completed))continue;
      announcement_card(a,1);}}
  #undef GROUP_COMPLETED
}
static void announcements_admin(const social_snapshot* d){
  static social_announcement draft;static char handles[SOCIAL_TEXT];static unsigned reward_types;static bool sending,round_zero=true;static uint64_t send_revision;static char send_error[256];
  if(sending&&service.announcement_feedback_revision!=send_revision){sending=false;if(service.announcement_feedback_error)snprintf(send_error,sizeof(send_error),"%s",service.announcement_feedback);else{memset(&draft,0,sizeof(draft));handles[0]=0;reward_types=0;send_error[0]=0;}}
  ui_social_begin_child("##announcements_admin",(ImVec2){0,0},0,0);
  igBeginDisabled(sending);
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_ANNOUNCE_HINT"));igPopTextWrapPos();
  #define ANNOUNCE_ROW(key) igTextUnformatted(LocalizeText(key),NULL);igSetNextItemWidth(-1)
  ANNOUNCE_ROW("TEXT_ANNOUNCE_TO");
  if(igBeginCombo("##audience",announcement_audience(draft.audience),0)){for(int i=0;i<SOCIAL_ANNOUNCEMENT_AUDIENCES;i++)if(igSelectable_Bool(announcement_audience(i),draft.audience==i,0,(ImVec2){0,0}))draft.audience=i;igEndCombo();}
  if(draft.audience==1){ANNOUNCE_ROW("TEXT_ANNOUNCE_PLAYERS");static double changed_at;static char searched[SOCIAL_TEXT];
   if(igInputTextWithHint("##handles",LocalizeText("TEXT_ANNOUNCE_PLAYERS_HINT"),handles,sizeof(handles),0,NULL,NULL)){send_error[0]=0;changed_at=igGetTime();snprintf(searched,sizeof(searched),"%s",handles);}
   char* query=handles+strlen(handles);while(query>handles&&query[-1]!=','&&!isspace((unsigned char)query[-1]))query--;const char* match=*query=='@'?query+1:query;
   if(*match&&igGetTime()-changed_at>=1&&!strcmp(searched,handles)){int matches=0;for(size_t i=0;i<d->user_count&&matches<10;i++){const social_profile* p=&d->users[i];if(p->id==99999||(!contains_case_insensitive(p->handle,match)&&!contains_case_insensitive(p->name,match)))continue;char label[140];snprintf(label,sizeof(label),"@%s  %s###reward_target_%u",p->handle,p->name,p->id);if(igSelectable_Bool(label,false,0,(ImVec2){0,0})){snprintf(query,sizeof(handles)-(size_t)(query-handles),"@%s, ",p->handle);searched[0]=0;break;}matches++;}if(!matches)igTextDisabled("%s",LocalizeText("TEXT_REWARD_PLAYER_NONE"));}
  }
  ANNOUNCE_ROW("TEXT_ANNOUNCE_COLOR");
  {static const char* names[SOCIAL_ANNOUNCEMENT_COLORS]={"TEXT_ANNOUNCE_BLUE","TEXT_ANNOUNCE_RED","TEXT_ANNOUNCE_GREEN","TEXT_ANNOUNCE_ORANGE","TEXT_ANNOUNCE_PURPLE"};
    igPushStyleColor_Vec4(ImGuiCol_Text,announcement_color(draft.color));bool open=igBeginCombo("##color",LocalizeText(names[draft.color]),0);igPopStyleColor(1);
    if(open){for(int i=0;i<SOCIAL_ANNOUNCEMENT_COLORS;i++){igPushStyleColor_Vec4(ImGuiCol_Text,announcement_color(i));if(igSelectable_Bool(LocalizeText(names[i]),draft.color==i,0,(ImVec2){0,0}))draft.color=i;igPopStyleColor(1);}igEndCombo();}}
  ANNOUNCE_ROW("TEXT_ANNOUNCE_HEADER");igInputText("##title",draft.title,sizeof(draft.title),0,NULL,NULL);
  ANNOUNCE_ROW("TEXT_ANNOUNCE_TEXT");igInputTextMultiline("##text",draft.text,sizeof(draft.text),(ImVec2){-1,igGetTextLineHeight()*4+8},0,NULL,NULL);
  igSeparatorText(LocalizeText("TEXT_ANNOUNCE_REWARDS_HEADING"));
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_ANNOUNCE_REWARDS_HINT"));igTextDisabled("%s",LocalizeText("TEXT_ANNOUNCE_REMOVAL_HINT"));igPopTextWrapPos();
  // Removals (negative amounts), added later: Round to zero keeps a player's totals and balances from going below 0.
  if(igCheckbox(LocalizeLabel("TEXT_ANNOUNCE_ROUND_ZERO"),&round_zero))ui_settings_mark_seen("ANNOUNCE_ROUND_ZERO");
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_ANNOUNCE_ROUND_ZERO_TIP"));item_new_bubble("ANNOUNCE_ROUND_ZERO");
  const social_profile* sender=social_get_profile(d,d->self_id);
  if(!sender||sender->community_role<3){reward_types&=~(1u<<4);draft.partner=false;}
  if(draft.audience!=SOCIAL_ANNOUNCEMENT_CLAN_OWNERS){reward_types&=~(1u<<6);draft.stash=0;}
  static const char* reward_labels[]={"TEXT_ANNOUNCE_SCORE","TEXT_ANNOUNCE_KILLS","TEXT_ANNOUNCE_TIME","TEXT_GIFT_ITEM_VIP7","TEXT_ANNOUNCE_PARTNER_GIFT","TEXT_ANNOUNCE_POINTS","TEXT_ANNOUNCE_STASH","TEXT_ANNOUNCE_ACHIEVEMENT","TEXT_ANNOUNCE_QUEST_POINTS","TEXT_GIFT_ITEM_VIP30","TEXT_GIFT_ITEM_VIP_PERMANENT"};
  static const int vip_bits[]={0,0,0,1,0,0,0,0,0,2,4};
  {ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_ANNOUNCE_ADD_REWARD")))*.5f));}
  if(igButton(LocalizeLabel("TEXT_ANNOUNCE_ADD_REWARD"),(ImVec2){0,0}))igOpenPopup_Str("##add_reward",0);
  const char* reward_discovery=announcement_vip_discovery();
  if(!reward_discovery&&!ui_settings_seen("TEXT_ANNOUNCE_QUEST_POINTS")&&!(reward_types&(1u<<8)))reward_discovery="TEXT_ANNOUNCE_QUEST_POINTS";
  if(reward_discovery)item_new_bubble(reward_discovery);
  if(igBeginPopup("##add_reward",0)){
    ui_settings_mark_seen("TEXT_ANNOUNCE_QUEST_POINTS");
    for(int i=0;i<11;i++)if(!(reward_types&(1u<<i))&&(i!=4||(sender&&sender->community_role>=3))&&(i!=6||draft.audience==SOCIAL_ANNOUNCEMENT_CLAN_OWNERS)){
      const char* vip_key=i==3?announcement_vip_keys[0]:i>=9?announcement_vip_keys[i-8]:NULL;
      const char* label=LocalizeText(reward_labels[i]);
      bool vip_new=vip_key&&!ui_settings_seen(vip_key);
      ImVec2 size={0,0};
      if(vip_new){igCalcTextSize(&size,label,NULL,false,-1);size.x+=4;size.y=0;}
      if(igSelectable_Bool(label,false,0,size)){
        reward_types|=1u<<i;
        draft.vip_items|=vip_bits[i];
        if(vip_key)ui_settings_mark_seen(vip_key);
        switch(i){case 0:draft.score=1000;break;case 1:draft.kills=1;break;case 2:draft.minutes=10;break;case 4:draft.partner=true;break;case 5:draft.points=1;break;case 6:draft.stash=1;break;case 8:draft.quest_points=1;break;}
      }
      if(vip_new){
        item_new_bubble(vip_key);
        igSameLine(0,6);igDummy((ImVec2){ui_settings_new_bubble_width(),0});
      }
    }igEndPopup();
  }
  for(int reward=0;reward<11;reward++)if(reward_types&(1u<<reward)){
    igPushID_Int(reward);igSpacing();
    igTextUnformatted(LocalizeText(reward_labels[reward]),NULL);igSameLine(0,12);
    if(igButton(LocalizeLabel("TEXT_ANNOUNCE_REMOVE_REWARD"),(ImVec2){0,0})){
      reward_types&=~(1u<<reward);
      draft.vip_items&=~vip_bits[reward];
      switch(reward){case 0:draft.score=0;break;case 1:draft.kills=0;break;case 2:draft.minutes=0;break;case 4:draft.partner=false;break;case 5:draft.points=0;break;case 6:draft.stash=0;break;case 7:draft.achievement[0]=0;break;case 8:draft.quest_points=0;break;}
      igPopID();continue;
    }
    igSetNextItemWidth(-1);
    switch(reward){
      case 0:igInputInt("##score",&draft.score,1000,10000,0);break;
      case 1:igInputInt("##kills",&draft.kills,1,10,0);break;
      case 2:igInputInt("##minutes",&draft.minutes,10,60,0);break;
      case 3:case 4:case 9:case 10:break;
      case 5:igInputInt("##points",&draft.points,1,10,0);break;
      case 6:igInputInt("##stash",&draft.stash,1,10,0);break;
      case 8:igInputInt("##quest_points",&draft.quest_points,1,10,0);break;
      case 7:
  {const social_achievement_definition* chosen=draft.achievement[0]?achievement_definition(d,draft.achievement):NULL;if(!chosen)draft.achievement[0]=0;
    if(igBeginCombo("##achievement",chosen?achievement_text(chosen,false):LocalizeText("TEXT_ANNOUNCE_NO_ACHIEVEMENT"),0)){
      if(igSelectable_Bool(LocalizeText("TEXT_ANNOUNCE_NO_ACHIEVEMENT"),!chosen,0,(ImVec2){0,0}))draft.achievement[0]=0;
      for(size_t i=0;i<d->achievement_catalog_count;i++){igPushID_Int((int)i);if(igSelectable_Bool(achievement_text(&d->achievement_catalog[i],false),chosen==&d->achievement_catalog[i],0,(ImVec2){0,0}))snprintf(draft.achievement,sizeof(draft.achievement),"%s",d->achievement_catalog[i].id);igPopID();}
      igEndCombo();}}
      break;
    }igPopID();
  }
  #undef ANNOUNCE_ROW
  // Decorations and packs (developers, backend announcements.go): one of each to every player who claims; a pack gives
  // all of its decorations. Added after the composer: its own New bubble (ANNOUNCE_DECORATIONS).
  if(sender&&sender->community_role>=3){
    igSeparatorText(LocalizeLegacyText("Decorations (developers)"));dfx_sync(d->decoration_revision,false);
    static int pick;const char* picked=LocalizeLegacyText("Choose a decoration or pack");char label[220];
    for(int i=0;i<dfx_cat.pack_count;i++)if(dfx_cat.packs[i].id==pick)picked=dfx_cat.packs[i].name;
    {const dfx_item* x=dfx_item_by_id(pick);if(x)picked=x->name;}
    igSetNextItemWidth(280);
    if(igBeginCombo("##announce_decoration",picked,ImGuiComboFlags_HeightLarge)){
      for(int i=0;i<dfx_cat.pack_count;i++){snprintf(label,sizeof(label),"%s: %s##p%d",LocalizeLegacyText("Pack"),dfx_cat.packs[i].name,dfx_cat.packs[i].id);if(igSelectable_Bool(label,pick==dfx_cat.packs[i].id,0,(ImVec2){0,0}))pick=dfx_cat.packs[i].id;}
      for(int i=0;i<dfx_cat.item_count;i++){const dfx_item* x=&dfx_cat.items[i];snprintf(label,sizeof(label),"%s: %s%s##d%d",decoration_category(x->category),x->name,x->available?"":"  (unlisted)",x->id);if(igSelectable_Bool(label,pick==x->id,0,(ImVec2){0,0}))pick=x->id;}
      igEndCombo();}
    igSameLine(0,8);igBeginDisabled(!pick||draft.decoration_count>=8);
    if(igButton(LocalizeLegacyText("Attach"),(ImVec2){0,0})){ui_settings_mark_seen("ANNOUNCE_DECORATIONS");bool have=false;for(int k=0;k<draft.decoration_count;k++)have|=draft.decorations[k]==pick;if(!have)draft.decorations[draft.decoration_count++]=pick;}
    igEndDisabled();item_new_bubble("ANNOUNCE_DECORATIONS");
    for(int k=0;k<draft.decoration_count;k++){igPushID_Int(9000+k);const dfx_item* x=dfx_item_by_id(draft.decorations[k]);const char* name=x?x->name:NULL;
      for(int i=0;i<dfx_cat.pack_count&&!name;i++)if(dfx_cat.packs[i].id==draft.decorations[k])name=dfx_cat.packs[i].name;
      igBulletText("%s",name?name:"?");igSameLine(0,8);if(igSmallButton(LocalizeLegacyText("Remove"))){memmove(&draft.decorations[k],&draft.decorations[k+1],sizeof(int)*(size_t)(draft.decoration_count-k-1));draft.decoration_count--;igPopID();break;}igPopID();}
  }else draft.decoration_count=0;
  // Negative amounts make a removal; each is kept within its limit either way.
  #define ANNOUNCE_CLAMP(v,m) v=v<-(m)?-(m):v>(m)?(m):v
  ANNOUNCE_CLAMP(draft.score,10000000);ANNOUNCE_CLAMP(draft.kills,100000);ANNOUNCE_CLAMP(draft.minutes,100000);ANNOUNCE_CLAMP(draft.points,100000);ANNOUNCE_CLAMP(draft.stash,100000);ANNOUNCE_CLAMP(draft.quest_points,100000);
  #undef ANNOUNCE_CLAMP
  bool removal=announcement_removal(&draft),mixed=removal&&(draft.decoration_count>0||draft.score>0||draft.kills>0||draft.minutes>0||draft.points>0||draft.stash>0||draft.quest_points>0||draft.vip_items||draft.partner||draft.achievement[0]);
  igSeparatorText(LocalizeText("TEXT_ANNOUNCE_PREVIEW"));
  if(send_error[0])igTextColored((ImVec4){1,.35f,.35f,1},"%s",send_error);
  announcement_card(&draft,2);
  if(mixed)igTextColored((ImVec4){1,.35f,.35f,1},"%s",LocalizeText("TEXT_ANNOUNCE_REMOVAL_MIXED"));
  bool complete=!mixed&&(!(reward_types&(1u<<7))||draft.achievement[0])&&draft.title[0]&&draft.text[0]&&!strchr(draft.title,';')&&(draft.audience!=1||handles[0]);
  {ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_ANNOUNCE_SEND")))*.5f));}
  igBeginDisabled(!complete||sending);if(colored_action(LocalizeLabel("TEXT_ANNOUNCE_SEND"),true))igOpenPopup_Str("##send_announcement",0);igEndDisabled();
  if(strchr(draft.title,';')){igSameLine(0,-1);igTextColored((ImVec4){1,.45f,.45f,1},"%s",LocalizeText("TEXT_ANNOUNCE_NO_SEMICOLON"));}
  bool everyone=draft.audience==0;
  igSetNextWindowSize((ImVec2){480,0},ImGuiCond_Appearing);
  if(ui_glow_popup_begin("##send_announcement",0)){
    char question[200];snprintf(question,sizeof(question),LocalizeText("TEXT_ANNOUNCE_SEND_CONFIRM"),announcement_audience(draft.audience));
    ui_glow_popup_text(question,everyone?announcement_color(1):igGetStyle()->Colors[ImGuiCol_Text]);
    if(everyone)announcement_card(&draft,2);
    if(removal)ui_glow_popup_text(LocalizeText("TEXT_ANNOUNCE_SEND_REMOVAL"),announcement_color(1));
    else if(announcement_rewards(&draft))ui_glow_popup_text(LocalizeText("TEXT_ANNOUNCE_SEND_REWARDS"),(ImVec4){1,.84f,.35f,1});
    if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();
    if(igIsWindowAppearing())igSetItemDefaultFocus();
    igSameLine(0,8);
    igBeginDisabled(!complete||sending);
    const char* send_key=everyone?"TEXT_ANNOUNCE_SEND_ALL":"TEXT_ANNOUNCE_SEND";
    if(colored_action(LocalizeLabel(send_key),!everyone)){
      // The handles go before the header, which is the last part and may hold anything but a semicolon.
      char names[SOCIAL_TEXT];snprintf(names,sizeof(names),"%s",draft.audience==1?handles:"");for(char* c=names;*c;c++)if(*c==';')*c=' ';
      char code[SOCIAL_TEXT+200];snprintf(code,sizeof(code),"%d;%d;%d;%d;%d;%d;%d;%d;%s;%s;%s",draft.audience,removal?1:draft.color,draft.score,draft.kills,draft.minutes,(draft.vip_items<<3)|(draft.partner?2:0)|(removal&&!round_zero?4:0),draft.points,draft.stash,draft.achievement,names,draft.title);
      char attached[96]="";for(int k=0;k<draft.decoration_count;k++){size_t n=strlen(attached);snprintf(attached+n,sizeof(attached)-n,"%s%d",k?",":"",draft.decorations[k]);}
      send_revision=service.announcement_feedback_revision;if(run((social_command){.action=SOCIAL_SEND_ANNOUNCEMENT,.text=draft.text,.code=code,.duration_seconds=draft.quest_points,.confirm_all=everyone,.asset=attached[0]?attached:NULL})){sending=true;send_error[0]=0;}
      igCloseCurrentPopup();
    }
    igEndDisabled();
    if(igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
    ui_glow_popup_end();
  }
  igEndDisabled();
  igSeparatorText(LocalizeText("TEXT_ANNOUNCE_SENT_HEADING"));
  if(announcement_undo_discovery(d)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);
    ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-8,lo.y,hi.y-lo.y,"ANNOUNCE_UNDO");}
  if(!d->announcement_count)igTextDisabled("%s",LocalizeText("TEXT_ANNOUNCE_NONE_SENT"));
  else announcement_groups(d);
  igEndChild();
}
