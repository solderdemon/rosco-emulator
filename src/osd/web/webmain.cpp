// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * OSD layer for running the emulator in a browser, normally in a Web Worker.
 *
 * There is no window and no main loop: main() sets the machine up and leaves
 * it standing, then the host calls web_run() to move emulated time forward and
 * collects the picture, sound, console output and GPIO levels through the
 * other web_* functions.
 */
#include "emu.h"
#include "emuopts.h"
#include "ioport.h"
#include "main.h"
#include "output.h"
#include "render.h"
#include "screen.h"

#include "webbridge.h"

#include "modules/lib/osdobj_common.h"

#include "interface/midiport.h"
#include "interface/nethandler.h"
#include "interface/output.h"
#include "ui/menuitem.h"

#include <emscripten.h>

#include <algorithm>
#include <cstdio>
#include <vector>


web_bridge &web_bridge::instance()
{
	static web_bridge bridge;
	return bridge;
}


// The frontend casts its options to this class and reads -video from it
const options_entry osd_options::s_option_entries[] =
{
	{ OSDOPTION_VIDEO, OSDOPTVAL_NONE, core_options::option_type::STRING, "video output method (none: the host draws the picture)" },
	{ nullptr }
};

osd_options::osd_options()
	: emu_options()
{
	add_entries(osd_options::s_option_entries);
}


void osd_setup_osd_specific_emu_options(emu_options &opts)
{
	opts.add_entries(osd_options::s_option_entries);
}

void osd_set_aggressive_input_focus(bool aggressive_focus)
{
}


namespace {

constexpr int GPIO_PINS = 32;
constexpr int GPIO_PORTS = 4;

class web_osd_interface : public osd_interface, osd_output
{
public:
	web_osd_interface() { osd_output::push(this); }
	virtual ~web_osd_interface() { osd_output::pop(this); }

	running_machine *machine() { return m_machine; }

	uint32_t *picture() { return m_picture.empty() ? nullptr : &m_picture[0]; }
	int width() const { return m_width; }
	int height() const { return m_height; }
	uint32_t frame() const { return m_frame; }

	std::vector<int16_t> &sound() { return m_sound; }

	void press(uint32_t mask)
	{
		for (int pin = 0; pin < GPIO_PINS; pin++)
			if (m_buttons[pin])
				m_buttons[pin]->set_value(BIT(mask, pin));
	}

	uint32_t pins() const { return levels(m_pins, GPIO_PINS); }
	uint32_t directions() const { return levels(m_directions, GPIO_PORTS); }

	virtual void init(running_machine &machine) override
	{
		m_machine = &machine;

		// Screens are only drawn while some render target shows them
		render_target *const target = machine.render().target_alloc();
		target->set_bounds(640, 480);
	}

	virtual void update(bool skip_redraw) override
	{
		// The first updates come before the cards have started
		if (!m_gpio_found && m_machine->phase() == machine_phase::RUNNING)
			find_gpio();

		screen_device *const screen = video_card();
		if (!screen)
			return;

		bitmap_rgb32 &bitmap = screen->curbitmap().as_rgb32();
		const rectangle &area = screen->visible_area();
		if (!bitmap.valid() || !bitmap.cliprect().contains(area))
			return;

		m_width = area.width();
		m_height = area.height();
		m_picture.resize(m_width * m_height);
		uint32_t *dst = &m_picture[0];
		for (int y = area.min_y; y <= area.max_y; y++)
		{
			const uint32_t *src = &bitmap.pix(y, area.min_x);
			for (int x = 0; x < m_width; x++)
			{
				// canvas ImageData is R, G, B, A in memory
				const rgb_t color(*src++);
				*dst++ = 0xff000000 | (uint32_t(color.b()) << 16) | (uint32_t(color.g()) << 8) | color.r();
			}
		}
		m_frame++;
	}

	virtual void input_update(bool relative_reset) override { }
	virtual void check_osd_inputs() override { }
	virtual void set_verbose(bool print_verbose) override { }

	virtual void init_debugger() override { }
	virtual void wait_for_debugger(device_t &device, bool firststop) override { }

	virtual bool no_sound() override { return false; }
	virtual bool sound_external_per_channel_volume() override { return false; }
	virtual bool sound_split_streams_per_source() override { return false; }
	virtual uint32_t sound_get_generation() override { return 1; }
	virtual osd::audio_info sound_get_information() override
	{
		osd::audio_info result;
		result.m_generation = 1;
		result.m_default_sink = 1;
		result.m_default_source = 0;
		result.m_nodes.resize(1);
		auto &node = result.m_nodes[0];
		node.m_name = "web";
		node.m_display_name = "Web Audio";
		node.m_id = 1;
		node.m_rate.m_default_rate = 0; // use the configured sample rate
		node.m_rate.m_min_rate = 0;
		node.m_rate.m_max_rate = 0;
		node.m_sinks = 2;
		node.m_sources = 0;
		node.m_port_names = { "L", "R" };
		node.m_port_positions = { osd::channel_position::FL(), osd::channel_position::FR() };
		if (m_stream_open)
		{
			result.m_streams.resize(1);
			result.m_streams[0].m_id = 1;
			result.m_streams[0].m_node = 1;
		}
		return result;
	}
	virtual uint32_t sound_stream_sink_open(uint32_t node, std::string name, uint32_t rate) override
	{
		if (m_stream_open)
			return 0;
		m_stream_open = true;
		return 1;
	}
	virtual uint32_t sound_stream_source_open(uint32_t node, std::string name, uint32_t rate) override { return 0; }
	virtual void sound_stream_close(uint32_t id) override { m_stream_open = false; }
	virtual void sound_stream_sink_update(uint32_t id, const int16_t *buffer, int samples_this_frame) override
	{
		// A host that never collects the sound must not make this grow
		constexpr size_t LIMIT = 48000 * 2;
		if (m_sound.size() > LIMIT)
			m_sound.clear();
		m_sound.insert(m_sound.end(), buffer, buffer + samples_this_frame * 2);
	}
	virtual void sound_stream_source_update(uint32_t id, int16_t *buffer, int samples_this_frame) override { }
	virtual void sound_stream_set_volumes(uint32_t id, const std::vector<float> &db) override { }
	virtual void sound_begin_update() override { }
	virtual void sound_end_update() override { }

	virtual void customize_input_type_list(std::vector<input_type_entry> &typelist) override { }

	virtual void add_audio_to_recording(const int16_t *buffer, int samples_this_frame) override { }
	virtual std::vector<ui::menu_item> get_slider_list() override { return {}; }

	virtual osd_font::ptr font_alloc() override { return nullptr; }
	virtual bool get_font_families(std::string const &font_path, std::vector<std::pair<std::string, std::string> > &result) override { return false; }

	virtual bool execute_command(const char *command) override { return false; }

	virtual std::unique_ptr<osd::midi_input_port> create_midi_input(std::string_view name) override { return nullptr; }
	virtual std::unique_ptr<osd::midi_output_port> create_midi_output(std::string_view name) override { return nullptr; }
	virtual std::vector<osd::midi_port_info> list_midi_ports() override { return {}; }

	virtual std::unique_ptr<osd::network_device> open_network_device(int id, osd::network_handler &handler) override { return nullptr; }
	virtual std::vector<osd::network_device_info> list_network_devices() override { return {}; }

	virtual void output_callback(osd_output_channel channel, const util::format_argument_pack<char> &args) override
	{
		if (channel == OSD_OUTPUT_CHANNEL_ERROR || channel == OSD_OUTPUT_CHANNEL_WARNING)
			fputs(util::string_format(args).c_str(), stderr);
	}

private:
	screen_device *video_card()
	{
		for (screen_device &screen : screen_device_enumerator(m_machine->root_device()))
			return &screen;
		return nullptr;
	}

	static uint32_t levels(osd::output_item const *const *items, int count)
	{
		uint32_t result = 0;
		for (int i = 0; i < count; i++)
			if (items[i] && items[i]->value())
				result |= 1U << i;
		return result;
	}

	void find_gpio()
	{
		m_gpio_found = true;
		m_machine->output().notify_all(
				[this] (osd::output_item const &item)
				{
					int index;
					const std::string name(item.name());
					if (sscanf(name.c_str(), "gpio_pin%d", &index) == 1 && index < GPIO_PINS)
						m_pins[index] = &item;
					else if (sscanf(name.c_str(), "gpio_dir%d", &index) == 1 && index < GPIO_PORTS)
						m_directions[index] = &item;
				});
		for (auto &port : m_machine->ioport().ports())
		{
			const std::string &tag = port.first;
			const auto at = tag.find(":gpio:PORT.");
			if (at == std::string::npos)
				continue;
			const int first = (tag.back() - '0') * 8;
			for (ioport_field &field : port.second->fields())
				for (int bit = 0; bit < 8; bit++)
					if (field.mask() == (1 << bit))
						m_buttons[first + bit] = &field;
		}
	}

	running_machine *m_machine = nullptr;
	std::vector<uint32_t> m_picture;
	int m_width = 0;
	int m_height = 0;
	uint32_t m_frame = 0;
	std::vector<int16_t> m_sound;
	bool m_stream_open = false;
	bool m_gpio_found = false;
	ioport_field *m_buttons[GPIO_PINS] = { };
	osd::output_item const *m_pins[GPIO_PINS] = { };
	osd::output_item const *m_directions[GPIO_PORTS] = { };
};

web_osd_interface *s_osd;

template <typename T, typename U>
int drain(T &from, U *to, int count)
{
	const int moved = std::min<int>(count, from.size());
	std::copy_n(from.begin(), moved, to);
	from.erase(from.begin(), from.begin() + moved);
	return moved;
}

} // anonymous namespace


extern "C" {

// Runs the machine for some emulated milliseconds. Returns 0 once it has
// asked to exit.
EMSCRIPTEN_KEEPALIVE int web_run(double msec)
{
	running_machine *const machine = s_osd->machine();
	const attotime stop = machine->scheduler().time() + attotime::from_double(msec / 1000.0);
	while (!machine->scheduled_event_pending() && machine->scheduler().time() < stop)
		machine->scheduler().timeslice();
	return !machine->scheduled_event_pending();
}

// Emulated seconds since power-on
EMSCRIPTEN_KEEPALIVE double web_time() { return s_osd->machine()->time().as_double(); }

EMSCRIPTEN_KEEPALIVE uint32_t *web_picture() { return s_osd->picture(); }
EMSCRIPTEN_KEEPALIVE int web_picture_width() { return s_osd->width(); }
EMSCRIPTEN_KEEPALIVE int web_picture_height() { return s_osd->height(); }
EMSCRIPTEN_KEEPALIVE uint32_t web_picture_frame() { return s_osd->frame(); }

// Interleaved stereo; returns the number of int16 values, not of frames
EMSCRIPTEN_KEEPALIVE int web_sound_read(int16_t *buffer, int count) { return drain(s_osd->sound(), buffer, count); }

// The PSG's outputs A, B and C, interleaved at 48 kHz; also counts values
EMSCRIPTEN_KEEPALIVE int web_channels_read(int16_t *buffer, int count) { return drain(web_bridge::instance().channels, buffer, count); }

EMSCRIPTEN_KEEPALIVE int web_console_read(uint8_t *buffer, int count) { return drain(web_bridge::instance().console_out, buffer, count); }
EMSCRIPTEN_KEEPALIVE void web_console_write(const uint8_t *data, int count)
{
	auto &in = web_bridge::instance().console_in;
	in.insert(in.end(), data, data + count);
}

// b0-b7 are port A, b8-b15 port B and so on
EMSCRIPTEN_KEEPALIVE uint32_t web_gpio_pins() { return s_osd->pins(); }
EMSCRIPTEN_KEEPALIVE uint32_t web_gpio_directions() { return s_osd->directions(); }
EMSCRIPTEN_KEEPALIVE void web_gpio_press(uint32_t mask) { s_osd->press(mask); }

} // extern "C"


int main(int argc, char **argv)
{
	setvbuf(stderr, nullptr, _IOLBF, 0);

	std::vector<std::string> args(argv, argv + argc);
	osd_options options;
	web_osd_interface osd;
	s_osd = &osd;
	return emulator_info::start_frontend(options, osd, args);
}
