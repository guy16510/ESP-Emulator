# ESP-Emulator

An Anemoia-ESP32 port for the Waveshare ESP32-S3-Touch-LCD-3.49. The firmware loads NES games from an internal LittleFS partition. Use the touchscreen for the D-pad and A/B, BOOT for Start, and PWR for Select. Audio uses the ES8311 and a speaker connected to the rear two-pin connector.

## Build

Install Arduino CLI and the Espressif ESP32 Arduino core version 3.3.0. Clone [Adafruit GFX](https://github.com/adafruit/Adafruit-GFX-Library) into `libraries/Adafruit_GFX` and [Adafruit BusIO](https://github.com/adafruit/Adafruit_BusIO) into `libraries/Adafruit_BusIO`. Run `zsh build-anemoia.sh`.

## Load games

Pack your own ROMs at the filesystem root using `mklittlefs -c nes -b 4096 -p 256 -s 10354688 nes-games-littlefs.bin`. Use short filenames such as `My_Game.nes`. On the ESP32-S3 with 16 MB flash, the merged firmware image goes at `0x0` for initial setup and the generated LittleFS image goes at `0x610000`. The merged image covers the flash, so write it before the ROM image. For later application-only updates, write `build/Anemoia-ESP32.ino.bin` at `0x10000`.

## Credits

Based on [Shim06/Anemoia-ESP32](https://github.com/Shim06/Anemoia-ESP32) via [VaAndCob/Anemoia-ESP32-S3](https://github.com/VaAndCob/Anemoia-ESP32-S3). See [GPL-3.0 license](LICENSE).
