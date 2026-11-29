vk_path = os.getenv("VULKAN_SDK")

workspace "vlither"
  location "build/makefiles"
  configurations { "debug", "release" }
  platforms { "linux", "windows" }

  project "glfw"
    kind "staticlib"
    architecture "x86_64"
    language "c"
    objdir "build/bin-int/%{cfg.platform}_%{cfg.architecture}_%{cfg.buildcfg}/%{prj.name}"
    targetdir "build/bin/%{cfg.platform}_%{cfg.architecture}_%{cfg.buildcfg}"

    files {
      "glfw/src/context.c",
      "glfw/src/init.c",
      "glfw/src/input.c",
      "glfw/src/monitor.c",
      "glfw/src/platform.c",
      "glfw/src/vulkan.c",
      "glfw/src/window.c",
      "glfw/src/egl_context.c",
      "glfw/src/osmesa_context.c",
      "glfw/src/null_init.c",
      "glfw/src/null_monitor.c",
      "glfw/src/null_window.c",
      "glfw/src/null_joystick.c",
    }

    filter { "platforms:linux" }
      files {
        -- linux:
        "glfw/src/posix_module.c",
        "glfw/src/posix_time.c",
        "glfw/src/posix_thread.c",

        "glfw/src/x11_init.c",
        "glfw/src/linux_joystick.c",
        "glfw/src/x11_monitor.c",
        "glfw/src/x11_window.c",
        "glfw/src/xkb_unicode.c",
        "glfw/src/glx_context.c",
        "glfw/src/posix_poll.c"
      }

      defines {
        "_GLFW_X11"
      }

    filter { "platforms:windows"}
      files {
        -- windows:
        "glfw/src/wgl_context.c",
        "glfw/src/win32_init.c",
        "glfw/src/win32_joystick.c",
        "glfw/src/win32_module.c",
        "glfw/src/win32_thread.c",
        "glfw/src/win32_time.c",
        "glfw/src/win32_window.c",
        "glfw/src/win32_monitor.c",
      }

      defines {
        "_GLFW_WIN32"
      }

    filter { "configurations:release" }
			linkoptions "-static"
			optimize "speed"
			symbols "on"

    filter { "configurations:debug" }
      symbols "on"
      optimize "off"

  project "thermite"
    kind "staticlib"
    architecture "x86_64"
    language "c"
    location "build/makefiles"
    objdir "build/bin-int/%{cfg.platform}_%{cfg.architecture}_%{cfg.buildcfg}/%{prj.name}"
    targetdir "build/bin/%{cfg.platform}_%{cfg.architecture}_%{cfg.buildcfg}"

    files { "thermite/src/**.c", "thermite/src/**.cpp" }
    
    includedirs { "glfw/include", "thermite/include", vk_path .. "/include" }

    defines { "GLFW_INCLUDE_NONE", "GLFW_INCLUDE_VULKAN", "CGLM_FORCE_DEPTH_ZERO_TO_ONE" }

    filter { "configurations:release" }
			linkoptions "-static"
			optimize "speed"
			symbols "on"

    filter { "configurations:debug" }
      defines { "TDEBUG" }
      symbols "on"
      optimize "off"
  
  project "app"
    kind "consoleapp"
    if os.getenv("VLITHER_AI_DEV_TOOLS") == "0" then
      defines { "VLITHER_AI_DEV_TOOLS=0" }
    end
    architecture "x86_64"
    language "c"
    location "build/makefiles"
    objdir "build/bin-int/%{cfg.platform}_%{cfg.architecture}_%{cfg.buildcfg}/%{prj.name}"
    targetdir "build/bin/%{cfg.platform}_%{cfg.architecture}_%{cfg.buildcfg}"
    includedirs { "glfw/include", "thermite/include", "thermite/src", vk_path .. "/include" }
    -- MG_ENABLE_IPV6: game servers are also reached at their IPv6 addresses (see network/server_list.h).
    defines { "GLFW_INCLUDE_NONE", "GLFW_INCLUDE_VULKAN", "CGLM_FORCE_DEPTH_ZERO_TO_ONE", "CIMGUI_NO_EXPORT", "MG_ENABLE_IPV6=1" }

    libdirs { vk_path .. "/lib" }
    files { "app/src/**.c", "app/src/**.cpp" }
    prebuildcommands { "python3 ../../tools/compile_food_shader.py" }
    defines {
      "APP_VERSION=\"2.97.29\"",
      "SETTINGS_VERSION=\"2.2\""
    }

    filter { "platforms:linux" }
      links { "thermite", "glfw", "vulkan", "stdc++", "m" }

    filter { "platforms:windows" }
      -- Vulkan is delay-loaded (app/lib/libvulkan_delay.a, made from vulkan-1.def with
      -- "x86_64-w64-mingw32-dlltool -d vulkan-1.def -D vulkan-1.dll -y libvulkan_delay.a"), so the program
      -- starts on a computer without vulkan-1.dll and its launcher can say what is missing.
      libdirs { "app/lib" }
      links { "thermite", "glfw", "vulkan_delay", "stdc++", "m", "gdi32", "ws2_32", "comdlg32", "crypt32", "advapi32", "winhttp", "winmm", "dwmapi", "ole32", "mmdevapi", "wintrust", "version" }

    filter { "configurations:release" }
			optimize "speed"
			symbols "on"

    -- The release program players get carries no debug information, so their crash logs hold
    -- bare addresses. A copy that still has it, app.symbols.exe, is kept beside the program:
    -- with it an address becomes a function and a line again (tools/resolve_crash.sh). The two
    -- are one build, told by the build number a crash log starts with.
    filter { "configurations:release", "platforms:windows" }
      postbuildcommands {
        "cp ../bin/windows_x86_64_release/app.exe ../bin/windows_x86_64_release/app.symbols.exe",
        -- The debug information is taken out of the program that ships (its copy with everything in is
        -- app.symbols.exe, kept for resolving crash logs); the names of the functions stay in. Windows
        -- Defender's heuristics have taken every form of the release build for a trojan at some point
        -- (Trojan:Win32/Bearfoos.B!ml, 2026-10-09): --strip-all at once, --strip-debug and the unstripped
        -- one after players ran them. So stripping is neither the cause nor the cure.
        "x86_64-w64-mingw32-strip --strip-debug ../bin/windows_x86_64_release/app.exe",
        -- Each build's symbols are kept for a while by its build number: the build tested today is not the build of tomorrow.
        "bash ../../tools/keep_symbols.sh"
      }

    -- The program's icon (app/icon): compiled as a resource before linking and linked in.
    -- The version block (Explorer's file properties) shows APP_VERSION: it is read from the defines line
    -- above, so a version bump stays one edit there. Code signing checks the product name and version.
    local app_version = io.readfile(_SCRIPT):match('"APP_VERSION=\\"([0-9.]+)\\""')
    filter { "platforms:windows" }
      prebuildcommands {
        "x86_64-w64-mingw32-windres -I ../../app/icon -DVLITHER_VERSION=" .. app_version .. " -DVLITHER_VERSION_NUM=" .. app_version:gsub("%.", ",") .. ",0 ../../app/icon/app.rc -O coff -o ../bin-int/app_icon_%{cfg.buildcfg}.res"
      }
      linkoptions { "../bin-int/app_icon_%{cfg.buildcfg}.res" }

    filter { "platforms:windows" }
      linkoptions "-static"

    filter { "configurations:debug" }
      if os.getenv("VLITHER_AI_DEV_TOOLS") ~= "0" then defines { "VLITHER_AI_DEV_TOOLS=1" } end
      -- Debug builds call themselves "dev" to the social server (app/src/social/build_check.c).
      defines { "VLITHER_DEBUG_BUILD=1" }
      symbols "on"
      optimize "off"
