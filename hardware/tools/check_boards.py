#!/usr/bin/env python3
"""Check that schematic, net list, bill of materials and layout of the three boards agree, then run the KiCad rule check.

Usage: python3 hardware/tools/check_boards.py            (exit code 0 = everything agrees)

  1. every pad listed in netlist.csv is on that net on the board, and no unlisted pad is connected
  2. the net list exported from the schematic is the same as netlist.csv
  3. bom.csv, schematic and board hold the same parts
  4. the KiCad rule check reports no error and no missing connection (warnings are counted)
Needs KiCad 7 (kicad-cli and the pcbnew Python module).
"""
import collections, csv, os, re, subprocess, sys, tempfile
import pcbnew

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
# rule-check classes that are only remarks here: names printed near the edge, and track ends inside a pad that the router left
REMARKS = {"silk_overlap", "silk_over_copper", "silk_edge_clearance", "track_dangling", "via_dangling", "lib_footprint_issues", "lib_footprint_mismatch"}


def schematic_nets(path):
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "n.net")
        subprocess.run(["kicad-cli", "sch", "export", "netlist", "-o", out, path], check=True, capture_output=True); s = open(out).read()
    nets = {}
    for m in re.finditer(r'\(net \(code "\d+"\) \(name "([^"]*)"\)(.*?)(?=\n    \(net |\Z)', s, re.S):
        for n in re.finditer(r'\(node \(ref "([^"]+)"\) \(pin "([^"]+)"\)', m[2]): nets[n[1], n[2]] = m[1].lstrip("/")
    return nets, set(re.findall(r'\(comp \(ref "([^"]+)"\)', s))


def check(which):
    base = os.path.join(ROOT, which); stem = os.path.join(base, "ocellus_" + which); bad = []
    want = {(r["ref"], r["pad"]): r["net"] for r in csv.DictReader(open(os.path.join(base, "netlist.csv")))}
    rows = list(csv.DictReader(open(os.path.join(base, "bom.csv")))); parts = {r["ref"] for r in rows}
    bad += ["bom.csv, %s: a comma without quotes shifts the columns" % r["ref"] for r in rows if None in r or None in r.values()]
    board = pcbnew.LoadBoard(stem + ".kicad_pcb"); real = collections.defaultdict(set)
    for f in board.GetFootprints():
        for p in f.Pads():
            if p.GetNumber(): real[f.GetReference(), p.GetNumber()].add(p.GetNetname())
    for key, net in want.items():
        if real.get(key) != {net}: bad.append("board: pad %s.%s is on %s, the net list says %s" % (*key, real.get(key), net))
    for key, nets in real.items():
        if key not in want and any(n and not n.startswith(("NC_", "unconnected")) for n in nets): bad.append("board: pad %s.%s is on %s but not in the net list" % (*key, nets))
    drawn, symbols = schematic_nets(stem + ".kicad_sch")
    drawn = {k: v for k, v in drawn.items() if not v.startswith("unconnected")}
    for key in set(want) | set(drawn):
        if want.get(key) != drawn.get(key): bad.append("schematic: pin %s.%s is on %s, the net list says %s" % (*key, drawn.get(key), want.get(key)))
    on_board = {f.GetReference() for f in board.GetFootprints() if not re.match(r"H\d+$", f.GetReference())}
    for name, group in (("schematic", symbols), ("board", on_board)):
        if group != parts: bad.append("%s and bom.csv differ: %s" % (name, sorted(group ^ parts)))
    with tempfile.TemporaryDirectory() as tmp:
        rep = os.path.join(tmp, "drc.txt"); pcbnew.WriteDRCReport(board, rep, pcbnew.EDA_UNITS_MILLIMETRES, True); text = open(rep).read()
    found = collections.Counter(re.findall(r"^\[(\w+)\]", text, re.M))
    bad += ["rule check: %d x %s" % (n, k) for k, n in found.items() if k not in REMARKS]
    print("%-12s %4d connected pads, %3d parts, rule check remarks: %s" % (which, len(want), len(parts), dict(found) or "none"))
    for b in bad: print("  ERROR", b)
    return len(bad)


if __name__ == "__main__":
    total = sum(check(b) for b in ("main", "battery", "front_panel")); print("RESULT: %s" % ("everything agrees" if not total else "%d error(s)" % total))
    sys.stdout.flush(); os._exit(1 if total else 0)
