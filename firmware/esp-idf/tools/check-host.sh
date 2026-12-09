#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-host
flags='-std=c17 -D_POSIX_C_SOURCE=200809L -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined'
for source in watch_core watch_draw font12; do
    cc $flags -I components/watch_core/include -c "components/watch_core/$source.c" -o "build-host/$source.o"
done
cc $flags -I components/watch_core/include tests/core_test.c build-host/watch_core.o build-host/watch_draw.o build-host/font12.o -lm -o build-host/core_test
build-host/core_test build-host/watch-face.ppm
# When inside the repository, compare directly with its retained Arduino renderer.
if [ -d ../RailwayWatch ]; then
    c++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
        -I components/watch_core/include -I ../RailwayWatch tests/render_parity.cpp \
        build-host/watch_core.o build-host/watch_draw.o build-host/font12.o -o build-host/render_parity
    build-host/render_parity
fi
