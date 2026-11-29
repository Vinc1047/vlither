#include "clip_delete_confirm.h"
#include "../user.h"
#include "../localization.h"
#include <stdio.h>
#include <time.h>
#define CLIP_DELETE_SNOOZE_FILE "app/res/user/clip-delete-confirm-until.txt"
static time_t quiet_until;static bool quiet_loaded;
static bool delete_quiet(void){time_t now=time(NULL);if(!quiet_loaded){quiet_loaded=true;FILE* f=fopen(CLIP_DELETE_SNOOZE_FILE,"r");long long stamp=0;if(f){if(fscanf(f,"%lld",&stamp)==1&&stamp>now&&stamp<=now+1800)quiet_until=(time_t)stamp;fclose(f);}}return quiet_until>now;}
static bool clip_delete_confirm(const char* id,bool requested,const char* description,bool required){
 static bool skip;bool confirmed=false;if(requested){if(!required&&delete_quiet())return true;skip=false;igOpenPopup_Str(id,0);}
 ImVec2 center;ImGuiViewport_GetCenter(&center,igGetMainViewport());igSetNextWindowPos(center,ImGuiCond_Appearing,(ImVec2){.5f,.5f});
 if(igBeginPopupModal(id,NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings)){
  igTextColored((ImVec4){1,.7f,.4f,1},"%s",LocalizeText("TEXT_CLIP_DELETE_TITLE"));igPushTextWrapPos(igGetFontSize()*26);igTextUnformatted(description,NULL);igPopTextWrapPos();igSpacing();
  if(!required)igCheckbox(LocalizeLabel("TEXT_CLIP_DELETE_QUIET"),&skip);igSpacing();igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.6f,.16f,.2f,1});
  if(igButton(LocalizeLabel("TEXT_DELETE_E2D0A549"),(ImVec2){140,0})){confirmed=true;if(skip&&!required){quiet_until=time(NULL)+1800;quiet_loaded=true;FILE* f=fopen(CLIP_DELETE_SNOOZE_FILE,"w");if(f){fprintf(f,"%lld\n",(long long)quiet_until);fclose(f);}}igCloseCurrentPopup();}igPopStyleColor(1);igSameLine(0,12);
  if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){140,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();igEndPopup();
 }return confirmed;
}

bool ui_clip_delete_confirm(const char* id,bool requested,const char* description){return clip_delete_confirm(id,requested,description,false);}
bool ui_clip_delete_confirm_required(const char* id,bool requested,const char* description){return clip_delete_confirm(id,requested,description,true);}
