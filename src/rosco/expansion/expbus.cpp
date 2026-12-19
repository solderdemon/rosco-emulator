// license:BSD-3-Clause
// copyright-holders:SolderDemon
#include "emu.h"
#include "expbus.h"

#include "audio.h"
#include "gpio.h"
#include "ram.h"
#include "video_6502.h"
#include "video_m68k.h"


DEFINE_DEVICE_TYPE(ROSCO_EXPBUS, rosco_expbus_device, "rosco_expbus", "rosco expansion bus")
DEFINE_DEVICE_TYPE(ROSCO_SLOT, rosco_slot_device, "rosco_slot", "rosco expansion slot")


rosco_expbus_device::rosco_expbus_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_EXPBUS, tag, owner, clock)
	, m_space(*this, finder_base::DUMMY_TAG, -1)
	, m_berr_cb(*this)
{
}

void rosco_expbus_device::device_start()
{
	m_berr_cb.resolve();
}

void rosco_expbus_device::claim(device_t &card, offs_t start, offs_t end)
{
	for (const claimed_range &other : m_claims)
	{
		if (start <= other.end && end >= other.start)
		{
			throw emu_fatalerror("Expansion cards '%s' and '%s' both decode $%X-$%X, use one at a time\n",
					other.card->shortname(), card.shortname(), std::max(start, other.start), std::min(end, other.end));
		}
	}
	m_claims.push_back({ &card, start, end });
}

void rosco_expbus_device::bus_error(offs_t address, bool write)
{
	if (!m_berr_cb.isnull() && !machine().side_effects_disabled())
		m_berr_cb(address, write);
}

void rosco_expbus_device::wait_cycles(int cycles)
{
	if (!machine().side_effects_disabled())
		m_space->device().execute().adjust_icount(-cycles);
}

void rosco_expbus_device::wait_time(const attotime &duration)
{
	wait_cycles(m_space->device().execute().attotime_to_cycles(duration));
}


rosco_slot_device::rosco_slot_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_SLOT, tag, owner, clock)
	, device_single_card_slot_interface<device_rosco_card_interface>(mconfig, *this)
	, m_bus(*this, finder_base::DUMMY_TAG)
{
}

void rosco_slot_device::device_start()
{
	if (!m_bus->started())
		throw device_missing_dependencies();
}


device_rosco_card_interface::device_rosco_card_interface(const machine_config &mconfig, device_t &device)
	: device_interface(device, "roscobus")
	, m_slot(dynamic_cast<rosco_slot_device *>(device.owner()))
{
}

void device_rosco_card_interface::interface_pre_start()
{
	if (!m_slot)
		throw emu_fatalerror("%s must be plugged into an expansion slot\n", device().tag());
	if (!m_slot->started())
		throw device_missing_dependencies();
}


void rosco_m68k_cards(device_slot_interface &device)
{
	device.option_add("ym2149", ROSCO_M68K_AUDIO);
	device.option_add("gpio", ROSCO_M68K_GPIO);
	device.option_add("ram", ROSCO_M68K_RAM);
	device.option_add("video", ROSCO_M68K_VIDEO);
}

void rosco_6502_cards(device_slot_interface &device)
{
	device.option_add("ym2149", ROSCO_6502_AUDIO);
	device.option_add("gpio", ROSCO_6502_GPIO);
	device.option_add("ram", ROSCO_6502_RAM);
	device.option_add("video", ROSCO_6502_VIDEO);
}
