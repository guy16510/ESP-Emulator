#include "cartridge.h"
#include "bus.h"
#include "Performance.h"

Cartridge::Cartridge(File file) : rom(std::move(file))
{
    struct cartridge_header
    {
        char name[4];
        uint8_t PRG_ROM_chunks;
        uint8_t CHR_ROM_chunks;
        uint8_t mapper1;
        uint8_t mapper2;
        uint8_t PRG_RAM_size;
        uint8_t tv_system;
        uint8_t tv_system2;
        char unused[5];
    } header;

    if (!rom || rom.read(reinterpret_cast<uint8_t*>(&header), sizeof(header)) != sizeof(header)
        || memcmp(header.name, "NES\x1a", 4) != 0 || header.PRG_ROM_chunks == 0
        || (header.mapper2 & 0x0c) == 0x08) return;

	mapper_ID = (header.mapper2 & 0xF0) | header.mapper1 >> 4;
    hardware_mirror = (header.mapper1 & 0x01) ? VERTICAL : HORIZONTAL;

    number_PRG_banks = header.PRG_ROM_chunks;
    number_CHR_banks = header.CHR_ROM_chunks;

    prg_base = sizeof(cartridge_header) + (header.mapper1 & 0x04 ? 512 : 0);
    chr_base = prg_base + (number_PRG_banks * 16384);
    if (rom.size() < chr_base + number_CHR_banks * 8192u) return;
    // Only the standard CHR-ROM MMC3 layout is supported; reject CHR-RAM/oversized variants.
    if (mapper_ID == 4 && (!number_CHR_banks || number_PRG_banks > 32 || number_CHR_banks > 32)) return;
    // MMC3 games switch CHR/PRG banks frequently. Keep ROM in PSRAM if available.
    if (mapper_ID == 4 && number_CHR_banks != 0) {
        const size_t bytes = size_t(number_PRG_banks) * 16384 + size_t(number_CHR_banks) * 8192;
        preloaded = static_cast<uint8_t*>(ps_malloc(bytes));
        if (preloaded && (!rom.seek(prg_base) || rom.read(preloaded, bytes) != bytes)) {
            free(preloaded);
            preloaded = nullptr;
        }
        Serial.printf("MMC3 ROM preload: %s (%u bytes)\n", preloaded ? "PSRAM" : "LittleFS fallback", unsigned(bytes));
    }
    switch (mapper_ID)
    {
        case 0: mapper = createMapper000(number_PRG_banks, number_CHR_banks, this); break;
        case 1: mapper = createMapper001(number_PRG_banks, number_CHR_banks, this); break;
        case 2: mapper = createMapper002(number_PRG_banks, number_CHR_banks, this); break;
        case 3: mapper = createMapper003(number_PRG_banks, number_CHR_banks, this); break;
        case 4: mapper = createMapper004(number_PRG_banks, number_CHR_banks, this); break;
    }
}

Cartridge::~Cartridge()
{
    free(preloaded);
}

IRAM_ATTR uint8_t* Cartridge::preloadedBank(uint8_t id, uint32_t size, Mapper::ROM_TYPE type)
{
    if (!preloaded || !size) return nullptr;
    const uint32_t prgBytes = uint32_t(number_PRG_banks) * 16384;
    const uint32_t bytes = type == Mapper::PRG_ROM ? prgBytes : uint32_t(number_CHR_banks) * 8192;
    const uint32_t banks = bytes / size;
    if (!banks) return nullptr;
    const uint32_t offset = NesPerf::bankOffset(id, size, bytes);
    return preloaded + (type == Mapper::PRG_ROM ? 0 : prgBytes) + offset;
}


IRAM_ATTR bool Cartridge::cpuRead(uint16_t addr, uint8_t& data)
{
	return mapper.vtable->cpuRead(&mapper, addr, data);
}

IRAM_ATTR bool Cartridge::cpuWrite(uint16_t addr, uint8_t data)
{
	return mapper.vtable->cpuWrite(&mapper, addr, data);
}

IRAM_ATTR bool Cartridge::ppuRead(uint16_t addr, uint8_t& data)
{
	return mapper.vtable->ppuRead(&mapper, addr, data);
}

IRAM_ATTR bool Cartridge::ppuWrite(uint16_t addr, uint8_t data)
{
	return mapper.vtable->ppuWrite(&mapper, addr, data);	
}

IRAM_ATTR uint8_t* Cartridge::ppuReadPtr(uint16_t addr)
{
	return mapper.vtable->ppuReadPtr(&mapper, addr);
}

void Cartridge::ppuScanline()
{
    if (mapper.vtable->scanline)
        mapper.vtable->scanline(&mapper);
}

IRAM_ATTR void Cartridge::loadPRGBank(uint8_t* bank, uint16_t size, uint32_t offset)
{
    rom.seek(prg_base + offset);
    rom.read(bank, size);
}

IRAM_ATTR void Cartridge::loadCHRBank(uint8_t* bank, uint16_t size, uint32_t offset)
{
    rom.seek(chr_base + offset);
    rom.read(bank, size);
}

IRAM_ATTR void Cartridge::setMirrorMode(MIRROR mirror)
{
    bus->setPPUMirrorMode(mirror);
}

void Cartridge::IRQ()
{
    bus->IRQ();
}
void Cartridge::clearIRQ() { bus->clearIRQ(); }
