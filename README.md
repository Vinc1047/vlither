# Vlither

A desktop client for [Slither.io](https://slither.io), written in C with Vulkan rendering, with the
Vlither Social features (accounts, chat, clans, rankings, clips). It is based on
[for-loop9/vlither](https://github.com/for-loop9/vlither) and, like it, licensed under the
[GNU General Public License v3](LICENSE).

Download: [slither-social.com/download](https://slither-social.com/download), or the full Windows build of each version
under [Releases](../../releases), built from this repository by GitHub Actions. The game also updates itself from inside the app.

## Building (Windows program, cross-compiled on Linux)

This is what [the release workflow](.github/workflows/release.yml) does on every release.

Needed: [Premake 5](https://premake.github.io) (5.0.0-beta7), mingw-w64 (`x86_64-w64-mingw32-gcc`),
make, Python 3, [Slang](https://github.com/shader-slang/slang) (`slangc` on `PATH`) and the
[Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers): set `VULKAN_SDK` to a folder
whose `include/` holds them. No Vulkan library is needed; the program loads `vulkan-1.dll` at run time.

```bash
python3 build.py 2
premake5 --file=project.lua gmake
make -C build/makefiles config=release_windows CC=x86_64-w64-mingw32-gcc CXX=x86_64-w64-mingw32-g++ -j8
```

The program is `build/bin/windows_x86_64_release/app.exe`. To play it, put it next to an `app/res` folder
holding the runtime files (`python3 tools/stage_client_resources.py app/res <folder>/app/res`, plus
`app/res/config/default_servers.txt`), the same layout as the release zip.

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

Only programs built by this repository's GitHub Actions workflow from the code in this repository are
signed, and each signing request is approved by hand.

Team roles:

- Committers and reviewers: [@Vinc1047](https://github.com/Vinc1047)
- Approvers: [@Vinc1047](https://github.com/Vinc1047)

Privacy policy: [slither-social.com/privacy](https://slither-social.com/privacy) (summary in [PRIVACY.md](PRIVACY.md)).
