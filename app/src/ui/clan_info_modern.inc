// Fullscreen claimable-clan page. The original renderer remains available above.
static void clan_info_card_begin(const char* id,ImVec2 size){
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.105f,.135f,.16f,1});
 igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
 ui_social_begin_child(id,size,ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
}
static void clan_info_card_end(void){igEndChild();igPopStyleVar(2);igPopStyleColor(1);}
static void clan_info_overview(const clan_board_entry* e){
 igSeparatorText(LocalizeText("TEXT_BOARD_TOP_CLANS"));
 // Values have a measured fixed width. Proportional auto-sizing treats their
 // right-aligned cursor as content width and progressively squeezes the labels.
 float value_width=0;const long long values[]={e->points,e->total_score,e->today_score,e->players,e->score_50k,e->score_100k,e->score_300k,e->best};
 for(int k=0;k<8;k++){char text[32];ImVec2 size;clan_dotted_number(values[k],text,sizeof(text));igCalcTextSize(&size,text,NULL,false,-1);value_width=fmaxf(value_width,size.x);}
 if(igBeginTable("##clan_overview",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,0},0)){
  igTableSetupColumn("##label",ImGuiTableColumnFlags_WidthStretch,1,0);
  igTableSetupColumn("##value",ImGuiTableColumnFlags_WidthFixed,value_width+igGetStyle()->CellPadding.x*2,0);
  char text[32];snprintf(text,sizeof(text),"%d",e->points);profile_stat("TEXT_TOP_CLANS_POINTS",text);clan_points_hover(e);
  clan_dotted_number(e->total_score,text,sizeof(text));igPushStyleColor_Vec4(ImGuiCol_Text,clan_score_color(e->total_score));profile_stat("TEXT_TOP_CLANS_TOTAL_SCORE",text);igPopStyleColor(1);
  clan_dotted_number(e->today_score,text,sizeof(text));igPushStyleColor_Vec4(ImGuiCol_Text,clan_score_color(e->today_score));profile_stat("TEXT_TOP_CLANS_TODAY_SCORE",text);igPopStyleColor(1);
  snprintf(text,sizeof(text),"%d",e->players);profile_stat("TEXT_TOP_CLANS_TRACKED",text);
  const int counts[]={e->score_50k,e->score_100k,e->score_300k};const char* keys[]={"TEXT_PROFILE_50K","TEXT_PROFILE_100K","TEXT_PROFILE_300K"};const ImVec4 colors[]={{.8f,.5f,.3f,1},{.78f,.81f,.85f,1},{.4f,.82f,1,1}};
  for(int k=0;k<3;k++){snprintf(text,sizeof(text),"%d",counts[k]);igPushStyleColor_Vec4(ImGuiCol_Text,colors[k]);profile_stat(keys[k],text);igPopStyleColor(1);}
  snprintf(text,sizeof(text),"%d",e->best);profile_stat("TEXT_BEST_SCORE_603E8742",text);igEndTable();
 }
 clan_points_popup();
}
static void clan_info_milestones(const social_snapshot* d,const clan_board_entry* entry,int* period,int region,long long day){
 static int mark=50000,draft=50000;static double changed_at=-1;
 const int marks[]={50000,100000,150000,200000,300000};
 const char* goal_key="TEXT_CLAN_CUSTOM_GOAL";bool fresh=!ui_settings_seen(goal_key);
 float input_width=fmaxf(90,igGetFontSize()*7),buttons=igGetStyle()->ItemSpacing.x*4;
 for(int k=0;k<5;k++){char label[24];snprintf(label,sizeof(label),"%dk",marks[k]/1000);buttons+=action_width(label);}
 float value_width=buttons+8+input_width+(fresh?52:0);
 ImVec2 filter_room;igGetContentRegionAvail(&filter_room);ImVec2 padding=ui_social_window_padding((ImVec2){16,14});
 bool side_by_side=filter_room.x>=2*(value_width+padding.x*2+12);
 float value_height=padding.y*2+igGetTextLineHeightWithSpacing()+igGetFrameHeight()+igGetStyle()->ItemSpacing.y*2;
 if(draft<1||draft>1000000000)value_height+=igGetTextLineHeightWithSpacing();
 if(side_by_side){igBeginTable("##milestone_filter_groups",2,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0);igTableNextColumn();}
 clan_info_card_begin("##milestone_period",(ImVec2){0,value_height});
 igTextDisabled("%s",LocalizeText("TEXT_CLAN_MILESTONE_PERIOD"));igSpacing();clan_period_buttons(period);clan_info_card_end();
 if(side_by_side)igTableNextColumn();else igSpacing();
 clan_info_card_begin("##milestone_value",(ImVec2){0,value_height});igTextDisabled("%s",LocalizeText("TEXT_CLAN_MILESTONE_VALUE"));igSpacing();
 center_row(value_width);
 for(int k=0;k<5;k++){if(k)igSameLine(0,-1);char label[24];snprintf(label,sizeof(label),"%dk",marks[k]/1000);bool active=mark==marks[k]&&changed_at<0;if(active)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonActive]);if(igButton(label,(ImVec2){0,0})){mark=draft=marks[k];changed_at=-1;}if(active)igPopStyleColor(1);}
 igSameLine(0,8);igSetNextItemWidth(input_width);
 if(igInputInt("##clan_custom_goal",&draft,0,0,ImGuiInputTextFlags_CharsDecimal)){changed_at=igGetTime();ui_settings_mark_seen(goal_key);}
 if(igIsItemActive())ui_settings_mark_seen(goal_key);
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(goal_key));
 if(fresh){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(), goal_key);}
 // Never replace the applied filter mid-keystroke or request invalid values.
 if(changed_at>=0&&igGetTime()-changed_at>=1){if(draft>=1&&draft<=1000000000)mark=draft;changed_at=-1;}
 if(draft<1||draft>1000000000)centered_heading(LocalizeText("TEXT_CLAN_CUSTOM_GOAL_RANGE"),(ImVec4){1,.65f,.25f,1});
 clan_info_card_end();if(side_by_side)igEndTable();
 const clan_players* list=clan_milestone_players_want(entry->key,*period,region,day,mark);
 static char expanded[64],context[128];char current[128];snprintf(current,sizeof(current),"%s/%d/%d/%lld/%d",entry->key,*period,region,day,mark);
 if(strcmp(current,context)){snprintf(context,sizeof(context),"%s",current);expanded[0]=0;}
 igSpacing();
 ui_social_begin_child("##clan_milestones",(ImVec2){0,0},0,0);
 ImVec4 muted={.65f,.7f,.75f,1};
 if(!list->answered)centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"),muted);
 else if(!list->count)centered_heading(LocalizeText("TEXT_PERMANENT_GAMES_NONE"),muted);
 else{
  char count[96];snprintf(count,sizeof(count),LocalizeText("TEXT_CLAN_MILESTONE_PLAYERS"),mark,list->total);igTextUnformatted(count,NULL);igSpacing();
  for(int i=0;i<list->count;i++){
   const clan_player* p=&list->list[i];bool open=!strcmp(expanded,p->key);igPushID_Str(p->key);
   const social_profile* profile=p->account?social_get_profile(d,p->account):NULL;
   const char* shown=p->reserved&&p->reserved_name[0]?p->reserved_name:profile?profile->name:p->name;
   igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){10,7});
   if(igBeginTable("##milestone_player",3,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_PadOuterX,(ImVec2){0,0},0)){
    igTableSetupColumn("##expand",ImGuiTableColumnFlags_WidthFixed,igGetFrameHeight(),0);igTableSetupColumn("##player",ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("##summary",ImGuiTableColumnFlags_WidthFixed,igGetFontSize()*11,0);
    igTableNextRow(0,igGetTextLineHeight()*2+14);igTableSetBgColor(ImGuiTableBgTarget_RowBg0,(i&1)?0x0cffffff:0x13000000,-1);igTableSetColumnIndex(0);
    igBeginDisabled(p->other);if(igSmallButton(open?"-##expand":"+##expand")){snprintf(expanded,sizeof(expanded),"%s",open?"":p->key);open=!open;}igEndDisabled();
    igTableSetColumnIndex(1);
    if(igSelectable_Bool(shown,false,0,(ImVec2){0,igGetTextLineHeight()})&&!p->other){
     if(p->account){social_open=true;open_profile(p->account);}
     else{memset(&unclaimed_entry,0,sizeof(unclaimed_entry));unclaimed_entry.reserved=p->reserved;snprintf(unclaimed_entry.name,sizeof(unclaimed_entry.name),"%s",p->name);unclaimed_requested=true;}
    }
    if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
    if(p->account&&p->handle[0])igTextDisabled("@%s",p->handle);else igTextDisabled("%s",LocalizeText(p->reserved?"TEXT_TOP_SCORES_UNCLAIMED":"TEXT_TOP_SCORES_UNREGISTERED"));
    igTableSetColumnIndex(2);igText(LocalizeText("TEXT_CLAN_MILESTONE_COUNT"),p->games);char best[32];clan_dotted_number(p->best,best,sizeof(best));igTextColored(clan_score_color(p->best),"%s",best);igEndTable();
   }
   igPopStyleVar(1);
   if(open){
    const clan_contributions* detail=clan_milestone_games_want(list,p->key,mark);
    if(!detail->answered)centered_heading(LocalizeText("TEXT_UPDATING_0A4E0B71"),muted);
    else{static score_tree_row rows[CLAN_CONTRIBUTIONS_MAX];for(int k=0;k<detail->count;k++)rows[k]=(score_tree_row){detail->games[k].name,detail->games[k].score,detail->games[k].at,detail->games[k].flagged?&detail->games[k].flags:NULL};ImVec2 at;igGetCursorScreenPos(&at);score_tree(d,rows,detail->count,at.x+20,at.y,p->account,p->reserved,true,false,false);if(detail->refreshing)igTextDisabled("...");else if(detail->count<detail->total&&detail->count<CLAN_CONTRIBUTIONS_MAX&&load_more_button())clan_contributions_more();}
    igSpacing();
   }
   igPopID();
  }
 }
 if(list->refreshing)centered_heading("...",muted);else if((list->next_offset<list->total||list->failed)&&load_more_button())clan_players_more(list);
 igEndChild();
}
static void clan_info_popup(const social_snapshot* d,int period,int region,long long day){
 static int section,tracked_period;
 if(clan_info_classic_layout||!clan_info_entry.claimable){clan_info_popup_classic(d,period,region,day);return;}
 if(clan_info_requested){clan_info_requested=false;clan_info_fullscreen=true;tracked_period=period;section=0;igSetNextWindowFocus();}
 if(!clan_info_fullscreen)return;
 ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos(viewport->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(viewport->WorkSize,ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,12}));
 if(igBegin("##claimable_clan_fullscreen",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
  track_social_keyboard_focus();const clan_board_entry* e=&clan_info_entry;ImVec4 accent=clan_entry_color(e),muted={.65f,.7f,.75f,1};
  char back[128];snprintf(back,sizeof(back),"\uea38  %s###clan_info_back",LocalizeText("TEXT_BACK_76900F1B"));if(igButton(back,(ImVec2){96,0}))clan_info_fullscreen=false;
  igSameLine(0,14);igAlignTextToFramePadding();igTextDisabled("%s",LocalizeText("TEXT_TOP_CLANS_CLAIMABLE"));
  ImVec2 origin,room;igGetCursorScreenPos(&origin);igGetContentRegionAvail(&room);corner_link_button("claimable",e->claimable,origin,room.x);igSeparator();
  const clan_board_art* art=clan_board_art_want(e->claimable);
 if(art->id==e->claimable&&art->has_banner){ImVec2 pos;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);float h=fminf(160,room.x/4);draw_picture(art->banner,512,128,pos,(ImVec2){room.x,h});igDummy((ImVec2){room.x,h});}
  clan_info_card_begin("##clan_info_hero",(ImVec2){0,108});
  ImVec2 at;igGetCursorScreenPos(&at);ImDrawList* draw=igGetWindowDrawList();ImU32 ink=igColorConvertFloat4ToU32(accent);
  ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+66,at.y+66},(ink&0xffffff)|0x35000000,10,0);
  if(art->id==e->claimable&&art->has_icon)draw_picture(art->icon,64,64,at,(ImVec2){66,66});
  char badge[24];snprintf(badge,sizeof(badge),"[%s]",e->tag);ImVec2 size;igCalcTextSize(&size,badge,NULL,false,-1);if(!(art->id==e->claimable&&art->has_icon))ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+(66-size.x)*.5f,at.y+(66-size.y)*.5f},ink,badge,NULL);igDummy((ImVec2){66,66});igSameLine(0,18);igBeginGroup();
  ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.35f);igTextColored(accent,"%s",e->name);if(bold)igPopFont();
  char tags[96]="";for(int k=0;k<e->tag_count;k++){char tag[24];snprintf(tag,sizeof(tag),"[%s] ",e->tags[k]);strncat(tags,tag,sizeof(tags)-strlen(tags)-1);}if(!tags[0])snprintf(tags,sizeof(tags),"[%s]",e->tag);igTextColored((ImVec4){1,.72f,.3f,1},"%s",tags);igEndGroup();clan_info_card_end();
  igSpacing();igGetContentRegionAvail(&room);
  if(igBeginTable("##clan_info_layout",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){0,room.y},0)){
   igTableSetupColumn("##clan_summary",ImGuiTableColumnFlags_WidthFixed,fminf(350,room.x*.32f),0);igTableSetupColumn("##clan_detail",ImGuiTableColumnFlags_WidthStretch,1,0);igTableNextColumn();
   clan_info_card_begin("##clan_info_summary",(ImVec2){0,0});clan_info_overview(e);igSpacing();igSeparator();igSpacing();igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TOP_CLANS_CLAIM_INTRO"));igPopTextWrapPos();
   igSpacing();if(igButton(LocalizeLabel("TEXT_REPOSITORY_CLASSIC"),(ImVec2){-1,0})){clan_info_fullscreen=false;clan_info_classic_layout=true;clan_info_requested=true;}clan_info_card_end();
   igTableNextColumn();clan_info_card_begin("##clan_info_detail",(ImVec2){0,0});
   centered_heading("MVP",muted);clan_mvp_link(d,e,true);igSpacing();igSeparator();igSpacing();
   const char* tabs[]={LocalizeText("WEB_031"),LocalizeText("TEXT_TOP_CLANS_TRACKED_PLAYERS"),LocalizeText("TEXT_CLAN_INFO_INSIGHTS"),LocalizeText("TEXT_CLAN_INFO_FLAGGED")};
   for(int k=0;k<4;k++){if(k)igSameLine(0,8);bool selected=section==k;if(selected)igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){accent.x*.4f,accent.y*.4f,accent.z*.4f,1});igPushID_Int(k);if(igButton(tabs[k],(ImVec2){0,0}))section=k;igPopID();if(selected)igPopStyleColor(1);if(k==0&&!ui_settings_seen("TEXT_CLAN_CUSTOM_GOAL")){ImVec2 end;igGetItemRectMax(&end);float badge=ui_settings_new_bubble_for(end.x+6,end.y-igGetFrameHeight(),igGetFrameHeight(), "TEXT_CLAN_CUSTOM_GOAL");igSameLine(0,6);igDummy((ImVec2){badge,igGetFrameHeight()});}}
   // Each tab's contents live in a padded, scrolling area and use the original tables/controls.
   igSpacing();
   if(section==0)clan_info_milestones(d,e,&tracked_period,region,day);
   else if(section==1){clan_period_buttons(&tracked_period);const clan_players* list=clan_players_want(0,e->key,tracked_period,region,day);char count[64];snprintf(count,sizeof(count),LocalizeText("TEXT_TOP_CLANS_PLAYER_COUNT"),list->tracked?list->tracked:list->total);centered_heading(count,muted);igGetContentRegionAvail(&room);clan_players_table(d,list,fmaxf(120,room.y));}
   else if(section==2){if(service.session.token[0])clan_insights_section(e->key,period);else centered_heading(LocalizeText("TEXT_CLIP_LIBRARY_SIGN_IN"),muted);}
   else clan_invalid_section(d,e->key,e->invalid,e->invalid_points,e->invalid_share,period,region,day);
   clan_info_card_end();igEndTable();
  }
  if(!igIsPopupOpen_Str("",ImGuiPopupFlags_AnyPopupId)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))clan_info_fullscreen=false;
 }
 igEnd();igPopStyleVar(1);
}
