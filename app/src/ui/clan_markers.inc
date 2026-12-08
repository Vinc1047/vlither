#define MARKER_ICON_SIZE_KEY "MINIMAP_ICON_SIZE"
#define MARKER_EMOJI_PICKER_KEY "MINIMAP_EMOJI_PICKER"
// A member's marker belongs to this clan, independently of their other clans.
static const social_clan_marker* clan_marker(const social_snapshot* d,social_id team,social_id user){
 for(size_t i=0;i<d->clan_marker_count;i++)if(d->clan_markers[i].team_id==team&&d->clan_markers[i].user_id==user)return &d->clan_markers[i];return NULL;
}
static ImU32 clan_marker_color(unsigned rgb){return 0xff000000|((rgb&255)<<16)|(rgb&0xff00)|((rgb>>16)&255);}
// Lift dark marker colours for the minimap while preserving their hue and stored selection.
static ImU32 clan_marker_bright_color(ImU32 color){
 float r=color&255,g=(color>>8)&255,b=(color>>16)&255;
 float maximum=fmaxf(r,fmaxf(g,b)),scale=maximum>0?fmaxf(1,225/maximum):1;
 r=fminf(255,r*scale);g=fminf(255,g*scale);b=fminf(255,b*scale);
 return 0xff000000|(unsigned)roundf(r+(255-r)*.12f)|((unsigned)roundf(g+(255-g)*.12f)<<8)|((unsigned)roundf(b+(255-b)*.12f)<<16);
}
static void draw_clan_marker(ImDrawList* draw,ImVec2 center,float size,const social_clan_marker* marker,ImU32 fallback){
 if(marker&&marker->kind==2&&marker->has_image){
  ImVec2 low={center.x-size*.5f,center.y-size*.5f},high={center.x+size*.5f,center.y+size*.5f};
  if(!picture_atlas_draw(draw,marker->image,32,32,low,high,2))for(int y=0;y<32;y++)for(int x=0;x<32;x++)if(marker->image[y*32+x]>>24)ImDrawList_AddRectFilled(draw,(ImVec2){low.x+x*size/32,low.y+y*size/32},(ImVec2){low.x+(x+1)*size/32,low.y+(y+1)*size/32},marker->image[y*32+x],0,0);
 }else if(marker&&marker->kind==1&&marker->emoji[0]){
  ImVec2 extent;ImFont_CalcTextSizeA(&extent,igGetFont(),size,FLT_MAX,0,marker->emoji,NULL,NULL);float scale=fminf(1,size/fmaxf(1,extent.x));
  ImDrawList_AddText_FontPtr(draw,igGetFont(),size*scale,(ImVec2){center.x-extent.x*scale*.5f,center.y-size*scale*.5f},0xffffffff,marker->emoji,NULL,0,NULL);
 }else{ImDrawList_AddCircleFilled(draw,center,size*.35f+1.5f,0xff181818,20);ImDrawList_AddCircleFilled(draw,center,size*.35f,marker?clan_marker_color(marker->color):fallback,20);}
}
// The size an image or emoji marker is drawn at in the marker lists: the player's minimap icon size (2026-11-23), so
// the lists show what the minimap will. Plain dots keep their size, as on the minimap.
static float clan_marker_list_size(const social_clan_marker* marker,float base){
 int percent=social_env?social_env->usr->usrs.marker_icon_percent:MARKER_ICON_DEFAULT;if(percent<100||percent>180)percent=MARKER_ICON_DEFAULT;
 return marker&&marker->kind!=0?base*percent/100.f:base;
}
// Only a marker actually drawn for the local player suppresses the shader's standard dot.
static void draw_clan_minimap_marker(tenv* env,ImDrawList* draw,ImVec2 center,float size,const social_clan_marker* marker,ImU32 fallback,bool mine){
 if(mine&&marker)env->usr->r->global.minimap_player_hidden=1;
 if(!marker||marker->kind==0){
  ImU32 bright=clan_marker_bright_color(marker?clan_marker_color(marker->color):fallback);
  float radius=size*.35f;
  ImDrawList_AddCircleFilled(draw,center,radius+3,(bright&0xffffff)|0x30000000,24);
  ImDrawList_AddCircleFilled(draw,center,radius+1.5f,0xff202020,24);
  ImDrawList_AddCircleFilled(draw,center,radius,bright,24);
 }else draw_clan_marker(draw,center,size*(env->usr->usrs.marker_icon_percent>=100&&env->usr->usrs.marker_icon_percent<=180?env->usr->usrs.marker_icon_percent:MARKER_ICON_DEFAULT)/100.f,marker,fallback);
}
static const social_clan_marker* active_clan_marker(const social_snapshot* d,social_id user){
 const social_profile* me=social_get_profile(d,d->self_id);if(!me)return NULL;
 const social_membership* member=social_get_membership(d,me->active_team_id,user);if(!member||social_is_suspended(member))return NULL;
 return clan_marker(d,me->active_team_id,user);
}
static bool clan_color_available(const social_snapshot* d,social_id team,unsigned color){
 for(size_t i=0;i<d->clan_marker_count;i++){const social_clan_marker* m=&d->clan_markers[i];if(m->team_id==team&&m->user_id!=d->self_id&&m->color==color)return false;}return true;
}
// Checkboxes act as one exclusive choice; clicking the active choice leaves it selected.
static bool clan_marker_choice(const char* label,int which,int* active){bool selected=*active==which;if(igCheckbox(label,&selected)&&selected){*active=which;return true;}return false;}
static const char* clan_marker_picker_discovery(const social_profile* profile){
 if(!profile||!profile->verified)return NULL;
 if(!ui_settings_seen(MARKER_EMOJI_PICKER_KEY))return MARKER_EMOJI_PICKER_KEY;
 if(!ui_settings_seen(CLAN_MARKER_EDITOR_KEY))return CLAN_MARKER_EDITOR_KEY;
 return NULL;
}
static void draw_clan_team(const social_snapshot* d,const social_team* team){
 igSpacing();igSeparatorText(LocalizeText("TEXT_CLAN_PRIVACY_SECTION"));igSpacing();
 const social_profile* me=social_get_profile(d,d->self_id);if(me){bool use_display=(me->hidden_fields&SOCIAL_USE_CLAN_GAME_NAME)==0;
 if(igCheckbox(LocalizeLabel("TEXT_USE_DISPLAY_NAME"),&use_display))run((social_command){.action=SOCIAL_SET_PRIVACY,.value=(int)(use_display?me->hidden_fields&~SOCIAL_USE_CLAN_GAME_NAME:me->hidden_fields|SOCIAL_USE_CLAN_GAME_NAME)});
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_USE_DISPLAY_NAME_HINT"));igSpacing();}

 igSeparatorText(LocalizeText("TEXT_CLAN_GAMEPLAY_TEAM"));
 igTextWrapped("%s",LocalizeText("TEXT_CLAN_MARKER_HINT"));igSpacing();
 const social_clan_marker* own=clan_marker(d,team->id,d->self_id);
 static float color[3];static char emoji[64];static int marker_kind;static char* image_asset;static social_clan_marker draft;
 ImVec2 button_room,button_text;igGetContentRegionAvail(&button_room);igCalcTextSize(&button_text,LocalizeText("TEXT_CLAN_CONFIGURE_MARKER"),NULL,false,-1);float button_width=fminf(button_room.x,fmaxf(240,button_text.x+32));
 igSetCursorPosX(igGetCursorPosX()+(button_room.x-button_width)*.5f);
 igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.15f,.43f,.24f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.56f,.31f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.12f,.35f,.2f,1});
 if(igButton(LocalizeLabel("TEXT_CLAN_CONFIGURE_MARKER"),(ImVec2){button_width,igGetFrameHeight()+8})){
  free(image_asset);image_asset=NULL;clan_marker_editor_forget();memset(&draft,0,sizeof(draft));if(own)draft=*own;
  marker_kind=own?own->kind:0;unsigned rgb=own?own->color:0x64b5ff;color[0]=(rgb>>16)/255.f;color[1]=((rgb>>8)&255)/255.f;color[2]=(rgb&255)/255.f;snprintf(emoji,sizeof(emoji),"%s",own?own->emoji:"");
  igOpenPopup_Str(LocalizeLabel("TEXT_CLAN_MARKER_SETTINGS"),0);
 }igPopStyleColor(3);
 // Lead to the next unseen control in the marker dialog.
 const char* discovery=clan_marker_picker_discovery(me);
 if(!discovery&&!ui_settings_seen(MARKER_ICON_SIZE_KEY))discovery=MARKER_ICON_SIZE_KEY;
 if(discovery){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()*.5f,lo.y-6,12,discovery);}

 igSetNextWindowSize((ImVec2){560,0},ImGuiCond_Appearing);ImVec2 popup_center;ImGuiViewport_GetCenter(&popup_center,igGetMainViewport());igSetNextWindowPos(popup_center,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,18}));igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,8);
 if(igBeginPopupModal(LocalizeLabel("TEXT_CLAN_MARKER_SETTINGS"),NULL,ImGuiWindowFlags_AlwaysAutoResize)){
 const social_profile* self=social_get_profile(d,d->self_id);bool verified=self&&self->verified;int marker_side=self&&self->vip?32:16;
 draft.kind=marker_kind;draft.color=((unsigned)roundf(color[0]*255)<<16)|((unsigned)roundf(color[1]*255)<<8)|(unsigned)roundf(color[2]*255);snprintf(draft.emoji,sizeof(draft.emoji),"%s",emoji);
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,(ImVec4){.1f,.15f,.19f,1});ui_social_begin_child("##marker_summary",(ImVec2){0,82},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);
 ImVec2 summary;igGetCursorScreenPos(&summary);draw_clan_marker(igGetWindowDrawList(),(ImVec2){summary.x+28,summary.y+24},44,&draft,0xffeeeeee);igDummy((ImVec2){62,48});igSameLine(0,12);igBeginGroup();igTextColored((ImVec4){.55f,.85f,.65f,1},"%s",LocalizeText("TEXT_CLAN_YOUR_MARKER"));igTextUnformatted(self?self->name:"",NULL);igEndGroup();igEndChild();igPopStyleColor(1);
 igSpacing();igTextDisabled("%s",LocalizeText("TEXT_CLAN_MARKER_IMMEDIATE"));igSeparator();
 unsigned rgb=((unsigned)roundf(color[0]*255)<<16)|((unsigned)roundf(color[1]*255)<<8)|(unsigned)roundf(color[2]*255);
 bool available=rgb&&clan_color_available(d,team->id,rgb);
 // Align each category checkbox with its control, keeping all three controls in one column.
 const char* choice_keys[]={"TEXT_CLAN_MARKER_COLOR_SECTION","TEXT_CLAN_MARKER_EMOJI","TEXT_CLAN_MARKER_IMAGE"};float choice_width=0;
 for(int i=0;i<3;i++){ImVec2 size;igCalcTextSize(&size,LocalizeText(choice_keys[i]),NULL,true,-1);choice_width=fmaxf(choice_width,size.x);}
 float controls_x=igGetCursorPosX()+igGetFrameHeight()+igGetStyle()->ItemInnerSpacing.x+choice_width+16;

 clan_marker_choice(LocalizeLabel("TEXT_CLAN_MARKER_COLOR_SECTION"),0,&marker_kind);
 igSameLine(controls_x,0);igBeginDisabled(marker_kind!=0);igSetNextItemWidth(180);
 if(igColorEdit3("##marker_color",color,ImGuiColorEditFlags_NoInputs)){
  rgb=((unsigned)roundf(color[0]*255)<<16)|((unsigned)roundf(color[1]*255)<<8)|(unsigned)roundf(color[2]*255);available=rgb&&clan_color_available(d,team->id,rgb);

 }
 igSameLine(0,12);igTextColored(available?(ImVec4){.45f,.85f,.55f,1}:(ImVec4){1,.55f,.35f,1},"%s",LocalizeText(available?"TEXT_CLAN_COLOR_AVAILABLE":"TEXT_CLAN_COLOR_TAKEN"));igEndDisabled();igSeparator();
 igBeginDisabled(!verified);
 if(clan_marker_choice(LocalizeLabel("TEXT_CLAN_MARKER_EMOJI"),1,&marker_kind)){if(!emoji[0])snprintf(emoji,sizeof(emoji),"%s","🙂");}
 igSameLine(controls_x,0);igBeginDisabled(marker_kind!=1);
 igSetNextItemWidth(180);igInputTextWithHint("##marker_emoji",LocalizeText("TEXT_CLAN_EMOJI_HINT"),emoji,sizeof(emoji),0,NULL,NULL);

 igSameLine(0,6);uint32_t picked;
 if(emoji_icon_picker("##marker_emoji_picker","##marker_emoji_options",verified?MARKER_EMOJI_PICKER_KEY:NULL,&picked))emoji_utf8(picked,emoji);
 igEndDisabled();igSeparator();
 int before_kind=marker_kind;
 if(clan_marker_choice(LocalizeLabel("TEXT_CLAN_MARKER_IMAGE"),2,&marker_kind)){
  // A picture opens the image editor (clan_emoji_editor.inc): it is used once the editor's Use picture is clicked.
  if(!image_asset&&!(own&&own->has_image)&&!clan_marker_editor_choose(marker_side))marker_kind=before_kind;
 }
 igSameLine(controls_x,0);igBeginDisabled(marker_kind!=2);
 if(igButton(LocalizeLabel("TEXT_CLAN_UPLOAD_MARKER"),(ImVec2){0,0}))clan_marker_editor_choose(marker_side);
 // The editor came later: its own New bubble beside Upload until it is shown.
 if(verified&&!ui_settings_seen(CLAN_MARKER_EDITOR_KEY)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+6,lo.y,hi.y-lo.y,CLAN_MARKER_EDITOR_KEY);igSameLine(0,ui_settings_new_bubble_width()+12);}
 else igSameLine(0,-1);
 igBeginDisabled(!clan_marker_editor_has());if(igButton(LocalizeLabel("TEXT_CLAN_MARKER_EDIT"),(ImVec2){0,0}))clan_marker_editor_reopen(marker_side);igEndDisabled();
 igEndDisabled();igEndDisabled();igSpacing();
 {char* edited=NULL;if(clan_marker_editor_popup(&edited)){free(image_asset);image_asset=edited;clan_marker_editor_pixels(draft.image);draft.has_image=true;}}
 if(!verified){igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.74f,.4f,1});igTextWrapped("%s",LocalizeText("TEXT_CLAN_MARKER_VERIFIED_ONLY"));igPopStyleColor(1);}
 else{ImVec2 vip_at;igGetCursorScreenPos(&vip_at);ui_social_vip_icon(vip_at.x,vip_at.y,igGetTextLineHeight(),1);igDummy((ImVec2){igGetTextLineHeight(),igGetTextLineHeight()});igSameLine(0,6);igTextWrapped("%s",LocalizeText(self->vip?"TEXT_CLAN_MARKER_VIP_SIZE":"TEXT_CLAN_MARKER_NORMAL_SIZE"));}
 if(image_asset)igTextColored((ImVec4){.5f,.85f,.6f,1},"%s",LocalizeText("TEXT_CLAN_MARKER_IMAGE_READY"));
 // How big pictures and emojis are on the minimap (2026-11-23): a setting of this computer, saved at once; it does not
 // touch a plain dot. A later addition: its own New bubble (also on the Configure marker button) until it is used.
 if(social_env){igSeparator();user_settings* u=&social_env->usr->usrs;bool icon=marker_kind!=0;
  igBeginDisabled(!icon);igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_MARKER_ICON_SIZE"),NULL);
  if(!ui_settings_seen(MARKER_ICON_SIZE_KEY)){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);igSameLine(0,8);ImVec2 at;igGetCursorScreenPos(&at);float w=ui_settings_new_bubble_for(at.x,at.y,hi.y-lo.y,MARKER_ICON_SIZE_KEY);igDummy((ImVec2){w,hi.y-lo.y});}
  igSameLine(controls_x,0);igSetNextItemWidth(220);
  if(igSliderInt("##marker_icon_size",&u->marker_icon_percent,100,180,"%d%%",ImGuiSliderFlags_AlwaysClamp)){ui_settings_mark_seen(MARKER_ICON_SIZE_KEY);save_user_settings(u);}
  igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText(icon?"TEXT_MARKER_ICON_SIZE_TIP":"TEXT_MARKER_ICON_SIZE_DOT"));}
 igSpacing();igSeparator();igGetContentRegionAvail(&button_room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(button_room.x-252)*.5f));
 bool valid=marker_kind==0?available:verified&&(marker_kind==1?emoji[0]!=0:image_asset||(own&&own->has_image));
 igBeginDisabled(!valid);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.15f,.43f,.24f,1});
 if(igButton(LocalizeLabel("TEXT_SAVE_1509F561"),(ImVec2){120,0})){
  social_command command={.action=SOCIAL_SET_CLAN_MARKER,.team_id=team->id,.value=marker_kind,.duration_seconds=rgb,.text=marker_kind==1?emoji:NULL,.asset=marker_kind==2?image_asset:NULL};
  if(run(command)){free(image_asset);image_asset=NULL;clan_marker_editor_forget();igCloseCurrentPopup();}
 }igPopStyleColor(1);igEndDisabled();igSameLine(0,12);
 if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){120,0})){free(image_asset);image_asset=NULL;clan_marker_editor_forget();igCloseCurrentPopup();}igEndPopup();
 }else{free(image_asset);image_asset=NULL;}igPopStyleVar(2);igSpacing();
 if(igBeginTable("##clan_team_markers",3,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_ScrollY,(ImVec2){0,0},0)){
  igTableSetupColumn(LocalizeText("TEXT_MEMBERS_1044A4C0"),ImGuiTableColumnFlags_WidthStretch,1,0);
  igTableSetupColumn(LocalizeText("TEXT_CLAN_MARKER"),ImGuiTableColumnFlags_WidthFixed,fmaxf(80,clan_marker_list_size(&(social_clan_marker){.kind=1},24)+12),0);
  igTableSetupColumn(LocalizeText("TEXT_UPLOAD_QUEUE_STATUS"),ImGuiTableColumnFlags_WidthFixed,140,0);igTableHeadersRow();
  for(size_t i=0;i<d->membership_count;i++){const social_membership* member=&d->memberships[i];if(member->team_id!=team->id)continue;
   const social_clan_marker* marker=clan_marker(d,team->id,member->user_id);igPushID_Int(member->user_id);igTableNextRow(0,32);igTableSetColumnIndex(0);user_link(d,member->user_id,name_of(d,member->user_id));
   igTableSetColumnIndex(1);ImVec2 pos;igGetCursorScreenPos(&pos);float icon=clan_marker_list_size(marker,24);draw_clan_marker(igGetWindowDrawList(),(ImVec2){pos.x+fmaxf(14,icon*.5f+2),pos.y+fmaxf(14,icon*.5f+2)},icon,marker,0xffffffff);igDummy((ImVec2){fmaxf(28,icon+4),fmaxf(28,icon+4)});
   igTableSetColumnIndex(2);if(social_is_suspended(member))igTextDisabled("%s",LocalizeText("TEXT_CLAN_MARKER_SUSPENDED"));else if(marker){if(marker->kind==0)igTextColored((ImVec4){((marker->color>>16)&255)/255.f,((marker->color>>8)&255)/255.f,(marker->color&255)/255.f,1},"#%06X",marker->color);else igTextDisabled("%s",LocalizeText(marker->kind==1?"TEXT_CLAN_MARKER_EMOJI":"TEXT_CLAN_MARKER_IMAGE"));}igPopID();
  }igEndTable();
 }
}
