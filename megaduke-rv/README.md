# MegaDuke

A single-player Duke Nukem 3D port for the Mega Drive.
Requires a Mega EverDrive PRO.

## Run from SD

Copy the entire [dist/megaduke-rv](../dist/megaduke-rv/) folder to the SD card.
Keep `magaduke-rv.md` and `mapper.rbf` together.
Add `DUKE3D.GRP` from version 1.3D or Atomic Edition. Press START to open
the menu. For attract mode in 1.3D, optionally add `DEMO1.DMO` and `DEMO2.DMO`.
Atomic Edition includes demo recordings in the archive. Keep saves for
different editions separate. Building the ROM does not require the archive.

Select `magaduke-rv.md` in the cartridge menu.

## Build on Windows

Install Python 3.9 or later, [xPack RISC-V GCC 15.2.0-1](https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack/releases),
M68K GCC 3.4.6 and Quartus Prime Lite 20.1 with device support for the Mega EverDrive PRO.
The generated CPU Verilog is included. The build works offline.

**Before building, update the absolute paths in [config.ini](config.ini)**
to match your installation. The defaults point to the author's PC.
Set these entries under `[tools]` to directories, without surrounding quotes.

| Key | Directory contents |
|---|---|
| `RISCV` | `riscv-none-elf-gcc.exe` and the matching RISC-V binutils |
| `M68K` | 68000 versions of `as.exe`, `ld.exe` and `objcopy.exe` |
| `QUARTUS` | Quartus `bin64` with `quartus_sh.exe` and `quartus_sta.exe` |

`[project] NAME` sets the ROM filename without its extension and the title.
Run `python build.py` from this directory. The first build compiles the FPGA
design and checks pin assignments and timing. Local builds write to `bin/` and leave `dist/` unchanged.
Use `python build.py --rom-only` to keep the current mapper or
`python build.py --fpga` to force a new Quartus build.

`src/game` contains the application, `src/platform` the RISC-V startup code
and drivers, `src/m68k` the 68000 code and resources, and `src/rtl` the FPGA design.
The Python scripts use `scripts/sram.tcl` for TimeQuest memory checks.

## Run over USB

Place `DUKE3D.GRP` in `sd:/usb-games/magaduke-rv.md.fpgrom/` before launching.
The spelling `magaduke` preserves compatibility with existing SD folders.

First run `python build.py` to create the ROM and `mapper.rbf` in this project's
`bin/` directory. USB launch requires both files there. After the first full
build, `python build.py --rom-only` reuses the existing mapper.

Connect one matching cartridge and wait for SD writes to finish.
Run `python run_app.py` from this directory to hard-reset the cartridge and
upload the local pair. Add `--dry-run` to preview the command offline.

Keep `[tools] EDLINK = edlink/edlink.py` to use the bundled launcher.
It runs `edlink.exe` directly on Windows. On Linux and macOS install Mono
and use `python3 run_app.py`. The default `[edlink] PROTOCOL_ID = 0x05`
selects the device family for automatic port discovery.

## Licenses and upstream projects

- Original Mega-RV code © 2026 krikzz — [MIT](LICENSE). Third-party code and adaptations retain their respective licenses.
- [Mega EverDrive](https://github.com/krikzz/mega-ed-pub) — pin assignments, MegaColor and resources, [MIT](LICENSE).
- [edlink](https://github.com/krikzz/edlink) — bundled executable and Python launcher, [MIT](LICENSE). The launcher looks for the executable in its own directory.
- [VexiiRiscv](https://github.com/SpinalHDL/VexiiRiscv/tree/ad3a0bfc8eba43e1ceaf98558c8855a7c605ec40) — [MIT](src/rtl/cpu/LICENSE). Generated with [SpinalHDL](https://github.com/SpinalHDL/SpinalHDL/tree/d6adb711fdbb1bdb6c8a3db3ee3c836ac42cc40).
- The mapper includes Greg Taylor's [opl2_fpga](https://github.com/gtaylormb/opl2_fpga/tree/e1abf4b83052be781d74b2e3e4c76bc641d7328e/fpga/modules), [LGPL 3.0 or later](src/rtl/opl2/COPYING.LESSER) and [GPL 3.0](src/rtl/opl2/COPYING). Mega-RV adapted clocking and memory for the cartridge on 2026-12-16. To replace the synthesizer, edit `src/rtl/opl2` and run `python build.py --fpga`.
- The envelope and phase modules credit [Nuked OPL3](https://github.com/nukeykt/Nuked-OPL3) (© 2013–2020 Nuke.YKT). Its [C implementation](https://github.com/nukeykt/Nuked-OPL3/blob/master/opl3.c) uses LGPL 2.1 or later. This project ships the SystemVerilog modules under LGPL 3.0 or later.
- ROM libraries — [Newlib and libgloss](https://sourceware.org/newlib/) ([Newlib](src/platform/COPYING.NEWLIB), [libgloss](src/platform/COPYING.LIBGLOSS)), [libgcc](https://github.com/gcc-mirror/gcc) ([GPL 3.0](src/rtl/opl2/COPYING) with the [GCC Runtime Library Exception](src/platform/COPYING.RUNTIME)).
- [Duke Nukem 3D 1.5 by 3D Realms](https://github.com/videogamepreservation/dukenukem3d) — [GPL 2.0 or later](src/game/dukenukem3d-master/GNU.TXT). Game data remains under its original copyright.
- Ken Silverman's [Build Engine](https://advsys.net/ken/buildsrc/default.htm) — [source](https://github.com/videogamepreservation/dukenukem3d/tree/master/SRC) and [BUILDLIC.TXT](src/game/dukenukem3d-master/SRC/BUILDLIC.TXT). These terms also cover Build adaptations in `board.c` and `rv/`.

**ROM distribution.** BUILDLIC.TXT limits distribution of derivative works
to free downloads over the Internet and requires separate permission for
commercial use. Before distributing the combined ROM, clarify permissions
with the rights holders in light of sections 6 and 7 of GPLv2.
