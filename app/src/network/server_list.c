#include "server_list.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32) && !defined(VLITHER_WIN32_API)
#include <unistd.h>
#endif

#include "../external/mongoose.h"

#define LIST_FILE "app/res/config/game_servers.txt"
#define LIST_SERVERS 512
#define LIST_BYTES 65536

typedef struct listed_server {
  char ipv4[24];  // "a.b.c.d:port"
  char ipv6[64];  // "[x:...:x]:port", or empty for an IPv4-only entry
  bool active;
  unsigned id;
  unsigned load;  // how busy the list says it is (its two "load" bytes); not a player count
} listed_server;

static listed_server servers[LIST_SERVERS];
static int server_count;
static unsigned revision;

// The list is letters: two of them make a byte, each letter moved on by seven more than the one before.
// A server is 28 bytes: whether it is open, the IPv4 address, the IPv6 address, the port, how busy it
// is, its cluster and its number.
static int list_decode(const char* text, size_t length) {
  static unsigned char bytes[LIST_BYTES / 2];
  size_t count = 0;
  int value = 0, shift = 0, half = 0;
  for (size_t i = 1; i < length && count < sizeof(bytes); i++) {
    if (text[i] < 'a' || text[i] > 'z') continue;
    int v = (text[i] - 97 - shift) % 26;
    if (v < 0) v += 26;
    value = value * 16 + v;
    shift += 7;
    if (half) { bytes[count++] = (unsigned char)value; value = 0; half = 0; } else half = 1;
  }
  int found = 0;
  for (size_t at = 0; at + 28 <= count && found < LIST_SERVERS; at += 28) {
    const unsigned char* r = bytes + at;
    int port = r[21] << 8 | r[22];
    bool has6 = false;
    for (int k = 5; k < 21; k++) has6 = has6 || r[k];
    if (!port) continue;
    listed_server* s = &servers[found++];
    snprintf(s->ipv4, sizeof(s->ipv4), "%d.%d.%d.%d:%d", r[1], r[2], r[3], r[4], port);
    s->id=(unsigned)r[26]<<8|r[27];s->active=r[0]<=26;s->ipv6[0]=0;s->load=(unsigned)r[23]<<8|r[24];
    if(has6)snprintf(s->ipv6, sizeof(s->ipv6), "[%x:%x:%x:%x:%x:%x:%x:%x]:%d", r[5] << 8 | r[6], r[7] << 8 | r[8], r[9] << 8 | r[10], r[11] << 8 | r[12],
             r[13] << 8 | r[14], r[15] << 8 | r[16], r[17] << 8 | r[18], r[19] << 8 | r[20], port);
  }
  return found;
}

bool server_list_ipv6(const char* ipv4_address, char* out, size_t size) {
  for (int i = 0; i < server_count; i++)
    if (servers[i].ipv6[0]&&!strcmp(servers[i].ipv4, ipv4_address)) return snprintf(out, size, "%s", servers[i].ipv6) < (int)size;
  return false;
}
int server_list_ipv6_count(void) { int count=0;for(int i=0;i<server_count;i++)if(servers[i].ipv6[0])count++;return count; }
bool server_list_pick(unsigned index, char* out, size_t size) {
  unsigned active=0;for(int i=0;i<server_count;i++)if(servers[i].active)active++;
  if(!active)return false;
  unsigned selected=index%active;for(int i=0;i<server_count;i++)if(servers[i].active){if(!selected)return snprintf(out,size,"%s",servers[i].ipv4)<(int)size;selected--;}
  return false;
}

static void list_take(const char* text, size_t length, bool save) {
  int found = list_decode(text, length);
  if (found < 1) return;
  server_count = found;
  revision++;
  if (!save) return;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  FILE* f = fopen(LIST_FILE, "wb");
  if (f) { fwrite(text, 1, length, f); fclose(f); }
#else
  // The observer's workers share the file: each writes its own and puts it in place whole.
  char temp[160];
  snprintf(temp, sizeof(temp), "%s.%d", LIST_FILE, (int)getpid());
  FILE* f = fopen(temp, "wb");
  if (f) {
    bool ok = fwrite(text, 1, length, f) == length;
    if (fclose(f) == 0 && ok) rename(temp, LIST_FILE);
    else remove(temp);
  }
#endif
}

#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include "../social/social_https.h"
// The reading, a step at a time: the page (plain HTTP, the only way it is served) names the game's
// script, the script names the list, and the list is the list.
enum { LIST_IDLE, LIST_PAGE, LIST_SCRIPT, LIST_FILE_STEP, LIST_DONE };
static int step = LIST_IDLE;
static struct mg_connection* page;
static char page_body[65536];
static size_t page_length;
static bool page_finished;
static social_https_job* job;

// The digits after `before` and before `after` in text, as "<before><digits><after>".
static bool find_name(const char* text, const char* before, const char* after, char* out, size_t size) {
  for (const char* at = text; (at = strstr(at, before)); at += strlen(before)) {
    const char* digits = at + strlen(before);
    size_t n = strspn(digits, "0123456789");
    if (n > 0 && n < 16 && !strncmp(digits + n, after, strlen(after))) return snprintf(out, size, "%s%.*s%s", before, (int)n, digits, after) < (int)size;
  }
  return false;
}
static void page_event(struct mg_connection* c, int ev, void* ev_data) {
  if (ev == MG_EV_CONNECT) {
    mg_printf(c, "GET / HTTP/1.1\r\nHost: slither.io\r\nUser-Agent: Mozilla/5.0\r\nAccept: text/html\r\nConnection: close\r\n\r\n");
  } else if (ev == MG_EV_HTTP_MSG) {
    struct mg_http_message* message = ev_data;
    page_length = message->body.len < sizeof(page_body) - 1 ? message->body.len : sizeof(page_body) - 1;
    memcpy(page_body, message->body.buf, page_length);
    page_body[page_length] = 0;
    c->is_closing = true;
  } else if (ev == MG_EV_CLOSE || ev == MG_EV_ERROR) {
    if (c == page) { page_finished = true; page = NULL; }
  }
}
static void fetch(const char* url) {
  job = social_https_begin(url, "", NULL);
  if (!job) step = LIST_DONE;
}
void server_list_poll(tenv* env) {
  if (step == LIST_IDLE) {
    page_finished = false;
    page_length = 0;
    page = mg_http_connect(&env->usr->gdata.network_manager, "http://slither.io/", page_event, NULL);
    step = page ? LIST_PAGE : LIST_DONE;
  } else if (step == LIST_PAGE && page_finished) {
    char name[48], url[128];
    if (page_length && find_name(page_body, "game", ".js", name, sizeof(name))) {
      snprintf(url, sizeof(url), "https://slither.io/s/%s", name);
      step = LIST_SCRIPT;
      fetch(url);
    } else step = LIST_DONE;
  } else if ((step == LIST_SCRIPT || step == LIST_FILE_STEP) && job && InterlockedCompareExchange(&job->done, 0, 0)) {
    social_https_job* finished = job;
    job = NULL;
    bool ok = finished->status == 200 && finished->response && finished->length;
    if (step == LIST_SCRIPT) {
      char name[48], url[128];
      if (ok && find_name(finished->response, "slither.io/i", ".txt", name, sizeof(name))) {
        snprintf(url, sizeof(url), "https://%s", name);
        step = LIST_FILE_STEP;
        fetch(url);
      } else step = LIST_DONE;
    } else {
      if (ok && finished->length < LIST_BYTES) list_take(finished->response, finished->length, true);
      step = LIST_DONE;
    }
    social_https_release(finished);
  }
}
#else
// Without WinHTTP (the observers, on Linux): the same three steps over plain HTTP, which slither.io
// serves all three by.
enum { LIST_IDLE, LIST_PAGE, LIST_SCRIPT, LIST_FILE_STEP, LIST_DONE };
static int step = LIST_IDLE;
static struct mg_connection* request;
static char request_path[128];
static char* body;
static size_t body_length;
static bool request_finished;

static bool find_name(const char* text, const char* before, const char* after, char* out, size_t size) {
  for (const char* at = text; (at = strstr(at, before)); at += strlen(before)) {
    const char* digits = at + strlen(before);
    size_t n = strspn(digits, "0123456789");
    if (n > 0 && n < 16 && !strncmp(digits + n, after, strlen(after))) return snprintf(out, size, "%s%.*s%s", before, (int)n, digits, after) < (int)size;
  }
  return false;
}
static void request_event(struct mg_connection* c, int ev, void* ev_data) {
  if (ev == MG_EV_CONNECT) {
    mg_printf(c, "GET %s HTTP/1.1\r\nHost: slither.io\r\nUser-Agent: Mozilla/5.0\r\nAccept: */*\r\nConnection: close\r\n\r\n", request_path);
  } else if (ev == MG_EV_HTTP_MSG) {
    struct mg_http_message* message = ev_data;
    free(body);
    body_length = 0;
    body = mg_http_status(message) == 200 ? malloc(message->body.len + 1) : NULL;
    if (body) { memcpy(body, message->body.buf, message->body.len); body_length = message->body.len; body[body_length] = 0; }
    c->is_closing = true;
  } else if (ev == MG_EV_CLOSE || ev == MG_EV_ERROR) {
    if (c == request) { request_finished = true; request = NULL; }
  }
}
static bool get(tenv* env, const char* path) {
  snprintf(request_path, sizeof(request_path), "%s", path);
  free(body);
  body = NULL;
  body_length = 0;
  request_finished = false;
  request = mg_http_connect(&env->usr->gdata.network_manager, "http://slither.io/", request_event, NULL);
  return request != NULL;
}
void server_list_poll(tenv* env) {
  char name[48], path[96];
  if (step == LIST_IDLE) step = get(env, "/") ? LIST_PAGE : LIST_DONE;
  else if (step != LIST_DONE && request_finished) {
    if (step == LIST_PAGE && body && find_name(body, "game", ".js", name, sizeof(name))) {
      snprintf(path, sizeof(path), "/s/%s", name);
      step = get(env, path) ? LIST_SCRIPT : LIST_DONE;
    } else if (step == LIST_SCRIPT && body && find_name(body, "slither.io/i", ".txt", name, sizeof(name))) {
      // "slither.io/i<digits>.txt": the path is what follows the host.
      step = get(env, name + strlen("slither.io")) ? LIST_FILE_STEP : LIST_DONE;
    } else {
      if (step == LIST_FILE_STEP && body && body_length < LIST_BYTES) list_take(body, body_length, true);
      step = LIST_DONE;
    }
    if (step == LIST_DONE) { free(body); body = NULL; }
  }
}
#endif

void server_list_init(tenv* env) {
  (void)env;
  // What the last run read, until this one has read it again.
  FILE* f = fopen(LIST_FILE, "rb");
  if (!f) return;
  static char text[LIST_BYTES];
  size_t length = fread(text, 1, sizeof(text) - 1, f);
  fclose(f);
  list_take(text, length, false);
}

unsigned server_list_revision(void){return revision;}
int server_list_count_all(void){return server_count;}
bool server_list_entry(int index,char* address,size_t size,unsigned* id,bool* active){if(index<0||index>=server_count)return false;if(id)*id=servers[index].id;if(active)*active=servers[index].active;return snprintf(address,size,"%s",servers[index].ipv4)<(int)size;}
void server_list_refresh(void){if(step==LIST_DONE)step=LIST_IDLE;}
bool server_list_details(int index,char* ipv6,size_t size,unsigned* load){if(index<0||index>=server_count)return false;if(load)*load=servers[index].load;if(ipv6&&size)snprintf(ipv6,size,"%s",servers[index].ipv6);return true;}
