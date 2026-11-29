#ifndef SETTINGS_COST_H
#define SETTINGS_COST_H
#include "user_settings.h"
#include <math.h>
// Relative work for a reference scene (24 snakes, 1,200 food, 1080p).
// Milliseconds are estimates, never measured hardware FPS. Fill and blending scale with pixels;
// body spacing, accessories and geometry affect CPU work even at low render resolutions.
typedef struct settings_cost {float cpu_ms,gpu_ms;float base,snakes,effects,food,background;} settings_cost;
static inline settings_cost settings_cost_estimate(const user_settings* s,int which,int width,int height){
 const gameplay_mode* m=&s->modes[which];settings_cost c={0};
 float scale=s->resolution_auto?1:s->resolution_scale;if(!isfinite(scale))scale=1;scale=fmaxf(.25f,fminf(2,scale));
 float pixels=fmaxf(.15f,(float)width*height/(1920.f*1080.f))*scale*scale;
 float spacing=fmaxf(1,fminf(4,m->qsm)),parts=1/spacing;
 c.base=.65f;c.snakes=(m->render_mode==0?1.1f:m->render_mode==1?.65f:.35f)*parts;
 c.effects=(m->show_shadows?.38f*parts:0)+(m->show_boost?(m->boost_type==0?.28f:m->boost_type==1?.1f:m->boost_type==2?.32f:.55f)*parts*fmaxf(.1f,m->boost_strength):0);
 c.effects+=(m->show_accessories?.08f:0)+(s->mouth[which]?.08f:0)+(s->emotions[which]?.07f:0);
 c.effects+=s->limbs[which]?.08f*fmaxf(1,s->limb_pairs[which]):0;
 c.effects+=s->gore[which]?.15f+(s->gore_splatter[which]?.12f:0)+(s->gore_decals[which]?.1f:0)+(s->gore_skeletons[which]?.1f:0):0;
 c.effects+=(which?s->assist_snake_spine:s->normal_snake_spine)?.08f*parts:0;
 c.food=.12f+(m->food_type==5||m->food_type==6?.22f:.06f)+(m->food_flicker?.025f:0)+(m->food_float?.035f:0)+(s->food_rotation[which]?.02f:0);
 c.food+=(which?s->assist_food_neon:s->normal_food_neon)?.2f:0;
 c.food+=s->food_colors[which].enabled?(s->food_colors[which].random?.05f:.025f):0;
 c.food*=fmaxf(.4f,fminf(4,m->food_scale*m->food_scale));c.background=m->show_background?.22f:0;c.background+=s->village[which]?.5f:0;
 float transparency=which?s->assist_skin_transparency:s->normal_skin_transparency;
 c.effects+=fmaxf(0,fminf(1,transparency))*.12f;
 c.cpu_ms=c.base+.4f*c.snakes+.7f*c.effects+.25f*c.food+(s->race_detection?.12f:0)+(s->danger_hints?.2f:0)+(s->bot_detection?.05f:0);
 c.gpu_ms=.35f+pixels*(c.snakes+c.effects+c.food+c.background);
 return c;
}
static inline float settings_cost_fps(settings_cost c){return 1000.f/fmaxf(.001f,fmaxf(c.cpu_ms,c.gpu_ms));}
#endif
