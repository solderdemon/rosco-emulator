// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * SolderDemon GPIO r1 (m68k and 6502): four 8-bit ports in three ATF1502AS,
 * each switched between input and output as a whole.
 */
#ifndef ROSCO_EXPANSION_GPIO_H
#define ROSCO_EXPANSION_GPIO_H

#pragma once

#include "expbus.h"


class rosco_gpio_device_base : public device_t, public device_rosco_card_interface
{
protected:
	rosco_gpio_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock);

	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

public:
	DECLARE_INPUT_CHANGED_MEMBER(header_changed);

protected:
	u8 reg_r(offs_t offset, u8 floating);
	void reg_w(offs_t offset, u8 data);

	u8 m_latch[4];

private:
	void update_pins();

	required_ioport_array<4> m_inputs;
	output_finder<32> m_pins;
	output_finder<4> m_dirs;

	u8 m_dir;
};

class rosco_m68k_gpio_device : public rosco_gpio_device_base
{
public:
	rosco_m68k_gpio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual void device_start() override ATTR_COLD;

private:
	u16 read(offs_t offset, u16 mem_mask);
	void write(offs_t offset, u16 data, u16 mem_mask);
};

class rosco_6502_gpio_device : public rosco_gpio_device_base
{
public:
	rosco_6502_gpio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	u8 read(offs_t offset);
};

DECLARE_DEVICE_TYPE(ROSCO_M68K_GPIO, rosco_m68k_gpio_device)
DECLARE_DEVICE_TYPE(ROSCO_6502_GPIO, rosco_6502_gpio_device)

#endif // ROSCO_EXPANSION_GPIO_H
