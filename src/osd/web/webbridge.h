// license:BSD-3-Clause
// copyright-holders:SolderDemon
/*
 * State shared between the emulated machine and the JavaScript host. The web
 * build has a single thread, so nothing here is locked.
 */
#ifndef MAME_OSD_WEB_WEBBRIDGE_H
#define MAME_OSD_WEB_WEBBRIDGE_H

#pragma once

#include <cstdint>
#include <deque>
#include <vector>

struct web_bridge
{
	std::deque<uint8_t> console_in;
	std::vector<uint8_t> console_out;
	std::vector<int16_t> channels;

	static web_bridge &instance();
};

#endif // MAME_OSD_WEB_WEBBRIDGE_H
