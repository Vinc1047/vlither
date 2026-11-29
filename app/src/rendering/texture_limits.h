#ifndef TEXTURE_LIMITS_H
#define TEXTURE_LIMITS_H
#include <stdbool.h>
#include <stdint.h>
#include <limits.h>
static inline bool texture_dimensions_allowed(int width,int height,bool custom_background){
 return width>0&&height>0&&(int64_t)width*height<=INT_MAX/4&&(!custom_background||(width<=8192&&height<=8192&&(int64_t)width*height<=16777216));
}
#endif
