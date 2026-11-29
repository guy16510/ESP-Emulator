# Adversarial review: Waveshare 3.49 NES firmware

## Release decision

Do not claim full-speed Super Mario Bros. 3 or merge solely on a green hosted build. The board's real display throughput, sound continuity and mapper split-scroll timing are not measurable on a GitHub-hosted x86 runner.

## Findings and remediation

| Severity | Finding | Action / evidence |
|---|---|---|
| Critical | APU used to mutate CPU cycles and read mutable mapper state from another task | CPU owns APU; PCM queue transports copies only. Actual core integration tests verify sample production. |
| High | Frame loop executed 30,008 rather than 29,780 CPU cycles | Correct NTSC scanline budget and APU clock phase, validated by synthetic core test. Odd-frame dot timing remains approximate. |
| High | LCD serialization stalled CPU, and reporting queued frames would inflate FPS | Two DMA buffers plus two owned PSRAM frame buffers; LCD worker on core 0, CPU/PPU on emulation core. No buffer reuse before completion. Bounded backpressure and synchronous fallback. Measure completed LCD FPS separately. |
| High | MMC3 mapping mode bits did not apply immediately; unbounded bank IDs and sentinel collision | Normalize IDs in both paths, skip redundant writes, initialize registers, handle allocation failure; native bank tests cover these. |
| High | MMC3 IRQ latch/reload and acknowledgment were incorrect; CPU dropped masked IRQs | Level-sensitive mapper interrupt and tested counter behavior. Actual A12/dot timing remains approximate and must be checked on SMB3. |
| High | APU status read was effectively always zero; DMC stalls could occur without reading a byte | Implement status bits, IRQ separation and conditional DMA stalls. |
| High | Original CI tested neither actual CPU/PPU/APU integration nor runtime correctness | Original synthetic MMC3 ROM, actual core, ASan and UBSan. No copyrighted ROM needed. |
| Medium | Palette index could exceed 63; repeated background palette lookup wasted cycles | Clamp palette writes; precompute four palettes per scanline. |
| Medium | Mirrored PPU registers and controller strobe/shift behavior were wrong | Normalize register addresses and test controller read sequence. |
| Medium | Audio buffer latency and lack of visibility into overload | 256-sample blocks, four DMA descriptors and bounded PCM queue; count dropped blocks and queue starvation timeouts. These counters are not direct hardware underrun measurements. |
| Medium | Volume gain could not be changed | 0–100% touch controls and mute; setting is not persisted. |
| Open | Actual board-specific LCD orientation and display tearing | Visually verify both panel revisions if available. |
| Open | True cycle-level PPU/MMC3 behavior, exact APU timing, unsupported CHR-RAM/four-screen variants | Scanline-based core remains an approximation; use dedicated conformance ROMs and physical SMB3 status-bar test before declaring compatibility. |
| Open | Mapper lifetime cleanup and general invalid ROM hardening | Current firmware holds a cartridge for its lifetime; native integration leak checking disabled, address/UB checks enabled. |
| Open | External controllers | Existing touch and BOOT/PWR mapping preserved; external GPIO pinout and debouncing require hardware design. |

## Hardware acceptance

Use the application-only binary at 0x10000 to preserve the ROM partition. Begin serial capture before reset, select your own legally obtained SMB3 ROM, and play the same gameplay segment for at least 70 seconds (the gate ignores the first two telemetry windows).

```bash
python3 watch-serial.py --port /dev/cu.usbmodem101 --seconds 90 | tee smb3.log
python3 tests/check-hardware-perf.py smb3.log
```

Default gate: at least 30 complete retained windows, each >=59 FPS displayed and emulated, <=5% late frames overall, no increase in audio drop/starvation counters after warmup, and confirmed LCD worker/PCM/PSRAM startup. Run separate captures for title screen, overworld, World 1-1, and a busy later level. Verify audio by listening, volume/mute, split status bar, scroll, sprites, controls and absence of tearing. The parser tests the telemetry gate, not the physical device.

For A/B compare the same ROM and scene with the previous firmware; its original first-60-frame metric is not a sustained comparable baseline. Capture candidate metrics and record board revision, ROM region, and binary commit SHA. Do not substitute x86 host throughput for actual ESP32 FPS.
