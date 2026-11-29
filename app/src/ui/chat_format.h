// Chat formatting (2026-11-23), the Discord way: **bold**, __underline__, _italic_ / *italic*, ~~strike~~, `code`,
// ||spoiler||, "> " quote at a line's start, and timestamps <t:unix> / <t:unix:STYLE> (t T d D f F R).
// Pure functions over the message's bytes: chat_format_parse marks each byte with its styles, hides the markers, and
// lists the timestamps and quoted lines. The website has the same rules in core.mjs (chatFormat); keep them together.
// A marker without its partner stays plain text, and nothing is formatted inside `code`.
#ifndef CHAT_FORMAT_H
#define CHAT_FORMAT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

enum{CHAT_FMT_BOLD=1,CHAT_FMT_ITALIC=2,CHAT_FMT_UNDER=4,CHAT_FMT_STRIKE=8,CHAT_FMT_CODE=16,CHAT_FMT_SPOILER=32};
#define CHAT_FMT_MAX 512
#define CHAT_FMT_STAMPS 8
#define CHAT_FMT_QUOTES 16
typedef struct chat_fmt_stamp{size_t start,end;long long when;char style;}chat_fmt_stamp;
typedef struct chat_format{
 size_t length;
 uint8_t style[CHAT_FMT_MAX];   // CHAT_FMT_* bits of each byte
 bool hidden[CHAT_FMT_MAX];     // a marker's byte: not drawn
 uint16_t spoiler[CHAT_FMT_MAX];// 1 + the start of the spoiler a byte is in (0 none): its reveal key
 chat_fmt_stamp stamps[CHAT_FMT_STAMPS];int stamp_count;
 size_t quotes[CHAT_FMT_QUOTES];int quote_count; // starts of "> " lines (the "> " is hidden)
 bool any;                      // anything at all to format
}chat_format;

static inline bool chat_fmt_alnum(unsigned char c){return (c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c>=0x80;}
// A timestamp token at at: <t:digits> or <t:digits:X>; fills its value and style (0 = default).
static inline bool chat_fmt_stamp_at(const char* s,size_t at,size_t n,long long* value,char* style,size_t* end){
 if(at+4>n||s[at]!='<'||s[at+1]!='t'||s[at+2]!=':')return false;
 size_t k=at+3;long long v=0;int digits=0;
 while(k<n&&s[k]>='0'&&s[k]<='9'&&digits<12){v=v*10+(s[k]-'0');k++;digits++;}
 if(!digits)return false;
 char st=0;
 if(k<n&&s[k]==':'){if(k+1>=n||s[k+1]==0||!strchr("tTdDfFR",s[k+1]))return false;st=s[k+1];k+=2;}
 if(k>=n||s[k]!='>')return false;
 *value=v;*style=st;*end=k+1;return true;
}
// Where the partner of a marker (mark, its bytes) opened at open..open+len is, or 0 when it has none on this message.
static inline size_t chat_fmt_close(const char* s,size_t n,size_t from,const char* mark,size_t len,const bool* busy,bool word_rule){
 for(size_t k=from;k+len<=n;k++){
  if(busy[k])continue;
  if(memcmp(s+k,mark,len))continue;
  // ** must not be read as the end of a single *; __ likewise for _.
  if(len==1&&((k+1<n&&s[k+1]==mark[0])||(k>0&&s[k-1]==mark[0]&&k-1>=from)))continue;
  if(k==from)return 0;                       // nothing between: not a pair
  if(word_rule){
   if(s[k-1]==' ')continue;                  // "a _ b" is no closer
   if(k+len<n&&chat_fmt_alnum((unsigned char)s[k+len]))continue; // snake_case_names stay plain
  }
  return k;
 }
 return 0;
}
static inline void chat_format_parse(const char* s,size_t n,chat_format* f){
 memset(f,0,sizeof(*f));if(n>=CHAT_FMT_MAX)n=CHAT_FMT_MAX-1;f->length=n;
 bool busy[CHAT_FMT_MAX];memset(busy,0,sizeof(busy));
 // Timestamps first: their bytes are taken.
 for(size_t i=0;i<n;i++){long long v;char st;size_t e;
  if(s[i]=='<'&&chat_fmt_stamp_at(s,i,n,&v,&st,&e)){
   if(f->stamp_count<CHAT_FMT_STAMPS){chat_fmt_stamp* t=&f->stamps[f->stamp_count++];t->start=i;t->end=e;t->when=v;t->style=st;f->any=true;}
   for(size_t k=i;k<e;k++)busy[k]=true;
   i=e-1;}
 }
 // `code`: its inside is not formatted.
 for(size_t i=0;i<n;i++){
  if(busy[i]||s[i]!='`')continue;
  size_t k=i+1;while(k<n&&s[k]!='`'&&s[k]!='\n')k++;
  if(k<n&&s[k]=='`'&&k>i+1){f->hidden[i]=f->hidden[k]=true;for(size_t j=i;j<=k;j++){busy[j]=true;if(j>i&&j<k)f->style[j]|=CHAT_FMT_CODE;}f->any=true;i=k;}
 }
 // Quotes: "> " at a line's start.
 for(size_t i=0;i<n;i++){
  if((i==0||s[i-1]=='\n')&&s[i]=='>'&&i+1<n&&s[i+1]==' '&&!busy[i]){
   if(f->quote_count<CHAT_FMT_QUOTES){f->quotes[f->quote_count++]=i;f->hidden[i]=f->hidden[i+1]=busy[i]=busy[i+1]=true;f->any=true;}
  }
 }
 // The paired markers, longest first so ** is never read as two *.
 static const struct{const char* mark;uint8_t bit;bool word;}marks[]={{"||",CHAT_FMT_SPOILER,false},{"**",CHAT_FMT_BOLD,false},{"__",CHAT_FMT_UNDER,false},{"~~",CHAT_FMT_STRIKE,false},{"*",CHAT_FMT_ITALIC,true},{"_",CHAT_FMT_ITALIC,true}};
 for(size_t m=0;m<sizeof(marks)/sizeof(marks[0]);m++){
  size_t len=strlen(marks[m].mark);
  for(size_t i=0;i+len<=n;i++){
   if(busy[i]||memcmp(s+i,marks[m].mark,len))continue;
   if(len==1&&i+1<n&&s[i+1]==marks[m].mark[0]){i++;continue;} // part of a double marker that had no partner
   if(marks[m].word){
    if(i+1<n&&s[i+1]==' ')continue;                                   // "_ b" opens nothing
    if(marks[m].mark[0]=='_'&&i>0&&chat_fmt_alnum((unsigned char)s[i-1]))continue; // inside a_word
   }
   size_t k=chat_fmt_close(s,n,i+len,marks[m].mark,len,busy,marks[m].word);
   if(!k)continue;
   for(size_t j=0;j<len;j++){f->hidden[i+j]=f->hidden[k+j]=true;busy[i+j]=busy[k+j]=true;}
   for(size_t j=i+len;j<k;j++){f->style[j]|=marks[m].bit;if(marks[m].bit==CHAT_FMT_SPOILER&&!f->spoiler[j])f->spoiler[j]=(uint16_t)(i+1);}
   f->any=true;i=k+len-1;
  }
 }
}
static inline const chat_fmt_stamp* chat_fmt_stamp_starting(const chat_format* f,size_t at){for(int i=0;i<f->stamp_count;i++)if(f->stamps[i].start==at)return &f->stamps[i];return NULL;}
static inline bool chat_fmt_quote_starting(const chat_format* f,size_t at){for(int i=0;i<f->quote_count;i++)if(f->quotes[i]==at)return true;return false;}

// Relative time, the way Discord says it. Texts are the client's TEXT_FMT_* keys, handed in by the caller (tests use
// English): which[] picks the key, and *amount is the number for it.
enum{CHAT_REL_NOW,CHAT_REL_IN_SECONDS,CHAT_REL_IN_MINUTE,CHAT_REL_IN_MINUTES,CHAT_REL_IN_HOUR,CHAT_REL_IN_HOURS,CHAT_REL_IN_DAY,CHAT_REL_IN_DAYS,
     CHAT_REL_SECONDS_AGO,CHAT_REL_MINUTE_AGO,CHAT_REL_MINUTES_AGO,CHAT_REL_HOUR_AGO,CHAT_REL_HOURS_AGO,CHAT_REL_DAYS_AGO};
static inline int chat_fmt_relative(long long delta,long long* amount){
 long long a=delta<0?-delta:delta;bool future=delta>0;
 if(a<5){*amount=0;return CHAT_REL_NOW;}
 if(a<60){*amount=a;return future?CHAT_REL_IN_SECONDS:CHAT_REL_SECONDS_AGO;}
 if(a<3600){long long m=(a+30)/60;if(m>=60)m=59;*amount=m;return future?(m==1?CHAT_REL_IN_MINUTE:CHAT_REL_IN_MINUTES):(m==1?CHAT_REL_MINUTE_AGO:CHAT_REL_MINUTES_AGO);}
 if(a<86400){long long h=(a+1800)/3600;if(h>=24)h=23;*amount=h;return future?(h==1?CHAT_REL_IN_HOUR:CHAT_REL_IN_HOURS):(h==1?CHAT_REL_HOUR_AGO:CHAT_REL_HOURS_AGO);}
 long long d=(a+43200)/86400;*amount=d;return future?(d==1?CHAT_REL_IN_DAY:CHAT_REL_IN_DAYS):CHAT_REL_DAYS_AGO;
}
#endif
