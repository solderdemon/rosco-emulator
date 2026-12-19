// license:BSD-3-Clause
// copyright-holders:SolderDemon
#include "emu.h"
#include "ram.h"


DEFINE_DEVICE_TYPE(ROSCO_M68K_RAM, rosco_m68k_ram_device, "rosco_m68k_ram", "SolderDemon m68k RAM Expansion r1")
DEFINE_DEVICE_TYPE(ROSCO_6502_RAM, rosco_6502_ram_device, "rosco_6502_ram", "SolderDemon 6502 RAM Expansion r1")


/*
 * m68k: up to four 1MB pairs of AS6C4008, mapped without wait states. Covers
 * both RosRAM (any odd megabyte) and the RAM Expansion (a subset of those).
 */
static INPUT_PORTS_START( rosco_m68k_ram )
	PORT_START("JUMPERS")
	PORT_CONFNAME(0x07, 0x00, "RAM card base address (restart to apply)")
	PORT_CONFSETTING(0x00, "$100000")
	PORT_CONFSETTING(0x01, "$300000")
	PORT_CONFSETTING(0x02, "$500000")
	PORT_CONFSETTING(0x03, "$700000")
	PORT_CONFSETTING(0x04, "$900000")
	PORT_CONFSETTING(0x05, "$B00000")
	PORT_CONFSETTING(0x06, "$D00000")
	PORT_CONFNAME(0x18, 0x18, "RAM card size (restart to apply)")
	PORT_CONFSETTING(0x00, "1MB")
	PORT_CONFSETTING(0x08, "2MB")
	PORT_CONFSETTING(0x10, "3MB")
	PORT_CONFSETTING(0x18, "4MB")
INPUT_PORTS_END

static constexpr offs_t M68K_RAM_MAX = 0x400000;
static constexpr offs_t EXPSEL_END = 0xdfffff;

rosco_m68k_ram_device::rosco_m68k_ram_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_M68K_RAM, tag, owner, clock)
	, device_rosco_card_interface(mconfig, *this)
	, m_jumpers(*this, "JUMPERS")
	, m_installed(false)
{
}

ioport_constructor rosco_m68k_ram_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(rosco_m68k_ram);
}

void rosco_m68k_ram_device::device_start()
{
	m_ram = std::make_unique<u32 []>(M68K_RAM_MAX / 4);
	save_pointer(NAME(m_ram), M68K_RAM_MAX / 4);
}

void rosco_m68k_ram_device::device_reset()
{
	// The jumpers cannot be read before the first reset, and on the real card
	// they must not be moved while it is powered.
	if (m_installed)
		return;
	m_installed = true;

	const u8 jumpers = m_jumpers->read();
	const offs_t base = 0x100000 + (jumpers & 0x07) * 0x200000;
	const offs_t size = (BIT(jumpers, 3, 2) + 1) * 0x100000;
	const offs_t end = std::min(base + size - 1, EXPSEL_END);

	bus().claim(*this, base, end);
	bus().space().install_ram(base, end, m_ram.get());
}


/*
 * 6502: $D000-$DFFF shows one of 256 pages, chosen by a write-only register
 * at $CF00 (or $CE00). Every access to either takes one extra cycle.
 */
static INPUT_PORTS_START( rosco_6502_ram )
	PORT_START("JUMPERS")
	PORT_CONFNAME(0x01, 0x00, "RAM card page register (JP1)")
	PORT_CONFSETTING(0x00, "$CF00")
	PORT_CONFSETTING(0x01, "$CE00")
	PORT_CONFNAME(0x02, 0x02, "RAM card size")
	PORT_CONFSETTING(0x00, "512KB (U3 empty)")
	PORT_CONFSETTING(0x02, "1MB")
INPUT_PORTS_END

static constexpr offs_t W65C02_RAM_SIZE = 0x100000;

rosco_6502_ram_device::rosco_6502_ram_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_6502_RAM, tag, owner, clock)
	, device_rosco_card_interface(mconfig, *this)
	, m_jumpers(*this, "JUMPERS")
	, m_page(0)
{
}

ioport_constructor rosco_6502_ram_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(rosco_6502_ram);
}

void rosco_6502_ram_device::device_start()
{
	m_ram = std::make_unique<u8 []>(W65C02_RAM_SIZE);
	save_pointer(NAME(m_ram), W65C02_RAM_SIZE);
	save_item(NAME(m_page));

	bus().claim(*this, 0xce00, 0xcfff);
	bus().space().install_write_handler(0xce00, 0xcfff,
			write8sm_delegate(*this, FUNC(rosco_6502_ram_device::page_w)));

	bus().claim(*this, 0xd000, 0xdfff);
	bus().space().install_readwrite_handler(0xd000, 0xdfff,
			read8sm_delegate(*this, FUNC(rosco_6502_ram_device::window_r)),
			write8sm_delegate(*this, FUNC(rosco_6502_ram_device::window_w)));
}

void rosco_6502_ram_device::device_reset()
{
	m_page = 0;
}

u8 rosco_6502_ram_device::window_r(offs_t offset)
{
	bus().wait_cycles(1);
	return populated() ? m_ram[(m_page << 12) | offset] : (0xd0 | (offset >> 8));
}

void rosco_6502_ram_device::window_w(offs_t offset, u8 data)
{
	bus().wait_cycles(1);
	if (populated())
		m_ram[(m_page << 12) | offset] = data;
}

void rosco_6502_ram_device::page_w(offs_t offset, u8 data)
{
	const bool selected_ce00 = BIT(m_jumpers->read(), 0);
	if (BIT(offset, 8) == selected_ce00)
		return;

	bus().wait_cycles(1);
	m_page = data;
}
