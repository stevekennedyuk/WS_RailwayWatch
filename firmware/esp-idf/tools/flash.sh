#!/bin/sh
set -eu
if [ "$#" -ne 1 ]; then echo "Usage: $0 /dev/cu.usbmodem..." >&2; exit 1; fi
cd "$(dirname "$0")/.."
idf.py -p "$1" flash
