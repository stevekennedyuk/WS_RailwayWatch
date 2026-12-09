#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g \
 -I firmware/RailwayWatch tests/core_tests.cpp firmware/RailwayWatch/font12.cpp -o build/core_tests
build/core_tests build/watch-face.ppm
