/*
 * File:   app/src/killcam/saved_library.inc
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - My Clips page, included by killcam.c; lists again when another account signs in
 */
#include "../network/game_servers.h"
// Fullscreen personal library. File mutations are deferred until the card grid is finished.
static int library_tab;
static bool library_trash_requested;
static void library_clear_selection(void){for(int i=0;i<saved_count;i++)saved[i].selected=false;}
static int library_selected(void){int count=0;for(int i=0;i<saved_count;i++)count+=saved[i].selected;return count;}
static void library_select(int index,bool toggle){if(!toggle)library_clear_selection();saved[index].selected=toggle?!saved[index].selected:true;ui_settings_mark_seen("TEXT_CLIP_MULTI_SELECT");}

static char library_search[96];
// My Clips loads its cards a page at a time (user, 2026-11-14): only the first LIBRARY_PAGE are laid out,
// and another page joins when the player scrolls near the end while still on the page. Leaving the page,
// or changing the tab, date or search, starts again at one page.
#define LIBRARY_PAGE 36
static int library_shown=LIBRARY_PAGE;
typedef struct{char name[96];} library_seen_clip;
static library_seen_clip* library_seen;static int library_seen_count,library_seen_capacity;static bool library_seen_loaded;
static void library_remember(const char* name,bool write){
 if(library_seen_count==library_seen_capacity){int cap=library_seen_capacity?library_seen_capacity*2:128;void* next=realloc(library_seen,(size_t)cap*sizeof(*library_seen));if(!next)return;library_seen=next;library_seen_capacity=cap;}
 snprintf(library_seen[library_seen_count++].name,96,"%s",name);if(write){FILE* f=fopen("app/res/user/seen_clips.txt","a");if(f){fprintf(f,"%s\n",name);fclose(f);}}
}
static bool library_clip_new(const char* name){if(!library_seen_loaded){library_seen_loaded=true;FILE* f=fopen("app/res/user/seen_clips.txt","r");char line[128];if(f){while(fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n")]=0;if(line[0])library_remember(line,false);}fclose(f);}}for(int i=0;i<library_seen_count;i++)if(!strcmp(name,library_seen[i].name))return false;return true;}
static bool library_saved_is_new(saved_clip* clip){if(!clip->new_known){clip->is_new=library_clip_new(clip->name);clip->new_known=true;}return clip->is_new;}
static void library_acknowledge_all(void){
 FILE* file=fopen("app/res/user/seen_clips.txt","a");if(!file){ui_social_notify(LocalizeText("TEXT_CLIP_ACK_FAILED"),true);return;}
 if(saved_count)library_clip_new(saved[0].name);int previous_count=library_seen_count;
 for(int i=0;i<saved_count;i++)if(library_clip_new(saved[i].name)){library_remember(saved[i].name,false);fprintf(file,"%s\n",saved[i].name);}
 bool failed=ferror(file)!=0;if(fclose(file))failed=true;
 if(failed){library_seen_count=previous_count;for(int i=0;i<saved_count;i++)saved[i].new_known=false;ui_social_notify(LocalizeText("TEXT_CLIP_ACK_FAILED"),true);return;}
 for(int i=0;i<saved_count;i++){saved[i].is_new=false;saved[i].new_known=true;}ui_settings_mark_seen("TEXT_CLIP_ACK_ALL_NEW");
}
static void library_new_jump(bool down,int count,float target,ImVec2 low,ImVec2 high){
 if(!count)return;char label[96];snprintf(label,sizeof(label),LocalizeText("TEXT_CLIP_NEW_COUNT"),count);ImVec2 text;igCalcTextSize(&text,label,NULL,false,-1);float width=text.x+42;ImVec2 pos={low.x+(high.x-low.x-width-16)*.5f,down?high.y-54:low.y+6};bool jump=false;
 igSetNextWindowPos(pos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width+16,46},ImGuiCond_Always);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){8,8});
 if(igBegin(down?"##clip_new_below":"##clip_new_above",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground)){
  ImVec2 a;igGetCursorScreenPos(&a);jump=igInvisibleButton("##jump",(ImVec2){width,30},0);bool hover=igIsItemHovered(0);ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,a,(ImVec2){a.x+width,a.y+30},hover?0xff5252ee:0xff3535cc,15,0);float x=a.x+16,y=a.y+15;ImDrawList_AddTriangleFilled(draw,(ImVec2){x-5,y+(down?-3:3)},(ImVec2){x+5,y+(down?-3:3)},(ImVec2){x,y+(down?4:-4)},0xffffffff);ImDrawList_AddText_Vec2(draw,(ImVec2){a.x+29,a.y+6},0xffffffff,label,NULL);if(hover)igSetMouseCursor(ImGuiMouseCursor_Hand);
 }igEnd();igPopStyleVar(1);if(jump)igSetScrollY_Float(fmaxf(0,target-(high.y-low.y)*.35f));
}
static void library_date_picker(void){
 static int year,month;char label[96];snprintf(label,sizeof(label),"\ue953  %s##clip_date",LocalizeText("TEXT_CLIP_LIBRARY_ALL_DATES"));if(open_day)snprintf(label,sizeof(label),"\ue953  %04d-%02d-%02d##clip_date",open_day/10000,open_day/100%100,open_day%100);
 if(igButton(label,(ImVec2){230,0})){int day=open_day?open_day:saved_count?saved[0].day:20260101;year=day/10000;month=day/100%100;igOpenPopup_Str("##clip_date_picker",0);}
 igSetNextWindowSize((ImVec2){330,0},ImGuiCond_Always);if(!igBeginPopup("##clip_date_picker",0))return;
 if(igButton(LocalizeLabel("TEXT_CLIP_LIBRARY_ALL_DATES"),(ImVec2){-1,0})){open_day=0;igCloseCurrentPopup();}
 if(igArrowButton("##month_prev",ImGuiDir_Left)){if(--month==0){month=12;year--;}}igSameLine(0,10);igSetNextItemWidth(100);igInputInt("##clip_year",&year,0,0,0);if(year<1970)year=1970;if(year>9999)year=9999;igSameLine(0,10);igText("%02d",month);igSameLine(0,10);if(igArrowButton("##month_next",ImGuiDir_Right)){if(++month==13){month=1;year++;}}
 struct tm first={.tm_year=year-1900,.tm_mon=month-1,.tm_mday=1};
#ifdef _WIN32
 time_t stamp=_mkgmtime(&first);
#else
 time_t stamp=timegm(&first);
#endif
 struct tm* utc=gmtime(&stamp);int lead=utc?(utc->tm_wday+6)%7:0;int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};int month_days=lengths[month-1]+(month==2&&year%4==0&&(year%100!=0||year%400==0));
 igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){0,igGetStyle()->FramePadding.y});
 if(igBeginTable("##clip_calendar",7,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){const char* names[]={"Mo","Tu","We","Th","Fr","Sa","Su"};for(int i=0;i<7;i++){igTableNextColumn();igTextDisabled("%s",names[i]);}for(int cell=0;cell<lead+month_days;cell++){igTableNextColumn();if(cell<lead)continue;int d=cell-lead+1,date=year*10000+month*100+d;bool exists=false;for(int i=0;i<day_count;i++)if(days[i].day==date)exists=true;char text[16];snprintf(text,sizeof(text),"%d",d);igBeginDisabled(!exists);if(igButton(text,(ImVec2){-1,0})){open_day=date;igCloseCurrentPopup();}igEndDisabled();}igEndTable();}igPopStyleVar(1);
 igEndPopup();
}
static bool library_match(const char* text){
 if(!library_search[0])return true;
 for(const char* p=text;*p;p++){const char* a=p;const char* b=library_search;while(*a&&*b&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}if(!*b)return true;}return false;
}
static void library_title(const saved_clip* clip,char* title,size_t size){
 int score;if(sscanf(clip->name,"kill-%*8d-%*6d-score%d",&score)==1)snprintf(title,size,LocalizeText("TEXT_KILLCAM_SAVED_LINE"),score);
 else if(!strncmp(clip->name,"clip-",5))snprintf(title,size,"%s",LocalizeText("TEXT_KILLCAM_MANUAL_LINE"));
 else if(!strncmp(clip->name,"recording-",10))snprintf(title,size,"%s",LocalizeText("TEXT_RECORDING_LINE"));
 else {snprintf(title,size,"%s",clip->name);char* dot=strrchr(title,'.');if(dot&&!strcmp(dot,".avi"))*dot=0;}
}
static bool library_tab_button(const char* label,int tab){
 bool active=library_tab==tab;if(active){igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.18f,.42f,.66f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.24f,.52f,.78f,1});}
 bool fresh=tab==4&&!ui_settings_seen("TEXT_CLIP_BATTLEDOME_TAB");ImVec2 label_size;igCalcTextSize(&label_size,label,NULL,false,-1);if(fresh)igPushStyleVar_Vec2(ImGuiStyleVar_ButtonTextAlign,(ImVec2){0,.5f});bool clicked=igButton(label,(ImVec2){fresh?label_size.x+igGetStyle()->FramePadding.x*2+50:0,0});if(fresh)igPopStyleVar(1);if(active)igPopStyleColor(2);if(clicked){library_tab=tab;library_search[0]=0;}return clicked;
}
static void draw_library_cards(const int* list,int count){
 // A clip to flash (just saved or watched) must be among the cards laid out.
 if(flash_name[0]&&(flash_pending||igGetTime()-flash_from<FLASH_SECONDS))for(int k=library_shown;k<count;k++)if(!strcmp(saved[list[k]].name,flash_name)){library_shown=k+LIBRARY_PAGE;break;}
 const int total=count;if(count>library_shown)count=library_shown;
 static char (*deleting_names)[96];static int deleting_count;int remove_index=-1;bool loaded=false,delete_requested=library_trash_requested;library_trash_requested=false;
 static bool drag_armed,dragging,drag_add;static ImVec2 drag_anchor;bool over_any_card=false;
 if(ui_social_begin_child("##local_clip_cards",(ImVec2){0,0},0,0)){
  int new_above=0,new_below=0;float above_y=0,below_y=0;ImVec2 view_low,view_size;igGetWindowPos(&view_low);igGetWindowSize(&view_size);ImVec2 view_high={view_low.x+view_size.x,view_low.y+view_size.y};
  ImVec2 room,start;igGetContentRegionAvail(&room);igGetCursorScreenPos(&start);float gap=12;
  int columns=(int)fmaxf(1,floorf((room.x+gap)/(230+gap)));float width=fmaxf(1,(room.x-gap*(columns-1))/columns);
  float picture=width*9/16,line=igGetTextLineHeight(),height=picture+line*3+18;
  ImGuiIO* io=igGetIO_Nil();ImVec2 mouse=io->MousePos;float scroll=igGetScrollY();
 if(drag_armed&&igIsMouseDragging(ImGuiMouseButton_Left,4))dragging=true;
 ImVec2 box_a={fminf(drag_anchor.x,mouse.x),fminf(drag_anchor.y-scroll,mouse.y)},box_b={fmaxf(drag_anchor.x,mouse.x),fmaxf(drag_anchor.y-scroll,mouse.y)};
 float cursor_y=start.y;int column=0,last_day=-1;
  for(int k=0;k<count;k++){
   int i=list[k];saved_clip* clip=&saved[i];if(clip->day!=last_day){if(column){cursor_y+=height+gap;column=0;}igSetCursorScreenPos((ImVec2){start.x,cursor_y});char date[40];snprintf(date,sizeof(date),"%04d-%02d-%02d",clip->day/10000,clip->day/100%100,clip->day%100);igSeparatorText(date);cursor_y+=igGetFrameHeightWithSpacing()+8;last_day=clip->day;}
   ImVec2 at={start.x+column*(width+gap),cursor_y};if(++column==columns){column=0;cursor_y+=height+gap;}
   ImVec2 card_end={at.x+width,at.y+height};
   if(library_saved_is_new(clip)){float target=scroll+at.y-view_low.y;if(card_end.y<view_low.y){new_above++;above_y=target;}else if(at.y>view_high.y){if(!new_below)below_y=target;new_below++;}}

 bool hit_box=at.x<box_b.x&&card_end.x>box_a.x&&at.y<box_b.y&&card_end.y>box_a.y;
 if(dragging)clip->selected=(drag_add&&clip->drag_selected)||hit_box;
 if(igIsMouseHoveringRect(at,card_end,true))over_any_card=true;
 igSetCursorScreenPos(at);igPushID_Str(clip->name);
   if(!igIsRectVisible_Vec2(at,(ImVec2){at.x+width,at.y+height})){igDummy((ImVec2){width,height});igPopID();continue;}
   char path[300],title[128];snprintf(path,sizeof(path),CLIP_FOLDER "/%s",clip->name);library_title(clip,title,sizeof(title));
   bool favorite=favorite_index(clip->name)>=0,watched=!strcmp(clip->name,last_watched());
   float side=igGetFrameHeight();ImVec2 menu={at.x+width-side-7,at.y+7},mouse=igGetIO_Nil()->MousePos;
   bool over_menu=mouse.x>=menu.x&&mouse.x<=menu.x+side&&mouse.y>=menu.y&&mouse.y<=menu.y+side;
   ImVec2 star={at.x+7,at.y+7};bool over_star=mouse.x>=star.x&&mouse.x<=star.x+side&&mouse.y>=star.y&&mouse.y<=star.y+side;
   bool card_hover=igIsMouseHoveringRect(at,(ImVec2){at.x+width,at.y+height},true)&&igIsWindowHovered(ImGuiHoveredFlags_ChildWindows|ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
   bool clicked=false,hovered=card_hover;
   if(over_menu||over_star)igDummy((ImVec2){width,height});
   else{clicked=igInvisibleButton("##clip_card",(ImVec2){width,height},0);hovered=igIsItemHovered(0);}
   ImDrawList* draw=igGetWindowDrawList();ImU32 border=clip->selected?0xffffa040:watched?0xffdf9c52:hovered?0xffffb060:0x40ffffff;
   if(flash_name[0]&&!strcmp(flash_name,clip->name)&&igGetTime()-flash_from<FLASH_SECONDS)border=0xff70df80;
   ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+width,at.y+height},watched?0xff382c21:hovered?0xff3a2e24:0xff2b221b,8,0);
   if(!clip->thumb_tried&&!loaded){load_saved_thumb(clip);loaded=true;}
   ImVec2 thumb={at.x+1,at.y+1};if(!clip->thumb||!picture_atlas_draw_cached(draw,clip->thumb,SAVED_THUMB_W,SAVED_THUMB_H,thumb,(ImVec2){at.x+width-1,at.y+picture},6,&clip->thumb_hash))ImDrawList_AddRectFilled(draw,thumb,(ImVec2){at.x+width-1,at.y+picture},0xff202020,6,0);
   if(clip->seconds>0){char duration[32];snprintf(duration,sizeof(duration),"%d:%02d",(int)clip->seconds/60,(int)clip->seconds%60);ImVec2 ds;igCalcTextSize(&ds,duration,NULL,false,-1);ImVec2 dp={at.x+width-ds.x-12,at.y+picture-ds.y-9};ImDrawList_AddRectFilled(draw,(ImVec2){dp.x-4,dp.y-2},(ImVec2){dp.x+ds.x+4,dp.y+ds.y+2},0xcc000000,4,0);ImDrawList_AddText_Vec2(draw,dp,0xffffffff,duration,NULL);}
#ifdef __ANDROID__
   draw_play_mark(draw,thumb,width-2,picture-1);
#else
   if(hovered&&!over_menu&&!over_star&&!dragging){draw_play_mark(draw,thumb,width-2,picture-1);if(!igIsPopupOpen_Str("##clip_actions",0))ui_clip_preview_hover(path,NULL);}
#endif
   if(clip->selected)ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+width,at.y+height},0x40ffaa66,8,0);
 ImDrawList_AddRect(draw,at,(ImVec2){at.x+width,at.y+height},border,8,0,clip->selected?2:watched?2:1);
   ImVec2 text={at.x+10,at.y+picture+7};ImDrawList_PushClipRect(draw,text,(ImVec2){at.x+width-8,at.y+height},true);
   ImDrawList_AddText_Vec2(draw,text,0xffffffff,title,NULL);char details[128];
   snprintf(details,sizeof(details),"%04d-%02d-%02d  ·  %02d:%02d:%02d",clip->day/10000,clip->day/100%100,clip->day%100,(int)(clip->stamp/10000%100),(int)(clip->stamp/100%100),(int)(clip->stamp%100));
   ImDrawList_AddText_Vec2(draw,(ImVec2){text.x,text.y+line+3},0xffb0a89c,details,NULL);
   clip_upload_status upload;clip_upload_get_for(path,&upload);const char* key=clip_upload_key(path);
   const char* status=watched?LocalizeText("TEXT_CLIP_JUST_WATCHED"):favorite?LocalizeText("TEXT_CLIP_FAVORITES"):key[0]?LocalizeText("TEXT_CLIP_LIBRARY_UPLOADED"):LocalizeText("TEXT_CLIP_LIBRARY_LOCAL");
   if(!strcmp(upload.clip,path)&&(upload.stage==CLIP_UPLOAD_QUEUED||upload.stage==CLIP_UPLOAD_ENCODING||upload.stage==CLIP_UPLOAD_SENDING)){snprintf(details,sizeof(details),LocalizeText(upload.stage==CLIP_UPLOAD_QUEUED?"TEXT_UPLOAD_QUEUE_POSITION":upload.stage==CLIP_UPLOAD_ENCODING?"TEXT_CLIP_UPLOADING":"TEXT_CLIP_SENDING"),upload.stage==CLIP_UPLOAD_QUEUED?upload.position:(int)(upload.progress*100));status=details;}
   ImVec2 status_size;igCalcTextSize(&status_size,status,NULL,false,-1);
   ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+fmaxf(10,(width-status_size.x)*.5f),text.y+line*2+6},watched?0xffffc080:favorite?0xff40d0ff:0xffb0a89c,status,NULL);ImDrawList_PopClipRect(draw);
   if(library_saved_is_new(clip)){const char* badge=LocalizeText("TEXT_NEW_BADGE");ImVec2 badge_size;igCalcTextSize(&badge_size,badge,NULL,false,-1);ImVec2 np={at.x+10+(card_hover?side+7:0),at.y+9};ImDrawList_AddRectFilled(draw,np,(ImVec2){np.x+badge_size.x+16,np.y+badge_size.y+4},0xff4747db,8,0);ImDrawList_AddText_Vec2(draw,(ImVec2){np.x+8,np.y+2},0xffffffff,badge,NULL);}
   // Keep both IDs submitted while pressed and while their popup owns hover.
   // Otherwise a held click removes its own button before mouse release.
   igSetCursorScreenPos(star);
   if(igInvisibleButton("##quick_favorite",(ImVec2){side,side},0)){set_favorite(clip->name,!favorite);favorite=!favorite;}
   if(card_hover){ImVec2 glyph;igCalcTextSize(&glyph,ICON_STAR,NULL,false,-1);ImDrawList_AddText_Vec2(draw,(ImVec2){star.x+(side-glyph.x)*.5f,star.y+(side-glyph.y)*.5f},favorite?0xff40d0ff:0xffffffff,ICON_STAR,NULL);}
   igSetCursorScreenPos(menu);
   if(igInvisibleButton("##clip_menu",(ImVec2){side,side},0)||(card_hover&&igIsMouseClicked_Bool(ImGuiMouseButton_Right,false))){if(!clip->selected)library_select(i,false);igOpenPopup_Str("##clip_actions",0);}
   if(card_hover){for(int dot=-1;dot<=1;dot++)ImDrawList_AddCircleFilled(draw,(ImVec2){menu.x+side*.5f,menu.y+side*.5f+dot*5},1.6f,0xffffffff,12);}
   bool ask_rename=false;
   if(igBeginPopup("##clip_actions",0)){
    if(igSelectable_Bool(key[0]?ICON_CLOUD "  View upload":ICON_UPLOAD "  Upload",false,0,(ImVec2){180,0})){if(key[0])ui_clip_open(key);else{int score=0;sscanf(clip->name,"kill-%*8d-%*6d-score%d",&score);open_upload(path,title,score);}}
    if(igSelectable_Bool(ICON_FOLDER "  Show in Explorer",false,0,(ImVec2){180,0}))show_in_explorer(clip);
    if(igSelectable_Bool(favorite?ICON_STAR "  Remove favorite":ICON_STAR "  Favorite",false,0,(ImVec2){180,0}))set_favorite(clip->name,!favorite);
    igSeparator();if(igSelectable_Bool("\ue905  Rename",false,0,(ImVec2){180,0}))ask_rename=true;
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.45f,1});if(igSelectable_Bool(ICON_TRASH "  Delete",false,0,(ImVec2){180,0}))remove_index=i;igPopStyleColor(1);
    igEndPopup();
   }
   // Keep renaming accessible without putting editing controls over the thumbnail.
   static char rename_text[80];if(ask_rename)igOpenPopup_Str("##rename_clip",0);if(igBeginPopup("##rename_clip",0)){if(igIsWindowAppearing())snprintf(rename_text,sizeof(rename_text),"%s",title);igSetNextItemWidth(300);bool apply=igInputText("##title",rename_text,sizeof(rename_text),ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);if(igButton(LocalizeLabel("TEXT_CLIP_LIBRARY_SAVE"),(ImVec2){0,0})||apply){if(rename_saved(clip,rename_text)){rename_pending=true;igCloseCurrentPopup();}else ui_social_notify(LocalizeText("TEXT_KILLCAM_RENAME_FAILED"),true);}igSameLine(0,12);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))igCloseCurrentPopup();igEndPopup();}
   if(clicked&&!over_menu&&!over_star&&!dragging){
    if(io->KeyCtrl)library_select(i,true);
    else{library_clear_selection();if(library_saved_is_new(clip)){library_remember(clip->name,true);clip->is_new=false;}play_clip(path,clip->name,PLAYER_OF_SAVED);}
   }
   if(flash_name[0]&&!strcmp(flash_name,clip->name)&&igGetTime()-flash_from<.1)igSetScrollHereY(.5f);
   igPopID();
  }
  if(igIsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)&&!over_any_card&&!igIsPopupOpen_Str("",ImGuiPopupFlags_AnyPopupId)&&!igIsAnyItemActive()&&igIsMouseClicked_Bool(ImGuiMouseButton_Left,false)){drag_armed=true;dragging=false;drag_add=io->KeyCtrl;drag_anchor=(ImVec2){mouse.x,mouse.y+scroll};for(int i=0;i<saved_count;i++)saved[i].drag_selected=saved[i].selected;if(!drag_add)library_clear_selection();}
 if(dragging){ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,box_a,box_b,0x40ffaa66,0,0);ImDrawList_AddRect(draw,box_a,box_b,0xffe0a050,0,0,1);ui_settings_mark_seen("TEXT_CLIP_MULTI_SELECT");ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);if(mouse.y>pos.y+size.y-24)igSetScrollY_Float(scroll+12);else if(mouse.y<pos.y+24)igSetScrollY_Float(fmaxf(0,scroll-12));}
 if(!igIsMouseDown_Nil(ImGuiMouseButton_Left)){drag_armed=dragging=false;}
  igSetCursorScreenPos((ImVec2){start.x,cursor_y+(column?height+gap:0)});igDummy((ImVec2){0,0});
  // New clips not laid out yet count as below; jumping there scrolls to the end, which loads the next page.
  for(int k=count;k<total;k++)if(library_saved_is_new(&saved[list[k]])){if(!new_below)below_y=igGetScrollMaxY()+view_size.y;new_below++;}
  if(count<total){
   igSpacing();igTextDisabled("%d / %d",count,total);
   // Near the end of what is laid out: the next page, one per frame at most.
   if(igGetScrollY()>=igGetScrollMaxY()-height*1.5f)library_shown+=LIBRARY_PAGE;
  }
  library_new_jump(false,new_above,above_y,view_low,view_high);library_new_jump(true,new_below,below_y,view_low,view_high);
  if(!count)igTextDisabled("%s",LocalizeText("TEXT_CLIP_LIBRARY_EMPTY"));
 }igEndChild();
 draw_upload_dialog();
 if(remove_index>=0){if(!saved[remove_index].selected)library_select(remove_index,false);delete_requested=true;}
 if(delete_requested){free(deleting_names);deleting_names=NULL;deleting_count=library_selected();if(deleting_count){deleting_names=calloc((size_t)deleting_count,sizeof(*deleting_names));if(deleting_names){int n=0;for(int i=0;i<saved_count;i++)if(saved[i].selected)snprintf(deleting_names[n++],96,"%s",saved[i].name);}else{deleting_count=0;delete_requested=false;}}else delete_requested=false;}
 char confirm[256];snprintf(confirm,sizeof(confirm),LocalizeText("TEXT_CLIP_DELETE_SELECTED_CONFIRM"),deleting_count);
 if(ui_clip_delete_confirm_required("###saved_clip_batch_delete",delete_requested,confirm)){for(int k=0;k<deleting_count;k++)for(int i=0;i<saved_count;i++)if(!strcmp(saved[i].name,deleting_names[k])){remove_saved(i,1);break;}free(deleting_names);deleting_names=NULL;deleting_count=0;build_days();}
 if(rename_pending){rename_pending=false;scan_saved();}
}
static void draw_saved(tenv* env){
 user_settings* usrs=&env->usr->usrs;
 if(!saved_open){clip_player_music_library_stop();library_shown=LIBRARY_PAGE;return;}
 // Another account signed in since the list was made: its own clips only.
 if(listed_owner!=(long long)ui_social_session_id()){scan_saved();open_day=0;library_search[0]=0;}
 // The clips' contexts arrive a few a frame, faster on the BattleDome tab which filters by them.
 library_read_contexts(library_tab==4?24:6);
 const game_servers* catalog=game_servers_want(env);static double classified_catalog=-1;
 if(catalog&&catalog->answered&&!catalog->refreshing&&!catalog->failed&&catalog->asked_at!=classified_catalog){classified_catalog=catalog->asked_at;for(int i=0;i<saved_count;i++)if(saved[i].server[0]){const game_server_place* place=game_servers_find(saved[i].server);saved[i].battledome|=place&&place->battledome;}}

 if(clip_player_take_saved()){scan_saved();const char* target=clip_player_saved_target();snprintf(flash_name,sizeof(flash_name),"%s",!strncmp(target,CLIP_FOLDER "/",sizeof(CLIP_FOLDER))?target+sizeof(CLIP_FOLDER):target);flash_pending=true;library_tab=0;open_day=0;library_search[0]=0;}
 if(flash_pending&&!clip_player_is_open()){flash_pending=false;flash_from=igGetTime();}
 ImGuiStyle theme_style=ui_social_theme_begin();
 ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos(viewport->WorkPos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(viewport->WorkSize,ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){14,10}));
 if(igBegin("###my_clip_library",NULL,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings)){
  ui_social_theme_background();
  char back[100];snprintf(back,sizeof(back),"\uea38  %s##library_back",LocalizeText("TEXT_BACK_76900F1B"));if(igButton(back,(ImVec2){100,0}))saved_open=false;
  igSameLine(0,14);igAlignTextToFramePadding();igTextUnformatted(LocalizeText("TEXT_KILLCAM_MY_CLIPS"),NULL);
  ImVec2 room;igGetContentRegionAvail(&room);igSameLine(0,14);igSetCursorPosX(igGetWindowWidth()-igGetStyle()->WindowPadding.x-igGetFrameHeight());if(ui_social_icon_button("##library_settings",0xe994,(ImVec2){igGetFrameHeight(),igGetFrameHeight()}))settings_open=settings_focus=true;
  igSeparator();igSpacing();
  ImFont* bold=env->usr->imgui_data.regular_font_bold[usrs->ui_font_size];if(bold)igPushFont(bold,bold->LegacySize*1.3f);
  ImVec2 size;igCalcTextSize(&size,LocalizeText("TEXT_KILLCAM_MY_CLIPS"),NULL,false,-1);igSetCursorPosX(fmaxf(14,(igGetWindowWidth()-size.x)*.5f));igTextColored((ImVec4){1,.7f,.45f,1},"%s",LocalizeText("TEXT_KILLCAM_MY_CLIPS"));if(bold)igPopFont();
  const char* labels[]={LocalizeText("TEXT_CLIP_LIBRARY_LOCAL_TAB"),LocalizeText("TEXT_CLIP_LIBRARY_UPLOADS_TAB"),LocalizeText("TEXT_CLIP_FAVORITES"),LocalizeText("TEXT_CLIP_LIBRARY_MUSIC_TAB"),LocalizeText("TEXT_CLIP_BATTLEDOME_TAB")};
  const int tab_order[]={0,4,1,2,3};float total=igGetStyle()->ItemSpacing.x*4;for(int i=0;i<5;i++){igCalcTextSize(&size,labels[i],NULL,false,-1);total+=size.x+igGetStyle()->FramePadding.x*2+(i==4&&!ui_settings_seen("TEXT_CLIP_BATTLEDOME_TAB")?50:0);}
  igSetCursorPosX(fmaxf(14,(igGetWindowWidth()-total)*.5f));for(int n=0;n<5;n++){int i=tab_order[n];igCalcTextSize(&size,labels[i],NULL,false,-1);float needed=size.x+igGetStyle()->FramePadding.x*2+(i==4&&!ui_settings_seen("TEXT_CLIP_BATTLEDOME_TAB")?50:0);if(n){ImVec2 end,window;igGetItemRectMax(&end);igGetWindowPos(&window);if(end.x+igGetStyle()->ItemSpacing.x+needed+14<window.x+igGetWindowWidth())igSameLine(0,-1);}library_tab_button(labels[i],i);
   if(i==4&&!ui_settings_seen("TEXT_CLIP_BATTLEDOME_TAB")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-44,lo.y+3,24,"TEXT_CLIP_BATTLEDOME_TAB");}}
  if(library_tab==4)ui_settings_mark_seen("TEXT_CLIP_BATTLEDOME_TAB");

  igSpacing();
  float footer=igGetFrameHeightWithSpacing()+10;
  if(ui_social_begin_child("##clip_library_body",(ImVec2){0,-footer},0,0)){
   if(library_tab==1){clip_player_music_library_stop();ui_clip_my_uploads(env);}
   else if(library_tab==3)clip_player_music_library();
   else{
    clip_player_music_library_stop();ImVec2 controls_room;igGetContentRegionAvail(&controls_room);float search_width=fminf(320,fmaxf(80,controls_room.x));igSetNextItemWidth(search_width);igInputTextWithHint("##local_search",LocalizeText("TEXT_CLIP_SEARCH_HINT"),library_search,sizeof(library_search),0,NULL,NULL);
    if(controls_room.x>=search_width+230+igGetFrameHeight()+36)igSameLine(0,12);igSetNextItemWidth(230);
    library_date_picker();
    igSameLine(0,12);if(igButton("\ue984##library_refresh",(ImVec2){0,0}))scan_saved();igSpacing();
    {static int last_tab=-1,last_day=-1;static char last_search[96];if(last_tab!=library_tab||last_day!=open_day||strcmp(last_search,library_search)){last_tab=library_tab;last_day=open_day;snprintf(last_search,sizeof(last_search),"%s",library_search);library_shown=LIBRARY_PAGE;}}
    int* list=saved_count?malloc((size_t)saved_count*sizeof(int)):NULL,count=0;
    for(int i=0;i<saved_count;i++)saved[i].library_visible=false;
    for(int i=0;list&&i<saved_count;i++){char title[128];library_title(&saved[i],title,sizeof(title));if((!open_day||saved[i].day==open_day)&&(library_tab!=2||favorite_index(saved[i].name)>=0)&&(library_tab!=4||saved[i].battledome)&&(library_match(title)||library_match(saved[i].name))){list[count++]=i;saved[i].library_visible=true;}}
    uint64_t bytes=0,selected_bytes=0;int selected=0;for(int i=0;i<saved_count;i++){if(!saved[i].library_visible)saved[i].selected=false;if(saved[i].selected){selected++;selected_bytes+=saved[i].bytes;}}for(int k=0;k<count;k++)bytes+=saved[list[k]].bytes;
 char summary[160];if(selected)snprintf(summary,sizeof(summary),LocalizeText("TEXT_CLIP_SELECTED_COUNT"),selected,(double)selected_bytes/1000000000.0);else snprintf(summary,sizeof(summary),"%d %s (%.2f GB)",count,LocalizeText("TEXT_CLIP_LIBRARY_CLIPS"),(double)bytes/1000000000.0);
 ImVec2 summary_row;igGetCursorScreenPos(&summary_row);ImVec2 summary_size,summary_room;igCalcTextSize(&summary_size,summary,NULL,false,-1);igGetContentRegionAvail(&summary_room);float trash_side=igGetFrameHeight();igPushTextWrapPos(0);igTextDisabled("%s",summary);igPopTextWrapPos();if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLIP_SELECTION_HINT"));if(summary_room.x>=summary_size.x+12+trash_side)igSameLine(0,12);igBeginDisabled(selected==0);if(ui_social_icon_button("##delete_selected_clips",0xe9ac,(ImVec2){trash_side,trash_side}))library_trash_requested=true;igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",LocalizeText("TEXT_CLIP_DELETE_SELECTED"));
 if(!ui_settings_seen("TEXT_CLIP_MULTI_SELECT")){igSameLine(0,8);ImVec2 at;igGetCursorScreenPos(&at);float w=ui_settings_new_bubble_for(at.x,at.y,trash_side,"TEXT_CLIP_MULTI_SELECT");igDummy((ImVec2){w,trash_side});}
 bool any_new=false;for(int i=0;i<saved_count;i++)if(library_saved_is_new(&saved[i])){any_new=true;break;}
 if(any_new){
   float side=igGetFrameHeight();igSameLine(0,0);igSetCursorScreenPos((ImVec2){summary_row.x+summary_room.x-side,summary_row.y});
   ImVec2 at;igGetCursorScreenPos(&at);bool clicked=igInvisibleButton("##acknowledge_new_clips",(ImVec2){side,side},0);
   ImDrawList* draw=igGetWindowDrawList();ImU32 ink=igGetColorU32_Col(ImGuiCol_Text,igIsItemHovered(0)?1:.7f);
   if(igIsItemHovered(0)){ImDrawList_AddCircle(draw,(ImVec2){at.x+side*.5f,at.y+side*.5f},side*.46f,ink,24,1);igSetTooltip("%s",LocalizeText("TEXT_CLIP_ACK_ALL_NEW"));}
   ImDrawList_AddLine(draw,(ImVec2){at.x+side*.25f,at.y+side*.5f},(ImVec2){at.x+side*.43f,at.y+side*.68f},ink,2);
   ImDrawList_AddLine(draw,(ImVec2){at.x+side*.43f,at.y+side*.68f},(ImVec2){at.x+side*.76f,at.y+side*.31f},ink,2);
   if(clicked)library_acknowledge_all();
 }

 draw_library_cards(list,count);free(list);
   }
  }igEndChild();
  folder_button();igSameLine(0,12);igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.55f,.22f,.12f,1});char repository_label[128];snprintf(repository_label,sizeof(repository_label),"\ue9a9  %s##library_repo",LocalizeText("TEXT_CLIP_REPOSITORY"));if(igButton(repository_label,(ImVec2){0,0}))ui_clip_repository_open();igPopStyleColor(1);
  igSameLine(0,12);watermark_notice();clip_player_window(PLAYER_OF_SAVED);
 }igEnd();igPopStyleVar(1);
 if(!saved_open)clip_player_music_library_stop();
 ui_social_theme_end(theme_style);
}

