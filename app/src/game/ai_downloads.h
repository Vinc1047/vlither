#ifndef AI_DOWNLOADS_H
#define AI_DOWNLOADS_H
#include "ai_dev_tools.h"
#include "../external/mongoose.h"
#if VLITHER_AI_DEV_TOOLS
bool ai_download_message(const char* op,struct mg_str json,int request);
void ai_download_tick(void);
void ai_dev_answer(int id,int status,const char* data);
#endif
#endif
