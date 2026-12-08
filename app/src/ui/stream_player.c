#include "stream_player.h"
#include "music_rooms.h"
#include "../game/ai_dev_tools.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The player's page (app/res/webview/player.html) as a virtual host of the web view, so that the embed has a real
// https origin: Twitch's asks for the page it is in (its "parent"), YouTube's for a referrer.
#define PLAYER_HOST "player.vlither.example"
#define PLAYER_PAGE "https://" PLAYER_HOST "/player.html"
#define SNAKEATAR_PAGE "https://snakeatar.vlither.example/editor"

// The part of url after prefix (of a known host), up to the next /, ?, & or #, if it is a channel or video name.
static bool url_name(const char* from, char* out, size_t size) {
  size_t n = 0;
  while (from[n] && !strchr("/?&#", from[n])) {
    char c = from[n];
    if (!(c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z' || c >= '0' && c <= '9' || c == '_' || c == '-') || n + 1 >= size || n >= 64) return false;
    out[n] = c; n++;
  }
  out[n] = 0;
  return n > 0;
}
static const char* after_host(const char* url, const char* const* hosts) {
  if (!strncmp(url, "https://", 8)) url += 8; else if (!strncmp(url, "http://", 7)) url += 7;
  for (int i = 0; hosts[i]; i++) { size_t n = strlen(hosts[i]); if (!strncmp(url, hosts[i], n)) return url + n; }
  return NULL;
}
bool stream_player_page(const char* platform, const char* url, char* out, size_t size) {
  char name[72];
  if (!platform || !url) return false;
  if (!strcmp(platform, "snakeatar")) return snprintf(out, size, "%s", SNAKEATAR_PAGE) < (int)size;
#if VLITHER_AI_DEV_TOOLS
  if (!strcmp(platform, "ai")) return snprintf(out,size, "https://" PLAYER_HOST "/ai-tools.html") < (int)size;
#endif
  if (!strcmp(platform, "twitch")) {
    static const char* const hosts[] = {"www.twitch.tv/", "twitch.tv/", "m.twitch.tv/", NULL};
    const char* at = after_host(url, hosts);
    if (!at || !url_name(at, name, sizeof(name))) return false;
    return snprintf(out, size, PLAYER_PAGE "#platform=twitch&channel=%s", name) < (int)size;
  }
  if (!strcmp(platform, "youtube")) {
    static const char* const short_hosts[] = {"youtu.be/", NULL}, *const hosts[] = {"www.youtube.com/", "youtube.com/", "m.youtube.com/", NULL};
    const char* at = after_host(url, short_hosts);
    if (!at && (at = after_host(url, hosts))) {
      // watch?v=<id>, live/<id> or embed/<id>.
      const char* v = strstr(at, "v=");
      if (!strncmp(at, "watch", 5) && v && (v[-1] == '?' || v[-1] == '&')) at = v + 2;
      else if (!strncmp(at, "live/", 5)) at += 5;
      else if (!strncmp(at, "embed/", 6)) at += 6;
      else at = NULL;
    }
    if (!at || !url_name(at, name, sizeof(name))) return false;
    return snprintf(out, size, PLAYER_PAGE "#platform=youtube&id=%s", name) < (int)size;
  }
  return false;
}

#ifdef _WIN32
#define COBJMACROS
#define GLFW_EXPOSE_NATIVE_WIN32
#include <windows.h>
#include <shellapi.h>
#include <initguid.h>
#include "../external/webview2/WebView2.h"
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

static int state = STREAM_PLAYER_IDLE;
static HWND parent;
static ICoreWebView2Controller* controller;
static ICoreWebView2* view;
static ICoreWebView2Environment* player_environment;
static ICoreWebView2Controller* music_controller;
static ICoreWebView2* music_view;
static bool music_requested, music_starting, music_open, music_visible, music_failed, music_frame_ready;
static HWND music_parent;
#define MUSIC_PAGE L"https://" PLAYER_HOST L"/music-player.html"
// What should be shown (asked for this frame), and what is: the page and where.
static bool requested, kept, visible;
static wchar_t wanted[512], shown[512];
static RECT wanted_bounds, shown_bounds;
// The player's own fullscreen button (or a double click on the video): it then covers the whole game window.
static bool fullscreen;
static bool snakeatar_ready;
static char* snakeatar_reply;
static char* snakeatar_html;

// The web view may open nothing of its own: a new window, or the page leaving the player, goes to the browser.
static bool own_page(const wchar_t* uri) { return !wcsncmp(uri, L"https://" PLAYER_HOST L"/", wcslen(L"https://" PLAYER_HOST L"/")) || !wcscmp(uri, L"about:blank") || (snakeatar_html && !wcscmp(uri, L"" SNAKEATAR_PAGE)); }
static void open_outside(const wchar_t* uri) { if (!wcsncmp(uri, L"https://", 8)) ShellExecuteW(NULL, L"open", uri, NULL, NULL, SW_SHOWNORMAL); }

// The COM objects WebView2 calls back, each a static one: their counts never matter.
#define STATIC_UNKNOWN(type, iid) \
  static HRESULT STDMETHODCALLTYPE type##_query(type* self, REFIID riid, void** out) { if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &iid)) { *out = self; return S_OK; } *out = NULL; return E_NOINTERFACE; } \
  static ULONG STDMETHODCALLTYPE type##_add(type* self) { (void)self; return 1; } \
  static ULONG STDMETHODCALLTYPE type##_release(type* self) { (void)self; return 1; }

STATIC_UNKNOWN(ICoreWebView2NewWindowRequestedEventHandler, IID_ICoreWebView2NewWindowRequestedEventHandler)
static HRESULT STDMETHODCALLTYPE new_window(ICoreWebView2NewWindowRequestedEventHandler* self, ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) {
  (void)self; (void)sender; LPWSTR uri = NULL;
  if (SUCCEEDED(ICoreWebView2NewWindowRequestedEventArgs_get_Uri(args, &uri)) && uri) { open_outside(uri); CoTaskMemFree(uri); }
  ICoreWebView2NewWindowRequestedEventArgs_put_Handled(args, TRUE);
  return S_OK;
}
static ICoreWebView2NewWindowRequestedEventHandlerVtbl new_window_calls = {ICoreWebView2NewWindowRequestedEventHandler_query, ICoreWebView2NewWindowRequestedEventHandler_add, ICoreWebView2NewWindowRequestedEventHandler_release, new_window};
static ICoreWebView2NewWindowRequestedEventHandler new_window_handler = {&new_window_calls};

STATIC_UNKNOWN(ICoreWebView2NavigationStartingEventHandler, IID_ICoreWebView2NavigationStartingEventHandler)
static HRESULT STDMETHODCALLTYPE navigation(ICoreWebView2NavigationStartingEventHandler* self, ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) {
  (void)self; (void)sender; LPWSTR uri = NULL;
  if (SUCCEEDED(ICoreWebView2NavigationStartingEventArgs_get_Uri(args, &uri)) && uri) {
    if (!own_page(uri)) { ICoreWebView2NavigationStartingEventArgs_put_Cancel(args, TRUE); open_outside(uri); }
    CoTaskMemFree(uri);
  }
  return S_OK;
}
static ICoreWebView2NavigationStartingEventHandlerVtbl navigation_calls = {ICoreWebView2NavigationStartingEventHandler_query, ICoreWebView2NavigationStartingEventHandler_add, ICoreWebView2NavigationStartingEventHandler_release, navigation};
static ICoreWebView2NavigationStartingEventHandler navigation_handler = {&navigation_calls};

STATIC_UNKNOWN(ICoreWebView2WebMessageReceivedEventHandler, IID_ICoreWebView2WebMessageReceivedEventHandler)
#if VLITHER_AI_DEV_TOOLS
// Only the bundled top-level workbench may invoke authenticated developer requests.
static HRESULT STDMETHODCALLTYPE ai_message(ICoreWebView2WebMessageReceivedEventHandler* self, ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args){
 (void)self;(void)sender;LPWSTR source=NULL,text=NULL;
 if(SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_get_Source(args,&source))&&source&&!wcscmp(source,L"https://" PLAYER_HOST L"/ai-tools.html")&&SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(args,&text))&&text){
  char input[4096];if(WideCharToMultiByte(CP_UTF8,0,text,-1,input,sizeof(input),NULL,NULL))ai_dev_message(input);
 }
 CoTaskMemFree(source);CoTaskMemFree(text);return S_OK;
}
static ICoreWebView2WebMessageReceivedEventHandlerVtbl ai_message_calls={ICoreWebView2WebMessageReceivedEventHandler_query,ICoreWebView2WebMessageReceivedEventHandler_add,ICoreWebView2WebMessageReceivedEventHandler_release,ai_message};
static ICoreWebView2WebMessageReceivedEventHandler ai_message_handler={&ai_message_calls};
#endif
static HRESULT STDMETHODCALLTYPE snakeatar_message(ICoreWebView2WebMessageReceivedEventHandler* self, ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) {
  (void)self; (void)sender;
  if (!visible || wcscmp(shown, L"" SNAKEATAR_PAGE)) return S_OK;
  LPWSTR source = NULL, payload = NULL;
  if (SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_get_Source(args, &source)) && source &&
      !wcscmp(source, L"" SNAKEATAR_PAGE) &&
      SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(args, &payload)) && payload) {
    if (!wcscmp(payload, L"ready")) snakeatar_ready = true;
    else if (!snakeatar_reply) {
      size_t size = wcslen(payload) + 1;
      if (size <= 262149) {
        char* text = malloc(size);
        if (text && WideCharToMultiByte(CP_UTF8, 0, payload, -1, text, (int)size, NULL, NULL)) snakeatar_reply = text;
        else free(text);
      }
    }
  }
  CoTaskMemFree(source);
  CoTaskMemFree(payload);
  return S_OK;
}
static ICoreWebView2WebMessageReceivedEventHandlerVtbl snakeatar_message_calls = {
  ICoreWebView2WebMessageReceivedEventHandler_query, ICoreWebView2WebMessageReceivedEventHandler_add,
  ICoreWebView2WebMessageReceivedEventHandler_release, snakeatar_message
};
static ICoreWebView2WebMessageReceivedEventHandler snakeatar_message_handler = {&snakeatar_message_calls};

STATIC_UNKNOWN(ICoreWebView2WebResourceRequestedEventHandler, IID_ICoreWebView2WebResourceRequestedEventHandler)
static HRESULT STDMETHODCALLTYPE snakeatar_resource(ICoreWebView2WebResourceRequestedEventHandler* self, ICoreWebView2* sender, ICoreWebView2WebResourceRequestedEventArgs* args) {
  (void)self; (void)sender;
  if (!snakeatar_html || !player_environment) return S_OK;
  IStream* body = NULL;
  if (FAILED(CreateStreamOnHGlobal(NULL, TRUE, &body))) return S_OK;
  ICoreWebView2WebResourceResponse* response = NULL;
  LARGE_INTEGER zero = {0};
  if (SUCCEEDED(IStream_Write(body, snakeatar_html, (ULONG)strlen(snakeatar_html), NULL)) &&
      SUCCEEDED(IStream_Seek(body, zero, STREAM_SEEK_SET, NULL)) &&
      SUCCEEDED(ICoreWebView2Environment_CreateWebResourceResponse(player_environment, body, 200, L"OK",
          L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n", &response)) && response) {
    ICoreWebView2WebResourceRequestedEventArgs_put_Response(args, response);
    ICoreWebView2WebResourceResponse_Release(response);
  }
  IStream_Release(body);
  return S_OK;
}
static ICoreWebView2WebResourceRequestedEventHandlerVtbl snakeatar_resource_calls = {
  ICoreWebView2WebResourceRequestedEventHandler_query, ICoreWebView2WebResourceRequestedEventHandler_add,
  ICoreWebView2WebResourceRequestedEventHandler_release, snakeatar_resource
};
static ICoreWebView2WebResourceRequestedEventHandler snakeatar_resource_handler = {&snakeatar_resource_calls};

bool stream_player_snakeatar_begin(const char* html) {
  char* page = strdup(html);
  if (!page) return false;
  free(snakeatar_html);
  snakeatar_html = page;
  return true;
}
char* stream_player_snakeatar_take(void) {
  char* reply = snakeatar_reply;
  snakeatar_reply = NULL;
  return reply;
}
bool stream_player_snakeatar_ready(void) { return snakeatar_ready; }

void stream_player_ai_reply(const char* json){
#if VLITHER_AI_DEV_TOOLS
 if(!view)return;wchar_t* text=calloc(strlen(json)+1,sizeof(wchar_t));
 if(text){if(MultiByteToWideChar(CP_UTF8,0,json,-1,text,(int)strlen(json)+1))ICoreWebView2_PostWebMessageAsString(view,text);free(text);}
#else
 (void)json;
#endif
}
// Brings what is shown in line with what is wanted.
static void apply(void) {
  if (state != STREAM_PLAYER_READY) return;
  if (requested) {
    RECT bounds = wanted_bounds;
    if (fullscreen) GetClientRect(parent, &bounds);
    if (memcmp(&bounds, &shown_bounds, sizeof(RECT))) { ICoreWebView2Controller_put_Bounds(controller, bounds); shown_bounds = bounds; }
    if (wcscmp(wanted, shown)) { ICoreWebView2_Navigate(view, wanted); wcscpy(shown, wanted); }
    if (!visible) { ICoreWebView2Controller_put_IsVisible(controller, TRUE); visible = true; }
  } else if (kept) {
    // Out of sight for a moment (something opened over the card): hidden, the stream going on.
    if (visible) { ICoreWebView2Controller_put_IsVisible(controller, FALSE); visible = false; }
  } else if (visible || shown[0]) {
    // Hidden and stopped: the sound must not go on behind the game.
    ICoreWebView2Controller_put_IsVisible(controller, FALSE); visible = false; fullscreen = false;
    ICoreWebView2_Navigate(view, L"about:blank"); shown[0] = 0;
    SetFocus(parent);
  }
}

void stream_player_snakeatar_close(void) {
  if (!wcscmp(shown, L"" SNAKEATAR_PAGE) || (requested && !wcscmp(wanted, L"" SNAKEATAR_PAGE))) {
    requested = kept = false;
    apply();
  }
  free(snakeatar_html);
  snakeatar_html = NULL;
  free(snakeatar_reply);
  snakeatar_reply = NULL;
  snakeatar_ready = false;
}

// The page asks for fullscreen, or leaves it (Esc, the button again): the player grows to the game window and back.
STATIC_UNKNOWN(ICoreWebView2ContainsFullScreenElementChangedEventHandler, IID_ICoreWebView2ContainsFullScreenElementChangedEventHandler)
static HRESULT STDMETHODCALLTYPE fullscreen_changed(ICoreWebView2ContainsFullScreenElementChangedEventHandler* self, ICoreWebView2* sender, IUnknown* args) {
  (void)self; (void)args; BOOL full = FALSE;
  // Noted only: this comes while the game handles its window's messages, between two frames, when nothing has asked
  // for the player yet; applying it then would hide the player. The next frame's stream_player_show applies it.
  if (SUCCEEDED(ICoreWebView2_get_ContainsFullScreenElement(sender, &full))) fullscreen = full;
  return S_OK;
}
static ICoreWebView2ContainsFullScreenElementChangedEventHandlerVtbl fullscreen_calls = {ICoreWebView2ContainsFullScreenElementChangedEventHandler_query, ICoreWebView2ContainsFullScreenElementChangedEventHandler_add, ICoreWebView2ContainsFullScreenElementChangedEventHandler_release, fullscreen_changed};
static ICoreWebView2ContainsFullScreenElementChangedEventHandler fullscreen_handler = {&fullscreen_calls};

STATIC_UNKNOWN(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)
static HRESULT STDMETHODCALLTYPE controller_created(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* self, HRESULT result, ICoreWebView2Controller* made) {
  (void)self;
  if (FAILED(result) || !made || FAILED(ICoreWebView2Controller_get_CoreWebView2(made, &view)) || !view) { state = STREAM_PLAYER_FAILED; return S_OK; }
  controller = made; ICoreWebView2Controller_AddRef(controller);
  ICoreWebView2Controller_put_IsVisible(controller, FALSE);
  ICoreWebView2Controller2* second = NULL;
  if (SUCCEEDED(ICoreWebView2Controller_QueryInterface(controller, &IID_ICoreWebView2Controller2, (void**)&second)) && second) {
    COREWEBVIEW2_COLOR black = {255, 0, 0, 0};
    ICoreWebView2Controller2_put_DefaultBackgroundColor(second, black); ICoreWebView2Controller2_Release(second);
  }
  ICoreWebView2Settings* settings = NULL;
  if (SUCCEEDED(ICoreWebView2_get_Settings(view, &settings)) && settings) {
    ICoreWebView2Settings_put_AreDevToolsEnabled(settings, FALSE);
    ICoreWebView2Settings_put_AreDefaultContextMenusEnabled(settings, FALSE);
    ICoreWebView2Settings_put_IsStatusBarEnabled(settings, FALSE);
    ICoreWebView2Settings_Release(settings);
  }
  EventRegistrationToken token;
  ICoreWebView2_add_NewWindowRequested(view, &new_window_handler, &token);
  ICoreWebView2_add_WebMessageReceived(view, &snakeatar_message_handler, &token);
  ICoreWebView2_AddWebResourceRequestedFilter(view, L"" SNAKEATAR_PAGE, COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT);
  ICoreWebView2_add_WebResourceRequested(view, &snakeatar_resource_handler, &token);
#if VLITHER_AI_DEV_TOOLS
  ICoreWebView2_add_WebMessageReceived(view,&ai_message_handler,&token);
#endif
  ICoreWebView2_add_NavigationStarting(view, &navigation_handler, &token);
  ICoreWebView2_add_ContainsFullScreenElementChanged(view, &fullscreen_handler, &token);
  // The page from app/res/webview, as its virtual host.
  ICoreWebView2_3* third = NULL;
  wchar_t folder[MAX_PATH];
  bool mapped = SUCCEEDED(ICoreWebView2_QueryInterface(view, &IID_ICoreWebView2_3, (void**)&third)) && third && GetFullPathNameW(L"app\\res\\webview", MAX_PATH, folder, NULL) &&
                SUCCEEDED(ICoreWebView2_3_SetVirtualHostNameToFolderMapping(third, L"" PLAYER_HOST, folder, COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW));
  if (third) ICoreWebView2_3_Release(third);
  if (!mapped) { state = STREAM_PLAYER_FAILED; return S_OK; }
  // Shown by the next frame's stream_player_show (see fullscreen_changed).
  state = STREAM_PLAYER_READY;
  memset(&shown_bounds, 0, sizeof(shown_bounds));
  return S_OK;
}
static ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl controller_calls = {ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_query, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_add, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_release, controller_created};
static ICoreWebView2CreateCoreWebView2ControllerCompletedHandler controller_handler = {&controller_calls};

static HRESULT STDMETHODCALLTYPE music_message_received(ICoreWebView2WebMessageReceivedEventHandler* self,
    ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) {
  (void)self; (void)sender;
  LPWSTR source = NULL, payload = NULL;
  if (SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_get_Source(args, &source)) && source &&
      !wcscmp(source, MUSIC_PAGE) && SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(args, &payload)) && payload) {
    char message[65536];
    if (WideCharToMultiByte(CP_UTF8, 0, payload, -1, message, sizeof(message), NULL, NULL)) {
      if (strstr(message, "\"type\":\"ready\"")) music_frame_ready = true;
      music_rooms_player_message(message);
    }
  }
  CoTaskMemFree(source);
  CoTaskMemFree(payload);
  return S_OK;
}
static ICoreWebView2WebMessageReceivedEventHandlerVtbl music_message_calls = {
  ICoreWebView2WebMessageReceivedEventHandler_query, ICoreWebView2WebMessageReceivedEventHandler_add,
  ICoreWebView2WebMessageReceivedEventHandler_release, music_message_received
};
static ICoreWebView2WebMessageReceivedEventHandler music_message = {&music_message_calls};

STATIC_UNKNOWN(ICoreWebView2FocusChangedEventHandler, IID_ICoreWebView2FocusChangedEventHandler)
static HRESULT STDMETHODCALLTYPE music_got_focus(ICoreWebView2FocusChangedEventHandler* self,
    ICoreWebView2Controller* sender, IUnknown* args) {
  (void)self; (void)sender; (void)args;
  SetFocus(music_parent);
  return S_OK;
}
static ICoreWebView2FocusChangedEventHandlerVtbl music_focus_calls = {
  ICoreWebView2FocusChangedEventHandler_query, ICoreWebView2FocusChangedEventHandler_add,
  ICoreWebView2FocusChangedEventHandler_release, music_got_focus
};
static ICoreWebView2FocusChangedEventHandler music_focus = {&music_focus_calls};

static HRESULT STDMETHODCALLTYPE music_controller_created(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler* self,
    HRESULT result, ICoreWebView2Controller* made) {
  (void)self;
  music_starting = false;
  if (FAILED(result) || !made || FAILED(ICoreWebView2Controller_get_CoreWebView2(made, &music_view)) || !music_view) {
    music_failed = true;
    return S_OK;
  }
  music_controller = made;
  ICoreWebView2Controller_AddRef(made);
  ICoreWebView2Controller_put_IsVisible(made, FALSE);
  // Keep the provider viewport outside the game client area while audio plays.
  const RECT background = {-360, -240, -40, -40};
  ICoreWebView2Controller_put_Bounds(made, background);
  EventRegistrationToken focus_token;
  ICoreWebView2Controller_add_GotFocus(made, &music_focus, &focus_token);
  // The provider keeps its full CSS viewport on HiDPI displays.
  ICoreWebView2Controller3* scaled = NULL;
  if (SUCCEEDED(ICoreWebView2Controller_QueryInterface(made, &IID_ICoreWebView2Controller3, (void**)&scaled)) && scaled) {
    ICoreWebView2Controller3_put_ShouldDetectMonitorScaleChanges(scaled, FALSE);
    ICoreWebView2Controller3_put_RasterizationScale(scaled, 1.0);
    ICoreWebView2Controller3_Release(scaled);
  }
  ICoreWebView2Settings* settings = NULL;
  if (SUCCEEDED(ICoreWebView2_get_Settings(music_view, &settings)) && settings) {
    ICoreWebView2Settings_put_AreDevToolsEnabled(settings, FALSE);
    ICoreWebView2Settings_put_AreDefaultContextMenusEnabled(settings, FALSE);
    ICoreWebView2Settings_put_IsStatusBarEnabled(settings, FALSE);
    ICoreWebView2Settings_Release(settings);
  }
  ICoreWebView2_3* version = NULL;
  wchar_t folder[MAX_PATH];
  bool mapped = SUCCEEDED(ICoreWebView2_QueryInterface(music_view, &IID_ICoreWebView2_3, (void**)&version)) && version &&
      GetFullPathNameW(L"app\\res\\webview", MAX_PATH, folder, NULL) &&
      SUCCEEDED(ICoreWebView2_3_SetVirtualHostNameToFolderMapping(version, L"" PLAYER_HOST, folder, COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS));
  if (version) ICoreWebView2_3_Release(version);
  if (!mapped) { music_failed = true; return S_OK; }
  EventRegistrationToken token;
  ICoreWebView2_add_NewWindowRequested(music_view, &new_window_handler, &token);
  ICoreWebView2_add_NavigationStarting(music_view, &navigation_handler, &token);
  ICoreWebView2_add_WebMessageReceived(music_view, &music_message, &token);
  return S_OK;
}
static ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl music_controller_calls = {
  ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_query, ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_add,
  ICoreWebView2CreateCoreWebView2ControllerCompletedHandler_release, music_controller_created
};
static ICoreWebView2CreateCoreWebView2ControllerCompletedHandler music_controller_handler = {&music_controller_calls};

STATIC_UNKNOWN(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)
static HRESULT STDMETHODCALLTYPE environment_created(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* self, HRESULT result, ICoreWebView2Environment* environment) {
  (void)self;
  if (SUCCEEDED(result) && environment) {
    player_environment = environment;
    ICoreWebView2Environment_AddRef(environment);
  }
  if (!player_environment || FAILED(ICoreWebView2Environment_CreateCoreWebView2Controller(environment, parent, &controller_handler))) state = STREAM_PLAYER_FAILED;
  return S_OK;
}
static ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl environment_calls = {ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_query, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_add, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler_release, environment_created};
static ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler environment_handler = {&environment_calls};

// The first time: the loader, and the runtime through it, on the game's own thread (WebView2 wants a
// single-threaded apartment, and calls back through that thread's messages, which GLFW dispatches).
static void start(void) {
  state = STREAM_PLAYER_FAILED;
  HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  if (FAILED(com) && com != RPC_E_CHANGED_MODE) return;
  if (com == RPC_E_CHANGED_MODE) return;  // the thread is multithreaded: WebView2 cannot be made on it
  HMODULE loader = LoadLibraryW(L"app\\res\\webview\\WebView2Loader.dll");
  if (!loader) loader = LoadLibraryW(L"WebView2Loader.dll");
  HRESULT(STDAPICALLTYPE * create)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*) =
      loader ? (void*)GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions") : NULL;
  // A data folder of this game's own: two games running would otherwise share one browser, which links their
  // windows' input (the other game's window could then be taken for this one's). A slot per running game, held by
  // a named mutex while it runs.
  int slot = 0;
  for (; slot < 8; slot++) {
    wchar_t name[64]; swprintf(name, 64, L"Local\\VlitherStreamPlayer%d", slot);
    HANDLE held = CreateMutexW(NULL, FALSE, name);
    if (held && GetLastError() != ERROR_ALREADY_EXISTS) break;  // kept open for the game's lifetime
    if (held) CloseHandle(held);
  }
  wchar_t folder[64], data[MAX_PATH];
  swprintf(folder, 64, L"app\\res\\user\\webview\\%d", slot);
  if (!create || slot == 8 || !GetFullPathNameW(folder, MAX_PATH, data, NULL)) return;
  // The stream starts as it is opened, with its sound: a click on it already asked for it (WebView2 reads its
  // browser's arguments from this variable, as it is when the environment is made).
  SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", L"--autoplay-policy=no-user-gesture-required");
  state = STREAM_PLAYER_STARTING;
  if (FAILED(create(NULL, data, NULL, &environment_handler))) state = STREAM_PLAYER_FAILED;
}

void stream_player_show(struct GLFWwindow* window, const char* platform, const char* url, float x, float y, float w, float h) {
  char page[256];
  if (!window || !stream_player_page(platform, url, page, sizeof(page)) || w < 2 || h < 2) return;
  if (!strcmp(platform, "snakeatar") && !snakeatar_html) return;
  parent = glfwGetWin32Window(window);
  if (state == STREAM_PLAYER_IDLE) start();
  if (state == STREAM_PLAYER_FAILED) return;
  if (!strcmp(platform, "snakeatar")) fullscreen = false;
  requested = true;
  MultiByteToWideChar(CP_UTF8, 0, page, -1, wanted, 512);
  // ImGui's coordinates are the window's; the web view's are its client area's pixels.
  float sx = 1, sy = 1; int ww, wh, fw, fh;
  glfwGetWindowSize(window, &ww, &wh); glfwGetFramebufferSize(window, &fw, &fh);
  if (ww > 0 && wh > 0) { sx = (float)fw / ww; sy = (float)fh / wh; }
  wanted_bounds = (RECT){(LONG)(x * sx + .5f), (LONG)(y * sy + .5f), (LONG)((x + w) * sx + .5f), (LONG)((y + h) * sy + .5f)};
  apply();
}
void stream_player_keep(void) { if (state == STREAM_PLAYER_READY && shown[0]) kept = true; }
static void music_apply(void) {
  if (!music_view || music_failed) return;
  if (music_requested) {
    if (!music_open) {
      music_open = SUCCEEDED(ICoreWebView2_Navigate(music_view, MUSIC_PAGE));
      if (!music_open) { music_failed = true; return; }
    }
    if (!music_visible) { ICoreWebView2Controller_put_IsVisible(music_controller, TRUE); music_visible = true; }
  } else if (!music_rooms_active() && music_open) {
    ICoreWebView2Controller_put_IsVisible(music_controller, FALSE);
    ICoreWebView2_Navigate(music_view, L"about:blank");
    music_visible = music_open = music_frame_ready = false;
  }
}
void music_player_keep_playing(struct GLFWwindow* window) {
  if (!window) return;
  music_parent = glfwGetWin32Window(window);
  parent = music_parent;
  if (state == STREAM_PLAYER_IDLE) start();
  if (player_environment && !music_controller && !music_starting && !music_failed) {
    music_starting = true;
    if (FAILED(ICoreWebView2Environment_CreateCoreWebView2Controller(player_environment, music_parent, &music_controller_handler))) {
      music_starting = false;
      music_failed = true;
    }
  }
  music_requested = true;
  music_apply();
}
bool music_player_ready(void) { return music_frame_ready; }
unsigned music_player_process(void) {
  UINT32 id = 0;
  if (!music_view || !music_frame_ready || FAILED(ICoreWebView2_get_BrowserProcessId(music_view, &id))) return 0;
  return id;
}
bool music_player_failed(void) { return music_failed || (!player_environment && state == STREAM_PLAYER_FAILED); }
void music_player_post(const char* json) {
  if (!music_frame_ready) return;
  wchar_t payload[16384];
  if (MultiByteToWideChar(CP_UTF8,0,json,-1,payload,sizeof(payload)/sizeof(payload[0])))
    ICoreWebView2_PostWebMessageAsString(music_view,payload);
}
void stream_player_frame(void) {
  ai_dev_tick();
  apply();
  music_apply();
  requested = kept = music_requested = false;
}
int stream_player_state(void) { return state; }
bool stream_player_fullscreen(void) { return fullscreen && visible; }
#else
bool stream_player_snakeatar_begin(const char* html) { (void)html; return false; }
void stream_player_snakeatar_close(void) {}
char* stream_player_snakeatar_take(void) { return NULL; }
bool stream_player_snakeatar_ready(void) { return false; }
void music_player_keep_playing(struct GLFWwindow* window) { (void)window; }
bool music_player_ready(void) { return false; }
unsigned music_player_process(void) { return 0; }
bool music_player_failed(void) { return true; }
void music_player_post(const char* json) { (void)json; }
bool stream_player_fullscreen(void) { return false; }
void stream_player_keep(void) {}
void stream_player_show(struct GLFWwindow* window, const char* platform, const char* url, float x, float y, float w, float h) { (void)window; (void)platform; (void)url; (void)x; (void)y; (void)w; (void)h; }
void stream_player_frame(void) {}
int stream_player_state(void) { return STREAM_PLAYER_FAILED; }
#endif
