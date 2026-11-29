#include "native_dialog.h"

#include <stdbool.h>

#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

static GLFWwindow* game_window;
void native_dialog_set_window(struct GLFWwindow* window) { game_window = window; }

static BOOL run_dialog(OPENFILENAMEW* dialog, bool save) {
  int minimises = GLFW_TRUE;
  if (game_window) {
    // The dialog is the window's own, so it opens in front of it, fullscreen or not.
    if (!dialog->hwndOwner) dialog->hwndOwner = glfwGetWin32Window(game_window);
    minimises = glfwGetWindowAttrib(game_window, GLFW_AUTO_ICONIFY);
    glfwSetWindowAttrib(game_window, GLFW_AUTO_ICONIFY, GLFW_FALSE);
  }
  BOOL chosen = save ? GetSaveFileNameW(dialog) : GetOpenFileNameW(dialog);
  if (game_window) {
    glfwSetWindowAttrib(game_window, GLFW_AUTO_ICONIFY, minimises);
    // Should the window have been minimised all the same, it comes back.
    if (glfwGetWindowAttrib(game_window, GLFW_ICONIFIED)) glfwRestoreWindow(game_window);
    glfwFocusWindow(game_window);
  }
  return chosen;
}
BOOL native_open_file(OPENFILENAMEW* dialog) { return run_dialog(dialog, false); }
BOOL native_save_file(OPENFILENAMEW* dialog) { return run_dialog(dialog, true); }
#endif
