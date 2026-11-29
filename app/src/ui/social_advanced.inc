// Additional social pages use the same primitives and native service as Social.
static bool account_suspended(const social_profile* p){return p&&(p->ban_until==(time_t)-1||p->ban_until>time(NULL));}
static int pending_skins(const social_snapshot* d){int n=0;for(size_t i=0;i<d->submission_count;i++)if(!d->submissions[i].status)n++;return n;}
// Duplicates Match (Active Submissions, user 2026-11-16): how alike two skin codes are, 0 to 100, by how few edits
// turn one into the other: putting in, taking out or changing one part costs 1 (changing it to a near shade less),
// out of the longer code's length. "aaabbbcccddd---" and "aaabbcccddd---" are one part apart (92%: the trailing "---" counts once). Where a skin
// starts matters (its head comes first), so "aaa---zzz" and "zzzaaa---" are different skins. A repeated last
// colour counts once ("...fffff" is "...f"), as the server's duplicate check (backend skin_usage.go skinCodeKey).
#define SIMILAR_TOP 10
static int skin_rgb(game_data* g,const char* code,vec3s* out,int capacity){int n=0;for(const char* c=code;*c&&n<capacity;c++){int id=get_cg_id(g,*c);if(id>=0&&id<NUM_COLOR_GROUPS)out[n++]=g->cg_colors[id];}while(n>1&&!memcmp(&out[n-1],&out[n-2],sizeof(vec3s)))n--;return n;}
static int skin_similarity(game_data* g,const char* a,const char* b){
  static vec3s ca[MAX_SKIN_CODE_LEN],cb[MAX_SKIN_CODE_LEN];static float row[MAX_SKIN_CODE_LEN+1],next[MAX_SKIN_CODE_LEN+1];
  int na=skin_rgb(g,a,ca,MAX_SKIN_CODE_LEN),nb=skin_rgb(g,b,cb,MAX_SKIN_CODE_LEN);if(!na||!nb)return 0;
  for(int j=0;j<=nb;j++)row[j]=(float)j;
  for(int i=1;i<=na;i++){next[0]=(float)i;
    for(int j=1;j<=nb;j++){vec3s x=ca[i-1],y=cb[j-1];float dr=x.x-y.x,dg=x.y-y.y,db=x.z-y.z,change=fminf(1,sqrtf(dr*dr+dg*dg+db*db)/.45f);
      next[j]=fminf(fminf(row[j]+1,next[j-1]+1),row[j-1]+change);}
    memcpy(row,next,sizeof(float)*(nb+1));}
  int longer=na>nb?na:nb;return (int)lroundf(fmaxf(0,1-row[nb]/longer)*100);
}
// A submission's most similar skins (public ones and other submissions waiting), worked out once and kept until the
// repository or the queue changes.
typedef struct similar_skin {int percent;bool public_skin;social_id id;char name[64],code[MAX_SKIN_CODE_LEN+1];} similar_skin;
typedef struct similar_cache {social_id submission;uint64_t signature;bool open;int count;similar_skin top[SIMILAR_TOP];} similar_cache;
static similar_cache similar_caches[64];
static uint64_t similar_signature(const social_snapshot* d){uint64_t sum=d->skin_count*1000003u+d->submission_count;for(size_t i=0;i<d->skin_count;i++)sum=sum*31+d->skins[i].id;for(size_t i=0;i<d->submission_count;i++)sum=sum*37+d->submissions[i].id*2+(d->submissions[i].status==0);return sum;}
static similar_cache* similar_for(game_data* g,const social_snapshot* d,const social_submission* s){
  similar_cache* slot=NULL;for(size_t i=0;i<64;i++)if(similar_caches[i].submission==s->id){slot=&similar_caches[i];break;}
  if(!slot){for(size_t i=0;i<64&&!slot;i++)if(!similar_caches[i].submission)slot=&similar_caches[i];if(!slot)slot=&similar_caches[s->id%64];*slot=(similar_cache){.submission=s->id};}
  uint64_t signature=similar_signature(d);if(slot->signature==signature&&slot->count>=0&&slot->signature)return slot;
  bool open=slot->open;*slot=(similar_cache){.submission=s->id,.signature=signature,.open=open};
  similar_skin found;
  #define SIMILAR_ADD(pct,pub,sid,sname,scode) do{found=(similar_skin){.percent=(pct),.public_skin=(pub),.id=(sid)};snprintf(found.name,sizeof(found.name),"%s",(sname));snprintf(found.code,sizeof(found.code),"%s",(scode));\
    int at=slot->count<SIMILAR_TOP?slot->count++:SIMILAR_TOP-1;if(at==SIMILAR_TOP-1&&slot->count==SIMILAR_TOP&&slot->top[at].percent>=found.percent)break;slot->top[at]=found;\
    while(at>0&&slot->top[at-1].percent<slot->top[at].percent){similar_skin t=slot->top[at-1];slot->top[at-1]=slot->top[at];slot->top[at]=t;at--;}}while(0)
  for(size_t i=0;i<d->skin_count;i++)SIMILAR_ADD(skin_similarity(g,s->code,d->skins[i].code),true,d->skins[i].id,d->skins[i].name,d->skins[i].code);
  for(size_t i=0;i<d->submission_count;i++){const social_submission* o=&d->submissions[i];if(o->id==s->id||o->status)continue;SIMILAR_ADD(skin_similarity(g,s->code,o->code),false,o->id,o->name,o->code);}
  #undef SIMILAR_ADD
  return slot;
}
// Compare Skins (from Active Submissions): one skin on top, compared with every skin below it, most alike first.
// The skins are either the repository's or codes typed in; Compare on any of them puts it on top.
static bool compare_open;
#define COMPARE_CODES 16
static int compare_mode;static social_id compare_top;static char compare_codes[COMPARE_CODES][MAX_SKIN_CODE_LEN+1];static int compare_code_count=2;
static void compare_percent(int pct){igTextColored(pct>=90?(ImVec4){1,.35f,.35f,1}:pct>=70?(ImVec4){1,.7f,.3f,1}:(ImVec4){.45f,.9f,.5f,1},"%d%%",pct);}
static void compare_skins_window(tenv* env,const social_snapshot* d){social_service_want(&service,SOCIAL_WANT_SKINS);
  if(!compare_open)return;
  igSetNextWindowSize((ImVec2){760,620},ImGuiCond_FirstUseEver);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));bool visible=begin_auxiliary(LocalizeLabel("TEXT_COMPARE_SKINS"),&compare_open);igPopStyleVar(1);
  if(!visible){igEnd();return;}
  game_data* g=&env->usr->gdata;
  {const char* a=LocalizeText("TEXT_COMPARE_REPOSITORY");const char* b=LocalizeText("TEXT_COMPARE_CODES");float w=action_width(a)+action_width(b)+igGetStyle()->ItemSpacing.x*3+48;ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-w)*.5f));
    if(igRadioButton_Bool(a,compare_mode==0))compare_mode=0;igSameLine(0,-1);if(igRadioButton_Bool(b,compare_mode==1))compare_mode=1;}
  igTextDisabled("%s",LocalizeText("TEXT_COMPARE_HINT"));igSeparator();
  ui_social_begin_child("compare_list",(ImVec2){0,0},0,0);
  if(compare_mode==0){
    if(!d->skin_count){centered_heading(LocalizeText("TEXT_COMPARE_EMPTY"),(ImVec4){.65f,.7f,.75f,1});igEndChild();igEnd();return;}
    const social_skin* top=NULL;for(size_t i=0;i<d->skin_count;i++)if(d->skins[i].id==compare_top)top=&d->skins[i];
    if(!top){top=&d->skins[0];compare_top=top->id;}
    // The others, most alike first; worked out again only when the top or the repository changes.
    static social_id order[512];static int scores[512];static size_t count;static social_id order_top;static uint64_t order_signature;
    uint64_t signature=similar_signature(d);
    if(order_top!=top->id||order_signature!=signature){order_top=top->id;order_signature=signature;count=0;
      for(size_t i=0;i<d->skin_count&&count<512;i++){if(d->skins[i].id==top->id)continue;order[count]=d->skins[i].id;scores[count]=skin_similarity(g,top->code,d->skins[i].code);count++;}
      for(size_t i=1;i<count;i++)for(size_t j=i;j>0&&scores[j]>scores[j-1];j--){int t=scores[j];scores[j]=scores[j-1];scores[j-1]=t;social_id o=order[j];order[j]=order[j-1];order[j-1]=o;}}
    igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});ui_social_begin_child("compare_top",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
    igTextColored((ImVec4){.55f,.85f,1,1},"%s",LocalizeText("TEXT_COMPARE_TOP"));igSameLine(0,-1);igTextColored((ImVec4){1,.85f,.35f,1},"%s",top->name);
    ui_social_skin_preview_repeat(env,top->code,-1,2);igTextDisabled("%s",top->code);
    igEndChild();igPopStyleColor(1);igSpacing();
    if(igBeginTable("##compare_repo",4,ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_BordersInnerH,(ImVec2){0,0},0)){
      igTableSetupColumn("##pct",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("##name",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("##preview",ImGuiTableColumnFlags_WidthStretch,0,0);igTableSetupColumn("##compare",ImGuiTableColumnFlags_WidthFixed,0,0);
      for(size_t i=0;i<count;i++){const social_skin* x=NULL;for(size_t k=0;k<d->skin_count;k++)if(d->skins[k].id==order[i])x=&d->skins[k];if(!x)continue;igPushID_Int((int)x->id);igTableNextRow(0,0);
        igTableSetColumnIndex(0);igAlignTextToFramePadding();compare_percent(scores[i]);
        igTableSetColumnIndex(1);igAlignTextToFramePadding();igTextUnformatted(x->name,NULL);if(igIsItemHovered(0))igSetTooltip("%s",x->code);
        igTableSetColumnIndex(2);ui_social_skin_preview_repeat(env,x->code,-1,1);
        igTableSetColumnIndex(3);if(igSmallButton(LocalizeLabel("TEXT_COMPARE")))compare_top=x->id;
        igPopID();}
      igEndTable();}
  } else {
    // Typed codes: the first is on top; each other one shows how alike it is to it.
    if(compare_code_count<2)compare_code_count=2;
    int swap=-1,remove=-1;
    for(int i=0;i<compare_code_count;i++){igPushID_Int(i);
      if(i==0){igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});ui_social_begin_child("compare_top_code",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);igTextColored((ImVec4){.55f,.85f,1,1},"%s",LocalizeText("TEXT_COMPARE_TOP"));}
      else{igAlignTextToFramePadding();if(compare_codes[0][0]&&compare_codes[i][0])compare_percent(skin_similarity(g,compare_codes[0],compare_codes[i]));else igTextDisabled("--");igSameLine(0,8);}
      float buttons=i?action_width(LocalizeText("TEXT_COMPARE"))+igGetFrameHeight()+igGetStyle()->ItemSpacing.x*2:0;
      igSetNextItemWidth(-buttons-1);igInputTextWithHint("##code",LocalizeText("TEXT_SKIN_CODE_0FD91BA5"),compare_codes[i],sizeof(compare_codes[i]),0,NULL,NULL);
      if(i){igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_COMPARE"),(ImVec2){0,0}))swap=i;igSameLine(0,-1);if(igButton("x##remove",(ImVec2){igGetFrameHeight(),0}))remove=i;}
      if(compare_codes[i][0])ui_social_skin_preview_repeat(env,compare_codes[i],-1,i?1:2);
      if(i==0){igEndChild();igPopStyleColor(1);igSpacing();}else igSeparator();
      igPopID();}
    if(swap>0){char t[MAX_SKIN_CODE_LEN+1];memcpy(t,compare_codes[0],sizeof(t));memcpy(compare_codes[0],compare_codes[swap],sizeof(t));memcpy(compare_codes[swap],t,sizeof(t));}
    if(remove>0&&compare_code_count>2){for(int i=remove;i<compare_code_count-1;i++)memcpy(compare_codes[i],compare_codes[i+1],sizeof(compare_codes[i]));compare_code_count--;compare_codes[compare_code_count][0]=0;}
    else if(remove>0)compare_codes[remove][0]=0;
    igBeginDisabled(compare_code_count>=COMPARE_CODES);if(igButton(LocalizeLabel("TEXT_COMPARE_ADD_CODE"),(ImVec2){0,0}))compare_codes[compare_code_count++][0]=0;igEndDisabled();
  }
  igEndChild();
  igEnd();
}
static void similar_dot(bool public_skin){ImVec2 at;igGetCursorScreenPos(&at);float h=igGetTextLineHeight();ImDrawList_AddCircleFilled(igGetWindowDrawList(),(ImVec2){at.x+h*.35f,at.y+h*.5f},h*.28f,public_skin?0xff5ad65a:0xff2e9cff,12);igDummy((ImVec2){h*.7f,h});}
// Under a submission's preview: its best match, and the ten most similar skins on request.
static void similar_skins_panel(tenv* env,const social_snapshot* d,const social_submission* s){
  similar_cache* c=similar_for(&env->usr->gdata,d,s);
  int best=c->count?c->top[0].percent:0;ImVec4 tint=best>=90?(ImVec4){1,.35f,.35f,1}:best>=70?(ImVec4){1,.7f,.3f,1}:(ImVec4){.45f,.9f,.5f,1};
  char line[96];snprintf(line,sizeof(line),LocalizeText("TEXT_DUPLICATES_MATCH"),best);
  const char* toggle=LocalizeText(c->open?"TEXT_HIDE_SIMILAR_SKINS":"TEXT_SHOW_SIMILAR_SKINS");
  ImVec2 room,size;igGetContentRegionAvail(&room);igCalcTextSize(&size,line,NULL,false,-1);float total=size.x+igGetStyle()->ItemSpacing.x*2+action_width(toggle);
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-total)*.5f));igAlignTextToFramePadding();igTextColored(tint,"%s",line);
  if(c->count){igSameLine(0,igGetStyle()->ItemSpacing.x*2);if(igSmallButton(toggle))c->open=!c->open;}
  if(!c->open||!c->count)return;
  if(igBeginTable("##similar",4,ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_BordersInnerH,(ImVec2){0,0},0)){
    igTableSetupColumn("##kind",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("##name",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("##pct",ImGuiTableColumnFlags_WidthFixed,0,0);igTableSetupColumn("##preview",ImGuiTableColumnFlags_WidthStretch,0,0);
    for(int i=0;i<c->count;i++){const similar_skin* x=&c->top[i];igPushID_Int(i);igTableNextRow(0,0);
      igTableSetColumnIndex(0);similar_dot(x->public_skin);igSameLine(0,4);igTextDisabled("%s",LocalizeText(x->public_skin?"TEXT_SIMILAR_PUBLIC":"TEXT_SIMILAR_SUBMITTED"));
      igTableSetColumnIndex(1);igTextUnformatted(x->name,NULL);if(igIsItemHovered(0))igSetTooltip("%s",x->code);
      igTableSetColumnIndex(2);igTextColored(x->percent>=90?(ImVec4){1,.35f,.35f,1}:x->percent>=70?(ImVec4){1,.7f,.3f,1}:(ImVec4){.65f,.7f,.75f,1},"%d%%",x->percent);
      igTableSetColumnIndex(3);ui_social_skin_preview_repeat(env,x->code,-1,1);
      igPopID();}
    igEndTable();}
}
static void draw_user_actions(void){
 const social_snapshot* d=social_service_get(&service);static social_id selected;
 if(context_user){selected=context_user;context_user=0;igSetNextWindowPos(context_pos,ImGuiCond_Always,(ImVec2){0,0});igOpenPopup_Str(LocalizeLabel("TEXT_USER_ACTIONS_15670189"),0);}
 if(igBeginPopup(LocalizeLabel("TEXT_USER_ACTIONS_15670189"),0)){
  const social_profile* p=social_get_profile(d,selected);const social_profile* me=social_get_profile(d,d->self_id);
  igText("%s",name_of(d,selected));igSeparator();
  if(selected!=d->self_id&&selected!=99999){
   if(igSelectable_Bool(LocalizeLabel("TEXT_PRIVATE_MESSAGE_CDE52979"),false,0,(ImVec2){0,0})){dm_id=selected;raise_window(&dm_open);}
   // A clanmate cannot be blocked (their clan tag and messages would vanish from the clan's chats); one blocked before can still be unblocked.
   {bool clanmate=!own_block_set(d,selected)&&social_same_clan(d,d->self_id,selected);
   if(igSelectable_Bool(own_block_set(d,selected)?LocalizeLabel("TEXT_UNBLOCK_712DA631"):LocalizeLabel("TEXT_BLOCK_211D0BB8"),false,clanmate?ImGuiSelectableFlags_Disabled:0,(ImVec2){0,0}))run((social_command){.action=own_block_set(d,selected)?SOCIAL_UNBLOCK_USER:SOCIAL_BLOCK_USER,.user_id=selected});
   if(clanmate){if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CANNOT_BLOCK_CLANMATE"));igTextColored((ImVec4){1,.72f,.3f,1},"%s",LocalizeText("TEXT_CANNOT_BLOCK_CLANMATE"));}}
   if(igBeginMenu(LocalizeLabel("TEXT_INVITE_TO_CLAN_5AF9F675"),true)){for(size_t i=0;i<d->team_count;i++){const social_team* t=&d->teams[i];if(!can_offer_invite(d,t->id,selected))continue;igBeginDisabled(invite_pending(d,t->id,selected));if(igSelectable_Bool(t->name,false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_INVITE_USER,.team_id=t->id,.user_id=selected});igEndDisabled();}igEndMenu();}
   if(me&&p&&me->community_role>p->community_role){igSeparator();if(igSelectable_Bool(LocalizeLabel("TEXT_MUTE_ACCOUNT_3194A5E6"),false,0,(ImVec2){0,0})){moderation_user=selected;moderation_ban=false;}
    if(igSelectable_Bool(LocalizeLabel("TEXT_BAN_ACCOUNT_6AD391A6"),false,0,(ImVec2){0,0})){moderation_user=selected;moderation_ban=true;}
    if(igSelectable_Bool(LocalizeLabel("TEXT_STAFF_DM_08DA5447"),false,0,(ImVec2){0,0})){staff_target=selected;raise_window(&staff_chat_open);}
    if(igSelectable_Bool(LocalizeLabel(p->stream_link_revoked?"TEXT_RESTORE_STREAM_LINKING":"TEXT_REVOKE_STREAM_LINKING"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_SET_STREAM_ACCESS,.user_id=selected,.value=p->stream_link_revoked?0:1});
    // Link permission (backend links.go), added later to these: its own New bubble until clicked or used.
    // Room after the words for the bubble while it shows: the menu is as wide as its widest item.
    bool links_fresh=!ui_settings_seen("TEXT_LINK_PERMISSION");char links_label[160];snprintf(links_label,sizeof(links_label),"%s%s###link_permission",LocalizeText(p->no_links?"TEXT_LINK_RESTORE":"TEXT_LINK_REVOKE"),links_fresh?"              ":"");
    if(igSelectable_Bool(links_label,false,0,(ImVec2){0,0})){ui_settings_mark_seen("TEXT_LINK_PERMISSION");run((social_command){.action=SOCIAL_SET_LINK_PERMISSION,.user_id=selected,.value=p->no_links?0:1});}
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(p->no_links?"TEXT_LINK_RESTORE_TIP":"TEXT_LINK_REVOKE_TIP"));
    if(links_fresh){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);ImVec2 label;igCalcTextSize(&label,LocalizeText(p->no_links?"TEXT_LINK_RESTORE":"TEXT_LINK_REVOKE"),NULL,false,-1);ui_settings_new_bubble_for(low.x+label.x+8,low.y,high.y-low.y,"TEXT_LINK_PERMISSION");}
    // Staff requests and warnings (staff_requests_ui.inc), added later: each with its own New bubble.
    staff_user_menu_items(selected);}
  }
  // Community admins hand out VIP membership, to themselves as well.
  if(me&&p&&me->community_role>=2&&selected!=99999&&igSelectable_Bool(LocalizeLabel(p->vip?"TEXT_VIP_REMOVE":"TEXT_VIP_GRANT"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_SET_VIP,.user_id=selected,.value=p->vip?0:1});
  if(igSelectable_Bool(LocalizeLabel("TEXT_VIEW_PROFILE_41A634BE"),false,0,(ImVec2){0,0}))open_profile(selected);
  igEndPopup();
 }
 static social_id selected_message;
 if(message_actions){selected_message=message_actions;message_actions=0;igOpenPopup_Str(LocalizeLabel("TEXT_MESSAGE_ACTIONS_E4555F03"),0);}
 // Below the message's dots, its right edge at theirs.
 if(selected_message&&igIsPopupOpen_Str(LocalizeLabel("TEXT_MESSAGE_ACTIONS_E4555F03"),0)){igSetNextWindowPos(message_pos,ImGuiCond_Always,(ImVec2){1,0});}
 if(igBeginPopup(LocalizeLabel("TEXT_MESSAGE_ACTIONS_E4555F03"),0)){const social_message* selected=NULL;for(size_t i=0;i<d->message_count;i++)if(d->messages[i].id==selected_message){selected=&d->messages[i];break;}if(selected){if(!selected->system&&reply_allowed(selected->channel)&&igSelectable_Bool(LocalizeLabel("TEXT_REPLY"),false,0,(ImVec2){0,0})){reply_to=selected->id;reply_key=menu_key;focus_chat_key=menu_key;focus_chat_pending=true;ui_settings_mark_seen("CHAT_REPLY");}if(igSelectable_Bool(LocalizeLabel("TEXT_COPY_MESSAGE"),false,0,(ImVec2){0,0}))igSetClipboardText(selected->text);if(selected->sender_id!=d->self_id&&igSelectable_Bool(LocalizeLabel("TEXT_REPORT_B6CE788D"),false,0,(ImVec2){0,0})){report_message_id=selected_message;report_reason[0]=0;}const social_profile* me=social_get_profile(d,d->self_id);bool staff_delete=me&&me->community_role>0&&(selected->channel==SOCIAL_GLOBAL||selected->channel==SOCIAL_TEAM),own_delete=selected->sender_id==d->self_id&&!selected->system&&(selected->channel==SOCIAL_GLOBAL||selected->channel==SOCIAL_TEAM||selected->channel==SOCIAL_DM)&&time(NULL)-selected->created_at<=86400;if(me&&me->community_role>0&&selected->reaction_count&&igSelectable_Bool(LocalizeLabel("TEXT_REACTION_CLEAR"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_CLEAR_REACTIONS,.item_id=selected_message});
   // A sticker: Add to my stickers (its maker made it Public), and for staff Remove sticker (sticker_ui.inc).
   if(selected->sticker){const social_sticker* st=sticker_by_id(d,selected->sticker);if(st&&!st->removed){
     int mine=stickers_mine(d),limit=d->sticker_limit>0?d->sticker_limit:2;
     if(!st->mine&&(st->is_public||st->own)){igBeginDisabled(mine>=limit);if(igSelectable_Bool(LocalizeLabel("TEXT_STICKER_SAVE"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_STICKER,.item_id=st->id,.value=SOCIAL_STICKER_SAVE});igEndDisabled();if(mine>=limit&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_STICKERS_FULL"));}
     if(me&&me->community_role>0){igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.25f,.25f,1});if(igSelectable_Bool(LocalizeLabel("TEXT_STICKER_STAFF_REMOVE"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_STICKER,.item_id=st->id,.value=SOCIAL_STICKER_STAFF_REMOVE});igPopStyleColor(1);}}}
   // Staff: delete a clan emoji written in it (any clan's), each once.
   if(me&&me->community_role>0){size_t length=strlen(selected->text);social_id done[8];int done_count=0;for(size_t at=0;at<length;at++){char name[33];social_id emoji_id;size_t stop;if(selected->text[at]!='<'||!clan_emoji_token(selected->text,at,length,name,&emoji_id,&stop))continue;bool seen=false;for(int k=0;k<done_count;k++)seen|=done[k]==emoji_id;if(seen||done_count==8||!clan_emoji_find(d,emoji_id))continue;done[done_count++]=emoji_id;char label[120];snprintf(label,sizeof(label),LocalizeText("TEXT_CLAN_EMOJI_STAFF_DELETE"),name);char id[140];snprintf(id,sizeof(id),"%s##staff_emoji_%u",label,emoji_id);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.25f,.25f,1});if(igSelectable_Bool(id,false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_CLAN_EMOJI,.item_id=emoji_id,.value=SOCIAL_EMOJI_DELETE});igPopStyleColor(1);at=stop-1;}}if(message_editable(d,selected)){bool fresh=!ui_settings_seen("CHAT_EDIT");char edit_label[160];snprintf(edit_label,sizeof(edit_label),"%s%s###edit_message",LocalizeText("TEXT_EDIT_MESSAGE"),fresh?"              ":"");
     if(igSelectable_Bool(edit_label,false,0,(ImVec2){0,0})){ui_settings_mark_seen("CHAT_EDIT");edit_id=selected->id;edit_key=menu_key;edit_pending=true;reply_to=0;}
     if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EDIT_MESSAGE_TOOLTIP"));
     if(fresh){ImVec2 low,high,text;igGetItemRectMin(&low);igGetItemRectMax(&high);igCalcTextSize(&text,LocalizeText("TEXT_EDIT_MESSAGE"),NULL,false,-1);ui_settings_new_bubble_for(low.x+text.x+8,low.y,high.y-low.y,"CHAT_EDIT");}}
   if(staff_delete||own_delete){igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.25f,.25f,1});if(igSelectable_Bool(LocalizeLabel("TEXT_DELETE_E2D0A549"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_DELETE_MESSAGE,.item_id=selected_message});igPopStyleColor(1);}}igEndPopup();}
 if(avatar_user){bool open=true;const social_profile* p=social_get_profile(d,avatar_user);igSetNextWindowSize((ImVec2){420,460},ImGuiCond_Appearing);if(begin_auxiliary(LocalizeLabel("TEXT_PROFILE_PICTURE_53F0A0B8"),&open)){centered_heading(name_of(d,avatar_user),(ImVec4){1,1,1,1});if(p)draw_expanded_avatar(d,p);else centered_heading(LocalizeText("TEXT_NO_PROFILE_PICTURE_B3A5A7F3"),(ImVec4){.65f,.7f,.75f,1});}igEnd();if(!open){avatar_user=0;social_remote_avatar(&service,0);}}
}
static void draw_suspension(const social_snapshot* d,const social_profile* me){
 if(!account_suspended(me))return;
 igSetNextWindowPos((ImVec2){20,110},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){480,170},ImGuiCond_Always);
 if(igBegin("##social_suspended",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove)){ImVec2 pos;igGetCursorScreenPos(&pos);ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddCircleFilled(draw,(ImVec2){pos.x+30,pos.y+30},28,0xff4545ee,32);ImDrawList_AddLine(draw,(ImVec2){pos.x+10,pos.y+30},(ImVec2){pos.x+50,pos.y+30},0xffffffff,6);igDummy((ImVec2){64,64});igSameLine(0,10);igTextWrapped("%s",LocalizeText("TEXT_YOUR_SOCIAL_ACCOUNT_HAS_BEEN_SUSPENDED_BD347369"));if(igButton(LocalizeLabel("TEXT_SEE_MORE_66ED55AD"),(ImVec2){-1,0}))ban_details=true;}igEnd();
 if(ban_details){igSetNextWindowSize((ImVec2){560,440},ImGuiCond_Appearing);if(begin_auxiliary(LocalizeLabel("TEXT_ACCOUNT_SUSPENSION_4D782A5D"),&ban_details)){igTextWrapped(LocalizeText("TEXT_REASON_DFEB0F6E"),me->ban_reason);char expiry[64];if(me->ban_until==(time_t)-1)snprintf(expiry,sizeof(expiry),"%s",LocalizeText("TEXT_PERMANENT_455A9549"));else date_text(me->ban_until,expiry,sizeof(expiry));igText(LocalizeText("TEXT_EXPIRY_F0AEC52B"),expiry);igText(LocalizeText("TEXT_ACCOUNT_ID_489EF107"),me->id);igSeparatorText(LocalizeText("TEXT_TERMS_AND_PRIVACY_POLICY_86823039"));igTextWrapped("%s",d->policy_text);}igEnd();}
}
static void draw_skin_review(tenv* env){social_service_want(&service,SOCIAL_WANT_SKINS);social_service_want(&service,SOCIAL_WANT_SUBMISSIONS);
 const social_snapshot* d=social_service_get(&service);const social_profile* me=social_get_profile(d,d->self_id);
 if(review_open&&me&&me->community_role>=2){igSetNextWindowSize((ImVec2){840,570},ImGuiCond_FirstUseEver);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,14}));bool visible=begin_auxiliary(LocalizeLabel("TEXT_ACTIVE_SUBMISSIONS_938EFCFC"),&review_open);igPopStyleVar(1);
  if(visible){
  // How many wait, then each on a card of its own: the skin's name with who sent it and when, a long preview,
  // and Accept and Deny in a centred row.
  int waiting=pending_skins(d);
  if(!waiting){igDummy((ImVec2){0,8});centered_heading(LocalizeText("TEXT_NO_SKIN_SUBMISSIONS_TO_REVIEW_C3B47644"),(ImVec4){.65f,.7f,.75f,1});}
  else{char count[96];snprintf(count,sizeof(count),LocalizeText("TEXT_SKIN_SUBMISSIONS_WAITING"),waiting);igPushFont(igGetFont(),igGetFontSize()*1.15f);centered_heading(count,(ImVec4){.4f,.85f,1,1});igPopFont();igSpacing();}
  ui_social_begin_child("submission_list",(ImVec2){0,-(igGetFrameHeight()+igGetStyle()->ItemSpacing.y*2)},0,0);
  for(size_t i=0;i<d->submission_count;i++){const social_submission* s=&d->submissions[i];if(s->status)continue;igPushID_Int((int)s->id);
   igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});ui_social_begin_child("submission",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,0);
   // The name on the left, its sender's picture and handle after it; the date on the right.
   ImVec2 pos,room,size;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);char date[40];date_text(s->created,date,sizeof(date));
   const social_profile* creator=social_get_profile(d,s->creator);
   if(creator){draw_avatar(d,creator,(ImVec2){pos.x+16,pos.y+16},16);igDummy((ImVec2){32,32});igSameLine(0,10);}
   igBeginGroup();igTextColored((ImVec4){1,.85f,.35f,1},"%s",s->name);
   igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.7f,1,1});{char handle[64];snprintf(handle,sizeof(handle),"@%s",creator?creator->handle:"?");user_link(d,s->creator,handle);}igPopStyleColor(1);igEndGroup();
   igCalcTextSize(&size,date,NULL,false,-1);ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){pos.x+room.x-size.x,pos.y+2},igGetColorU32_Col(ImGuiCol_TextDisabled,1),date,NULL);
   // The preview, as long as the card allows.
   {int repeat=room.x>=30+8*79.f?4:room.x>=30+8*39.f?2:1;float width=30+8*(20.f*repeat-1);igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));ui_social_skin_preview_cosmetics(env,s->code,s->accessory,s->tag,s->ntl_tag,repeat);}
   similar_skins_panel(env,d,s);
   // What it was submitted with, centred under the preview.
   if(s->accessory>=0||s->tag||s->ntl_tag>=0){social_skin with={.accessory=s->accessory,.tag=s->tag,.ntl_tag=s->ntl_tag};char line[96];snprintf(line,sizeof(line),"%s%s%s",s->accessory>=0?LocalizeText("TEXT_SKIN_WITH_ACCESSORY"):"",s->accessory>=0&&(s->tag||s->ntl_tag>=0)?"  ·  ":"",s->tag||s->ntl_tag>=0?LocalizeText("TEXT_SKIN_WITH_TAG"):"");ImVec2 text;igCalcTextSize(&text,line,NULL,false,-1);igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-text.x)*.5f));repository_skin_extras(&with);}
   float accept_width=action_width(LocalizeText("TEXT_ACCEPT_89713B9C")),deny_width=action_width(LocalizeText("TEXT_DENY_05A2D733"));igGetContentRegionAvail(&room);
   igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-accept_width-deny_width-igGetStyle()->ItemSpacing.x)*.5f));
   if(colored_action(LocalizeLabel("TEXT_ACCEPT_89713B9C"),true))run((social_command){.action=SOCIAL_REVIEW_SKIN,.item_id=s->id,.value=1});
   igSameLine(0,-1);if(colored_action(LocalizeLabel("TEXT_DENY_05A2D733"),false)){denial_skin_id=s->id;denial_reason[0]=0;}
   igEndChild();igPopStyleColor(1);igDummy((ImVec2){0,4});igPopID();}
  igEndChild();
  // Compare Skins, centred at the bottom.
  {const char* label=LocalizeText("TEXT_COMPARE_SKINS");float w=action_width(label)+24;ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-w)*.5f));if(igButton(LocalizeLabel("TEXT_COMPARE_SKINS"),(ImVec2){w,0}))raise_window(&compare_open);}
 }igEnd();}
 compare_skins_window(env,d);
 if(denial_skin_id&&!igIsPopupOpen_Str(LocalizeText("TEXT_DENY_SKIN_ECB29844"),0))igOpenPopup_Str(LocalizeLabel("TEXT_DENY_SKIN_ECB29844"),0);
 if(ui_glow_popup_begin(LocalizeLabel("TEXT_DENY_SKIN_ECB29844"),0)){
  ui_glow_popup_text(LocalizeText("TEXT_REASON_F81AB834"),(ImVec4){.9f,.94f,1,1});
  if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
  igSetNextItemWidth(-1);igInputText("##denial_reason",denial_reason,sizeof(denial_reason),0,NULL,NULL);
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_CONFIRM_DENIAL_D6763349"),2,denial_reason[0]!=0,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1&&run((social_command){.action=SOCIAL_REVIEW_SKIN,.item_id=denial_skin_id,.text=denial_reason})){denial_skin_id=0;igCloseCurrentPopup();}
  if(pressed==2){denial_skin_id=0;igCloseCurrentPopup();}
  ui_glow_popup_end();}
 if(delete_skin_id&&!igIsPopupOpen_Str(LocalizeText("TEXT_DELETE_REPOSITORY_SKIN_FD74E05B"),0))igOpenPopup_Str(LocalizeLabel("TEXT_DELETE_REPOSITORY_SKIN_FD74E05B"),0);
 if(ui_glow_popup_begin(LocalizeLabel("TEXT_DELETE_REPOSITORY_SKIN_FD74E05B"),0)){
  ui_glow_popup_text(LocalizeText("TEXT_ARE_YOU_SURE_B2DF9789"),(ImVec4){.9f,.94f,1,1});
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_DELETE_SKIN_F264147B"),2,true,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1&&run((social_command){.action=SOCIAL_DELETE_SKIN,.item_id=delete_skin_id})){delete_skin_id=0;igCloseCurrentPopup();}
  if(pressed==2){delete_skin_id=0;igCloseCurrentPopup();}
  ui_glow_popup_end();}
}
static void draw_tickets(const social_snapshot* d){social_service_want(&service,SOCIAL_WANT_REPORTS);
 char label[64];snprintf(label,sizeof(label),LocalizeText("TEXT_STAFF_ONLINE_A699D979"),d->staff_online);centered_heading(label,(ImVec4){.65f,.7f,.75f,1});
 ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+(room.x-action_width(LocalizeText("TEXT_OPEN_TICKET_0834E374")))*.5f);if(igButton(LocalizeLabel("TEXT_OPEN_TICKET_0834E374"),(ImVec2){0,0}))igOpenPopup_Str(LocalizeLabel("TEXT_OPEN_TICKET_0834E374"),0);
 static char reason[128];if(ui_glow_popup_begin(LocalizeLabel("TEXT_OPEN_TICKET_0834E374"),0)){
  ui_glow_popup_text(LocalizeText("TEXT_TICKET_QUESTION"),(ImVec4){.9f,.94f,1,1});
  if(igIsWindowAppearing())igSetKeyboardFocusHere(0);
  igSetNextItemWidth(-1);igInputText("##ticket_reason",reason,sizeof(reason),0,NULL,NULL);
  int pressed=ui_glow_popup_buttons(GLOW_KEY("TEXT_SUBMIT_155F816C"),1,true,GLOW_KEY("TEXT_CANCEL_19766ED6"));
  if(pressed==1&&run((social_command){.action=SOCIAL_REPORT_MESSAGE,.text=reason})){reason[0]=0;igCloseCurrentPopup();}
  if(pressed==2)igCloseCurrentPopup();
  ui_glow_popup_end();}
 const social_profile* me=social_get_profile(d,d->self_id);char previous_day[24]="";
 igSpacing();igSeparator();igSpacing();
 if(!d->report_count){igSpacing();centered_heading(LocalizeText("TEXT_TICKETS_EMPTY"),(ImVec4){.65f,.7f,.75f,1});}
 size_t sorted[SOCIAL_REPORTS];ticket_order(d,sorted);for(size_t i=0;i<d->report_count;i++){const social_report* r=&d->reports[sorted[i]];if(r->reporter!=d->self_id&&(!me||!me->community_role))continue;
 day_separator(r->created_at,previous_day);igPushID_Int(r->id);profile_card_begin("##ticket_card");snprintf(label,sizeof(label),LocalizeText("TEXT_TICKET_225BCA4C"),r->id,r->closed?(r->resolved?LocalizeText("TEXT_RESOLVED_5BE3C2C8"):LocalizeText("TEXT_CLOSED_UNRESOLVED_57E0A998")):LocalizeText("TEXT_PENDING_331551B0"));
 igTextColored(ticket_color(r),"%s",label);igSpacing();igTextWrapped("%s",r->reason);if(r->text[0]){igPushTextWrapPos(0);igTextDisabled("%s",r->text);igPopTextWrapPos();}igSpacing();
 ImVec2 open_room;igGetContentRegionAvail(&open_room);const char* open_text=LocalizeText("TEXT_OPEN_CHAT_0979C6FD");char open_label[160];snprintf(open_label,sizeof(open_label),"%s%s",open_text,unread_chat(d,SOCIAL_TICKET,r->id)?"       ":"");float open_width=action_width(open_label);igSetCursorPosX(igGetCursorPosX()+(open_room.x-open_width)*.5f);
 if(application_button(LocalizeText("TEXT_OPEN_CHAT_0979C6FD"),unread_chat(d,SOCIAL_TICKET,r->id))){ticket_id=r->id;raise_window(&ticket_open);ticket_input[0]=0;}profile_card_end();igSpacing();igPopID();}
}
static void draw_ticket_chat(void){
 if(!ticket_open)return;const social_snapshot* d=social_service_get(&service);const social_report* r=NULL;
 for(size_t i=0;i<d->report_count;i++)if(d->reports[i].id==ticket_id)r=&d->reports[i];
 igSetNextWindowSize((ImVec2){640,550},ImGuiCond_FirstUseEver);igSetNextWindowSizeConstraints((ImVec2){440,360},(ImVec2){10000,10000},NULL,NULL);
 if(begin_auxiliary(LocalizeLabel("TEXT_TICKET_CHAT_661A6466"),&ticket_open)){
 if(!r)centered_heading(LocalizeText("TEXT_TICKET_UNAVAILABLE_78EF3B9A"),(ImVec4){1,.3f,.3f,1});else{
 char title[80];snprintf(title,sizeof(title),LocalizeText("TEXT_TICKET_225BCA4C"),r->id,r->closed?(r->resolved?LocalizeText("TEXT_RESOLVED_5BE3C2C8"):LocalizeText("TEXT_CLOSED_UNRESOLVED_57E0A998")):LocalizeText("TEXT_PENDING_331551B0"));centered_heading(title,ticket_color(r));if(r->reason[0])centered_heading(r->reason,(ImVec4){.85f,.85f,.85f,1});if(r->text[0])centered_heading(r->text,(ImVec4){.75f,.75f,.75f,1});igSeparator();
 {const social_profile* viewer=social_get_profile(d,d->self_id);const social_profile* reported=social_get_profile(d,r->sender);
  // Staff: Summon calls the reported player into this ticket, where they must answer before doing anything
  // else in Social; Dismiss sends them out again. One summon to a ticket at a time.
  if(viewer&&viewer->community_role>0&&!r->closed){
   if(r->summoned){const social_profile* summoned=social_get_profile(d,r->summoned);char line[200];snprintf(line,sizeof(line),LocalizeText(r->summon_answered?"TEXT_SUMMON_ANSWERED":"TEXT_SUMMON_WAITING"),summoned?summoned->handle:"?");
    centered_heading(line,r->summon_answered?(ImVec4){.4f,1,.5f,1}:(ImVec4){1,.72f,.3f,1});
    ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText("TEXT_SUMMON_DISMISS")))*.5f));
    if(colored_action(LocalizeLabel("TEXT_SUMMON_DISMISS"),false))run((social_command){.action=SOCIAL_SUMMON_TICKET,.item_id=r->id,.value=0});
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SUMMON_DISMISS_HINT"));igSeparator();}
   else if(reported&&r->sender!=r->reporter&&r->sender!=99999&&!reported->community_role){char label[200];snprintf(label,sizeof(label),LocalizeText("TEXT_SUMMON_PLAYER"),reported->handle);
    char id[240];snprintf(id,sizeof(id),"%s###summon",label);ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(label))*.5f));
    if(orange_action(id))run((social_command){.action=SOCIAL_SUMMON_TICKET,.item_id=r->id,.value=1});
    if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SUMMON_PLAYER_HINT"));igSeparator();}}
  // The summoned player: why they are here, and what it takes to leave.
  if(r->summoned==d->self_id){centered_heading(LocalizeText(r->summon_answered?"TEXT_SUMMONED_ANSWERED":"TEXT_SUMMONED_NOTICE"),r->summon_answered?(ImVec4){.4f,1,.5f,1}:(ImVec4){1,.35f,.35f,1});igSeparator();}}
 for(size_t i=0;i<d->notice_count;i++)if(d->notices[i].recipient_id==d->self_id&&!d->notices[i].read&&d->notices[i].related_id==r->id&&d->notices[i].type==13)run((social_command){.action=SOCIAL_MARK_READ,.item_id=d->notices[i].id});
 draw_chat(SOCIAL_TICKET,r->id,ticket_input);
 }}igEnd();
}
// The medal a score card carries: silver from 50k, gold from 100k, diamond from 200k. Below 50k are the backend's debug goals: 500, 1000 and 1500.
static int milestone_tier(int score){if(score<50000)return score>=1500?3:score>=1000?2:1;return score>=200000?3:score>=100000?2:1;}
// The header's score is drawn large, in bold where the bold font is loaded, and slanted.
static float milestone_header_height(void){return fmaxf(40,igGetTextLineHeight()*1.5f+14);}
// The card's header: the score, centred on a strip in its medal's colour that shines as an unlocked achievement's does.
static void milestone_header(int score){
 ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);int tier=milestone_tier(score);float header=milestone_header_height();
 ImVec4 color=achievement_tier_color(tier);ImU32 edge=igColorConvertFloat4ToU32((ImVec4){color.x*.5f,color.y*.5f,color.z*.5f,1}),middle=igColorConvertFloat4ToU32(color);ImDrawList* draw=igGetWindowDrawList();
 ImDrawList_AddRectFilledMultiColor(draw,pos,(ImVec2){pos.x+room.x*.5f,pos.y+header},edge,middle,middle,edge);ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){pos.x+room.x*.5f,pos.y},(ImVec2){pos.x+room.x,pos.y+header},middle,edge,edge,middle);
 if(enhanced_visuals())achievement_strip_shine(pos,(ImVec2){pos.x+room.x,pos.y+header},tier);
 // The medal on the strip's left, with its glow kept inside the strip.
 {float icon=header-8;ImDrawList_PushClipRect(draw,pos,(ImVec2){pos.x+room.x,pos.y+header},true);achievement_icon((ImVec2){pos.x+8,pos.y+4},icon,tier,false);ImDrawList_PopClipRect(draw);}
 char digits[16],text[24];int length=snprintf(digits,sizeof(digits),"%d",score),out=0;for(int i=0;i<length;i++){if(i&&(length-i)%3==0)text[out++]='.';text[out++]=digits[i];}text[out]=0;
 ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;igPushFont(bold?bold:igGetFont(),igGetFontSize()*1.5f);
 ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);ImVec2 at={pos.x+(room.x-size.x)*.5f,pos.y+(header-size.y)*.5f};
 int first=draw->VtxBuffer.Size;ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+2,at.y+2},0xb0000000,text,NULL);ImDrawList_AddText_Vec2(draw,at,0xffffffff,text,NULL);
 // No italic font is loaded: lean the glyphs over about their middle line instead.
 for(int i=first;i<draw->VtxBuffer.Size;i++){ImDrawVert* vertex=&draw->VtxBuffer.Data[i];vertex->pos.x+=(at.y+size.y*.5f-vertex->pos.y)*.2f;}
 igPopFont();
 igDummy((ImVec2){room.x,header+6});
}
// Like or Dislike on a score card, at a given width so the two stack evenly.
static bool milestone_vote(const char* label,bool like,bool selected,float width){
 igPushStyleColor_Vec4(ImGuiCol_Text,like?(ImVec4){.4f,1,.5f,1}:(ImVec4){1,.4f,.4f,1});igPushStyleColor_Vec4(ImGuiCol_Button,like?(ImVec4){.08f,selected?.42f:.24f,.12f,1}:(ImVec4){selected?.5f:.28f,.08f,.08f,1});
 igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,like?(ImVec4){.12f,.48f,.2f,1}:(ImVec4){.55f,.15f,.15f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,like?(ImVec4){.1f,.58f,.18f,1}:(ImVec4){.65f,.12f,.12f,1});
 bool clicked=igButton(label,(ImVec2){width,0});igPopStyleColor(4);return clicked;
}
// A name that opens Top Scores' window of an account nobody has (unclaimed_popup): an unclaimed account's name
// (reserved), or a snake name that is no account at all (reserved 0).
static void unclaimed_link(const char* text,social_id reserved,const char* name,ImVec4 color){
 ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);igPushStyleColor_Vec4(ImGuiCol_Text,color);
 if(igSelectable_Bool(text,false,0,size)){memset(&unclaimed_entry,0,sizeof(unclaimed_entry));unclaimed_entry.reserved=(unsigned)reserved;
  snprintf(unclaimed_entry.name,sizeof(unclaimed_entry.name),"%s",name);snprintf(unclaimed_entry.reserved_name,sizeof(unclaimed_entry.reserved_name),"%s",name);unclaimed_requested=true;}
 igPopStyleColor(1);if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
}
static bool milestone_killer_known(const social_milestone* m){return m->killed_anonymous||(m->killed_user&&m->killed_handle[0])||m->killed_reserved[0]||m->killed_name[0];}
// Where a card's server was, once its snake stopped playing: who killed it, in red. A signed-in killer's handle
// opens their profile; else the unclaimed account their snake name belongs to, else that snake name, both opening
// what Top Scores shows of them. An unknown killer has no line at all.
static void milestone_killed_by(const social_snapshot* d,const social_milestone* m){
 if(!milestone_killer_known(m))return;
 const ImVec4 red={1,.33f,.33f,1};igTextColored(red,"%s",LocalizeText("TEXT_KILLED_BY"));igSameLine(0,4);
 if(m->killed_anonymous){igTextColored(red,"%s",LocalizeText("TEXT_KILLED_ANONYMOUS"));return;}
 if(m->killed_user&&m->killed_handle[0]){char handle[48];snprintf(handle,sizeof(handle),LocalizeText("TEXT__05820957"),m->killed_handle);igPushStyleColor_Vec4(ImGuiCol_Text,red);user_link(d,m->killed_user,handle);igPopStyleColor(1);}
 else if(m->killed_reserved[0]){unclaimed_link(m->killed_reserved,m->killed_reserved_id,m->killed_reserved,red);igSameLine(0,4);draw_claimable_check();}
 else unclaimed_link(m->killed_name,0,m->killed_name,red);
 // An observer recorded it: the last seconds before the death (death_replay_ui.inc).
 if(m->death_replay){igSameLine(0,10);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.45f,.12f,.14f,.9f});
   if(igSmallButton(LocalizeLabel("TEXT_DEATH_REPLAY_WATCH")))death_replay_open(m->id,m->snake_name);igPopStyleColor(1);
   if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DEATH_REPLAY_WATCH_TIP"));}
}
static void draw_ranking(tenv* env,const social_snapshot* d){
 static social_id receipt_owner,ranking_read_queued;if(receipt_owner!=d->self_id){receipt_owner=d->self_id;ranking_read_queued=0;}for(size_t i=0;i<d->notice_count;i++)if((d->notices[i].type==14||d->notices[i].type==20)&&!d->notices[i].read&&d->notices[i].recipient_id==d->self_id&&d->notices[i].id>ranking_read_queued){if(run((social_command){.action=SOCIAL_MARK_READ,.item_id=d->notices[i].id}))ranking_read_queued=d->notices[i].id;}
 bool any_event=false;for(size_t i=0;i<d->event_count;i++)if(d->events[i].status==2||d->events[i].status==3)any_event=true;
 char previous_day[24]="";
 // One feed, newest on top whatever the kind: achievements and score cards interleave by time.
 struct{long long at;bool score,event;size_t index;} feed[384];size_t feed_count=0;
 // Clan events that ended in Completed! or Failed! take their place in the feed at the moment they ended.
 for(size_t i=0;i<d->event_count&&feed_count<128;i++)if(d->events[i].status==2||d->events[i].status==3){feed[feed_count].at=d->events[i].ended?d->events[i].ended:d->events[i].start+d->events[i].duration;feed[feed_count].score=false;feed[feed_count].event=true;feed[feed_count++].index=i;}
 // Achievements stay in the feed for a day (RANKING_ACHIEVEMENT_SECONDS), then leave its tabs.
 for(size_t i=0;i<d->achievement_activity_count&&feed_count<384;i++)if(achievement_definition(d,d->achievement_activity[i].definition)&&time(NULL)-d->achievement_activity[i].unlocked<RANKING_ACHIEVEMENT_SECONDS){feed[feed_count].at=d->achievement_activity[i].unlocked;feed[feed_count].score=false;feed[feed_count].event=false;feed[feed_count++].index=i;}
 for(size_t i=0;i<d->milestone_count&&feed_count<384;i++){feed[feed_count].at=d->milestones[i].created;feed[feed_count].score=true;feed[feed_count].event=false;feed[feed_count++].index=i;}
 for(size_t i=1;i<feed_count;i++)for(size_t j=i;j>0&&feed[j].at>feed[j-1].at;j--){typeof(feed[0]) swap=feed[j];feed[j]=feed[j-1];feed[j-1]=swap;}
 // The developers' Delete All of the ranking cards, on the right of its own row.
 {const social_profile* me=social_get_profile(d,d->self_id);if(me&&me->community_role>=3){ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,room.x-action_width(LocalizeText("TEXT_DELETE_ALL_EF85AFA1"))));developer_delete_all(d,3,"TEXT_DEV_DELETE_MILESTONES");}}
 // One kind at a time, or all of them together.
 static int ranking_kind;
 static const char* const kinds[4]={"TEXT_RANKING_ALL","TEXT_RANKING_SCORE","TEXT_EVENT_RANKING_LABEL","TEXT_RANKING_ACHIEVEMENT"};
 // Room on the left of each kind's name for its icon: a trophy, crossed swords, a medal.
 char kind_labels[4][96];float kinds_width=0;
 for(int k=0;k<4;k++){snprintf(kind_labels[k],sizeof(kind_labels[k]),"%s%s###ranking_kind_%d",k?"      ":"",LocalizeText(kinds[k]),k);ImVec2 tab;igTabItemCalcSize_Str(&tab,kind_labels[k],false);kinds_width+=tab.x+(k?igGetStyle()->ItemInnerSpacing.x:0);}
 // The tabs sit in the middle: a strip just as wide as they are, centred, holds the bar.
 {ImVec2 room;igGetContentRegionAvail(&room);kinds_width=fminf(kinds_width+2,room.x);igSetCursorPosX(igGetCursorPosX()+floorf((room.x-kinds_width)*.5f));}
 ui_social_begin_child("ranking_kinds_strip",(ImVec2){kinds_width,0},ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
 if(igBeginTabBar("ranking_kinds",0)){
  for(int k=0;k<4;k++){
   const char* label=kind_labels[k];
   bool chosen=igBeginTabItem(label,NULL,0);
   if(k){ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);float side=igGetFontSize();ImVec2 at={low.x+igGetStyle()->FramePadding.x,low.y+(high.y-low.y-side)*.5f};
    if(k==1)ImDrawList_AddText_Vec2(igGetWindowDrawList(),at,0xff40c8ff,"\ue99e",NULL);
    else if(k==2)draw_swords((ImVec2){at.x-3,at.y-3},(ImVec2){at.x+side+3,at.y+side+3});
    else{ImDrawList_PushClipRect(igGetWindowDrawList(),low,high,true);achievement_icon((ImVec2){at.x-2,at.y-2},side+4,2,false);ImDrawList_PopClipRect(igGetWindowDrawList());}}
   if(chosen){ranking_kind=k;igEndTabItem();}}
  igEndTabBar();}
 igEndChild();
 {size_t kept=0;for(size_t entry=0;entry<feed_count;entry++){int kind=feed[entry].event?2:feed[entry].score?1:3;if(!ranking_kind||ranking_kind==kind)feed[kept++]=feed[entry];}
  if(!kept)centered_heading(LocalizeText("TEXT_NO_RECENT_ACTIVITY_8FD7F1E9"),(ImVec4){.65f,.7f,.75f,1});feed_count=kept;}
 for(size_t entry=0;entry<feed_count;entry++){
 if(feed[entry].event){const social_event* e=&d->events[feed[entry].index];day_separator((time_t)feed[entry].at,previous_day);event_card(d,e,true);igDummy((ImVec2){0,4});continue;}
 if(!feed[entry].score){const social_achievement* earned=&d->achievement_activity[feed[entry].index];const social_achievement_definition* definition=achievement_definition(d,earned->definition);day_separator(earned->unlocked,previous_day);igPushID_Str("achievement");igPushID_Int((int)earned->id);const social_profile* owner=social_get_profile(d,earned->user);if(owner){char handle[80];snprintf(handle,sizeof(handle),"@%s",owner->handle);user_link(d,owner->id,handle);}achievement_card(d,earned->user,definition,earned);achievement_votes(d,earned);char stamp[40];date_text(earned->unlocked,stamp,sizeof(stamp));igTextDisabled("%s",stamp);igDummy((ImVec2){0,4});igPopID();igPopID();continue;}
 const social_milestone* m=&d->milestones[feed[entry].index];day_separator(m->created,previous_day);igPushID_Int((int)m->id);igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.11f,.14f,.17f,1});
 ImGuiStyle* style=igGetStyle();float body_height=fmaxf(52,igGetTextLineHeight()*2+style->ItemSpacing.y+4);

 ui_social_begin_child("milestone_card",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar);milestone_header(m->score);
 // Like and Dislike, small and stacked on the card's right; the text keeps clear of them.
 char like[48],dislike[48];snprintf(like,sizeof(like),LocalizeText("TEXT_LIKE_1914C15A"),m->up);snprintf(dislike,sizeof(dislike),LocalizeText("TEXT_DISLIKE_96C7B5B1"),m->down);
 ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);float normal_font=igGetFontSize();
 igPushFont(igGetFont(),normal_font*.8f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){5,2});float vote_width=fmaxf(action_width(like),action_width(dislike)),vote_height=igGetFrameHeight();
 igBeginDisabled(!self_verified(d));float vote_x=pos.x+room.x-vote_width,vote_y=pos.y+fmaxf(0,(body_height-vote_height*2-4)*.5f);
 igSetCursorScreenPos((ImVec2){vote_x,vote_y});if(milestone_vote(like,true,m->my_vote==1,vote_width))run((social_command){.action=SOCIAL_VOTE_MILESTONE,.item_id=m->id,.value=m->my_vote==1?0:1});
 igSetCursorScreenPos((ImVec2){vote_x,vote_y+vote_height+4});if(milestone_vote(dislike,false,m->my_vote==-1,vote_width))run((social_command){.action=SOCIAL_VOTE_MILESTONE,.item_id=m->id,.value=m->my_vote==-1?0:-1});
 igEndDisabled();igPopStyleVar(1);igPopFont();igSetCursorScreenPos(pos);
 const social_profile* p=social_get_profile(d,m->user);if(p)draw_avatar(d,p,(ImVec2){pos.x+20,pos.y+20},20);else{ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddCircleFilled(draw,(ImVec2){pos.x+20,pos.y+20},20,0xff606060,32);ImVec2 question;igCalcTextSize(&question,"?",NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){pos.x+20-question.x*.5f,pos.y+20-question.y*.5f},0xffffffff,"?",NULL);}igDummy((ImVec2){44,44});igSameLine(0,8);igBeginGroup();igPushTextWrapPos(igGetCursorPosX()+fmaxf(60,room.x-52-vote_width-10));igTextColored(achievement_tier_color(milestone_tier(m->score)),LocalizeText("TEXT_HAS_REACHED_SCORE_AD3778F7"),m->snake_name,m->score);igPopTextWrapPos();
 // A tagged game's score: the orange warning after it, opening its flags.
 if(m->flagged){igSameLine(0,6);float size=igGetFontSize();ImVec2 at;igGetCursorScreenPos(&at);bool open=igInvisibleButton("##milestone_flags",(ImVec2){size,size},0),hovered=igIsItemHovered(0);
  draw_warning_triangle(igGetWindowDrawList(),at,size,hovered?0xff60d0ff:0xff20b0ff);
  if(hovered){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_FLAGS_WARNING_TOOLTIP"));}
  if(open)show_score_flags(&m->flags);}if(p){char handle[40];snprintf(handle,sizeof(handle),LocalizeText("TEXT__05820957"),p->handle);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.7f,1,1});user_link(d,p->id,handle);igPopStyleColor(1);}else if(m->owner_user&&m->owner_handle[0]){char handle[48];snprintf(handle,sizeof(handle),LocalizeText("TEXT__05820957"),m->owner_handle);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.4f,.7f,1,1});user_link(d,m->owner_user,handle);igPopStyleColor(1);}
 else if(m->reserved&&m->reserved_name[0]){unclaimed_link(m->reserved_name,m->reserved,m->reserved_name,(ImVec4){.4f,.7f,1,1});igSameLine(0,4);draw_claimable_check();}
 else{char who[96];if(m->server[0]&&!m->ended)snprintf(who,sizeof(who),LocalizeText("TEXT__F6D1A728"),SOCIAL_UNKNOWN_HANDLE,m->server);else snprintf(who,sizeof(who),LocalizeText("TEXT__05820957"),SOCIAL_UNKNOWN_HANDLE);unclaimed_link(who,0,m->snake_name,(ImVec4){.6f,.6f,.6f,1});}
 igEndGroup();ImVec2 content_end;igGetItemRectMax(&content_end);float content_bottom=fmaxf(pos.y+body_height,content_end.y);
 if(m->ended&&milestone_killer_known(m)){igSetCursorScreenPos((ImVec2){pos.x,content_bottom+style->ItemSpacing.y});igBeginGroup();milestone_killed_by(d,m);igEndGroup();igGetItemRectMax(&content_end);content_bottom=fmaxf(content_bottom,content_end.y);}
 // Bottom row: the date on the left, Join in the middle: green while it can be used, red while it cannot.
 float bottom=content_bottom+style->ItemSpacing.y,join_width=fmaxf(110,action_width(LocalizeText("TEXT_JOIN_FD30FE68"))+24);bool joinable=m->server[0]&&env->usr->gdata.conn==DISCONNECTED;
 igSetCursorScreenPos((ImVec2){pos.x,bottom});igAlignTextToFramePadding();char date[40];date_text(m->created,date,sizeof(date));igTextDisabled("%s",date);
 igSetCursorScreenPos((ImVec2){pos.x+(room.x-join_width)*.5f,bottom});
 igPushStyleColor_Vec4(ImGuiCol_Button,joinable?(ImVec4){.14f,.36f,.18f,1}:(ImVec4){.36f,.14f,.14f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.18f,.48f,.24f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.12f,.30f,.15f,1});
 igBeginDisabled(!joinable);if(igButton(LocalizeLabel("TEXT_JOIN_FD30FE68"),(ImVec2){join_width,0}))join_social_server(m->server);igEndDisabled();igPopStyleColor(3);
 igEndChild();igPopStyleColor(1);igDummy((ImVec2){0,4});igPopID();}
 // An unclaimed name of a card was clicked: the same window as on Top Scores.
 unclaimed_popup(d);
 score_flags_popup(d);
}
static void draw_staff_inbox(const social_snapshot* d){
 bool seen[SOCIAL_USERS]={0};for(size_t i=0;i<d->message_count;i++){const social_message* m=&d->messages[i];if(m->channel!=SOCIAL_STAFF)continue;for(size_t k=0;k<d->user_count;k++)if(d->users[k].id==m->target_id&&!seen[k]){seen[k]=true;igPushID_Int((int)m->target_id);if(user_card_base(d,&d->users[k],LocalizeText("TEXT_SHARED_STAFF_CONVERSATION_271F2CF4"),NULL,unread_chat(d,SOCIAL_STAFF,m->target_id))){staff_target=m->target_id;raise_window(&staff_chat_open);}igPopID();}}
}
static void draw_staff_chat(void){if(!staff_chat_open)return;igSetNextWindowSize((ImVec2){600,fmaxf(240,igGetMainViewport()->Size.y-80)},ImGuiCond_Appearing);if(begin_auxiliary(LocalizeLabel("TEXT_STAFF_DM_08DA5447"),&staff_chat_open)){centered_heading(LocalizeText("TEXT_STAFF_EDEEA485"),(ImVec4){1,.25f,.25f,1});draw_chat(SOCIAL_STAFF,staff_target,staff_input);}igEnd();}
