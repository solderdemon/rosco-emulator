# Bundled ROMs

## rosco_m68k

All four `rosco_m68k_*.zip` sets hold the same image: the stable rosco_m68k
firmware release 2.42 for mainboard 2.x, which prints `Classic 2.42` at boot.
It is the version the SolderDemon m68k boards use, so a program meets the same
firmware here as on the hardware. It replaced a 2.50.DEV development snapshot;
the graphical splash, boot menu, ROMFS and MicroPython in that build are not
part of 2.42.

The image was put back together from the even and odd ROM files in the
`solderdemon_m68k-030` hardware project, which come from the upstream
[v2.42 release](https://github.com/rosco-m68k/rosco_m68k/releases/tag/v2.42).
It is the ordinary hardware build, not the separate `mame` one.

* Size: 43746 bytes
* CRC32: `f1ae5e35`
* SHA1: `81a0366ee2de4c0c6b830061c2bbddc485b65ab4`

When replacing it, update the four archives and the length and checksums in
`src/rosco/drivers/rosco_m68k.cpp` together, then run `scripts/smoke-test.sh`.

## rosco_6502

The bundled `rosco_6502.zip` contains four concatenated 8 KiB banks built from
the rosco_6502 hardware repository at commit
`d04e33043924147a309b692fe241f6d1910d6580` (System 0.03.DEV), using cc65 2.19.
The source firmware files were unmodified at that revision before applying
the patch below. The console configuration in `bank0.s` is 115200 8N1.

Local patch: [`firmware-fat32.patch`](../scripts/firmware-fat32.patch).
In `_FAT_READFILE`, `CMP #0` sets carry after a successful sector read.
The subsequent `ADC #2` therefore advances the destination by three pages,
leaving gaps between sectors. The patch clears carry before advancing by
two pages (512 bytes). It does not change the hardware repository.

Patched ROM checksums:

* CRC32: `4ed0320a`
* SHA1: `81c9437101175a64912d2863ad48ee4ac002d80e`

To reproduce from a checkout of that commit, with Python 3, cc65 and `patch`
on PATH (Linux or WSL):

```sh
python3 scripts/update-6502-rom.py /path/to/rosco_6502
make -j4 USE_QTDEBUG=0 SYMBOLS=0 STRIP_SYMBOLS=1
scripts/smoke-test.sh
python3 scripts/test-sd-boot.py
```

The update script builds in a temporary copy, applies the patch, and updates
the archive and the driver's checksums. The tests additionally require
`dosfstools` and `mtools`. When moving to a newer upstream firmware revision,
review whether the patch is still needed and update this provenance record.

The firmware is copyright Ross Bamford and the rosco_6502 contributors,
distributed under the MIT license in its source repository.

The patched firmware was also rebuilt successfully with the Windows rosco CLI
0.3.0 and its existing `solderdemon/rosco_6502:latest` Docker toolchain. It
produced the same ROM SHA1. For a copied, patched firmware directory, place
this `rosco.toml` alongside its Makefile:

```toml
[project]
board = "rosco_6502"
type = "firmware"
artifact = "boot32k.bin"

[build]
toolchain = "docker"
program = "make"
args = ["boot32k.bin"]
clean_args = ["clean"]

[build.docker]
image = "solderdemon/rosco_6502:latest"
```

Then run `rosco -C /path/to/patched-firmware build --docker --clean`.
This builds firmware; the emulator executable uses the C++/MAME Makefile.
