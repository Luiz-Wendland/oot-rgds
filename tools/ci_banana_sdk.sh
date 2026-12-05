#!/usr/bin/env bash
# Pinned release-derived SDK, adapted from the existing agent3/agent4
# build procedure. Compile/link only: no target execution.
set -euo pipefail
umask 077
sdk="$1"
test ! -e "$sdk"
mkdir -p "$sdk/downloads" "$sdk/toolchain" "$sdk/headers/SDL2"
fetch(){
    local url="$1" hash="$2" file="$sdk/downloads/${1##*/}"
    curl --fail --location --retry 3 --proto '=https' -o "$file" "$url"
    printf '%s  %s\n' "$hash" "$file" | sha256sum -c -
}
release=banana-rgds-plus-0.6.0.update.tar
bootlin=aarch64--glibc--stable-2025.08-1.tar.xz
sdl=SDL2-2.32.10.tar.gz
fetch "https://github.com/JorreFog/BananaLinux/releases/download/v0.6.0/$release" fcbaaff771f76364ffe3042ffdaffca75da243eccb18a5051fe58330bc0e7569
fetch "https://toolchains.bootlin.com/downloads/releases/toolchains/aarch64/tarballs/$bootlin" dfb47eee874eef9e8a7fc042eee4e0a183f444b6bcde6a82fef8f009918389c9
fetch "https://www.libsdl.org/release/$sdl" 5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
member="$(tar -tf "$sdk/downloads/$release" | grep -E '(^|/)rootfs\.squashfs$')"
[[ -n "$member" && "$member" != *$'\n'* ]]
tar -xOf "$sdk/downloads/$release" "$member" > "$sdk/rootfs.squashfs"
sudo unsquashfs -no-progress -no-xattrs -d "$sdk/rootfs" "$sdk/rootfs.squashfs"
test "$(cat "$sdk/rootfs/etc/banana/version")" = 0.6.0
test "$(cat "$sdk/rootfs/etc/banana/board")" = rgds-plus
tar -xJf "$sdk/downloads/$bootlin" --strip-components=1 -C "$sdk/toolchain"
tar -xzf "$sdk/downloads/$sdl" --strip-components=2 -C "$sdk/headers/SDL2" SDL2-2.32.10/include
test -f "$sdk/headers/SDL2/SDL.h"
cc="$(find "$sdk/toolchain/bin" -maxdepth 1 -name 'aarch64*-gcc' -print | sort | sed -n '1p')"
objcopy="${cc%gcc}objcopy"
test -x "$cc"
test -x "$objcopy"
"$cc" -dumpmachine | grep '^aarch64.*linux'
test -d "$("$cc" -print-sysroot)"
# The prior agent jobs failed on rootfs/root permissions. The read-only
# lookup must run with privileges, without following symlinks out of rootfs.
sdlso="$(sudo find "$sdk/rootfs" -type f -name 'libSDL2-2.0.so.0*' -print)"
[[ -n "$sdlso" && "$sdlso" != *$'\n'* && -r "$sdlso" ]]
readelf -h "$sdlso" | grep 'Machine:.*AArch64'
readelf -d "$sdlso" | grep 'Library soname: \[libSDL2-2.0.so.0\]'
flags="-I$sdk/headers/SDL2"
libs="$sdlso -Wl,-rpath-link,$sdk/rootfs/lib -Wl,-rpath-link,$sdk/rootfs/usr/lib -Wl,-rpath-link,$(dirname "$sdlso")"
{
    printf 'BANANA_CC=%q\n' "$cc"
    printf 'BANANA_OBJCOPY=%q\n' "$objcopy"
    printf 'BANANA_SDL_CFLAGS=%q\n' "$flags"
    printf 'BANANA_SDL_LIBS=%q\n' "$libs"
} > "$sdk/env.sh"
printf '#include <SDL.h>\nint main(void){SDL_version v; SDL_GetVersion(&v);return v.major!=2;}\n' > "$sdk/probe.c"
# Intentionally split flags; the isolated SDK paths contain no spaces.
"$cc" $flags "$sdk/probe.c" $libs -o "$sdk/probe"
readelf -h "$sdk/probe" | grep 'Machine:.*AArch64'
readelf -l "$sdk/probe" | grep 'ld-linux-aarch64.so.1'
readelf -p .comment "$sdk/probe" | grep -F 'GCC: (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0'
echo 'PASS: pinned BananaOS SDK and firmware SDL link (no execution)'
