// Edits a draft. Save is the only operation that changes the active theme or disk.
static bool theme_choose_image(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 wchar_t path[32768]={0};OPENFILENAMEW dialog={0};dialog.lStructSize=sizeof(dialog);dialog.lpstrFile=path;dialog.nMaxFile=32768;dialog.lpstrFilter=L"Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;if(!native_open_file(&dialog))return false;
 FILE* file=_wfopen(path,L"rb");if(!file)return false;int w,h,channels;bool valid=stbi_info_from_file(file,&w,&h,&channels)&&w>0&&h>0&&w<=8192&&h<=8192&&(int64_t)w*h<=16777216;unsigned char* image=NULL;if(valid){rewind(file);image=stbi_load_from_file(file,&w,&h,&channels,4);}fclose(file);if(!image)return false;stbi_image_free(social_theme_draft_image);social_theme_draft_image=image;social_theme_image_revision++;social_theme_draft_w=w;social_theme_draft_h=h;social_theme_draft.zoom=1;social_theme_draft.pan_x=social_theme_draft.pan_y=.5f;return true;
#else
 return false;
#endif
}
static void theme_png_write(void* context,void* bytes,int size){(void)fwrite(bytes,1,(size_t)size,(FILE*)context); }
static bool theme_apply(void){
 if(!theme_valid(&social_theme_draft))return false;
 if(!social_theme_draft.special.automatic&&!social_theme_draft.special.theme&&social_theme_draft.mode==2&&!social_theme_draft_image)return false;
 if(social_theme_draft_image){char path[USERDATA_PATH_MAX],tmp[USERDATA_PATH_MAX];if(!userdata_path(path,sizeof(path),"social-theme.png")||!userdata_path(tmp,sizeof(tmp),"social-theme.png.tmp"))return false;FILE* file=fopen(tmp,"wb");if(!file)return false;bool ok=stbi_write_png_to_func(theme_png_write,file,social_theme_draft_w,social_theme_draft_h,4,social_theme_draft_image,0)!=0;ok=!ferror(file)&&ok;ok=fclose(file)==0&&ok;if(!ok||!theme_replace_file(tmp,path))return false;}
 if(!theme_save_config(&social_theme_draft))return false;
 social_theme=social_theme_draft;social_edge_space=social_theme.edge_space;stbi_image_free(social_theme_image);social_theme_image=social_theme_draft_image;social_theme_draft_image=NULL;social_theme_image_w=social_theme_draft_w;social_theme_image_h=social_theme_draft_h;theme_render_image(&social_theme,social_theme_image,social_theme_image_w,social_theme_image_h,social_theme_pixels);social_theme_hash=0;return true;
}

static social_theme_config theme_preset(int index){
 social_theme_config c=theme_defaults();
 if(index){c.mode=0;const unsigned backgrounds[]={0,0x102638,0x251d38,0x142b23,0xe8edf3},buttons[]={0,0x1678ae,0x7953b5,0x287953,0x2768ad},highlights[]={0,0x224b60,0x47365b,0x284c3b,0xcbd6e2};c.background=theme_rgb(backgrounds[index]);c.button=theme_rgb(highlights[index]);c.highlight=theme_rgb(buttons[index]);c.controls=c.button;if(index==4)c.text=theme_rgb(0x17212b);c.stops[0]=c.background;c.stops[1]=c.highlight;}
 return c;
}
static void theme_card_begin(const char* id){
 igPushStyleColor_Vec4(ImGuiCol_ChildBg,theme_mix(igGetStyle()->Colors[ImGuiCol_WindowBg],igGetStyle()->Colors[ImGuiCol_Text],.025f));
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,12}));
 ui_social_begin_child(id,(ImVec2){0,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY|ImGuiChildFlags_AlwaysAutoResize|ImGuiChildFlags_AlwaysUseWindowPadding,ImGuiWindowFlags_NoScrollbar);
}
static void theme_card_end(void){igEndChild();igPopStyleVar(1);igPopStyleColor(1);igSpacing();}
static void theme_color_row(const char* label,ImVec4* color){
 igPushID_Str(label);ImVec2 room;igGetContentRegionAvail(&room);float start=igGetCursorPosX();igAlignTextToFramePadding();igTextUnformatted(label,NULL);
 if(room.x>=310){igSameLine(0,8);igSetCursorPosX(start+fmaxf(room.x*.5f,room.x-148));}
 igColorEdit3("##color",(float*)color,ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_NoLabel);
 igSameLine(0,10);igAlignTextToFramePadding();igTextDisabled("#%02X%02X%02X",(int)roundf(color->x*255),(int)roundf(color->y*255),(int)roundf(color->z*255));igPopID();
}
static void theme_preview(const social_theme_config* source,float height){
 social_theme_config effective=theme_effective(source);const social_theme_config* c=&effective;
 ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float width=fmaxf(1,room.x);igInvisibleButton("##theme_preview",(ImVec2){width,height},0);
 if(c->mode==2&&social_theme_draft_image&&igIsItemActive()&&igIsMouseDragging(ImGuiMouseButton_Left,0)){ImVec2 delta=igGetIO_Nil()->MouseDelta;social_theme_draft.pan_x=fminf(1,fmaxf(0,c->pan_x-delta.x/width));social_theme_draft.pan_y=fminf(1,fmaxf(0,c->pan_y-delta.y/height));}
 static uint32_t pixels[512*320];static uint64_t hash;static unsigned revision;static const unsigned char* image;static float zoom=-1,x,y;
 if(social_theme_draft_image&&(image!=social_theme_draft_image||revision!=social_theme_image_revision||zoom!=c->zoom||x!=c->pan_x||y!=c->pan_y)){theme_render_image(c,social_theme_draft_image,social_theme_draft_w,social_theme_draft_h,pixels);hash=0;image=social_theme_draft_image;revision=social_theme_image_revision;zoom=c->zoom;x=c->pan_x;y=c->pan_y;}
 ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+width,at.y+height};ImDrawList_PushClipRect(draw,at,end,true);theme_paint(c,draw,at,end,social_theme_draft_image?pixels:NULL,&hash);
 ImU32 ink=igColorConvertFloat4ToU32(c->text),muted=igColorConvertFloat4ToU32(theme_mix(c->background,c->text,.65f)),line=igColorConvertFloat4ToU32(theme_mix(c->background,c->text,.16f));float font=igGetFontSize(),header=font+26;
 ImDrawList_AddRectFilled(draw,at,(ImVec2){end.x,at.y+header},igColorConvertFloat4ToU32(theme_mix(c->background,c->text,.035f)),0,0);
 ImDrawList_AddCircleFilled(draw,(ImVec2){at.x+22,at.y+header*.5f},10,igColorConvertFloat4ToU32(c->button),20);
 ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+40,at.y+13},ink,"vlither / social",NULL);
 const char* preview="LIVE PREVIEW";ImVec2 text;igCalcTextSize(&text,preview,NULL,false,-1);if(width>340)ImDrawList_AddText_Vec2(draw,(ImVec2){end.x-text.x-16,at.y+13},muted,preview,NULL);
 ImDrawList_AddLine(draw,(ImVec2){at.x,at.y+header},(ImVec2){end.x,at.y+header},line,1);
 float side=width>400?132:0,body=at.y+header+14;
 if(side){ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+16,body+7},muted,"Community",NULL);ImDrawList_AddRectFilled(draw,(ImVec2){at.x+10,body+font+20},(ImVec2){at.x+side-8,body+font*2+35},igColorConvertFloat4ToU32(c->button),5,0);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+20,body+font+27},ink,"Players",NULL);ImDrawList_AddLine(draw,(ImVec2){at.x+side,at.y+header},(ImVec2){at.x+side,end.y},line,1);}
 float left=at.x+side+16;ImDrawList_AddText_Vec2(draw,(ImVec2){left,body},ink,"Make it yours",NULL);
 if(height>130){ImDrawList_AddText_Vec2(draw,(ImVec2){left,body+font+7},muted,"Your community, your colors.",NULL);float low=body+font*2+22;ImDrawList_AddRectFilled(draw,(ImVec2){left,low},(ImVec2){left+100,low+font+18},igColorConvertFloat4ToU32(c->button),6,0);ImDrawList_AddText_Vec2(draw,(ImVec2){left+13,low+9},ink,"Connect",NULL);if(width-side>300){ImDrawList_AddRectFilled(draw,(ImVec2){left+112,low},(ImVec2){left+224,low+font+18},igColorConvertFloat4ToU32(c->highlight),6,0);ImDrawList_AddText_Vec2(draw,(ImVec2){left+125,low+9},ink,"Highlight",NULL);}}
 if(height>150&&width-side>420){float low=body+font*2+22,left_input=left+240;ImVec2 a={left_input,low},b={end.x-16,low+font+18};ImDrawList_AddRectFilled(draw,a,b,igColorConvertFloat4ToU32(c->controls),6,0);ImDrawList_AddText_Vec2(draw,(ImVec2){a.x+10,a.y+9},ink,"Input / select",NULL);}
 if(height>320){
  float row_top=body+font*3+65;float row_left=left,row_width=end.x-left-16;
  for(int i=0;i<3;i++){float y=row_top+i*(font*2+30);if(y+font*2+20>end.y-16)break;
   ImDrawList_AddRectFilled(draw,(ImVec2){row_left,y},(ImVec2){row_left+row_width,y+font*2+20},igColorConvertFloat4ToU32(theme_mix(c->background,c->text,i%2?.07f:.035f)),6,0);
   ImDrawList_AddCircleFilled(draw,(ImVec2){row_left+22,y+font+10},12,igColorConvertFloat4ToU32(i==0?c->highlight:c->button),24);
   ImDrawList_AddText_Vec2(draw,(ImVec2){row_left+44,y+8},ink,i==0?"Your profile":i==1?"Community":"Clan chat",NULL);
   ImDrawList_AddText_Vec2(draw,(ImVec2){row_left+44,y+font+13},muted,i==0?"Online":"Your community",NULL);
  }
 }
 ImDrawList_PopClipRect(draw);ImDrawList_AddRect(draw,at,end,line,9,0,1);igSpacing();
}
// The effect editor's pad: the draft's background without its effect (the editor paints that), and no image.
static void theme_fx_base(ImDrawList* draw,ImVec2 min,ImVec2 max,void* context){uint64_t hash=0;theme_paint_base((const social_theme_config*)context,draw,min,max,NULL,&hash);}
static void seasonal_editor(social_theme_config* c){
 theme_card_begin("##seasonal_category");igTextUnformatted(LocalizeText("TEXT_SPECIAL_CATEGORY"),NULL);
 if(!ui_settings_seen("SOCIAL_SPECIAL_CATEGORY")){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x+8,p.y-igGetFrameHeight(),igGetFrameHeight(),"SOCIAL_SPECIAL_CATEGORY");}
 igTextWrapped("%s",LocalizeText("TEXT_SPECIAL_HINT"));
 bool automatic=c->special.automatic,holiday=c->special.holiday;
 igBeginDisabled(automatic);
 if(igCheckbox(LocalizeText("TEXT_SPECIAL_HOLIDAY"),&holiday)){c->special.holiday=holiday;ui_settings_mark_seen("SOCIAL_SPECIAL_HOLIDAY");}
 if(!ui_settings_seen("SOCIAL_SPECIAL_HOLIDAY")){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x+8,p.y-igGetFrameHeight(),igGetFrameHeight(),"SOCIAL_SPECIAL_HOLIDAY");}
 if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_SPECIAL_HOLIDAY_HINT"));
 igEndDisabled();
 if(igCheckbox(LocalizeText("TEXT_SPECIAL_AUTO"),&automatic)){c->special.automatic=automatic;ui_settings_mark_seen("SOCIAL_SPECIAL_AUTO");}
 if(!ui_settings_seen("SOCIAL_SPECIAL_AUTO")){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x+8,p.y-igGetFrameHeight(),igGetFrameHeight(),"SOCIAL_SPECIAL_AUTO");}
 if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_SPECIAL_AUTO_HINT"));
 if(automatic){
  igTextWrapped("%s",LocalizeText("TEXT_SPECIAL_AUTO_HINT"));igSetNextItemWidth(-1);
  const char* calendars[]={"TEXT_SPECIAL_LOCAL_CALENDAR","TEXT_SPECIAL_NORTH","TEXT_SPECIAL_SOUTH"};
  if(igBeginCombo("##season_calendar",LocalizeText(calendars[c->special.hemisphere]),0)){for(int i=0;i<3;i++)if(igSelectable_Bool(LocalizeText(calendars[i]),c->special.hemisphere==i,0,(ImVec2){0,0})){c->special.hemisphere=i;ui_settings_mark_seen("SOCIAL_SPECIAL_HEMISPHERE");}igEndCombo();}
  if(!ui_settings_seen("SOCIAL_SPECIAL_HEMISPHERE")){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x-ui_settings_new_bubble_width()-8,p.y-igGetFrameHeight(),igGetFrameHeight(),"SOCIAL_SPECIAL_HEMISPHERE");}
 }
 int shown=seasonal_resolve(&c->special).theme;igBeginDisabled(automatic);igSetNextItemWidth(-1);
 if(igBeginCombo("##special_theme",LocalizeText(seasonal_names[shown]),0)){
  for(int i=0;i<SPECIAL_THEMES;i++){char key[64];snprintf(key,sizeof(key),"SOCIAL_SPECIAL_THEME_%d",i);bool selected=c->special.theme==i;
   if(igSelectable_Bool(LocalizeText(seasonal_names[i]),selected,0,(ImVec2){0,0})){seasonal_note_manual(&c->special,i);ui_settings_mark_seen("SOCIAL_SPECIAL_CATEGORY");ui_settings_mark_seen(key);}
   if(i&&!ui_settings_seen(key)){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x-ui_settings_new_bubble_width()-8,p.y-igGetFrameHeight(),igGetFrameHeight(),key);}
  }igEndCombo();
 }
 igEndDisabled();
 if(shown){
  bool motion=c->special.motion,decor=c->special.decorations;
  if(igCheckbox(LocalizeText("TEXT_SPECIAL_MOTION"),&motion)){c->special.motion=motion;ui_settings_mark_seen("SOCIAL_SPECIAL_MOTION");}
  if(!ui_settings_seen("SOCIAL_SPECIAL_MOTION")){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x+8,p.y-igGetFrameHeight(),igGetFrameHeight(),"SOCIAL_SPECIAL_MOTION");}
  if(igCheckbox(LocalizeText("TEXT_SPECIAL_DECORATIONS"),&decor)){c->special.decorations=decor;ui_settings_mark_seen("SOCIAL_SPECIAL_DECORATIONS");}
  if(!ui_settings_seen("SOCIAL_SPECIAL_DECORATIONS")){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x+8,p.y-igGetFrameHeight(),igGetFrameHeight(),"SOCIAL_SPECIAL_DECORATIONS");}
  float column=igGetFontSize()*10;
  background_fx_row(LocalizeText("TEXT_SPECIAL_SPEED"),column);bool fresh=!ui_settings_seen("SOCIAL_SPECIAL_SPEED");if(fresh)igSetNextItemWidth(fmaxf(48,igCalcItemWidth()-ui_settings_new_bubble_width()-8));
  if(igSliderFloat("##seasonal_speed",&c->special.speed,.25f,2,"%.2fx",ImGuiSliderFlags_AlwaysClamp))ui_settings_mark_seen("SOCIAL_SPECIAL_SPEED");
  if(fresh){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x+8,p.y-igGetFrameHeight(),igGetFrameHeight(),"SOCIAL_SPECIAL_SPEED");}
  for(int i=0;i<SPECIAL_ENTITIES;i++)if(seasonal_masks[shown]&(1u<<i)){
   char key[64],id[64];snprintf(key,sizeof(key),"SOCIAL_SPECIAL_ENTITY_%d",i);snprintf(id,sizeof(id),"##special_entity_%d",i);fresh=!ui_settings_seen(key);
   background_fx_row(LocalizeText(seasonal_entities[i]),column);if(fresh)igSetNextItemWidth(fmaxf(48,igCalcItemWidth()-ui_settings_new_bubble_width()-8));
   if(igSliderInt(id,&c->special.count[i],0,seasonal_limits[i],"%d",ImGuiSliderFlags_AlwaysClamp))ui_settings_mark_seen(key);
   if(fresh){ImVec2 p;igGetItemRectMax(&p);ui_settings_new_bubble_for(p.x+8,p.y-igGetFrameHeight(),igGetFrameHeight(),key);}
  }
 }
 theme_card_end();
}
void ui_social_theme_settings(void){
 ImGuiStyle editor_style=ui_social_theme_begin();theme_edit_begin();static bool failed;social_theme_config* c=&social_theme_draft;ImVec2 room;igGetContentRegionAvail(&room);
 ui_social_begin_child("##theme_editor_layout",(ImVec2){0,fmaxf(1,room.y)},0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
 igGetContentRegionAvail(&room);bool split_preview=room.x>=1000;igTextDisabled("A personal look for your community.");igSpacing();if(!split_preview&&room.y>=480)theme_preview(c,165);
 igGetContentRegionAvail(&room);float footer=igGetFrameHeightWithSpacing()+16+(failed?igGetTextLineHeightWithSpacing()*2:0);
 float preview_width=split_preview?floorf(room.x*.42f):0,body_height=fmaxf(1,room.y-footer);
 if(split_preview){
  ui_social_begin_child("##theme_large_preview",(ImVec2){preview_width,body_height},0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  ImVec2 preview_room;igGetContentRegionAvail(&preview_room);theme_preview(c,fmaxf(150,preview_room.y-12));igEndChild();igSameLine(0,12);
 }
 ui_social_begin_child("##theme_editor_body",(ImVec2){0,body_height},0,0);
 seasonal_editor(c);
 theme_card_begin("##theme_presets_card");igTextUnformatted("Start with a preset",NULL);igSpacing();
 const char* names[]={"Default","Ocean","Violet","Forest","Light"};igGetContentRegionAvail(&room);int columns=(int)(room.x/(igGetFontSize()*7+20));columns=columns<1?1:columns>5?5:columns;
 if(igBeginTable("##theme_presets",columns,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){
  for(int i=0;i<5;i++){igTableNextColumn();igPushID_Int(i);social_theme_config preset=theme_preset(i);ImVec2 at,size;igGetCursorScreenPos(&at);igGetContentRegionAvail(&size);float h=igGetFontSize()+58;bool hit=igInvisibleButton(names[i],(ImVec2){fmaxf(1,size.x),h},0),hover=igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();ImVec2 end={at.x+size.x,at.y+h};ImDrawList_AddRectFilled(draw,at,end,igColorConvertFloat4ToU32(preset.background),7,0);ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+10,at.y+10},igColorConvertFloat4ToU32(preset.text),names[i],NULL);float y=at.y+igGetFontSize()+27;ImDrawList_AddRectFilled(draw,(ImVec2){at.x+10,y},(ImVec2){end.x-10,y+15},igColorConvertFloat4ToU32(preset.button),4,0);ImDrawList_AddRect(draw,at,end,igGetColorU32_Col(hover?ImGuiCol_Button:ImGuiCol_Border,1),7,0,hover?2:1);if(hover)igSetMouseCursor(ImGuiMouseCursor_Hand);if(hit){background_fx fx=c->fx;background_blob blob=c->blob;background_galaxy galaxy=c->galaxy;background_smoke smoke=c->smoke;seasonal_theme special=c->special;*c=preset;special.automatic=0;special.theme=SPECIAL_CUSTOM;special.holiday=0;special.holiday_active=0;c->special=special;c->fx=fx;c->blob=blob;c->galaxy=galaxy;c->smoke=smoke;}igPopID();}
  igEndTable();
 }theme_card_end();
 igBeginDisabled(c->special.automatic||c->special.theme!=SPECIAL_CUSTOM);
 theme_card_begin("##theme_background_card");igTextUnformatted("Background",NULL);igTextDisabled("Choose one style.");igSpacing();
 const char* modes[]={"Single color","Gradient","Local image"};igGetContentRegionAvail(&room);bool wide=room.x>=460;
 if(igBeginTable("##theme_modes",wide?3:1,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){
  for(int i=0;i<3;i++){igTableNextColumn();bool checked=c->mode==i;igPushStyleColor_Vec4(ImGuiCol_Text,igGetStyle()->Colors[checked?ImGuiCol_Text:ImGuiCol_TextDisabled]);if(igCheckbox(modes[i],&checked)&&checked)c->mode=i;igPopStyleColor(1);}igEndTable();
 }
 igSpacing();igSeparator();igSpacing();
 if(c->mode==0)theme_color_row("Background color",&c->background);
 else if(c->mode==1){
  igAlignTextToFramePadding();igTextUnformatted("Color stops",NULL);igSameLine(0,12);igSetNextItemWidth(120);int previous=c->count;if(igInputInt("##stop_count",&c->count,1,4,0)){c->count=c->count<2?2:c->count>SOCIAL_THEME_STOPS?SOCIAL_THEME_STOPS:c->count;for(int i=previous;i<c->count;i++)c->stops[i]=c->stops[previous-1];}
  igCheckbox("Vertical gradient",&c->vertical);igSpacing();
  if(ui_social_begin_child("##theme_colors",(ImVec2){0,fminf(190,c->count*igGetFrameHeightWithSpacing()+24)},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,0)){for(int i=0;i<c->count;i++){char label[32];snprintf(label,sizeof(label),"Color %02d",i+1);theme_color_row(label,&c->stops[i]);}}igEndChild();
 }else{
  if(igButton(social_theme_draft_image?"Replace image...":"Choose image...",(ImVec2){0,0})){if(!theme_choose_image())failed=true;else failed=false;}
  if(social_theme_draft_image){igSameLine(0,12);igTextDisabled("%d x %d",social_theme_draft_w,social_theme_draft_h);igSpacing();igSetNextItemWidth(-100);igSliderFloat("Zoom",&c->zoom,1,8,"%.2fx",0);igSetNextItemWidth(-100);igSliderFloat("Horizontal",&c->pan_x,0,1,"%.2f",0);igSetNextItemWidth(-100);igSliderFloat("Vertical",&c->pan_y,0,1,"%.2f",0);igTextWrapped("Drag the live preview to position your image.");}else igTextDisabled("PNG, JPG or BMP. Your image stays on this PC.");
 }theme_card_end();
 theme_card_begin("##theme_fx_card");igTextUnformatted(LocalizeText("TEXT_SOCIAL_THEME_FX"),NULL);igTextDisabled("%s",LocalizeText("TEXT_SOCIAL_THEME_FX_HINT"));igSpacing();
 background_fx_editor(&c->fx,&c->blob,&c->galaxy,&c->smoke,1.6f,c->background,theme_fx_base,c,"SOCIAL_THEME_FX",BACKGROUND_FX_PART_ALL);theme_card_end();
 theme_card_begin("##theme_palette_card");igTextUnformatted("Controls & typography",NULL);igTextDisabled("Click a swatch to edit its color.");igSpacing();theme_color_row("Button",&c->button);theme_color_row("Button highlight",&c->highlight);theme_color_row("Inputs & selectors",&c->controls);if(igIsItemHovered(0))igSetTooltip("Inputs, dropdowns, sliders and checkbox backgrounds");theme_color_row("Text",&c->text);theme_card_end();
 igEndDisabled();
 theme_card_begin("##theme_spacing_card");igTextUnformatted(LocalizeText("TEXT_SOCIAL_EDGE_SPACE"),NULL);
 if(!ui_settings_seen("TEXT_SOCIAL_EDGE_SPACE")){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+8,end.y-igGetTextLineHeight(),igGetTextLineHeight(), "TEXT_SOCIAL_EDGE_SPACE");}
 igTextWrapped("Minimum space between window edges and their contents. At least 8 pixels.");igSetNextItemWidth(-1);
 if(igSliderFloat("##social_edge_space",&c->edge_space,8,40,"%.0f px",ImGuiSliderFlags_AlwaysClamp)||igIsItemActivated())ui_settings_mark_seen("TEXT_SOCIAL_EDGE_SPACE");theme_card_end();
 igEndChild();igSpacing();
 if(split_preview)igSetCursorPosX(igGetCursorPosX()+preview_width+12);
 if(failed)igTextColored((ImVec4){1,.35f,.3f,1},"Could not read or save the theme. Please try again.");
 igBeginDisabled(!c->special.automatic&&!c->special.theme&&c->mode==2&&!social_theme_draft_image);if(igButton("Save theme###social_theme_save",(ImVec2){130,0})){if(theme_apply()){social_theme_open=false;failed=false;}else failed=true;}igEndDisabled();igSameLine(0,8);
 igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[ImGuiCol_FrameBg]);if(igButton("Cancel###social_theme_cancel",(ImVec2){100,0}))social_theme_open=false;igPopStyleColor(1);
 if(!social_theme_open){stbi_image_free(social_theme_draft_image);social_theme_draft_image=NULL;}
 igEndChild();
 ui_social_theme_end(editor_style);
}
