"""Beginner perfboard layout for the RadarGun: one place per part, checked against the circuit.

Run from the repo root:  python docs/layout/make_layout.py
Writes docs/layout/layout_front.svg (parts side) and docs/layout/layout_back.svg (solder side,
mirrored, as you see it when you flip the board over). Exits with an error if any connection
disagrees with the circuit in README.md.

Grid: 18 holes across (columns 1-18, left to right with the parts facing you) and 24 holes
along (rows 1-24, row 1 at the USB end). Columns 1 and 18 stay empty: the case rests on them.
"""
import sys
from collections import defaultdict

COLS, ROWS = 18, 24

# ---------------------------------------------------------------- Teensy and op-amp socket
TEENSY_L = ["GND", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12"]          # column 6
TEENSY_R = ["VIN", "GND", "3.3V", "23", "22", "21", "20", "19", "18", "17", "16", "15", "A0", "13"]  # column 12
T_COL_L, T_COL_R = 6, 12
U1 = {1: (8, 21), 2: (8, 22), 3: (8, 23), 4: (8, 24), 8: (11, 21), 7: (11, 22), 6: (11, 23), 5: (11, 24)}

def tpin(name, side):
    col, names = (T_COL_L, TEENSY_L) if side == "L" else (T_COL_R, TEENSY_R)
    return (col, names.index(name) + 1)

# ---------------------------------------------------------------- parts: id -> (value, kind, leads)
# kind: r_flat, r_stand, cap, ecap (+ lead first), ecap_lay, smd, to92, trim, socket
PARTS = {
    "U2":    ("3.3 V regulator", "to92", [(3, 3), (4, 3), (5, 3)]),   # GND, VIN, VOUT
    "FB2":   ("ferrite bead", "smd", [(5, 4), (5, 5)]),
    "C7":    ("100 nF", "cap", [(2, 6), (4, 6)]),
    "C8":    ("10 µF", "ecap", [(4, 8), (3, 8)]),
    "R7":    ("10 kΩ", "r_flat", [(4, 9), (4, 13)]),
    "R8":    ("10 kΩ", "r_flat", [(3, 9), (3, 13)]),
    "C6":    ("10 µF", "ecap", [(3, 14), (2, 14)]),
    "R3":    ("100 kΩ", "r_stand", [(7, 20), (7, 21)]),
    "Cf1":   ("120 pF C0G", "cap", [(6, 20), (6, 21)]),
    "R2":    ("1 kΩ", "r_stand", [(5, 21), (4, 21)]),
    "C2":    ("330 nF", "cap", [(4, 22), (2, 22)]),
    "R1":    ("100 kΩ", "r_stand", [(5, 23), (5, 22)]),
    "C1":    ("1 µF", "cap", [(4, 23), (3, 23)]),
    "Cf2":   ("120 pF C0G", "cap", [(12, 22), (12, 23)]),
    "R5":    ("10 kΩ", "r_stand", [(13, 23), (14, 23)]),
    "RV1":   ("100 kΩ trimmer", "trim", [(16, 23), (15, 22), (16, 21)]),  # end, wiper, end (unused)
    "R4":    ("1 kΩ", "r_stand", [(13, 24), (14, 24)]),
    "C3":    ("330 nF", "cap", [(15, 24), (17, 24)]),
    "C9":    ("10 µF", "ecap", [(12, 17), (12, 16)]),
    "C10":   ("100 nF", "cap", [(12, 20), (14, 20)]),
    "FB1":   ("ferrite bead", "smd", [(14, 16), (15, 16)]),
    "C11":   ("100 µF", "ecap_lay", [(16, 17), (17, 17)]),
    "C12":   ("100 nF", "cap", [(16, 18), (17, 18)]),
    "R6":    ("1 kΩ", "r_stand", [(13, 13), (13, 12)]),
    "C5":    ("10 nF C0G", "cap", [(14, 13), (14, 15)]),
}

# Wire pads where the radar module's wires land.
PADS = {"radar IF": (3, 23), "radar GND": (3, 24), "radar VCC": (15, 17)}

# ---------------------------------------------------------------- back-side bare-wire runs
# Each run is a list of holes joined in order with bare wire (or a solder bridge between neighbours).
def line(a, b):
    (c1, r1), (c2, r2) = a, b
    if c1 == c2:
        s = 1 if r2 >= r1 else -1
        return [(c1, r) for r in range(r1, r2 + s, s)]
    s = 1 if c2 >= c1 else -1
    return [(c, r1) for c in range(c1, c2 + s, s)]

RUNS = {
    # Ground: Teensy GND -> row 1 -> column 2 -> row 15 -> column 17, plus short spurs. One tree.
    "GND": [line((6, 1), (2, 1)), line((2, 1), (2, 24)), line((2, 15), (17, 15)), line((17, 15), (17, 24)),
            line((2, 24), (8, 24)), [(3, 3), (2, 3)], [(3, 8), (2, 8)], [(3, 9), (2, 9)],
            line((14, 20), (17, 20)), [(12, 15), (12, 16)]],
    "VIN": [[(12, 1), (13, 1)], [(4, 2), (4, 3)]],
    "VOUT": [[(5, 3), (5, 4)]],
    "AVCC": [[(5, 5), (4, 5)], line((4, 5), (4, 9)), line((12, 17), (12, 21)), [(12, 21), (11, 21)]],
    "VREF": [[(3, 13), (4, 13)], [(3, 13), (3, 14)]],
    "5V": [[(15, 16), (16, 16)], line((16, 16), (16, 18)), [(15, 16), (15, 17)]],
    "P1": [line((8, 21), (8, 20)), line((8, 20), (6, 20))],
    "P2": [[(8, 22), (7, 22)], [(7, 22), (7, 21)], line((7, 21), (5, 21))],
    "N2": [[(4, 21), (4, 22)]],
    "P3": [line((8, 23), (4, 23))],
    "P7": [line((11, 22), (15, 22))],
    "P6": [line((11, 23), (13, 23)), [(13, 23), (13, 24)]],
    "N5": [line((14, 23), (16, 23))],
    "N4": [[(14, 24), (15, 24)]],
    "P5": [[(11, 24), (12, 24)]],
    "A0": [line((12, 13), (14, 13))],
}

# Insulated wires on the back (they may cross bare runs).
WIRES = {
    "W1": ("VIN to the regulator", tpin("VIN", "R"), (4, 2)),
    "W2": ("VIN to FB1 (radar power)", (13, 1), (14, 16)),
    "W3": ("3.3 V analog (AVCC) to the op-amp", (4, 7), (12, 18)),
    "W4": ("VREF to R1", (4, 13), (5, 22)),
    "W5": ("Stage 1 out (pin 1) to stage 2 in (pin 5)", (8, 20), (12, 24)),
    "W6": ("Stage 2 out (pin 7) to R6", (13, 22), (13, 12)),
}

# ---------------------------------------------------------------- the circuit (from README.md)
T = lambda n, s: ("T." + n + s, tpin(n, s))
EXPECT = {
    "GND":  [tpin("GND", "L"), (3, 3), (2, 6), (3, 8), (3, 9), (2, 14), (2, 22), U1[4], (17, 24),
             (12, 16), (14, 20), (17, 17), (17, 18), (14, 15), PADS["radar GND"]],
    "VIN":  [tpin("VIN", "R"), (4, 3), (14, 16)],
    "VOUT": [(5, 3), (5, 4)],
    "AVCC": [(5, 5), (4, 6), (4, 8), (4, 9), (12, 17), (12, 20), U1[8]],
    "VREF": [(4, 13), (3, 13), (3, 14), (5, 22)],
    "5V":   [(15, 16), (16, 17), (16, 18), PADS["radar VCC"]],
    "IF":   [(3, 23)],
    "P3":   [U1[3], (5, 23), (4, 23)],           # +IN A: C1, R1
    "P2":   [U1[2], (7, 21), (6, 21), (5, 21)],  # -IN A: R3, Cf1, R2
    "N2":   [(4, 21), (4, 22)],                  # R2 - C2
    "P1":   [U1[1], (7, 20), (6, 20), U1[5]],    # OUT A: R3, Cf1, -> +IN B
    "P6":   [U1[6], (12, 23), (13, 23), (13, 24)],  # -IN B: Cf2, R5, R4
    "N5":   [(14, 23), (16, 23)],                # R5 - RV1 end
    "N4":   [(14, 24), (15, 24)],                # R4 - C3
    "P7":   [U1[7], (12, 22), (15, 22), (13, 12)],  # OUT B: Cf2, RV1 wiper, R6
    "A0":   [tpin("A0", "R"), (13, 13), (14, 13)],  # R6 - C5 - Teensy A0
}
# Part pairs that must sit between particular nets (checks every part is in the right place).
PART_NETS = {
    "U2": ["GND", "VIN", "VOUT"], "FB2": ["VOUT", "AVCC"], "C7": ["GND", "AVCC"], "C8": ["AVCC", "GND"],
    "R7": ["AVCC", "VREF"], "R8": ["GND", "VREF"], "C6": ["VREF", "GND"],
    "R3": ["P1", "P2"], "Cf1": ["P1", "P2"], "R2": ["P2", "N2"], "C2": ["N2", "GND"],
    "R1": ["P3", "VREF"], "C1": ["P3", "IF"], "Cf2": ["P7", "P6"], "R5": ["P6", "N5"],
    "RV1": ["N5", "P7", None], "R4": ["P6", "N4"], "C3": ["N4", "GND"], "C9": ["AVCC", "GND"],
    "C10": ["AVCC", "GND"], "FB1": ["VIN", "5V"], "C11": ["5V", "GND"], "C12": ["5V", "GND"],
    "R6": ["A0", "P7"], "C5": ["A0", "GND"],
}
LABEL_DX = {"Cf1": -30, "Cf2": -12, "FB2": -80}
LABEL_DY = {"Cf1": -42, "Cf2": -44}
TALL = {"cap", "ecap", "r_stand", "trim", "to92"}
BUTTON_SPOTS = [(5, 18), (14, 18)]   # 45.6 mm from the USB end, 11 mm either side of centre


def check():
    errs = []
    parent = {}
    def find(h):
        parent.setdefault(h, h)
        while parent[h] != h:
            parent[h] = parent[parent[h]]
            h = parent[h]
        return h
    def union(a, b):
        parent[find(a)] = find(b)

    used = {}
    fixed = {tpin(n, "L") for n in TEENSY_L} | {tpin(n, "R") for n in TEENSY_R} | set(U1.values())
    for h in fixed:
        used[h] = "socket"
    for pid, (_, kind, leads) in PARTS.items():
        for h in leads:
            if h in used:
                errs.append(f"{pid} lead {h} already used by {used[h]}")
            used[h] = pid
            c, r = h
            if not (2 <= c <= 17 and 1 <= r <= ROWS):
                errs.append(f"{pid} lead {h} off the usable board")
        if kind in TALL:
            for h in leads:
                for s in BUTTON_SPOTS:
                    if ((h[0] - s[0]) ** 2 + (h[1] - s[1]) ** 2) ** 0.5 * 2.54 <= 5.0:
                        errs.append(f"{pid} is tall but within 5 mm of the button at {s}")
    run_net = {}
    for net, runs in RUNS.items():
        for run in runs:
            for a, b in zip(run, run[1:]):
                if abs(a[0] - b[0]) + abs(a[1] - b[1]) != 1:
                    errs.append(f"{net}: run step {a}->{b} is not between neighbouring holes")
                union(a, b)
            for h in run:
                if h in run_net and run_net[h] != net:
                    errs.append(f"hole {h} is in runs for both {run_net[h]} and {net}")
                run_net[h] = net
                if h[0] in (1, 18):
                    errs.append(f"{net}: run touches the edge column at {h}")
    for _, (_, a, b) in WIRES.items():
        union(a, b)
    groups = {}
    for net, holes in EXPECT.items():
        roots = {find(h) for h in holes}
        if len(roots) != 1:
            errs.append(f"net {net} is split into {len(roots)} pieces")
        groups[net] = find(holes[0])
    seen = defaultdict(list)
    for net, g in groups.items():
        seen[g].append(net)
    for g, nets in seen.items():
        if len(nets) > 1:
            errs.append(f"nets {nets} are shorted together")
    for pid, nets in PART_NETS.items():
        for h, net in zip(PARTS[pid][2], nets):
            if net is None:
                for n2, g in groups.items():
                    if find(h) == g:
                        errs.append(f"{pid} unused lead {h} touches {n2}")
            elif find(h) != groups[net]:
                errs.append(f"{pid} lead {h} should be on {net}")
    return errs


# ---------------------------------------------------------------- drawing
P = 30           # px between holes
M = 70           # margin
W = M * 2 + (COLS - 1) * P
H = M * 2 + (ROWS - 1) * P + 40

COLOR = {"r": "#c8a165", "cap": "#e0b040", "ecap": "#3f6fb5", "smd": "#555", "to92": "#222",
         "trim": "#3a7bd5", "wire": ["#d33", "#e67e22", "#8e44ad", "#16a085", "#c0392b", "#2c3e50"]}
NET_COLOR = {"GND": "#222"}


def xy(h, mirror):
    c, r = h
    if mirror:
        c = COLS + 1 - c
    return M + (c - 1) * P, M + 20 + (r - 1) * P


def svg(mirror):
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
         'font-family="Segoe UI, Arial, sans-serif">',
         f'<rect width="{W}" height="{H}" fill="white"/>']
    title = "SOLDER SIDE (flipped over, left-right mirrored)" if mirror else "PARTS SIDE (top)"
    o.append(f'<text x="{W/2}" y="24" text-anchor="middle" font-size="18" font-weight="bold">{title}</text>')
    x0, y0 = xy((1, 1), False)
    o.append(f'<rect x="{x0-22}" y="{y0-22}" width="{(COLS-1)*P+44}" height="{(ROWS-1)*P+44}" rx="6" '
             f'fill="{"#e9dcc0" if mirror else "#2f7d4a"}" stroke="#333"/>')
    o.append(f'<text x="{W/2}" y="{y0-44}" text-anchor="middle" font-size="12">USB END (bottom of the gun)</text>')
    o.append(f'<text x="{W/2}" y="{xy((1, ROWS), False)[1]+40}" text-anchor="middle" font-size="12">'
             'RADAR END (top of the gun)</text>')
    # column / row numbers
    for c in range(1, COLS + 1):
        x, _ = xy((c, 1), mirror)
        o.append(f'<text x="{x}" y="{y0-27}" text-anchor="middle" font-size="9" fill="#666">{c}</text>')
    for r in range(1, ROWS + 1):
        _, y = xy((1, r), False)
        o.append(f'<text x="{x0-30}" y="{y+3}" text-anchor="end" font-size="9" fill="#666">{r}</text>')
    # holes
    for c in range(1, COLS + 1):
        for r in range(1, ROWS + 1):
            x, y = xy((c, r), mirror)
            o.append(f'<circle cx="{x}" cy="{y}" r="4.5" fill="#c9a24a" stroke="#8a6d2a" stroke-width="0.8"/>'
                     f'<circle cx="{x}" cy="{y}" r="1.8" fill="#333"/>')
    # button and edge keep-outs (top only)
    if not mirror:
        for s in BUTTON_SPOTS:
            x, y = xy(s, mirror)
            o.append(f'<circle cx="{x}" cy="{y}" r="{P*2}" fill="#ffffff" fill-opacity="0.18" stroke="white" '
                     f'stroke-dasharray="4 3"/><text x="{x}" y="{y+4}" text-anchor="middle" font-size="9" '
                     'fill="white">button above: flat parts only</text>')
    # Teensy + socket outlines
    (tx1, ty1), (tx2, ty2) = xy((T_COL_L, 1), mirror), xy((T_COL_R, 14), mirror)
    lx, rx = min(tx1, tx2), max(tx1, tx2)
    o.append(f'<rect x="{lx-12}" y="{ty1-20}" width="{rx-lx+24}" height="{ty2-ty1+34}" rx="4" '
             f'fill="{"none" if mirror else "#1d5fa8"}" fill-opacity="0.85" stroke="#1d5fa8" stroke-width="2" '
             f'stroke-dasharray="{"6 4" if mirror else "0"}"/>')
    o.append(f'<text x="{(lx+rx)/2}" y="{(ty1+ty2)/2}" text-anchor="middle" font-size="16" '
             f'fill="{"#1d5fa8" if mirror else "white"}" font-weight="bold">TEENSY 4.0</text>')
    o.append(f'<text x="{(lx+rx)/2}" y="{(ty1+ty2)/2+18}" text-anchor="middle" font-size="10" '
             f'fill="{"#1d5fa8" if mirror else "white"}">in sockets, USB at this end</text>')
    for side, names in (("L", TEENSY_L), ("R", TEENSY_R)):
        for n in names:
            x, y = xy(tpin(n, side), mirror)
            o.append(f'<rect x="{x-5}" y="{y-5}" width="10" height="10" fill="#111"/>')
            on_left = (x < W / 2)
            o.append(f'<text x="{x + (9 if on_left else -9)}" y="{y+3}" font-size="8" '
                     f'text-anchor="{"start" if on_left else "end"}" fill="{"#fff" if not mirror else "#1d5fa8"}" '
                     f'font-weight="bold">{n}</text>' if n in ("GND", "VIN", "3.3V", "2", "3", "18", "19", "A0") else "")
    # op-amp socket
    (sx1, sy1), (sx2, sy2) = xy((8, 21), mirror), xy((11, 24), mirror)
    lx, rx = min(sx1, sx2), max(sx1, sx2)
    o.append(f'<rect x="{lx-9}" y="{sy1-12}" width="{rx-lx+18}" height="{sy2-sy1+24}" rx="3" '
             f'fill="{"none" if mirror else "#222"}" stroke="#222" stroke-width="2" '
             f'stroke-dasharray="{"6 4" if mirror else "0"}"/>')
    if not mirror:
        o.append(f'<path d="M {(lx+rx)/2-7} {sy1-12} a 7 7 0 0 0 14 0" fill="#2f7d4a"/>')
        o.append(f'<text x="{(lx+rx)/2}" y="{(sy1+sy2)/2+4}" text-anchor="middle" font-size="10" fill="white" '
                 'font-weight="bold">MCP6022</text>')
    for pin, h in U1.items():
        x, y = xy(h, mirror)
        o.append(f'<rect x="{x-5}" y="{y-5}" width="10" height="10" fill="#555"/>')
        o.append(f'<text x="{x}" y="{y+3}" font-size="7" text-anchor="middle" fill="white">{pin}</text>')

    if mirror:
        # bare runs
        for net, runs in RUNS.items():
            col = "#7a7a7a" if net != "GND" else "#333"
            for run in runs:
                pts = " ".join(f"{xy(h, True)[0]},{xy(h, True)[1]}" for h in run)
                o.append(f'<polyline points="{pts}" fill="none" stroke="{col}" stroke-width="5" '
                         'stroke-linecap="round" stroke-linejoin="round" opacity="0.85"/>')
        # GND label
        gx, gy = xy((2, 12), True)
        o.append(f'<text x="{gx+8}" y="{gy}" font-size="10" font-weight="bold">GND</text>')
        # insulated wires
        for i, (wid, (desc, a, b)) in enumerate(WIRES.items()):
            col = COLOR["wire"][i % 6]
            (ax, ay), (bx, by) = xy(a, True), xy(b, True)
            mx, my = (ax + bx) / 2 + (25 if i % 2 else -25), (ay + by) / 2
            o.append(f'<path d="M {ax} {ay} Q {mx} {my} {bx} {by}" fill="none" stroke="{col}" stroke-width="3"/>')
            for (px, py) in ((ax, ay), (bx, by)):
                o.append(f'<circle cx="{px}" cy="{py}" r="5" fill="{col}"/>')
            o.append(f'<rect x="{mx-13}" y="{my-9}" width="26" height="15" rx="3" fill="{col}"/>'
                     f'<text x="{mx}" y="{my+3}" text-anchor="middle" font-size="10" fill="white" '
                     f'font-weight="bold">{wid}</text>')
        # lead dots so you can find each part from behind
        for pid, (_, kind, leads) in PARTS.items():
            for h in leads:
                x, y = xy(h, True)
                o.append(f'<circle cx="{x}" cy="{y}" r="3" fill="#c0392b"/>')
            x, y = xy(leads[0], True)
            o.append(f'<text x="{x+6}" y="{y-6}" font-size="8" fill="#c0392b">{pid}</text>')
    else:
        for pid, (val, kind, leads) in PARTS.items():
            pts = [xy(h, False) for h in leads]
            (ax, ay), (bx, by) = pts[0], pts[-1]
            cx, cy = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
            if kind in ("r_flat",):
                o.append(f'<line x1="{ax}" y1="{ay}" x2="{bx}" y2="{by}" stroke="#bbb" stroke-width="2"/>')
                vert = ax == bx
                w, h = (11, abs(by - ay) - 22) if vert else (abs(bx - ax) - 22, 11)
                o.append(f'<rect x="{cx-w/2}" y="{cy-h/2}" width="{w}" height="{h}" rx="5" fill="{COLOR["r"]}" stroke="#7a5a2a"/>')
            elif kind == "r_stand":
                o.append(f'<line x1="{ax}" y1="{ay}" x2="{bx}" y2="{by}" stroke="#bbb" stroke-width="2"/>')
                o.append(f'<circle cx="{ax}" cy="{ay}" r="9" fill="{COLOR["r"]}" stroke="#7a5a2a"/>')
            elif kind in ("cap",):
                o.append(f'<line x1="{ax}" y1="{ay}" x2="{bx}" y2="{by}" stroke="#bbb" stroke-width="2"/>')
                o.append(f'<ellipse cx="{cx}" cy="{cy}" rx="10" ry="8" fill="{COLOR["cap"]}" stroke="#8a6a10"/>')
            elif kind in ("ecap", "ecap_lay"):
                o.append(f'<circle cx="{cx}" cy="{cy}" r="13" fill="{COLOR["ecap"]}" stroke="#1d3b6a"/>')
                o.append(f'<circle cx="{cx}" cy="{cy}" r="13" fill="none" stroke="#9fb7dd" stroke-width="4" '
                         f'stroke-dasharray="0 {13*3.1416*0.5:.1f} {13*3.1416:.1f}" transform="rotate({0 if bx>ax else 180 if bx<ax else (90 if by>ay else -90)} {cx} {cy})"/>')
                o.append(f'<text x="{ax+(ax-cx)*0.9}" y="{ay+(ay-cy)*0.9+5}" text-anchor="middle" font-size="15" fill="#ffeb3b" '
                         f'stroke="#000" stroke-width="2.5" paint-order="stroke" font-weight="bold">+</text>')
            elif kind == "smd":
                o.append(f'<rect x="{min(ax,bx)-6}" y="{min(ay,by)-6}" width="{abs(bx-ax)+12}" height="{abs(by-ay)+12}" '
                         f'rx="2" fill="{COLOR["smd"]}"/>')
            elif kind == "to92":
                o.append(f'<path d="M {ax-8} {ay+8} L {bx+8} {by+8} A 18 18 0 0 0 {ax-8} {ay+8}" fill="{COLOR["to92"]}"/>')
                o.append(f'<text x="{cx}" y="{cy-4}" text-anchor="middle" font-size="8" fill="white">flat ↓</text>')
                for h, lab in zip(leads, ("G", "IN", "OUT")):
                    x, y = xy(h, False)
                    o.append(f'<text x="{x}" y="{y+18}" text-anchor="middle" font-size="8" fill="white">{lab}</text>')
            elif kind == "trim":
                o.append(f'<rect x="{cx-17}" y="{cy-17}" width="34" height="34" rx="3" fill="{COLOR["trim"]}" stroke="#1a3c6e"/>'
                         f'<circle cx="{cx}" cy="{cy}" r="8" fill="white"/><line x1="{cx-6}" y1="{cy}" x2="{cx+6}" y2="{cy}" stroke="#333" stroke-width="2"/>')
            for h in leads:
                x, y = xy(h, False)
                o.append(f'<circle cx="{x}" cy="{y}" r="3" fill="#eee"/>')
            lx = cx + LABEL_DX.get(pid, 16 if kind not in ("r_flat",) else 10)
            cy += LABEL_DY.get(pid, 0)
            o.append(f'<text x="{lx}" y="{cy-2}" font-size="11" font-weight="bold" fill="white" '
                     f'stroke="#000" stroke-width="2.5" paint-order="stroke">{pid}</text>')
            o.append(f'<text x="{lx}" y="{cy+10}" font-size="9" fill="white" stroke="#000" stroke-width="2" '
                     f'paint-order="stroke">{val}</text>')
    # radar pads (both sides)
    for name, h in PADS.items():
        x, y = xy(h, mirror)
        o.append(f'<rect x="{x-7}" y="{y-7}" width="14" height="14" fill="none" stroke="#ff2d2d" stroke-width="2.5"/>')
        o.append(f'<text x="{x}" y="{y+(22 if h[1] < 24 else 26)}" text-anchor="middle" font-size="9" '
                 f'font-weight="bold" fill="#ff2d2d" stroke="white" stroke-width="2" paint-order="stroke">{name}</text>')
    o.append("</svg>")
    return "\n".join(o)


if __name__ == "__main__":
    errs = check()
    if errs:
        print("LAYOUT ERRORS:")
        for e in errs:
            print("  " + e)
        sys.exit(1)
    import os
    here = os.path.dirname(os.path.abspath(__file__))
    for name, mirror in (("layout_front.svg", False), ("layout_back.svg", True)):
        with open(os.path.join(here, name), "w", encoding="utf-8") as f:
            f.write(svg(mirror))
    print("Layout matches the circuit. Wrote layout_front.svg and layout_back.svg")
