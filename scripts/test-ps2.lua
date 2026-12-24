-- license:BSD-3-Clause
-- copyright-holders:SolderDemon
--
-- Bit-bangs the PS/2 adapter on the GPIO card's J2 the way its driver does and
-- checks what the keyboard and the mouse answer. Run by test-cards.py.

local machine = manager.machine
local m68k = machine.system.name:find("m68k") ~= nil
local space = machine.devices[":maincpu"].spaces["program"]
local base, step = 0xc400, 1
if m68k then base, step = 0xf40001, 2 end

local KBD, MOUSE = 1, 4 -- the clock's bit, data is the next one up
local out = 0x0a        -- both clocks held, both data lines released

local function drive() space:write_u8(base, out) end
local function hold(bits) out = out & ~bits drive() end
local function release(bits) out = out | bits drive() end
local function lines() return space:read_u8(base + step) end

local function wait_for(bits, want, us)
	for _ = 1, us // 4 do
		if lines() & bits == want then return true end
		emu.wait(4e-6)
	end
	return false
end

local function clocks(device, count)
	local frame = 0
	for i = 0, count - 1 do
		if not wait_for(device, 0, 250) then return nil end
		if lines() & (device << 1) ~= 0 then frame = frame | 1 << i end
		if not wait_for(device, device, 250) then return nil end
	end
	return frame
end

local function receive(device, us)
	release(device)
	local frame = wait_for(device, 0, us) and clocks(device, 11)
	hold(device)
	emu.wait(150e-6)
	if not frame then return nil end
	local ones = 0
	for i = 1, 9 do ones = ones + (frame >> i & 1) end
	assert(frame & 1 == 0 and frame >> 10 == 1 and ones % 2 == 1, "bad frame")
	return frame >> 1 & 0xff
end

local function command(device, byte)
	local bits, ones = byte, 0
	for i = 0, 7 do ones = ones + (byte >> i & 1) end
	bits = bits | (ones % 2 == 0 and 0x100 or 0) | 0x200
	hold(device)
	emu.wait(150e-6)
	hold(device << 1)
	release(device)
	for i = 0, 9 do
		assert(wait_for(device, 0, 1000), "no clock")
		if bits >> i & 1 == 1 then release(device << 1) else hold(device << 1) end
		assert(wait_for(device, device, 250), "no clock")
	end
	assert(wait_for(device << 1, 0, 250), "no acknowledge")
	assert(wait_for(device * 3, device * 3, 250), "lines stay low")
	hold(device)
	emu.wait(150e-6)
end

local function expect(what, device, ...)
	for _, want in ipairs({ ... }) do
		local got = receive(device, 500000)
		if got ~= want then
			error(string.format("%s: got %s, expected %02X", what, got and string.format("%02X", got) or "nothing", want))
		end
	end
	print("ok " .. what)
end

local function field(tag, mask)
	for _, f in pairs(machine.ioport.ports[":bus2:gpio:j2:ps2:" .. tag].fields) do
		if f.mask == mask then return f end
	end
	error("no input " .. tag)
end

local function test()
	drive()
	space:write_u8(base + 2 * step, 1)
	emu.wait(0.5)

	command(KBD, 0xff)
	expect("keyboard reset", KBD, 0xfa, 0xaa)
	command(KBD, 0xf2)
	expect("keyboard identity", KBD, 0xfa, 0xab, 0x83)
	command(KBD, 0xed)
	expect("keyboard LED command", KBD, 0xfa)
	command(KBD, 0x04)
	expect("keyboard LEDs", KBD, 0xfa)
	assert(machine.devices[":bus2:gpio:j2:ps2:kbd"]:output("led2"):get() == 1, "Caps Lock is not lit")

	-- Held while the clock is, so that both codes wait in the keyboard
	field("kbd:KEY1", 1 << 0xc):set_value(1)
	emu.wait(0.05)
	field("kbd:KEY1", 1 << 0xc):set_value(0)
	emu.wait(0.05)
	expect("key A", KBD, 0x1c, 0xf0, 0x1c)
	field("kbd:EXT7", 1 << 5):set_value(1)
	emu.wait(0.05)
	field("kbd:EXT7", 1 << 5):set_value(0)
	emu.wait(0.05)
	expect("key Up", KBD, 0xe0, 0x75, 0xe0, 0xf0, 0x75)

	-- Taking the clock away in the middle of a byte must not lose it
	field("kbd:KEY5", 1 << 0xa):set_value(1)
	emu.wait(0.05)
	release(KBD)
	assert(clocks(KBD, 4), "no clock")
	hold(KBD)
	emu.wait(0.001)
	expect("interrupted byte", KBD, 0x5a)
	command(KBD, 0xfe)
	expect("resend", KBD, 0x5a)
	field("kbd:KEY5", 1 << 0xa):set_value(0)

	command(MOUSE, 0xff)
	expect("mouse reset", MOUSE, 0xfa, 0xaa, 0x00)
	command(MOUSE, 0xf4)
	expect("mouse reporting", MOUSE, 0xfa)
	field("mouse:X", 0xffff):set_value(300)
	field("mouse:Y", 0xffff):set_value(0x10000 - 5)
	emu.wait(0.05)
	expect("mouse movement", MOUSE, 0x08, 255, 5, 0x08, 45, 0)
	field("mouse:BUTTONS", 1):set_value(1)
	emu.wait(0.05)
	expect("mouse button", MOUSE, 0x09, 0, 0)
end

local passed, message = pcall(test)
print(passed and "CARDS OK" or "FAIL " .. tostring(message))
machine:exit()
