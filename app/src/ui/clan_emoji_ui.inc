// Clan emojis (backend clan_emojis.go). A clan's owner and admins upload small pictures with names of their own in the
// clan; its members write them in any chat as :name:, everyone may when one is Public. In a message an emoji is
// <:name:id>: drawn as its picture when the player knows it (their clans' emojis, the snapshot's emoji_refs, or a
// search's results), else as :name: text. Pictures are 64 x 64 PNGs named by their hash: loaded once from
// /v1/clan-emoji?h=<hash> and kept in CLAN_EMOJI_CACHE, so a picture is downloaded only when it is new.
#define CLAN_EMOJI_SLOTS 128
#define CLAN_EMOJI_LOADS 3
#define CLAN_EMOJI_CACHE "app/res/user/cache/emoji"
// state: 0 free, 1 waiting for a turn, 2 loading, 3 ready, 4 failed. Only the loader writes a loading one.
typedef struct clan_emoji_picture{char hash[17],url[512],token[65];volatile long state;double used;uint32_t pixels[64*64];}clan_emoji_picture;
static clan_emoji_picture clan_emoji_pictures[CLAN_EMOJI_SLOTS];static volatile long clan_emoji_loading;
// The last search's results (GET /v1/emojis?q=): emojis of other clans the player may use, found by name.
static social_clan_emoji clan_emoji_found[24];static int clan_emoji_found_count;static char clan_emoji_found_query[33],clan_emoji_asked[33];static bool clan_emoji_searched;
// The clan emojis among the player's recent reactions (GET /v1/reactions/recent?emoji=1 sends what draws them).
static social_clan_emoji clan_emoji_recent[16];static int clan_emoji_recent_count;static bool clan_emoji_found_ready;
// The emojis a comment section's answer holds (Clip Repository comments and later ones: ui_social_comment_extras),
// kept so its texts draw them; the oldest go first when it is full.
static social_clan_emoji clan_emoji_extra[64];static int clan_emoji_extra_count,clan_emoji_extra_next;
static void clan_emoji_learn(const social_clan_emoji* x){
  for(int i=0;i<clan_emoji_extra_count;i++)if(clan_emoji_extra[i].id==x->id){clan_emoji_extra[i]=*x;return;}
  if(clan_emoji_extra_count<64){clan_emoji_extra[clan_emoji_extra_count++]=*x;return;}
  clan_emoji_extra[clan_emoji_extra_next]=*x;clan_emoji_extra_next=(clan_emoji_extra_next+1)%64;
}
// The emojis the player picked from the suggestions, by name: a :name: sent becomes this one (the newest first).
static struct{char name[33];social_id id;} clan_emoji_picks[16];

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static bool clan_emoji_decode(clan_emoji_picture* e,const unsigned char* data,int length){
  int w=0,h=0,components=0;unsigned char* p=stbi_load_from_memory(data,length,&w,&h,&components,4);
  if(!p||w<1||h<1||w>256||h>256){stbi_image_free(p);return false;}
  for(int y=0;y<64;y++)for(int x=0;x<64;x++)memcpy(&e->pixels[y*64+x],p+((size_t)(y*h/64)*w+(size_t)(x*w/64))*4,4);
  stbi_image_free(p);return true;
}
static DWORD WINAPI clan_emoji_worker(void* arg){
  clan_emoji_picture* e=arg;bool ok=false;char path[96];snprintf(path,sizeof(path),CLAN_EMOJI_CACHE "/%s.png",e->hash);
  FILE* f=fopen(path,"rb");
  if(f){unsigned char data[65536];size_t n=fread(data,1,sizeof(data),f);fclose(f);if(n>8&&n<sizeof(data))ok=clan_emoji_decode(e,data,(int)n);}
  if(!ok){social_https_job* job=social_https_begin(e->url,e->token,NULL);
    if(job){while(!InterlockedCompareExchange(&job->done,0,0))Sleep(15);
      if(job->status==200&&job->response&&job->length>8&&job->length<65536&&clan_emoji_decode(e,(const unsigned char*)job->response,(int)job->length)){
        ok=true;CreateDirectoryA("app/res/user",NULL);CreateDirectoryA("app/res/user/cache",NULL);CreateDirectoryA(CLAN_EMOJI_CACHE,NULL);
        char temp[104];snprintf(temp,sizeof(temp),"%s.part",path);FILE* out=fopen(temp,"wb");
        if(out){bool written=fwrite(job->response,1,job->length,out)==job->length;fclose(out);if(!written||!MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING))DeleteFileA(temp);}}
      social_https_release(job);}}
  InterlockedExchange(&e->state,ok?3:4);InterlockedDecrement(&clan_emoji_loading);return 0;
}
static void clan_emoji_start(clan_emoji_picture* e){
  InterlockedExchange(&e->state,2);InterlockedIncrement(&clan_emoji_loading);
  HANDLE thread=CreateThread(NULL,0,clan_emoji_worker,e,0,NULL);
  if(thread)CloseHandle(thread);else{InterlockedExchange(&e->state,4);InterlockedDecrement(&clan_emoji_loading);}
}
#else
static void clan_emoji_start(clan_emoji_picture* e){e->state=4;}
#endif
// The picture of a hash, loading it when it is new; NULL when there is no room right now. Once a frame, waiting ones
// get their turn and ones nobody looked at for two minutes go (a failed one too, so it is tried again later).
static clan_emoji_picture* clan_emoji_get(const char* hash){
  static int pumped;double now=igGetTime();
  if(pumped!=igGetFrameCount()){pumped=igGetFrameCount();
    for(int i=0;i<CLAN_EMOJI_SLOTS;i++){clan_emoji_picture* e=&clan_emoji_pictures[i];
      if(e->state==1&&clan_emoji_loading<CLAN_EMOJI_LOADS)clan_emoji_start(e);
      else if(e->state>=3&&now-e->used>120)e->state=0;}}
  if(strlen(hash)!=16||strspn(hash,"0123456789abcdef")!=16)return NULL;
  clan_emoji_picture* place=NULL;
  for(int i=0;i<CLAN_EMOJI_SLOTS;i++){clan_emoji_picture* e=&clan_emoji_pictures[i];
    if(e->state&&!strcmp(e->hash,hash)){e->used=now;return e;}
    if(!e->state){if(!place||place->state)place=e;}
    else if(e->state>=3&&now-e->used>3&&(!place||(place->state&&e->used<place->used)))place=e;}
  if(!place)return NULL;
  char path[64];snprintf(path,sizeof(path),"/v1/clan-emoji?h=%s",hash);
  if(!social_remote_address(&service,path,place->url,sizeof(place->url)))return NULL;
  snprintf(place->hash,sizeof(place->hash),"%s",hash);snprintf(place->token,sizeof(place->token),"%s",service.session.token);place->used=now;place->state=1;
  return place;
}
// Draws the emoji's picture across min..max; false while it is not there yet (the caller leaves the room).
static bool clan_emoji_draw(ImDrawList* draw,const char* hash,ImVec2 min,ImVec2 max){
  if(!igIsRectVisible_Vec2(min,max))return true;
  clan_emoji_picture* e=clan_emoji_get(hash);if(!e||e->state!=3)return false;
  return picture_atlas_draw(draw,e->pixels,64,64,min,max,0);
}
// The emoji of an id the player knows of, or NULL.
static const social_clan_emoji* clan_emoji_find(const social_snapshot* d,social_id id){
  for(size_t i=0;i<d->team_count;i++)for(int k=0;k<d->teams[i].emoji_count;k++)if(d->teams[i].emojis[k].id==id)return &d->teams[i].emojis[k];
  for(size_t i=0;i<d->emoji_ref_count;i++)if(d->emoji_refs[i].id==id)return &d->emoji_refs[i];
  for(int i=0;i<clan_emoji_found_count;i++)if(clan_emoji_found[i].id==id)return &clan_emoji_found[i];
  for(int i=0;i<clan_emoji_recent_count;i++)if(clan_emoji_recent[i].id==id)return &clan_emoji_recent[i];
  for(int i=0;i<clan_emoji_extra_count;i++)if(clan_emoji_extra[i].id==id)return &clan_emoji_extra[i];
  return NULL;
}
// <:name:id> at text[at]: its name and id, and where it ends.
static bool clan_emoji_token(const char* text,size_t at,size_t length,char name[33],social_id* id,size_t* end){
  if(at+5>length||text[at]!='<'||text[at+1]!=':')return false;
  size_t i=at+2,n=0;while(i<length&&n<32&&((text[i]>='a'&&text[i]<='z')||(text[i]>='0'&&text[i]<='9')||text[i]=='_'))name[n++]=text[i++];
  if(n<2||i>=length||text[i]!=':')return false;i++;
  unsigned long long value=0;size_t digits=0;while(i<length&&digits<10&&text[i]>='0'&&text[i]<='9'){value=value*10+(unsigned)(text[i]-'0');i++;digits++;}
  if(!digits||value>4294967295ull||i>=length||text[i]!='>')return false;
  name[n]=0;*id=(social_id)value;*end=i+1;return true;
}
// The text with :name: in place of every emoji: for one-line previews.
static const char* clan_emoji_plain(const char* in,char* out,size_t size){
  if(!strstr(in,"<:")){snprintf(out,size,"%s",in);return out;}
  size_t length=strlen(in),o=0;
  for(size_t i=0;i<length&&o+1<size;){char name[33];social_id id;size_t end;
    if(clan_emoji_token(in,i,length,name,&id,&end)){int n=snprintf(out+o,size-o,":%s:",name);if(n<0||(size_t)n>=size-o)break;o+=(size_t)n;i=end;}
    else out[o++]=in[i++];}
  out[o]=0;return out;
}
// Whether the text holds nothing but emojis (and spaces), three at most: those are drawn larger.
static bool clan_emoji_only(const char* text){
  size_t length=strlen(text),count=0;
  for(size_t i=0;i<length;){char name[33];social_id id;size_t end;
    if(isspace((unsigned char)text[i])){i++;continue;}
    if(!clan_emoji_token(text,i,length,name,&id,&end))return false;
    count++;i=end;}
  return count>0&&count<=3;
}
// One emoji in running text, at the cursor (on the current line, wrapping when it does not fit): its picture, or
// :name: when the player does not know it. Hovering shows its name and clan.
static void clan_emoji_inline(const social_snapshot* d,const char* name,social_id id,int at,float origin,float width,bool* line,bool big){
  const social_clan_emoji* e=clan_emoji_find(d,id);
  if(!e){char plain[40];snprintf(plain,sizeof(plain),":%s:",name);ImVec2 size;igCalcTextSize(&size,plain,NULL,false,-1);
    if(*line&&igGetCursorPosX()+size.x>origin+width){igNewLine();*line=false;}
    igTextUnformatted(plain,NULL);igSameLine(0,0);*line=true;return;}
  float side=big?roundf(igGetTextLineHeight()*2.2f):igGetTextLineHeight();
  if(*line&&igGetCursorPosX()+side+2>origin+width){igNewLine();*line=false;}
  ImVec2 low;igGetCursorScreenPos(&low);igPushID_Int(at);igDummy((ImVec2){side+2,side});igPopID();
  ImVec2 min={low.x+1,low.y},max={low.x+1+side,low.y+side};ImDrawList* draw=igGetWindowDrawList();
  if(!clan_emoji_draw(draw,e->hash,min,max))ImDrawList_AddRectFilled(draw,min,max,0x18ffffff,4,0);
  if(igIsItemHovered(0)){const social_team* t=social_get_team(d,e->team);const char* tag=t?t->tag:e->tag;
    if(tag[0])igSetTooltip(":%s: \xc2\xb7 [%s]",e->name,tag);else igSetTooltip(":%s:",e->name);}
  igSameLine(0,0);*line=true;
}
// The emojis the player may use: a member's clans' own (a search finds other clans' public ones).
static bool clan_emoji_own(const social_snapshot* d,const social_team* t){
  const social_membership* m=social_get_membership(d,t->id,d->self_id);return m&&!social_is_suspended(m);
}
// The emoji a :name: sent stands for: the one picked from the suggestions, else the player's clans', else one found.
static social_id clan_emoji_for_name(const social_snapshot* d,const char* name){
  for(int i=0;i<16;i++)if(clan_emoji_picks[i].id&&!strcmp(clan_emoji_picks[i].name,name))return clan_emoji_picks[i].id;
  for(size_t i=0;i<d->team_count;i++)if(clan_emoji_own(d,&d->teams[i]))for(int k=0;k<d->teams[i].emoji_count;k++)if(!strcmp(d->teams[i].emojis[k].name,name))return d->teams[i].emojis[k].id;
  for(int i=0;i<clan_emoji_found_count;i++)if(!strcmp(clan_emoji_found[i].name,name))return clan_emoji_found[i].id;
  return 0;
}
static void clan_emoji_pick(const social_clan_emoji* e){
  int at=15;for(int i=0;i<16;i++)if(!strcmp(clan_emoji_picks[i].name,e->name)){at=i;break;}
  memmove(&clan_emoji_picks[1],&clan_emoji_picks[0],sizeof(clan_emoji_picks[0])*(size_t)at);
  snprintf(clan_emoji_picks[0].name,sizeof(clan_emoji_picks[0].name),"%s",e->name);clan_emoji_picks[0].id=e->id;
}
// The text to send: each :name: the player has an emoji for becomes <:name:id> (while the message stays in size).
static const char* clan_emoji_send_text(const social_snapshot* d,const char* in){
  static char out[SOCIAL_TEXT];if(!strchr(in,':')){snprintf(out,sizeof(out),"%s",in);return out;}
  size_t length=strlen(in),o=0;
  for(size_t i=0;i<length&&o+1<sizeof(out);){
    if(in[i]=='<'){char name[33];social_id id;size_t end;if(clan_emoji_token(in,i,length,name,&id,&end)){if(o+(end-i)>=383)break;memcpy(out+o,in+i,end-i);o+=end-i;i=end;continue;}}
    if(in[i]==':'){size_t n=0;char name[33];while(i+1+n<length&&n<32&&(isalnum((unsigned char)in[i+1+n])||in[i+1+n]=='_')){name[n]=(char)tolower((unsigned char)in[i+1+n]);n++;}
      if(n>=2&&i+1+n<length&&in[i+1+n]==':'){name[n]=0;social_id id=clan_emoji_for_name(d,name);char token[48];int t=snprintf(token,sizeof(token),"<:%s:%u>",name,id);
        if(id&&t>0&&o+(size_t)t+(length-(i+n+2))<=383){memcpy(out+o,token,(size_t)t);o+=(size_t)t;i+=n+2;continue;}}}
    out[o++]=in[i++];}
  out[o]=0;return out;
}
// Searching other clans' emojis by name, for the suggestions (one search at a time).
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static social_https_job* clan_emoji_search_job;
#endif
static void clan_emoji_search(const char* query){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(clan_emoji_search_job||clan_emoji_searched&&!strcmp(query,clan_emoji_asked))return;
  char path[96],url[512];snprintf(path,sizeof(path),"/v1/emojis?q=%s",query);
  if(social_remote_address(&service,path,url,sizeof(url))&&(clan_emoji_search_job=social_https_begin(url,ui_social_token(),NULL))!=NULL){snprintf(clan_emoji_asked,sizeof(clan_emoji_asked),"%s",query);clan_emoji_searched=true;}
#else
  (void)query;
#endif
}
static void clan_emoji_search_poll(void){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!clan_emoji_search_job||!InterlockedCompareExchange(&clan_emoji_search_job->done,0,0))return;
  if(clan_emoji_search_job->status==200&&clan_emoji_search_job->response){struct mg_str json=mg_str_n(clan_emoji_search_job->response,clan_emoji_search_job->length),list=mg_json_get_tok(json,"$.emojis"),e;int count=0;
    for(size_t at=0;count<24&&(at=mg_json_next(list,at,NULL,&e))>0;){social_clan_emoji* x=&clan_emoji_found[count];memset(x,0,sizeof(*x));double v=0;
      if(mg_json_get_num(e,"$.id",&v))x->id=(social_id)v;v=0;if(mg_json_get_num(e,"$.team",&v))x->team=(social_id)v;
      char* s=mg_json_get_str(e,"$.name");if(s){snprintf(x->name,sizeof(x->name),"%s",s);mg_free(s);}s=mg_json_get_str(e,"$.hash");if(s){snprintf(x->hash,sizeof(x->hash),"%s",s);mg_free(s);}
      s=mg_json_get_str(e,"$.tag");if(s){snprintf(x->tag,sizeof(x->tag),"%s",s);mg_free(s);}mg_json_get_bool(e,"$.public",&x->is_public);
      if(x->id&&x->name[0]&&strlen(x->hash)==16)count++;}
    clan_emoji_found_count=count;snprintf(clan_emoji_found_query,sizeof(clan_emoji_found_query),"%s",clan_emoji_asked);clan_emoji_found_ready=true;}
  social_https_release(clan_emoji_search_job);clan_emoji_search_job=NULL;
#endif
}
// A clan emoji reaction's emoji (<:name:id>): drawn across min..max when known, else :name: as text. False when the
// text is not one.
static bool clan_emoji_reaction_draw(const social_snapshot* d,const char* emoji,ImVec2 min,ImVec2 max){
  char name[33];social_id id;size_t end,length=strlen(emoji);
  if(!clan_emoji_token(emoji,0,length,name,&id,&end)||end!=length)return false;
  const social_clan_emoji* e=clan_emoji_find(d,id);ImDrawList* draw=igGetWindowDrawList();
  if(e&&clan_emoji_draw(draw,e->hash,min,max))return true;
  char plain[40];snprintf(plain,sizeof(plain),":%s:",name);ImDrawList_AddText_Vec2(draw,(ImVec2){min.x,min.y+(max.y-min.y-igGetTextLineHeight())*.5f},igGetColorU32_Col(ImGuiCol_Text,1),plain,NULL);
  return true;
}
// How wide a reaction's emoji is drawn: a clan emoji's picture is a square of side, an unknown one its :name:.
static float clan_emoji_reaction_width(const social_snapshot* d,const char* emoji,float side){
  char name[33];social_id id;size_t end,length=strlen(emoji);
  if(!clan_emoji_token(emoji,0,length,name,&id,&end)||end!=length)return -1;
  if(clan_emoji_find(d,id))return side;
  char plain[40];snprintf(plain,sizeof(plain),":%s:",name);ImVec2 size;igCalcTextSize(&size,plain,NULL,false,-1);return size.x;
}
// One row of the suggestions: the picture, :name: and the clan's tag. True when clicked.
static bool clan_emoji_row(const social_snapshot* d,const social_clan_emoji* e,bool selected){
  char id[48];snprintf(id,sizeof(id),"##emoji_row_%u",e->id);float h=igGetFrameHeight();
  bool clicked=igSelectable_Bool(id,selected,0,(ImVec2){0,h});ImVec2 low;igGetItemRectMin(&low);ImDrawList* draw=igGetWindowDrawList();
  float side=h-4;clan_emoji_draw(draw,e->hash,(ImVec2){low.x+2,low.y+2},(ImVec2){low.x+2+side,low.y+2+side});
  const social_team* t=social_get_team(d,e->team);const char* tag=t?t->tag:e->tag;char label[80];snprintf(label,sizeof(label),":%s:",e->name);
  float y=low.y+(h-igGetTextLineHeight())*.5f;ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+side+10,y},igGetColorU32_Col(ImGuiCol_Text,1),label,NULL);
  if(tag[0]){ImVec2 size;igCalcTextSize(&size,label,NULL,false,-1);char bracket[24];snprintf(bracket,sizeof(bracket),"[%s]",tag);ImDrawList_AddText_Vec2(draw,(ImVec2){low.x+side+18+size.x,y},igGetColorU32_Col(ImGuiCol_TextDisabled,1),bracket,NULL);}
  return clicked;
}

// The clan dashboard's Emojis section: every member sees the clan's emojis; the owner and admins add them (a name
// and a picture), rename them, make them Public or Members only (one, or all at once), delete them, and buy more
// slots with the clan stash. The section came with the CLAN_EMOJIS New bubble on its entry in the dashboard's list.
static char clan_emoji_new_name[33];static char* clan_emoji_upload;static social_id clan_emoji_editing,clan_emoji_deleting;static char clan_emoji_rename[33];
static char clan_emoji_query[33];static bool clan_emoji_delete_ask;
// An icon glyph drawn centred in a box by its real bounds (icon fonts sit higher or lower than the text line).
static void clan_emoji_glyph(ImWchar icon,ImVec2 low,ImVec2 high,ImU32 color){
  const ImFontGlyph* g=ImFontBaked_FindGlyph(igGetFontBaked(),icon);if(!g)return;char utf[5];emoji_utf8(icon,utf);
  ImDrawList_AddText_Vec2(igGetWindowDrawList(),(ImVec2){roundf(low.x+(high.x-low.x-g->X0-g->X1)*.5f),roundf(low.y+(high.y-low.y-g->Y0-g->Y1)*.5f)},color,utf,NULL);
}
// A square button with a centred icon.
static bool clan_emoji_icon_button(const char* id,ImWchar icon,float side){
  bool clicked=igButton(id,(ImVec2){side,side});ImVec2 low,high;igGetItemRectMin(&low);igGetItemRectMax(&high);
  clan_emoji_glyph(icon,low,high,igGetColorU32_Col(ImGuiCol_Text,1));return clicked;
}
// A heading like igSeparatorText with a cogwheel button at its right end (the line stops before it). True when clicked.
static bool clan_emoji_heading_cog(const char* label,const char* id){
  ImVec2 at,room,text;igGetCursorScreenPos(&at);igGetContentRegionAvail(&room);igCalcTextSize(&text,label,NULL,false,-1);
  ImGuiStyle* style=igGetStyle();float h=igGetFrameHeight(),right=at.x+room.x,y=at.y+h*.5f,pad=style->SeparatorTextPadding.x,thick=style->SeparatorTextBorderSize;
  ImDrawList* draw=igGetWindowDrawList();ImU32 line=igGetColorU32_Col(ImGuiCol_Separator,1);
  if(pad>0)ImDrawList_AddLine(draw,(ImVec2){at.x,y},(ImVec2){at.x+pad-style->ItemSpacing.x,y},line,thick);
  ImDrawList_AddText_Vec2(draw,(ImVec2){at.x+pad,at.y+(h-text.y)*.5f},igGetColorU32_Col(ImGuiCol_Text,1),label,NULL);
  ImDrawList_AddLine(draw,(ImVec2){at.x+pad+text.x+style->ItemSpacing.x,y},(ImVec2){right-h-style->ItemSpacing.x-4,y},line,thick);
  igSetCursorScreenPos((ImVec2){right-h-4,at.y});
  bool clicked=clan_emoji_icon_button(id,0xe994,h);igSetCursorScreenPos((ImVec2){at.x,at.y+h+style->ItemSpacing.y});igDummy((ImVec2){1,0});
  return clicked;
}
// The emoji editor (clan_emoji_editor.inc, after sticker_ui.inc): Choose picture opens it, Use picture gives the PNG.
static void clan_emoji_editor_choose(void);static void clan_emoji_editor_reopen(void);static bool clan_emoji_editor_has(void);static void clan_emoji_editor_forget(void);static bool clan_emoji_editor_popup(char** asset);
static void draw_clan_emojis(const social_snapshot* d,const social_team* team,const social_membership* me){
  bool admin=me&&me->role!=SOCIAL_MEMBER&&!social_is_suspended(me);char text[256];
  igPushTextWrapPos(0);igTextDisabled("%s",LocalizeText("TEXT_CLAN_EMOJIS_HINT"));igPopTextWrapPos();
  int limit=team->emoji_limit>0?team->emoji_limit:3;
  snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_EMOJIS_SLOTS"),team->emoji_count,limit);centered_heading(text,(ImVec4){.85f,.88f,.92f,1});
  if(admin){
    // More slots, for the stash: dearer each time.
    char need[96];bool locked=team->emoji_slot_cost>0&&clan_level_blocks(team,4,limit+1,need,sizeof(need));
    if(locked){char label[140];snprintf(label,sizeof(label),"\ue98f  %s",need);center_row(action_width(label));igBeginDisabled(true);igButton(label,(ImVec2){0,0});igEndDisabled();
      if(igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))igSetTooltip("%s",need);}
    else if(team->emoji_slot_cost>0){char buy[120];snprintf(buy,sizeof(buy),LocalizeText("TEXT_CLAN_EMOJI_SLOT_BUY"),team->emoji_slot_cost);char label[140];snprintf(label,sizeof(label),"%s###emoji_slot_buy",buy);
      center_row(action_width(buy));bool short_of=team->stash<team->emoji_slot_cost;igBeginDisabled(short_of);
      if(colored_action(label,true))igOpenPopup_Str("##confirm_emoji_slot",0);igEndDisabled();
      if(short_of&&igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){char number[32];snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_STASH_NEEDS_TEXT"),points_text(team->emoji_slot_cost-team->stash,number,sizeof(number)));igSetTooltip("%s",text);}}
    else centered_heading(LocalizeText("TEXT_CLAN_EMOJI_SLOTS_MAX"),(ImVec4){.65f,.7f,.75f,1});
    {ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
      igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));
      if(igBeginPopupModal("##confirm_emoji_slot",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)){
        snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_EMOJI_SLOT_CONFIRM"),team->emoji_slot_cost);centered_heading(text,(ImVec4){.9f,.94f,1,1});igSpacing();
        const char* yes=LocalizeText("TEXT_STORE_BUY");center_row(action_width(yes)+igGetStyle()->ItemSpacing.x+action_width(LocalizeText("TEXT_CANCEL_19766ED6")));
        if(colored_action(LocalizeLabel("TEXT_STORE_BUY"),true)){run((social_command){.action=SOCIAL_BUY_EMOJI_SLOT,.team_id=team->id});igCloseCurrentPopup();}
        igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();
        igEndPopup();}
      igPopStyleVar(1);}
    // A new one: its name and its picture.
    igSeparatorText(LocalizeText("TEXT_CLAN_EMOJI_ADD"));
    if(team->emoji_count>=limit)centered_heading(LocalizeText("TEXT_CLAN_EMOJI_SLOTS_FULL"),(ImVec4){.65f,.7f,.75f,1});
    else{
      // Name, Choose picture and Add on one centred row; the chosen picture's preview centred under it.
      const char* pick=LocalizeLabel(clan_emoji_upload?"TEXT_CLAN_EMOJI_PICTURE_CHANGE":"TEXT_CLAN_EMOJI_PICTURE");const char* add=LocalizeLabel("TEXT_CLAN_EMOJI_ADD_BUTTON");
      float gap=igGetStyle()->ItemSpacing.x,name_w;{ImVec2 room;igGetContentRegionAvail(&room);name_w=fminf(260,room.x*.5f);}
      center_row(name_w+gap+action_width(pick)+gap+action_width(add));
      igSetNextItemWidth(name_w);igInputTextWithHint("##emoji_name",LocalizeText("TEXT_CLAN_EMOJI_NAME_HINT"),clan_emoji_new_name,sizeof(clan_emoji_new_name),ImGuiInputTextFlags_CharsNoBlank,NULL,NULL);
      // Choose picture opens the emoji editor (added later: the CLAN_EMOJI_EDITOR bubble on its corner until it is shown).
      igSameLine(0,-1);if(igButton(pick,(ImVec2){0,0}))clan_emoji_editor_choose();
      if(!ui_settings_seen("CLAN_EMOJI_EDITOR")){ImVec2 lo,hi;igGetItemRectMin(&lo);igGetItemRectMax(&hi);ui_settings_new_bubble_for(hi.x-ui_settings_new_bubble_width()*.5f,lo.y-6,12,"CLAN_EMOJI_EDITOR");}
      igSameLine(0,-1);igBeginDisabled(!clan_emoji_upload||strlen(clan_emoji_new_name)<2);
      if(colored_action(add,true)&&run((social_command){.action=SOCIAL_CLAN_EMOJI,.team_id=team->id,.value=SOCIAL_EMOJI_ADD,.text=clan_emoji_new_name,.asset=clan_emoji_upload})){free(clan_emoji_upload);clan_emoji_upload=NULL;clan_emoji_new_name[0]=0;clan_emoji_editor_forget();}
      igEndDisabled();
      { char* edited=NULL;if(clan_emoji_editor_popup(&edited)){free(clan_emoji_upload);clan_emoji_upload=edited;} }
      if(clan_emoji_upload){center_row(80);upload_preview(clan_emoji_upload,false);
        if(clan_emoji_editor_has()){const char* edit=LocalizeLabel("TEXT_CLAN_EMOJI_EDIT");center_row(action_width(edit));if(igButton(edit,(ImVec2){0,0}))clan_emoji_editor_reopen();}}
    }
  }
  // The list's heading, with (for the owner and admins) a cogwheel at its right end for what goes for all emojis.
  if(admin&&team->emoji_count){if(clan_emoji_heading_cog(LocalizeText("TEXT_CLAN_EMOJIS"),"##emoji_all_cog"))igOpenPopup_Str("##emoji_all",0);
    igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
    if(igBeginPopup("##emoji_all",0)){
      if(igSelectable_Bool(LocalizeLabel("TEXT_CLAN_EMOJI_ALL_PUBLIC"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_CLAN_EMOJI,.team_id=team->id,.value=SOCIAL_EMOJI_ALL_PUBLIC});
      if(igSelectable_Bool(LocalizeLabel("TEXT_CLAN_EMOJI_ALL_PRIVATE"),false,0,(ImVec2){0,0}))run((social_command){.action=SOCIAL_CLAN_EMOJI,.team_id=team->id,.value=SOCIAL_EMOJI_ALL_PRIVATE});
      igEndPopup();}
    igPopStyleVar(1);}
  else igSeparatorText(LocalizeText("TEXT_CLAN_EMOJIS"));
  if(!team->emoji_count){centered_heading(LocalizeText("TEXT_CLAN_EMOJIS_NONE"),(ImVec4){.65f,.7f,.75f,1});return;}
  // A search by name, centred on top of the list.
  {ImVec2 room;igGetContentRegionAvail(&room);float w=fminf(280,room.x*.7f);igSetCursorPosX(igGetCursorPosX()+(room.x-w)*.5f);igSetNextItemWidth(w);
    igInputTextWithHint("##emoji_search",LocalizeText("TEXT_CLAN_EMOJI_SEARCH"),clan_emoji_query,sizeof(clan_emoji_query),0,NULL,NULL);}
  igSpacing();
  char query[33];size_t ql=0;for(const char* c=clan_emoji_query;*c&&ql<32;c++)if(*c!=':'&&!isspace((unsigned char)*c))query[ql++]=(char)tolower((unsigned char)*c);query[ql]=0;
  int shown=0;
  for(int k=0;k<team->emoji_count;k++){const social_clan_emoji* e=&team->emojis[k];
    if(query[0]&&!strstr(e->name,query))continue;
    igPushID_Int((int)e->id);
    ImVec2 at,avail;igGetCursorScreenPos(&at);igGetContentRegionAvail(&avail);float side=40,right=at.x+avail.x;
    if(shown++&1)ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x,at.y-2},(ImVec2){right,at.y+side+2},0x0cffffff,4,0);
    if(!clan_emoji_draw(igGetWindowDrawList(),e->hash,(ImVec2){at.x+4,at.y},(ImVec2){at.x+4+side,at.y+side}))ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){at.x+4,at.y},(ImVec2){at.x+4+side,at.y+side},0x18ffffff,4,0);
    igDummy((ImVec2){side+8,side});igSameLine(0,8);igSetCursorPosY(igGetCursorPosY()+(side-igGetFrameHeight())*.5f);
    if(admin&&clan_emoji_editing==e->id){igSetNextItemWidth(200);bool enter=igInputText("##rename",clan_emoji_rename,sizeof(clan_emoji_rename),ImGuiInputTextFlags_CharsNoBlank|ImGuiInputTextFlags_EnterReturnsTrue,NULL,NULL);
      igSameLine(0,-1);if((colored_action(LocalizeLabel("TEXT_SAVE_1509F561"),true)||enter)&&run((social_command){.action=SOCIAL_CLAN_EMOJI,.team_id=team->id,.item_id=e->id,.value=SOCIAL_EMOJI_RENAME,.text=clan_emoji_rename}))clan_emoji_editing=0;
      igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0}))clan_emoji_editing=0;}
    else{char name[40];snprintf(name,sizeof(name),":%s:",e->name);igSetCursorPosY(igGetCursorPosY()+(igGetFrameHeight()-igGetTextLineHeight())*.5f);igTextUnformatted(name,NULL);
      // Members only: a lock; a Public one shows nothing.
      if(!e->is_public){igSameLine(0,10);ImVec2 low;igGetCursorScreenPos(&low);float t=igGetTextLineHeight();igDummy((ImVec2){t,t});
        clan_emoji_glyph(0xe98f,low,(ImVec2){low.x+t,low.y+t},igGetColorU32_Col(ImGuiCol_TextDisabled,1));if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CLAN_EMOJI_MEMBERS_ONLY"));}}
    // Its own cogwheel at the row's right end: Public, Rename and Delete.
    if(admin&&clan_emoji_editing!=e->id){float h=igGetFrameHeight();igSameLine(0,0);igSetCursorScreenPos((ImVec2){right-h-4,at.y+(side-h)*.5f});
      if(clan_emoji_icon_button("##emoji_cog",0xe994,h))igOpenPopup_Str("##emoji_one",0);
      igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){12,10}));
      if(igBeginPopup("##emoji_one",0)){char name[40];snprintf(name,sizeof(name),":%s:",e->name);igTextDisabled("%s",name);igSeparator();
        bool pub=e->is_public;if(igCheckbox(LocalizeLabel("TEXT_CLAN_EMOJI_PUBLIC"),&pub))run((social_command){.action=SOCIAL_CLAN_EMOJI,.team_id=team->id,.item_id=e->id,.value=pub?SOCIAL_EMOJI_PUBLIC:SOCIAL_EMOJI_PRIVATE});
        if(igSelectable_Bool(LocalizeLabel("TEXT_CLAN_EMOJI_RENAME"),false,0,(ImVec2){0,0})){clan_emoji_editing=e->id;snprintf(clan_emoji_rename,sizeof(clan_emoji_rename),"%s",e->name);}
        igPushStyleColor_Vec4(ImGuiCol_Text,(ImVec4){1,.45f,.45f,1});
        if(igSelectable_Bool(LocalizeLabel("TEXT_DELETE_E2D0A549"),false,0,(ImVec2){0,0})){clan_emoji_deleting=e->id;clan_emoji_delete_ask=true;}
        igPopStyleColor(1);igEndPopup();}
      igPopStyleVar(1);}
    // The delete confirmation, opened outside the cogwheel's menu (which has closed by then).
    if(clan_emoji_delete_ask&&clan_emoji_deleting==e->id){igOpenPopup_Str("##confirm_emoji_delete",0);clan_emoji_delete_ask=false;}
    if(clan_emoji_deleting==e->id){ImGuiViewport* viewport=igGetMainViewport();igSetNextWindowPos((ImVec2){viewport->Pos.x+viewport->Size.x*.5f,viewport->Pos.y+viewport->Size.y*.5f},ImGuiCond_Appearing,(ImVec2){.5f,.5f});
      igPushStyleVar_Vec2(ImGuiStyleVar_WindowPadding,ui_social_window_padding((ImVec2){20,16}));
      if(igBeginPopupModal("##confirm_emoji_delete",NULL,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoSavedSettings)){
        char name[40];snprintf(name,sizeof(name),":%s:",e->name);snprintf(text,sizeof(text),LocalizeText("TEXT_CLAN_EMOJI_DELETE_CONFIRM"),name);centered_heading(text,(ImVec4){.9f,.94f,1,1});igSpacing();
        center_row(action_width(LocalizeText("TEXT_DELETE_E2D0A549"))+igGetStyle()->ItemSpacing.x+action_width(LocalizeText("TEXT_CANCEL_19766ED6")));
        if(colored_action(LocalizeLabel("TEXT_DELETE_E2D0A549"),false)){run((social_command){.action=SOCIAL_CLAN_EMOJI,.team_id=team->id,.item_id=e->id,.value=SOCIAL_EMOJI_DELETE});clan_emoji_deleting=0;igCloseCurrentPopup();}
        igSameLine(0,-1);if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){0,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false)){clan_emoji_deleting=0;igCloseCurrentPopup();}
        igEndPopup();}
      igPopStyleVar(1);}
    igSetCursorScreenPos((ImVec2){at.x,at.y+side+6});igDummy((ImVec2){1,1});
    igPopID();}
  if(!shown)centered_heading(LocalizeText("TEXT_CLAN_EMOJI_SEARCH_NONE"),(ImVec4){.65f,.7f,.75f,1});
}
