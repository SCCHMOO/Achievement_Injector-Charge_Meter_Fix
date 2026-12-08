#!/bin/sh
# Builds SKSE/Plugins/AchievementInjectorChargeMeterFix.dll with MinGW-w64 (no C runtime).
set -eu
cd "$(dirname "$0")"
out="../SKSE/Plugins/AchievementInjectorChargeMeterFix.dll"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

x86_64-w64-mingw32-dlltool -d AchievementInjector.def -l "$tmp/libAchievementInjector.a"
x86_64-w64-mingw32-windres AchievementInjectorChargeMeterFix.rc -O coff -o "$tmp/version.o"
mkdir -p "$(dirname "$out")"
x86_64-w64-mingw32-gcc -std=c11 -Os -Wall -Wextra -Werror \
    -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fno-stack-protector \
    -shared -nostdlib -s \
    -Wl,--entry,DllEntry -Wl,--disable-auto-import -Wl,--no-insert-timestamp \
    -Wl,--dynamicbase -Wl,--nxcompat -Wl,--high-entropy-va \
    -o "$out" AchievementInjectorChargeMeterFix.c "$tmp/version.o" \
    -L"$tmp" -lAchievementInjector -lkernel32 -lshell32
echo "built $out"
