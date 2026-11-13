"""Parametric enclosure for the DIY radar gun (CadQuery).

    pip install cadquery
    python3 enclosure.py          # writes STL + STEP next to this file

Three printed parts:
    front_shell  tray holding the CDM324 (behind a thin radar window) and the perfboard
    rear_cover   lid holding the OLED, with fins that keep the perfboard seated
    strap        clamp bar, print 2 (one for the radar module, one for the OLED)

Battery option (configure(battery=True)): a bay under the board holds an
Adafruit PowerBoost 1000C and a 1S LiPo, with a charge port in the bottom wall
and a slide switch in the side. The board, and everything above it, moves up
by BAY_T; the rear cover is unchanged.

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
BUTTON_HOLE = 7.2        # panel-mount 7 mm momentary push button (PBS-110 style)
BUTTON_DEPTH = 15.0      # how far the button body + nut + lugs reach below the lid
BUTTON_X, BUTTON_Y = 11.0, 54.0               # +/-X: left = older, right = newer

# ---------------- Case ----------------
WALL = 2.4
CAV_W = 52.0             # inside width
DEPTH_BASE = 25.0        # inside depth, front wall to lid, without the battery bay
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

# ---------------- Battery bay (optional) ----------------
BATT_BAY_T = 9.5         # bay height under the board's solder gap
PB_L, PB_W = 36.5, 23.0  # PowerBoost 1000C PCB without the USB-A jack (measure yours)
PB_RAISE = 1.5           # ribs lift it so the charge plug clears the front wall
CHG_W, CHG_Z0, CHG_Z1 = 13.0, 0.0, 9.5        # micro-USB charge-port opening, bottom wall
BAT_Y0 = PB_L + 2.1      # battery space: from here to the board stop, 40.2 mm
SW_Y = 22.0              # slide switch position along the right-hand side wall
SW_SLOT_L, SW_SLOT_H, SW_SLOT_Z = 6.5, 3.0, 2.2  # actuator slot (SS12D00-style switch)
SW_BODY_L = 9.4          # pocket in the rail for the switch body (8.6 mm + clearance)

# ---------------- Horn (optional, for range) ----------------
HORN_THROAT = 23.0       # square opening at the module. Must clear the antenna patches
                         # on the front of YOUR CDM324; leaves a 1.3 mm ledge it rests on.
HORN_SIZES = {           # name: (aperture W, aperture H, flare length)
    "horn_48": (48.0, 48.0, 45.0),   # ~19-20 dBi
    "horn_36": (36.0, 36.0, 35.0),   # ~17 dBi, shorter and easier to aim
}
HORN_WALL = 2.0
FLANGE_W, FLANGE_H, FLANGE_T = 46.0, 28.0, 3.0
LAMBDA = 299792458.0 / 24.125e9 * 1000        # 12.43 mm

BOARD_Y0 = END_ZONE


def configure(battery=False):
    """Set the build variant. Everything below the lid derives from these."""
    global BATTERY, BAY_T, DEPTH, BOARD_Z, BOARD_TOP
    BATTERY = battery
    BAY_T = BATT_BAY_T if battery else 0.0
    DEPTH = DEPTH_BASE + BAY_T
    BOARD_Z = BAY_T + SOLDER_GAP              # underside of the perfboard (top of the rails)
    BOARD_TOP = BOARD_Z + BOARD_T


configure(False)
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


def front_shell(horn_mount=False):
    """horn_mount=True: window opened up for the horn, strap screws go right through."""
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
                                       BOARD_Y0, BOARD_Y0 + BAY, 0, BOARD_Z)))
    add = add.union(both(lambda m: box(*sorted((m * (CAV_W / 2 - 4), m * (CAV_W / 2 + 0.1))),
                                       BOARD_Y0 + BAY, BOARD_Y0 + BAY + 2.5, 0, BOARD_Z + 5.5)))
    # bosses for the radar strap
    add = add.union(both(lambda m: cyl(m * STRAP_X, RADAR_Y, 0, RADAR_T - 1.8 - 0.2, BOSS_R)))
    s = s.union(add.intersect(inside))

    if BATTERY:
        s = battery_bay(s)

    # pocket for the radar module, leaving a thin window in front of the antenna
    p = RADAR + 0.6
    s = s.cut(box(-p / 2, p / 2, RADAR_Y - p / 2, RADAR_Y + p / 2, -WALL + WINDOW_SKIN, 1))
    if horn_mount:
        t = HORN_THROAT / 2
        s = s.cut(box(-t, t, RADAR_Y - t, RADAR_Y + t, -WALL - 1, 1))
    for m in (1, -1):
        if horn_mount:   # M3 x 16 from the horn flange, through wall, boss and strap, nut on top
            s = s.cut(cyl(m * STRAP_X, RADAR_Y, -WALL - 1, 10, CLEAR / 2))
        else:
            s = s.cut(cyl(m * STRAP_X, RADAR_Y, -WALL + 1.0, 10, PILOT / 2))
        for y in SCREW_Y:
            s = s.cut(cyl(m * SCREW_X, y, DEPTH - 12, DEPTH + 1, PILOT / 2))
    # USB notch, open to the lid
    zc = BOARD_TOP + USB_ABOVE_BOARD
    s = s.cut(box(-USB_W / 2, USB_W / 2, -WALL - 1, 0.5, zc - USB_H / 2, DEPTH + 1))
    return s


def battery_bay(s):
    """Floor ribs for the PowerBoost and the LiPo, the charge port, the switch slot."""
    x_pb = PB_W / 2 + 0.6
    ribs = cq.Workplane("XY")
    # PowerBoost: two ribs under its long edges (lift it), two beside them (locate it)
    ribs = ribs.union(both(lambda m: box(*sorted((m * (PB_W / 2 - 2.5), m * (PB_W / 2 - 0.5))),
                                         2.0, PB_L - 0.5, 0, PB_RAISE)))
    ribs = ribs.union(both(lambda m: box(*sorted((m * x_pb, m * (x_pb + 1.2))), 1.0, PB_L - 0.5, 0, PB_RAISE + 3.0)))
    # divider between the PowerBoost and the battery, gap in the middle for the JST lead
    ribs = ribs.union(both(lambda m: box(*sorted((m * 5.0, m * (CAV_W / 2 - RAIL_W))),
                                         BAT_Y0 - 1.2, BAT_Y0, 0, 3.0)))
    s = s.union(ribs)
    # charge port through the bottom wall, centred on the PowerBoost's micro-USB
    s = s.cut(box(-CHG_W / 2, CHG_W / 2, -WALL - 1, 1.0, CHG_Z0, CHG_Z1))
    # switch: pocket in the right-hand rail for its body, slot through the wall for the actuator
    x_in = CAV_W / 2 - RAIL_W - 0.6
    s = s.cut(box(x_in, CAV_W / 2 + 0.01, SW_Y - SW_BODY_L / 2, SW_Y + SW_BODY_L / 2, 0, BOARD_Z - 0.01))
    s = s.cut(box(CAV_W / 2 - 0.5, CAV_W / 2 + WALL + 1, SW_Y - SW_SLOT_L / 2, SW_Y + SW_SLOT_L / 2,
                  SW_SLOT_Z - SW_SLOT_H / 2, SW_SLOT_Z + SW_SLOT_H / 2))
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

    # two buttons below the screen, with small engraved arrows above them
    for m in (1, -1):
        lid = lid.cut(cyl(m * BUTTON_X, BUTTON_Y, DEPTH - 1, DEPTH + WALL + 1, BUTTON_HOLE / 2))
        tip, base = m * (BUTTON_X + 2.6), m * (BUTTON_X - 2.6)
        y = BUTTON_Y + BUTTON_HOLE / 2 + 4.0
        arrow = (cq.Workplane("XY").workplane(offset=DEPTH + WALL - 0.6)
                 .polyline([(tip, y), (base, y + 2.4), (base, y - 2.4)]).close().extrude(1))
        lid = lid.cut(arrow)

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


def horn(ap_w, ap_h, length):
    """Pyramidal horn in print orientation: flange on the bed, aperture up.
    Line the inside with copper tape."""
    t = HORN_THROAT
    w = HORN_WALL
    outer = (cq.Workplane("XY").rect(t + 2 * w, t + 2 * w)
             .workplane(offset=FLANGE_T + length).rect(ap_w + 2 * w, ap_h + 2 * w).loft())
    flange = rbox(FLANGE_W, -FLANGE_H / 2, FLANGE_H / 2, 0, FLANGE_T, 4.0)
    inner = (cq.Workplane("XY").workplane(offset=FLANGE_T).rect(t, t)
             .workplane(offset=length).rect(ap_w, ap_h).loft())
    h = outer.union(flange).cut(inner)
    h = h.cut(box(-t / 2, t / 2, -t / 2, t / 2, -1, FLANGE_T + 0.01))      # throat through flange
    h = h.cut(box(-ap_w / 2, ap_w / 2, -ap_h / 2, ap_h / 2,
                  FLANGE_T + length - 0.01, FLANGE_T + length + 1))       # open mouth
    for m in (1, -1):
        h = h.cut(cyl(m * STRAP_X, 0, -1, FLANGE_T + 1, CLEAR / 2))
    return h


def horn_assembled(ap_w, ap_h, length):
    """Horn placed against the front face of the shell."""
    return (horn(ap_w, ap_h, length).rotate((0, 0, 0), (1, 0, 0), 180)
            .translate((0, RADAR_Y, -WALL)))


def horn_numbers(ap_w, ap_h, length):
    """Rough gain and phase error at the aperture edge (wavelengths)."""
    out = {}
    for name, a in (("W", ap_w), ("H", ap_h)):
        apex = (FLANGE_T + length) * (a / 2) / ((a - HORN_THROAT) / 2)
        out["phase_err_" + name] = (a / 2) ** 2 / (2 * apex) / LAMBDA
    area = ap_w * ap_h
    out["gain_dbi_50pct"] = 10 * __import__("math").log10(0.5 * 4 * 3.14159 * area / LAMBDA ** 2)
    out["gain_dbi_60pct"] = 10 * __import__("math").log10(0.6 * 4 * 3.14159 * area / LAMBDA ** 2)
    return out


def components():
    """Stand-ins for the bought parts, used for the interference check and previews."""
    zc = BOARD_TOP + USB_ABOVE_BOARD
    by = BOARD_Y0 + (BAY - BOARD_L) / 2
    c = {}
    c["board"] = box(-BOARD_W / 2, BOARD_W / 2, by, by + BOARD_L, BOARD_Z, BOARD_TOP)
    c["teensy"] = box(-8.9, 8.9, by, by + 35.6, BOARD_TOP, zc + 1.5)       # incl. sockets
    c["usb_plug"] = box(-6, 6, -WALL - 12, by - 0.5, zc - 4, zc + 4)
    c["radar"] = box(-RADAR / 2, RADAR / 2, RADAR_Y - RADAR / 2, RADAR_Y + RADAR / 2,
                     -WALL + WINDOW_SKIN, -WALL + WINDOW_SKIN + RADAR_T)
    c["oled"] = box(-13.65, 13.65, OLED_Y - 13.9, OLED_Y + 13.9, DEPTH - OLED_STACK, DEPTH)
    c["radar_strap"] = strap().translate((0, RADAR_Y, RADAR_T - 1.8))
    c["oled_strap"] = strap().translate((0, OLED_Y, DEPTH - OLED_STACK - STRAP_T))
    for m, n in ((-1, "button_prev"), (1, "button_next")):
        c[n] = cyl(m * BUTTON_X, BUTTON_Y, DEPTH - BUTTON_DEPTH, DEPTH, 4.5)        # body, nut, lugs
    if BATTERY:
        c["powerboost"] = box(-PB_W / 2, PB_W / 2, 0.6, 0.6 + PB_L, PB_RAISE, PB_RAISE + 7.5)  # 7.5 = with JST
        c["charge_plug"] = box(-5.4, 5.4, -WALL - 12, 0.6, PB_RAISE + 3.2 - 3.6, PB_RAISE + 3.2 + 3.6)
        c["battery"] = box(-21.5, 21.5, BAT_Y0 + 0.1, BAT_Y0 + 0.1 + 40.0, 0, 8.0)   # up to 40 x 43 x 8
        c["switch"] = box(CAV_W / 2 - 3.6, CAV_W / 2, SW_Y - 4.3, SW_Y + 4.3, 0.4, 0.4 + 3.6)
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

    # horn version
    hs = front_shell(horn_mount=True)
    cq.exporters.export(hs.translate((0, 0, WALL)), os.path.join(out, "front_shell_horn.stl"),
                        tolerance=0.02, angularTolerance=0.1)
    for name, dims in HORN_SIZES.items():
        cq.exporters.export(horn(*dims), os.path.join(out, name + ".stl"),
                            tolerance=0.02, angularTolerance=0.1)
        n = horn_numbers(*dims)
        print("%s: gain ~%.1f-%.1f dBi, edge phase error %.2f / %.2f wavelengths"
              % (name, n["gain_dbi_50pct"], n["gain_dbi_60pct"], n["phase_err_W"], n["phase_err_H"]))
    asm = cq.Assembly()
    asm.add(hs, name="front_shell_horn", color=cq.Color(0.2, 0.2, 0.22))
    asm.add(lid, name="rear_cover", color=cq.Color(0.2, 0.2, 0.22))
    asm.add(horn_assembled(*HORN_SIZES["horn_48"]), name="horn_48", color=cq.Color(0.72, 0.45, 0.2))
    for n, p in components().items():
        asm.add(p, name=n, color=cq.Color(0.2, 0.6, 0.3))
    asm.save(os.path.join(out, "radar_gun_enclosure_horn.step"))

    # battery variant: only the front shells change
    configure(battery=True)
    for name, horn_mount in (("front_shell_battery", False), ("front_shell_horn_battery", True)):
        cq.exporters.export(front_shell(horn_mount=horn_mount).translate((0, 0, WALL)),
                            os.path.join(out, name + ".stl"), tolerance=0.02, angularTolerance=0.1)
    asm = cq.Assembly()
    asm.add(front_shell(), name="front_shell_battery", color=cq.Color(0.2, 0.2, 0.22))
    asm.add(rear_cover(), name="rear_cover", color=cq.Color(0.2, 0.2, 0.22))
    for n, p in components().items():
        asm.add(p, name=n, color=cq.Color(0.2, 0.6, 0.3))
    asm.save(os.path.join(out, "radar_gun_enclosure_battery.step"))
    print("battery variant outer size: %.1f x %.1f x %.1f mm" % (OUT_W, OUT_H, DEPTH + 2 * WALL))
    configure(battery=False)
