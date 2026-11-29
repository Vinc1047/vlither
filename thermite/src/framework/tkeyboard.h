#ifndef TKEYBOARD_H
#define TKEYBOARD_H

#include <stdio.h>
#include <stdbool.h>
// Mouse bindings occupy a separate persisted integer range from GLFW keys.
#define TKEY_MOUSE_BASE 512
#define TKEY_MOUSE_COUNT 8
#define TKEY_WHEEL_UP (TKEY_MOUSE_BASE+TKEY_MOUSE_COUNT)
#define TKEY_WHEEL_DOWN (TKEY_WHEEL_UP+1)
static inline bool tkeyboard_binding_scroll(int key){return key==TKEY_WHEEL_UP||key==TKEY_WHEEL_DOWN;}
static inline bool tkeyboard_binding_valid(int key){return (key>=32&&key<=348)||(key>=TKEY_MOUSE_BASE&&key<=TKEY_WHEEL_DOWN);}
static inline void tkeyboard_binding_name(int key,char* out,size_t size){
 if(key==TKEY_WHEEL_UP||key==TKEY_WHEEL_DOWN){snprintf(out,size,"Wheel %s",key==TKEY_WHEEL_UP?"Up":"Down");return;}
 if(key>=TKEY_MOUSE_BASE&&key<TKEY_MOUSE_BASE+TKEY_MOUSE_COUNT){if(key==TKEY_MOUSE_BASE)snprintf(out,size,"Left Mouse");else if(key==TKEY_MOUSE_BASE+1)snprintf(out,size,"Right Mouse");else if(key==TKEY_MOUSE_BASE+2)snprintf(out,size,"Scroll Click");else snprintf(out,size,"Mouse %d",key-TKEY_MOUSE_BASE+1);return;}
 if(key>=320&&key<=329){snprintf(out,size,"Num %d",key-320);return;}
 if(key>=290&&key<=314){snprintf(out,size,"F%d",key-289);return;}
 const char* name=NULL;switch(key){case 32:name="Space";break;case 256:name="Esc";break;case 257:name="Enter";break;case 258:name="Tab";break;case 259:name="Backspace";break;case 260:name="Insert";break;case 261:name="Delete";break;case 262:name="Right";break;case 263:name="Left";break;case 264:name="Down";break;case 265:name="Up";break;case 266:name="Page Up";break;case 267:name="Page Down";break;case 268:name="Home";break;case 269:name="End";break;case 280:name="Caps Lock";break;case 281:name="Scroll Lock";break;case 282:name="Num Lock";break;case 283:name="Print Screen";break;case 284:name="Pause";break;case 330:name="Num /";break;case 331:name="Num *";break;case 332:name="Num -";break;case 333:name="Num +";break;case 334:name="Num .";break;case 335:name="Num Enter";break;case 336:name="Num =";break;case 340:name="Left Shift";break;case 341:name="Left Ctrl";break;case 342:name="Left Alt";break;case 343:name="Left Super";break;case 344:name="Right Shift";break;case 345:name="Right Ctrl";break;case 346:name="Right Alt";break;case 347:name="Right Super";break;case 348:name="Menu";break;}
 if(name)snprintf(out,size,"%s",name);else if(key>=33&&key<=96)snprintf(out,size,"%c",key);else snprintf(out,size,"—");
}

typedef struct twindow twindow;

static inline void tkeyboard_format_key(char* out,size_t size,const char* format,int key){
 char fmt[256],name[32];tkeyboard_binding_name(key,name,sizeof(name));snprintf(fmt,sizeof(fmt),"%s",format);for(size_t i=0;fmt[i]&&fmt[i+1];i++)if(fmt[i]=='%'&&fmt[i+1]=='c'){fmt[i+1]='s';break;}snprintf(out,size,fmt,name);
}
typedef struct tkeyboard {
  int* keys_pressed;
  int* keys_released;
  char char_pressed;
} tkeyboard;

tkeyboard* tkeyboard_create(twindow* window);
void tkeyboard_update(tkeyboard* keyboard);
int tkeyboard_key_pressed(tkeyboard* keyboard, int key);
int tkeyboard_key_released(tkeyboard* keyboard, int key);
void tkeyboard_destroy(tkeyboard* keyboard);

#endif
