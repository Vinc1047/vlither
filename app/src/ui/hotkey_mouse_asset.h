#ifndef HOTKEY_MOUSE_ASSET_H
#define HOTKEY_MOUSE_ASSET_H
#include <limits.h>
#include <external/stb/stb_image.h>
#ifdef _WIN32
#include <windows.h>
#endif
// Keep the mouse usable when an older installation has not received the new PNG.
static inline unsigned char* hotkey_mouse_pixels(const char* path,int* width,int* height){
 int channels;
 unsigned char* pixels=stbi_load(path,width,height,&channels,4);
#ifdef _WIN32
 if(!pixels){
  HMODULE module=GetModuleHandleW(NULL);
  HRSRC resource=FindResourceA(module,"HOTKEY_MOUSE",RT_RCDATA);
  DWORD length=resource?SizeofResource(module,resource):0;
  HGLOBAL data=resource?LoadResource(module,resource):NULL;
  const unsigned char* bytes=data?LockResource(data):NULL;
  if(bytes&&length&&length<=INT_MAX)pixels=stbi_load_from_memory(bytes,(int)length,width,height,&channels,4);
 }
#endif
 return pixels;
}
#endif
