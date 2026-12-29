#!/usr/bin/env bash
# Pinned release-derived SDK built only from public downloads.
# Compile/link only: no target execution, no sudo, no writable system paths.
#
# Layout produced (the phase III gates read this one):
#   $sdk/toolchain        Bootlin AArch64 toolchain
#   $sdk/rootfs           Banana OS rootfs, extracted in user space
#   $sdk/SDL2/include     SDL2 headers (SDL.h and SDL2/SDL.h)
#   $sdk/libdrm           libdrm source (-I$sdk/libdrm -I$sdk/libdrm/include/drm)
#   $sdk/env.sh           BANANA_CC/BANANA_OBJCOPY/BANANA_SDL_CFLAGS/BANANA_SDL_LIBS
#   $sdk/bootlin/bin/aarch64-linux-gcc, $sdk/sdl-sdk/headers/include,
#   $sdk/sdl-sdk/runtime/usr/lib/libSDL2-2.0.so.0   (layout source/BUILD.sh expects)
set -euo pipefail
umask 077
# readelf output is parsed below; keep it in English on non-English hosts.
export LC_ALL=C
sdk="$1"
test ! -e "$sdk"
mkdir -p "$sdk/downloads" "$sdk/build" "$sdk/toolchain" "$sdk/libdrm"
fetch(){
    local url="$1" hash="$2" file="$sdk/downloads/${1##*/}"
    curl --fail --location --retry 3 --proto '=https' -o "$file" "$url"
    printf '%s  %s\n' "$hash" "$file" | sha256sum -c -
}
release=banana-rgds-plus-0.8.1.update.tar
bootlin=aarch64--glibc--stable-2025.08-1.tar.xz
sdl=SDL2-2.32.10.tar.gz
drm=libdrm-2.4.131.tar.xz
# GLES2 headers: gl2*.h from OpenGL-Registry, KHR/khrplatform.h from EGL-Registry.
gles=OpenGL-Registry-6af574a14089ccfee87efe230ebcdd8742859813.tar.gz
khronos=EGL-Registry-aa39a34729e6d20b0b982e279c351976a5c91075.tar.gz
fetch "https://github.com/JorreFog/BananaLinux/releases/download/v0.8.1/$release" 73a969749ce540553363baa963409e3b6470daa26b7cfdc2c3c9b2316607bd7c
fetch "https://toolchains.bootlin.com/downloads/releases/toolchains/aarch64/tarballs/$bootlin" dfb47eee874eef9e8a7fc042eee4e0a183f444b6bcde6a82fef8f009918389c9
fetch "https://www.libsdl.org/release/$sdl" 5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
fetch "https://dri.freedesktop.org/libdrm/$drm" 45ba9983b51c896406a3d654de81d313b953b76e6391e2797073d543c5f617d5
fetch "https://codeload.github.com/KhronosGroup/OpenGL-Registry/tar.gz/6af574a14089ccfee87efe230ebcdd8742859813" fa80b86e5c2d91c3088b67a128d4070f2520dac6bb823f0538f4870ec9e50942
fetch "https://codeload.github.com/KhronosGroup/EGL-Registry/tar.gz/aa39a34729e6d20b0b982e279c351976a5c91075" 30de85cedb5be74632ac283c9a645705016e2779845fc4e15d8bea0dd0ad44c4

member="$(tar -tf "$sdk/downloads/$release" | grep -E '(^|/)rootfs\.squashfs$')"
[[ -n "$member" && "$member" != *$'\n'* ]]
tar -xOf "$sdk/downloads/$release" "$member" > "$sdk/rootfs.squashfs"
# Rootfs extraction without root: unsquashfs in user space when available,
# otherwise 7z (its squashfs reader skips ownership and some symlink modes).
if command -v unsquashfs >/dev/null; then
    unsquashfs -no-progress -no-xattrs -d "$sdk/rootfs" "$sdk/rootfs.squashfs"
elif command -v 7z >/dev/null; then
    7z x -y "-o$sdk/rootfs" "$sdk/rootfs.squashfs" > "$sdk/build/7z-rootfs.log" 2>&1 || true
else
    echo 'ERROR: need unsquashfs (squashfs-tools) or 7z to extract rootfs.squashfs' >&2
    exit 1
fi
test "$(cat "$sdk/rootfs/etc/banana/version")" = 0.8.1
test "$(cat "$sdk/rootfs/etc/banana/board")" = rgds-plus
test -f "$sdk/rootfs/usr/lib/libSDL2-2.0.so.0"

tar -xJf "$sdk/downloads/$bootlin" --strip-components=1 -C "$sdk/toolchain"
cc="$sdk/toolchain/bin/aarch64-buildroot-linux-gnu-gcc"
objcopy="$sdk/toolchain/bin/aarch64-buildroot-linux-gnu-objcopy"
test -x "$cc"
test -x "$objcopy"
"$cc" -dumpmachine | grep '^aarch64.*linux'
test -d "$("$cc" -print-sysroot)"

# SDL2 headers. The release rootfs ships runtime libraries only, so the headers
# come from the pinned upstream tarball. configure generates SDL_config.h for
# the target; no SDL2 build is needed.
mkdir -p "$sdk/build/sdl2"
tar -xzf "$sdk/downloads/$sdl" --strip-components=1 -C "$sdk/build/sdl2"
(
    cd "$sdk/build/sdl2"
    ./configure --host=aarch64-buildroot-linux-gnu --prefix="$sdk/build/sdl2-prefix" \
        --enable-shared --disable-static --disable-video-wayland --disable-video-x11 \
        --disable-video-kmsdrm --disable-video-vulkan --disable-alsa --disable-pulseaudio \
        --disable-jack --disable-pipewire --disable-sndio --disable-libsamplerate \
        --disable-hidapi --disable-joystick --disable-haptic --disable-power \
        --disable-sensor --disable-dbus CC="$cc" > "$sdk/build/sdl2-configure.log" 2>&1
)
mkdir -p "$sdk/SDL2/include/SDL2"
cp "$sdk/build/sdl2/include/"*.h "$sdk/SDL2/include/"
cp "$sdk/build/sdl2/include/"*.h "$sdk/SDL2/include/SDL2/"
test -f "$sdk/SDL2/include/SDL.h"
test -f "$sdk/SDL2/include/SDL2/SDL_opengles2.h"
test -f "$sdk/SDL2/include/SDL_config.h"

# libdrm headers (opt-in KMS compile path only; nothing is linked against it).
tar -xJf "$sdk/downloads/$drm" --strip-components=1 -C "$sdk/libdrm"
test -f "$sdk/libdrm/xf86drm.h"
test -f "$sdk/libdrm/include/drm/drm.h"

# GLES2 headers (SDL_opengles2.h includes GLES2/gl2platform.h and KHR/khrplatform.h).
mkdir -p "$sdk/build/gles" "$sdk/build/khronos" "$sdk/include/KHR"
tar -xzf "$sdk/downloads/$gles" --strip-components=1 -C "$sdk/build/gles"
tar -xzf "$sdk/downloads/$khronos" --strip-components=1 -C "$sdk/build/khronos"
cp -R "$sdk/build/gles/api/GLES2" "$sdk/include/"
cp "$sdk/build/khronos/api/KHR/khrplatform.h" "$sdk/include/KHR/"
test -f "$sdk/include/GLES2/gl2.h"
test -f "$sdk/include/KHR/khrplatform.h"

# Compatibility layout used by the port repositories' build scripts
# (bootlin/bin/aarch64-linux-gcc, sdl-sdk/headers/include, sdl-sdk/runtime/usr/lib).
mkdir -p "$sdk/bootlin/bin" "$sdk/sdl-sdk/headers/include" "$sdk/sdl-sdk/runtime/usr/lib"
printf '#!/usr/bin/env bash\nexec %q "$@"\n' "$cc" > "$sdk/bootlin/bin/aarch64-linux-gcc"
chmod 755 "$sdk/bootlin/bin/aarch64-linux-gcc"
mkdir -p "$sdk/sdl-sdk/headers/include/SDL2"
cp "$sdk/SDL2/include/"*.h "$sdk/sdl-sdk/headers/include/"
cp "$sdk/SDL2/include/"*.h "$sdk/sdl-sdk/headers/include/SDL2/"
cp -R "$sdk/include/GLES2" "$sdk/include/KHR" "$sdk/sdl-sdk/headers/include/"
cp -a "$sdk/rootfs/usr/lib/libSDL2-2.0.so.0" "$sdk/sdl-sdk/runtime/usr/lib/"
cp -a "$sdk/rootfs/usr/lib/libSDL2-2.0.so.0."* "$sdk/sdl-sdk/runtime/usr/lib/" 2>/dev/null || true
test -f "$sdk/sdl-sdk/runtime/usr/lib/libSDL2-2.0.so.0"

sdlso="$(find "$sdk/rootfs/usr/lib" -maxdepth 1 -name 'libSDL2-2.0.so.0.*' -type f -print | sort | head -1)"
[[ -n "$sdlso" && -r "$sdlso" ]]
readelf -h "$sdlso" | grep -q 'Machine:.*AArch64'
readelf -d "$sdlso" | grep -q 'Library soname: \[libSDL2-2.0.so.0\]'
flags="-I$sdk/SDL2/include -I$sdk/include"
libs="$sdlso -Wl,-rpath-link,$sdk/rootfs/lib -Wl,-rpath-link,$sdk/rootfs/usr/lib"
{
    printf 'BANANA_CC=%q\n' "$cc"
    printf 'BANANA_OBJCOPY=%q\n' "$objcopy"
    printf 'BANANA_SDL_CFLAGS=%q\n' "$flags"
    printf 'BANANA_SDL_LIBS=%q\n' "$libs"
} > "$sdk/env.sh"
printf '#include <SDL.h>\nint main(void){SDL_version v; SDL_GetVersion(&v);return v.major!=2;}\n' > "$sdk/probe.c"
# Intentionally split flags; the isolated SDK paths contain no spaces.
"$cc" $flags "$sdk/probe.c" $libs -o "$sdk/probe"
readelf -h "$sdk/probe" | grep -q 'Machine:.*AArch64'
readelf -l "$sdk/probe" | grep -q 'ld-linux-aarch64.so.1'
readelf -p .comment "$sdk/probe" | grep -qF 'GCC: (Buildroot 2021.11-18033-g83947c7bb6) 14.3.0'
echo 'PASS: pinned BananaOS 0.8.1 SDK (toolchain, rootfs, SDL2, libdrm) and firmware SDL link (no execution)'
