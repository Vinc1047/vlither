/*
 * File:   app/src/ui/settings_benchmark.c
 * Author: Vinc1047
 * Added:  before 2026-12-06
 * Last Edited by: Vinc1047 [2026-12-06]
 *
 * Notes:
 *  - preset benchmark (live server) and the settings FPS probe (offline preview world, GPU timestamps)
 *  - the probe only reruns when fps_probe_snapshot changes; add new render-cost settings there
 */
#include "settings_benchmark.h"
#include "benchmark_stats.h"
#include "settings.h"
#include "setting_preview.h"
#include "viewport.h"
#include "social_ui.h"
#include "../game/preview_world.h"
#include "../game/oef.h"
#include "../game/redraw.h"
#include "../network/server.h"
#include "../network/server_list.h"
#include "../game/settings_presets.h"
#include "../localization.h"
#include <stdio.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

static struct {
 bool open,requested,running,canceled,failed,restore_render,original_vsync,measuring,ended_early;
 int attempts;unsigned first_server;char server[80];double connect_started,last_direction;
 bool gpu_pending[16],gpu_supported;
 int mode,timestamp_bits,width,height;
 char name[160];
 user_settings preset;
 benchmark_stats stats;
 double started,last_frame,bucket_at,bucket_seconds,usage_at,cpu_scene_ms;
 unsigned bucket_frames,graph_count;
 float graph[128],gpu_ms,cpu_percent,memory_mb,system_memory,gpu_memory_mb;
 double gpu_sum,cpu_sum,mem_sum;unsigned gpu_samples,usage_samples;
 float peak_memory;
 VkQueryPool queries;float timestamp_period;
} bench;
static struct {char name[160];float fps;} previous[64];static int previous_count;
bool settings_benchmark_active(void){return bench.running;}
float settings_benchmark_last_fps(const char* name){for(int i=0;i<previous_count;i++)if(!strcmp(previous[i].name,name))return previous[i].fps;return 0;}
static void benchmark_gpu_read(tenv* env,int slot){
 if(!bench.queries||slot>=16||!bench.gpu_pending[slot])return;
 uint64_t ticks[2];if(vkGetQueryPoolResults(env->ctx->device,bench.queries,slot*2,2,sizeof(ticks),ticks,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS)return;
 bench.gpu_pending[slot]=false;uint64_t mask=bench.timestamp_bits==64?UINT64_MAX:((UINT64_C(1)<<bench.timestamp_bits)-1);
 double ms=((ticks[1]-ticks[0])&mask)*bench.timestamp_period/1e6;
 if(ms>=0&&ms<1000){bench.gpu_ms=(float)ms;if(glfwGetTime()-bench.started>=.5){bench.gpu_sum+=ms;bench.gpu_samples++;}}
}
static void benchmark_query_destroy(tenv* env){if(bench.queries){vkDeviceWaitIdle(env->ctx->device);for(int i=0;i<env->ctx->fif&&i<16;i++)benchmark_gpu_read(env,i);vkDestroyQueryPool(env->ctx->device,bench.queries,NULL);bench.queries=VK_NULL_HANDLE;}memset(bench.gpu_pending,0,sizeof(bench.gpu_pending));}
static void benchmark_finish(tenv* env,bool canceled){
 if(!bench.running)return;bench.running=false;bench.canceled=canceled;bench.restore_render=true;
 benchmark_query_destroy(env);benchmark_stats_finish(&bench.stats);if(env->usr->gdata.connection)env->usr->gdata.connection->is_closing=true;env->usr->gdata.connection=NULL;server_poll(env);game_data_reset(env);env->usr->gdata.conn=DISCONNECTED;env->usr->gdata.closed=false;
 memset(env->usr->r->clip,0,sizeof(env->usr->r->clip));env->usr->r->global.bg_opacity=env->usr->r->global.bd_opacity=env->usr->r->global.minimap_opacity=0;renderer_clear_instances(env->usr->r);
 if(bench.stats.frames){int i;for(i=0;i<previous_count;i++)if(!strcmp(previous[i].name,bench.name))break;if(i<64){if(i==previous_count)previous_count++;snprintf(previous[i].name,sizeof(previous[i].name),"%s",bench.name);previous[i].fps=benchmark_stats_fps(&bench.stats);}}
}
static void benchmark_connect(tenv* env){
 static user_settings kept;kept=env->usr->usrs;env->usr->usrs=bench.preset;
 if(!server_list_pick(bench.first_server+(unsigned)bench.attempts,bench.server,sizeof(bench.server)))snprintf(bench.server,sizeof(bench.server),"%s",bench.preset.ipv4);
 snprintf(env->usr->usrs.ipv4,sizeof(env->usr->usrs.ipv4),"%s",bench.server);snprintf(env->usr->usrs.nickname,sizeof(env->usr->usrs.nickname),"[Benchmark]");
 game_data_reset(env);env->usr->gdata.conn=CONNECTING;env->usr->gdata.closed=false;server_connect(env);env->usr->usrs=kept;bench.connect_started=glfwGetTime();bench.attempts++;
}
static void benchmark_begin(tenv* env){
 benchmark_query_destroy(env);setting_preview_close(env);memset(&bench.stats,0,sizeof(bench.stats));memset(bench.graph,0,sizeof(bench.graph));
 bench.running=true;bench.canceled=bench.failed=bench.measuring=bench.ended_early=false;bench.attempts=0;bench.first_server=(unsigned)rand();bench.graph_count=bench.bucket_frames=bench.usage_samples=bench.gpu_samples=0;
 bench.bucket_seconds=bench.gpu_sum=bench.cpu_sum=bench.mem_sum=0;bench.cpu_scene_ms=bench.gpu_ms=bench.peak_memory=0;
 bench.started=bench.last_frame=bench.bucket_at=bench.usage_at=glfwGetTime();
 bench.gpu_supported=false;bench.timestamp_bits=0;bench.width=env->usr->r->size[0];bench.height=env->usr->r->size[1];
 VkPhysicalDeviceProperties properties;vkGetPhysicalDeviceProperties(env->ctx->ph_device,&properties);bench.timestamp_period=properties.limits.timestampPeriod;
 uint32_t count=0;vkGetPhysicalDeviceQueueFamilyProperties(env->ctx->ph_device,&count,NULL);VkQueueFamilyProperties* families=calloc(count,sizeof(*families));
 if(families){vkGetPhysicalDeviceQueueFamilyProperties(env->ctx->ph_device,&count,families);if(env->ctx->queue_family<count)bench.timestamp_bits=families[env->ctx->queue_family].timestampValidBits;free(families);}
 if(bench.timestamp_bits&&env->ctx->fif<=16&&vkCreateQueryPool(env->ctx->device,&(VkQueryPoolCreateInfo){.sType=VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_TIMESTAMP,.queryCount=env->ctx->fif*2},NULL,&bench.queries)==VK_SUCCESS)bench.gpu_supported=true;
 benchmark_connect(env);
}
void settings_benchmark_start(tenv* env,int preset){
 if(bench.running||env->usr->gdata.conn!=DISCONNECTED){ui_social_notify(LocalizeText("TEXT_BENCHMARK_UNAVAILABLE"),true);return;}
 bench.preset=env->usr->usrs;if(!settings_preset_preview(preset,&bench.preset)){ui_social_notify(LocalizeText("TEXT_PRESET_LOAD_FAILED"),true);return;}
 bench.mode=0;bench.original_vsync=env->config.vsync;snprintf(bench.name,sizeof(bench.name),"%s",settings_preset_name(preset));bench.open=bench.requested=true;ui_settings_mark_seen("PRESET_BENCHMARK");benchmark_begin(env);
}
void settings_benchmark_frame(tenv* env,double now){
 // Runs before any scene image is referenced by this frame's ImGui draw lists.
 if(bench.running&&env->usr->gdata.curr_screen!=SETTINGS)benchmark_finish(env,true);
 if(bench.restore_render&&!bench.running){bench.restore_render=false;env->config.vsync=bench.original_vsync;twindow_request_refresh(env->wnd);ui_viewport_resize(env);}
 if(!bench.running)return;
 if(env->config.vsync!=bench.preset.vsync){env->config.vsync=bench.preset.vsync;twindow_request_refresh(env->wnd);}
 float scale=bench.preset.resolution_auto?1:bench.preset.resolution_scale;if(!isfinite(scale)||scale<.25f||scale>2)scale=1;
 int width=fmaxf(1,lroundf(env->ctx->size[0]*scale)),height=fmaxf(1,lroundf(env->ctx->size[1]*scale));
 if(env->usr->r->size[0]!=width||env->usr->r->size[1]!=height){user_settings* kept=malloc(sizeof(*kept));if(kept){*kept=env->usr->usrs;env->usr->usrs.resolution_auto=false;env->usr->usrs.resolution_scale=scale;ui_viewport_resize(env);env->usr->usrs=*kept;free(kept);}}
 bench.width=width;bench.height=height;
 if(!bench.measuring){bench.last_frame=now;return;}
 double seconds=now-bench.last_frame;bench.last_frame=now;
 // Ignore the half-second setup warmup; the wall-clock run still lasts 30 seconds.
 if(now-bench.started>=.5){benchmark_stats_add(&bench.stats,seconds);if(seconds>0&&seconds<=1){bench.bucket_seconds+=seconds;bench.bucket_frames++;}}
 if(now-bench.bucket_at>=.25&&bench.bucket_seconds>0){if(bench.graph_count==128){memmove(bench.graph,bench.graph+1,127*sizeof(float));bench.graph_count--;}bench.graph[bench.graph_count++]=bench.bucket_frames/bench.bucket_seconds;bench.bucket_at=now;bench.bucket_seconds=0;bench.bucket_frames=0;}
 if(now-bench.started>=BENCHMARK_SECONDS)benchmark_finish(env,false);
}
void settings_benchmark_gpu_begin(tenv* env){
 if(!bench.running||!bench.measuring||!bench.queries)return;int slot=env->ctx->current_frame;benchmark_gpu_read(env,slot);VkCommandBuffer cmd=env->ctx->frames[slot].cmd;
 vkCmdResetQueryPool(cmd,bench.queries,slot*2,2);vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,bench.queries,slot*2);
}
void settings_benchmark_gpu_end(tenv* env){if(!bench.running||!bench.measuring||!bench.queries)return;int slot=env->ctx->current_frame;vkCmdWriteTimestamp(env->ctx->frames[slot].cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,bench.queries,slot*2+1);bench.gpu_pending[slot]=true;}
static void benchmark_usage(tenv* env){
 double now=glfwGetTime();if(now-bench.usage_at<.25)return;double seconds=now-bench.usage_at;bench.usage_at=now;
#ifdef _WIN32
 static ULONGLONG prior_cpu;FILETIME created,exit,kernel,user;
 if(GetProcessTimes(GetCurrentProcess(),&created,&exit,&kernel,&user)){ULARGE_INTEGER k={.LowPart=kernel.dwLowDateTime,.HighPart=kernel.dwHighDateTime},u={.LowPart=user.dwLowDateTime,.HighPart=user.dwHighDateTime};ULONGLONG total=k.QuadPart+u.QuadPart;SYSTEM_INFO info;GetSystemInfo(&info);if(bench.usage_samples&&prior_cpu&&total>=prior_cpu)bench.cpu_percent=fminf(100,(total-prior_cpu)/1e7/seconds/fmaxf(1,info.dwNumberOfProcessors)*100);prior_cpu=total;}
 typedef BOOL (WINAPI *memory_fn)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);memory_fn get_memory=(memory_fn)GetProcAddress(GetModuleHandleA("kernel32.dll"),"K32GetProcessMemoryInfo");PROCESS_MEMORY_COUNTERS memory={.cb=sizeof(memory)};if(get_memory&&get_memory(GetCurrentProcess(),&memory,sizeof(memory)))bench.memory_mb=memory.WorkingSetSize/(1024.f*1024.f);
 MEMORYSTATUSEX system={.dwLength=sizeof(system)};if(GlobalMemoryStatusEx(&system))bench.system_memory=system.dwMemoryLoad;
#else
 static clock_t prior_cpu;clock_t cpu=clock();if(prior_cpu)bench.cpu_percent=fminf(100,(cpu-prior_cpu)/(double)CLOCKS_PER_SEC/seconds*100);prior_cpu=cpu;
 FILE* memory=fopen("/proc/self/status","r");if(memory){char line[160];while(fgets(line,sizeof(line),memory)){unsigned long kb;if(sscanf(line,"VmRSS: %lu kB",&kb)==1)bench.memory_mb=kb/1024.f;}fclose(memory);}
#endif
 VmaBudget budgets[VK_MAX_MEMORY_HEAPS];vmaGetHeapBudgets(env->ctx->allocator,budgets);VkPhysicalDeviceMemoryProperties memory_properties;vkGetPhysicalDeviceMemoryProperties(env->ctx->ph_device,&memory_properties);bench.gpu_memory_mb=0;for(uint32_t i=0;i<memory_properties.memoryHeapCount;i++)if(memory_properties.memoryHeaps[i].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)bench.gpu_memory_mb+=budgets[i].statistics.allocationBytes/(1024.f*1024.f);
 bench.peak_memory=fmaxf(bench.peak_memory,bench.memory_mb);bench.cpu_sum+=bench.cpu_percent;bench.mem_sum+=bench.memory_mb;bench.usage_samples++;
}
static const char* benchmark_bottleneck(void){if(bench.system_memory>=90)return "MEM";if(bench.preset.vsync)return "VSync / frame cap";if(!bench.gpu_supported)return "CPU / GPU (GPU timing unavailable)";return bench.gpu_ms>bench.cpu_scene_ms?"GPU":"CPU";}
static bool benchmark_live_frame(tenv* env){
 static user_settings kept;kept=env->usr->usrs;env->usr->usrs=bench.preset;user_settings* settings=&env->usr->usrs;game_data* game=&env->usr->gdata;
 snprintf(settings->ipv4,sizeof(settings->ipv4),"%s",bench.server);snprintf(settings->nickname,sizeof(settings->nickname),"[Benchmark]");settings->kill_cam=settings->instant_restart=false;settings->hotkeys[HOTKEY_BOT].active=false;settings->hotkeys[HOTKEY_ASSIST].active=bench.mode!=0;
 bool stepped=bench.measuring&&game->conn==CONNECTED&&!game->closed;
 if(stepped)time_step(env);
 server_poll(env);bool okay=true;
 if(!bench.measuring){
  if(game->conn==CONNECTED&&game->data.follow_view){bench.measuring=true;bench.started=bench.last_frame=bench.bucket_at=bench.usage_at=glfwGetTime();}
  else if(game->closed||glfwGetTime()-bench.connect_started>15){if(bench.attempts>=3){bench.failed=true;okay=false;}else{env->usr->usrs=kept;benchmark_connect(env);return true;}}
 }
 if(bench.measuring){
  if(game->closed||game->conn!=CONNECTED||!game->data.follow_view){bench.ended_early=true;okay=false;}
  else{
   if(!stepped)time_step(env);
   oef(env);snake* me=get_snake(game,game->data.snake_id);
   if(me&&game->connection&&glfwGetTime()-bench.last_direction>.05){float angle=fmodf(me->ang+.3f+PI2,PI2);uint8_t direction=(uint8_t)floorf(251*angle/PI2);mg_ws_send(game->connection,&direction,1,WEBSOCKET_OP_BINARY);bench.last_direction=glfwGetTime();}
   if(game->connection&&game->data.ctm-game->data.last_ping_mtm>1000){mg_ws_send(game->connection,(uint8_t[]){251},1,WEBSOCKET_OP_BINARY);game->data.last_ping_mtm=game->data.ctm;}
   redraw(env);env->usr->r->global.minimap_opacity=0;
  }
 }
 env->usr->usrs=kept;return okay;
}
void settings_benchmark_window(tenv* env){
 if(bench.running)ImDrawList_AddRectFilled(igGetWindowDrawList(),(ImVec2){0,0},igGetMainViewport()->Size,0xff211c17,0,0);
 if(bench.requested){bench.requested=false;igOpenPopup_Str("###preset_benchmark",0);}
 ImVec2 center;ImGuiViewport_GetCenter(&center,igGetMainViewport());igSetNextWindowPos(center,ImGuiCond_Appearing,(ImVec2){.5f,.5f});igSetNextWindowSize((ImVec2){fminf(680,igGetMainViewport()->Size.x*.95f),0},ImGuiCond_Appearing);igSetNextWindowSizeConstraints((ImVec2){420,0},(ImVec2){900,igGetMainViewport()->Size.y*.94f},NULL,NULL);
 char title[240];snprintf(title,sizeof(title),"%s: %s###preset_benchmark",LocalizeText("TEXT_PRESET_BENCHMARK"),bench.name);
 if(!igBeginPopupModal(title,NULL,ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize)){if(bench.running)benchmark_finish(env,true);return;}
 if(bench.running){
  double cpu=glfwGetTime();igSetNextWindowPos(igGetMainViewport()->Pos,ImGuiCond_Always,(ImVec2){0,0});igSetNextWindowSize(igGetMainViewport()->Size,ImGuiCond_Always);
  igBegin("##benchmark_world",NULL,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoSavedSettings);igBringWindowToDisplayBack(igGetCurrentWindow());bool okay=benchmark_live_frame(env);igEnd();double took=(glfwGetTime()-cpu)*1000;bench.cpu_scene_ms=bench.cpu_scene_ms?bench.cpu_scene_ms*.9+took*.1:took;
  if(!okay)benchmark_finish(env,bench.failed);else if(bench.measuring)benchmark_usage(env);
 }
 const char* status=bench.running?(bench.measuring?"TEXT_BENCHMARK_RUNNING":"TEXT_BENCHMARK_CONNECTING"):bench.failed?"TEXT_BENCHMARK_FAILED":bench.canceled?"TEXT_BENCHMARK_CANCELED":bench.ended_early?"TEXT_BENCHMARK_EARLY":"TEXT_BENCHMARK_COMPLETE";
 igTextColored((ImVec4){.5f,.85f,1,1},"%s",LocalizeText(status));igSameLine(0,16);igTextDisabled("%s | %d x %d",bench.server,bench.width,bench.height);
 if(bench.running){float elapsed=bench.measuring?fmaxf(0,fminf(30,glfwGetTime()-bench.started)):0;char progress[48];snprintf(progress,sizeof(progress),"%.1f / 30 s",elapsed);igProgressBar(elapsed/30,(ImVec2){-1,0},progress);}
 float fps=benchmark_stats_fps(&bench.stats),top=60;for(unsigned i=0;i<bench.graph_count;i++)top=fmaxf(top,bench.graph[i]*1.1f);igPlotLines_FloatPtr("##benchmark_fps",bench.graph,bench.graph_count,0,"FPS",0,top,(ImVec2){-1,145},sizeof(float));
 igText("%s: %.0f FPS",LocalizeText("TEXT_BENCHMARK_AVERAGE"),fps);igSameLine(0,20);igText("%s: %.0f / %.0f",LocalizeText("TEXT_BENCHMARK_MIN_MAX"),bench.stats.minimum,bench.stats.maximum);if(!bench.running){igSameLine(0,20);igText("1%% low: %.0f",bench.stats.low);}
 igSeparator();if(igBeginTable("##benchmark_usage",3,ImGuiTableFlags_SizingStretchSame,(ImVec2){0,0},0)){igTableNextRow(0,0);igTableSetColumnIndex(0);igTextColored((ImVec4){.4f,.7f,1,1},"CPU: %.1f%%",bench.running?bench.cpu_percent:bench.usage_samples?bench.cpu_sum/bench.usage_samples:0);if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_BENCHMARK_PROCESS_CPU"));igTableSetColumnIndex(1);
 if(bench.gpu_supported){float ms=bench.running?bench.gpu_ms:bench.gpu_samples?bench.gpu_sum/bench.gpu_samples:0;igTextColored((ImVec4){1,.85f,.25f,1},"GPU: %.2f ms / %.0f%%",ms,fminf(100,ms*fps/10));}else igTextDisabled("GPU: N/A");if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_BENCHMARK_GPU_LOAD"));igTableSetColumnIndex(2);igTextColored((ImVec4){1,.65f,.3f,1},"MEM: %.0f MB",bench.running?bench.memory_mb:bench.usage_samples?bench.mem_sum/bench.usage_samples:0);if(igIsItemHovered(0))igSetTooltip("%s: %.0f MB\nGPU MEM: %.0f MB",LocalizeText("TEXT_BENCHMARK_PEAK"),bench.peak_memory,bench.gpu_memory_mb);igEndTable();}
 igTextColored((ImVec4){1,.8f,.4f,1},"%s: %s",LocalizeText("TEXT_GRAPH_BOTTLENECK"),benchmark_bottleneck());igSameLine(0,16);igTextDisabled("(?)");if(igIsItemHovered(0))igSetTooltip("%s",LocalizeText("TEXT_BENCHMARK_LIVE_HINT"));igSeparator();
 if(bench.running){if(igButton(LocalizeLabel("TEXT_CANCEL_19766ED6"),(ImVec2){140,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))benchmark_finish(env,true);}else{igSetNextItemWidth(160);igCombo_Str_arr("##benchmark_mode",&bench.mode,(const char*[]){LocalizeText("TEXT_REVERSE_STEERING_NORMAL"),LocalizeText("TEXT_REVERSE_STEERING_ASSIST")},2,-1);igSameLine(0,10);if(igButton(LocalizeLabel("TEXT_BENCHMARK_AGAIN"),(ImVec2){130,0}))benchmark_begin(env);igSameLine(0,10);if(igButton(LocalizeLabel("TEXT_CLOSE_7D9EB7AC"),(ImVec2){100,0})||igIsKeyPressed_Bool(ImGuiKey_Escape,false))igCloseCurrentPopup();}
 igEndPopup();
}
#ifndef __ANDROID__
enum { FPS_PROBE_SLOTS = 16 };
// delay: quiet time after the last render change, so dragging a slider does not restart it every frame.
static const double fps_probe_delay = 1.5, fps_probe_warmup = .25, fps_probe_duration = 1.25;
// What the probe's render cost depends on. Colours, cursor, hotkeys, UI and the like are left out.
typedef struct {
 gameplay_mode modes[2];
 bool resolution_auto, bot_detection, spines[2], game_image, game_custom, game_default, head_marker, race, danger;
 float resolution_scale, transparency[2];
 int transparency_mode[2], spine_targets[2], head_marker_style;
 unsigned game_revision;
 background_game_galaxy galaxy;
 bool mouth[2], emotions[2], village[2], gore[2], gore_splatter[2], gore_decals[2], gore_skeletons[2], limbs[2];
 int limb_style[2], limb_pairs[2], hide_food[2];
 bool high_visibility[2], food_neon[2], food_rotation[2], food_colors[2], food_random[2], segment_colors[2];
 bool classic_look[2], smooth_skin[2], snake_tags[2], map_center;
 float food_opacity[2];
} fps_probe_settings;

static void fps_probe_snapshot(const user_settings* s, fps_probe_settings* o) {
 memset(o, 0, sizeof(*o)); // padding too, it is memcmp'd
 for (int m = 0; m < 2; m++) {
  o->modes[m] = s->modes[m];
  o->modes[m].show_crosshair = false;
  o->modes[m].bg_scale = 0;
  glm_vec3_zero(o->modes[m].food_color);
  o->mouth[m] = s->mouth[m]; o->emotions[m] = s->emotions[m]; o->village[m] = s->village[m];
  o->gore[m] = s->gore[m]; o->gore_splatter[m] = s->gore_splatter[m]; o->gore_decals[m] = s->gore_decals[m]; o->gore_skeletons[m] = s->gore_skeletons[m];
  o->limbs[m] = s->limbs[m]; o->limb_style[m] = s->limb_style[m]; o->limb_pairs[m] = s->limb_pairs[m]; o->hide_food[m] = s->hide_food[m];
  o->high_visibility[m] = s->high_visibility[m]; o->food_rotation[m] = s->food_rotation[m];
  o->food_colors[m] = s->food_colors[m].enabled; o->food_random[m] = s->food_colors[m].random; o->segment_colors[m] = s->boost_segment_colors[m];
  o->classic_look[m] = s->classic_look[m]; o->smooth_skin[m] = s->smooth_skin[m]; o->snake_tags[m] = s->show_snake_tags[m];
  o->food_opacity[m] = s->food_opacity[m];
 }
 o->resolution_auto = s->resolution_auto; o->resolution_scale = s->resolution_scale;
 o->bot_detection = s->bot_detection;
 o->spines[0] = s->normal_snake_spine; o->spines[1] = s->assist_snake_spine;
 o->spine_targets[0] = s->normal_spine_targets; o->spine_targets[1] = s->assist_spine_targets;
 o->transparency[0] = s->normal_skin_transparency; o->transparency[1] = s->assist_skin_transparency;
 o->transparency_mode[0] = s->normal_transparency_mode; o->transparency_mode[1] = s->assist_transparency_mode;
 o->food_neon[0] = s->normal_food_neon; o->food_neon[1] = s->assist_food_neon;
 o->game_custom = s->custom_game_background; o->game_image = s->game_background_image; o->game_revision = s->game_background_revision;
 o->game_default = s->game_default_background; o->galaxy = s->game_galaxy;
 glm_vec3_zero(o->galaxy.color); glm_vec3_zero(o->galaxy.galaxy.color2);
 o->head_marker = s->head_marker; o->head_marker_style = s->head_marker_style;
 o->race = s->race_detection; o->danger = s->danger_hints;
 o->map_center = s->map_center_enabled;
}

static struct {
 fps_probe_settings settings;
 VkQueryPool queries;
 uint64_t timestamp_mask;
 float timestamp_period;
 int width, height, render_width, render_height, mode, countdown;
 unsigned generation;
 bool initialized, supported, known, pending, sampling;
 double started, phase_started, cpu_ms;
 struct { double cpu_ms, gpu_ms; unsigned frames; } result[2];
 struct { unsigned generation; int mode; double cpu_ms; } slots[FPS_PROBE_SLOTS];
} fps_probe;

static void fps_probe_init(tcontext* ctx) {
 fps_probe.initialized = true;
 if (ctx->fif > FPS_PROBE_SLOTS) return;
 uint32_t count = 0;
 vkGetPhysicalDeviceQueueFamilyProperties(ctx->ph_device, &count, NULL);
 if (ctx->queue_family >= count) return;
 VkQueueFamilyProperties* families = calloc(count, sizeof(*families));
 if (!families) return;
 vkGetPhysicalDeviceQueueFamilyProperties(ctx->ph_device, &count, families);
 unsigned bits = families[ctx->queue_family].timestampValidBits;
 free(families);
 if (!bits) return;
 VkPhysicalDeviceProperties props;
 vkGetPhysicalDeviceProperties(ctx->ph_device, &props);
 fps_probe.timestamp_period = props.limits.timestampPeriod;
 fps_probe.timestamp_mask = bits == 64 ? UINT64_MAX : (UINT64_C(1) << bits) - 1;
 VkQueryPoolCreateInfo info = {
  .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
  .queryType = VK_QUERY_TYPE_TIMESTAMP,
  .queryCount = 2 * ctx->fif,
 };
 fps_probe.supported = vkCreateQueryPool(ctx->device, &info, NULL, &fps_probe.queries) == VK_SUCCESS;
}

int settings_fps_read(float cpu_ms[2], float gpu_ms[2]) {
 for (int mode = 0; mode < 2; mode++) {
  unsigned frames = fps_probe.pending ? 0 : fps_probe.result[mode].frames;
  cpu_ms[mode] = frames ? fps_probe.result[mode].cpu_ms / frames : 0;
  gpu_ms[mode] = frames ? fps_probe.result[mode].gpu_ms / frames : 0;
 }
 return fps_probe.countdown;
}

static void fps_probe_close_world(tenv* env) {
 if (preview_world_benchmark_active() && env->usr->gdata.conn == DISCONNECTED)
  preview_world_close(env);
}

bool settings_fps_prepare(tenv* env, double now, bool available) {
 tuser_data* usr = env->usr;
 tcontext* ctx = env->ctx;
 renderer* r = usr->r;
 fps_probe_settings now_settings;
 fps_probe.countdown = 0;
 if (usr->gdata.curr_screen != SETTINGS || usr->gdata.conn != DISCONNECTED) {
  if (fps_probe.pending) fps_probe.known = false;
  fps_probe.pending = false;
  fps_probe_close_world(env);
  return false;
 }
 if (!fps_probe.initialized) fps_probe_init(ctx);
 if (!fps_probe.supported) return false;

 if (!fps_probe.known || fps_probe.width != ctx->size[0] || fps_probe.height != ctx->size[1] ||
     fps_probe.render_width != r->size[0] || fps_probe.render_height != r->size[1] ||
     (fps_probe_snapshot(&usr->usrs, &now_settings), memcmp(&fps_probe.settings, &now_settings, sizeof(now_settings)))) {
  fps_probe.settings = now_settings;
  fps_probe.width = ctx->size[0];
  fps_probe.height = ctx->size[1];
  fps_probe.render_width = r->size[0];
  fps_probe.render_height = r->size[1];
  fps_probe.known = fps_probe.pending = true;
  fps_probe.started = 0;
  fps_probe.generation++;
  memset(fps_probe.result, 0, sizeof(fps_probe.result));
  fps_probe_close_world(env);
 }
 if (!fps_probe.pending) return false;
 // The visible previews and the preset benchmark already own the renderer.
 if (!available || bench.running || r->scene_image_wanted || r->scene_shown || r->recording_skin ||
     usr->viewport_widget.resize_pending || ctx->size[0] <= 0 || ctx->size[1] <= 0) {
  if (fps_probe.started) {
   fps_probe.generation++;
   memset(fps_probe.result, 0, sizeof(fps_probe.result));
   fps_probe.started = 0;
  }
  fps_probe_close_world(env);
  return false;
 }
 if (!fps_probe.started) {
  fps_probe.started = now;
  fps_probe.phase_started = now + fps_probe_delay;
  fps_probe.mode = 0;
 }
 double elapsed = now - fps_probe.phase_started;
 if (elapsed >= fps_probe_duration) {
  fps_probe_close_world(env);
  if (fps_probe.mode == 1) {
   fps_probe.pending = false;
   return false;
  }
  fps_probe.mode = 1;
  fps_probe.phase_started = now;
  elapsed = 0;
 }
 fps_probe.countdown = (int)fmax(1, ceil(fps_probe.phase_started + (2 - fps_probe.mode) * fps_probe_duration - now));
 if (elapsed < 0) return false;
 fps_probe.sampling = elapsed >= fps_probe_warmup;

 igSetNextWindowPos(igGetMainViewport()->Pos, ImGuiCond_Always, (ImVec2){0, 0});
 igSetNextWindowSize(igGetMainViewport()->Size, ImGuiCond_Always);
 igBegin("##fps_probe", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
         ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
 ImGuiWindow* window = igGetCurrentWindow();
 double started = glfwGetTime();
 bool drawn = preview_world_frame(env, "TEXT_PRESET_BENCHMARK", fps_probe.mode,
                                  0, 0, ctx->size[0], ctx->size[1], 1);
 fps_probe.cpu_ms = (glfwGetTime() - started) * 1000;
 igEnd();
 igSetWindowHiddenAndSkipItemsForCurrentFrame(window);
 return drawn;
}

void settings_fps_render(tenv* env, vec4 background) {
 tcontext* ctx = env->ctx;
 int slot = ctx->current_frame, first = slot * 2;
 VkCommandBuffer cmd = ctx->frames[slot].cmd;
 // The frame fence has already completed. Ignore samples from superseded runs.
 if (fps_probe.slots[slot].generation == fps_probe.generation) {
  uint64_t ticks[2];
  if (vkGetQueryPoolResults(ctx->device, fps_probe.queries, first, 2, sizeof(ticks), ticks,
                            sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
   double ms = ((ticks[1] - ticks[0]) & fps_probe.timestamp_mask) * fps_probe.timestamp_period / 1e6;
   if (ms > 0 && ms < 1000) {
    int mode = fps_probe.slots[slot].mode;
    fps_probe.result[mode].cpu_ms += fps_probe.slots[slot].cpu_ms;
    fps_probe.result[mode].gpu_ms += ms;
    fps_probe.result[mode].frames++;
   }
  }
 }
 fps_probe.slots[slot].generation = 0;
 if (fps_probe.sampling) {
  vkCmdResetQueryPool(cmd, fps_probe.queries, first, 2);
  vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, fps_probe.queries, first);
 }
 double started = glfwGetTime();
 renderer_render(env->usr->r, ctx, background);
 if (fps_probe.sampling) {
  vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, fps_probe.queries, first + 1);
  fps_probe.slots[slot].generation = fps_probe.generation;
  fps_probe.slots[slot].mode = fps_probe.mode;
  fps_probe.slots[slot].cpu_ms = fps_probe.cpu_ms + (glfwGetTime() - started) * 1000;
 }
}
#endif

void settings_benchmark_destroy(tenv* env){
 benchmark_finish(env,true);benchmark_query_destroy(env);bench.open=false;
#ifndef __ANDROID__
 fps_probe_close_world(env);
 if (fps_probe.queries) {
  vkDeviceWaitIdle(env->ctx->device);
  vkDestroyQueryPool(env->ctx->device, fps_probe.queries, NULL);
 }
 memset(&fps_probe, 0, sizeof(fps_probe));
#endif
}
