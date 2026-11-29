#include "local_body.h"
#include "singleplayer_bot_names.inc"
// Session-local world with the official APK's rules for bodies, food, eating, boosting and collisions,
// but a real population: the slider's bots all live on the whole map and the leaderboard ranks them.
// Pausing transfers ownership into a parked world; the online game's network manager and account
// statistics are never copied.
#define PRACTICE_MAX 515 // 516 snakes including the player.
#define PRACTICE_RADIUS 21168.f
#define PRACTICE_VISION 1400.f
#define PRACTICE_FOOD 6000
#define PRACTICE_FOOD_MAX 12000
#define PRACTICE_CELL 256
#define PRACTICE_CELLS 170
enum {PRACTICE_DUMB,PRACTICE_QUICK,PRACTICE_BIG,PRACTICE_SAYA};
static tenv* sp_env;
static bool practice_boosting;
static int practice_smartness=1;
#ifndef PRACTICE_DEATH
#define PRACTICE_DEATH() ((void)0)
#endif
static bool practice;
static int practice_count=16,practice_made;
static float practice_map_clock,practice_ai_clock,practice_food_clock,practice_nearby_clock,practice_bot_clock;
static float practice_death_remaining;
static snake practice_death_anchor;
static unsigned practice_seed=0x1729;
static struct {float angle,think,trail,acceleration,target_time,target_x,target_y,attack,idle,step_dt,boost_clock,min_x,min_y,max_x,max_y,cowardice,avoid_clock,tip_x,tip_y;bool has_tip,boost,boost_on,stepped;int type,level,target_id,target_index,avoid_side,kills;void* saya;char name[48];} practice_agents[PRACTICE_MAX+1];
static int practice_cell_head[PRACTICE_CELLS*PRACTICE_CELLS],practice_cell_next[PRACTICE_FOOD_MAX];
typedef __typeof__(((game_data*)0)->data) practice_world_data;
static snake* practice_snakes[PRACTICE_MAX+1];
static float practice_attack_cooldown;
static void practice_reindex(void){
 memset(practice_snakes,0,sizeof(practice_snakes));game_data* g=&sp_env->usr->gdata;
 for(int k=0;k<tdarray_length(g->data.snakes);k++){int i=g->data.snakes[k].id-500;if(i>=0&&i<=PRACTICE_MAX)practice_snakes[i]=g->data.snakes+k;}
}
static practice_world_data* practice_parked;
static unsigned practice_random(void){practice_seed=practice_seed*1664525u+1013904223u;return practice_seed;}
static float practice_unit(void){return (practice_random()>>8)/16777216.f;}
static void practice24(uint8_t* p,int v){p[0]=v>>16;p[1]=v>>8;p[2]=v;}
static float practice_native_score(game_data* g,int points,float fraction){
 return (g->data.fpsls[points]+fraction/g->data.fmlts[points]-1)*15-5;
}
static bool practice_in_world(game_data* g,float x,float y){float dx=x-g->data.grd,dy=y-g->data.grd;return dx*dx+dy*dy<PRACTICE_RADIUS*PRACTICE_RADIUS;}
static void practice_bounds(int index){
 snake* o=practice_snakes[index];if(!o)return;
 practice_agents[index].min_x=practice_agents[index].max_x=o->xx;practice_agents[index].min_y=practice_agents[index].max_y=o->yy;
 for(int k=0;k<tdarray_length(o->pts);k++){body_part* p=o->pts+k;if(p->dying)continue;practice_agents[index].min_x=fminf(practice_agents[index].min_x,p->xx);practice_agents[index].max_x=fmaxf(practice_agents[index].max_x,p->xx);practice_agents[index].min_y=fminf(practice_agents[index].min_y,p->yy);practice_agents[index].max_y=fmaxf(practice_agents[index].max_y,p->yy);}
}
static bool practice_box_near(int index,float x,float y,float radius){return x>=practice_agents[index].min_x-radius&&x<=practice_agents[index].max_x+radius&&y>=practice_agents[index].min_y-radius&&y<=practice_agents[index].max_y+radius;}
// Head first: each point is one body length further along a line that bends by `bend` in all.
static void practice_spawn_body(int index,float x,float y,float out,float bend,int points,float fam){
 game_data* g=&sp_env->usr->gdata;int id=500+index;snake* old=get_snake(g,id);if(old){uint8_t remove[]={'s',id>>8,id&255,0};got_packet(sp_env,remove,sizeof(remove));}
 float msl=g->data.default_msl,heading=out+PI,px[400],py[400],cx=x,cy=y;points=GLM_MAX(2,GLM_MIN(400,points));
 for(int k=0;k<points;k++){cx+=cosf(out)*msl;cy+=sinf(out)*msl;px[k]=cx;py[k]=cy;out+=bend*(practice_unit()-.5f)/points;}
 float start=fmodf(heading+PI2,PI2);
 uint8_t p[2048]={0};int n=0;p[n++]='s';p[n++]=id>>8;p[n++]=id;practice24(p+n,(int)(start/PI2*16777215));n+=3;p[n++]=48;practice24(p+n,(int)(start/PI2*16777215));n+=3;p[n++]=22;p[n++]=148;practice24(p+n,(int)(fam*16777215));n+=3;
 p[n++]=index?(practice_unit()<.5f?practice_random()%9:practice_random()%NUM_DEFAULT_SKINS):sp_env->usr->usrs.default_skin;practice24(p+n,(int)(x*5));practice24(p+n+3,(int)(y*5));n+=6;
 const char* name=index?practice_agents[index].name:sp_env->usr->usrs.nickname;int len=GLM_MIN(MAX_NICKNAME_LEN,(int)strlen(name));p[n++]=len;memcpy(p+n,name,len);n+=len;p[n++]=0;p[n++]=index?NO_ACCESSORY:sp_env->usr->usrs.accessory;
 practice24(p+n,(int)(px[points-1]*5));practice24(p+n+3,(int)(py[points-1]*5));n+=6;
 float fx=px[points-1],fy=py[points-1];
 for(int k=points-2;k>=1;k--){int ex=127+lroundf((px[k]-fx)*2),ey=127+lroundf((py[k]-fy)*2);p[n++]=(uint8_t)ex;p[n++]=(uint8_t)ey;fx+=(ex-127)/2.f;fy+=(ey-127)/2.f;}
 int turn=(int)(fmodf(atan2f(py[0]-fy,px[0]-fx)+PI2,PI2)/PI2*65536);p[n++]=turn>>8;p[n++]=turn;
 // While "dead" the parser takes any new snake for the player's own: a bot must not answer that.
 bool was_dead=g->data.dead;if(index)g->data.dead=false;got_packet(sp_env,p,n);if(index)g->data.dead=was_dead;else{g->data.snake_id=id;g->data.dead=false;}
 practice_agents[index].acceleration=practice_agents[index].attack=0;practice_agents[index].has_tip=false;practice_agents[index].target_time=0;practice_agents[index].target_id=practice_agents[index].target_index=-1;practice_agents[index].cowardice=84*(1.5f+practice_unit()*4);practice_agents[index].avoid_clock=0;practice_agents[index].avoid_side=practice_unit()<.5f?1:-1;practice_agents[index].trail=0;practice_agents[index].boost=practice_agents[index].boost_on=false;practice_agents[index].boost_clock=practice_agents[index].think=practice_agents[index].idle=0;practice_agents[index].angle=start;
 // Compact game packets and several HUD paths expect the local snake last.
 // A player-only respawn must preserve that invariant while keeping every bot.
 if(!index){for(int k=0;k<tdarray_length(g->data.snakes)-1;k++)if(g->data.snakes[k].id==id){snake mine=g->data.snakes[k];tdarray_remove(g->data.snakes,k);tdarray_push(&g->data.snakes,&mine);break;}}
 snake* o=get_snake(g,id);if(!index&&o&&sp_env->usr->usrs.custom_skin){for(int k=0;sp_env->usr->usrs.skin_code[k]&&k<MAX_SKIN_CODE_LEN;k++){o->cusk_data[k]=skin_color_group(get_cg_id(g,sp_env->usr->usrs.skin_code[k]));o->cusk_len=k+1;}o->cusk=o->cusk_len>0;}
 practice_reindex();
}
// delay: how far before the start of its fade the food begins, so a whole body does not flash in as one.
static void practice_food_at(float x,float y,float size,float rsp,int cv,float delay){
 game_data* g=&sp_env->usr->gdata;if(tdarray_length(g->data.foods)>=PRACTICE_FOOD_MAX)return;
 food f={.id=(int)(practice_random()&0x7fffffff),.xx=x,.yy=y,.sz=size,.cv=cv,.rsp=rsp,.fr=-delay,.rad=1e-5f,.lrrad=1e-5f,.gr=.65f+.1f*size,.gfr=practice_unit()*64,.wsp=(2*practice_unit()-1)*.0205f};
 f.cv2=GLM_MIN(NUM_FOOD_SIZES-1,GLM_MAX(0,(int)floorf(NUM_FOOD_SIZES*size/16.5f)));tdarray_push(&g->data.foods,&f);
}
// Two pieces of size 16 per body point, scattered by the body's width, starting at the head.
static void practice_death_food(snake* o){
 game_data* g=&sp_env->usr->gdata;int alive=0;
 for(int k=tdarray_length(o->pts)-1;k>=0&&!o->pts[k].dying;k--)alive++;
 int count=alive*2,made=0;float lsz=29*o->sc,lx=o->xx,ly=o->yy;
 // Reserve room by replacing ordinary food, so a populated map cannot swallow a kill.
 for(int k=tdarray_length(g->data.foods)-1;k>=0&&tdarray_length(g->data.foods)+count>PRACTICE_FOOD_MAX;k--)
  if(!g->data.foods[k].eaten&&g->data.foods[k].sz<16)tdarray_remove(g->data.foods,k);
 for(int k=tdarray_length(o->pts)-1;k>=0&&!o->pts[k].dying;k--){
  body_part* p=o->pts+k;
  for(int j=0;j<2;j++){float t=j*.5f;float x=lx+(p->xx-lx)*t+lsz*(practice_unit()-.5f),y=ly+(p->yy-ly)*t+lsz*(practice_unit()-.5f);practice_food_at(x,y,16,2,practice_random()%8,(float)made++/GLM_MAX(1,count)*.35f+practice_unit()*.1f);}
  lx=p->xx;ly=p->yy;
 }
}
// Which kind a slot holds: a few big smart ones, a few boosters, very few of Saya's bots, the rest generic.
static int practice_type_of(int index){
 int big=GLM_MIN(practice_count,2+practice_count/32),quick=GLM_MIN(practice_count-big,2+practice_count/32),saya=practice_count>=8?1+practice_count/128:0;
 return index<=big?PRACTICE_BIG:index<=big+quick?PRACTICE_QUICK:index<=big+quick+saya?PRACTICE_SAYA:PRACTICE_DUMB;
}
// Same score the leaderboard shows: the body it takes and the part-grown fraction on top.
static void practice_spawn_score(int index,float x,float y,float out,float bend,float score){
 game_data* g=&sp_env->usr->gdata;int points=2;while(points<400&&practice_native_score(g,points,1)<score)points++;
 float fam=fmaxf(0,fminf(1,((score+5)/15+1-g->data.fpsls[points])*g->data.fmlts[points]));
 practice_spawn_body(index,x,y,out,bend,points,fam);
}
static float practice_score_of(int type){return type==PRACTICE_BIG?5000+practice_unit()*10000:type==PRACTICE_SAYA?300+practice_unit()*1200:type==PRACTICE_QUICK?150+practice_unit()*500:50+practice_unit()*350;}
static void practice_spawn_bot(int index,bool close){
 game_data* g=&sp_env->usr->gdata;practice_reindex();snake* player=g->data.dead?&practice_death_anchor:practice_snakes[0];
 int type=practice_type_of(index),smart=practice_smartness;float score=practice_score_of(type);
 practice_agents[index].type=type;
 // The difficulty setting moves every kind: generic ones sit a level below it, the big ones a level above.
 practice_agents[index].level=type==PRACTICE_DUMB?GLM_MAX(0,smart-1):type==PRACTICE_BIG?GLM_MIN(2,smart+1):smart;
 int points=2;while(points<400&&practice_native_score(g,points,1)<score)points++;
 float length=points*g->data.default_msl,limit=fmaxf(0,PRACTICE_RADIUS-length-300),a=0,r=0,x=g->data.grd,y=g->data.grd;
 for(int tries=0;tries<20;tries++){
  r=fminf(limit,close?1200+practice_unit()*1600:sqrtf(practice_unit())*PRACTICE_RADIUS*.88f);a=practice_unit()*PI2;x=g->data.grd+cosf(a)*r;y=g->data.grd+sinf(a)*r;
  // A later arrival must not pop up on screen, nor on top of anyone.
  if(!close&&player&&fmaxf(fabsf(x-player->xx),fabsf(y-player->yy))<PRACTICE_VISION+400)continue;
  bool clear=true;for(int j=0;j<=PRACTICE_MAX&&clear;j++)if(j!=index&&practice_snakes[j]&&practice_box_near(j,x,y,160))for(int k=tdarray_length(practice_snakes[j]->pts)-1;k>=0;k--){body_part* p=practice_snakes[j]->pts+k;if(p->dying)break;if(fmaxf(fabsf(x-p->xx),fabsf(y-p->yy))<160){clear=false;break;}}
  if(clear)break;
 }
 practice_agents[index].kills=0;
 // Heads inward, the body trailing out towards the rim, which `limit` keeps inside the world.
 practice_spawn_score(index,x,y,a,points>80?.3f:3,score);
 practice_agents[index].cowardice=84*(type==PRACTICE_BIG?4+practice_unit()*1.5f:type==PRACTICE_DUMB?1.5f+practice_unit()*1.5f:1.5f+practice_unit()*4);
 if(type==PRACTICE_SAYA){if(!practice_agents[index].saya)practice_agents[index].saya=sbot_state_create();sbot_state_reset(practice_agents[index].saya,g->data.grd,g->data.grd);}
 practice_bounds(index);
}
// The player starts where the APK starts one: the middle of the map, two points long.
static void practice_spawn(int index){
 game_data* g=&sp_env->usr->gdata;
 if(index)practice_spawn_bot(index,false);else practice_spawn_body(0,g->data.grd,g->data.grd,practice_unit()*PI2,0,2,0);
}
static void practice_name(int index){
 int names=sizeof(practice_bot_names)/sizeof(practice_bot_names[0]);
 // Stride through the list: unique names, each kept through the slot's deaths.
 snprintf(practice_agents[index].name,sizeof(practice_agents[index].name),"%s (bot)",practice_bot_names[(practice_seed+index*73u)%names]);
}
static void practice_boot(void){
 game_data* g=&sp_env->usr->gdata;game_data_reset(sp_env);
 uint8_t rules[]={'a',0,84,96,1,155,1,194,0,0,48,2,27,0,40,5,120,0,33,0,28,1,174,PROTOCOL_VERSION,42};got_packet(sp_env,rules,sizeof(rules));
 practice_map_clock=practice_food_clock=practice_nearby_clock=practice_ai_clock=practice_attack_cooldown=0;practice_bot_clock=.7f;practice_seed^=(unsigned)rand();practice_seed>>=1;
 practice_made=practice_count;
 practice_spawn(0);practice_agents[0].kills=0;
 for(int i=1;i<=PRACTICE_MAX;i++)practice_name(i);
 for(int i=1;i<=practice_count;i++)practice_spawn_bot(i,i<=15);
 g->conn=CONNECTED;g->closed=false;g->data.dead=false;g->data.snake_id=500;g->data.follow_view=true;g->data.flux_grd=g->data.real_flux_grd=PRACTICE_RADIUS;g->data.local_world=true;g->data.local_vision_radius=PRACTICE_VISION;g->data.gotlb=true;
}
static void practice_reconfigure(void){
 for(int i=practice_made+1;i<=practice_count;i++)practice_spawn_bot(i,false);
 for(int i=practice_count+1;i<=practice_made;i++){uint8_t remove[]={'s',(500+i)>>8,(500+i)&255,0};got_packet(sp_env,remove,sizeof(remove));}
 practice_made=practice_count;practice_reindex();
}
static void practice_free_data(practice_world_data* data){
 for(int i=0;i<tdarray_length(data->snakes);i++){tdarray_destroy(data->snakes[i].pts);tdarray_destroy(data->snakes[i].gptz);}
 for(int i=0;i<tdarray_length(data->pts_dp);i++)tdarray_destroy(data->pts_dp[i]);
 for(int i=0;i<tdarray_length(data->gptz_dp);i++)tdarray_destroy(data->gptz_dp[i]);
 tdarray_destroy(data->snakes);tdarray_destroy(data->foods);tdarray_destroy(data->preys);tdarray_destroy(data->pts_dp);tdarray_destroy(data->gptz_dp);tdarray_destroy(data->fpsls);tdarray_destroy(data->fmlts);
}
static void practice_pause(void){
 if(!practice)return;game_data* g=&sp_env->usr->gdata;
 if(!practice_parked)practice_parked=malloc(sizeof(*practice_parked));
 *practice_parked=g->data;
 // Give the online game its own empty containers. No saved pointer is aliased.
 g->data.snakes=tdarray_create(snake);g->data.foods=tdarray_create(food);g->data.preys=tdarray_create(prey);g->data.pts_dp=tdarray_create(body_part*);g->data.gptz_dp=tdarray_create(gpt*);
 g->data.fpsls=tdarray_create(float);g->data.fmlts=tdarray_create(float);int curve=g->data.mscps;g->data.mscps=0;set_mscps(g,curve);
 game_data_reset(sp_env);g->conn=DISCONNECTED;g->closed=false;practice=false;
}
static void practice_resume(void){
 game_data* g=&sp_env->usr->gdata;
 if(practice_parked){practice_free_data(&g->data);g->data=*practice_parked;free(practice_parked);practice_parked=NULL;practice_reconfigure();}
 else practice_boot();
 if(g->data.dead||!get_snake(g,500)){practice_spawn(0);g->data.kills=0;}
 practice_death_remaining=0;
 g->conn=CONNECTED;g->closed=false;g->data.dead=false;g->data.follow_view=true;g->data.snake_id=500;g->data.tick_time_sec=0;g->data.ltm=0;g->data.lagging=false;g->data.lag_mult=1;g->data.mmgad=true;practice_reindex();practice=true;
}
static void practice_discard(void){if(practice_parked){practice_free_data(practice_parked);free(practice_parked);practice_parked=NULL;}for(int i=0;i<=PRACTICE_MAX;i++){free(practice_agents[i].saya);practice_agents[i].saya=NULL;}}
static bool practice_segments_cross(float ax,float ay,float bx,float by,float cx,float cy,float dx,float dy){
 float ux=bx-ax,uy=by-ay,vx=dx-cx,vy=dy-cy,det=ux*vy-uy*vx;if(det==0)return false;
 float t=((cx-ax)*vy-(cy-ay)*vx)/det,s=((cx-ax)*uy-(cy-ay)*ux)/det;return t>=0&&t<=1&&s>=0&&s<=1;
}
// One decision, as the APK's 25 ms one: flee the nearest body in reach, else attack or go for food.
static void practice_think(int i,snake* o,snake* player,float tick,bool dormant){
 game_data* g=&sp_env->usr->gdata;
 if(practice_agents[i].type==PRACTICE_SAYA&&!dormant&&!g->data.dead){
  bool accel=false;float angle=practice_agents[i].angle;
  sbot_drive(sp_env,practice_agents[i].saya,o->id,o->xx,o->yy,&angle,&accel);
  practice_agents[i].angle=angle;practice_agents[i].boost=accel;return;
 }
 int level=practice_agents[i].level,type=practice_agents[i].type;
 practice_agents[i].target_time-=tick;practice_agents[i].attack-=tick;
 float danger=practice_agents[i].cowardice*(practice_agents[i].boost?2:1),away_x=0,away_y=0;bool avoiding=false;
 for(int j=0;j<=PRACTICE_MAX;j++){
  snake* other=practice_snakes[j];if(j==i||!other||other->dead||!practice_box_near(j,o->xx,o->yy,danger))continue;
  int seen=0;
  for(int k=tdarray_length(other->pts)-1;k>=0;k--){body_part* p=other->pts+k;if(p->dying)break;seen++;float d=fmaxf(fabsf(o->xx-p->xx),fabsf(o->yy-p->yy));if(d<danger&&(j||seen>=3)){if(!avoiding)practice_agents[i].target_time=1+practice_unit()*.5f;danger=d;away_x=p->xx;away_y=p->yy;avoiding=true;}}
 }
 practice_agents[i].avoid_clock+=tick;
 if(practice_agents[i].avoid_clock>2&&!avoiding){practice_agents[i].avoid_clock=0;practice_agents[i].avoid_side=-practice_agents[i].avoid_side;}
 int target=practice_agents[i].target_index;
 bool target_alive=target>=0&&target<tdarray_length(g->data.foods)&&g->data.foods[target].id==practice_agents[i].target_id&&!g->data.foods[target].eaten;
 if(practice_agents[i].target_time<=0||!target_alive){
  float nearest=INFINITY;practice_agents[i].target_index=practice_agents[i].target_id=-1;
  // Smart ones see all the food and go out of their way for the big pieces.
  for(int k=0;k<tdarray_length(g->data.foods);k+=level==0?6:level==2?1:2){food* f=g->data.foods+k;if(f->eaten)continue;float d=fmaxf(fabsf(f->xx-o->xx),fabsf(f->yy-o->yy))-(level==2?f->sz*12:0);if(d<nearest){nearest=d;practice_agents[i].target_x=f->xx;practice_agents[i].target_y=f->yy;practice_agents[i].target_id=f->id;practice_agents[i].target_index=k;}}
  if(practice_agents[i].target_id>=0)practice_agents[i].target_time=3+practice_unit()*.5f;
 }
 float px=player->xx-o->xx,py=player->yy-o->yy;
 if(level&&!g->data.dead&&practice_agents[i].attack<=0&&practice_attack_cooldown<=0&&o->sct>10&&player->sct>7&&px*px+py*py<1000*1000&&practice_unit()<.3f){
  practice_attack_cooldown=fmaxf(2,16-(player->sct-7)*.025f)/level;practice_agents[i].attack=4+practice_unit()*7.5f;
 }
 bool attacking=!g->data.dead&&practice_agents[i].attack>0;
 if(type==PRACTICE_QUICK){
  practice_agents[i].boost_clock-=tick;
  if(practice_agents[i].boost_clock<=0){practice_agents[i].boost_on=!practice_agents[i].boost_on;practice_agents[i].boost_clock=practice_agents[i].boost_on?1.5f+practice_unit()*3:2+practice_unit()*4;}
 }
 practice_agents[i].boost=attacking||(type==PRACTICE_QUICK&&practice_agents[i].boost_on&&o->sct>40);
 float cx=g->data.grd-o->xx,cy=g->data.grd-o->yy;
 if(cx*cx+cy*cy>(PRACTICE_RADIUS-300)*(PRACTICE_RADIUS-300))practice_agents[i].angle=atan2f(cy,cx);
 else if(avoiding)practice_agents[i].angle=atan2f(o->yy-away_y,o->xx-away_x)+practice_agents[i].avoid_side*.26f;
 else if(attacking)practice_agents[i].angle=atan2f(player->yy+sinf(player->ang)*95-o->yy,player->xx+cosf(player->ang)*95-o->xx);
 else if(practice_agents[i].target_id>=0)practice_agents[i].angle=atan2f(practice_agents[i].target_y-o->yy,practice_agents[i].target_x-o->xx);
 else practice_agents[i].angle=atan2f(cy,cx);
}
static void practice_step(void){
 game_data* g=&sp_env->usr->gdata;if(practice_made!=practice_count)practice_reconfigure();practice_reindex();
 float real_dt=fminf(.04f,fmaxf(0,g->data.vfr*.008f));
 double before=g->data.fr-g->data.vfr;g->data.vfr*=1.3f;g->data.fr=before+g->data.vfr;g->data.vfrb=(int)(floor(g->data.fr)-floor(before));
 for(int i=0;i<=PRACTICE_MAX;i++)practice_bounds(i);
 snake* player=g->data.dead?&practice_death_anchor:practice_snakes[0];if(!player)return;
 practice_attack_cooldown-=real_dt;
 for(int i=0;i<=PRACTICE_MAX;i++){
  snake* o=practice_snakes[i];practice_agents[i].stepped=false;if(!o||o->dead)continue;
  o->local_dormant=i&&!practice_box_near(i,player->xx,player->yy,PRACTICE_VISION+250);
  float agent_dt=real_dt;
  if(o->local_dormant){practice_agents[i].idle+=real_dt;if(practice_agents[i].idle<.2f)continue;agent_dt=practice_agents[i].idle;practice_agents[i].idle=0;}else practice_agents[i].idle=0;
  practice_agents[i].stepped=true;practice_agents[i].step_dt=agent_dt;float ticks=agent_dt*125*1.3f;
  float desired=practice_agents[i].angle;
  if(!i){
   bool autopilot=sp_env->usr->usrs.hotkeys[HOTKEY_BOT].active;
   if(autopilot)sbot_go(sp_env);
   desired=autopilot?atan2f(sp_env->usr->gdata.bot.output.ym,sp_env->usr->gdata.bot.output.xm):atan2f(sp_env->ms->pos[1]-sp_env->ctx->size[1]*.5f,sp_env->ms->pos[0]-sp_env->ctx->size[0]*.5f);
   practice_agents[i].boost=(autopilot?sp_env->usr->gdata.bot.output.accel:practice_boosting)&&(o->sct>2||o->fam>=.14f);
  }
  else{
   practice_agents[i].think-=agent_dt;
   if(practice_agents[i].think<=0){practice_agents[i].think=practice_agents[i].level==0?.12f:.025f;practice_think(i,o,player,fmaxf(agent_dt,.025f),o->local_dormant);}
   desired=practice_agents[i].angle;
  }
  // Let oef apply the SAME size- and speed-dependent turning law as online.
  desired=fmodf(desired+PI2,PI2);if(desired<0)desired+=PI2;
  float delta=remainderf(desired-o->ang,PI2);o->wang=o->eang=desired;o->dir=fabsf(delta)<.0001f?0:delta<0?1:2;
  float rate=(practice_agents[i].boost?.015f:-.02f)*ticks/(1+.305f*(o->sc-1));
  practice_agents[i].acceleration=fmaxf(0,fminf(1,practice_agents[i].acceleration+rate));
  o->sp=o->ssp+(g->data.nsp3-o->ssp)*practice_agents[i].acceleration;o->spang=fminf(1,o->sp/g->data.spangdv);
  // Off screen oef skips the snake: the same movement, in coarser steps.
  if(o->local_dormant){
   float distance=o->sp*ticks/4,turn=g->data.mamu*ticks*o->scang*o->spang;
   o->ang+=fmaxf(-turn,fminf(turn,delta));o->xx+=cosf(o->ang)*distance;o->yy+=sinf(o->ang)*distance;o->chl+=distance/o->msl;o->alive_amt=1;
  }
  // The APK advances the path AFTER the head moves, using its actual x/y.
  local_body_length(g,o);
  if(o->local_dormant){
   local_body_advance(g,o);
   // oef retires dying points only for snakes it updates.
   int dying=0;while(dying<tdarray_length(o->pts)&&o->pts[dying].dying)dying++;
   for(;dying>3;dying--)tdarray_remove(o->pts,0);
  }
 }
}
// Eating, as the APK runs it every 25 ms: the mouth reaches ahead of the head, further at speed.
static void practice_eat(game_data* g){
 memset(practice_cell_head,0xff,sizeof(practice_cell_head));
 int foods=GLM_MIN(tdarray_length(g->data.foods),PRACTICE_FOOD_MAX);
 for(int k=0;k<foods;k++){int c=GLM_MAX(0,GLM_MIN(PRACTICE_CELLS-1,(int)(g->data.foods[k].xx/PRACTICE_CELL)))+GLM_MAX(0,GLM_MIN(PRACTICE_CELLS-1,(int)(g->data.foods[k].yy/PRACTICE_CELL)))*PRACTICE_CELLS;practice_cell_next[k]=practice_cell_head[c];practice_cell_head[c]=k;}
 for(int i=0;i<=PRACTICE_MAX;i++){
  snake* o=practice_snakes[i];if(!o||o->dead)continue;
  float lsz=29*o->sc,sc13=powf(o->sc,1.3f),nx=o->xx+cosf(o->ang)*(.36f*lsz+31)*o->sp/4.8f,ny=o->yy+sinf(o->ang)*(.36f*lsz+31)*o->sp/4.8f,reach2=1600*sc13,reach=sqrtf(reach2);
  int cx1=GLM_MAX(0,(int)((nx-reach)/PRACTICE_CELL)),cx2=GLM_MIN(PRACTICE_CELLS-1,(int)((nx+reach)/PRACTICE_CELL)),cy1=GLM_MAX(0,(int)((ny-reach)/PRACTICE_CELL)),cy2=GLM_MIN(PRACTICE_CELLS-1,(int)((ny+reach)/PRACTICE_CELL));
  for(int cy=cy1;cy<=cy2;cy++)for(int cx=cx1;cx<=cx2;cx++)for(int k=practice_cell_head[cx+cy*PRACTICE_CELLS];k>=0;k=practice_cell_next[k]){
   food* f=g->data.foods+k;float x=f->xx-nx,y=f->yy-ny;
   if(!f->eaten&&x*x+y*y<reach2){f->eaten=true;f->ebid=o->id;f->eaten_fr=0;o->mouth_ate=true;o->mouth_since=0;o->fam+=g->data.fmlts[GLM_MIN((int)(o->sct+o->fam),g->data.mscps-1)]*f->sz*f->sz*25/7845;}
  }
 }
}
// Boosting costs body at the APK's rate: one crumb and 0.16 of a growth step every 150 ms.
static void practice_boost(game_data* g,float dt){
 for(int i=0;i<=PRACTICE_MAX;i++){
  snake* o=practice_snakes[i];if(!o||o->dead||!practice_agents[i].boost)continue;
  practice_agents[i].trail+=dt;if(practice_agents[i].trail<.15f)continue;practice_agents[i].trail-=.15f;
  if(o->sct>2||o->fam>=.14f)for(int k=0;k<tdarray_length(o->pts);k++)if(!o->pts[k].dying){if(practice_in_world(g,o->pts[k].xx,o->pts[k].yy))practice_food_at(o->pts[k].xx,o->pts[k].yy,3+powf(practice_unit(),2.5f),2,practice_random()%9,0);break;}
  o->fam-=.16f*g->data.fmlts[GLM_MIN((int)(o->sct+o->fam),g->data.mscps-1)];
  if(o->fam<=0){if(o->sct==2){o->fam=0;practice_agents[i].boost=false;}else{o->fam+=.999999999f;local_body_shrink(g,o);}}
 }
}
static void practice_food_upkeep(game_data* g,snake* player,float dt){
 while(tdarray_length(g->data.foods)<PRACTICE_FOOD){float a=practice_unit()*PI2,r=sqrtf(practice_unit())*(PRACTICE_RADIUS-200);practice_food_at(g->data.grd+cosf(a)*r,g->data.grd+sinf(a)*r,2+powf(practice_unit(),2.5f)*14.5f,1,practice_random()%9,0);}
 // Food drops around the player would otherwise pile up along the way: retire some far away.
 for(int tries=0;tries<64&&tdarray_length(g->data.foods)>PRACTICE_FOOD_MAX-1000;tries++){int k=practice_random()%tdarray_length(g->data.foods);food* f=g->data.foods+k;if(!f->eaten&&fmaxf(fabsf(player->xx-f->xx),fabsf(player->yy-f->yy))>PRACTICE_VISION+400){g->data.foods[k]=g->data.foods[tdarray_length(g->data.foods)-1];tdarray_pop(g->data.foods);}}
 // The APK keeps about 150 pieces around the player, whatever the rest of the map has.
 practice_nearby_clock-=dt;
 if(practice_nearby_clock<=0){
  practice_nearby_clock=.2f;int nearby=0;
  for(int k=0;k<tdarray_length(g->data.foods);k++){float x=g->data.foods[k].xx-player->xx,y=g->data.foods[k].yy-player->yy;if(x*x+y*y<1250*1250&&!g->data.foods[k].eaten)nearby++;}
  for(int k=nearby;k<150&&k<nearby+30;k++){float a=practice_unit()*PI2,r=300+powf(practice_unit(),.3f)*950,x=player->xx+cosf(a)*r,y=player->yy+sinf(a)*r;if(practice_in_world(g,x,y))practice_food_at(x,y,2+powf(practice_unit(),2.5f)*14.5f,1,practice_random()%9,0);}
 }
}
// Slots freed by a kill fill up again a moment later, after the body has faded out.
static void practice_bot_upkeep(float dt){
 practice_bot_clock-=dt;if(practice_bot_clock>0)return;practice_bot_clock=.7f;
 for(int i=1,made=0;i<=practice_count&&made<8;i++)if(!practice_snakes[i]){practice_spawn_bot(i,false);made++;}
}
static int practice_rank_compare(const void* aa,const void* bb){const float* a=aa;const float* b=bb;return a[0]<b[0]?1:a[0]>b[0]?-1:(a[1]>b[1])-(a[1]<b[1]);}
// A real leaderboard: every living snake by the score its body is worth.
static void practice_board(game_data* g){
 float order[PRACTICE_MAX+1][2];int n=0;
 for(int i=0;i<=PRACTICE_MAX;i++){snake* o=practice_snakes[i];if(!o||o->dead)continue;order[n][0]=practice_native_score(g,o->sct,o->fam);order[n][1]=i;n++;}
 qsort(order,n,sizeof(order[0]),practice_rank_compare);
 memset(&g->data.lb,0,sizeof(g->data.lb));
 for(int k=0;k<n;k++){
  int i=(int)order[k][1];if(!i){g->data.rank=k+1;g->data.lb_pos=k+1;}
  if(k<NUM_LEADERBOARD_ENTRIES){snake* o=practice_snakes[i];g->data.lb.entries[k].score=(int)floorf(order[k][0]);g->data.lb.entries[k].cv=o->cv%9;snprintf(g->data.lb.entries[k].nickname,sizeof(g->data.lb.entries[k].nickname),"%s",o->nk);}
 }
 g->data.slither_count=practice_count+1;
}
static void practice_after_step(void){
 game_data* g=&sp_env->usr->gdata;float dt=fminf(.04f,fmaxf(0,g->data.vfr*.008f/1.3f));
 if(g->data.dead&&practice_death_remaining>0){
  practice_death_remaining=fmaxf(0,practice_death_remaining-dt);
  if(practice_death_remaining==0){PRACTICE_DEATH();g->closed=true;}
 }
 practice_reindex();snake* player=g->data.dead?&practice_death_anchor:practice_snakes[0];if(!player)return;
 for(int i=0;i<=PRACTICE_MAX;i++)practice_bounds(i);
 for(int i=0;i<=PRACTICE_MAX;i++){
  snake* o=practice_snakes[i];if(!o||o->dead||!practice_agents[i].stepped)continue;bool killed=false;int killer=-1;
  if(!practice_in_world(g,o->xx,o->yy))killed=true;
  float half=o->sc*14.5f,nose_x=o->xx+cosf(o->ang)*half,nose_y=o->yy+sinf(o->ang)*half;
  float from_x=practice_agents[i].has_tip?practice_agents[i].tip_x:nose_x+.01f,from_y=practice_agents[i].has_tip?practice_agents[i].tip_y:nose_y+.01f;
  for(int j=0;!killed&&j<=PRACTICE_MAX;j++){
   snake* other=practice_snakes[j];if(i==j||!other||other->dead)continue;
   float other_half=other->sc*14.5f,box=3.666f*(half+other_half)+hypotf(nose_x-from_x,nose_y-from_y);
   if(!practice_box_near(j,nose_x,nose_y,box))continue;
   // The APK's sweep: last tip to this tip, plus the other body's half width, against each segment.
   float to_x=nose_x+cosf(o->ang)*other_half,to_y=nose_y+sinf(o->ang)*other_half,reach=.975f*other_half;
   float px=practice_agents[j].has_tip?practice_agents[j].tip_x:other->xx,py=practice_agents[j].has_tip?practice_agents[j].tip_y:other->yy;
   for(int k=tdarray_length(other->pts);k>=0&&!killed;k--){
    float lx=px,ly=py;
    if(k==tdarray_length(other->pts)){px=other->xx;py=other->yy;}else{body_part* p=other->pts+k;if(p->dying)break;px=p->xx;py=p->yy;}
    if(practice_segments_cross(from_x,from_y,to_x,to_y,lx,ly,px,py)||hypotf(px-nose_x,py-nose_y)<reach){killed=true;killer=j;}
   }
  }
  practice_agents[i].tip_x=nose_x;practice_agents[i].tip_y=nose_y;practice_agents[i].has_tip=true;
  if(killed){
   practice_death_food(o);
   if(killer>=0){practice_agents[killer].kills++;if(killer==0)g->data.kills++;}
   if(i){uint8_t kill[]={'s',(500+i)>>8,(500+i)&255,1};got_packet(sp_env,kill,sizeof(kill));practice_reindex();}
   else{
    practice_death_anchor=(snake){.xx=o->xx,.yy=o->yy};
    o->dead=true;o->dead_amt=0;g->data.dead=true;practice_death_remaining=5;
   }continue;
  }
 }
 player=g->data.dead?&practice_death_anchor:practice_snakes[0];if(!player)return;
 practice_food_clock-=dt;
 if(practice_food_clock<=0){practice_food_clock=fmaxf(practice_food_clock+.025f,0);practice_eat(g);}
 practice_boost(g,dt);practice_food_upkeep(g,player,dt);practice_bot_upkeep(dt);
 practice_map_clock-=dt;
 if(practice_map_clock<=0){
  practice_map_clock=.25f;practice_board(g);g->data.mmsz=128;g->data.mmgad=true;memset(g->data.mm_data,0,sizeof(g->data.mm_data));
  for(int i=0;i<=PRACTICE_MAX;i++){snake* o=practice_snakes[i];if(!o)continue;for(int k=0;k<tdarray_length(o->pts);k+=2){int x=(int)((o->pts[k].xx-g->data.grd)/(PRACTICE_RADIUS*2)*128+64),y=(int)((o->pts[k].yy-g->data.grd)/(PRACTICE_RADIUS*2)*128+64);if(x>=0&&x<128&&y>=0&&y<128)g->data.mm_data[y*MAX_MINIMAP_SIZE+x]=255;}}
 }
 snake* me=g->data.dead?NULL:practice_snakes[0];
 if(me)g->data.score=(int)floorf(practice_native_score(g,me->sct,me->fam));
}
