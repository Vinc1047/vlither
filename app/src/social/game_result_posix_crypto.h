#ifndef VLITHER_GAME_RESULT_POSIX_CRYPTO_H
#define VLITHER_GAME_RESULT_POSIX_CRYPTO_H
// OpenSSL is loaded at runtime to avoid adding a dependency to Windows builds.
// If the OS crypto library is unavailable, saving fails rather than writing JSON.
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <openssl/evp.h>
static void game_result_wipe(void* data,size_t size){volatile unsigned char* p=data;while(size--)*p++=0;}
static bool game_result_random(unsigned char* bytes,size_t size){
 FILE* file=fopen("/dev/urandom","rb");if(!file)return false;
 bool ok=fread(bytes,1,size,file)==size;fclose(file);return ok;
}
static bool game_result_key(unsigned char key[32],bool create){
 const char* path="app/res/user/game-results/.key";
 int fd=open(path,O_RDONLY|O_NOFOLLOW);
 if(fd<0&&errno==ENOENT&&create){
  unsigned char generated[32];if(!game_result_random(generated,sizeof(generated)))return false;
  char temporary[]="app/res/user/game-results/.key.tmp.XXXXXX";int out=mkstemp(temporary);
  if(out<0){game_result_wipe(generated,sizeof(generated));return false;}
  bool ok=fchmod(out,0600)==0&&write(out,generated,sizeof(generated))==(ssize_t)sizeof(generated)&&fsync(out)==0;
  if(close(out))ok=false;
  game_result_wipe(generated,sizeof(generated));
  if(ok)ok=link(temporary,path)==0||errno==EEXIST;
  unlink(temporary);if(!ok)return false;
  fd=open(path,O_RDONLY|O_NOFOLLOW);
 }
 if(fd<0)return false;
 struct stat info;bool ok=fstat(fd,&info)==0&&S_ISREG(info.st_mode)&&info.st_uid==geteuid()&&!(info.st_mode&077)&&info.st_size==32&&read(fd,key,32)==32;
 close(fd);return ok;
}
static unsigned char* game_result_posix_crypt(bool encrypt,const unsigned char* input,size_t size,const char* name,size_t* output_size){
 *output_size=0;if((!encrypt&&size<28)||size>GAME_RESULT_BYTES+28)return NULL;
 void* lib=dlopen("libcrypto.so.3",RTLD_NOW|RTLD_LOCAL);if(!lib)lib=dlopen("libcrypto.so.1.1",RTLD_NOW|RTLD_LOCAL);if(!lib)return NULL;
 EVP_CIPHER_CTX* (*ctx_new)(void)=dlsym(lib,"EVP_CIPHER_CTX_new");
 void (*ctx_free)(EVP_CIPHER_CTX*)=dlsym(lib,"EVP_CIPHER_CTX_free");
 const EVP_CIPHER* (*cipher)(void)=dlsym(lib,"EVP_aes_256_gcm");
 int (*init)(EVP_CIPHER_CTX*,const EVP_CIPHER*,ENGINE*,const unsigned char*,const unsigned char*)=dlsym(lib,encrypt?"EVP_EncryptInit_ex":"EVP_DecryptInit_ex");
 int (*update)(EVP_CIPHER_CTX*,unsigned char*,int*,const unsigned char*,int)=dlsym(lib,encrypt?"EVP_EncryptUpdate":"EVP_DecryptUpdate");
 int (*final)(EVP_CIPHER_CTX*,unsigned char*,int*)=dlsym(lib,encrypt?"EVP_EncryptFinal_ex":"EVP_DecryptFinal_ex");
 int (*ctrl)(EVP_CIPHER_CTX*,int,int,void*)=dlsym(lib,"EVP_CIPHER_CTX_ctrl");
 if(!ctx_new||!ctx_free||!cipher||!init||!update||!final||!ctrl){dlclose(lib);return NULL;}
 unsigned char key[32]={0},nonce[12];size_t plain_size=encrypt?size:size-28;
 unsigned char* output=malloc(plain_size+29);EVP_CIPHER_CTX* ctx=ctx_new();bool ok=output&&ctx&&game_result_key(key,encrypt);
 if(ok){if(encrypt)ok=game_result_random(nonce,sizeof(nonce));else memcpy(nonce,input,sizeof(nonce));}
 int written=0,tail=0,ignored=0;unsigned char* dest=output?output+(encrypt?12:0):NULL;
 if(ok)ok=init(ctx,cipher(),NULL,NULL,NULL)==1&&ctrl(ctx,EVP_CTRL_GCM_SET_IVLEN,12,NULL)==1&&init(ctx,NULL,NULL,key,nonce)==1&&update(ctx,NULL,&ignored,(const unsigned char*)name,(int)strlen(name))==1;
 if(ok)ok=update(ctx,dest,&written,input+(encrypt?0:12),(int)plain_size)==1;
 if(ok&&!encrypt)ok=ctrl(ctx,EVP_CTRL_GCM_SET_TAG,16,(void*)(input+12+plain_size))==1;
 if(ok)ok=final(ctx,dest+written,&tail)==1&&(size_t)(written+tail)==plain_size;
 if(ok&&encrypt){memcpy(output,nonce,12);ok=ctrl(ctx,EVP_CTRL_GCM_GET_TAG,16,output+12+plain_size)==1;}
 game_result_wipe(key,sizeof(key));if(ctx)ctx_free(ctx);dlclose(lib);
 if(!ok){if(output)game_result_wipe(output,plain_size+29);free(output);return NULL;}
 *output_size=encrypt?plain_size+28:plain_size;output[*output_size]=0;return output;
}
#endif
