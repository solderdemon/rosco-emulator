// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * BC1 is grounded and BC2 is wired to the lowest address line the card sees
 * (A1 on the m68k, A0 on the 6502), so the PSG only ever gets "latch address"
 * and "write": nothing can be read back. The rest of the page is a mirror.
 *
 *          latch register  write data  decoded range
 *   m68k   $F00101         $F00103     $F00100-$F001FF, /LDS writes only
 *   6502   $C100           $C101       $C100-$C1FF, writes only
 */
#include "emu.h"
#include "audio.h"

#if defined(ROSCO_WEB)
#include "webscope.h"
#endif

#include "speaker.h"


DEFINE_DEVICE_TYPE(ROSCO_M68K_AUDIO, rosco_m68k_audio_device, "rosco_m68k_audio", "SolderDemon m68k Audio r1")
DEFINE_DEVICE_TYPE(ROSCO_6502_AUDIO, rosco_6502_audio_device, "rosco_6502_audio", "SolderDemon 6502 Audio r1")

namespace {

constexpr XTAL PSG_CLOCK = 1.8432_MHz_XTAL;

// Both sequencers let go of the CPU about seven PSG clocks after the request.
constexpr int SEQUENCER_CLOCKS = 7;

} // anonymous namespace


rosco_audio_device_base::rosco_audio_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, type, tag, owner, clock)
	, device_rosco_card_interface(mconfig, *this)
	, m_psg(*this, "psg")
{
}

void rosco_audio_device_base::device_add_mconfig(machine_config &config)
{
	SPEAKER(config, "speaker", 2).front();

	// Passive ABC stereo: A left and C right through 10k, B to both through
	// 22k. SEL is tied high, so the PSG does not divide its clock.
	YM2149(config, m_psg, PSG_CLOCK);
	m_psg->add_route(0, "speaker", 0.50, 0);
	m_psg->add_route(1, "speaker", 0.50 * 10 / 22, 0);
	m_psg->add_route(1, "speaker", 0.50 * 10 / 22, 1);
	m_psg->add_route(2, "speaker", 0.50, 1);

#if defined(ROSCO_WEB)
	ROSCO_WEB_SCOPE(config, "scope");
	for (int channel = 0; channel < 3; channel++)
		m_psg->add_route(channel, "scope", 1.0, channel);
#endif
}

void rosco_audio_device_base::psg_w(offs_t offset, u8 data)
{
	m_psg->address_data_w(offset & 1, data);
	bus().wait_time(attotime::from_ticks(SEQUENCER_CLOCKS, PSG_CLOCK));
}


rosco_m68k_audio_device::rosco_m68k_audio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: rosco_audio_device_base(mconfig, ROSCO_M68K_AUDIO, tag, owner, clock)
{
}

void rosco_m68k_audio_device::device_start()
{
	bus().claim(*this, 0xf00100, 0xf001ff);
	bus().space().install_readwrite_handler(0xf00100, 0xf001ff,
			read16s_delegate(*this, FUNC(rosco_m68k_audio_device::read)),
			write16s_delegate(*this, FUNC(rosco_m68k_audio_device::write)));
}

u16 rosco_m68k_audio_device::read(offs_t offset, u16 mem_mask)
{
	// Reads are never acknowledged
	bus().bus_error(0xf00100 + (offset << 1), false);
	return 0xffff;
}

void rosco_m68k_audio_device::write(offs_t offset, u16 data, u16 mem_mask)
{
	if (ACCESSING_BITS_0_7)
		psg_w(offset, data & 0xff);
	else
		bus().bus_error(0xf00100 + (offset << 1), true);
}


rosco_6502_audio_device::rosco_6502_audio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: rosco_audio_device_base(mconfig, ROSCO_6502_AUDIO, tag, owner, clock)
{
}

void rosco_6502_audio_device::device_start()
{
	bus().claim(*this, 0xc100, 0xc1ff);
	bus().space().install_write_handler(0xc100, 0xc1ff,
			write8sm_delegate(*this, FUNC(rosco_6502_audio_device::psg_w)));
}
