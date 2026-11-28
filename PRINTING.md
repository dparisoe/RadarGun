# RadarGun: Printing the Case

These are the 3D-printing instructions for the RadarGun case, a handheld baseball radar gun. They're written to hand to whoever does the printing. You don't need to know anything about the electronics.

The case is two pieces, 56.8 × 112.8 × 29.8 mm when closed, plus two small clamp bars. A radar module looks out through a thin window in the front, and a small screen shows through the back.

![The assembled case](enclosure/preview.png)

## What to print

All files are in the `enclosure` folder of the repo.

| File | How many | What it is |
| --- | --- | --- |
| `front_shell.stl` | 1 | Main body; holds the radar module and the circuit board |
| `rear_cover.stl` | 1 | Lid; holds the screen and buttons |
| `strap.stl` | 2 | Small clamp bars that hold the radar module and the screen |

That's the standard build, about 60–75 g of plastic in total. The other STL files in the folder are optional variants; print them only if you're asked to:

| Variant | Print instead of `front_shell.stl` | Also print |
| --- | --- | --- |
| Built-in battery | `front_shell_battery.stl` | — |
| Horn, for longer range | `front_shell_horn.stl` | `horn_48.stl` or `horn_36.stl` |
| Horn and battery | `front_shell_horn_battery.stl` | `horn_48.stl` or `horn_36.stl` |

## Print settings

| Setting | Value |
| --- | --- |
| Material | PLA or PETG |
| Layer height | 0.2 mm |
| Walls | 3 |
| Supports | None |
| Orientation | As supplied: the STLs are already oriented, outside face down on the bed |

## Important: the radar window

1. **Keep the radar window thin.** The front shell has a **0.6 mm skin** in front of the radar module, the first three layers. This is intentional, not a mistake. Don't let the slicer or a print service thicken it: a 2 mm wall reflects much more of the radar signal.
2. **Use plain plastic.** Don't use carbon-fibre or metal-filled filament for the shells, and don't use metallic paint on the front. They block the radar. (The optional horn is the exception: any filament works for it, because it gets lined with metal tape afterwards.)

## After printing

1. **Check the fit.** The lid's lip should drop into the front shell without forcing.
2. **Pre-thread the screw holes.** The four M3 × 10 screws cut their own threads in the 2.6 mm holes. Driving each one in and out once before assembly makes final assembly much easier. Skip this if you don't have the screws; the builder can do it.
3. **Clean up** any stringing or brim, especially around the USB notch at the bottom of the front shell and the button holes in the lid.

## No printer?

Most public libraries print for 5–25¢ a gram, and online services such as JLC3DP and Craftcloud ship to you. Tell them the thin radar window is intentional.

## For the builder: measure before printing

The case was designed from published part sizes, not from parts in hand. Before the case is printed, check these against your parts:

| Check | Assumed |
| --- | --- |
| Perfboard | 50 × 70 × 1.6 mm |
| CDM324 thickness, antenna face to back of the can | 7 mm |
| OLED board outline | Up to 28.5 mm square |
| Push buttons, depth below the panel including solder lugs | No more than 15 mm |

If anything differs, change the matching value in `enclosure/enclosure.py` and run it to regenerate the STLs; [`enclosure/README.md`](enclosure/README.md) lists every setting. The full build is in [`BUILD.md`](BUILD.md).
