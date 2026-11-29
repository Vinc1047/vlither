#ifndef STEERING_ADJUSTMENT_H
#define STEERING_ADJUSTMENT_H
#include <math.h>
#include <stdbool.h>
// World-space capsules preserve the spaces between body samples.
typedef struct {float ax,ay,bx,by,r;} steering_body;
typedef struct {float x,y,heading,speed,turn_rate,radius,wanted,previous,horizon,margin,max_angle,smoothing;} steering_query;
typedef struct {float angle,clearance,collision_time,cost;bool safe;} steering_path;
static inline float steering_wrap(float a){return remainderf(a,6.28318530718f);}
static inline float steering_point_segment(float x,float y,float ax,float ay,float bx,float by){float dx=bx-ax,dy=by-ay,d=dx*dx+dy*dy,t=d>0?((x-ax)*dx+(y-ay)*dy)/d:0;t=fmaxf(0,fminf(1,t));return hypotf(x-ax-t*dx,y-ay-t*dy);}
static inline float steering_cross(float ax,float ay,float bx,float by){return ax*by-ay*bx;}
static inline float steering_segments(float ax,float ay,float bx,float by,const steering_body* o){
 float dx=bx-ax,dy=by-ay,ex=o->bx-o->ax,ey=o->by-o->ay,den=steering_cross(dx,dy,ex,ey);
 if(fabsf(den)>1e-6f){float t=steering_cross(o->ax-ax,o->ay-ay,ex,ey)/den,u=steering_cross(o->ax-ax,o->ay-ay,dx,dy)/den;if(t>=0&&t<=1&&u>=0&&u<=1)return 0;}
 return fminf(fminf(steering_point_segment(ax,ay,o->ax,o->ay,o->bx,o->by),steering_point_segment(bx,by,o->ax,o->ay,o->bx,o->by)),fminf(steering_point_segment(o->ax,o->ay,ax,ay,bx,by),steering_point_segment(o->bx,o->by,ax,ay,bx,by)));
}
static inline steering_path steering_evaluate(const steering_query* q,const steering_body* bodies,int count,float angle){
 steering_path out={.angle=angle,.clearance=1e6f,.collision_time=q->horizon,.safe=true};float x=q->x,y=q->y,a=q->heading,dt=q->horizon/24;
 for(int step=0;step<24;step++){float turn=steering_wrap(angle-a),limit=q->turn_rate*dt;a+=fmaxf(-limit,fminf(limit,turn));float nx=x+cosf(a)*q->speed*dt,ny=y+sinf(a)*q->speed*dt;
  for(int i=0;i<count;i++){const steering_body* o=bodies+i;float pad=q->radius+o->r+q->margin;
   float gx=fmaxf(0,fmaxf(fminf(o->ax,o->bx)-fmaxf(x,nx),fminf(x,nx)-fmaxf(o->ax,o->bx))),gy=fmaxf(0,fmaxf(fminf(o->ay,o->by)-fmaxf(y,ny),fminf(y,ny)-fmaxf(o->ay,o->by)));
   if(gx*gx+gy*gy>pad*pad)continue;
   float c=steering_segments(x,y,nx,ny,o)-q->radius-o->r;out.clearance=fminf(out.clearance,c);if(c<0&&out.safe){out.safe=false;out.collision_time=step*dt;}}
  if(!out.safe)break;
  x=nx;y=ny;
 }
 float deviation=steering_wrap(angle-q->wanted),change=steering_wrap(angle-q->previous),padding=fmaxf(0,q->margin-out.clearance)/fmaxf(1,q->margin);
 out.cost=deviation*deviation+q->smoothing*change*change+.35f*padding*padding;
 return out;
}
static inline bool steering_better(steering_path a,steering_path b){if(a.safe!=b.safe)return a.safe;if(!a.safe&&fabsf(a.collision_time-b.collision_time)>.001f)return a.collision_time>b.collision_time;if(!a.safe&&fabsf(a.clearance-b.clearance)>.1f)return a.clearance>b.clearance;return a.cost<b.cost;}
static inline steering_path steering_plan(const steering_query* q,const steering_body* bodies,int count){
 steering_path direct=steering_evaluate(q,bodies,count,q->wanted),best=direct;
 if(!count||(direct.safe&&direct.clearance>=q->margin))return best;
 // Coarse search followed by quarter-degree refinement, always testing the actual turning arc.
 for(int i=-40;i<=40;i++){float a=q->wanted+q->max_angle*i/40;steering_path path=steering_evaluate(q,bodies,count,a);if(steering_better(path,best))best=path;}
 float center=best.angle;for(int i=-12;i<=12;i++){float a=center+i*.00436332313f;if(fabsf(steering_wrap(a-q->wanted))>q->max_angle)continue;steering_path path=steering_evaluate(q,bodies,count,a);if(steering_better(path,best))best=path;}
 return best;
}
#endif
