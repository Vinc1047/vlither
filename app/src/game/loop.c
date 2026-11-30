#include "hotkey_binding.h"
#include "loop.h"
#include "skin_colors.h"

#include "../network/server.h"
#include "../network/callback.h"
#include "../user.h"
#include "input.h"
#include "oef.h"
#include "redraw.h"
#include "ui_overlay.h"
#include "../localization.h"
#include "../network/server_list.h"
#include "settings_presets.h"
#include "ai_training.h"
#include "leave_profile.h"
#include "../ui/setting_preview.h"
#include "../ui/social_ui.h"
#include "../ui/viewport.h"
#include "../ui/pepe_run.h"

#include "singleplayer_world.inc"
bool game_singleplayer_active(void){return practice;}
void game_singleplayer_stop(tenv* env){(void)env;practice_pause();}
void game_singleplayer_destroy(void){practice_discard();}
void game_singleplayer_start(tenv* env,int bots,int smartness){
 sp_env=env;practice_count=GLM_MAX(1,GLM_MIN(515,bots));practice_smartness=GLM_MAX(0,GLM_MIN(2,smartness));practice_boosting=false;
 env->usr->usrs.hide_ui_hotkey.active=false;env->usr->usrs.hotkeys[HOTKEY_HUD].active=true;
 server_set_incognito(false);practice_resume();env->usr->gdata.curr_screen=PLAYING;glfwSetTime(0);
}
static void play_incognito_status(tenv* env){if(!server_incognito())return;int stage=server_incognito_view_stage();const char* key=stage==1?"TEXT_INCOGNITO_VIEW_BIG":stage==2?"TEXT_INCOGNITO_VIEW_FAKE":"TEXT_INCOGNITO_VIEW_NORMAL";const char* text=LocalizeText(key);ImVec2 size;igCalcTextSize(&size,text,NULL,false,-1);ImDrawList_AddText_Vec2(igGetForegroundDrawList_ViewportPtr(igGetMainViewport()),(ImVec2){(env->ctx->size[0]-size.x)*.5f,igGetFontSize()+12},0xff85e0a0,text,NULL);}
// The Android client's joystick and buttons come first, so they stay with Hide UI on too.
static void game_draw_overlay(tenv* env){user_settings* usrs=&env->usr->usrs;{snake* own=get_snake(&env->usr->gdata,env->usr->gdata.data.snake_id);touch_controls_frame(env,own&&!own->dead);}if(usrs->hide_ui_hotkey.active&&usrs->hide_ui_hotkey.mode==HIDE_UI_PARTLY){ui_overlay_laser(env);ui_overlay_minimap_only(env);}else if(usrs->hide_ui_hotkey.active){ui_overlay_laser(env);env->usr->r->global.minimap_opacity=0;}else ui_overlay(env);play_incognito_status(env);}
static void singleplayer_loop(tenv* env){
 game_data* g=&env->usr->gdata;user_settings* u=&env->usr->usrs;
 if(!env->config.running){practice_pause();return;}
 time_step(env);input(env);
 practice_boosting=!ui_social_game_keyboard_captured()&&hotkey_binding_boost(u);
 practice_step();oef(env);practice_after_step();redraw(env);game_draw_overlay(env);
 bool quit=u->hotkeys[HOTKEY_QUIT].active||(u->quit_mc&&tmouse_button_pressed(env->ms,GLFW_MOUSE_BUTTON_MIDDLE));
 bool restart=u->hotkeys[HOTKEY_RESTART].active||(!ui_social_game_keyboard_captured()&&(hotkey_binding_pressed(env,u->hotkeys[HOTKEY_RESTART].key)||(u->restart_rc&&tmouse_button_pressed(env->ms,GLFW_MOUSE_BUTTON_RIGHT))));
 if(restart){practice_spawn(0);practice_death_remaining=0;g->data.dead=false;g->closed=false;g->data.kills=0;g->data.tick_time_sec=0;glfwSetTime(0);}
 else if(quit||g->closed){practice_pause();g->curr_screen=TITLE_SCREEN;env->usr->r->global.minimap_opacity=0;}
}

// Connecting: which attempt this is (0 while not connecting), and whether the player called it off.
static int attempt;
// Pepe Run was on the connecting screen: once the connecting ends, its run is kept for next time.
static bool pepe_run_shown;
// Pepe Run with the game behind it (user, 2026-11-03). Connected while a run was going on: the prompt
// ("Connected to Server! Bot Enabled", Enter Server or Continue Playing), the run paused under it. Playing on:
// the bot plays the game (game_data.minigame_bot), a live preview of it at the bottom of the screen; Play
// Slither.io (or a click on the preview) keeps the run and enters. A bot that dies, or loses its connection,
// joins again by itself.
enum { RUNNER_OFF, RUNNER_PROMPT, RUNNER_BACKGROUND };
static int runner_mode;
static int runner_bot_score, runner_bot_last;
static bool runner_bot_died;
static int runner_own_score(game_data* g) {
  snake* me = get_snake(g, g->data.snake_id);
  if (!me) return 0;
  int sct = me->sct + me->rsc;
  if (sct < 0 || sct >= (int)tdarray_length(g->data.fpsls) || sct >= (int)tdarray_length(g->data.fmlts)) return 0;
  return (int)floorf((g->data.fpsls[sct] + me->fam / g->data.fmlts[sct] - 1) * 15 - 5);
}
// Back to the game itself: the run is kept to Continue, the bot hands the snake over.
static void runner_enter(tenv* env) {
  runner_mode = RUNNER_OFF;
  env->usr->gdata.minigame_bot = false;
  redraw_camera_offset_y = 0;
  pepe_run_hide();
  pepe_run_shown = false;
}
// The whole screen (ui/pepe_run.c): the run, what the bot is doing, the buttons and the preview of the game.
static void runner_screen(tenv* env, bool live) {
  game_data* g = &env->usr->gdata;
  if (live) { runner_bot_score = runner_own_score(g); if (runner_bot_score > 0) runner_bot_last = runner_bot_score; }
  pepe_run_screen_info info = {.prompt = runner_mode == RUNNER_PROMPT, .live = live, .bot_died = runner_bot_died, .score = runner_bot_score, .last_score = runner_bot_last, .rank = g->data.rank, .players = g->data.slither_count};
  int chosen = pepe_run_screen(env, &info, &redraw_camera_offset_y);
  if (chosen == PEPE_RUN_ENTER) runner_enter(env);
  else if (chosen == PEPE_RUN_KEEP_PLAYING) { runner_mode = RUNNER_BACKGROUND; pepe_run_set_paused(false); }
}
static bool cancelled;
// Which of the server's two addresses the attempt under way goes to, and the server (its IPv4 address)
// that last let the player in over IPv6: that one is tried over IPv6 first the next time.
static bool using_v6;
static char v6_server[MAX_IPV4_LEN + 1];
static struct { bool active, vsync; unsigned first_server; user_settings kept; int return_screen; } showcase;
bool game_showcase_active(void) { return showcase.active; }
static void showcase_connect(tenv* env) {
  user_settings* usrs = &env->usr->usrs;
  if (!server_list_pick(showcase.first_server + (unsigned)(attempt - 1), usrs->ipv4, sizeof(usrs->ipv4)))
    snprintf(usrs->ipv4, sizeof(usrs->ipv4), "%s", showcase.kept.ipv4);
  game_data_reset(env);
  env->usr->gdata.closed = env->usr->gdata.restart_req = false;
  env->usr->gdata.conn = CONNECTING;
  glfwSetTime(0);
  server_connect(env);
}
static void showcase_begin(tenv* env);
void game_showcase_start(tenv* env, int preset) {
  if (showcase.active) return;
  setting_preview_close(env);
  showcase.kept = env->usr->usrs;
  showcase.vsync = env->config.vsync;
  if (!settings_preset_preview(preset, &env->usr->usrs)) {
    ui_social_notify(LocalizeText("TEXT_PRESET_LOAD_FAILED"), true); return;
  }
  showcase.return_screen = SETTINGS;
  showcase_begin(env);
}
// The same preview for a config shared in a chat (social_ui.c config cards): nothing is saved, and the player goes
// back to the screen they were on.
void game_showcase_start_shared(tenv* env, const struct user_settings* shared) {
  if (showcase.active || !shared) return;
  setting_preview_close(env);
  showcase.kept = env->usr->usrs;
  showcase.vsync = env->config.vsync;
  settings_preset_from_shared(shared, &showcase.kept, &env->usr->usrs);
  showcase.return_screen = env->usr->gdata.curr_screen == PLAYING ? TITLE_SCREEN : (int)env->usr->gdata.curr_screen;
  showcase_begin(env);
}
static void showcase_begin(tenv* env) {
  showcase.active = true; showcase.first_server = (unsigned)rand();
  user_settings* usrs = &env->usr->usrs;
  usrs->disable_zoom = usrs->instant_restart = usrs->kill_cam = false;
  usrs->quit_mc = usrs->restart_rc = false;
  usrs->hotkeys[HOTKEY_QUIT].active = usrs->hotkeys[HOTKEY_RESTART].active = false;
  usrs->hotkeys[HOTKEY_BOT].active = true;
  usrs->hide_ui_hotkey.active = false;
  env->config.vsync = usrs->vsync;
  twindow_request_refresh(env->wnd);
  ui_viewport_request_resize(env);
  env->usr->gdata.data.ms_zoom = DEFAULT_ZOOM;
  attempt = 1; cancelled = false; using_v6 = false;
  env->usr->gdata.curr_screen = PLAYING;
  showcase_connect(env);
}
void game_showcase_exit(tenv* env) {
  if (!showcase.active) return;
  game_data* gdata = &env->usr->gdata;
  if (gdata->connection) gdata->connection->is_closing = true;
  gdata->connection = NULL;
  // Settings does not pump the game socket. Close it now so the preview snake
  // leaves immediately instead of remaining connected until the next game.
  server_poll(env);
  game_data_reset(env);
  env->usr->usrs = showcase.kept;
  env->config.vsync = showcase.vsync;
  twindow_request_refresh(env->wnd);
  ui_viewport_request_resize(env);
  gdata->closed = gdata->restart_req = false;
  gdata->conn = DISCONNECTED; gdata->curr_screen = showcase.return_screen;
  showcase.active = false; attempt = 0; cancelled = false;
  env->usr->r->global.bg_opacity = env->usr->r->global.bd_opacity = env->usr->r->global.minimap_opacity = 0;
}
static void showcase_exit_button(tenv* env) {
  if (!showcase.active) return;
  float width = fminf(320, env->ctx->size[0] - 32);
  igSetCursorPos((ImVec2){(env->ctx->size[0] - width) * .5f, env->ctx->size[1] * .75f});
  igPushStyleColor_Vec4(ImGuiCol_Button, (ImVec4){.38f,.1f,.12f,.96f});
  ImFont* font = env->usr->imgui_data.regular_font_bold[FONT_SIZE_LARGE];
  if (font) igPushFont(font, 30);
  bool exit = igButton(LocalizeLabel("TEXT_SHOWCASE_EXIT"), (ImVec2){width,72});
  if (font) igPopFont();
  igPopStyleColor(1);
  if (igIsItemHovered(0)) igSetMouseCursor(ImGuiMouseCursor_Arrow);
  if (exit) game_showcase_exit(env);
}

// For the connect test: the server is tried over IPv6 first, as one that needed it the last time is.
void game_loop_prefer_v6(const char* server) { snprintf(v6_server, sizeof(v6_server), "%s", server); }

void game_loop(tenv* env) {
  tuser_data* usr = env->usr;
  tcontext* ctx = env->ctx;
  game_data* gdata = &usr->gdata;
  user_settings* usrs = &usr->usrs;

  if(practice){singleplayer_loop(env);return;}
  if (showcase.active && (!env->config.running || hotkey_binding_pressed(env, GLFW_KEY_ESCAPE))) {
    game_showcase_exit(env); return;
  }

  if (!env->config.running) gdata->conn = DISCONNECTED;
  // Pepe Run's global boards and results go through the social code.
  pepe_run_set_hooks(ui_social_pepe_board, ui_social_pepe_report);
  ui_social_pepe_tuning_poll();
  ui_social_pepe_sync_poll();
  ui_social_account_prefs_poll();
  pepe_run_set_theme(ui_social_theme_begin, ui_social_theme_end);
  if (runner_mode != RUNNER_OFF && (gdata->conn == DISCONNECTED || !env->config.running || showcase.active)) { runner_mode = RUNNER_OFF; gdata->minigame_bot = false; redraw_camera_offset_y = 0; }
  if (pepe_run_shown && runner_mode == RUNNER_OFF && (gdata->conn != CONNECTING || !env->config.running)) { pepe_run_shown = false; pepe_run_hide(); }

  switch (gdata->conn) {
    case CONNECTING: {
      usr->r->global.bg_opacity = 0;
      usr->r->global.bd_opacity = 0;
      usr->r->global.minimap_opacity = 0;

      // Keep retrying until Escape. Every address uses the same monotonic socket-attempt
      // gate in server.c: IPv4/IPv6 fallback cannot bypass the 3333 ms interval.
      char v6_address[80];
      bool has_v6 = server_ipv6_retry_ready() && server_list_ipv6(usrs->ipv4, v6_address, sizeof(v6_address));
      if (!attempt) {
        attempt = 1;
        cancelled = false;
        // Experimental Connection Flow: Play already opened the family that last let the player in.
        using_v6 = usrs->experimental_connect_flow && server_started_v6();
        // A cached/explicit IPv6 preference is queued, never opened immediately after Play's socket.
        if(!usrs->experimental_connect_flow&&has_v6&&!strcmp(v6_server,usrs->ipv4)){
          using_v6=true;attempt++;
          server_connect_to(env,v6_address);
        }
      }

      server_poll(env);
      if (showcase.active && gdata->conn == CONNECTING && (glfwGetTime() >= CONNECT_RETRY)) {
        if (attempt >= 3) {
          game_showcase_exit(env);
          ui_social_notify(LocalizeText("TEXT_SHOWCASE_FAILED"), true); return;
        }
        attempt++; showcase_connect(env);
      }
      if (gdata->conn == CONNECTED) {
        // Connected in the middle of a run: ask first (the bot keeps the snake alive meanwhile); joined again
        // behind a run that goes on: the bot plays on.
        if (!showcase.active && runner_mode == RUNNER_OFF && pepe_run_shown && pepe_run_playing()) { runner_mode = RUNNER_PROMPT; pepe_run_set_paused(true); }
        if (runner_mode != RUNNER_OFF) { gdata->minigame_bot = true; runner_bot_died = false; }
        if (!showcase.active && usrs->connect_last_v6 != server_started_v6()) {
          usrs->connect_last_v6 = server_started_v6();
          save_user_settings(usrs);
        }
        if (using_v6) snprintf(v6_server, sizeof(v6_server), "%s", usrs->ipv4);
        else if (!strcmp(v6_server, usrs->ipv4)) v6_server[0] = 0;
      }

      if (!cancelled && hotkey_binding_pressed(env, GLFW_KEY_ESCAPE)) {
        cancelled = true;
        strcpy(usrs->last_connection_status, "Disconnected intentionally");
        usrs->last_connection_intentional = true;
        if (gdata->connection) gdata->connection->is_closing = true;
        else gdata->closed = true;
      }
      // Both address families take turns only once the retry interval has elapsed.
      if (!showcase.active && !cancelled && gdata->conn == CONNECTING && (glfwGetTime() >= CONNECT_RETRY)) {
        attempt++;
        // Experimental Connection Flow: three attempts on the family that last worked, then three on
        // the other, and so on. Otherwise the two take turns every attempt.
        if (usrs->experimental_connect_flow) using_v6 = has_v6 && (((attempt - 1) / 3) % 2 == 0) == usrs->connect_last_v6;
        else using_v6 = has_v6 && !using_v6;
        gdata->closed = false;
        strcpy(usrs->last_connection_status, "Connecting");
        glfwSetTime(0);
        server_connect_to(env, using_v6 ? v6_address : usrs->ipv4);
      }

      vec2 loading_bar = {500, 12};
      igSetCursorPosX(ctx->size[0] * 0.5f - loading_bar[0] * 0.5f);
      igSetCursorPosY(ctx->size[1] * 0.5f - loading_bar[1] * 0.5f);

      igPushStyleColor_Vec4(ImGuiCol_PlotHistogram,
                            (ImVec4){0.168f, 0.668f, 0.375f, 1});
      igProgressBar(-glfwGetTime(), (ImVec2){loading_bar[0], loading_bar[1]},
                    NULL);
      igPopStyleColor(1);
      // From later attempts on: that it is
      // still trying, and how to stop.
      if (attempt > (has_v6 ? 2 : 1) && gdata->conn == CONNECTING) {
        char line[200];
        snprintf(line, sizeof(line), LocalizeText("TEXT_CONNECT_RETRYING"), attempt);
        ImVec2 size;
        igCalcTextSize(&size, line, NULL, false, -1);
        igSetCursorPosX(ctx->size[0] * 0.5f - size.x * 0.5f);
        igSetCursorPosY(ctx->size[1] * 0.5f + loading_bar[1] + 10);
        igTextColored((ImVec4){.8f, .84f, .88f, 1}, "%s", line);
        const char* stop = LocalizeText("TEXT_CONNECT_CANCEL_HINT");
        igCalcTextSize(&size, stop, NULL, false, -1);
        igSetCursorPosX(ctx->size[0] * 0.5f - size.x * 0.5f);
        igTextDisabled("%s", stop);
      }
      // From the first failed attempt on: Pepe Run above the loading bar (ui/pepe_run.c), to pass the time.
      if (runner_mode != RUNNER_OFF && gdata->conn == CONNECTING) runner_screen(env, false);
      // Only while the social server says Pepe Runner is on (pepe_run_available).
      else if (!showcase.active && attempt > 1 && gdata->conn == CONNECTING && pepe_run_available()) {
        ImVec2 window; igGetWindowPos(&window);
        float bar_top = window.y + ctx->size[1] * 0.5f - loading_bar[1] * 0.5f;
        // As wide as 1100, three tenths as tall; shorter when the screen above the bar has less room.
        float width = fminf(1100, ctx->size[0] - 40), height = fminf(fmaxf(225, width * .45f), bar_top - 34 - (window.y + 12));
        if (height >= 110) {
          float left = window.x + ctx->size[0] * 0.5f - width * 0.5f;
          // Across the whole width: Pepe keeps his place (left), the road behind him shows to his left.
          pepe_run_frame_from(env, (ImVec2){window.x + 10, bar_top - 34 - height}, (ImVec2){window.x + ctx->size[0] - 10, bar_top - 34}, left);
          pepe_run_shown = true;
        }
      }

      // A closed socket ends the connecting only when the player asked for that; otherwise the next
      // attempt follows when this one's time is up.
      if (gdata->closed && cancelled) {
        gdata->conn = DISCONNECTED;
        gdata->closed = false;
      }
      showcase_exit_button(env);
      break;
    }
    case CONNECTED:
      attempt = 0;
      time_step(env);
      ai_training_frame(env);
      input(env);
      ai_training_after_input(env);
      uint64_t leave_network_at=mg_millis();server_poll(env);leave_profile_stage("game network poll",leave_network_at);
      oef(env);
      server_apply_incognito_view(env);
      // A repository skin played on a server counts its player as one of its users (reported when the game is over).
      if (runner_mode == RUNNER_OFF && !showcase.active) ui_social_skin_in_game(env);
      if (runner_mode == RUNNER_OFF) redraw_camera_offset_y = 0;
      gdata->minigame_bot = runner_mode != RUNNER_OFF;
      redraw(env);
      if (runner_mode != RUNNER_OFF) runner_screen(env, true);
      else {
      // HUD, first press: no HUD or minimap (the overlay is what switches the minimap on).
      // Second press: the minimap and the top ten come back (and the names, in redraw); the third brings back the rest.
      // The Assist laser stays through all of them: it has its own hotkey.
      // Keep the preset's HUD appearance while blocking its profile/party tools.
      if (showcase.active) igPushItemFlag(ImGuiItemFlags_Disabled, true);
      game_draw_overlay(env);
      if (!usrs->hide_ui_hotkey.active) ai_training_style_button(env);
      if (showcase.active) igPopItemFlag();
      }

      // special hotkeys
      if (runner_mode != RUNNER_OFF) {}
      else if (usrs->hotkeys[HOTKEY_QUIT].active ||
          (usrs->quit_mc &&
           tmouse_button_pressed(env->ms, GLFW_MOUSE_BUTTON_MIDDLE))) {
        // Leaving after a death still reports the death.
        if (strcmp(usrs->last_connection_status, "You Died") != 0) {
          strcpy(usrs->last_connection_status, "Disconnected intentionally");
          usrs->last_connection_intentional = true;
        }
        if (gdata->connection){if(!gdata->connection->is_closing)leave_profile_begin("manual disconnect");gdata->connection->is_closing=true;}
      } else if (usrs->hotkeys[HOTKEY_RESTART].active ||
                 (usrs->restart_rc &&
                  tmouse_button_pressed(env->ms, GLFW_MOUSE_BUTTON_RIGHT))) {
        strcpy(usrs->last_connection_status, "Restarted intentionally");
        usrs->last_connection_intentional = true;
        if (gdata->connection) gdata->connection->is_closing = true;
        gdata->restart_req = true;
      }

      if (gdata->closed) {
        leave_profile_begin("game connection closed");uint64_t cleanup_at=mg_millis();
        ai_training_game_end(env, !gdata->restart_req);leave_profile_stage("AI training game end",cleanup_at);
        if (showcase.active) { game_showcase_exit(env); return; }
        // An instant restart after a death waits while that game asks to be kept for AI Training.
        if (gdata->restart_req && !strcmp(usrs->last_connection_status, "You Died") && ai_training_hold_restart()) gdata->restart_req = false;
        cleanup_at=mg_millis();game_data_reset(env);leave_profile_stage("game world reset",cleanup_at);
        // The bot behind Pepe Run died or lost the game: it joins again by itself.
        if (runner_mode != RUNNER_OFF) {
          runner_bot_died = !strcmp(usrs->last_connection_status, "You Died");
          if (runner_mode == RUNNER_PROMPT) { runner_mode = RUNNER_BACKGROUND; pepe_run_set_paused(false); }
          gdata->restart_req = true;
        }

        if (gdata->restart_req) {
          usr->gdata.conn = CONNECTING;
          glfwSetTime(0);
          server_connect(env);
          gdata->restart_req = false;
        } else {
          usr->gdata.conn = DISCONNECTED;
        }
        gdata->closed = false;
      }

      showcase_exit_button(env);

      break;
    case DISCONNECTED:
      if (showcase.active) { game_showcase_exit(env); return; }
      attempt = 0;
      usr->r->global.bg_opacity = 0;
      usr->r->global.bd_opacity = 0;
      usr->r->global.minimap_opacity = 0;

      gdata->curr_screen = TITLE_SCREEN;
      ui_social_skin_game_over();

      game_data_reset(env);
      server_poll(env);

      break;
  }
}
