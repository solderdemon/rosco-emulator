// license:BSD-3-Clause
// copyright-holders:SolderDemon
#include "emu.h"
#include "webconsole.h"

#include "web/webbridge.h"


DEFINE_DEVICE_TYPE(ROSCO_WEB_CONSOLE, rosco_web_console_device, "rosco_web_console", "Browser console")

static constexpr int BAUD = 115200;


rosco_web_console_device::rosco_web_console_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_WEB_CONSOLE, tag, owner, clock)
	, device_serial_interface(mconfig, *this)
	, device_rs232_port_interface(mconfig, *this)
	, m_timer(nullptr)
	, m_rts(0)
{
}

void rosco_web_console_device::device_start()
{
	m_timer = timer_alloc(FUNC(rosco_web_console_device::send), this);
	save_item(NAME(m_rts));
}

void rosco_web_console_device::device_reset()
{
	set_data_frame(1, 8, PARITY_NONE, STOP_BITS_1);
	set_rate(BAUD);

	output_rxd(1);
	output_dcd(0);
	output_dsr(0);
	output_cts(0);

	m_timer->adjust(attotime::zero);
}

TIMER_CALLBACK_MEMBER(rosco_web_console_device::send)
{
	auto &in = web_bridge::instance().console_in;
	if (is_transmit_register_empty() && !in.empty() && !m_rts)
	{
		transmit_register_setup(in.front());
		in.pop_front();
	}
	else
	{
		m_timer->adjust(attotime::from_msec(1));
	}
}

void rosco_web_console_device::tra_callback()
{
	output_rxd(transmit_register_get_data_bit());
}

void rosco_web_console_device::tra_complete()
{
	m_timer->adjust(attotime::zero);
}

void rosco_web_console_device::rcv_complete()
{
	receive_register_extract();
	web_bridge::instance().console_out.push_back(get_received_char());
}
