#include <math.h>
// Vertex ranges remain stable while ImGui merges table draw channels. Only alpha changes;
// player settings, network nicknames and social identities are never modified.
typedef struct identity_text_range { ImDrawList* draw; int first, end; unsigned alpha; bool recorded; bool per_vertex; } identity_text_range;
static identity_text_range identity_ranges[256];
static int identity_count;
static float privacy_regions[64][4];static unsigned privacy_count;
unsigned imgui_recording_private_regions(float* out,unsigned capacity){unsigned count=privacy_count<capacity?privacy_count:capacity;memcpy(out,privacy_regions,count*4*sizeof(float));return privacy_count>capacity?255:count;}
unsigned imgui_recording_private_region_count(void) { return privacy_count; }
void imgui_recording_scale_private_regions(unsigned first, float x, float y, float sx, float sy) {
  ImGuiViewport* vp = igGetMainViewport();
  if (vp->Size.x <= 0 || vp->Size.y <= 0) return;
  ImVec2 origin = {(x - vp->Pos.x) / vp->Size.x, (y - vp->Pos.y) / vp->Size.y};
  for (unsigned i = first; i < privacy_count && i < 64; i++) {
    float* box = privacy_regions[i];
    for (int j = 0; j < 4; j += 2) {
      box[j] = origin.x + (box[j] - origin.x) * sx;
      box[j + 1] = origin.y + (box[j + 1] - origin.y) * sy;
    }
  }
}
static unsigned char* identity_alphas[256];
static int identity_alpha_capacity[256];
void imgui_recording_range(ImDrawList* draw,int first,bool recorded) {
  int size=draw->VtxBuffer.Size-first;
  if(size<=0)return;
  if(identity_count>=256)return;
  int slot=identity_count;
  if(identity_alpha_capacity[slot]<size){
    unsigned char* grown=realloc(identity_alphas[slot],size);
    if(!grown)return;
    identity_alphas[slot]=grown;identity_alpha_capacity[slot]=size;
  }
  for(int i=0;i<size;i++)identity_alphas[slot][i]=(unsigned char)(draw->VtxBuffer.Data[first+i].col>>24);
  identity_ranges[identity_count++]=(identity_text_range){draw,first,draw->VtxBuffer.Size,0,recorded,true};
}
void imgui_recording_replace(ImDrawList* draw, int first, const char* recorded,
                            ImFont* font, float size, float x, float y, unsigned color, const float* clip) {
  if (!recorded) return;
  int end = draw->VtxBuffer.Size;
  if (end == first) return; // Off-screen/clipped items must not add an alias outside their layout.
 if(privacy_count<64){ImGuiViewport* viewport=igGetMainViewport();float* r=privacy_regions[privacy_count];r[0]=r[2]=draw->VtxBuffer.Data[first].pos.x;r[1]=r[3]=draw->VtxBuffer.Data[first].pos.y;for(int i=first;i<end;i++){ImVec2 p=draw->VtxBuffer.Data[i].pos;r[0]=fminf(r[0],p.x);r[1]=fminf(r[1],p.y);r[2]=fmaxf(r[2],p.x);r[3]=fmaxf(r[3],p.y);}r[2]=fmaxf(r[2],x+size*strlen(recorded));for(int k=0;k<4;k++)r[k]=(r[k]-(k%2?viewport->Pos.y:viewport->Pos.x))/(k%2?viewport->Size.y:viewport->Size.x);privacy_count++;}else privacy_count=255;
  ImVec4 bounds;
  if (clip) bounds = (ImVec4){clip[0],clip[1],clip[2],clip[3]};
  ImDrawList_AddText_FontPtr(draw, font, size, (ImVec2){x,y}, color, recorded, NULL, 0, clip ? &bounds : NULL);
  if (identity_count + 2 <= 256) {
    identity_ranges[identity_count++] = (identity_text_range){draw,first,end,color & 0xff000000,false};
    identity_ranges[identity_count++] = (identity_text_range){draw,end,draw->VtxBuffer.Size,color & 0xff000000,true};
  } else {
    // Fail closed for the recording if a future overlay exceeds the range budget.
    for (int i=first;i<end;i++) draw->VtxBuffer.Data[i].col &= 0x00ffffff;
  }
}
void imgui_recording_text(const char* live, const char* recorded, float r, float g, float b, float a) {
  ImDrawList* draw = igGetWindowDrawList();
  int first = draw->VtxBuffer.Size;
  ImVec4 color = {r,g,b,a};
  igTextColored(color, "%s", live);
  ImVec2 at; igGetItemRectMin(&at);
  imgui_recording_replace(draw, first, recorded, igGetFont(), igGetFontSize(), at.x, at.y,
                          igGetColorU32_Vec4(color), NULL);
}
bool imgui_recording_identity_pending(void) { return identity_count > 0; }
void imgui_recording_identity_show(bool recorded) {
  for (int j=0;j<identity_count;j++) {
    identity_text_range* range = &identity_ranges[j];
    unsigned alpha = range->recorded == recorded ? range->alpha : 0;
    for (int i=range->first;i<range->end;i++) {
      unsigned a=range->per_vertex?(range->recorded==recorded?(unsigned)identity_alphas[j][i-range->first]<<24:0):alpha;
      range->draw->VtxBuffer.Data[i].col = (range->draw->VtxBuffer.Data[i].col & 0x00ffffff) | a;
    }
  }
}

