#ifndef VLITHER_CLIP_PRIVACY_H
#define VLITHER_CLIP_PRIVACY_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define CLIP_PRIVACY_RECTS 64
// Rectangles are normalized to the captured viewport. Each JPEG carries its own
// APP15 metadata, so trimming/reordering AVI frames keeps the right mask.
typedef struct clip_privacy {unsigned count;float rects[CLIP_PRIVACY_RECTS][4];} clip_privacy;
static uint8_t* clip_privacy_jpeg(uint8_t* jpeg,size_t* length,const clip_privacy* privacy){
 if(!jpeg||*length<2||jpeg[0]!=255||jpeg[1]!=216)return jpeg;
 bool overflow=privacy->count>CLIP_PRIVACY_RECTS;unsigned count=overflow?0:privacy->count;
 size_t payload=8+count*8,extra=payload+4;if(*length>SIZE_MAX-extra)return jpeg;
 uint8_t* out=malloc(*length+extra);if(!out){free(jpeg);*length=0;return NULL;}
 memcpy(out,jpeg,2);out[2]=255;out[3]=239;out[4]=(uint8_t)((payload+2)>>8);out[5]=(uint8_t)(payload+2);memcpy(out+6,"VLPRIV1",7);out[13]=overflow?255:(uint8_t)count;
 for(unsigned i=0;i<count;i++)for(int k=0;k<4;k++){float v=privacy->rects[i][k];if(!isfinite(v))v=0;unsigned n=(unsigned)(fminf(1,fmaxf(0,v))*65535.f);out[14+i*8+k*2]=(uint8_t)(n>>8);out[15+i*8+k*2]=(uint8_t)n;}
 memcpy(out+2+extra,jpeg+2,*length-2);free(jpeg);*length+=extra;return out;
}
static void clip_privacy_black(uint8_t* pixels,int w,int h,float left,float top,float right,float bottom){
 int x0=(int)floorf(left*w)-3,y0=(int)floorf(top*h)-3,x1=(int)ceilf(right*w)+3,y1=(int)ceilf(bottom*h)+3;
 if(x0<0)x0=0;if(y0<0)y0=0;if(x1>w)x1=w;if(y1>h)y1=h;
 for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){uint8_t* p=pixels+((size_t)y*w+x)*4;p[0]=p[1]=p[2]=0;p[3]=255;}
}
static bool clip_privacy_mask(uint8_t* pixels,int w,int h,const uint8_t* jpeg,size_t length){
 if(!pixels||w<1||h<1)return false;
 bool known=length>=14&&jpeg[0]==255&&jpeg[1]==216&&jpeg[2]==255&&jpeg[3]==239&&!memcmp(jpeg+6,"VLPRIV1",7);
 if(known){unsigned count=jpeg[13];size_t segment=((size_t)jpeg[4]<<8)|jpeg[5];known=count<=CLIP_PRIVACY_RECTS&&segment==10+count*8&&length>=14+count*8;
  if(known){for(unsigned i=0;i<count;i++){float r[4];for(int k=0;k<4;k++)r[k]=(float)(((unsigned)jpeg[14+i*8+k*2]<<8)|jpeg[15+i*8+k*2])/65535.f;if(r[2]<r[0]||r[3]<r[1]){known=false;break;}clip_privacy_black(pixels,w,h,r[0],r[1],r[2],r[3]);}if(known)return true;}
 }
 // Older clips lack per-frame identity coordinates: hide both HUD identity
 // areas, including the entire leaderboard and the player's top-10+ line.
 clip_privacy_black(pixels,w,h,0,0,.40f,.09f);
 clip_privacy_black(pixels,w,h,.60f,0,1,.48f);
 return false;
}
#endif
