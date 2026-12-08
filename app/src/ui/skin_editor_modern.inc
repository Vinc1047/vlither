// The modern layout uses the same draft and dialogs as the classic editor.
// The Snake Tags section of the skin editor (and the picker of the classic layout): a later addition with its own New bubble.
#define SKIN_EDITOR_TAGS_KEY "TEXT_EDITOR_SNAKE_TAGS"
static VkDescriptorSet editor_atlas;
static bool editor_classic,editor_layout_loaded;
static void editor_image(tenv* env,ImDrawList* draw,vec4s uv,ImVec2 low,float size,ImU32 tint){
 renderer* r=env->usr->r;
 if(!editor_atlas&&env->ctx&&r&&r->tex_atlas&&r->tex_atlas->view)editor_atlas=igImplVulkan_AddTexture(r->linear_sampler,r->tex_atlas->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
 if(editor_atlas)ImDrawList_AddImage(draw,(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)editor_atlas},low,(ImVec2){low.x+size,low.y+size},(ImVec2){uv.x,uv.y},(ImVec2){uv.x+uv.z,uv.y+uv.w},tint);
}
// The live preview zooms and moves (user, 2026-11-23): the mouse wheel zooms around the pointer, dragging with the left
// button moves the view, a middle click puts it back. On the Accessories tab the view glides to the head over a
// second (eased), and back to the whole snake when the tab is left. The preview is drawn as always and its shapes then
// moved and scaled (a view: the point of the unzoomed preview at the centre, cam, and the zoom), so the drawing code is
// the same everywhere it is shown. New bubble SKIN_PREVIEW_ZOOM until the view is first zoomed or moved.
#define SKIN_PREVIEW_ZOOM_KEY "SKIN_PREVIEW_ZOOM"
typedef struct editor_view{float x,y,zoom;}editor_view;
static editor_view editor_view_now,editor_view_from,editor_view_to;static double editor_view_started=-1;static bool editor_view_ready,editor_view_accessory;
static float editor_ease(float t){return t<.5f?4*t*t*t:1-powf(-2*t+2,3)*.5f;}
static void editor_view_glide(editor_view to){editor_view_from=editor_view_now;editor_view_to=to;editor_view_started=igGetTime();}
static void editor_preview(tenv* env,bool accessory_tab){
 user_settings* own=&env->usr->usrs;ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);
 skin_preview_spec spec={.code=own->skin_code,.default_skin=own->custom_skin?-1:own->default_skin,.accessory=own->accessory,.parts=80,.placeholders=true,.follow_eyes=true};
 spec.tag=ui_social_preview_tag(&spec.tag_rotation,&spec.tag_scale,&spec.tag_distance,&spec.rope);
 float diameter=fmaxf(4,fminf(fminf(48,room.y*.55f),room.y*.72f));
 // The default view (the whole snake, as before) and the head view (its head and a little of the body).
 float step=fminf(diameter*.27f,fmaxf(0,(room.x-diameter-12)/79.f)),span=diameter+step*79;ImVec2 head={at.x+(room.x-span)*.5f+span-diameter*.5f,at.y+room.y*.5f};
 editor_view whole={at.x+room.x*.5f,at.y+room.y*.5f,1},close={head.x-diameter*1.1f,head.y,fminf(3.2f,fmaxf(1.6f,room.y/(diameter*2.4f)))};
 if(!editor_view_ready){editor_view_now=whole;editor_view_ready=true;editor_view_accessory=false;}
 if(accessory_tab!=editor_view_accessory){editor_view_accessory=accessory_tab;editor_view_glide(accessory_tab?close:whole);}
 if(editor_view_started>=0){float t=(float)((igGetTime()-editor_view_started)/1.0);if(t>=1){t=1;editor_view_started=-1;}float k=editor_ease(t);
   editor_view_now=(editor_view){editor_view_from.x+(editor_view_to.x-editor_view_from.x)*k,editor_view_from.y+(editor_view_to.y-editor_view_from.y)*k,editor_view_from.zoom+(editor_view_to.zoom-editor_view_from.zoom)*k};}
 ImDrawList* draw=igGetWindowDrawList();int first=draw->VtxBuffer.Size;
 skin_preview_draw(env,skin_preview_texture(env,&editor_atlas),draw,at,room.x,room.y,diameter,&spec);
 ImVec2 centre={at.x+room.x*.5f,at.y+room.y*.5f};editor_view* v=&editor_view_now;
 if(v->zoom!=1||v->x!=centre.x||v->y!=centre.y)for(int i=first;i<draw->VtxBuffer.Size;i++){ImDrawVert* p=&draw->VtxBuffer.Data[i];p->pos.x=centre.x+(p->pos.x-v->x)*v->zoom;p->pos.y=centre.y+(p->pos.y-v->y)*v->zoom;}
 // The controls, over the preview's own item.
#ifndef __ANDROID__
 igSetNextItemAllowOverlap();
#endif
 igInvisibleButton("##skin_preview_view",room,ImGuiButtonFlags_MouseButtonLeft|ImGuiButtonFlags_MouseButtonMiddle);touch_controls_canvas(true);
 bool hot=igIsItemHovered(0);ImGuiIO* io=igGetIO_Nil();bool used=false;
 if(hot&&io->MouseWheel!=0){igSetKeyOwner(ImGuiKey_MouseWheelY,igGetItemID(),ImGuiInputFlags_LockThisFrame);editor_view_started=-1;
   float zoom=fmaxf(.5f,fminf(8,v->zoom*powf(1.15f,io->MouseWheel)));ImVec2 m=io->MousePos;float px=v->x+(m.x-centre.x)/v->zoom,py=v->y+(m.y-centre.y)/v->zoom;
   v->zoom=zoom;v->x=px-(m.x-centre.x)/zoom;v->y=py-(m.y-centre.y)/zoom;used=true;}
 if(igIsItemActive()&&igIsMouseDragging(ImGuiMouseButton_Left,1)){editor_view_started=-1;v->x-=io->MouseDelta.x/v->zoom;v->y-=io->MouseDelta.y/v->zoom;used=true;igSetMouseCursor(ImGuiMouseCursor_ResizeAll);}
 if(hot&&igIsMouseClicked_Bool(ImGuiMouseButton_Middle,false))editor_view_glide(accessory_tab?close:whole);
 if(used)ui_settings_mark_seen(SKIN_PREVIEW_ZOOM_KEY);
 if(hot&&!igIsItemActive())igSetTooltip("%s",LocalizeText("TEXT_SKIN_PREVIEW_ZOOM_TIP"));
 if(!ui_settings_seen(SKIN_PREVIEW_ZOOM_KEY))ui_settings_new_bubble_for(at.x+room.x-ui_settings_new_bubble_width()-6,at.y+6,igGetTextLineHeight(),SKIN_PREVIEW_ZOOM_KEY);
}
static void editor_game_preview(tenv* env,float width,float height){
 static float zoom=1;ui_social_begin_child("##editor_game_preview",(ImVec2){width,height},ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar);
 igTextDisabled("%s",LocalizeText("TEXT_EDITOR_GAME_PREVIEW"));
 ImVec2 room,at;igGetContentRegionAvail(&room);igGetCursorScreenPos(&at);ImVec2 end={at.x+room.x,at.y+room.y};ImVec2 mouse=igGetIO_Nil()->MousePos;
 bool hovered=igIsWindowHovered(0)&&mouse.x>=at.x&&mouse.x<end.x&&mouse.y>=at.y&&mouse.y<end.y&&!igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
 if(hovered){igSetKeyOwner(ImGuiKey_MouseWheelY,igGetID_Str("##editor_preview_zoom"),ImGuiInputFlags_LockThisFrame);zoom*=powf(1.12f,igGetIO_Nil()->MouseWheel);zoom=fmaxf(.45f,fminf(2.8f,zoom));}
 bool boost=hovered&&(igIsMouseDown_Nil(ImGuiMouseButton_Left)||igIsKeyDown_Nil(ImGuiKey_Space));
 if(env->ctx&&env->ctx->size[0]>0){preview_world_editor_controls(zoom,boost);setting_preview_embed(env,"TEXT_EDITOR_GAME_PREVIEW",0,room.x,room.y);}else igDummy(room);
 igEndChild();
}
// The tour of the modern editor (ui/tour.c).
static const tour_step skin_editor_tour[]={
 {"welcome","TEXT_TOUR_SKIN_WELCOME","TEXT_TOUR_SKIN_WELCOME_BODY",{NULL}},
 {"preview","TEXT_TOUR_SKIN_PREVIEW","TEXT_TOUR_SKIN_PREVIEW_BODY",{"skin.preview"}},
 {"sections","TEXT_TOUR_SKIN_SECTIONS","TEXT_TOUR_SKIN_SECTIONS_BODY",{"skin.sections"}},
 {"colors","TEXT_TOUR_SKIN_COLORS","TEXT_TOUR_SKIN_COLORS_BODY",{"skin.colors"}},
 {"library","TEXT_TOUR_SKIN_LIBRARY","TEXT_TOUR_SKIN_LIBRARY_BODY",{"skin.library"}},
 {"recent","TEXT_TOUR_SKIN_RECENT","TEXT_TOUR_SKIN_RECENT_BODY",{"skin.recent"}},
 {"save","TEXT_TOUR_SKIN_SAVE","TEXT_TOUR_SKIN_SAVE_BODY",{"skin.save"}},
};
// Return popup requests to the parent window, keeping their IDs shared with classic.
static int skin_editor_modern(tenv* env){
 user_settings* usrs=&env->usr->usrs;game_data* data=&env->usr->gdata;static int section;int requests=0;
 if(tour_offer("skin_editor",skin_editor_tour,(int)(sizeof(skin_editor_tour)/sizeof(skin_editor_tour[0])),true)&&tour_entered("skin_editor","colors"))section=0;
 ImVec2 room;igGetContentRegionAvail(&room);float height=fmaxf(180,room.y-igGetFrameHeightWithSpacing()-16),nav=fminf(215,room.x*.25f);
 // A narrow window (a phone held upright): the sections and the skin buttons are two rows over the editor, which then
 // has the whole width; the hint and the recent skins are left out.
 bool stacked=room.x<820||room.x<room.y*.9f;
 igPushStyleVar_Float(ImGuiStyleVar_ChildRounding,7);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){16,14}));
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,igGetStyle()->Colors[ImGuiCol_ChildBg]);
 float nav_height=igGetStyle()->WindowPadding.y*2+igGetFrameHeight()*2+8+igGetStyle()->ItemSpacing.y*2;
 ui_social_begin_child("##skin_editor_nav",stacked?(ImVec2){0,nav_height}:(ImVec2){nav,height},ImGuiChildFlags_Borders,stacked?ImGuiWindowFlags_NoScrollbar:0);
 if(!stacked){igTextColored((ImVec4){.45f,.75f,1,1},"%s",LocalizeText("TEXT_EDITOR_TITLE"));igSpacing();igSeparator();igSpacing();}
 ImVec2 nav_room;igGetContentRegionAvail(&nav_room);float third=floorf((nav_room.x-igGetStyle()->ItemSpacing.x*2)/3),half=floorf((nav_room.x-igGetStyle()->ItemSpacing.x)/2);
 // Colors, Accessories and Snake Tags (added later: its own New bubble, acknowledged once the section is shown).
 const char* sections[]={"TEXT_EDITOR_COLORS","TEXT_EDITOR_ACCESSORIES","TEXT_EDITOR_SNAKE_TAGS"};const char* icons[]={"\ue90b","\ue9bd",""};const ImWchar glyphs[]={0xe90b,0xe9bd,0};
 const ImVec4 accents[]={{.4f,.85f,.5f,1},{1,.63f,.25f,1},{.72f,.55f,1,1}};
 if(section==2)ui_settings_mark_seen(SKIN_EDITOR_TAGS_KEY);
 for(int i=0;i<3;i++){
  char id[64];snprintf(id,sizeof(id),"###editor_section_%d",i);ImVec4 accent=accents[i];
  igPushStyleColor_Vec4(ImGuiCol_Header,(ImVec4){accent.x*.3f,accent.y*.3f,accent.z*.3f,1});igPushStyleColor_Vec4(ImGuiCol_HeaderHovered,(ImVec4){accent.x*.4f,accent.y*.4f,accent.z*.4f,1});
  if(stacked&&i)igSameLine(0,-1);
  if(igSelectable_Bool(id,section==i,0,(ImVec2){stacked?third:0,igGetFrameHeight()+8}))section=i;tour_target("skin.sections");
  ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);float y=low.y+(high.y-low.y-igGetFontSize())*.5f;ImDrawList* draw=igGetWindowDrawList();ImU32 tint=section==i?igColorConvertFloat4ToU32(accent):igGetColorU32_Col(ImGuiCol_Text,1);
  if(glyphs[i]){const ImFontGlyph* glyph=ImFontBaked_FindGlyph(igGetFontBaked(),glyphs[i]);float icon_y=glyph?low.y+(high.y-low.y-glyph->Y0-glyph->Y1)*.5f:y;ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+8,icon_y},tint,icons[i],NULL);}
  else{float f=igGetFontSize();ui_social_tag_icon(draw,(ImVec2){low.x+6,y},(ImVec2){low.x+6+f+4,y+f},tint);}
  ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+igGetFontSize()+16,y},tint,LocalizeText(sections[i]),NULL);igPopStyleColor(2);
  if(i==2&&!ui_settings_seen(SKIN_EDITOR_TAGS_KEY)){float tall=igGetTextLineHeight();ui_settings_new_bubble_for(high.x-ui_settings_new_bubble_width()-6,low.y+(high.y-low.y-tall)*.5f,tall,SKIN_EDITOR_TAGS_KEY);}
 }
 if(stacked){
  if(igButton(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),(ImVec2){half,0}))requests|=1;tour_target("skin.library");igSameLine(0,-1);
  ui_social_repository_button(env,half);tour_target("skin.library");
 }else{
 igSpacing();igSeparator();igSpacing();
 if(igButton(LocalizeLabel("TEXT_MY_SKINS_C2D0926B"),(ImVec2){-1,0}))requests|=1;tour_target("skin.library");
 ui_social_repository_button(env,-1);tour_target("skin.library");
 igSpacing();igTextWrapped("%s",LocalizeText("TEXT_EDITOR_HINT"));
 // Cancel and OK are under the editor, centred (ui_skin_editor).
 igGetContentRegionAvail(&room);float recent_height=fmaxf(50,room.y-8);tour_area_begin();recent_skins_sidebar(env,recent_height,skin_preview_texture(env,&editor_atlas));tour_area_end("skin.recent");
 }
 igEndChild();if(stacked)height=fmaxf(180,height-nav_height-igGetStyle()->ItemSpacing.y);else igSameLine(0,12);
 ui_social_begin_child("##skin_workspace",(ImVec2){0,height},ImGuiChildFlags_Borders,0);
 igTextColored((ImVec4){.7f,.78f,.9f,1},"%s",LocalizeText("TEXT_EDITOR_PREVIEW"));
 igGetContentRegionAvail(&room);float preview_height=fminf(210,fmaxf(150,height*.32f)),game_width=fminf(300,room.x*.39f);
 ui_social_begin_child("##skin_live_preview",(ImVec2){fmaxf(60,room.x-game_width-10),preview_height},0,ImGuiWindowFlags_NoScrollbar);editor_preview(env,section==1);igEndChild();tour_target("skin.preview");igSameLine(0,10);editor_game_preview(env,game_width,preview_height);tour_target("skin.preview");igSeparator();igSpacing();
 float row=igGetFrameHeight();tour_area_begin();
 if(igRadioButton_Bool(LocalizeLabel("TEXT_CUSTOM_C932506A"),usrs->custom_skin))usrs->custom_skin=true;igSameLine(0,16);
 if(igRadioButton_Bool(LocalizeLabel("TEXT_DEFAULT_3C856685"),!usrs->custom_skin))usrs->custom_skin=false;
 if(usrs->custom_skin){
  igGetContentRegionAvail(&room);igSetNextItemWidth(fmaxf(80,room.x-2*(row+igGetStyle()->ItemSpacing.x)));
  igInputTextWithHint("##modern_skin_code",LocalizeText("TEXT_SKIN_CODE_0FD91BA5"),usrs->skin_code,sizeof(usrs->skin_code),ImGuiInputTextFlags_CallbackCharFilter,skin_code_filter,NULL);
  igSameLine(0,-1);if(ui_social_icon_button("##remove_color",0xea38,(ImVec2){row,row})){size_t n=strlen(usrs->skin_code);if(n)usrs->skin_code[n-1]=0;}if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_EDITOR_REMOVE_COLOR"));
  igSameLine(0,-1);if(ui_social_icon_button("##clear_skin",0xe9ac,(ImVec2){row,row}))usrs->skin_code[0]=0;if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_DELETE_SKIN_F264147B"));
 }else{int number=usrs->default_skin+1;igSetNextItemWidth(-1);if(igSliderInt("##modern_default_skin",&number,1,NUM_DEFAULT_SKINS,"%d",ImGuiSliderFlags_AlwaysClamp))usrs->default_skin=number-1;}
 igSpacing();igSeparatorText(LocalizeText(sections[section]));
 ui_social_begin_child("##skin_tiles",(ImVec2){0,-igGetFrameHeightWithSpacing()-12},0,0);
 if(section==2){ui_social_tag_panel(env);igEndChild();}else{
 igGetContentRegionAvail(&room);float tile=56,gap=8;int columns=(int)fmaxf(1,fminf(7,floorf((room.x+gap)/(tile+gap)))),total=section?NUM_ACCESSORIES+1:42;float grid_left=igGetCursorPosX();
 for(int i=0;i<total;i++){
  if(i%columns)igSameLine(0,gap);else{int row_items=total-i<columns?total-i:columns;float row_width=row_items*tile+(row_items-1)*gap;igSetCursorPosX(grid_left+fmaxf(0,(room.x-row_width)*.5f));}igPushID_Int(i);ImVec2 at;igGetCursorScreenPos(&at);
  bool blocked=!section&&(!usrs->custom_skin||i==36||i==38||i==40||i==41||strlen(usrs->skin_code)>=MAX_SKIN_CODE_LEN);
  igBeginDisabled(blocked);
  if(!section){igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){0,0,0,0});igPushStyleVar_Float(ImGuiStyleVar_FrameBorderSize,0);}
  bool picked=igButton("##skin_tile",(ImVec2){tile,tile});if(!section){igPopStyleVar(1);igPopStyleColor(3);}igEndDisabled();
  if(section){if(picked)usrs->accessory=i==NUM_ACCESSORIES?NO_ACCESSORY:i;
   if(i<NUM_ACCESSORIES)editor_image(env,igGetWindowDrawList(),data->accessories[i].uv,(ImVec2){at.x+4,at.y+4},tile-8,0xffffffff);
   else ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){at.x+tile*.3f,at.y+tile*.3f},0xffaaaaaa,"\uea0f",NULL);
   if(usrs->accessory==(i==NUM_ACCESSORIES?NO_ACCESSORY:i))ImDrawList_AddRect(igGetWindowDrawList(),at,(ImVec2){at.x+tile,at.y+tile},0xffd8ac66,6,0,2);
  }else{
   if(picked){size_t n=strlen(usrs->skin_code);usrs->skin_code[n]=data->ntl_cg_map[i];usrs->skin_code[n+1]=0;}
   editor_image(env,igGetWindowDrawList(),data->cg_uvs[i],(ImVec2){at.x+4,at.y+4},tile-8,blocked?0x60ffffff:0xffffffff);
   if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%c",data->ntl_cg_map[i]);
  }igPopID();
 }
 igEndChild();}
 tour_area_end("skin.colors");
 igSpacing();igBeginDisabled(usrs->custom_skin&&!usrs->skin_code[0]);
 igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.2f,.31f,.21f,1});if(igButton(LocalizeLabel("TEXT_SAVE_SKIN_2DE976CD"),(ImVec2){0,0}))requests|=2;igPopStyleColor(1);tour_target("skin.save");
 igSameLine(0,12);igBeginDisabled(!usrs->custom_skin);if(igButton(LocalizeLabel("TEXT_SUBMIT_SKIN_06962D94"),(ImVec2){0,0}))requests|=4;tour_target("skin.save");
 if(usrs->custom_skin&&!ui_settings_seen("SKIN_SUBMIT_COSMETICS")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x+4,lo.y,hi.y-lo.y,"SKIN_SUBMIT_COSMETICS");}
 igEndDisabled();igEndDisabled();
 igEndChild();igPopStyleColor(1);igPopStyleVar(2);
 if(usrs->custom_skin&&!igIsAnyItemActive()&&!igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)){
  ImGuiIO* io=igGetIO_Nil();
  for(int i=0;i<io->InputQueueCharacters.Size;i++){
   ImGuiInputTextCallbackData key={.EventChar=io->InputQueueCharacters.Data[i]};size_t n=strlen(usrs->skin_code);
   if(!skin_code_filter(&key)&&n<MAX_SKIN_CODE_LEN){usrs->skin_code[n]=(char)key.EventChar;usrs->skin_code[n+1]=0;}
  }
 }
 return requests;
}
