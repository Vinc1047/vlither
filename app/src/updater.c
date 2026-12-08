#include "updater.h"
#include <string.h>

#ifdef _WIN32

#include "external/mongoose.h" // first: it must bring in winsock2.h before windows.h
#include <windows.h>
#include <winhttp.h>
#include <stdio.h>
#include <io.h>
#include <stdlib.h>
#include <stdint.h>
#include <ctype.h>
#include "social/social_service.h"

#define UPDATER_FILES 512
#define UPDATER_FILE_LIMIT (256ull << 20)
// Everything the updater keeps lives in the data folder, never beside the program.
#define STAGING "app\\res\\update-staging"
#define STAGING_PATH "app/res/update-staging"
#define OLD_PROGRAMS "app\\res\\update-old"
#define LEGACY_STAGING "update-staging"
#define REQUIRED_CACHE "app/res/user/required-update.cfg"
#define RELEASE_MARKER "app/res/config/client-release.txt"

typedef struct update_file { char path[184], sha[65]; unsigned long long size; bool needed; } update_file;

static CRITICAL_SECTION lock;
static bool started, restart_requested;
static updater_status status;
static char update_token[65],update_release[40];
static update_file* files;
static size_t file_count;
static HANDLE worker;
static volatile LONG cancelled;
static char origin[192];

static void required_cache(const char* version){
 if(!version||!*version){DeleteFileA(REQUIRED_CACHE);return;}
 CreateDirectoryA("app/res/user",NULL);FILE* file=fopen(REQUIRED_CACHE,"wb");if(file){fprintf(file,"%s\n",version);if(update_release[0])fprintf(file,"%s\n",update_release);fclose(file);}
}
static void load_required_cache(void){
 FILE* file=fopen(REQUIRED_CACHE,"rb");if(!file)return;
 char version[64]="",release[40]="",installed[40]="";
 if(fgets(version,sizeof(version),file))version[strcspn(version,"\r\n")]=0;
 if(fgets(release,sizeof(release),file))release[strcspn(release,"\r\n")]=0;fclose(file);
 bool same=!strcmp(version,APP_VERSION);
 if(strlen(release)==32&&strspn(release,"0123456789abcdefABCDEF")==32){FILE* marker=fopen(RELEASE_MARKER,"rb");if(marker){if(fgets(installed,sizeof(installed),marker))installed[strcspn(installed,"\r\n")]=0;fclose(marker);}same=!strcmp(release,installed);}
 if(version[0]&&!same){status.required=true;snprintf(status.version,sizeof(status.version),"%s",version);}else required_cache(NULL);
}
static void set_phase(updater_phase phase, const char* error) {
  EnterCriticalSection(&lock);status.phase = phase;status.error = error;LeaveCriticalSection(&lock);
}

// Only plain relative paths are ever written: no drive, no "..", no backslash.
static bool valid_path(const char* path) {
  size_t length = strlen(path);
  if (!length || length > 180 || path[0] == '/' || path[length - 1] == '/' || strstr(path, "..") || strstr(path, "//")) return false;
  for (const char* c = path; *c; c++) if (!isalnum((unsigned char)*c) && !strchr("._ -/", *c)) return false;
  return _strnicmp(path, STAGING_PATH, strlen(STAGING_PATH)) != 0 && _strnicmp(path, "app/res/update-old", 18) != 0;
}
// A release holds two programs: app.exe and, for testing, app.debug.exe. The one
// running is the one of its own name (app.exe when it was renamed to anything else);
// the other is a file like any resource. Taking app.exe for the running program
// always made app.debug.exe try to overwrite itself, fail, and offer the update again.
static const char* program_name(void) {
  static char name[16];
  if (!name[0]) {
    char module[MAX_PATH] = "";GetModuleFileNameA(NULL, module, sizeof(module));
    const char* base = strrchr(module, '\\');base = base ? base + 1 : module;
    snprintf(name, sizeof(name), "%s", !_stricmp(base, "app.debug.exe") ? "app.debug.exe" : "app.exe");
  }
  return name;
}
static bool is_executable(const char* path) { return !strcmp(path, program_name()); }
// The release's copy of this program is this program wherever it is installed; everything
// else sits relative to the working directory, like the resources it replaces.
static void local_path(const char* path, char* out, size_t size) {
  if (is_executable(path)) { if (!GetModuleFileNameA(NULL, out, (DWORD)size)) out[0] = 0; return; }
  snprintf(out, size, "%s", path);for (char* c = out; *c; c++) if (*c == '/') *c = '\\';
}
static void staged_path(const char* path, char* out, size_t size) {
  snprintf(out, size, STAGING "\\files\\%s", path);for (char* c = out; *c; c++) if (*c == '/') *c = '\\';
}
static void make_parents(const char* path) {
  char partial[MAX_PATH];snprintf(partial, sizeof(partial), "%s", path);
  for (char* c = partial + 1; *c; c++) if (*c == '\\' && c[-1] != ':') { *c = 0;CreateDirectoryA(partial, NULL);*c = '\\'; }
}
static void remove_tree(const char* directory) {
  char pattern[MAX_PATH];snprintf(pattern, sizeof(pattern), "%s\\*", directory);
  WIN32_FIND_DATAA found;HANDLE search = FindFirstFileA(pattern, &found);
  if (search != INVALID_HANDLE_VALUE) {
    do {
      if (!strcmp(found.cFileName, ".") || !strcmp(found.cFileName, "..")) continue;
      char child[MAX_PATH];snprintf(child, sizeof(child), "%s\\%s", directory, found.cFileName);
      if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove_tree(child);
      else { SetFileAttributesA(child, FILE_ATTRIBUTE_NORMAL);DeleteFileA(child); }
    } while (FindNextFileA(search, &found));
    FindClose(search);
  }
  RemoveDirectoryA(directory);
}
static void to_hex(const unsigned char digest[32], char out[65]) {
  for (int i = 0; i < 32; i++) snprintf(out + i * 2, 3, "%02x", digest[i]);
}
static bool hash_file(const char* path, char sha[65], unsigned long long* size) {
  FILE* f = fopen(path, "rb");if (!f) return false;
  mg_sha256_ctx context;mg_sha256_init(&context);unsigned char buffer[65536], digest[32];size_t got;*size = 0;
  while ((got = fread(buffer, 1, sizeof(buffer), f)) > 0) { mg_sha256_update(&context, buffer, got);*size += got; }
  bool ok = !ferror(f);fclose(f);mg_sha256_final(digest, &context);to_hex(digest, sha);return ok;
}

// One GET over WinHTTP, which checks the certificate against the Windows trust
// store. Plain http is accepted for a loopback development server only.
typedef bool (*http_sink)(void* context, const char* data, DWORD size);
static int http_get(const char* url, http_sink sink, void* context) {
  HINTERNET session = NULL, connection = NULL, request = NULL;int result = 0;
  wchar_t wide[900], host[256], path[900], query[900];URL_COMPONENTS parts = {0};parts.dwStructSize = sizeof(parts);
  parts.lpszHostName = host;parts.dwHostNameLength = 256;parts.lpszUrlPath = path;parts.dwUrlPathLength = 900;
  parts.lpszExtraInfo = query;parts.dwExtraInfoLength = 900;
  if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url, -1, wide, 900) ||
      !WinHttpCrackUrl(wide, 0, 0, &parts) || parts.dwUrlPathLength + parts.dwExtraInfoLength >= 900) return 0;
  memcpy(path + parts.dwUrlPathLength, query, parts.dwExtraInfoLength * sizeof(*path));
  path[parts.dwUrlPathLength + parts.dwExtraInfoLength] = 0;
  bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
  if (!secure && wcscmp(host, L"127.0.0.1")) return 0;
  session = WinHttpOpen(L"Vlither/Extended", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session || !WinHttpSetTimeouts(session, 15000, 15000, 30000, 30000)) goto finished;
  connection = WinHttpConnect(session, host, parts.nPort, 0);if (!connection) goto finished;
  request = WinHttpOpenRequest(connection, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
  if (!request) goto finished;
  if(update_token[0]){wchar_t authorization[96];_snwprintf(authorization,96,L"Authorization: Bearer %hs\r\n",update_token);if(!WinHttpAddRequestHeaders(request,authorization,(DWORD)-1,WINHTTP_ADDREQ_FLAG_ADD|WINHTTP_ADDREQ_FLAG_REPLACE))goto finished;}
  DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES;
  if (!WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))) goto finished;
  if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request, NULL)) goto finished;
  DWORD code = 0, code_size = sizeof(code);
  if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &code_size, WINHTTP_NO_HEADER_INDEX)) goto finished;
  for (;;) {
    char buffer[16384];DWORD received = 0;
    if (InterlockedCompareExchange(&cancelled, 0, 0) || !WinHttpReadData(request, buffer, sizeof(buffer), &received)) goto finished;
    if (!received) break;
    if (code == 200 && !sink(context, buffer, received)) goto finished;
  }
  result = (int)code;
finished:
  if (request) WinHttpCloseHandle(request);
  if (connection) WinHttpCloseHandle(connection);
  if (session) WinHttpCloseHandle(session);
  return result;
}
static void url_encode(const char* text, char* out, size_t size) {
  size_t used = 0;
  for (const unsigned char* c = (const unsigned char*)text; *c && used + 4 < size; c++) {
    if (isalnum(*c) || strchr("-._~", *c)) out[used++] = (char)*c;
    else used += (size_t)snprintf(out + used, size - used, "%%%02X", *c);
  }
  out[used] = 0;
}

typedef struct text_buffer { char* data;size_t length; } text_buffer;
static bool text_sink(void* context, const char* data, DWORD size) {
  text_buffer* text = context;if (text->length + size > (1u << 20)) return false;
  char* grown = realloc(text->data, text->length + size + 1);if (!grown) return false;
  memcpy(grown + text->length, data, size);text->data = grown;text->length += size;text->data[text->length] = 0;return true;
}

// Asks the server which version it holds and works out which files differ.
static DWORD WINAPI check_worker(void* unused) {
  social_session identity={0};update_token[0]=0;if(social_identity_debug_read(social_identity_debug_slot(),&identity)&&identity.token[0])snprintf(update_token,sizeof(update_token),"%s",identity.token);
  (void)unused;
  char version[200], url[512];url_encode(APP_VERSION, version, sizeof(version));
  char installed[40]="";FILE* marker=fopen("app/res/config/client-release.txt","rb");if(marker){if(fgets(installed,sizeof(installed),marker))installed[strcspn(installed,"\r\n")]=0;fclose(marker);}for(char* c=installed;*c;c++)if(!isxdigit((unsigned char)*c)){installed[0]=0;break;}
  snprintf(url, sizeof(url), "%s/v1/update?version=%s&release=%s", origin, version,installed);
  text_buffer reply = {0};
  if (http_get(url, text_sink, &reply) != 200 || !reply.data) { free(reply.data);set_phase(status.required?UPDATER_FAILED:UPDATER_CURRENT,status.required?"TEXT_UPDATE_ERROR_NETWORK":NULL);return 0; }
  struct mg_str json = mg_str_n(reply.data, reply.length);
  bool current = true,required=false;bool policy_valid=mg_json_get_bool(json,"$.current",&current);mg_json_get_bool(json,"$.required",&required);
  char* published = mg_json_get_str(json, "$.version");
  char* release=mg_json_get_str(json,"$.release");bool beta=false;mg_json_get_bool(json,"$.beta",&beta);
  update_file* list = calloc(UPDATER_FILES, sizeof(update_file));size_t count = 0;unsigned long long total = 0;bool sound = list != NULL;
  if (sound && published && published[0] && strlen(published) < sizeof(status.version) && !current) {
    for (int i = 0; i < UPDATER_FILES; i++) {
      char key[32];snprintf(key, sizeof(key), "$.files[%d]", i);int length = 0, offset = mg_json_get(json, key, &length);
      if (offset < 0) break;
      struct mg_str item = mg_str_n(json.buf + offset, (size_t)length);
      char* path = mg_json_get_str(item, "$.path");char* sha = mg_json_get_str(item, "$.sha256");long size = mg_json_get_long(item, "$.size", -1);
      bool ok = path && sha && valid_path(path) && strlen(sha) == 64 && size >= 0 && (unsigned long long)size <= UPDATER_FILE_LIMIT;
      for (const char* c = sha; ok && *c; c++) if (!isdigit((unsigned char)*c) && !(*c >= 'a' && *c <= 'f')) ok = false;
      if (ok) {
        update_file* file = &list[count++];snprintf(file->path, sizeof(file->path), "%s", path);snprintf(file->sha, sizeof(file->sha), "%s", sha);file->size = (unsigned long long)size;
        char local[MAX_PATH], have[65];unsigned long long local_size = 0;local_path(path, local, sizeof(local));
        file->needed = !hash_file(local, have, &local_size) || strcmp(have, sha);
        if (file->needed) total += file->size;
      } else sound = false; // a listing this client cannot place is not installed in part
      mg_free(path);mg_free(sha);
      if (!sound) break;
    }
  }
  for (size_t i = 0; sound && i < count; i++) {
    if (strcmp(list[i].path, UPDATER_CHANGELOG)) continue;
    unsigned long long others = total - (list[i].needed ? list[i].size : 0);
    list[i].needed = others > 0;total = others ? others + list[i].size : 0;
  }
  EnterCriticalSection(&lock);
  status.beta=beta;update_release[0]=0;if(release&&strlen(release)==32){bool valid=true;for(const char* c=release;*c;c++)if(!isxdigit((unsigned char)*c))valid=false;if(valid)snprintf(update_release,sizeof(update_release),"%s",release);}
  if(policy_valid){status.required=required&&!current;if(status.required&&published&&strlen(published)<sizeof(status.version))snprintf(status.version,sizeof(status.version),"%s",published);required_cache(status.required&&published?published:NULL);}
  if (sound && total > 0) {
    free(files);files = list;file_count = count;list = NULL;
    snprintf(status.version, sizeof(status.version), "%s", published);status.total = total;status.done = 0;status.speed = 0;status.phase = UPDATER_AVAILABLE;
  } else if(status.required){status.phase=UPDATER_FAILED;status.error="TEXT_UPDATE_ERROR_NETWORK";}
  else status.phase = UPDATER_CURRENT;
  LeaveCriticalSection(&lock);
  free(list);mg_free(published);mg_free(release);free(reply.data);
  return 0;
}

typedef struct download { FILE* out;mg_sha256_ctx hash;unsigned long long written;ULONGLONG mark;unsigned long long mark_done; } download;
static bool download_sink(void* context, const char* data, DWORD size) {
  download* d = context;
  if (fwrite(data, 1, size, d->out) != size) return false;
  mg_sha256_update(&d->hash, (const unsigned char*)data, size);d->written += size;
  ULONGLONG now = GetTickCount64();
  EnterCriticalSection(&lock);
  status.done += size;
  // Speed over the last half second or more, lightly smoothed.
  if (now - d->mark >= 500) {
    double recent = (double)(status.done - d->mark_done) * 1000.0 / (double)(now - d->mark);
    status.speed = status.speed > 0 ? status.speed * .5 + recent * .5 : recent;d->mark = now;d->mark_done = status.done;
  }
  LeaveCriticalSection(&lock);
  return true;
}
// Downloads every differing file, verifies it, and records the set as ready.
static DWORD WINAPI download_worker(void* unused) {
  social_session identity={0};update_token[0]=0;if(social_identity_debug_read(social_identity_debug_slot(),&identity)&&identity.token[0])snprintf(update_token,sizeof(update_token),"%s",identity.token);
  (void)unused;
  const char* failure = NULL;ULONGLONG mark = GetTickCount64();
  for (size_t i = 0; i < file_count && !failure; i++) {
    update_file* file = &files[i];if (!file->needed) continue;
    char staged[MAX_PATH], part[MAX_PATH], have[65];unsigned long long size = 0;
    staged_path(file->path, staged, sizeof(staged));snprintf(part, sizeof(part), "%s.part", staged);
    // Kept from an interrupted download of the same release.
    if (hash_file(staged, have, &size) && !strcmp(have, file->sha)) { EnterCriticalSection(&lock);status.done += file->size;LeaveCriticalSection(&lock);continue; }
    make_parents(staged);
    download d = {.out = fopen(part, "wb"), .mark = mark};
    if (!d.out) { failure = "TEXT_UPDATE_ERROR_DISK";break; }
    EnterCriticalSection(&lock);d.mark_done = status.done;unsigned long long before = status.done;LeaveCriticalSection(&lock);
    mg_sha256_init(&d.hash);
    char encoded[600], url[900];url_encode(file->path, encoded, sizeof(encoded));snprintf(url, sizeof(url), "%s/v1/update/file?path=%s&release=%s", origin, encoded,update_release);
    int code = http_get(url, download_sink, &d);
    bool written = fclose(d.out) == 0;mark = d.mark;
    unsigned char digest[32];mg_sha256_final(digest, &d.hash);to_hex(digest, have);
    if (InterlockedCompareExchange(&cancelled, 0, 0)) { DeleteFileA(part);break; }
    if (code != 200) failure = "TEXT_UPDATE_ERROR_NETWORK";
    else if (!written) failure = "TEXT_UPDATE_ERROR_DISK";
    else if (d.written != file->size || strcmp(have, file->sha)) failure = "TEXT_UPDATE_ERROR_VERIFY";
    else if (!MoveFileExA(part, staged, MOVEFILE_REPLACE_EXISTING)) failure = "TEXT_UPDATE_ERROR_DISK";
    if (failure) { DeleteFileA(part);EnterCriticalSection(&lock);status.done = before;LeaveCriticalSection(&lock); }
  }
  if (InterlockedCompareExchange(&cancelled, 0, 0)) {
    EnterCriticalSection(&lock);status.phase = UPDATER_AVAILABLE;status.done = 0;status.speed = 0;LeaveCriticalSection(&lock);return 0;
  }
  if (!failure) {
    // The list of what to install; its presence is what marks the update as staged.
    FILE* ready = fopen(STAGING "\\ready.tmp", "wb");
    if (ready) {
      fprintf(ready, "%s\n", status.version);
      for (size_t i = 0; i < file_count; i++) if (files[i].needed) fprintf(ready, "%s\n", files[i].path);
      if (fclose(ready) || !MoveFileExA(STAGING "\\ready.tmp", STAGING "\\ready.txt", MOVEFILE_REPLACE_EXISTING)) failure = "TEXT_UPDATE_ERROR_DISK";
    } else failure = "TEXT_UPDATE_ERROR_DISK";
  }
  set_phase(failure ? UPDATER_FAILED : UPDATER_READY, failure);
  return 0;
}

// Save the list of original files before touching the install. A failed restore
// leaves the journal and backups in place for the next start.
#define UPDATE_READY STAGING "\\ready.txt"
#define UPDATE_JOURNAL STAGING "\\rollback.txt"
#define UPDATE_COMPLETE STAGING "\\installed.txt"
#define UPDATE_MOVE (MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
typedef struct installed_file { char path[184]; bool existed, remove_only; } installed_file;

static void backup_path(const char* path, char* out, size_t size) {
  if (is_executable(path)) snprintf(out, size, OLD_PROGRAMS "\\%s.old", path);
  else snprintf(out, size, STAGING "\\backup\\%s", path);
  for (char* c = out; *c; c++) if (*c == '/') *c = '\\';
}

static bool remove_file(const char* path) {
  if (DeleteFileA(path)) return true;
  DWORD error = GetLastError();
  return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

static void clean_install(void) {
  // Keep the completion marker until the stale ready list is gone.
  if (remove_file(UPDATE_READY)) remove_tree(STAGING);
}

static bool restore_file(const installed_file* file) {
  char target[MAX_PATH], backup[MAX_PATH];
  local_path(file->path, target, sizeof(target));
  if (!target[0]) return false;
  if (!file->existed) return remove_file(target);
  backup_path(file->path, backup, sizeof(backup));
  if (GetFileAttributesA(backup) == INVALID_FILE_ATTRIBUTES) {
    DWORD error = GetLastError();
    return (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) &&
           GetFileAttributesA(target) != INVALID_FILE_ATTRIBUTES;
  }
  if (MoveFileExA(backup, target, UPDATE_MOVE)) return true;
  if (!is_executable(file->path)) return false;
  // Recovery may be running the new exe. Windows can rename a loaded image.
  if (GetFileAttributesA(target) != INVALID_FILE_ATTRIBUTES &&
      !MoveFileExA(target, OLD_PROGRAMS "\\aborted.exe", UPDATE_MOVE)) return false;
  return MoveFileExA(backup, target, UPDATE_MOVE);
}

static bool recover_install(void) {
  FILE* journal = fopen(UPDATE_JOURNAL, "rb");
  if (!journal) return false;
  installed_file* list = calloc(UPDATER_FILES + 1, sizeof(*list));
  size_t count = 0;
  char line[256];
  bool ok = list != NULL;
  while (ok && fgets(line, sizeof(line), journal)) {
    char* end = strpbrk(line, "\r\n");
    if (!end || count > UPDATER_FILES || (line[0] != '0' && line[0] != '1') || line[1] != ' ') { ok = false; break; }
    *end = 0;
    if (!valid_path(line + 2)) { ok = false; break; }
    snprintf(list[count].path, sizeof(list[count].path), "%s", line + 2);
    list[count++].existed = line[0] == '1';
  }
  if (ferror(journal) || !count) ok = false;
  fclose(journal);
  if (ok) while (count) if (!restore_file(&list[--count])) ok = false;
  free(list);
  if (!ok || !MoveFileExA(UPDATE_JOURNAL, UPDATE_COMPLETE, UPDATE_MOVE)) return false;
  clean_install();
  return true;
}

static bool install_staged(void) {
  FILE* ready = fopen(UPDATE_READY, "rb");
  if (!ready) return false;
  installed_file* list = calloc(UPDATER_FILES + 1, sizeof(*list));
  size_t count = 0;
  char line[256], program[184] = "", marker[184] = "";
  bool ok = list && fgets(line, sizeof(line), ready);
  bool changelog = false;
  while (ok && fgets(line, sizeof(line), ready)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!valid_path(line) || count >= UPDATER_FILES) { ok = false; break; }
    if (is_executable(line)) { snprintf(program, sizeof(program), "%s", line); continue; }
    if (!strcmp(line, RELEASE_MARKER)) { snprintf(marker, sizeof(marker), "%s", line); continue; }
    if (!strcmp(line, UPDATER_CHANGELOG)) changelog = true;
    snprintf(list[count++].path, sizeof(list[0].path), "%s", line);
  }
  if (ferror(ready)) ok = false;
  fclose(ready);
  if (!ok || count + !!program[0] + !!marker[0] > UPDATER_FILES) { free(list); return false; }
  if (!changelog) {
    snprintf(list[count].path, sizeof(list[0].path), "%s", UPDATER_CHANGELOG);
    list[count++].remove_only = true;
  }
  if (program[0]) snprintf(list[count++].path, sizeof(list[0].path), "%s", program);
  if (marker[0]) snprintf(list[count++].path, sizeof(list[0].path), "%s", marker);

  FILE* journal = fopen(STAGING "\\rollback.tmp", "wb");
  ok = journal != NULL;
  for (size_t i = 0; ok && i < count; i++) {
    char target[MAX_PATH], staged[MAX_PATH];
    local_path(list[i].path, target, sizeof(target));
    staged_path(list[i].path, staged, sizeof(staged));
    DWORD attributes = GetFileAttributesA(target);
    DWORD error = attributes == INVALID_FILE_ATTRIBUTES ? GetLastError() : 0;
    list[i].existed = attributes != INVALID_FILE_ATTRIBUTES;
    ok = target[0] && (list[i].existed ? !(attributes & FILE_ATTRIBUTE_DIRECTORY) :
        (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND));
    if (!list[i].remove_only) {
      attributes = GetFileAttributesA(staged);
      ok = ok && attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
    }
    if (ok) ok = fprintf(journal, "%d %s\n", list[i].existed, list[i].path) > 0;
  }
  if (journal) {
    if (ok && (fflush(journal) || !FlushFileBuffers((HANDLE)_get_osfhandle(_fileno(journal))))) ok = false;
    if (fclose(journal)) ok = false;
  }
  if (!ok || !MoveFileExA(STAGING "\\rollback.tmp", UPDATE_JOURNAL, UPDATE_MOVE)) {
    free(list);
    clean_install();
    return false;
  }
  for (size_t i = 0; ok && i < count; i++) {
    char target[MAX_PATH], staged[MAX_PATH], backup[MAX_PATH];
    local_path(list[i].path, target, sizeof(target));
    staged_path(list[i].path, staged, sizeof(staged));
    if (list[i].existed) {
      backup_path(list[i].path, backup, sizeof(backup));
      make_parents(backup);
      ok = MoveFileExA(target, backup, UPDATE_MOVE);
    }
    if (ok && !list[i].remove_only) {
      make_parents(target);
      ok = MoveFileExA(staged, target, UPDATE_MOVE);
    }
  }
  free(list);
  if (!ok || !MoveFileExA(UPDATE_JOURNAL, UPDATE_COMPLETE, UPDATE_MOVE)) {
    recover_install();
    return false;
  }
  clean_install();
  return program[0] != 0;
}
static void relaunch(void) {
  char program[MAX_PATH];if (!GetModuleFileNameA(NULL, program, sizeof(program))) return;
  char* arguments = _strdup(GetCommandLineA());
  // The new run starts as the player's own would: through the launcher, not as the game process this one is.
  for (char* game = arguments ? strstr(arguments, " --game") : NULL; game; game = strstr(game, " --game")) memmove(game, game + 7, strlen(game + 7) + 1);
  STARTUPINFOA startup = {0};startup.cb = sizeof(startup);PROCESS_INFORMATION process;
  if (arguments && CreateProcessA(program, arguments, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process)) { CloseHandle(process.hThread);CloseHandle(process.hProcess); }
  free(arguments);
}
static void stop_worker(void) {
  if (!worker) return;
  InterlockedExchange(&cancelled, 1);WaitForSingleObject(worker, 5000);CloseHandle(worker);worker = NULL;InterlockedExchange(&cancelled, 0);
}

void updater_startup(void) {
  // Never in a source checkout: an update would overwrite the working copy's resources.
  if (started || GetFileAttributesA("project.lua") != INVALID_FILE_ATTRIBUTES) return;
  started = true;InitializeCriticalSection(&lock);
  // Left behind by the last install.
  char program[MAX_PATH], old[MAX_PATH + 8];
  // Left beside the program by updaters before the data-folder layout: removed, a staged update there is fetched again.
  if (GetModuleFileNameA(NULL, program, sizeof(program))) { snprintf(old, sizeof(old), "%s.old", program);DeleteFileA(old); }
  if (GetFileAttributesA(UPDATE_COMPLETE) != INVALID_FILE_ATTRIBUTES) clean_install();
  if (GetFileAttributesA(UPDATE_JOURNAL) != INVALID_FILE_ATTRIBUTES) {
    if (!recover_install()) {
      status.required = true;
      set_phase(UPDATER_FAILED, "TEXT_UPDATE_ERROR_DISK");
      return;
    }
    if (GetFileAttributesA(OLD_PROGRAMS "\\aborted.exe") != INVALID_FILE_ATTRIBUTES) { relaunch();ExitProcess(0); }
  }
  remove_tree(OLD_PROGRAMS);remove_tree(LEGACY_STAGING);
  if (GetFileAttributesA(UPDATE_COMPLETE) == INVALID_FILE_ATTRIBUTES &&
      GetFileAttributesA(UPDATE_READY) != INVALID_FILE_ATTRIBUTES && install_staged()) { relaunch();ExitProcess(0); }
  if (GetFileAttributesA(UPDATE_JOURNAL) != INVALID_FILE_ATTRIBUTES) {
    status.required = true;
    set_phase(UPDATER_FAILED, "TEXT_UPDATE_ERROR_DISK");
    return;
  }
  social_identity_server(origin, sizeof(origin));
  social_session identity={0};if(social_identity_debug_read(social_identity_debug_slot(),&identity)&&identity.token[0])snprintf(update_token,sizeof(update_token),"%s",identity.token);
  size_t length = strlen(origin);while (length && origin[length - 1] == '/') origin[--length] = 0;
  load_required_cache();
  status.phase = UPDATER_CHECKING;
  worker = CreateThread(NULL, 0, check_worker, NULL, 0, NULL);
  if (!worker) {status.phase=status.required?UPDATER_FAILED:UPDATER_CURRENT;status.error=status.required?"TEXT_UPDATE_ERROR_NETWORK":NULL;}
}
void updater_status_get(updater_status* out) {
  if (!started) { memset(out, 0, sizeof(*out));return; }
  EnterCriticalSection(&lock);*out = status;LeaveCriticalSection(&lock);
}
void updater_download(void) {
  if (!started || GetFileAttributesA(UPDATE_JOURNAL) != INVALID_FILE_ATTRIBUTES ||
      GetFileAttributesA(UPDATE_COMPLETE) != INVALID_FILE_ATTRIBUTES) return;
  EnterCriticalSection(&lock);bool available = status.phase == UPDATER_AVAILABLE || status.phase == UPDATER_FAILED;LeaveCriticalSection(&lock);
  if (!available) return;
  if(!files){stop_worker();set_phase(UPDATER_CHECKING,NULL);worker=CreateThread(NULL,0,check_worker,NULL,0,NULL);if(!worker)set_phase(UPDATER_FAILED,"TEXT_UPDATE_ERROR_NETWORK");return;}
  stop_worker();
  EnterCriticalSection(&lock);status.phase = UPDATER_DOWNLOADING;status.done = 0;status.speed = 0;status.error = NULL;LeaveCriticalSection(&lock);
  worker = CreateThread(NULL, 0, download_worker, NULL, 0, NULL);
  if (!worker) set_phase(UPDATER_FAILED, "TEXT_UPDATE_ERROR_DISK");
}
void updater_cancel(void) { if (started) InterlockedExchange(&cancelled, 1); }
void updater_restart_on_exit(void) { restart_requested = true; }
void updater_finish(void) {
  if (!started) return;
  stop_worker();
  if (!restart_requested) return;
  if (GetFileAttributesA(UPDATE_COMPLETE) == INVALID_FILE_ATTRIBUTES &&
      GetFileAttributesA(UPDATE_JOURNAL) == INVALID_FILE_ATTRIBUTES &&
      GetFileAttributesA(UPDATE_READY) != INVALID_FILE_ATTRIBUTES) install_staged();
  relaunch();
}

#elif !defined(__ANDROID__) // Android: apk-implementation/pc-port/android_update.c

void updater_startup(void) {}
void updater_status_get(updater_status* out) { memset(out, 0, sizeof(*out)); }
void updater_download(void) {}
void updater_cancel(void) {}
void updater_restart_on_exit(void) {}
void updater_finish(void) {}

#endif

bool updater_play_blocked(void){updater_status st;updater_status_get(&st);return st.phase==UPDATER_CHECKING||st.required;}
