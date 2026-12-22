#!/usr/bin/env python3
"""Write the JLCPCB production files of one board: gerbers and drill files, bill of materials and placement file.

Usage: python3 hardware/tools/export_fab.py main|battery|front_panel [--offline]

Reads   hardware/<board>/ocellus_<board>.kicad_pcb and hardware/<board>/bom.csv
Writes  hardware/<board>/production/ocellus_<board>_gerbers.zip, _bom_jlcpcb.csv, _cpl_jlcpcb.csv, _rotation_report.csv

The placement angles are not the KiCad angles: JLCPCB turns every part from the drawing of its own library, so jlc_rotations.py
compares both drawings (it downloads the library drawings from easyeda.com; without a network the raw KiCad angles are kept and the
script says so). Needs KiCad 7 (kicad-cli and the pcbnew Python module).
"""
import collections, csv, os, shutil, subprocess, sys, tempfile, zipfile
import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
LAYERS = {"main": 6, "battery": 6, "front_panel": 4}
# parts that are two pieces for the assembler: reference -> (designator, pad numbers of the piece)
SPLIT = {"CM1": [("CM1A", range(1, 101)), ("CM1B", range(101, 201))], "U1": [("U1A", range(1, 21)), ("U1B", range(21, 41))]}


def centre(pads, anchor=None):
    """Centre of a part: the footprint anchor when it lies inside the pads, otherwise the middle of the pads."""
    xs = [p.GetPosition().x for p in pads]; ys = [p.GetPosition().y for p in pads]
    if anchor is not None and min(xs) <= anchor.x <= max(xs) and min(ys) <= anchor.y <= max(ys):
        return pcbnew.ToMM(anchor.x), pcbnew.ToMM(anchor.y)
    return pcbnew.ToMM((min(xs) + max(xs)) // 2), pcbnew.ToMM((min(ys) + max(ys)) // 2)


def gerbers(pcb, layers, target):
    """Plot the board and pack the files. Fixed time stamps, so that the same board always gives the same zip."""
    with tempfile.TemporaryDirectory() as tmp:
        plot = ["F.Cu"] + ["In%d.Cu" % i for i in range(1, layers - 1)] + ["B.Cu", "F.Paste", "B.Paste", "F.SilkS", "B.SilkS", "F.Mask", "B.Mask", "Edge.Cuts"]
        subprocess.run(["kicad-cli", "pcb", "export", "gerbers", "-o", tmp + os.sep, "--layers", ",".join(plot), "--no-protel-ext", pcb], check=True, capture_output=True)
        subprocess.run(["kicad-cli", "pcb", "export", "drill", "-o", tmp + os.sep, "--format", "excellon", "--excellon-separate-th", pcb], check=True, capture_output=True)
        with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as z:
            for name in sorted(os.listdir(tmp)):
                z.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), open(os.path.join(tmp, name), "rb").read(), zipfile.ZIP_DEFLATED)


def main(which, offline):
    base = os.path.join(HERE, "..", which); name = "ocellus_" + which; pcb = os.path.join(base, name + ".kicad_pcb"); out = os.path.join(base, "production")
    shutil.rmtree(out, ignore_errors=True); os.makedirs(out)
    parts = list(csv.DictReader(open(os.path.join(base, "bom.csv"))))
    board = pcbnew.LoadBoard(pcb); placed = {f.GetReference(): f for f in board.GetFootprints()}
    extra = [r for r in placed if r not in {p["ref"] for p in parts} and not r.startswith("H")]
    missing = [p["ref"] for p in parts if p["ref"] not in placed]
    if extra or missing: sys.exit("bom.csv and the board disagree: only on the board %s, only in the list %s" % (extra, missing))
    rows, lines = [], collections.OrderedDict()
    for p in parts:
        if not p["LCSC"]: continue
        ref = p["ref"]; f = placed[ref]
        if ref in SPLIT and which == "main": pieces = [(d, [q for q in f.Pads() if q.GetNumber().isdigit() and int(q.GetNumber()) in rng], None) for d, rng in SPLIT[ref]]
        else: pieces = [(ref, [q for q in f.Pads() if q.GetNumber()], f.GetPosition())]
        for des, pads, anchor in pieces:
            x, y = centre(pads, anchor)
            rows.append((des, "%.3f" % x, "%.3f" % -y, "Bottom" if f.IsFlipped() else "Top", "%g" % (f.GetOrientationDegrees() % 360)))
            lines.setdefault((p["value"], p["package"], p["manufacturer part"], p["LCSC"]), []).append(des)
    bom, cpl = os.path.join(out, name + "_bom_jlcpcb.csv"), os.path.join(out, name + "_cpl_jlcpcb.csv")
    with open(bom, "w", newline="") as fh:
        w = csv.writer(fh); w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (value, package, part, lcsc), des in lines.items(): w.writerow(["%s (%s)" % (value, part), ",".join(des), package, lcsc])
    with open(cpl, "w", newline="") as fh:
        w = csv.writer(fh); w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"]); w.writerows(rows)
    gerbers(pcb, LAYERS[which], os.path.join(out, name + "_gerbers.zip"))
    r = subprocess.run([sys.executable, os.path.join(HERE, "jlc_rotations.py"), pcb, bom, cpl, os.path.join(out, name)] + (["--offline"] if offline else []))
    if r.returncode or not os.path.exists(os.path.join(out, name + "_rotation_report.csv")): print("WARNING: angles NOT corrected for the JLCPCB library, check every part on the preview")
    print("%s: %d kinds of parts, %d placements" % (name, len(lines), len(rows)))


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] not in LAYERS: sys.exit(__doc__)
    main(sys.argv[1], "--offline" in sys.argv)
