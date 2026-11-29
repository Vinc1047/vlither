#ifndef UI_POPUP_UTILS_H
#define UI_POPUP_UTILS_H
static inline bool ui_mouse_in_window_or_resize_border(void) {
  ImVec2 pos,size;igGetWindowPos(&pos);igGetWindowSize(&size);
  // ImGui's resize hitboxes extend beyond the visual window boundary.
  const float border=10;
  return igIsMouseHoveringRect((ImVec2){pos.x-border,pos.y-border},
    (ImVec2){pos.x+size.x+border,pos.y+size.y+border},false);
}
// Call inside a modal. The focused-window check leaves a parent open while a
// nested confirmation is active; an outside click cancels, never confirms.
static inline bool ui_dismiss_popup_outside(void) {
  if(igIsWindowAppearing() || !igIsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows|ImGuiFocusedFlags_NoPopupHierarchy) ||
     !igIsMouseClicked_Bool(ImGuiMouseButton_Left,false))return false;
  if(ui_mouse_in_window_or_resize_border())return false;
  igCloseCurrentPopup();return true;
}
// The shared look of the small popups that ask to confirm something, give a short notice or take one line of
// text: room at the edges and between rows, rounded corners, the text centred, and the buttons in a centred
// row with the one that acts in green or red. Begin and end as igBeginPopupModal and igEndPopup.
static inline bool ui_glow_popup_begin(const char* label,ImGuiWindowFlags flags) {
  igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){22,18});igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,8);igPushStyleVar_Float(ImGuiStyleVar_PopupRounding,8);
  bool open=igBeginPopupModal(label,NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings|flags);
  igPopStyleVar(3);
  if(open){igPushStyleVar_Vec2(ImGuiStyleVar_ItemSpacing,(ImVec2){10,10});igDummy((ImVec2){320,0});}
  return open;
}
static inline void ui_glow_popup_end(void){igPopStyleVar(1);igEndPopup();}
// A line of text in the middle of the popup, wrapped when it is long.
static inline void ui_glow_popup_text(const char* text,ImVec4 color) {
  ImVec2 room,size;igGetContentRegionAvail(&room);float wrap=room.x>380?room.x:380;igCalcTextSize(&size,text,NULL,false,wrap);
  if(room.x>size.x)igSetCursorPosX(igGetCursorPosX()+(room.x-size.x)*.5f);
  igPushStyleColor_Vec4(ImGuiCol_Text,color);igPushTextWrapPos(igGetCursorPosX()+size.x+1);igTextUnformatted(text,NULL);igPopTextWrapPos();igPopStyleColor(1);
}
// The closing row: the button that acts (tone 0 plain, 1 green, 2 red; greyed out unless enabled) and, when
// cancel is given, the one that backs out. Each as its text and its label (the text with an id).
// Returns 1 when the first was pressed, 2 for the second.
static inline int ui_glow_popup_buttons(const char* act_text,const char* act_label,int tone,bool enabled,const char* cancel_text,const char* cancel_label) {
  ImGuiStyle* style=igGetStyle();ImVec2 room,size;int pressed=0;igGetContentRegionAvail(&room);
  igCalcTextSize(&size,act_text,NULL,false,-1);float act_width=size.x+style->FramePadding.x*2+16,cancel_width=0;if(act_width<110)act_width=110;
  if(cancel_text){igCalcTextSize(&size,cancel_text,NULL,false,-1);cancel_width=size.x+style->FramePadding.x*2+16;if(cancel_width<110)cancel_width=110;}
  float total=act_width+(cancel_text?style->ItemSpacing.x+cancel_width:0);
  igDummy((ImVec2){0,2});if(room.x>total)igSetCursorPosX(igGetCursorPosX()+(room.x-total)*.5f);
  static const ImVec4 tones[3][3]={{{0,0,0,0},{0,0,0,0},{0,0,0,0}},{{.4f,1,.5f,1},{.08f,.28f,.12f,1},{.12f,.48f,.2f,1}},{{1,.4f,.4f,1},{.32f,.08f,.08f,1},{.55f,.15f,.15f,1}}};
  if(tone){igPushStyleColor_Vec4(ImGuiCol_Text,tones[tone][0]);igPushStyleColor_Vec4(ImGuiCol_Button,tones[tone][1]);igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,tones[tone][2]);}
  igBeginDisabled(!enabled);if(igButton(act_label,(ImVec2){act_width,0}))pressed=1;igEndDisabled();
  if(tone)igPopStyleColor(3);
  if(cancel_text){igSameLine(0,-1);if(igButton(cancel_label,(ImVec2){cancel_width,0}))pressed=2;}
  return pressed;
}
// A key as the text and label pair the buttons take.
#define GLOW_KEY(key) LocalizeText(key),LocalizeLabel(key)
#endif
