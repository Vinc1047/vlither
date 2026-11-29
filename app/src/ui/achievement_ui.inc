static texture* achievement_texture;
static VkDescriptorSet achievement_texture_set;
static bool achievement_open;
static int achievement_select_frame=-1;
static social_id achievement_owner,achievement_selected;
static char achievement_selected_definition[48];
// The enlarged view of all of one player's achievements, a column per tier.
static bool achievement_list_open;
static social_id achievement_list_owner;
static int achievement_list_shown_frame=-1;
static void achievement_list_show(social_id owner){achievement_list_owner=owner;raise_window(&achievement_list_open);achievement_list_shown_frame=igGetFrameCount();}
static void reset_achievement_window(void){achievement_list_open=false;achievement_list_owner=0;achievement_open=false;achievement_owner=achievement_selected=0;achievement_selected_definition[0]=0;}
static ImVec4 achievement_tier_color(int tier){const ImVec4 colors[]={{.72f,.43f,.27f,1},{.7f,.76f,.8f,1},{.95f,.75f,.23f,1},{.35f,.78f,1,1}};return colors[tier>=0&&tier<4?tier:0];}
static const social_achievement_definition* achievement_definition(const social_snapshot* d,const char* id){for(size_t i=0;i<d->achievement_catalog_count;i++)if(!strcmp(d->achievement_catalog[i].id,id))return &d->achievement_catalog[i];return NULL;}
static const social_achievement* achievement_record(const social_snapshot* d,social_id user,const char* id){for(size_t i=0;i<d->achievement_count;i++)if(d->achievements[i].user==user&&!strcmp(d->achievements[i].definition,id))return &d->achievements[i];return NULL;}
static const social_achievement* achievement_by_id(const social_snapshot* d,social_id id){for(size_t i=0;i<d->achievement_count;i++)if(d->achievements[i].id==id)return &d->achievements[i];for(size_t i=0;i<d->achievement_activity_count;i++)if(d->achievement_activity[i].id==id)return &d->achievement_activity[i];return NULL;}
// Titles and descriptions are translated by achievement ID (ACH_<ID>_NAME and
// ACH_<ID>_DESCRIPTION), so rewording them on the server cannot break a
// translation. Achievements without an entry fall back to the server's text.
static const char* achievement_text(const social_achievement_definition* definition,bool description){
 char key[96];size_t n=(size_t)snprintf(key,sizeof(key),"ACH_");
 for(const char* c=definition->id;*c&&n<sizeof(key)-16;c++)key[n++]=(char)toupper((unsigned char)*c);
 snprintf(key+n,sizeof(key)-n,description?"_DESCRIPTION":"_NAME");
 const char* text=LocalizeText(key);
 return strncmp(text,"unknown_",8)?text:LocalizeLegacyText(description?definition->description:definition->title);
}
static void achievement_select(social_id owner,const social_achievement_definition* definition,const social_achievement* record){achievement_owner=owner;achievement_selected=record?record->id:0;snprintf(achievement_selected_definition,sizeof(achievement_selected_definition),"%s",definition->id);raise_window(&achievement_open);achievement_select_frame=igGetFrameCount();}
// Appearance > Enhanced Visuals: the glow on unlocked achievements.
static bool enhanced_visuals(void){return social_env&&social_env->usr->usrs.enhanced_visuals;}
// A soft halo in the tier's colour that slowly breathes, drawn behind an unlocked medal.
static void achievement_glow(ImVec2 pos,float size,int tier){
 ImDrawList* draw=igGetWindowDrawList();ImVec4 color=achievement_tier_color(tier);ImVec2 center={pos.x+size*.5f,pos.y+size*.5f};
 float pulse=.5f+.5f*sinf((float)igGetTime()*2.2f+tier);
 for(int ring=0;ring<6;ring++){float radius=size*(.40f+.035f*ring+.03f*pulse);color.w=(.20f+.12f*pulse)*(1-ring/6.f);ImDrawList_AddCircleFilled(draw,center,radius,igColorConvertFloat4ToU32(color),32);}
}
// The shine that sweeps along an unlocked achievement's colour strip, over a faint glow below it.
static void achievement_strip_shine(ImVec2 min,ImVec2 max,int tier){
 ImDrawList* draw=igGetWindowDrawList();ImVec4 color=achievement_tier_color(tier);float width=max.x-min.x,band=fmaxf(40,width*.22f),period=2.6f;
 float pulse=.5f+.5f*sinf((float)igGetTime()*2.2f);
 for(int line=0;line<6;line++){color.w=(.22f+.14f*pulse)*(1-line/6.f);ImDrawList_AddRectFilled(draw,(ImVec2){min.x,max.y+line},(ImVec2){max.x,max.y+line+1},igColorConvertFloat4ToU32(color),0,0);}
 float travel=fmodf((float)igGetTime(),period)/period,x=min.x-band+(width+band*2)*travel;
 ImU32 clear=0x00ffffff,bright=igColorConvertFloat4ToU32((ImVec4){1,1,1,.38f});
 ImDrawList_PushClipRect(draw,min,max,true);
 ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){x-band*.5f,min.y},(ImVec2){x,max.y},clear,bright,bright,clear);
 ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){x,min.y},(ImVec2){x+band*.5f,max.y},bright,clear,clear,bright);
 ImDrawList_PopClipRect(draw);
}
// The tier's medal alone; achievement_icon adds the glow of an unlocked one.
static void achievement_medal_on(ImDrawList* draw,ImVec2 pos,float size,int tier,bool gray){
 if(!achievement_texture&&social_env&&social_env->ctx&&social_env->usr->r)achievement_texture=create_menu_background_texture(social_env->ctx,"app/res/textures/achievement-tiers.png");
 // Registered separately, so a failed registration is tried again instead of leaving the medals blank for the whole run.
 if(achievement_texture&&!achievement_texture_set&&social_env&&social_env->usr->r)achievement_texture_set=igImplVulkan_AddTexture(social_env->usr->r->linear_sampler,achievement_texture->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
 tier=tier>=0&&tier<4?tier:0;
 // The medals are not centered in their 2x2 cells, so crop a square around each medal's measured center (pixels in the 1254px atlas).
 static const float centers[4][2]={{325.5f,319.f},{926.f,319.f},{321.5f,917.f},{929.f,917.5f}};
 if(achievement_texture_set){const float atlas=1254.f,half=276.f;float x=centers[tier][0],y=centers[tier][1];ImDrawList_AddImage(draw,(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)achievement_texture_set},pos,(ImVec2){pos.x+size,pos.y+size},(ImVec2){(x-half)/atlas,(y-half)/atlas},(ImVec2){(x+half)/atlas,(y+half)/atlas},gray?0xff666666:0xffffffff);}
 // Without the picture: a disc with a dark rim, so it still shows on a strip of its own colour.
 else{ImVec4 color=gray?(ImVec4){.4f,.4f,.4f,1}:achievement_tier_color(tier);ImVec2 center={pos.x+size*.5f,pos.y+size*.5f};ImDrawList_AddCircleFilled(draw,center,size*.42f,0xe0101418,32);ImDrawList_AddCircleFilled(draw,center,size*.34f,igColorConvertFloat4ToU32(color),32);}
}
static void achievement_medal(ImVec2 pos,float size,int tier,bool gray){
 achievement_medal_on(igGetWindowDrawList(),pos,size,tier,gray);
}
static void achievement_icon(ImVec2 pos,float size,int tier,bool gray){
 if(!gray&&enhanced_visuals())achievement_glow(pos,size,tier);
 achievement_medal(pos,size,tier,gray);
}
static void achievement_lock(ImVec2 center,bool revoked)
{
	ImVec2 size;
	const char* icon=revoked?"\uea0f":"\ue98f";
	igCalcTextSize(&size,icon,NULL,false,-1);
	ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2)
	{
		// The glyphs sit left of centre in their cell; the cross needs a little more than the lock.
		center.x-size.x*.5f+(revoked?6.5f:4),
		center.y-size.y*.5f
	},
	revoked?0xff4545ff:0xffdddddd,
	icon,
	NULL);
}

// New achievements: the player's own, unlocked since they last closed the enlarged view of all of them.
// Each wears a "New" bubble until then. What is kept, per account, is the time up to which they were
// seen; an account's first run starts from now, so what it already had is not new.
static social_id achievement_seen_account;static int64_t achievement_seen_time;
static void achievement_seen_save(void){
 char file[80];snprintf(file,sizeof(file),"social-achievements-seen-%u.cfg",achievement_seen_account);
 FILE* f=userdata_fopen(file,"w");if(f){fprintf(f,"%lld\n",(long long)achievement_seen_time);fclose(f);}
}
static void achievement_seen_load(social_id account){
 if(account==achievement_seen_account)return;achievement_seen_account=account;achievement_seen_time=0;if(!account)return;
 char file[80];snprintf(file,sizeof(file),"social-achievements-seen-%u.cfg",account);long long saved=0;
 FILE* f=userdata_fopen(file,"r");if(f){if(fscanf(f,"%lld",&saved)!=1)saved=0;fclose(f);}
 if(saved>0)achievement_seen_time=saved;else{achievement_seen_time=(int64_t)time(NULL);achievement_seen_save();}
}
static bool achievement_is_new(const social_snapshot* d,const social_achievement* record){
 if(!record||!record->unlocked||record->revoked||!d->self_id||record->user!=d->self_id)return false;
 achievement_seen_load(d->self_id);return (int64_t)record->unlocked>achievement_seen_time;
}
static int achievements_new(const social_snapshot* d){int count=0;for(size_t i=0;i<d->achievement_count;i++)if(achievement_is_new(d,&d->achievements[i]))count++;return count;}
static void achievements_mark_seen(const social_snapshot* d){
 if(!d->self_id)return;achievement_seen_load(d->self_id);int64_t latest=achievement_seen_time;
 for(size_t i=0;i<d->achievement_count;i++)if(d->achievements[i].user==d->self_id&&(int64_t)d->achievements[i].unlocked>latest)latest=(int64_t)d->achievements[i].unlocked;
 if(latest!=achievement_seen_time){achievement_seen_time=latest;achievement_seen_save();}
}
// Set around a card for a background other than the plain one: 1 a little lighter (a chat message on
// the lighter of the two alternating backgrounds), 2 and 3 a faint and a stronger tint of the tier's
// colour (the two alternating backgrounds of a column in the enlarged view).
static int achievement_card_tone;
static ImU32 achievement_card_background(ImU32 base,int tier){
 if(!achievement_card_tone)return base;ImVec4 from,to={1,1,1,1};igColorConvertU32ToFloat4(&from,base);float share=.06f;
 if(achievement_card_tone>1){to=achievement_tier_color(tier);share=achievement_card_tone==2?.07f:.2f;}
 return igColorConvertFloat4ToU32((ImVec4){from.x+(to.x-from.x)*share,from.y+(to.y-from.y)*share,from.z+(to.z-from.z)*share,1});
}
static void achievement_card_with_votes(const social_snapshot* d,social_id owner,const social_achievement_definition* definition,const social_achievement* record,bool inline_votes){
 ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);float normal_font=igGetFontSize(),vote_width=0,vote_height=0;char like[48],dislike[48];bool votes=inline_votes&&record&&record->unlocked;
 if(votes){snprintf(like,sizeof(like),LocalizeText("TEXT_LIKE_1914C15A"),record->up);snprintf(dislike,sizeof(dislike),LocalizeText("TEXT_DISLIKE_96C7B5B1"),record->down);igPushFont(igGetFont(),normal_font*.8f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){4,2});vote_width=fmaxf(action_width(like),action_width(dislike))+16;vote_height=igGetFrameHeight();igPopStyleVar(1);igPopFont();}
 ImVec2 description_size;igPushFont(igGetFont(),normal_font*.8f);igCalcTextSize(&description_size,achievement_text(definition,true),NULL,false,fmaxf(1,room.x-66-vote_width));igPopFont();float height=fmaxf(58,fmaxf(normal_font+description_size.y+20,votes?vote_height*2+16:0));bool locked=!record||!record->unlocked;const social_profile* profile=social_get_profile(d,owner);bool revoked=record?record->revoked:profile&&profile->achievements_revoked;
 igPushID_Int((int)owner);igPushID_Str(definition->id);bool clicked=igSelectable_Bool("##achievement_card",false,0,(ImVec2){fmaxf(1,room.x-vote_width),height});ImVec2 after;igGetCursorScreenPos(&after);ImDrawList* draw=igGetWindowDrawList();ImU32 background=igColorConvertFloat4ToU32(igGetStyle()->Colors[igIsItemHovered(0)?ImGuiCol_HeaderHovered:ImGuiCol_ChildBg]);if((background>>24)==0)background=0xff262f36;if(!igIsItemHovered(0))background=achievement_card_background(background,definition->tier);ImDrawList_AddRectFilled(draw,pos,(ImVec2){pos.x+room.x,pos.y+height},background,4,0);
 ImDrawList_PushClipRect(draw,pos,(ImVec2){pos.x+room.x-vote_width,pos.y+height},true);achievement_icon((ImVec2){pos.x+5,pos.y+(height-48)*.5f},48,definition->tier,locked||revoked);if(locked||revoked)achievement_lock((ImVec2){pos.x+29,pos.y+height*.5f},revoked);
 igSetCursorScreenPos((ImVec2){pos.x+60,pos.y+8});igPushStyleColor_Vec4(ImGuiCol_Text,locked||revoked?(ImVec4){.55f,.55f,.55f,1}:achievement_tier_color(definition->tier));igTextUnformatted(achievement_text(definition,false),NULL);igPopStyleColor(1);
 igSetCursorScreenPos((ImVec2){pos.x+60,pos.y+normal_font+12});igPushFont(igGetFont(),normal_font*.8f);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){.7f,.73f,.76f,1});igPushTextWrapPos(igGetCursorPosX()+fmaxf(1,room.x-66-vote_width));igTextUnformatted(achievement_text(definition,true),NULL);igPopTextWrapPos();igPopStyleColor(1);igPopFont();ImDrawList_PopClipRect(draw);
 // "New", in the card's top right corner.
 if(achievement_is_new(d,record)){const char* text=LocalizeText("TEXT_NEW_BADGE");float small=normal_font*.75f;ImVec2 size;ImFont_CalcTextSizeA(&size,igGetFont(),small,FLT_MAX,0,text,NULL,NULL);
  ImVec2 max={pos.x+room.x-vote_width-5,pos.y+5+size.y+4},min={max.x-size.x-14,pos.y+5};
  ImDrawList_AddRectFilled(draw,min,max,igColorConvertFloat4ToU32((ImVec4){.9f,.15f,.2f,1}),(max.y-min.y)*.5f,0);ImDrawList_AddText_FontPtr(draw,igGetFont(),small,(ImVec2){min.x+7,min.y+2},0xffffffff,text,NULL,0,NULL);}
 if(votes){igPushFont(igGetFont(),normal_font*.8f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){4,2});igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){4,4});igBeginDisabled(!d->available||revoked||!self_verified(d));float x=pos.x+room.x-vote_width+8,y=pos.y+(height-vote_height*2-4)*.5f;igSetCursorScreenPos((ImVec2){x,y});if(colored_action(like,true))run((social_command){.action=SOCIAL_VOTE_ACHIEVEMENT,.item_id=record->id,.value=record->my_vote==1?0:1});igSetCursorScreenPos((ImVec2){x,y+vote_height+4});if(colored_action(dislike,false))run((social_command){.action=SOCIAL_VOTE_ACHIEVEMENT,.item_id=record->id,.value=record->my_vote==-1?0:-1});igEndDisabled();igPopStyleVar(2);igPopFont();}
 igSetCursorScreenPos((ImVec2){after.x,fmaxf(after.y,pos.y+height+igGetStyle()->ItemSpacing.y)});igDummy((ImVec2){0,0});if(clicked)achievement_select(owner,definition,record);if(revoked&&igIsMouseHoveringRect(pos,(ImVec2){pos.x+room.x,pos.y+height},true))error_tooltip(LocalizeText(owner==d->self_id?"TEXT_ACHIEVEMENTS_REVOKED_OWN":"TEXT_ACHIEVEMENTS_REVOKED_OTHER"));igPopID();igPopID();
}
static void achievement_card(const social_snapshot* d,social_id owner,const social_achievement_definition* definition,const social_achievement* record){achievement_card_with_votes(d,owner,definition,record,false);}
static void achievement_votes(const social_snapshot* d,const social_achievement* record){
 if(!record||!record->unlocked)return;char like[48],dislike[48];snprintf(like,sizeof(like),LocalizeText("TEXT_LIKE_1914C15A"),record->up);snprintf(dislike,sizeof(dislike),LocalizeText("TEXT_DISLIKE_96C7B5B1"),record->down);ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(like)+action_width(dislike)+8;igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));igBeginDisabled(!d->available||record->revoked||!self_verified(d));
 if(colored_action(like,true))run((social_command){.action=SOCIAL_VOTE_ACHIEVEMENT,.item_id=record->id,.value=record->my_vote==1?0:1});igSameLine(0,8);if(colored_action(dislike,false))run((social_command){.action=SOCIAL_VOTE_ACHIEVEMENT,.item_id=record->id,.value=record->my_vote==-1?0:-1});igEndDisabled();
}
static void achievement_share(const social_snapshot* d,const social_achievement* record){
 if(!record||!record->unlocked||record->user!=d->self_id)return;ImVec2 room;igGetContentRegionAvail(&room);float width=action_width(LocalizeText("TEXT_SHARE_ACHIEVEMENT"));igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));igBeginDisabled(record->revoked||!d->available||!self_verified(d));igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,1,1,1});igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.12f,.38f,.82f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.2f,.5f,1,1});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){.08f,.3f,.68f,1});bool share=igButton(LocalizeLabel("TEXT_SHARE_ACHIEVEMENT"),(ImVec2){0,0});igPopStyleColor(4);if(share)igOpenPopup_Str("##share_achievement",0);igEndDisabled();
 if(igBeginPopup("##share_achievement",0)){
  if(igSelectable_Bool(LocalizeLabel("TEXT_GLOBAL_CHAT_A3337D96"),false,0,(ImVec2){0,0}))send_chat_command((social_command){.action=SOCIAL_SHARE_ACHIEVEMENT,.item_id=record->id,.channel=SOCIAL_GLOBAL});
  if(igBeginMenu(LocalizeLabel("TEXT_TEAM_CHAT_8801E114"),true)){for(size_t i=0;i<d->team_count;i++){const social_team* team=&d->teams[i];const social_membership* member=social_get_membership(d,team->id,d->self_id);if(!member||social_is_suspended(member)||team->pending_review)continue;igPushID_Int(team->id);char entry[96];if(team->tag[0])snprintf(entry,sizeof(entry),"[%s] %s",team->tag,team->name);else snprintf(entry,sizeof(entry),"%s",team->name);if(igSelectable_Bool(entry,false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_SHARE_ACHIEVEMENT,.item_id=record->id,.channel=SOCIAL_TEAM,.team_id=team->id});igPopID();}igEndMenu();}
  if(igBeginMenu(LocalizeLabel("TEXT_PRIVATE_CHAT_11BBFF5F"),true)){for(size_t i=0;i<d->user_count;i++){const social_profile* p=&d->users[i];if(p->id==d->self_id||p->id==99999||own_block(d,p->id)||other_block(d,p->id)||!private_conversation_listed(d,p->id))continue;char label[120];snprintf(label,sizeof(label),"%s (@%s)###%u",p->name,p->handle,p->id);if(igSelectable_Bool(label,false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_SHARE_ACHIEVEMENT,.item_id=record->id,.channel=SOCIAL_DM,.user_id=p->id});}igEndMenu();}
  igEndPopup();
 }
}
static bool achievement_profile_before(const social_snapshot* d,social_id user,size_t left,size_t right){const social_achievement_definition* a=&d->achievement_catalog[left];const social_achievement_definition* b=&d->achievement_catalog[right];const social_achievement* ar=achievement_record(d,user,a->id);const social_achievement* br=achievement_record(d,user,b->id);bool unlocked_a=ar&&ar->unlocked,unlocked_b=br&&br->unlocked;if(unlocked_a!=unlocked_b)return unlocked_a;int difference=a->tier-b->tier;if(!difference)difference=a->target-b->target;if(!difference)difference=strcmp(a->id,b->id);return unlocked_a?difference>0:difference<0;}
static size_t achievement_profile_order(const social_snapshot* d,social_id user,bool mine,size_t order[64]){size_t count=0;for(size_t i=0;i<d->achievement_catalog_count&&count<64;i++){const social_achievement* record=achievement_record(d,user,d->achievement_catalog[i].id);if(!mine&&(!record||!record->unlocked))continue;size_t position=count++;while(position&&achievement_profile_before(d,user,i,order[position-1])){order[position]=order[position-1];position--;}order[position]=i;}return count;}
// A separator like igSeparatorText with something to click in it. button 1 or 2: a small
// plus or minus button right after the text; returns whether it was clicked. The text itself
// can be clicked too when text_clicked is given, or when there is no button (it is then what
// is returned): it is blue while the mouse is over it (the lines stay as they are) and
// carries the tooltip.
static bool separator_action(const char* text,int button,const char* tooltip,bool* text_clicked){
 ImGuiStyle* style=igGetStyle();ImVec2 pos,room,text_size;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);igCalcTextSize(&text_size,text,NULL,false,-1);
 float side=igGetFontSize()+2,gap=6,content=text_size.x+(button?gap+side:0),height=fmaxf(text_size.y,side)+style->SeparatorTextPadding.y*2;
 float x=pos.x+fmaxf(style->SeparatorTextPadding.x,(room.x-content)*style->SeparatorTextAlign.x),middle=roundf(pos.y+height*.5f);
 ImDrawList* draw=igGetWindowDrawList();ImU32 line=igGetColorU32_Col(ImGuiCol_Separator,1);float thickness=fmaxf(1,style->SeparatorTextBorderSize),spacing=style->ItemSpacing.x;
 if(x-spacing>pos.x)ImDrawList_AddLine(draw,(ImVec2){pos.x,middle},(ImVec2){x-spacing,middle},line,thickness);
 if(x+content+spacing<pos.x+room.x)ImDrawList_AddLine(draw,(ImVec2){x+content+spacing,middle},(ImVec2){pos.x+room.x,middle},line,thickness);
 ImVec2 text_at={x,roundf(middle-text_size.y*.5f)};bool clicked=false,on_text=false;igPushID_Str(text);
 if(!button||text_clicked){
  igSetCursorScreenPos(text_at);bool pressed=igInvisibleButton("##separator_text",text_size,0);on_text=igIsItemHovered(0);
  if(text_clicked)*text_clicked=pressed;else clicked=pressed;
  if(on_text){igSetMouseCursor(ImGuiMouseCursor_Hand);if(tooltip)igSetTooltip("%s",tooltip);}
 }
 ImDrawList_AddText_Vec2(draw,text_at,on_text?igColorConvertFloat4ToU32((ImVec4){.26f,.59f,.98f,1}):igGetColorU32_Col(ImGuiCol_Text,1),text,NULL);
 if(button){
  ImVec2 min={roundf(x+text_size.x+gap),roundf(middle-side*.5f)},max={min.x+side,min.y+side},center={min.x+side*.5f,min.y+side*.5f};
  igSetCursorScreenPos(min);clicked=igInvisibleButton("##separator_button",(ImVec2){side,side},0);bool hovered=igIsItemHovered(0);
  ImDrawList_AddRectFilled(draw,min,max,igGetColorU32_Col(igIsItemActive()?ImGuiCol_ButtonActive:hovered?ImGuiCol_ButtonHovered:ImGuiCol_Button,1),4,0);
  ImU32 sign=igGetColorU32_Col(ImGuiCol_Text,1);float arm=roundf(side*.24f);
  ImDrawList_AddLine(draw,(ImVec2){center.x-arm,center.y},(ImVec2){center.x+arm,center.y},sign,2);
  if(button==1)ImDrawList_AddLine(draw,(ImVec2){center.x,center.y-arm},(ImVec2){center.x,center.y+arm},sign,2);
  if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
 }
 // The row itself is laid out last, from where it began: nothing may follow this separator, and a cursor
 // moved without an item after it is an error to ImGui.
 igPopID();igSetCursorScreenPos(pos);igDummy((ImVec2){room.x,height});return clicked;
}
// Profile sections share the statistics card layout and keep their folding state.
enum{SECTION_CLANS,SECTION_RECORDS,SECTION_NOTES,SECTION_ACHIEVEMENTS,SECTION_UNLOCKED,SECTION_LOCKED,SECTION_COUNT};
static bool profile_section_folded[SECTION_COUNT];
static void profile_section_end(void){profile_card_end();igPopID();}
static bool profile_section(int section,const char* text,const char* tooltip,bool* text_clicked){
 igPushID_Int(section);profile_card_begin("##profile_section_card");ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float side=igGetFrameHeight();
 igAlignTextToFramePadding();igTextColored((ImVec4){.42f,.84f,.80f,1},"%s",text);
 if(tooltip&&igIsItemHovered(0)){igSetTooltip("%s",tooltip);if(text_clicked)igSetMouseCursor(ImGuiMouseCursor_Hand);}
 if(text_clicked)*text_clicked=igIsItemClicked(ImGuiMouseButton_Left);
 igSameLine(0,8);igSetCursorScreenPos((ImVec2){at.x+fmaxf(0,room.x-side),at.y});
 if(igButton(profile_section_folded[section]?"+##fold":"-##fold",(ImVec2){side,side}))profile_section_folded[section]=!profile_section_folded[section];
 if(profile_section_folded[section]){profile_section_end();return false;}
 igSpacing();return true;
}
// "Show more" under the locked achievements: a pill in the middle of a thin line, with a plus before its text.
static bool achievement_more_button(const char* text){
 ImVec2 pos,room,size;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);igPushFont(igGetFont(),igGetFontSize()*.9f);igCalcTextSize(&size,text,NULL,false,-1);
 float arm=roundf(size.y*.26f),width=size.x+arm*2+8+32,height=size.y+10;ImVec2 min={roundf(pos.x+fmaxf(0,(room.x-width)*.5f)),pos.y+3},max={min.x+width,min.y+height};
 igSetCursorScreenPos(min);bool clicked=igInvisibleButton("##locked_achievements_more",(ImVec2){width,height},0),hovered=igIsItemHovered(0),held=igIsItemActive();
 ImDrawList* draw=igGetWindowDrawList();ImU32 line=igGetColorU32_Col(ImGuiCol_Separator,1),blue=igColorConvertFloat4ToU32((ImVec4){.26f,.59f,.98f,1});float middle=roundf(min.y+height*.5f);
 if(min.x-10>pos.x){ImDrawList_AddLine(draw,(ImVec2){pos.x,middle},(ImVec2){min.x-10,middle},line,1);ImDrawList_AddLine(draw,(ImVec2){max.x+10,middle},(ImVec2){pos.x+room.x,middle},line,1);}
 ImDrawList_AddRectFilled(draw,min,max,igColorConvertFloat4ToU32(held?(ImVec4){.26f,.59f,.98f,.45f}:hovered?(ImVec4){.26f,.59f,.98f,.25f}:(ImVec4){1,1,1,.05f}),height*.5f,0);
 ImDrawList_AddRect(draw,min,max,hovered?blue:line,height*.5f,0,1);
 ImU32 ink=igColorConvertFloat4ToU32(hovered?(ImVec4){1,1,1,1}:(ImVec4){.7f,.75f,.8f,1});ImVec2 plus={roundf(min.x+16+arm),middle};
 ImDrawList_AddLine(draw,(ImVec2){plus.x-arm,plus.y},(ImVec2){plus.x+arm,plus.y},ink,2);ImDrawList_AddLine(draw,(ImVec2){plus.x,plus.y-arm},(ImVec2){plus.x,plus.y+arm},ink,2);
 ImDrawList_AddText_Vec2(draw,(ImVec2){plus.x+arm+8,roundf(middle-size.y*.5f)},ink,text,NULL);
 if(hovered)igSetMouseCursor(ImGuiMouseCursor_Hand);
 igPopFont();igDummy((ImVec2){0,3});return clicked;
}
static void draw_profile_achievements(const social_snapshot* d,const social_profile* p){
 bool mine=p->id==d->self_id;
 // The heading's text opens the enlarged view of all of them, unless there is nothing to show there.
 bool listable=mine?self_verified(d):!(p->hidden_fields&SOCIAL_HIDE_STATS),list=false;
 bool open=profile_section(SECTION_ACHIEVEMENTS,LocalizeText("TEXT_ACHIEVEMENTS"),LocalizeText("TEXT_ACHIEVEMENTS_ALL_TOOLTIP"),listable?&list:NULL);
 if(list)achievement_list_show(p->id);
 if(!open)return;
 if(mine&&!self_verified(d)){verification_notice();profile_section_end();return;}
 if(!mine&&(p->hidden_fields&SOCIAL_HIDE_STATS)){centered_heading(LocalizeText("TEXT_ACHIEVEMENTS_PRIVATE"),(ImVec4){.6f,.65f,.7f,1});profile_section_end();return;}
 // Ordered with the unlocked ones first.
 size_t order[64];size_t count=achievement_profile_order(d,p->id,mine,order),unlocked=0;
 for(size_t i=0;i<count;i++){const social_achievement* record=achievement_record(d,p->id,d->achievement_catalog[order[i]].id);if(record&&record->unlocked)unlocked++;}
 static social_id locked_profile;static size_t locked_limit=8;if(locked_profile!=p->id){locked_profile=p->id;locked_limit=8;}
 if(!count)centered_heading(LocalizeText("TEXT_NO_ACHIEVEMENTS"),(ImVec4){.6f,.65f,.7f,1});
 else{
  if(profile_section(SECTION_UNLOCKED,LocalizeText("TEXT_ACHIEVEMENTS_UNLOCKED_SECTION"),NULL,NULL)){
   if(!unlocked)centered_heading(LocalizeText("TEXT_NO_ACHIEVEMENTS"),(ImVec4){.6f,.65f,.7f,1});
   for(size_t i=0;i<unlocked;i++){const social_achievement_definition* definition=&d->achievement_catalog[order[i]];achievement_card(d,p->id,definition,achievement_record(d,p->id,definition->id));}
   profile_section_end();
  }
  if(count>unlocked&&profile_section(SECTION_LOCKED,LocalizeText("TEXT_ACHIEVEMENTS_LOCKED_SECTION"),NULL,NULL)){
   size_t locked=count-unlocked,shown=locked<locked_limit?locked:locked_limit;
   for(size_t i=unlocked;i<unlocked+shown;i++){const social_achievement_definition* definition=&d->achievement_catalog[order[i]];achievement_card(d,p->id,definition,achievement_record(d,p->id,definition->id));}
   if(locked>shown){size_t more=locked-shown;char label[96];snprintf(label,sizeof(label),LocalizeText("TEXT_ACHIEVEMENTS_SHOW_MORE"),(int)(more<8?more:8));if(achievement_more_button(label))locked_limit+=8;}
   profile_section_end();
  }
 }
 const social_profile* viewer=social_get_profile(d,d->self_id);
 if(viewer&&viewer->community_role>=2&&!mine&&p->community_role<2){
  // A little smaller than a normal button, and centred on its visible text (the label's hidden id is not part of its width).
  const char* key=p->achievements_revoked?"TEXT_RESTORE_ACHIEVEMENTS":"TEXT_REVOKE_ACHIEVEMENTS";ImVec2 room;igGetContentRegionAvail(&room);
  igPushFont(igGetFont(),igGetFontSize()*.85f);igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){6,3});
  igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-action_width(LocalizeText(key)))*.5f));
  bool pressed=colored_action(LocalizeLabel(key),p->achievements_revoked);igPopStyleVar(1);igPopFont();
  if(pressed)run((social_command){.action=SOCIAL_SET_ACHIEVEMENT_ACCESS,.user_id=p->id,.value=p->achievements_revoked?0:1});
 }
 profile_section_end();
}
// A tier's column heading in the enlarged view: a strip in its colour with its medal, its name and how many are unlocked.
static void achievement_tier_heading(int tier,size_t unlocked,size_t total){
 static const char* const names[4]={"TEXT_ACHIEVEMENT_TIER_BRONZE","TEXT_ACHIEVEMENT_TIER_SILVER","TEXT_ACHIEVEMENT_TIER_GOLD","TEXT_ACHIEVEMENT_TIER_DIAMOND"};
 ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);float header=fmaxf(34,igGetTextLineHeight()+14);ImVec2 end={pos.x+room.x,pos.y+header};
 ImVec4 color=achievement_tier_color(tier);ImU32 edge=igColorConvertFloat4ToU32((ImVec4){color.x*.5f,color.y*.5f,color.z*.5f,1}),middle=igColorConvertFloat4ToU32(color);ImDrawList* draw=igGetWindowDrawList();
 ImDrawList_AddRectFilledMultiColor(draw,pos,(ImVec2){pos.x+room.x*.5f,end.y},edge,middle,middle,edge);ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){pos.x+room.x*.5f,pos.y},end,middle,edge,edge,middle);
 if(enhanced_visuals())achievement_strip_shine(pos,end,tier);
 ImDrawList_PushClipRect(draw,pos,end,true);achievement_medal((ImVec2){pos.x+6,pos.y+3},header-6,tier,false);
 ImFont* bold=social_env?social_env->usr->imgui_data.regular_font_bold[social_env->usr->usrs.ui_font_size]:NULL;const char* name=LocalizeText(names[tier]);
 igPushFont(bold?bold:igGetFont(),igGetFontSize()*1.1f);ImVec2 size;igCalcTextSize(&size,name,NULL,false,-1);ImVec2 at={roundf(pos.x+(room.x-size.x)*.5f),roundf(pos.y+(header-size.y)*.5f)};
 ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+1,at.y+1},0xc0000000,name,NULL);ImDrawList_AddText_Vec2(draw,at,0xffffffff,name,NULL);igPopFont();
 char progress[32];snprintf(progress,sizeof(progress),"%d / %d",(int)unlocked,(int)total);igCalcTextSize(&size,progress,NULL,false,-1);at=(ImVec2){roundf(end.x-size.x-8),roundf(pos.y+(header-size.y)*.5f)};
 ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+1,at.y+1},0xc0000000,progress,NULL);ImDrawList_AddText_Vec2(draw,at,0xffffffff,progress,NULL);ImDrawList_PopClipRect(draw);
 igDummy((ImVec2){room.x,header+(enhanced_visuals()?6:2)});
}
// The enlarged view: every achievement of one player in four columns, Bronze to Diamond. The player's own
// shows the locked ones too; another player's only what they unlocked, as their profile does.
static void draw_achievement_list(void){
 const social_snapshot* d=social_service_get(&service);
 if(d->available&&d->self_id)achievement_seen_load(d->self_id);
 // Closing the player's own list (or turning it to someone else's) is what marks the new ones as seen.
 static social_id own_listed;
 if(own_listed&&(!achievement_list_open||achievement_list_owner!=own_listed)){if(own_listed==d->self_id)achievements_mark_seen(d);own_listed=0;}
 if(!achievement_list_open)return;static int frame=-1;if(frame==igGetFrameCount())return;frame=igGetFrameCount();
 const social_profile* p=social_get_profile(d,achievement_list_owner);bool mine=achievement_list_owner==d->self_id;if(mine&&d->self_id)own_listed=d->self_id;
 ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
 igSetNextWindowSize((ImVec2){fminf(1240,viewport->Size.x-40),fminf(760,viewport->Size.y-80)},ImGuiCond_Appearing);
 if(begin_auxiliary(LocalizeLabel("TEXT_ACHIEVEMENTS_ALL_TITLE"),&achievement_list_open)){
  {ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);const float border=10;achievement_list_min=(ImVec2){pos.x-border,pos.y-border};achievement_list_max=(ImVec2){pos.x+size.x+border,pos.y+size.y+border};achievement_list_frame=igGetFrameCount();}
  // An outside click closes the view, except the one that opened it and those in the single achievement's window beside it.
  if(!igIsWindowAppearing()&&achievement_list_shown_frame!=igGetFrameCount()&&igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)&&!ui_mouse_in_window_or_resize_border()&&!mouse_in_achievement_detail()&&!mouse_in_other_side_window()&&!igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel))achievement_list_open=false;
  if(!p)igTextDisabled("%s",LocalizeText("TEXT_PROFILE_UNAVAILABLE_B0762FB0"));
  else if(mine&&!self_verified(d))verification_notice();
  else if(!mine&&(p->hidden_fields&SOCIAL_HIDE_STATS))centered_heading(LocalizeText("TEXT_ACHIEVEMENTS_PRIVATE"),(ImVec4){.6f,.65f,.7f,1});
  else{
   char owner[160];snprintf(owner,sizeof(owner),"%s (@%s)",name_of(d,p->id),p->handle);centered_heading(owner,(ImVec4){.93f,.94f,.96f,1});igSpacing();
   size_t order[64];size_t count=achievement_profile_order(d,p->id,mine,order);
   static size_t columns[4][64];size_t shown[4]={0},unlocked[4]={0},total[4]={0},rows=1;
   for(size_t i=0;i<d->achievement_catalog_count;i++){int tier=d->achievement_catalog[i].tier;total[tier>=0&&tier<4?tier:0]++;}
   for(size_t i=0;i<count;i++){const social_achievement_definition* definition=&d->achievement_catalog[order[i]];int tier=definition->tier>=0&&definition->tier<4?definition->tier:0;const social_achievement* record=achievement_record(d,p->id,definition->id);
    columns[tier][shown[tier]++]=order[i];if(record&&record->unlocked)unlocked[tier]++;if(shown[tier]>rows)rows=shown[tier];}
   igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){8,3});
   if(igBeginTable("achievement_tiers",4,ImGuiTableFlags_ScrollY|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){
    igTableSetupScrollFreeze(0,1);for(int tier=0;tier<4;tier++){igPushID_Int(tier);igTableSetupColumn("##tier",ImGuiTableColumnFlags_WidthStretch,1,0);igPopID();}
    igTableNextRow(0,0);for(int tier=0;tier<4;tier++){igTableSetColumnIndex(tier);achievement_tier_heading(tier,unlocked[tier],total[tier]);}
    for(size_t row=0;row<rows;row++){igTableNextRow(0,0);for(int tier=0;tier<4;tier++){igTableSetColumnIndex(tier);
     if(row<shown[tier]){const social_achievement_definition* definition=&d->achievement_catalog[columns[tier][row]];achievement_card_tone=row&1?3:2;achievement_card(d,p->id,definition,achievement_record(d,p->id,definition->id));achievement_card_tone=0;}
     else if(!row&&!shown[tier]){igSpacing();centered_heading(LocalizeText("TEXT_ACHIEVEMENT_TIER_NONE"),(ImVec4){.6f,.65f,.7f,1});}}}
    igEndTable();}
   igPopStyleVar(1);
  }
 }igEnd();
}
static void draw_achievement_detail(void){
 if(!achievement_open)return;static int frame=-1;if(frame==igGetFrameCount())return;frame=igGetFrameCount();const social_snapshot* d=social_service_get(&service);const social_achievement_definition* definition=achievement_definition(d,achievement_selected_definition);const social_achievement* record=achievement_selected?achievement_by_id(d,achievement_selected):achievement_record(d,achievement_owner,achievement_selected_definition);
 const social_profile* owner=social_get_profile(d,achievement_owner);bool mine=achievement_owner==d->self_id;bool revoked=record?record->revoked:owner&&owner->achievements_revoked;
 igSetNextWindowSize((ImVec2){600,300},ImGuiCond_FirstUseEver);if(begin_auxiliary(LocalizeLabel("TEXT_ACHIEVEMENT_DETAIL"),&achievement_open)){
  {ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);const float border=10;achievement_detail_min=(ImVec2){pos.x-border,pos.y-border};achievement_detail_max=(ImVec2){pos.x+size.x+border,pos.y+size.y+border};achievement_detail_frame=igGetFrameCount();}
  // An outside click closes the view, except the click that just picked an achievement.
  if(!igIsWindowAppearing()&&achievement_select_frame!=igGetFrameCount()&&igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)&&!ui_mouse_in_window_or_resize_border()&&!mouse_in_other_side_window()&&!igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel))achievement_open=false;
  info_icon(LocalizeText("TEXT_ACHIEVEMENTS_TRUSTED_SERVERS"));
  if(!definition||!owner||(mine&&!self_verified(d))||(!mine&&(!record||!record->unlocked))){centered_heading(LocalizeText("TEXT_ACHIEVEMENT_UNAVAILABLE"),(ImVec4){.7f,.7f,.7f,1});}
  else{bool unlocked=record&&record->unlocked;ImVec2 pos,room;igGetCursorScreenPos(&pos);igGetContentRegionAvail(&room);float icon=fminf(128,room.x*.28f),left=pos.x+icon+14,right_width=fmaxf(80,room.x-icon-14);achievement_icon(pos,icon,definition->tier,!unlocked||revoked);if(!unlocked||revoked)achievement_lock((ImVec2){pos.x+icon*.5f,pos.y+icon*.5f},revoked);
   ImVec4 color=achievement_tier_color(definition->tier);if(!unlocked||revoked)color=(ImVec4){.4f,.4f,.4f,1};ImU32 edge=igColorConvertFloat4ToU32((ImVec4){color.x*.5f,color.y*.5f,color.z*.5f,1}),middle=igColorConvertFloat4ToU32(color);ImDrawList* draw=igGetWindowDrawList();float header=fmaxf(32,igGetTextLineHeight()+12);ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){left,pos.y},(ImVec2){left+right_width*.5f,pos.y+header},edge,middle,middle,edge);ImDrawList_AddRectFilledMultiColor(draw,(ImVec2){left+right_width*.5f,pos.y},(ImVec2){left+right_width,pos.y+header},middle,edge,edge,middle);if(unlocked&&!revoked&&enhanced_visuals())achievement_strip_shine((ImVec2){left,pos.y},(ImVec2){left+right_width,pos.y+header},definition->tier);
   igSetCursorScreenPos((ImVec2){left+7,pos.y+6});igTextUnformatted(achievement_text(definition,false),NULL);igSetCursorScreenPos((ImVec2){left,pos.y+header+8});
   if(igBeginTable("achievement_details",2,ImGuiTableFlags_SizingStretchProp,(ImVec2){right_width,0},0)){igTableSetupColumn("##label",ImGuiTableColumnFlags_WidthStretch,1,0);igTableSetupColumn("##value",ImGuiTableColumnFlags_WidthStretch,1,0);const char* labels[]={"TEXT_ACHIEVEMENT_PROGRESS","TEXT_ACHIEVEMENT_STATUS","TEXT_ACHIEVEMENT_DATE"};char progress[48],stamp[40];snprintf(progress,sizeof(progress),LocalizeText("TEXT_ACHIEVEMENT_PROGRESS_VALUE"),record?record->progress:0,definition->target);if(unlocked)date_text(record->unlocked,stamp,sizeof(stamp));else snprintf(stamp,sizeof(stamp),"%s",LocalizeText("TEXT_ACHIEVEMENT_DATE_NONE"));const char* values[]={progress,LocalizeText(revoked?"TEXT_ACHIEVEMENT_REVOKED":unlocked?"TEXT_ACHIEVEMENT_UNLOCKED":"TEXT_ACHIEVEMENT_LOCKED"),stamp};for(int i=0;i<3;i++){igTableNextRow(0,0);igTableSetColumnIndex(0);igTextUnformatted(LocalizeText(labels[i]),NULL);igTableSetColumnIndex(1);ImVec2 value_size,available;igCalcTextSize(&value_size,values[i],NULL,false,-1);igGetContentRegionAvail(&available);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,available.x-value_size.x));igTextColored(i==1?(revoked?(ImVec4){1,.3f,.3f,1}:unlocked?(ImVec4){.4f,1,.5f,1}:(ImVec4){.65f,.65f,.65f,1}):(ImVec4){1,1,1,1},"%s",values[i]);}igEndTable();}
   igSetCursorScreenPos((ImVec2){pos.x,pos.y+fmaxf(icon,header+igGetTextLineHeightWithSpacing()*3+12)+8});centered_heading(achievement_text(definition,true),(ImVec4){.75f,.78f,.8f,1});if(mine&&!unlocked){float fraction=(float)(record?record->progress:0)/definition->target;char percent[16];igProgressBar(fraction,(ImVec2){-1,10},"");snprintf(percent,sizeof(percent),"(%05.2f%%)",fminf(fmaxf(fraction,0),1)*100);centered_heading(percent,(ImVec4){.75f,.78f,.8f,1});}
   if(revoked)centered_heading(LocalizeText(mine?"TEXT_ACHIEVEMENTS_REVOKED_OWN":"TEXT_ACHIEVEMENTS_REVOKED_OTHER"),(ImVec4){1,.3f,.3f,1});achievement_votes(d,record);achievement_share(d,record);
  }
 }igEnd();
}
