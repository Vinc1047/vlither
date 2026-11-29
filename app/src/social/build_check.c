/*
 * File:   app/src/social/build_check.c
 * Author: Vinc1047
 * Added:  2026-11-29
 * Last Edited by: Vinc1047 [2026-11-29]
 *
 * Notes:
 *  - WinVerifyTrust on our own exe, revocation off and cached URLs only, so it never waits on the network
 *    and works offline. A broken or missing signature is just "unsigned".
 *  - The signer must be "SignPath Foundation" AND the version block must say Vlither: SignPath signs other
 *    projects with the same certificate, so the name alone would let any of them through.
 *  - The version block is inside the signed file, so a patched resource breaks the signature anyway.
 *  - Needs wintrust and version (project.lua).
 */
#include "build_check.h"
#include <stdbool.h>

#if defined(_WIN32) && !defined(VLITHER_DEBUG_BUILD)
#include <windows.h>
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <stdlib.h>
#include <wchar.h>

static bool signed_by(const wchar_t* path, const wchar_t* signer_name) {
  WINTRUST_FILE_INFO file = {.cbStruct = sizeof(file), .pcwszFilePath = path};
  GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
  WINTRUST_DATA data = {.cbStruct = sizeof(data), .dwUIChoice = WTD_UI_NONE, .fdwRevocationChecks = WTD_REVOKE_NONE,
                        .dwUnionChoice = WTD_CHOICE_FILE, .pFile = &file, .dwStateAction = WTD_STATEACTION_VERIFY,
                        .dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL};
  bool ok = false;
  if (WinVerifyTrust(INVALID_HANDLE_VALUE, &action, &data) == ERROR_SUCCESS) {
    CRYPT_PROVIDER_DATA* provider = WTHelperProvDataFromStateData(data.hWVTStateData);
    CRYPT_PROVIDER_SGNR* signer = provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : NULL;
    CRYPT_PROVIDER_CERT* cert = signer ? WTHelperGetProvCertFromChain(signer, 0) : NULL;
    wchar_t name[256];
    if (cert && cert->pCert && CertGetNameStringW(cert->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, NULL, name, 256) > 1)
      ok = !wcscmp(name, signer_name);
  }
  data.dwStateAction = WTD_STATEACTION_CLOSE;
  WinVerifyTrust(INVALID_HANDLE_VALUE, &action, &data);
  return ok;
}

static bool product_is(const wchar_t* path, const wchar_t* product_name) {
  DWORD unused = 0, size = GetFileVersionInfoSizeW(path, &unused);
  if (!size) return false;
  void* info = malloc(size);
  bool ok = false;
  wchar_t* product = NULL;
  UINT length = 0;
  if (info && GetFileVersionInfoW(path, 0, size, info) &&
      VerQueryValueW(info, L"\\StringFileInfo\\040904b0\\ProductName", (void**)&product, &length) && length)
    ok = !wcscmp(product, product_name);
  free(info);
  return ok;
}

bool build_check_file(const wchar_t* path, const wchar_t* signer, const wchar_t* product) {
  return product_is(path, product) && signed_by(path, signer);
}

static const char* check(void) {
  wchar_t path[MAX_PATH * 2];
  DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH * 2);
  if (!n || n >= MAX_PATH * 2) return "unsigned";
  return build_check_file(path, L"SignPath Foundation", L"Vlither") ? "signed" : "unsigned";
}
#else
// Debug builds, and the Android port (it says "mobile" anyway, the server does not check it).
static const char* check(void) {
#ifdef VLITHER_DEBUG_BUILD
  return "dev";
#else
  return "unsigned";
#endif
}
#endif

const char* build_check_kind(void) {
  // Same answer every time, so a race on the first calls only means checking twice.
  static const char* volatile kind;
  if (!kind) kind = check();
  return kind;
}
