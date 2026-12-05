#!/usr/bin/env bash
# Download only the signed Ubuntu arm64 SDL development package. No foreign
# runtime install, no global dpkg architecture changes, no mock headers.
set -euo pipefail
dest="$(realpath -m "$1")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/lists/partial" "$work/download" "$dest"
chmod 755 "$work" "$work/lists" "$work/download"
. /etc/os-release
case "$VERSION_CODENAME" in noble) ;; *) echo "Unsupported CI distro" >&2; exit 1;; esac
printf '%s\n' 'deb [arch=arm64 signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] https://ports.ubuntu.com/ubuntu-ports noble main universe' > "$work/arm64.list"
opts=(-o "Dir::Etc::sourcelist=$work/arm64.list"
      -o 'Dir::Etc::sourceparts=-'
      -o "Dir::State::lists=$work/lists"
      -o 'APT::Architecture=arm64'
      -o 'APT::Architectures::=arm64'
      -o 'Acquire::Languages=none')
sudo apt-get "${opts[@]}" update
(cd "$work/download"; apt-get "${opts[@]}" download libsdl2-dev:arm64)
packages=("$work/download"/libsdl2-dev_*_arm64.deb)
test "${#packages[@]}" = 1
test "$(dpkg-deb -f "${packages[0]}" Architecture)" = arm64
dpkg-deb -x "${packages[0]}" "$dest"
test -f "$dest/usr/include/SDL2/SDL.h"
