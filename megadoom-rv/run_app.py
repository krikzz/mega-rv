import argparse
import sys
import subprocess
from scripts.settings import ROOT, NAME, edlink_command


def main():
    parser = argparse.ArgumentParser(description="Upload the ROM and mapper from bin")
    parser.add_argument("--dry-run", action="store_true", help="Print command without connecting")
    args = parser.parse_args()
    directory = "bin"
    mapper = "mapper.rbf"
    for name in (f"{NAME}.md", mapper):
        image = ROOT / directory / name
        if not image.is_file() or not image.stat().st_size:
            sys.exit(f"Missing or empty file: {image}")
    print(f"Loading {directory}/{NAME}.md + {directory}/{mapper}", flush=True)
    # Mega PRO's full menu restart takes longer than edlink's 2s soft timeout.
    cmd = edlink_command() + [
        "reset", "--mode", "hard", "run", "--file", f"{directory}/{NAME}.md",
        "--fpga", f"{directory}/{mapper}"]

    if args.dry_run:
        print(subprocess.list2cmdline(cmd))
        return
    result = subprocess.run(cmd,cwd=ROOT,
                            stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    sys.stdout.buffer.write(result.stdout)
    # edlink 1.0.0.3 can report "ERROR: reset timeout" and still exit zero.
    sys.exit(result.returncode or int(b"ERROR:" in result.stdout))

if __name__ == "__main__":
    main()
