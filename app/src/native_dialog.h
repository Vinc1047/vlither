// Windows' own file dialogs, opened over the game window. In fullscreen the
// game would otherwise minimise itself the moment the dialog takes the focus
// (as it does for Alt+Tab) and stay minimised after a file was chosen. Here
// the dialog belongs to the game window and the window stays where it is
// while the dialog is open, then takes the focus back.
#ifndef NATIVE_DIALOG_H
#define NATIVE_DIALOG_H
#if defined(_WIN32) || defined(VLITHER_WIN32_API)
#include <windows.h>
#include <commdlg.h>
struct GLFWwindow;
// Once, when the window exists.
void native_dialog_set_window(struct GLFWwindow* window);
// As GetOpenFileNameW and GetSaveFileNameW.
BOOL native_open_file(OPENFILENAMEW* dialog);
BOOL native_save_file(OPENFILENAMEW* dialog);
#ifdef __ANDROID__
BOOL native_snakeatar_open(const char* html, size_t length);
void native_snakeatar_close(void);
char* native_snakeatar_take(void);
// Writes an existing file to the Android document the player creates. 1 saved, 0 cancelled, -1 failed.
int native_export_document(const char* path, const char* name);
#endif
#endif
#endif
