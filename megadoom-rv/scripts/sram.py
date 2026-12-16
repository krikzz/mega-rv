"""TimeQuest post-fit checks for the external memories on Mega EverDrive Pro."""
from pathlib import Path
from settings import QUARTUS
import math
import re
import subprocess

# Includes PCB (20 mm, 5 mm mismatch at an assumed 10 ps/mm:
# 0.4 ns round trip, 0.05 ns differential), jitter and rounding.
RESERVE = 2.0
OUT = "Clock to Output Times"
ON = "Output Enable Times"
OFF = "Output Disable Times"


def margins(report, period, read_cycles=3, bus="SRM"):
    # Both edges of each pin, including the tristate buffer paths. Use
    # extremes within one PVT model, never a nominal/average delay.
    delays = {}
    paths = {}
    section = None
    for line in report.splitlines():
        fields = [s.strip() for s in line.split(";")[1:-1]]
        if len(fields) == 1:
            section = fields[0]
        if section == "Propagation Delay" and len(fields) == 6:
            if fields[0] != "Input Port":
                paths[tuple(fields[:2])] = max(float(v) for v in fields[2:] if v)
            continue
        if section == "Minimum Propagation Delay":
            continue
        if len(fields) != 6 or not fields[0].startswith(bus + "_") or "*" in fields[0]:
            continue
        pin, clk, rise, fall, edge, ref = fields
        if (clk, edge, ref) != ("CLK", "Rise", "pll|auto_generated|pll1|clk[0]"):
            raise ValueError(f"Unexpected memory clock: {line}")
        delays.setdefault((section, pin), []).extend((float(rise), float(fall)))

    def worst(table, pins, select=max):
        values = [v for pin in pins for v in delays[table, pin]]
        if not all(map(math.isfinite, values)):
            raise ValueError(table)
        return select(values)

    def early(pins, table=OUT):
        return worst("Minimum " + table, pins, min)

    t = period
    addr = [f"{bus}_A[{i}]" for i in range(22 if bus.startswith("PSR") else 18)]
    data = [f"{bus}_D[{i}]" for i in range(16)]
    ce, oe, we, lb, ub = (bus+"_"+p+"n" for p in ("CE","OE","WE","LB","UB"))
    w0, w1 = early([we]), worst(OUT, [we])
    a = worst(OUT, addr)
    ctrl = [ce, lb, ub, oe]
    d = max(worst(OUT, data), worst(ON, data))
    dh = min(early(data), early(data, OFF))
    off = worst(OFF, data)
    ext = {}
    if bus in ("BRM", "PSR0"):
        # Asynchronous MD address -> memory -> MD data. Engineering limits
        # at the cartridge, not a measured console setup/hold specification.
        n = 14 if bus == "BRM" else 21
        md = [f"MD_A[{i+1}]" for i in range(n)]
        targets = addr if bus == "BRM" else addr[:21]
        forward = max(max(paths[src, dst] for src in md if (src,dst) in paths)
                      for dst in targets)
        back = max(paths[pin, f"MD_D[{i}]"] for i,pin in enumerate(data))
        if bus == "BRM":
            ext["MD address to data (100 ns budget)"] = 100 - forward - 45 - back
        else:
            ext["MD boot to data (120 ns budget)"] = 120 - back - max(
                forward+70, paths["MD_CELn",ce]+70, paths["MD_OEn",oe]+20)
    if bus == "BRM":
        # IS62WV25616EBLL-45, Rev A3 p.8. No FPGA-controlled CS.
        return {**ext,
            "tSA": t+w0-a, "tHA": t+early(addr)-w1,
            "tWC": 6*t+early(addr)-a-45, "tAW": 5*t+w0-a-35,
            "tPWB": 5*t+w0-worst(OUT,[lb,ub])-35,
            "tPWE": 4*t+w0-w1-35, "tSD": 5*t+w0-d-20,
            "tHD": t+dh-w1,
            "byte before WE": t+w0-worst(OUT,[lb,ub]),
            "byte after WE": t+early([lb,ub])-w1,
            "write to read": t+early([oe])+5-off,
            # At least four clocks from MD ACK to the first tile.
            "read to write": 4*t+early(data,ON)-worst(OUT,[oe])-15,
        }
    if bus.startswith("PSR"):
        # IS66WVE4M16EBLL-70 Rev D3 pp.22-24. In-band CR writes use
        # CE at slot 2, WE at 4..10, CE release at 13, DQ from 1 to 15.
        c0,c1 = early([ce]),worst(OUT,[ce])
        ctrl1 = worst(OUT,[ce,lb,ub])
        ctrl0 = early([ce,lb,ub])
        su = worst("Setup Times",data)
        hold = worst("Hold Times",data)
        ext.update({
            "address before CE": t+c0-a,
            "address after CE": t+early(addr)-c1,
            "tCPH": 2*t+c0-c1-5,
            "tCEM": 8000-(9+15*4)*t-c1+c0,
            "tRC": 9*t+c0-c1-70,
            "random read": 9*t-max(ctrl1+70,worst(OUT,[oe])+20)-su,
            "page read": 4*t-worst(OUT,addr[:4])-25-su,
            "tPC": 4*t+min(c0,early(addr[:4]))-worst(OUT,addr[:4])-20,
            "read hold": min(early(addr)+5,early(ctrl))-hold,
            "CR read": 10*t-max(ctrl1+70,2*t+worst(OUT,[oe])+20)-su,
            "CR tWP": 7*t+w0-w1-46,
            "CR tCW/tBW/tAW": 9*t+w0-max(ctrl1,a)-70,
            "CR tDW": 10*t+w0-d-23, "CR tDH": 4*t+dh-w1,
            "CR setup": 2*t+w0-ctrl1, "CR hold": 2*t+ctrl0-w1,
            "CR read to write": 4*t+early(data,ON)-c1-8,
            "CR write to read": 3*t+c0+10-off,
            "CR tWPH": 9*t+w0-w1-10, "CR tWC": 16*t+c0-c1-70,
        })
        if bus == "PSR1":
            ext.update({
                "tWP": 8*t+w0-w1-46, "tWPH": 4*t+w0-w1-10,
                "tWC": 12*t+early(addr)-a-70,
                "tCW/tBW": 9*t+w0-ctrl1-70, "tAW": 10*t+w0-a-70,
                "tDW": 9*t+w0-d-23, "tDH": t+dh-w1,
                "CE/byte before WE": t+w0-ctrl1,
                "CE/byte after WE": t+ctrl0-w1,
                "read to write": 2*t+early(data,ON)-c1-8,
                "write to read": 2*t+c0+10-off,
            })
        return ext
    # IS61WV25616EDBLL-10, Rev A2 pp.6-9
    valid = max(a + 10, worst(OUT, [ce]) + 10, worst(OUT, [oe]) + 4.5,
                worst(OUT, [lb, ub]) + 6.5)
    # rv_l1: setup at 0, /WE falls at T, rises at 3T, release at 4T.
    # Require /WE to be the last assertion and the first deassertion.
    return {
        "tSA": t + w0 - a,
        "tHA": t + early(addr) - w1,
        "controls before WE": t + w0 - worst(OUT, ctrl),
        "controls after WE": t + early(ctrl) - w1,
        "tPWE1": 2*t + w0 - w1 - 8,
        "tAW": 3*t + w0 - a - 8,
        "tSCE/tPWB": 3*t + w0 - worst(OUT, [ce, lb, ub]) - 8,
        "tSD": 3*t + w0 - d - 6,
        "tHD": t + dh - w1,
        "tWC": 4*t + early(addr) - a - 10,
        "read to write": 2*t + early(data, ON) - worst(OUT, [oe]) - 4,
        "write to read": t + early([oe]) - off,
        "read setup": read_cycles*t - valid - worst("Setup Times", data),
        "read hold": min(early(addr) + 2, early(ctrl)) - worst("Hold Times", data),
        "tRC": read_cycles*t + early(addr) - a - 10,
    }


def check(read_cycles=3, buses=("SRM","PSR0","PSR1","BRM")):
    result = subprocess.run([QUARTUS / "quartus_sta.exe",
                             "-t", Path(__file__).with_suffix(".tcl")],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    Path("sram.log").write_text(result.stdout)
    result.check_returncode()
    models = re.findall(r"^SRAM (\d+) ([\d.]+) (.+)$", result.stdout, re.M)
    expected = {"Slow 1200mV 85C Model", "Slow 1200mV 0C Model", "Fast 1200mV 0C Model"}
    if {name for _, _, name in models} != expected:
        raise RuntimeError("Missing or unexpected SRAM timing models, see sram.log")
    rows = []
    for i, period, name in models:
        report = Path(f"sram-{i}.rpt").read_text()
        for bus in buses:
            values = margins(report, float(period), read_cycles, bus)
            for test, margin in values.items():
                if not math.isfinite(margin):
                    raise ValueError((bus,test))
                rows.append((margin - RESERVE, name, bus+" "+test))
    summary = f"Memory slack (ns), including {RESERVE} ns reserve\n" + "".join(
        f"{v:8.3f}  {model:24} {test}\n" for v, model, test in sorted(rows))
    Path("sram.summary").write_text(summary)
    print(summary.splitlines()[0], summary.splitlines()[1])
    if min(rows)[0] < 0:
        raise RuntimeError("External memory timing failed, see sram.summary")


if __name__ == "__main__":
    check()
