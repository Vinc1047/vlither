// File:   app/src/ui/clan_info_modern.inc
// Author: Vinc1047
// Added:  before 2026-12-06
// Last Edited by: Vinc1047 [2026-12-07]
//
// Notes:
//  - Included by social_ui.c after clan_fullscreen.inc; the classic popup stays one click away.
//  - Member Cards (2026-12-07): the clan's Clan Member Cards, always public for claimable clans, New key
//    CLAN_CLAIMABLE_CARDS. Achievements (the clan-made ones) are DEV WIP, developers only.

// Fullscreen claimable-clan page, built like the Vlither-Social clan page (clan_fullscreen.inc): a hero with the
// banner, picture, name, tags and stat tiles, a section list on the left and the chosen section in a card. Included
// by social_ui.c after clan_fullscreen.inc. The original renderer (clan_info_popup_classic) stays one click away.
static void clan_info_card_begin(const char* id,ImVec2 size){
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.105f,.135f,.16f,1});
 igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,8);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
 ui_social_begin_child(id,size,ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
}
static void clan_info_card_end(void){igEndChild();igPopStyleVar(2);igPopStyleColor(1);}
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
 for(int k=0;k<5;k++){if(k)igSameLine(0,-1);char label[24];snprintf(label,sizeof(label),"%dk",marks[k]/1000);bool active=mark==marks[k]&&changed_at<0;if(active)igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_ButtonActive]);igPushStyleColor_Vec4(ImGuiCol_Text,milestone_score_color(marks[k]));if(igButton(label,(ImVec2){0,0})){mark=draft=marks[k];changed_at=-1;}igPopStyleColor(active?2:1);}
 igSameLine(0,8);igSetNextItemWidth(input_width);
 if(igInputInt("##clan_custom_goal",&draft,0,0,ImGuiInputTextFlags_CharsDecimal)){changed_at=igGetTime();ui_settings_mark_seen(goal_key);}
 if(igIsItemActive())ui_settings_mark_seen(goal_key);
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText(goal_key));
 if(fresh){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(), goal_key);}
 // Never replace the applied filter mid-keystroke or request invalid values.
 if(changed_at>=0&&igGetTime()-changed_at>=1){if(draft>=1&&draft<=1000000000)mark=draft;changed_at=-1;}
 if(draft<1||draft>1000000000)centered_heading(LocalizeText("TEXT_CLAN_CUSTOM_GOAL_RANGE"),(ImVec4){1,.65f,.25f,1});
 clan_info_card_end();if(side_by_side)igEndTable();
 igSpacing();
 clan_milestone_list(d,"##clan_milestones",entry->key,*period,region,day,mark,0);
}
// The claimable page's sections; ids apart from the clan page's in clan_nav_row.
enum {CLAN_INFO_STATS,CLAN_INFO_MILESTONES,CLAN_INFO_ACHIEVEMENTS,CLAN_INFO_CARDS};
static const char* clan_info_section_key(int section){return section==CLAN_INFO_MILESTONES?"WEB_031":section==CLAN_INFO_ACHIEVEMENTS?"TEXT_CLAN_ACHIEVEMENTS":section==CLAN_INFO_CARDS?"TEXT_CLAN_MEMBER_CARDS":"TEXT_CLAN_STATS_TAB";}
// The hero, as clan_fullscreen_hero draws a clan's: the claimable art (banner as a cover, picture), else the
// clan colour and its tag on a plate. Tiles lead to their sections.
static void clan_info_hero(const clan_board_entry* e,int* section){
 ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
 float height=fminf(230,fmaxf(170,room.x/7));ImVec2 end={at.x+room.x,at.y+height};
 ImDrawList* draw=igGetWindowDrawList();ImVec4 accent=clan_entry_color(e);ImU32 ink=igColorConvertFloat4ToU32(accent);
 const clan_board_art* art=clan_board_art_want(e->claimable);bool banner=art->id==e->claimable&&art->has_banner,picture=art->id==e->claimable&&art->has_icon;
 ImDrawList_PushClipRect(draw,at,end,true);
 if(banner){ImDrawList_AddRectFilled(draw,at,end,0xff1e1a16,12,0);
  float h=room.x*128/512.f;if(h<height)h=height;float w=h*512/128.f;
  draw_picture(art->banner,512,128,(ImVec2){at.x+(room.x-w)*.5f,at.y+(height-h)*.5f},(ImVec2){w,h});
  ImDrawList_AddRectFilledMultiColor(draw,at,end,0xe8100c0a,0x50100c0a,0x50100c0a,0xe8100c0a);
  ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){at.x,end.y-height*.45f},end,0x00100c0a,0x00100c0a,0xd0100c0a,0xd0100c0a);}
 else{ImDrawList_AddRectFilledMultiColor(draw,at,end,(ink&0xffffff)|0x50000000,0x30100c0a,0x30100c0a,(ink&0xffffff)|0x30000000);
  ImDrawList_AddRectFilledMultiColor(draw,at,end,0x90100c0a,0x20100c0a,0x20100c0a,0x90100c0a);}
 ImDrawList_PopClipRect(draw);
 ImDrawList_AddRect(draw,at,end,(ink&0xffffff)|0x80000000,12,0,1.5f);
 corner_link_button("claimable",e->claimable,(ImVec2){at.x-8,at.y+8},room.x);
 float side=fminf(112,height-56),pad=24;ImVec2 icon={at.x+pad,at.y+(height-side)*.5f};
 if(picture)draw_picture(art->icon,64,64,icon,(ImVec2){side,side});
 else{ImDrawList_AddRectFilled(draw,icon,(ImVec2){icon.x+side,icon.y+side},0xc0201c18,13,0);char badge[24];snprintf(badge,sizeof(badge),"[%s]",e->tag);ImVec2 size;igCalcTextSize(&size,badge,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){icon.x+(side-size.x)*.5f,icon.y+(side-size.y)*.5f},ink,badge,NULL);}
 float tile_w=fminf(190,fmaxf(130,room.x*.11f)),tile_h=(height-pad*2-10)*.5f,gap=10;bool tiles=room.x>=side+pad*3+tile_w*2+gap+360;
 float text_right=tiles?end.x-pad-tile_w*2-gap-pad:end.x-pad;
 float x=icon.x+side+22,font=igGetFontSize(),y=icon.y+2,name_size=font*2.1f;
 ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;
 ImDrawList_PushClipRect(draw,(ImVec2){x,at.y},(ImVec2){text_right,end.y},true);
 if(bold)ImDrawList_AddText_FontPtr(draw,bold,name_size,(ImVec2){x,y},0xffffffff,e->name,NULL,0,NULL);else ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},0xffffffff,e->name,NULL);
 y+=name_size+6;
 char tags[96]="";for(int k=0;k<e->tag_count;k++){char tag[24];snprintf(tag,sizeof(tag),"[%s] ",e->tags[k]);strncat(tags,tag,sizeof(tags)-strlen(tags)-1);}if(!tags[0])snprintf(tags,sizeof(tags),"[%s]",e->tag);
 if(bold)ImDrawList_AddText_FontPtr(draw,bold,font*1.2f,(ImVec2){x,y},ink,tags,NULL,0,NULL);else ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},ink,tags,NULL);
 y+=font*1.2f+10;
 char facts[200];
 if(e->region>0&&e->region<SOCIAL_REGIONS)snprintf(facts,sizeof(facts),"%s %s   \xc2\xb7   %s",region_globes[e->region],LocalizeText(region_names[e->region]),LocalizeText("TEXT_TOP_CLANS_CLAIMABLE"));
 else snprintf(facts,sizeof(facts),"%s",LocalizeText("TEXT_TOP_CLANS_CLAIMABLE"));
 ImDrawList_AddText_Vec2(draw,(ImVec2){x,y},0xffc8d0d8,facts,NULL);
 ImDrawList_PopClipRect(draw);
 if(tiles){
  float tx=end.x-pad-tile_w*2-gap,ty=at.y+pad;char value[48];
  snprintf(value,sizeof(value),"%d",e->points);
  if(clan_fullscreen_tile((ImVec2){tx,ty},(ImVec2){tile_w,tile_h},0xe99e,value,LocalizeText("TEXT_TOP_CLANS_POINTS"),(ImVec4){1,.82f,.3f,1},-1,true))*section=CLAN_INFO_STATS;
  snprintf(value,sizeof(value),"%d",e->players);
  if(clan_fullscreen_tile((ImVec2){tx+tile_w+gap,ty},(ImVec2){tile_w,tile_h},0xe972,value,LocalizeText("TEXT_TOP_CLANS_TRACKED"),accent,-1,true))*section=CLAN_INFO_STATS;
  clan_dotted_number(e->best,value,sizeof(value));
  if(clan_fullscreen_tile((ImVec2){tx,ty+tile_h+gap},(ImVec2){tile_w,tile_h},0xe9d9,value,LocalizeText("TEXT_BEST_SCORE_603E8742"),(ImVec4){.45f,.75f,1,1},-1,true))*section=CLAN_INFO_MILESTONES;
  snprintf(value,sizeof(value),"%d",e->score_50k);
  if(clan_fullscreen_tile((ImVec2){tx+tile_w+gap,ty+tile_h+gap},(ImVec2){tile_w,tile_h},0xe953,value,LocalizeText("WEB_GAMES_50K"),(ImVec4){.8f,.5f,.3f,1},-1,true))*section=CLAN_INFO_MILESTONES;
 }
 igSetCursorScreenPos(at);igDummy((ImVec2){room.x,height});
}
static void clan_info_nav(int* section){
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,6);
 ui_social_begin_child("claimable_nav",(ImVec2){igGetFontSize()*14,0},ImGuiChildFlags_Borders,0);
 if(clan_nav_row(100,0xe99e,"TEXT_CLAN_STATS_TAB",0,0,0,*section==CLAN_INFO_STATS,-1))*section=CLAN_INFO_STATS;
 if(clan_nav_row(101,0xe9d9,"WEB_031",0,0,0,*section==CLAN_INFO_MILESTONES,-1))*section=CLAN_INFO_MILESTONES;
 // the custom goal came later than Milestones: its bubble shows the way there until the field is used
 if(!ui_settings_seen("TEXT_CLAN_CUSTOM_GOAL")&&*section!=CLAN_INFO_MILESTONES){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"TEXT_CLAN_CUSTOM_GOAL");}
 // Member Cards (clan_competition.inc): added after the page, so with its own New bubble, seen once a card is shown.
 if(clan_nav_row(103,0xe972,"TEXT_CLAN_MEMBER_CARDS",0,0,0,*section==CLAN_INFO_CARDS,-1))*section=CLAN_INFO_CARDS;
 if(!ui_settings_seen("CLAN_CLAIMABLE_CARDS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,"CLAN_CLAIMABLE_CARDS");}
 // Achievements (clan_achievements_ui.inc): the clan-made ones, DEV WIP, developers only.
 if(ui_social_is_developer()){
  if(clan_nav_row(102,0xe9d9,"TEXT_CLAN_ACHIEVEMENTS",0,0,0,*section==CLAN_INFO_ACHIEVEMENTS,-1))*section=CLAN_INFO_ACHIEVEMENTS;
  if(*section!=CLAN_INFO_ACHIEVEMENTS&&!ui_settings_seen(CLAN_ACH_KEY)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()-6,lo.y,hi.y-lo.y,CLAN_ACH_KEY);}
 }else if(*section==CLAN_INFO_ACHIEVEMENTS)*section=CLAN_INFO_STATS;
 // how to claim it, under the sections as the clan page has Manage there
 igSpacing();igSeparator();igSpacing();igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_TOP_CLANS_CLAIM_INTRO"));igPopTextWrapPos();
 igEndChild();igPopStyleVar(1);igPopStyleColor(1);
}
static void clan_info_popup(const social_snapshot* d,int period,int region,long long day){
 static int section,milestone_period;
 if(clan_info_classic_layout||!clan_info_entry.claimable){clan_info_popup_classic(d,period,region,day);return;}
 if(clan_info_requested){clan_info_requested=false;clan_info_fullscreen=true;milestone_period=period;clan_tracked_period=period;section=CLAN_INFO_STATS;igSetNextWindowFocus();}
 if(!clan_info_fullscreen)return;
 ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos(viewport->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(viewport->WorkSize,ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,14}));
 bool visible=igBegin("##claimable_clan_fullscreen",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
 igPopStyleVar(1);
 // the same see-through panels over one theme background as the clan page
 if(visible)ui_social_theme_background();
 ImVec4 glass=igGetStyle()->Colors[ImGuiCol_WindowBg];glass.w=.45f;ImVec4 glass_card=glass;glass_card.w=.55f;
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,glass);
 if(visible){
  track_social_keyboard_focus();const clan_board_entry* e=&clan_info_entry;
  char back[128];snprintf(back,sizeof(back),"  %s###clan_info_back",LocalizeText("TEXT_BACK_76900F1B"));if(igButton(back,(ImVec2){0,0}))clan_info_fullscreen=false;
  igSameLine(0,14);igAlignTextToFramePadding();igTextDisabled("%s  \xe2\x80\xba  %s",LocalizeText("TEXT_TOP_CLANS_CLAIMABLE"),LocalizeText(clan_info_section_key(section)));
  {const char* label=LocalizeLabel("TEXT_REPOSITORY_CLASSIC");float w=action_width(label);igSameLine(0,8);ImVec2 room;igGetContentRegionAvail(&room);if(room.x>w)igSetCursorPosX(igGetCursorPosX()+room.x-w);
   if(igButton(label,(ImVec2){0,0})){clan_info_fullscreen=false;clan_info_classic_layout=true;clan_info_requested=true;}}
  igSpacing();
  clan_info_hero(e,&section);
  igSpacing();igSpacing();
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){10,10}));clan_info_nav(&section);igPopStyleVar(1);
  igSameLine(0,16);
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,glass_card);igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,10);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){22,16}));
  ui_social_begin_child("##claimable_section",(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0);
  igPopStyleVar(2);igPopStyleColor(1);
  {ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;if(bold)igPushFont(bold,bold->LegacySize*1.3f);
   igTextUnformatted(LocalizeText(clan_info_section_key(section)),NULL);if(bold)igPopFont();}
  igSeparator();igSpacing();
  igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){0,0,0,0});ui_social_begin_child("##claimable_section_body",(ImVec2){0,0},0,0);igPopStyleColor(1);
  // Stats is the clan page's own (tiles, MVP, Insight, discarded scores, tracked players); the board's entry fills
  // in while the Stats board has not loaded this clan.
  if(section==CLAN_INFO_STATS){clan_stats_fallback=e;clan_stats_view_key(d,e->key,clan_entry_color(e));clan_stats_fallback=NULL;}
  else if(section==CLAN_INFO_ACHIEVEMENTS){char key[16];snprintf(key,sizeof(key),"c%u",(unsigned)e->claimable);draw_clan_achievements(key);}
  else if(section==CLAN_INFO_CARDS)clan_claimable_member_cards(d,e->claimable,clan_entry_color(e));
  else clan_info_milestones(d,e,&milestone_period,region,day);
  igDummy((ImVec2){0,0});
  igEndChild();
  igEndChild();
  if(!igIsPopupOpen_Str("",ImGuiPopupFlags_AnyPopupId)&&igIsKeyPressed_Bool(ImGuiKey_Escape,false))clan_info_fullscreen=false;
 }
 igPopStyleColor(1);igEnd();
}
