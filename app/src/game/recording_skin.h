#ifndef RECORDING_SKIN_H
#define RECORDING_SKIN_H
#include "game_data.h"
#include "skin_colors.h"
#include "user_settings.h"

// Capture owns its render scratch points. Shallow-copying these would run the
// smoothing pass twice on the live snake, even though its skin fields differ.
static bool recording_skin_copy(game_data* data,const user_settings* settings,const snake* live,snake* captured) {
  *captured=*live;captured->cusk_len=0;
  for(int i=0;settings->recording_skin_code[i]&&captured->cusk_len<MAX_SKIN_CODE_LEN;i++){
    int group=get_cg_id(data,settings->recording_skin_code[i]);captured->cusk_data[captured->cusk_len++]=(uint8_t)skin_color_group(group);
  }
  if(!captured->cusk_len)return false;
  captured->cusk=settings->recording_skin_default<0;
  if(!captured->cusk){if(settings->recording_skin_default>=NUM_DEFAULT_SKINS)return false;captured->cv=settings->recording_skin_default;}
  captured->accessory=(uint8_t)settings->recording_skin_accessory;
  captured->gptz=tdarray_create(gpt);
  for(int i=0;i<tdarray_length(live->gptz);i++)tdarray_push(&captured->gptz,&live->gptz[i]);
  return true;
}
#endif
