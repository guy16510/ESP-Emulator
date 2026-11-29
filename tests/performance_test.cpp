#include "Performance.h"
#include "cartridge.h"
#include <cassert>
#include <cstdio>
#include <array>
#include <algorithm>

namespace {
std::array<uint8_t, 32 * 8192> prg{};
std::array<uint8_t, 128 * 1024> chr{};
bool usePreload = false;
unsigned reads = 0;
unsigned irqCount = 0, irqClears = 0;
}

Cartridge::Cartridge(File) {}
Cartridge::~Cartridge() {}
void Cartridge::loadPRGBank(uint8_t* dest, uint16_t size, uint32_t offset) {
    assert(offset + size <= prg.size());
    std::copy_n(prg.data() + offset, size, dest);
    ++reads;
}
void Cartridge::loadCHRBank(uint8_t* dest, uint16_t size, uint32_t offset) {
    assert(offset + size <= chr.size());
    std::copy_n(chr.data() + offset, size, dest);
    ++reads;
}
uint8_t* Cartridge::preloadedBank(uint8_t id, uint32_t size, Mapper::ROM_TYPE type) {
    if (!usePreload) return nullptr;
    return type == Mapper::PRG_ROM
        ? prg.data() + NesPerf::bankOffset(id, size, prg.size())
        : chr.data() + NesPerf::bankOffset(id, size, chr.size());
}
void Cartridge::setMirrorMode(MIRROR mode) { mirror = mode; }
void Cartridge::IRQ() { ++irqCount; }
void Cartridge::clearIRQ() { ++irqClears; }

static void testMapper(bool preload) {
    usePreload = preload;
    reads = 0;
    Cartridge cart(File{});
    Mapper mapper = createMapper004(16, 16, &cart);
    const auto& ops = *mapper.vtable;
    auto cpu = [&](uint16_t address) {
        uint8_t data = 0xff;
        assert(ops.cpuRead(&mapper, address, data));
        return data;
    };
    auto ppu = [&](uint16_t address) {
        uint8_t data = 0xff;
        assert(ops.ppuRead(&mapper, address, data));
        assert(*ops.ppuReadPtr(&mapper, address) == data);
        return data;
    };
    auto select = [&](uint8_t reg, uint8_t value) {
        ops.cpuWrite(&mapper, 0x8000, reg);
        ops.cpuWrite(&mapper, 0x8001, value);
    };
    assert(cpu(0xc000) == 30 && cpu(0xe000) == 31);
    assert(ppu(0x400) == 1 && ppu(0x1000) == 4);
    select(6, 7);
    select(7, 13);
    assert(cpu(0x8000) == 7 && cpu(0xa000) == 13);
    select(0, 14);
    assert(ppu(0) == 14 && ppu(0x400) == 15);
    select(0x86, 9);
    assert(ppu(0x1000) == 14 && ppu(0x1400) == 15);
    ops.cpuWrite(&mapper, 0x8000, 0x46); // mode bits must take effect before bank data write
    assert(cpu(0x8000) == 30 && cpu(0xc000) == 9);
    select(0x46, 11);
    assert(cpu(0x8000) == 30 && cpu(0xc000) == 11);
    for (uint8_t i = 0; i < 32; ++i) {
        select(6, i);
        assert(cpu(0x8000) == i);
        select(2, i);
        assert(ppu(0x1000) == i);
    }
    select(6, 63);
    assert(cpu(0x8000) == 31);
    select(2, 255);
    assert(ppu(0x1000) == 127);
    const unsigned before = reads;
    select(2, 255);
    assert(reads == before);
    ops.cpuWrite(&mapper, 0x6000, 0x5a);
    assert(cpu(0x6000) == 0x5a);
    ops.cpuWrite(&mapper, 0xa000, 1);
    assert(cart.mirror == Cartridge::HORIZONTAL);
    irqCount = irqClears = 0;
    ops.cpuWrite(&mapper, 0xc000, 2);
    ops.cpuWrite(&mapper, 0xc001, 0);
    ops.cpuWrite(&mapper, 0xe001, 0);
    ops.scanline(&mapper);
    ops.scanline(&mapper);
    assert(irqCount == 0);
    ops.scanline(&mapper);
    assert(irqCount == 1);
    ops.cpuWrite(&mapper, 0xe000, 0);
    assert(irqClears == 1);
    ops.scanline(&mapper); ops.scanline(&mapper); ops.scanline(&mapper);
    assert(irqCount == 1);
    ops.cpuWrite(&mapper, 0xc000, 0);
    ops.cpuWrite(&mapper, 0xc001, 0);
    ops.cpuWrite(&mapper, 0xe001, 0);
    ops.scanline(&mapper);
    assert(irqCount == 2);
    assert(preload ? reads == 0 : reads > 0);
    std::printf("MMC3 %s: %u synthetic bank reads\n", preload ? "preloaded" : "cached", reads);
}

int main() {
    for (size_t i = 0; i < prg.size(); ++i) prg[i] = i / 8192;
    for (size_t i = 0; i < chr.size(); ++i) chr[i] = i / 1024;
    static_assert(NesPerf::GameLeft == 170);
    static_assert(NesPerf::FrameCycles == 29780);
    constexpr auto map = NesPerf::makeXMap();
    for (int x = 0; x < 300; ++x) assert(map[x] == NesPerf::sourcePixel(x));
    static_assert(NesPerf::sourcePixel(299) == 255);
    static_assert(NesPerf::bankOffset(255, 1024, 128 * 1024) == 127 * 1024);
    const auto pages = NesPerf::pageAddress(170, 300);
    assert((pages == std::array<uint8_t, 4>{0, 170, 1, 213}));
    assert((NesPerf::pageAddress(0, 640) == std::array<uint8_t, 4>{0, 0, 2, 127}));
    for (int x = 0; x < 300; ++x) assert(NesPerf::sourcePixel(x) >= 0 && NesPerf::sourcePixel(x) < 256);
    assert(NesPerf::volumeTouch(492, 32) == -1);
    assert(NesPerf::volumeTouch(580, 32) == 1);
    assert(NesPerf::volumeTouch(580, 82) == 0);
    assert(NesPerf::volumeTouch(520, 82) == 0);
    assert(NesPerf::scaleSample(-32768, 100) == -32768);
    assert(NesPerf::scaleSample(32767, 100) == 32767);
    assert(NesPerf::scaleSample(-12345, 0) == 0);
    assert(NesPerf::scaleSample(-1000, 50) == -500);
    assert(NesPerf::scaleSample(1000, 110) == 1000);
    assert(NesPerf::clampVolume(-10) == 0);
    assert(NesPerf::clampVolume(110) == 100);
    Cartridge unsupported(File{});
    assert(!createMapper004(16, 0, &unsupported).vtable);
    testMapper(false);
    testMapper(true);
    std::puts("Host regression tests passed");
}
