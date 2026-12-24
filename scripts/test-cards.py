#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:SolderDemon
"""Boot every machine with expansion cards plugged in and exercise the cards.

Needs nothing but a built emulator and the ROM sets in roms/.
"""
import array
import concurrent.futures
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import wave

ROOT = Path(__file__).resolve().parent.parent
EMU = ROOT / "rosco"
M68K = [f"rosco_m68k_{cpu}" for cpu in ("000", "010", "020", "030")]


def run(machine, cards, work, *extra):
    args = [str(EMU), machine, "-skip_gameinfo", "-rompath", str(ROOT / "roms"),
            "-cfg_directory", str(work / "cfg"), "-nvram_directory", str(work / "nvram"),
            "-terminal", "null_modem", "-bitb", str(work / "console.txt"),
            "-video", "none", "-sound", "none", "-midiprovider", "none", "-nothrottle",
            "-seconds_to_run", "14"]
    (work / "console.txt").touch()
    for slot, card in enumerate(cards, 2):
        args += [f"-bus{slot}", card]
    env = dict(os.environ, SDL_VIDEODRIVER=os.environ.get("SDL_VIDEODRIVER", "dummy"))
    return subprocess.run(args + list(extra), cwd=work, env=env, timeout=300,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def tone(samples, rate, freq):
    """Amplitude of one frequency (Goertzel)."""
    coeff = 2 * math.cos(2 * math.pi * freq / rate)
    a = b = 0.0
    for s in samples:
        a, b = s + coeff * a - b, a
    return math.sqrt(max(0.0, a * a + b * b - coeff * a * b)) / len(samples)


def check_audio(path):
    with wave.open(str(path)) as wav:
        rate, channels, frames = wav.getframerate(), wav.getnchannels(), wav.getnframes()
        wav.setpos(max(0, frames - rate // 2))
        data = array.array("h", wav.readframes(rate // 2))
    if sys.byteorder == "big":
        data.byteswap()
    left, right = data[0::channels], data[1::channels]
    c4, g4 = 115200 / 0x1b8, 115200 / 0x126
    if tone(left, rate, c4) < 100 or tone(left, rate, c4) < 10 * tone(left, rate, g4):
        return "channel A is not on the left at 262Hz"
    if tone(right, rate, g4) < 100 or tone(right, rate, g4) < 10 * tone(right, rate, c4):
        return "channel C is not on the right at 392Hz"
    return None


def check_cards(machine, cards):
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        result = run(machine, cards, work, "-autoboot_delay", "8",
                     "-autoboot_script", str(ROOT / "scripts" / "test-cards.lua"),
                     "-wavwrite", str(work / "out.wav"))
        if result.returncode or "CARDS OK" not in result.stdout:
            return result.stdout
        console = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", (work / "console.txt").read_text(errors="replace"))
        # The m68k firmware sizes memory itself: 1MB on board plus the card
        want = "5242880 bytes RAM" if machine in M68K else "Memory checks: passed"
        if want not in console:
            return f"no '{want}' in the firmware's output:\n{console}"
        if "ym2149" in cards:
            return check_audio(work / "out.wav")
    return None


def check_ps2(machine, cards):
    with tempfile.TemporaryDirectory() as tmp:
        result = run(machine, cards, Path(tmp), "-bus2:gpio:j2", "ps2", "-autoboot_delay", "8",
                     "-autoboot_script", str(ROOT / "scripts" / "test-ps2.lua"))
        if result.returncode or "CARDS OK" not in result.stdout:
            return result.stdout
    return None


def check_conflict(machine, cards):
    with tempfile.TemporaryDirectory() as tmp:
        result = run(machine, cards, Path(tmp))
        if result.returncode and "both decode" in result.stdout:
            return None
        return "cards at the same address were accepted:\n" + result.stdout


LABELS = {check_ps2: " (PS/2 adapter)", check_conflict: " (conflict)"}


def main():
    if not EMU.exists():
        sys.exit(f"{EMU} not built - run make first")
    jobs = [(check_cards, m, ("ram", "gpio", "ym2149", "video")) for m in M68K]
    jobs += [
        (check_cards, "rosco_6502", ("ram", "gpio", "ym2149")),
        (check_cards, "rosco_6502", ("video", "gpio", "ym2149")),
        (check_ps2, "rosco_m68k_010", ("gpio",)),
        (check_ps2, "rosco_6502", ("gpio",)),
        (check_conflict, "rosco_6502", ("ram", "video")),
        (check_conflict, "rosco_m68k_010", ("gpio", "gpio")),
    ]
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
        for job, error in zip(jobs, pool.map(lambda j: j[0](*j[1:]), jobs)):
            name = f"{job[1]} {'+'.join(job[2])}" + LABELS.get(job[0], "")
            print("FAIL" if error else "PASS", name)
            if error:
                failed += 1
                print(error)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
