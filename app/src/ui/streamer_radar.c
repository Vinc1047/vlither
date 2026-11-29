#include "streamer_radar.h"
#include "stream_player.h"
#include "../external/mongoose.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// See streamer_radar.h. The reading itself is the script below, run inside the player's frame (the stream's own
// document, where its <video> is) every READ_MS: it copies the minimap's square of the current picture into a
// RADAR_CROP-pixel canvas, keeps the near-white pixels inside its circle, groups them, and takes the brightest compact
// group as the streamer's dot. Slither.io draws the player's own place as the one white dot of its minimap.
#define READ_MS 250
#define READ_TIMEOUT_MS 8000
// Without a frame or a picture for this long after starting, the stream did not load.
#define LOAD_TIMEOUT_MS 30000
// A dot not seen again for this long is lost.
#define LOST_MS 3000
#define MIN_CONFIDENCE .35f
#define JUMP_DISTANCE .2f
#define JUMP_STABLE_RADIUS .1f
#define JUMP_CONFIRM_MS 1000
#define JUMP_MAX_GAP_MS (READ_MS * 3)

static const char* const radar_script =
    "(function(C,S,X,Y,Z,P,F,D,A){try{"
    "var vs=document.querySelectorAll('video'),v=null;for(var i=0;i<vs.length;i++)if(vs[i].videoWidth>0){v=vs[i];break;}if(!v)v=vs[0];"
    "if(!v)return {s:'novideo'};"
    "if(v.paused&&v.readyState>=1){var pl=v.play();if(pl&&pl.catch)pl.catch(function(){});}"
    "if(v.readyState<2||!v.videoWidth)return {s:'loading'};"
    "var W=v.videoWidth,H=v.videoHeight,N=96,side,sx,sy,m=0.012*H;"
    "if(C==4){side=Z*H;sx=X*W-side/2;sy=Y*H-side/2;}else{side=S*H;sx=(C==0||C==2)?W-side-m:m;sy=(C==0||C==1)?H-side-m:m;}"
    "var g=window.__vlradar||(window.__vlradar={c:document.createElement('canvas'),f:document.createElement('canvas')});"
    // Their sound, measured by an analyser between the video and the speakers (the web view's own mute decides
    // whether it is heard): its level 20 times a second. Sound is loud enough and changing; static hiss is steady.
    "if(g.au&&g.au.v&&g.au.v!==v){clearInterval(g.au.t);g.au=null;}"
    "if(!g.au){g.au={};try{var AC=window.AudioContext||window.webkitAudioContext,ac=new AC(),src=ac.createMediaElementSource(v),an=ac.createAnalyser();an.fftSize=1024;src.connect(an);an.connect(ac.destination);"
    "var au=g.au={ac:ac,an:an,buf:new Float32Array(1024),lv:[],v:v};au.t=setInterval(function(){au.an.getFloatTimeDomainData(au.buf);var e=0;for(var i6=0;i6<au.buf.length;i6++)e+=au.buf[i6]*au.buf[i6];"
    "au.lv.push(10*Math.log10(e/au.buf.length+1e-12));if(au.lv.length>20)au.lv.shift();},50);}catch(ea){g.au={fail:1};}}"
    // Whether it is heard is the web view's mute alone: the player itself is unmuted (it starts muted to autoplay).
    "if(g.au.ac&&g.au.ac.state==='suspended')g.au.ac.resume();if(v.muted)v.muted=false;try{var mp=document.getElementById('movie_player');if(mp&&mp.isMuted&&mp.isMuted())mp.unMute();}catch(eu){}"
    "g.c.width=N;g.c.height=N;var cx=g.c.getContext('2d',{willReadFrequently:true});cx.fillStyle='#000';cx.fillRect(0,0,N,N);"
    "cx.drawImage(v,sx,sy,side,side,0,0,N,N);"
    "var d=cx.getImageData(0,0,N,N).data,mask=new Uint8Array(N*N),sc0=new Float32Array(N*N),h=N/2,rr=h*h*1.04,DR=D>>16&255,DG=D>>8&255,DB=D&255;"
    // The dot's colour inside the minimap's circle: near-white by default, else close to the colour picked for it.
    // Each such pixel's score: its brightness (white), or how close it is (a picked colour).
    "for(var yy=0;yy<N;yy++)for(var xx=0;xx<N;xx++){var dx=xx+.5-h,dy=yy+.5-h;if(dx*dx+dy*dy>rr)continue;"
    "var k=(yy*N+xx)*4;if(D<0){var mn=Math.min(d[k],d[k+1],d[k+2]),mx=Math.max(d[k],d[k+1],d[k+2]);if(mn>=175&&mx-mn<=60){mask[yy*N+xx]=1;sc0[yy*N+xx]=(d[k]+d[k+1]+d[k+2])/3;}}"
    "else{var er=d[k]-DR,eg=d[k+1]-DG,eb=d[k+2]-DB,e2=er*er+eg*eg+eb*eb;if(e2<=4900){mask[yy*N+xx]=1;sc0[yy*N+xx]=255-Math.sqrt(e2);}}}"
    // Their groups: small and compact ones only (text and rims are bigger).
    "var blobs=[],st=[];for(var s0=0;s0<N*N;s0++){if(mask[s0]!==1)continue;mask[s0]=2;st.push(s0);var n=0,ax=0,ay=0,x0=N,x1=0,y0=N,y1=0,br=0;"
    "while(st.length){var q=st.pop(),qx=q%N,qy=(q/N)|0;n++;ax+=qx;ay+=qy;if(qx<x0)x0=qx;if(qx>x1)x1=qx;if(qy<y0)y0=qy;if(qy>y1)y1=qy;br+=sc0[q];"
    "var nb=[q-1,q+1,q-N,q+N];for(var j=0;j<4;j++){var t=nb[j];if(t<0||t>=N*N)continue;if(j<2&&((t/N)|0)!==qy)continue;if(mask[t]===1){mask[t]=2;st.push(t);}}}"
    "var bw=x1-x0+1,bh=y1-y0+1;if(n<=Math.max(4,N*N*0.008)&&bw<=12&&bh<=12)blobs.push({n:n,x:ax/n,y:ay/n,b:br/n,r:Math.min(bw,bh)/Math.max(bw,bh)});}"
    "var best=null,score=-1,second=0;for(var i2=0;i2<blobs.length;i2++){var o=blobs[i2],sc=o.b*Math.min(o.n,9)*(.5+o.r/2);if(sc>score){second=score>0?score:0;score=sc;best=o;}else if(sc>second)second=sc;}"
    "var behind=-1;try{var sk=v.seekable;if(sk&&sk.length){var e=sk.end(sk.length-1)-v.currentTime;if(isFinite(e)&&e>=0&&e<3600)behind=e;}}catch(e2){}"
    "var out={s:'ok',w:W,h:H,b:behind,n:blobs.length,r:[sx/W,sy/H,side/W,side/H]};"
    // The expensive spatial search runs in the stream's renderer, at most once a second and only on request.
    "if(A&&typeof vlitherDetectRadar==='function'&&!(Date.now()<g.autoNext)){g.autoNext=Date.now()+1000;"
    "var ah=Math.min(288,Math.round(512*H/W)),aw=Math.round(ah*W/H),ac=g.a||(g.a=document.createElement('canvas'));ac.width=aw;ac.height=ah;"
    "var ax=ac.getContext('2d',{willReadFrequently:true});ax.drawImage(v,0,0,W,H,0,0,aw,ah);out.as=1;var ad=vlitherDetectRadar(ax.getImageData(0,0,aw,ah).data,aw,ah);"
    "if(ad)out.ad=[ad.x,ad.y,ad.size,ad.confidence];}"
    "if(best){out.x=(best.x+.5)/h-1;out.y=(best.y+.5)/h-1;out.c=Math.max(0,Math.min(1,(best.n>=2?1:.6)*(.5+best.r/2)*(blobs.length<2?1:Math.min(1,(score-second)/score+.25))));}"
    "var b64=function(a){var s='';for(var i3=0;i3<a.length;i3+=32768)s+=String.fromCharCode.apply(null,a.subarray(i3,i3+32768));return btoa(s);};"
    "if(P)out.p=b64(d);"
    // Their server's address, shown as text by most streams (top left, or by the minimap): Edge's text detector (Windows'
    // own OCR) on those places every 2 s, in the background; the last one read in the last minute goes with the reading.
    "var fixip=function(t){t=t.replace(/[Oo]/g,'0').replace(/[Il|]/g,'1').replace(/[,;]/g,'.').replace(/\\s+/g,'');var mm=t.match(/(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3}):(\\d{2,5})/);"
    "if(!mm)return null;for(var i4=1;i4<5;i4++)if(+mm[i4]>255)return null;return mm[1]+'.'+mm[2]+'.'+mm[3]+'.'+mm[4]+':'+mm[5];};"
    "var now=Date.now();if(typeof TextDetector!=='undefined'&&!g.noocr){out.o=1;if(!g.busy&&!(now<g.next)){g.busy=true;g.next=now+2000;try{var td=g.td||(g.td=new TextDetector());"
    "var spots=[[0,0,W*.4,H*.22],[sx-side*.3,sy+side,side*1.6,H*.14],[sx-side*.3,sy-H*.12,side*1.6,H*.12]];"
    "var jobs=spots.map(function(q){var x0=Math.max(0,q[0]),y0=Math.max(0,q[1]),w=Math.min(q[2],W-x0),hh=Math.min(q[3],H-y0);if(w<4||hh<4)return Promise.resolve('');"
    "var c=document.createElement('canvas');c.width=Math.round(w*2);c.height=Math.round(hh*2);c.getContext('2d').drawImage(v,x0,y0,w,hh,0,0,c.width,c.height);"
    // Edge may have the detector without a text reader behind it ("not implemented"): then never again.
    "return td.detect(c).then(function(r){return r.map(function(x){return x.rawValue;}).join(' ');},function(e){if(e&&e.name==='NotSupportedError')g.noocr=true;return '';});});"
    "Promise.all(jobs).then(function(ts){for(var i5=0;i5<ts.length;i5++){var ip=fixip(ts[i5]);if(ip){g.ip=ip;g.ipAt=Date.now();break;}}g.busy=false;},function(){g.busy=false;});"
    "}catch(e3){g.busy=false;}}}"
    "if(g.ip&&now-g.ipAt<60000)out.ip=g.ip;"
    "if(g.au.lv&&g.au.lv.length>=10){var lv=g.au.lv,lo=1e9,hi=-1e9,sum=0;for(var i7=0;i7<lv.length;i7++){lo=Math.min(lo,lv[i7]);hi=Math.max(hi,lv[i7]);sum+=lv[i7];}"
    "var mean=sum/lv.length;out.au=mean>-55&&hi-lo>6?2:1;out.db=Math.round(mean);}"
    "if(F){g.f.width=160;g.f.height=90;var fx=g.f.getContext('2d',{willReadFrequently:true});fx.drawImage(v,0,0,W,H,0,0,160,90);out.f=b64(fx.getImageData(0,0,160,90).data);}"
    "return out;}catch(err){return {s:'error',e:String(err&&err.name||err)};}})";

static streamer_radar_result result;
static radar_region region = {RADAR_CORNER_BOTTOM_RIGHT, .2f, .85f, .8f, .2f, -1};
static bool want_crop, want_frame;
static char running_url[256];
static bool running, muted = true;
bool streamer_radar_muted(void) { return muted; }

const streamer_radar_result* streamer_radar_get(void) { return &result; }
bool streamer_radar_running(void) { return running; }
const char* streamer_radar_url(void) { return running ? running_url : ""; }
void streamer_radar_set_region(radar_region r) { region = r; }
void streamer_radar_previews(bool crop, bool frame) { want_crop = crop, want_frame = frame; }

const char* streamer_radar_platform(const char* url) {
  if (!url) return NULL;
  const char* at = url;
  if (!strncmp(at, "https://", 8)) at += 8; else if (!strncmp(at, "http://", 7)) at += 7;
  if (!strncmp(at, "www.", 4)) at += 4; else if (!strncmp(at, "m.", 2)) at += 2;
  if (!strncmp(at, "youtube.com/", 12) || !strncmp(at, "youtu.be/", 9)) return "youtube";
  if (!strncmp(at, "twitch.tv/", 10)) return "twitch";
  return NULL;
}

// A preview's pixels from base64, when they are exactly the expected size. Through a buffer with room to spare:
// mongoose's decoder also writes a terminating zero, and refuses a buffer without room for it.
static bool take_picture(const char* base64, void* out, size_t size) {
  size_t n = strlen(base64);
  if (n > (size / 3 + 2) * 4) return false;
  char* raw = malloc(size + 8);
  bool ok = raw && mg_base64_decode(base64, n, raw, size + 8) == size;
  if (ok) memcpy(out, raw, size);
  free(raw);
  return ok;
}
static bool has_position;
static struct {bool valid;float x,y;uint64_t since,last;} pending_jump;
static void reset_tracking(void){has_position=false;memset(&pending_jump,0,sizeof(pending_jump));}
static uint64_t auto_started;
static struct {int count;double x,y,size;uint64_t at;} auto_candidate;
void streamer_radar_auto_detect(void){if(!running)return;auto_started=0;memset(&auto_candidate,0,sizeof(auto_candidate));result.detection=RADAR_DETECT_SEARCHING;}
void streamer_radar_cancel_auto_detect(void){if(result.detection==RADAR_DETECT_SEARCHING)result.detection=RADAR_DETECT_IDLE;auto_candidate.count=0;}
static bool take_auto_detection(struct mg_str text,uint64_t now){
 if(result.detection!=RADAR_DETECT_SEARCHING)return false;
 if(!auto_started)auto_started=now;
 if(now-auto_started>20000){result.detection=RADAR_DETECT_FAILED;return false;}
 if(mg_json_get_long(text,"$.as",0)!=1)return false;
 double x,y,size,confidence;
 bool valid=mg_json_get_num(text,"$.ad[0]",&x)&&mg_json_get_num(text,"$.ad[1]",&y)&&mg_json_get_num(text,"$.ad[2]",&size)&&mg_json_get_num(text,"$.ad[3]",&confidence)&&isfinite(x)&&isfinite(y)&&isfinite(size)&&isfinite(confidence)&&x>=0&&x<=1&&y>=0&&y<=1&&size>=.035&&size<=.62&&confidence>=.5;
 if(!valid){auto_candidate.count=0;return false;}
 if(!auto_candidate.count||hypot(x-auto_candidate.x,y-auto_candidate.y)>.025||fabs(size-auto_candidate.size)>.03){auto_candidate.count=0;auto_candidate.at=now;}
 auto_candidate.x=x;auto_candidate.y=y;auto_candidate.size=size;auto_candidate.count++;
 if(auto_candidate.count<2||now-auto_candidate.at<500)return false;
 size=fmax(.05,fmin(.6,size));
 region=(radar_region){RADAR_CORNER_CUSTOM,(float)size,(float)x,(float)y,(float)size,region.dot};
 result.detected_region=region;result.detection=RADAR_DETECT_FOUND;reset_tracking();result.found=false;return true;
}
// What one reading said (the script's object, as JSON).
static void take_reading_at(const char* json, size_t length, uint64_t now) {
  struct mg_str text = mg_str_n(json, length);
  char* state = mg_json_get_str(text, "$.s");
  if (!state) { mg_free(state); return; }
  if (!strcmp(state, "novideo") || !strcmp(state, "loading")) {
    pending_jump.valid=false;
    if (result.state != RADAR_TRACKING && result.state != RADAR_SEARCHING) result.state = RADAR_LOADING;
  } else if (!strcmp(state, "error")) {
    // A picture that cannot be read (a protected video) does not get better by asking again.
    pending_jump.valid=false;
    result.state = RADAR_FAILED, result.error = RADAR_ERROR_READ;
  } else if (!strcmp(state, "ok")) {
    double v = 0;
    result.error = RADAR_ERROR_NONE;
    result.video_w = (int)mg_json_get_long(text, "$.w", 0), result.video_h = (int)mg_json_get_long(text, "$.h", 0);
    result.behind = mg_json_get_num(text, "$.b", &v) ? (float)v : -1;
    for (int i = 0; i < 4; i++) { char key[16]; snprintf(key, sizeof(key), "$.r[%d]", i); if (mg_json_get_num(text, key, &v)) result.region[i] = (float)v; }
    bool changed_region=take_auto_detection(text,now);
    double x, y, c = 0;
    bool seen = mg_json_get_num(text, "$.x", &x) && mg_json_get_num(text, "$.y", &y) && mg_json_get_num(text, "$.c", &c) && c >= MIN_CONFIDENCE && isfinite(x) && isfinite(y) && result.detection!=RADAR_DETECT_SEARCHING && !changed_region;
    bool accept=seen;
    if(seen && has_position && hypot(x-result.x,y-result.y)>=JUMP_DISTANCE){
      // Reject isolated jumps. The candidate must stay in one area across continuous readings.
      if(!pending_jump.valid || now-pending_jump.last>JUMP_MAX_GAP_MS || hypot(x-pending_jump.x,y-pending_jump.y)>JUMP_STABLE_RADIUS){
        pending_jump.valid=true;pending_jump.x=(float)x;pending_jump.y=(float)y;pending_jump.since=now;
      }
      pending_jump.last=now;
      accept=now-pending_jump.since>=JUMP_CONFIRM_MS;
      if(!accept){result.found=true;result.found_ms=now;} // Keep the previous dot and arrow while confirming.
    }else pending_jump.valid=false;
    if(accept){
      bool close_by=has_position && result.found && now-result.found_ms<1500 && hypot(x-result.x,y-result.y)<JUMP_DISTANCE;
      result.x=close_by?(float)(result.x*.5+x*.5):(float)x;
      result.y=close_by?(float)(result.y*.5+y*.5):(float)y;
      result.confidence=close_by?(float)(result.confidence*.6+c*.4):(float)c;
      result.found=true;result.found_ms=now;has_position=true;pending_jump.valid=false;
    }
    if (result.found && now - result.found_ms > LOST_MS) result.found = false;
    result.state = result.found ? RADAR_TRACKING : RADAR_SEARCHING;
    result.can_read_server = mg_json_get_long(text, "$.o", 0) == 1;
    result.audio = (int)mg_json_get_long(text, "$.au", RADAR_AUDIO_UNKNOWN);
    char* server = mg_json_get_str(text, "$.ip");
    result.server[0] = 0;
    if (server && strlen(server) < sizeof(result.server) && strspn(server, "0123456789.:") == strlen(server)) snprintf(result.server, sizeof(result.server), "%s", server);
    mg_free(server);
    char* crop = mg_json_get_str(text, "$.p");
    if (crop) result.has_crop |= take_picture(crop, result.crop, sizeof(result.crop));
    mg_free(crop);
    char* frame = mg_json_get_str(text, "$.f");
    if (frame) result.has_frame |= take_picture(frame, result.frame, sizeof(result.frame));
    mg_free(frame);
    // The canvas's pixels are R, G, B, A bytes: as ImGui's colours they are opaque already.
  }
  mg_free(state);
}

static void take_reading(const char* json,size_t length){take_reading_at(json,length,streamer_radar_now());}

#ifdef _WIN32
#define COBJMACROS
#define GLFW_EXPOSE_NATIVE_WIN32
#include <windows.h>
#include <initguid.h>
#include "../external/webview2/WebView2.h"
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#define PLAYER_HOST L"player.vlither.example"
enum { VIEW_NONE, VIEW_CREATING, VIEW_READY, VIEW_FAILED };
static int view_state;
static HWND parent;
static ICoreWebView2Controller* controller;
static ICoreWebView2* view;
static ICoreWebView2Frame2* frame;
static wchar_t page[512];
static bool page_shown, in_flight, waiting_blank;
static UINT64 blank_navigation_id, read_serial;
static uint64_t sent_ms, next_ms, started_ms;

uint64_t streamer_radar_now(void) { return GetTickCount64(); }

#define STATIC_UNKNOWN(type, iid) \
  static HRESULT STDMETHODCALLTYPE type##_query(type* self, REFIID riid, void** out) { if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &iid)) { *out = self; return S_OK; } *out = NULL; return E_NOINTERFACE; } \
  static ULONG STDMETHODCALLTYPE type##_add(type* self) { (void)self; return 1; } \
  static ULONG STDMETHODCALLTYPE type##_release(type* self) { (void)self; return 1; }

static void drop_frame(void) { if (frame) ICoreWebView2Frame2_Release(frame); frame = NULL; in_flight = false; read_serial++; }

// Nothing leaves the player: no new windows, no other pages (the radar is never seen, so nothing opens outside).
STATIC_UNKNOWN(ICoreWebView2NewWindowRequestedEventHandler, IID_ICoreWebView2NewWindowRequestedEventHandler)
static HRESULT STDMETHODCALLTYPE new_window(ICoreWebView2NewWindowRequestedEventHandler* self, ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) {
  (void)self; (void)sender; ICoreWebView2NewWindowRequestedEventArgs_put_Handled(args, TRUE); return S_OK;
}
static ICoreWebView2NewWindowRequestedEventHandlerVtbl new_window_calls = {ICoreWebView2NewWindowRequestedEventHandler_query, ICoreWebView2NewWindowRequestedEventHandler_add, ICoreWebView2NewWindowRequestedEventHandler_release, new_window};
static ICoreWebView2NewWindowRequestedEventHandler new_window_handler = {&new_window_calls};

STATIC_UNKNOWN(ICoreWebView2NavigationStartingEventHandler, IID_ICoreWebView2NavigationStartingEventHandler)
static HRESULT STDMETHODCALLTYPE navigation(ICoreWebView2NavigationStartingEventHandler* self, ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) {
  (void)self; (void)sender; LPWSTR uri = NULL;
  if (SUCCEEDED(ICoreWebView2NavigationStartingEventArgs_get_Uri(args, &uri)) && uri) {
    bool own = !wcsncmp(uri, L"https://" PLAYER_HOST L"/", wcslen(L"https://" PLAYER_HOST L"/")) || !wcscmp(uri, L"about:blank");
    if (!own) ICoreWebView2NavigationStartingEventArgs_put_Cancel(args, TRUE);
    else {drop_frame(); // a new page: its player frame comes again
      if(waiting_blank && !wcscmp(uri,L"about:blank"))ICoreWebView2NavigationStartingEventArgs_get_NavigationId(args,&blank_navigation_id);
    }
    CoTaskMemFree(uri);
  }
  return S_OK;
}
static ICoreWebView2NavigationStartingEventHandlerVtbl navigation_calls = {ICoreWebView2NavigationStartingEventHandler_query, ICoreWebView2NavigationStartingEventHandler_add, ICoreWebView2NavigationStartingEventHandler_release, navigation};
static ICoreWebView2NavigationStartingEventHandler navigation_handler = {&navigation_calls};

// The player's frame (the stream's embed in player.html): where the script runs.
STATIC_UNKNOWN(ICoreWebView2FrameDestroyedEventHandler, IID_ICoreWebView2FrameDestroyedEventHandler)
static HRESULT STDMETHODCALLTYPE frame_destroyed(ICoreWebView2FrameDestroyedEventHandler* self, ICoreWebView2Frame* sender, IUnknown* args) {
  (void)self; (void)args;
  ICoreWebView2Frame2* gone = NULL;
  if (frame && SUCCEEDED(ICoreWebView2Frame_QueryInterface(sender, &IID_ICoreWebView2Frame2, (void**)&gone)) && gone) {
    if (gone == frame) drop_frame();
    ICoreWebView2Frame2_Release(gone);
  }
  return S_OK;
}
static ICoreWebView2FrameDestroyedEventHandlerVtbl frame_destroyed_calls = {ICoreWebView2FrameDestroyedEventHandler_query, ICoreWebView2FrameDestroyedEventHandler_add, ICoreWebView2FrameDestroyedEventHandler_release, frame_destroyed};
static ICoreWebView2FrameDestroyedEventHandler frame_destroyed_handler = {&frame_destroyed_calls};

STATIC_UNKNOWN(ICoreWebView2FrameCreatedEventHandler, IID_ICoreWebView2FrameCreatedEventHandler)
static HRESULT STDMETHODCALLTYPE frame_created(ICoreWebView2FrameCreatedEventHandler* self, ICoreWebView2* sender, ICoreWebView2FrameCreatedEventArgs* args) {
  (void)self; (void)sender;
  ICoreWebView2Frame* made = NULL;
  if (SUCCEEDED(ICoreWebView2FrameCreatedEventArgs_get_Frame(args, &made)) && made) {
    ICoreWebView2Frame2* second = NULL;
    if (SUCCEEDED(ICoreWebView2Frame_QueryInterface(made, &IID_ICoreWebView2Frame2, (void**)&second)) && second) {
      drop_frame();
      frame = second;
      EventRegistrationToken token;
      ICoreWebView2Frame_add_Destroyed(made, &frame_destroyed_handler, &token);
    }
    ICoreWebView2Frame_Release(made);
  }
  return S_OK;
}
static ICoreWebView2FrameCreatedEventHandlerVtbl frame_created_calls = {ICoreWebView2FrameCreatedEventHandler_query, ICoreWebView2FrameCreatedEventHandler_add, ICoreWebView2FrameCreatedEventHandler_release, frame_created};
static ICoreWebView2FrameCreatedEventHandler frame_created_handler = {&frame_created_calls};

typedef struct {ICoreWebView2ExecuteScriptCompletedHandler iface;LONG refs;UINT64 serial;} radar_script_request;
static HRESULT STDMETHODCALLTYPE script_query(ICoreWebView2ExecuteScriptCompletedHandler* self,REFIID id,void** out){
 if(IsEqualIID(id,&IID_IUnknown)||IsEqualIID(id,&IID_ICoreWebView2ExecuteScriptCompletedHandler)){*out=self;InterlockedIncrement(&((radar_script_request*)self)->refs);return S_OK;}*out=NULL;return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE script_add(ICoreWebView2ExecuteScriptCompletedHandler* self){return InterlockedIncrement(&((radar_script_request*)self)->refs);}
static ULONG STDMETHODCALLTYPE script_release(ICoreWebView2ExecuteScriptCompletedHandler* self){LONG n=InterlockedDecrement(&((radar_script_request*)self)->refs);if(!n)free(self);return n;}
static HRESULT STDMETHODCALLTYPE script_done(ICoreWebView2ExecuteScriptCompletedHandler* self,HRESULT error,LPCWSTR json){
 if(((radar_script_request*)self)->serial!=read_serial)return S_OK;
 in_flight=false;
 if(!running||FAILED(error)||!json)return S_OK;
 int bytes=WideCharToMultiByte(CP_UTF8,0,json,-1,NULL,0,NULL,NULL);
 if(bytes<=1||bytes>(1<<20))return S_OK;
 char* text=malloc((size_t)bytes);if(!text)return S_OK;
 WideCharToMultiByte(CP_UTF8,0,json,-1,text,bytes,NULL,NULL);take_reading(text,(size_t)bytes-1);free(text);return S_OK;
}
static ICoreWebView2ExecuteScriptCompletedHandlerVtbl script_calls={script_query,script_add,script_release,script_done};

// Switching goes through a completed blank document, letting the old embed be destroyed first.
STATIC_UNKNOWN(ICoreWebView2NavigationCompletedEventHandler, IID_ICoreWebView2NavigationCompletedEventHandler)
static HRESULT STDMETHODCALLTYPE navigation_completed(ICoreWebView2NavigationCompletedEventHandler* self,ICoreWebView2* sender,ICoreWebView2NavigationCompletedEventArgs* args){
 (void)self;UINT64 id=0;BOOL ok=FALSE;
 ICoreWebView2NavigationCompletedEventArgs_get_NavigationId(args,&id);ICoreWebView2NavigationCompletedEventArgs_get_IsSuccess(args,&ok);
 if(waiting_blank&&blank_navigation_id&&id==blank_navigation_id){waiting_blank=false;if(running&&ok)ICoreWebView2_Navigate(sender,page);else if(running){result.state=RADAR_FAILED;result.error=RADAR_ERROR_WEBVIEW;}}
 return S_OK;
}
static ICoreWebView2NavigationCompletedEventHandlerVtbl completed_calls={ICoreWebView2NavigationCompletedEventHandler_query,ICoreWebView2NavigationCompletedEventHandler_add,ICoreWebView2NavigationCompletedEventHandler_release,navigation_completed};
static ICoreWebView2NavigationCompletedEventHandler completed_handler={&completed_calls};

// Heard or not: the web view's own mute (the page's analyser still measures the sound behind it).
static void apply_muted(void) {
  if (!view) return;
  ICoreWebView2_8* eighth = NULL;
  if (SUCCEEDED(ICoreWebView2_QueryInterface(view, &IID_ICoreWebView2_8, (void**)&eighth)) && eighth) { ICoreWebView2_8_put_IsMuted(eighth, muted ? TRUE : FALSE); ICoreWebView2_8_Release(eighth); }
}
void streamer_radar_set_muted(bool m) { muted = m; apply_muted(); }

// A packaged script, injected into the cross-origin player frame with the normal reading.
static const char* auto_detection_source(void){
 static char* source;static bool attempted;if(attempted)return source;attempted=true;
 FILE* f=fopen("app/res/webview/radar-auto-detect.js","rb");if(!f)return NULL;
 if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long size=ftell(f);rewind(f);
 if(size>0&&size<65536){source=malloc((size_t)size+1);if(source){if(fread(source,1,(size_t)size,f)!=(size_t)size){free(source);source=NULL;}else source[size]=0;}}
 fclose(f);return source;
}
static void show_page(void) {
  if (view_state != VIEW_READY) return;
  drop_frame();
  waiting_blank=running&&page_shown;blank_navigation_id=0;
  ICoreWebView2_Navigate(view,waiting_blank?L"about:blank":running?page:L"about:blank");
  page_shown = running;
}

STATIC_UNKNOWN(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)
static HRESULT STDMETHODCALLTYPE controller_created(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* self, HRESULT error, ICoreWebView2Controller* made) {
  (void)self;
  if (FAILED(error) || !made || FAILED(ICoreWebView2Controller_get_CoreWebView2(made, &view)) || !view) { view_state = VIEW_FAILED; return S_OK; }
  controller = made; ICoreWebView2Controller_AddRef(controller);
  // Never seen: the player is the size of a 720p picture (so the stream sends one), placed outside the game's window.
  RECT away = {-1400, -900, -120, -180};
  ICoreWebView2Controller_put_Bounds(controller, away);
  ICoreWebView2Controller_put_IsVisible(controller, TRUE);
  ICoreWebView2Settings* settings = NULL;
  if (SUCCEEDED(ICoreWebView2_get_Settings(view, &settings)) && settings) {
    ICoreWebView2Settings_put_AreDevToolsEnabled(settings, FALSE);
    ICoreWebView2Settings_put_AreDefaultContextMenusEnabled(settings, FALSE);
    ICoreWebView2Settings_put_IsStatusBarEnabled(settings, FALSE);
    ICoreWebView2Settings_Release(settings);
  }
  apply_muted();
  EventRegistrationToken token;
  ICoreWebView2_add_NewWindowRequested(view, &new_window_handler, &token);
  ICoreWebView2_add_NavigationStarting(view, &navigation_handler, &token);
  ICoreWebView2_add_NavigationCompleted(view,&completed_handler,&token);
  ICoreWebView2_4* fourth = NULL;
  bool frames = SUCCEEDED(ICoreWebView2_QueryInterface(view, &IID_ICoreWebView2_4, (void**)&fourth)) && fourth && SUCCEEDED(ICoreWebView2_4_add_FrameCreated(fourth, &frame_created_handler, &token));
  if (fourth) ICoreWebView2_4_Release(fourth);
  ICoreWebView2_3* third = NULL;
  wchar_t folder[MAX_PATH];
  bool mapped = SUCCEEDED(ICoreWebView2_QueryInterface(view, &IID_ICoreWebView2_3, (void**)&third)) && third && GetFullPathNameW(L"app\\res\\webview", MAX_PATH, folder, NULL) &&
                SUCCEEDED(ICoreWebView2_3_SetVirtualHostNameToFolderMapping(third, PLAYER_HOST, folder, COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW));
  if (third) ICoreWebView2_3_Release(third);
  if (!mapped || !frames) { view_state = VIEW_FAILED; return S_OK; }
  view_state = VIEW_READY;
  show_page();
  return S_OK;
}
static ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl controller_calls = {ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_query, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_add, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_release, controller_created};
static ICoreWebView2CreateCoreWebView2ControllerCompletedHandler controller_handler = {&controller_calls};

STATIC_UNKNOWN(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)
static HRESULT STDMETHODCALLTYPE environment_created(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* self, HRESULT error, ICoreWebView2Environment* environment) {
  (void)self;
  if (FAILED(error) || !environment || FAILED(ICoreWebView2Environment_CreateCoreWebView2Controller(environment, parent, &controller_handler))) view_state = VIEW_FAILED;
  return S_OK;
}
static ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl environment_calls = {ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_query, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_add, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_release, environment_created};
static ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler environment_handler = {&environment_calls};

// A browser of its own (its own data folder, so its arguments are its own): a player out of sight must still decode
// its pictures, which Edge otherwise stops doing for hidden and covered windows.
static void create_view(void) {
  view_state = VIEW_FAILED;
  HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  if (com == RPC_E_CHANGED_MODE || (FAILED(com) && com != S_FALSE)) return;
  HMODULE loader = LoadLibraryW(L"app\\res\\webview\\WebView2Loader.dll");
  if (!loader) loader = LoadLibraryW(L"WebView2Loader.dll");
  HRESULT(STDAPICALLTYPE * create)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*) =
      loader ? (void*)GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions") : NULL;
  int slot = 0;
  for (; slot < 8; slot++) {
    wchar_t name[64]; swprintf(name, 64, L"Local\\VlitherStreamerRadar%d", slot);
    HANDLE held = CreateMutexW(NULL, FALSE, name);
    if (held && GetLastError() != ERROR_ALREADY_EXISTS) break;  // kept for the game's lifetime
    if (held) CloseHandle(held);
  }
  wchar_t folder[64], data[MAX_PATH];
  swprintf(folder, 64, L"app\\res\\user\\webview\\radar%d", slot);
  if (!create || slot == 8 || !GetFullPathNameW(folder, MAX_PATH, data, NULL)) return;
  SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
                          L"--autoplay-policy=no-user-gesture-required --disable-background-media-suspend --disable-renderer-backgrounding "
                          L"--disable-background-timer-throttling --disable-backgrounding-occluded-windows "
                          L"--disable-features=CalculateNativeWinOcclusion,BackgroundVideoTrackOptimization "
                          // TextDetector (reading their server's address off the picture) is an experimental feature.
                          L"--enable-experimental-web-platform-features --enable-blink-features=TextDetector,ShapeDetection");
  view_state = VIEW_CREATING;
  if (FAILED(create(NULL, data, NULL, &environment_handler))) view_state = VIEW_FAILED;
}

bool streamer_radar_start(struct GLFWwindow* window, const char* platform, const char* url) {
  char address[256];
  reset_tracking();
  memset(&result, 0, sizeof(result));
  result.behind = -1;
  if (!window || !platform || !url || !stream_player_page(platform, url, address, sizeof(address) - 16)) {
    streamer_radar_stop();
    result.state = RADAR_FAILED, result.error = RADAR_ERROR_LINK;
    return false;
  }
  strcat(address, "&muted=1");
  MultiByteToWideChar(CP_UTF8, 0, address, -1, page, 512);
  snprintf(running_url, sizeof(running_url), "%s", url);
  running = true;
  result.state = RADAR_STARTING;
  started_ms = streamer_radar_now(), next_ms = started_ms;
  parent = glfwGetWin32Window(window);
  if (view_state == VIEW_NONE) create_view();
  if (view_state == VIEW_FAILED) { running = false; result.state = RADAR_FAILED, result.error = RADAR_ERROR_WEBVIEW; return false; }
  show_page();
  return true;
}

void streamer_radar_stop(void) {
  running = false;
  running_url[0] = 0;
  reset_tracking();
  memset(&result, 0, sizeof(result));
  result.state = RADAR_OFF, result.behind = -1;
  if (page_shown) show_page();
}

void streamer_radar_tick(void) {
  if (!running) return;
  if (waiting_blank) {if(streamer_radar_now()-started_ms>LOAD_TIMEOUT_MS){waiting_blank=false;result.state=RADAR_FAILED;result.error=RADAR_ERROR_NO_VIDEO;}return;}
  if (view_state == VIEW_FAILED) { running = false; result.state = RADAR_FAILED, result.error = RADAR_ERROR_WEBVIEW; return; }
  uint64_t now = streamer_radar_now();
  if (result.found && now - result.found_ms > LOST_MS) { result.found = false; if (result.state == RADAR_TRACKING) result.state = RADAR_SEARCHING; }
  if ((result.state == RADAR_STARTING || result.state == RADAR_LOADING) && now - started_ms > LOAD_TIMEOUT_MS) {
    result.state = RADAR_FAILED, result.error = RADAR_ERROR_NO_VIDEO;
    return;
  }
  if (result.state == RADAR_FAILED) return;
  if (in_flight && now - sent_ms > READ_TIMEOUT_MS) in_flight = false;
  if (!frame || in_flight || now < next_ms) return;
  char call[112], *script;
  float x = fmaxf(0, fminf(1, region.x)), y = fmaxf(0, fminf(1, region.y));
  const char* auto_source=result.detection==RADAR_DETECT_SEARCHING?auto_detection_source():NULL;
  if(result.detection==RADAR_DETECT_SEARCHING&&!auto_source)result.detection=RADAR_DETECT_FAILED;
  snprintf(call,sizeof(call),"(%d,%.4f,%.4f,%.4f,%.4f,%d,%d,%d,%d)",region.corner,region.size,x,y,region.custom_size,want_crop,want_frame,region.dot,result.detection==RADAR_DETECT_SEARCHING);
  size_t length = (auto_source?strlen(auto_source):0)+strlen(radar_script)+strlen(call)+2;
  if (!(script = malloc(length))) return;
  snprintf(script,length,"%s\n%s%s",auto_source?auto_source:"",radar_script,call);
  wchar_t* wide = malloc(length * sizeof(wchar_t));
  radar_script_request* request=wide?calloc(1,sizeof(*request)):NULL;
  if(request){request->iface.lpVtbl=&script_calls;request->refs=1;request->serial=++read_serial;
    if(MultiByteToWideChar(CP_UTF8,0,script,-1,wide,(int)length) && SUCCEEDED(ICoreWebView2Frame2_ExecuteScript(frame,wide,&request->iface)))in_flight=true,sent_ms=now;
    else drop_frame();
    script_release(&request->iface);
  }
  next_ms = now + READ_MS;
  free(wide), free(script);
}
#else
uint64_t streamer_radar_now(void) { return 0; }
bool streamer_radar_start(struct GLFWwindow* window, const char* platform, const char* url) { (void)window; (void)platform; (void)url; result.state = RADAR_FAILED, result.error = RADAR_ERROR_WEBVIEW; return false; }
void streamer_radar_stop(void) { running = false; result.state = RADAR_OFF; }
void streamer_radar_set_muted(bool m) { muted = m; }
void streamer_radar_tick(void) {}
#endif
