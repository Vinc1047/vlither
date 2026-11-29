#!/usr/bin/env bash
# Run after every release build (project.lua does): keeps that build's symbols under
# symbols/builds/, named by its build number, so a crash log from any recent build
# can be resolved (tools/resolve_crash.sh) even after later builds replaced
# app.symbols.exe. The newest eight are kept. The symbols of builds that went out
# as updates are kept for good, separately, by tools/make_client_update.sh.
set -eu
cd "$(dirname "$0")/.."
task_symbols=build/bin/windows_x86_64_release/app.symbols.exe
[ -f "$task_symbols" ] || exit 0
# Stripping stamps the program that ships with the time of the stripping, which can be a second
# later than the link time left in the symbols file. A crash log prints the shipped program's
# number, so the symbols file is given that same number.
task_exe=build/bin/windows_x86_64_release/app.exe
[ ! -f "$task_exe" ] || python3 -c "
import struct,sys
d=open(sys.argv[1],'rb').read(4096);stamp=d[struct.unpack_from('<I',d,0x3c)[0]+8:][:4]
f=open(sys.argv[2],'r+b');h=f.read(4096);f.seek(struct.unpack_from('<I',h,0x3c)[0]+8);f.write(stamp);f.close()" "$task_exe" "$task_symbols"
task_build=$(python3 -c "import struct,sys;d=open(sys.argv[1],'rb').read(4096);o=struct.unpack_from('<I',d,0x3c)[0];print('%08x'%struct.unpack_from('<I',d,o+8)[0])" "$task_symbols")
mkdir -p symbols/builds
cp "$task_symbols" "symbols/builds/app-$task_build.symbols.exe"
ls -1t symbols/builds/app-*.symbols.exe | tail -n +9 | while IFS= read -r task_old; do rm -f "$task_old"; done
echo "symbols of build $task_build kept in symbols/builds/"
