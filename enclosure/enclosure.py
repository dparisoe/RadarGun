"""Parametric enclosure for the DIY radar gun (CadQuery).

    pip install cadquery
    python3 enclosure.py          # writes STL + STEP next to this file

Three printed parts:
    front_shell  tray holding the CDM324 (behind a thin radar window) and the perfboard
    rear_cover   lid holding the OLED, with fins that keep the perfboard seated
    strap        clamp bar, print 2 (one for the radar module, one for the OLED)

Coordinates (assembled): X across, Y up the long axis (USB at Y=0),
Z from the front wall's inside face (0) toward the user. Units are mm.
"""
import os
import cadquery as cq

# ---------------- Things to measure on YOUR parts ----------------
BOARD_W, BOARD_L, BOARD_T = 50.0, 70.0, 1.6   # 5x7 cm perfboard
RADAR = 25.0             # CDM324 is 25 x 25
RADAR_T = 7.0            # antenna face to back of the shield can
OLED_PCB = 28.5          # pocket for the OLED board (boards run 27.0-27.8)
OLED_WIN_W, OLED_WIN_H = 25.5, 14.5           # opening; lit area is 21.7 x 10.9
OLED_WIN_UP = 1.0        # lit area usually sits ~1 mm toward the header edge
OLED_STACK = 3.6         # lid face to back of OLED board (glass + PCB + parts)
USB_ABOVE_BOARD = 13.9   # USB centre above perfboard top. Socketed Teensy: 13.9.
                         # Soldered straight to the board on pin headers: 5.4.
USB_W, USB_H = 15.0, 10.0                     # opening for the plug's moulded body

# ---------------- Case ----------------
WALL = 2.4
CAV_W = 52.0             # inside width
DEPTH = 25.0             # inside depth, front wall to lid
R_OUT = 6.0
CHAMFER = 1.2
WINDOW_SKIN = 0.6        # plastic left in front of the antenna (3 layers at 0.2)
END_ZONE = 8.0           # screw block + recessed-USB zone below the board
RADAR_ZONE = 29.2        # above the board
BAY = BOARD_L + 0.8      # board bay length between the stops
CAV_H = END_ZONE + BAY + RADAR_ZONE           # 108
SOLDER_GAP = 3.5         # under the board for leads and joints
RAIL_W = 3.0
FIT = 0.25               # lid-lip clearance
LIP_T, LIP_H = 1.6, 3.0
BLOCK_W = 8.5
SCREW_X = CAV_W / 2 - 4.5
SCREW_Y = (4.0, CAV_H - 4.0)
PILOT = 2.6              # M3 screw cutting its own thread in the print
CLEAR = 3.4              # M3 clearance
BOSS_R = 3.5
STRAP_X = 18.0
STRAP_T = 2.4

BOARD_Y0 = END_ZONE
BOARD_TOP = SOLDER_GAP + BOARD_T
RADAR_Y = END_ZONE + BAY + RADAR_ZONE / 2 + 0.2
OLED_Y = 80.0
FIN_Y = (26.0, 60.0)
R_IN = R_OUT - WALL
OUT_W, OUT_H = CAV_W + 2 * WALL, CAV_H + 2 * WALL


def box(x0, x1, y0, y1, z0, z1):
    return (cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False)
            .translate((x0, y0, z0)))


def rbox(w, y0, y1, z0, z1, r):
    """Box centred on X with rounded vertical edges."""
    return box(-w / 2, w / 2, y0, y1, z0, z1).edges("|Z").fillet(r)


def cyl(x, y, z0, z1, r):
    return cq.Workplane("XY").circle(r).extrude(z1 - z0).translate((x, y, z0))


def both(fn):
    """Union of fn(+1) and fn(-1) for left/right mirrored features."""
    return fn(1).union(fn(-1))


def front_shell():
    body = rbox(OUT_W, -WALL, CAV_H + WALL, -WALL, DEPTH, R_OUT)
    body = body.faces("<Z").edges().chamfer(CHAMFER)
    cavity = rbox(CAV_W, 0, CAV_H, 0, DEPTH + 1, R_IN)
    s = body.cut(cavity)

    inside = rbox(CAV_W + 0.2, -0.1, CAV_H + 0.1, 0, DEPTH, R_IN)
    add = cq.Workplane("XY")
    # corner blocks for the four lid screws; they also stop the board end-to-end
    for y0, y1 in ((0, END_ZONE), (CAV_H - END_ZONE, CAV_H)):
        add = add.union(both(lambda m: box(*sorted((m * (CAV_W / 2 - BLOCK_W), m * (CAV_W / 2 + 0.1))),
                                           y0 - 0.1 if y0 == 0 else y0,
                                           y1 if y0 == 0 else y1 + 0.1, 0, DEPTH)))
    # rails the board sits on, and stops at its top edge
    add = add.union(both(lambda m: box(*sorted((m * (CAV_W / 2 - RAIL_W), m * (CAV_W / 2 + 0.1))),
                                       BOARD_Y0, BOARD_Y0 + BAY, 0, SOLDER_GAP)))
    add = add.union(both(lambda m: box(*sorted((m * (CAV_W / 2 - 4), m * (CAV_W / 2 + 0.1))),
                                       BOARD_Y0 + BAY, BOARD_Y0 + BAY + 2.5, 0, 9)))
    # bosses for the radar strap
    add = add.union(both(lambda m: cyl(m * STRAP_X, RADAR_Y, 0, RADAR_T - 1.8 - 0.2, BOSS_R)))
    s = s.union(add.intersect(inside))

    # pocket for the radar module, leaving a thin window in front of the antenna
    p = RADAR + 0.6
    s = s.cut(box(-p / 2, p / 2, RADAR_Y - p / 2, RADAR_Y + p / 2, -WALL + WINDOW_SKIN, 1))
    for m in (1, -1):
        s = s.cut(cyl(m * STRAP_X, RADAR_Y, -WALL + 1.0, 10, PILOT / 2))
        for y in SCREW_Y:
            s = s.cut(cyl(m * SCREW_X, y, DEPTH - 12, DEPTH + 1, PILOT / 2))
    # USB notch, open to the lid
    zc = BOARD_TOP + USB_ABOVE_BOARD
    s = s.cut(box(-USB_W / 2, USB_W / 2, -WALL - 1, 0.5, zc - USB_H / 2, DEPTH + 1))
    return s


def rear_cover():
    lid = rbox(OUT_W, -WALL, CAV_H + WALL, DEPTH, DEPTH + WALL, R_OUT)
    lid = lid.faces(">Z").edges().chamfer(CHAMFER)

    # locating lip just inside the walls
    lip = rbox(CAV_W - 2 * FIT, FIT, CAV_H - FIT, DEPTH - LIP_H, DEPTH, R_IN - FIT)
    lip = lip.cut(rbox(CAV_W - 2 * FIT - 2 * LIP_T, FIT + LIP_T, CAV_H - FIT - LIP_T,
                       DEPTH - LIP_H - 1, DEPTH + 1, R_IN - FIT - LIP_T))
    for m in (1, -1):                       # clear the four screw blocks
        x = sorted((m * (CAV_W / 2 - BLOCK_W - 0.3), m * (CAV_W / 2 + 1)))
        lip = lip.cut(box(*x, -1, END_ZONE + 0.3, 0, DEPTH + 1))
        lip = lip.cut(box(*x, CAV_H - END_ZONE - 0.3, CAV_H + 1, 0, DEPTH + 1))
    lip = lip.cut(box(-USB_W / 2 - 0.5, USB_W / 2 + 0.5, -1, 3, 0, DEPTH + 1))   # clear the plug
    lid = lid.union(lip)

    # fins that reach down to the board edge and keep it on its rails
    x1 = CAV_W / 2 - FIT
    for yc in FIN_Y:
        lid = lid.union(both(lambda m: box(*sorted((m * (x1 - 2.4), m * x1)),
                                           yc - 4, yc + 4, BOARD_TOP + 0.3, DEPTH + 0.1)))
    # OLED: strap bosses either side, a ledge under its lower edge
    lid = lid.union(both(lambda m: cyl(m * STRAP_X, OLED_Y, DEPTH - OLED_STACK, DEPTH + 0.1, BOSS_R)))
    lid = lid.union(box(-8, 8, OLED_Y - OLED_PCB / 2 - 1.5, OLED_Y - OLED_PCB / 2,
                        DEPTH - 1.5, DEPTH + 0.1))
    for m in (1, -1):
        lid = lid.cut(cyl(m * STRAP_X, OLED_Y, DEPTH - OLED_STACK - 1, DEPTH + WALL - 1.0, PILOT / 2))

    # OLED window, bevelled on the outside
    wy = OLED_Y + OLED_WIN_UP
    win = (cq.Workplane("XY").workplane(offset=DEPTH - 1)
           .center(0, wy).rect(OLED_WIN_W, OLED_WIN_H).extrude(WALL))
    bevel = (cq.Workplane("XY").workplane(offset=DEPTH + WALL - 1.2).center(0, wy)
             .rect(OLED_WIN_W, OLED_WIN_H)
             .workplane(offset=1.25).rect(OLED_WIN_W + 2.4, OLED_WIN_H + 2.4).loft())
    lid = lid.cut(win).cut(bevel)

    # countersunk screw holes
    pts = [(m * SCREW_X, y) for m in (1, -1) for y in SCREW_Y]
    lid = (lid.faces(">Z").workplane(origin=(0, 0, DEPTH + WALL)).pushPoints(pts)
           .cskHole(CLEAR, 6.4, 90))
    return lid


def strap():
    length = 2 * STRAP_X + 2 * BOSS_R
    s = rbox(length, -3, 3, 0, STRAP_T, 2.9)
    for m in (1, -1):
        s = s.cut(cyl(m * STRAP_X, 0, -1, STRAP_T + 1, CLEAR / 2))
    return s


def components():
    """Stand-ins for the bought parts, used for the interference check and previews."""
    zc = BOARD_TOP + USB_ABOVE_BOARD
    by = BOARD_Y0 + (BAY - BOARD_L) / 2
    c = {}
    c["board"] = box(-BOARD_W / 2, BOARD_W / 2, by, by + BOARD_L, SOLDER_GAP, BOARD_TOP)
    c["teensy"] = box(-8.9, 8.9, by, by + 35.6, BOARD_TOP, zc + 1.5)       # incl. sockets
    c["usb_plug"] = box(-6, 6, -WALL - 12, by - 0.5, zc - 4, zc + 4)
    c["radar"] = box(-RADAR / 2, RADAR / 2, RADAR_Y - RADAR / 2, RADAR_Y + RADAR / 2,
                     -WALL + WINDOW_SKIN, -WALL + WINDOW_SKIN + RADAR_T)
    c["oled"] = box(-13.65, 13.65, OLED_Y - 13.9, OLED_Y + 13.9, DEPTH - OLED_STACK, DEPTH)
    c["radar_strap"] = strap().translate((0, RADAR_Y, RADAR_T - 1.8))
    c["oled_strap"] = strap().translate((0, OLED_Y, DEPTH - OLED_STACK - STRAP_T))
    return c


if __name__ == "__main__":
    out = os.path.dirname(os.path.abspath(__file__))
    shell, lid, bar = front_shell(), rear_cover(), strap()
    # print orientation: outside face on the bed
    shell_p = shell.translate((0, 0, WALL))
    lid_p = lid.rotate((0, 0, 0), (0, 1, 0), 180).translate((0, 0, DEPTH + WALL))
    for name, part in (("front_shell", shell_p), ("rear_cover", lid_p), ("strap", bar)):
        cq.exporters.export(part, os.path.join(out, name + ".stl"), tolerance=0.02, angularTolerance=0.1)
    asm = cq.Assembly()
    asm.add(shell, name="front_shell", color=cq.Color(0.2, 0.2, 0.22))
    asm.add(lid, name="rear_cover", color=cq.Color(0.2, 0.2, 0.22))
    for n, p in components().items():
        asm.add(p, name=n, color=cq.Color(0.2, 0.6, 0.3))
    asm.save(os.path.join(out, "radar_gun_enclosure.step"))
    print("outer size: %.1f x %.1f x %.1f mm" % (OUT_W, OUT_H, DEPTH + 2 * WALL))
