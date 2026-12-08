// Desktop panels share the right-hand area. On Android each panel covers Social until closed.
static struct {ImGuiID id;char title[192];int frame;bool closing;unsigned order;} social_panels[32];
static int social_panel_count,social_panel_drawn_frame=-1;static ImGuiID social_panel_active,social_panel_pending,social_panel_drawn_id;
static bool social_panel_reserved;static float social_panel_restore_width;
static unsigned social_panel_order;
static ImGuiID social_panel_front;
static void side_window_note(void);
static float social_panel_tab_height(void){return igGetFrameHeight()+16+igGetStyle()->ScrollbarSize;}
static bool social_panels_overlay(void) {
#ifdef __ANDROID__
 return true;
#else
 return false;
#endif
}

static bool social_overlay_portrait(void) {
 ImVec2 size=igGetMainViewport()->WorkSize;
 return social_panels_overlay()&&size.y>size.x;
}

bool ui_social_mobile_overlay_open(void) {
 return social_panels_overlay() && social_open && (social_panel_active || social_panel_pending);
}

// Narrow desktop windows also put their tabs over Social.
static bool social_panels_stacked(void){ImGuiViewport* v=igGetMainViewport();return social_panels_overlay()||v->WorkSize.x<820||v->WorkSize.x<v->WorkSize.y*.9f;}
static float social_panel_left_max(void){float width=igGetMainViewport()->WorkSize.x-32;if(social_panels_stacked())return width+12;return fmaxf(160,width-fminf(840,fmaxf(250,width*.54f)));}
// An opening action brings an existing hidden tab forward. Toggle closed only
// when its panel is already the selected tab.
static bool social_panel_selected(const char* title){return !social_open||social_panel_active==igImHashStr(title,0,0);}
static void toggle_social_panel(bool* open,const char* title){if(*open&&social_panel_selected(title))*open=false;else raise_window(open);}
static bool social_panels_recent(void){for(int i=0;i<social_panel_count;i++)if(social_panels[i].frame>=igGetFrameCount()-1)return true;return false;}
static bool social_panel_begin(const char* title,bool* open){
 ImGuiWindow* root=social_open?igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")):NULL;
 if(!root)return false;
 if(social_panel_drawn_frame!=igGetFrameCount()){
  social_panel_drawn_id=0;social_panel_drawn_frame=igGetFrameCount();
  if(social_panel_pending){social_panel_active=social_panel_pending;social_panel_pending=0;}
 }
 ImGuiID id=igImHashStr(title,0,0);int slot=-1;
 for(int i=0;i<social_panel_count;i++)if(social_panels[i].id==id){slot=i;break;}
 if(slot<0){for(int i=0;i<social_panel_count;i++)if(social_panels[i].frame<igGetFrameCount()-1){slot=i;break;}}
 if(slot<0&&social_panel_count<32)slot=social_panel_count++;
 bool closing=slot>=0&&social_panels[slot].id==id&&social_panels[slot].closing&&social_panels[slot].frame>=igGetFrameCount()-1;
 if(closing&&open)*open=false;
 bool fresh=slot>=0&&(social_panels[slot].id!=id||social_panels[slot].frame<igGetFrameCount()-1);
 if(slot>=0){social_panels[slot].id=id;social_panels[slot].closing=closing;snprintf(social_panels[slot].title,sizeof(social_panels[slot].title),"%s",title);social_panels[slot].frame=igGetFrameCount();}
 bool raised=false;for(int i=0;i<8;i++)if(raised_windows[i].open==open){raised=raised_windows[i].frame>=igGetFrameCount()-1;raised_windows[i].open=NULL;}
 bool overlay=social_panels_overlay(),portrait=social_overlay_portrait();
 if(overlay&&slot>=0&&(fresh||raised))social_panels[slot].order=++social_panel_order;
 if(!closing&&((!overlay&&!social_panel_active)||fresh||raised)){
  // A later-opened panel waits a frame if another one already drew here.
  if(social_panel_drawn_id&&social_panel_drawn_id!=id)social_panel_pending=id;else social_panel_active=id;
 }
 // A panel opened from a row may need the Social pane narrowed next frame.
 bool selected=!closing&&id==social_panel_active&&(overlay||root->Size.x<=social_panel_left_max()+1);
 ImGuiViewport* vp=igGetMainViewport();
 bool stacked=social_panels_stacked();
 float header=overlay?0:social_panel_tab_height()+4;
 ImVec2 position={stacked?root->Pos.x:root->Pos.x+root->Size.x+12,root->Pos.y+header};
 ImVec2 size={stacked?root->Size.x:fmaxf(80,vp->WorkPos.x+vp->WorkSize.x-10-position.x),
              overlay?root->Size.y:fmaxf(100,fminf(root->Size.y-header,vp->WorkPos.y+vp->WorkSize.y-10-position.y))};
 igSetNextWindowSizeConstraints((ImVec2){1,1},(ImVec2){FLT_MAX,FLT_MAX},NULL,NULL);
 igSetNextWindowPos(selected?position:(ImVec2){-10000,-10000},ImGuiCond_Always,(ImVec2){0,0});
 igSetNextWindowSize(selected?size:(ImVec2){1,1},ImGuiCond_Always);igSetNextWindowCollapsed(!selected,ImGuiCond_Always);
 if(selected&&(raised||(overlay&&social_panel_front!=id)))igSetNextWindowFocus();
 ImGuiWindowFlags flags=ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoCollapse;
 if(!selected)flags|=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoFocusOnAppearing;
 if(selected&&overlay){
  social_panel_front=id;
  flags|=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_MenuBar;
  igSetNextWindowBgAlpha(1);
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding(igGetStyle()->WindowPadding));
  ImVec2 padding=igGetStyle()->FramePadding;
  igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){fmaxf(portrait?18:10,padding.x),fmaxf(portrait?12:7,padding.y)});
 }
 bool visible=igBegin(title,open,flags);
 if(selected&&visible)ui_social_theme_background();
 if(selected&&overlay){
  bool back=false;
  if(visible&&igBeginMenuBar()){
   igSetCursorPosX(fmaxf(8,igGetCursorPosX()));
   if(portrait){
    char label[160];
    snprintf(label,sizeof(label),"\uea38  %s###social_panel_back",LocalizeText("TEXT_BACK_76900F1B"));
    back=igButton(label,(ImVec2){0,0});
   }else back=igButton(LocalizeLabel("TEXT_BACK_76900F1B"),(ImVec2){0,0});
   igSameLine(0,12);
   igTextUnformatted(title,strstr(title,"##"));
   igEndMenuBar();
  }
  igPopStyleVar(2);
  bool escape=igIsKeyPressed_InputFlags(ImGuiKey_Escape,0,0)&&!igGetIO_Nil()->WantTextInput&&
              !igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
  if(open&&(back||escape))*open=false;
 }
 if(selected){social_panel_drawn_id=id;track_social_keyboard_focus();side_window_note();}
 if(open&&!*open&&slot>=0){social_panels[slot].frame=-1000;social_panels[slot].closing=false;if(social_panel_active==id)social_panel_active=0;}
 return selected&&visible&&(!overlay||!open||*open);
}
static void social_panel_tabs(void){
 ImGuiWindow* root=social_open?igFindWindowByName(LocalizeLabel("TEXT_SOCIAL_F1B7505A")):NULL;
 if(social_panels_overlay()){
  int frame=igGetFrameCount(), latest=-1;
  bool active=false;
  if(root&&root->LastFrameActive==frame)for(int i=0;i<social_panel_count;i++){
   if(social_panels[i].frame!=frame||social_panels[i].closing)continue;
   if(social_panels[i].id==social_panel_active)active=true;
   if(latest<0||social_panels[latest].order<social_panels[i].order)latest=i;
  }
  if(!active)social_panel_active=latest<0?0:social_panels[latest].id;
  if(latest<0){social_panel_front=0;social_panel_pending=0;}
  return;
 }
 if(!root||root->LastFrameActive!=igGetFrameCount()||root->Size.x>social_panel_left_max()+1)return;
 bool active=false;int count=0;for(int i=0;i<social_panel_count;i++)if(social_panels[i].frame>=igGetFrameCount()-1){count++;if(social_panels[i].id==social_panel_active)active=true;}
 if(!count)return;if(!active)for(int i=0;i<social_panel_count;i++)if(social_panels[i].frame>=igGetFrameCount()-1){social_panel_active=social_panels[i].id;break;}
 ImGuiViewport* vp=igGetMainViewport();bool stacked=social_panels_stacked();float x=stacked?root->Pos.x:root->Pos.x+root->Size.x+12,width=stacked?root->Size.x:vp->WorkPos.x+vp->WorkSize.x-x-10;
 igSetNextWindowPos((ImVec2){x,root->Pos.y},ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize((ImVec2){width,social_panel_tab_height()},ImGuiCond_Always);igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){8,8}));
 if(igBegin("##social_panel_tabs",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_HorizontalScrollbar)){
  track_social_keyboard_focus();side_window_note();ImVec2 room;igGetContentRegionAvail(&room);float close_size=igGetFrameHeight();
  if(ui_social_begin_child("##open_social_tabs",(ImVec2){fmaxf(1,room.x-close_size-8),0},0,ImGuiWindowFlags_HorizontalScrollbar)){
   bool first=true;for(int i=0;i<social_panel_count;i++){if(social_panels[i].closing||social_panels[i].frame<igGetFrameCount()-1)continue;if(!first)igSameLine(0,8);first=false;igPushID_Int((int)social_panels[i].id);igBeginGroup();
    char label[224];const char* end=strstr(social_panels[i].title,"###");int length=end?(int)(end-social_panels[i].title):(int)strlen(social_panels[i].title);snprintf(label,sizeof(label),"%.*s###social_panel_%u",length,social_panels[i].title,social_panels[i].id);
    bool selected=social_panel_active==social_panels[i].id;ImVec2 text_size;igCalcTextSize(&text_size,label,NULL,true,-1);
    igPushStyleColor_Vec4(ImGuiCol_Button,igGetStyle()->Colors[selected?ImGuiCol_ButtonHovered:ImGuiCol_Button]);
    igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){0,0,0,0});igSetNextItemAllowOverlap();
    bool clicked=igButton(label,(ImVec2){text_size.x+igGetStyle()->FramePadding.x*2+close_size+4,close_size});
    igPopStyleColor(2);ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);
    ImVec2 close_low={high.x-close_size-2,low.y},close_high={high.x-2,high.y};bool over_close=igIsMouseHoveringRect(close_low,close_high,true);
    if(clicked&&!over_close){social_panel_active=social_panels[i].id;social_panel_pending=0;}
    ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+igGetStyle()->FramePadding.x,low.y+(close_size-igGetFontSize())*.5f},igGetColorU32_Col(ImGuiCol_Text,1),social_panels[i].title,end);
    // One visual tab, with an independent close hit area inside its right edge.
    igSetCursorScreenPos(close_low);bool close=igInvisibleButton("X##close_tab",(ImVec2){close_size,close_size},0),hover=igIsItemHovered(0);
    ImVec2 center={(close_low.x+close_high.x)*.5f,(low.y+high.y)*.5f};float radius=close_size*.15f;
    if(hover){ImDrawList_AddCircleFilled(draw,center,close_size*.36f,0x304444ff,20);igSetTooltip("Close tab");}
    ImU32 red=hover?0xff7777ff:0xff5555ff;ImDrawList_AddLine(draw,(ImVec2){center.x-radius,center.y-radius},(ImVec2){center.x+radius,center.y+radius},red,1.7f);ImDrawList_AddLine(draw,(ImVec2){center.x-radius,center.y+radius},(ImVec2){center.x+radius,center.y-radius},red,1.7f);
    if(close){social_panels[i].closing=true;if(social_panel_pending==social_panels[i].id)social_panel_pending=0;}
    igSetCursorScreenPos((ImVec2){low.x,high.y});igDummy((ImVec2){0,0});igEndGroup();igPopID();
   }
  }igEndChild();igSameLine(0,8);igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.25f,.3f,1});
  if(igButton("X##close_all_social_tabs",(ImVec2){close_size,close_size})){for(int i=0;i<social_panel_count;i++)if(social_panels[i].frame>=igGetFrameCount()-1)social_panels[i].closing=true;social_panel_pending=0;}
  if(igIsItemHovered(0))igSetTooltip("Close all child windows");igPopStyleColor(1);
 }igEnd();igPopStyleVar(1);
}
