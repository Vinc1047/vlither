/*
 * File:   app/src/social/build_check.h
 * Author: Vinc1047
 * Added:  2026-11-29
 * Last Edited by: Vinc1047 [2026-11-29]
 *
 * Notes:
 *  - What this program is, as the X-Vlither-Build header tells the social server (backend/official_builds.go).
 *  - Not a lock: the source is public and anyone can patch this out. It keeps repacks and forks off the
 *    official server and tells players they are not on the real thing.
 */
#ifndef BUILD_CHECK_H
#define BUILD_CHECK_H

// "signed": the exe carries a valid Authenticode signature by SignPath Foundation and its product name is Vlither.
// "dev": a debug build (never handed to players).
// "unsigned": everything else, including every build made outside the release workflow.
// Checked once, the first call does the work (a few ms, no network).
const char* build_check_kind(void);

#if defined(_WIN32) && !defined(VLITHER_DEBUG_BUILD)
#include <stdbool.h>
#include <wchar.h>
// The check itself, for any file: signed by `signer` (certificate display name) and named `product`.
// tests/build_check_test.c runs it on other signed programs.
bool build_check_file(const wchar_t* path, const wchar_t* signer, const wchar_t* product);
#endif

#endif
