"""Build the current 85 MHz MegaColor game and publish it in bin/."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from scripts.settings import ROOT, NAME

SCRIPTS = ROOT / "scripts"
BIN = ROOT / "bin"


def build(script):
    subprocess.run([sys.executable, SCRIPTS / script], cwd=ROOT, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--rom-only", action="store_true", help="Update the ROM without running Quartus")
    group.add_argument("--fpga", action="store_true", help="Recompile the mapper with Quartus")
    args = parser.parse_args()
    profile = ROOT / "build/opl2"
    mapper = profile / f"{NAME}.rbf"
    rtl = ROOT / "src/rtl"
    inputs = [rtl / name for name in ("cpu/VexiiRiscv.v", "clocks.sdc", "bus-test.qsf", "bus-test.qpf")]
    inputs.extend(SCRIPTS / name for name in ("fpga.py", "sram.py", "sram.tcl"))
    inputs.extend(p for p in rtl.rglob("*.sv")
                  if p.stem != "tb" and not p.stem.startswith("tb_"))
    if not args.rom_only and (args.fpga or not mapper.is_file()
            or any(p.stat().st_mtime_ns > mapper.stat().st_mtime_ns for p in inputs)):
        build("fpga.py")
    build("game.py")

    # Read and validate both outputs before replacing the previous release.
    rom = profile / f"{NAME}.md"
    data = {rom.name: rom.read_bytes()}
    if not args.rom_only:
        data[mapper.name] = mapper.read_bytes()
    header = b"SEGA MEGA DRIVE KRIKzz  2026.DEC" + NAME.upper().encode("ascii").ljust(48) * 2
    if data[rom.name][0x100:0x180] != header or (not args.rom_only and not data[mapper.name]):
        raise SystemExit("Invalid game or mapper output")
    # Keep the linked addresses for reports from older releases.
    symbols = ROOT / "build" / "crash-symbols"
    symbols.mkdir(exist_ok=True)
    checksum = data[rom.name][0x18e:0x190].hex().upper()
    digest = hashlib.sha256(data[rom.name]).hexdigest()[:12]
    (symbols / f"{checksum}-{digest}.elf").write_bytes((profile / "game.elf").read_bytes())
    BIN.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=ROOT / "build") as directory:
        stage = Path(directory)
        for name, image in data.items():
            (stage / name).write_bytes(image)
        previous = BIN / rom.name
        if previous.exists():
            (stage / "previous.md").write_bytes(previous.read_bytes())
        (stage / rom.name).replace(previous)
        if args.rom_only:
            print("Published", previous)
            return
        try:
            (stage / mapper.name).replace(BIN / "mapper.rbf")
        except OSError:
            if (stage / "previous.md").exists():
                (stage / "previous.md").replace(previous)
            else:
                previous.unlink()
            raise
    print("Published", BIN / rom.name, BIN / "mapper.rbf")


if __name__ == "__main__":
    main()
