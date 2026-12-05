#!/usr/bin/env bash
# Build host-executable GNU MIPS binutils without root or system changes.
# stdout is the absolute prefix for build_native.py; diagnostics go to stderr.
set -euo pipefail
umask 077
version=2.40
sha=0f8a4c272d7f17f369ded10a4aca28b8e304828e95526da482b0ccc4dfc9d8e1
cache="$(printenv XDG_CACHE_HOME || true)"
if [[ -z "$cache" ]]; then cache="$HOME/.cache"; fi
base="$(realpath -m "$cache/oot-rgds-native")"
prefix="$base/mips-binutils-$version"
jobs="$(printenv JOBS || printf 4)"
case "$jobs" in ''|*[!0-9]*|0) echo 'JOBS must be positive' >&2; exit 2;; esac
case "$base" in *[[:space:]]*) echo 'Toolchain path cannot contain whitespace' >&2; exit 2;; esac
test "$(uname -s)" = Linux || { echo 'This bootstrap supports Linux hosts' >&2; exit 2; }
mkdir -p "$base"
if [[ ! -d "$prefix" ]]; then
    tmp="$(mktemp -d "$base/.bootstrap.XXXXXXXX")"
    trap 'rm -rf -- "$tmp"' EXIT
    archive="$tmp/binutils-$version.tar.xz"
    curl --fail --location --retry 2 --proto '=https' \
      "https://ftp.gnu.org/gnu/binutils/binutils-$version.tar.xz" -o "$archive" >&2
    printf '%s  %s\n' "$sha" "$archive" | sha256sum -c - >&2
    tar -xf "$archive" -C "$tmp"
    mkdir "$tmp/build" "$tmp/stage"
    (
        cd "$tmp/build"
        # Build on the host, not with the BananaOS cross compiler.
        CC=cc CXX=c++ CFLAGS='-O2 -std=gnu17' CXXFLAGS='-O2' \
          "$tmp/binutils-$version/configure" \
          --target=mips-linux-gnu --prefix="$prefix" \
          --disable-nls --disable-werror --disable-gdb --disable-gdbserver \
          --disable-sim --disable-gprof --disable-gprofng --disable-gold \
          --disable-shared --without-zstd --without-debuginfod
        make -j"$jobs" MAKEINFO=true all-gas all-ld all-binutils
        make MAKEINFO=true DESTDIR="$tmp/stage" install-gas install-ld install-binutils
    ) >&2
    # Do not overwrite a populated destination.
    mv -T "$tmp/stage$prefix" "$prefix"
fi
for tool in as ld objcopy objdump nm strip; do
    test -x "$prefix/bin/mips-linux-gnu-$tool" || {
        echo "Incomplete local toolchain: $prefix/bin/mips-linux-gnu-$tool" >&2; exit 1;
    }
done
printf '%s\n' "$prefix/bin/mips-linux-gnu-"
