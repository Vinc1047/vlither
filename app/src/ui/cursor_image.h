#ifndef VLITHER_CURSOR_IMAGE_H
#define VLITHER_CURSOR_IMAGE_H
#include <stdint.h>
#include <stddef.h>
#include <math.h>
// Fit the original image into a transparent square; crop only masks pixels,
// keeping their positions and scale unchanged. Interpolate in
// premultiplied alpha so transparent source pixels do not leave dark fringes.
static void cursor_image_render(const uint8_t* source,int w,int h,const float crop[4],float degrees,int flip_x,int flip_y,int size,uint32_t* out){
 float left=crop[0]*w,top=crop[1]*h,cw=(crop[2]-crop[0])*w,ch=(crop[3]-crop[1])*h;
 float angle=degrees*.01745329252f,cs=cosf(angle),sn=sinf(angle),extent=fmaxf(fabsf(cs)*w+fabsf(sn)*h,fabsf(sn)*w+fabsf(cs)*h);
 for(int y=0;y<size;y++)for(int x=0;x<size;x++){
  float dx=((x+.5f)/size-.5f)*extent,dy=((y+.5f)/size-.5f)*extent;
  float sx=cs*dx+sn*dy,sy=-sn*dx+cs*dy;if(flip_x)sx=-sx;if(flip_y)sy=-sy;
  sx+=w*.5f;sy+=h*.5f;
  if(sx<left||sy<top||sx>=left+cw||sy>=top+ch){out[y*size+x]=0;continue;}
  sx-=.5f;sy-=.5f;int ix=(int)floorf(sx),iy=(int)floorf(sy);float fx=sx-ix,fy=sy-iy,alpha=0,rgb[3]={0};
  for(int j=0;j<2;j++)for(int i=0;i<2;i++){
   int px=ix+i,py=iy+j;if(px<0)px=0;if(px>=w)px=w-1;if(py<0)py=0;if(py>=h)py=h-1;
   const uint8_t* p=source+((size_t)py*w+px)*4;float weight=(i?fx:1-fx)*(j?fy:1-fy),a=p[3]*weight;
   alpha+=a;for(int c=0;c<3;c++)rgb[c]+=p[c]*a;
  }
  uint32_t pixel=(uint32_t)fminf(255,roundf(alpha))<<24;
  if(alpha>0)for(int c=0;c<3;c++)pixel|=(uint32_t)fminf(255,roundf(rgb[c]/alpha))<<(8*c);
  out[y*size+x]=pixel;
 }
}
// Runtime-only: move visible pixels to the top-left, translating the hotspot
// with them. The editor's pixels and saved image are never modified.
static int cursor_image_anchor(const uint8_t* source,int w,int h,int* hot_x,int* hot_y,uint8_t* out){
 int left=w,top=h;for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(source[((size_t)y*w+x)*4+3]){if(x<left)left=x;if(y<top)top=y;}
 if(left==w){left=top=0;}
 for(int y=0;y<h;y++)for(int x=0;x<w;x++)for(int c=0;c<4;c++)out[((size_t)y*w+x)*4+c]=(x+left<w&&y+top<h)?source[((size_t)(y+top)*w+x+left)*4+c]:0;
 *hot_x=*hot_x>left?*hot_x-left:0;*hot_y=*hot_y>top?*hot_y-top:0;
 if(*hot_x>=w)*hot_x=w-1;if(*hot_y>=h)*hot_y=h-1;
 return left||top;
}
#endif
