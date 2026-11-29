#pragma once
#include <array>
#include <cstdint>

namespace NesPerf {
constexpr int GameWidth = 300;
constexpr int GameLeft = (640 - GameWidth) / 2;
constexpr int sourcePixel(int x) { return x * 256 / GameWidth; }
constexpr auto makeXMap() {
    std::array<uint16_t, GameWidth> result{};
    for (int i = 0; i < GameWidth; ++i) result[i] = sourcePixel(i);
    return result;
}
constexpr int FrameUs = 16639;
constexpr int VBlankCycles = 2273;
constexpr int FrameCycles = 80 * (113 + 114 + 114) + 113 + VBlankCycles + 114;
constexpr int clampVolume(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }
constexpr int16_t scaleSample(int16_t sample, int volume) {
    return static_cast<int16_t>(int32_t(sample) * clampVolume(volume) / 100);
}
constexpr int volumeTouch(int x, int y) {
    return y >= 24 && y < 47 ? (x >= 486 && x < 556 ? -1 : x >= 568 && x < 638 ? 1 : 0) : 0;
}
constexpr uint32_t bankOffset(uint8_t id, uint32_t size, uint32_t bytes) {
    return size && bytes >= size ? (uint32_t(id) % (bytes / size)) * size : 0;
}
constexpr std::array<uint8_t, 4> pageAddress(int left, int width) {
    const int end = left + width - 1;
    return {uint8_t(left >> 8), uint8_t(left), uint8_t(end >> 8), uint8_t(end)};
}
}
