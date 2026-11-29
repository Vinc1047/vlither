#include "social_service.h"
#include "../external/mongoose.h"
#include "../userdata.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
#if !defined(_WIN32) && !defined(VLITHER_WIN32_API)
#include <sys/stat.h>
#endif
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <windows.h>
#include <wincrypt.h>
#endif

unsigned social_identity_debug_slot(void) {
  unsigned slot=0;FILE* f=userdata_fopen("social-debug-slot.dat","r");
  if(f){if(fscanf(f,"%u",&slot)!=1||slot>=SOCIAL_DEBUG_ACCOUNTS)slot=0;fclose(f);}return slot;
}
bool social_endpoint_valid(const char* url) {
 if(!url||strlen(url)>=SOCIAL_ENDPOINT_MAX-1)return false;
 struct mg_str host=mg_url_host(url);bool secure=!strncmp(url,"https://",8);
 bool local=!strncmp(url,"http://",7)&&host.len==9&&!memcmp(host.buf,"127.0.0.1",9);
 const char* authority=strstr(url,"://");if(!authority||(!secure&&!local)||!host.len)return false;authority+=3;
 if(strpbrk(authority,"/?#@\\ \t\r\n"))return false;
 for(const unsigned char* c=(const unsigned char*)authority;*c;c++)if(*c<33||*c==127)return false;
 const char* port=NULL;
 if(*authority=='['){const char* end=strchr(authority,']');if(!end)return false;if(end[1]){if(end[1]!=':')return false;port=end+2;}}
 else{const char* colon=strchr(authority,':');if(colon)port=colon+1;}
 if(port){unsigned n=0;if(!*port)return false;for(;*port;port++){if(*port<'0'||*port>'9')return false;n=n*10+(unsigned)(*port-'0');if(n>65535)return false;}if(!n)return false;}
 return mg_url_port(url)>0;
}
bool social_identity_set_server(const char* url) {
 if(!social_endpoint_valid(url))return false;
 char path[USERDATA_PATH_MAX],temp[USERDATA_PATH_MAX+4];if(!userdata_path(path,sizeof(path),"social-endpoint.cfg"))return false;
 snprintf(temp,sizeof(temp),"%s.tmp",path);FILE* f=fopen(temp,"wb");if(!f)return false;
 bool ok=fprintf(f,"%s\n",url)>0;if(fclose(f))ok=false;
 if(!ok){remove(temp);return false;}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 ok=MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 ok=rename(temp,path)==0;
#endif
 if(!ok)remove(temp);return ok;
}
void social_identity_server(char* url,size_t size) {
 char override[SOCIAL_ENDPOINT_MAX]={0};FILE* f=userdata_fopen("social-endpoint.cfg","r");
 if(f){if(!fgets(override,sizeof(override),f))override[0]=0;fclose(f);override[strcspn(override,"\r\n")]=0;}
 if(social_endpoint_valid(override)){snprintf(url,size,"%s",override);return;}
 snprintf(url,size,"%s",SOCIAL_DEFAULT_ENDPOINT);f=fopen("app/res/config/social_server.cfg","r");
 if(f){if(!fgets(url,(int)size,f))snprintf(url,size,"%s",SOCIAL_DEFAULT_ENDPOINT);fclose(f);url[strcspn(url,"\r\n")]=0;}
}
static bool file_exists(const char* path){FILE* f=fopen(path,"rb");if(f)fclose(f);return f!=NULL;}
// Sessions saved before logins were kept per server: one file per slot, with
// the issuing server in a separate origin file (absent for local servers).
static void adopt_legacy(unsigned slot,const char* url,const char* path) {
  char name[48],origin_name[48],legacy[USERDATA_PATH_MAX],origin[USERDATA_PATH_MAX],saved[192]={0};
  if(slot==0){snprintf(name,sizeof(name),"social-real-session.dat");snprintf(origin_name,sizeof(origin_name),"social-real-origin.cfg");}
  else{snprintf(name,sizeof(name),"social-real-session-debug-%u.dat",slot);snprintf(origin_name,sizeof(origin_name),"social-real-origin-debug-%u.cfg",slot);}
  if(!userdata_path(legacy,sizeof(legacy),name)||!file_exists(legacy)||!userdata_path(origin,sizeof(origin),origin_name))return;
  FILE* f=fopen(origin,"r");if(f){fgets(saved,sizeof(saved),f);fclose(f);saved[strcspn(saved,"\r\n")]=0;}
  if(saved[0]?strcmp(saved,url)!=0:strncmp(url,"http://",7)!=0)return;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  if(!MoveFileExA(legacy,path,MOVEFILE_WRITE_THROUGH))return;
#else
  if(rename(legacy,path)!=0)return;
#endif
  remove(origin);
}
// One session file per server, so an account is only ever sent to the server
// that issued it and changing servers selects that server's own account.
static void real_path(unsigned slot,char* path,size_t size) {
  char url[192],name[240];social_identity_server(url,sizeof(url));
  // The server's address is api.slither-social.com; it used to be a DuckDNS name. Logins saved under the old
  // name are the same server's, so the file keeps the old name in its own: only a file name, never asked.
  if(strcmp(url,"https://api.slither-social.com")==0)
    snprintf(url,sizeof(url),"https://vlither-social.duckdns.org");
  size_t length=(size_t)snprintf(name,sizeof(name),"social-session-");
  for(const char* c=url;*c&&length<sizeof(name)-24;c++)name[length++]=(*c>='a'&&*c<='z')||(*c>='A'&&*c<='Z')||(*c>='0'&&*c<='9')||*c=='.'?*c:'-';
  if(slot==0)snprintf(name+length,sizeof(name)-length,".dat");
  else snprintf(name+length,sizeof(name)-length,"-debug-%u.dat",slot);
  if(userdata_path(path,size,name)&&!file_exists(path))adopt_legacy(slot,url,path);
}
bool social_identity_debug_select(unsigned slot) {
  if(slot>=SOCIAL_DEBUG_ACCOUNTS)return false;
  char path[USERDATA_PATH_MAX],temp[USERDATA_PATH_MAX+4];if(!userdata_path(path,sizeof(path),"social-debug-slot.dat"))return false;
  snprintf(temp,sizeof(temp),"%s.tmp",path);FILE* f=fopen(temp,"w");if(!f)return false;
  bool ok=fprintf(f,"%u\n",slot)>0;if(fclose(f))ok=false;if(!ok)return false;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  return MoveFileExA(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
  return rename(temp,path)==0;
#endif
}
int social_identity_debug_free_slot(void) {
  for(unsigned slot=1;slot<SOCIAL_DEBUG_ACCOUNTS;slot++) {
    char path[USERDATA_PATH_MAX];real_path(slot,path,sizeof(path));FILE* f=fopen(path,"rb");
    if(f)fclose(f);else if(errno==ENOENT)return (int)slot;
  }return -1;
}
bool social_identity_debug_read(unsigned slot,social_session* session) {
    memset(session,0,sizeof(*session));if(slot>=SOCIAL_DEBUG_ACCOUNTS)return false;
    char path[USERDATA_PATH_MAX];real_path(slot,path,sizeof(path));FILE* real = fopen(path, "rb");
    if (!real) return errno==ENOENT;
    unsigned char blob[1024]; size_t count = fread(blob, 1, sizeof(blob), real); fclose(real);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
    DATA_BLOB input = {(DWORD)count, blob}, output = {0};
    if (count && CryptUnprotectData(&input, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &output)) {
      if (output.cbData == sizeof(*session)) memcpy(session, output.pbData, sizeof(*session));
      LocalFree(output.pbData);
    }
#else
    if (count == sizeof(*session)) memcpy(session, blob, sizeof(*session));
#endif
    // Never silently replace a damaged account with a new identity.
    return session->user_id >= 100000 && session->token[64] == 0 && strlen(session->token) == 64;
}
bool social_identity_save_real(const social_session* session) {
  return social_identity_save_real_slot(session,social_identity_debug_slot());
}
bool social_identity_forget_real_slot(unsigned slot) {
  if(slot>=SOCIAL_DEBUG_ACCOUNTS)return false;
  char path[USERDATA_PATH_MAX];real_path(slot,path,sizeof(path));return remove(path)==0;
}
bool social_identity_save_real_slot(const social_session* session,unsigned slot) {
  if(slot>=SOCIAL_DEBUG_ACCOUNTS)return false;
  FILE* f = NULL; bool ok = false;
  char path[USERDATA_PATH_MAX],temp[USERDATA_PATH_MAX+4];real_path(slot,path,sizeof(path));snprintf(temp,sizeof(temp),"%s.tmp",path);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  DATA_BLOB input = {sizeof(*session), (BYTE*)session}, output = {0};
  if (!CryptProtectData(&input, L"Vlither Real account", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &output)) return false;
  f = fopen(temp, "wb");
  if (f) { ok = fwrite(output.pbData, 1, output.cbData, f) == output.cbData; if (fclose(f)) ok = false; }
  LocalFree(output.pbData);
#else
  f = fopen(temp, "wb");
  if (f) { chmod(temp, 0600); ok = fwrite(session, 1, sizeof(*session), f) == sizeof(*session); if (fclose(f)) ok = false; }
#endif
  if (!ok) return false;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
  return MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  return rename(temp, path) == 0;
#endif
}

// A random id this installation keeps for good (app/res/user/social-device.id), sent with Social requests so the
// backend can tell partner invites played from the partner's own PC (backend partner_review.go keeps only a keyed
// hash of it). Made on first use.
const char* social_device_id(void) {
  static char id[65];
  if (id[0]) return id;
  char path[USERDATA_PATH_MAX];
  bool stored = userdata_path(path, sizeof(path), "social-device.id");
  if (stored) {
    FILE* f = fopen(path, "rb");
    if (f) {
      char read[65] = {0};
      size_t n = fread(read, 1, 64, f);
      fclose(f);
      bool valid = n == 64;
      for (int i = 0; valid && i < 64; i++) valid = (read[i] >= '0' && read[i] <= '9') || (read[i] >= 'a' && read[i] <= 'f');
      if (valid) { memcpy(id, read, 65); return id; }
    }
  }
  unsigned char raw[32];
  mg_random(raw, sizeof(raw));
  for (int i = 0; i < 32; i++) snprintf(id + i * 2, 3, "%02x", raw[i]);
  if (stored) {
    FILE* f = fopen(path, "wb");
    if (f) { fwrite(id, 1, 64, f); fclose(f); }
  }
  return id;
}
