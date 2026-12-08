#include "clip_upload.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../external/mongoose.h"
#include "../localization.h"
#include "../social/social_service.h"
#include "../social/build_check.h"
// The signed-in account's token (ui/social_ui.c), without the rest of the social UI's header (it needs ImGui's).
const char* ui_social_token(void);
unsigned ui_social_self_id(void);
#include "clip_export.h"
#include "clip_writer.h"
#include "clip_privacy.h"
#include "../../../thermite/src/external/stb/stb_image.h"

#define UPLOADED_FILE "app/res/user/uploaded_clips.txt"

// ---- The copy that goes up -------------------------------------------------------------------------------

// RGBA w x h made tw x th, each pixel the average of the ones it covers (a clip is only ever made smaller).
static void shrink_rgba(const uint8_t* from, int w, int h, uint8_t* to, int tw, int th) {
  for (int y = 0; y < th; y++) {
    int y0 = y * h / th, y1 = (y + 1) * h / th;
    if (y1 <= y0) y1 = y0 + 1;
    for (int x = 0; x < tw; x++) {
      int x0 = x * w / tw, x1 = (x + 1) * w / tw;
      if (x1 <= x0) x1 = x0 + 1;
      unsigned r = 0, g = 0, b = 0, n = 0;
      for (int sy = y0; sy < y1; sy++)
        for (int sx = x0; sx < x1; sx++) {
          const uint8_t* p = from + ((size_t)sy * w + sx) * 4;
          r += p[0], g += p[1], b += p[2], n++;
        }
      uint8_t* o = to + ((size_t)y * tw + x) * 4;
      o[0] = (uint8_t)(r / n), o[1] = (uint8_t)(g / n), o[2] = (uint8_t)(b / n), o[3] = 255;
    }
  }
}
// The largest size of w x h that fits in 1080p (either way round), even on both sides.
static void upload_size(int w, int h, int* tw, int* th) {
  double longest = w >= h ? 1920 : 1080, shortest = w >= h ? 1080 : 1920;
  double scale = fmin(1, fmin(longest / w, shortest / h));
  *tw = ((int)(w * scale)) & ~1;
  *th = ((int)(h * scale)) & ~1;
}

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put_be32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v; }
// The chunk offsets (stco, co64) inside a movie box, moved by `by` bytes: its media now comes after it.
static bool shift_offsets(uint8_t* b, size_t length, uint32_t by) {
  size_t at = 0;
  while (at + 8 <= length) {
    uint32_t size = be32(b + at);
    const char* kind = (const char*)b + at + 4;
    if (size < 8 || at + size > length) return false;
    if (!memcmp(kind, "trak", 4) || !memcmp(kind, "mdia", 4) || !memcmp(kind, "minf", 4) || !memcmp(kind, "stbl", 4)) {
      if (!shift_offsets(b + at + 8, size - 8, by)) return false;
    } else if (!memcmp(kind, "stco", 4) && size >= 16) {
      uint32_t count = be32(b + at + 12);
      if (16 + (uint64_t)count * 4 > size) return false;
      for (uint32_t i = 0; i < count; i++) put_be32(b + at + 16 + i * 4, be32(b + at + 16 + i * 4) + by);
    } else if (!memcmp(kind, "co64", 4) && size >= 16) {
      uint32_t count = be32(b + at + 12);
      if (16 + (uint64_t)count * 8 > size) return false;
      for (uint32_t i = 0; i < count; i++) {
        uint8_t* p = b + at + 16 + i * 8;
        uint64_t v = ((uint64_t)be32(p) << 32 | be32(p + 4)) + by;
        put_be32(p, (uint32_t)(v >> 32)), put_be32(p + 4, (uint32_t)v);
      }
    }
    at += size;
  }
  return true;
}
// An MP4 whose index (moov) comes after its media (mdat), as Windows before 8 writes it, rewritten with the index in
// front: the server takes only such files, which play while they load. A file already right is left alone.
static bool faststart(const wchar_t* path) {
  FILE* f = _wfopen(path, L"rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long total = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t* all = total > 0 && total < (200L << 20) ? malloc((size_t)total) : NULL;
  bool ok = all && fread(all, 1, (size_t)total, f) == (size_t)total;
  fclose(f);
  if (!ok) { free(all); return false; }
  long at = 0, moov = -1, mdat = -1;
  uint32_t moov_size = 0;
  while (at + 8 <= total) {
    uint32_t size = be32(all + at);
    if (size < 8 || at + (long)size > total) break;  // 64-bit boxes are not written for files this small
    if (!memcmp(all + at + 4, "moov", 4)) moov = at, moov_size = size;
    if (!memcmp(all + at + 4, "mdat", 4) && mdat < 0) mdat = at;
    at += size;
  }
  if (moov < 0 || mdat < 0) { free(all); return false; }
  if (moov < mdat) { free(all); return true; }
  uint8_t* box = malloc(moov_size);
  ok = box && (memcpy(box, all + moov, moov_size), shift_offsets(box + 8, moov_size - 8, moov_size));
  if (ok) {
    FILE* out = _wfopen(path, L"wb");
    ok = out && fwrite(all, 1, (size_t)mdat, out) == (size_t)mdat && fwrite(box, 1, moov_size, out) == moov_size &&
         fwrite(all + mdat, 1, (size_t)(moov - mdat), out) == (size_t)(moov - mdat) &&
         fwrite(all + moov + moov_size, 1, (size_t)(total - moov - moov_size), out) == (size_t)(total - moov - moov_size);
    if (out) ok = fclose(out) == 0 && ok;
  }
  free(box);
  free(all);
  return ok;
}


static CRITICAL_SECTION lock;
static HANDLE encode_gate;
static INIT_ONCE lock_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK lock_init(PINIT_ONCE once, PVOID parameter, PVOID* context) {
  (void)once, (void)parameter, (void)context;
  InitializeCriticalSection(&lock);
  encode_gate=CreateSemaphore(NULL,1,1,NULL);
  return TRUE;
}
static void locked(void) { InitOnceExecuteOnce(&lock_once, lock_init, NULL, NULL); EnterCriticalSection(&lock); }
static void unlocked(void) { LeaveCriticalSection(&lock); }

static clip_upload_status status;
static volatile LONG cancel_upload, upload_running;
static volatile LONG completed_uploads;
typedef struct upload_job {
  char clip[300], title[96], origin[256], token[65];
  int visibility, score;
  bool vip, anonymous;
  volatile LONG cancel;
  bool finished, ready;
  char ticket[32];
  ULONGLONG last_poll;
  clip_upload_status state;
  unsigned long order;
  unsigned owner;
} upload_job;
static upload_job* upload_jobs[26];
static upload_job* latest_job;
static unsigned long upload_order;
static __thread upload_job* current_job;
static bool queue_request(upload_job* job,const char* action);
static bool upload_cancelled(void){return InterlockedCompareExchange(current_job?&current_job->cancel:&cancel_upload,0,0)!=0;}

static void set_stage(int stage, float progress) {
  locked();clip_upload_status* s=current_job?&current_job->state:&status;s->stage=stage;s->progress=progress;unlocked();
  if(current_job&&current_job->ticket[0]&&GetTickCount64()-current_job->last_poll>3000)queue_request(current_job,"poll");
}
static void fail(const char* message) { locked();clip_upload_status* s=current_job?&current_job->state:&status;s->stage=CLIP_UPLOAD_FAILED;snprintf(s->error,sizeof(s->error),"%s",message);unlocked(); }

// The server's answer as words: its error, translated when it gave the text's id.
static void answer_error(const char* body, size_t length, int code, char* out, size_t size) {
  struct mg_str json = mg_str_n(body ? body : "", body ? length : 0);
  char* id = mg_json_get_str(json, "$.errorLocale.id");
  const char* text = id ? LocalizeText(id) : NULL;
  if (text && strncmp(text, "unknown_", 8)) snprintf(out, size, "%s", text);
  else {
    char* error = mg_json_get_str(json, "$.error");
    if (error) snprintf(out, size, "%s", error);
    else snprintf(out, size, LocalizeText("TEXT_CLIP_UPLOAD_HTTP_FAILED"), code);
    mg_free(error);
  }
  mg_free(id);
}

// A request to the server: sent (with what `head` and the file add up to, as the body), its answer read into
// `answer`. progress: how much of the body went, 0 to 1. Returns the HTTP status, 0 when it could not be sent.
static int https_post(const char* url, const char* token, const uint8_t* head, DWORD head_length, FILE* body, DWORD body_length, char* answer, size_t answer_size, size_t* answer_length, DWORD* error, bool* all_sent) {
  *error = 0, *all_sent = false;
  wchar_t wide[9000], host[256], path[9000], headers[256];
  URL_COMPONENTS u = {0};
  u.dwStructSize = sizeof(u);
  u.lpszHostName = host, u.dwHostNameLength = 256, u.lpszUrlPath = path, u.dwUrlPathLength = 9000;
  if (!MultiByteToWideChar(CP_UTF8, 0, url, -1, wide, 9000) || !WinHttpCrackUrl(wide, 0, 0, &u)) return 0;
  HINTERNET session = WinHttpOpen(L"Vlither/Extended", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  HINTERNET connection = session ? WinHttpConnect(session, host, u.nPort, 0) : NULL;
  HINTERNET request = connection ? WinHttpOpenRequest(connection, L"POST", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : NULL;
  int code = 0;
  if (request) {
    WinHttpSetTimeouts(request, 15000, 15000, 60000, 60000);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES;
    WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled));
    swprintf(headers, 256, L"Content-Type: application/octet-stream\r\nAuthorization: Bearer %hs\r\nX-Vlither-Build: %hs\r\n", token, build_check_kind());
    DWORD total = head_length + body_length, sent = 0;
    bool ok = WinHttpSendRequest(request, headers, (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, total, 0);
    DWORD written = 0;
    if (ok && head_length) ok = WinHttpWriteData(request, head, head_length, &written) && written == head_length;
    char chunk[65536];
    while (ok && sent < body_length) {
      if (upload_cancelled()) { ok = false; break; }
      size_t got = fread(chunk, 1, sizeof(chunk) < body_length - sent ? sizeof(chunk) : body_length - sent, body);
      if (!got) { ok = false; break; }
      ok = WinHttpWriteData(request, chunk, (DWORD)got, &written) && written == got;
      sent += (DWORD)got;
      set_stage(CLIP_UPLOAD_SENDING, (float)sent / (body_length ? body_length : 1));
    }
    *all_sent = ok && sent == body_length;
    if (!ok) *error = GetLastError();
    if (ok && !WinHttpReceiveResponse(request, NULL)) *error = GetLastError(), ok = false;
    if (ok) {
      DWORD value = 0, value_size = sizeof(value);
      if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &value, &value_size, WINHTTP_NO_HEADER_INDEX)) code = (int)value;
      size_t length = 0;
      for (;;) {
        DWORD received = 0;
        if (length + 1 >= answer_size || !WinHttpReadData(request, answer + length, (DWORD)(answer_size - 1 - length), &received) || !received) break;
        length += received;
      }
      answer[length] = 0;
      *answer_length = length;
    }
  }
  if (request) WinHttpCloseHandle(request);
  if (connection) WinHttpCloseHandle(connection);
  if (session) WinHttpCloseHandle(session);
  return code;
}

static bool queue_request(upload_job* job,const char* action) {
  job->last_poll=GetTickCount64();
  char url[1200],title[300],answer[16384];size_t length=0;DWORD error=0;bool sent=false;
  mg_url_encode(job->title,strlen(job->title),title,sizeof(title));
  snprintf(url,sizeof(url),"%s/v1/clips/queue?action=%s&ticket=%s&title=%s&prepared=0&progress=%.4f",job->origin,action,job->ticket,title,job->state.stage==CLIP_UPLOAD_SENDING?job->state.progress:0);
  int code=0;
  for(int attempt=0;attempt<3;attempt++){code=https_post(url,job->token,NULL,0,NULL,0,answer,sizeof(answer),&length,&error,&sent);if(code!=429)break;Sleep(3000);}
  if(code!=200){if(strcmp(action,"cancel")){char message[192];if(!code)snprintf(message,sizeof(message),"%s (%lu)",LocalizeText("TEXT_CLIP_UPLOAD_OFFLINE"),(unsigned long)error);else answer_error(answer,length,code,message,sizeof(message));locked();snprintf(job->state.error,sizeof(job->state.error),"%s",message);unlocked();}return false;}
  struct mg_str json=mg_str_n(answer,length);
  if(!strcmp(action,"add")){char* ticket=mg_json_get_str(json,"$.ticket");if(ticket){snprintf(job->ticket,sizeof(job->ticket),"%s",ticket);mg_free(ticket);}if(!job->ticket[0])return false;}
  if(!strcmp(action,"cancel"))return true;
  for(int i=0;i<26;i++){
    char path[48];snprintf(path,sizeof(path),"$.items[%d]",i);struct mg_str item=mg_json_get_tok(json,path);if(!item.len)break;
    char* ticket=mg_json_get_str(item,"$.ticket");bool mine=ticket&&!strcmp(ticket,job->ticket);mg_free(ticket);
    if(mine){char* state=mg_json_get_str(item,"$.state");double position=0,wait=0;mg_json_get_num(item,"$.position",&position);mg_json_get_num(item,"$.waitSeconds",&wait);locked();job->ready=state&&!strcmp(state,"ready");job->state.position=(int)position;job->state.wait_seconds=(int)wait;unlocked();mg_free(state);return true;}
  }
  return false;
}
static void queue_failed(upload_job* job){char message[192];locked();snprintf(message,sizeof(message),"%s",job->state.error);unlocked();fail(message[0]?message:LocalizeText("TEXT_CLIP_UPLOAD_OFFLINE"));}

// Remembered uploads: "key clip-file-name" lines.
static void remember(const char* clip, const char* key) {
  const char* name = strrchr(clip, '/');
  name = name ? name + 1 : clip;
  FILE* f = fopen(UPLOADED_FILE, "a");
  if (f) { fprintf(f, "%s %s\n", key, name); fclose(f); }
}
const char* clip_upload_key(const char* clip_path) {
  static char found[16];
  static char cache_name[300];
  static DWORD cache_at;
  const char* name = strrchr(clip_path, '/');
  name = name ? name + 1 : clip_path;
  // Asked for every row of My Clips every frame: the file is read again at most twice a second for one name.
  if (!strcmp(name, cache_name) && GetTickCount() - cache_at < 500) return found;
  snprintf(cache_name, sizeof(cache_name), "%s", name);
  cache_at = GetTickCount();
  found[0] = 0;
  FILE* f = fopen(UPLOADED_FILE, "r");
  if (!f) return found;
  char line[400], key[16], file[300];
  while (fgets(line, sizeof(line), f))
    if (sscanf(line, "%15s %299[^\n]", key, file) == 2 && !strcmp(file, name)) snprintf(found, sizeof(found), "%s", key);
  fclose(f);
  return found;
}
int clip_upload_keys(char keys[][16], int most) {
  FILE* f = fopen(UPLOADED_FILE, "r");
  if (!f) return 0;
  int count = 0;
  char line[400], key[16];
  while (count < most && fgets(line, sizeof(line), f))
    if (sscanf(line, "%15s", key) == 1) snprintf(keys[count++], 16, "%s", key);
  fclose(f);
  return count;
}
void clip_upload_forget(const char* key) {
  FILE* f = fopen(UPLOADED_FILE, "r");
  if (!f) return;
  char kept[64][400];
  int count = 0;
  char line[400];
  while (count < 64 && fgets(line, sizeof(line), f))
    if (strncmp(line, key, strlen(key)) || line[strlen(key)] != ' ') snprintf(kept[count++], sizeof(kept[0]), "%s", line);
  fclose(f);
  f = fopen(UPLOADED_FILE, "w");
  if (!f) return;
  for (int i = 0; i < count; i++) fputs(kept[i], f);
  fclose(f);
}

// The copy that goes up, written to temp, and its card's picture (malloc'ed). False (with the stage failed) when it
// cannot be made.
static bool encode_copy(const char* clip, bool vip, bool anonymous, const wchar_t* temp, uint8_t** thumb_out, size_t* thumb_size, char* moments, size_t moments_size) {
  clip_info info;
  bool read = clip_info_read(clip, &info);
  FILE* source = read ? fopen(clip, "rb") : NULL;
  uint8_t *thumb = NULL, *pixels_out = NULL;
  size_t thumb_length = 0;
  bool ok = read && source && info.count > 1 && info.rate > 0;
  if (!ok) fail(LocalizeText("TEXT_CLIP_UPLOAD_UNREADABLE"));
  // The Kill Cam's marks, for the Repository's timeline: "kind:seconds" pairs, a kill's victim's name after them
  // in hexadecimal ("1:3.20:4a6f").
  if (moments_size) moments[0] = 0;
  for (int i = 0; ok && i < info.moment_count && i < 64; i++) {
    size_t used = strlen(moments);
    bool kill = info.moments[i].kind != CLIP_MOMENT_DEATH;
    if (info.moments[i].seconds <= 60 && used + 16 + 2 * CLIP_MOMENT_NAME < moments_size) {
      used += (size_t)snprintf(moments + used, moments_size - used, "%s%d:%.2f", used ? "," : "", kill ? 1 : 2, info.moments[i].seconds);
      if (kill && info.moments[i].name[0]) {
        moments[used++] = ':';
        for (const unsigned char* c = (const unsigned char*)info.moments[i].name; *c && used + 3 < moments_size; c++) used += (size_t)snprintf(moments + used, moments_size - used, "%02x", *c);
        moments[used] = 0;
      }
    }
  }
  int width = 0, height = 0;
  double out_rate = 0;
  if (ok) {
    upload_size(info.width, info.height, &width, &height);
    out_rate = fmin(info.rate, vip ? 60 : 30);
    pixels_out = malloc((size_t)width * height * 4);
    ok = width >= 16 && height >= 16 && pixels_out;
    if (!ok) fail(LocalizeText("TEXT_CLIP_UPLOAD_UNREADABLE"));
  }
  // The copy: frames taken at the upload's rate (some left out of a faster clip), made smaller to fit 1080p, with the
  // clip's sound. 4 Mbit/s (6 for VIP members), less for a smaller picture.
  if (ok) {
    double seconds = fmin((info.count - 1) / info.rate, 60);
    uint32_t bitrate = vip ? 6000000u : 4000000u;
    double fair = (double)width * height * out_rate * .1;
    if (fair < bitrate) bitrate = (uint32_t)fmax(1500000, fair);
    int audio_rate = info.audio_rate == 44100 || info.audio_rate == 48000 ? info.audio_rate : 0;
    clip_export* out = clip_export_open_mp4(temp, width, height, out_rate, audio_rate, bitrate);
    if (!out) {
      ok = false;
      fail(LocalizeText("TEXT_CLIP_UPLOAD_ENCODER"));
    }
    int frames = (int)(seconds * out_rate);
    uint8_t* jpeg = NULL;
    size_t jpeg_room = 0;
    int16_t* sound = audio_rate ? malloc(((size_t)(audio_rate / out_rate) + 16) * CLIP_AUDIO_BLOCK) : NULL;
    // The card's picture: the first kill, or a third of the way in.
    double thumb_at = info.moment_count ? info.moments[0].seconds : seconds / 3;
    for (int n = 0; ok && n < frames; n++) {
      if (upload_cancelled()) { ok = false; break; }
      double t = n / out_rate;
      uint32_t index = (uint32_t)(t * info.rate);
      if (index >= info.count) index = info.count - 1;
      uint32_t length = info.lengths[index];
      if (length > jpeg_room) {
        uint8_t* grown = realloc(jpeg, length);
        if (!grown) { ok = false; break; }
        jpeg = grown, jpeg_room = length;
      }
      int w = 0, h = 0, channels = 0;
      uint8_t* pixels = NULL;
      if (length && !fseek(source, (long)info.offsets[index], SEEK_SET) && fread(jpeg, 1, length, source) == length)
        pixels = stbi_load_from_memory(jpeg, (int)length, &w, &h, &channels, 4);
      if (pixels && w == info.width && h == info.height) {
 if(anonymous)clip_privacy_mask(pixels,w,h,jpeg,length);
        shrink_rgba(pixels, w, h, pixels_out, width, height);
        if (!thumb && t >= thumb_at) {
          int tw = width >= height ? 640 : 360, th = width >= height ? 640 * height / width : 360 * height / width;
          uint8_t* small = malloc((size_t)tw * th * 4);
          if (small) {
            shrink_rgba(pixels, w, h, small, tw, th);
            thumb = clip_encode_jpeg(small, tw, th, 82, &thumb_length);
            free(small);
          }
        }
      }
      if (pixels) stbi_image_free(pixels);
      // A frame that cannot be read repeats the one before (the first one: black).
      if (n == 0 && !pixels) memset(pixels_out, 0, (size_t)width * height * 4);
      ok = clip_export_frame(out, pixels_out);
      if (ok && sound) {
        uint64_t from = (uint64_t)(t * audio_rate), until = (uint64_t)((n + 1) / out_rate * audio_rate);
        size_t wanted = until > from ? (size_t)(until - from) : 0, room = (size_t)(audio_rate / out_rate) + 16;
        if (wanted > room) wanted = room;
        memset(sound, 0, wanted * CLIP_AUDIO_BLOCK);
        clip_audio_read(source, &info, from, wanted, sound);
        if (wanted) ok = clip_export_audio(out, sound, wanted);
      }
      set_stage(CLIP_UPLOAD_ENCODING, (float)(n + 1) / frames);
    }
    free(jpeg);
    free(sound);
    if (out) {
      bool closed = clip_export_close(out, ok);
      if (ok && !closed) fail(LocalizeText("TEXT_CLIP_UPLOAD_ENCODER"));
      ok = ok && closed;
    }
    if (ok && !thumb) fail(LocalizeText("TEXT_CLIP_UPLOAD_UNREADABLE")), ok = false;
    if (ok && !faststart(temp)) fail(LocalizeText("TEXT_CLIP_UPLOAD_ENCODER")), ok = false;
  }
  if (source) fclose(source);
  if (read) clip_info_free(&info);
  free(pixels_out);
  if (!ok) { free(thumb); thumb = NULL, thumb_length = 0; }
  *thumb_out = thumb, *thumb_size = thumb_length;
  return ok;
}

static DWORD WINAPI upload_thread(void* argument) {
  upload_job* job = argument;
  current_job=job;
  wchar_t temp_dir[MAX_PATH], temp[MAX_PATH];
  GetTempPathW(MAX_PATH, temp_dir);
  swprintf(temp, MAX_PATH, L"%lsvlither-upload-%lu-%lu.mp4", temp_dir, GetCurrentProcessId(),GetCurrentThreadId());
  uint8_t* thumb = NULL;
  size_t thumb_length = 0;
  char moments[4096];
  bool ok=queue_request(job,"add");
  if(!ok)queue_failed(job);
  if(ok){
    DWORD got=WAIT_TIMEOUT;
    while(!upload_cancelled()&&(got=WaitForSingleObject(encode_gate,250))==WAIT_TIMEOUT){if(GetTickCount64()-job->last_poll>3000&&!queue_request(job,"poll")){ok=false;break;}}
    if(got==WAIT_OBJECT_0){set_stage(CLIP_UPLOAD_ENCODING,0);ok=encode_copy(job->clip,job->vip,job->anonymous,temp,&thumb,&thumb_length,moments,sizeof(moments));ReleaseSemaphore(encode_gate,1,NULL);}else ok=false;
  }
  if(ok){set_stage(CLIP_UPLOAD_QUEUED,0);ok=queue_request(job,"prepared");
    while(ok&&!job->ready&&!upload_cancelled()){Sleep(250);if(GetTickCount64()-job->last_poll>3000)ok=queue_request(job,"poll");}
    if(!ok)queue_failed(job);
  }
  ok=ok&&!upload_cancelled();
  // Sent: the picture's length, the picture, the MP4.
  if (ok) {
    set_stage(CLIP_UPLOAD_SENDING, 0);
    FILE* mp4 = _wfopen(temp, L"rb");
    long mp4_length = 0;
    if (mp4) { fseek(mp4, 0, SEEK_END); mp4_length = ftell(mp4); fseek(mp4, 0, SEEK_SET); }
    char url[9000], title[300], server[192] = "";
    mg_url_encode(job->title, strlen(job->title), title, sizeof(title));
    clip_context context;
    if (!job->anonymous && clip_context_read(job->clip, &context))
      mg_url_encode(context.server, strlen(context.server), server, sizeof(server));
    char marks[8000];
    mg_url_encode(moments, strlen(moments), marks, sizeof(marks));
    snprintf(url, sizeof(url), "%s/v1/clips/upload?title=%s&visibility=%d&score=%d&moments=%s&anonymous=%d&ticket=%s&server=%s", job->origin, title, job->visibility, job->score, marks, job->anonymous, job->ticket, server);
    uint8_t* head = malloc(4 + thumb_length);
    char answer[16384];
    size_t answer_length = 0;
    int code = 0;
    DWORD error = 0;
    bool all_sent = false;
    if (mp4 && mp4_length > 0 && head) {
      put_be32(head, (uint32_t)thumb_length);
      memcpy(head + 4, thumb, thumb_length);
      code = https_post(url, job->token, head, (DWORD)(4 + thumb_length), mp4, (DWORD)mp4_length, answer, sizeof(answer), &answer_length, &error, &all_sent);
    }
    if (mp4) fclose(mp4);
    free(head);
    if (code == 201) {
      char* key = mg_json_get_str(mg_str_n(answer, answer_length), "$.clip.key");
      if (key) {
        remember(job->clip, key);
        locked();
        snprintf(job->state.key, sizeof(job->state.key), "%s", key);
        job->state.stage = CLIP_UPLOAD_DONE, job->state.progress = 1;
        InterlockedIncrement(&completed_uploads);
        unlocked();
        mg_free(key);
      } else fail(LocalizeText("TEXT_CLIP_UPLOAD_UNREADABLE"));
    } else if (upload_cancelled()) {
      fail(LocalizeText("TEXT_CLIP_UPLOAD_CANCELLED"));
    } else if (!code && all_sent) {
      // Everything went, and no answer came back: the connection was cut (the server, or something on the way).
      char message[192];
      snprintf(message, sizeof(message), LocalizeText("TEXT_CLIP_UPLOAD_LOST"), (unsigned long)error);
      fail(message);
    } else if (!code) {
      char message[192];
      snprintf(message, sizeof(message), "%s (%lu)", LocalizeText("TEXT_CLIP_UPLOAD_OFFLINE"), (unsigned long)error);
      fail(message);
    } else {
      char message[192];
      answer_error(answer, answer_length, code, message, sizeof(message));
      fail(message);
    }
  } else if (upload_cancelled()) {
    fail(LocalizeText("TEXT_CLIP_UPLOAD_CANCELLED"));
  }
  free(thumb);
  DeleteFileW(temp);
  if(job->ticket[0])queue_request(job,"cancel");
  if(!ok&&job->state.stage!=CLIP_UPLOAD_FAILED)queue_failed(job);
  locked();job->finished=true;unlocked();
  InterlockedDecrement(&upload_running);
  return 0;
}

// "--clip-upload-test <clip> <folder> <vip 0/1>" (launcher.c): the upload's copy and picture made as an upload would make
// them, into folder/upload.mp4 and folder/upload.jpg, without sending them. For checking the encoder from outside.
int clip_upload_test(const char* clip, const char* folder, bool vip) {
  wchar_t mp4[MAX_PATH];
  char jpg[MAX_PATH];
  swprintf(mp4, MAX_PATH, L"%hs\\upload.mp4", folder);
  snprintf(jpg, sizeof(jpg), "%s\\upload.jpg", folder);
  uint8_t* thumb = NULL;
  size_t length = 0;
  char moments[4096];
  bool ok = encode_copy(clip, vip, false, mp4, &thumb, &length, moments, sizeof(moments));
  if (ok) {
    FILE* f = fopen(jpg, "wb");
    ok = f && fwrite(thumb, 1, length, f) == length;
    if (f) fclose(f);
  }
  printf("%s %s\n", ok ? "ok" : "failed", ok ? "" : status.error);
  free(thumb);
  return ok ? 0 : 1;
}
bool clip_upload_start(const char* clip_path, const char* title, int visibility, int score, bool vip, bool anonymous) {
  const char* token = ui_social_token();
  if (!token || !token[0]) return false;
  upload_job* job = calloc(1, sizeof(*job));
  if (!job) return false;
  snprintf(job->clip, sizeof(job->clip), "%s", clip_path);
  snprintf(job->title, sizeof(job->title), "%s", title);
  snprintf(job->token, sizeof(job->token), "%s", token);
  job->owner=ui_social_self_id();
  social_identity_server(job->origin, sizeof(job->origin));
  job->visibility = visibility, job->score = score, job->vip = vip; job->anonymous = anonymous;
  locked();
  int slot=-1,pending=0;
  for(int i=0;i<26;i++){if(!upload_jobs[i]||upload_jobs[i]->finished){if(slot<0)slot=i;}else {pending++;if(!strcmp(upload_jobs[i]->clip,clip_path)){unlocked();free(job);return false;}}}
  if(slot<0||pending>=(vip?26:11)){unlocked();free(job);return false;}
  free(upload_jobs[slot]);upload_jobs[slot]=job;latest_job=job;job->order=++upload_order;
  job->state.stage = CLIP_UPLOAD_QUEUED;
  snprintf(job->state.clip,sizeof(job->state.clip),"%s",clip_path);
  snprintf(job->state.title,sizeof(job->state.title),"%s",title);
  unlocked();
  InterlockedIncrement(&upload_running);
  HANDLE thread = CreateThread(NULL, 0, upload_thread, job, 0, NULL);
  if (!thread) {
    locked();job->finished=true;job->state.stage=CLIP_UPLOAD_FAILED;snprintf(job->state.error,sizeof(job->state.error),"%s",LocalizeText("TEXT_CLIP_UPLOAD_ENCODER"));unlocked();
    InterlockedDecrement(&upload_running);
    return false;
  }
  CloseHandle(thread);
  return true;
}
void clip_upload_get(clip_upload_status* out) { unsigned owner=ui_social_self_id();locked();memset(out,0,sizeof(*out));if(latest_job&&latest_job->owner==owner)*out=latest_job->state;unlocked(); }
unsigned clip_upload_revision(void){return (unsigned)InterlockedCompareExchange(&completed_uploads,0,0);}
void clip_upload_get_for(const char* path,clip_upload_status* out){unsigned owner=ui_social_self_id();locked();memset(out,0,sizeof(*out));unsigned long order=0;for(int i=0;i<26;i++)if(upload_jobs[i]&&upload_jobs[i]->owner==owner&&upload_jobs[i]->order>order&&!strcmp(path,upload_jobs[i]->clip)){*out=upload_jobs[i]->state;order=upload_jobs[i]->order;}unlocked();}
int clip_upload_snapshot(clip_upload_status* out,int capacity){unsigned owner=ui_social_self_id();locked();int count=0;for(int i=0;i<26&&count<capacity;i++)if(upload_jobs[i]&&upload_jobs[i]->owner==owner&&upload_jobs[i]->state.stage!=CLIP_UPLOAD_IDLE)out[count++]=upload_jobs[i]->state;unlocked();return count;}
void clip_upload_cancel_for(const char* path){unsigned owner=ui_social_self_id();locked();for(int i=0;i<26;i++)if(upload_jobs[i]&&upload_jobs[i]->owner==owner&&!upload_jobs[i]->finished&&!strcmp(path,upload_jobs[i]->clip))InterlockedExchange(&upload_jobs[i]->cancel,1);unlocked();}
void clip_upload_cancel(void) { locked();if(latest_job)InterlockedExchange(&latest_job->cancel,1);unlocked(); }
void clip_upload_clear(void) {
  locked();
  if(latest_job&&latest_job->finished)latest_job=NULL;
  for(int i=0;i<26;i++)if(upload_jobs[i]&&upload_jobs[i]->finished)memset(&upload_jobs[i]->state,0,sizeof(upload_jobs[i]->state));
  memset(&status,0,sizeof(status));
  unlocked();
}

// ---- Fetching a file -------------------------------------------------------------------------------------
static volatile LONG fetch_running, fetch_cancel, fetch_state;  // fetch_state: 0 going, 1 done, -1 failed
static volatile LONG fetch_permille;
typedef struct fetch_job { char url[1024], token[65], path[600]; } fetch_job;
static DWORD WINAPI fetch_thread(void* argument) {
  fetch_job* job = argument;
  wchar_t wide[1024], host[256], path[1024], headers[160];
  URL_COMPONENTS u = {0};
  u.dwStructSize = sizeof(u);
  u.lpszHostName = host, u.dwHostNameLength = 256, u.lpszUrlPath = path, u.dwUrlPathLength = 1024;
  bool ok = MultiByteToWideChar(CP_UTF8, 0, job->url, -1, wide, 1024) && WinHttpCrackUrl(wide, 0, 0, &u);
  HINTERNET session = ok ? WinHttpOpen(L"Vlither/Extended", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0) : NULL;
  HINTERNET connection = session ? WinHttpConnect(session, host, u.nPort, 0) : NULL;
  HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : NULL;
  char part[620];
  snprintf(part, sizeof(part), "%s.part", job->path);
  FILE* out = NULL;
  ok = false;
  bool limited = false;
  if (request) {
    WinHttpSetTimeouts(request, 15000, 15000, 30000, 30000);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES;
    WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled));
    if (job->token[0]) swprintf(headers, 160, L"Authorization: Bearer %hs\r\nX-Vlither-Build: %hs\r\n", job->token, build_check_kind());
    else headers[0] = 0;
    DWORD code = 0, code_size = sizeof(code), length = 0, length_size = sizeof(length);
    bool answered = WinHttpSendRequest(request, headers[0] ? headers : WINHTTP_NO_ADDITIONAL_HEADERS, headers[0] ? (DWORD)-1 : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, NULL) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &code_size, WINHTTP_NO_HEADER_INDEX);
    limited = answered && code == 429;
    if (answered && code == 200) {
      WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &length, &length_size, WINHTTP_NO_HEADER_INDEX);
      out = fopen(part, "wb");
      ok = out != NULL;
      size_t got = 0;
      static char buffer[65536];
      while (ok) {
        DWORD received = 0;
        if (InterlockedCompareExchange(&fetch_cancel, 0, 0) || !WinHttpReadData(request, buffer, sizeof(buffer), &received)) { ok = false; break; }
        if (!received) break;
        ok = fwrite(buffer, 1, received, out) == received;
        got += received;
        if (got > (size_t)(80u << 20)) ok = false;  // no clip is this large
        if (length) InterlockedExchange(&fetch_permille, (LONG)(got * 1000 / length));
      }
      ok = ok && (!length || got == length);
    }
  }
  if (out) ok = fclose(out) == 0 && ok;
  if (ok) {
    remove(job->path);
    ok = rename(part, job->path) == 0;
  }
  if (!ok) remove(part);
  if (request) WinHttpCloseHandle(request);
  if (connection) WinHttpCloseHandle(connection);
  if (session) WinHttpCloseHandle(session);
  free(job);
  // 429: the hourly clip limit of an unverified account (backend clips.go).
  InterlockedExchange(&fetch_state, ok ? 1 : limited ? -2 : -1);
  InterlockedExchange(&fetch_running, 0);
  return 0;
}
bool clip_fetch_start(const char* url, const char* token, const char* path) {
  if (InterlockedCompareExchange(&fetch_running, 1, 0)) return false;
  fetch_job* job = calloc(1, sizeof(*job));
  if (!job) { InterlockedExchange(&fetch_running, 0); return false; }
  snprintf(job->url, sizeof(job->url), "%s", url);
  snprintf(job->token, sizeof(job->token), "%s", token ? token : "");
  snprintf(job->path, sizeof(job->path), "%s", path);
  InterlockedExchange(&fetch_cancel, 0);
  InterlockedExchange(&fetch_state, 0);
  InterlockedExchange(&fetch_permille, 0);
  HANDLE thread = CreateThread(NULL, 0, fetch_thread, job, 0, NULL);
  if (!thread) {
    free(job);
    InterlockedExchange(&fetch_running, 0);
    InterlockedExchange(&fetch_state, -1);
    return false;
  }
  CloseHandle(thread);
  return true;
}
float clip_fetch_progress(void) { return InterlockedCompareExchange(&fetch_permille, 0, 0) / 1000.f; }
int clip_fetch_done(void) { return (int)InterlockedCompareExchange(&fetch_state, 0, 0); }
void clip_fetch_cancel(void) { InterlockedExchange(&fetch_cancel, 1); }
#else
int clip_upload_test(const char* clip, const char* folder, bool vip) { (void)clip, (void)folder, (void)vip; return 1; }
bool clip_upload_start(const char* clip_path, const char* title, int visibility, int score, bool vip, bool anonymous) {
  (void)clip_path, (void)title, (void)visibility, (void)score, (void)vip, (void)anonymous, (void)upload_size, (void)shrink_rgba;
  return false;
}
void clip_upload_get(clip_upload_status* out) { memset(out, 0, sizeof(*out)); }
unsigned clip_upload_revision(void){return 0;}
void clip_upload_get_for(const char* path,clip_upload_status* out){(void)path;memset(out,0,sizeof(*out));}
int clip_upload_snapshot(clip_upload_status* out,int capacity){(void)out;(void)capacity;return 0;}
void clip_upload_cancel_for(const char* path){(void)path;}
void clip_upload_cancel(void) {}
void clip_upload_clear(void) {}
const char* clip_upload_key(const char* clip_path) { (void)clip_path; return ""; }
void clip_upload_forget(const char* key) { (void)key; }
int clip_upload_keys(char keys[][16], int most) { (void)keys, (void)most; return 0; }
#ifndef __ANDROID__
bool clip_fetch_start(const char* url, const char* token, const char* path) { (void)url, (void)token, (void)path; return false; }
float clip_fetch_progress(void) { return 0; }
int clip_fetch_done(void) { return -1; }
void clip_fetch_cancel(void) {}
#endif
#endif

