// Voice messages (backend chat_voice.go; user, 2026-11-21). Verified players and up send them where a picture can be
// sent: 3 an hour kept 24 hours, VIP 10 kept 7 days, permanent VIP 60 kept 30 days (the server counts and refuses).
// A voice message's text, "Sent a voice message", is what older clients show; Message.Voice names its MP3 file, its
// length, its waveform and when the server deletes it.
//
// Recording: the + menu's Voice message row. Windows' own media interface (MCI "waveaudio") records the default
// microphone as 16 kHz mono WAV into CHAT_VOICE_RECORDING while the chat's input row shows the recording (a red dot,
// the time, a live level), a bin that throws it away and Send; at CHAT_VOICE_MAX_MS it is sent by itself. The server
// turns it into a small MP3.
// Playing: a bubble with play/pause, a seekable waveform, and a duration with an expiration tooltip.
// The file is loaded from /v1/chat-voice?n=<name> into CHAT_VOICE_CACHE (kept
// until it expires) and played with MCI "mpegvideo", the clan signal's way; one at a time.
#define CHAT_VOICE_CACHE "app/res/user/cache/chat-voices"
#define CHAT_VOICE_RECORDING "app/res/user/cache/voice-recording.wav"
#define CHAT_VOICE_MAX_MS 60000
#define CHAT_VOICE_MIN_MS 600
#define CHAT_VOICE_MAX_BYTES (3*1024*1024)
#define CHAT_VOICE_SLOTS 8
#define CHAT_VOICE_LEVELS 48
// state: 0 free, 1 loading, 2 ready, 3 failed.
typedef struct chat_voice_file{char name[80],url[512],token[65];volatile long state;double used;}chat_voice_file;
static chat_voice_file chat_voice_files[CHAT_VOICE_SLOTS];
static struct{bool on,music;ImGuiID owner;social_channel channel;social_id target,reply;double started;int frame;float levels[CHAT_VOICE_LEVELS];int level_count;float peak;double level_at;}cv_rec;
static struct{char name[80];bool paused;double asked;}cv_play;
static char cv_want[80]; // the voice message to play once its file is loaded

static bool chat_voice_name_ok(const char* name){
  size_t n=strlen(name);if(n<40||n>=80||strcmp(name+n-4,".mp3"))return false;
  for(size_t i=0;i<n-4;i++){char c=name[i];if(!(c>='0'&&c<='9')&&!(c>='a'&&c<='f')&&c!='-')return false;}
  return true;}
static void chat_voice_time(int ms,char* out,size_t size){int s=(ms+500)/1000;snprintf(out,size,"%d:%02d",s/60,s%60);}

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
static void cv_mci_path(const char* path,char* out,size_t size){snprintf(out,size,"%s",path);for(char* c=out;*c;c++)if(*c=='/')*c='\\';}
static bool cv_mci(const char* command){return mciSendStringA(command,NULL,0,NULL)==0;}
static long cv_mci_number(const char* command){char out[32]="";if(mciSendStringA(command,out,sizeof(out),NULL))return -1;return atol(out);}
// Loads a voice message into the cache (or finds it there).
static DWORD WINAPI chat_voice_worker(void* arg){
  chat_voice_file* v=arg;bool ok=false;char path[200];snprintf(path,sizeof(path),CHAT_VOICE_CACHE "/%s",v->name);
  if(GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES)ok=true;
  else{social_https_job* job=social_https_begin(v->url,v->token,NULL);
    if(job){while(!InterlockedCompareExchange(&job->done,0,0))Sleep(15);
      if(job->status==200&&job->response&&job->length>64&&job->length<=8u*1024*1024){
        CreateDirectoryA("app/res/user",NULL);CreateDirectoryA("app/res/user/cache",NULL);CreateDirectoryA(CHAT_VOICE_CACHE,NULL);
        char temp[208];snprintf(temp,sizeof(temp),"%s.part",path);FILE* out=fopen(temp,"wb");
        if(out){bool written=fwrite(job->response,1,job->length,out)==job->length;fclose(out);ok=written&&MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING);if(!ok)DeleteFileA(temp);}}
      social_https_release(job);}}
  InterlockedExchange(&v->state,ok?2:3);return 0;}
// Once per run: the kept voice messages that expired are deleted.
static void chat_voice_cache_sweep(void){
  static bool swept;if(swept)return;swept=true;
  WIN32_FIND_DATAA found;HANDLE h=FindFirstFileA(CHAT_VOICE_CACHE "/*",&found);if(h==INVALID_HANDLE_VALUE)return;time_t now=time(NULL);
  do{if(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;time_t expires=chat_image_expiry(found.cFileName);
    if(!expires||expires<=now){char path[400];snprintf(path,sizeof(path),CHAT_VOICE_CACHE "/%s",found.cFileName);DeleteFileA(path);}}while(FindNextFileA(h,&found));
  FindClose(h);}
// The voice message's file, loading it when it is new; NULL when there is no room right now.
static chat_voice_file* chat_voice_get(const char* name){
  double now=igGetTime();chat_voice_cache_sweep();if(!chat_voice_name_ok(name))return NULL;
  chat_voice_file* place=NULL;
  for(int i=0;i<CHAT_VOICE_SLOTS;i++){chat_voice_file* v=&chat_voice_files[i];
    if(v->state&&!strcmp(v->name,name)){v->used=now;return v;}
    if(!v->state){if(!place||place->state)place=v;}
    else if(v->state>=2&&(!place||(place->state&&v->used<place->used)))place=v;}
  if(!place)return NULL;
  char path[160];snprintf(path,sizeof(path),"/v1/chat-voice?n=%s",name);
  memset(place,0,sizeof(*place));if(!social_remote_address(&service,path,place->url,sizeof(place->url)))return NULL;
  snprintf(place->name,sizeof(place->name),"%s",name);snprintf(place->token,sizeof(place->token),"%s",service.session.token);place->used=now;place->state=1;
  HANDLE thread=CreateThread(NULL,0,chat_voice_worker,place,0,NULL);if(thread)CloseHandle(thread);else place->state=3;
  return place;}
static void chat_voice_stop(void){if(cv_play.name[0])cv_mci("close vlither_voice");cv_play.name[0]=0;cv_play.paused=false;}
// Plays a loaded voice message from at (milliseconds).
static void chat_voice_start(const char* name,long at){
  chat_voice_stop();char path[200],mci[320];snprintf(path,sizeof(path),CHAT_VOICE_CACHE "/%s",name);cv_mci_path(path,path,sizeof(path));
  snprintf(mci,sizeof(mci),"open \"%s\" type mpegvideo alias vlither_voice",path);
  if(!cv_mci(mci)){show_toast(LocalizeText("TEXT_CHAT_VOICE_PLAY_FAILED"),true);return;}
  cv_mci("set vlither_voice time format milliseconds");
  if(at>0){snprintf(mci,sizeof(mci),"seek vlither_voice to %ld",at);cv_mci(mci);}
  if(!cv_mci("play vlither_voice")){cv_mci("close vlither_voice");show_toast(LocalizeText("TEXT_CHAT_VOICE_PLAY_FAILED"),true);return;}
  snprintf(cv_play.name,sizeof(cv_play.name),"%s",name);cv_play.paused=false;}
static long chat_voice_position(void){return cv_play.name[0]?cv_mci_number("status vlither_voice position"):-1;}
// Each frame: a voice message that played to its end is closed; one waited for starts once loaded; a recording whose
// chat is no longer drawn is thrown away.
static void chat_voice_frame(void){
  if(cv_play.name[0]&&!cv_play.paused){char mode[32]="";if(mciSendStringA("status vlither_voice mode",mode,sizeof(mode),NULL)||!strcmp(mode,"stopped"))chat_voice_stop();}
  if(cv_want[0]){chat_voice_file* v=chat_voice_get(cv_want);if(!v||v->state==3){if(v)show_toast(LocalizeText("TEXT_CHAT_VOICE_PLAY_FAILED"),true);cv_want[0]=0;}else if(v->state==2){chat_voice_start(cv_want,0);cv_want[0]=0;}}
  if(cv_rec.on&&igGetFrameCount()-cv_rec.frame>3){cv_mci("close vlither_record");cv_rec.on=false;}}
static bool chat_voice_record_start(social_channel channel,social_id target,social_id reply,ImGuiID owner,bool music){
  chat_voice_stop();cv_mci("close vlither_record");
  if(!cv_mci("open new type waveaudio alias vlither_record")){show_toast(LocalizeText("TEXT_CHAT_VOICE_NO_MIC"),true);return false;}
  cv_mci("set vlither_record format tag pcm");
  cv_mci("set vlither_record channels 1 samplespersec 16000 bitspersample 16 alignment 2 bytespersec 32000");
  cv_mci("set vlither_record time format milliseconds");
  if(!cv_mci("record vlither_record")){cv_mci("close vlither_record");show_toast(LocalizeText("TEXT_CHAT_VOICE_NO_MIC"),true);return false;}
  memset(&cv_rec,0,sizeof(cv_rec));cv_rec.on=true;cv_rec.owner=owner;cv_rec.channel=channel;cv_rec.music=music;cv_rec.target=target;cv_rec.reply=reply;cv_rec.started=igGetTime();cv_rec.frame=igGetFrameCount();cv_rec.peak=1;
  return true;}
static void chat_voice_record_cancel(void){if(cv_rec.on)cv_mci("close vlither_record");cv_rec.on=false;}
// Stops the recording and sends it. True when it went to the server.
static bool chat_voice_record_send(void){
  if(!cv_rec.on)return false;
  long length=cv_mci_number("status vlither_record length");cv_mci("stop vlither_record");
  CreateDirectoryA("app/res/user",NULL);CreateDirectoryA("app/res/user/cache",NULL);
  char path[200],mci[260];cv_mci_path(CHAT_VOICE_RECORDING,path,sizeof(path));snprintf(mci,sizeof(mci),"save vlither_record \"%s\"",path);
  bool saved=cv_mci(mci);cv_mci("close vlither_record");cv_rec.on=false;
  if(length>=0&&length<CHAT_VOICE_MIN_MS){show_toast(LocalizeText("TEXT_CHAT_VOICE_TOO_SHORT"),true);DeleteFileA(CHAT_VOICE_RECORDING);return false;}
  if(!saved){show_toast(LocalizeText("TEXT_CHAT_VOICE_NO_MIC"),true);return false;}
  FILE* f=fopen(CHAT_VOICE_RECORDING,"rb");if(!f){show_toast(LocalizeText("TEXT_CHAT_VOICE_NO_MIC"),true);return false;}
  fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);bool sent=false;
  if(size>64&&size<=CHAT_VOICE_MAX_BYTES){unsigned char* data=malloc((size_t)size);
    if(data&&fread(data,1,(size_t)size,f)==(size_t)size){size_t room=4*((size_t)size+2)/3+1;char* encoded=malloc(room);
      if(encoded){mg_base64_encode(data,(size_t)size,encoded,room);
        sent=send_chat_command((social_command){.action=cv_rec.music?SOCIAL_MUSIC_CHAT:SOCIAL_SEND_VOICE,.value=cv_rec.music?10:0,.item_id=cv_rec.target,.channel=cv_rec.channel,.team_id=cv_rec.target,.user_id=cv_rec.target,.asset=encoded,.reply_id=cv_rec.reply});free(encoded);}}
    free(data);}
  else show_toast(LocalizeText("TEXT_CHAT_VOICE_TOO_LONG"),true);
  fclose(f);DeleteFileA(CHAT_VOICE_RECORDING);
  if(sent)show_toast(LocalizeText("TEXT_CHAT_VOICE_SENDING"),false);
  return sent;}
static long chat_voice_record_ms(void){long ms=cv_mci_number("status vlither_record position");return ms>=0?ms:(long)((igGetTime()-cv_rec.started)*1000);}
static float chat_voice_record_level(void){long level=cv_mci_number("status vlither_record level");return level>=0?(float)level:-1;}
#else
static chat_voice_file* chat_voice_get(const char* name){(void)name;return NULL;}
static void chat_voice_stop(void){}
static void chat_voice_start(const char* name,long at){(void)name;(void)at;}
static long chat_voice_position(void){return -1;}
static void chat_voice_frame(void){}
static bool chat_voice_record_start(social_channel channel,social_id target,social_id reply,ImGuiID owner,bool music){(void)channel;(void)target;(void)reply;(void)owner;(void)music;show_toast(LocalizeText("TEXT_CHAT_VOICE_NO_MIC"),true);return false;}
static void chat_voice_record_cancel(void){cv_rec.on=false;}
static bool chat_voice_record_send(void){cv_rec.on=false;return false;}
static long chat_voice_record_ms(void){return 0;}
static float chat_voice_record_level(void){return -1;}
#endif
static bool chat_voice_recording(ImGuiID owner){return cv_rec.on&&cv_rec.owner==owner;}
// The recording, drawn in place of the chat's input row: the bin, the red dot with the time and the live level, Send.
// True when it was sent.
static bool chat_voice_record_bar(ImGuiID owner){
  if(!chat_voice_recording(owner))return false;
  cv_rec.frame=igGetFrameCount();
  float side=igGetFrameHeight();ImVec2 room;igGetContentRegionAvail(&room);ImGuiStyle* style=igGetStyle();
  bool sent=false;long ms=chat_voice_record_ms();
  if(ms>=CHAT_VOICE_MAX_MS)return chat_voice_record_send();
  if(icon_button("##voice_cancel",0xe9ac,side)){chat_voice_record_cancel();return false;}
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CHAT_VOICE_CANCEL"));
  if(igIsKeyPressed_Bool(ImGuiKey_Escape,false)){chat_voice_record_cancel();return false;}
  igSameLine(0,-1);
  float w=fmaxf(80,room.x-2*(side+style->ItemSpacing.x));ImVec2 at;igGetCursorScreenPos(&at);igDummy((ImVec2){w,side});
  ImDrawList* draw=igGetWindowDrawList();ImDrawList_AddRectFilled(draw,at,(ImVec2){at.x+w,at.y+side},0x14ffffff,side*.5f,0);
  // The red dot blinks once a second; then the time.
  float r=side*.18f;ImVec2 dot={at.x+side*.5f,at.y+side*.5f};
  if(fmod(igGetTime(),1.0)<.6)ImDrawList_AddCircleFilled(draw,dot,r,0xff3c3cff,16);
  char time_text[16];chat_voice_time((int)ms,time_text,sizeof(time_text));ImVec2 ts;igCalcTextSize(&ts,"0:00",NULL,false,-1);
  ImDrawList_AddText_Vec2(draw,(ImVec2){dot.x+r+6,at.y+(side-ts.y)*.5f},0xffffffff,time_text,NULL);
  // The level: a bar a twentieth of a second, scrolling to the left.
  if(igGetTime()-cv_rec.level_at>=.05){cv_rec.level_at=igGetTime();float level=chat_voice_record_level();
    if(level<0)level=(float)(.3+.25*sin(igGetTime()*9)+.2*sin(igGetTime()*23));
    cv_rec.peak=fmaxf(cv_rec.peak*.995f,level);
    memmove(cv_rec.levels,cv_rec.levels+1,sizeof(float)*(CHAT_VOICE_LEVELS-1));cv_rec.levels[CHAT_VOICE_LEVELS-1]=cv_rec.peak>0?level/cv_rec.peak:0;if(cv_rec.level_count<CHAT_VOICE_LEVELS)cv_rec.level_count++;}
  float left=dot.x+r+12+ts.x,right=at.x+w-side*.5f,bar=3,gap=2;int bars=(int)fminf(CHAT_VOICE_LEVELS,floorf((right-left)/(bar+gap)));
  for(int i=0;i<bars;i++){float v=cv_rec.levels[CHAT_VOICE_LEVELS-bars+i];float h=fmaxf(2,(side-8)*fminf(1,sqrtf(fmaxf(0,v))));float x=right-(bars-i)*(bar+gap);
    ImDrawList_AddRectFilled(draw,(ImVec2){x,at.y+(side-h)*.5f},(ImVec2){x+bar,at.y+(side+h)*.5f},0xc0ffffff,1,0);}
  {char left_text[64];snprintf(left_text,sizeof(left_text),LocalizeText("TEXT_CHAT_VOICE_RECORDING_TIP"),CHAT_VOICE_MAX_MS/1000);if(igIsItemHovered(0))igSetTooltip("%s",left_text);}
  igSameLine(0,-1);
  igPushStyleColor_Vec4(ImGuiCol_Button,(ImVec4){.18f,.55f,.33f,1});igPushStyleColor_Vec4(ImGuiCol_ButtonHovered,(ImVec4){.22f,.66f,.4f,1});
  if(icon_button("##voice_send",0xea3c,side))sent=chat_voice_record_send();
  igPopStyleColor(2);
  if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_CHAT_VOICE_SEND"));
  if(igIsKeyPressed_Bool(ImGuiKey_Enter,false)||igIsKeyPressed_Bool(ImGuiKey_KeypadEnter,false))sent=chat_voice_record_send();
  return sent;}
static void chat_voice_message(const social_message* m,float room){
  if(m->voice.expires<=time(NULL)){igTextDisabled("%s",LocalizeText("TEXT_CHAT_VOICE_EXPIRED"));return;}
  igPushID_Int((int)m->id);
  const ImU32 orange=0xff187bff,ink=0xff0d1117;
  const int bars=40;
  const float padding=8,gap=10;
  float h=fmaxf(50,igGetFrameHeight()+14),button=h-14;
  ImVec2 ts;igCalcTextSize(&ts,"0:00",NULL,false,-1);
  float controls_w=padding+button+gap+ts.x+12;
  float wave_w=fminf(200,fmaxf(0,room-controls_w-gap));
  float w=controls_w+(wave_w>0?gap+wave_w:0);
  ImVec2 at;igGetCursorScreenPos(&at);ImVec2 end={at.x+w,at.y+h};ImDrawList* draw=igGetWindowDrawList();
  bool mine=!strcmp(cv_play.name,m->voice.name),waiting=!strcmp(cv_want,m->voice.name),playing=mine&&!cv_play.paused;
  long position=mine?chat_voice_position():-1;float done=position>0&&m->voice.duration>0?fminf(1,(float)position/(float)m->voice.duration):0;
  ImDrawList_AddRectFilled(draw,at,end,ink,h*.4f,0);
  ImDrawList_AddRect(draw,at,end,0xff18202c,h*.4f,0,1);
  // Play / pause.
  ImVec2 middle={at.x+padding+button*.5f,at.y+h*.5f};igSetCursorScreenPos((ImVec2){middle.x-button*.5f,middle.y-button*.5f});
  bool press=igInvisibleButton("##voice_play",(ImVec2){button,button},0),hot=igIsItemHovered(0);
  ImDrawList_AddCircleFilled(draw,middle,button*.5f,hot?0xff3698ff:orange,32);
  if(waiting){float a=(float)igGetTime()*6;ImDrawList_PathArcTo(draw,middle,button*.24f,a,a+4.2f,16);ImDrawList_PathStroke(draw,ink,0,2);}
  else {
    float x=middle.x,y=middle.y,r=button*.13f;
    if(playing){
      ImDrawList_AddRectFilled(draw,(ImVec2){x-r,y-r},(ImVec2){x-r*.25f,y+r},ink,0,0);
      ImDrawList_AddRectFilled(draw,(ImVec2){x+r*.25f,y-r},(ImVec2){x+r,y+r},ink,0,0);
    }else ImDrawList_AddTriangleFilled(draw,(ImVec2){x-r*.55f,y-r},(ImVec2){x-r*.55f,y+r},(ImVec2){x+r*1.2f,y},ink);
  }
  if(hot){igSetMouseCursor(ImGuiMouseCursor_Hand);igSetTooltip("%s",LocalizeText(playing?"TEXT_CHAT_VOICE_PAUSE":"TEXT_CHAT_VOICE_PLAY"));}
  if(press){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    if(playing){cv_mci("pause vlither_voice");cv_play.paused=true;}
    else if(mine){if(!cv_mci("resume vlither_voice")&&!cv_mci("play vlither_voice"))chat_voice_stop();else cv_play.paused=false;}
    else{chat_voice_file* v=chat_voice_get(m->voice.name);if(v&&v->state==2)chat_voice_start(m->voice.name,0);else snprintf(cv_want,sizeof(cv_want),"%s",m->voice.name);}
#else
    show_toast(LocalizeText("TEXT_CHAT_VOICE_PLAY_FAILED"),true);
#endif
  }
  // The waveform.
  float wx=at.x+padding+button+gap,mid=middle.y;
  bool seek=false;
  if(wave_w>0){
    float step=wave_w/bars,bar=step*.6f,top=h-22;
    igSetCursorScreenPos((ImVec2){wx,at.y});seek=igInvisibleButton("##voice_wave",(ImVec2){wave_w,h},0);
    if(igIsItemHovered(0))igSetMouseCursor(ImGuiMouseCursor_Hand);
    for(int i=0;i<bars;i++){
      char c=m->voice.wave[i];int v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:0;
      float bh=fmaxf(3,top*(v/15.f)),x=wx+i*step+(step-bar)*.5f;
      ImDrawList_AddRectFilled(draw,(ImVec2){x,mid-bh*.5f},(ImVec2){x+bar,mid+bh*.5f},(i+.5f)/bars<=done?orange:0xff18396b,1,0);
    }
  }
  if(seek&&m->voice.duration>0){float f=fminf(1,fmaxf(0,(igGetIO_Nil()->MousePos.x-wx)/wave_w));long to=(long)(f*m->voice.duration);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    if(mine){char mci[64];snprintf(mci,sizeof(mci),"seek vlither_voice to %ld",to);cv_mci(mci);if(cv_mci("play vlither_voice"))cv_play.paused=false;}
    else{chat_voice_file* v=chat_voice_get(m->voice.name);if(v&&v->state==2)chat_voice_start(m->voice.name,to);else snprintf(cv_want,sizeof(cv_want),"%s",m->voice.name);}
#else
    (void)to;
#endif
  }
  // The time: where it is while playing, else its length.
  char time_text[16];chat_voice_time(mine&&position>=0?(int)position:m->voice.duration,time_text,sizeof(time_text));
  ImVec2 time_at={end.x-12-ts.x,at.y+(h-ts.y)*.5f};
  ImDrawList_AddText_Vec2(draw,time_at,mine?0xffe1e8f2:0xff8795a6,time_text,NULL);
  if(igIsWindowHovered(0)&&igIsMouseHoveringRect((ImVec2){time_at.x,at.y},end,true)){
    char left[48];chat_image_time_left(m->voice.expires,left,sizeof(left));
    igSetTooltip(LocalizeText("TEXT_CHAT_IMAGE_DELETED_IN"),left);
  }
  igSetCursorScreenPos(at);igDummy((ImVec2){w,h});
  igPopID();}
