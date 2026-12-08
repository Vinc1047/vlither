#ifndef VIEWPORT_H
#define VIEWPORT_H

#include <thermite.h>

void ui_viewport_init(tenv* env);
void ui_viewport(tenv* env);
void ui_viewport_resize(tenv* env);
void ui_viewport_request_resize(tenv* env);
#ifdef __ANDROID__
float ui_viewport_auto_scale(void);
void ui_viewport_sample_gpu(tenv* env, double elapsed, double fence, bool playing);
#endif
void ui_viewport_destroy(tenv* env);

#endif