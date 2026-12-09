#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
arduino-cli compile \
 --fqbn esp32:esp32:esp32s3:FlashSize=32M,PSRAM=opi,CDCOnBoot=cdc,PartitionScheme=app5M_fat24M_32MB \
 --output-dir build firmware/RailwayWatch
