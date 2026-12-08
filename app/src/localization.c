/*
 * File:   app/src/localization.c
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 */
#include "localization.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif
#define MAX_LANGUAGES 64
// More than default.lang has lines: a text past the last place is not loaded, and its ID is shown instead.
#define MAX_TEXTS 10240
#define TEXT_SIZE 2048
typedef struct locale_text {char id[96],english[TEXT_SIZE],translated[TEXT_SIZE],label[TEXT_SIZE+100];bool present;} locale_text;
static locale_text texts[MAX_TEXTS];
static language_info languages[MAX_LANGUAGES];
static size_t text_count,language_count;
static char locale_directory[512],preference_file[512],preferred[32],country_code[3],active[32];
static bool initialized;
static const char* skip_space(const char* s){while(*s==' '||*s=='\t')s++;return s;}
static bool identifier(const char* s){if(!*s)return false;for(;*s;s++)if(!isalnum((unsigned char)*s)&&*s!='_'&&*s!='-')return false;return true;}
static void decode(char* dst,size_t size,const char* src){size_t n=0;while(*src&&n+1<size){if(*src=='\\'){src++;if(!*src)break;dst[n++]=*src=='n'?'\n':*src=='r'?'\r':*src=='t'?'\t':*src;src++;}else dst[n++]=*src++;}dst[n]=0;}
// Hash index over texts[] (slot = index + 1). The old linear strcmp walked ~9000 entries 6 KB apart for every
// LocalizeText call, a few hundred times a frame in a game: a big share of a phone's frame time.
#define TEXT_SLOTS 32768
static unsigned short text_slots[TEXT_SLOTS];
static unsigned text_hash(const char* id){unsigned h=2166136261u;for(;*id;id++)h=(h^(unsigned char)*id)*16777619u;return h;}
static locale_text* find_text(const char* id){for(unsigned i=text_hash(id)&(TEXT_SLOTS-1);text_slots[i];i=(i+1)&(TEXT_SLOTS-1))if(!strcmp(texts[text_slots[i]-1].id,id))return &texts[text_slots[i]-1];return NULL;}
static locale_text* add_text(const char* id){
  locale_text* t=&texts[text_count++];snprintf(t->id,sizeof(t->id),"%s",id);
  unsigned i=text_hash(t->id)&(TEXT_SLOTS-1);while(text_slots[i])i=(i+1)&(TEXT_SLOTS-1);text_slots[i]=(unsigned short)text_count;return t;
}
/* Match complete printf conversion sequences, including * and length modifiers.
   This forbids %n, extra arguments and accidental changes in argument types. A % that starts no conversion
   ("200%:", "10%;", "40% of") is a plain percent sign in both, and is not compared: before, such a text was rejected in
   every translation, which then showed it as unknown_<ID>. */
static const char* next_conversion(const char* s,const char** start,bool* bad){
  for(*bad=false;;){while(*s&&*s!='%')s++;if(!*s){*start=NULL;return s;}
    const char* at=s++;if(*s=='%'){s++;continue;}
    // No text uses the space flag: "40% of", "10%. For" are percent signs before words.
    while(*s&&strchr("-+#0'123456789.*hljztL",*s))s++;
    if(*s=='n'){*bad=true;*start=at;return s;}
    if(*s&&strchr("diuoxXfFeEgGaAcsp",*s)){*start=at;return s+1;}
    s=at+1;}
}
static bool format_signature(const char* a,const char* b){
  for(;;){const char *aa,*bb;bool bad_a,bad_b;a=next_conversion(a,&aa,&bad_a);b=next_conversion(b,&bb,&bad_b);
    if(bad_a||bad_b)return false;if(!aa||!bb)return !aa&&!bb;
    if(a-aa!=b-bb||memcmp(aa,bb,(size_t)(a-aa)))return false;}
}
static bool same_placeholders(const char* a,const char* b){
  unsigned counts_a[16]={0},counts_b[16]={0};const char* ss[]={a,b};
  for(int j=0;j<2;j++)for(const char* s=ss[j];*s;s++)if(*s=='{'&&isdigit((unsigned char)s[1])){char* end;unsigned long n=strtoul(s+1,&end,10);if(*end!='}'||n>=16)return false;(j?counts_b:counts_a)[n]++;s=end;}
  return !memcmp(counts_a,counts_b,sizeof(counts_a));
}
static bool read_language(const char* path,language_info* info,bool load,bool base){
  FILE* f=fopen(path,"rb");if(!f)return false;char line[8192];bool section=false;unsigned line_no=0;
  while(fgets(line,sizeof(line),f)){line_no++;char* p=line;if(line_no==1&&(unsigned char)p[0]==0xef&&(unsigned char)p[1]==0xbb&&(unsigned char)p[2]==0xbf)p+=3;
    p=(char*)skip_space(p);p[strcspn(p,"\r\n")]=0;if(!*p||*p==';'||*p=='#')continue;
    if(*p=='['){section=!strcmp(p,"[Texts]");continue;}
    char* eq=strchr(p,'=');if(!eq)continue;*eq++=0;size_t k=strlen(p);while(k&&(p[k-1]==' '||p[k-1]=='\t'))p[--k]=0;
    if(!section){if(info){if(!strcmp(p,"Name"))decode(info->name,sizeof(info->name),eq);else if(!strcmp(p,"Code"))snprintf(info->code,sizeof(info->code),"%s",eq);else if(!strcmp(p,"Countries"))snprintf(info->countries,sizeof(info->countries),"%s",eq);}continue;}
    if(!load||!identifier(p)||strlen(p)>=sizeof(texts[0].id))continue;
    char decoded[TEXT_SIZE];decode(decoded,sizeof(decoded),eq);if(strlen(eq)>=TEXT_SIZE)continue;
    locale_text* t=find_text(p);if(base&&!t&&text_count<MAX_TEXTS)t=add_text(p);
    if(!t)continue;if(base){snprintf(t->english,sizeof(t->english),"%s",decoded);snprintf(t->translated,sizeof(t->translated),"%s",decoded);t->present=true;}
    else if(format_signature(t->english,decoded)&&same_placeholders(t->english,decoded)){snprintf(t->translated,sizeof(t->translated),"%s",decoded);t->present=true;}
    else fprintf(stderr,"Invalid localization placeholders: %s (%s)\n",p,path);
  }fclose(f);return true;
}
static void add_language(const char* filename){if(language_count==MAX_LANGUAGES)return;size_t n=strlen(filename);if(n<6||strcmp(filename+n-5,".lang")||strchr(filename,'/')||strchr(filename,'\\'))return;
  language_info info={0};char path[800];snprintf(path,sizeof(path),"%s/%s",locale_directory,filename);if(!read_language(path,&info,false,false)||!identifier(info.code)||!info.name[0])return;
  for(size_t i=0;i<language_count;i++)if(!strcmp(languages[i].code,info.code))return;
  snprintf(info.filename,sizeof(info.filename),"%s",filename);languages[language_count++]=info;
}
// The language the computer itself is shown in, as a tag like "pt-BR" or "es-ES" ("" when unknown): what
// Automatic goes by first. The country (the system's region) decides when no language file matches it.
static char ui_language[24];
static void detect_ui_language(void){
  ui_language[0]=0;
#ifdef _WIN32
  wchar_t name[LOCALE_NAME_MAX_LENGTH]={0};
  if(LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(),SORT_DEFAULT),name,LOCALE_NAME_MAX_LENGTH,0)>0)
    for(size_t i=0;i+1<sizeof(ui_language)&&name[i];i++){ui_language[i]=name[i]<128?(char)name[i]:'?';ui_language[i+1]=0;}
#else
  const char* value=getenv("LC_ALL");if(!value||!*value)value=getenv("LC_MESSAGES");if(!value||!*value)value=getenv("LANG");
  for(size_t i=0;value&&value[i]&&value[i]!='.'&&value[i]!='@'&&i+1<sizeof(ui_language);i++){ui_language[i]=value[i]=='_'?'-':value[i];ui_language[i+1]=0;}
#endif
}
// Whether two language tags are the same language: wholly ("pt-BR" and "pt-br"), or by their first part alone ("es-ES" and "es-CL").
static bool language_matches(const char* a,const char* b,bool whole){
  for(;;a++,b++){bool end_a=!*a||(!whole&&(*a=='-'||*a=='_')),end_b=!*b||(!whole&&(*b=='-'||*b=='_'));
    if(end_a||end_b)return end_a&&end_b;
    if(tolower((unsigned char)*a)!=tolower((unsigned char)(*b=='_'?'-':*b))&&!(*a=='_'&&*b=='-'))return false;}
}
static void detect_country(void){
#ifdef _WIN32
  char iso[16]={0};if(GetGeoInfoA(GetUserGeoID(GEOCLASS_NATION),GEO_ISO2,iso,sizeof(iso),0)>0){country_code[0]=(char)toupper((unsigned char)iso[0]);country_code[1]=(char)toupper((unsigned char)iso[1]);}
#else
  const char* value=getenv("LC_ALL");if(!value||!*value)value=getenv("LC_MESSAGES");if(!value||!*value)value=getenv("LANG");const char* p=value?strchr(value,'_'):NULL;if(p&&p[1]&&p[2]){country_code[0]=(char)toupper((unsigned char)p[1]);country_code[1]=(char)toupper((unsigned char)p[2]);}
#endif
}
static bool country_matches(const char* list){if(!country_code[0])return false;for(const char* p=list;*p;){while(*p==' '||*p==','||*p==';')p++;const char* end=p;while(*end&&*end!=','&&*end!=';'&&*end!=' ')end++;if(end-p==2&&toupper((unsigned char)p[0])==country_code[0]&&toupper((unsigned char)p[1])==country_code[1])return true;p=end;}return false;}
static void activate(void){
  // Automatic: the language the computer is shown in when there is a file for exactly it (pt-BR), else a file of
  // the same language from elsewhere (Spanish from Spain gets es-CL), else the file listing the system's country,
  // else English. It needs no account: it is settled before anything is drawn.
  size_t chosen=0;if(!strcmp(preferred,"auto")){
    for(size_t i=1;!chosen&&ui_language[0]&&i<language_count;i++)if(language_matches(ui_language,languages[i].code,true))chosen=i;
    for(size_t i=1;!chosen&&ui_language[0]&&i<language_count;i++)if(language_matches(ui_language,languages[i].code,false))chosen=i;
    for(size_t i=1;!chosen&&i<language_count;i++)if(country_matches(languages[i].countries))chosen=i;}
  else for(size_t i=0;i<language_count;i++)if(!strcmp(preferred,languages[i].code)){chosen=i;break;}
  snprintf(active,sizeof(active),"%s",language_count?languages[chosen].code:"en");
  for(size_t i=0;i<text_count;i++){texts[i].present=chosen==0;snprintf(texts[i].translated,sizeof(texts[i].translated),"%s",texts[i].english);}
  if(chosen){char path[800];snprintf(path,sizeof(path),"%s/%s",locale_directory,languages[chosen].filename);if(!read_language(path,NULL,true,false)){snprintf(active,sizeof(active),"en");for(size_t i=0;i<text_count;i++)texts[i].present=true;}}
  for(size_t i=0;i<text_count;i++){locale_text* t=&texts[i];if(!t->present)snprintf(t->translated,sizeof(t->translated),"unknown_%s",t->id);
    /* Never let a translation edit the widget's original stable identifier. */
    const char* split=strstr(t->translated,"##");size_t length=split?(size_t)(split-t->translated):strlen(t->translated);
    snprintf(t->label,sizeof(t->label),"%.*s###%s",(int)length,t->translated,t->id);
  }
}
void localization_init_from(const char* directory,const char* preference,const char* country){
  initialized=true;memset(texts,0,sizeof(texts));memset(text_slots,0,sizeof(text_slots));memset(languages,0,sizeof(languages));text_count=language_count=0;memset(country_code,0,sizeof(country_code));
  snprintf(locale_directory,sizeof(locale_directory),"%s",directory);snprintf(preference_file,sizeof(preference_file),"%s",preference?preference:"");snprintf(preferred,sizeof(preferred),"auto");
  // A country given by the caller (the tests do) is the whole answer; otherwise the computer is asked for both.
  ui_language[0]=0;
  if(country&&strlen(country)==2){country_code[0]=(char)toupper((unsigned char)country[0]);country_code[1]=(char)toupper((unsigned char)country[1]);}else{detect_country();detect_ui_language();}
  char path[800];snprintf(path,sizeof(path),"%s/default.lang",directory);language_info base={0};read_language(path,&base,true,true);if(!base.name[0])snprintf(base.name,sizeof(base.name),"English");if(!base.code[0])snprintf(base.code,sizeof(base.code),"en");snprintf(base.filename,sizeof(base.filename),"default.lang");languages[language_count++]=base;
#ifdef _WIN32
  WIN32_FIND_DATAA data;snprintf(path,sizeof(path),"%s/*.lang",directory);HANDLE h=FindFirstFileA(path,&data);if(h!=INVALID_HANDLE_VALUE){do{add_language(data.cFileName);}while(FindNextFileA(h,&data));FindClose(h);}
#else
  DIR* dir=opendir(directory);if(dir){struct dirent* e;while((e=readdir(dir)))add_language(e->d_name);closedir(dir);}
#endif
  FILE* f=preference_file[0]?fopen(preference_file,"r"):NULL;if(f){char code[64];if(fgets(code,sizeof(code),f)){code[strcspn(code,"\r\n")]=0;if(identifier(code)&&strlen(code)<sizeof(preferred))memcpy(preferred,code,strlen(code)+1);}fclose(f);}activate();
}
void localization_init(void){if(!initialized)localization_init_from("app/res/lang","app/res/config/language.cfg",NULL);}
size_t localization_language_count(void){localization_init();return language_count;}
const language_info* localization_language(size_t i){localization_init();return i<language_count?&languages[i]:NULL;}
const char* localization_preference(void){localization_init();return preferred;}
const char* localization_active_code(void){localization_init();return active;}
bool localization_select(const char* code){localization_init();bool valid=code&&!strcmp(code,"auto");for(size_t i=0;code&&i<language_count;i++)if(!strcmp(code,languages[i].code))valid=true;if(!valid)return false;
  if(preference_file[0]){FILE* f=fopen(preference_file,"w");if(!f)return false;bool ok=fprintf(f,"%s\n",code)>0;if(fclose(f))ok=false;if(!ok)return false;}
  snprintf(preferred,sizeof(preferred),"%s",code);activate();return true;
}
const char* LocalizeText(const char* id){localization_init();locale_text* t=find_text(id?id:"");if(t)return t->translated;
  /* A ring keeps separate unknown lookups usable in the same expression. */
  static char unknown[32][160];static unsigned index;char* out=unknown[index++%32];snprintf(out,160,"unknown_%s",id?id:"");return out;
}
const char* LocalizeLabel(const char* id){localization_init();locale_text* t=find_text(id?id:"");return t?t->label:LocalizeText(id);}
const char* LocalizeLegacyText(const char* english){localization_init();if(!english)return "";for(size_t i=0;i<text_count;i++)if(!strcmp(texts[i].english,english))return texts[i].translated;return english;}
const char* LocalizeStableID(const char* localized){localization_init();
  // Our own pointers sit inside texts[]: the entry is found from the address, no scan.
  const char* first=(const char*)texts;if(!localized||localized<first||localized>=(const char*)(texts+text_count))return localized;
  locale_text* t=&texts[(size_t)(localized-first)/sizeof(locale_text)];return localized==t->translated||localized==t->label?t->id:localized;}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <windows.h>
void LocalizeNativeText(const char* id,wchar_t* out,size_t count){if(!count)return;const char* text=LocalizeText(id);int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,NULL,0);if(size>0&&(size_t)size<=count)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,out,(int)count);else out[0]=0;}
#endif
void LocalizeServerText(char* out,size_t size,const char* id,const char* const* args,size_t count){if(!size)return;const char* s=LocalizeText(id);size_t n=0;
  while(*s&&n+1<size){if(*s=='{'&&isdigit((unsigned char)s[1])){char* end;unsigned long index=strtoul(s+1,&end,10);if(*end=='}'&&index<count){const char* a=args[index]?args[index]:"";while(*a&&n+1<size)out[n++]=*a++;s=end+1;continue;}}out[n++]=*s++;}out[n]=0;
}
