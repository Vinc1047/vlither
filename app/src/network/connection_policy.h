#ifndef CONNECTION_POLICY_H
#define CONNECTION_POLICY_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define GAME_CONNECT_INTERVAL_MS 3333u
#define GAME_WEB_PING_MS 250
#define GAME_WEB_BOOST_MS 50
#define GAME_WEB_STEER_MS 33
#define GAME_WEB_LAG_MS 750
typedef enum game_challenge_kind { GAME_CHALLENGE_INVALID, GAME_CHALLENGE_LEGACY } game_challenge_kind;
// Retain the established legacy byte/modulo response for older servers.
static inline bool game_legacy_challenge_response(const uint8_t* text,size_t size,uint8_t out[27]) {
 if(!text||!out||size<84)return false;
 uint8_t decoded[42];int shift=23,value=0;
 for(unsigned i=0;i<84;i++){
  int ch=text[i];if(ch<=96)ch+=32;
  int nibble=(ch-97-shift)%26;if(nibble<0)nibble+=26;
  value=value*16+nibble;shift+=17;
  if(i&1){decoded[i/2]=(uint8_t)value;value=0;}
 }
 int offset=0;
 for(unsigned i=0;i<27;i++){
  int ch=decoded[i<5?9+i:15+i],base=65;
  if(ch>=97){base=97;ch-=32;}
  ch-=65;if(!i)offset=3+ch;
  out[i]=(uint8_t)((ch+offset)%26+base);offset+=2+ch;
 }
 return true;
}
static inline game_challenge_kind game_server_challenge_response_kind(const uint8_t* text,size_t size,uint8_t out[27]) {
 if(!text||!out||size<84)return GAME_CHALLENGE_INVALID;
 return game_legacy_challenge_response(text,size,out)?GAME_CHALLENGE_LEGACY:GAME_CHALLENGE_INVALID;
}
static inline bool game_server_challenge_response(const uint8_t* text,size_t size,uint8_t out[27]) {
 return game_server_challenge_response_kind(text,size,out)!=GAME_CHALLENGE_INVALID;
}
// Match browser ASCII nickname normalization after interpreting input as UTF-8.
// A supplementary code point occupies two UTF-16 units in the browser.
static inline size_t game_web_nickname(char out[25],const char* text){
 size_t written=0,consumed=0;const uint8_t* at=(const uint8_t*)text;
 while(at&&consumed<24&&*at&&written<24){
  uint32_t cp=*at++;consumed++;unsigned more=0;
  if(cp>=0xc2&&cp<=0xdf){cp&=31;more=1;}
  else if(cp>=0xe0&&cp<=0xef){cp&=15;more=2;}
  else if(cp>=0xf0&&cp<=0xf4){cp&=7;more=3;}
  else if(cp>=128)cp=0xfffd;
  const uint8_t* continuation=at;bool valid=true;
  for(unsigned i=0;i<more;i++){if(consumed+i>=24||!at[i]||(at[i]&0xc0)!=0x80){valid=false;break;}cp=(cp<<6)|(at[i]&63);}
  if(valid){at=continuation+more;consumed+=more;}else cp=0xfffd;
  out[written++]=cp>=32&&cp<=127?(char)cp:' ';
  if(cp>0xffff&&written<24)out[written++]=' ';
 }
 out[written]=0;return written;
}
// Clock is monotonic mg_millis(), independent of the game clock and its resets.
typedef struct connection_gate { uint64_t last; bool started; } connection_gate;
static inline bool connection_gate_ready(const connection_gate* gate,uint64_t now){return !gate->started||(now>=gate->last&&now-gate->last>=GAME_CONNECT_INTERVAL_MS);}
static inline void connection_gate_started(connection_gate* gate,uint64_t now){gate->started=true;gate->last=now;}
#define GAME_ORIGIN_HEADER "Origin: http://slither.com\r\n"
#define GAME_MOBILE_HEADERS "User-Agent: Mozilla/5.0 (Linux; Android 13; Mobile) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Mobile Safari/537.36\r\nSec-CH-UA-Mobile: ?1\r\n"
// Slither's packed-message framing. A failed read must never dispatch a partial packet.
typedef struct game_packet_reader {const uint8_t* data;size_t length,offset;bool bundled;} game_packet_reader;
static inline int game_packet_next(game_packet_reader* reader,const uint8_t** packet,size_t* size){
 if(reader->offset==reader->length)return 0;
 if(reader->offset>reader->length||!reader->data)return -1;
 size_t length=reader->length-reader->offset;
 if(reader->bundled){
  unsigned byte=reader->data[reader->offset++];
  if(byte<32){if(reader->offset==reader->length)return -1;length=(byte<<8)|reader->data[reader->offset++];}
  else length=byte-32;
  if(!length||length>reader->length-reader->offset)return -1;
 }
 *packet=reader->data+reader->offset;*size=length;reader->offset+=length;return 1;
}
// The join packet has one byte for its name length. Preserve the supplied UTF-8 bytes.
static inline size_t game_observer_nickname(char out[256],const char* text){size_t n=text?strlen(text):0;if(n>255)return (size_t)-1;if(n)memcpy(out,text,n);out[n]=0;return n;}

#endif
