// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 *   register   m68k      6502    write                   read
 *   0          $F40001   $C400   port A latch            port A pins
 *   1          $F40003   $C401   port B latch            port B pins
 *   2          $F40005   $C402   direction, b0-b3 = A-D  not driven
 *   3          $F40007   $C403   port C latch            port C pins
 *   4          $F40009   $C404   port D latch            port D pins
 *
 * The m68k card repeats every 16 bytes over $F40000-$F41FFF and answers /LDS
 * cycles only. The 6502 card decodes $C400-$C407 fully.
 *
 * Every pin has a 10k pull-up. The machine inputs act as push buttons to
 * ground: a pin is low for as long as its input is held. The gpio_pin0-
 * gpio_pin31 outputs carry the level on each header pin, and gpio_dir0-
 * gpio_dir3 are 1 while port A-D is an output.
 *
 * An adapter board can be plugged into either header, for example with
 * -bus2:gpio:j2 ps2 on the command line.
 */
#include "emu.h"
#include "gpio.h"

#include "gpio_ps2.h"


DEFINE_DEVICE_TYPE(ROSCO_GPIO_HEADER, rosco_gpio_header_device, "rosco_gpio_header", "SolderDemon GPIO header")
DEFINE_DEVICE_TYPE(ROSCO_M68K_GPIO, rosco_m68k_gpio_device, "rosco_m68k_gpio", "SolderDemon m68k GPIO r1")
DEFINE_DEVICE_TYPE(ROSCO_6502_GPIO, rosco_6502_gpio_device, "rosco_6502_gpio", "SolderDemon 6502 GPIO r1")


#define GPIO_PIN(bit, name) \
	PORT_BIT(1 << (bit), IP_ACTIVE_LOW, IPT_OTHER) PORT_NAME("GPIO " name " to GND") \
	PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(rosco_gpio_device_base::header_changed), 0)

static INPUT_PORTS_START( rosco_gpio )
	PORT_START("PORT.0")
	GPIO_PIN(0, "A0 (J2 pin 1)")
	GPIO_PIN(1, "A1 (J2 pin 2)")
	GPIO_PIN(2, "A2 (J2 pin 3)")
	GPIO_PIN(3, "A3 (J2 pin 4)")
	GPIO_PIN(4, "A4 (J2 pin 5)")
	GPIO_PIN(5, "A5 (J2 pin 6)")
	GPIO_PIN(6, "A6 (J2 pin 7)")
	GPIO_PIN(7, "A7 (J2 pin 8)")

	PORT_START("PORT.1")
	GPIO_PIN(0, "B0 (J2 pin 9)")
	GPIO_PIN(1, "B1 (J2 pin 10)")
	GPIO_PIN(2, "B2 (J2 pin 11)")
	GPIO_PIN(3, "B3 (J2 pin 12)")
	GPIO_PIN(4, "B4 (J2 pin 13)")
	GPIO_PIN(5, "B5 (J2 pin 14)")
	GPIO_PIN(6, "B6 (J2 pin 15)")
	GPIO_PIN(7, "B7 (J2 pin 16)")

	PORT_START("PORT.2")
	GPIO_PIN(0, "C0 (J3 pin 1)")
	GPIO_PIN(1, "C1 (J3 pin 2)")
	GPIO_PIN(2, "C2 (J3 pin 3)")
	GPIO_PIN(3, "C3 (J3 pin 4)")
	GPIO_PIN(4, "C4 (J3 pin 5)")
	GPIO_PIN(5, "C5 (J3 pin 6)")
	GPIO_PIN(6, "C6 (J3 pin 7)")
	GPIO_PIN(7, "C7 (J3 pin 8)")

	PORT_START("PORT.3")
	GPIO_PIN(0, "D0 (J3 pin 9)")
	GPIO_PIN(1, "D1 (J3 pin 10)")
	GPIO_PIN(2, "D2 (J3 pin 11)")
	GPIO_PIN(3, "D3 (J3 pin 12)")
	GPIO_PIN(4, "D4 (J3 pin 13)")
	GPIO_PIN(5, "D5 (J3 pin 14)")
	GPIO_PIN(6, "D6 (J3 pin 15)")
	GPIO_PIN(7, "D7 (J3 pin 16)")
INPUT_PORTS_END


rosco_gpio_header_device::rosco_gpio_header_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_GPIO_HEADER, tag, owner, clock)
	, device_single_card_slot_interface<device_rosco_gpio_adapter_interface>(mconfig, *this)
	, m_changed_cb(*this)
{
}

void rosco_gpio_header_device::device_start()
{
}

u16 rosco_gpio_header_device::pins_r()
{
	device_rosco_gpio_adapter_interface *const adapter = get_card_device();
	return adapter ? adapter->header_r() : 0xffff;
}

void rosco_gpio_header_device::pins_w(u16 pins)
{
	device_rosco_gpio_adapter_interface *const adapter = get_card_device();
	if (adapter)
		adapter->header_w(pins);
}


device_rosco_gpio_adapter_interface::device_rosco_gpio_adapter_interface(const machine_config &mconfig, device_t &device)
	: device_interface(device, "roscogpio")
	, m_header(dynamic_cast<rosco_gpio_header_device *>(device.owner()))
{
}


static void rosco_gpio_adapters(device_slot_interface &device)
{
	device.option_add("ps2", ROSCO_GPIO_PS2);
}

rosco_gpio_device_base::rosco_gpio_device_base(const machine_config &mconfig, device_type type, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, type, tag, owner, clock)
	, device_rosco_card_interface(mconfig, *this)
	, m_latch{ 0, 0, 0, 0 }
	, m_inputs(*this, "PORT.%u", 0U)
	, m_headers(*this, "j%u", 2U)
	, m_pins(*this, "gpio_pin%u", 0U)
	, m_dirs(*this, "gpio_dir%u", 0U)
	, m_dir(0)
{
}

ioport_constructor rosco_gpio_device_base::device_input_ports() const
{
	return INPUT_PORTS_NAME(rosco_gpio);
}

void rosco_gpio_device_base::device_add_mconfig(machine_config &config)
{
	for (auto &header : m_headers)
	{
		ROSCO_GPIO_HEADER(config, header);
		rosco_gpio_adapters(*header);
		header->set_default_option(nullptr);
		header->set_fixed(false);
		header->changed_cb().set(FUNC(rosco_gpio_device_base::adapter_changed));
	}
}

void rosco_gpio_device_base::device_start()
{
	save_item(NAME(m_latch));
	save_item(NAME(m_dir));
}

void rosco_gpio_device_base::device_reset()
{
	m_dir = 0;
	update_pins();
}

INPUT_CHANGED_MEMBER(rosco_gpio_device_base::header_changed)
{
	update_pins();
}

void rosco_gpio_device_base::adapter_changed(int state)
{
	update_pins();
}

// An output port reads back what it drives, whatever is on the header
u8 rosco_gpio_device_base::port_level(int port)
{
	if (BIT(m_dir, port))
		return m_latch[port];
	return m_inputs[port]->read() & (m_headers[port >> 1]->pins_r() >> ((port & 1) * 8));
}

void rosco_gpio_device_base::update_pins()
{
	for (int header = 0; header < 2; header++)
		m_headers[header]->pins_w(port_level(header * 2) | (port_level(header * 2 + 1) << 8));

	for (int port = 0; port < 4; port++)
	{
		const u8 level = port_level(port);
		for (int bit = 0; bit < 8; bit++)
			m_pins[port * 8 + bit] = BIT(level, bit);
		m_dirs[port] = BIT(m_dir, port);
	}
}

u8 rosco_gpio_device_base::reg_r(offs_t offset, u8 floating)
{
	if (offset == 2 || offset > 4)
		return floating;

	return port_level((offset > 2) ? (offset - 1) : offset);
}

void rosco_gpio_device_base::reg_w(offs_t offset, u8 data)
{
	if (offset > 4)
		return;

	if (offset == 2)
		m_dir = data & 0x0f;
	else
		m_latch[(offset > 2) ? (offset - 1) : offset] = data;

	update_pins();
}


rosco_m68k_gpio_device::rosco_m68k_gpio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: rosco_gpio_device_base(mconfig, ROSCO_M68K_GPIO, tag, owner, clock)
{
}

void rosco_m68k_gpio_device::device_start()
{
	rosco_gpio_device_base::device_start();

	// Reset does not reach these latches and they power up at random. Start
	// with something other than zero so that software relying on it shows up.
	std::fill(std::begin(m_latch), std::end(m_latch), 0xa5);

	bus().claim(*this, 0xf40000, 0xf41fff);
	bus().space().install_readwrite_handler(0xf40000, 0xf41fff,
			read16s_delegate(*this, FUNC(rosco_m68k_gpio_device::read)),
			write16s_delegate(*this, FUNC(rosco_m68k_gpio_device::write)));
}

u16 rosco_m68k_gpio_device::read(offs_t offset, u16 mem_mask)
{
	if (ACCESSING_BITS_0_7)
		return 0xff00 | reg_r(offset & 7, 0xff);

	bus().bus_error(0xf40000 + (offset << 1), false);
	return 0xffff;
}

void rosco_m68k_gpio_device::write(offs_t offset, u16 data, u16 mem_mask)
{
	if (ACCESSING_BITS_0_7)
		reg_w(offset & 7, data & 0xff);
	else
		bus().bus_error(0xf40000 + (offset << 1), true);
}


rosco_6502_gpio_device::rosco_6502_gpio_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: rosco_gpio_device_base(mconfig, ROSCO_6502_GPIO, tag, owner, clock)
{
}

void rosco_6502_gpio_device::device_start()
{
	rosco_gpio_device_base::device_start();

	bus().claim(*this, 0xc400, 0xc407);
	bus().space().install_readwrite_handler(0xc400, 0xc407,
			read8sm_delegate(*this, FUNC(rosco_6502_gpio_device::read)),
			write8sm_delegate(*this, FUNC(rosco_6502_gpio_device::reg_w)));
}

void rosco_6502_gpio_device::device_reset()
{
	std::fill(std::begin(m_latch), std::end(m_latch), 0);
	rosco_gpio_device_base::device_reset();
}

u8 rosco_6502_gpio_device::read(offs_t offset)
{
	// A floating bus holds the last byte on it, the operand's high byte
	return reg_r(offset, 0xc4);
}
