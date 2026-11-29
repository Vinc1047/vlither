#ifndef VLITHER_WINDOWS_CURSOR_H
#define VLITHER_WINDOWS_CURSOR_H
#ifdef _WIN32
#include <windows.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../../thermite/src/external/stb/stb_image.h"
#include "ui/cursor_image.h"

// Read the actual Windows cursor, including its hotspot and transparency mask.
static uint8_t* windows_cursor_pixels(HCURSOR cursor,int* width,int* height,POINT* hot){
  ICONINFO icon={0};if(!cursor||!GetIconInfo(cursor,&icon))return NULL;
  BITMAP bitmap={0};GetObject(icon.hbmColor?icon.hbmColor:icon.hbmMask,sizeof(bitmap),&bitmap);
  int w=bitmap.bmWidth,h=icon.hbmColor?bitmap.bmHeight:bitmap.bmHeight/2;
  uint8_t* result=NULL;uint8_t* mask=NULL;HDC dc=CreateCompatibleDC(NULL);
  if(w<1||h<1||w>512||h>512||!dc)goto finish;
  // A monochrome cursor stores AND and XOR planes in one double-height
  // bitmap. Drawing it onto a black DIB loses its transparency and inversion.
  int mask_h=icon.hbmColor?h:h*2,stride=((w+31)/32)*4;
  struct {BITMAPINFOHEADER header;RGBQUAD palette[2];} mask_info={0};
  mask_info.header.biSize=sizeof(BITMAPINFOHEADER);mask_info.header.biWidth=w;mask_info.header.biHeight=-mask_h;mask_info.header.biPlanes=1;mask_info.header.biBitCount=1;mask_info.header.biCompression=BI_RGB;mask_info.header.biClrUsed=2;mask_info.palette[1]=(RGBQUAD){255,255,255,0};
  mask=calloc((size_t)stride,mask_h);
  if(!mask||!GetDIBits(dc,icon.hbmMask,0,mask_h,mask,(BITMAPINFO*)&mask_info,DIB_RGB_COLORS))goto finish;
  result=calloc((size_t)w*h,4);if(!result)goto finish;
  if(!icon.hbmColor){
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
      bool and_bit=(mask[y*stride+x/8]&(0x80>>(x%8)))!=0;
      bool xor_bit=(mask[(y+h)*stride+x/8]&(0x80>>(x%8)))!=0;
      uint8_t* p=result+((size_t)y*w+x)*4;
      // Inverting text-cursor pixels become visible foreground pixels;
      // AND=1/XOR=0 is transparent, not an opaque black rectangle.
      p[0]=p[1]=p[2]=xor_bit?255:0;p[3]=(!and_bit||xor_bit)?255:0;
    }
  }else{
    BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    if(!GetDIBits(dc,icon.hbmColor,0,h,result,&info,DIB_RGB_COLORS)){free(result);result=NULL;goto finish;}
    bool alpha=false;for(int i=0;i<w*h;i++)if(result[i*4+3]){alpha=true;break;}
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
      uint8_t* p=result+((size_t)y*w+x)*4;unsigned a=alpha?p[3]:(mask[y*stride+x/8]&(0x80>>(x%8)))?0:255;
      uint8_t blue=p[0];p[0]=a?(uint8_t)fmin(255,p[2]*255.0/a):0;p[1]=a?(uint8_t)fmin(255,p[1]*255.0/a):0;p[2]=a?(uint8_t)fmin(255,blue*255.0/a):0;p[3]=(uint8_t)a;
    }
  }
  *width=w;*height=h;hot->x=icon.xHotspot;hot->y=icon.yHotspot;
finish:
  free(mask);if(dc)DeleteDC(dc);if(icon.hbmColor)DeleteObject(icon.hbmColor);if(icon.hbmMask)DeleteObject(icon.hbmMask);return result;
}

// The GLFW filter also runs on WM_SETCURSOR, before the normal cursor is shown.
extern void vlither_glfw_set_cursor_filter(HCURSOR (*filter)(HWND,HCURSOR));
static struct {
  HWND window;bool tint,custom;float color[3];int kind,size,hot_x,hot_y;unsigned revision;
  uint8_t* image;int image_w,image_h;
  struct {HCURSOR source,final;} cache[32];int count;
} windows_cursor_state;

static HCURSOR windows_cursor_create(const uint8_t* pixels,int w,int h,POINT hot,bool tint,const float color[3]){
  HDC dc=CreateCompatibleDC(NULL);BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
  void* bits=NULL;HBITMAP image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,NULL,0),mask=CreateBitmap(w,h,1,1,NULL);HCURSOR cursor=NULL;
  if(image&&mask&&bits){
    for(int i=0;i<w*h;i++){const uint8_t* p=pixels+i*4;float light=fmaxf(p[0],fmaxf(p[1],p[2])),a=p[3]/255.f;uint8_t* b=(uint8_t*)bits+i*4;
      b[0]=(uint8_t)((tint?light*color[2]:p[2])*a);b[1]=(uint8_t)((tint?light*color[1]:p[1])*a);b[2]=(uint8_t)((tint?light*color[0]:p[0])*a);b[3]=p[3];}
    ICONINFO icon={.fIcon=FALSE,.xHotspot=hot.x,.yHotspot=hot.y,.hbmMask=mask,.hbmColor=image};cursor=CreateIconIndirect(&icon);
  }
  if(mask)DeleteObject(mask);if(image)DeleteObject(image);if(dc)DeleteDC(dc);return cursor;
}
static HCURSOR windows_cursor_system(int kind){const int ids[]={32512,32515,32649,32513};return LoadCursorW(NULL,MAKEINTRESOURCEW(ids[kind>=0&&kind<4?kind:0]));}
static HCURSOR windows_cursor_filter(HWND window,HCURSOR source){
  if(window!=windows_cursor_state.window||!source)return source;
  for(int i=0;i<windows_cursor_state.count;i++)if(source==windows_cursor_state.cache[i].source)return windows_cursor_state.cache[i].final;
  if(windows_cursor_state.count==32)return source;
  // Keep semantic cursors (text insertion, resizing and links) intact.
  bool replace=windows_cursor_state.custom&&source==windows_cursor_system(0);
  HCURSOR base=source;uint8_t* pixels=NULL;int w=0,h=0;POINT hot={0};
  if(replace&&windows_cursor_state.kind==4&&windows_cursor_state.image){pixels=windows_cursor_state.image;w=windows_cursor_state.image_w;h=windows_cursor_state.image_h;hot=(POINT){windows_cursor_state.hot_x,windows_cursor_state.hot_y};}
  else {if(replace){base=windows_cursor_system(windows_cursor_state.kind);}pixels=windows_cursor_pixels(base,&w,&h,&hot);}
  uint8_t* anchored=NULL;
  if(replace&&pixels){anchored=malloc((size_t)w*h*4);if(anchored){int hx=hot.x,hy=hot.y;cursor_image_anchor(pixels,w,h,&hx,&hy,anchored);hot=(POINT){hx,hy};}}
  HCURSOR final=pixels?windows_cursor_create(anchored?anchored:pixels,w,h,hot,windows_cursor_state.tint,windows_cursor_state.color):NULL;free(anchored);
  if(pixels!=windows_cursor_state.image)free(pixels);
  if(!final)return source;
  int i=windows_cursor_state.count++;windows_cursor_state.cache[i].source=source;windows_cursor_state.cache[i].final=final;return final;
}
static void windows_cursor_update(GLFWwindow* window,bool tint,const float color[3],bool custom,int kind,int size,int hot_x,int hot_y,unsigned revision){
  HWND handle=glfwGetWin32Window(window);
  bool changed=windows_cursor_state.window!=handle||windows_cursor_state.tint!=tint||memcmp(windows_cursor_state.color,color,12)||windows_cursor_state.custom!=custom||windows_cursor_state.kind!=kind||windows_cursor_state.size!=size||windows_cursor_state.hot_x!=hot_x||windows_cursor_state.hot_y!=hot_y||windows_cursor_state.revision!=revision;
  if(!changed)return;
  HCURSOR current=GetCursor(),source=current,old[32];int old_count=windows_cursor_state.count;
  for(int i=0;i<old_count;i++){old[i]=windows_cursor_state.cache[i].final;if(current==old[i])source=windows_cursor_state.cache[i].source;}
  windows_cursor_state.count=0;windows_cursor_state.window=handle;windows_cursor_state.tint=tint;windows_cursor_state.custom=custom;memcpy(windows_cursor_state.color,color,12);windows_cursor_state.kind=kind;windows_cursor_state.size=size;windows_cursor_state.hot_x=hot_x;windows_cursor_state.hot_y=hot_y;windows_cursor_state.revision=revision;
  stbi_image_free(windows_cursor_state.image);windows_cursor_state.image=NULL;
  if(custom&&kind==4){int channels,w,h;if(stbi_info("app/res/user/custom-cursor.png",&w,&h,&channels)&&w>=16&&h>=16&&w<=128&&h<=128)windows_cursor_state.image=stbi_load("app/res/user/custom-cursor.png",&windows_cursor_state.image_w,&windows_cursor_state.image_h,&channels,4);}
  vlither_glfw_set_cursor_filter(tint||custom?windows_cursor_filter:NULL);
  int mode=glfwGetInputMode(window,GLFW_CURSOR);
  if(glfwGetWindowAttrib(window,GLFW_HOVERED)&&(mode==GLFW_CURSOR_NORMAL||mode==GLFW_CURSOR_CAPTURED))SetCursor(tint||custom?windows_cursor_filter(handle,source):source);
  for(int i=0;i<old_count;i++)DestroyCursor(old[i]);
}

// pointer_always: the game's crosshair is kept out of the recording, so where the game hides the Windows cursor for
// it (a mode with the crosshair on, such as the Assist laser's) the player's normal pointer is drawn in its place.
static void windows_cursor_stamp(uint8_t* frame,int width,int height,GLFWwindow* window,bool pointer_always){
  if(!window)return;CURSORINFO cursor={.cbSize=sizeof(CURSORINFO)};
  if(!GetCursorInfo(&cursor))return;
  HWND handle=glfwGetWin32Window(window);
  if(!(cursor.flags&CURSOR_SHOWING)||!cursor.hCursor){
    if(!pointer_always)return;
    HCURSOR arrow=windows_cursor_system(0);cursor.hCursor=windows_cursor_state.window==handle?windows_cursor_filter(handle,arrow):arrow;
  }POINT pos=cursor.ptScreenPos;RECT rect;ScreenToClient(handle,&pos);GetClientRect(handle,&rect);
  if(!PtInRect(&rect,pos)||!glfwGetWindowAttrib(window,GLFW_HOVERED)||rect.right<1||rect.bottom<1)return;
  int w,h;POINT hot;uint8_t* pixels=windows_cursor_pixels(cursor.hCursor,&w,&h,&hot);if(!pixels)return;
  float sx=(float)width/rect.right,sy=(float)height/rect.bottom;
  int left=(int)floorf((pos.x-hot.x)*sx),top=(int)floorf((pos.y-hot.y)*sy),dw=(int)ceilf(w*sx),dh=(int)ceilf(h*sy);
  for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
    int dx=left+x,dy=top+y;if(dx<0||dy<0||dx>=width||dy>=height)continue;
    int px=(int)(x/sx),py=(int)(y/sy);if(px>=w)px=w-1;if(py>=h)py=h-1;
    uint8_t* src=pixels+((size_t)py*w+px)*4;uint8_t* dst=frame+((size_t)dy*width+dx)*4;
    unsigned a=src[3];for(int c=0;c<3;c++)dst[c]=(uint8_t)((src[c]*a+dst[c]*(255-a)+127)/255);
  }
  free(pixels);
}
#endif
#endif
