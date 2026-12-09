#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
idf.py "$@" build
