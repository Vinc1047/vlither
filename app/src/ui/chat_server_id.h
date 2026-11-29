#ifndef CHAT_SERVER_ID_H
#define CHAT_SERVER_ID_H
#include <ctype.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
// A server ID in a chat message, at text[at] (its first digit):
// - after "ID" (ID 9119, ID:9119, ID#9119, ID9119), any length;
// - on its own (join 9119), exactly four digits as a word of their own: not part of a longer number, a word,
//   a time or a decimal (12:3456, 1.2345, 9119.5 and 12345 are not IDs).
// Only the digits are the link. The website's core.mjs serverIdSpans follows the same rules.
static inline bool chat_server_id_at(const char* text,size_t at,unsigned* id,size_t* end){
 if(!text||!isdigit((unsigned char)text[at])||(at&&isdigit((unsigned char)text[at-1])))return false;
 unsigned value=0;size_t k=at;while(isdigit((unsigned char)text[k])){unsigned digit=(unsigned)(text[k]-'0');if(value>(UINT_MAX-digit)/10)return false;value=value*10+digit;k++;}
 if(isalnum((unsigned char)text[k])||text[k]=='_'||((text[k]==':'||text[k]=='.'||text[k]==',')&&isdigit((unsigned char)text[k+1])))return false;
 bool prefixed=false;
 if(at){size_t p=at;while(p&&isspace((unsigned char)text[p-1])&&text[p-1]!='\n')p--;
  if(p&&(text[p-1]==':'||text[p-1]=='#')){p--;while(p&&text[p-1]==' ')p--;}
  prefixed=p>=2&&tolower((unsigned char)text[p-2])=='i'&&tolower((unsigned char)text[p-1])=='d'&&!(p>2&&(isalnum((unsigned char)text[p-3])||text[p-3]=='_'));}
 if(!prefixed){
  if(k-at!=4)return false;
  if(at){unsigned char before=(unsigned char)text[at-1];if(isalpha(before)||before=='_'||before>=0x80)return false;
   if((before==':'||before=='.'||before==','||before=='-')&&at>=2&&isdigit((unsigned char)text[at-2]))return false;}
 }
 *id=value;*end=k;return true;
}
static inline bool chat_has_server_ids(const char* text){for(size_t i=0;text[i];i++){unsigned id;size_t end;if(chat_server_id_at(text,i,&id,&end))return true;}return false;}
#endif
