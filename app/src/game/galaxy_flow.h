#ifndef VLITHER_GALAXY_FLOW_H
#define VLITHER_GALAXY_FLOW_H
#include <math.h>
#include <string.h>
#include <limits.h>
// Conservative transport of cloud density and its colour mixture. World coordinates never get warped.
// The wrapping storage is tagged with absolute cell coordinates, so camera movement cannot alias old wakes.
#define GALAXY_FLOW_MAX 192
typedef struct { int x,y; float mass,ink,base,base_ink,vx,vy,next,next_ink; } galaxy_flow_cell;
typedef struct { int n,x0,y0; float cell; galaxy_flow_cell cells[GALAXY_FLOW_MAX*GALAXY_FLOW_MAX]; } galaxy_flow;
typedef void (*galaxy_flow_cloud)(void*,float,float,float*,float*);
static inline int galaxy_flow_resolution(int quality){const int sizes[]={64,96,128,160,192};return sizes[quality<1?0:quality>5?4:quality-1];}
static inline galaxy_flow_cell* galaxy_flow_at(galaxy_flow* f,int x,int y){int i=x%f->n,j=y%f->n;if(i<0)i+=f->n;if(j<0)j+=f->n;return &f->cells[j*f->n+i];}
static inline int galaxy_flow_inside(const galaxy_flow* f,int x,int y){return x>=f->x0&&y>=f->y0&&x<f->x0+f->n&&y<f->y0+f->n;}
static inline void galaxy_flow_reset(galaxy_flow* f){memset(f,0,sizeof(*f));}
static inline void galaxy_flow_prepare(galaxy_flow* f,int quality,float x,float y,float span,galaxy_flow_cloud cloud,void* context){
 const float spacing[]={100,72,52,36,24};int q=quality<1?1:quality>5?5:quality,n=galaxy_flow_resolution(q);float cell=spacing[q-1];
 while(cell*(n-4)<span)cell*=2; // quantised zoom levels avoid rebuilding on tiny camera/zoom changes
 if(f->n!=n||f->cell!=cell){f->n=n;f->cell=cell;for(int i=0;i<n*n;i++)f->cells[i].x=INT_MIN;}
 f->x0=(int)floorf(x/cell)-n/2;f->y0=(int)floorf(y/cell)-n/2;
 for(int j=f->y0;j<f->y0+n;j++)for(int i=f->x0;i<f->x0+n;i++){
  galaxy_flow_cell* c=galaxy_flow_at(f,i,j);if(c->x==i&&c->y==j)continue;
  float mass,mix;cloud(context,(i+.5f)*cell,(j+.5f)*cell,&mass,&mix);
  *c=(galaxy_flow_cell){.x=i,.y=j,.mass=mass,.ink=mass*mix,.base=mass,.base_ink=mass*mix};
 }
}
// Refresh a small strip of the procedural source each frame, rather than recalculating every cell's noise.
static inline void galaxy_flow_refresh(galaxy_flow* f,int strip,galaxy_flow_cloud cloud,void* context){
 int rows=(f->n+15)/16,start=(strip%16)*rows;
 for(int y=start;y<start+rows&&y<f->n;y++)for(int x=0;x<f->n;x++){galaxy_flow_cell* c=galaxy_flow_at(f,f->x0+x,f->y0+y);float mass,mix;cloud(context,(c->x+.5f)*f->cell,(c->y+.5f)*f->cell,&mass,&mix);c->mass=fmaxf(0,c->mass+mass-c->base);c->ink=fmaxf(0,c->ink+mass*mix-c->base_ink);c->base=mass;c->base_ink=mass*mix;}
}
// Rasterise capsules, including the head and the gaps between body samples. Quality controls spatial accuracy.
static inline void galaxy_flow_push(galaxy_flow* f,float ax,float ay,float bx,float by,float radius,float reach,float push,float clear,float swirl){
 float extent=radius+reach,ex=bx-ax,ey=by-ay,len2=ex*ex+ey*ey;
 int x0=(int)floorf((fminf(ax,bx)-extent)/f->cell),x1=(int)floorf((fmaxf(ax,bx)+extent)/f->cell),y0=(int)floorf((fminf(ay,by)-extent)/f->cell),y1=(int)floorf((fmaxf(ay,by)+extent)/f->cell);
 if(x0<f->x0)x0=f->x0;if(y0<f->y0)y0=f->y0;if(x1>=f->x0+f->n)x1=f->x0+f->n-1;if(y1>=f->y0+f->n)y1=f->y0+f->n-1;
 for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
  float cx=(x+.5f)*f->cell,cy=(y+.5f)*f->cell,t=len2>0?fmaxf(0,fminf(1,((cx-ax)*ex+(cy-ay)*ey)/len2)):0;
  float dx=cx-ax-t*ex,dy=cy-ay-t*ey,d=hypotf(dx,dy);if(d>=extent)continue;
  if(d<.001f){dx=len2>0?-ey:1;dy=len2>0?ex:0;d=hypotf(dx,dy);}float nx=dx/d,ny=dy/d;
  float fall=1-fmaxf(0,d-radius)/fmaxf(1,reach),speed=(push+.5f*clear)*extent*5*fall*fall;
  float vx=(nx-ny*swirl*.3f)*speed,vy=(ny+nx*swirl*.3f)*speed;galaxy_flow_cell* c=galaxy_flow_at(f,x,y);
  // Overlapping samples must not amplify the force according to snake length/sample density.
  if(vx*vx+vy*vy>c->vx*c->vx+c->vy*c->vy){c->vx=vx;c->vy=vy;}
 }
}
static inline void galaxy_flow_deposit(galaxy_flow* f,int x,int y,float mass,float ink){galaxy_flow_cell* c=galaxy_flow_at(f,x,y);c->next+=mass;c->next_ink+=ink;}
static inline void galaxy_flow_step(galaxy_flow* f,float dt,float settle){
 if(!f->n||!(dt>0))return;dt=fminf(dt,.2f);int steps=(int)ceilf(dt/.025f);float step=dt/steps,restore=settle>0?1-expf(-step/settle):0,drag=expf(-step*4);
 for(int k=0;k<steps;k++){
  for(int j=0;j<f->n*f->n;j++){f->cells[j].next=0;f->cells[j].next_ink=0;}
  for(int y=f->y0;y<f->y0+f->n;y++)for(int x=f->x0;x<f->x0+f->n;x++){
   galaxy_flow_cell* c=galaxy_flow_at(f,x,y);float ux=c->vx*step/f->cell,uy=c->vy*step/f->cell,total=fabsf(ux)+fabsf(uy);
   if(total>.8f){ux*=.8f/total;uy*=.8f/total;}int tx=x+(ux<0?-1:1),ty=y+(uy<0?-1:1);float mx=galaxy_flow_inside(f,tx,y)?fabsf(ux):0,my=galaxy_flow_inside(f,x,ty)?fabsf(uy):0;
   galaxy_flow_deposit(f,x,y,c->mass*(1-mx-my),c->ink*(1-mx-my));
   if(mx>0)galaxy_flow_deposit(f,tx,y,c->mass*mx,c->ink*mx);if(my>0)galaxy_flow_deposit(f,x,ty,c->mass*my,c->ink*my);
  }
  for(int j=0;j<f->n*f->n;j++){galaxy_flow_cell* c=&f->cells[j];c->mass=c->next+(c->base-c->next)*restore;c->ink=c->next_ink+(c->base_ink-c->next_ink)*restore;c->vx*=drag;c->vy*=drag;}
 }
}
static inline int galaxy_flow_sample(galaxy_flow* f,float x,float y,float* mass,float* mix){
 float gx=x/f->cell-.5f,gy=y/f->cell-.5f,u=gx-floorf(gx),v=gy-floorf(gy);int ix=(int)floorf(gx),iy=(int)floorf(gy);
 if(!galaxy_flow_inside(f,ix,iy)||!galaxy_flow_inside(f,ix+1,iy+1))return 0;
 float density=0,ink=0;for(int j=0;j<2;j++)for(int i=0;i<2;i++){const galaxy_flow_cell* c=galaxy_flow_at(f,ix+i,iy+j);float w=(i?u:1-u)*(j?v:1-v);density+=c->mass*w;ink+=c->ink*w;}
 *mass=density;*mix=density>.00001f?fmaxf(0,fminf(1,ink/density)):0;return 1;
}

// Preserve the procedural image's fine detail outside the wake. The coarse simulation transports density,
// not texture coordinates; reconstruct only its change from the cached source, with extra mass at the rim.
static inline int galaxy_flow_detail_sample(galaxy_flow* f,float x,float y,float* mass,float* mix){
 float gx=x/f->cell-.5f,gy=y/f->cell-.5f,u=gx-floorf(gx),v=gy-floorf(gy);int ix=(int)floorf(gx),iy=(int)floorf(gy);
 if(!galaxy_flow_inside(f,ix,iy)||!galaxy_flow_inside(f,ix+1,iy+1))return 0;
 float density=0,ink=0,base=0,base_ink=0;
 for(int j=0;j<2;j++)for(int i=0;i<2;i++){const galaxy_flow_cell* c=galaxy_flow_at(f,ix+i,iy+j);float w=(i?u:1-u)*(j?v:1-v);density+=c->mass*w;ink+=c->ink*w;base+=c->base*w;base_ink+=c->base_ink*w;}
 float shade=*mass,colour=shade*(*mix);
 if(density<base&&base>.00001f){float keep=density/base;shade*=keep;colour*=keep;}
 else{shade=fmaxf(0,shade+density-base);colour+=ink-base_ink;}
 *mass=shade;*mix=shade>.00001f?fmaxf(0,fminf(1,colour/shade)):0;return 1;
}

#endif
