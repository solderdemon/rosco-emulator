// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * Serial console for the browser build: 115200 8N1 to and from the page.
 */
#ifndef ROSCO_EXPANSION_WEBCONSOLE_H
#define ROSCO_EXPANSION_WEBCONSOLE_H

#pragma once

#include "bus/rs232/rs232.h"
#include "diserial.h"

class rosco_web_console_device : public device_t,
	public device_serial_interface,
	public device_rs232_port_interface
{
public:
	rosco_web_console_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

	virtual void input_txd(int state) override { device_serial_interface::rx_w(state); }
	virtual void input_rts(int state) override { m_rts = state; }

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	virtual void tra_callback() override;
	virtual void tra_complete() override;
	virtual void rcv_complete() override;

private:
	TIMER_CALLBACK_MEMBER(send);

	emu_timer *m_timer;
	int m_rts;
};

DECLARE_DEVICE_TYPE(ROSCO_WEB_CONSOLE, rosco_web_console_device)

#endif // ROSCO_EXPANSION_WEBCONSOLE_H
