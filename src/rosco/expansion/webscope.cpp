// license:BSD-3-Clause
// copyright-holders:SolderDemon
#include "emu.h"
#include "webscope.h"

#include "web/webbridge.h"

#include <algorithm>


DEFINE_DEVICE_TYPE(ROSCO_WEB_SCOPE, rosco_web_scope_device, "rosco_web_scope", "Browser oscilloscope")

static constexpr int CHANNELS = 3;
static constexpr int SAMPLE_RATE = 48000;


rosco_web_scope_device::rosco_web_scope_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ROSCO_WEB_SCOPE, tag, owner, clock)
	, device_sound_interface(mconfig, *this)
{
}

void rosco_web_scope_device::device_start()
{
	stream_alloc(CHANNELS, 0, SAMPLE_RATE);
}

void rosco_web_scope_device::sound_stream_update(sound_stream &stream)
{
	auto &channels = web_bridge::instance().channels;

	// A host that never collects the samples must not make this grow
	if (channels.size() > SAMPLE_RATE * CHANNELS)
		channels.clear();

	for (int i = 0; i < stream.samples(); i++)
		for (int channel = 0; channel < CHANNELS; channel++)
			channels.push_back(s16(std::clamp(stream.get(channel, i), -1.0f, 1.0f) * 32767));
}
