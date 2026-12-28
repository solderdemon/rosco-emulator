// license:BSD-3-Clause
// copyright-holders:SolderDemon
// Forced include for everything in the web OSD
#ifndef MAME_OSD_WEB_WEBPREFIX_H
#define MAME_OSD_WEB_WEBPREFIX_H

// The shared OSD sources only know Emscripten through the SDL port's names
#define SDLMAME_UNIX 1
#define SDLMAME_EMSCRIPTEN 1
#define SDLMAME_NO64BITIO 1

#endif // MAME_OSD_WEB_WEBPREFIX_H
