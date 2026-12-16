import hashlib
import re
import shutil
import subprocess
import sys
from pathlib import Path
from scripts.settings import ROOT, QUARTUS

RTL = ROOT / "src/rtl"
WORK = ROOT / "build/fpga"
OUT = WORK / "output_files"

def fingerprint():
    digest = hashlib.sha256(str(QUARTUS).encode())
    sources = [p for p in RTL.rglob("*") if p.suffix in (".sv", ".v", ".svh", ".vh", ".sdc", ".qsf", ".qpf")]
    for path in sorted(sources + [Path(__file__), ROOT/"scripts/sram.py", ROOT/"scripts/sram.tcl"]):
        digest.update(path.relative_to(ROOT).as_posix().encode())
        digest.update(hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()

def validate():
    pins = (OUT / "bus-test.pin").read_text()
    qsf = (RTL / "bus-test.qsf").read_text()
    locations = re.findall(r"set_location_assignment PIN_(\w+) -to (\S+)", qsf)
    fitted = dict(re.findall(r"^([\w\[\]]+) +: (\w+) +:", pins, re.M))
    if len(locations) != 250 or any(fitted.get(n) != loc for loc, n in locations):
        raise RuntimeError("SE pin mismatch")
    timing = (OUT / "bus-test.sta.summary").read_text()
    slack = [float(s) for s in re.findall(r"Slack\s*:\s*(-?[\d.]+)", timing)]
    if not slack or min(slack) < 0:
        raise RuntimeError("Timing check failed, see bus-test.sta.summary")
    print("250 pins OK, minimum slack", min(slack), "ns", flush=True)
    subprocess.run([sys.executable, ROOT/"scripts/sram.py", QUARTUS/"quartus_sta.exe"], cwd=WORK, check=True)

def build(force):
    WORK.mkdir(parents=True, exist_ok=True)
    stamp = WORK / "verified.sha256"
    image = OUT / "bus-test.rbf"
    key = fingerprint()
    if not force and stamp.exists() and image.is_file() and stamp.read_text() == key + hashlib.sha256(image.read_bytes()).hexdigest():
        print("Reusing verified mapper")
        return image
    stamp.unlink(missing_ok=True)
    for name in ("bus-test.qsf", "bus-test.qpf", "clocks.sdc"):
        shutil.copyfile(RTL/name, WORK/name)
    print("Quartus log:", WORK/"compile.log", flush=True)
    with (WORK/"compile.log").open("w") as log:
        subprocess.run([QUARTUS/"quartus_sh.exe", "--flow", "compile", "bus-test"],
                       cwd=WORK, stdout=log, stderr=subprocess.STDOUT, check=True)
    validate()
    if key != fingerprint():
        raise RuntimeError("RTL changed during build")
    stamp.write_text(key + hashlib.sha256(image.read_bytes()).hexdigest())
    return image
