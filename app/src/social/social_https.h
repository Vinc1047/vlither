// Windows HTTPS transport, plus numeric-loopback HTTP for local development.
// Jobs own their input and never touch game state.
// WinHTTP uses the Windows trust store and validates chain, dates and hostname.
#ifndef SOCIAL_HTTPS_H
#define SOCIAL_HTTPS_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <wchar.h>
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include "build_check.h"
// A random id this installation keeps under app/res/user (social_identity.c).
const char* social_device_id(void);
#define SOCIAL_HTTPS_LIMIT 8388608u
#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#endif
#ifndef WINHTTP_DECOMPRESSION_FLAG_ALL
#define WINHTTP_DECOMPRESSION_FLAG_ALL 3
#endif
typedef struct social_https_job {
  volatile LONG refs, done, cancelled;
  char url[768], token[65], invite[65], *request_body, *response;
  bool form; // the body is a form (application/x-www-form-urlencoded), for a service other than Vlither Social
  size_t length; size_t response_limit;
  char range[96], if_range[96], etag[128], content_range[96];
  int status;
  int64_t music_time;
  DWORD error;
} social_https_job;
static void social_https_release(social_https_job* j) {
  if(j && InterlockedDecrement(&j->refs)==0) {
    if(j->request_body){SecureZeroMemory(j->request_body,strlen(j->request_body));free(j->request_body);}
    free(j->response);SecureZeroMemory(j,sizeof(*j));free(j);
  }
}
// One session for the whole run: WinHTTP keeps connections alive per session,
// so requests after the first skip the TCP and TLS handshakes.
static HINTERNET social_https_session(void) {
  static volatile PVOID shared;
  HINTERNET session=InterlockedCompareExchangePointer(&shared,NULL,NULL);
  if(session)return session;
  session=WinHttpOpen(L"Vlither/Extended",WINHTTP_ACCESS_TYPE_NO_PROXY,
                      WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
  if(!session)return NULL;
  if(!WinHttpSetTimeouts(session,15000,15000,30000,30000)){WinHttpCloseHandle(session);return NULL;}
  HINTERNET first=InterlockedCompareExchangePointer(&shared,session,NULL);
  if(first){WinHttpCloseHandle(session);return first;}
  return session;
}
static DWORD WINAPI social_https_worker(void* arg) {
  social_https_job* j=arg;
  HINTERNET session=NULL, connection=NULL, request=NULL;
  DWORD failure=0;
  wchar_t url[768], host[256], path[768], extra[768], headers[1024];
  URL_COMPONENTS u={0};u.dwStructSize=sizeof(u);
  u.lpszHostName=host;u.dwHostNameLength=256;u.lpszUrlPath=path;u.dwUrlPathLength=768;
  u.lpszExtraInfo=extra;u.dwExtraInfoLength=768;u.dwUserNameLength=u.dwPasswordLength=(DWORD)-1;
  if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,j->url,-1,url,768) ||
     !WinHttpCrackUrl(url,0,0,&u)) goto finished;
  bool secure=u.nScheme==INTERNET_SCHEME_HTTPS;
  bool loopback=u.nScheme==INTERNET_SCHEME_HTTP&&u.dwHostNameLength==9&&!wcsncmp(host,L"127.0.0.1",9);
  if((!secure&&!loopback)||u.dwUserNameLength||u.dwPasswordLength||strchr(j->url,'#')||u.dwUrlPathLength+u.dwExtraInfoLength>=768){failure=ERROR_WINHTTP_INVALID_URL;goto finished;}
  // WinHTTP separates the query from the path; clip keys, filters and owners need both.
  path[u.dwUrlPathLength]=0;extra[u.dwExtraInfoLength]=0;if(extra[0])wcscat(path,extra);
  session=social_https_session();if(!session)goto finished;
  connection=WinHttpConnect(session,host,u.nPort,0);if(!connection)goto finished;
  request=WinHttpOpenRequest(connection,j->request_body?L"POST":L"GET",path,NULL,
                            WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,secure?WINHTTP_FLAG_SECURE:0);
  if(!request)goto finished;
  // No redirect, automatic auth or cookies: bearer tokens never move hosts.
  DWORD disabled=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION|WINHTTP_DISABLE_COOKIES;
  if(!WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)))goto finished;
  // Compressed replies where the server offers them; Windows before 8.1 refuses the option and gets plain ones.
  DWORD decompression=WINHTTP_DECOMPRESSION_FLAG_ALL;
  if(!j->range[0])WinHttpSetOption(request,WINHTTP_OPTION_DECOMPRESSION,&decompression,sizeof(decompression));
  if(j->form)wcscpy(headers,L"Content-Type: application/x-www-form-urlencoded\r\n");
  else if(j->token[0])swprintf(headers,512,L"Content-Type: application/json\r\nAuthorization: Bearer %hs\r\n",j->token);
  else wcscpy(headers,L"Content-Type: application/json\r\n");
  if(j->invite[0]){size_t used=wcslen(headers);swprintf(headers+used,512-used,L"X-Vlither-Invite-Code: %hs\r\n",j->invite);}
  // This client may use the Partner Program, and its installation for partner invite checks (backend partner_review.go).
  if(j->token[0]){size_t used=wcslen(headers);swprintf(headers+used,1024-used,L"X-Vlither-Partner: 2\r\nX-Vlither-Device: %hs\r\n",social_device_id());}
  // Signed, unsigned or debug build (build_check.h, backend/official_builds.go).
  {size_t used=wcslen(headers);swprintf(headers+used,1024-used,L"X-Vlither-Build: %hs\r\n",build_check_kind());}
  if(j->range[0]){size_t used=wcslen(headers);swprintf(headers+used,1024-used,L"Accept-Encoding: identity\r\nRange: %hs\r\nIf-Range: %hs\r\n",j->range,j->if_range);}
  if(InterlockedCompareExchange(&j->cancelled,0,0))goto finished;
  DWORD size=j->request_body?(DWORD)strlen(j->request_body):0;
  if(!WinHttpSendRequest(request,headers,(DWORD)-1,j->request_body,size,size,0) ||
     !WinHttpReceiveResponse(request,NULL))goto finished;
  DWORD status=0, status_size=sizeof(status);
  if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                         WINHTTP_HEADER_NAME_BY_INDEX,&status,&status_size,WINHTTP_NO_HEADER_INDEX))goto finished;
  j->status=(int)status;
  wchar_t music_time[32];DWORD music_time_size=sizeof(music_time);
  if(WinHttpQueryHeaders(request,WINHTTP_QUERY_CUSTOM,L"X-Vlither-Music-Time",music_time,&music_time_size,WINHTTP_NO_HEADER_INDEX))
    j->music_time=_wcstoi64(music_time,NULL,10);
  if(j->range[0]){
   wchar_t value[128];DWORD bytes=sizeof(value);
   if(WinHttpQueryHeaders(request,WINHTTP_QUERY_ETAG,WINHTTP_HEADER_NAME_BY_INDEX,value,&bytes,WINHTTP_NO_HEADER_INDEX))WideCharToMultiByte(CP_UTF8,0,value,-1,j->etag,sizeof(j->etag),NULL,NULL);
   bytes=sizeof(value);
   if(WinHttpQueryHeaders(request,WINHTTP_QUERY_CONTENT_RANGE,WINHTTP_HEADER_NAME_BY_INDEX,value,&bytes,WINHTTP_NO_HEADER_INDEX))WideCharToMultiByte(CP_UTF8,0,value,-1,j->content_range,sizeof(j->content_range),NULL,NULL);
  }
  ULONGLONG deadline=GetTickCount64()+60000;
  for(;;){
    char buffer[16384];DWORD received=0;
    if(InterlockedCompareExchange(&j->cancelled,0,0)){failure=ERROR_CANCELLED;j->status=0;goto finished;}
    if(GetTickCount64()>deadline){failure=ERROR_WINHTTP_TIMEOUT;j->status=0;goto finished;}
    if(!WinHttpReadData(request,buffer,sizeof(buffer),&received)){j->status=0;goto finished;}
    if(!received)break;
    if(j->length+received>j->response_limit){failure=ERROR_INSUFFICIENT_BUFFER;j->status=0;goto finished;}
    char* grown=realloc(j->response,j->length+received+1);
    if(!grown){j->status=0;goto finished;}
    j->response=grown;memcpy(grown+j->length,buffer,received);j->length+=received;grown[j->length]=0;
  }
finished:
  j->error=j->status?0:failure?failure:GetLastError();
  if(request)WinHttpCloseHandle(request);
  if(connection)WinHttpCloseHandle(connection);
  InterlockedExchange(&j->done,1);
  social_https_release(j);return 0;
}
static social_https_job* social_https_begin_internal(const char* url,const char* token,const char* body,const char* invite,size_t limit,const char* range,const char* etag){
  social_https_job* j=calloc(1,sizeof(*j));if(!j)return NULL;j->refs=2;j->response_limit=limit;
  snprintf(j->url,sizeof(j->url),"%s",url);if(token)snprintf(j->token,sizeof(j->token),"%s",token);
  if(range)snprintf(j->range,sizeof(j->range),"%s",range);if(etag)snprintf(j->if_range,sizeof(j->if_range),"%s",etag);
  // Header injection must not be possible through an enrollment code.
  if(invite&&invite[0]){if(strlen(invite)!=64||strspn(invite,"0123456789abcdefABCDEF")!=64){j->refs=1;social_https_release(j);return NULL;}snprintf(j->invite,sizeof(j->invite),"%s",invite);}
  if(body){size_t n=strlen(body)+1;j->request_body=malloc(n);if(!j->request_body){j->refs=1;social_https_release(j);return NULL;}memcpy(j->request_body,body,n);}
  HANDLE thread=CreateThread(NULL,0,social_https_worker,j,0,NULL);
  if(!thread){j->refs=1;social_https_release(j);return NULL;}
  CloseHandle(thread);return j;
}
static social_https_job* social_https_begin_invited(const char* url,const char* token,const char* body,const char* invite){return social_https_begin_internal(url,token,body,invite,SOCIAL_HTTPS_LIMIT,NULL,NULL);}
static social_https_job* social_https_begin_limit(const char* url,const char* token,const char* body,size_t limit){return social_https_begin_internal(url,token,body,"",limit,NULL,NULL);}
static social_https_job* social_https_begin(const char* url,const char* token,const char* body){return social_https_begin_invited(url,token,body,"");}
// A request to another service (chat translation): no token, no Vlither headers; body, when given, a form.
static social_https_job* social_https_begin_outside(const char* url,const char* form){social_https_job* j=calloc(1,sizeof(*j));if(!j)return NULL;j->refs=2;j->response_limit=SOCIAL_HTTPS_LIMIT;j->form=form!=NULL;
  snprintf(j->url,sizeof(j->url),"%s",url);if(form){size_t n=strlen(form)+1;j->request_body=malloc(n);if(!j->request_body){j->refs=1;social_https_release(j);return NULL;}memcpy(j->request_body,form,n);}
  HANDLE thread=CreateThread(NULL,0,social_https_worker,j,0,NULL);if(!thread){j->refs=1;social_https_release(j);return NULL;}CloseHandle(thread);return j;}
static social_https_job* social_https_begin_range(const char* url,const char* token,const char* range,const char* etag,size_t limit){return social_https_begin_internal(url,token,NULL,"",limit,range,etag);}
#elif defined(__ANDROID__)
// Android (apk-implementation/pc-port): the same jobs, fetched by the app's Java HTTPS client
// (Android trust store) on a thread of their own. Until that transport is linked, no job starts and
// callers see the same "offline" they see when a request cannot be made.
#include <windows.h>
const char* social_device_id(void);
#define SOCIAL_HTTPS_LIMIT 8388608u
typedef struct social_https_job {
  volatile LONG refs, done, cancelled;
  char url[768], token[65], invite[65], *request_body, *response;
  bool form, outside;
  size_t length; size_t response_limit;
  char range[96], if_range[96], etag[128], content_range[96];
  int status;
  int64_t music_time;
  DWORD error;
} social_https_job;
static void social_https_release(social_https_job* j) {
  if(j && InterlockedDecrement(&j->refs)==0) {
    if(j->request_body){memset(j->request_body,0,strlen(j->request_body));free(j->request_body);}
    free(j->response);memset(j,0,sizeof(*j));free(j);
  }
}
// Fills status, response, length (and etag/content_range/music_time) of j; set by the Android layer.
extern void (*social_https_platform_fetch)(social_https_job* j);
static DWORD WINAPI social_https_worker(void* arg){social_https_job* j=arg;if(social_https_platform_fetch&&!InterlockedCompareExchange(&j->cancelled,0,0))social_https_platform_fetch(j);InterlockedExchange(&j->done,1);social_https_release(j);return 0;}
static social_https_job* social_https_start(social_https_job* j){if(!social_https_platform_fetch||!CreateThread(NULL,0,social_https_worker,j,0,NULL)){j->refs=1;social_https_release(j);return NULL;}return j;}
static social_https_job* social_https_begin_internal(const char* url,const char* token,const char* body,const char* invite,size_t limit,const char* range,const char* etag){
  social_https_job* j=calloc(1,sizeof(*j));if(!j)return NULL;j->refs=2;j->response_limit=limit;
  snprintf(j->url,sizeof(j->url),"%s",url);if(token)snprintf(j->token,sizeof(j->token),"%s",token);
  if(range)snprintf(j->range,sizeof(j->range),"%s",range);if(etag)snprintf(j->if_range,sizeof(j->if_range),"%s",etag);
  if(invite&&invite[0]){if(strlen(invite)!=64||strspn(invite,"0123456789abcdefABCDEF")!=64){j->refs=1;social_https_release(j);return NULL;}snprintf(j->invite,sizeof(j->invite),"%s",invite);}
  if(body){size_t n=strlen(body)+1;j->request_body=malloc(n);if(!j->request_body){j->refs=1;social_https_release(j);return NULL;}memcpy(j->request_body,body,n);}
  return social_https_start(j);
}
static social_https_job* social_https_begin_invited(const char* url,const char* token,const char* body,const char* invite){return social_https_begin_internal(url,token,body,invite,SOCIAL_HTTPS_LIMIT,NULL,NULL);}
static social_https_job* social_https_begin_limit(const char* url,const char* token,const char* body,size_t limit){return social_https_begin_internal(url,token,body,"",limit,NULL,NULL);}
static social_https_job* social_https_begin(const char* url,const char* token,const char* body){return social_https_begin_invited(url,token,body,"");}
static social_https_job* social_https_begin_outside(const char* url,const char* form){social_https_job* j=calloc(1,sizeof(*j));if(!j)return NULL;j->refs=2;j->response_limit=SOCIAL_HTTPS_LIMIT;j->form=form!=NULL;j->outside=true;
  snprintf(j->url,sizeof(j->url),"%s",url);if(form){size_t n=strlen(form)+1;j->request_body=malloc(n);if(!j->request_body){j->refs=1;social_https_release(j);return NULL;}memcpy(j->request_body,form,n);}
  return social_https_start(j);}
static social_https_job* social_https_begin_range(const char* url,const char* token,const char* range,const char* etag,size_t limit){return social_https_begin_internal(url,token,NULL,"",limit,range,etag);}
#endif
#endif
