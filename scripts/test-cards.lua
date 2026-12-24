-- license:BSD-3-Clause
-- copyright-holders:SolderDemon
--
-- Pokes every plugged-in expansion card from outside the CPU. Run by
-- test-cards.py, which looks for the CARDS lines this prints.

local machine = manager.machine
local mem = machine.devices[":maincpu"].spaces["program"]
local m68k = machine.system.name:find("m68k") ~= nil
local failed = 0

local function present(card)
	for tag in pairs(machine.devices) do
		if tag:match("^:bus%d:" .. card .. "$") then return tag end
	end
end

local function check(what, got, want)
	if got ~= want then
		failed = failed + 1
		print(string.format("CARDS FAIL %s: got %s, want %s", what, tostring(got), tostring(want)))
	end
end

local function r(a) return mem:read_u8(a) end
local function w(a, d) mem:write_u8(a, d) end

local function ram_m68k()
	local cells = { 0x100000, 0x1fffff, 0x200000, 0x300001, 0x400002, 0x4fffff }
	for i, a in ipairs(cells) do w(a, 0x30 + i) end
	for i, a in ipairs(cells) do check(string.format("ram %06x", a), r(a), 0x30 + i) end
	mem:write_u32(0x234560, 0x12345678)
	check("ram byte order", r(0x234561), 0x34)
end

local function ram_6502()
	for page = 0, 255 do
		w(0xcf00, page)
		w(0xd000, page)
		w(0xdfff, page ~ 0x5a)
	end
	w(0xce00, 3)                -- JP1 selects $CF00, so this must not latch
	check("ram page register", r(0xd000), 255)
	for page = 0, 255 do
		w(0xcfff, page)
		check("ram page start " .. page, r(0xd000), page)
		check("ram page end " .. page, r(0xdfff), page ~ 0x5a)
	end
end

-- a button to ground on A0
local function gpio_button(state)
	local port = machine.ioport.ports[present("gpio") .. ":PORT.0"]
	for _, field in pairs(port.fields) do
		if field.mask == 1 then field:set_value(state) end
	end
end

local function gpio_a0(what, level)
	check("gpio button " .. what, r(m68k and 0xf40001 or 0xc400), 0xfe | level)
	check("gpio pin output " .. what, machine.devices[present("gpio")]:output("gpio_pin0"):get(), level)
end

local function gpio()
	local base, step = 0xc400, 1
	if m68k then base, step = 0xf40001, 2 end
	local ports = { 0, 1, 3, 4 }
	local function reg(n) return base + n * step end

	w(reg(2), 0)
	for _, p in ipairs(ports) do check("gpio pull-up " .. p, r(reg(p)), 0xff) end
	for i, p in ipairs(ports) do w(reg(p), i * 0x11) end
	w(reg(2), 0x0f)
	for i, p in ipairs(ports) do check("gpio output " .. p, r(reg(p)), i * 0x11) end
	for i = 1, 4 do             -- one direction bit at a time
		w(reg(2), 1 << (i - 1))
		for j, p in ipairs(ports) do
			check("gpio direction " .. i .. "/" .. p, r(reg(p)), i == j and j * 0x11 or 0xff)
		end
	end
	if m68k then check("gpio mirror", r(reg(4) + 0x1ff0), 0x44) end
	w(reg(2), 0)

	gpio_button(1)
end

local function video_screen()
	return machine.screens[present("video") .. ":screen"]
end

local function video_m68k()
	for page = 0, 1 do
		w(0xa00001 + (page << 17), 0x80 >> page)                         -- (page, 0)
		w(0xa00001 + (page << 17) + (479 << 8) + (79 << 1), 0x01)        -- (639, 479)
	end
	check("video page 0", r(0xa00001), 0x80)
	check("video page 1", r(0xa20001), 0x40)
	w(0xb00001, 0x03)
end

local function video_6502()
	for page = 0, 1 do
		w(0xc800, page << 5)
		w(0xd000, page == 0 and 0xe0 or 0x1c)                            -- (0, 0)
		w(0xc800, (page << 5) | (239 >> 3))
		w(0xd000 + ((239 & 7) << 9) + 319, 0x03)                         -- (319, 239)
	end
	w(0xc800, 0x00)
	check("video page 0", r(0xd000), 0xe0)
	w(0xc800, 0xe0)
	check("video page 1", r(0xd000), 0x1c)
end

local function psg(reg, value)
	if m68k then w(0xf00101, reg) w(0xf00103, value) else w(0xc100, reg) w(0xc101, value) end
end

local function audio()
	-- 262Hz on A (left), 392Hz on C (right)
	local regs = { [0] = 0xb8, 0x01, 0x00, 0x00, 0x26, 0x01, 0x00, 0x3a, 0x0f, 0x00, 0x0f }
	for i = 0, 10 do psg(i, regs[i]) end
end

local frames = 0

local function finish()
	if present("gpio") then gpio_a0("released", 1) end
	if present("video") then
		local s = video_screen()
		check("video width", s.width, 640)
		check("video height", s.height, 480)
		if m68k then
			check("video (0,0)", s:pixel(0, 0) & 0xffffff, 0x000000)
			check("video (1,0)", s:pixel(1, 0) & 0xffffff, 0xffffff)
			check("video (639,479)", s:pixel(639, 479) & 0xffffff, 0xffffff)
			check("video (638,479)", s:pixel(638, 479) & 0xffffff, 0x000000)
		else
			check("video (0,0)", s:pixel(0, 0) & 0xffffff, 0x00ff00)
			check("video (1,1)", s:pixel(1, 1) & 0xffffff, 0x00ff00)
			check("video (639,479)", s:pixel(639, 479) & 0xffffff, 0x0000ff)
		end
	end
	print(failed == 0 and "CARDS OK" or "CARDS FAILED")
	machine:exit()
end

if present("ram") then if m68k then ram_m68k() else ram_6502() end end
if present("gpio") then gpio() end
if present("video") then if m68k then video_m68k() else video_6502() end end
if present("ym2149") then audio() end

cards_frame_subscription = emu.add_machine_frame_notifier(function ()
	frames = frames + 1
	if frames == 30 and present("gpio") then
		gpio_a0("held", 0)
		gpio_button(0)
	end
	if frames == 60 then finish() end
end)
