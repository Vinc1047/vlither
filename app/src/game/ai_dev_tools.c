#include "ai_dev_tools.h"
#if VLITHER_AI_DEV_TOOLS
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../external/mongoose.h"
#include "ai_downloads.h"
#include "../social/social_service.h"
#include "../social/social_https.h"
#include "../ui/social_ui.h"
#include "../ui/settings.h"
#include "../ui/stream_player.h"
#include "../localization.h"
static social_https_job* job;
static int request_id;
static bool exit_requested;
static bool access_job,access_known,access_pending,access_granted,access_denied;
static char owner[65],access_account[65],access_error[256];
static double access_poll;
static const char* const keys[]={
 "AI_DEV_OPEN","AI_DEV_EXIT","AI_DEV_REQUEST_ACCESS","AI_DEV_DOWNLOAD_PAUSE","AI_DEV_DOWNLOAD_RESUME","AI_DEV_DOWNLOAD_STOP",
 "AI_DEV_REFRESH","AI_DEV_OBSERVERS","AI_DEV_START","AI_DEV_STOP","AI_DEV_DOWNLOAD","AI_DEV_CLEAR",
 "AI_DEV_SERVER","AI_DEV_BATCH_LIMIT","AI_DEV_BATCH_SECONDS","AI_DEV_BATCH_START","AI_DEV_BATCH_PAUSE","AI_DEV_BATCH_RESUME",
 "WEB_BATTLE_REPLAY_PLAY","WEB_BATTLE_REPLAY_TIMELINE","WEB_BATTLE_REPLAY_OPEN","WEB_BATTLE_REPLAY_FOCUS","WEB_BATTLE_REPLAY_SPEED","WEB_BATTLE_REPLAY_FOOD",
 "WEB_BATTLE_REPLAY_RADIUS","WEB_BATTLE_REPLAY_SELECTION","WEB_BATTLE_REPLAY_EXPORT"};
void ai_dev_clear_new(void){for(size_t i=0;i<sizeof(keys)/sizeof(*keys);i++)ui_settings_mark_seen(keys[i]);}
bool ai_dev_has_new(void){for(size_t i=0;i<sizeof(keys)/sizeof(*keys);i++)if(!ui_settings_seen(keys[i]))return true;return false;}
void ai_dev_answer(int id,int status,const char* data){
 if(!id)return;char* message=mg_mprintf("{\"id\":%d,\"status\":%d,\"data\":%s}",id,status,data?data:"null");
 if(message){stream_player_ai_reply(message);free(message);}
}
void ai_dev_message(const char* text){
 struct mg_str json=mg_str(text);int id=(int)mg_json_get_long(json,"$.id",0);
 char* ack=mg_json_get_str(json,"$.seen");
 if(ack){for(size_t i=0;i<sizeof(keys)/sizeof(*keys);i++)if(!strcmp(ack,keys[i]))ui_settings_mark_seen(ack);free(ack);return;}
 char* op=mg_json_get_str(json,"$.op");if(!op)return;
 if(!strcmp(op,"exit")){exit_requested=true;ui_settings_mark_seen("AI_DEV_EXIT");free(op);return;}
 if(!strcmp(op,"seen")){
  char result[1800]="[";for(size_t i=0;i<sizeof(keys)/sizeof(*keys);i++)if(ui_settings_seen(keys[i])){if(strlen(result)>1)strcat(result,",");strcat(result,"\"");strcat(result,keys[i]);strcat(result,"\"");}strcat(result,"]");ai_dev_answer(id,200,result);free(op);return;
 }
 bool access=!strcmp(op,"access-status")||!strcmp(op,"access-request");
 if((!access&&!ui_social_is_developer())||!ui_social_token()[0]){ai_dev_answer(id,403,"{\"error\":\"Sign in with a developer account\"}");free(op);return;}
 if(!access&&ai_download_message(op,json,id)){free(op);return;}
 if(job){ai_dev_answer(id,409,"{\"error\":\"Another operation is in progress\"}");free(op);return;}
 char base[192],url[768],body[384];social_identity_server(base,sizeof(base));size_t n=strlen(base);while(n&&base[n-1]=='/')base[--n]=0;
 char* server=mg_json_get_str(json,"$.server");char* operation=mg_json_get_str(json,"$.operation");const char* send=NULL;
 if(access){snprintf(url,sizeof(url),"%s/v1/dev-access",base);if(!strcmp(op,"access-request"))send="{}";}
 else if(!strcmp(op,"config"))snprintf(url,sizeof(url),"%s/v1/dev-config",base);
 else if(!strcmp(op,"observers")){
  snprintf(url,sizeof(url),"%s/v1/command",base);bool enabled=false;mg_json_get_bool(json,"$.enabled",&enabled);
  snprintf(body,sizeof(body),"{\"action\":128,\"value\":5,\"item\":%d}",enabled?1:0);send=body;
 }else if(server&&strlen(server)<64&&strspn(server,"0123456789abcdefABCDEF.:[]")==strlen(server)&&!strcmp(op,"capture")&&operation&&(!strcmp(operation,"start")||!strcmp(operation,"stop")||!strcmp(operation,"clear"))){
  snprintf(url,sizeof(url),"%s/v1/dev-battle-training",base);char* expected=mg_json_get_str(json,"$.captureId");
  if(expected&&strlen(expected)<=32&&strspn(expected,"0123456789abcdef")==strlen(expected))snprintf(body,sizeof(body),"{\"server\":\"%s\",\"operation\":\"%s\",\"expectedId\":\"%s\"}",server,operation,expected);
  else snprintf(body,sizeof(body),"{\"server\":\"%s\",\"operation\":\"%s\"}",server,operation);
  free(expected);send=body;
 }else {ai_dev_answer(id,400,"{\"error\":\"Invalid developer operation\"}");goto finished;}
 job=social_https_begin(url,ui_social_token(),send);
 if(job){access_job=access;request_id=id;snprintf(owner,sizeof(owner),"%s",ui_social_token());}
 else {if(access)snprintf(access_error,sizeof(access_error),"Could not contact the server.");ai_dev_answer(id,500,"{\"error\":\"Could not start HTTPS request\"}");}
finished:
 free(op);free(server);free(operation);
}
void ai_dev_tick(void){
 ai_download_tick();
 if(!job)return;
 if(strcmp(owner,ui_social_token())||(!access_job&&!ui_social_is_developer())){InterlockedExchange(&job->cancelled,1);social_https_release(job);job=NULL;ai_dev_answer(request_id,403,"{\"error\":\"Developer session changed\"}");return;}
 if(!InterlockedCompareExchange(&job->done,0,0))return;
 if(access_job){
  if(job->status==200){struct mg_str j=mg_str_n(job->response,job->length);bool previously_pending=access_pending;access_known=mg_json_get_bool(j,"$.pending",&access_pending)&&mg_json_get_bool(j,"$.granted",&access_granted);if(access_known&&previously_pending&&!access_pending&&!access_granted)access_denied=true;access_error[0]=0;}
  else{char* message=job->response?mg_json_get_str(mg_str_n(job->response,job->length),"$.error"):NULL;snprintf(access_error,sizeof(access_error),"%s",message?message:"Could not check developer access; please try again.");free(message);}
 }
 if(job->status)ai_dev_answer(request_id,job->status,job->response&&job->length?job->response:"{}");
 else ai_dev_answer(request_id,503,"{\"error\":\"HTTPS request failed; saved progress retained\"}");
 social_https_release(job);job=NULL;
}
static bool access_was_developer;
static void access_gate(bool* open,ImGuiViewport* vp){
 if(strcmp(access_account,ui_social_token())){snprintf(access_account,sizeof(access_account),"%s",ui_social_token());access_known=access_pending=access_granted=access_denied=false;access_error[0]=0;access_poll=0;}
 bool dev=ui_social_is_developer();
 if(access_was_developer&&!dev){access_known=access_pending=access_granted=access_denied=false;access_error[0]=0;access_poll=0;if(job&&access_job){InterlockedExchange(&job->cancelled,1);social_https_release(job);job=NULL;}}
 access_was_developer=dev;
 bool popup=igIsPopupOpen_Str("Developer access required##ai_access",0);
 if(!dev&&!popup)igOpenPopup_Str("Developer access required##ai_access",0);
 if(dev&&!popup)return;
 if(!dev&&ui_social_token()[0]&&!job&&igGetTime()>=access_poll){access_poll=igGetTime()+5;ai_dev_message("{\"op\":\"access-status\"}");}
 igSetNextWindowPos((ImVec2){vp->Pos.x+vp->Size.x*.5f,vp->Pos.y+vp->Size.y*.5f},ImGuiCond_Always,(ImVec2){.5f,.5f});
 igSetNextWindowSize((ImVec2){fminf(760,vp->Size.x-32),fminf(350,vp->Size.y-32)},ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){32,28}));
 if(igBeginPopupModal("Developer access required##ai_access",NULL,ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings)){
  if(dev)igCloseCurrentPopup();
  else {
   igTextColored((ImVec4){1,.4f,.4f,1},"Developer account required");igSpacing();
   igTextWrapped("The developer workbench is locked until your signed-in account has developer access.");igSpacing();
   if(!ui_social_token()[0])igTextWrapped("Sign in to Social first, then return here to request access.");
   else if(access_pending)igTextWrapped("Your request is pending. Waiting for a developer to accept or deny it. You can close this window; the request stays saved.");
   else if(access_granted)igTextWrapped("Your request was approved. Waiting for your account to refresh...");
   else if(access_denied)igTextWrapped("Your developer access request was denied. You may request access again.");
   else if(!access_known)igTextWrapped("Checking your developer access request...");
   else igTextWrapped("Request Developer Access sends one application to the community developers. Another cannot be sent while it is pending.");
   if(access_error[0])igTextWrapped("%s",access_error);
   igSpacing();if(igButton("Ok",(ImVec2){120,0})){*open=false;igCloseCurrentPopup();}
   igSpacing();igBeginDisabled(!ui_social_token()[0]||!access_known||access_pending||access_granted||job);
   if(igButton("Request Developer Access",(ImVec2){0,0})){
    ui_settings_mark_seen("AI_DEV_REQUEST_ACCESS");access_denied=false;access_error[0]=0;ai_dev_message("{\"op\":\"access-request\"}");
   }igEndDisabled();
   if(!ui_settings_seen("AI_DEV_REQUEST_ACCESS")){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(), "AI_DEV_REQUEST_ACCESS");}
  }
  igEndPopup();
 }
 igPopStyleVar(1);
}
void ai_dev_panel(tenv* env){
 igSeparatorText("AI developer workbench");static bool open;
 if(exit_requested){open=false;exit_requested=false;}
 if(igButton("Open developer workbench",(ImVec2){0,0})){open=true;ui_settings_mark_seen("AI_DEV_OPEN");}
 if(!ui_settings_seen("AI_DEV_OPEN")){ImVec2 end;igGetItemRectMax(&end);ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(), "AI_DEV_OPEN");}
 if(!open)return;ImGuiViewport* vp=igGetMainViewport();
 igSetNextWindowPos(vp->Pos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(vp->Size,ImGuiCond_Always);
 igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,12}));igPushStyleVar_Float(ImGuiStyleVar_WindowRounding,0);
 if(igBegin("AI developer workbench##ai_dev_window",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus)){
  if(igButton("Exit workbench",(ImVec2){0,0})){open=false;ui_settings_mark_seen("AI_DEV_EXIT");}
  float gap=16;if(!ui_settings_seen("AI_DEV_EXIT")){ImVec2 end;igGetItemRectMax(&end);gap+=ui_settings_new_bubble_for(end.x+8,end.y-igGetFrameHeight(),igGetFrameHeight(), "AI_DEV_EXIT")+8;}
  igSameLine(0,gap);igTextUnformatted("AI developer workbench",NULL);
  access_gate(&open,vp);
  if(open&&ui_social_is_developer()){
   ui_social_begin_child("##ai_dev_content",(ImVec2){0,0},0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
   ImVec2 at,room;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);igDummy(room);
   if(!igGetTopMostPopupModal()&&room.x>1&&room.y>1)stream_player_show(env->wnd->handle,"ai","",at.x,at.y,room.x,room.y);
   if(stream_player_state()==STREAM_PLAYER_FAILED){igSetCursorPos((ImVec2){12,12});igTextWrapped("Install the Microsoft Edge WebView2 runtime to use the AI workbench.");}
   igEndChild();
  }
 }
 igEnd();igPopStyleVar(2);
}
#endif
