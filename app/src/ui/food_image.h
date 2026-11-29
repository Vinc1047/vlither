#ifndef FOOD_IMAGE_H
#define FOOD_IMAGE_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
// A bounded source copy is kept unchanged; every edit is resampled from it.
enum{FOOD_IMAGE_AUTO,FOOD_IMAGE_ALPHA,FOOD_IMAGE_BACKGROUND,FOOD_IMAGE_WAND};
typedef struct food_image {unsigned char* pixels;unsigned char* mask;int width,height;bool transparent;float background[3];} food_image;
typedef struct food_image_edit {float scale,rotation,stretch[2],offset[2],crop[4],sensitivity;int selector,seed_x,seed_y;bool inverse,seeded;} food_image_edit;
static inline food_image_edit food_image_defaults(void){return (food_image_edit){.scale=1,.stretch={1,1},.crop={0,0,1,1},.sensitivity=14};}
static inline void food_image_dispose(food_image* image){free(image->pixels);free(image->mask);memset(image,0,sizeof(*image));}
static inline bool food_image_set(food_image* image,const unsigned char* rgba,int width,int height){
 if(!rgba||width<1||height<1)return false;float reduction=fminf(1,512.f/fmaxf(width,height));int w=(int)fmaxf(1,roundf(width*reduction)),h=(int)fmaxf(1,roundf(height*reduction));
 food_image next={.width=w,.height=h};next.pixels=malloc((size_t)w*h*4);next.mask=malloc((size_t)w*h);if(!next.pixels||!next.mask){food_image_dispose(&next);return false;}
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){uint64_t sum[4]={0};int x0=x*width/w,x1=(x+1)*width/w,y0=y*height/h,y1=(y+1)*height/h;unsigned count=0;
  for(int sy=y0;sy<y1;sy++)for(int sx=x0;sx<x1;sx++){const unsigned char* p=rgba+4*((size_t)sy*width+sx);for(int c=0;c<3;c++)sum[c]+=(unsigned)p[c]*p[3];sum[3]+=p[3];count++;}
  unsigned char* p=next.pixels+4*(y*w+x);for(int c=0;c<3;c++)p[c]=sum[3]?(unsigned char)((sum[c]+sum[3]/2)/sum[3]):0;p[3]=(sum[3]+count/2)/count;if(p[3]<200)next.transparent=true;
 }
 int corners[]={0,w-1,(h-1)*w,h*w-1};for(int i=0;i<4;i++)for(int c=0;c<3;c++)next.background[c]+=next.pixels[4*corners[i]+c]/4.f;
 food_image_dispose(image);*image=next;return true;
}
static inline bool food_image_in_crop(const food_image* image,const food_image_edit* edit,int x,int y){return x>=0&&y>=0&&x<image->width&&y<image->height&&(x+.5f)/image->width>=edit->crop[0]&&(y+.5f)/image->height>=edit->crop[1]&&(x+.5f)/image->width<edit->crop[2]&&(y+.5f)/image->height<edit->crop[3];}
static inline float food_image_difference(const unsigned char* p,const float color[3]){float r=p[0]-color[0],g=p[1]-color[1],b=p[2]-color[2];return r*r+g*g+b*b;}
static inline bool food_image_mask(food_image* image,const food_image_edit* edit){
 if(!image->pixels||!image->mask)return false;int w=image->width,h=image->height;size_t count=(size_t)w*h;memset(image->mask,0,count);
 float tolerance=fmaxf(0,fminf(100,edit->sensitivity))*4.41673f,limit=tolerance*tolerance,reference[3];memcpy(reference,image->background,sizeof(reference));
 int sx=edit->seeded?edit->seed_x:w/2,sy=edit->seeded?edit->seed_y:h/2;if(sx<0)sx=0;if(sy<0)sy=0;if(sx>=w)sx=w-1;if(sy>=h)sy=h-1;
 if((edit->selector==FOOD_IMAGE_BACKGROUND&&edit->seeded)||edit->selector==FOOD_IMAGE_WAND)for(int c=0;c<3;c++)reference[c]=image->pixels[4*(sy*w+sx)+c];
 if(edit->selector==FOOD_IMAGE_WAND){
  int* queue=malloc(count*sizeof(*queue));if(!queue)return false;size_t head=0,tail=0;
  if(food_image_in_crop(image,edit,sx,sy)&&image->pixels[4*(sy*w+sx)+3]>=128){queue[tail++]=sy*w+sx;image->mask[sy*w+sx]=2;}
  while(head<tail){int at=queue[head++],x=at%w,y=at/w;int nx[]={x-1,x+1,x,x},ny[]={y,y,y-1,y+1};
   for(int i=0;i<4;i++){if(!food_image_in_crop(image,edit,nx[i],ny[i]))continue;int q=ny[i]*w+nx[i];if(image->mask[q])continue;const unsigned char* p=image->pixels+4*q;bool match=p[3]>=128&&food_image_difference(p,reference)<=limit;image->mask[q]=match?2:1;if(match)queue[tail++]=q;}
  }free(queue);for(size_t i=0;i<count;i++)image->mask[i]=image->mask[i]==2;
 }else{
  bool alpha=edit->selector==FOOD_IMAGE_ALPHA||(edit->selector==FOOD_IMAGE_AUTO&&image->transparent);
  for(size_t i=0;i<count;i++){const unsigned char* p=image->pixels+4*i;image->mask[i]=alpha?p[3]>=128:p[3]>=128&&food_image_difference(p,reference)>limit;}
 }
 if(edit->inverse)for(size_t i=0;i<count;i++)image->mask[i]=!image->mask[i];return true;
}
static inline void food_image_render(const food_image* image,const food_image_edit* edit,unsigned char* output,int side,unsigned char ink){
 memset(output,0,(size_t)side*side);if(!image->pixels||!image->mask)return;
 float cw=(edit->crop[2]-edit->crop[0])*image->width,ch=(edit->crop[3]-edit->crop[1])*image->height;if(cw<=0||ch<=0)return;
 float fit=side/fmaxf(cw,ch),zoom=fmaxf(.01f,edit->scale),xs=fmaxf(.01f,edit->stretch[0]),ys=fmaxf(.01f,edit->stretch[1]);float angle=edit->rotation*.01745329252f,c=cosf(angle),s=sinf(angle);
 float cx=(edit->crop[0]+edit->crop[2])*.5f*image->width,cy=(edit->crop[1]+edit->crop[3])*.5f*image->height;
 for(int y=0;y<side;y++)for(int x=0;x<side;x++){int filled=0;
  for(int sy=0;sy<3;sy++)for(int sx=0;sx<3;sx++){float dx=x+(sx+.5f)/3-side*(.5f+edit->offset[0]),dy=y+(sy+.5f)/3-side*(.5f+edit->offset[1]);int px=(int)floorf(cx+(c*dx+s*dy)/(fit*zoom*xs)),py=(int)floorf(cy+(-s*dx+c*dy)/(fit*zoom*ys));if(food_image_in_crop(image,edit,px,py)&&image->mask[py*image->width+px])filled++;}
  if(filled>=5)output[y*side+x]=ink;
 }
}
#endif
