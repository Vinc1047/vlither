#ifndef SETTINGS_PATH_H
#define SETTINGS_PATH_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
// A settings path in player text, such as "Settings->Gameplay->All", "Settings > General" or
// "Settings,Gameplay,Food": drawn as a link that opens that settings page. The website's core.mjs settingsPathSpans
// follows the same rules (tests/settings_path_test.c and website/tests/core.test.mjs share the cases):
// - it starts with the word Settings (in any language of app/res/lang) at the start of a word;
// - then one or two names, each after a separator: ->, >, , or → with any spaces around it;
// - a name is a page (General, Gameplay, Normal Mode / Normal, Assist Mode / Assist, Hotkeys) or a kind of setting
//   of the page before it (General > Controls, Gameplay > Food, Gameplay > Assist > Boost). Right after Settings a
//   kind other than All stands for itself (Settings > Food is Gameplay > Food);
// - names are matched in any letter case, in English, Portuguese and Spanish (a path someone copied in their language
//   opens for everyone); the path ends after the last name that matched, and Settings alone is no path.
// Pages and kinds are settings.c's own numbers (PAGE_*, GENERAL_*, MODE_*). A language added to app/res/lang must
// add its names below and in core.mjs: settings_path_test.c checks every lang file is covered.
enum { SETTINGS_PATH_GENERAL, SETTINGS_PATH_NORMAL, SETTINGS_PATH_ASSIST, SETTINGS_PATH_HOTKEYS, SETTINGS_PATH_GAMEPLAY };
typedef struct settings_path { size_t start, end; int page, kind; } settings_path;
// type: 0 the word Settings, 1 a page, 2 a kind of General, 3 a kind of the gameplay modes. value: the page or kind.
typedef struct settings_path_name { const char* name; int type, value; } settings_path_name;
static const settings_path_name settings_path_names[] = {
  {"Settings",0,0},{"Opções",0,0},{"Ajustes",0,0},
  {"General",1,SETTINGS_PATH_GENERAL},{"Geral",1,SETTINGS_PATH_GENERAL},
  {"Gameplay",1,SETTINGS_PATH_GAMEPLAY},{"Jogabilidade",1,SETTINGS_PATH_GAMEPLAY},{"Jugabilidad",1,SETTINGS_PATH_GAMEPLAY},
  {"Normal Mode",1,SETTINGS_PATH_NORMAL},{"Modo Normal",1,SETTINGS_PATH_NORMAL},{"Normal",1,SETTINGS_PATH_NORMAL},
  {"Assist Mode",1,SETTINGS_PATH_ASSIST},{"Modo Assist",1,SETTINGS_PATH_ASSIST},{"Assist",1,SETTINGS_PATH_ASSIST},
  {"Hotkeys",1,SETTINGS_PATH_HOTKEYS},{"Atalhos",1,SETTINGS_PATH_HOTKEYS},{"Atajos",1,SETTINGS_PATH_HOTKEYS},
  {"All",2,0},{"Tudo",2,0},{"Todo",2,0},
  {"Language",2,1},{"Idioma",2,1},
  {"Interface",2,2},{"Interfaz",2,2},
  {"Display & Zoom",2,3},{"Tela e Zoom",2,3},{"Pantalla y Zoom",2,3},{"Zoom",2,3},
  {"Backgrounds",2,4},{"Background",2,4},{"Fundos",2,4},{"Fondos",2,4},
  {"Controls",2,5},{"Controles",2,5},
  {"Advanced",2,6},{"Avançado",2,6},{"Avanzado",2,6},
  {"Presets",2,7},{"Predefinições",2,7},{"Ajustes predefinidos",2,7},
  {"Social Theme",2,8},{"Tema Social",2,8},
  {"Singleplayer",2,9},{"Um jogador",2,9},{"Un jugador",2,9},
  {"All",3,0},{"Tudo",3,0},{"Todo",3,0},
  {"Display",3,1},{"Exibição",3,1},{"Visualización",3,1},
  {"Snake Render",3,2},{"Renderização da Cobra",3,2},{"Renderizado de la Serpiente",3,2},{"Render",3,2},
  {"Boost",3,3},{"Turbo",3,3},
  {"Food",3,4},{"Comida",3,4},
  {"Cosmetic Fun",3,5},{"Diversão Cosmética",3,5},{"Diversión Cosmética",3,5},{"Fun",3,5},
};
static inline bool settings_path_word_byte(unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c>=0x80;}
static inline unsigned char settings_path_lower(unsigned char c){return c>='A'&&c<='Z'?(unsigned char)(c+32):c;}
// Where name, matched at text[at], ends (a space in it matches any run of spaces), or 0.
static inline size_t settings_path_match(const char* text,size_t at,size_t length,const char* name){
  size_t i=at;
  for(const unsigned char* n=(const unsigned char*)name;*n;n++){
    if(*n==' '){if(i>=length||(text[i]!=' '&&text[i]!='\t'))return 0;while(i<length&&(text[i]==' '||text[i]=='\t'))i++;continue;}
    if(i>=length||settings_path_lower((unsigned char)text[i])!=settings_path_lower(*n))return 0;
    i++;
  }
  if(i<length&&settings_path_word_byte((unsigned char)text[i]))return 0;
  return i;
}
// The longest name of type matched at text[at] (its end, and its value), or 0.
static inline size_t settings_path_name_at(const char* text,size_t at,size_t length,int type,int* value){
  size_t best=0;
  for(size_t k=0;k<sizeof(settings_path_names)/sizeof(settings_path_names[0]);k++){
    if(settings_path_names[k].type!=type)continue;
    size_t end=settings_path_match(text,at,length,settings_path_names[k].name);
    if(end>best){best=end;*value=settings_path_names[k].value;}
  }
  return best;
}
// Past a separator (->, >, , or →, with spaces around it) at text[at], or 0.
static inline size_t settings_path_separator(const char* text,size_t at,size_t length){
  size_t i=at;while(i<length&&(text[i]==' '||text[i]=='\t'))i++;
  if(i+1<length&&text[i]=='-'&&text[i+1]=='>')i+=2;
  else if(i<length&&(text[i]=='>'||text[i]==','))i++;
  else if(i+2<length&&(unsigned char)text[i]==0xE2&&(unsigned char)text[i+1]==0x86&&(unsigned char)text[i+2]==0x92)i+=3;
  else return 0;
  while(i<length&&(text[i]==' '||text[i]=='\t'))i++;
  return i;
}
// The settings path starting at text[at], if one does.
static inline bool settings_path_at(const char* text,size_t at,size_t length,settings_path* path){
  if(at>=length||(at&&settings_path_word_byte((unsigned char)text[at-1])))return false;
  int value=0;size_t end=settings_path_name_at(text,at,length,0,&value);if(!end)return false;
  size_t next=settings_path_separator(text,end,length);if(!next)return false;
  int page=-1,kind=-1;size_t stop;
  if((stop=settings_path_name_at(text,next,length,1,&value))){page=value;end=stop;}
  else if((stop=settings_path_name_at(text,next,length,2,&value))&&value){page=SETTINGS_PATH_GENERAL;kind=value;end=stop;}
  else if((stop=settings_path_name_at(text,next,length,3,&value))&&value){page=SETTINGS_PATH_GAMEPLAY;kind=value;end=stop;}
  else return false;
  // At most two names more under a page: Gameplay > Assist > Boost.
  for(int depth=0;kind<0&&page!=SETTINGS_PATH_HOTKEYS&&depth<2;depth++){
    next=settings_path_separator(text,end,length);if(!next)break;
    if(page==SETTINGS_PATH_GAMEPLAY&&(stop=settings_path_name_at(text,next,length,1,&value))&&(value==SETTINGS_PATH_NORMAL||value==SETTINGS_PATH_ASSIST)){page=value;end=stop;continue;}
    if((stop=settings_path_name_at(text,next,length,page==SETTINGS_PATH_GENERAL?2:3,&value))){kind=value;end=stop;}
    break;
  }
  *path=(settings_path){at,end,page,kind};
  return true;
}
static inline bool settings_has_paths(const char* text){
  size_t n=strlen(text);settings_path path;
  for(size_t i=0;i<n;i++)if(settings_path_at(text,i,n,&path))return true;
  return false;
}
#endif
