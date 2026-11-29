#ifndef CARTRIDGE_H
#define CARTRIDGE_H

#include <FS.h>
#include <vector>

#include "mapper.h"
#include "mapper000.h"
#include "mapper001.h"
#include "mapper002.h"
#include "mapper003.h"
#include "mapper004.h"

class Bus;
class Cartridge
{
public:
    explicit Cartridge(File file);
    ~Cartridge();
    bool valid() const { return mapper.vtable != nullptr; }

    enum MIRROR
    {
        HORIZONTAL,
        VERTICAL,
        ONESCREEN_LOW,
        ONESCREEN_HIGH,
        HARDWARE
    };

    bool cpuRead(uint16_t addr, uint8_t& data);
	bool cpuWrite(uint16_t addr, uint8_t data);
	bool ppuRead(uint16_t addr, uint8_t& data);
    uint8_t* ppuReadPtr(uint16_t addr);
	bool ppuWrite(uint16_t addr, uint8_t data);
    void ppuScanline();
    
    uint8_t* preloadedBank(uint8_t id, uint32_t size, Mapper::ROM_TYPE type);
    void loadPRGBank(uint8_t* bank, uint16_t size, uint32_t offset);
    void loadCHRBank(uint8_t* bank, uint16_t size, uint32_t offset);
    void setMirrorMode(MIRROR mirror);
    void connectBus(Bus* n) { bus = n; }
    void IRQ();
    void clearIRQ();

    uint8_t hardware_mirror;
    uint8_t mirror = HORIZONTAL;
    

private:
	Bus* bus = nullptr;
    uint32_t prg_base;
    uint32_t chr_base;

    File rom;
    uint8_t* preloaded = nullptr;
    Mapper mapper{};
    uint8_t mapper_ID = 0;
	uint8_t number_PRG_banks = 0;
	uint8_t number_CHR_banks = 0;
};

#endif