#ifndef CHAT_LINK_H
#define CHAT_LINK_H
#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
// Links in player text (chat, tickets, the Notice Board, clan mail). The website's core.mjs linkSpans and the
// server's linkAddress (backend links.go) follow the same rules:
// - [label](address): the label is shown, the address opened;
// - a bare address, shown as it is. It starts a word (not after a letter, digit, _ or /) and loses the punctuation
//   that ends a sentence after it: . , ; : ! ? ' " and an unmatched ) or ].
// An address is http:// or https:// (any case), has a host, no user name or password (nothing@host), no spaces,
// quotes, angle brackets, backslashes or backticks, and at most 512 bytes. Anything else stays plain text.
#define CHAT_LINK_MAX 512
typedef struct chat_link { size_t start,end,label_start,label_end,url_start,url_end; } chat_link;
static inline size_t chat_link_scheme(const char* s,size_t n){
 static const char* names[2]={"https://","http://"};
 for(int k=0;k<2;k++){size_t len=strlen(names[k]),i=0;if(n<len)continue;while(i<len&&tolower((unsigned char)s[i])==names[k][i])i++;if(i==len)return len;}
 return 0;
}
static inline bool chat_link_char(unsigned char c){return c>32&&c!=127&&c!='"'&&c!='<'&&c!='>'&&c!='\\'&&c!='`';}
static inline bool chat_link_valid(const char* s,size_t n){
 size_t scheme=chat_link_scheme(s,n);if(!scheme||n>CHAT_LINK_MAX)return false;
 for(size_t k=0;k<n;k++)if(!chat_link_char((unsigned char)s[k]))return false;
 size_t i=scheme;while(i<n&&s[i]!='/'&&s[i]!='?'&&s[i]!='#'){if(s[i]=='@')return false;i++;}
 size_t host_end=scheme;while(host_end<i&&s[host_end]!=':')host_end++;
 return host_end>scheme&&s[scheme]!='.';
}
// The host of a valid address, lower case and without its port, for showing where a link goes.
static inline void chat_link_host(const char* url,char* out,size_t capacity){
 size_t n=strlen(url),at=chat_link_scheme(url,n),k=0;
 for(;at<n&&url[at]!='/'&&url[at]!='?'&&url[at]!='#'&&url[at]!=':'&&k+1<capacity;at++)out[k++]=(char)tolower((unsigned char)url[at]);
 if(capacity)out[k]=0;
}
// The link starting at text[at], if one does.
static inline bool chat_link_at(const char* text,size_t at,size_t length,chat_link* link){
 if(at>=length)return false;
 if(text[at]=='['){
  size_t close=at+1;while(close<length&&close-at<=200&&text[close]!=']'&&text[close]!='['&&text[close]!='\n')close++;
  if(close>=length||text[close]!=']'||close+1>=length||text[close+1]!='(')return false;
  bool label=false;for(size_t k=at+1;k<close;k++)label|=!isspace((unsigned char)text[k]);
  size_t u=close+2,e=u;while(e<length&&text[e]!=')'&&chat_link_char((unsigned char)text[e])&&e-u<=CHAT_LINK_MAX)e++;
  if(!label||e>=length||text[e]!=')'||!chat_link_valid(text+u,e-u))return false;
  *link=(chat_link){at,e+1,at+1,close,u,e};return true;
 }
 if(at){unsigned char before=(unsigned char)text[at-1];if(isalnum(before)||before=='_'||before=='/'||before>=0x80)return false;}
 size_t scheme=chat_link_scheme(text+at,length-at);if(!scheme)return false;
 size_t e=at;while(e<length&&chat_link_char((unsigned char)text[e]))e++;
 while(e>at+scheme){
  char c=text[e-1];
  if(strchr(".,;:!?'\"",c)){e--;continue;}
  if(c==')'||c==']'){char open=c==')'?'(':'[';int opened=0,closed=0;for(size_t k=at;k<e;k++){opened+=text[k]==open;closed+=text[k]==c;}if(closed>opened){e--;continue;}}
  break;
 }
 if(!chat_link_valid(text+at,e-at))return false;
 *link=(chat_link){at,e,at,e,at,e};return true;
}
static inline bool chat_has_links(const char* text){size_t n=strlen(text);chat_link link;for(size_t i=0;i<n;i++)if((text[i]=='['||text[i]=='h'||text[i]=='H')&&chat_link_at(text,i,n,&link))return true;return false;}
#endif
