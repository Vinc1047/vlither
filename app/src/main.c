#include "game/leave_profile.h"
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#include <dwmapi.h>
#include <mmsystem.h>
#endif
#include "ui/picture_atlas.h"
#include "killcam/killcam.h"
#include "killcam/clip_player.h"
#include "launcher/launcher.h"
#include "file_layout.h"
#include "native_dialog.h"
#include "game/loop.h"
#include "game/oef.h"
#include "game/ai_training.h"
#include "network/server.h"
#include "ui/setting_preview.h"
#include "ui/game_layout_editor.h"
#include "ui/game_layout_media.h"
#include "game/ui_overlay.h"
#include "ui/skin_editor.h"
#include "ui/title_screen.h"
#include "ui/settings.h"
#include "ui/viewport.h"
#include "ui/social_ui.h"
#include "ui/clip_repository.h"
#include "ui/update_ui.h"
#include "ui/performance_ui.h"
#include "ui/settings_benchmark.h"
#include "ui/debug_menu.h"
#include "ui/stream_player.h"
#include "ui/tour.h"
#include "updater.h"
#include "user.h"
#include "windows_cursor.h"
extern bool vlither_disabled_cursor_red;
// The frame's choice between the new and the old way of getting the scene onto
// the window (see ui_viewport); window_copy_wanted is what F10 asks for next.
extern bool vlither_window_copy;
static bool window_copy_wanted = false;

void tinput(tenv* env) {
  tuser_data* usr = env->usr;
  user_settings* usrs = &usr->usrs;

  if (twindow_closed(env->wnd)) {
    static bool closed;
    if (!closed) {
      closed = true;
      if (game_showcase_active()) game_showcase_exit(env);
      save_user_settings(usrs);
    }
    // Synced lists changed since the last send: a moment for them to reach the server.
    if (!ui_social_closing()) env->config.running = false;
  }
  if (!game_showcase_active() && tkeyboard_key_pressed(env->kb, GLFW_KEY_F11)) {
    twindow_toggle_fullscreen(env->wnd);
  }
}

void tlaunch(tenv* env) {
  tuser_data* usr = env->usr;
  user_settings* usrs = &usr->usrs;
  // Checked before anything is read or written relative to the working
  // directory. Shaders are covered where they are loaded.
  static const char* required[] = {
      "app/res/fonts/mono_regular.ttf",    "app/res/fonts/mono_bold.ttf",
      "app/res/fonts/regular_regular.ttf", "app/res/fonts/regular_bold.ttf",
      "app/res/fonts/iconfont.ttf",        "app/res/textures/background_4k.png",
      "app/res/textures/tex_atlas_8k.png", "app/res/lang/default.lang",
      "app/res/shaders/bin/bpv.spv"};
  for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); i++) {
    FILE* f = fopen(required[i], "rb");
    if (!f) tfatal_wrong_root(required[i]);
    fclose(f);
  }
  srand(time(NULL));

  memset(usrs, 0, sizeof(user_settings));
  strcpy(usrs->ipv4, "15.204.212.200:444");
  strcpy(usrs->nickname, "");

  usrs->custom_skin = false;
  usrs->default_skin = rand() % 9;
  usrs->accessory = NO_ACCESSORY;

  read_user_settings(usrs);

  env->config.vsync = usrs->vsync;
#ifdef _WIN32
  // VSync on Windows: the newest finished frame at each refresh, one frame built per refresh (see trender).
  tcontext_vsync_present = 1;
#endif
  env->config.fullscreen = false;
  // Until the graphics card is known (see window_title).
  env->config.title = "Vlither-Social";
}

// A hardware name as a title wants it: without the marks and the words that say nothing
// ("NVIDIA GeForce RTX 5070 Ti Laptop GPU" is "NVIDIA RTX 5070 Ti", "AMD Ryzen 9 7945HX
// with Radeon Graphics" is "AMD Ryzen 9 7945HX", "Intel(R) Core(TM) i7-9700K CPU @ 3.60GHz"
// is "Intel Core i7-9700K").
static void short_hardware_name(char* name) {
  static const char* const ends[] = {" with ", " @", " CPU", " Laptop GPU", "-Core Processor", " Processor"};
  for (size_t i = 0; i < sizeof(ends) / sizeof(ends[0]); i++) {
    char* found = strstr(name, ends[i]);
    if (!found) continue;
    *found = 0;
    // "6-Core Processor": the count before it goes as well.
    if (ends[i][0] == '-') { while (found > name && found[-1] != ' ') found--; if (found > name) found[-1] = 0; }
  }
  static const char* const dropped[] = {"(R)", "(TM)", "(tm)", "GeForce "};
  for (size_t i = 0; i < sizeof(dropped) / sizeof(dropped[0]); i++)
    for (char* found = strstr(name, dropped[i]); found; found = strstr(found, dropped[i])) memmove(found, found + strlen(dropped[i]), strlen(found + strlen(dropped[i])) + 1);
  for (size_t length = strlen(name); length && name[length - 1] == ' '; length--) name[length - 1] = 0;
}
// The window's title names what the game is running on: "Vlither-Social (GPU: ..., CPU: ...)".
static void window_title(tenv* env) {
  static char title[400];
  char card[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE], processor[128];
  VkPhysicalDeviceProperties properties;
  vkGetPhysicalDeviceProperties(env->ctx->ph_device, &properties);
  snprintf(card, sizeof(card), "%s", properties.deviceName);
  launcher_processor_name(processor, sizeof(processor));
  short_hardware_name(card);
  short_hardware_name(processor);
  if (processor[0]) snprintf(title, sizeof(title), "Vlither-Social (GPU: %s, CPU: %s)", card, processor);
  else snprintf(title, sizeof(title), "Vlither-Social (GPU: %s)", card);
  env->config.title = title;
  glfwSetWindowTitle(env->wnd->handle, title);
}

// Startup timing, in connect.log: milliseconds since the launcher started, and what each step took.
#ifdef _WIN32
static ULONGLONG startup_last;
static void startup_step(const char* name){
  char value[32];ULONGLONG now=GetTickCount64(),origin=GetEnvironmentVariableA("VLITHER_T_LAUNCHER",value,sizeof(value))?_strtoui64(value,NULL,10):0;
  if(!startup_last){
    char window[32]="?",system_ms[32]="?",vulkan[32]="?";
    GetEnvironmentVariableA("VLITHER_T_WINDOW",window,sizeof(window));GetEnvironmentVariableA("VLITHER_T_SYSTEM",system_ms,sizeof(system_ms));GetEnvironmentVariableA("VLITHER_T_VULKAN",vulkan,sizeof(vulkan));
    server_log("startup: launcher window %s ms, system check %s ms, Vulkan check %s ms",window,system_ms,vulkan);
    FILETIME created,exited,kernel,user;ULONGLONG process_ms=0;
    if(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){FILETIME current;GetSystemTimeAsFileTime(&current);process_ms=((((ULONGLONG)current.dwHighDateTime<<32)|current.dwLowDateTime)-(((ULONGLONG)created.dwHighDateTime<<32)|created.dwLowDateTime))/10000;}
    server_log("startup: game process running for %llu ms before init (window, Vulkan, fonts)",process_ms);
    startup_last=origin?origin:now;
  }
  server_log("startup: %-24s took %5llu ms, at %5llu ms",name,now-startup_last,origin?now-origin:0);
  startup_last=now;
}
#else
static void startup_step(const char* name){(void)name;}
#endif
void tinit(tenv* env) {
  tuser_data* usr = env->usr;
  startup_step("game ready for init");

  // The F9 readout's log holds this run only; the run before it is kept beside it.
  remove("app/res/user/perf_readout_previous.txt");
  rename("app/res/user/perf_readout.txt", "app/res/user/perf_readout_previous.txt");
  window_title(env);
#ifdef _WIN32
  native_dialog_set_window(env->wnd->handle);
#endif
  imgui_init(env);
  startup_step("interface (imgui)");
  env->usr->r = renderer_create(env);
  startup_step("renderer");
  ui_viewport_init(env);
  // The scene target is created at the window's size: a saved Resolution scale
  // only takes hold at a resize, so one is asked for on the first frame.
  if (!usr->usrs.resolution_auto && usr->usrs.resolution_scale != 1.0f) ui_viewport_request_resize(env);
  ui_title_screen_init(env);
  startup_step("title screen");
  ui_skin_editor_init(env);
  startup_step("skin editor");
  ui_settings_init(env);
  startup_step("settings");
  game_data_init(env);
  startup_step("game data");
  ui_social_init();
  startup_step("social");
  killcam_init(env);
  startup_step("kill cam");
}

void tdestroy(tenv* env) {
  if (game_showcase_active()) game_showcase_exit(env);
  killcam_destroy(env);
  clip_player_destroy(env);
  ui_clip_destroy(env);
  picture_atlas_destroy(env);
  ui_social_destroy();
  ui_settings_destroy(env);
  game_singleplayer_destroy();
  game_data_destroy(env);
  ui_skin_editor_destroy(env);
  ui_title_screen_destroy(env);
  ui_viewport_destroy(env);
  ui_layout_media_shutdown(env);
  renderer_destroy(env->usr->r, env->ctx);
  imgui_destroy();
}

// For the F9 readout: where a frame's time goes, each smoothed over recent frames, in
// milliseconds. Building it on the CPU, waiting for the GPU to hand a frame back,
// writing the draw commands, and handing the frame over to be shown.
// Then what lies outside drawing: handling the system's events (keyboard, mouse, window),
// and whatever else passes between the end of one frame and the start of the next.
// Shown as exact averages over two seconds at a time; frame_sum gathers the window being measured.
// While the readout is up, each window is also written to perf_readout.txt.
static double frame_cost[10], frame_sum[10], frame_whole, frame_window_started;
static int frame_window_count;
static bool frame_readout_shown;
static double frame_ended;
// How even the frames of the window being measured were, which an average does not show:
// the shortest and the longest time from one frame's start to the next, and how many took
// over one and a half times the last window's average (with VSync: a refresh was missed).
static double frame_previous_start, frame_shortest, frame_longest, frame_shortest_shown, frame_longest_shown;
static int frame_late, frame_late_shown;
// And how the frames spread around that average: under half of it, up to nine tenths,
// within a tenth of it, up to one and a half times, and beyond.
static int frame_spread[5], frame_spread_shown[5];
extern int vlither_vsync_raw_time;
// What holds the frame rate back, judged from the last two seconds, for the HUD's graph:
// 0 the CPU, 1 the GPU, 2 memory, 3 nothing (VSync paces the frames).
static int frame_bottleneck;
int vlither_bottleneck(void) { return frame_bottleneck; }
#ifdef _WIN32
static double vsync_motion_step_ms(const tenv* env, bool presented) {
  static QPC_TIME last_vblank;
  static QPC_TIME last_period;
  static uint64_t last_sample;
  DWM_TIMING_INFO timing = {.cbSize = sizeof(timing)};

  // MAILBOX needs the desktop wait to pace the render loop.
  if (!presented || !env->config.vsync ||
      env->ctx->present_mode != (int)VK_PRESENT_MODE_MAILBOX_KHR ||
      FAILED(DwmFlush()) || FAILED(DwmGetCompositionTimingInfo(NULL, &timing))) {
    last_sample = 0;
    return 0;
  }

  uint64_t now = glfwGetTimerValue();
  double step_ms = 0;
  // The render thread can wake at a different point within each refresh.
  // Use the vertical-blank timestamps, including refreshes skipped by a slow frame.
  if (last_sample && last_vblank && timing.qpcVBlank > last_vblank && timing.qpcRefreshPeriod &&
      fabs((double)timing.qpcRefreshPeriod - last_period) <= last_period * .01) {
    double ticks = (double)(timing.qpcVBlank - last_vblank);
    if (fabs(ticks - (double)(now - last_sample)) < timing.qpcRefreshPeriod)
      step_ms = ticks * 1000 / glfwGetTimerFrequency();
  }
  last_sample = now;
  last_vblank = timing.qpcVBlank;
  last_period = timing.qpcRefreshPeriod;
  return step_ms;
}
#endif
static int judge_bottleneck(const tenv* env) {
  // Memory: the system has next to none left, so Windows is swapping to disk.
#ifdef _WIN32
  MEMORYSTATUSEX memory = {.dwLength = sizeof(memory)};
  if (GlobalMemoryStatusEx(&memory) && memory.dwMemoryLoad >= 90) return 2;
#endif
  if (env->config.vsync) return 3;
  // The GPU: the game had to wait for it to finish earlier frames, for more than a
  // twelfth of the frame. Otherwise the game itself (the CPU) is what takes the time.
  return frame_whole > 0 && frame_cost[6] >= frame_whole / 12 ? 1 : 0;
}
// Menus no longer run at unlimited FPS (2026-11-23). With VSync off the loop drew as fast as the GPU allowed, often
// thousands of frames a second for a menu that barely changes: full GPU and CPU, fan noise, coil whine, empty
// batteries. Out of a game the frame rate is held at the monitor's own refresh rate (so 144/240 Hz screens stay
// smooth), and at 25 while the window is in the background. Games, the BattleDome showcase and the settings
// benchmark keep running as before (uncapped, or VSync). The wait comes after a frame, with the timer GLFW's clock
// does not share (the showcase resets glfwGetTime), and is short enough that the menu still answers the mouse at once.
static void menu_frame_cap(tenv* env) {
  static uint64_t last; uint64_t freq = glfwGetTimerFrequency();
  game_data* g = &env->usr->gdata;
  bool game = (g->curr_screen == PLAYING && g->conn != DISCONNECTED) || game_showcase_active() || game_singleplayer_active() || settings_benchmark_active();
  if (game || env->config.vsync || !freq) { last = glfwGetTimerValue(); return; }
  static int hz; static uint64_t checked;
  uint64_t now = glfwGetTimerValue();
  if (!hz || now - checked > freq * 5) {
    GLFWmonitor* monitor = glfwGetPrimaryMonitor(); const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : NULL;
    hz = mode && mode->refreshRate >= 30 && mode->refreshRate <= 1000 ? mode->refreshRate : 60; checked = now;
  }
  bool focused = glfwGetWindowAttrib(env->wnd->handle, GLFW_FOCUSED) != 0;
  uint64_t period = freq / (uint64_t)(focused ? hz : 25);
  if (last && now - last < period) {
#ifdef _WIN32
    static bool fine_timer; if (!fine_timer) { timeBeginPeriod(1); fine_timer = true; }
    double wait = (double)(period - (now - last)) / (double)freq;
    if (wait > .002) Sleep((DWORD)((wait - .0015) * 1000));
    while (glfwGetTimerValue() - last < period) Sleep(0);
#else
    double wait = (double)(period - (now - last)) / (double)freq;
    struct timespec t = {0, (long)(wait * 1e9)}; nanosleep(&t, NULL);
#endif
  }
  last = glfwGetTimerValue();
}
static double frame_clock(void) {
  // Gameplay resets glfwGetTime when a match starts. Keep the performance samples continuous.
  return (double)glfwGetTimerValue() / (double)glfwGetTimerFrequency();
}

void trender(tenv* env) {
  double frame_started = frame_clock();
#ifdef __ANDROID__
  double frame_elapsed = frame_started - frame_previous_start;
#endif
  {static int startup_frames;if(startup_frames<2){startup_frames++;startup_step(startup_frames==1?"first frame starts":"first frame shown");}}
  settings_benchmark_frame(env,glfwGetTime());
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  if (frame_ended > 0) {
    double poll = env->wnd->poll_seconds, between = frame_started - frame_ended - poll;
    frame_sum[4] += poll;
    frame_sum[5] += between;
  }
  if (frame_previous_start > 0 && frame_started > frame_previous_start) {
    double took = (frame_started - frame_previous_start) * 1000;
    if (frame_shortest == 0 || took < frame_shortest) frame_shortest = took;
    if (took > frame_longest) frame_longest = took;
    hitch_frame_check(took, env->wnd->poll_seconds * 1000);
    if (frame_whole > 0 && took > frame_whole * 1.5) frame_late++;
    if (frame_whole > 0) frame_spread[took < frame_whole * .5 ? 0 : took < frame_whole * .9 ? 1 : took <= frame_whole * 1.1 ? 2 : took <= frame_whole * 1.5 ? 3 : 4]++;
  }
  frame_previous_start = frame_started;
  if (frame_started - frame_window_started >= 2 && frame_window_count > 0) {
    for (int i = 0; i < 10; i++) {
      frame_cost[i] = frame_sum[i] * 1000 / frame_window_count;
      frame_sum[i] = 0;
    }
    frame_whole = (frame_started - frame_window_started) * 1000 / frame_window_count;
    frame_bottleneck = judge_bottleneck(env);
    frame_shortest_shown = frame_shortest;frame_longest_shown = frame_longest;frame_late_shown = frame_late;
    frame_shortest = frame_longest = 0;frame_late = 0;
    for (int i = 0; i < 5; i++) { frame_spread_shown[i] = frame_spread[i];frame_spread[i] = 0; }
    if (frame_readout_shown) {
      FILE* log = fopen("app/res/user/perf_readout.txt", "a");
      if (log) {
        fprintf(log, "%s window %dx%d scene %dx%d vsync %d copy %d direct %d | frame %.3f ms (%.0f FPS) = build %.3f wait %.3f draw %.3f present %.3f events %.3f rest %.3f | wait = fence %.3f acquire %.3f, present = submit %.3f show %.3f | snake parts %d | frames %d shortest %.3f longest %.3f late %d | playing %d | spread %d %d %d %d %d | present %d raw time %d\n",
                env->config.fullscreen ? "fullscreen" : "windowed", ctx->size[0], ctx->size[1], usr->r ? usr->r->size[0] : 0, usr->r ? usr->r->size[1] : 0,
                (int)env->config.vsync, (int)(vlither_window_copy && renderer_window_copy_supported(ctx)), (int)(usr->r && usr->r->scene_direct), frame_whole, 1000 / frame_whole, frame_cost[0], frame_cost[1], frame_cost[2], frame_cost[3], frame_cost[4], frame_cost[5],
                frame_cost[6], frame_cost[7], frame_cost[8], frame_cost[9],
                usr->r && usr->r->bpr ? usr->r->bpr->num_instances : 0,
                frame_window_count, frame_shortest_shown, frame_longest_shown, frame_late_shown,
                (int)(usr->gdata.curr_screen == PLAYING && usr->gdata.conn == CONNECTED),
                frame_spread_shown[0], frame_spread_shown[1], frame_spread_shown[2], frame_spread_shown[3], frame_spread_shown[4],
                tcontext_vsync_present, vlither_vsync_raw_time);
        fclose(log);
      }
    }
    frame_window_started = frame_started;
    frame_window_count = 0;
  }
  if (frame_window_started == 0) frame_window_started = frame_started;
  frame_window_count++;
  game_data* gdata = &usr->gdata;
  // A game's average FPS is measured while the player's snake is alive.
  performance_tick(gdata->curr_screen == PLAYING && gdata->conn == CONNECTED && gdata->data.follow_view, frame_started, frame_bottleneck);

  uint64_t stage_at=mg_millis();
  if (!game_showcase_active()&&!settings_benchmark_active()) ui_social_poll(env);
  leave_profile_stage("social poll",stage_at);stage_at=mg_millis();
  debug_stats_tick(env);
  leave_profile_stage("debug stats",stage_at);stage_at=mg_millis();
  // Pictures queued while the last frame was drawn go to the GPU before this one.
  picture_atlas_flush(env);
  leave_profile_stage("picture upload",stage_at);stage_at=mg_millis();
  clip_player_flush(env);
  leave_profile_stage("clip player upload",stage_at);stage_at=mg_millis();

  if (usr->viewport_widget.resize_pending) {
    ui_viewport_resize(env);
    usr->viewport_widget.resize_pending = false;
  }

  imgui_prerender();
#ifdef _WIN32
  windows_cursor_update(env->wnd->handle,usr->usrs.custom_cursor_color,usr->usrs.cursor_color,usr->usrs.use_custom_cursor,usr->usrs.custom_cursor_kind,usr->usrs.custom_cursor_size,usr->usrs.custom_cursor_hot_x,usr->usrs.custom_cursor_hot_y,usr->usrs.custom_cursor_revision);
#endif
  // F10, for community admins in testing mode only: the new render method (scene copied
  // onto the window) against the old one (window cleared, scene drawn on it as a picture).
  // Everyone else always gets the old one.
  bool testing_mode = ui_social_testing_mode();
  if (!game_showcase_active() && testing_mode && igIsKeyPressed_Bool(ImGuiKey_F10, false)) window_copy_wanted = !window_copy_wanted;
  vlither_window_copy = testing_mode && window_copy_wanted;
  vlither_disabled_cursor_red=false;
  // render begin
  ImGuiStyle* style = igGetStyle();
  static ImVec4 base_backgrounds[3];static bool backgrounds_saved;
  // A layout picked on the title screen changes the window design from the next frame on; its backgrounds are
  // the ones a custom menu colour then replaces.
  static int applied_layout=LAYOUT_SOCIAL;
  if(applied_layout!=usr->usrs.layout_style){applied_layout=usr->usrs.layout_style;imgui_apply_layout(applied_layout);backgrounds_saved=false;}
  const int background_slots[3]={ImGuiCol_WindowBg,ImGuiCol_ChildBg,ImGuiCol_PopupBg};
  if(!backgrounds_saved){for(int i=0;i<3;i++)base_backgrounds[i]=style->Colors[background_slots[i]];backgrounds_saved=true;}
  for(int i=0;i<3;i++)style->Colors[background_slots[i]]=usr->usrs.custom_menu_background?(ImVec4){usr->usrs.menu_background[0],usr->usrs.menu_background[1],usr->usrs.menu_background[2],base_backgrounds[i].w}:base_backgrounds[i];
  leave_profile_stage("prerender / cursor / layout",stage_at);stage_at=mg_millis();
  ui_viewport(env);
  leave_profile_stage("viewport",stage_at);

  igSetNextWindowPos(igGetMainViewport()->Pos, ImGuiCond_None, (ImVec2){});
  igSetNextWindowSize(igGetMainViewport()->Size, ImGuiCond_None);
  bool themed_screen=usr->gdata.curr_screen==SETTINGS||usr->gdata.curr_screen==SKIN_EDITOR||usr->gdata.curr_screen==SKIN_REPOSITORY||usr->gdata.curr_screen==COMMUNITY_BOARDS;
  ImGuiStyle screen_style;if(themed_screen)screen_style=ui_social_theme_begin();
  igPushStyleVar_Float(ImGuiStyleVar_WindowBorderSize, 0);
  igBegin("##fullscreen_holder", NULL,
          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoTitleBar |
              ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
              ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
              (usr->gdata.curr_screen==PLAYING ? ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus : 0));
  igPopStyleVar(1);
  if(themed_screen)ui_social_theme_background();
  // The settings' preview keeps a little world in the game's place: put away once the settings are left.
  if (!ui_game_layout_editor_active() && usr->gdata.curr_screen != SETTINGS && usr->gdata.curr_screen != SKIN_EDITOR) setting_preview_close(env);
  // VLITHER_CONNECT_TEST=<address>: a test without the player. Two seconds after the menu shows, the game
  // connects to that game server as Play would; it ends itself a while after, the connection log telling the rest.
  {
    static int test_state;
    static double test_at;
    const char* test_server = getenv("VLITHER_CONNECT_TEST");
    if (test_server && test_server[0]) {
      double clock = (double)mg_millis() / 1000.0;
      if (test_state == 0) { test_state = 1; test_at = clock; }
      else if (test_state == 1 && clock - test_at > 2 && usr->gdata.curr_screen == TITLE_SCREEN) {
        test_state = 2; test_at = clock;
        snprintf(usr->usrs.ipv4, sizeof(usr->usrs.ipv4), "%s", test_server);
        server_log("test: Play on %s", test_server);
        // VLITHER_CONNECT_V6=1: over IPv6 from the first attempt.
        if (getenv("VLITHER_CONNECT_V6")) game_loop_prefer_v6(test_server);
        usr->gdata.conn = CONNECTING;
        usr->gdata.curr_screen = PLAYING;
        glfwSetTime(0);
        server_connect(env);
      } else if (test_state == 2 && (clock - test_at > 25 || (usr->gdata.conn == CONNECTED && clock - test_at > 12))) {
        server_log("test: over, %s", usr->gdata.conn == CONNECTED ? "in the game" : usr->gdata.conn == CONNECTING ? "still connecting" : "back at the menu");
        env->config.running = false;
      }
    }
  }
  if(usr->gdata.curr_screen==PLAYING&&usr->gdata.conn==CONNECTED&&!game_showcase_active())ui_skin_editor_remember_used(env);
  // In immediate mode a queued GPU frame can block the CPU. Wait before
  // sampling gameplay so the camera pose does not age behind that fence.
  bool early_fence = gdata->curr_screen == PLAYING &&
                     (gdata->conn == CONNECTED || game_singleplayer_active()) &&
                     ctx->present_mode == (int)VK_PRESENT_MODE_IMMEDIATE_KHR;
  if (early_fence) {
    uint64_t fence_at = mg_millis();
    tcontext_wait_frame(ctx);
    leave_profile_stage("GPU fence", fence_at);
  }
  uint64_t screen_at=mg_millis();int screen_before=usr->gdata.curr_screen;
  switch (usr->gdata.curr_screen) {
    case TITLE_SCREEN:
      ui_title_screen(env);
      break;
    case SKIN_EDITOR:
      ui_skin_editor(env);
      break;
    case PLAYING:
      game_loop(env);
      break;
    case SETTINGS:
      if (!ui_game_layout_editor_active()) ui_settings(env);
      break;
    case SKIN_REPOSITORY:
      ui_social_skin_repository(env);
      break;
    case COMMUNITY_BOARDS:
      ui_community_boards(env);
      break;
  }
  leave_profile_stage(screen_before==TITLE_SCREEN?"title screen":"game/UI screen",screen_at);
  igEnd();
  if(themed_screen)ui_social_theme_end(screen_style);
  // render end

  // Hide UI (in a game): no Social buttons or windows, no toasts.
  bool ui_hidden = game_showcase_active() || (gdata->curr_screen == PLAYING && gdata->conn == CONNECTED && usr->usrs.hide_ui_hotkey.active);
  if (!ui_hidden && (gdata->curr_screen == TITLE_SCREEN || gdata->curr_screen == PLAYING || gdata->curr_screen == COMMUNITY_BOARDS)) {uint64_t at=mg_millis();ui_social_entry(env);leave_profile_stage("social UI",at);}
  else if (!ui_hidden) ui_social_music_overlay(env);
  ui_game_layout_editor(env);
  uint64_t post_ui_at = mg_millis();
  // A Clip Repository clip's window (opened from the Repository, a chat or My Clips), over the rest.
  if (!ui_hidden) { ui_clip_window(env); ui_social_front_after_clips(); }
  ui_update(env);
  if (!ui_hidden) ui_social_render_toasts();
  leave_profile_stage("clip windows / UI update", post_ui_at);
  if (!game_showcase_active()&&!settings_benchmark_active()){uint64_t at=mg_millis();killcam_update(env);leave_profile_stage("Kill Cam update",at);}
  // Global modal ownership: keep rendering/closing the recording prompt across screen changes.
  // Run after other post-game windows so it can wait until their modal has closed.
  stage_at=mg_millis();
  ai_training_prompt(env);
  leave_profile_stage("AI training prompt",stage_at);stage_at=mg_millis();
  // F9: a readout of what a frame costs, to check performance changes against. Open to
  // everyone, unannounced. While it is up it is also written to perf_readout.txt, a file
  // that starts empty with each run of the game (tinit).
  {
    static bool shown;
    if (!game_showcase_active() && igIsKeyPressed_Bool(ImGuiKey_F9, false)) shown = !shown;
    frame_readout_shown = shown;
    // While it is up, F7 cycles how frames are presented (queue, newest
    // frame, queue with late frames shown at once).
    // Each press is announced in large letters in the middle of the screen for three seconds.
    static double announced = -10;
    if (!game_showcase_active() && shown && igIsKeyPressed_Bool(ImGuiKey_F7, false)) { tcontext_vsync_present = (tcontext_vsync_present + 1) % 3;twindow_request_refresh(env->wnd);announced = igGetTime(); }
    // The frame-time readout always uses the wall clock.
    if (igGetTime() - announced < 3 && igGetTime() >= announced) {
      char lines[2][96];
      snprintf(lines[0], sizeof(lines[0]), "DEBUG: VSYNC MODE: %s", tcontext_vsync_present == 1 ? "B (NEWEST FRAME, NORMAL)" : tcontext_vsync_present == 2 ? "C (QUEUE, LATE FRAMES AT ONCE)" : "A (QUEUE, OLD)");
      snprintf(lines[1], sizeof(lines[1]), "FRAME TIME: %s", "MEASURED");
      ImFont* bold = usr->imgui_data.regular_font_bold[FONT_SIZE_LARGE];
      if (!bold) bold = igGetFont();
      ImGuiViewport* viewport = igGetMainViewport();ImDrawList* draw = igGetForegroundDrawList_ViewportPtr(viewport);
      const float sizes[2] = {56, 34};
      float y = viewport->Pos.y + viewport->Size.y * .5f - 60;
      for (int i = 0; i < 2; i++) {
        ImVec2 size;ImFont_CalcTextSizeA(&size, bold, sizes[i], FLT_MAX, 0, lines[i], NULL, NULL);
        ImVec2 at = {roundf(viewport->Pos.x + (viewport->Size.x - size.x) * .5f), roundf(y)};
        ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 18, at.y - 6}, (ImVec2){at.x + size.x + 18, at.y + size.y + 6}, 0xd0000000, 8, 0);
        ImDrawList_AddText_FontPtr(draw, bold, sizes[i], at, i ? 0xffffffff : 0xff40c8ff, lines[i], NULL, 0, NULL);
        y += size.y + 18;
      }
    }
    if (shown) {
      ImGuiIO* io = igGetIO_Nil();
      char text[520];
      // The scene size is what Resolution scale really gives; the four times add up to
      // nearly the whole frame. "wait" and "present" are the GPU's and the screen's share.
      snprintf(text, sizeof(text), "%.3f ms  %.0f FPS  |  UI vertices %d  |  snake parts %d%s%s\nwindow %dx%d  scene %dx%d  |  build %.3f  wait %.3f  draw %.3f  present %.3f  |  events %.3f  rest %.3f ms\nF7 VSync present: %s  |  Frame time: %s  |  shortest %.2f  longest %.2f ms",
               frame_whole, frame_whole > 0 ? 1000 / frame_whole : 0, io->MetricsRenderVertices, usr->r && usr->r->bpr ? usr->r->bpr->num_instances : 0,
               testing_mode ? "  |  F10 render method: " : "", !testing_mode ? "" : vlither_window_copy && renderer_window_copy_supported(ctx) ? "new (copy)" : "old (picture)",
               ctx->size[0], ctx->size[1], usr->r ? usr->r->size[0] : 0, usr->r ? usr->r->size[1] : 0,
               frame_cost[0], frame_cost[1], frame_cost[2], frame_cost[3], frame_cost[4], frame_cost[5],
               tcontext_vsync_present == 1 ? "B newest frame, one per refresh (normal)" : tcontext_vsync_present == 2 ? "C queue, late frames at once" : "A queue (old)",
               "measured", frame_shortest_shown, frame_longest_shown);
      ImVec2 size;
      igCalcTextSize(&size, text, NULL, false, -1);
      ImDrawList* draw = igGetForegroundDrawList_ViewportPtr(igGetMainViewport());
      ImVec2 at = {8, igGetMainViewport()->Size.y - size.y - 10};
      ImDrawList_AddRectFilled(draw, (ImVec2){at.x - 4, at.y - 3}, (ImVec2){at.x + size.x + 4, at.y + size.y + 3}, 0xc0000000, 3, 0);
      ImDrawList_AddText_Vec2(draw, at, 0xff80ff80, text, NULL);
    }
  }
  // A running tour (ui/tour.c), over everything.
  tour_frame_end(usr->imgui_data.regular_font[usr->usrs.ui_font_size], usr->imgui_data.regular_font_bold[usr->usrs.ui_font_size]);
  igGetIO_Nil()->MouseDrawCursor=false;
#ifndef __ANDROID__
  if(igGetMouseCursor()==ImGuiMouseCursor_NotAllowed)glfwSetInputMode(env->wnd->handle,GLFW_CURSOR,GLFW_CURSOR_HIDDEN);
  if(igGetMouseCursor()==ImGuiMouseCursor_NotAllowed){ImVec2 mouse;igGetMousePos(&mouse);float radius=fminf(12,fmaxf(8,usr->usrs.cursor_size*.2f));ImVec2 center={mouse.x+radius,mouse.y+radius};ImU32 color=igColorConvertFloat4ToU32(vlither_disabled_cursor_red?(ImVec4){1,.25f,.25f,1}:(ImVec4){.65f,.65f,.65f,1});ImDrawList* draw=igGetForegroundDrawList_ViewportPtr(igGetMainViewport());ImDrawList_AddCircle(draw,center,radius,color,32,2);float diagonal=radius*.7f;ImDrawList_AddLine(draw,(ImVec2){center.x-diagonal,center.y+diagonal},(ImVec2){center.x+diagonal,center.y-diagonal},color,2);}
#endif

  // The Streamers window's player: hidden and stopped once nothing shows it.
  leave_profile_stage("F9 readout / cursor",stage_at);stage_at=mg_millis();
  stream_player_frame();
  leave_profile_stage("stream player",stage_at);stage_at=mg_millis();
#ifndef __ANDROID__
  bool fps_probe = settings_fps_prepare(env, frame_clock(),
      !game_showcase_active() && !ui_game_layout_editor_active());
#endif
  ui_social_closing_draw();
  igRender();
  leave_profile_stage("UI render",stage_at);
  double built = frame_clock();
  uint64_t gpu_at=mg_millis();bool begun = tcontext_begin(ctx, early_fence);leave_profile_stage("GPU fence / acquire",gpu_at);
  double waited = frame_clock();gpu_at=mg_millis();
  if (begun) {
    vec4 background={0.086f,0.109f,0.133f,1};
    if(usr->usrs.custom_menu_background&&(gdata->curr_screen!=PLAYING||gdata->conn!=CONNECTED))for(int i=0;i<3;i++)background[i]=usr->usrs.menu_background[i];
    if(usr->usrs.custom_game_background&&gdata->curr_screen==PLAYING&&gdata->conn==CONNECTED)for(int i=0;i<3;i++)background[i]=usr->usrs.game_background[i];
    bool private_skin=usr->r->recording_skin;
    renderer_recording_pass(usr->r,private_skin);
    settings_benchmark_gpu_begin(env);
    // Nothing in the scene (the menus): the window is just cleared to its colour, see renderer.h.
    bool draw_scene = usr->r->scene_shown || private_skin, direct = usr->r->scene_direct;
#ifndef __ANDROID__
    if (fps_probe) {
      usr->r->scene_was_empty = true;
      settings_fps_render(env, background);
    } else
#endif
    {
    usr->r->scene_was_empty = renderer_scene_empty(usr->r);
    if((draw_scene&&!direct)||usr->r->scene_image_wanted)renderer_render(usr->r, ctx, background);
    else if(direct)renderer_direct_prepare(usr->r, ctx);
    }
    settings_benchmark_gpu_end(env);
    // old render method: the window was always cleared, and the scene drawn on it by the
    // interface as a blended picture (ui_viewport).
    // tcontext_clear(ctx, (vec4){0, 0, 0, 1.0f});
    if (direct) {
      tcontext_clear(ctx, background);
      renderer_render_direct(usr->r, ctx);
    } else if (draw_scene && vlither_window_copy && renderer_window_copy_supported(ctx)) {
      renderer_copy_to_window(usr->r, ctx);
      tcontext_continue(ctx);
    } else if (draw_scene) {
      tcontext_clear(ctx, (vec4){0, 0, 0, 1.0f});
    } else {
      tcontext_clear(ctx, background);
    }
    bool private_identity = imgui_recording_identity_pending();
    imgui_recording_identity_show(true);
    imgui_render(ctx->frames[ctx->current_frame].cmd);
    // The crosshair and the Assist laser close the frame. With Record Crosshair or
    // Record Laser off, a recorded game draws that one after the recorder's copy.
    bool crosshair=igGetMouseCursor()!=ImGuiMouseCursor_NotAllowed,late_crosshair=killcam_keeps_out_crosshair();
    float laser_from[2],laser_to[2],laser_thickness;unsigned laser_color;bool laser=ui_overlay_take_laser(laser_from,laser_to,&laser_color,&laser_thickness);
#ifdef __ANDROID__
    if (igIsPopupOpen_Str(NULL, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) crosshair = laser = false;
#endif
    if(crosshair&&!late_crosshair)renderer_render_cursor(usr->r, ctx);
    // So do the recording controls and the LIVE mark, which are never part of a recording.
    if(laser)imgui_late_line(laser_from,laser_to,laser_color,laser_thickness);
    bool late_ui=imgui_late_pending();
    if(private_identity||private_skin||late_ui||(crosshair&&late_crosshair))tcontext_capture_point(ctx);
    if(private_identity||private_skin) {
      // Capture the alias pass, then redraw the untouched scene and live UI for the player.
      // End the resumed load pass before restarting the window render pass.
      vkCmdEndRenderPass(ctx->frames[ctx->current_frame].cmd);
      if(private_skin){
        // The capture scene has already been sampled by ImGui or copied to
        // the window. Finish those reads and the first depth pass before the
        // live scene clears and reuses the same off-screen attachments.
        VkMemoryBarrier replay={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
          .srcAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
          .dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
        vkCmdPipelineBarrier(ctx->frames[ctx->current_frame].cmd,
          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
          VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,0,1,&replay,0,NULL,0,NULL);
        renderer_recording_pass(usr->r,false);if(!direct)renderer_render(usr->r,ctx,background);
      }
      // Direct: no picture to draw again, the live scene goes straight onto the window once more.
      if(direct) {
        tcontext_clear(ctx, background); renderer_render_direct(usr->r, ctx);
      } else if(vlither_window_copy && renderer_window_copy_supported(ctx)) {
        renderer_copy_to_window(usr->r, ctx); tcontext_continue(ctx);
      } else tcontext_clear(ctx, (vec4){0,0,0,1});
      imgui_recording_identity_show(false);
      imgui_render(ctx->frames[ctx->current_frame].cmd);
      if(crosshair&&!late_crosshair)renderer_render_cursor(usr->r, ctx);
    }
    if(late_ui)imgui_render_late(ctx->frames[ctx->current_frame].cmd);
    if(crosshair&&late_crosshair)renderer_render_cursor(usr->r, ctx);
    double drawn = frame_clock();
    tcontext_end(ctx);
#ifdef _WIN32
    motion_set_display_step(vsync_motion_step_ms(env, true));
#endif
    leave_profile_stage("GPU draw / present",gpu_at);
    double early_wait = early_fence ? ctx->fence_seconds : 0;
    const double stages[4] = {built - frame_started - early_wait, waited - built + early_wait, drawn - waited, frame_clock() - drawn};
    for (int i = 0; i < 4; i++) frame_sum[i] += stages[i];
    // The blocking calls inside "wait" and "present", as the log splits them.
    frame_sum[6] += ctx->fence_seconds;
    frame_sum[7] += ctx->acquire_seconds;
    frame_sum[8] += ctx->submit_seconds;
    frame_sum[9] += ctx->present_seconds;
  }
#ifdef _WIN32
  if (!begun) motion_set_display_step(vsync_motion_step_ms(env, false));
#endif
#ifdef __ANDROID__
  bool playing = begun && !game_showcase_active() && !settings_benchmark_active() &&
                 gdata->curr_screen == PLAYING &&
                 (gdata->conn == CONNECTED || game_singleplayer_active());
  ui_viewport_sample_gpu(env, frame_elapsed, playing ? ctx->fence_seconds : 0, playing);
#endif
  renderer_clear_instances(usr->r);
  frame_ended = frame_clock();
  menu_frame_cap(env);
}

void tresize(tenv* env) { ui_viewport_resize(env); }

// TDEF_ENTRY, with the updater around it: a staged update is installed before
// anything else starts, and "Update Now" installs after everything has shut down.
int main(int argc, char** argv) {
  // Opened by the player, this process is the launcher: it checks the hardware,
  // starts the game as a second process and watches it for crashes.
  file_layout_prepare();
  int launcher_code = 0;
  if (!launcher_run(argc, argv, &launcher_code)) return launcher_code;
  updater_startup();
  int code = tentry(argc, argv, sizeof(tuser_data));
  updater_finish();
  // A restart asked for from inside the game (another graphics card was chosen).
  return launcher_exit_code(code);
}
