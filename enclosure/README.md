# Enclosure

A two-piece handheld case, 56.8 × 112.8 × 29.8 mm. The radar looks out the front through a thin window, the OLED faces you on the back, and USB plugs in at the bottom.

![Preview](preview.png)

An optional horn for extra range is described at the end.

## Files

| File | Print | Notes |
|---|---|---|
| `front_shell.stl` | 1 | Holds the CDM324 and the perfboard |
| `rear_cover.stl` | 1 | Holds the OLED |
| `strap.stl` | 2 | Clamp bars for the radar module and the OLED |
| `radar_gun_enclosure.step` | — | Full assembly with stand-in parts, for CAD |
| `front_shell_horn.stl` | 1 | Optional: front shell for the horn (open window, through-bolts) |
| `horn_48.stl` / `horn_36.stl` | 1 | Optional: the horn, two sizes |
| `radar_gun_enclosure_horn.step` | — | Assembly with the 48 mm horn |
| `front_shell_battery.stl` | 1 | Optional: front shell with a battery bay (use instead of `front_shell.stl`) |
| `front_shell_horn_battery.stl` | 1 | Optional: horn and battery together |
| `radar_gun_enclosure_battery.step` | — | Assembly with the battery bay, PowerBoost, LiPo and switch |
| `enclosure.py` | — | CadQuery source; every dimension is a named value at the top |

## Measure before you print

The dimensions come from published part sizes, not from parts in hand. Check these against yours and change the value in `enclosure.py` if they differ, then run `python3 enclosure.py`.

| Check | Assumed | Variable |
|---|---|---|
| Perfboard | 50 × 70 × 1.6 mm | `BOARD_W`, `BOARD_L`, `BOARD_T` |
| CDM324 thickness, antenna face to back of the can | 7 mm | `RADAR_T` |
| OLED board outline | up to 28.5 mm square | `OLED_PCB` |
| OLED lit area relative to its board centre | 1 mm toward the header | `OLED_WIN_UP` |
| USB centre above the perfboard | 13.9 mm (Teensy in sockets) | `USB_ABOVE_BOARD` |

If you solder the Teensy straight to the board on pin headers, set `USB_ABOVE_BOARD = 5.4`.

## Printing

- PLA or PETG, 0.2 mm layers, 3 walls, no supports.
- The STLs are already oriented: outside face on the bed.
- The radar window is 0.6 mm thick (the first 3 layers). Leave it that thin. A wall near 2 mm is about a quarter wavelength at 24 GHz and reflects the most signal.
- Don't use carbon-fibre or metal-filled filament, and don't paint the front with metallic paint.

## Hardware

- 2× 7 mm panel-mount momentary push buttons (PBS-110 style), fitted through the rear cover with their nuts. Check that yours reach no more than 15 mm below the panel, including solder lugs (`BUTTON_DEPTH`).

- 4× M3 × 10 countersunk screws (lid)
- 4× M3 × 6 pan-head screws (straps)
- A little foam tape

The screws cut their own thread in the 2.6 mm printed holes.

## Building the board to fit

- Mount the Teensy at one short edge of the perfboard, centred, with the USB connector flush with the edge.
- Keep the outer 3 mm of both long edges free of parts and solder joints. The board rests on rails there and the lid's fins press on it.
- Keep parts under 19 mm tall, and under 14 mm in the top 13 mm of the board, which sits under the OLED. Lay the 100 µF capacitor on its side.
- Solder wires straight to the CDM324 and OLED pins. Dupont connectors are too long to fit.
- Leave the OLED wires about 8 cm long so the lid can open.
- **Under the buttons:** the two buttons hang about 15 mm below the lid, 45.6 mm from the USB end of the board and 11 mm either side of its centre line. Keep parts in those two spots under 4 mm tall, or move the buttons with `BUTTON_X` and `BUTTON_Y`.
- Leave the button wires about 8 cm long too.

## Assembly

1. Drop the CDM324 into its pocket, antenna side against the window. Clamp it with a strap and two M3 × 6 screws, with foam tape under the strap.
2. Lower the perfboard onto the rails, USB end toward the notch.
3. Lay the OLED face down over the window in the rear cover, header edge toward the top of the case. Clamp it with the second strap, with foam tape over the components.
4. Check that the display is centred in the window before tightening.
5. Close the case and fit the four M3 × 10 screws.

## Horn (optional, for range)

Build without it first and see how far the bare module reads. If you need more, print `front_shell_horn.stl` in place of `front_shell.stl` and bolt a horn to the front.

![Horn preview](preview_horn.png)

| Horn | Mouth | Length | Gain (rough) | Beam |
|---|---|---|---|---|
| `horn_48` | 48 × 48 mm | 48 mm | about 20 dBi | narrower, aim carefully |
| `horn_36` | 36 × 36 mm | 38 mm | about 17–18 dBi | wider, easier to aim |

Gain is from the standard horn formula at 50–60% aperture efficiency, not measured. Both flares keep the edge phase error at 0.25 wavelength or less, so they focus properly.

### What it's made of

The plastic is only a support. **The inside surface must be metal**; that's what guides the signal.

- **Body:** any filament (PLA, PETG, ABS). Carbon-fibre filament is fine here too, since the metal lining hides it.
- **Lining:** copper foil tape, ideally with conductive adhesive. Aluminium tape also works. At 24 GHz the current flows in the top ~0.4 µm of the metal, so any foil thickness is plenty.
- **Not recommended:** conductive paint, which is far lossier than foil, and leaving it unlined, since bare plastic does nothing.

### Lining it

Each of the four inside faces is a trapezoid. Cut each piece about 2 mm wider on both sides so it wraps onto its neighbours.

| Horn | Narrow end | Wide end | Length along the face |
|---|---|---|---|
| `horn_48` | 23 mm | 48 mm | 46.7 mm + 3 mm straight throat |
| `horn_36` | 23 mm | 36 mm | 35.6 mm + 3 mm straight throat |

1. Line two opposite faces first, wrapping 2 mm onto the faces either side.
2. Line the other two faces over those overlaps.
3. Run the tape right to the throat edge and out to the mouth.
4. Burnish it flat. Wrinkles or gaps under about 1 mm don't matter at this wavelength (12.4 mm).

### Fitting it

1. Check that the 23 mm square opening clears the antenna patches on your CDM324's front face. If not, change `HORN_THROAT`.
2. The module rests on a 1.3 mm ledge around the opening and is clamped by the strap as before.
3. Replace the two M3 × 6 strap screws with **2× M3 × 16 screws and 2× M3 nuts**. They run from the horn flange through the case wall, the bosses and the strap, with the nuts on the strap.
4. Expect to turn the amp gain down a little, since the horn also makes nearby reflections stronger.

## Battery bay (optional)

The battery front shells add a 9.5 mm bay under the board for an Adafruit PowerBoost 1000C and a 1S LiPo. The case becomes 56.8 × 112.8 × 39.3 mm; the rear cover, straps and screws are unchanged.

![Battery variant](preview_battery.png)

| Part | Where it goes | Space |
|---|---|---|
| PowerBoost 1000C, no USB-A jack | Bottom of the bay on two 1.5 mm ribs, micro-USB in the lower opening of the bottom wall | 36.5 × 23 mm board, 7.5 mm tall with its battery socket |
| LiPo | Beyond the divider rib | Up to 40 × 43 × 8 mm |
| Slide switch | Pocket in the right-hand rail, actuator through the side slot | SS12D00-style, 8.6 mm long body |

Measure your PowerBoost and switch first; the settings are `PB_L`, `PB_W`, `SW_BODY_L` and `SW_SLOT_*` in `enclosure.py`, and `configure(battery=True)` builds this variant. The wiring and use are in [BUILD.md](../BUILD.md), "Optional: built-in battery".
