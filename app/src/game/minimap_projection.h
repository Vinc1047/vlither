#ifndef VLITHER_MINIMAP_PROJECTION_H
#define VLITHER_MINIMAP_PROJECTION_H
// Match mm.slang: EDGE_SOFTNESS=2, SHADOW=.9. Input is framebuffer/view
// units; output is the destination viewport coordinate space (e.g. ImGui).
static inline float minimap_project_axis(float origin,float size,float normalized,float framebuffer,float viewport_origin,float viewport_size) {
 const float edge=2.f,shadow=.9f;
 return viewport_origin+(origin+.5f*(size+edge*.5f)+normalized*.5f*shadow*(size+edge))*viewport_size/(framebuffer>0?framebuffer:1.f);
}
#endif
