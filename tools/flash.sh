#!/bin/sh
set -eu
if [ "$#" -ne 1 ]; then echo "Usage: $0 /dev/cu.usbmodem..." >&2; exit 1; fi
cd "$(dirname "$0")/.."
arduino-cli upload \
 --fqbn esp32:esp32:esp32s3:FlashSize=32M,PSRAM=opi,CDCOnBoot=cdc,PartitionScheme=app5M_fat24M_32MB \
 --port "$1" --input-dir build firmware/RailwayWatch
