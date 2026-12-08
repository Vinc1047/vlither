#include "launcher.h"
#include "../killcam/clip_upload.h"
#include "../killcam/clip_viewer.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>

#include "../localization.h"

#ifdef __OPTIMIZE__
#define BUILD_KIND "release"
#else
#define BUILD_KIND "debug"
#endif

// How the game process tells the launcher to start it again, and how the graphics
// card question tells the game that another card was chosen.
#define RESTART_CODE 0x564C5253u
#define CARD_CHANGED_CODE 10

// ---- crashlog.txt ---------------------------------------------------------------
static const char* role = "game";

static void stamp(char* out, size_t size) {
  time_t now = time(NULL);
  struct tm* local = localtime(&now);
  if (!local || !strftime(out, size, "%Y-%m-%d %H:%M:%S", local)) snprintf(out, size, "%lld", (long long)now);
}
static const char* exception_name(DWORD code) {
  switch (code) {
    case 0xC0000005: return "Access violation";
    case 0xC00000FD: return "Stack overflow";
    case 0xC0000094: return "Integer division by zero";
    case 0xC000001D: return "Illegal instruction";
    case 0xC0000096: return "Privileged instruction";
    case 0xC000008C: return "Array bounds exceeded";
    case 0xC000008E: return "Floating-point division by zero";
    case 0xC0000090: return "Invalid floating-point operation";
    case 0xC0000006: return "A file the program was reading could not be read (in-page error)";
    case 0xC0000135: return "A DLL the program needs was not found";
    case 0xC0000139: return "A DLL lacks a function the program needs";
    case 0xC0000142: return "A DLL failed to start";
    case 0xC0000409: return "Stack buffer overrun, or the program aborted itself";
    case 0xC0000374: return "Heap corruption";
    case 0xC0000017: return "Out of memory";
    case 0x80000003: return "Breakpoint";
    case 0x00000003: return "abort() was called";
  }
  return "Unknown";
}
// An address as "module+0xoffset", which stays meaningful whatever address the
// module was loaded at. For app.exe the offset is resolved against the same
// build: addr2line -e app.exe <0x140000000 + offset>.
static void describe_address(char* out, size_t size, const void* address) {
  HMODULE module = NULL;
  char path[MAX_PATH] = "";
  if (address && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)address, &module) && module &&
      GetModuleFileNameA(module, path, sizeof(path))) {
    const char* name = strrchr(path, '\\');
    snprintf(out, size, "%s+0x%llx", name ? name + 1 : path, (unsigned long long)((uintptr_t)address - (uintptr_t)module));
  } else snprintf(out, size, "0x%llx", (unsigned long long)(uintptr_t)address);
}
// The number of this build of the program: the time it was linked, which the program file carries.
// The symbols file kept for a release (app.symbols.exe) has the same number.
static unsigned build_number(void) {
  const BYTE* base = (const BYTE*)GetModuleHandleW(NULL);
  const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
  if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
  const IMAGE_NT_HEADERS* headers = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
  return headers->Signature == IMAGE_NT_SIGNATURE ? (unsigned)headers->FileHeader.TimeDateStamp : 0;
}
static void log_heading(FILE* log, const char* what) {
  char when[40];
  stamp(when, sizeof(when));
  fprintf(log, "\n==== %s | Vlither %s (%s build %08x) | %s ====\n%s\n", when, APP_VERSION, BUILD_KIND, build_number(), role, what);
}
static LONG crash_entered;
static LONG WINAPI on_crash(EXCEPTION_POINTERS* info) {
  // One crash is written; a second thread failing meanwhile waits its turn to die.
  if (InterlockedExchange(&crash_entered, 1)) return EXCEPTION_EXECUTE_HANDLER;
  FILE* log = fopen(LAUNCHER_CRASH_LOG, "a");
  if (!log) return EXCEPTION_EXECUTE_HANDLER;
  const EXCEPTION_RECORD* record = info->ExceptionRecord;
  char place[MAX_PATH + 32], what[160];
  snprintf(what, sizeof(what), "Crash: %s (0x%08lX)", exception_name(record->ExceptionCode), (unsigned long)record->ExceptionCode);
  log_heading(log, what);
  describe_address(place, sizeof(place), record->ExceptionAddress);
  fprintf(log, "At: %s   Thread: %lu\n", place, (unsigned long)GetCurrentThreadId());
  if ((record->ExceptionCode == 0xC0000005 || record->ExceptionCode == 0xC0000006) && record->NumberParameters >= 2)
    fprintf(log, "It tried to %s memory at 0x%llx\n", record->ExceptionInformation[0] == 1 ? "write" : record->ExceptionInformation[0] == 8 ? "execute" : "read",
            (unsigned long long)record->ExceptionInformation[1]);
#ifdef _M_X64
  CONTEXT context = *info->ContextRecord;
  fprintf(log, "rax %016llx rbx %016llx rcx %016llx rdx %016llx\nrsi %016llx rdi %016llx rbp %016llx rsp %016llx\nr8  %016llx r9  %016llx r10 %016llx r11 %016llx\nr12 %016llx r13 %016llx r14 %016llx r15 %016llx\n",
          context.Rax, context.Rbx, context.Rcx, context.Rdx, context.Rsi, context.Rdi, context.Rbp, context.Rsp, context.R8, context.R9, context.R10, context.R11, context.R12,
          context.R13, context.R14, context.R15);
  // The call stack, walked from where it crashed with the program's unwind tables.
  fprintf(log, "Call stack:\n");
  fflush(log);
  for (int frame = 0; frame < 48 && context.Rip; frame++) {
    describe_address(place, sizeof(place), (void*)context.Rip);
    fprintf(log, "  %2d  %s\n", frame, place);
    DWORD64 base = 0;
    PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &base, NULL);
    if (function) {
      void* handler_data = NULL;
      DWORD64 establisher = 0;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &handler_data, &establisher, NULL);
    } else {
      // A function without tables keeps nothing on the stack but where to return to.
      if (IsBadReadPtr((void*)context.Rsp, 8)) break;
      context.Rip = *(DWORD64*)context.Rsp;
      context.Rsp += 8;
    }
  }
#endif
  fclose(log);
  return EXCEPTION_EXECUTE_HANDLER;
}
// abort() and failed assertions do not come as exceptions.
static void on_abort(int signal_number) {
  (void)signal_number;
  if (!InterlockedExchange(&crash_entered, 1)) {
    FILE* log = fopen(LAUNCHER_CRASH_LOG, "a");
    if (log) {
      log_heading(log, "Crash: the program aborted itself (abort() or a failed assertion)");
      void* frames[48];
      USHORT count = CaptureStackBackTrace(0, 48, frames, NULL);
      fprintf(log, "Call stack:\n");
      for (USHORT i = 0; i < count; i++) {
        char place[MAX_PATH + 32];
        describe_address(place, sizeof(place), frames[i]);
        fprintf(log, "  %2d  %s\n", i, place);
      }
      fclose(log);
    }
  }
  _exit(3);
}
static void watch_for_crashes(const char* as) {
  role = as;
  SetUnhandledExceptionFilter(on_crash);
  signal(SIGABRT, on_abort);
  // No "app.exe has stopped working" box from Windows: the launcher says it.
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
}

// ---- the hardware -----------------------------------------------------------------
enum { PROBLEM_NONE, PROBLEM_NO_RUNTIME, PROBLEM_NO_INSTANCE, PROBLEM_NO_DEVICE, PROBLEM_NO_SWAPCHAIN, PROBLEM_SOFTWARE };
typedef struct hardware {
  char os[96], cpu[128];
  char adapters[4][160];  // the graphics cards as Windows names them, with or without Vulkan
  int adapter_count, cores, screen_width, screen_height;
  unsigned long long memory_mb;
  bool runtime;           // vulkan-1.dll is there
  int instance_result;    // what vkCreateInstance answered
  uint32_t runtime_version;
  struct {
    char name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
    uint32_t api, driver, vendor;
    int type;
    bool swapchain;
  } devices[8];
  int device_count;
  int problem;
  int best;  // the device the summary names
} hardware;

static void check_system(hardware* h) {
  // The real Windows version; GetVersionEx answers for the compatibility mode.
  typedef LONG(WINAPI * version_function)(OSVERSIONINFOW*);
  HMODULE ntdll = GetModuleHandleA("ntdll.dll");
  version_function get_version = ntdll ? (version_function)(void*)GetProcAddress(ntdll, "RtlGetVersion") : NULL;
  OSVERSIONINFOW version = {.dwOSVersionInfoSize = sizeof(version)};
  if (get_version && get_version(&version) == 0)
    snprintf(h->os, sizeof(h->os), "Windows %s (%lu.%lu build %lu)", version.dwMajorVersion == 10 ? (version.dwBuildNumber >= 22000 ? "11" : "10") : "",
             (unsigned long)version.dwMajorVersion, (unsigned long)version.dwMinorVersion, (unsigned long)version.dwBuildNumber);
  else snprintf(h->os, sizeof(h->os), "Windows");
  DWORD size = sizeof(h->cpu);
  if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString", RRF_RT_REG_SZ, NULL, h->cpu, &size) != ERROR_SUCCESS)
    snprintf(h->cpu, sizeof(h->cpu), "unknown");
  // Some names are padded with spaces.
  for (size_t length = strlen(h->cpu); length && h->cpu[length - 1] == ' '; length--) h->cpu[length - 1] = 0;
  SYSTEM_INFO system;
  GetSystemInfo(&system);
  h->cores = (int)system.dwNumberOfProcessors;
  MEMORYSTATUSEX memory = {.dwLength = sizeof(memory)};
  if (GlobalMemoryStatusEx(&memory)) h->memory_mb = memory.ullTotalPhys / (1024 * 1024);
  h->screen_width = GetSystemMetrics(SM_CXSCREEN);
  h->screen_height = GetSystemMetrics(SM_CYSCREEN);
  DISPLAY_DEVICEA device = {.cb = sizeof(device)};
  for (DWORD i = 0; EnumDisplayDevicesA(NULL, i, &device, 0); i++) {
    bool known = (device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER) != 0 || !device.DeviceString[0];
    for (int k = 0; k < h->adapter_count; k++) known = known || !strcmp(h->adapters[k], device.DeviceString);
    if (!known && h->adapter_count < 4) snprintf(h->adapters[h->adapter_count++], sizeof(h->adapters[0]), "%s", device.DeviceString);
  }
}

// Reuse the signed browser installation's software Vulkan implementation. Never
// download arbitrary graphics DLLs or change the system driver / registry.
static bool software_vulkan(bool activate){
 const char* roots[]={"ProgramFiles","ProgramFiles(x86)"};
 const char* browsers[]={"Microsoft\\Edge\\Application","Google\\Chrome\\Application"};
 for(int i=0;i<2;i++)for(int j=0;j<2;j++){
  char base[MAX_PATH],root[MAX_PATH],pattern[MAX_PATH];if(!GetEnvironmentVariableA(roots[i],base,sizeof(base)))continue;
  snprintf(root,sizeof(root),"%s\\%s",base,browsers[j]);snprintf(pattern,sizeof(pattern),"%s\\*",root);
  WIN32_FIND_DATAA found;HANDLE search=FindFirstFileA(pattern,&found);if(search==INVALID_HANDLE_VALUE)continue;
  do{if(!(found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||found.cFileName[0]=='.')continue;
   char loader[MAX_PATH],driver[MAX_PATH],manifest[MAX_PATH];snprintf(loader,sizeof(loader),"%s\\%s\\vulkan-1.dll",root,found.cFileName);snprintf(driver,sizeof(driver),"%s\\%s\\vk_swiftshader.dll",root,found.cFileName);snprintf(manifest,sizeof(manifest),"%s\\%s\\vk_swiftshader_icd.json",root,found.cFileName);
   if(GetFileAttributesA(loader)==INVALID_FILE_ATTRIBUTES||GetFileAttributesA(driver)==INVALID_FILE_ATTRIBUTES||GetFileAttributesA(manifest)==INVALID_FILE_ATTRIBUTES)continue;
   if(activate){SetEnvironmentVariableA("VK_ICD_FILENAMES",manifest);SetEnvironmentVariableA("VK_DRIVER_FILES",manifest);SetEnvironmentVariableA("VLITHER_CPU_RENDERING","1");if(!LoadLibraryExA(loader,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32))continue;}
   FindClose(search);return true;
  }while(FindNextFileA(search,&found));FindClose(search);
 }return false;
}
static void check_vulkan(hardware* h) {
  h->best = -1;
  // The game's Vulkan calls are bound when first made (the import is delay-loaded), so
  // none may be made before this has shown that the library is there.
  h->runtime = LoadLibraryA("vulkan-1.dll") != NULL;
  if (!h->runtime) { h->problem = PROBLEM_NO_RUNTIME; return; }
  h->runtime_version = VK_API_VERSION_1_0;
  HMODULE library = GetModuleHandleA("vulkan-1.dll");
  if (library && GetProcAddress(library, "vkEnumerateInstanceVersion")) vkEnumerateInstanceVersion(&h->runtime_version);
  VkInstance instance = VK_NULL_HANDLE;
  h->instance_result = (int)vkCreateInstance(&(VkInstanceCreateInfo){.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                                                    .pApplicationInfo = &(VkApplicationInfo){.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                                                                                                             .pApplicationName = "vlither launcher",
                                                                                                             .apiVersion = VK_API_VERSION_1_0}},
                                             NULL, &instance);
  if (h->instance_result != VK_SUCCESS || !instance) { h->problem = PROBLEM_NO_INSTANCE; return; }
  VkPhysicalDevice devices[8];
  uint32_t count = 8;
  VkResult listed = vkEnumeratePhysicalDevices(instance, &count, devices);
  if (listed != VK_SUCCESS && listed != VK_INCOMPLETE) count = 0;
  bool hardware_device = false;
  for (uint32_t i = 0; i < count; i++) {
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(devices[i], &properties);
    snprintf(h->devices[i].name, sizeof(h->devices[i].name), "%s", properties.deviceName);
    h->devices[i].api = properties.apiVersion;
    h->devices[i].driver = properties.driverVersion;
    h->devices[i].vendor = properties.vendorID;
    h->devices[i].type = (int)properties.deviceType;
    // The game shows its picture through the swapchain extension.
    uint32_t extension_count = 0;
    vkEnumerateDeviceExtensionProperties(devices[i], NULL, &extension_count, NULL);
    VkExtensionProperties* extensions = extension_count ? malloc(extension_count * sizeof(*extensions)) : NULL;
    if (extensions && vkEnumerateDeviceExtensionProperties(devices[i], NULL, &extension_count, extensions) >= VK_SUCCESS)
      for (uint32_t e = 0; e < extension_count; e++)
        if (!strcmp(extensions[e].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) h->devices[i].swapchain = true;
    free(extensions);
    if (!h->devices[i].swapchain) continue;
    // Named in the summary: a real card before an integrated one before anything drawn by the processor.
    bool real = properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU;
    int rank = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : real ? 1 : 0;
    int best_type = h->best < 0 ? -1 : h->devices[h->best].type;
    int best_rank = h->best < 0 ? -1 : best_type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : best_type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : best_type != VK_PHYSICAL_DEVICE_TYPE_CPU ? 1 : 0;
    if (rank > best_rank) h->best = (int)i;
    hardware_device = hardware_device || real;
  }
  h->device_count = (int)count;
  vkDestroyInstance(instance, NULL);
  h->problem = !count ? PROBLEM_NO_DEVICE : h->best < 0 ? PROBLEM_NO_SWAPCHAIN : !hardware_device ? PROBLEM_SOFTWARE : PROBLEM_NONE;
}
static const char* problem_note(int problem) {
  switch (problem) {
    case PROBLEM_NO_RUNTIME: return "PROBLEM: Vulkan is not installed (vulkan-1.dll was not found). The graphics card or its driver does not support Vulkan.";
    case PROBLEM_NO_INSTANCE: return "PROBLEM: Vulkan is installed but could not be started.";
    case PROBLEM_NO_DEVICE: return "PROBLEM: Vulkan is installed, but no graphics card on this computer supports it.";
    case PROBLEM_NO_SWAPCHAIN: return "PROBLEM: no graphics card here can show a Vulkan picture in a window.";
    case PROBLEM_SOFTWARE: return "WARNING: only a software renderer supports Vulkan here; the game will be very slow.";
  }
  return "OK: the game can draw on this computer.";
}
static void write_hardware(FILE* out, const hardware* h) {
  static const char* const types[] = {"other", "integrated", "discrete", "virtual", "software (CPU)"};
  fprintf(out, "System: %s\nProcessor: %s (%d threads)\nMemory: %llu MB\nScreen: %dx%d\n", h->os, h->cpu, h->cores, h->memory_mb, h->screen_width, h->screen_height);
  for (int i = 0; i < h->adapter_count; i++) fprintf(out, "Graphics card (as Windows names it): %s\n", h->adapters[i]);
  if (!h->adapter_count) fprintf(out, "Graphics card (as Windows names it): none found\n");
  if (!h->runtime) fprintf(out, "Vulkan: not installed\n");
  else {
    fprintf(out, "Vulkan: runtime %u.%u.%u", VK_API_VERSION_MAJOR(h->runtime_version), VK_API_VERSION_MINOR(h->runtime_version), VK_API_VERSION_PATCH(h->runtime_version));
    if (h->instance_result != VK_SUCCESS) fprintf(out, ", could not start (VkResult %d)", h->instance_result);
    fprintf(out, "\n");
  }
  for (int i = 0; i < h->device_count; i++)
    fprintf(out, "Vulkan device %d: %s | %s | Vulkan %u.%u.%u | vendor 0x%04x driver 0x%08x | %s\n", i, h->devices[i].name,
            types[h->devices[i].type >= 0 && h->devices[i].type <= 4 ? h->devices[i].type : 0], VK_API_VERSION_MAJOR(h->devices[i].api), VK_API_VERSION_MINOR(h->devices[i].api),
            VK_API_VERSION_PATCH(h->devices[i].api), h->devices[i].vendor, h->devices[i].driver, h->devices[i].swapchain ? "can show a picture" : "CANNOT show a picture (no swapchain)");
  fprintf(out, "%s\n", problem_note(h->problem));
}
static void save_hardware(const hardware* h) {
  FILE* file = fopen(LAUNCHER_HARDWARE_FILE, "w");
  if (!file) return;
  char when[40];
  stamp(when, sizeof(when));
  fprintf(file, "Vlither %s (%s build), checked %s\n", APP_VERSION, BUILD_KIND, when);
  write_hardware(file, h);
  fclose(file);
}

// ---- app/launcher.cfg ------------------------------------------------------------------
// gpu: the graphics card the game runs on, by the name hardware.txt gives it.
// ask: whether the launcher asks which one, each time the game is opened.
typedef struct settings {
  char gpu[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
  bool ask;
} settings;
static void load_settings(settings* s) {
  s->gpu[0] = 0;
  s->ask = true;
  FILE* file = fopen(LAUNCHER_SETTINGS_FILE, "r");
  if (!file) return;
  char line[512];
  while (fgets(line, sizeof(line), file)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "gpu=", 4)) snprintf(s->gpu, sizeof(s->gpu), "%s", line + 4);
    if (!strncmp(line, "ask=", 4)) s->ask = atoi(line + 4) != 0;
  }
  fclose(file);
}
static void save_settings(const settings* s) {
  FILE* file = fopen(LAUNCHER_SETTINGS_FILE, "w");
  if (!file) return;
  fprintf(file, "; Vlither launcher settings. Edit with the game closed.\n"
                "; gpu: the graphics card the game runs on, named as in hardware.txt.\n"
                ";      Leave it empty to let the game choose.\n"
                "gpu=%s\n"
                "; ask: 1 asks which graphics card to use every time the game is opened\n"
                ";      (when the computer has more than one), 0 does not ask.\n"
                "ask=%d\n", s->gpu, s->ask ? 1 : 0);
  fclose(file);
}
// A card the game itself accepts: it can show a picture and is not the processor drawing.
static bool playable(const hardware* h, int device) { return h->devices[device].swapchain && h->devices[device].type != VK_PHYSICAL_DEVICE_TYPE_CPU; }

// ---- the window ------------------------------------------------------------------
// The texts come from the language file; a launcher must also speak when the
// installation is broken, so each has its English with it.
static const char* text(const char* id, const char* english) {
  const char* found = LocalizeText(id);
  return strncmp(found, "unknown_", 8) ? found : english;
}
#define MAX_CARDS 6
enum { CHOICE_NONE, CHOICE_FIRST, CHOICE_SECOND, CHOICE_CLOSE };
enum { TONE_NEUTRAL, TONE_GOOD, TONE_WARN, TONE_BAD };
static struct {
  HWND window, title, body, buttons[3];
  HWND cards[MAX_CARDS], dont_ask;  // the graphics card question: one radio button each, and "Don't show this again"
  HFONT title_font, body_font;
  HBRUSH background;
  int choice, tone, button_choice[3];
} ui;
#define WINDOW_WIDTH 560
#define WINDOW_HEIGHT 300
static const COLORREF tones[4] = {RGB(120, 200, 255), RGB(110, 230, 130), RGB(255, 180, 70), RGB(255, 105, 105)};

static void set_text(HWND control, const char* utf8) {
  wchar_t wide[2048];
  if (!MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wide, 2048)) wide[0] = 0;
  SetWindowTextW(control, wide);
}
static LRESULT CALLBACK window_procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_CTLCOLORSTATIC:
      SetBkColor((HDC)wparam, RGB(17, 22, 28));
      SetTextColor((HDC)wparam, (HWND)lparam == ui.title ? tones[ui.tone] : RGB(225, 228, 232));
      return (LRESULT)ui.background;
    case WM_COMMAND:
      for (int i = 0; i < 3; i++)
        if ((HWND)lparam == ui.buttons[i]) ui.choice = ui.button_choice[i];
      return 0;
    case WM_CLOSE:
      ui.choice = CHOICE_CLOSE;
      return 0;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}
static void pump(void) {
  MSG message;
  while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
    if (ui.window && IsDialogMessageW(ui.window, &message)) continue;
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
}
static bool create_window(void) {
  HINSTANCE instance = GetModuleHandleW(NULL);
  ui.background = CreateSolidBrush(RGB(17, 22, 28));
  WNDCLASSW class = {.lpfnWndProc = window_procedure, .hInstance = instance, .hbrBackground = ui.background, .lpszClassName = L"VlitherLauncher", .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW),
                     .hIcon = LoadIconW(instance, L"GLFW_ICON")};
  // The program's own icon (app/icon); Windows' plain one if it is missing.
  if (!class.hIcon) class.hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
  RegisterClassW(&class);
  RECT frame = {0, 0, WINDOW_WIDTH, WINDOW_HEIGHT};
  DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  AdjustWindowRect(&frame, style, FALSE);
  int width = frame.right - frame.left, height = frame.bottom - frame.top;
  ui.window = CreateWindowExW(0, L"VlitherLauncher", L"Vlither", style, (GetSystemMetrics(SM_CXSCREEN) - width) / 2, (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, NULL,
                              NULL, instance, NULL);
  if (!ui.window) return false;
  ui.title_font = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  ui.body_font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  ui.title = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, 24, 18, WINDOW_WIDTH - 48, 32, ui.window, NULL, instance, NULL);
  ui.body = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, 24, 58, WINDOW_WIDTH - 48, WINDOW_HEIGHT - 58 - 62, ui.window, NULL, instance, NULL);
  SendMessageW(ui.title, WM_SETFONT, (WPARAM)ui.title_font, TRUE);
  SendMessageW(ui.body, WM_SETFONT, (WPARAM)ui.body_font, TRUE);
  for (int i = 0; i < 3; i++) {
    ui.buttons[i] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 10, 10, ui.window, NULL, instance, NULL);
    SendMessageW(ui.buttons[i], WM_SETFONT, (WPARAM)ui.body_font, TRUE);
  }
  for (int i = 0; i < MAX_CARDS; i++) {
    ui.cards[i] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_TABSTOP | BS_AUTORADIOBUTTON | (i ? 0 : WS_GROUP), 28, 62 + i * 28, WINDOW_WIDTH - 56, 24, ui.window, NULL, instance, NULL);
    SendMessageW(ui.cards[i], WM_SETFONT, (WPARAM)ui.body_font, TRUE);
  }
  ui.dont_ask = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_TABSTOP | WS_GROUP | BS_AUTOCHECKBOX, 28, WINDOW_HEIGHT - 46, WINDOW_WIDTH - 56 - 170, 24, ui.window, NULL, instance, NULL);
  SendMessageW(ui.dont_ask, WM_SETFONT, (WPARAM)ui.body_font, TRUE);
  return true;
}
// What the window says, and up to three buttons from the right edge inwards
// (a NULL label ends them). Each button answers with its choice.
static void show(int tone, const char* title, const char* body, const char* const labels[3], const int choices[3]) {
  ui.tone = tone;
  ui.choice = CHOICE_NONE;
  set_text(ui.title, title);
  set_text(ui.body, body);
  int right = WINDOW_WIDTH - 24;
  for (int i = 0; i < 3; i++) {
    bool used = labels && labels[i];
    if (used) {
      int width = 150;
      set_text(ui.buttons[i], labels[i]);
      ui.button_choice[i] = choices[i];
      SetWindowPos(ui.buttons[i], NULL, right - width, WINDOW_HEIGHT - 50, width, 32, SWP_NOZORDER);
      right -= width + 10;
    }
    ShowWindow(ui.buttons[i], used ? SW_SHOW : SW_HIDE);
    if (!used) labels = NULL;
  }
  for (int i = 0; i < MAX_CARDS; i++) ShowWindow(ui.cards[i], SW_HIDE);
  ShowWindow(ui.dont_ask, SW_HIDE);
  InvalidateRect(ui.window, NULL, TRUE);
  ShowWindow(ui.window, SW_SHOW);
  SetForegroundWindow(ui.window);
  UpdateWindow(ui.window);
  pump();
}
static void wait_a_moment(DWORD milliseconds) {
  DWORD until = GetTickCount() + milliseconds;
  while ((LONG)(until - GetTickCount()) > 0 && ui.choice == CHOICE_NONE) {
    pump();
    Sleep(15);
  }
}
static int wait_for_choice(void) {
  while (ui.choice == CHOICE_NONE) {
    pump();
    MsgWaitForMultipleObjects(0, NULL, FALSE, 100, QS_ALLINPUT);
  }
  return ui.choice;
}
// Which graphics card the game should run on: one line each, the one in use
// chosen already, and "Don't show this again". False when the window was closed.
// from_game: asked from inside the running game, where it also shows what "Don't show this again" is set to.
static bool ask_card(const hardware* h, settings* s, int current, bool from_game) {
  const char* labels[3] = {from_game ? text("TEXT_LAUNCHER_APPLY", "OK") : text("TEXT_LAUNCHER_PLAY", "Play"), NULL, NULL};
  const int choices[3] = {CHOICE_FIRST, 0, 0};
  show(TONE_NEUTRAL, text("TEXT_LAUNCHER_CHOOSE_CARD", "Which graphics card should the game use?"), "", labels, choices);
  static const char* const kinds[] = {"TEXT_LAUNCHER_CARD_OTHER", "TEXT_LAUNCHER_CARD_INTEGRATED", "TEXT_LAUNCHER_CARD_DISCRETE", "TEXT_LAUNCHER_CARD_VIRTUAL"};
  static const char* const kinds_english[] = {"other", "integrated, saves power", "dedicated, faster", "virtual"};
  int shown[MAX_CARDS], count = 0;
  for (int i = 0; i < h->device_count && count < MAX_CARDS; i++) {
    if (!playable(h, i)) continue;
    int kind = h->devices[i].type >= 0 && h->devices[i].type <= 3 ? h->devices[i].type : 0;
    char label[400];
    snprintf(label, sizeof(label), "%s  (%s)", h->devices[i].name, text(kinds[kind], kinds_english[kind]));
    set_text(ui.cards[count], label);
    SendMessageW(ui.cards[count], BM_SETCHECK, i == current ? BST_CHECKED : BST_UNCHECKED, 0);
    ShowWindow(ui.cards[count], SW_SHOW);
    shown[count++] = i;
  }
  set_text(ui.dont_ask, text("TEXT_LAUNCHER_DONT_ASK", "Don't show this again"));
  SendMessageW(ui.dont_ask, BM_SETCHECK, s->ask ? BST_UNCHECKED : BST_CHECKED, 0);
  ShowWindow(ui.dont_ask, SW_SHOW);
  SetFocus(ui.buttons[0]);
  if (wait_for_choice() == CHOICE_CLOSE) return false;
  for (int i = 0; i < count; i++)
    if (SendMessageW(ui.cards[i], BM_GETCHECK, 0, 0) == BST_CHECKED) snprintf(s->gpu, sizeof(s->gpu), "%s", h->devices[shown[i]].name);
  s->ask = SendMessageW(ui.dont_ask, BM_GETCHECK, 0, 0) != BST_CHECKED;
  save_settings(s);
  return true;
}
static void open_file(const char* name) { ShellExecuteA(NULL, "open", name, NULL, NULL, SW_SHOWNORMAL); }

// ---- starting the game and watching it -----------------------------------------------
// What followed the program's own name on the command line.
static const char* own_arguments(void) {
  const char* line = GetCommandLineA();
  if (*line == '"') {
    line = strchr(line + 1, '"');
    line = line ? line + 1 : "";
  } else while (*line && *line != ' ' && *line != '\t') line++;
  while (*line == ' ' || *line == '\t') line++;
  return line;
}
// Runs the game and waits for it. False when it could not even be started.
static bool run_game(DWORD* exit_code) {
  char program[MAX_PATH], line[4096];
  if (!GetModuleFileNameA(NULL, program, sizeof(program))) return false;
  snprintf(line, sizeof(line), "\"%s\" " LAUNCHER_GAME_ARGUMENT " %s", program, own_arguments());
  STARTUPINFOA startup = {.cb = sizeof(startup)};
  PROCESS_INFORMATION process;
  if (!CreateProcessA(program, line, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &process)) return false;
  CloseHandle(process.hThread);
  while (MsgWaitForMultipleObjects(1, &process.hProcess, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) pump();
  *exit_code = 1;
  GetExitCodeProcess(process.hProcess, exit_code);
  CloseHandle(process.hProcess);
  return true;
}
// Closing the console window or Ctrl+C ends the game without it having failed.
static bool ended_normally(DWORD code) { return code == 0 || code == 0xC000013A; }

static void describe_problem(const hardware* h, char* out, size_t size) {
  const char* card = h->adapter_count ? h->adapters[0] : text("TEXT_LAUNCHER_UNKNOWN_CARD", "unknown");
  switch (h->problem) {
    case PROBLEM_NO_RUNTIME:
      snprintf(out, size, text("TEXT_LAUNCHER_NO_RUNTIME", "Graphics card: %s\n\nVulkan is not installed on this computer, and the game needs it to draw.\nUpdating the graphics driver from the manufacturer's site (Intel, AMD or Nvidia)\ninstalls it, if the card supports Vulkan. Cards from before about 2012 do not."), card);
      break;
    case PROBLEM_NO_INSTANCE:
      snprintf(out, size, text("TEXT_LAUNCHER_NO_INSTANCE", "Graphics card: %s\n\nVulkan is installed but could not be started (error %d).\nReinstalling or updating the graphics driver usually fixes this."), card, h->instance_result);
      break;
    case PROBLEM_NO_DEVICE:
    case PROBLEM_NO_SWAPCHAIN:
      snprintf(out, size, text("TEXT_LAUNCHER_NO_DEVICE", "Graphics card: %s\n\nThis graphics card, or the driver installed for it, does not support Vulkan,\nand the game needs it to draw. Try updating the graphics driver from the\nmanufacturer's site (Intel, AMD or Nvidia)."), card);
      break;
    default:
      snprintf(out, size, text("TEXT_LAUNCHER_SOFTWARE", "Graphics card: %s\n\nOnly a software renderer supports Vulkan here: the game would be drawn by the\nprocessor and run very slowly. Installing the graphics card's own driver\nusually fixes this."), card);
  }
}
// Crash logs of earlier runs are put away when the game is opened: crashlog.txt, if there is one,
// moves to the crash archive under the time it was last written, so the current log only
// holds what happened since it was last opened. The 64 newest are kept.
#define CRASH_ARCHIVE "app\\res\\user\\crashlogs"
#define CRASH_ARCHIVE_KEPT 64
static int archived_name_order(const void* a, const void* b) { return strcmp((const char*)a, (const char*)b); }
static void archive_crash_log(void) {
  WIN32_FILE_ATTRIBUTE_DATA info;
  if (!GetFileAttributesExA(LAUNCHER_CRASH_LOG, GetFileExInfoStandard, &info) || (!info.nFileSizeLow && !info.nFileSizeHigh)) return;
  FILETIME local;
  SYSTEMTIME written;
  if (!FileTimeToLocalFileTime(&info.ftLastWriteTime, &local) || !FileTimeToSystemTime(&local, &written)) return;
  CreateDirectoryA(CRASH_ARCHIVE, NULL);
  char target[MAX_PATH];
  for (int attempt = 0; attempt < 100; attempt++) {
    if (attempt) snprintf(target, sizeof(target), CRASH_ARCHIVE "\\crashlog-%04d%02d%02d-%02d%02d%02d-%d.txt", written.wYear, written.wMonth, written.wDay, written.wHour, written.wMinute, written.wSecond, attempt + 1);
    else snprintf(target, sizeof(target), CRASH_ARCHIVE "\\crashlog-%04d%02d%02d-%02d%02d%02d.txt", written.wYear, written.wMonth, written.wDay, written.wHour, written.wMinute, written.wSecond);
    if (MoveFileA(LAUNCHER_CRASH_LOG, target)) break;
    if (GetLastError() != ERROR_ALREADY_EXISTS && GetLastError() != ERROR_FILE_EXISTS) return;
  }
  // The names sort by time: beyond the newest 64, the oldest go.
  static char names[256][64];
  int count = 0;
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA(CRASH_ARCHIVE "\\crashlog-*.txt", &found);
  if (search == INVALID_HANDLE_VALUE) return;
  do {
    if (count < 256 && strlen(found.cFileName) < sizeof(names[0])) snprintf(names[count++], sizeof(names[0]), "%s", found.cFileName);
  } while (FindNextFileA(search, &found));
  FindClose(search);
  qsort(names, (size_t)count, sizeof(names[0]), archived_name_order);
  for (int i = 0; i < count - CRASH_ARCHIVE_KEPT; i++) {
    char old[MAX_PATH];
    snprintf(old, sizeof(old), CRASH_ARCHIVE "\\%s", names[i]);
    DeleteFileA(old);
  }
}
// Startup timing: the launcher's start and its stages, handed to the game process (connect.log "startup:").
static void startup_mark(const char* name,ULONGLONG since){char value[32];snprintf(value,sizeof(value),"%llu",GetTickCount64()-since);SetEnvironmentVariableA(name,value);}
static int launch(void) {
  ULONGLONG launch_started=GetTickCount64();{char value[32];snprintf(value,sizeof(value),"%llu",launch_started);SetEnvironmentVariableA("VLITHER_T_LAUNCHER",value);}
  archive_crash_log();
  watch_for_crashes("launcher");
  bool window = create_window();
  if (window) show(TONE_NEUTRAL, text("TEXT_LAUNCHER_CHECKING", "Checking your hardware..."), "", NULL, NULL);
  startup_mark("VLITHER_T_WINDOW",launch_started);
  hardware h = {0};
  ULONGLONG check_at=GetTickCount64();
  check_system(&h);
  startup_mark("VLITHER_T_SYSTEM",check_at);check_at=GetTickCount64();
  check_vulkan(&h);
  startup_mark("VLITHER_T_VULKAN",check_at);
  save_hardware(&h);
  // The graphics card the game runs on: the one chosen before while it is still
  // there, else the one the game would take by itself.
  settings chosen;
  load_settings(&chosen);
  int card = -1, cards = 0;
  for (int i = 0; i < h.device_count; i++) {
    if (!playable(&h, i)) continue;
    cards++;
    if (chosen.gpu[0] && !strcmp(chosen.gpu, h.devices[i].name)) card = i;
  }
  if (card < 0 && h.best >= 0 && playable(&h, h.best)) card = h.best;
  char body[1536];
  if (h.problem == PROBLEM_NONE && window && cards > 1 && chosen.ask) {
    // Asked each time, until "Don't show this again" is ticked (ask=0 in app/launcher.cfg).
    if (!ask_card(&h, &chosen, card, false)) return 0;
  } else if (h.problem == PROBLEM_NONE) {
    if (window) {
      const char* device = h.devices[card >= 0 ? card : h.best].name;
      uint32_t api = h.devices[card >= 0 ? card : h.best].api;
      snprintf(body, sizeof(body), text("TEXT_LAUNCHER_OK", "Graphics card: %s\nVulkan %u.%u.%u\nProcessor: %s\n\nStarting the game..."), device, VK_API_VERSION_MAJOR(api), VK_API_VERSION_MINOR(api),
               VK_API_VERSION_PATCH(api), h.cpu);
      show(TONE_GOOD, text("TEXT_LAUNCHER_READY", "Hardware check passed"), body, NULL, NULL);
      wait_a_moment(700);
      if (ui.choice == CHOICE_CLOSE) return 0;
    }
  } else {
    if (!window) return 1;
    describe_problem(&h, body, sizeof(body));
    bool cpu_available=software_vulkan(false);
    strncat(body,"\n\nIntel HD 4000 cannot gain Vulkan support through an installer.\nCPU compatibility uses an installed Edge/Chrome runtime and may run slowly.",sizeof(body)-strlen(body)-1);
    const char* labels[3] = {text("TEXT_CLOSE_7D9EB7AC", "Close"), cpu_available?text("TEXT_LAUNCHER_CPU_MODE","CPU compatibility"):text("TEXT_LAUNCHER_GET_RUNTIME","Get compatibility runtime"), text("TEXT_LAUNCHER_DRIVER_HELP","Graphics driver help")};
    const int choices[3] = {CHOICE_CLOSE, CHOICE_FIRST, CHOICE_SECOND};
    show(h.problem == PROBLEM_SOFTWARE ? TONE_WARN : TONE_BAD,
         h.problem == PROBLEM_SOFTWARE ? text("TEXT_LAUNCHER_SLOW", "The game will run slowly here") : text("TEXT_LAUNCHER_CANNOT", "The game cannot draw on this computer"), body, labels, choices);
    for (;;) {
      int choice = wait_for_choice();
      if (choice == CHOICE_CLOSE) return 1;
      if (choice == CHOICE_FIRST) {if(!cpu_available){open_file("https://www.microsoft.com/edge/download");ui.choice=CHOICE_NONE;continue;}if(software_vulkan(true)){hardware check={0};check_vulkan(&check);if(check.best>=0){chosen.gpu[0]=0;break;}}MessageBoxA(ui.window,"The installed software runtime could not start Vulkan. Update Microsoft Edge or Chrome, then try again.","Compatibility runtime",MB_OK|MB_ICONINFORMATION);ui.choice=CHOICE_NONE;continue;}
      open_file("https://www.intel.com/content/www/us/en/support/detect.html");
      ui.choice = CHOICE_NONE;
    }
  }
  SetEnvironmentVariableA("VLITHER_LAUNCHER", "1");
  for (;;) {
    if (window) ShowWindow(ui.window, SW_HIDE);
    // The game process takes the chosen card from its environment (see _tcontext_select_device).
    // Read again for each run: the card can be changed from inside the game, which then asks to be restarted.
    load_settings(&chosen);
    char cpu_mode[8];if(GetEnvironmentVariableA("VLITHER_CPU_RENDERING",cpu_mode,sizeof(cpu_mode)))chosen.gpu[0]=0;
    SetEnvironmentVariableA("VLITHER_GPU", chosen.gpu[0] ? chosen.gpu : NULL);
    DWORD exit_code = 1;
    bool started = run_game(&exit_code);
    if (started && exit_code == RESTART_CODE) continue;
    if (started && ended_normally(exit_code)) return 0;
    // The game process wrote where it crashed, when it could; this adds how it
    // ended and on what hardware, which also covers the ends it cannot write itself.
    FILE* log = fopen(LAUNCHER_CRASH_LOG, "a");
    if (log) {
      char what[200];
      if (started) snprintf(what, sizeof(what), "The game ended with code 0x%08lX: %s", (unsigned long)exit_code, exception_name(exit_code));
      else snprintf(what, sizeof(what), "The game could not be started (Windows error %lu)", (unsigned long)GetLastError());
      log_heading(log, what);
      write_hardware(log, &h);
      fclose(log);
    }
    if (!window) return (int)exit_code;
    char reason[160];
    if (started) snprintf(reason, sizeof(reason), "0x%08lX: %s", (unsigned long)exit_code, exception_name(exit_code));
    else snprintf(reason, sizeof(reason), "%s", text("TEXT_LAUNCHER_NOT_STARTED", "it could not be started"));
    snprintf(body, sizeof(body), text("TEXT_LAUNCHER_CRASHED", "The game closed unexpectedly (%s).\n\nWhat happened was saved to crashlog.txt, in the game's folder.\nSending that file to the developers helps them fix it."), reason);
    const char* labels[3] = {text("TEXT_CLOSE_7D9EB7AC", "Close"), text("TEXT_LAUNCHER_RESTART", "Restart"), text("TEXT_LAUNCHER_OPEN_LOG", "Open crash log")};
    const int choices[3] = {CHOICE_CLOSE, CHOICE_FIRST, CHOICE_SECOND};
    show(TONE_BAD, text("TEXT_LAUNCHER_CRASH_TITLE", "The game crashed"), body, labels, choices);
    for (;;) {
      int choice = wait_for_choice();
      if (choice == CHOICE_CLOSE) return (int)exit_code;
      if (choice == CHOICE_FIRST) break;
      open_file(LAUNCHER_CRASH_LOG);
      ui.choice = CHOICE_NONE;
    }
  }
}

// "--choose-gpu": the graphics card question alone, opened by the running game
// over itself. Ends with CARD_CHANGED_CODE when the answer is another card than
// the game runs on (its VLITHER_GPU, or the one it takes by itself).
static int choose_card(void) {
  watch_for_crashes("launcher");
  if (!create_window()) return 1;
  SetWindowPos(ui.window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
  hardware h = {0};
  check_system(&h);
  check_vulkan(&h);
  settings chosen;
  load_settings(&chosen);
  char running[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE] = "";
  GetEnvironmentVariableA("VLITHER_GPU", running, sizeof(running));
  int card = -1;
  for (int i = 0; i < h.device_count; i++)
    if (playable(&h, i) && running[0] && !strcmp(running, h.devices[i].name)) card = i;
  if (card < 0 && h.best >= 0 && playable(&h, h.best)) card = h.best;
  if (card < 0) return 1;
  if (!ask_card(&h, &chosen, card, true)) return 0;
  return strcmp(chosen.gpu, h.devices[card].name) ? CARD_CHANGED_CODE : 0;
}
void launcher_processor_name(char* out, size_t size) {
  hardware h = {0};
  check_system(&h);
  snprintf(out, size, "%s", strcmp(h.cpu, "unknown") ? h.cpu : "");
}
static HANDLE chooser;
static bool restart_requested;
bool launcher_present(void) {
  char value[8];
  return GetEnvironmentVariableA("VLITHER_LAUNCHER", value, sizeof(value)) > 0;
}
void launcher_choose_card(void) {
  if (chooser) return;
  char program[MAX_PATH], line[MAX_PATH + 32];
  if (!GetModuleFileNameA(NULL, program, sizeof(program))) return;
  snprintf(line, sizeof(line), "\"%s\" --choose-gpu", program);
  STARTUPINFOA startup = {.cb = sizeof(startup)};
  PROCESS_INFORMATION process;
  if (!CreateProcessA(program, line, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process)) return;
  CloseHandle(process.hThread);
  chooser = process.hProcess;
}
bool launcher_card_changed(void) {
  if (!chooser || WaitForSingleObject(chooser, 0) != WAIT_OBJECT_0) return false;
  DWORD code = 0;
  GetExitCodeProcess(chooser, &code);
  CloseHandle(chooser);
  chooser = NULL;
  return code == CARD_CHANGED_CODE;
}
void launcher_request_restart(void) { restart_requested = true; }
int launcher_exit_code(int code) { return restart_requested ? (int)RESTART_CODE : code; }

// "--crash-test": the game process crashes on purpose as it starts.
static void crash_on_purpose(void) {
  volatile int* nowhere = NULL;
  *nowhere = 1;
}
bool launcher_run(int argc, char** argv, int* code) {
  char cpu_mode[8];bool use_cpu=GetEnvironmentVariableA("VLITHER_CPU_RENDERING",cpu_mode,sizeof(cpu_mode))>0;for(int i=1;i<argc;i++)if(!strcmp(argv[i],"--cpu-renderer"))use_cpu=true;if(use_cpu)software_vulkan(true);
  bool crash_test = false;
  for (int i = 1; i < argc; i++) crash_test = crash_test || !strcmp(argv[i], "--crash-test");
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], LAUNCHER_GAME_ARGUMENT)) {
      watch_for_crashes("game");
      if (crash_test) crash_on_purpose();
      // Bound now, by name, so a missing library is a clear end and not a crash at the first Vulkan call.
      LoadLibraryA("vulkan-1.dll");
      return true;
    }
    if (!strcmp(argv[i], "--choose-gpu")) {
      *code = choose_card();
      return false;
    }
    if (!strcmp(argv[i], "--clip-view-test") && i + 1 < argc) {
      *code = clip_viewer_test(argv[i + 1]);
      return false;
    }
    if (!strcmp(argv[i], "--clip-upload-test") && i + 3 < argc) {
      *code = clip_upload_test(argv[i + 1], argv[i + 2], argv[i + 3][0] == '1');
      return false;
    }
    if (!strcmp(argv[i], "--check-hardware")) {
      hardware h = {0};
      check_system(&h);
      check_vulkan(&h);
      save_hardware(&h);
      write_hardware(stdout, &h);
      *code = h.problem == PROBLEM_NONE || h.problem == PROBLEM_SOFTWARE ? 0 : 1;
      return false;
    }
  }
  *code = launch();
  return false;
}
#else
bool launcher_run(int argc, char** argv, int* code) {
  (void)argc;
  (void)argv;
  (void)code;
  return true;
}
void launcher_processor_name(char* out, size_t size) {
  if (size) out[0] = 0;
}
bool launcher_present(void) { return false; }
void launcher_choose_card(void) {}
bool launcher_card_changed(void) { return false; }
void launcher_request_restart(void) {}
int launcher_exit_code(int code) { return code; }
#endif
