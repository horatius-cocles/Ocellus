#!/usr/bin/env python3
"""Compares src/board.h with the netlist of the main board. Usage: check_pins.py ../hardware/main/netlist.csv"""
import csv, os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
board = open(os.path.join(here, "..", "src", "board.h"), encoding="utf-8").read()
# physical Pico pin -> GPIO
PHYS = {1:0,2:1,4:2,5:3,6:4,7:5,9:6,10:7,11:8,12:9,14:10,15:11,16:12,17:13,19:14,20:15,21:16,22:17,24:18,
        25:19,26:20,27:21,29:22,31:26,32:27,34:28}
net_of = {}
for r in csv.DictReader(open(sys.argv[1], encoding="utf-8")):
    part, pin = r["ref"], r["pad"]
    if part == "U1" and pin.isdigit() and int(pin) in PHYS:
        net_of[PHYS[int(pin)]] = r["net"]
decl = {int(g): (n, net) for n, g, net in re.findall(r"#define (PIN_\w+)\s+(\d+)\s*/\* \[(\w+)\]", board)}
bad = 0
for gp in sorted(set(net_of) | set(decl)):
    want, have = net_of.get(gp), decl.get(gp, (None, None))
    if want != have[1]:
        bad += 1
        print(f"MISMATCH GP{gp}: schematic {want}, board.h {have[1]} ({have[0]})")
print(f"pins: {len(decl)} checked out of {len(net_of)}, {bad} mismatch(es)")
sys.exit(1 if bad or not net_of else 0)
