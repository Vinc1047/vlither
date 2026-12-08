#ifndef HOTKEY_BINDING_H
#define HOTKEY_BINDING_H
#include <thermite.h>
#include <math.h>
#include "user_settings.h"
#include "touch_controls.h"
#ifndef CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#endif
#include "../cimgui/cimgui.h"
static inline bool hotkey_binding_mouse_captured(void){
 if(!igGetCurrentContext())return false;
 ImGuiIO* io=igGetIO_Nil();
 if(io->WantTextInput||igIsPopupOpen_Str(NULL,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel))return true;
 if(!io->WantCaptureMouse)return false;
 // ImGui activates the holder's MoveId on a held left click even with NoMove.
 // That is background ownership, not an interactive control consuming boost.
 ImGuiID game_move=igImHashStr("#MOVE",0,igImHashStr("##fullscreen_holder",0,0));
 if(igIsAnyItemActive()&&igGetActiveID()!=game_move)return true;
 ImGuiWindow* hovered=NULL;
 ImGuiWindow* under_moving=NULL;
 igFindHoveredWindowEx(io->MousePos,false,&hovered,&under_moving);
 // The game is hosted in a full-screen ImGui window, which captures the mouse
 // even while no settings, Social panel or popup is under the pointer.
 return !hovered||hovered!=igFindWindowByName("##fullscreen_holder");
}
static inline bool hotkey_binding_pressed(const tenv* env,int key){
 if(key==TKEY_WHEEL_UP||key==TKEY_WHEEL_DOWN){
#ifdef VLITHER_OBSERVER_ROUTES
  return false;
#else
  return env->ms&&!hotkey_binding_mouse_captured()&&(key==TKEY_WHEEL_UP?env->ms->dwheel>0:env->ms->dwheel<0);
#endif
 }
 if(key>=TKEY_MOUSE_BASE&&key<TKEY_MOUSE_BASE+TKEY_MOUSE_COUNT){
#ifdef VLITHER_OBSERVER_ROUTES
  return false;
#else
  return env->ms&&!hotkey_binding_mouse_captured()&&tmouse_button_pressed(env->ms,key-TKEY_MOUSE_BASE);
#endif
 }
 return key>=GLFW_KEY_SPACE&&key<=GLFW_KEY_LAST&&tkeyboard_key_pressed(env->kb,key);
}
static inline bool hotkey_binding_down(const tenv* env,int key){
 if(key==TKEY_WHEEL_UP||key==TKEY_WHEEL_DOWN)return hotkey_binding_pressed(env,key);
 if(key>=TKEY_MOUSE_BASE&&key<TKEY_MOUSE_BASE+TKEY_MOUSE_COUNT){
#ifdef VLITHER_OBSERVER_ROUTES
  return false;
#else
  return env->wnd&&!hotkey_binding_mouse_captured()&&twindow_button_down(env->wnd,key-TKEY_MOUSE_BASE);
#endif
 }
 return key>=GLFW_KEY_SPACE&&key<=GLFW_KEY_LAST&&twindow_key_down(env->wnd,key);
}
static inline bool hotkey_binding_wheel_assigned(const user_settings* s,int key){
 for(int i=0;i<NUM_HOTKEYS;i++)if(s->hotkeys[i].key==key)return true;
 const hotkey* extra[]={&s->head_marker_hotkey,&s->chat_hotkey,&s->save_that_hotkey,&s->hide_ui_hotkey,&s->team_menu_hotkey,&s->clone_skin_hotkey,&s->record_hotkey,&s->reverse_steering_hotkey,&s->interaction_hotkey};
 for(size_t i=0;i<sizeof(extra)/sizeof(extra[0]);i++)if(extra[i]->key==key)return true;
 for(int i=0;i<GAME_ACTION_COUNT;i++)if(s->game_actions[i].key==key)return true;
 return false;
}
static inline void hotkey_binding_update_boost(const tenv* env,user_settings* s,bool captured){
 for(int i=0;i<3;i++){hotkey* hk=s->game_actions+i;if(captured)hk->active=false;else if(hk->mode||tkeyboard_binding_scroll(hk->key))hk->active=hotkey_binding_down(env,hk->key);else hk->active^=hotkey_binding_pressed(env,hk->key);}
}
static inline bool hotkey_binding_boost(const user_settings* s){return s->game_actions[0].active||s->game_actions[1].active||s->game_actions[2].active||touch_controls_boost();}
static inline float hotkey_binding_zoom(const tenv* env,const user_settings* s,bool wheel_hovered){
 float delta=0;for(int i=GAME_ACTION_ZOOM_IN;i<GAME_ACTION_COUNT;i++){int key=s->game_actions[i].key;if(tkeyboard_binding_scroll(key)&&!wheel_hovered)continue;if(hotkey_binding_pressed(env,key)){float amount=tkeyboard_binding_scroll(key)?fabsf(env->ms->dwheel):1;delta+=(i<=GAME_ACTION_ZOOM_IN_KEY?1:-1)*amount;}}return delta;
}
#endif
