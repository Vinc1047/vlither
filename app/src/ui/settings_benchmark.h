#ifndef SETTINGS_BENCHMARK_H
#define SETTINGS_BENCHMARK_H
#include "../user.h"
bool settings_benchmark_active(void);
void settings_benchmark_start(tenv* env,int preset);
void settings_benchmark_window(tenv* env);
void settings_benchmark_gpu_begin(tenv* env);
void settings_benchmark_gpu_end(tenv* env);
void settings_benchmark_frame(tenv* env,double seconds);
void settings_benchmark_destroy(tenv* env);
float settings_benchmark_last_fps(const char* name);
#endif
