// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 *   $A00001 + 2n  R/W  video memory byte n = page << 16 | y << 7 | x >> 3
 *   $B00001       W    b0 video on, b1 page shown
 *   $B00001       R    b0 VBLANK, b1 HBLANK, the rest floats
 *
 * Both repeat through their megabyte. The card sits on the low data byte and
 * acknowledges /LDS cycles only, so an even byte access is a bus error.
 *
 * Any access takes the memory away from the raster, which then shows the byte
 * the CPU moved as eight wrong pixels ("snow").
 */
#include "emu.h"
#include "video_m68k.h"


DEFINE_DEVICE_TYPE(ROSCO_M68K_VIDEO, rosco_m68k_video_device, "rosco_m68k_video", "SolderDemon m68k Really Simple Video r1")


static constexpr offs_t VRAM_SIZE = 0x20000;

static INPUT_PORTS_START( rosco_m68k_video )
	PORT_START("CONFIG")
	PORT_CONFNAME(0x01, 0x01, "Video card snow")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))
INPUT_PORTS_END


rosco_m68k_video_device::rosco_m68k_video_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_M68K_VIDEO, tag, owner, clock)
	, device_rosco_card_interface(mconfig, *this)
	, m_screen(*this, "screen")
	, m_config(*this, "CONFIG")
	, m_control(0)
{
}

ioport_constructor rosco_m68k_video_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(rosco_m68k_video);
}

void rosco_m68k_video_device::device_add_mconfig(machine_config &config)
{
	// A plain 25MHz can rather than 25.175MHz
	SCREEN(config, m_screen);
	m_screen->set_raw(25_MHz_XTAL, 800, 0, 640, 525, 0, 480);
	m_screen->set_screen_update(FUNC(rosco_m68k_video_device::screen_update));
	m_screen->screen_vblank().set(FUNC(rosco_m68k_video_device::screen_vblank));
}

void rosco_m68k_video_device::device_start()
{
	m_vram = std::make_unique<u8 []>(VRAM_SIZE);
	save_pointer(NAME(m_vram), VRAM_SIZE);
	save_item(NAME(m_control));

	bus().claim(*this, 0xa00000, 0xbfffff);
	bus().space().install_readwrite_handler(0xa00000, 0xafffff,
			read16s_delegate(*this, FUNC(rosco_m68k_video_device::vram_r)),
			write16s_delegate(*this, FUNC(rosco_m68k_video_device::vram_w)));
	bus().space().install_readwrite_handler(0xb00000, 0xbfffff,
			read16s_delegate(*this, FUNC(rosco_m68k_video_device::status_r)),
			write16s_delegate(*this, FUNC(rosco_m68k_video_device::control_w)));
}

void rosco_m68k_video_device::device_reset()
{
	m_control = 0;
}

u16 rosco_m68k_video_device::vram_r(offs_t offset, u16 mem_mask)
{
	if (!ACCESSING_BITS_0_7)
	{
		bus().bus_error(0xa00000 + (offset << 1), false);
		return 0xffff;
	}

	const u8 data = m_vram[offset & (VRAM_SIZE - 1)];
	if (!machine().side_effects_disabled())
		steal_fetch(data);
	return 0xff00 | data;
}

void rosco_m68k_video_device::vram_w(offs_t offset, u16 data, u16 mem_mask)
{
	if (!ACCESSING_BITS_0_7)
	{
		bus().bus_error(0xa00000 + (offset << 1), true);
		return;
	}

	m_screen->update_partial(m_screen->vpos());
	m_vram[offset & (VRAM_SIZE - 1)] = data & 0xff;
	steal_fetch(data & 0xff);
}

u16 rosco_m68k_video_device::status_r(offs_t offset, u16 mem_mask)
{
	if (!ACCESSING_BITS_0_7)
	{
		bus().bus_error(0xb00000 + (offset << 1), false);
		return 0xffff;
	}

	// The picture is one byte time behind the byte counter, and the line
	// counter steps at the end of HSYNC.
	const int hpos = m_screen->hpos();
	const int byte_time = ((hpos + 8) % 800) / 8;
	const int line = (m_screen->vpos() + (hpos >= 752 ? 1 : 0)) % 525;

	return 0xfffc | (line >= 480 ? 0x01 : 0x00) | (byte_time >= 80 ? 0x02 : 0x00);
}

void rosco_m68k_video_device::control_w(offs_t offset, u16 data, u16 mem_mask)
{
	if (!ACCESSING_BITS_0_7)
	{
		bus().bus_error(0xb00000 + (offset << 1), true);
		return;
	}

	m_screen->update_partial(m_screen->vpos());
	m_control = data & 0x03;
}

void rosco_m68k_video_device::steal_fetch(u8 data)
{
	// The byte being fetched now appears in the next byte time
	const int column = ((m_screen->hpos() + 8) % 800) / 8;
	const int y = m_screen->vpos();
	if (BIT(m_control, 0) && column < 80 && y < 480 && m_config->read())
		m_snow.push_back({ column, y, data });
}

void rosco_m68k_video_device::screen_vblank(int state)
{
	if (!state)
		m_snow.clear();
}

u32 rosco_m68k_video_device::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	if (!BIT(m_control, 0))
	{
		bitmap.fill(rgb_t::black(), cliprect);
		return 0;
	}

	const auto pixel = [] (u8 data, int x) -> u32 { return BIT(data, 7 - (x & 7)) ? rgb_t::white() : rgb_t::black(); };

	for (int y = cliprect.min_y; y <= cliprect.max_y; y++)
	{
		const u8 *const src = &m_vram[(BIT(m_control, 1) << 16) | (y << 7)];
		u32 *const dst = &bitmap.pix(y);
		for (int x = cliprect.min_x; x <= cliprect.max_x; x++)
			dst[x] = pixel(src[x >> 3], x);
	}

	for (const snow &s : m_snow)
	{
		if (s.y >= cliprect.min_y && s.y <= cliprect.max_y)
		{
			for (int x = 0; x < 8; x++)
				bitmap.pix(s.y, s.column * 8 + x) = pixel(s.data, x);
		}
	}

	return 0;
}
