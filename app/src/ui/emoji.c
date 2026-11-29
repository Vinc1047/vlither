#include "emoji.h"

#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "../cimgui/cimgui.h"
#include <external/stb/stb_image.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EMOJI_CATEGORIES 16
typedef struct emoji_entry {uint32_t code;int index;} emoji_entry;
static unsigned char* sheet;
static int sheet_columns,sheet_cell,emoji_count;
static uint32_t* codes;
static emoji_entry* lookup;
static size_t category_start[EMOJI_CATEGORIES+1],categories;
static bool load_attempted;

static int compare_entries(const void* a,const void* b){uint32_t x=((const emoji_entry*)a)->code,y=((const emoji_entry*)b)->code;return x<y?-1:x>y;}
static void emoji_load(void) {
  if(load_attempted)return;load_attempted=true;
  FILE* f=fopen("app/res/textures/emoji.txt","r");if(!f)return;
  int capacity=2048;codes=malloc(sizeof(*codes)*capacity);lookup=malloc(sizeof(*lookup)*capacity);
  char line[32];
  if(codes&&lookup&&fgets(line,sizeof(line),f)&&sscanf(line,"%d %d",&sheet_columns,&sheet_cell)==2&&sheet_columns>0&&sheet_cell>0)
    while(fgets(line,sizeof(line),f)&&emoji_count<capacity) {
      if(line[0]=='#'){if(categories<EMOJI_CATEGORIES)category_start[categories++]=(size_t)emoji_count;continue;}
      unsigned code=0;if(sscanf(line,"%x",&code)!=1||!code)continue;
      if(!categories)category_start[categories++]=0;
      codes[emoji_count]=code;lookup[emoji_count]=(emoji_entry){code,emoji_count};emoji_count++;
    }
  fclose(f);
  int w=0,h=0,c=0;if(emoji_count)sheet=stbi_load("app/res/textures/emoji.png",&w,&h,&c,4);
  if(!sheet||w<sheet_columns*sheet_cell||h<((emoji_count+sheet_columns-1)/sheet_columns)*sheet_cell){if(sheet)stbi_image_free(sheet);sheet=NULL;emoji_count=0;categories=0;return;}
  category_start[categories]=(size_t)emoji_count;
  qsort(lookup,(size_t)emoji_count,sizeof(*lookup),compare_entries);
}
static int emoji_index(uint32_t code) {
  int low=0,high=emoji_count-1;
  while(low<=high){int mid=(low+high)/2;if(lookup[mid].code==code)return lookup[mid].index;if(lookup[mid].code<code)low=mid+1;else high=mid-1;}
  return -1;
}
// Area-averages one sheet cell into a size x size RGBA block, weighting color
// by alpha so transparent texels do not darken the edges.
static void emoji_scale(int index,unsigned char* out,int size) {
  int pitch=sheet_columns*sheet_cell*4;
  const unsigned char* cell=sheet+(size_t)(index/sheet_columns)*sheet_cell*pitch+(size_t)(index%sheet_columns)*sheet_cell*4;
  float step=(float)sheet_cell/size;
  for(int y=0;y<size;y++)for(int x=0;x<size;x++) {
    float x0=x*step,x1=x0+step,y0=y*step,y1=y0+step,sum[4]={0},area=0;
    for(int sy=(int)y0;sy<sheet_cell&&sy<y1;sy++) {
      float wy=fminf(y1,sy+1)-fmaxf(y0,sy);if(wy<=0)continue;
      for(int sx=(int)x0;sx<sheet_cell&&sx<x1;sx++) {
        float wx=fminf(x1,sx+1)-fmaxf(x0,sx);if(wx<=0)continue;
        const unsigned char* p=cell+(size_t)sy*pitch+sx*4;float weight=wx*wy,alpha=p[3]*weight;
        sum[0]+=p[0]*alpha;sum[1]+=p[1]*alpha;sum[2]+=p[2]*alpha;sum[3]+=alpha;area+=weight;
      }
    }
    unsigned char* d=out+((size_t)y*size+x)*4;
    for(int k=0;k<3;k++)d[k]=sum[3]>0?(unsigned char)(sum[k]/sum[3]+.5f):0;
    d[3]=area>0?(unsigned char)(sum[3]/area+.5f):0;
  }
}
// The invisible parts of emoji sequences: variation selectors (the U+FE0F after ❤️) and the zero width joiner. No font
// has them, and drawn as the missing-glyph "?" they made "❤️" read "❤?" (2026-11-23): they take no room and draw nothing.
static bool emoji_invisible(uint32_t c){return c==0xFE0E||c==0xFE0F||c==0x200D;}
static bool emoji_contains(ImFontAtlas* atlas,ImFontConfig* src,ImWchar codepoint){(void)atlas;(void)src;return emoji_invisible(codepoint)||emoji_index(codepoint)>=0;}
static bool emoji_load_glyph(ImFontAtlas* atlas,ImFontConfig* src,ImFontBaked* baked,void* data,ImWchar codepoint,ImFontGlyph* out,float* out_advance) {
  (void)data;
  if(emoji_invisible(codepoint)&&emoji_index(codepoint)<0){if(out_advance){*out_advance=0;return true;}out->Codepoint=codepoint;out->AdvanceX=0;out->Visible=0;out->Colored=0;out->PackId=-1;out->X0=out->Y0=out->X1=out->Y1=0;return true;}
  int index=emoji_index(codepoint);if(index<0)return false;
  float size=fmaxf(4,floorf(baked->Size*.9f)),advance=size+2;
  if(out_advance){*out_advance=advance;return true;}
  int pixels=(int)(size*src->RasterizerDensity*baked->RasterizerDensity+.5f);if(pixels<1)pixels=1;
  ImFontAtlasRectId id=igImFontAtlasPackAddRect(atlas,pixels,pixels,NULL);if(id<0)return false;
  unsigned char* scaled=malloc((size_t)pixels*pixels*4);if(!scaled)return false;
  emoji_scale(index,scaled,pixels);
  out->Codepoint=codepoint;out->AdvanceX=advance;out->Colored=1;out->Visible=1;out->PackId=id;
  out->X0=1;out->Y0=floorf((baked->Size-size)*.5f);out->X1=out->X0+size;out->Y1=out->Y0+size;
  igImFontAtlasBakedSetFontGlyphBitmap(atlas,baked,src,out,igImFontAtlasPackGetRect(atlas,id),scaled,ImTextureFormat_RGBA32,pixels*4);
  free(scaled);return true;
}
static const ImFontLoader emoji_loader={.Name="emoji",.FontSrcContainsGlyph=emoji_contains,.FontBakedLoadGlyph=emoji_load_glyph};

void emoji_font_merge(ImFontAtlas* atlas,float size) {
  emoji_load();if(!emoji_count)return;
  ImFontConfig config={.MergeMode=true,.SizePixels=size,.GlyphMaxAdvanceX=FLT_MAX,.RasterizerDensity=1,.RasterizerMultiply=1,.FontLoader=&emoji_loader,.Name="emoji"};
  ImFontAtlas_AddFont(atlas,&config);
}
size_t emoji_category_count(void){emoji_load();return categories;}
const uint32_t* emoji_category(size_t index,size_t* count) {
  emoji_load();if(index>=categories){*count=0;return NULL;}
  *count=category_start[index+1]-category_start[index];return codes+category_start[index];
}
int emoji_utf8(uint32_t c,char out[5]) {
  int n=c<0x80?1:c<0x800?2:c<0x10000?3:4;
  if(n==1)out[0]=(char)c;
  else if(n==2){out[0]=(char)(0xc0|c>>6);out[1]=(char)(0x80|(c&63));}
  else if(n==3){out[0]=(char)(0xe0|c>>12);out[1]=(char)(0x80|((c>>6)&63));out[2]=(char)(0x80|(c&63));}
  else {out[0]=(char)(0xf0|c>>18);out[1]=(char)(0x80|((c>>12)&63));out[2]=(char)(0x80|((c>>6)&63));out[3]=(char)(0x80|(c&63));}
  out[n]=0;return n;
}

// ---- Search (the chat's emoji picker): app/res/textures/emoji_names.txt, made by tools/make_emoji_names.py from the
// Unicode CLDR names and keywords of every language the client has, lowercase and without accents, "|" between them.
static char** names;static bool names_attempted;
static void names_load(void) {
  if(names_attempted)return;names_attempted=true;emoji_load();if(!emoji_count)return;
  FILE* f=fopen("app/res/textures/emoji_names.txt","rb");if(!f)return;
  names=calloc((size_t)emoji_count,sizeof(*names));if(!names){fclose(f);return;}
  char line[1024];
  while(fgets(line,sizeof(line),f)) {
    if(line[0]=='#')continue;
    unsigned code=0;int used=0;if(sscanf(line,"%x %n",&code,&used)!=1||!used)continue;
    int index=emoji_index(code);if(index<0||names[index])continue;
    char* text=line+used;size_t n=strcspn(text,"\r\n");text[n]=0;
    names[index]=malloc(n+1);if(names[index])memcpy(names[index],text,n+1);
  }
  fclose(f);
}
// One UTF-8 letter of a query folded as the names are: lowercase, accents taken off (the letters of the client's
// languages). *used: the bytes read.
static char fold_letter(const unsigned char* s,int* used) {
  *used=1;
  if(s[0]<0x80)return (char)(s[0]>='A'&&s[0]<='Z'?s[0]+32:s[0]);
  if(s[0]==0xc3&&s[1]>=0x80&&s[1]<=0xbf) {
    *used=2;static const char map[]="aaaaaaaceeeeiiiidnooooo/ouuuuyps" "aaaaaaaceeeeiiiidnooooo/ouuuuypy";
    return map[s[1]-0x80]; // U+00C0..U+00FF; 0xc3 0x80..0xbf
  }
  int n=(s[0]&0xe0)==0xc0?2:(s[0]&0xf0)==0xe0?3:(s[0]&0xf8)==0xf0?4:1;
  for(int i=1;i<n;i++)if(!s[i]){n=i;break;}
  *used=n;return 0;
}
// Whether every word of the folded query starts a word of the emoji's names.
static bool names_match(const char* terms,char words[][32],int count) {
  for(int w=0;w<count;w++) {
    bool found=false;size_t length=strlen(words[w]);
    for(const char* at=terms;*at&&!found;at++)
      if((at==terms||at[-1]==' '||at[-1]=='|')&&!strncmp(at,words[w],length))found=true;
    if(!found)return false;
  }
  return true;
}
size_t emoji_search(const char* query,uint32_t* out,size_t max) {
  names_load();if(!names)return 0;
  char words[8][32];int count=0,length=0;
  for(const unsigned char* s=(const unsigned char*)query;*s;) {
    int used;char c=fold_letter(s,&used);s+=used;
    if(c==' '||c=='|'||!c){if(length){words[count][length]=0;if(++count==8)break;length=0;}continue;}
    if(length<31)words[count][length++]=c;
  }
  if(length&&count<8){words[count][length]=0;count++;}
  if(!count)return 0;
  size_t found=0;
  for(int i=0;i<emoji_count&&found<max;i++)if(names[i]&&names_match(names[i],words,count))out[found++]=codes[i];
  return found;
}
const char* emoji_name(uint32_t code) {
  names_load();int index=names?emoji_index(code):-1;if(index<0||!names[index])return NULL;
  static char first[96];size_t n=strcspn(names[index],"|");if(n>=sizeof(first))n=sizeof(first)-1;
  memcpy(first,names[index],n);first[n]=0;return first;
}

// ---- Recently used (the picker's first section): app/res/user/emoji_recent.txt, newest first.
#define RECENT_MAX 32
static uint32_t recent[RECENT_MAX];static size_t recent_count;static bool recent_loaded;
static void recent_load(void) {
  if(recent_loaded)return;recent_loaded=true;emoji_load();
  FILE* f=fopen("app/res/user/emoji_recent.txt","r");if(!f)return;
  unsigned code;while(recent_count<RECENT_MAX&&fscanf(f,"%x",&code)==1)if(emoji_index(code)>=0)recent[recent_count++]=code;
  fclose(f);
}
const uint32_t* emoji_recent(size_t* count){recent_load();*count=recent_count;return recent;}
void emoji_recent_add(uint32_t code) {
  recent_load();if(emoji_index(code)<0)return;
  size_t at=recent_count;for(size_t i=0;i<recent_count;i++)if(recent[i]==code){at=i;break;}
  if(at==recent_count){if(recent_count<RECENT_MAX)recent_count++;at=recent_count-1;}
  memmove(recent+1,recent,sizeof(*recent)*at);recent[0]=code;
  FILE* f=fopen("app/res/user/emoji_recent.txt","w");if(!f)return;
  for(size_t i=0;i<recent_count;i++)fprintf(f,"%X\n",recent[i]);
  fclose(f);
}
