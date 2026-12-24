// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * SolderDemon GPIO PS/2 adapter r1: a PS/2 keyboard and a PS/2 mouse on one
 * header of the GPIO card.
 */
#ifndef ROSCO_EXPANSION_GPIO_PS2_H
#define ROSCO_EXPANSION_GPIO_PS2_H

#pragma once

#include "gpio.h"


// A device on a PS/2 cable, down to the two wires.
class rosco_ps2_device_base : public device_t
{
public:
	auto line_changed_cb() { return m_line_changed_cb.bind(); }

	// The host's side of the open-collector lines, 0 pulls low
	void host_w(int clock, int data);

	// The lines as both sides see them
	int clock_r() const { return m_host_clock & m_clock; }
	int data_r() const { return m_host_data & m_data; }

protected:
	rosco_ps2_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock);

	virtual void device_start() override ATTR_COLD;

	// A byte from the host, and a byte that has reached it
	virtual void command_w(u8 data) = 0;
	virtual void sent(u8 data) = 0;
	virtual void self_test_done() = 0;

	void send(u8 data);
	void reply(std::initializer_list<u8> data);
	void flush();
	unsigned pending() const { return m_count; }
	void self_test();

private:
	enum : u8 { IDLE, SENDING, RECEIVING };

	static constexpr unsigned BUFFER = 32;

	TIMER_CALLBACK_MEMBER(tick);
	TIMER_CALLBACK_MEMBER(self_test_tick);
	void drive(int clock, int data);
	void wake();
	void sending();
	void receiving();

	devcb_write_line m_line_changed_cb;
	emu_timer *m_timer;
	emu_timer *m_self_test_timer;

	u8 m_host_clock, m_host_data;
	u8 m_clock, m_data;

	u8 m_state;
	u8 m_step;
	u16 m_frame;

	u8 m_buffer[BUFFER];
	u8 m_count;
};


class rosco_ps2_keyboard_device : public rosco_ps2_device_base
{
public:
	rosco_ps2_keyboard_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

	DECLARE_INPUT_CHANGED_MEMBER(key_changed);

protected:
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;

	virtual void command_w(u8 data) override;
	virtual void sent(u8 data) override;
	virtual void self_test_done() override;

private:
	TIMER_CALLBACK_MEMBER(repeat);
	void defaults();
	void set_leds(u8 leds);
	void send_key(u16 key, bool down);

	output_finder<3> m_led_outputs;
	emu_timer *m_repeat_timer;

	u16 m_repeating;
	u8 m_rate;
	u8 m_scanning;
	u8 m_waiting;
	u8 m_last;
};


class rosco_ps2_mouse_device : public rosco_ps2_device_base
{
public:
	rosco_ps2_mouse_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;

	virtual void command_w(u8 data) override;
	virtual void sent(u8 data) override;
	virtual void self_test_done() override;

private:
	TIMER_CALLBACK_MEMBER(sample);
	void defaults();
	void start_sampling();
	void forget_movement();
	void report();

	required_ioport m_x_port;
	required_ioport m_y_port;
	required_ioport m_buttons_port;
	emu_timer *m_sample_timer;

	u16 m_x, m_y;
	u8 m_buttons;
	u8 m_packet[3];
	u8 m_in_packet;

	u8 m_reporting;
	u8 m_remote;
	u8 m_scaling;
	u8 m_resolution;
	u8 m_rate;
	u8 m_waiting;
	u8 m_last;
};


class rosco_gpio_ps2_device : public device_t, public device_rosco_gpio_adapter_interface
{
public:
	rosco_gpio_ps2_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual void device_start() override ATTR_COLD;

	virtual u16 header_r() override;
	virtual void header_w(u16 pins) override;

private:
	void line_changed(int state);

	required_device<rosco_ps2_keyboard_device> m_keyboard;
	required_device<rosco_ps2_mouse_device> m_mouse;
};

DECLARE_DEVICE_TYPE(ROSCO_PS2_KEYBOARD, rosco_ps2_keyboard_device)
DECLARE_DEVICE_TYPE(ROSCO_PS2_MOUSE, rosco_ps2_mouse_device)
DECLARE_DEVICE_TYPE(ROSCO_GPIO_PS2, rosco_gpio_ps2_device)

#endif // ROSCO_EXPANSION_GPIO_PS2_H
