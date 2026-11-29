#ifndef CLAN_MARKER_IMAGE_H
#define CLAN_MARKER_IMAGE_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../external/mongoose.h"
#include "../../../thermite/src/external/stb/stb_image_write.h"
typedef struct marker_png_buffer{unsigned char* data;size_t size;bool failed;}marker_png_buffer;
static void marker_png_append(void* context,void* bytes,int count){marker_png_buffer* out=context;if(out->failed||count<=0)return;unsigned char* next=realloc(out->data,out->size+count);if(!next){out->failed=true;return;}out->data=next;memcpy(out->data+out->size,bytes,count);out->size+=count;}
// Area-average the centered square, with premultiplied alpha to avoid dark fringes.
static char* marker_encode_image(const unsigned char* image,int width,int height,int side){
 if(!image||width<1||height<1||(side!=16&&side!=32))return NULL;
 unsigned char small[32*32*4];int crop=width<height?width:height,ox=(width-crop)/2,oy=(height-crop)/2;
 for(int y=0;y<side;y++)for(int x=0;x<side;x++){
  int x0=ox+x*crop/side,x1=ox+(x+1)*crop/side,y0=oy+y*crop/side,y1=oy+(y+1)*crop/side;
  if(x1<=x0)x1=x0+1;if(y1<=y0)y1=y0+1;uint64_t sums[4]={0};unsigned count=0;
  for(int py=y0;py<y1;py++)for(int px=x0;px<x1;px++){const unsigned char* p=image+4*((size_t)py*width+px);for(int c=0;c<3;c++)sums[c]+=(unsigned)p[c]*p[3];sums[3]+=p[3];count++;}
  unsigned char* p=small+4*(y*side+x);for(int c=0;c<3;c++)p[c]=sums[3]?(unsigned char)((sums[c]+sums[3]/2)/sums[3]):0;p[3]=(unsigned char)((sums[3]+count/2)/count);
 }
 marker_png_buffer out={0};bool okay=stbi_write_png_to_func(marker_png_append,&out,side,side,4,small,side*4)&&!out.failed;
 size_t cap=4*((out.size+2)/3)+1;char* encoded=okay?malloc(cap):NULL;if(encoded)mg_base64_encode(out.data,out.size,encoded,cap);free(out.data);return encoded;
}
#endif
