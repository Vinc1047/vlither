/*
 * File:   app/src/ui/path_suggest_ui.inc
 * Author: Vinc1047
 * Added:  2026-12-06
 * Last Edited by: Vinc1047 [2026-12-07]
 *
 * Notes:
 *  - included by social_ui.c before the mention picker (NEXT_FEATURE_SET_4.md C2): typing Settings-> or MyProfile->
 *    in a chat lists the pages, then their kinds / privacy options, like @mentions do players
 *  - names come from settings_path.h, so a pick always parses back into the same link; the website twin is
 *    pathSuggestions in website/public/core.mjs
 */

// What a list offers: 0 Settings' pages, 1 General's kinds, 2 Gameplay's modes and kinds, 3 a mode's kinds,
// 4 the profile settings pages, 5 the privacy options.
typedef struct path_suggestion { const char* key; int list; bool deeper; } path_suggestion;
static const path_suggestion path_suggestions[]={
  {"TEXT_SETTINGS_NAV_GENERAL",0,true},{"TEXT_SETTINGS_NAV_GAMEPLAY",0,true},{"TEXT_SETTINGS_MODE_NORMAL",0,true},{"TEXT_SETTINGS_MODE_ASSIST",0,true},{"TEXT_SETTINGS_NAV_HOTKEYS",0,false},
  {"TEXT_SETTINGS_KIND_ALL",1,false},{"TEXT_SETTINGS_KIND_LANGUAGE",1,false},{"TEXT_SETTINGS_KIND_INTERFACE",1,false},{"TEXT_SETTINGS_KIND_DISPLAY_ZOOM",1,false},{"TEXT_SETTINGS_KIND_BACKGROUNDS",1,false},
  {"TEXT_SETTINGS_KIND_CONTROLS",1,false},{"TEXT_SETTINGS_KIND_ADVANCED",1,false},{"TEXT_SETTINGS_KIND_PRESETS",1,false},{"TEXT_SOCIAL_THEME",1,false},{"TEXT_PLAY_SINGLEPLAYER",1,false},
  {"TEXT_SETTINGS_MODE_NORMAL",2,true},{"TEXT_SETTINGS_MODE_ASSIST",2,true},
  {"TEXT_SETTINGS_KIND_ALL",2,false},{"TEXT_SETTINGS_KIND_DISPLAY",2,false},{"TEXT_SETTINGS_KIND_RENDER",2,false},{"TEXT_SETTINGS_KIND_BOOST",2,false},{"TEXT_SETTINGS_KIND_FOOD",2,false},{"TEXT_COSMETIC_FUN",2,false},
  {"TEXT_SETTINGS_KIND_ALL",3,false},{"TEXT_SETTINGS_KIND_DISPLAY",3,false},{"TEXT_SETTINGS_KIND_RENDER",3,false},{"TEXT_SETTINGS_KIND_BOOST",3,false},{"TEXT_SETTINGS_KIND_FOOD",3,false},{"TEXT_COSMETIC_FUN",3,false},
  {"TEXT_PROFILE_ACCOUNT_SECURITY",4,false},{"TEXT_PROFILE_IDENTITY_LINKS",4,false},{"TEXT_PROFILE_REGION_LANGUAGE",4,false},{"TEXT_PRIVACY_54A57C31",4,true},{"TEXT_APPEARANCE",4,false},
  {"TEXT_NOTIFICATION_PREFERENCES",4,false},{"TEXT_REWARDS",4,false},{"TEXT_PARTNER_PROGRAM",4,false},{"TEXT_BLOCKLIST",4,false},{"TEXT_CODE_REDEMPTION",4,false},
  {"TEXT_SHOW_ONLINE_STATUS_7F94FC60",5,false},{"TEXT_SHOW_SERVER_32EFF24B",5,false},{"TEXT_SHOW_CURRENT_SCORE_CA7A5210",5,false},{"TEXT_SHOW_CURRENT_KILLS_F7AE089D",5,false},
  {"TEXT_SHOW_LIFETIME_STATISTICS_A62445B8",5,false},{"TEXT_SHOW_CLAN_MEMBERSHIPS_2ADE757A",5,false},{"TEXT_SHOW_SESSION_TIME_D5F59216",5,false},
};
#define PATH_SUGGESTIONS ((int)(sizeof(path_suggestions)/sizeof(path_suggestions[0])))

// A suggestion's name as shown and inserted: its text without a leading icon or a trailing colon.
static void path_suggestion_name(int i,char* out,size_t size){
  const char* v=LocalizeText(path_suggestions[i].key);
  if((unsigned char)v[0]==0xEE||((unsigned char)v[0]==0xEF&&(unsigned char)v[1]<0xA4))v+=3;
  while(*v==' ')v++;
  snprintf(out,size,"%s",v);size_t n=strlen(out);while(n&&(out[n-1]==':'||out[n-1]==' '))out[--n]=0;
}
// query is a start of name, letter case and spaces aside.
static bool path_prefix(const char* name,const char* query){
  for(;;){while(*query==' ')query++;while(*name==' ')name++;if(!*query)return true;if(!*name||tolower((unsigned char)*name)!=tolower((unsigned char)*query))return false;name++;query++;}
}
static int path_matches(int list,const char* query,short* items,int capacity){
  int n=0;
  for(int i=0;i<PATH_SUGGESTIONS&&n<capacity;i++){if(path_suggestions[i].list!=list)continue;char name[64];path_suggestion_name(i,name,sizeof(name));if(path_prefix(name,query))items[n++]=(short)i;}
  return n;
}
// The list a path typed so far leads to, from text[at] (after its first separator) up to cursor; -1 when it ends.
static int path_walk(const char* text,size_t* at,size_t cursor,int list){
  for(;;){
    int value=0;size_t stop=0;int next=-1;
    if(list==0){if((stop=settings_path_name_at(text,*at,cursor,1,&value)))next=value==SETTINGS_PATH_GENERAL?1:value==SETTINGS_PATH_GAMEPLAY?2:value==SETTINGS_PATH_HOTKEYS?-1:3;}
    else if(list==2){if((stop=settings_path_name_at(text,*at,cursor,1,&value))&&(value==SETTINGS_PATH_NORMAL||value==SETTINGS_PATH_ASSIST))next=3;else stop=0;}
    else if(list==4){if((stop=settings_path_name_at(text,*at,cursor,5,&value)))next=value==3?5:-1;}
    if(!stop)return list;
    size_t after=settings_path_separator(text,stop,cursor);
    if(!after)return list;
    if(next<0)return -1;
    *at=after;list=next;
  }
}
// The path being typed just before the cursor: where its last name starts, the list it picks from and what of the
// name is typed. The furthest root whose typed name still matches something wins, so My Profile > Settings > is a
// profile path and a path earlier in the text does not hide one typed after it.
static bool path_query_token(const char* input,int cursor,int* start,int* list,char* query,size_t capacity){
  int length=(int)strlen(input);if(cursor<=0||cursor>length||isspace((unsigned char)input[cursor-1]))return false;
  for(int p=cursor>160?cursor-160:0;p<cursor;p++){
    if(p&&settings_path_word_byte((unsigned char)input[p-1]))continue;
    int value=0,at_list;size_t end=settings_path_name_at(input,(size_t)p,(size_t)cursor,4,&value);
    if(end)at_list=4;else if((end=settings_path_name_at(input,(size_t)p,(size_t)cursor,0,&value)))at_list=0;else continue;
    size_t next=settings_path_separator(input,end,(size_t)cursor);if(!next)continue;
    // My Profile > Settings > ...
    if(at_list==4){size_t stop=settings_path_name_at(input,next,(size_t)cursor,0,&value);if(stop){size_t after=settings_path_separator(input,stop,(size_t)cursor);if(after)next=after;}}
    int found=path_walk(input,&next,(size_t)cursor,at_list);if(found<0)continue;
    size_t n=(size_t)cursor-next;if(n>=capacity||n>40)continue;
    // A space ends the suggestions, like it does for @mentions and :emojis.
    bool clean=true;for(size_t i=next;i<(size_t)cursor;i++)if(input[i]=='>'||input[i]==','||isspace((unsigned char)input[i])||((unsigned char)input[i]==0xE2&&i+2<(size_t)cursor&&(unsigned char)input[i+1]==0x86))clean=false;
    if(!clean)continue;
    char typed[64];memcpy(typed,input+next,n);typed[n]=0;short items[1];
    if(!path_matches(found,typed,items,1))continue;
    *start=(int)next;*list=found;memcpy(query,typed,n+1);return true;
  }
  return false;
}
