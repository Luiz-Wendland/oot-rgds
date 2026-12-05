#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
${CC:-cc} -O2 -std=c11 -Wall -Wextra -Werror -Iport \
    tests/banana_physical_input_fixture.c -o build/banana_physical_input_fixture
./build/banana_physical_input_fixture
