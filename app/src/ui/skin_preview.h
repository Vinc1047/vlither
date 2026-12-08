#ifndef UI_SKIN_PREVIEW_H
#define UI_SKIN_PREVIEW_H
#include "../user.h"
#include "../game/skin_colors.h"
#include "../imgui_setup.h"
#include <math.h>
#include <string.h>
#ifdef __ANDROID__
#include "android_port.h"
#endif
// All UI skin cards, editors and tag previews share this geometry and shading.
typedef struct skin_preview_spec {
 const char* code;int default_skin,accessory,parts;bool placeholders,follow_eyes,social;
 const uint32_t* tag;float tag_rotation,tag_scale,tag_distance;unsigned rope;
} skin_preview_spec;
static inline float skin_preview_wave(float t,float diameter,float phase){return sinf(t*.13f+phase)*diameter*.16f;}
static inline ImVec2 skin_preview_point(ImVec2 head,float index,float step,float diameter,float phase){return (ImVec2){head.x-index*step,head.y+skin_preview_wave(index,diameter,phase)};}
static inline VkDescriptorSet skin_preview_texture(tenv* env,VkDescriptorSet* atlas){renderer* r=env->usr->r;if(!*atlas&&env->ctx&&r&&r->tex_atlas&&r->tex_atlas->view)*atlas=igImplVulkan_AddTexture(r->linear_sampler,r->tex_atlas->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);return *atlas;}
static inline void skin_preview_image(ImDrawList* draw,VkDescriptorSet atlas,vec4s uv,ImVec2 center,float size,ImU32 tint){if(atlas){float inset=fminf(.1f,.75f/fmaxf(size,1));uv.x+=uv.z*inset;uv.y+=uv.w*inset;uv.z*=1-2*inset;uv.w*=1-2*inset;ImDrawList_AddImage(draw,(ImTextureRef){._TexID=(ImTextureID)(uintptr_t)atlas},(ImVec2){center.x-size*.5f,center.y-size*.5f},(ImVec2){center.x+size*.5f,center.y+size*.5f},(ImVec2){uv.x,uv.y},(ImVec2){uv.x+uv.z,uv.y+uv.w},tint);}}
#ifdef __ANDROID__
static inline float skin_preview_gaze_angle(uint32_t id, uint32_t tick) {
 uint32_t bits = id ^ (tick * 0x9e3779b9u);
 bits = (bits ^ (bits >> 16)) * 0x7feb352du;
 bits = (bits ^ (bits >> 15)) * 0x846ca68bu;
 return ((bits ^ (bits >> 16)) & 65535u) * (2 * PI / 65536);
}
static inline ImVec2 skin_preview_gaze_target(const skin_preview_spec* spec, ImVec2 head, float diameter) {
 // Window-local layout keeps the target's phase stable as its card scrolls.
 ImVec2 pos;
 igGetCursorPos(&pos);
 uint32_t id = igGetID_Str(spec->code && *spec->code ? spec->code : "##skin_gaze");
 id ^= (uint32_t)(int)pos.x * 0x9e3779b9u ^ (uint32_t)(int)pos.y * 0x85ebca6bu;
 double clock = igGetTime() * .6 + (id & 255u) / 256.0;
 uint32_t tick = (uint32_t)clock;
 float t = (float)(clock - tick);
 float from = skin_preview_gaze_angle(id, tick), to = skin_preview_gaze_angle(id, tick + 1);
 float angle = from + remainderf(to - from, 2 * PI) * (t * t * (3 - 2 * t));
 float reach = fmaxf(48, diameter * 3);
 return (ImVec2){head.x + cosf(angle) * reach, head.y + sinf(angle) * reach};
}
#endif
static inline void skin_preview_draw(tenv* env,VkDescriptorSet atlas,ImDrawList* draw,ImVec2 at,float width,float height,float diameter,const skin_preview_spec* spec){
 game_data* data=&env->usr->gdata;int colors[MAX_SKIN_CODE_LEN],pattern=0;
 if(spec->default_skin>=0&&spec->default_skin<NUM_DEFAULT_SKINS){int n=data->default_skins[spec->default_skin][0];if(n>0&&n<64)for(int i=0;i<n;i++){int color=data->default_skins[spec->default_skin][1+i];colors[pattern++]=skin_color_group(color);}}
 else if(spec->default_skin>=NUM_DEFAULT_SKINS)colors[pattern++]=SKIN_FALLBACK_COLOR;
 else if(spec->code)for(const char* p=spec->code;*p&&pattern<MAX_SKIN_CODE_LEN;p++){int color=SKIN_FALLBACK_COLOR;for(int i=0;i<NUM_COLOR_GROUPS;i++)if(data->ntl_cg_map[i]==*p){color=i;break;}colors[pattern++]=color;}
 int parts=spec->parts>0?spec->parts:80;if(spec->placeholders&&pattern>parts)parts=pattern;if(parts<1)parts=1;
 if(spec->tag&&spec->tag_scale>0)diameter=fminf(diameter,(height-6)/(1.5f*spec->tag_scale+.32f));
 diameter=fmaxf(4,fminf(diameter,height*.72f));float step=fminf(diameter*.27f,fmaxf(0,(width-diameter-12)/fmaxf(1,parts-1))),span=diameter+step*(parts-1),phase=(float)igGetTime()*.65f;
 ImVec2 base={at.x+(width-span)*.5f+span-diameter*.5f,at.y+height*.5f};
 ImDrawList_PushClipRect(draw,at,(ImVec2){at.x+width,at.y+height},true);
 for(int i=parts-1;i>=0;i--){ImVec2 center=skin_preview_point(base,i,step,diameter,phase);int color=pattern?colors[i%pattern]:-1;
  if(spec->placeholders&&spec->default_skin<0&&i>=pattern)color=-1;
  if(color>=0){if(atlas)skin_preview_image(draw,atlas,data->cg_uvs[color],center,diameter,0xffffffff);else{vec3s c=data->cg_colors[color];ImDrawList_AddCircleFilled(draw,center,diameter*.5f,igColorConvertFloat4ToU32((ImVec4){c.x,c.y,c.z,1}),24);}}
  else {ImDrawList_AddCircleFilled(draw,center,diameter*.5f,0xff4b4845,24);ImDrawList_AddCircle(draw,center,diameter*.5f,0xff625e58,24,1);}
 }
 ImVec2 head=skin_preview_point(base,0,step,diameter,phase);float angle=atan2f(-diameter*.16f*.13f*cosf(phase),fmaxf(1,step)),fx=cosf(angle),fy=sinf(angle);
 default_skin_data* dfs=data->dfs+(spec->default_skin>=0&&spec->default_skin<NUM_DEFAULT_SKINS?spec->default_skin+1:0);
 ImVec2 target;
 igGetMousePos(&target);
#ifdef __ANDROID__
 if(spec->social && spec->follow_eyes && !android_port_mouse_used()) target=skin_preview_gaze_target(spec,head,diameter);
#endif
 for(int side=-1;side<=1;side+=2){float x=diameter*.22f,y=side*diameter*.2f;ImVec2 eye={head.x+fx*x-fy*y,head.y+fy*x+fx*y};float dx=fx*diameter*.06f,dy=fy*diameter*.06f;
  if(spec->follow_eyes){dx=target.x-eye.x;dy=target.y-eye.y;float distance=sqrtf(dx*dx+dy*dy),travel=diameter*.07f*fminf(1,distance/40);if(distance>.001f){dx*=travel/distance;dy*=travel/distance;}else dx=dy=0;}
  ImDrawList_AddCircleFilled(draw,eye,diameter*6/29,igColorConvertFloat4ToU32((ImVec4){dfs->ec.r,dfs->ec.g,dfs->ec.b,1}),24);
  ImDrawList_AddCircleFilled(draw,(ImVec2){eye.x+dx,eye.y+dy},diameter*dfs->pr/29,igColorConvertFloat4ToU32((ImVec4){dfs->ppc.r,dfs->ppc.g,dfs->ppc.b,1}),20);
 }
 if(spec->accessory>=0&&spec->accessory<NUM_ACCESSORIES){accessory_data* acc=data->accessories+spec->accessory;float offset=acc->of*diameter*6/29;skin_preview_image(draw,atlas,acc->uv,(ImVec2){head.x+offset*fx,head.y+offset*fy},diameter*acc->sc,0xffffffff);}
 if(spec->tag&&step>.01f){float side=diameter*1.5f*spec->tag_scale,knot=diameter*.55f,distance=fmaxf(diameter*spec->tag_distance,knot+side*.5f);float end=fmaxf(knot,distance-side*.5f);ImU32 rope=0xff000000|((spec->rope&255)<<16)|(spec->rope&0xff00)|((spec->rope>>16)&255);
  for(float t=knot;t<end;t+=diameter*.2f)ImDrawList_AddLine(draw,skin_preview_point(base,t/step,step,diameter,phase),skin_preview_point(base,fminf(t+diameter*.2f,end)/step,step,diameter,phase),rope,fmaxf(1,diameter*.07f));
  ImVec2 knot_at=skin_preview_point(base,knot/step,step,diameter,phase);ImDrawList_AddCircleFilled(draw,knot_at,diameter*.08f,rope,12);
  ImVec2 center=skin_preview_point(base,distance/step,step,diameter,phase);float lean=atan2f(-diameter*.16f*.13f*cosf(distance/step*.13f+phase),step),turn=spec->tag_rotation*.0174532925f+lean,c=cosf(turn),s=sinf(turn),cell=side/64;
  for(int y=0;y<64;y++)for(int x=0;x<64;x++){ImU32 color=spec->tag[y*64+x];if(!(color>>24))continue;int last=x;while(last+1<64&&spec->tag[y*64+last+1]==color)last++;float u=(x-32)*cell,v=(y-32)*cell,u1=(last+1-32)*cell;
#define SKIN_TAG_POINT(a,b) (ImVec2){center.x+c*(a)-s*(b),center.y+s*(a)+c*(b)}
   ImDrawList_AddQuadFilled(draw,SKIN_TAG_POINT(u,v),SKIN_TAG_POINT(u1,v),SKIN_TAG_POINT(u1,v+cell),SKIN_TAG_POINT(u,v+cell),color);
#undef SKIN_TAG_POINT
   x=last;
  }
 }
 ImDrawList_PopClipRect(draw);
}
#endif
