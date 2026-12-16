import argparse
import subprocess
import sys
from scripts.settings import ROOT, NAME, edlink_command

def main():
    parser = argparse.ArgumentParser(description="Upload the ROM and mapper from bin")
    parser.add_argument("--dry-run", action="store_true", help="Print command without connecting")
    args = parser.parse_args()
    rom = "bin/" + NAME + ".md"
    mapper = "bin/mapper.rbf"
    for path in (ROOT/rom, ROOT/mapper):
        if not path.is_file() or not path.stat().st_size:
            sys.exit(f"Missing or empty file: {path}")
    cmd = edlink_command() + ["reset", "--mode", "hard", "run", "--file", rom, "--fpga", mapper]
    if args.dry_run:
        print(subprocess.list2cmdline(cmd))
        return
    result = subprocess.run(cmd,
                            cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    sys.stdout.buffer.write(result.stdout)
    sys.exit(result.returncode or int(b"ERROR:" in result.stdout))

if __name__ == "__main__":
    main()
