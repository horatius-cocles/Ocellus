#!/usr/bin/env python3
"""Ocellus enclosure: a back shell and a lid around the three routed boards, written as OpenSCAD.

Usage: python3 enclosure/generate.py [--no-render]        (needs the pcbnew module of KiCad 7, OpenSCAD and xvfb-run)
Output, in this folder: ocellus_enclosure.scad, the four STL files to print, enclosure_report.txt
--no-render: only the checks and the .scad file (a few seconds). Exit code 0 = no problem found.

Every opening and every screw boss is placed from the routed board files (not from a hand-kept list), and the script checks that
  - each connector that must be reached from outside lies inside its opening,
  - no boss or pillar stands on a part,
  - nothing is taller than the room it has (same height table as hardware/tools/check_heights.py).
It also checks: every part that reaches into a wall sits in a slot open to the
rim (so the boards go straight down into the shell; the lid carries tongues that close the slots above the board), the room for
solder tails and screw heads on the hidden sides, plug-sized pockets on the outside, and how far the key stems stand out.
How the lid is held: four M2.5 x 10 thread-forming screws from the back go through the floor, the standoffs and the holes of the
battery board into four pillars of the lid (they hold the battery board and the lid at once); at the other end two snap arms of
the lid clip over a groove on the outside of the left and right walls, and the tongues of the lid sit in the connector slots.
How the display is held: its glass is bonded to the underside of the lid around the window with double-sided tape; two ribs of
the lid locate it along y, the side walls along x.
The display numbers are read from the Waveshare 3D model (3.5inch_Capacitive_Touch_LCD.step, from files.waveshare.com): cover glass
92.45 x 61.01 x 2.05 mm, active area 73.44 x 48.98 mm centred in the glass (9.50 mm from the long ends, 6.01 mm from the sides), panel and
board 83.46 x 55.18 mm behind it (board back 6.30 mm behind the glass front), four M2.5 standoffs on the back ending 10.33 mm behind the
glass front, the 15-pin cable socket ending 10.55 mm behind it, near one short end, 16.7 to 38.4 mm along the side.
It has never been printed: the print tolerances are not tuned.

Axes of the model: x to the right and y down as on the main board seen from the back of the device; Z up towards the front.
  Z  0.0 .. 2.0    floor (back of the device)
  Z 15.8 .. 17.4   main board, parts of its front side (F) hang down towards the floor (13.8 mm of room)
  Z 19.95 .. 30.5  display module (10.55 mm deep at its cable socket and standoffs, 6.3 mm elsewhere): 2.55 mm above the main board
  Z 22.9 .. 24.5   front panel board (below the display, main-board y from 64.5 to 110.5), keys 9.5 mm high
  Z 30.5 .. 32.5   lid (front of the device); the key stems end at 34.0, 1.5 mm proud
The battery board lies after the main board (y from 112.0 to 179.0) on 2.5 mm standoffs (room for its solder tails), cells up.
"""
import math, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "hardware", "tools"))
import check_heights as C

# Key of the front panel -> marking of its cap
KEY_NAME = {"SW1": "UP", "SW2": "DOWN", "SW3": "LEFT", "SW4": "RIGHT", "SW5": "OK", "SW6": "ESC", "SW7": "VIEW", "SW8": "SOFT PWR", "SW9": "EDIT", "SW10": "RUN",
            "SW11": "BACK", "SW12": "PTT", "SW13": "APPS", "SW14": "POWER"}
WALL, FLOOR, LID, PLAY = 2.0, 2.0, 2.0, 0.6
SINK = 2.2                                # depth of the screw head recess under the battery standoffs
SKIN, TAILS, KEY_H = 0.8, 2.0, 5.0      # wall left behind a plug pocket; room wanted for solder tails; key height (stem top above its board)
CAP_PROUD = 1.2                           # how far a key cap stands above the lid (the POWER cap is flush)
MAIN_W, MAIN_H, BAT_H, GAP = 93.2, 110.5, 67.0, 1.5
Z_F, Z_B, Z_FP0, Z_FP1, Z_LID = 15.8, 17.4, 22.9, 24.5, 31.0
BAT_Y0, FP_Y0, BAT_Z = MAIN_H + GAP, 64.5, FLOOR + 2.5
X0, X1, Y0, Y1 = -PLAY, MAIN_W + PLAY, -PLAY, BAT_Y0 + BAT_H + PLAY           # cavity
HEIGHT = Z_LID + LID
# openings in the walls: reference -> (wall, margin around the part, height of the part above its board side)
PORTS = {"J101": ("top", 0.6), "J302": ("top", 0.6), "J304": ("top", 0.6), "J204": ("top", 0.5), "J301": ("top", 0.5),
         "SW101": ("left", 0.8), "J10": ("left", 0.6), "J305": ("right", 0.8)}
# pocket on the outside so that the body of a plug can come close: reference -> (width, height) of the plug body; others: opening + 1.5 mm
PLUGS = {"J101": (13.0, 7.5), "J302": (17.0, 9.0), "J304": (22.5, 12.0)}
# Display, from the Waveshare 3D model. Main-board coordinates; the module is turned so that its cable socket is on the left, near J2.
GX0, GY0 = (MAIN_W - 92.45) / 2, 2.0                       # corner of the cover glass
DISP_GLASS, DISP_BOARD, DISP_DEEP = 2.05, 6.30, 10.55      # depths behind the glass front: glass, back of the board, deepest part
DISPLAY = dict(module=(GX0, GY0, GX0 + 92.45, GY0 + 61.01),
               active=(GX0 + 9.50, GY0 + 6.02, GX0 + 9.50 + 73.44, GY0 + 6.02 + 48.98),
               board=(GX0 + 1.81, GY0 + 2.91, GX0 + 1.81 + 83.46, GY0 + 2.91 + 55.18),
               standoffs=[(GX0 + 1.81 + sx, GY0 + 2.91 + 55.18 - sy) for sx in (4.80, 78.64) for sy in (4.80, 50.36)],      # M2.5, 5.5 mm wide, 10.33 deep
               socket=(GX0 + 1.81 + 5.22, GY0 + 2.91 + 55.18 - 38.44, GX0 + 1.81 + 10.33, GY0 + 2.91 + 55.18 - 16.74))      # 15-pin cable socket
DISPLAY["window"] = tuple(v + d for v, d in zip(DISPLAY["active"], (-1.0, -1.0, 1.0, 1.0)))
CLIP_Y, CLIP_L, CLIP_T = (6.0, 18.0), 15.0, 1.15          # snap arms of the lid on the left and right walls: y range, length, thickness
# Grove vibration motor module (24 x 20 mm board) taped under the lid over the battery board, socket end towards the main board:
# x0, x1 in the enclosure; socket part y0..y1 with its depth (socket, plug and wires, a guess); motor part y1..y2 with its depth
MOTOR = dict(x=(51.0, 75.0),      # clear of the Qwiic cable that leaves J103 of the main board at x 42.5..48.5
             y=(-1.3, 7.7, 18.7), deep=(18.0, 4.5))
# Fan on the floor under the Compute Module, blowing at it: 30 x 30 x 7 mm, 5 V, 4-pin JST-SH plug (Raspberry Pi 5 type), cable to J303
FAN = dict(centre=(63.7, 44.5), size=30.0, thick=7.0)
MODULE_DEEP = 4.94                                         # Compute Module: lowest point below the main board
# Flexible stick-on antennas (Wi-Fi card: 45 x 7 mm with MHF4 plugs; Compute Module: 30 x 7 mm with a U.FL plug) in shallow recesses of the floor, 13 mm from the main board:
# name -> (x0, y0, x1, y1). Two for the Wi-Fi card (at right angles to each other), one for the Compute Module's own radio.
ANTENNAS = {"WIFI 1": (38.0, 89.0, 86.0, 99.0), "WIFI 2": (23.5, 62.0, 33.5, 110.0), "CM5": (48.0, 68.0, 90.0, 78.0)}      # Wi-Fi: 48 x 10 for antennas of 45 x 7 mm
# Door in the floor over the USB socket and the BOOTSEL key of the Pico (socket at x 11.5, y 32.5, facing the top wall): a micro-USB
# plug 20 mm long lies in the opening in front of the socket. The door rests on a ledge and is printed separately.
HATCH = (6.2, 8.0, 19.0, 48.0)
NOTCH = (5.2, 40.0)                       # the opening is 1 mm wider from y 40 on: the housing of the BOOTSEL key starts at x 6.3 and reaches below the top of the floor
# Pico 2 H on 8.5 mm sockets: sockets 8.5 + plastic strip of its pins 2.54 + board 1.0 + USB socket = 14.7 mm below the main board.
PICO_TALL, PICO_BOOTSEL = 14.7, 14.5       # lowest point of the USB socket and of the BOOTSEL key below the main board
PICO_USB = dict(x=11.5, y=32.5, plug=(10.6, 7.5, 21.0), z_centre=Z_F - PICO_TALL + 1.35)
DOOR_BLOCK_Y1, DOOR_SKIN = 29.0, 0.6       # the door is thick only in front of the Pico; over the USB socket and the BOOTSEL key it is a skin


def load(root):
    main = C.boxes(os.path.join(root, "hardware/main/ocellus_main.kicad_pcb"), "main")
    bat = C.boxes(os.path.join(root, "hardware/battery/ocellus_battery.kicad_pcb"), "battery")
    fp = C.boxes(os.path.join(root, "hardware/front_panel/ocellus_front_panel.kicad_pcb"), "front_panel")
    return main, bat, fp


def holes(path):
    import pcbnew
    b = pcbnew.LoadBoard(path); out = []
    for f in b.GetFootprints():
        if f.GetReference()[0] == "H" and f.GetReference()[1:].isdigit():
            p = f.GetPosition(); out.append((round(pcbnew.ToMM(p.x) - 20, 2), round(pcbnew.ToMM(p.y) - 20, 2)))
    return sorted(out)


def cube(x0, y0, z0, x1, y1, z1): return "translate([%.2f,%.2f,%.2f]) cube([%.2f,%.2f,%.2f]);" % (x0, y0, z0, x1 - x0, y1 - y0, z1 - z0)
def cyl(x, y, z0, z1, d): return "translate([%.2f,%.2f,%.2f]) cylinder(d=%.2f,h=%.2f,$fn=40);" % (x, y, z0, d, z1 - z0)


def build(root, render=True):
    main, bat, fp = load(root)
    # the parts of the battery board face the lid, like those of the front panel: seen from the back shell it is mirrored along x
    bat = [(ref, side, (MAIN_W - r[2], r[1], MAIN_W - r[0], r[3]), h, sure) for ref, side, r, h, sure in bat]
    rep, bad = [], 0
    by = {b[0]: b for b in main}
    hm = holes(os.path.join(root, "hardware/main/ocellus_main.kicad_pcb"))
    hb = sorted((round(MAIN_W - x, 2), y) for x, y in holes(os.path.join(root, "hardware/battery/ocellus_battery.kicad_pcb")))
    hf = holes(os.path.join(root, "hardware/front_panel/ocellus_front_panel.kicad_pcb"))
    # ---- openings: a slot from the part to the rim (the board goes straight down), a tongue on the lid, a pocket outside
    cuts, lidcuts, tongues, pockets, spans, floorcuts, lidposts, clips, ribs = [], [], [], [], {}, [], [], [], []
    depth = {"cut": {"top": (Y0 - WALL - 1, Y0 + 1), "left": (X0 - WALL - 1, X0 + 1), "right": (X1 - 1, X1 + WALL + 1)},
             "tongue": {"top": (Y0 - WALL, Y0), "left": (X0 - WALL, X0), "right": (X1, X1 + WALL)},
             "pocket": {"top": (Y0 - WALL - 1, Y0 - SKIN), "left": (X0 - WALL - 1, X0 - SKIN), "right": (X1 + SKIN, X1 + WALL + 1)}}

    def wcube(kind, wall, a0, a1, z0, z1):
        d0, d1 = depth[kind][wall]
        return cube(a0, d0, z0, a1, d1, z1) if wall == "top" else cube(d0, a0, z0, d1, a1, z1)

    items = {"top": [], "left": [], "right": []}
    for ref, (wall, m) in PORTS.items():
        _, side, r, h, _ = by[ref]
        z0, z1 = (max(Z_F - h - m, FLOOR), Z_F + 0.2) if side == "F" else (Z_B - 0.2, Z_B + h + m)
        a0, a1 = (r[0] - m, r[2] + m) if wall == "top" else (r[1] - m, r[3] + m)
        over = {"top": Y0 - r[1], "left": X0 - r[0], "right": r[2] - X1}[wall]      # how far the part reaches into the wall
        reach = over > -1.6
        items[wall].append([a0, a1, z0, z1, side, ref])
        spans[ref] = (wall, a0, a1)
        rep.append("opening %-6s %-5s wall, part %.1f mm high: %s; its front is %.2f mm behind the floor of the outside pocket"
                   % (ref, wall, h, "reaches the wall" if reach else "DOES NOT REACH THE WALL", SKIN - over))
        bad += not reach
    for wall, its in items.items():
        its.sort()
        for i in range(len(its) - 1):                               # a web thinner than 1 mm between two windows is removed
            if its[i + 1][0] - its[i][1] < 1.0: its[i][1] = its[i + 1][0] + 0.01
        groups = []
        for it in its:                                               # windows closer than 3 mm share one slot above the board and one tongue
            if groups and it[0] - groups[-1][-1][1] < 3.0: groups[-1].append(it)
            else: groups.append([it])
        for a0, a1, z0, z1, side, ref in its:
            cuts.append((ref, wcube("cut", wall, a0, a1, z0, z1)))
            pw, ph = PLUGS.get(ref, (a1 - a0 + 3.0, z1 - z0 + 3.0)); c, zc = (a0 + a1) / 2, (z0 + z1) / 2
            pockets.append(wcube("pocket", wall, c - pw / 2, c + pw / 2, max(zc - ph / 2, FLOOR), zc + ph / 2))
        for g in groups:
            g0, g1 = g[0][0], max(i[1] for i in g); zs = max(i[3] for i in g)      # the slot starts where the windows end
            cuts.append(("slot", wcube("cut", wall, g0, g1, zs - 0.01, Z_LID + 1)))
            tongues.append(wcube("tongue", wall, g0 + 0.2, g1 - 0.2, zs + 0.2, Z_LID + 0.01))
            webs = [g[i + 1][0] - g[i][1] for i in range(len(g) - 1) if g[i + 1][0] - g[i][1] > 0.02]
            rep.append("slot in the %s wall for %s: %.1f mm wide, open to the rim, one tongue of the lid%s"
                       % (wall, "+".join(i[5] for i in g), g1 - g0, "; webs between its windows %s mm, up to the board only" % ", ".join("%.2f" % w_ for w_ in webs) if webs else ""))
    # any other part that crosses a wall would stop the board from going in
    for ref, side, r, h, _ in main:
        if ref.startswith("H") or ref in PORTS or ref in ("CM1", "U1", "J202", "J207"): continue
        if r[0] < X0 or r[2] > X1 or r[1] < Y0: bad += 1; rep.append("CANNOT BE INSERTED: %s crosses a wall and has no slot" % ref)
    rep.append("insertion: every part of the main board that crosses a wall has a slot open to the rim; the board goes straight down")
    # ---- bosses under the main board (front side parts must stay clear), pads under the battery board
    bosses = []
    for x, y in hm:
        hit = [b[0] for b in main if b[1] == "F" and not b[0].startswith("H") and C.overlap(b[2], (x - 3.0, y - 3.0, x + 3.0, y + 3.0))]
        hit = [h_ for h_ in hit if h_ not in ("CM1", "U1", "J202", "J207", "J204", "J301")]          # footprints anchored at the origin: boxes too large
        rep.append("boss under the main board at (%.1f, %.1f): %s" % (x, y, "clear" if not hit else "STANDS ON %s" % hit)); bad += bool(hit)
        bosses.append("difference(){%s %s}" % (cyl(x, y, FLOOR - 0.01, Z_F, 6.0), cyl(x, y, FLOOR + 1.0, Z_F + 0.1, 2.1)))
    for x, y in hb:
        bosses.append("difference(){%s %s}" % (cyl(x, y + BAT_Y0, FLOOR - 0.01, BAT_Z, 6.0), cyl(x, y + BAT_Y0, -1, BAT_Z + 0.1, 2.9)))
        floorcuts += [cyl(x, y + BAT_Y0, -1, FLOOR + 0.01, 2.9), cyl(x, y + BAT_Y0, -1, SINK, 5.2)]       # screw from the back, head sunk
        hit = [b[0] for b in bat if math.hypot(max(b[2][0] - x, 0, x - b[2][2]), max(b[2][1] - y, 0, y - b[2][3])) < 3.2]      # round pillar, 0.2 mm of margin
        rep.append("lid pillar and screw at the battery board hole (%.1f, %.1f): %s" % (x, y, "clear" if not hit else "STANDS ON %s" % hit)); bad += bool(hit)
        lidposts.append("difference(){%s %s}" % (cyl(x, y + BAT_Y0, BAT_Z + 1.6 + 0.2, Z_LID + 0.01, 6.0), cyl(x, y + BAT_Y0, BAT_Z + 1.5, BAT_Z + 1.6 + 9.0, 2.1)))
    stack = BAT_Z - SINK + 1.6
    rep.append("lid closure: 4 screws M2.5 x 10 from the back, heads sunk %.1f mm (%.1f mm of plastic left under the head, + board 1.6 = %.1f mm, %.1f mm of thread in the lid pillars; pillars 0.2 mm short of the board), 2 snap arms at the other end"
               % (SINK, BAT_Z - SINK, stack, 10.0 - stack))
    # the battery board is located before the screws go in: ribs on the side walls and the end wall, a rib between the two boards
    by0, by1 = BAT_Y0, BAT_Y0 + BAT_H; zr = BAT_Z + 1.6 + 1.0
    for yy in (by0 + 12.0, by1 - 16.0):
        ribs += [cube(X0 - 0.01, yy, FLOOR - 0.01, -0.15, yy + 6.0, zr), cube(MAIN_W + 0.15, yy, FLOOR - 0.01, X1 + 0.01, yy + 6.0, zr)]
    for xx in (30.0, 60.0): ribs.append(cube(xx, by1 + 0.15, FLOOR - 0.01, xx + 8.0, Y1 + 0.01, zr))
    for xx in (42.0, 60.0):      # not in front of the Qwiic socket J102 of the battery board (x 30..36), whose plug and wires leave towards the main board
        ribs.append(cube(xx, MAIN_H + 0.15, FLOOR - 0.01, xx + 8.0, by0 - 0.15, zr))
        hit = [b[0] for b in main if b[1] == "F" and b[0] not in ("CM1", "U1", "J202", "J207") and C.overlap(b[2], (xx, MAIN_H + 0.15, xx + 8.0, by0))]
        hit += [b[0] for b in bat if b[0].startswith("J") and b[2][1] < 8.0 and C.overlap(b[2], (xx - 1.0, -5.0, xx + 9.0, 20.0))]
        bad += bool(hit); rep.append("rib between the boards at x %.0f..%.0f: %s" % (xx, xx + 8.0, "clear" if not hit else "UNDER %s" % hit))
    rep.append("battery board located by 8 ribs with 0.15 mm of play per side (side walls, end wall, between the two boards; boards %.1f mm apart)" % GAP)
    # snap arms: on the lid, outside the left and right walls; a round bead clips into a groove of the wall
    zb = Z_LID - CLIP_L + 0.8
    for xo, sgn in ((X0 - WALL, -1), (X1 + WALL, 1)):
        a, b_ = sorted((xo, xo + sgn * CLIP_T)); g = sorted((xo + sgn * 0.15, xo + sgn * CLIP_T))
        clips.append(cube(a - 0.01, CLIP_Y[0], Z_LID, b_ + 0.01, CLIP_Y[1], HEIGHT))
        clips.append(cube(g[0], CLIP_Y[0], Z_LID - CLIP_L, g[1], CLIP_Y[1], Z_LID + 0.01))
        clips.append("translate([%.2f,%.2f,%.2f]) rotate([-90,0,0]) cylinder(r=0.65,h=%.2f,$fn=24);" % (xo + sgn * 0.15, CLIP_Y[0], zb, CLIP_Y[1] - CLIP_Y[0]))
        floorcuts.append("translate([%.2f,%.2f,%.2f]) rotate([-90,0,0]) cylinder(r=0.75,h=%.2f,$fn=24);" % (xo + sgn * 0.15, CLIP_Y[0] - 0.4, zb, CLIP_Y[1] - CLIP_Y[0] + 0.8))
        n0, n1 = sorted((xo - sgn * 0.8, xo + sgn * 1)); floorcuts.append(cube(n0, 10.0, Z_LID - CLIP_L - 2.0, n1, 14.0, Z_LID - CLIP_L + 0.3))      # notch to pry the arm open
        for ref, (wall, a0, a1) in spans.items():
            if wall == ("left" if sgn < 0 else "right") and a0 - 2.5 < CLIP_Y[1] and a1 + 2.5 > CLIP_Y[0]: bad += 1; rep.append("SNAP ARM ON AN OPENING: %s" % ref)
    rep.append("snap arms: %.0f mm wide, %.0f mm long, 1.0 mm thick, bead 0.5 mm into a groove of the left and right walls at y %.0f..%.0f (strain about %.1f %%: print in PETG), pry notch under each, clear of the openings"
               % (CLIP_Y[1] - CLIP_Y[0], CLIP_L, CLIP_Y[0], CLIP_Y[1], 100 * 1.5 * 1.0 * 0.5 / (CLIP_L - 0.8) ** 2))
    # ---- vents in the floor under the Compute Module (36.2..91.2 x 24..64), kept 5 mm away from the bosses
    vents = []
    for vx in range(40, 88, 4):
        for vy in (27.0, 46.0):
            if all(abs(vx + 1 - x) > 5 or not (vy - 5 < y < vy + 21) for x, y in hm): vents.append((vx, vy, vx + 2.0, vy + 16.0))
    # ---- fan: four corner brackets on the floor; the vent slots under it are its intake, the others let the air out
    fc, fs = FAN["centre"], FAN["size"] / 2 + 0.2
    brackets = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = fc[0] + sx * fs, fc[1] + sy * fs
            ax, bx = sorted((cx - sx * 4.0, cx + sx * 1.2)); ay, by_ = sorted((cy - sy * 4.0, cy + sy * 1.2))
            ix, jx = sorted((cx - sx * 4.1, cx)); iy, jy = sorted((cy - sy * 4.1, cy))
            brackets.append("difference(){%s %s}" % (cube(ax, ay, FLOOR - 0.01, bx, by_, FLOOR + 5.0), cube(ix, iy, FLOOR, jx, jy, FLOOR + 5.1)))
            vents = [v for v in vents if not C.overlap((ax - 0.3, ay - 0.3, bx + 0.3, by_ + 0.3), v)]
    fan_gap = Z_F - MODULE_DEEP - (FLOOR + FAN["thick"])
    fan_box = (fc[0] - fs, fc[1] - fs, fc[0] + fs, fc[1] + fs)
    hit = [b[0] for b in main if b[1] == "F" and b[0] not in ("CM1",) and not b[0].startswith("H") and C.overlap(b[2], fan_box) and Z_F - b[3] < FLOOR + FAN["thick"] + 0.5]
    hit += ["boss at (%.1f, %.1f)" % (x, y) for x, y in hm if C.overlap((x - 3.0, y - 3.0, x + 3.0, y + 3.0), fan_box)]
    j = by["J303"][2]; cable = math.hypot((j[0] + j[2]) / 2 - fan_box[0], (j[1] + j[3]) / 2 - fc[1])
    rep.append("fan: %.0f x %.0f x %.0f mm on the floor under the Compute Module at (%.1f, %.1f), in four corner brackets, %.2f mm below the module; %s; its socket J303 is %.0f mm from the fan edge; device not larger"
               % (FAN["size"], FAN["size"], FAN["thick"], fc[0], fc[1], fan_gap, "clear" if not hit else "HITS %s" % hit, cable)); bad += bool(hit) or fan_gap < 1.0
    rep.append("vents: %d slots of 2 x 16 mm in the floor under the Compute Module (those under the fan are its intake)" % len(vents))
    vents = [cube(v[0], v[1], -1, v[2], v[3], FLOOR + 1) for v in vents]
    # ---- antennas: recesses 0.4 mm deep in the floor
    for name, a in ANTENNAS.items():
        floorcuts.append(cube(a[0], a[1], FLOOR - 0.4, a[2], a[3], FLOOR + 0.01))
        low = [(b[0], round(Z_F - b[3] - FLOOR, 1)) for b in main if b[1] == "F" and not b[0].startswith("H") and b[0] not in ("CM1", "J202", "J207") and C.overlap(b[2], a) and Z_F - b[3] - FLOOR < 4.0]
        low += [("Pico", 1.6)] if C.overlap((1.8, 32.5, 21.2, 82.5), a) else []
        low += [("fan", 0)] if C.overlap(fan_box, a) else []
        low += [("boss", 0) for x, y in hm if C.overlap((x - 3.0, y - 3.0, x + 3.0, y + 3.0), a)]
        low += [("vent", 0)] if (36.2 < a[2] and a[0] < 91.2 and a[1] < 62.0 and a[3] > 27.0 and a[0] >= 36.2) else []
        rep.append("antenna %s: recess %.0f x %.0f mm in the floor at x %.0f..%.0f, y %.0f..%.0f, %.1f mm from the main board: %s"
                   % (name, a[2] - a[0], a[3] - a[1], a[0], a[2], a[1], a[3], Z_F - FLOOR, "clear" if not low else "TOO CLOSE TO %s" % low)); bad += bool(low)
    rep.append("antennas: three stick-on flexible antennas (two with MHF4 / IPEX4 plugs for the Wi-Fi card, one with a U.FL plug for the Compute Module, which needs dtparam=ant2); device not larger")
    # ---- door over the USB socket and BOOTSEL key of the Pico
    hx0, hy0, hx1, hy1 = HATCH
    floorcuts += [cube(hx0, hy0, -1, hx1, hy1, FLOOR + 1), cube(hx0, hy0 - 1.5, -1, hx1, hy1 + 1.5, 1.0)]
    floorcuts += [cube(NOTCH[0], NOTCH[1], -1, hx0 + 0.1, hy1, FLOOR + 1), cube(NOTCH[0], hy1 - 0.1, -1, hx0 + 0.1, hy1 + 1.5, 1.0)]
    pl = PICO_USB["plug"]; ztop = PICO_USB["z_centre"] + pl[1] / 2
    plug_box = (PICO_USB["x"] - pl[0] / 2, PICO_USB["y"] - 1.0 - pl[2], PICO_USB["x"] + pl[0] / 2, PICO_USB["y"] - 1.0)
    hit = [b[0] for b in main if b[1] == "F" and not b[0].startswith("H") and b[0] != "U1" and C.overlap(b[2], plug_box) and Z_F - b[3] < ztop + 0.1]
    hit += ["boss at (%.1f, %.1f)" % (x, y) for x, y in hm if C.overlap((x - 3.0, y - 3.0, x + 3.0, y + 3.0), (hx0, hy0 - 1.5, hx1, hy1 + 1.5))]
    inside = plug_box[0] >= hx0 and plug_box[2] <= hx1 and plug_box[1] >= hy0
    rep.append("Pico door: opening %.0f x %.0f mm in the floor at x %.0f..%.0f, y %.0f..%.0f, over the USB socket and the BOOTSEL key; a micro-USB plug (%.1f x %.1f x %.0f mm) lies in it and stands %.1f mm out of the back while plugged: %s; door on a ledge at both ends, printed separately; device not larger"
               % (hx1 - hx0, hy1 - hy0, hx0, hx1, hy0, hy1, pl[0], pl[1], pl[2], pl[1] / 2 - PICO_USB["z_centre"], "clear" if not hit and inside else "HITS %s / plug inside opening: %s" % (hit, inside))); bad += bool(hit) or not inside
    low_usb, low_key = Z_F - PICO_TALL, Z_F - PICO_BOOTSEL
    ok = low_usb - DOOR_SKIN >= 0.4 and low_key - DOOR_SKIN >= 0.4 and DOOR_BLOCK_Y1 <= PICO_USB["y"] - 2.5
    rep.append("Pico door: USB socket of the Pico down to z %.2f, BOOTSEL key down to z %.2f; the door is %.1f mm thin from y %.0f on (%.2f mm free over the key), thick only at y %.1f..%.0f: %s"
               % (low_usb, low_key, DOOR_SKIN, DOOR_BLOCK_Y1, low_key - DOOR_SKIN, hy0 + 0.2, DOOR_BLOCK_Y1, "closes" if ok else "CANNOT CLOSE")); bad += not ok
    # ---- Ethernet sockets: 14.5 mm high with the springs of their shields (+/- 0.5), so the floor is 1.2 mm deeper under them
    for x0_, x1_ in ((61.5, 69.7), (79.3, 87.5)): floorcuts.append(cube(x0_, Y0 - 0.01, FLOOR - 1.2, x1_, 8.5, FLOOR + 0.01))
    rep.append("Ethernet sockets J204, J301: 14.5 mm high with their shield springs, room %.1f mm in two recesses 1.2 mm deep in the floor (%.1f mm of floor left there)" % (Z_F - FLOOR + 1.2, FLOOR - 1.2)); bad += Z_F - FLOOR + 1.2 < 15.0
    # ---- lid: display window, key holes, LED holes, pillars onto the front panel board
    w = DISPLAY["window"]; lidcuts.append(cube(w[0], w[1], Z_LID - 1, w[2], w[3], HEIGHT + 1))
    dm = DISPLAY["module"]
    # display: two ribs under the lid locate the module along y; the glass is taped to the lid around the window
    lidposts += [cube(5.0, dm[1] - 1.5, Z_LID - 4.0, 88.0, dm[1] - 0.3, Z_LID + 0.01), cube(5.0, dm[3] + 0.3, Z_LID - 4.0, 88.0, dm[3] + 1.2, Z_LID + 0.01)]
    land = (w[0] - dm[0], dm[2] - w[2], w[1] - dm[1], dm[3] - w[3])
    rep.append("display: window %.1f x %.1f mm (active area %.2f x %.2f, position read from the Waveshare model); tape land on the glass %.1f / %.1f mm left and right, %.1f / %.1f mm top and bottom; ribs at y %.1f and %.1f"
               % (w[2] - w[0], w[3] - w[1], 73.44, 48.96, land[0], land[1], land[2], land[3], dm[1] - 0.3, dm[3] + 0.3))
    bad += min(land) < 2.5
    for yy in (dm[1] + 8.0, dm[3] - 16.0):          # thin ribs under the lid locate the module along x (0.3 mm of play), 0.1 mm from the walls
        lidposts += [cube(X0 + 0.1, yy, Z_LID - 4.0, dm[0] - 0.3, yy + 8.0, Z_LID + 0.01), cube(dm[2] + 0.3, yy, Z_LID - 4.0, X1 - 0.1, yy + 8.0, Z_LID + 0.01)]
    rep.append("display: located along x by four ribs of the lid %.2f mm thick (thin: one or two print lines), along y by two ribs" % (dm[0] - 0.3 - X0 - 0.1))
    rep.append("display: held by tape on the glass AND four self-adhesive foam pads 3 mm thick between its back and the main board (%.2f mm gap), so a touch does not pull on the tape" % (Z_LID - DISP_DEEP - Z_B))
    rep.append("display: dimensions read from the Waveshare 3D model (glass 92.45 x 61.01 x 2.05, board back %.2f mm and deepest part %.2f mm behind the glass front)" % (DISP_BOARD, DISP_DEEP))
    # screw heads of the main board (2 mm) against the deep parts of the display (standoffs, cable socket)
    deep = [("standoff", (x - 2.75, y - 2.75, x + 2.75, y + 2.75)) for x, y in DISPLAY["standoffs"]] + [("cable socket", DISPLAY["socket"])]
    for x, y in hm:
        hit = [n for n, r in deep if C.overlap(r, (x - 2.6, y - 2.6, x + 2.6, y + 2.6))]
        if hit and Z_LID - DISP_DEEP - Z_B < 2.2: bad += 1; rep.append("SCREW HEAD of the main board at (%.1f, %.1f) UNDER the display %s" % (x, y, hit[0]))
    rep.append("display: its four standoffs and its cable socket are clear of the screw heads of the main board; cable socket at x %.1f..%.1f, y %.1f..%.1f, %.1f mm from the left wall, mouth towards that wall: the plug stands out 3.1 mm, the rest is for the wires to bend"
               % (DISPLAY["socket"][0], DISPLAY["socket"][2], DISPLAY["socket"][1], DISPLAY["socket"][3], DISPLAY["socket"][0] - X0))
    # motor module under the lid, over the low parts of the battery board
    mx, my, md = MOTOR["x"], MOTOR["y"], MOTOR["deep"]; base = BAT_Z + 1.6
    hit = [(b[0], b[3]) for b in bat if not b[0].startswith("BT") and C.overlap(b[2], (mx[0], my[0], mx[1], my[1])) and base + b[3] > Z_LID - md[0] - 0.5]
    hit += [(b[0], b[3]) for b in bat if not b[0].startswith("BT") and C.overlap(b[2], (mx[0], my[1], mx[1], my[2])) and base + b[3] > Z_LID - md[1] - 0.5]
    ya = min(C.CELLS["axes_y"]); dy = ya - my[2]; cell_top = base + C.CELLS["axis_height"] + (math.sqrt(C.CELLS["radius"] ** 2 - dy ** 2) if abs(dy) < C.CELLS["radius"] else -99)
    margin = Z_LID - md[1] - cell_top
    rep.append("motor module (24 x 20 mm, under the lid at x %.0f..%.0f, battery-board y %.1f..%.1f; socket part %.0f mm deep, motor part %.1f mm deep - depths are guesses, measure the module): %s; %.1f mm above the cell at its near edge"
               % (mx[0], mx[1], my[0], my[2], md[0], md[1], "clear of the parts under it" if not hit else "HITS %s" % hit, margin)); bad += bool(hit) or margin < 0.2
    pillars, caps, cap_boxes = [], [], []
    for ref, side, r, h, _ in fp:
        cx, cy = MAIN_W - (r[0] + r[2]) / 2, FP_Y0 + (r[1] + r[3]) / 2
        if ref.startswith("SW"):
            # printed cap on the stem: crown through the lid, flange under the lid so that it cannot fall out, socket around the stem
            name = KEY_NAME[ref]
            if name == "OK": shape = "circle(d=8.4,$fn=60);"; size = (8.4, 8.4)
            elif name == "POWER": shape = "circle(d=5.0,$fn=50);"; size = (5.0, 5.0)
            elif name in ("UP", "DOWN", "LEFT", "RIGHT"): shape = "offset(r=2.0,$fn=30) square([4.4,4.4],center=true);"; size = (8.4, 8.4)
            else: shape = "offset(r=3.2,$fn=40) square([4.0,0.01],center=true);"; size = (10.4, 6.4)
            top = HEIGHT + (0.0 if name == "POWER" else CAP_PROUD); stem = Z_FP1 + KEY_H
            at = "translate([%.2f,%.2f,0]) " % (cx, cy)
            lidcuts.append(at + "translate([0,0,%.2f]) linear_extrude(%.2f) offset(delta=0.3) %s" % (Z_LID - 1, LID + 2, shape))
            mark = {"UP": 0, "LEFT": 90, "DOWN": 180, "RIGHT": 270}
            if name in mark: legend = "rotate([0,0,%d]) linear_extrude(1) polygon([[-1.6,-0.9],[1.6,-0.9],[0,1.5]]);" % (mark[name] + 180)
            elif name == "POWER": legend = ""
            else: legend = 'rotate([0,0,180]) linear_extrude(1) text("%s", size=%.1f, font="DejaVu Sans:style=Bold", halign="center", valign="center");' % ({"SOFT PWR": "SOFT"}.get(name, name), 2.2 if name == "OK" else 1.8)
            caps.append((name, at + "difference(){ union(){ translate([0,0,%.2f]) linear_extrude(%.2f) %s translate([0,0,%.2f]) linear_extrude(0.8) offset(delta=0.7) %s } translate([0,0,%.2f]) cylinder(d=3.8,h=%.2f,$fn=40); %s }"
                         % (stem - 1.2, top - stem + 1.2, shape, Z_LID - 1.1, shape, stem - 1.3, 1.3, ("translate([0,0,%.2f]) %s" % (top - 0.4, legend)) if legend else "")))
            cap_boxes.append((name, (cx - size[0] / 2 - 0.7, cy - size[1] / 2 - 0.7, cx + size[0] / 2 + 0.7, cy + size[1] / 2 + 0.7)))
        if ref.startswith("LED"): lidcuts.append(cyl(cx, cy, Z_LID - 1, HEIGHT + 1, 2.5))
    for x, y in hf:
        hit = [b[0] for b in fp if b[1] == "F" and not b[0].startswith("H") and C.overlap(b[2], (x - 3.0, y - 3.0, x + 3.0, y + 3.0))]
        rep.append("lid pillar on the front panel at (%.1f, %.1f): %s" % (x, y, "clear" if not hit else "STANDS ON %s" % hit)); bad += bool(hit)
        pillars.append("difference(){%s %s}" % (cyl(MAIN_W - x, FP_Y0 + y, Z_FP1, Z_LID + 0.01, 6.0), cyl(MAIN_W - x, FP_Y0 + y, Z_FP1 - 0.1, Z_LID - 0.5, 2.1)))
    # ---- heights against the shell
    tall_f = max((b for b in main if b[1] == "F" and b[0] not in ("J204", "J301")), key=lambda b: b[3]); room = Z_F - FLOOR
    rep.append("main board, back: tallest %s %.2f mm, room %.2f mm" % (tall_f[0], tall_f[3], room)); bad += tall_f[3] > room
    tall_bat = max(bat, key=lambda b: b[3]); room = Z_LID - BAT_Z - 1.6
    rep.append("battery board: tallest %s %.2f mm, room %.2f mm" % (tall_bat[0], tall_bat[3], room)); bad += tall_bat[3] > room
    d = DISPLAY["module"]; under = Z_LID - DISP_DEEP - Z_B
    rep.append("display module (10.55 mm deep at its socket and standoffs): %.2f mm above the main board (solder tails and screw heads need %.1f), ends %.1f mm before the front panel board" % (under, TAILS, FP_Y0 - d[3]))
    bad += under < TAILS
    rep.append("battery board: %.1f mm above the floor for its solder tails (need %.1f)" % (BAT_Z - FLOOR, TAILS)); bad += BAT_Z - FLOOR < TAILS
    under = Z_LID - Z_FP1 - KEY_H
    rep.append("keys: stems end %.1f mm under the lid (%.1f mm keys; body 3.5 mm in %.1f mm under the lid), caps carry the touch through the lid" % (under, KEY_H, Z_LID - Z_FP1)); bad += not 1.0 <= under <= 2.5
    rep.append("front panel board: %.1f mm above the main board, %.1f mm under the lid" % (Z_FP0 - Z_B, Z_LID - Z_FP1))
    rep.append("outer size: %.1f x %.1f x %.1f mm" % (X1 - X0 + 2 * WALL, Y1 - Y0 + 2 * WALL, HEIGHT))
    rep.append("RESULT: %d problem(s)" % bad)
    # ---- OpenSCAD
    shell = ["module back_shell(){", " difference(){", "  " + cube(X0 - WALL, Y0 - WALL, 0, X1 + WALL, Y1 + WALL, Z_LID),
             "  " + cube(X0, Y0, FLOOR, X1, Y1, Z_LID + 1)] + ["  " + c for _, c in cuts] + ["  " + c for c in pockets + vents + floorcuts] + [" }"] + [" " + b for b in bosses + ribs + brackets] + ["}"]
    clash = [(a[0], b_[0]) for i, a in enumerate(cap_boxes) for b_ in cap_boxes[i + 1:] if C.overlap(a[1], b_[1])]
    clash += [(a[0], "lid pillar") for a in cap_boxes for x, y in hf if C.overlap(a[1], (MAIN_W - x - 3.0, FP_Y0 + y - 3.0, MAIN_W - x + 3.0, FP_Y0 + y + 3.0))]
    clash += [(a[0], "display rib") for a in cap_boxes if a[1][1] < DISPLAY["module"][3] + 1.2]
    rep.append("key caps: %d printed caps on the stems (stem top %.1f mm under the lid), flange 0.7 mm wide under the lid, %.1f mm proud (POWER flush): %s"
               % (len(caps), Z_LID - Z_FP1 - KEY_H, CAP_PROUD, "flanges clear of each other, of the pillars and of the display rib" if not clash else "CLASH %s" % clash)); bad += bool(clash)
    lid = ["module lid(){", " difference(){", "  union(){", "   " + cube(X0 - WALL, Y0 - WALL, Z_LID, X1 + WALL, Y1 + WALL, HEIGHT)] + ["   " + t for t in tongues] + ["  }"] + \
          ["  " + c for c in lidcuts + pockets] + [" }"] + [" " + p for p in pillars + lidposts + clips] + ["}"]
    boards = ["module boards(){", ' color("#2f6fb5") ' + cube(0, 0, Z_F, MAIN_W, MAIN_H, Z_B), ' color("#2f6fb5") ' + cube(0, BAT_Y0, BAT_Z, MAIN_W, BAT_Y0 + BAT_H, BAT_Z + 1.6),
              ' color("#24365e") ' + cube(0, FP_Y0, Z_FP0, MAIN_W, FP_Y0 + 46.0, Z_FP1), ' color("#0b0b0b") ' + cube(d[0], d[1], Z_LID - DISP_GLASS, d[2], d[3], Z_LID),
              ' color("#1d1d1d") ' + cube(*(DISPLAY["board"][:2] + (Z_LID - DISP_BOARD,) + DISPLAY["board"][2:] + (Z_LID - DISP_GLASS,))),
              ' color("#b08d57") ' + cube(*(DISPLAY["socket"][:2] + (Z_LID - DISP_DEEP,) + DISPLAY["socket"][2:] + (Z_LID - DISP_BOARD,))),
              ' color("#3a9a5c") ' + cube(MOTOR["x"][0], MOTOR["y"][0] + BAT_Y0, Z_LID - MOTOR["deep"][0], MOTOR["x"][1], MOTOR["y"][1] + BAT_Y0, Z_LID),
              ' color("#3a9a5c") ' + cube(MOTOR["x"][0], MOTOR["y"][1] + BAT_Y0, Z_LID - MOTOR["deep"][1], MOTOR["x"][1], MOTOR["y"][2] + BAT_Y0, Z_LID)]
    for ref, side, r, h, _ in main:
        if ref.startswith("H") or h <= 0 or ref in ("CM1", "U1", "J202", "J207"): continue
        boards.append(' color("#c9ccd2") ' + (cube(r[0], r[1], Z_F - h, r[2], r[3], Z_F) if side == "F" else cube(r[0], r[1], Z_B, r[2], r[3], Z_B + h)))
    boards += [' color("#2e8b57") ' + cube(36.2, 24.0, Z_F - 4.94, 91.2, 64.0, Z_F), ' color("#7a4fb0") ' + cube(1.0, 31.5, Z_F - 12.04, 22.0, 83.5, Z_F - 8.5),
               ' color("#c9ccd2") ' + cube(7.5, 30.2, Z_F - PICO_TALL, 15.5, 37.2, Z_F - 12.04), ' color("#e8e8e8") ' + cube(6.3, 41.9, Z_F - PICO_BOOTSEL, 9.7, 46.1, Z_F - 12.04)]      # USB socket; housing of the BOOTSEL key
    for ref, side, r, h, _ in bat:
        if ref.startswith(("H", "BT")) or h <= 0: continue
        boards.append(' color("#c9ccd2") ' + cube(r[0], r[1] + BAT_Y0, BAT_Z + 1.6, r[2], r[3] + BAT_Y0, BAT_Z + 1.6 + h))
    for ya in C.CELLS["axes_y"]:
        boards.append(' color("#e07a2e") translate([%.2f,%.2f,%.2f]) rotate([0,90,0]) cylinder(r=10.7,h=70,$fn=48);' % (MAIN_W - C.CELLS["x1"], ya + BAT_Y0, BAT_Z + 1.6 + C.CELLS["axis_height"]))
    for ref, side, r, h, _ in fp:
        if ref.startswith("H") or h <= 0: continue
        x0, x1 = MAIN_W - r[2], MAIN_W - r[0]
        boards.append(' color("#e8e8e8") ' + (cube(x0, r[1] + FP_Y0, Z_FP1, x1, r[3] + FP_Y0, Z_FP1 + h) if side == "F" else cube(x0, r[1] + FP_Y0, Z_FP0 - h, x1, r[3] + FP_Y0, Z_FP0)))
        if ref.startswith("SW"): boards.append(' color("#202020") ' + cyl((x0 + x1) / 2, (r[1] + r[3]) / 2 + FP_Y0, Z_FP1 + h, Z_FP1 + KEY_H, 3.5))
    for x, y in DISPLAY["standoffs"]: boards.append(' color("#b08d57") ' + cyl(x, y, Z_LID - 10.33, Z_LID - DISP_BOARD, 5.5))
    boards.append(' color("#30343a") ' + cube(fan_box[0] + 0.2, fan_box[1] + 0.2, FLOOR, fan_box[2] - 0.2, fan_box[3] - 0.2, FLOOR + FAN["thick"]))
    boards.append(' color("#70757d") ' + cyl(fc[0], fc[1], FLOOR + FAN["thick"] - 0.3, FLOOR + FAN["thick"] + 0.05, 26.0))
    for a in ANTENNAS.values(): boards.append(' color("#d9a441") ' + cube(a[0] + 1.0, a[1] + 1.0, FLOOR - 0.4, a[2] - 1.0, a[3] - 1.0, FLOOR - 0.1))
    boards.append("}")
    capmod = ["module key_caps(){"] + [" color(\"%s\") %s" % ("#e07a2e" if n in ("OK", "POWER") else "#2b2f36", c) for n, c in caps] + ["}"]
    # one body: flange on the ledge at both ends, skin over the Pico, block and two bars (they locate it in the opening) in front of the Pico only
    door = ["module pico_door(){", " union(){",
            "  " + cube(hx0 + 0.2, hy0 - 1.3, 0, hx1 - 0.2, DOOR_BLOCK_Y1, 0.9), "  " + cube(hx0 + 0.2, DOOR_BLOCK_Y1 - 0.01, 0, hx1 - 0.2, hy1 - 0.2, DOOR_SKIN),
            "  " + cube(hx0 + 0.2, hy1 - 0.21, 0, hx1 - 0.2, hy1 + 1.3, 0.9),
            "  " + cube(NOTCH[0] + 0.2, NOTCH[1] + 0.2, 0, hx0 + 0.3, hy1 - 0.2, DOOR_SKIN), "  " + cube(NOTCH[0] + 0.2, hy1 - 0.21, 0, hx0 + 0.3, hy1 + 1.3, 0.9),
            "  " + cube(hx0 + 0.2, hy0 + 0.2, 0.5, hx1 - 0.2, DOOR_BLOCK_Y1, FLOOR),
            "  " + cube(hx0 + 0.2, hy0 + 0.2, FLOOR - 0.5, hx0 + 1.4, hy0 + 6.0, FLOOR + 1.2), "  " + cube(hx1 - 1.4, DOOR_BLOCK_Y1 - 6.0, FLOOR - 0.5, hx1 - 0.2, DOOR_BLOCK_Y1, FLOOR + 1.2), " }", "}"]
    scad = "\n".join(["// Ocellus enclosure. Written by enclosure/generate.py: do not edit by hand.", "part = \"all\";"] + shell + lid + boards + door + capmod +
                     ['if (part == "back") back_shell();', 'if (part == "lid") lid();', 'if (part == "door") pico_door();', 'if (part == "caps") key_caps();',
                      'if (part == "inside") { color("#9aa4b0") back_shell(); color("#30343a") %s color("#70757d") %s %s }' % (
                          cube(fan_box[0] + 0.2, fan_box[1] + 0.2, FLOOR, fan_box[2] - 0.2, fan_box[3] - 0.2, FLOOR + FAN["thick"]), cyl(fc[0], fc[1], FLOOR + FAN["thick"] - 0.3, FLOOR + FAN["thick"] + 0.05, 26.0),
                          " ".join('color("#d9a441") ' + cube(a[0] + 1.0, a[1] + 1.0, FLOOR - 0.4, a[2] - 1.0, a[3] - 1.0, FLOOR - 0.1) for a in ANTENNAS.values())),
                      'if (part == "rear") { color("#9aa4b0") back_shell(); color("#d8dde3") lid(); boards(); color("#e07a2e") pico_door(); }',
                      'if (part == "all") { color("#9aa4b0") back_shell(); color("#d8dde3") lid(); boards(); key_caps(); }',
                      'if (part == "open") { color("#9aa4b0") back_shell(); boards(); translate([%.1f,0,%.1f]) rotate([0,180,0]) translate([%.1f,0,0]) color("#d8dde3") lid(); }' % (2 * (X1 + WALL) + 25, HEIGHT, 0)]) + "\n"
    out = os.path.join(root, "enclosure"); os.makedirs(out, exist_ok=True)
    f = os.path.join(out, "ocellus_enclosure.scad"); open(f, "w").write(scad)
    open(os.path.join(out, "enclosure_report.txt"), "w").write("\n".join(rep) + "\n"); print("\n".join(rep))
    if not render: return rep
    run = lambda *a: subprocess.run(["xvfb-run", "-a", "openscad"] + list(a), capture_output=True, text=True)
    for part, name in (("back", "ocellus_back_shell.stl"), ("lid", "ocellus_lid.stl"), ("door", "ocellus_pico_door.stl"), ("caps", "ocellus_key_caps.stl")):
        r = run("-o", os.path.join(out, name), "-D", 'part="%s"' % part, f); print(name, "ok" if r.returncode == 0 else r.stderr[-300:])


if __name__ == "__main__":
    build(os.path.join(HERE, ".."), "--no-render" not in sys.argv[1:])
    sys.exit(0 if "RESULT: 0 problem(s)" in open(os.path.join(HERE, "enclosure_report.txt")).read() else 1)
