// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * Four pins of the header's low port pull the PS/2 lines low through a 74HC07
 * and four pins of its high port read them back:
 *
 *   bit   out (port A or C)      in (port B or D)
 *   0     0 = keyboard clock     keyboard clock
 *   1     0 = keyboard data      keyboard data
 *   2     0 = mouse clock        mouse clock
 *   3     0 = mouse data         mouse data
 *
 * Software bit-bangs the protocol, so the keyboard and the mouse here work at
 * the level of the two wires. MAME has a PS/2 mouse, but it drops the byte
 * when the host takes the clock away in the middle of one. A real device
 * repeats it, and the adapter's driver, which holds the clocks low whenever it
 * is not looking, depends on that.
 *
 * The devices always make the clock, here 12.5kHz. Reset does not reach them.
 */
#include "emu.h"
#include "gpio_ps2.h"

#include <algorithm>
#include <bit>


DEFINE_DEVICE_TYPE(ROSCO_PS2_KEYBOARD, rosco_ps2_keyboard_device, "rosco_ps2_kbd", "PS/2 Keyboard (wire level)")
DEFINE_DEVICE_TYPE(ROSCO_PS2_MOUSE, rosco_ps2_mouse_device, "rosco_ps2_mouse", "PS/2 Mouse (wire level)")
DEFINE_DEVICE_TYPE(ROSCO_GPIO_PS2, rosco_gpio_ps2_device, "rosco_gpio_ps2", "SolderDemon GPIO PS/2 adapter r1")


/*
 * The cable
 */

static constexpr attotime QUARTER_CLOCK = attotime::from_usec(20);
static constexpr attotime BUS_FREE = attotime::from_usec(50);
static constexpr attotime SELF_TEST = attotime::from_msec(300);

rosco_ps2_device_base::rosco_ps2_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, type, tag, owner, clock)
	, m_line_changed_cb(*this)
	, m_timer(nullptr)
	, m_self_test_timer(nullptr)
	, m_host_clock(1)
	, m_host_data(1)
	, m_clock(1)
	, m_data(1)
	, m_state(IDLE)
	, m_step(0)
	, m_frame(0)
	, m_buffer{ }
	, m_count(0)
{
}

void rosco_ps2_device_base::device_start()
{
	m_timer = timer_alloc(FUNC(rosco_ps2_device_base::tick), this);
	m_self_test_timer = timer_alloc(FUNC(rosco_ps2_device_base::self_test_tick), this);

	save_item(NAME(m_host_clock));
	save_item(NAME(m_host_data));
	save_item(NAME(m_clock));
	save_item(NAME(m_data));
	save_item(NAME(m_state));
	save_item(NAME(m_step));
	save_item(NAME(m_frame));
	save_item(NAME(m_buffer));
	save_item(NAME(m_count));

	self_test();
}

void rosco_ps2_device_base::self_test()
{
	m_self_test_timer->adjust(SELF_TEST);
}

TIMER_CALLBACK_MEMBER(rosco_ps2_device_base::self_test_tick)
{
	self_test_done();
}

void rosco_ps2_device_base::host_w(int clock, int data)
{
	if (clock == m_host_clock && data == m_host_data)
		return;

	const bool clock_changed = clock != m_host_clock;
	m_host_clock = clock;
	m_host_data = data;

	// The bus has to be free for a while before a device uses it
	if (m_state == IDLE && clock_changed)
		m_timer->enable(false);
	wake();
	m_line_changed_cb(1);
}

void rosco_ps2_device_base::drive(int clock, int data)
{
	if (clock == m_clock && data == m_data)
		return;
	m_clock = clock;
	m_data = data;
	m_line_changed_cb(1);
}

void rosco_ps2_device_base::wake()
{
	if (m_state == IDLE && m_host_clock && (m_count || !m_host_data) && !m_timer->enabled())
		m_timer->adjust(BUS_FREE, 0, QUARTER_CLOCK);
}

void rosco_ps2_device_base::send(u8 data)
{
	if (m_count < BUFFER)
		m_buffer[m_count++] = data;
	wake();
}

// Answers go out before anything else that is waiting
void rosco_ps2_device_base::reply(std::initializer_list<u8> data)
{
	const unsigned size = data.size();
	const unsigned kept = std::min<unsigned>(m_count, BUFFER - size);
	std::copy_backward(m_buffer, m_buffer + kept, m_buffer + kept + size);
	std::copy(data.begin(), data.end(), m_buffer);
	m_count = kept + size;
	wake();
}

void rosco_ps2_device_base::flush()
{
	m_count = 0;
}

TIMER_CALLBACK_MEMBER(rosco_ps2_device_base::tick)
{
	if (m_state == IDLE)
	{
		if (!m_host_clock || (m_host_data && !m_count))
		{
			m_timer->enable(false);
			return;
		}
		m_step = 0;
		m_frame = 0;
		if (!m_host_data)
		{
			m_state = RECEIVING;
		}
		else
		{
			// start, data from bit 0 up, odd parity, stop
			const u8 data = m_buffer[0];
			m_state = SENDING;
			m_frame = 0x400 | (((std::popcount(data) ^ 1) & 1) << 9) | (data << 1);
		}
	}

	if (m_state == SENDING)
		sending();
	else
		receiving();
}

// The data line changes while the clock is high. A host that takes the clock
// away before the last pulse gets the whole byte again later.
void rosco_ps2_device_base::sending()
{
	const unsigned bit = m_step >> 2;
	const unsigned quarter = m_step & 3;
	m_step++;

	if (quarter < 2 && !m_host_clock)
	{
		m_state = IDLE;
		m_timer->enable(false);
		drive(1, 1);
		return;
	}

	if (quarter == 0)
	{
		drive(1, BIT(m_frame, bit));
	}
	else if (quarter == 1)
	{
		drive(0, m_data);
	}
	else if (quarter == 3)
	{
		if (bit == 10)
		{
			const u8 data = BIT(m_frame, 1, 8);
			m_state = IDLE;
			m_timer->enable(false);
			// A reply cannot have come in between, the host was listening
			std::copy(m_buffer + 1, m_buffer + BUFFER, m_buffer);
			if (m_count)
				m_count--;
			drive(1, 1);
			sent(data);
			wake();
		}
		else
		{
			drive(1, m_data);
		}
	}
}

// The host changes the data line while the clock is low, the device reads it
// as the clock rises. The eleventh pulse acknowledges the byte.
void rosco_ps2_device_base::receiving()
{
	const unsigned bit = m_step >> 2;
	const unsigned quarter = m_step & 3;
	m_step++;

	if (quarter == 0)
	{
		if (!m_host_clock)
		{
			m_state = IDLE;
			m_timer->enable(false);
			drive(1, 1);
			return;
		}
		drive(0, m_data);
	}
	else if (quarter == 2)
	{
		if (bit < 10)
		{
			m_frame |= m_host_data << bit;
			drive(1, 1);
		}
		else
		{
			m_state = IDLE;
			m_timer->enable(false);
			drive(1, 1);
			if ((std::popcount(u16(m_frame & 0x1ff)) & 1) && BIT(m_frame, 9))
				command_w(m_frame & 0xff);
			else
				reply({ 0xfe });
			wake();
		}
	}
	else if (quarter == 3 && bit == 9)
	{
		drive(1, 0);
	}
}


/*
 * The keyboard. Keys are numbered by their scan code in set 2, with 0x100
 * added for those that send 0xE0 first.
 */

#define KEY(key, code, name) \
	PORT_BIT(1 << ((key) & 15), IP_ACTIVE_HIGH, IPT_KEYBOARD) PORT_CODE(code) PORT_NAME("PS/2 " name) \
	PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(rosco_ps2_keyboard_device::key_changed), key)

static INPUT_PORTS_START( rosco_ps2_keyboard )
	PORT_START("KEY0")
	KEY(0x001, KEYCODE_F9, "F9")
	KEY(0x003, KEYCODE_F5, "F5")
	KEY(0x004, KEYCODE_F3, "F3")
	KEY(0x005, KEYCODE_F1, "F1")
	KEY(0x006, KEYCODE_F2, "F2")
	KEY(0x007, KEYCODE_F12, "F12")
	KEY(0x009, KEYCODE_F10, "F10")
	KEY(0x00a, KEYCODE_F8, "F8")
	KEY(0x00b, KEYCODE_F6, "F6")
	KEY(0x00c, KEYCODE_F4, "F4")
	KEY(0x00d, KEYCODE_TAB, "Tab")
	KEY(0x00e, KEYCODE_TILDE, "`")

	PORT_START("KEY1")
	KEY(0x011, KEYCODE_LALT, "Left Alt")
	KEY(0x012, KEYCODE_LSHIFT, "Left Shift")
	KEY(0x014, KEYCODE_LCONTROL, "Left Ctrl")
	KEY(0x015, KEYCODE_Q, "Q")
	KEY(0x016, KEYCODE_1, "1")
	KEY(0x01a, KEYCODE_Z, "Z")
	KEY(0x01b, KEYCODE_S, "S")
	KEY(0x01c, KEYCODE_A, "A")
	KEY(0x01d, KEYCODE_W, "W")
	KEY(0x01e, KEYCODE_2, "2")

	PORT_START("KEY2")
	KEY(0x021, KEYCODE_C, "C")
	KEY(0x022, KEYCODE_X, "X")
	KEY(0x023, KEYCODE_D, "D")
	KEY(0x024, KEYCODE_E, "E")
	KEY(0x025, KEYCODE_4, "4")
	KEY(0x026, KEYCODE_3, "3")
	KEY(0x029, KEYCODE_SPACE, "Space")
	KEY(0x02a, KEYCODE_V, "V")
	KEY(0x02b, KEYCODE_F, "F")
	KEY(0x02c, KEYCODE_T, "T")
	KEY(0x02d, KEYCODE_R, "R")
	KEY(0x02e, KEYCODE_5, "5")

	PORT_START("KEY3")
	KEY(0x031, KEYCODE_N, "N")
	KEY(0x032, KEYCODE_B, "B")
	KEY(0x033, KEYCODE_H, "H")
	KEY(0x034, KEYCODE_G, "G")
	KEY(0x035, KEYCODE_Y, "Y")
	KEY(0x036, KEYCODE_6, "6")
	KEY(0x03a, KEYCODE_M, "M")
	KEY(0x03b, KEYCODE_J, "J")
	KEY(0x03c, KEYCODE_U, "U")
	KEY(0x03d, KEYCODE_7, "7")
	KEY(0x03e, KEYCODE_8, "8")

	PORT_START("KEY4")
	KEY(0x041, KEYCODE_COMMA, ",")
	KEY(0x042, KEYCODE_K, "K")
	KEY(0x043, KEYCODE_I, "I")
	KEY(0x044, KEYCODE_O, "O")
	KEY(0x045, KEYCODE_0, "0")
	KEY(0x046, KEYCODE_9, "9")
	KEY(0x049, KEYCODE_STOP, ".")
	KEY(0x04a, KEYCODE_SLASH, "/")
	KEY(0x04b, KEYCODE_L, "L")
	KEY(0x04c, KEYCODE_COLON, ";")
	KEY(0x04d, KEYCODE_P, "P")
	KEY(0x04e, KEYCODE_MINUS, "-")

	PORT_START("KEY5")
	KEY(0x052, KEYCODE_QUOTE, "'")
	KEY(0x054, KEYCODE_OPENBRACE, "[")
	KEY(0x055, KEYCODE_EQUALS, "=")
	KEY(0x058, KEYCODE_CAPSLOCK, "Caps Lock")
	KEY(0x059, KEYCODE_RSHIFT, "Right Shift")
	KEY(0x05a, KEYCODE_ENTER, "Enter")
	KEY(0x05b, KEYCODE_CLOSEBRACE, "]")
	KEY(0x05d, KEYCODE_BACKSLASH, "\\")

	PORT_START("KEY6")
	KEY(0x061, KEYCODE_BACKSLASH2, "Non-US \\")
	KEY(0x066, KEYCODE_BACKSPACE, "Backspace")
	KEY(0x069, KEYCODE_1_PAD, "Keypad 1")
	KEY(0x06b, KEYCODE_4_PAD, "Keypad 4")
	KEY(0x06c, KEYCODE_7_PAD, "Keypad 7")

	PORT_START("KEY7")
	KEY(0x070, KEYCODE_0_PAD, "Keypad 0")
	KEY(0x071, KEYCODE_DEL_PAD, "Keypad .")
	KEY(0x072, KEYCODE_2_PAD, "Keypad 2")
	KEY(0x073, KEYCODE_5_PAD, "Keypad 5")
	KEY(0x074, KEYCODE_6_PAD, "Keypad 6")
	KEY(0x075, KEYCODE_8_PAD, "Keypad 8")
	KEY(0x076, KEYCODE_ESC, "Esc")
	KEY(0x077, KEYCODE_NUMLOCK, "Num Lock")
	KEY(0x078, KEYCODE_F11, "F11")
	KEY(0x079, KEYCODE_PLUS_PAD, "Keypad +")
	KEY(0x07a, KEYCODE_3_PAD, "Keypad 3")
	KEY(0x07b, KEYCODE_MINUS_PAD, "Keypad -")
	KEY(0x07c, KEYCODE_ASTERISK, "Keypad *")
	KEY(0x07d, KEYCODE_9_PAD, "Keypad 9")
	KEY(0x07e, KEYCODE_SCRLOCK, "Scroll Lock")

	PORT_START("KEY8")
	KEY(0x083, KEYCODE_F7, "F7")

	PORT_START("EXT0")

	PORT_START("EXT1")
	KEY(0x111, KEYCODE_RALT, "Right Alt")
	KEY(0x114, KEYCODE_RCONTROL, "Right Ctrl")
	KEY(0x11f, KEYCODE_LWIN, "Left GUI")

	PORT_START("EXT2")
	KEY(0x127, KEYCODE_RWIN, "Right GUI")
	KEY(0x12f, KEYCODE_MENU, "Menu")

	PORT_START("EXT3")

	PORT_START("EXT4")
	KEY(0x14a, KEYCODE_SLASH_PAD, "Keypad /")

	PORT_START("EXT5")
	KEY(0x15a, KEYCODE_ENTER_PAD, "Keypad Enter")

	PORT_START("EXT6")
	KEY(0x169, KEYCODE_END, "End")
	KEY(0x16b, KEYCODE_LEFT, "Left")
	KEY(0x16c, KEYCODE_HOME, "Home")

	PORT_START("EXT7")
	KEY(0x170, KEYCODE_INSERT, "Insert")
	KEY(0x171, KEYCODE_DEL, "Delete")
	KEY(0x172, KEYCODE_DOWN, "Down")
	KEY(0x174, KEYCODE_RIGHT, "Right")
	KEY(0x175, KEYCODE_UP, "Up")
	KEY(0x177, KEYCODE_PAUSE, "Pause")
	KEY(0x17a, KEYCODE_PGDN, "Page Down")
	KEY(0x17c, KEYCODE_PRTSCR, "Print Screen")
	KEY(0x17d, KEYCODE_PGUP, "Page Up")
INPUT_PORTS_END

static constexpr unsigned KEY_BUFFER = 16;
static constexpr u16 KEY_PRINT_SCREEN = 0x17c;
static constexpr u16 KEY_PAUSE = 0x177;

rosco_ps2_keyboard_device::rosco_ps2_keyboard_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: rosco_ps2_device_base(mconfig, ROSCO_PS2_KEYBOARD, tag, owner, clock)
	, m_led_outputs(*this, "led%u", 0U)
	, m_repeat_timer(nullptr)
	, m_repeating(0)
	, m_rate(0x2b)
	, m_scanning(1)
	, m_waiting(0)
	, m_last(0)
{
}

ioport_constructor rosco_ps2_keyboard_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(rosco_ps2_keyboard);
}

void rosco_ps2_keyboard_device::device_start()
{
	rosco_ps2_device_base::device_start();

	m_repeat_timer = timer_alloc(FUNC(rosco_ps2_keyboard_device::repeat), this);

	save_item(NAME(m_repeating));
	save_item(NAME(m_rate));
	save_item(NAME(m_scanning));
	save_item(NAME(m_waiting));
	save_item(NAME(m_last));
}

void rosco_ps2_keyboard_device::defaults()
{
	m_rate = 0x2b;
	m_scanning = 1;
	m_repeating = 0;
	m_repeat_timer->enable(false);
}

// b0 Scroll Lock, b1 Num Lock, b2 Caps Lock
void rosco_ps2_keyboard_device::set_leds(u8 leds)
{
	for (int led = 0; led < 3; led++)
		m_led_outputs[led] = BIT(leds, led);
}

void rosco_ps2_keyboard_device::self_test_done()
{
	send(0xaa);
}

INPUT_CHANGED_MEMBER(rosco_ps2_keyboard_device::key_changed)
{
	const u16 key = param;
	if (newval && key != KEY_PAUSE)
	{
		// 250ms to a second until a held key repeats
		m_repeating = key;
		m_repeat_timer->adjust(attotime::from_msec(250 * (1 + BIT(m_rate, 5, 2))), key);
	}
	else if (!newval && key == m_repeating)
	{
		m_repeating = 0;
		m_repeat_timer->enable(false);
	}
	send_key(key, newval);
}

TIMER_CALLBACK_MEMBER(rosco_ps2_keyboard_device::repeat)
{
	send_key(param, true);

	// 30 to 2 times a second
	const unsigned period_us = ((8 + BIT(m_rate, 0, 3)) << BIT(m_rate, 3, 2)) * 4170;
	m_repeat_timer->adjust(attotime::from_usec(period_us), param);
}

void rosco_ps2_keyboard_device::send_key(u16 key, bool down)
{
	if (!m_scanning)
		return;

	u8 codes[8];
	unsigned count = 0;
	const auto put = [&codes, &count] (std::initializer_list<u8> data) { for (u8 code : data) codes[count++] = code; };

	if (key == KEY_PAUSE)
	{
		// Both halves at once, and nothing on release
		if (down)
			put({ 0xe1, 0x14, 0x77, 0xe1, 0xf0, 0x14, 0xf0, 0x77 });
	}
	else if (key == KEY_PRINT_SCREEN)
	{
		// Comes with a shift of its own
		if (down)
			put({ 0xe0, 0x12, 0xe0, 0x7c });
		else
			put({ 0xe0, 0xf0, 0x7c, 0xe0, 0xf0, 0x12 });
	}
	else
	{
		if (BIT(key, 8))
			put({ 0xe0 });
		if (!down)
			put({ 0xf0 });
		put({ u8(key) });
	}

	if (pending() + count > KEY_BUFFER)
	{
		// One more place in the buffer says that keys were lost
		if (pending() <= KEY_BUFFER)
			send(0x00);
		return;
	}
	for (unsigned i = 0; i < count; i++)
		send(codes[i]);
}

void rosco_ps2_keyboard_device::sent(u8 data)
{
	if (data != 0xfe)
		m_last = data;
}

void rosco_ps2_keyboard_device::command_w(u8 data)
{
	const u8 waiting = m_waiting;
	m_waiting = 0;
	if (waiting && data < 0x80)
	{
		switch (waiting)
		{
		case 0xed:
			set_leds(data);
			reply({ 0xfa });
			break;
		case 0xf0:
			// Set 2 is the only one there is
			if (data == 0)
				reply({ 0xfa, 0x02 });
			else
				reply({ u8(data == 2 ? 0xfa : 0xfe) });
			break;
		case 0xf3:
			m_rate = data;
			reply({ 0xfa });
			break;
		}
		return;
	}

	switch (data)
	{
	case 0xed: // LEDs
	case 0xf0: // scan code set
	case 0xf3: // repeat rate
		m_waiting = data;
		reply({ 0xfa });
		break;

	case 0xee: // echo
		reply({ 0xee });
		break;

	case 0xf2: // identify
		reply({ 0xfa, 0xab, 0x83 });
		break;

	case 0xf4: // enable
		flush();
		m_scanning = 1;
		reply({ 0xfa });
		break;

	case 0xf5: // disable
	case 0xf6: // defaults
		flush();
		defaults();
		m_scanning = data == 0xf6;
		reply({ 0xfa });
		break;

	case 0xfe: // resend
		reply({ m_last });
		break;

	case 0xff: // reset
		flush();
		defaults();
		set_leds(0);
		self_test();
		reply({ 0xfa });
		break;

	default:
		reply({ 0xfe });
		break;
	}
}


/*
 * The mouse: three buttons, three-byte packets
 */

static INPUT_PORTS_START( rosco_ps2_mouse )
	PORT_START("X")
	PORT_BIT(0xffff, 0, IPT_MOUSE_X) PORT_SENSITIVITY(100) PORT_KEYDELTA(0) PORT_NAME("PS/2 Mouse X")

	PORT_START("Y")
	PORT_BIT(0xffff, 0, IPT_MOUSE_Y) PORT_SENSITIVITY(100) PORT_KEYDELTA(0) PORT_NAME("PS/2 Mouse Y")

	PORT_START("BUTTONS")
	PORT_BIT(0x01, IP_ACTIVE_HIGH, IPT_OTHER) PORT_CODE(MOUSECODE_BUTTON1) PORT_NAME("PS/2 Mouse Left Button")
	PORT_BIT(0x02, IP_ACTIVE_HIGH, IPT_OTHER) PORT_CODE(MOUSECODE_BUTTON2) PORT_NAME("PS/2 Mouse Right Button")
	PORT_BIT(0x04, IP_ACTIVE_HIGH, IPT_OTHER) PORT_CODE(MOUSECODE_BUTTON3) PORT_NAME("PS/2 Mouse Middle Button")
INPUT_PORTS_END

rosco_ps2_mouse_device::rosco_ps2_mouse_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: rosco_ps2_device_base(mconfig, ROSCO_PS2_MOUSE, tag, owner, clock)
	, m_x_port(*this, "X")
	, m_y_port(*this, "Y")
	, m_buttons_port(*this, "BUTTONS")
	, m_sample_timer(nullptr)
	, m_x(0)
	, m_y(0)
	, m_buttons(0)
	, m_packet{ 0, 0, 0 }
	, m_in_packet(0)
	, m_reporting(0)
	, m_remote(0)
	, m_scaling(0)
	, m_resolution(2)
	, m_rate(100)
	, m_waiting(0)
	, m_last(0)
{
}

ioport_constructor rosco_ps2_mouse_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(rosco_ps2_mouse);
}

void rosco_ps2_mouse_device::device_start()
{
	rosco_ps2_device_base::device_start();

	m_sample_timer = timer_alloc(FUNC(rosco_ps2_mouse_device::sample), this);

	save_item(NAME(m_x));
	save_item(NAME(m_y));
	save_item(NAME(m_buttons));
	save_item(NAME(m_packet));
	save_item(NAME(m_in_packet));
	save_item(NAME(m_reporting));
	save_item(NAME(m_remote));
	save_item(NAME(m_scaling));
	save_item(NAME(m_resolution));
	save_item(NAME(m_rate));
	save_item(NAME(m_waiting));
	save_item(NAME(m_last));
}

void rosco_ps2_mouse_device::defaults()
{
	m_reporting = 0;
	m_remote = 0;
	m_scaling = 0;
	m_resolution = 2;
	m_rate = 100;
	start_sampling();
}

void rosco_ps2_mouse_device::start_sampling()
{
	if (m_reporting && !m_remote)
	{
		const attotime period = attotime::from_hz(std::max<u8>(m_rate, 10));
		m_sample_timer->adjust(period, 0, period);
	}
	else
	{
		m_sample_timer->enable(false);
	}
}

void rosco_ps2_mouse_device::forget_movement()
{
	m_x = m_x_port->read();
	m_y = m_y_port->read();
}

void rosco_ps2_mouse_device::self_test_done()
{
	forget_movement();
	send(0xaa);
	send(0x00);
}

TIMER_CALLBACK_MEMBER(rosco_ps2_mouse_device::sample)
{
	// What happens while a packet waits to be read goes into the next one
	if (!pending() && (u16(m_x_port->read()) != m_x || u16(m_y_port->read()) != m_y || m_buttons_port->read() != m_buttons))
		report();
}

void rosco_ps2_mouse_device::report()
{
	// Movement that does not fit stays for the packet after this one. The
	// port counts down the screen, a mouse counts away from the user.
	const int dx = std::clamp<int>(s16(m_x_port->read() - m_x), -255, 255);
	const int down = std::clamp<int>(s16(m_y_port->read() - m_y), -255, 255);
	m_x += dx;
	m_y += down;
	m_buttons = m_buttons_port->read();

	const auto scaled = [this] (int counts)
	{
		static constexpr u8 table[6] = { 0, 1, 1, 3, 6, 9 };
		if (!m_scaling || m_remote)
			return counts;
		const int size = std::abs(counts);
		const int result = size < 6 ? table[size] : std::min(size * 2, 255);
		return counts < 0 ? -result : result;
	};
	const int x = scaled(dx), y = scaled(-down);
	m_packet[0] = 0x08 | m_buttons | (x < 0 ? 0x10 : 0) | (y < 0 ? 0x20 : 0);
	m_packet[1] = u8(x);
	m_packet[2] = u8(y);
	m_in_packet = 3;
	for (u8 data : m_packet)
		send(data);
}

void rosco_ps2_mouse_device::sent(u8 data)
{
	if (data != 0xfe)
		m_last = data;
}

void rosco_ps2_mouse_device::command_w(u8 data)
{
	const u8 waiting = m_waiting;
	m_waiting = 0;

	if (data == 0xfe && !waiting) // resend, a movement packet from its beginning
	{
		if (m_in_packet)
		{
			flush();
			reply({ m_packet[0], m_packet[1], m_packet[2] });
		}
		else
		{
			reply({ m_last });
		}
		return;
	}

	flush();
	m_in_packet = 0;

	if (waiting && data < 0xe6)
	{
		if (waiting == 0xe8)
			m_resolution = data & 3;
		else
			m_rate = data;
		start_sampling();
		reply({ 0xfa });
		return;
	}

	switch (data)
	{
	case 0xe6: // scaling 1:1
	case 0xe7: // scaling 2:1
		m_scaling = data & 1;
		reply({ 0xfa });
		break;

	case 0xe8: // resolution
	case 0xf3: // sample rate
		m_waiting = data;
		reply({ 0xfa });
		break;

	case 0xe9: // status
		reply({ 0xfa,
				u8((m_remote << 6) | (m_reporting << 5) | (m_scaling << 4)
						| (BIT(m_buttons_port->read(), 0) << 2) | (BIT(m_buttons_port->read(), 2) << 1) | BIT(m_buttons_port->read(), 1)),
				m_resolution, m_rate });
		break;

	case 0xeb: // read data
		send(0xfa);
		report();
		break;

	case 0xea: // stream mode
	case 0xf0: // remote mode
		m_remote = data == 0xf0;
		forget_movement();
		start_sampling();
		reply({ 0xfa });
		break;

	case 0xf2: // identify
		reply({ 0xfa, 0x00 });
		break;

	case 0xf4: // enable reporting
	case 0xf5: // disable reporting
		m_reporting = data == 0xf4;
		forget_movement();
		start_sampling();
		reply({ 0xfa });
		break;

	case 0xf6: // defaults
		defaults();
		forget_movement();
		reply({ 0xfa });
		break;

	case 0xff: // reset
		defaults();
		self_test();
		reply({ 0xfa });
		break;

	default:
		reply({ 0xfe });
		break;
	}
}


/*
 * The adapter
 */

rosco_gpio_ps2_device::rosco_gpio_ps2_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_GPIO_PS2, tag, owner, clock)
	, device_rosco_gpio_adapter_interface(mconfig, *this)
	, m_keyboard(*this, "kbd")
	, m_mouse(*this, "mouse")
{
}

void rosco_gpio_ps2_device::device_add_mconfig(machine_config &config)
{
	ROSCO_PS2_KEYBOARD(config, m_keyboard);
	m_keyboard->line_changed_cb().set(FUNC(rosco_gpio_ps2_device::line_changed));
	ROSCO_PS2_MOUSE(config, m_mouse);
	m_mouse->line_changed_cb().set(FUNC(rosco_gpio_ps2_device::line_changed));
}

void rosco_gpio_ps2_device::device_start()
{
}

void rosco_gpio_ps2_device::line_changed(int state)
{
	header_changed();
}

u16 rosco_gpio_ps2_device::header_r()
{
	return 0xf0ff
			| (m_keyboard->clock_r() << 8) | (m_keyboard->data_r() << 9)
			| (m_mouse->clock_r() << 10) | (m_mouse->data_r() << 11);
}

void rosco_gpio_ps2_device::header_w(u16 pins)
{
	m_keyboard->host_w(BIT(pins, 0), BIT(pins, 1));
	m_mouse->host_w(BIT(pins, 2), BIT(pins, 3));
}
