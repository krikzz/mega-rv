"""Build and validate the 85 MHz OPL2 mapper for Mega EverDrive PRO SE."""
from pathlib import Path
from settings import QUARTUS, NAME
import os, shutil, subprocess, re
root = Path(__file__).resolve().parents[1]
rtl = root / "src/rtl"
out = root / "build/fpga"
out.mkdir(exist_ok=True, parents=True)
for name in ("bus-test.qsf", "bus-test.qpf", "clocks.sdc"):
    shutil.copyfile(rtl / name, out / name)
os.chdir(out)
qsf = Path("bus-test.qsf").read_text()
with open("compile.log","w") as log:
    subprocess.run([QUARTUS / "quartus_sh.exe","--flow","compile","bus-test"],
                   stdout=log,stderr=subprocess.STDOUT,check=True)
pins = Path("output_files/bus-test.pin").read_text()
locations = re.findall(r"set_location_assignment PIN_(\w+) -to (\S+)", qsf)
fitted = dict(re.findall(r"^([\w\[\]]+) +: (\w+) +:", pins, re.M))
if len(locations)!=250 or any(fitted.get(n)!=loc for loc,n in locations):
    raise RuntimeError("SE pin mismatch")
timing=Path("output_files/bus-test.sta.summary").read_text()
slack=[float(s) for s in re.findall(r"Slack\s*:\s*(-?[\d.]+)",timing)]
if not slack or min(slack)<0:
    raise RuntimeError("Timing check failed, see bus-test.sta.summary")
print("250 pins OK, minimum slack", min(slack), "ns", flush=True)
import sram
sram.check()
Path("../opl2").mkdir(exist_ok=True)
shutil.copyfile("output_files/bus-test.rbf",f"../opl2/{NAME}.rbf")




