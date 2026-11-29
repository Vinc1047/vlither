#ifndef VLITHER_LOCALIZATION_H
#define VLITHER_LOCALIZATION_H
#include <stdbool.h>
#include <stddef.h>
typedef struct language_info { char code[32],name[96],countries[192],filename[256]; } language_info;
void localization_init(void);
/* Test/tool entry point. Country is a two-letter ISO code; NULL uses OS region. */
void localization_init_from(const char* directory,const char* preference,const char* country);
size_t localization_language_count(void);
const language_info* localization_language(size_t index);
const char* localization_preference(void);
const char* localization_active_code(void);
bool localization_select(const char* code); /* "auto" restores region detection. */
const char* LocalizeText(const char* id);
/* Stable ###id suffixes prevent changing language from resetting widget state. */
const char* LocalizeLabel(const char* id);
/* For old stored English hotkey descriptions/statuses, not player-authored text. */
const char* LocalizeLegacyText(const char* english);
const char* LocalizeStableID(const char* localized);
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
void LocalizeNativeText(const char* id,wchar_t* out,size_t count);
#endif
/* Protocol arguments are strings, never printf format strings. */
void LocalizeServerText(char* out,size_t size,const char* id,const char* const* args,size_t count);
#endif
