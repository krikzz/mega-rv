import argparse
import shutil
from scripts.settings import ROOT, NAME
from scripts import fpga, game

def main():
    parser = argparse.ArgumentParser()
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--rom-only", action="store_true", help="Update the ROM without running Quartus")
    group.add_argument("--fpga", action="store_true", help="Force Quartus compilation")
    args = parser.parse_args()
    rom = game.build()
    output = ROOT / "bin"
    output.mkdir(exist_ok=True)
    if not args.rom_only:
        shutil.copyfile(fpga.build(args.fpga), output / "mapper.rbf")
    shutil.copyfile(rom, output / (NAME + ".md"))
    print("Published", NAME + ".md", "in", output)

if __name__ == "__main__":
    main()
