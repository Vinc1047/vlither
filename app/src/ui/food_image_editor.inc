// Image editing is a draft: Apply creates one ordinary, undoable drawing step.
static void food_image_checker(ImDrawList* draw,ImVec2 at,float side){
 for(int y=0;y<(int)ceilf(side/12);y++)for(int x=0;x<(int)ceilf(side/12);x++)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+x*12,at.y+y*12},(ImVec2){at.x+fminf(side,(x+1)*12),at.y+fminf(side,(y+1)*12)},(x+y)%2?0xff292c30:0xff363a40,0,0);
}
static void food_image_source(float side){
 food_image* image=&imported_image;ImVec2 box;igGetCursorScreenPos(&box);igInvisibleButton("##food_image_source",(ImVec2){side,side},0);touch_controls_canvas(false);bool activated=igIsItemActivated(),active=igIsItemActive();ImDrawList* draw=igGetWindowDrawList();food_image_checker(draw,box,side);
 float fit=side/fmaxf(image->width,image->height),w=image->width*fit,h=image->height*fit;ImVec2 at={box.x+(side-w)*.5f,box.y+(side-h)*.5f},end={at.x+w,at.y+h};
 if(!picture_atlas_draw(draw,(const uint32_t*)image->pixels,image->width,image->height,at,end,0)){
  int step=(int)fmaxf(1,ceilf(fmaxf(image->width,image->height)/128.f));
  for(int y=0;y<image->height;y+=step)for(int x=0;x<image->width;x+=step){uint32_t color;memcpy(&color,image->pixels+4*(y*image->width+x),4);if(color>>24)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+x*fit,at.y+y*fit},(ImVec2){at.x+fminf(image->width,x+step)*fit,at.y+fminf(image->height,y+step)*fit},color,0,0);}
 }
 ImVec2 mouse=igGetIO_Nil()->MousePos;float u=fmaxf(0,fminf(1,(mouse.x-at.x)/w)),v=fmaxf(0,fminf(1,(mouse.y-at.y)/h));bool inside=mouse.x>=at.x&&mouse.x<end.x&&mouse.y>=at.y&&mouse.y<end.y;
 static ImVec2 crop_start;
 if(activated&&inside){
  if(image_crop_tool){crop_start=(ImVec2){u,v};image_crop_drag=true;}
  else{image_draft.seed_x=(int)fminf(image->width-1,floorf(u*image->width));image_draft.seed_y=(int)fminf(image->height-1,floorf(v*image->height));image_draft.seeded=true;if(image_draft.selector!=FOOD_IMAGE_BACKGROUND)image_draft.selector=FOOD_IMAGE_WAND;image_dirty=true;}
 }
 if(image_crop_drag){
  if(active||igIsMouseReleased_Nil(ImGuiMouseButton_Left)){
   float dx=1.f/image->width,dy=1.f/image->height;
   image_draft.crop[0]=fminf(1-dx,fminf(crop_start.x,u));image_draft.crop[1]=fminf(1-dy,fminf(crop_start.y,v));
   image_draft.crop[2]=fminf(1,fmaxf(image_draft.crop[0]+dx,fmaxf(crop_start.x,u)));image_draft.crop[3]=fminf(1,fmaxf(image_draft.crop[1]+dy,fmaxf(crop_start.y,v)));
   image_dirty=true;
  }if(!igIsMouseDown_Nil(ImGuiMouseButton_Left))image_crop_drag=false;
 }
 ImVec2 low={at.x+image_draft.crop[0]*w,at.y+image_draft.crop[1]*h},high={at.x+image_draft.crop[2]*w,at.y+image_draft.crop[3]*h};
 ImDrawList_AddRectFilled(draw,at,(ImVec2){end.x,low.y},0x99000000,0,0);ImDrawList_AddRectFilled(draw,(ImVec2){at.x,high.y},end,0x99000000,0,0);
 ImDrawList_AddRectFilled(draw,(ImVec2){at.x,low.y},(ImVec2){low.x,high.y},0x99000000,0,0);ImDrawList_AddRectFilled(draw,(ImVec2){high.x,low.y},(ImVec2){end.x,high.y},0x99000000,0,0);
 ImDrawList_AddRect(draw,low,high,0xffedb45b,0,0,2);
 if(image_draft.seeded){ImVec2 seed={at.x+(image_draft.seed_x+.5f)*fit,at.y+(image_draft.seed_y+.5f)*fit};ImDrawList_AddCircle(draw,seed,5,0xff76ef8c,20,2);}
 ImDrawList_AddRect(draw,box,(ImVec2){box.x+side,box.y+side},0xff5a5048,4,0,1);
}
static void food_image_editor_popup(void){
 if(!imported_image.pixels)return;
 if(image_edit_requested){image_edit_requested=false;image_draft=imported_edit;image_crop_tool=image_crop_drag=false;image_dirty=true;igOpenPopup_Str(LocalizeLabel("TEXT_FOOD_IMAGE_EDITOR_TITLE"),0);}
 ImGuiViewport* view=igGetMainViewport();ImVec2 center;ImGuiViewport_GetCenter(&center,view);igSetNextWindowPos(center,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){fminf(760,view->Size.x-32),fminf(660,view->Size.y-32)},ImGuiCond_Appearing);
 ImVec2 limit={fmaxf(1,view->WorkSize.x-16),fmaxf(1,view->WorkSize.y-16)};
 igSetNextWindowSizeConstraints((ImVec2){fminf(520,limit.x),fminf(430,limit.y)},limit,NULL,NULL);
 if(!igBeginPopupModal(LocalizeLabel("TEXT_FOOD_IMAGE_EDITOR_TITLE"),NULL,ImGuiWindowFlags_NoSavedSettings))return;
 igTextColored((ImVec4){.55f,.8f,1,1},"%s",LocalizeText("TEXT_FOOD_IMAGE_EDITOR_HINT"));igSeparator();
 if(image_dirty){if(food_image_mask(&imported_image,&image_draft)){food_image_render(&imported_image,&image_draft,image_preview,N,FOOD_SHAPE_FOOD_COLOR);image_dirty=false;}}
 ImVec2 room;igGetContentRegionAvail(&room);float body=fmaxf(220,room.y-igGetFrameHeightWithSpacing()-16);
 if(igBeginTable("##food_image_layout",2,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,body},0)){
  igTableNextColumn();ui_social_begin_child("##food_image_pictures",(ImVec2){0,body},0,0);igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_SOURCE"),NULL);igGetContentRegionAvail(&room);float source_side=fminf(room.x,fmaxf(120,body*.54f));igSetCursorPosX(igGetCursorPosX()+(room.x-source_side)*.5f);food_image_source(source_side);
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText(image_crop_tool?"TEXT_FOOD_IMAGE_CROP_HINT":"TEXT_FOOD_IMAGE_SELECT_HINT"));igPopTextWrapPos();
  igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_RESULT"),NULL);igGetContentRegionAvail(&room);float result_side=fminf(room.x,fmaxf(80,body*.28f));ImVec2 at;igSetCursorPosX(igGetCursorPosX()+(room.x-result_side)*.5f);igGetCursorScreenPos(&at);igDummy((ImVec2){result_side,result_side});food_image_checker(igGetWindowDrawList(),at,result_side);draw_cells(igGetWindowDrawList(),image_preview,at,result_side/N,0xff7cdfff);igEndChild();
  igTableNextColumn();ui_social_begin_child("##food_image_options",(ImVec2){0,body},0,0);
  igSeparatorText(LocalizeText("TEXT_FOOD_IMAGE_TRANSFORM"));
  igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_SCALE"),NULL);igSetNextItemWidth(-1);image_dirty|=igSliderFloat("##image_scale",&image_draft.scale,.1f,4,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
  igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_ROTATE"),NULL);igSetNextItemWidth(-1);image_dirty|=igSliderFloat("##image_rotation",&image_draft.rotation,-180,180,"%.0f°",ImGuiSliderFlags_AlwaysClamp);
  igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_STRETCH"),NULL);igSetNextItemWidth(-1);image_dirty|=igSliderFloat2("##image_stretch",image_draft.stretch,.25f,4,"%.2fx",ImGuiSliderFlags_AlwaysClamp);
  igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_POSITION"),NULL);igSetNextItemWidth(-1);image_dirty|=igSliderFloat2("##image_position",image_draft.offset,-.5f,.5f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
  igCheckbox(LocalizeLabel("TEXT_FOOD_IMAGE_CROP"),&image_crop_tool);igSameLine(0,8);if(igButton(LocalizeLabel("TEXT_FOOD_IMAGE_UNCROP"),(ImVec2){0,0})){image_draft.crop[0]=image_draft.crop[1]=0;image_draft.crop[2]=image_draft.crop[3]=1;image_dirty=true;}
  igSeparatorText(LocalizeText("TEXT_FOOD_IMAGE_MASK"));
  igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_SELECTOR"),NULL);igSetNextItemWidth(-1);
  const char* selectors[]={LocalizeText("TEXT_FOOD_IMAGE_AUTO"),LocalizeText("TEXT_FOOD_IMAGE_ALPHA"),LocalizeText("TEXT_FOOD_IMAGE_BACKGROUND"),LocalizeText("TEXT_FOOD_IMAGE_WAND")};image_dirty|=igCombo_Str_arr("##image_selector",&image_draft.selector,selectors,4,-1);
  bool alpha=image_draft.selector==FOOD_IMAGE_ALPHA||(image_draft.selector==FOOD_IMAGE_AUTO&&imported_image.transparent);igBeginDisabled(alpha);igTextUnformatted(LocalizeText("TEXT_FOOD_IMAGE_SENSITIVITY"),NULL);igSetNextItemWidth(-1);image_dirty|=igSliderFloat("##image_sensitivity",&image_draft.sensitivity,0,100,"%.0f%%",ImGuiSliderFlags_AlwaysClamp);igEndDisabled();
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_FOOD_IMAGE_SENSITIVITY_HINT"));igPopTextWrapPos();image_dirty|=igCheckbox(LocalizeLabel("TEXT_FOOD_IMAGE_INVERSE"),&image_draft.inverse);
  if(igButton(LocalizeLabel("TEXT_RESET_DAEE7606"),(ImVec2){-1,0})){image_draft=food_image_defaults();image_dirty=true;image_crop_tool=image_crop_drag=false;}
  igEndChild();igEndTable();
 }
 // Use the latest slider or crop change even when Apply is clicked in this frame.
 if(image_dirty&&food_image_mask(&imported_image,&image_draft)){food_image_render(&imported_image,&image_draft,image_preview,N,FOOD_SHAPE_FOOD_COLOR);image_dirty=false;}
 igSeparator();ImVec2 footer;igGetContentRegionAvail(&footer);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(footer.x-272)*.5f));igBeginDisabled(image_dirty);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.45f,.25f,1});
 if(igButton(LocalizeLabel("TEXT_FOOD_IMAGE_APPLY"),(ImVec2){140,0})){remember();memcpy(cells,image_preview,CELLS);imported_edit=image_draft;igCloseCurrentPopup();}igPopStyleColor(1);igEndDisabled();igSameLine(0,12);
 if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){120,0}))igCloseCurrentPopup();igEndPopup();
}
