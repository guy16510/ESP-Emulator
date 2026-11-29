# ESP-Emulator

An Anemoia-ESP32 port for the Waveshare ESP32-S3-Touch-LCD-3.49. The firmware loads NES games from an internal LittleFS partition. Use the touchscreen for the D-pad and A/B, BOOT for Start, and PWR for Select. Audio uses the ES8311 and a speaker connected to the rear two-pin connector.

## Build

Install Arduino CLI and the Espressif ESP32 Arduino core version 3.3.0. Clone [Adafruit GFX](https://github.com/adafruit/Adafruit-GFX-Library) into `libraries/Adafruit_GFX` and [Adafruit BusIO](https://github.com/adafruit/Adafruit_BusIO) into `libraries/Adafruit_BusIO`. Run `zsh build-anemoia.sh`.

## Load games

Pack your own ROMs at the filesystem root using `mklittlefs -c nes -b 4096 -p 256 -s 10354688 nes-games-littlefs.bin`. Use short filenames such as `My_Game.nes`. On the ESP32-S3 with 16 MB flash, the merged firmware image goes at `0x0` for initial setup and the generated LittleFS image goes at `0x610000`. The merged image covers the flash, so write it before the ROM image. For later application-only updates, write `build/Anemoia-ESP32.ino.bin` at `0x10000`.

## Credits

Based on [Shim06/Anemoia-ESP32](https://github.com/Shim06/Anemoia-ESP32) via [VaAndCob/Anemoia-ESP32-S3](https://github.com/VaAndCob/Anemoia-ESP32-S3). See [GPL-3.0 license](LICENSE).

## Gameplay performance and volume

Use the two touch buttons above A/B to decrease or increase volume by 10%, from mute to full volume. The initial game volume is 70%. Start/Select and D-pad/A/B retain their existing locations. Volume is not persisted between boots. The startup tone is unchanged.

Normal gameplay updates only the 300 × 172 game area, leaving the controls untouched. This reduces the LCD payload by 53.125% (220160 to 103200 bytes per frame); it is not a measured FPS improvement. MMC3 cartridges with CHR ROM are preloaded into PSRAM, avoiding LittleFS bank reads during gameplay when preload succeeds, and avoiding redundant 170 KiB bank-cache allocations. On preload failure the existing bank cache is used.

CI builds the board firmware and runs native regression tests using synthetic mapper banks (no commercial ROM is included). See [Actions](https://github.com/guy16510/ESP-Emulator/actions). Use the application-only binary at 0x10000 to preserve existing ROM storage. The merged image erases the ROM partition and is for initial setup only.

### Hardware acceptance test (Super Mario Bros. 3)

1. Flash only the app binary and use your own legally obtained ROM. Capture serial at 115200 baud. Confirm `MMC3 ROM preload: PSRAM`.
2. Run the same ROM on baseline and candidate firmware. Compare the title screen, overworld and World 1-1 for at least 60 seconds each. On baseline the first-60-frame FPS is only a startup measure.
3. Candidate emits FPS, average input time, average emulation+LCD time, worst active frame time and over-budget counts every 120 frames. Aim for 60.1 FPS and active work under 16639 us, without changing emulation timing or skipping frames.
4. Verify scrolling, status bar, sprites, controls and audio. Tap volume down to 0%, up to 100%, and hold D-pad+A/B to check multitouch. Confirm controls stay visible when the game region refreshes.

Native tests are not ESP32 hardware benchmarks; actual display address/orientation, frame rate and audio must be checked on the board.

### Adversarial hardening

The display pipelines two 64-column internal DMA buffers and uses two independently owned PSRAM game frames (about 202 KiB total) to overlap display transfer with CPU/PPU work. The display worker returns each buffer only after DMA completes. The producer blocks if the LCD falls behind rather than skipping frames. If allocation or task creation fails, the synchronous display path remains available. Serial reports completed LCD FPS separately from emulated FPS and queue backpressure. APU state and DMC reads stay on the emulation core; a separate task consumes copied PCM blocks only. Serial telemetry includes cumulative audio drops and queue starvation timeouts. The NTSC frame budget is 29,780 CPU cycles (previously 30,008). MMC3 bank changes normalize IDs, take mode bits immediately, and skip duplicate writes. The PPU precomputes background palette colors per scanline. Native CI also executes the actual CPU, PPU, APU, bus and cartridge with an original synthetic MMC3 ROM under address/undefined-behavior sanitizers. Host throughput is diagnostic only, not a board benchmark.

Limitations: scanline-granularity PPU/MMC3 IRQ timing remains approximate; unsupported MMC3 CHR-RAM and oversized variants are rejected rather than risking invalid reads. No actual SMB3 ROM is shipped or tested in public CI. The emulator still needs physical verification for LCD orientation, audio underruns, sustained speed and the status-bar split. External physical controllers are not implemented; full-frame concurrent output is implemented but requires hardware validation.

See [ADVERSARIAL-REVIEW.md](ADVERSARIAL-REVIEW.md) for findings, release blockers and the automated hardware log acceptance gate.
