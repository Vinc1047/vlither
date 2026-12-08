
static bool hotkey_board_embedded;
static tenv* hotkey_input_env;
static const char* hotkey_action_name(const user_settings* s,const hotkey* hk){
 const char* game[]={"TEXT_ACTION_BOOST","TEXT_ACTION_BOOST_KEY","TEXT_ACTION_BOOST_ALT","TEXT_ACTION_ZOOM_IN","TEXT_ACTION_ZOOM_IN_KEY","TEXT_ACTION_ZOOM_OUT","TEXT_ACTION_ZOOM_OUT_KEY"};
 for(int i=0;i<GAME_ACTION_COUNT;i++)if(hk==s->game_actions+i)return LocalizeText(game[i]);
 for(int i=0;i<NUM_HOTKEYS;i++)if(hk==s->hotkeys+i){const char* names[]={"HUD","Show names","Big food","Assist","Bot","Hotkey menu","Restart","Quit"};return LocalizeLegacyText(hk->description[0]?hk->description:names[i]);}
 const hotkey* extra[]={&s->head_marker_hotkey,&s->chat_hotkey,&s->save_that_hotkey,&s->team_menu_hotkey,&s->clone_skin_hotkey,&s->record_hotkey,&s->reverse_steering_hotkey,&s->interaction_hotkey};const char* names[]={"TEXT_HEAD_MARKER_1C233112","TEXT_CHATS_EF5B4049","TEXT_HOTKEY_SAVE_THAT","TEXT_HOTKEY_CLAN_SIGNALS","TEXT_HOTKEY_CLONE_SKIN","TEXT_HOTKEY_RECORDING","TEXT_HOTKEY_REVERSE_STEERING","TEXT_INTERACTION"};for(int i=0;i<8;i++)if(hk==extra[i])return LocalizeText(names[i]);return "";
}
static const char* hotkey_key_owner(const user_settings* s,int key){
 for(int i=0;i<GAME_ACTION_COUNT;i++)if(s->game_actions[i].key==key)return hotkey_action_name(s,s->game_actions+i);
 for(int i=0;i<NUM_HOTKEYS;i++)if(s->hotkeys[i].key==key)return hotkey_action_name(s,s->hotkeys+i);
 const hotkey* extra[]={&s->head_marker_hotkey,&s->chat_hotkey,&s->save_that_hotkey,&s->team_menu_hotkey,&s->clone_skin_hotkey,&s->record_hotkey,&s->reverse_steering_hotkey,&s->interaction_hotkey};for(int i=0;i<8;i++)if(extra[i]->key==key)return hotkey_action_name(s,extra[i]);return "";
}
static void hotkey_capture_physical(user_settings* s,hotkey* hk){if(!hotkey_input_env||!hotkey_input_env->kb||igIsWindowAppearing()||igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId))return;for(int key=GLFW_KEY_SPACE;key<=GLFW_KEY_LAST;key++)if(tkeyboard_key_pressed(hotkey_input_env->kb,key)&&!user_settings_binding_used(s,hk,key)){hk->key=key;return;}}
static float hotkey_button_width(const char* label){ImVec2 t;igCalcTextSize(&t,label,NULL,true,-1);return fmaxf(110,t.x+igGetStyle()->FramePadding.x*2);}

static ImVec2 hotkey_selected_center;
static bool hotkey_is_scroll(int key){return tkeyboard_binding_scroll(key);}
// Fixed action types: 0 allows hold/toggle, 1 is a single toggle, 2 is a press.
static void hotkey_mode_control(const char* id,hotkey* hk,int fixed){
 if(hotkey_is_scroll(hk->key)){hk->mode=1;igBeginDisabled(true);igCombo_Str_arr(id,&(int){0},(const char*[]){LocalizeText("TEXT_HOTKEY_PRESS")},1,-1);igEndDisabled();}
 else if(fixed){igBeginDisabled(true);igCombo_Str_arr(id,&(int){0},(const char*[]){LocalizeText(fixed==1?"TEXT_TOGGLE_3D03A1DE":"TEXT_HOTKEY_PRESS")},1,-1);igEndDisabled();}
 else igCombo_Str_arr(id,&hk->mode,(const char*[]){LocalizeText("TEXT_TOGGLE_3D03A1DE"),LocalizeText("TEXT_PRESS_AND_HOLD_06043AD4")},2,-1);
}
static bool hotkey_keycap(user_settings* s,hotkey* selected,int key,const char* label,ImVec2 at,ImVec2 size,bool artwork){
 bool used=user_settings_binding_used(s,selected,key);
 bool current=selected->key==key;igSetCursorScreenPos(at);igPushID_Int(key);igBeginDisabled(used&&!current);
 igPushStyleColor_Vec4(ImGuiCol_Button,artwork?(ImVec4){0,0,0,0}:current?igGetStyle()->Colors[ImGuiCol_ButtonHovered]:used?(ImVec4){.28f,.19f,.19f,1}:(ImVec4){.16f,.28f,.23f,1});
 ImVec2 text;igCalcTextSize(&text,label,NULL,true,-1);float scale=fminf(1,fminf((size.x-4)/fmaxf(1,text.x),(size.y-4)/fmaxf(1,text.y)));
 igPushStyleVar_Vec2(ImGuiStyleVar_ButtonTextAlign,(ImVec2){.5f,.5f});igPushStyleVar_Vec2(ImGuiStyleVar_FramePadding,(ImVec2){2,2});if(scale<1)igPushFont(igGetFont(),igGetFontSize()*scale);
 bool hit=igButton(label,size);if(scale<1)igPopFont();igPopStyleVar(2);if(hit){selected->key=key;if(hotkey_is_scroll(key))selected->mode=1;}
 if(selected->key==key&&igIsItemVisible())hotkey_selected_center=(ImVec2){at.x+size.x*.5f,at.y+size.y*.5f};
 igPopStyleColor(1);igEndDisabled();if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){char name[32];tkeyboard_binding_name(key,name,sizeof(name));igSetTooltip("%s — %s%s%s",name,LocalizeText(current?"TEXT_HOTKEY_SELECTED":used?"TEXT_HOTKEY_ASSIGNED":"TEXT_HOTKEY_AVAILABLE"),current||used?": ":"",current||used?hotkey_key_owner(s,key):"");}igPopID();return hit;
}
static void hotkey_mouse_control(user_settings* s,hotkey* selected,int key,const char* label,const ImVec2* polygon,int count){
 ImVec2 low=polygon[0],high=polygon[0];for(int i=1;i<count;i++){low.x=fminf(low.x,polygon[i].x);low.y=fminf(low.y,polygon[i].y);high.x=fmaxf(high.x,polygon[i].x);high.y=fmaxf(high.y,polygon[i].y);}
 // Keep the supplied artwork visible under each physical button's hit region.
 igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){0,0,0,0});igPushStyleColor_Vec4(ImGuiCol_ButtonActive,(ImVec4){0,0,0,0});

 ImDrawList* draw=igGetWindowDrawList();
 hotkey_keycap(s,selected,key,label,low,(ImVec2){high.x-low.x,high.y-low.y},true);
 bool hovered=igIsItemHovered(0),active=igIsItemActive();
 if(selected->key==key||hovered||active)ImDrawList_AddConvexPolyFilled(draw,polygon,count,active?0xcce88d26:selected->key==key?0x885da82b:0x665da82b);
 igPopStyleColor(3);
}
static void hotkey_board(user_settings* s,hotkey* selected,float popup_width);
static void hotkey_keyboard(user_settings* s,const char* id,hotkey* selected,const char* action,int fixed){
 static hotkey* draft_owner;static hotkey draft;
 char shown[32];tkeyboard_binding_name(selected->key,shown,sizeof(shown));
 ImVec2 text;igCalcTextSize(&text,shown,NULL,false,-1);igPushStyleVar_Vec2(ImGuiStyleVar_ButtonTextAlign,(ImVec2){.5f,.5f});if(igButton(shown,(ImVec2){fmaxf(igGetFrameHeight()*4,text.x+20),0})){draft_owner=selected;draft=*selected;igOpenPopup_Str(id,0);}igPopStyleVar(1);
 static int discovery_frame=-1;if(selected!=&s->interaction_hotkey&&(!ui_settings_seen("TEXT_HOTKEY_PICKER_TITLE")||!ui_settings_seen("TEXT_HOTKEY_WHEEL")||!ui_settings_seen("TEXT_HOTKEY_CONFIRM_SELECTION"))&&discovery_frame!=igGetFrameCount()){discovery_frame=igGetFrameCount();ImVec2 at;igGetItemRectMax(&at);float width=ui_settings_new_bubble_for(at.x+6,at.y-igGetFrameHeight(),igGetFrameHeight(),!ui_settings_seen("TEXT_HOTKEY_PICKER_TITLE")?"TEXT_HOTKEY_PICKER_TITLE":!ui_settings_seen("TEXT_HOTKEY_WHEEL")?"TEXT_HOTKEY_WHEEL":"TEXT_HOTKEY_CONFIRM_SELECTION");igSameLine(0,6);igDummy((ImVec2){width,igGetFrameHeight()});}
 float popup_width=fminf(1240,igGetMainViewport()->WorkSize.x-24);if(igIsPopupOpen_Str(id,0))igSetNextWindowSize((ImVec2){popup_width,0},ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,(ImVec2){fmaxf(12,igGetStyle()->WindowPadding.x),fmaxf(12,igGetStyle()->WindowPadding.y)});if(!igBeginPopup(id,0)){igPopStyleVar(1);return;}
 if(draft_owner!=selected){draft_owner=selected;draft=*selected;}hotkey* original=selected;selected=&draft;
 ui_settings_mark_seen("TEXT_HOTKEY_PICKER_TITLE");ui_settings_mark_seen("TEXT_HOTKEY_WHEEL");
 ImVec2 header;igGetCursorScreenPos(&header);
 igTextUnformatted(LocalizeText("TEXT_HOTKEY_PICKER_TITLE"),NULL);igTextDisabled("%s",LocalizeText("TEXT_HOTKEY_PICKER_LEGEND"));
 float header_bottom;{ImVec2 p;igGetCursorScreenPos(&p);header_bottom=p.y;}
 igSetCursorScreenPos((ImVec2){header.x+popup_width*.54f,header.y});igAlignTextToFramePadding();igTextUnformatted(action,NULL);igSameLine(0,12);igSetNextItemWidth(popup_width*.23f);hotkey_mode_control("##picker_mode",selected,fixed);
 ImVec2 header_end;igGetCursorScreenPos(&header_end);igSetCursorScreenPos((ImVec2){header.x,fmaxf(header_bottom,header_end.y)});igSeparator();
 user_settings preview=*s;hotkey* preview_selected=NULL;
 for(int i=0;i<NUM_HOTKEYS;i++)if(original==s->hotkeys+i)preview_selected=preview.hotkeys+i;
 for(int i=0;i<GAME_ACTION_COUNT;i++)if(original==s->game_actions+i)preview_selected=preview.game_actions+i;
 hotkey* old_extra[]={&s->head_marker_hotkey,&s->chat_hotkey,&s->save_that_hotkey,&s->team_menu_hotkey,&s->clone_skin_hotkey,&s->record_hotkey,&s->reverse_steering_hotkey,&s->interaction_hotkey};hotkey* new_extra[]={&preview.head_marker_hotkey,&preview.chat_hotkey,&preview.save_that_hotkey,&preview.team_menu_hotkey,&preview.clone_skin_hotkey,&preview.record_hotkey,&preview.reverse_steering_hotkey,&preview.interaction_hotkey};for(int i=0;i<8;i++)if(original==old_extra[i])preview_selected=new_extra[i];
 if(preview_selected){*preview_selected=draft;hotkey_board(&preview,preview_selected,popup_width);draft=*preview_selected;}else hotkey_board(s,selected,popup_width);
 const char* apply=LocalizeLabel("TEXT_ACTION_APPLY_CHANGES"),*cancel=LocalizeLabel("TEXT_CANCEL_19766ED6");float aw=hotkey_button_width(apply),cw=hotkey_button_width(cancel);ImVec2 footer;igGetContentRegionAvail(&footer);igSetCursorPosX(igGetCursorPosX()+fmaxf(0,(footer.x-aw-cw-8)*.5f));if(igButton(apply,(ImVec2){aw,0})){original->key=draft.key;original->mode=draft.mode;igCloseCurrentPopup();}igSameLine(0,8);if(igButton(cancel,(ImVec2){cw,0}))igCloseCurrentPopup();if(igIsItemVisible())ui_settings_mark_seen("TEXT_HOTKEY_CONFIRM_SELECTION");
 igEndPopup();igPopStyleVar(1);
}
static void hotkey_board(user_settings* s,hotkey* selected,float popup_width){
 hotkey_selected_center=(ImVec2){0};
 hotkey_capture_physical(s,selected);
 ImVec2 base,space;igGetCursorScreenPos(&base);igGetContentRegionAvail(&space);float u=fminf(40,(popup_width-2*igGetStyle()->WindowPadding.x)/30),gap=3;base.x+=fmaxf(0,(space.x-29.5f*u)*.5f);if(hotkey_board_embedded)base.y+=fmaxf(0,(space.y-9.2f*u)*.5f);
 ImVec2 board_top=base;base.y+=1.6f*u;
 #define CAP(key,label,px,py,pw,ph) hotkey_keycap(s,selected,key,label,(ImVec2){base.x+(px)*u,base.y+(py)*u},(ImVec2){(pw)*u-gap,(ph)*u-gap},false)
 CAP(GLFW_KEY_ESCAPE,"Esc",0,0,1.5,1);
 for(int i=0;i<12;i++){char label[8];snprintf(label,sizeof(label),"F%d",i+1);CAP(GLFW_KEY_F1+i,label,2+i+(i/4)*.35f,0,1,1);}
 const char* rows[]={"`1234567890-=","QWERTYUIOP[]\\","ASDFGHJKL;'","ZXCVBNM,./"};const float offsets[]={0,1.5,1.8,2.3};
 for(int r=0;r<4;r++)for(int k=0;rows[r][k];k++){char label[2]={rows[r][k],0};int key=rows[r][k];if(key>='a'&&key<='z')key-=32;CAP(key,label,offsets[r]+k,r+1.35f,1,1);}
 CAP(GLFW_KEY_BACKSPACE,"Bk",13,1.35,1.7,1);CAP(GLFW_KEY_TAB,"Tab",0,2.35,1.5,1);CAP(GLFW_KEY_CAPS_LOCK,"Caps",0,3.35,1.8,1);CAP(GLFW_KEY_ENTER,"Enter",12.8,3.35,1.9,1);
 CAP(GLFW_KEY_LEFT_SHIFT,"Shift",0,4.35,2.3,1);CAP(GLFW_KEY_RIGHT_SHIFT,"Shift",12.3,4.35,2.4,1);
 CAP(GLFW_KEY_LEFT_CONTROL,"Ctrl",0,5.35,1.5,1);CAP(GLFW_KEY_LEFT_SUPER,"Win",1.5,5.35,1.5,1);CAP(GLFW_KEY_LEFT_ALT,"Alt",3,5.35,1.5,1);CAP(GLFW_KEY_SPACE,"Space",4.5,5.35,6,1);CAP(GLFW_KEY_RIGHT_ALT,"Alt",10.5,5.35,1.4,1);CAP(GLFW_KEY_MENU,"Menu",11.9,5.35,1.4,1);CAP(GLFW_KEY_RIGHT_CONTROL,"Ctrl",13.3,5.35,1.4,1);
 const int nav[]={GLFW_KEY_INSERT,GLFW_KEY_HOME,GLFW_KEY_PAGE_UP,GLFW_KEY_DELETE,GLFW_KEY_END,GLFW_KEY_PAGE_DOWN};const char* names[]={"Ins","Home","PgUp","Del","End","PgDn"};for(int k=0;k<6;k++)CAP(nav[k],names[k],15+k%3,1.35f+k/3,1,1);
 CAP(GLFW_KEY_UP,"##arrow_up",16,4.35,1,1);CAP(GLFW_KEY_LEFT,"##arrow_left",15,5.35,1,1);CAP(GLFW_KEY_DOWN,"##arrow_down",16,5.35,1,1);CAP(GLFW_KEY_RIGHT,"##arrow_right",17,5.35,1,1);
 for(int arrow=0;arrow<4;arrow++){float x=base.x+(arrow==0?16:15+(arrow-1))*u+(u-gap)*.5f,y=base.y+(arrow==0?4.35f:5.35f)*u+(u-gap)*.5f,r=u*.16f;ImVec2 points[3];if(arrow==0||arrow==2){float sign=arrow==0?-1:1;points[0]=(ImVec2){x,y+sign*r};points[1]=(ImVec2){x-r,y-sign*r};points[2]=(ImVec2){x+r,y-sign*r};}else{float sign=arrow==1?-1:1;points[0]=(ImVec2){x+sign*r,y};points[1]=(ImVec2){x-sign*r,y-r};points[2]=(ImVec2){x-sign*r,y+r};}ImDrawList_AddTriangleFilled(igGetWindowDrawList(),points[0],points[1],points[2],igGetColorU32_Col(ImGuiCol_Text,1));}
 igSetCursorScreenPos((ImVec2){base.x+19*u,base.y});igTextUnformatted(LocalizeText("TEXT_HOTKEY_NUMPAD"),NULL);
 CAP(GLFW_KEY_NUM_LOCK,"Num",19,1.35,1,1);CAP(GLFW_KEY_KP_DIVIDE,"/",20,1.35,1,1);CAP(GLFW_KEY_KP_MULTIPLY,"*",21,1.35,1,1);CAP(GLFW_KEY_KP_SUBTRACT,"-",22,1.35,1,1);
 for(int r=0;r<3;r++)for(int c=0;c<3;c++){int n=7-r*3+c;char label[2]={(char)('0'+n),0};CAP(GLFW_KEY_KP_0+n,label,19+c,2.35f+r,1,1);}
 CAP(GLFW_KEY_KP_ADD,"+",22,2.35,1,2);CAP(GLFW_KEY_KP_ENTER,"En",22,4.35,1,2);CAP(GLFW_KEY_KP_0,"0",19,5.35,2,1);CAP(GLFW_KEY_KP_DECIMAL,".",21,5.35,1,1);
 base.y=board_top.y;
 igSetCursorScreenPos((ImVec2){base.x+24*u,base.y});igTextUnformatted(LocalizeText("TEXT_HOTKEY_MOUSE"),NULL);
 ImDrawList* draw=igGetWindowDrawList();float mx=base.x+24.3f*u,my=base.y+.7f*u,scale=8.2f*u/630;
 #define MOUSE_POINT(x,y) (ImVec2){mx+((x)-445)*scale,my+((y)-330)*scale}
 // A null texture keeps the preceding font descriptor bound on some drivers.
 // Never submit image UVs unless the artwork has a real texture.
 if(hotkey_mouse_image._TexData||hotkey_mouse_image._TexID)ImDrawList_AddImage(draw,hotkey_mouse_image,MOUSE_POINT(445,330),MOUSE_POINT(815,960),(ImVec2){445.f/1254,330.f/1254},(ImVec2){815.f/1254,960.f/1254},0xffffffff);
 else ImDrawList_AddRect(draw,MOUSE_POINT(462,340),MOUSE_POINT(805,948),0xffeeeeee,160*scale,0,2);
 ImVec2 left[]={MOUSE_POINT(495,394),MOUSE_POINT(596,345),MOUSE_POINT(596,602),MOUSE_POINT(493,622),MOUSE_POINT(480,510)};
 ImVec2 right[]={MOUSE_POINT(668,345),MOUSE_POINT(769,394),MOUSE_POINT(787,510),MOUSE_POINT(773,622),MOUSE_POINT(668,602)};
 ImVec2 wheel[]={MOUSE_POINT(618,414),MOUSE_POINT(647,414),MOUSE_POINT(647,494),MOUSE_POINT(618,494)};
 hotkey_mouse_control(s,selected,TKEY_MOUSE_BASE,"##mouse_left",left,5);hotkey_mouse_control(s,selected,TKEY_MOUSE_BASE+1,"##mouse_right",right,5);hotkey_mouse_control(s,selected,TKEY_MOUSE_BASE+2,"##mouse_middle",wheel,4);
 for(int direction=0;direction<2;direction++){
  ImVec2 at=MOUSE_POINT(610,direction?508:365);ImVec2 size={45*scale,32*scale};hotkey_keycap(s,selected,direction?TKEY_WHEEL_DOWN:TKEY_WHEEL_UP,direction?"##wheel_down":"##wheel_up",at,size,false);
  float x=at.x+size.x*.5f,y=at.y+size.y*.5f,r=7*scale;ImDrawList_AddTriangleFilled(draw,(ImVec2){x-r,y+(direction?-r:r)},(ImVec2){x+r,y+(direction?-r:r)},(ImVec2){x,y+(direction?r:-r)},0xffe5edf3);
 }
 #undef MOUSE_POINT
 #undef CAP
 igSetCursorScreenPos((ImVec2){base.x,base.y+9.2f*u});igDummy((ImVec2){29.5f*u,1});
}
