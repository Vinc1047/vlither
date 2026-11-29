#ifndef VLITHER_GAME_RESULT_OUTBOX_H
#define VLITHER_GAME_RESULT_OUTBOX_H
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <windows.h>
#include <wincrypt.h>
#include <direct.h>
#else
#include <dirent.h>
#endif
#include "../userdata.h"
#define GAME_RESULT_PATH_MAX (USERDATA_PATH_MAX+256)
#define GAME_RESULT_BYTES 16384
#define GAME_RESULT_SEALED_BYTES (GAME_RESULT_BYTES+4096)
#if !defined(_WIN32) && !defined(VLITHER_WIN32_API)
#include "game_result_posix_crypto.h"
static const unsigned char game_result_magic[8]={'V','L','G','R',1,'A','G',0};
#else
static const unsigned char game_result_magic[8]={'V','L','G','R',1,'D','P',0};
#endif
static bool game_result_mkdir(const char* path){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 return _mkdir(path)==0||errno==EEXIST;
#else
 return mkdir(path,0700)==0||errno==EEXIST;
#endif
}
static bool game_result_directory(char* out,size_t cap){
 if(!game_result_mkdir("app")||!game_result_mkdir("app/res")||!game_result_mkdir("app/res/user"))return false;
 if(snprintf(out,cap,"app/res/user/game-results")>=(int)cap)return false;
 return game_result_mkdir(out);
}
static bool game_result_id_valid(const char* id){if(strlen(id)!=32)return false;for(int i=0;i<32;i++)if(!((id[i]>='0'&&id[i]<='9')||(id[i]>='a'&&id[i]<='f')))return false;return true;}
static void game_result_prefix(char* out,size_t cap,const char* endpoint,unsigned owner){uint64_t hash=14695981039346656037ull;for(const unsigned char* p=(const unsigned char*)endpoint;*p;p++)hash=(hash^*p)*1099511628211ull;snprintf(out,cap,"%016llx-%u-",(unsigned long long)hash,owner);}
static bool game_result_scope(char* out,size_t cap,const char* endpoint,unsigned owner){
 char directory[USERDATA_PATH_MAX+32],prefix[80];if(!game_result_directory(directory,sizeof(directory)))return false;game_result_prefix(prefix,sizeof(prefix),endpoint,owner);
 if(snprintf(out,cap,"%s/%s",directory,prefix)>=(int)cap)return false;
 return game_result_mkdir(out);
}
static unsigned char* game_result_read_bytes(const char* path,size_t limit,size_t* size){
 *size=0;FILE* file=fopen(path,"rb");if(!file)return NULL;
 unsigned char* data=malloc(limit+1);if(!data){fclose(file);return NULL;}
 size_t n=fread(data,1,limit+1,file);bool ok=n>0&&n<=limit&&!ferror(file);fclose(file);
 if(!ok){free(data);return NULL;}data[n]=0;*size=n;return data;
}
// DPAPI binds ciphertext to the current Windows user and to the report's
// endpoint/account/game filename. POSIX builds use AES-256-GCM with a private
// per-install key; unavailable crypto fails closed instead of writing plaintext.
static char* game_result_unseal(const char* path,const char* name){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 size_t size;unsigned char* bytes=game_result_read_bytes(path,GAME_RESULT_SEALED_BYTES,&size);if(!bytes)return NULL;
 char* body=NULL;
 if(size>sizeof(game_result_magic)&&!memcmp(bytes,game_result_magic,sizeof(game_result_magic))){
  DATA_BLOB input={(DWORD)(size-sizeof(game_result_magic)),bytes+sizeof(game_result_magic)},entropy={(DWORD)strlen(name),(BYTE*)name},output={0};
  if(CryptUnprotectData(&input,NULL,&entropy,NULL,NULL,CRYPTPROTECT_UI_FORBIDDEN,&output)){
   if(output.cbData>0&&output.cbData<=GAME_RESULT_BYTES&&!memchr(output.pbData,0,output.cbData)){
    body=malloc(output.cbData+1);if(body){memcpy(body,output.pbData,output.cbData);body[output.cbData]=0;}
   }
   SecureZeroMemory(output.pbData,output.cbData);LocalFree(output.pbData);
  }
 }
 free(bytes);return body;
#else
 size_t size;unsigned char* bytes=game_result_read_bytes(path,GAME_RESULT_SEALED_BYTES,&size);if(!bytes)return NULL;
 size_t length=0;unsigned char* plain=NULL;
 if(size>sizeof(game_result_magic)&&!memcmp(bytes,game_result_magic,sizeof(game_result_magic)))plain=game_result_posix_crypt(false,bytes+sizeof(game_result_magic),size-sizeof(game_result_magic),name,&length);
 free(bytes);
 if(plain&&(!length||length>GAME_RESULT_BYTES||memchr(plain,0,length))){game_result_wipe(plain,length);free(plain);plain=NULL;}
 return (char*)plain;
#endif
}
static bool game_result_seal(const char* path,const char* name,const char* body){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 size_t size=strlen(body);if(!size||size>GAME_RESULT_BYTES)return false;
 DATA_BLOB input={(DWORD)size,(BYTE*)body},entropy={(DWORD)strlen(name),(BYTE*)name},output={0};
 if(!CryptProtectData(&input,L"Vlither final game result",&entropy,NULL,NULL,CRYPTPROTECT_UI_FORBIDDEN,&output))return false;
 char temporary[GAME_RESULT_PATH_MAX+8];bool ok=false;
 if(snprintf(temporary,sizeof(temporary),"%s.tmp",path)<(int)sizeof(temporary)){
  FILE* file=fopen(temporary,"wb");
  if(file){ok=fwrite(game_result_magic,1,sizeof(game_result_magic),file)==sizeof(game_result_magic)&&fwrite(output.pbData,1,output.cbData,file)==output.cbData;if(fclose(file))ok=false;}
  if(ok)ok=MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
  if(!ok)remove(temporary);
 }
 LocalFree(output.pbData);return ok;
#else
 size_t size;unsigned char* sealed=game_result_posix_crypt(true,(const unsigned char*)body,strlen(body),name,&size);if(!sealed)return false;
 char temporary[GAME_RESULT_PATH_MAX+16];bool ok=false;
 if(snprintf(temporary,sizeof(temporary),"%s.tmp.XXXXXX",path)<(int)sizeof(temporary)){
  int fd=mkstemp(temporary);FILE* file=fd<0?NULL:fdopen(fd,"wb");
  if(file){ok=fwrite(game_result_magic,1,sizeof(game_result_magic),file)==sizeof(game_result_magic)&&fwrite(sealed,1,size,file)==size&&fflush(file)==0&&fsync(fd)==0;if(fclose(file))ok=false;}
  else if(fd>=0)close(fd);
  if(ok)ok=rename(temporary,path)==0;
  if(!ok)unlink(temporary);
 }
 free(sealed);return ok;
#endif
}
static bool game_result_save(const char* endpoint,unsigned owner,const char* id,const char* body){
 if(!owner||!game_result_id_valid(id)||!body||!body[0]||strlen(body)>GAME_RESULT_BYTES)return false;
 char directory[USERDATA_PATH_MAX+112],prefix[80],path[GAME_RESULT_PATH_MAX],name[128];
 if(!game_result_scope(directory,sizeof(directory),endpoint,owner))return false;
 game_result_prefix(prefix,sizeof(prefix),endpoint,owner);snprintf(name,sizeof(name),"%s%.32s.dat",prefix,id);
 if(snprintf(path,sizeof(path),"%s/%s",directory,name)>=(int)sizeof(path))return false;
 FILE* old=fopen(path,"rb");if(old){fclose(old);char* saved=game_result_unseal(path,name);bool ok=saved!=NULL;free(saved);return ok;}
 return game_result_seal(path,name,body);
}
// Validate outbox filenames before migrating every account/endpoint, including
// reports belonging to accounts which are not currently logged in.
static bool game_result_legacy_name(const char* name,size_t* prefix_length){
 size_t n=strlen(name);if(n<56||n>=128||strcmp(name+n-5,".json"))return false;
 size_t p=n-37;if(name[16]!='-'||name[p-1]!='-'||p<19)return false;
 for(size_t i=0;i<16;i++)if(!((name[i]>='0'&&name[i]<='9')||(name[i]>='a'&&name[i]<='f')))return false;
 for(size_t i=17;i<p-1;i++)if(name[i]<'0'||name[i]>'9')return false;
 char id[33];memcpy(id,name+p,32);id[32]=0;if(!game_result_id_valid(id))return false;
 *prefix_length=p;return true;
}
static void game_result_migrate_file(const char* source,const char* name){
 // An interrupted older save may have left a plaintext .json.tmp as well.
 char completed_name[128];size_t name_length=strlen(name);
 if(name_length>4&&name_length<sizeof(completed_name)&&!strcmp(name+name_length-4,".tmp")){
  memcpy(completed_name,name,name_length-4);completed_name[name_length-4]=0;name=completed_name;
 }
 size_t prefix_length;if(!game_result_legacy_name(name,&prefix_length))return;
 char root[USERDATA_PATH_MAX+32],directory[USERDATA_PATH_MAX+112],target[GAME_RESULT_PATH_MAX],sealed_name[128];
 if(!game_result_directory(root,sizeof(root)))return;
 if(snprintf(directory,sizeof(directory),"%s/%.*s",root,(int)prefix_length,name)>=(int)sizeof(directory)||!game_result_mkdir(directory))return;
 snprintf(sealed_name,sizeof(sealed_name),"%.*s.dat",(int)(strlen(name)-5),name);
 if(snprintf(target,sizeof(target),"%s/%s",directory,sealed_name)>=(int)sizeof(target))return;
 size_t size;unsigned char* plain=game_result_read_bytes(source,GAME_RESULT_BYTES,&size);if(!plain)return;
 if(memchr(plain,0,size)){free(plain);return;}
 FILE* existing=fopen(target,"rb");bool ok=false;
 if(existing){fclose(existing);char* saved=game_result_unseal(target,sealed_name);ok=saved&&!strcmp(saved,(char*)plain);free(saved);}
 else ok=game_result_seal(target,sealed_name,(char*)plain);
 // Verify the encrypted replacement before removing the plaintext original.
 if(ok){char* saved=game_result_unseal(target,sealed_name);if(saved&&!strcmp(saved,(char*)plain))remove(source);free(saved);}
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 SecureZeroMemory(plain,size);
#endif
 free(plain);
}
static void game_result_migrate_directory(const char* directory,bool children){
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 char pattern[GAME_RESULT_PATH_MAX],path[GAME_RESULT_PATH_MAX];if(snprintf(pattern,sizeof(pattern),"%s/*",directory)>=(int)sizeof(pattern))return;
 WIN32_FIND_DATAA info;HANDLE files=FindFirstFileA(pattern,&info);if(files==INVALID_HANDLE_VALUE)return;
 do{
  if(!strcmp(info.cFileName,".")||!strcmp(info.cFileName,"..")||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))continue;
  if(snprintf(path,sizeof(path),"%s/%s",directory,info.cFileName)>=(int)sizeof(path))continue;
  if(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){if(children)game_result_migrate_directory(path,false);}
  else game_result_migrate_file(path,info.cFileName);
 }while(FindNextFileA(files,&info));FindClose(files);
#else
 DIR* files=opendir(directory);if(!files)return;struct dirent* info;char path[GAME_RESULT_PATH_MAX];
 while((info=readdir(files))){
  if(!strcmp(info->d_name,".")||!strcmp(info->d_name,".."))continue;
  if(snprintf(path,sizeof(path),"%s/%s",directory,info->d_name)>=(int)sizeof(path))continue;
  struct stat status;if(lstat(path,&status))continue;
  if(S_ISDIR(status.st_mode)){if(children)game_result_migrate_directory(path,false);}
  else if(S_ISREG(status.st_mode))game_result_migrate_file(path,info->d_name);
 }closedir(files);
#endif
}
static void game_result_migrate(void){
 char base[USERDATA_PATH_MAX],legacy[USERDATA_PATH_MAX+32],root[USERDATA_PATH_MAX+32];
 if(userdata_dir(base,sizeof(base))&&snprintf(legacy,sizeof(legacy),"%sgame-results",base)<(int)sizeof(legacy))game_result_migrate_directory(legacy,true);
 if(game_result_directory(root,sizeof(root)))game_result_migrate_directory(root,true);
}
static bool game_result_read_file(const char* directory,const char* name,const char* prefix,const char* skip,char* path,size_t cap,char** body){
 size_t p=strlen(prefix),n=strlen(name);if(n!=p+36||strncmp(name,prefix,p)||strcmp(name+n-4,".dat"))return false;
 char id[33];memcpy(id,name+p,32);id[32]=0;if(!game_result_id_valid(id))return false;
 if(snprintf(path,cap,"%s/%s",directory,name)>=(int)cap)return false;
 if(skip&&!strcmp(path,skip))return false;
 *body=game_result_unseal(path,name);return *body!=NULL;
}
static bool game_result_next(const char* endpoint,unsigned owner,const char* skip,char* path,size_t cap,char** body){
 char prefix[80],directory[USERDATA_PATH_MAX+112];*body=NULL;if(!game_result_scope(directory,sizeof(directory),endpoint,owner))return false;game_result_prefix(prefix,sizeof(prefix),endpoint,owner);bool found=false;
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
 char pattern[GAME_RESULT_PATH_MAX];snprintf(pattern,sizeof(pattern),"%s/%s*.dat",directory,prefix);WIN32_FIND_DATAA info;HANDLE files=FindFirstFileA(pattern,&info);if(files==INVALID_HANDLE_VALUE)return false;
 int count=0;do{if(!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))found=game_result_read_file(directory,info.cFileName,prefix,skip,path,cap,body);}while(!found&&++count<4096&&FindNextFileA(files,&info));FindClose(files);
#else
 DIR* files=opendir(directory);if(!files)return false;struct dirent* info;int count=0;while(!found&&(info=readdir(files))&&count++<4096)found=game_result_read_file(directory,info->d_name,prefix,skip,path,cap,body);closedir(files);
#endif
 return found;
}
#endif
