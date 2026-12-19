// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * SolderDemon / rosco expansion busboard.
 *
 * Both busboards have five connectors: the host sits in BUS1 and the cards go
 * into BUS2-BUS5. The bus is passive, every card decodes its own addresses,
 * so a card works in any slot and two cards that decode the same addresses
 * cannot be used together.
 */
#ifndef ROSCO_EXPANSION_EXPBUS_H
#define ROSCO_EXPANSION_EXPBUS_H

#pragma once

#include <vector>


class rosco_expbus_device : public device_t
{
public:
	using berr_delegate = device_delegate<void (u32 address, bool write)>;

	rosco_expbus_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

	template <typename T> void set_space(T &&tag, int spacenum) { m_space.set_tag(std::forward<T>(tag), spacenum); }
	template <typename... T> void set_berr_callback(T &&... args) { m_berr_cb.set(std::forward<T>(args)...); }

	address_space &space() const { return *m_space; }

	// Reserve an address range, refusing to start if another card has it.
	void claim(device_t &card, offs_t start, offs_t end);

	// Nothing acknowledged this cycle (m68k only).
	void bus_error(offs_t address, bool write);

	// Stretch the current bus cycle (RDY on the 6502, /DTACK on the m68k).
	void wait_cycles(int cycles);
	void wait_time(const attotime &duration);

protected:
	virtual void device_start() override ATTR_COLD;

private:
	struct claimed_range { device_t *card; offs_t start, end; };

	required_address_space m_space;
	berr_delegate m_berr_cb;
	std::vector<claimed_range> m_claims;
};


class device_rosco_card_interface;

class rosco_slot_device : public device_t, public device_single_card_slot_interface<device_rosco_card_interface>
{
public:
	template <typename T, typename U>
	rosco_slot_device(const machine_config &mconfig, const char *tag, device_t *owner, T &&bus_tag, U &&opts)
		: rosco_slot_device(mconfig, tag, owner, u32(0))
	{
		m_bus.set_tag(std::forward<T>(bus_tag));
		option_reset();
		opts(*this);
		set_default_option(nullptr);
		set_fixed(false);
	}
	rosco_slot_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

	rosco_expbus_device &bus() const { return *m_bus; }

protected:
	virtual void device_start() override ATTR_COLD;

private:
	required_device<rosco_expbus_device> m_bus;
};


class device_rosco_card_interface : public device_interface
{
protected:
	device_rosco_card_interface(const machine_config &mconfig, device_t &device);

	virtual void interface_pre_start() override ATTR_COLD;

	rosco_expbus_device &bus() const { return m_slot->bus(); }

private:
	rosco_slot_device *const m_slot;
};


DECLARE_DEVICE_TYPE(ROSCO_EXPBUS, rosco_expbus_device)
DECLARE_DEVICE_TYPE(ROSCO_SLOT, rosco_slot_device)

void rosco_m68k_cards(device_slot_interface &device) ATTR_COLD;
void rosco_6502_cards(device_slot_interface &device) ATTR_COLD;

#endif // ROSCO_EXPANSION_EXPBUS_H
