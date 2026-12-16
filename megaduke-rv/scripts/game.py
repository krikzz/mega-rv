import struct
import subprocess
from datetime import datetime
from pathlib import Path
from scripts.settings import ROOT, RISCV, M68K, NAME

WORK = ROOT / "build/game"
PLATFORM = ROOT / "src/platform"
APP = ROOT / "src/game"

def run(*args):
    subprocess.run(args, cwd=WORK, check=True)

def pack(now):
    rom = bytearray((WORK/"game68.bin").read_bytes())
    rv = (WORK/"game.bin").read_bytes()
    if rom[4096:4096+len(rv)] != rv or len(rom)-4096-len(rv) >= 60000 or len(rom) > 4194304:
        raise ValueError("Check ROM layout and M68K worker size")
    title = NAME.upper().encode("ascii")
    if len(title) > 48:
        raise ValueError("ROM title exceeds 48 bytes")
    size = max(524288, 1 << (len(rom)-1).bit_length())
    rom.extend(bytes(size-len(rom)))
    rom[256:512] = b" " * 256
    rom[256:272] = b"SEGA MEGA DRIVE "
    month = "JAN FEB MAR APR MAY JUN JUL AUG SEP OCT NOV DEC".split()[now.month-1]
    rom[272:288] = f"KRIKzz  {now.year}.{month}".encode()
    rom[288:384] = title.ljust(48) * 2
    rom[384:398] = b"GM 00000001-00"
    rom[400] = ord("J")
    struct.pack_into(">4I", rom, 416, 0, size-1, 0xff0000, 0xffffff)
    rom[496:499] = b"JUE"
    struct.pack_into(">H", rom, 398, (256*sum(rom[512::2])+sum(rom[513::2])) & 65535)
    image = WORK / (NAME + ".md")
    image.write_bytes(rom)
    return image

def build():
    (WORK/"platform").mkdir(parents=True, exist_ok=True)
    now = datetime.now()
    def rv(tool):
        return RISCV / ("riscv-none-elf-" + tool + ".exe")
    flags = ["-march=rv32imc", "-mabi=ilp32", "-mno-relax", "-msmall-data-limit=0",
             "-std=gnu99", "-O3", "-flto", "-misa-spec=2.2", "-fcommon", "-fwrapv",
             "-fno-strict-aliasing", "-fsigned-char", "-ffunction-sections", "-fdata-sections",
             "-DMEGA_GAME", "-DMEGA_L1", "-DMEGA_OPL2", "-I"+str(PLATFORM), "-I"+str(APP)]
    units = [PLATFORM/n for n in ("start.S","system.c","memory.c","video.c","input.c",
                                  "sound.c","everdrive.c","crash.c","files.c")]
    units.extend(sorted(APP.glob("*.c")))
    engine = APP/"dukenukem3d-master/SRC/ENGINE.C"
    cache = engine.with_name("CACHE1D.C")
    units.extend([engine, cache, APP/"rv/raster.c"])
    duke = APP/"dukenukem3d-master/source"
    units.extend(duke/(name+".C") for name in
                 ("GAME","GLOBAL","GAMEDEF","PREMAP","SECTOR","PLAYER","ACTORS","ANIMLIB","SOUNDS","MENUES"))
    units.extend([APP/"rv/duke_run.c", APP/"rv/duke_sound.c", APP/"rv/duke_intro.c", APP/"rv/duke_menu.c", APP/"rv/duke_demo.c", APP/"rv/dos_codec.c", APP/"rv/duke_save.c", APP/"rv/duke_music.c"])
    flags += ["-DMEGA_RV"]
    objects = []
    for src in units:
        obj = Path("platform" if src.parent == PLATFORM else ".") / (src.stem+".o")
        extra = [] if src.suffix == ".S" else ["-DBOOT_TRACE"]
        if src.parent == duke:
            obj = Path("duke_"+src.stem+".o")
            extra += ["-x", "c", "-std=gnu89", "-fno-lto", "-Wno-implicit-int",
                      "-Wno-implicit-function-declaration", "-Wno-int-conversion",
                      "-Wno-incompatible-pointer-types", "-Wno-return-type"]
        # Limit loop cloning in the renderer on the 8 KiB direct-mapped I-cache.
        if src == engine or src.name == "raster.c":
            extra += ["-O2"]
        if src == cache:
            extra.append("-funsigned-char")
        if src in (engine, cache):
            extra += ["-x", "c", "-std=gnu89", "-fno-lto", "-fno-common",
                      "-Werror=implicit-function-declaration", "-Wno-implicit-int"]
        if src.parent == APP:
            extra += ["-I.", "-Wall", "-Wextra", f'-DAPP_TITLE="{NAME}"', f'-DBUILD_STAMP="{now:%d.%m.%Y %H:%M}"']
        run(rv("gcc"), *flags, *extra, "-c", src, "-o", obj)
        objects.append(obj)
    run(rv("gcc"), *flags, "-nostartfiles", "-Wl,--gc-sections,-Map=game.map",
        "-T", PLATFORM/"game.ld", *objects, "-lm", "-lc", "-lgcc", "-lnosys", "-o", "game.elf")
    run(rv("size"), "game.elf")
    run(rv("objcopy"), "-O", "binary", "game.elf", "game.bin")
    run(M68K/"as.exe", "-m68000", "-o", "game68.o", "../../src/m68k/game.s")
    run(M68K/"ld.exe", "-Ttext", "0", "-e", "0x202", "-o", "game68.elf", "game68.o")
    run(M68K/"objcopy.exe", "-O", "binary", "game68.elf", "game68.bin")
    return pack(now)
