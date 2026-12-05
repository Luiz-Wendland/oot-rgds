#!/bin/sh
# Independent ROM-free host fixture. Does not change the shared build files.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
${CC:-cc} -O2 -std=c11 -Wall -Wextra -Werror -Icontracts -Iport -Icontracts/sdl2 \
    port/banana_audio.c tests/banana_audio_signal_fixture.c \
    ${SDL_TEST_LIBS:--l:libSDL2-2.0.so.0} -o build/banana_audio_signal_fixture
SDL_AUDIODRIVER=dummy ./build/banana_audio_signal_fixture
