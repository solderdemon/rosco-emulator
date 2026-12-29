// license:BSD-3-Clause
// copyright-holders:SolderDemon
//
// Runs a rosco_m68k program in the browser build, under Node:
//
//   node scripts/test-web.mjs program.bin [web build directory]
//
// Prints the console, then what the cards and the speed looked like.

import { readFileSync } from 'node:fs'
import { createRequire } from 'node:module'
import path from 'node:path'

const [program, dir = 'build/web'] = process.argv.slice(2)
const root = path.resolve(dir)
const createRosco = createRequire(import.meta.url)(path.join(root, 'rosco.js'))

const rosco = await createRosco({ printErr: (line) => console.error(line) })
rosco.FS.mkdir('/roms')
rosco.FS.writeFile('/roms/rosco_m68k_010.zip', readFileSync(path.join(root, 'rosco_m68k_010.zip')))
rosco.FS.writeFile('/program.bin', readFileSync(program))

try {
	rosco.callMain([
		'rosco_m68k_010', '-rompath', '/roms', '-quik', '/program.bin', '-terminal', 'web',
		'-bus2', 'gpio', '-bus3', 'ym2149', '-bus4', 'video', '-nothrottle', '-skip_gameinfo',
	])
	throw new Error('the emulator exited')
} catch (error) {
	// Leaving the machine standing is reported as a trap
	if (!(error instanceof WebAssembly.RuntimeError)) throw error
}

const buffer = rosco._malloc(65536)
let text = ''
let peak = 0
let pins = new Set()
const channels = [0, 1, 2].map(() => ({ low: Infinity, high: -Infinity }))
const run = (seconds) => {
	const started = performance.now()
	for (let i = 0; i < seconds * 50; i++) {
		if (!rosco._web_run(20)) throw new Error('the machine stopped')
		const count = rosco._web_console_read(buffer, 65536)
		text += Buffer.from(rosco.HEAPU8.subarray(buffer, buffer + count)).toString('latin1')
		let samples
		while ((samples = rosco._web_sound_read(buffer, 32768)) > 0) {
			for (let n = 0; n < samples; n++) peak = Math.max(peak, Math.abs(rosco.HEAP16[(buffer >> 1) + n]))
		}
		while ((samples = rosco._web_channels_read(buffer, 32766)) > 0) {
			for (let n = 0; n < samples; n++) {
				const value = rosco.HEAP16[(buffer >> 1) + n]
				const channel = channels[n % 3]
				channel.low = Math.min(channel.low, value)
				channel.high = Math.max(channel.high, value)
			}
		}
		pins.add(rosco._web_gpio_pins() >>> 0)
	}
	return (seconds * 1000) / (performance.now() - started)
}

const boot = run(6)
pins = new Set()
peak = 0
for (const channel of channels) Object.assign(channel, { low: Infinity, high: -Infinity })
const speed = run(2)
rosco._web_gpio_press(0x05)
run(1)

const width = rosco._web_picture_width()
const height = rosco._web_picture_height()
const picture = new Uint32Array(rosco.HEAPU8.buffer, rosco._web_picture(), width * height)

console.log(text.replace(/\x1b\[[0-9;?]*[a-zA-Z]/g, '').replace(/\r/g, ''))
console.log(`speed: ${boot.toFixed(1)}x booting, ${speed.toFixed(1)}x running`)
console.log(`gpio: ${pins.size} different states, directions ${rosco._web_gpio_directions()}, port A ${(rosco._web_gpio_pins() & 0xff).toString(2)}`)
console.log(`picture: ${width}x${height}, ${picture.reduce((n, p) => n + (p === 0xffffffff), 0)} lit pixels`)
console.log(`sound: peak ${peak}, channels ${channels.map(({ low, high }) => `${low}..${high}`).join(' ')}`)
process.exit(0)
