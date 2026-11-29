#ifndef CHAT_EFFECTS_H
#define CHAT_EFFECTS_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
// Chat message effects (backend chat_effects.go): the trigger words of a message, found the same way as the
// website's chat-effects.mjs finds them.
// - A trigger matches anywhere in the text, but only as a whole: a trigger starting (ending) with a letter or digit
//   must not have a letter or digit just before (after) it. "im 67 years old" matches 67, "671" and "a67" do not.
//   Spaces, punctuation and apostrophes are edges ("67!", "gg's").
// - Letters are compared without case (ASCII); a space of a trigger matches any run of spaces and tabs ("6 7").
// - Bytes marked in blocked (links, mentions, clan emojis, :name: codes) never take part in a match.
// - At each place the longest match wins (the earlier trigger on a tie); at most max matches, left to right.
// The effects, in the order of the backend's chatEffectKinds (an index is sent nowhere; names are).
static const char* const chat_fx_kinds[]={
 "bounce","wave","wobble","shake","flip","glitch","glow","pop","droop","sink","grow","flash","shimmer","rainbow","slot","fade","frost",
 "confetti","hearts","balloons","snow","fireworks","zzz","sun","crown","snake","coins","haze","shockwave","sparkle","orbs"};
enum { CHAT_FX_BOUNCE,CHAT_FX_WAVE,CHAT_FX_WOBBLE,CHAT_FX_SHAKE,CHAT_FX_FLIP,CHAT_FX_GLITCH,CHAT_FX_GLOW,CHAT_FX_POP,CHAT_FX_DROOP,
 CHAT_FX_SINK,CHAT_FX_GROW,CHAT_FX_FLASH,CHAT_FX_SHIMMER,CHAT_FX_RAINBOW,CHAT_FX_SLOT,CHAT_FX_FADE,CHAT_FX_FROST,
 CHAT_FX_CONFETTI,CHAT_FX_HEARTS,CHAT_FX_BALLOONS,CHAT_FX_SNOW,CHAT_FX_FIREWORKS,CHAT_FX_ZZZ,CHAT_FX_SUN,CHAT_FX_CROWN,CHAT_FX_SNAKE,
 CHAT_FX_COINS,CHAT_FX_HAZE,CHAT_FX_SHOCKWAVE,CHAT_FX_SPARKLE,CHAT_FX_ORBS,CHAT_FX_KINDS };
// Where a trigger works (bits).
enum { CHAT_FX_GLOBAL=1,CHAT_FX_CLAN=2,CHAT_FX_DM=4,CHAT_FX_STAFF=8,CHAT_FX_COMMENTS=16,CHAT_FX_ALL_CHATS=31 };
#define CHAT_FX_TRIGGERS 300
#define CHAT_FX_WORDS 2400
#define CHAT_FX_POOL 32768
typedef struct chat_fx_trigger {
 int effect,first_word,word_count;bool vip,has_color;float cooldown,size,speed;unsigned color;/* 0xRRGGBB */
 int from,to;/* month*100+day, 0 = all year */ unsigned chats;
} chat_fx_trigger;
typedef struct chat_fx_config {
 bool loaded,vip_gold;int max_per_message,max_age_minutes,combo_count;float combo_seconds;
 chat_fx_trigger triggers[CHAT_FX_TRIGGERS];int trigger_count;
 unsigned short words[CHAT_FX_WORDS];int word_count; /* offsets into pool */
 char pool[CHAT_FX_POOL];int pool_used;
} chat_fx_config;
typedef struct chat_fx_match { size_t start,end;int trigger; } chat_fx_match;

static inline int chat_fx_kind(const char* name){for(int i=0;i<CHAT_FX_KINDS;i++)if(!strcmp(chat_fx_kinds[i],name))return i;return -1;}
// The code point at text[at] (its byte count in *bytes); a broken sequence is one byte of its own.
static inline unsigned chat_fx_decode(const char* text,size_t at,size_t length,size_t* bytes){
 const unsigned char* s=(const unsigned char*)text+at;size_t left=length-at;unsigned c=s[0];
 int n=c<0x80?1:(c>>5)==6?2:(c>>4)==14?3:(c>>3)==30?4:1;if((size_t)n>left)n=1;
 if(n==1){*bytes=1;return c;}
 unsigned cp=c&(0x7f>>n);for(int i=1;i<n;i++){if((s[i]&0xc0)!=0x80){*bytes=1;return c;}cp=cp<<6|(s[i]&0x3f);}
 *bytes=(size_t)n;return cp;
}
// Letters and digits: ASCII ones, and the Latin, Greek and Cyrillic letters (what words are written with here).
static inline bool chat_fx_word_char(unsigned cp){
 if(cp<128)return (cp>='0'&&cp<='9')||(cp>='a'&&cp<='z')||(cp>='A'&&cp<='Z');
 return (cp>=0xc0&&cp<=0x24f&&cp!=0xd7&&cp!=0xf7)||(cp>=0x370&&cp<=0x52f)||(cp>=0x1e00&&cp<=0x1eff);
}
static inline unsigned chat_fx_before(const char* text,size_t at){
 if(!at)return 0;size_t k=at-1;while(k>0&&((unsigned char)text[k]&0xc0)==0x80&&at-k<4)k--;size_t bytes;unsigned cp=chat_fx_decode(text,k,at,&bytes);return k+bytes==at?cp:(unsigned char)text[at-1];
}
static inline unsigned chat_fx_last(const char* word){size_t n=strlen(word);return n?chat_fx_before(word,n):0;}
static inline char chat_fx_fold(char c){return c>='A'&&c<='Z'?(char)(c-'A'+'a'):c;}
// The end of word matched at text[at], 0 for none.
static inline size_t chat_fx_word_at(const char* text,size_t at,size_t length,const unsigned char* blocked,const char* word){
 size_t i=at;
 for(const char* w=word;*w;w++){
  if(*w==' '){if(i>=length||(text[i]!=' '&&text[i]!='\t'))return 0;while(i<length&&(text[i]==' '||text[i]=='\t')){if(blocked&&blocked[i])return 0;i++;}continue;}
  if(i>=length||chat_fx_fold(text[i])!=chat_fx_fold(*w)||(blocked&&blocked[i]))return 0;i++;
 }
 size_t bytes;
 if(chat_fx_word_char(chat_fx_decode(word,0,strlen(word),&bytes))&&chat_fx_word_char(chat_fx_before(text,at)))return 0;
 if(chat_fx_word_char(chat_fx_last(word))&&i<length&&chat_fx_word_char(chat_fx_decode(text,i,length,&bytes)))return 0;
 return i;
}
// Whether a trigger works today (mmdd: month*100+day), in this chat, for this sender.
static inline bool chat_fx_trigger_on(const chat_fx_trigger* t,unsigned chat,bool vip,int mmdd){
 if(t->vip&&!vip)return false;if(!(t->chats&chat))return false;
 if(t->from&&t->to)return t->from<=t->to?mmdd>=t->from&&mmdd<=t->to:mmdd>=t->from||mmdd<=t->to;
 return true;
}
static inline int chat_fx_find(const chat_fx_config* c,const char* text,size_t length,const unsigned char* blocked,unsigned chat,bool vip,int mmdd,chat_fx_match* out,int max){
 if(!c||!c->loaded||!text)return 0;if(max>c->max_per_message)max=c->max_per_message;int found=0;
 for(size_t at=0;at<length&&found<max;){
  size_t best=0;int which=-1;
  if(!blocked||!blocked[at])for(int k=0;k<c->trigger_count;k++){const chat_fx_trigger* t=&c->triggers[k];if(!chat_fx_trigger_on(t,chat,vip,mmdd))continue;
   for(int w=0;w<t->word_count;w++){size_t end=chat_fx_word_at(text,at,length,blocked,c->pool+c->words[t->first_word+w]);if(end>best){best=end;which=k;}}}
  if(which>=0){out[found++]=(chat_fx_match){at,best,which};at=best;continue;}
  size_t bytes;chat_fx_decode(text,at,length,&bytes);at+=bytes;
 }
 return found;
}
// Building a configuration (the client reads the server's JSON into it).
static inline void chat_fx_clear(chat_fx_config* c){memset(c,0,sizeof(*c));c->max_per_message=3;c->max_age_minutes=60;c->combo_count=3;c->combo_seconds=10;c->vip_gold=true;}
static inline chat_fx_trigger* chat_fx_add_trigger(chat_fx_config* c,int effect){
 if(c->trigger_count>=CHAT_FX_TRIGGERS||effect<0)return NULL;chat_fx_trigger* t=&c->triggers[c->trigger_count++];memset(t,0,sizeof(*t));
 t->effect=effect;t->first_word=c->word_count;t->size=t->speed=1;t->chats=CHAT_FX_ALL_CHATS;return t;
}
static inline bool chat_fx_add_word(chat_fx_config* c,chat_fx_trigger* t,const char* word){
 size_t n=strlen(word);if(!n||n>160||c->word_count>=CHAT_FX_WORDS||c->pool_used+(int)n+1>CHAT_FX_POOL)return false;
 c->words[c->word_count++]=(unsigned short)c->pool_used;memcpy(c->pool+c->pool_used,word,n+1);c->pool_used+=(int)n+1;t->word_count++;return true;
}
static inline int chat_fx_day(const char* mmdd){if(!mmdd||strlen(mmdd)!=5||mmdd[2]!='-')return 0;int m=(mmdd[0]-'0')*10+(mmdd[1]-'0'),d=(mmdd[3]-'0')*10+(mmdd[4]-'0');return m>=1&&m<=12&&d>=1&&d<=31?m*100+d:0;}
static inline unsigned chat_fx_chat_bit(const char* name){
 static const char* names[]={"global","clan","dm","staff","comments"};for(int i=0;i<5;i++)if(!strcmp(names[i],name))return 1u<<i;return 0;
}
#endif
