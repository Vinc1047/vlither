#include "clip_music.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>


// Saved Music is plain PCM WAV: decode it directly, so reuse does not depend on installed codecs.
static uint32_t music_u32(const unsigned char* p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static unsigned music_u16(const unsigned char* p){return p[0]|(unsigned)p[1]<<8;}
static int16_t* music_wav(const wchar_t* path,int rate,size_t* frames){
 if(!path||rate<8000||rate>384000)return NULL;
#ifdef _WIN32
 FILE* f=_wfopen(path,L"rb");
#else
 char name[4096];if(wcstombs(name,path,sizeof(name))>=sizeof(name))return NULL;FILE* f=fopen(name,"rb");
#endif
 if(!f)return NULL;unsigned char head[16];if(fread(head,1,12,f)!=12||memcmp(head,"RIFF",4)||memcmp(head+8,"WAVE",4)){fclose(f);return NULL;}
 unsigned channels=0,input_rate=0;uint32_t bytes=0;long data_at=0;
 for(int chunk=0;chunk<128&&fread(head,1,8,f)==8;chunk++){
  uint32_t length=music_u32(head+4);long start=ftell(f);if(start<0||length>0x7fffffffu-(unsigned long)start)break;
  if(!memcmp(head,"fmt ",4)){if(length<16||fread(head,1,16,f)!=16||music_u16(head)!=1||music_u16(head+14)!=16)break;channels=music_u16(head+2);input_rate=music_u32(head+4);}
  else if(!memcmp(head,"data",4)){bytes=length;data_at=start;}
  if(channels&&data_at)break;if(fseek(f,start+(long)length+(length&1),SEEK_SET))break;
 }
 if((channels!=1&&channels!=2)||input_rate<8000||input_rate>384000||!bytes||!data_at){fclose(f);return NULL;}
 size_t available=bytes/(channels*2),limit=(size_t)input_rate*CLIP_MUSIC_LONGEST;if(available>limit)available=limit;size_t count=(size_t)((uint64_t)available*rate/input_rate);
 int16_t* input=available?malloc(available*channels*2):NULL;int16_t* output=count?malloc(count*4):NULL;
 if(!input||!output||fseek(f,data_at,SEEK_SET)||fread(input,channels*2,available,f)!=available){free(input);free(output);fclose(f);return NULL;}fclose(f);
 for(size_t i=0;i<count;i++){double at=(double)i*input_rate/rate;size_t first=(size_t)at;if(first>=available)first=available-1;size_t second=first+1<available?first+1:first;double fraction=at-first;for(int side=0;side<2;side++){int c=channels==1?0:side;output[i*2+side]=(int16_t)(input[first*channels+c]+(input[second*channels+c]-input[first*channels+c])*fraction);}}
 free(input);*frames=count;return output;
}
#ifdef _WIN32
#define COBJMACROS
#include <initguid.h>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

// Read by Media Foundation, whose libraries are asked for only here (see clip_export.c).
int16_t* clip_music_load(const wchar_t* path, int rate, size_t* frames) {
  *frames = 0;
  int16_t* wav=music_wav(path,rate,frames);if(wav)return wav;
  if (!path || rate < 8000) return NULL;
  HMODULE platform = LoadLibraryA("mfplat.dll"), readwrite = LoadLibraryA("mfreadwrite.dll");
  HRESULT(WINAPI* startup)(ULONG, DWORD) = platform ? (void*)GetProcAddress(platform, "MFStartup") : NULL;
  HRESULT(WINAPI* shutdown)(void) = platform ? (void*)GetProcAddress(platform, "MFShutdown") : NULL;
  HRESULT(WINAPI* media_type)(IMFMediaType**) = platform ? (void*)GetProcAddress(platform, "MFCreateMediaType") : NULL;
  HRESULT(WINAPI* reader_from)(LPCWSTR, IMFAttributes*, IMFSourceReader**) = readwrite ? (void*)GetProcAddress(readwrite, "MFCreateSourceReaderFromURL") : NULL;
  HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
  bool started = startup && shutdown && media_type && reader_from && SUCCEEDED(startup(MF_VERSION, MFSTARTUP_LITE));
  IMFSourceReader* reader = NULL;
  IMFMediaType *asked = NULL, *given = NULL;
  int16_t* out = NULL;
  size_t count = 0, room = 0;
  const size_t longest = (size_t)rate * CLIP_MUSIC_LONGEST;
  bool ok = started && SUCCEEDED(reader_from(path, NULL, &reader));
  if (ok) {
    // Only the sound, as plain 16-bit samples; at the file's own rate and channels, which are brought to
    // the clip's below.
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
    ok = SUCCEEDED(media_type(&asked));
    if (ok) {
      IMFMediaType_SetGUID(asked, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
      IMFMediaType_SetGUID(asked, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
      IMFMediaType_SetUINT32(asked, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
      ok = SUCCEEDED(IMFSourceReader_SetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, NULL, asked)) &&
           SUCCEEDED(IMFSourceReader_GetCurrentMediaType(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &given));
    }
  }
  UINT32 channels = 0, file_rate = 0, bits = 0;
  if (ok) {
    IMFMediaType_GetUINT32(given, &MF_MT_AUDIO_NUM_CHANNELS, &channels);
    IMFMediaType_GetUINT32(given, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &file_rate);
    IMFMediaType_GetUINT32(given, &MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
    ok = channels >= 1 && channels <= 8 && file_rate >= 4000 && file_rate <= 384000 && bits == 16;
  }
  // The file's sample frames go by at `step` for each one written; `at` is where in the file the next
  // one written lies, and `before` the last frame of the piece read before (for the frame in between).
  double step = ok ? (double)file_rate / rate : 1, at = 0;
  uint64_t passed = 0;  // file frames in the pieces read before this one
  int16_t before[2] = {0, 0};
  while (ok && count < longest) {
    DWORD flags = 0;
    IMFSample* sample = NULL;
    if (FAILED(IMFSourceReader_ReadSample(reader, (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, NULL, &flags, NULL, &sample))) break;
    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
      if (sample) IMFSample_Release(sample);
      break;
    }
    if (!sample) continue;
    IMFMediaBuffer* buffer = NULL;
    BYTE* data = NULL;
    DWORD length = 0;
    if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(sample, &buffer)) && SUCCEEDED(IMFMediaBuffer_Lock(buffer, &data, NULL, &length))) {
      const int16_t* in = (const int16_t*)data;
      size_t have = length / (channels * 2);
      // Every frame to write whose place lies in this piece (or between the last one's end and its start).
      while (count < longest && at < (double)(passed + have)) {
        double place = at - (double)passed;  // from -1 (the frame before this piece) to have - 1
        long whole = (long)(place < 0 ? -1 : place);
        float part = (float)(place - whole);
        if (whole + 1 >= (long)have) break;  // its second frame is in the next piece
        int16_t first[2], second[2];
        for (int side = 0; side < 2; side++) {
          // One channel goes to both sides; of more than two, the first two are taken.
          int channel = channels == 1 ? 0 : side;
          first[side] = whole < 0 ? before[side] : in[(size_t)whole * channels + channel];
          second[side] = in[(size_t)(whole + 1) * channels + channel];
        }
        if (count == room) {
          size_t grown = room ? room * 2 : (size_t)rate * 60;
          int16_t* larger = realloc(out, grown * 2 * sizeof(int16_t));
          if (!larger) { ok = false; break; }
          out = larger;
          room = grown;
        }
        out[count * 2] = (int16_t)(first[0] + (second[0] - first[0]) * part);
        out[count * 2 + 1] = (int16_t)(first[1] + (second[1] - first[1]) * part);
        count++;
        at += step;
      }
      if (have) {
        before[0] = in[(have - 1) * channels];
        before[1] = in[(have - 1) * channels + (channels == 1 ? 0 : 1)];
      }
      passed += have;
      IMFMediaBuffer_Unlock(buffer);
    }
    if (buffer) IMFMediaBuffer_Release(buffer);
    IMFSample_Release(sample);
  }
  if (asked) IMFMediaType_Release(asked);
  if (given) IMFMediaType_Release(given);
  if (reader) IMFSourceReader_Release(reader);
  if (started) shutdown();
  if (SUCCEEDED(com)) CoUninitialize();
  if (readwrite) FreeLibrary(readwrite);
  if (platform) FreeLibrary(platform);
  if (!ok || !count) {
    free(out);
    return NULL;
  }
  *frames = count;
  return out;
}
#else
int16_t* clip_music_load(const wchar_t* path, int rate, size_t* frames) {
  *frames = 0;return music_wav(path,rate,frames);
}
#endif
