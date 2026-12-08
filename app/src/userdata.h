#ifndef USERDATA_H
#define USERDATA_H

// Account files (social sessions, device nonce, server origin, per-account
// chat preferences) live in one hidden folder under the local application
// data directory (app/res/user on Android, the home directory elsewhere) instead of next to the
// executable, so every copy of the app folder shares the same logins. Game
// configuration (user.dat) stays in the app folder.
// Tests define VLITHER_USERDATA_LOCAL to keep the files in the working
// directory, which is how they isolate accounts from each other.

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#define USERDATA_PATH_MAX 512

// Writes the data folder, including its trailing separator, to out.
static inline bool userdata_dir(char* out, size_t cap) {
#if defined(VLITHER_USERDATA_LOCAL)
  if (!cap) return false;
  out[0] = 0;
  return true;
#elif defined(__ANDROID__)
  if (snprintf(out, cap, "app/res/user/") >= (int)cap) return false;
  return mkdir(out, 0700) == 0 || errno == EEXIST;
#elif defined(_WIN32)
  char base[MAX_PATH];
  DWORD length = GetEnvironmentVariableA("LOCALAPPDATA", base, sizeof(base));
  if (!length || length >= sizeof(base)) return false;
  if (snprintf(out, cap, "%s\\.vlither", base) >= (int)cap) return false;
  if (CreateDirectoryA(out, NULL))
    SetFileAttributesA(out, FILE_ATTRIBUTE_HIDDEN);
  else if (GetLastError() != ERROR_ALREADY_EXISTS)
    return false;
  if (strlen(out) + 2 > cap) return false;
  strcat(out, "\\");
  return true;
#else
  const char* home = getenv("HOME");
  if (!home || !home[0]) return false;
  if (snprintf(out, cap, "%s/.vlither/", home) >= (int)cap) return false;
  if (mkdir(out, 0700) != 0 && errno != EEXIST) return false;
  return true;
#endif
}

// Moves a file left next to the executable by an older build into the data
// folder. Does nothing once the file exists there.
static inline void userdata_migrate(const char* name, const char* path) {
#if defined(VLITHER_USERDATA_LOCAL)
  (void)name; (void)path;
#else
  FILE* target = fopen(path, "rb");
  if (target) { fclose(target); return; }
  FILE* source = fopen(name, "rb");
  if (!source) return;
  target = fopen(path, "wb");
  bool ok = target != NULL;
  char buffer[4096];
  size_t count;
  while (ok && (count = fread(buffer, 1, sizeof(buffer), source)) > 0)
    ok = fwrite(buffer, 1, count, target) == count;
  if (ferror(source)) ok = false;
  fclose(source);
  if (target && fclose(target)) ok = false;
  if (ok) remove(name); else if (target) remove(path);
#endif
}

// Writes the full path of the account file called name to out.
static inline bool userdata_path(char* out, size_t cap, const char* name) {
  if (!userdata_dir(out, cap) || strlen(out) + strlen(name) + 1 > cap) {
    if (cap) out[0] = 0;
    return false;
  }
  strcat(out, name);
  userdata_migrate(name, out);
  return true;
}

static inline FILE* userdata_fopen(const char* name, const char* mode) {
  char path[USERDATA_PATH_MAX];
  if (!userdata_path(path, sizeof(path), name)) return NULL;
  return fopen(path, mode);
}

#endif
