#!/usr/bin/env python3
"""Ocellus: height and collision check of the two routed boards against the enclosure stack.

Usage: python3 hardware/tools/check_heights.py [repository root]

Every footprint of the routed boards becomes a box: its courtyard (or pad outline) times a height taken from the table below.
The boxes are checked against the space the enclosure concept leaves on each side, and against the plug-in modules that sit
above them. Heights are data sheet values where known and are marked "guess" otherwise: this is a paper check, to be repeated
with the manufacturers' 3D models before the enclosure is drawn.

Stack of the enclosure concept (mm):
  main board, front side (F, towards the back of the device): 13.8 mm down to the floor (set by the RJ45 jacks, 13.5 mm)
  main board, back side (B, towards the display): 2.55 mm under the display module (board y < 63.4), 5.5 mm under the front panel board
  battery board: lies after the main board, cells towards the back; 21700 cell axis 11.5 mm above the board (clip drawing)
"""
import math, os, re, sys
import pcbnew

OX = OY = 20.0
# height by reference (exact), then by footprint name pattern, in mm; True = data sheet value, False = guess
BY_REF = {
    "main": {"CM1": (1.5, True), "U1": (8.5, True), "J204": (13.5, True), "J301": (13.5, True), "J302": (6.95, True), "J304": (6.2, True),
             "J101": (3.2, True), "J102": (7.0, False), "J10": (5.0, False), "J105": (8.5, False), "J202": (4.2, True), "J207": (4.2, True),
             "J2": (4.25, False), "J13": (2.95, True), "J11": (2.95, True), "J103": (2.95, True), "J303": (2.95, True), "J305": (1.9, True),
             "L102": (3.1, True), "L201": (3.1, True), "L202": (1.2, True), "M201": (2.5, True), "M203": (2.5, True), "SW101": (1.4, True),
             "Y201": (0.8, False), "U105": (1.0, True), "U205": (1.0, True), "C208": (1.8, True), "C303": (1.8, True)},
    "front_panel": {"J13": (2.95, True), "J14": (2.95, True), "J15": (2.95, True), **{"SW%d" % i: (3.5, True) for i in range(1, 15)}, **{"LED%d" % i: (1.6, True) for i in range(1, 6)}},
    "battery": {"L101": (3.0, True), "U101": (1.0, True), "J101": (9.8, False), "J102": (2.95, True), "F101": (2.7, True),
                "BT101": (22.5, False), "BT102": (22.5, False), "BT103": (22.5, False), "BT104": (22.5, False)},
}
BY_FOOTPRINT = [(r"0402", 0.55), (r"0603", 0.9), (r"0805", 1.35), (r"1206", 1.8), (r"1210", 2.7), (r"SOD-123", 1.2), (r"SOT-23", 1.3),
                (r"SOIC-8|SO-8", 1.75), (r"TSSOP", 1.2), (r"QFN|VQFN|USON|DFN", 1.0), (r"TestPoint|pad", 0.0)]
# modules that plug in above the front side of the main board: name, (x0, y0, x1, y1), free height under the module
MODULES = [("CM5 (55 x 40, on 1.5 mm connectors)", (36.2, 24.0, 91.2, 64.0), 1.5 - 0.1),
           ("Pico 2 H on 8.5 mm sockets", (1.0, 31.5, 22.0, 83.5), 8.5 - 0.1),
           ("M.2 2242 NPU in a 4.2 mm socket (guess: 1.0 mm free under a double-sided module)", (46.25, 64.8, 88.25, 86.8), 1.0),
           ("M.2 2230 Wi-Fi in a 4.2 mm socket (same guess)", (45.25, 88.0, 75.25, 110.0), 1.0)]
OWN = {"CM5": ("CM1",), "Pico": ("U1",), "M.2 2242": ("J202", "M201"), "M.2 2230": ("J207", "M203")}
LIMITS = {"main": {"F": [((0, 0, 93.2, 110.5), 13.8, "floor of the enclosure")],
                   "B": [((0, 0, 93.2, 63.4), 2.55, "display module"), ((0, 63.4, 93.2, 110.5), 5.5, "front panel board")]},
          "battery": {"F": [((0, 0, 93.2, 67.0), 24.0, "back of the enclosure (26 mm inside, board 1.6, 0.4 under it)")],
                      "B": [((0, 0, 93.2, 67.0), 0.4, "wall under the board")]}}
GAP_FP, FP_Y0 = 5.5, 64.5          # front panel: distance to the main board, and main-board y of its top edge
CELLS = dict(axes_y=(28.0, 54.5), x0=11.6, x1=81.6, radius=10.7, axis_height=11.5)


def boxes(path, which):
    b = pcbnew.LoadBoard(path); out = []
    for f in b.GetFootprints():
        ref = f.GetReference(); side = "B" if f.IsFlipped() else "F"
        if re.match(r"H\d+$", ref): continue                      # mounting holes
        cy = f.GetCourtyard(pcbnew.B_CrtYd if side == "B" else pcbnew.F_CrtYd)
        bb = cy.BBox() if cy.OutlineCount() else None
        if bb is None or bb.GetWidth() == 0:
            pads = list(f.Pads())
            if not pads: continue
            xs = [p.GetBoundingBox().GetLeft() for p in pads] + [p.GetBoundingBox().GetRight() for p in pads]
            ys = [p.GetBoundingBox().GetTop() for p in pads] + [p.GetBoundingBox().GetBottom() for p in pads]
            r = (min(xs), min(ys), max(xs), max(ys))
        else: r = (bb.GetLeft(), bb.GetTop(), bb.GetRight(), bb.GetBottom())
        r = tuple(round(pcbnew.ToMM(v) - 20.0, 2) for v in r)
        if ref in BY_REF[which]: h, sure = BY_REF[which][ref]
        else:
            name = f.GetFPID().GetUniStringLibItemName(); h = None
            for pat, hh in BY_FOOTPRINT:
                if re.search(pat, name): h, sure = hh, True; break
            if h is None: h, sure = 2.0, False
        out.append((ref, side, r, h, sure))
    return out


def overlap(a, b): return min(a[2], b[2]) - max(a[0], b[0]) > 0.05 and min(a[3], b[3]) - max(a[1], b[1]) > 0.05


def check(root):
    rep, bad = [], 0
    for which, rel in (("main", "hardware/main/ocellus_main.kicad_pcb"), ("battery", "hardware/battery/ocellus_battery.kicad_pcb")):
        bx = boxes(os.path.join(root, rel), which)
        rep.append("== %s board: %d parts, %d with a guessed height (%s)" % (which, len(bx), sum(not s for *_, s in bx),
                                                                            ", ".join(sorted(r for r, *_, s in bx if not s))))
        for side in "FB":
            tall = sorted((b for b in bx if b[1] == side), key=lambda b: -b[3])[:5]
            rep.append("   side %s, tallest: %s" % (side, ", ".join("%s %.2f" % (b[0], b[3]) for b in tall)))
            for zone, lim, what in LIMITS[which][side]:
                for ref, s, r, h, sure in bx:
                    if s == side and overlap(r, zone) and h > lim + 1e-6:
                        if which == "main" and side == "F" and ref == "U1": continue        # the Pico itself is checked below
                        bad += 1; rep.append("   COLLISION %s (%.2f mm%s) against the %s: only %.2f mm free at %s" % (ref, h, "" if sure else ", guess", what, lim, r))
        if which == "main":
            for name, zone, free in MODULES:
                own = next(v for k, v in OWN.items() if name.startswith(k))
                under = [(ref, h, sure, r) for ref, s, r, h, sure in bx if s == "F" and ref not in own and overlap(r, zone)]
                hit = [u for u in under if u[1] > free]
                rep.append("   under the %s: %d parts, tallest %s" % (name, len(under), max(under, key=lambda u: u[1])[:2] if under else "-"))
                for ref, h, sure, r in hit: bad += 1; rep.append("   COLLISION %s (%.2f mm%s) under the %s: %.2f mm free, at %s" % (ref, h, "" if sure else ", guess", name, free, r))
            # stack heights of the modules themselves against the floor
            for name, top in (("CM5 with its cooler (4.94 with the connectors + 7.5, cooler height is a guess)", 12.44), ("Pico 2 H on sockets (8.5 + 2.5 + 1.0)", 12.0)):
                ok = top <= 13.8; bad += not ok
                rep.append("   %s: top at %.2f mm, floor at 13.80 -> %s" % (name, top, "fits" if ok else "COLLISION: too tall by %.2f mm" % (top - 13.8)))
        else:
            c = CELLS
            for ref, s, r, h, sure in bx:
                if s != "F" or ref.startswith("BT"): continue
                for ya in c["axes_y"]:
                    if min(r[2], c["x1"]) - max(r[0], c["x0"]) <= 0.05: continue
                    d = 0.0 if r[1] <= ya <= r[3] else min(abs(r[1] - ya), abs(r[3] - ya))
                    if d >= c["radius"]: continue
                    free = c["axis_height"] - math.sqrt(c["radius"] ** 2 - d ** 2)
                    if h > free - 0.3: bad += 1; rep.append("   COLLISION %s (%.2f mm) under a cell: %.2f mm free at %.1f mm from the cell axis" % (ref, h, free, d))
            rep.append("   parts under the cells checked against the cell surface (axis %.1f mm above the board, radius %.1f, 0.3 mm margin)" % (c["axis_height"], c["radius"]))
    # front panel board: its back faces the back side (B) of the main board, 4.5 mm away, x mirrored, its top edge at main y = 64.5
    fp = boxes(os.path.join(root, "hardware/front_panel/ocellus_front_panel.kicad_pcb"), "front_panel")
    mb = [b for b in boxes(os.path.join(root, "hardware/main/ocellus_main.kicad_pcb"), "main") if b[1] == "B"]
    rep.append("== front panel board: %d parts; gap to the main board %.1f mm, to the lid %.1f mm" % (len(fp), GAP_FP, 6.0))
    for ref, s_, r, h, sure in fp:
        if s_ == "F":
            body = 3.5 if ref.startswith("SW") else h          # the key stems pass through the lid; the bodies are 3.5 mm
            if body > 4.5 - 0.2: bad += 1; rep.append("   COLLISION %s (%.2f mm) against the lid" % (ref, body))
        else:
            rm = (93.2 - r[2], r[1] + FP_Y0, 93.2 - r[0], r[3] + FP_Y0)          # the same box in main-board coordinates
            worst = max([m for m in mb if overlap(m[2], rm)], key=lambda m: m[3], default=None)
            tot = h + (worst[3] if worst else 0.0)
            rep.append("   %s (%.2f mm) on the back faces %s of the main board: %.2f mm of %.1f used" % (ref, h, "%s (%.2f mm)" % (worst[0], worst[3]) if worst else "nothing", tot, GAP_FP))
            if tot > GAP_FP - 0.2: bad += 1; rep.append("   COLLISION %s with %s" % (ref, worst[0] if worst else "the main board"))
    tall = max(mb, key=lambda m: m[3]); rep.append("   tallest part of the main board under the front panel: %s %.2f mm (bare front panel underside at %.1f mm)" % (tall[0], tall[3], GAP_FP))
    rep.append("RESULT: %d collision(s)" % bad)
    print("\n".join(rep))
    return bad


if __name__ == "__main__":
    sys.exit(1 if check(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")) else 0)
