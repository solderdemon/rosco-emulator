// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 *   $D000-$DFFF  R/W  4KB slice of video memory
 *   $C800        W    b0-b5 slice, b6 page shown, b7 video on
 *   $C800        R    b0 VBLANK, b1 HBLANK, the rest floats
 *
 * The register repeats over $C800-$C9FF. A video memory address is
 * page << 17 | y << 9 | x, and the slice number is its top six bits.
 *
 * Every window access takes one extra cycle and takes the memory away from
 * the raster, which then shows whatever byte the CPU moved ("snow").
 */
#include "emu.h"
#include "video_6502.h"


DEFINE_DEVICE_TYPE(ROSCO_6502_VIDEO, rosco_6502_video_device, "rosco_6502_video", "SolderDemon 6502 Really Simple Video r1")


static constexpr offs_t VRAM_SIZE = 0x40000;

static INPUT_PORTS_START( rosco_6502_video )
	PORT_START("CONFIG")
	PORT_CONFNAME(0x01, 0x01, "Video card snow")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))
INPUT_PORTS_END


rosco_6502_video_device::rosco_6502_video_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_6502_VIDEO, tag, owner, clock)
	, device_rosco_card_interface(mconfig, *this)
	, m_screen(*this, "screen")
	, m_config(*this, "CONFIG")
	, m_control(0)
{
}

ioport_constructor rosco_6502_video_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(rosco_6502_video);
}

void rosco_6502_video_device::device_add_mconfig(machine_config &config)
{
	SCREEN(config, m_screen);
	m_screen->set_raw(25.175_MHz_XTAL, 800, 0, 640, 525, 0, 480);
	m_screen->set_screen_update(FUNC(rosco_6502_video_device::screen_update));
	m_screen->screen_vblank().set(FUNC(rosco_6502_video_device::screen_vblank));
}

void rosco_6502_video_device::device_start()
{
	m_vram = std::make_unique<u8 []>(VRAM_SIZE);
	save_pointer(NAME(m_vram), VRAM_SIZE);
	save_item(NAME(m_control));

	bus().claim(*this, 0xc800, 0xc9ff);
	bus().space().install_readwrite_handler(0xc800, 0xc9ff,
			read8smo_delegate(*this, FUNC(rosco_6502_video_device::status_r)),
			write8smo_delegate(*this, FUNC(rosco_6502_video_device::control_w)));

	bus().claim(*this, 0xd000, 0xdfff);
	bus().space().install_readwrite_handler(0xd000, 0xdfff,
			read8sm_delegate(*this, FUNC(rosco_6502_video_device::window_r)),
			write8sm_delegate(*this, FUNC(rosco_6502_video_device::window_w)));
}

void rosco_6502_video_device::device_reset()
{
	m_control = 0;
}

u8 rosco_6502_video_device::window_r(offs_t offset)
{
	const u8 data = m_vram[(BIT(m_control, 0, 6) << 12) | offset];
	if (!machine().side_effects_disabled())
	{
		bus().wait_cycles(1);
		steal_fetch(data);
	}
	return data;
}

void rosco_6502_video_device::window_w(offs_t offset, u8 data)
{
	bus().wait_cycles(1);
	m_screen->update_partial(m_screen->vpos());
	m_vram[(BIT(m_control, 0, 6) << 12) | offset] = data;
	steal_fetch(data);
}

u8 rosco_6502_video_device::status_r()
{
	// The column counter runs one framebuffer pixel ahead of the picture, and
	// the line counter steps at the end of HSYNC.
	const int hpos = m_screen->hpos();
	const int column = ((hpos + 2) % 800) / 2;
	const int line = (m_screen->vpos() + (hpos >= 752 ? 1 : 0)) % 525;

	// A floating bus holds the last byte on it, the operand's high byte
	return (0xc8 & 0xfc) | (line >= 480 ? 0x01 : 0x00) | (column >= 320 ? 0x02 : 0x00);
}

void rosco_6502_video_device::control_w(u8 data)
{
	// Only the page shown and the enable affect the picture
	if ((m_control ^ data) & 0xc0)
		m_screen->update_partial(m_screen->vpos());
	m_control = data;
}

void rosco_6502_video_device::steal_fetch(u8 data)
{
	const int x = m_screen->hpos() / 2;
	const int y = m_screen->vpos();
	if (BIT(m_control, 7) && x < 320 && y < 480 && m_config->read())
		m_snow.push_back({ x, y, data });
}

void rosco_6502_video_device::screen_vblank(int state)
{
	if (!state)
		m_snow.clear();
}

u32 rosco_6502_video_device::screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect)
{
	if (!BIT(m_control, 7))
	{
		bitmap.fill(rgb_t::black(), cliprect);
		return 0;
	}

	const auto colour = [] (u8 data) -> u32 { return rgb_t(pal3bit(data >> 5), pal3bit(data >> 2), pal2bit(data)); };

	for (int y = cliprect.min_y; y <= cliprect.max_y; y++)
	{
		const u8 *const src = &m_vram[(BIT(m_control, 6) << 17) | ((y >> 1) << 9)];
		u32 *const dst = &bitmap.pix(y);
		for (int x = cliprect.min_x; x <= cliprect.max_x; x++)
			dst[x] = colour(src[x >> 1]);
	}

	for (const snow &s : m_snow)
	{
		if (s.y >= cliprect.min_y && s.y <= cliprect.max_y)
			bitmap.pix(s.y, s.x * 2) = bitmap.pix(s.y, s.x * 2 + 1) = colour(s.data);
	}

	return 0;
}
