from configparser import ConfigParser
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
config = ConfigParser(interpolation=None)
with (ROOT / "config.ini").open(encoding="utf-8-sig") as file:
    config.read_file(file)

NAME = config["project"]["NAME"]
if not NAME.isascii() or not 1 <= len(NAME) <= 48 or Path(NAME).name != NAME:
    raise ValueError("NAME must be a filename of 1 to 48 ASCII characters")

tools = config["tools"]
RISCV = ROOT / tools["RISCV"]
M68K = ROOT / tools["M68K"]
QUARTUS = ROOT / tools["QUARTUS"]
EDLINK = ROOT / tools["EDLINK"]


def edlink_command():
    protocol = int(config["edlink"]["PROTOCOL_ID"], 0)
    if not 1 <= protocol <= 255:
        raise ValueError("Invalid edlink PROTOCOL_ID")
    if not EDLINK.is_file() or not EDLINK.stat().st_size:
        raise SystemExit(f"Missing or empty file: {EDLINK}")
    prefix = [sys.executable] if EDLINK.suffix.lower() == ".py" else []
    return prefix + [EDLINK, ".link", "--protocol-id", f"0x{protocol:02X}"]
