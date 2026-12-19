// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * SolderDemon RAM expansions: RosRAM / m68k RAM Expansion (1-4MB, linear) and
 * 6502 RAM Expansion (1MB behind a 4KB window).
 */
#ifndef ROSCO_EXPANSION_RAM_H
#define ROSCO_EXPANSION_RAM_H

#pragma once

#include "expbus.h"


class rosco_m68k_ram_device : public device_t, public device_rosco_card_interface
{
public:
	rosco_m68k_ram_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	required_ioport m_jumpers;
	std::unique_ptr<u32 []> m_ram;
	bool m_installed;
};

class rosco_6502_ram_device : public device_t, public device_rosco_card_interface
{
public:
	rosco_6502_ram_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	u8 window_r(offs_t offset);
	void window_w(offs_t offset, u8 data);
	void page_w(offs_t offset, u8 data);

	bool populated() const { return !BIT(m_page, 7) || BIT(m_jumpers->read(), 1); }

	required_ioport m_jumpers;
	std::unique_ptr<u8 []> m_ram;
	u8 m_page;
};

DECLARE_DEVICE_TYPE(ROSCO_M68K_RAM, rosco_m68k_ram_device)
DECLARE_DEVICE_TYPE(ROSCO_6502_RAM, rosco_6502_ram_device)

#endif // ROSCO_EXPANSION_RAM_H
