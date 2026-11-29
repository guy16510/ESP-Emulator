#include "bus.h"
#include "Performance.h"
#include <cassert>
#include <cstdio>
#include <chrono>

namespace {
unsigned scanlines = 0, hostDisplayedFrames = 0, audioSamples = 0, nonzeroSamples = 0, variedLines = 0;
}
void Board349::clear() {}
void Board349::drawScanlines(int first, int count, const uint16_t* pixels) {
    assert(first == int(scanlines % 240));
    assert(pixels && count == 8);
    for (int y = 0; y < count; ++y) {
        const auto* line = pixels + y * 256;
        if (std::any_of(line + 1, line + 256, [&](uint16_t pixel) { return pixel != line[0]; })) ++variedLines;
    }
    scanlines += count;
    if (first + count == 240) ++hostDisplayedFrames;
}
int Board349::volumePercent() { return 100; }
void Board349::enqueueAudio(const uint16_t* stereo) {
    for (unsigned i = 0; i < AUDIO_BUFFER_SIZE; ++i) {
        assert(stereo[2 * i] == stereo[2 * i + 1]);
        if (stereo[2 * i]) ++nonzeroSamples;
    }
    audioSamples += AUDIO_BUFFER_SIZE;
}

int main() {
    // Original synthetic iNES MMC3 program; not a commercial ROM.
    std::vector<uint8_t> rom(16 + 2 * 16384 + 8192, 0);
    rom[0]='N'; rom[1]='E'; rom[2]='S'; rom[3]=0x1a;
    rom[4]=2; rom[5]=1; rom[6]=0x40;
    const uint8_t program[] = {
        0x78,                    // SEI
        0xa9, 0x01, 0x8d, 0x15, 0x40, // enable pulse channel
        0xa9, 0xbf, 0x8d, 0x00, 0x40, // duty and constant volume
        0xa9, 0x80, 0x8d, 0x02, 0x40, // frequency
        0xa9, 0x08, 0x8d, 0x03, 0x40, // length
        0xa9, 0x08, 0x8d, 0x01, 0x20, // background rendering
        0xe6, 0x00,              // INC $00
        0x4c, 0x1a, 0xe0         // JMP $e01a (INC)
    };
    std::copy_n(program, sizeof(program), rom.data() + 16 + 3 * 8192);
    for (int row = 0; row < 8; ++row) rom[16 + 32768 + row] = 0xaa;
    // NMI/reset/IRQ vectors all point to the fixed last PRG bank.
    for (int i = 0; i < 3; ++i) { rom[16+32768-6+i*2]=0; rom[16+32768-5+i*2]=0xe0; }
    Cartridge cart(File(std::move(rom)));
    assert(cart.valid());
    Board349 board;
    Bus bus;
    bus.insertCartridge(&cart);
    bus.connectScreen(&board);
    bus.reset();
    assert(bus.cpu.PC == 0xe000);
    bus.controller = Bus::A | Bus::Right;
    bus.cpuWrite(0x4016, 1);
    assert((bus.cpuRead(0x4016) & 1) == 1);
    bus.cpuWrite(0x4016, 0);
    for (int i=0; i<8; ++i) assert((bus.cpuRead(0x4016)&1) == ((bus.controller>>i)&1));
    assert((bus.cpuRead(0x4016)&1) == 1);
    bus.cpuWrite(0x3ffe, 0x3f); // mirror of PPUADDR
    bus.cpuWrite(0x3ffe, 0x00);
    bus.cpuWrite(0x3fff, 0xff); // palette write clamps to 6 bits
    bus.cpuWrite(0x3ffe, 0x3f);
    bus.cpuWrite(0x3ffe, 0x00);
    assert(bus.cpuRead(0x3fff) == 0x3f);
    bus.cpuWrite(0x2006, 0x3f); bus.cpuWrite(0x2006, 0x01); bus.cpuWrite(0x2007, 0x21);
    bus.cpuWrite(0x2006, 0x20); bus.cpuWrite(0x2006, 0x00);
    const auto begin = std::chrono::steady_clock::now();
    for (int frame=0; frame<60; ++frame) bus.clock();
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
    assert(hostDisplayedFrames == 60 && scanlines == 14400);
    // 60 frames at 29,780 cycles, half-rate APU, 48 kHz, rounded to complete PCM blocks.
    const unsigned expected = (uint64_t(60)*NesPerf::FrameCycles/2*48000)/894886;
    assert(audioSamples <= expected && expected-audioSamples <= AUDIO_BUFFER_SIZE+1);
    assert(nonzeroSamples > 0);
    assert(variedLines > 0);
    assert(bus.cpu.PC >= 0xe01a && bus.cpu.PC <= 0xe01f);
    // Actual bus and APU status: a one-byte DMC sample asserts IRQ, disable acknowledges.
    bus.cpuWrite(0x4010, 0x80); bus.cpuWrite(0x4012, 0); bus.cpuWrite(0x4013, 0);
    bus.cpuWrite(0x4015, 0x10);
    assert(bus.cpuRead(0x4015) & 0x80);
    assert(bus.cpuRead(0x4015) & 0x80);
    bus.cpuWrite(0x4015, 0);
    assert(!(bus.cpuRead(0x4015) & 0x80));
    bus.cpu.status &= ~Cpu6502::I;
    bus.cpu.cycles = 0;
    bus.IRQ();
    bus.cpu.clock(1);
    assert(bus.cpu.PC == 0xe000 && (bus.cpu.status & Cpu6502::I));
    bus.clearIRQ();
    std::printf("Core integration: %u frames, %u PCM samples (%u nonzero), host throughput %.1f FPS (not ESP32 FPS)\n",
        hostDisplayedFrames, audioSamples, nonzeroSamples, 60/elapsed);
}
