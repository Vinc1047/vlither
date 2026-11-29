#ifndef SKIN_COLORS_H
#define SKIN_COLORS_H
#include "snake.h"
#include <stddef.h>

// Existing bright pink (palette 8, NTL code 'a'). Never wrap an untrusted
// index into another colour or let it address RGB/UV data outside the palette.
#define SKIN_FALLBACK_COLOR 8
static inline int skin_color_group(int group){return group>=0&&group<NUM_COLOR_GROUPS?group:SKIN_FALLBACK_COLOR;}
static inline void snake_skin_sanitize(snake* skin){
 if(skin->cv<0||skin->cv>=NUM_DEFAULT_SKINS)skin->cv=SKIN_FALLBACK_COLOR;
 if(!skin->cusk)return;
 if(skin->cusk_len<=0||skin->cusk_len>MAX_SKIN_CODE_LEN){skin->cusk_len=1;skin->cusk_data[0]=SKIN_FALLBACK_COLOR;return;}
 for(int i=0;i<skin->cusk_len;i++)skin->cusk_data[i]=(uint8_t)skin_color_group(skin->cusk_data[i]);
}
// Decode only complete run/count pairs. An unmatched final count has an invalid
// colour, so its segments also become pink; the accessory byte is never read as
// a colour. Empty/zero-length custom patterns still produce a visible snake.
static inline void snake_skin_decode(snake* skin,const uint8_t* runs,size_t bytes){
 skin->cusk=true;skin->cusk_len=0;
 for(size_t i=0;i<bytes&&skin->cusk_len<MAX_SKIN_CODE_LEN;i+=2){
  int count=runs[i],color=i+1<bytes?skin_color_group(runs[i+1]):SKIN_FALLBACK_COLOR;
  while(count-->0&&skin->cusk_len<MAX_SKIN_CODE_LEN)skin->cusk_data[skin->cusk_len++]=(uint8_t)color;
 }
 snake_skin_sanitize(skin);
}
#endif
