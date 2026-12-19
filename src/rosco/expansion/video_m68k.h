// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * SolderDemon m68k Really Simple Video r1: 640x480, 1 bit per pixel, two pages.
 */
#ifndef ROSCO_EXPANSION_VIDEO_M68K_H
#define ROSCO_EXPANSION_VIDEO_M68K_H

#pragma once

#include "expbus.h"

#include "screen.h"


class rosco_m68k_video_device : public device_t, public device_rosco_card_interface
{
public:
	rosco_m68k_video_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

private:
	struct snow { int column, y; u8 data; };

	u32 screen_update(screen_device &screen, bitmap_rgb32 &bitmap, const rectangle &cliprect);
	void screen_vblank(int state);

	u16 vram_r(offs_t offset, u16 mem_mask);
	void vram_w(offs_t offset, u16 data, u16 mem_mask);
	u16 status_r(offs_t offset, u16 mem_mask);
	void control_w(offs_t offset, u16 data, u16 mem_mask);

	void steal_fetch(u8 data);

	required_device<screen_device> m_screen;
	required_ioport m_config;

	std::unique_ptr<u8 []> m_vram;
	std::vector<snow> m_snow;
	u8 m_control;
};

DECLARE_DEVICE_TYPE(ROSCO_M68K_VIDEO, rosco_m68k_video_device)

#endif // ROSCO_EXPANSION_VIDEO_M68K_H
