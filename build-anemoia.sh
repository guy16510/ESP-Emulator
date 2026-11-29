#!/bin/zsh
set -eu
cd "${0:A:h}"
arduino-cli compile --fqbn esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,CDCOnBoot=cdc,USBMode=hwcdc,PartitionScheme=app3M_fat9M_16MB \
  --libraries "$PWD/libraries" --build-path "$PWD/build" \
  --build-property 'compiler.optimization_flags=-O3 -ffunction-sections -fdata-sections' \
  "$PWD/Anemoia-ESP32"
