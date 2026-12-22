#!/usr/bin/env python3
"""Placement angles for JLCPCB, computed before ordering instead of being corrected by hand on the preview page.

JLCPCB draws and places every part from its own library, which is the public EasyEDA library, reached by the LCSC number. The angle in
the placement file (CPL) is the angle of THAT drawing. This script reads the drawing of every LCSC number of the bill of materials,
lays it over the pads of the routed board, and writes the angle and the position that make both match.

Usage: python3 jlc_rotations.py <board.kicad_pcb> <bom.csv> <cpl.csv> <output prefix> [--cache <folder>] [--offline]
Writes: <prefix>_cpl_jlcpcb.csv        the corrected placement file (same rows, same order)
        <prefix>_rotation_report.csv   one line per part: old angle, new angle, how well the drawings match, what decided the angle

How the angle is found
  * Pads of the board are taken as seen from the side the part sits on: x to the right, y up. For the bottom side that is the board seen
    from below. JLCPCB counts the angle of a bottom part in that view, anticlockwise (KiBot and KiKit both use 180 - KiCad angle + offset
    for the bottom side, which is the same thing).
  * The library pads are turned by 0, 90, 180 and 270 degrees. For each turn the pads are paired by number when both drawings use the same
    numbers, and by position in every case. The turn that puts the pads on top of each other wins.
  * A part whose pads look the same after half a turn (resistors, SO-8, SOT-23-6, diodes, ...) can only be decided by the pad numbers. For two-pin
    polarised parts the pin names of the library symbol (A / K, + / -) are compared with the KiCad rule "pad 1 = cathode" as well.
  * Mid X / Mid Y: the middle of the pad centres of the library drawing, which EasyEDA itself exports for its own boards ("the center
    coordinate of the footprint pads") and which is also the origin of the drawing. The report gives the shift against the position
    written before.
"""
import argparse, collections, csv, json, math, os, re, subprocess, sys, time

OFFSET_SPLIT = {"CM1A": ("CM1", 1, 100), "CM1B": ("CM1", 101, 200), "U1A": ("U1", 1, 20), "U1B": ("U1", 21, 40)}   # two-piece parts of fab_export.SPLIT
API = "https://easyeda.com/api/products/%s/components"
UNIT = 0.254                                   # one EasyEDA unit = 10 mil
POLAR = re.compile(r"^(D|LED)\d")              # parts where the polarity is read from the pin names


# ------------------------------------------------------------------------------------------------ library side
def library(code, cache, offline):
    """The library record of an LCSC number, from the cache folder or from the EasyEDA server."""
    path = os.path.join(cache, code + ".json")
    if not os.path.exists(path):
        if offline: return None
        r = subprocess.run(["curl", "-sS", "-m", "40", "--compressed", "-H", "Accept: application/json", "-o", path + ".part", "-w", "%{http_code}", API % code],
                           capture_output=True, text=True)
        if r.stdout.strip() != "200": print("  %s: no answer (%s %s)" % (code, r.stdout.strip(), r.stderr.strip()[:80])); return None
        os.replace(path + ".part", path); time.sleep(0.4)
    try: d = json.load(open(path))
    except ValueError: return None
    return d.get("result") if d.get("success") else None


def num(v):
    try: return float(v)
    except (TypeError, ValueError): return 0.0


def lib_pads(rec):
    """[(number, x, y, width, height)] of the footprint, y up, millimetres, origin of the drawing at 0,0; plus pin names by number."""
    pk = rec.get("packageDetail") or {}
    ds = pk.get("dataStr") or {}
    if isinstance(ds, str): ds = json.loads(ds)
    ox, oy = num(ds.get("head", {}).get("x")), num(ds.get("head", {}).get("y")); pads = []
    for s in ds.get("shape", []):
        f = s.split("~")
        if f[0] != "PAD": continue
        w, h, rot = num(f[4]) * UNIT, num(f[5]) * UNIT, num(f[11]) if len(f) > 11 else 0.0
        if round(rot / 90.0) % 2: w, h = h, w
        pads.append((f[8].strip(), (num(f[2]) - ox) * UNIT, -(num(f[3]) - oy) * UNIT, w, h))
    names = {}
    sy = rec.get("dataStr") or {}
    if isinstance(sy, str): sy = json.loads(sy)
    for s in sy.get("shape", []):
        if not s.startswith("P~"): continue
        seg = s.split("^^")
        try: names[seg[0].split("~")[3].strip()] = seg[3].split("~")[4].strip()
        except IndexError: pass
    return pads, names, pk.get("title", "")


# ------------------------------------------------------------------------------------------------ board side
def board_pads(pcb):
    """designator -> (side, KiCad angle, footprint name, [(number, x, y, width, height)]) as seen from the side of the part, y up."""
    import pcbnew
    b = pcbnew.LoadBoard(pcb); mm = pcbnew.ToMM; fps = {f.GetReference(): f for f in b.GetFootprints()}
    def get(des):
        ref, lo, hi = des, None, None
        if ref not in fps and des in OFFSET_SPLIT: ref, lo, hi = OFFSET_SPLIT[des]
        f = fps.get(ref)
        if f is None: return None
        m = -1.0 if f.IsFlipped() else 1.0; out = []
        for p in f.Pads():
            n = p.GetNumber()
            if p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH or not (p.IsOnLayer(pcbnew.F_Cu) or p.IsOnLayer(pcbnew.B_Cu)): continue   # bare holes, paste-only pads
            if lo is not None:
                if not n.isdigit() or not lo <= int(n) <= hi: continue
                n = str(int(n) - lo + 1)
            bb = p.GetBoundingBox(); q = p.GetPosition()
            out.append((n, m * mm(q.x), -mm(q.y), mm(bb.GetWidth()), mm(bb.GetHeight())))
        return ("Bottom" if f.IsFlipped() else "Top"), f.GetOrientationDegrees() % 360, f.GetFPID().GetUniStringLibItemName(), out
    return get


# ------------------------------------------------------------------------------------------------ comparison
def turn(p, a):
    c, s = {0: (1, 0), 90: (0, 1), 180: (-1, 0), 270: (0, -1)}[a]; return p[0] * c - p[1] * s, p[0] * s + p[1] * c


def mean(v): return sum(v) / len(v)


def pair_by_number(board, lib, a):
    """RMS distance after the best shift, pads paired by number (pads that share a number are paired by their mean position)."""
    def group(pads):
        g = collections.defaultdict(list)
        for n, x, y, *_ in pads:
            if n: g[n].append((x, y))
        return {n: (mean([q[0] for q in v]), mean([q[1] for q in v])) for n, v in g.items()}
    B, L = group(board), group(lib); keys = [k for k in B if k in L]
    if len(keys) < 2: return None
    T = {k: turn(L[k], a) for k in keys}
    dx, dy = mean([B[k][0] - T[k][0] for k in keys]), mean([B[k][1] - T[k][1] for k in keys])
    return math.sqrt(mean([(B[k][0] - T[k][0] - dx) ** 2 + (B[k][1] - T[k][1] - dy) ** 2 for k in keys])), dx, dy, len(keys)


def pair_by_position(board, lib, a, shift=None):
    """Mean distance from every pad to the nearest pad of the other drawing, both ways, after the best shift."""
    T = [turn((x, y), a) for _, x, y, *_ in lib]; B = [(x, y) for _, x, y, *_ in board]
    def cost(dx, dy):
        M = [(x + dx, y + dy) for x, y in T]
        return mean([min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in M) for p in B]) + mean([min(math.hypot(p[0] - q[0], p[1] - q[1]) for p in B) for q in M])
    if shift: return (cost(*shift), *shift)
    ext = lambda P: ((min(p[0] for p in P) + max(p[0] for p in P)) / 2, (min(p[1] for p in P) + max(p[1] for p in P)) / 2)
    ctr = lambda P: (mean([p[0] for p in P]), mean([p[1] for p in P])); best = None
    for fa in (ext, ctr):
        dx, dy = fa(B)[0] - fa(T)[0], fa(B)[1] - fa(T)[1]
        for _ in range(12):                    # iterative closest point, shift only
            M = [(x + dx, y + dy) for x, y in T]; pr = [(min(B, key=lambda p: math.hypot(p[0] - q[0], p[1] - q[1])), q) for q in M]
            ex, ey = mean([p[0] - q[0] for p, q in pr]), mean([p[1] - q[1] for p, q in pr]); dx, dy = dx + ex, dy + ey
            if math.hypot(ex, ey) < 1e-5: break
        c = cost(dx, dy)
        if best is None or c < best[0]: best = (c, dx, dy)
    return best


def middle(lib):
    """Middle of the pad centres. In the drawings checked so far (76 of 76) this is also the origin of the library drawing, to 0.01 mm."""
    return (min(p[1] for p in lib) + max(p[1] for p in lib)) / 2, (min(p[2] for p in lib) + max(p[2] for p in lib)) / 2


def cathode(names):
    """Number of the cathode pin of a two-pin symbol, or None when the names do not say it."""
    k = [n for n, t in names.items() if re.fullmatch(r"K|C|CATHODE|-|N|KATHODE|K1", t.upper())]
    a = [n for n, t in names.items() if re.fullmatch(r"A|ANODE|\+|P|A1", t.upper())]
    if len(k) == 1: return k[0]
    if len(a) == 1 and len(names) == 2: return next(n for n in names if n != a[0])
    return None


def solve(des, board, lib, names):
    """-> dict(angle, shift, error, second, how, note)"""
    pads = board; note = []
    if len({(round(x, 2), round(y, 2)) for _, x, y, *_ in pads}) == 1:     # a single ring pad (solder standoff): any angle is the same
        mx, my = middle(lib); return dict(angle=0, shift=(pads[0][1] - mx, pads[0][2] - my), error=0.0, second=0.0, how="either way (round part)", note="", numerr=None, lib=lib)
    if POLAR.match(des) and len({n for n, *_ in lib if n}) == 2:
        k = cathode(names)
        if k:                                   # rename the library pads so that "1" is the cathode, as on the board
            other = next(n for n in {n for n, *_ in lib if n} if n != k); lib = [({k: "1", other: "2"}.get(n, n), *r) for n, *r in lib]
            note.append("cathode = library pin %s (%s)" % (k, names.get(k)))
        else: note.append("polarity not named in the library symbol %s: check the drawing" % names)
    geo = {a: pair_by_position(pads, lib, a) for a in (0, 90, 180, 270)}
    byn = {a: pair_by_number(pads, lib, a) for a in (0, 90, 180, 270)}
    best = min(geo, key=lambda a: geo[a][0]); lim = geo[best][0] + 0.10
    same = [a for a in geo if geo[a][0] <= lim]                      # turns that the pad pattern alone cannot tell apart
    how = "pad pattern"
    if len(same) > 1:
        cand = {a: byn[a][0] for a in same if byn[a]}
        if len(cand) == len(same):
            order = sorted(cand, key=cand.get); best = order[0]; how = "pad numbers"
            if cand[order[1]] - cand[order[0]] < 0.10: how = "either way (same pads, same numbers)"; best = min(same, key=lambda a: a)
        elif len(same) == 4 and not any(n for n, *_ in pads): how = "either way (round part, pads without numbers)"
        else: how = "NOT DECIDED (no common pad numbers)"
    elif all(byn.values()):
        nb = min(byn, key=lambda a: byn[a][0])
        if nb != best: note.append("pad NUMBERS would give %d: numbering differs between the two drawings" % nb)
        elif byn[best][3] > 2: how = "pad pattern and pad numbers"
    rest = [geo[a][0] for a in geo if a != best]
    return dict(angle=best, shift=geo[best][1:3], error=geo[best][0] / 2, second=min(rest) / 2, how=how, note="; ".join(note), numerr=byn[best][0] if byn[best] else None, lib=lib)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("board"); ap.add_argument("bom"); ap.add_argument("cpl"); ap.add_argument("prefix")
    ap.add_argument("--cache", default=os.path.join(os.path.expanduser("~"), ".cache", "easyeda")); ap.add_argument("--offline", action="store_true")
    o = ap.parse_args(); os.makedirs(o.cache, exist_ok=True)
    lcsc = {}
    for r in csv.DictReader(open(o.bom, newline="")):
        for d in r["Designator"].split(","): lcsc[d.strip()] = r["LCSC Part #"].strip()
    rows = list(csv.DictReader(open(o.cpl, newline=""))); get = board_pads(o.board); recs = {}
    for c in sorted(set(lcsc.values())):
        rec = library(c, o.cache, o.offline); recs[c] = lib_pads(rec) if rec else None
    out, rep, bad = [], [], 0
    for r in rows:
        des, code = r["Designator"], lcsc.get(r["Designator"]); b = get(des); L = recs.get(code)
        old = float(r["Rotation"]); line = dict(designator=des, lcsc=code, side=r["Layer"], old_angle="%g" % old)
        if b is None or not L or not L[0]:
            bad += 1; rep.append({**line, "how": "NOT DECIDED (%s)" % ("not on the board" if b is None else "no library drawing")}); out.append(r); continue
        side, kicad, name, pads = b; s = solve(des, pads, L[0], L[1]); mx, my = middle(s["lib"]); tx, ty = turn((mx, my), s["angle"])
        x, y = tx + s["shift"][0], ty + s["shift"][1]; x = -x if side == "Bottom" else x
        if math.hypot(mx, my) > 0.02: s["note"] = "; ".join(filter(None, [s["note"], "library origin is %.2f mm off the middle of the pads" % math.hypot(mx, my)]))
        shift = math.hypot(x - float(r["Mid X"]), y - float(r["Mid Y"])); ok = not s["how"].startswith("NOT") and s["error"] < 0.35
        bad += not ok
        naive = kicad if side == "Top" else (180 - kicad) % 360          # the angle JLCPCB would need if both drawings had the same zero
        rep.append({**line, "footprint": name, "library_drawing": L[2], "new_angle": "%d" % s["angle"], "library_offset": "%d" % ((s["angle"] - naive) % 360),
                    "pad_error_mm": "%.3f" % s["error"], "next_best_mm": "%.3f" % s["second"], "how": s["how"], "moved_mm": "%.2f" % shift,
                    "new_x": "%.3f" % x, "new_y": "%.3f" % y, "verdict": "ok" if ok else "CHECK", "note": s["note"]})
        out.append({**r, "Mid X": "%.3f" % x, "Mid Y": "%.3f" % y, "Rotation": "%d" % s["angle"]})
    with open(o.prefix + "_cpl_jlcpcb.csv", "w", newline="") as fh: w = csv.DictWriter(fh, ["Designator", "Mid X", "Mid Y", "Layer", "Rotation"]); w.writeheader(); w.writerows(out)
    cols = ["designator", "lcsc", "side", "footprint", "library_drawing", "old_angle", "new_angle", "library_offset", "pad_error_mm", "next_best_mm", "how", "moved_mm", "new_x", "new_y", "verdict", "note"]
    with open(o.prefix + "_rotation_report.csv", "w", newline="") as fh: w = csv.DictWriter(fh, cols, restval=""); w.writeheader(); w.writerows(rep)
    ch = sum(1 for r in rep if r.get("new_angle") and int(r["new_angle"]) != round(float(r["old_angle"])) % 360)
    print("%d parts: %d angles changed, %d to look at" % (len(rep), ch, bad)); return 0


if __name__ == "__main__": sys.exit(main())
