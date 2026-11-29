#include "ai_dev_tools.h"
#if VLITHER_AI_DEV_TOOLS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <direct.h>
#include <io.h>
#include <windows.h>
#include <wincrypt.h>
#include "../external/mongoose.h"
#include "ai_downloads.h"
#include "../social/social_service.h"
#include "../social/social_https.h"
#include "../ui/social_ui.h"
#define DL_DIR "app/res/user/training/captures"
#define DL_CHUNK (256u*1024u)
#define DL_MAX (32u*1024u*1024u)
typedef struct download {
 char id[33],capture[33],server[64],origin[192],etag[68],state[24],error[192];
 unsigned account;unsigned long total,offset;
} download;
static download current;
static social_https_job* transfer;
static int phase,waiter; // 1 prepare, 2 range, 3 release
static bool running,stop_requested,release_pending;
static ULONGLONG cleanup_retry,next_range;
static char session[65];
static bool valid_id(const char* id){return id&&strlen(id)==32&&strspn(id,"0123456789abcdef")==32;}
static unsigned own_account(void){uint32_t id=0;int stats[8];return ui_social_own_stats(&id,stats)?id:0;}
static void download_origin(char* out,size_t size){social_identity_server(out,size);size_t n=strlen(out);while(n&&out[n-1]=='/')out[--n]=0;}
static bool own_download(const download* d){char origin[192];download_origin(origin,sizeof(origin));return d->account&&d->account==own_account()&&!strcmp(d->origin,origin);}
static void filename(const download* d,const char* ext,char* out,size_t cap){snprintf(out,cap,DL_DIR "/%s%s",d->id,ext);}
static long partial_size(const download* d){char path[256];filename(d,".part",path,sizeof(path));FILE* f=fopen(path,"rb");if(!f)return GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES?0:-1;long size=-1;if(!fseek(f,0,SEEK_END))size=ftell(f);fclose(f);return size;}
static char* describe(const download* d){return mg_mprintf("{\"id\":%m,\"captureId\":%m,\"server\":%m,\"state\":%m,\"bytes\":%lu,\"total\":%lu,\"error\":%m}",MG_ESC(d->id),MG_ESC(d->capture),MG_ESC(d->server),MG_ESC(d->state),d->offset,d->total,MG_ESC(d->error));}
static bool save_meta(const download* d){
 if(!valid_id(d->id))return false;
 _mkdir("app/res/user/training");_mkdir(DL_DIR);char path[256],tmp[260];filename(d,".download.json",path,sizeof(path));snprintf(tmp,sizeof(tmp),"%s.tmp",path);
 char* text=mg_mprintf("{\"id\":%m,\"captureId\":%m,\"server\":%m,\"origin\":%m,\"account\":%u,\"etag\":%m,\"total\":%lu,\"state\":%m,\"error\":%m}",MG_ESC(d->id),MG_ESC(d->capture),MG_ESC(d->server),MG_ESC(d->origin),d->account,MG_ESC(d->etag),d->total,MG_ESC(d->state),MG_ESC(d->error));
 if(!text)return false;FILE* f=fopen(tmp,"wb");bool ok=false;if(f){ok=fwrite(text,1,strlen(text),f)==strlen(text);if(fflush(f)||_commit(_fileno(f)))ok=false;if(fclose(f))ok=false;}free(text);
 if(ok)ok=MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;if(!ok)remove(tmp);return ok;
}
static void field(struct mg_str j,const char* key,char* out,size_t size){char* x=mg_json_get_str(j,key);snprintf(out,size,"%s",x?x:"");free(x);}
static bool load_meta(const char* id,download* d){
 if(!valid_id(id))return false;memset(d,0,sizeof(*d));snprintf(d->id,sizeof(d->id),"%s",id);
 char path[256],text[2048];filename(d,".download.json",path,sizeof(path));FILE* f=fopen(path,"rb");if(!f)return false;size_t n=fread(text,1,sizeof(text)-1,f);bool valid=!ferror(f)&&feof(f);fclose(f);if(!valid)return false;text[n]=0;
 struct mg_str j=mg_str_n(text,n);char stored[33];field(j,"$.id",stored,sizeof(stored));field(j,"$.captureId",d->capture,sizeof(d->capture));field(j,"$.server",d->server,sizeof(d->server));field(j,"$.origin",d->origin,sizeof(d->origin));field(j,"$.etag",d->etag,sizeof(d->etag));field(j,"$.state",d->state,sizeof(d->state));field(j,"$.error",d->error,sizeof(d->error));
 double value=0;mg_json_get_num(j,"$.account",&value);d->account=(unsigned)value;value=0;mg_json_get_num(j,"$.total",&value);if(value<1||value>DL_MAX)return false;d->total=(unsigned long)value;
 if(strcmp(stored,id)||!valid_id(d->capture)||strlen(d->etag)!=66||d->etag[0]!='"'||d->etag[65]!='"'||strspn(d->etag+1,"0123456789abcdef")!=64||!own_download(d))return false;
 long bytes=partial_size(d);if(bytes<0||(unsigned long)bytes>d->total)return false;d->offset=!strcmp(d->state,"complete")?d->total:(unsigned long)bytes;
 if(!strcmp(d->state,"complete")){char final[256];snprintf(final,sizeof(final),DL_DIR "/%s.jsonl",d->capture);FILE* saved=fopen(final,"rb");if(!saved)return false;bool ok=!fseek(saved,0,SEEK_END)&&ftell(saved)==(long)d->total;fclose(saved);if(!ok)return false;}
 if(!strcmp(d->state,"downloading")||!strcmp(d->state,"pausing"))snprintf(d->state,sizeof(d->state),"paused");return true;
}
static void fail(const char* message){running=false;snprintf(current.state,sizeof(current.state),"paused");snprintf(current.error,sizeof(current.error),"%s",message);if(valid_id(current.id))save_meta(&current);if(waiter){char* error=mg_mprintf("{\"error\":%m}",MG_ESC(message));ai_dev_answer(waiter,409,error);free(error);waiter=0;}}
static void reply_saved(int id){char path[256];snprintf(path,sizeof(path),DL_DIR "/%s.jsonl",current.capture);char* text=mg_mprintf("{\"saved\":%m,\"bytes\":%lu}",MG_ESC(path),current.total);ai_dev_answer(id,200,text);free(text);}
static bool hash_valid(void){
 char path[256];filename(&current,".part",path,sizeof(path));FILE* f=fopen(path,"rb");if(!f)return false;
 HCRYPTPROV provider=0;HCRYPTHASH hash=0;bool ok=CryptAcquireContextA(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)&&CryptCreateHash(provider,CALG_SHA_256,0,0,&hash);
 unsigned char buffer[65536],digest[32]={0};size_t got;while(ok&&(got=fread(buffer,1,sizeof(buffer),f))>0)ok=CryptHashData(hash,buffer,(DWORD)got,0)!=0;if(ferror(f))ok=false;fclose(f);DWORD length=sizeof(digest);if(ok)ok=CryptGetHashParam(hash,HP_HASHVAL,digest,&length,0)!=0;
 if(hash)CryptDestroyHash(hash);if(provider)CryptReleaseContext(provider,0);char hex[65];for(int i=0;i<32;i++)snprintf(hex+i*2,3,"%02x",digest[i]);return ok&&strlen(current.etag)==66&&!strncmp(hex,current.etag+1,64);
}
static void start_release(void){
 if(!release_pending||transfer||!valid_id(current.id))return;char url[768],body[160];snprintf(url,sizeof(url),"%s/v1/dev-battle-download",current.origin);snprintf(body,sizeof(body),"{\"operation\":\"release\",\"id\":\"%s\"}",current.id);
 transfer=social_https_begin(url,ui_social_token(),body);if(transfer){phase=3;snprintf(session,sizeof(session),"%s",ui_social_token());}
}
static void finish_download(void){
 if(!hash_valid()){fail("Downloaded bytes failed SHA-256 verification; partial file retained. Stop this download before starting a fresh copy.");return;}
 char part[256],final[256];filename(&current,".part",part,sizeof(part));snprintf(final,sizeof(final),DL_DIR "/%s.jsonl",current.capture);
 if(!MoveFileExA(part,final,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){fail("Could not publish verified recording; partial download retained.");return;}
 running=false;snprintf(current.state,sizeof(current.state),"complete");current.error[0]=0;save_meta(&current);if(waiter){reply_saved(waiter);waiter=0;}release_pending=true;start_release();
}
static void start_range(void){
 if(!running||transfer||GetTickCount64()<next_range)return;if(current.offset==current.total){finish_download();return;}
 unsigned long last=current.offset+DL_CHUNK-1;if(last>=current.total)last=current.total-1;
 char url[768],range[96];snprintf(url,sizeof(url),"%s/v1/dev-battle-download?id=%s",current.origin,current.id);snprintf(range,sizeof(range),"bytes=%lu-%lu",current.offset,last);
 next_range=GetTickCount64()+175;transfer=social_https_begin_range(url,ui_social_token(),range,current.etag,DL_CHUNK);if(!transfer){fail("Could not start resumed download.");return;}phase=2;snprintf(session,sizeof(session),"%s",ui_social_token());
}
static void cancel_finished(void){
 // Stop cancels the in-flight range immediately, retaining every committed byte
 // and the immutable server lease. Both paused and stopped downloads can resume.
 running=false;stop_requested=false;release_pending=false;
 if(valid_id(current.id)){long bytes=partial_size(&current);if(bytes>=0&&(unsigned long)bytes<=current.total)current.offset=(unsigned long)bytes;}
 snprintf(current.state,sizeof(current.state),"stopped");current.error[0]=0;if(valid_id(current.id))save_meta(&current);
 if(waiter){ai_dev_answer(waiter,409,"{\"error\":\"Download stopped; saved progress retained\"}");waiter=0;}
}static void list_downloads(int request){
 char* result=malloc(262144);if(!result){ai_dev_answer(request,500,"{\"error\":\"Out of memory\"}");return;}size_t used=0;result[used++]='[';
 WIN32_FIND_DATAA entry;HANDLE h=FindFirstFileA(DL_DIR "/*.download.json",&entry);
 if(h!=INVALID_HANDLE_VALUE){do{if(strlen(entry.cFileName)!=46)continue;char id[33];memcpy(id,entry.cFileName,32);id[32]=0;download d;if(!strcmp(id,current.id)&&own_download(&current))d=current;else if(!load_meta(id,&d))continue;if(!transfer&&!running&&!release_pending&&strstr(d.error,"cleanup pending")&&!strcmp(d.state,"complete"))current=d;char* row=describe(&d);if(row){size_t n=strlen(row);if(used+n+3<262144){if(used>1)result[used++]=',';memcpy(result+used,row,n);used+=n;}free(row);}}while(FindNextFileA(h,&entry));FindClose(h);}
 if(!valid_id(current.id)&&current.state[0]&&own_download(&current)){char* row=describe(&current);if(row){size_t n=strlen(row);if(used+n+3<262144){if(used>1)result[used++]=',';memcpy(result+used,row,n);used+=n;}free(row);}}
 result[used++]=']';result[used]=0;ai_dev_answer(request,200,result);free(result);
}
static bool begin_download(struct mg_str json,int request,bool wait){
 char server[64],capture[33];field(json,"$.server",server,sizeof(server));field(json,"$.captureId",capture,sizeof(capture));
 if(!valid_id(capture)||!server[0]||strlen(server)>=63||strspn(server,"0123456789abcdefABCDEF.:[]")!=strlen(server)){ai_dev_answer(request,400,"{\"error\":\"Invalid recording identity\"}");return true;}
 if(transfer||running||release_pending){ai_dev_answer(request,409,"{\"error\":\"Pause or finish the current download first\"}");return true;}
 // Find a saved lease first. No elapsed-time check: resumes use durable disk bytes.
 WIN32_FIND_DATAA entry;HANDLE h=FindFirstFileA(DL_DIR "/*.download.json",&entry);download found;bool have=false;
 if(h!=INVALID_HANDLE_VALUE){do{if(strlen(entry.cFileName)!=46)continue;char id[33];memcpy(id,entry.cFileName,32);id[32]=0;if(load_meta(id,&found)&&!strcmp(found.capture,capture)&&!strcmp(found.server,server)&&(wait||strcmp(found.state,"complete"))){have=true;break;}}while(FindNextFileA(h,&entry));FindClose(h);}
 waiter=wait?request:0;stop_requested=false;
 if(have){current=found;if(!strcmp(current.state,"complete")){reply_saved(request);waiter=0;return true;}running=true;snprintf(current.state,sizeof(current.state),"downloading");current.error[0]=0;save_meta(&current);if(!wait)ai_dev_answer(request,200,"{\"accepted\":true}");start_range();return true;}
 memset(&current,0,sizeof(current));snprintf(current.server,sizeof(current.server),"%s",server);snprintf(current.capture,sizeof(current.capture),"%s",capture);download_origin(current.origin,sizeof(current.origin));current.account=own_account();snprintf(current.state,sizeof(current.state),"preparing");
 char url[768];snprintf(url,sizeof(url),"%s/v1/dev-battle-download",current.origin);char* body=mg_mprintf("{\"operation\":\"prepare\",\"server\":%m,\"captureId\":%m}",MG_ESC(server),MG_ESC(capture));
 transfer=body?social_https_begin(url,ui_social_token(),body):NULL;free(body);if(!transfer){fail("Could not prepare download.");if(!wait)ai_dev_answer(request,500,"{\"error\":\"Could not prepare download\"}");return true;}phase=1;running=true;snprintf(session,sizeof(session),"%s",ui_social_token());if(!wait)ai_dev_answer(request,200,"{\"accepted\":true}");return true;
}
bool ai_download_message(const char* op,struct mg_str json,int request){
 if(!strcmp(op,"downloads")){list_downloads(request);return true;}
 if(!strcmp(op,"download-start"))return begin_download(json,request,false);
 if(!strcmp(op,"capture")){char* action=mg_json_get_str(json,"$.operation");bool download=action&&!strcmp(action,"download");free(action);if(download)return begin_download(json,request,true);return false;}
 if(strcmp(op,"download-pause")&&strcmp(op,"download-resume")&&strcmp(op,"download-stop"))return false;
 char id[33];field(json,"$.downloadId",id,sizeof(id));
 if(strcmp(id,current.id)){
  if(transfer||running||release_pending){ai_dev_answer(request,409,"{\"error\":\"Pause or finish the current download first\"}");return true;}
  if(!load_meta(id,&current)){ai_dev_answer(request,404,"{\"error\":\"Saved download is unavailable for this account\"}");return true;}
 }
 if(!own_download(&current)){ai_dev_answer(request,403,"{\"error\":\"Download belongs to a different account or server\"}");return true;}
 if(!strcmp(op,"download-pause")){
  running=false;snprintf(current.state,sizeof(current.state),transfer?"pausing":"paused");save_meta(&current);
  if(waiter){ai_dev_answer(waiter,409,"{\"error\":\"Download paused; saved progress retained\"}");waiter=0;}
 }else if(!strcmp(op,"download-stop")){
  if(phase==3&&transfer){ai_dev_answer(request,409,"{\"error\":\"Server copy cleanup is in progress\"}");return true;}
  running=false;stop_requested=true;if(transfer)InterlockedExchange(&transfer->cancelled,1);else cancel_finished();
 }else {
  if(transfer||release_pending){ai_dev_answer(request,409,"{\"error\":\"Wait for the current download operation\"}");return true;}

  if(!strcmp(current.state,"complete")){reply_saved(request);return true;}
  long offset=partial_size(&current);if(offset<0||(unsigned long)offset>current.total){ai_dev_answer(request,409,"{\"error\":\"Partial download is invalid\"}");return true;}
  current.offset=(unsigned long)offset;running=true;current.error[0]=0;snprintf(current.state,sizeof(current.state),"downloading");save_meta(&current);start_range();
 }
 ai_dev_answer(request,200,"{\"accepted\":true}");return true;
}
void ai_download_tick(void){
 if(!transfer){
  if(running){if(ui_social_is_developer()&&own_download(&current))start_range();else fail("Developer session changed; download paused.");return;}
  if(!running&&ui_social_is_developer()&&own_download(&current)&&!strcmp(current.state,"complete")&&strstr(current.error,"cleanup pending")&&GetTickCount64()>=cleanup_retry){release_pending=true;start_release();}
  return;
 }
 if(strcmp(session,ui_social_token())||!ui_social_is_developer()||!own_download(&current)){running=false;InterlockedExchange(&transfer->cancelled,1);}
 if(!InterlockedCompareExchange(&transfer->done,0,0))return;
 social_https_job* done=transfer;transfer=NULL;
 if(phase==3){release_pending=false;if(done->status!=200&&done->status!=404){snprintf(current.error,sizeof(current.error),"Server copy cleanup pending; it will be retried.");cleanup_retry=GetTickCount64()+30000;}else current.error[0]=0;save_meta(&current);social_https_release(done);return;}
 if(stop_requested){social_https_release(done);cancel_finished();return;}
 if(strcmp(session,ui_social_token())||!ui_social_is_developer()||!own_download(&current)){social_https_release(done);fail("Developer session changed; download paused.");return;}
 if(phase==1){
  if(done->status!=200){social_https_release(done);fail("Could not preserve remote recording for resumable download. Update the backend and check recording status.");return;}
  struct mg_str j=mg_str_n(done->response,done->length);field(j,"$.id",current.id,sizeof(current.id));field(j,"$.etag",current.etag,sizeof(current.etag));double bytes=0;mg_json_get_num(j,"$.bytes",&bytes);
  bool valid=valid_id(current.id)&&bytes>=1&&bytes<=DL_MAX&&strlen(current.etag)==66&&current.etag[0]=='"'&&current.etag[65]=='"'&&strspn(current.etag+1,"0123456789abcdef")==64;
  social_https_release(done);if(!valid){fail("Invalid download manifest; no local data replaced.");return;}current.total=(unsigned long)bytes;current.offset=0;snprintf(current.state,sizeof(current.state),running?"downloading":"paused");if(!save_meta(&current)){fail("Could not save durable download metadata.");return;}
 }else{
  if(done->status==429){social_https_release(done);next_range=GetTickCount64()+3000;snprintf(current.error,sizeof(current.error),"Server busy; retrying the same saved byte range shortly.");save_meta(&current);return;}
  unsigned long first=0,last=0,total=0;unsigned long expected=current.total-current.offset;if(expected>DL_CHUNK)expected=DL_CHUNK;
  bool valid=done->status==206&&!strcmp(done->etag,current.etag)&&sscanf(done->content_range,"bytes %lu-%lu/%lu",&first,&last,&total)==3&&first==current.offset&&last==first+expected-1&&total==current.total&&done->length==expected;
  if(!valid){social_https_release(done);fail("Server did not return the matching byte range. Existing partial bytes retained; download will not restart.");return;}
  char path[256];filename(&current,".part",path,sizeof(path));FILE* f=fopen(path,current.offset?"rb+":"wb");bool ok=f&&fseek(f,(long)current.offset,SEEK_SET)==0;
  if(ok)ok=fwrite(done->response,1,done->length,f)==done->length;if(f){if(fflush(f)||_commit(_fileno(f)))ok=false;if(fclose(f))ok=false;}
  social_https_release(done);if(!ok){fail("Could not persist downloaded bytes; partial file retained.");return;}current.offset+=expected;snprintf(current.state,sizeof(current.state),running?"downloading":"paused");current.error[0]=0;if(!save_meta(&current)){fail("Could not save download progress metadata.");return;}
 }
 if(current.offset==current.total){finish_download();return;}
 if(running)start_range();
}
#endif
