#include "mapper004.h"
#include "cartridge.h"

struct Mapper004_state
{
    Cartridge* cart;
    uint8_t number_PRG_banks;
    uint8_t number_CHR_banks;
    uint8_t* RAM;

	uint8_t bank_register[8] = {0, 2, 4, 5, 6, 7, 0, 0};
    uint8_t* ptr_PRG_bank_8K[4];
    uint8_t* ptr_CHR_bank_1K[8];

    Bank PRG_banks_8K[MAPPER004_NUM_PRG_BANKS_8K];
    Bank CHR_banks_1K[MAPPER004_NUM_CHR_BANKS_1K];
    BankCache PRG_cache_8K;
    BankCache CHR_cache_1K;

	uint8_t bank_select = 0x00; // Bank select register
    uint8_t bank_data = 0x00; // Bank data register
	uint8_t IRQ_latch = 0x00; // IRQ latch register
	uint8_t IRQ_counter = 0x00;
	bool IRQ_reload = false;
    bool IRQ_enable = false; // IRQ enable/disable register

    uint8_t PRG_ROM_bank_mode = 0;
	uint8_t CHR_ROM_bank_mode = 0;

	static constexpr Cartridge::MIRROR mirror[2] = 
    {
        Cartridge::MIRROR::VERTICAL,
        Cartridge::MIRROR::HORIZONTAL
    };
};

// Normalize bank IDs before either the direct or cached lookup.
static inline uint8_t* prgBank(Mapper004_state* state, unsigned id) {
    return getBank(&state->PRG_cache_8K, id % (unsigned(state->number_PRG_banks) * 2), Mapper::PRG_ROM);
}
static inline uint8_t* chrBank(Mapper004_state* state, unsigned id) {
    return getBank(&state->CHR_cache_1K, id % (unsigned(state->number_CHR_banks) * 8), Mapper::CHR_ROM);
}
static void refreshBanks(Mapper004_state* state) {
		if (state->CHR_ROM_bank_mode)
		{
			state->ptr_CHR_bank_1K[0] = chrBank(state, state->bank_register[2]);
			state->ptr_CHR_bank_1K[1] = chrBank(state, state->bank_register[3]);
			state->ptr_CHR_bank_1K[2] = chrBank(state, state->bank_register[4]);
			state->ptr_CHR_bank_1K[3] = chrBank(state, state->bank_register[5]);
			state->ptr_CHR_bank_1K[4] = chrBank(state, (state->bank_register[0] & 0xFE));
			state->ptr_CHR_bank_1K[5] = chrBank(state, (state->bank_register[0] & 0xFE) + 1);
			state->ptr_CHR_bank_1K[6] = chrBank(state, (state->bank_register[1] & 0xFE));
			state->ptr_CHR_bank_1K[7] = chrBank(state, (state->bank_register[1] & 0xFE) + 1);
		}
		else
		{
			state->ptr_CHR_bank_1K[0] = chrBank(state, (state->bank_register[0] & 0xFE));
			state->ptr_CHR_bank_1K[1] = chrBank(state, (state->bank_register[0] & 0xFE) + 1);
			state->ptr_CHR_bank_1K[2] = chrBank(state, (state->bank_register[1] & 0xFE));
			state->ptr_CHR_bank_1K[3] = chrBank(state, (state->bank_register[1] & 0xFE) + 1);
			state->ptr_CHR_bank_1K[4] = chrBank(state, state->bank_register[2]);
			state->ptr_CHR_bank_1K[5] = chrBank(state, state->bank_register[3]);
			state->ptr_CHR_bank_1K[6] = chrBank(state, state->bank_register[4]);
			state->ptr_CHR_bank_1K[7] = chrBank(state, state->bank_register[5]);
		}

		if (state->PRG_ROM_bank_mode)
		{
			state->ptr_PRG_bank_8K[0] = prgBank(state, (state->number_PRG_banks * 2) - 2);
			state->ptr_PRG_bank_8K[2] = prgBank(state, state->bank_register[6] & 0x3F);
		}
		else
		{
			state->ptr_PRG_bank_8K[0] = prgBank(state, state->bank_register[6] & 0x3F);
			state->ptr_PRG_bank_8K[2] = prgBank(state, (state->number_PRG_banks * 2) - 2);
		}
		state->ptr_PRG_bank_8K[1] = prgBank(state, state->bank_register[7] & 0x3F);
		state->ptr_PRG_bank_8K[3] = prgBank(state, (state->number_PRG_banks * 2) - 1);
}

IRAM_ATTR bool Mapper004_cpuRead(Mapper* mapper, uint16_t addr, uint8_t& data)
{
	if (addr < 0x6000) return false;

    Mapper004_state* state = (Mapper004_state*)mapper->state;
    if (addr < 0x8000) 
	{
		data = state->RAM[addr & 0x1FFF];
		return true;
	}   

    uint8_t bank = (addr >> 13) & 0x03;
    data = state->ptr_PRG_bank_8K[bank][addr & 0x1FFF];
    return true;
}

IRAM_ATTR bool Mapper004_cpuWrite(Mapper* mapper, uint16_t addr, uint8_t data)
{
    if (addr < 0x6000) return false;

    Mapper004_state* state = (Mapper004_state*)mapper->state;
    if (addr < 0x8000)
	{
		state->RAM[addr & 0x1FFF] = data;
		return true;
	}

	// Bank select (even address) | Bank data (odd address)
	switch (addr & 0xE001)
	{
    case 0x8000: {
        const bool changed = state->PRG_ROM_bank_mode != ((data >> 6) & 1) ||
                             state->CHR_ROM_bank_mode != ((data >> 7) & 1);
        state->bank_select = data & 7;
        state->PRG_ROM_bank_mode = (data >> 6) & 1;
        state->CHR_ROM_bank_mode = (data >> 7) & 1;
        if (changed) refreshBanks(state);
        break;
    }

	case 0x8001:
        if (state->bank_register[state->bank_select] == data) break;
		state->bank_register[state->bank_select] = data;

        refreshBanks(state);
		break;

	// Mirroring (even address)
	case 0xA000:
        state->cart->setMirrorMode(state->mirror[data & 0x01]);
		break;

	// IRQ latch (even address) | IRQ reload (odd address)
	case 0xC000:
		state->IRQ_latch = data;
		break;
	
	case 0xC001:
		state->IRQ_reload = true;
		break;

	// IRQ disable (even address) | IRQ enable (odd address)
	case 0xE000:
		state->IRQ_enable = false;
        state->cart->clearIRQ();
		break;

	case 0xE001:
		state->IRQ_enable = true;
		break;
	}

	return false;
}

IRAM_ATTR bool Mapper004_ppuRead(Mapper* mapper, uint16_t addr, uint8_t& data)
{
    if (addr > 0x1FFF) return false;

    Mapper004_state* state = (Mapper004_state*)mapper->state;
    uint8_t bank = (addr >> 10) & 0x07;
	data = state->ptr_CHR_bank_1K[bank][addr & 0x03FF];
    return true;
}

IRAM_ATTR bool Mapper004_ppuWrite(Mapper* mapper, uint16_t addr, uint8_t data)
{
	return false;
}

IRAM_ATTR uint8_t* Mapper004_ppuReadPtr(Mapper* mapper, uint16_t addr)
{
	if (addr > 0x1FFF) return nullptr;

    Mapper004_state* state = (Mapper004_state*)mapper->state;
    uint8_t bank = (addr >> 10) & 0x07;
	return &state->ptr_CHR_bank_1K[bank][addr & 0x03FF];
}

IRAM_ATTR void Mapper004_scanline(Mapper* mapper)
{
    Mapper004_state* state = (Mapper004_state*)mapper->state;
	if (state->IRQ_counter == 0 || state->IRQ_reload)
        state->IRQ_counter = state->IRQ_latch;
    else
        --state->IRQ_counter;
    state->IRQ_reload = false;
    if (state->IRQ_counter == 0 && state->IRQ_enable)
        state->cart->IRQ();
}

const MapperVTable Mapper004_vtable = {
    Mapper004_cpuRead,
    Mapper004_cpuWrite,
    Mapper004_ppuRead,
    Mapper004_ppuWrite,
    Mapper004_ppuReadPtr,
	Mapper004_scanline,
};

Mapper createMapper004(uint8_t PRG_banks, uint8_t CHR_banks, Cartridge* cart)
{
    if (!PRG_banks || !CHR_banks || PRG_banks > 32 || CHR_banks > 32) return Mapper{};
    Mapper mapper;
    mapper.vtable = &Mapper004_vtable; 
    Mapper004_state* state = new Mapper004_state{};
    state->number_PRG_banks = PRG_banks;
    state->number_CHR_banks = CHR_banks;
    state->cart = cart;

    bankInit(&state->PRG_cache_8K, state->PRG_banks_8K, MAPPER004_NUM_PRG_BANKS_8K, 8*1024, cart, cart->preloadedBank(0, 8*1024, Mapper::PRG_ROM) != nullptr);
    bankInit(&state->CHR_cache_1K, state->CHR_banks_1K, MAPPER004_NUM_CHR_BANKS_1K, 1*1024, cart, cart->preloadedBank(0, 1*1024, Mapper::CHR_ROM) != nullptr);
    state->RAM = (uint8_t*)calloc(1, 8*1024);

    // Check every fallback allocation before using it.
    bool ok = state->RAM != nullptr;
    for (unsigned i = 0; i < state->PRG_cache_8K.num_banks; ++i) ok &= state->PRG_banks_8K[i].bank_ptr != nullptr;
    for (unsigned i = 0; i < state->CHR_cache_1K.num_banks; ++i) ok &= state->CHR_banks_1K[i].bank_ptr != nullptr;
    if (!ok) {
        for (unsigned i = 0; i < state->PRG_cache_8K.num_banks; ++i) free(state->PRG_banks_8K[i].bank_ptr);
        for (unsigned i = 0; i < state->CHR_cache_1K.num_banks; ++i) free(state->CHR_banks_1K[i].bank_ptr);
        free(state->RAM);
        delete state;
        return Mapper{};
    }
    refreshBanks(state);

    mapper.state = state;
    return mapper;
}