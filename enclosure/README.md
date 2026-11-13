# Enclosure

A two-piece handheld case, 56.8 × 112.8 × 29.8 mm. The radar looks out the front through a thin window, the OLED faces you on the back, and USB plugs in at the bottom.

![Preview](preview.png)

## Files

| File | Print | Notes |
|---|---|---|
| `front_shell.stl` | 1 | Holds the CDM324 and the perfboard |
| `rear_cover.stl` | 1 | Holds the OLED |
| `strap.stl` | 2 | Clamp bars for the radar module and the OLED |
| `radar_gun_enclosure.step` | — | Full assembly with stand-in parts, for CAD |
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

## Assembly

1. Drop the CDM324 into its pocket, antenna side against the window. Clamp it with a strap and two M3 × 6 screws, with foam tape under the strap.
2. Lower the perfboard onto the rails, USB end toward the notch.
3. Lay the OLED face down over the window in the rear cover, header edge toward the top of the case. Clamp it with the second strap, with foam tape over the components.
4. Check that the display is centred in the window before tightening.
5. Close the case and fit the four M3 × 10 screws.
