#include "clip_saved_music.h"
#include "clip_writer.h"
#include "clip_music.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#endif
#define SONG_DIR "app/res/user/saved-music"
static void wav_u32(FILE* f,uint32_t n){for(int i=0;i<4;i++)fputc((n>>(i*8))&255,f);}
static void wav_u16(FILE* f,uint16_t n){fputc(n&255,f);fputc(n>>8,f);}
static bool wav_header(FILE* f,int rate,uint64_t frames){if(rate<8000||rate>384000||!frames||frames>(UINT32_MAX-36)/4)return false;fwrite("RIFF",1,4,f);wav_u32(f,36+(uint32_t)(frames*4));fwrite("WAVEfmt ",1,8,f);wav_u32(f,16);wav_u16(f,1);wav_u16(f,2);wav_u32(f,rate);wav_u32(f,rate*4);wav_u16(f,4);wav_u16(f,16);fwrite("data",1,4,f);wav_u32(f,(uint32_t)(frames*4));return !ferror(f);}
bool clip_saved_music_write(const char* source,const char* target){
 if(!source||!target||!strcmp(source,target))return false;
 clip_info info={0};bool native=clip_info_read(source,&info),okay=false;int16_t* decoded=NULL;size_t count=0;int rate=info.audio_rate;uint64_t frames=info.audio_frames;
 if(native&&(!rate||!frames)){clip_info_free(&info);return false;}
 if(!native){
#ifdef _WIN32
 wchar_t wide[1024];if(!MultiByteToWideChar(CP_UTF8,0,source,-1,wide,1024))return false;rate=48000;decoded=clip_music_load(wide,rate,&count);frames=count;if(!decoded||!frames){free(decoded);return false;}
#else
 return false;
#endif
 }
 FILE* input=native?fopen(source,"rb"):NULL;FILE* out=(!native||input)?fopen(target,"wb"):NULL;
 if(out&&wav_header(out,rate,frames)){int16_t buffer[8192*2];uint64_t written=0;okay=true;while(written<frames){size_t n=(size_t)(frames-written);if(n>8192)n=8192;const int16_t* samples=decoded?decoded+written*2:buffer;if(native&&clip_audio_read(input,&info,written,n,buffer)!=n){okay=false;break;}if(fwrite(samples,4,n,out)!=n){okay=false;break;}written+=n;}}
 if(input)fclose(input);if(out&&fclose(out))okay=false;clip_info_free(&info);free(decoded);if(!okay)remove(target);return okay;
}
#ifdef _WIN32
static HANDLE song_thread;static volatile LONG song_done;static bool song_okay,last_okay;static unsigned song_generation;
typedef struct {char source[260],target[260],title[128];} song_job;
static DWORD WINAPI song_main(void* data){song_job* job=data;char temp[280];snprintf(temp,sizeof(temp),"%s.part",job->target);bool okay=clip_saved_music_write(job->source,temp);if(okay&&rename(temp,job->target))okay=false;if(!okay)remove(temp);if(okay){char meta[280];snprintf(meta,sizeof(meta),"%s.title",job->target);FILE* f=fopen(meta,"wb");if(f){fputs(job->title,f);fclose(f);}}free(job);song_okay=okay;InterlockedExchange(&song_done,1);return 0;}
static void song_reap(void){if(song_thread&&InterlockedCompareExchange(&song_done,0,0)){WaitForSingleObject(song_thread,INFINITE);CloseHandle(song_thread);song_thread=NULL;last_okay=song_okay;song_generation++;}}
bool clip_saved_music_start(const char* source,const char* title){song_reap();if(song_thread||!source||strlen(source)>=260)return false;_mkdir("app/res/user");_mkdir(SONG_DIR);song_job* job=calloc(1,sizeof(*job));if(!job)return false;snprintf(job->source,sizeof(job->source),"%s",source);snprintf(job->title,sizeof(job->title),"%s",title&&title[0]?title:"Clip audio");for(char* c=job->title;*c;c++)if((unsigned char)*c<32)*c=' ';static unsigned sequence;bool unique=false;for(int n=0;n<1000;n++){snprintf(job->target,sizeof(job->target),SONG_DIR "/music-%lld-%010lu-%04u.wav",(long long)time(NULL),(unsigned long)GetTickCount(),++sequence);if(GetFileAttributesA(job->target)==INVALID_FILE_ATTRIBUTES){unique=true;break;}}if(!unique){free(job);return false;}InterlockedExchange(&song_done,0);song_thread=CreateThread(NULL,0,song_main,job,0,NULL);if(!song_thread){free(job);return false;}return true;}
bool clip_saved_music_busy(void){song_reap();return song_thread!=NULL;}
bool clip_saved_music_result(unsigned* seen,bool* okay){song_reap();if(*seen==song_generation)return false;*seen=song_generation;*okay=last_okay;return true;}
static int song_compare(const void* a,const void* b){return strcmp(((const clip_saved_song*)b)->path,((const clip_saved_song*)a)->path);}
int clip_saved_music_list(clip_saved_song* songs,int capacity){WIN32_FIND_DATAA found;HANDLE scan=FindFirstFileA(SONG_DIR "/music-*.wav",&found);if(scan==INVALID_HANDLE_VALUE)return 0;int count=0;do{if(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;if(capacity<=0)break;int slot=count;if(count>=capacity){slot=0;for(int i=1;i<count;i++)if(strcmp(songs[i].path,songs[slot].path)<0)slot=i;char candidate[260];snprintf(candidate,sizeof(candidate),SONG_DIR "/%s",found.cFileName);if(strcmp(candidate,songs[slot].path)<=0)continue;}else count++;clip_saved_song* song=&songs[slot];snprintf(song->path,sizeof(song->path),SONG_DIR "/%s",found.cFileName);snprintf(song->name,sizeof(song->name),"%s",found.cFileName);char meta[280];snprintf(meta,sizeof(meta),"%s.title",song->path);FILE* f=fopen(meta,"rb");if(f){if(fgets(song->name,sizeof(song->name),f))song->name[strcspn(song->name,"\r\n")]=0;fclose(f);}}while(FindNextFileA(scan,&found));FindClose(scan);qsort(songs,count,sizeof(*songs),song_compare);return count;}
void clip_saved_music_destroy(void){if(song_thread){WaitForSingleObject(song_thread,INFINITE);CloseHandle(song_thread);song_thread=NULL;}}
#else
bool clip_saved_music_start(const char* path,const char* title){(void)path;(void)title;return false;}bool clip_saved_music_busy(void){return false;}bool clip_saved_music_result(unsigned* seen,bool* okay){(void)seen;(void)okay;return false;}int clip_saved_music_list(clip_saved_song* songs,int capacity){(void)songs;(void)capacity;return 0;}void clip_saved_music_destroy(void){}
#endif
