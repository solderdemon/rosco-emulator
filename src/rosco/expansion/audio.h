// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * SolderDemon Audio r1 (m68k and 6502): a write-only YM2149F behind a GAL
 * sequencer that holds the CPU while it times the PSG strobes.
 */
#ifndef ROSCO_EXPANSION_AUDIO_H
#define ROSCO_EXPANSION_AUDIO_H

#pragma once

#include "expbus.h"

#include "sound/ay8910.h"


class rosco_audio_device_base : public device_t, public device_rosco_card_interface
{
protected:
	rosco_audio_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock);

	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;

	void psg_w(offs_t offset, u8 data);

	required_device<ym2149_device> m_psg;
};

class rosco_m68k_audio_device : public rosco_audio_device_base
{
public:
	rosco_m68k_audio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual void device_start() override ATTR_COLD;

private:
	u16 read(offs_t offset, u16 mem_mask);
	void write(offs_t offset, u16 data, u16 mem_mask);
};

class rosco_6502_audio_device : public rosco_audio_device_base
{
public:
	rosco_6502_audio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual void device_start() override ATTR_COLD;
};

DECLARE_DEVICE_TYPE(ROSCO_M68K_AUDIO, rosco_m68k_audio_device)
DECLARE_DEVICE_TYPE(ROSCO_6502_AUDIO, rosco_6502_audio_device)

#endif // ROSCO_EXPANSION_AUDIO_H
