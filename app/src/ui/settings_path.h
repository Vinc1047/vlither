/*
 * File:   app/src/ui/settings_path.h
 * Author: Vinc1047
 * Added:  2026-11-21
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - twin of website/public/core.mjs settingsPathAt; tests/settings_path_test.c and website/tests/core.test.mjs
 *    share the cases, change both
 *  - 2026-12-06 (C1): MyProfile paths: My Profile [> Settings] > page [> privacy option]
 */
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
// - My Profile (any language, the space optional), an optional Settings, then a page of the profile settings
//   (social_ui.c profile_settings_keys order) and under Privacy one of its options: MyProfile->Privacy->Show
//   Lifetime Statistics. Those set profile, with page the profile page and kind the option (-1 none).
// - a space in a name matches any run of spaces or none (ShowLifetimeStatistics, NormalMode).
// Pages and kinds are settings.c's own numbers (PAGE_*, GENERAL_*, MODE_*). A language added to app/res/lang must
// add its names below and in core.mjs: settings_path_test.c checks every lang file is covered.
enum { SETTINGS_PATH_GENERAL, SETTINGS_PATH_NORMAL, SETTINGS_PATH_ASSIST, SETTINGS_PATH_HOTKEYS, SETTINGS_PATH_GAMEPLAY };
typedef struct settings_path { size_t start, end; int page, kind; bool profile; } settings_path;
// type: 0 the word Settings, 1 a page, 2 a kind of General, 3 a kind of the gameplay modes, 4 the words My Profile,
// 5 a profile settings page, 6 a privacy option (its bit). value: the page or kind.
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
  {"My Profile",4,0},{"Meu Perfil",4,0},{"Mi Perfil",4,0},
  {"Account & security",5,0},{"Conta e segurança",5,0},{"Cuenta y seguridad",5,0},{"Account",5,0},{"Conta",5,0},{"Cuenta",5,0},
  {"Identity & links",5,1},{"Identidade e links",5,1},{"Identidad y enlaces",5,1},{"Identity",5,1},{"Identidade",5,1},{"Identidad",5,1},
  {"Region & language",5,2},{"Região e idioma",5,2},{"Región e idioma",5,2},{"Region",5,2},{"Região",5,2},{"Región",5,2},
  {"Privacy",5,3},{"Privacidade",5,3},{"Privacidad",5,3},
  {"Appearance",5,4},{"Aparência",5,4},{"Apariencia",5,4},
  {"Notifications",5,5},{"Notificações",5,5},{"Notificaciones",5,5},
  {"Rewards",5,6},{"Prêmios",5,6},{"Premios",5,6},
  {"Partner Program",5,7},{"Programa de Parceiros",5,7},{"Programa de Partners",5,7},
  {"Blocklist",5,8},{"Bloqueios",5,8},{"Bloqueados",5,8},
  {"Code Redemption",5,9},{"Resgatar Código",5,9},{"Canjear Código",5,9},
  {"Show online status",6,0},{"Mostrar status online",6,0},{"Mostrar estado de conexión",6,0},
  {"Show server",6,1},{"Mostrar servidor",6,1},
  {"Show current score",6,2},{"Mostrar pontos atuais",6,2},{"Mostrar puntaje actual",6,2},
  {"Show current kills",6,3},{"Mostrar abates atuais",6,3},{"Mostrar bajas actuales",6,3},
  {"Show lifetime statistics",6,4},{"Mostrar estatísticas totais",6,4},{"Mostrar estadísticas totales",6,4},
  {"Show clan memberships",6,5},{"Mostrar participação em clãs",6,5},{"Mostrar membresías de clan",6,5},
  {"Show session time",6,6},{"Mostrar tempo de sessão",6,6},{"Mostrar tiempo de sesión",6,6},
};
// The profile settings pages and privacy options settings_path_names must hold, by lang key (settings_path_test.c).
#define SETTINGS_PATH_PROFILE_PAGES 10
#define SETTINGS_PATH_PRIVACY_OPTIONS 7
static inline bool settings_path_word_byte(unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c>=0x80;}
static inline unsigned char settings_path_lower(unsigned char c){return c>='A'&&c<='Z'?(unsigned char)(c+32):c;}
// Where name, matched at text[at], ends (a space in it matches any run of spaces, or none), or 0.
static inline size_t settings_path_match(const char* text,size_t at,size_t length,const char* name){
  size_t i=at;
  for(const unsigned char* n=(const unsigned char*)name;*n;n++){
    if(*n==' '){while(i<length&&(text[i]==' '||text[i]=='\t'))i++;continue;}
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
  int value=0;size_t end=settings_path_name_at(text,at,length,4,&value);
  if(end){
    // My Profile [> Settings] > page [> privacy option]
    size_t next=settings_path_separator(text,end,length);if(!next)return false;
    size_t stop=settings_path_name_at(text,next,length,0,&value);
    if(stop&&(stop=settings_path_separator(text,stop,length)))next=stop;
    if(!(stop=settings_path_name_at(text,next,length,5,&value)))return false;
    int page=value,kind=-1;end=stop;
    if(page==3&&(next=settings_path_separator(text,end,length))&&(stop=settings_path_name_at(text,next,length,6,&value))){kind=value;end=stop;}
    *path=(settings_path){at,end,page,kind,true};
    return true;
  }
  end=settings_path_name_at(text,at,length,0,&value);if(!end)return false;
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
  *path=(settings_path){at,end,page,kind,false};
  return true;
}
static inline bool settings_has_paths(const char* text){
  size_t n=strlen(text);settings_path path;
  for(size_t i=0;i<n;i++)if(settings_path_at(text,i,n,&path))return true;
  return false;
}
#endif
