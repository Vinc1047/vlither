// Custom cursors are stored locally as portable RGBA PNGs, never as paths into
// another folder. Cancel leaves the current cursor and its saved image intact.
#include "picture_atlas.h"
#include "cursor_image.h"
#ifdef _WIN32
#include "../windows_cursor.h"
static struct {
 bool requested,dirty,error;uint8_t* source;int w,h,size,kind;float crop[4],angle,hot[2];bool flip_x,flip_y;
 uint32_t pixels[128*128];uint64_t hash;
} cursor_edit;
static void cursor_edit_source(uint8_t* pixels,int w,int h,POINT hot){
 stbi_image_free(cursor_edit.source);cursor_edit.source=pixels;cursor_edit.w=w;cursor_edit.h=h;
 cursor_edit.crop[0]=cursor_edit.crop[1]=0;cursor_edit.crop[2]=cursor_edit.crop[3]=1;
 cursor_edit.angle=0;cursor_edit.flip_x=cursor_edit.flip_y=false;cursor_edit.hot[0]=(float)hot.x/fmaxf(1,w-1);cursor_edit.hot[1]=(float)hot.y/fmaxf(1,h-1);cursor_edit.dirty=true;cursor_edit.error=false;
}
static void cursor_edit_system(int kind){
 int w,h;POINT hot;uint8_t* pixels=windows_cursor_pixels(windows_cursor_system(kind),&w,&h,&hot);
 if(pixels)cursor_edit_source(pixels,w,h,hot);else cursor_edit.error=true;
}
static void cursor_edit_open(user_settings* settings){
 cursor_edit.requested=true;cursor_edit.size=settings->custom_cursor_size;cursor_edit.kind=settings->custom_cursor_kind;
 int w,h,c;uint8_t* pixels=NULL;
 if(cursor_edit.kind==4&&stbi_info("app/res/user/custom-cursor.png",&w,&h,&c)&&w>0&&h>0&&w<=128&&h<=128)pixels=stbi_load("app/res/user/custom-cursor.png",&w,&h,&c,4);
 if(pixels)cursor_edit_source(pixels,w,h,(POINT){settings->custom_cursor_hot_x,settings->custom_cursor_hot_y});
 else {cursor_edit.kind=cursor_edit.kind<4?cursor_edit.kind:0;cursor_edit_system(cursor_edit.kind);}
}
static void cursor_edit_choose(void){
 wchar_t file[32768]=L"";OPENFILENAMEW dialog={0};dialog.lStructSize=sizeof(dialog);dialog.lpstrFile=file;dialog.nMaxFile=32768;dialog.lpstrFilter=L"Cursor files and images\0*.cur;*.ico;*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga\0Windows cursors\0*.cur;*.ico\0Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga\0\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 if(!native_open_file(&dialog))return;
 const wchar_t* extension=wcsrchr(file,L'.');int w=0,h=0;POINT hot={0};uint8_t* pixels=NULL;
 if(extension&&(!_wcsicmp(extension,L".cur")||!_wcsicmp(extension,L".ico"))){
  bool icon_file=!_wcsicmp(extension,L".ico");HANDLE native=LoadImageW(NULL,file,icon_file?IMAGE_ICON:IMAGE_CURSOR,0,0,LR_LOADFROMFILE);
  if(native){pixels=windows_cursor_pixels((HCURSOR)native,&w,&h,&hot);if(icon_file)DestroyIcon((HICON)native);else DestroyCursor((HCURSOR)native);}
 }else{
  FILE* input=_wfopen(file,L"rb");if(input){fseek(input,0,SEEK_END);long length=ftell(input);rewind(input);if(length>0&&length<=32*1024*1024){uint8_t* bytes=malloc((size_t)length);if(bytes){int channels;if(fread(bytes,1,length,input)==(size_t)length&&stbi_info_from_memory(bytes,(int)length,&w,&h,&channels)&&w>0&&h>0&&w<=8192&&h<=8192&&(int64_t)w*h<=16777216)pixels=stbi_load_from_memory(bytes,(int)length,&w,&h,&channels,4);free(bytes);}}fclose(input);}
 }
 if(pixels){cursor_edit.kind=4;cursor_edit_source(pixels,w,h,hot);}else cursor_edit.error=true;
}
static void cursor_editor_draw_preview(ImDrawList* draw,const user_settings* settings,ImVec2 low,ImVec2 high){
 if(!cursor_edit.source)return;
 if(settings->custom_cursor_color){
  uint32_t tinted[128*128];for(int i=0;i<cursor_edit.size*cursor_edit.size;i++){uint32_t pixel=cursor_edit.pixels[i];float light=fmaxf(pixel&255,fmaxf((pixel>>8)&255,(pixel>>16)&255));tinted[i]=(pixel&0xff000000)|(uint32_t)(light*settings->cursor_color[0])|((uint32_t)(light*settings->cursor_color[1])<<8)|((uint32_t)(light*settings->cursor_color[2])<<16);}
  picture_atlas_draw(draw,tinted,cursor_edit.size,cursor_edit.size,low,high,0);
 }else picture_atlas_draw_cached(draw,cursor_edit.pixels,cursor_edit.size,cursor_edit.size,low,high,0,&cursor_edit.hash);
}
static void cursor_editor_popup(tenv* env){
 user_settings* settings=&env->usr->usrs;
 if(cursor_edit.requested){cursor_edit.requested=false;igOpenPopup_Str("##custom_cursor_editor",0);}
 ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowSize((ImVec2){fminf(740,viewport->WorkSize.x-24),0},ImGuiCond_Appearing);
 igSetNextWindowSizeConstraints((ImVec2){fminf(600,viewport->WorkSize.x-24),0},(ImVec2){viewport->WorkSize.x-24,viewport->WorkSize.y-24},NULL,NULL);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){18,16}));igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,8});igPushStyleVar_Vec2(ImGuiStyleVar_CellPadding,(ImVec2){12,8});igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){8,5});igPushStyleVar_Float(ImGuiStyleVar_FrameRounding,4);
 if(!igBeginPopupModal("##custom_cursor_editor",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_AlwaysAutoResize)){igPopStyleVar(5);return;}
 ImFont* bold=env->usr->imgui_data.regular_font_bold[settings->ui_font_size];if(bold)igPushFont(bold,bold->LegacySize*1.15f);igTextUnformatted(LocalizeText("TEXT_CUSTOM_CURSOR"),NULL);if(bold)igPopFont();
 igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CURSOR_EDITOR_SUBTITLE"));igPopTextWrapPos();igSpacing();
 const char* choices[]={LocalizeText("TEXT_CURSOR_ARROW"),LocalizeText("TEXT_CURSOR_CROSS"),LocalizeText("TEXT_CURSOR_HAND"),LocalizeText("TEXT_CURSOR_TEXT"),LocalizeText("TEXT_CURSOR_IMAGE")};
 igSetNextItemWidth(210);if(igCombo_Str_arr("##cursor_shape",&cursor_edit.kind,choices,5,-1)&&cursor_edit.kind<4)cursor_edit_system(cursor_edit.kind);
 igSameLine(0,10);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.16f,.34f,.53f,1});if(igButton(LocalizeLabel("TEXT_CURSOR_SELECT_FILE"),(ImVec2){0,0}))cursor_edit_choose();igPopStyleColor(1);igSpacing();igSeparator();
 bool changed=cursor_edit.dirty;
 if(igBeginTable("##cursor_edit_columns",2,ImGuiTableFlags_SizingStretchSame|ImGuiTableFlags_BordersInnerV,(ImVec2){0,0},0)){
  igTableNextColumn();igSeparatorText(LocalizeText("TEXT_CURSOR_PREVIEW"));ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);float side=fmaxf(100,fminf(260,fminf(room.x-12,viewport->WorkSize.y-520)));at.x+=fmaxf(0,(room.x-side)*.5f);at.y+=6;igSetCursorScreenPos(at);
  ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,(ImVec2){at.x-6,at.y-6},(ImVec2){at.x+side+6,at.y+side+6},igGetColorU32_Col(ImGuiCol_FrameBg,1),6,0);for(int y=0;y<(int)side;y+=16)for(int x=0;x<(int)side;x+=16)ImDrawList_AddRectFilled(draw,(ImVec2){at.x+x,at.y+y},(ImVec2){at.x+fminf(x+16,side),at.y+fminf(y+16,side)},((x/16+y/16)%2)?0xff38332d:0xff28241f,0,0);
  if(cursor_edit.source&&changed){cursor_image_render(cursor_edit.source,cursor_edit.w,cursor_edit.h,cursor_edit.crop,cursor_edit.angle,cursor_edit.flip_x,cursor_edit.flip_y,cursor_edit.size,cursor_edit.pixels);cursor_edit.hash=0;cursor_edit.dirty=false;}
  cursor_editor_draw_preview(draw,settings,at,(ImVec2){at.x+side,at.y+side});
  ImDrawList_AddRect(draw,(ImVec2){at.x-6,at.y-6},(ImVec2){at.x+side+6,at.y+side+6},igGetColorU32_Col(ImGuiCol_Border,1),6,0,1);
  igInvisibleButton("##cursor_hotspot_preview",(ImVec2){side,side},0);touch_controls_canvas(false);
  if(igIsItemActive()&&igGetIO_Nil()->MouseDown[0]){ImVec2 mouse=igGetIO_Nil()->MousePos;for(int c=0;c<2;c++){float value=((c?mouse.y:mouse.x)-(c?at.y:at.x))/side;cursor_edit.hot[c]=fminf(1,fmaxf(0,value));}}
  ImVec2 target={at.x+cursor_edit.hot[0]*side,at.y+cursor_edit.hot[1]*side};ImDrawList_AddLine(draw,(ImVec2){target.x-7,target.y},(ImVec2){target.x+7,target.y},0xff5555ff,2);ImDrawList_AddLine(draw,(ImVec2){target.x,target.y-7},(ImVec2){target.x,target.y+7},0xff5555ff,2);
  igSpacing();igTextDisabled("%d x %d px",cursor_edit.size,cursor_edit.size);
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CURSOR_HOTSPOT_HINT"));igPopTextWrapPos();
  igSeparatorText(LocalizeText("TEXT_CURSOR_ACTUAL_SIZE"));
  ImVec2 actual;igGetCursorScreenPos(&actual);float actual_height=fmaxf(64,cursor_edit.size+16);ImDrawList_AddRectFilled(draw,actual,(ImVec2){actual.x+room.x,actual.y+actual_height},igGetColorU32_Col(ImGuiCol_FrameBg,1),4,0);ImVec2 actual_low={actual.x+(room.x-cursor_edit.size)*.5f,actual.y+(actual_height-cursor_edit.size)*.5f};cursor_editor_draw_preview(draw,settings,actual_low,(ImVec2){actual_low.x+cursor_edit.size,actual_low.y+cursor_edit.size});igDummy((ImVec2){room.x,actual_height});
  igTableNextColumn();igSeparatorText(LocalizeText("TEXT_CURSOR_TRANSFORM"));igTextUnformatted(LocalizeText("TEXT_CURSOR_SIZE"),NULL);igSetNextItemWidth(-1);cursor_edit.dirty|=igSliderInt("##cursor_size",&cursor_edit.size,16,128,"%d px",ImGuiSliderFlags_AlwaysClamp);
  igTextUnformatted(LocalizeText("TEXT_CURSOR_ROTATE"),NULL);igSetNextItemWidth(-1);cursor_edit.dirty|=igSliderFloat("##cursor_rotation",&cursor_edit.angle,-180,180,"%.0f",ImGuiSliderFlags_AlwaysClamp);
  cursor_edit.dirty|=igCheckbox(LocalizeLabel("TEXT_CURSOR_FLIP_X"),&cursor_edit.flip_x);cursor_edit.dirty|=igCheckbox(LocalizeLabel("TEXT_CURSOR_FLIP_Y"),&cursor_edit.flip_y);
  igSeparatorText(LocalizeText("TEXT_CURSOR_CROP"));
  if(igBeginTable("##cursor_crop_grid",2,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){
   const char* crop_labels[]={"TEXT_CURSOR_LEFT","TEXT_CURSOR_RIGHT","TEXT_CURSOR_TOP","TEXT_CURSOR_BOTTOM"};const int indices[]={0,2,1,3};
   for(int slot=0;slot<4;slot++){
    igTableNextColumn();int i=indices[slot];igTextUnformatted(LocalizeText(crop_labels[slot]),NULL);igSetNextItemWidth(-1);igPushID_Int(i);float percent=(i<2?cursor_edit.crop[i]:1-cursor_edit.crop[i])*100;
    if(igSliderFloat("##crop",&percent,0,99,"%.0f%%",ImGuiSliderFlags_AlwaysClamp)){
     cursor_edit.crop[i]=i<2?percent/100:1-percent/100;
     if(i<2)cursor_edit.crop[i]=fminf(cursor_edit.crop[i],cursor_edit.crop[i+2]-.01f);else cursor_edit.crop[i]=fmaxf(cursor_edit.crop[i],cursor_edit.crop[i-2]+.01f);cursor_edit.dirty=true;
    }igPopID();
   }igEndTable();
  }
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CURSOR_CROP_HINT"));igPopTextWrapPos();igSpacing();
  if(igButton(LocalizeLabel("TEXT_CURSOR_RESET_EDIT"),(ImVec2){-1,0})){cursor_edit.angle=0;cursor_edit.flip_x=cursor_edit.flip_y=false;cursor_edit.crop[0]=cursor_edit.crop[1]=0;cursor_edit.crop[2]=cursor_edit.crop[3]=1;cursor_edit.dirty=true;}
  igEndTable();
 }
 if(cursor_edit.error)igTextColored((ImVec4){1,.4f,.4f,1},"%s",LocalizeText("TEXT_CURSOR_IMAGE_FAILED"));
 igSeparator();float width=240+igGetStyle()->ItemSpacing.x;ImVec2 room;igGetContentRegionAvail(&room);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(room.x-width)*.5f));
 igBeginDisabled(!cursor_edit.source);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.13f,.40f,.25f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.18f,.52f,.32f,1});
 if(igButton(LocalizeLabel("TEXT_CURSOR_APPLY"),(ImVec2){120,0})){
  cursor_image_render(cursor_edit.source,cursor_edit.w,cursor_edit.h,cursor_edit.crop,cursor_edit.angle,cursor_edit.flip_x,cursor_edit.flip_y,cursor_edit.size,cursor_edit.pixels);
  struct {unsigned char* bytes;size_t length,room;bool failed;} out={0};
  bool ok=stbi_write_png_to_func(photo_png_append,&out,cursor_edit.size,cursor_edit.size,4,cursor_edit.pixels,cursor_edit.size*4)&&!out.failed&&photo_write("app/res/user/custom-cursor.png",out.bytes,out.length);free(out.bytes);
  if(ok){settings->use_custom_cursor=true;settings->custom_cursor_kind=4;settings->custom_cursor_size=cursor_edit.size;settings->custom_cursor_hot_x=(int)roundf(cursor_edit.hot[0]*(cursor_edit.size-1));settings->custom_cursor_hot_y=(int)roundf(cursor_edit.hot[1]*(cursor_edit.size-1));settings->custom_cursor_revision++;save_user_settings(settings);igCloseCurrentPopup();stbi_image_free(cursor_edit.source);cursor_edit.source=NULL;}else cursor_edit.error=true;
 }
 igPopStyleColor(2);igEndDisabled();igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){120,0})){igCloseCurrentPopup();stbi_image_free(cursor_edit.source);cursor_edit.source=NULL;}
 igEndPopup();igPopStyleVar(5);
}
#else
static void cursor_edit_open(user_settings* settings){(void)settings;}
static void cursor_editor_draw_preview(ImDrawList* draw,const user_settings* settings,ImVec2 low,ImVec2 high){(void)draw;(void)settings;(void)low;(void)high;}
static void cursor_editor_popup(tenv* env){(void)env;}
#endif
