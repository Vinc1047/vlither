// A Skin Repository skin shared to a chat (2026-11-23, backend skin_card_users.go): Global, Regional, the active clan or
// a friend's DMs; it goes as a skin card carrying the repository item (author, likes, Show in Repo).
static social_id repo_share_skin;static bool repo_share_open,repo_share_dm;
static void repo_share_send(social_channel channel,social_id target){
  const social_snapshot* d=social_service_get(&service);const social_skin* skin=NULL;for(size_t i=0;i<d->skin_count;i++)if(d->skins[i].id==repo_share_skin)skin=&d->skins[i];
  if(!skin)return;social_command c={.action=SOCIAL_SHARE_SKIN,.channel=channel,.item_id=skin->id,.text=skin->name,.asset=skin->code,.value=skin->accessory>=0&&skin->accessory<NUM_ACCESSORIES?skin->accessory:0};
  if(channel==SOCIAL_TEAM)c.team_id=target;else if(channel==SOCIAL_DM)c.user_id=target;
  if(send_chat_command(c))show_toast(LocalizeText("TEXT_REPO_SHARE_SENT"),false);
}
static void repo_share_popup(const social_snapshot* d){
  if(repo_share_open){repo_share_open=false;repo_share_dm=false;igOpenPopup_Str("##repo_share_skin",0);}
  ImVec2 middle;ImGuiViewport_GetCenter(&middle,igGetMainViewport());igSetNextWindowPos(middle,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
  if(!ui_glow_popup_begin("##repo_share_skin",ImGuiWindowFlags_NoTitleBar))return;
  char heading[96];snprintf(heading,sizeof(heading),"\xEE\xAA\x82  %s",LocalizeText("TEXT_REPO_SHARE_TITLE"));centered_heading(heading,(ImVec4){.4f,.9f,.55f,1});igSeparator();
  social_id clan=ui_social_active_clan();bool regional=region_of_self(d)>0;
  struct { const char* icon; const char* label; const char* hint; ImVec4 tint; bool allowed; } ways[4]={
    {"\xEE\xA5\xAB",LocalizeText("TEXT_REPO_SHARE_GLOBAL"),LocalizeText("TEXT_REPO_SHARE_GLOBAL_HINT"),{.3f,.6f,1,1},true},
    {"\xEE\xA7\x8A",LocalizeText("TEXT_REPO_SHARE_REGIONAL"),LocalizeText(regional?"TEXT_REPO_SHARE_REGIONAL_HINT":"TEXT_REPO_SHARE_NO_REGION"),{.55f,.5f,1,1},regional},
    {"\xEE\xA5\xB2",LocalizeText("TEXT_REPO_SHARE_CLAN"),LocalizeText(clan?"TEXT_REPO_SHARE_CLAN_HINT":"TEXT_REPO_SHARE_NO_CLAN"),{.3f,.8f,.45f,1},clan!=0},
    {"\xEE\xA5\xB1",LocalizeText("TEXT_REPO_SHARE_DM"),LocalizeText("TEXT_REPO_SHARE_DM_HINT"),{1,.7f,.3f,1},d->friend_count>0}};
  float w=igGetFontSize()*20,h=igGetTextLineHeight()*2+14;
  for(int i=0;i<4;i++){igPushID_Int(i);ImVec2 at;igGetCursorScreenPos(&at);igBeginDisabled(!ways[i].allowed);
    bool pressed=igInvisibleButton("##way",(ImVec2){w,h},0),hovered=igIsItemHovered(0);igEndDisabled();ImDrawList* draw=igGetWindowDrawList();
    ImU32 tint=igColorConvertFloat4ToU32(ways[i].tint),fill=igColorConvertFloat4ToU32((ImVec4){ways[i].tint.x,ways[i].tint.y,ways[i].tint.z,hovered||(i==3&&repo_share_dm)?.28f:.14f});
    ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+w,at.y+h},ways[i].allowed?fill:0x10ffffff,8,0);ImDrawList_AddRect(draw,at,(ImVec2){at.x+w,at.y+h},ways[i].allowed?tint:0x30ffffff,8,0,1);
    ImDrawList_AddText_FontPtr(draw,igGetFont(),igGetFontSize()*1.4f,(ImVec2){at.x+12,at.y+(h-igGetFontSize()*1.4f)*.5f},ways[i].allowed?tint:0x60ffffff,ways[i].icon,NULL,0,NULL);
    ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+48,at.y+6},ways[i].allowed?0xffffffff:0x80ffffff,ways[i].label,NULL);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+48,at.y+8+igGetTextLineHeight()},0xffa0a0a0,ways[i].hint,NULL);
    if(hovered&&ways[i].allowed)igSetMouseCursor(ImGuiMouseCursor_Hand);
    if(pressed&&ways[i].allowed){if(i==3)repo_share_dm=!repo_share_dm;else{repo_share_send(i==0?SOCIAL_GLOBAL:i==1?SOCIAL_REGIONAL:SOCIAL_TEAM,i==2?clan:0);igCloseCurrentPopup();}}
    igPopID();}
  // A friend to send it to.
  if(repo_share_dm){ui_social_begin_child("##repo_share_friends",(ImVec2){w,igGetTextLineHeightWithSpacing()*6+8},ImGuiChildFlags_Borders,0);
    for(size_t i=0;i<d->friend_count;i++){social_id other=d->friends[i].first==d->self_id?d->friends[i].second:d->friends[i].first;if(!other||other==d->self_id)continue;igPushID_Int((int)other);
      if(igSelectable_Bool(name_of(d,other),false,0,(ImVec2){0,0})){repo_share_send(SOCIAL_DM,other);igCloseCurrentPopup();}igPopID();}
    igEndChild();}
  {const char* close=LocalizeLabel("TEXT_CANCEL_19766ED6");center_row(action_width(close));if(igButton(close,(ImVec2){0,0}))igCloseCurrentPopup();}
  ui_glow_popup_end();
}
static void modern_skin_repository(tenv* env,const social_snapshot* d,const social_skin* entries,const size_t* order,size_t count){
 ImVec2 room;igGetContentRegionAvail(&room);int columns=(int)(room.x/390);if(columns<1)columns=1;if(columns>4)columns=4;
 if(!igBeginTable("##modern_skin_grid",columns,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0))return;
 const social_profile* me=social_get_profile(d,d->self_id);bool admin=me&&me->community_role>=2;
 for(size_t i=0;i<count;i++){const social_skin* skin=&entries[order[i]];if(i%columns==0)igTableNextRow(0,0);igTableSetColumnIndex(i%columns);igPushID_Int((int)skin->id);
 bool pending=false;for(size_t j=0;j<d->submission_count;j++)if(d->submissions[j].id==skin->id&&!d->submissions[j].status)pending=true;
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child("##skin_card",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding|ImGuiChildFlags_AutoResizeY,ImGuiWindowFlags_NoScrollbar);igPopStyleColor(1);
 // Delete, for its creator and admins: a bin in the card's top right corner, with the name kept clear of it.
 bool removable=!pending&&(skin->creator_id==d->self_id||admin);float bin=igGetFrameHeight();
 if(removable){ImVec2 start;igGetCursorPos(&start);igGetContentRegionAvail(&room);igSetCursorPos((ImVec2){start.x+room.x-bin,start.y});
  igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.4f,1});if(ui_social_icon_button("##delete_skin",0xe9ac,(ImVec2){bin,bin}))delete_skin_id=skin->id;igPopStyleColor(1);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DELETE_SKIN_F264147B"));igSetCursorPos(start);}
 {ImVec2 at,size;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);float width=room.x-(removable?bin+igGetStyle()->ItemSpacing.x:0);igCalcTextSize(&size,skin->name,NULL,false,-1);
  if(size.x<=width)igTextColored((ImVec4){.55f,.85f,1,1},"%s",skin->name);
  else{igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.55f,.85f,1,1});igRenderTextEllipsis(igGetWindowDrawList(),at,(ImVec2){at.x+width,at.y+size.y},at.x+width,skin->name,NULL,NULL);igPopStyleColor(1);igDummy((ImVec2){width,size.y});if(igIsItemHovered(0))igSetTooltip("%s",skin->name);}}
 user_link(d,skin->creator_id,name_of(d,skin->creator_id));igSameLine(0,12);igTextColored(skin_score_color(skin->popularity,skin->upvotes),"%.1f",skin->popularity);
 igSpacing();igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);ui_social_begin_child("##skin_preview",(ImVec2){0,skin->tag||skin->ntl_tag>=0?72:52},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);igSetCursorPosY(skin->tag||skin->ntl_tag>=0?6:12);ui_social_skin_preview_cosmetics(env,skin->code,skin->accessory,skin->tag,skin->ntl_tag,4);igEndChild();igPopStyleColor(1);repository_skin_extras(skin);igSpacing();
 // Load in Editor, Copy Code and Share in one row; Like / Dislike small at the bottom right (2026-11-23: lower cards).
 igGetContentRegionAvail(&room);float spacing=igGetStyle()->ItemSpacing.x,button=(room.x-spacing*2)/3;
 igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.13f,.4f,.23f,1});if(igButton(LocalizeLabel("TEXT_LOAD_IN_EDITOR_DE189164"),(ImVec2){button,0}))load_repository_skin(env,skin);igPopStyleColor(1);igSameLine(0,-1);
 if(igButton(LocalizeLabel("TEXT_COPY_MESSAGE"),(ImVec2){button,0}))copy_repository_skin(skin);if(igIsItemHovered(0))igSetTooltip("%s",skin->code);igSameLine(0,-1);
 igBeginDisabled(pending||!d->available);if(igButton(LocalizeLabel("TEXT_REPO_SHARE"),(ImVec2){button,0})){repo_share_skin=skin->id;repo_share_open=true;}igEndDisabled();
 if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_REPO_SHARE_TIP"));
 {char like[64],dislike[64];snprintf(like,sizeof(like),"%s %d",LocalizeText("TEXT_LIKE_64F915CB"),skin->upvotes);snprintf(dislike,sizeof(dislike),"%s %d",LocalizeText("TEXT_DISLIKE_119CEC41"),skin->downvotes);
  float small=igGetFontSize()*.82f;igPushFont(igGetFont(),small);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){6,1});
  ImVec2 a,b;igCalcTextSize(&a,like,NULL,false,-1);igCalcTextSize(&b,dislike,NULL,false,-1);float pair=a.x+b.x+24+spacing;igGetContentRegionAvail(&room);if(room.x>pair)igSetCursorPosX(igGetCursorPosX()+room.x-pair);
  skin_vote_width=0;igBeginDisabled(pending||!self_verified(d));if(skin_vote_button(like,true,skin->my_vote==1))run((social_command){.action=SOCIAL_VOTE_SKIN,.item_id=skin->id,.value=skin->my_vote==1?0:1});igSameLine(0,-1);
  if(skin_vote_button(dislike,false,skin->my_vote==-1))run((social_command){.action=SOCIAL_VOTE_SKIN,.item_id=skin->id,.value=skin->my_vote==-1?0:-1});igEndDisabled();
  igPopStyleVar(1);igPopFont();}
 if(pending)igTextColored((ImVec4){1,.7f,.3f,1},"%s",LocalizeText("TEXT_REPOSITORY_PENDING"));
 igEndChild();igPopID();
 }igEndTable();
}
