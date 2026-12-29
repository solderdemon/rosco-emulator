// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * Hands the PSG's three outputs to the page of the browser build, before the
 * audio card mixes them down to stereo.
 */
#ifndef ROSCO_EXPANSION_WEBSCOPE_H
#define ROSCO_EXPANSION_WEBSCOPE_H

#pragma once

class rosco_web_scope_device : public device_t, public device_sound_interface
{
public:
	rosco_web_scope_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

protected:
	virtual void device_start() override ATTR_COLD;

	virtual void sound_stream_update(sound_stream &stream) override;
};

DECLARE_DEVICE_TYPE(ROSCO_WEB_SCOPE, rosco_web_scope_device)

#endif // ROSCO_EXPANSION_WEBSCOPE_H
