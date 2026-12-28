// license:BSD-3-Clause
// copyright-holders:Olivier Galibert, R. Belmont, SolderDemon
// osdlib_unix.cpp without SDL, processes and dynamic libraries

#include "osdcore.h"
#include "modules/lib/osdlib.h"

#include <cstdio>
#include <cstdlib>

#include <unistd.h>


const char *osd_getenv(const char *name)
{
	return getenv(name);
}

int osd_setenv(const char *name, const char *value, int overwrite)
{
	return setenv(name, value, overwrite);
}

void osd_process_kill()
{
	std::abort();
}

void osd_break_into_debugger(const char *message)
{
	printf("Ignoring MAME exception: %s\n", message);
}

std::pair<std::error_condition, unsigned> osd_get_cache_line_size() noexcept
{
	return std::make_pair(std::errc::not_supported, 0U);
}

std::string osd_get_clipboard_text() noexcept
{
	return std::string();
}

std::error_condition osd_set_clipboard_text(std::string_view text) noexcept
{
	return std::errc::not_supported;
}

int osd_getpid() noexcept
{
	return getpid();
}


namespace osd {

namespace {

class dynamic_module_none : public dynamic_module
{
protected:
	virtual generic_fptr_t get_symbol_address(char const *symbol) override { return nullptr; }
};

} // anonymous namespace


bool invalidate_instruction_cache(void const *start, std::size_t size) noexcept
{
	return true;
}

void *virtual_memory_allocation::do_alloc(std::initializer_list<std::size_t> blocks, unsigned intent, std::size_t &size, std::size_t &page_size) noexcept
{
	return nullptr;
}

void virtual_memory_allocation::do_free(void *start, std::size_t size) noexcept
{
}

bool virtual_memory_allocation::do_set_access(void *start, std::size_t size, unsigned access) noexcept
{
	return false;
}

dynamic_module::ptr dynamic_module::open(std::vector<std::string> &&names)
{
	return std::make_unique<dynamic_module_none>();
}

} // namespace osd
