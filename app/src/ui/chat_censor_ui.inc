// Chat censoring (backend chat_censor.go), included by social_ui.c before chat_effects_ui.inc. The server finds the
// bad words; asked with censor=1 it sends each text as written with the byte ranges of its censored words (a
// message's, its reply quote's, a comment's) and the snapshot's censorChar. Here a censored word is drawn as one
// censorChar per letter, link-blue with a hand cursor when hovered; a click shows the word on a grey background,
// like a Discord spoiler, and a second click hides it again. My Profile → Region & Language → Censor bad words off:
// the words show as written, still on the grey background.
// The chat and comment drawers set what is being drawn (censor_begin/censor_end) around draw_rich_text.
typedef struct censor_ctx { const social_censor* spans; size_t count; uint64_t key; } censor_ctx;
static censor_ctx censor_now;
static void censor_begin(const social_censor* spans,size_t count,uint64_t key){censor_now=(censor_ctx){spans,spans?count:0,key};}
static void censor_end(void){censor_now=(censor_ctx){0};}
static bool censor_on(void){return !social_env||social_env->usr->usrs.chat_censor;}
static const char* censor_char(const social_snapshot* d){return d&&d->censor_char[0]?d->censor_char:"*";}
// The words shown, by their text's key and their start: a small ring, forgotten with the game.
static uint64_t censor_open[128];static int censor_open_next;
static bool censor_is_open(uint64_t k){for(int i=0;i<128;i++)if(censor_open[i]==k)return true;return false;}
static void censor_toggle(uint64_t k){for(int i=0;i<128;i++)if(censor_open[i]==k){censor_open[i]=0;return;}censor_open[censor_open_next]=k;censor_open_next=(censor_open_next+1)%128;}
// The censored word starting at byte at of a text of length bytes, if any.
static const social_censor* censor_at(size_t at,size_t length){
  for(size_t i=0;i<censor_now.count;i++){const social_censor* c=&censor_now.spans[i];if(c->start>=0&&(size_t)c->start==at&&c->length>0&&(size_t)(c->start+c->length)<=length)return c;}
  return NULL;}
// Marks the censored words of the text being drawn (chat effects never play on them).
static void censor_block(unsigned char* blocked,size_t length){
  for(size_t i=0;i<censor_now.count;i++){const social_censor* c=&censor_now.spans[i];if(c->start>=0&&c->length>0&&(size_t)(c->start+c->length)<=length)memset(blocked+c->start,1,(size_t)c->length);}}
// The stars for bytes of UTF-8 text: one censorChar a letter.
static void censor_stars(const social_snapshot* d,const char* word,size_t bytes,char* out,size_t size){
  const char* star=censor_char(d);size_t step=strlen(star),n=0;out[0]=0;
  for(size_t i=0;i<bytes;i++){if(((unsigned char)word[i]&0xc0)==0x80)continue;if(n+step+1>size)break;memcpy(out+n,star,step);n+=step;}
  out[n]=0;}
// A text with its censored words starred, for one-line previews (reply quotes); as written when censoring is off.
static void censor_star_text(const social_snapshot* d,const char* text,const social_censor* spans,size_t count,char* out,size_t size){
  size_t length=strlen(text),n=0,at=0;out[0]=0;if(!size)return;
  if(!censor_on()||!count){snprintf(out,size,"%s",text);return;}
  while(at<length&&n+1<size){
    const social_censor* c=NULL;for(size_t i=0;i<count;i++)if(spans[i].start>=0&&(size_t)spans[i].start==at&&spans[i].length>0&&(size_t)(spans[i].start+spans[i].length)<=length){c=&spans[i];break;}
    if(c){char stars[SOCIAL_TEXT];censor_stars(d,text+at,(size_t)c->length,stars,sizeof(stars));size_t k=strlen(stars);if(n+k+1>size)break;memcpy(out+n,stars,k);n+=k;at+=(size_t)c->length;continue;}
    out[n++]=text[at++];}
  out[n]=0;}
// One censored word at the cursor, wrapped as a word would be.
static void censor_word(const social_snapshot* d,const char* text,const social_censor* c,float origin,float width,bool* line){
  uint64_t key=censor_now.key*1099511628211ull^(uint64_t)(c->start+1);bool on=censor_on(),open=!on||censor_is_open(key);
  char shown[SOCIAL_TEXT];
  if(open){size_t n=(size_t)c->length;if(n>=sizeof(shown))n=sizeof(shown)-1;memcpy(shown,text+c->start,n);shown[n]=0;}
  else censor_stars(d,text+c->start,(size_t)c->length,shown,sizeof(shown));
  ImVec2 size;igCalcTextSize(&size,shown,NULL,false,-1);float pad=open?2:0;size.x+=pad*2;
  if(*line&&igGetCursorPosX()+size.x>origin+width){igNewLine();*line=false;}
  ImVec2 low;igGetCursorScreenPos(&low);igPushID_Int(c->start);bool clicked=igInvisibleButton("##censored",(ImVec2){fmaxf(1,size.x),igGetTextLineHeight()},0);igPopID();bool hot=on&&igIsItemHovered(0);
  ImDrawList* draw=igGetWindowDrawList();
  if(open)ImDrawList_AddRectFilled(draw,low,(ImVec2){low.x+size.x,low.y+igGetTextLineHeight()},0x40a3968au,3,0);
  ImU32 tint=hot?igColorConvertFloat4ToU32((ImVec4){.38f,.72f,1,1}):igGetColorU32_Col(ImGuiCol_Text,1);
  ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+pad,low.y},tint,shown,NULL);
  if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText("TEXT_CHAT_CENSOR_REVEAL_TIP"));}
  if(clicked&&on)censor_toggle(key);
  igSameLine(0,0);*line=true;
}
