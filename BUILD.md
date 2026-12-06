# RadarGun Build Guide

This guide takes you from a bag of parts to a calibrated, handheld baseball radar gun in ten steps. Expect a weekend: a few hours of printing, three to four hours of soldering and testing, and a short drive for calibration.

You'll need to be comfortable soldering through-hole parts and using a multimeter. Each building step ends with a check, so a mistake shows up while it's still easy to find.

**New to electronics?** Follow [docs/BEGINNER_LAYOUT.md](docs/BEGINNER_LAYOUT.md) alongside steps 3 to 6. It places every part hole by hole, with drawings of both sides of the board, and has the same checks. The first finished gun was built from it.

Everything referred to here is in this repo: the firmware, the case files, [`shopping.md`](shopping.md) for parts, and [`README.md`](README.md) for the circuit details. A gun built from this guide works: see the photos in the README.

## Before you start

Gather the tools and order the parts first. The CDM324 radar module can take two to three weeks from overseas, so order it before anything else.

**Tools**

- Soldering iron, solder and flux
- Multimeter that reads DC volts
- Wire strippers and flush cutters
- Small Phillips and 2 mm hex drivers for M3 screws
- A computer with a USB port, and a **data** micro-USB cable (charge-only cables won't upload)
- A phone, to play a test tone during bench testing and to read GPS speed during calibration

**Parts:** everything is in [`shopping.md`](shopping.md), with quantities, part numbers and where to buy. In short:

- Teensy 4.0 with 2× 14-pin headers and sockets
- CDM324 radar module
- 0.96" SSD1306 I²C OLED
- MCP6022 op-amp, MCP1700-3.3 regulator and an 8-pin DIP socket
- The resistors, capacitors, trimmer and ferrite beads listed there
- 5 × 7 cm perfboard
- 2× 7 mm momentary push buttons
- M3 screws (4× 10 mm countersunk, 4× 6 mm) and thin foam tape

**Files:** clone or download the repo into a folder named `radar_gun`, not the default RadarGun: Arduino only opens a sketch whose folder name matches its `.ino` file.

## Step 1: Print the case

Print four parts from the `enclosure` folder: one `front_shell.stl`, one `rear_cover.stl` and two `strap.stl`. For a built-in battery, print `front_shell_battery.stl` instead; see the last section before you start. The STLs are already oriented, outside face down, so no supports are needed. Start the print now; it can run while you do steps 2 to 5.

| Setting | Value |
| --- | --- |
| Material | PLA or PETG |
| Layer height | 0.2 mm |
| Walls | 3 |
| Supports | None |
| Plastic used | About 60–75 g in total |

1. **Keep the radar window thin.** The front shell has a 0.6 mm skin in front of the radar module, the first three layers. Don't let a slicer or print service thicken it; a 2 mm wall reflects much more of the signal.
2. **Use plain plastic.** Avoid carbon-fibre or metal-filled filament and metallic paint on the front. They block the radar.
3. **Check the fit.** The lid's lip should drop into the shell without forcing. The four M3 × 10 screws cut their own threads in the 2.6 mm holes, so drive them in once before assembly to form the threads.

No printer? Most public libraries print for 5–25¢ a gram, and online services such as JLC3DP and Craftcloud ship to you. Tell them the thin window is intentional.

Before printing, measure your parts against the sizes in [`enclosure/README.md`](enclosure/README.md) (perfboard, CDM324 thickness, OLED board, button depth). If anything differs, change the value in `enclosure.py` and run it to regenerate the STLs.

**Someone else printing it?** [`PRINTING.md`](PRINTING.md) has these printing instructions on their own, written to hand to whoever prints the case.

## Step 2: Install the software

Set up the Arduino IDE with Teensy support and upload a test sketch, so you know the Teensy and cable work before soldering anything to them.

1. Install **Arduino IDE 2** from arduino.cc. On Windows, use Arduino's installer, not the Microsoft Store app, which doesn't work with Teensy ([PJRC](https://www.pjrc.com/teensy/td_download.html)).
2. Open **File › Preferences** (on a Mac, **Arduino IDE › Settings**) and add this line to *Additional boards manager URLs*: `https://www.pjrc.com/teensy/package_teensy_index.json` ([PJRC](https://www.pjrc.com/teensy/td_download.html)).
3. Open **Boards Manager** (the board icon on the left), search for `teensy` and click **Install**.
4. Open **Library Manager** (the books icon) and install **Adafruit SSD1306**. Accept its dependencies when asked; that adds **Adafruit GFX**.
5. Plug in the Teensy. Choose **Tools › Board › Teensy 4.0**, **Tools › USB Type › Serial** and **Tools › CPU Speed › 600 MHz**.
6. Open **File › Examples › 01.Basics › Blink** and click **Upload**. The orange LED on the Teensy should blink once a second.

If the upload never starts, press the small white button on the Teensy once, and check the cable carries data.

## Step 3: Plan the board layout

The case is built around one layout: the Teensy at the USB end, power beside it, and the amplifier at the far end next to the radar module. Mark these zones on the perfboard with a pen before you solder. All measurements are from the USB end of the 5 × 7 cm board, with the components facing you.

**New to electronics?** [docs/BEGINNER_LAYOUT.md](docs/BEGINNER_LAYOUT.md) gives every part an exact hole, with drawings of both sides of the board and a tick-box checklist for steps 3 to 6. It follows the zones below and includes the same checks.

| Zone | Where | Why |
| --- | --- | --- |
| Teensy, in sockets | Centred across the width, 0–36 mm, USB connector flush with the board edge | Lines the USB port up with the notch in the case |
| Power: 5 V filter for the radar | Strip beside the Teensy on one side | Short path from the Teensy's VIN pin |
| Power: 3.3 V regulator and VREF | Strip beside the Teensy on the other side | Keeps the quiet analog supply away from the radar's supply |
| Amplifier (op-amp, stages 1 and 2, ADC filter) | 36–70 mm, op-amp socket on the centre line | Keeps the tiny radar signal's wires short |
| Long edges | Outer 3 mm on both sides, full length | The board rests on rails there and the lid's fins press on it; no parts or joints |
| Under the buttons | Two spots 45.6 mm from the USB end, 11 mm either side of the centre line | Button bodies hang down to here; parts under 4 mm tall within 5 mm of each spot |
| Under the screen | The last 13 mm of the board | Parts under 14 mm tall |
| Everywhere else | | Parts under 19 mm tall |

A few habits make the amplifier quieter:

- Put C1, the input capacitor, at the far edge where the radar's wires arrive, and keep those wires under 3 cm.
- Lay the 100 µF capacitor on its side.
- Run all grounds to **one point** near the Teensy's GND pin, not in a chain along the board.

## Step 4: Build the power section

*Using the beginner layout? This is [Phase 1](docs/BEGINNER_LAYOUT.md#phase-1-sockets-and-ground-buildmd-step-41) and [Phase 2](docs/BEGINNER_LAYOUT.md#phase-2-power-buildmd-step-4).*

Build and test the power first; everything else depends on clean 5 V, 3.3 V and 1.65 V rails. Keep the Teensy's printed pinout card handy, since its pins are referred to by name below.

1. **Teensy sockets.** Solder the two 14-pin sockets to the perfboard. To fit the headers to the Teensy, push them into the sockets, sit the Teensy on top and solder its pins; it then lines up perfectly.
2. **Radar 5 V supply.** From the Teensy's **VIN** pin, run through **FB1** (ferrite bead) to a 5 V line for the radar. Put the **100 µF** (on its side) and a **100 nF** from that line to ground at the far end of the board, where the radar's power wire will attach.
3. **3.3 V analog supply.** Feed the **MCP1700**'s input from VIN as well, before FB1. Its output goes through **FB2** to a separate rail called **AVCC**. Put a **10 µF** and a **100 nF** from AVCC to ground. Check the MCP1700's pinout against its datasheet before soldering; TO-92 regulators differ (for the MCP1700, flat face toward you and leads down, it's GND, VIN, VOUT left to right).
4. **VREF (1.65 V).** Two **10 kΩ** resistors in series from AVCC to ground (R7, R8). The middle point is VREF; put a **10 µF** from VREF to ground.

**Check before going on**

1. With nothing plugged in, measure resistance from VIN to GND and from AVCC to GND. Neither should read near 0 Ω.
2. Plug the Teensy into its sockets and connect USB. Measure to GND:

| Point | Expect |
| --- | --- |
| VIN | 4.7–5.2 V |
| Radar 5 V line (after FB1) | Same as VIN |
| AVCC | 3.25–3.35 V |
| VREF | 1.62–1.68 V, about half of AVCC |

Anything else: unplug and check the regulator's orientation and the capacitor polarities.

## Step 5: Build the amplifier

*Using the beginner layout? This is [Phase 3](docs/BEGINNER_LAYOUT.md#phase-3-amplifier-buildmd-step-5).*

The two op-amp stages take the radar's microvolt signal up by 61–81 dB and filter it to the 0.5–13 kHz speed band. Every stage idles at VREF (1.65 V), which is what the check at the end confirms.

The MCP6022 pins, notch at the top, counting anticlockwise from pin 1 (top left): **1** OUT A, **2** −IN A, **3** +IN A, **4** GND, then up the right side **5** +IN B, **6** −IN B, **7** OUT B, **8** VDD.

1. **Op-amp power.** Solder the 8-pin socket on the centre line. Pin 8 to **AVCC**, pin 4 to ground, with a **100 nF** and a **10 µF** from pin 8 to ground, right at the socket.
2. **Stage 1 (gain 101).**
    - **C1** (1 µF) from a radar-input pad at the board's far edge to pin 3.
    - **R1** (100 kΩ) from pin 3 to VREF.
    - **R3** (100 kΩ) between pins 1 and 2, with **Cf1** (120 pF C0G) right across it.
    - **R2** (1 kΩ) from pin 2 to **C2** (330 nF), and C2's other leg to ground.
3. **Stage 2 (gain 11–111).**
    - A wire from pin 1 straight to pin 5; no capacitor is needed between the stages.
    - **R5** (10 kΩ) in series with the **RV1** trimmer, from pin 7 to pin 6. Use the trimmer's wiper and one end, so it acts as a variable resistor.
    - **Cf2** (120 pF C0G) from pin 6 to pin 7.
    - **R4** (1 kΩ) from pin 6 to **C3** (330 nF), and C3's other leg to ground.
4. **ADC filter.** **R6** (1 kΩ) from pin 7 to the Teensy's **A0** (pin 14), and **C5** (10 nF C0G) from the A0 end of R6 to ground, as close to the Teensy as you can.
5. Turn RV1 to its **lowest resistance**, which is the lowest gain. You'll raise it during bench testing.

**Check before going on:** insert the MCP6022, plug in the Teensy and connect USB, with the radar still disconnected. Measure to ground:

| Point | Expect |
| --- | --- |
| Pin 3 | 1.60–1.70 V |
| Pin 1 (stage 1 out) | 1.60–1.70 V |
| Pin 7 (stage 2 out) | 1.55–1.75 V |
| A0 | Same as pin 7 |

A pin stuck near 0 V or 3.3 V means a wiring mistake in that stage, usually a feedback resistor on the wrong pin or a missing ground on C2 or C3.

## Step 6: Wire the radar, screen and buttons

*Using the beginner layout? This is [Phase 4](docs/BEGINNER_LAYOUT.md#phase-4-radar-screen-and-buttons-buildmd-step-6).*

Solder wires straight to each module's pins; Dupont connectors are too tall for the case. The radar sits just past the far end of the board, so its wires are short. The screen and buttons live in the lid, so theirs are about 8 cm to let the lid open.

![Wiring overview: signal chain and power rails](docs/wiring-overview.png)

The two amplifier stages (highlighted) are the only part that handles the tiny radar signal; everything else is power and the Teensy's own pins.

| From | To | Wire length |
| --- | --- | --- |
| CDM324 **VCC** | Radar 5 V line (after FB1) | 3–5 cm |
| CDM324 **GND** | Ground | 3–5 cm, twisted with IF |
| CDM324 **IF** | Radar input pad at C1 | As short as reach allows |
| OLED **GND** | Ground | ~8 cm |
| OLED **VCC** | Teensy **3.3V** pin, not AVCC | ~8 cm |
| OLED **SCL** | Teensy pin **19** | ~8 cm |
| OLED **SDA** | Teensy pin **18** | ~8 cm |
| Left button (◀) | Teensy pin **2** and ground | ~8 cm |
| Right button (▶) | Teensy pin **3** and ground | ~8 cm |

1. **Check the CDM324's labels.** Its three pins are marked on the module; go by the markings, not by position.
2. **Power the screen from the Teensy's 3.3 V pin.** Its switching noise then stays off AVCC, which feeds the amplifier.
3. **Mount the buttons in the rear cover first**, threaded body from the outside and nut on the inside, then solder their wires.
4. **Get the buttons the right way round.** Left and right swap when you look at the cover from the inside. The button with the arrow pointing left, as seen from the screen side, goes to pin 2.
5. Button ground wires go to the Teensy's GND, not the analog ground. No resistors are needed; the firmware turns on the Teensy's internal pull-ups.

## Step 7: Load the firmware and bench test

These tests prove each part of the signal chain on the bench, before anything is closed up. Options are switched by editing the `#define` lines near the top of `radar_gun.ino` and uploading again.

1. **Upload.** Open `radar_gun/radar_gun.ino` and click **Upload**. Open **Serial Monitor** at 115200 baud. You should see `RadarGun ready. Calibration factor 1.0000.`, and the screen shows `WARMUP` then `READY` within a second.
2. **Check the resting level.** Set `PRINT_LEVELS 1` and upload. With the radar connected and nothing moving in front of it, each line should show a mean of about 2048 (2000–2100), with min and max only a few dozen counts either side.
3. **Tone test (electronics only).** Temporarily lift the CDM324's IF wire. Connect a phone's headphone output through a **100 kΩ** resistor to the radar input pad, with a **1 kΩ** from that pad to ground; that cuts the phone's signal about 100 times. Play a **6,475 Hz** tone from a tone-generator app at low volume, in bursts of about a second. Each burst should log `PITCH #n 90.0 mph`, give or take 0.2. Then reconnect the IF wire.
4. **First motion.** Set `PRINT_FRAMES 1` and upload. Flick your hand fast or swing a stick 1–2 m in front of the radar's face; lines with speeds over 20 mph should appear. Slow movements shouldn't register, because anything under 20 mph is ignored.
5. **Set the gain.** Turn RV1 up a little at a time until fast motion registers from about 5 m away. Stop at the first sign of either of these, then back RV1 off slightly:
    - readings appear when nothing is moving, or
    - the resting min or max reaches 0 or 4095.
6. **Test throw.** Toss a ball firmly at the radar from a few metres. The screen should show the speed in large digits with `#1` above it.
7. Set `PRINT_FRAMES` and `PRINT_LEVELS` back to **0** and upload again.

## Step 8: Assemble the case

The radar and board go in the front shell, the screen and buttons in the rear cover, and four screws close it. The USB end is the bottom of the gun and the radar end is the top.

1. **Radar module.** Drop the CDM324 into its pocket at the top of the front shell, antenna side down against the thin window. Lay a strip of foam tape across its back, then clamp it with a printed strap and two **M3 × 6** screws. Snug them, don't crush the module.
2. **Board.** Lower the perfboard onto its side rails, USB end toward the notch at the bottom. The USB socket should line up with the notch, and a cable should plug in without the board moving.
3. **Screen.** In the rear cover, lay the OLED face down over the window, header pins toward the top of the case. Check the lit area is centred in the window, put foam tape over its components and clamp it with the second strap and two **M3 × 6** screws.
4. **Buttons.** These were fitted in step 6; check the nuts are tight.
5. **Close up.** Fold the cover over, tucking the screen and button wires so none sit under the lip. The fins inside the cover rest on the board's edges and hold it down. Fit the four **M3 × 10** countersunk screws.
6. **Power on.** Plug in USB. The screen should show `WARMUP`, then `READY`. Tap a button: with no pitches yet it shows `NO PITCHES`.

## Step 9: Calibrate

One car test corrects for your radar module's exact frequency, which can make an uncalibrated gun read up to about 0.5% off. The result is saved in the gun and survives power-off, so you only do this once.

**You need** a car with cruise control, a phone GPS speed app, an empty straight road or parking lot, and ideally a second person.

1. Set the gun on a box, tripod or cone at the roadside, **no more than 3 m from the car's path**, aimed straight along the road. Nobody stands in the car's path.
2. **Hold both buttons for 2 s.** The screen shows `CALIBRATE  runs 0`.
3. Drive past on cruise control at 25–45 mph and keep going until well past the gun. Toward it, away from it, or both all work.
4. Once the car has gone, the screen shows that run's speed, such as `run 35.14 > GPS`. If it shows `not steady` or `too short`, drive past again. Tap ◀ to discard the last run.
5. Do **three or more** runs. The large number is their average.
6. **Tap ▶** and set the true speed from the GPS app (not the speedometer, which usually reads high). Tap ◀ or ▶ to change it by 0.1, or hold to change it by 1.
7. **Hold both buttons for 2 s** to save. The screen shows `SAVED x0.9960`, with your own factor.

Notes:

- Holding both buttons before you've entered a speed cancels and changes nothing.
- `CHECK SPEED` means the entry would shift the factor more than 3%. That's almost always a typo, so correct it and hold both again.
- The gun works out the angle near the roadside itself, which is why the 3 m limit is all you need to watch.
- Calibrate at roughly the temperature you'll use it in.

## Step 10: Use it

For the truest top speed, stand **behind the pitcher**, aimed at the catcher, in line with the throw. The ball is then closest and fastest when the gun first sees it, so its limited range only cuts off the slow end. Behind the catcher also works, but expect it to read a few mph low unless you fit the horn.

**Power.** Without the battery option, it runs on USB: plug it into a power bank. It draws roughly 170 mA (an estimate), so a 5,000 mAh bank lasts about 20 hours. Some banks switch off under light loads; if yours cuts out after a few seconds, try another.

**Aiming.** Keep the gun in line with the ball's path. At 10° off it reads 1.5% low, and at 20° off, 6% low.

**Buttons**

| Do this | What happens |
| --- | --- |
| Throw | The speed shows large, with its pitch number |
| Tap ◀ | Step back to an older pitch, with how long ago it was |
| Tap ▶ | Step forward; past the newest returns to live |
| Hold ◀ | Session summary: top, average, count, last 5 |
| Hold ▶ | Back to live |
| Hold ◀, 4 s | Switch between AUTO and TRIGGER mode |
| Hold both, 2 s | Calibration |

A new pitch always jumps back to live. The gun keeps the last 50 pitches **until it loses power**.

**Trigger mode.** In AUTO mode (the default) the gun records every throw, including throws back to the pitcher. In TRIGGER mode it records only when you ask: on the live screen, **hold ▶ while the ball is in the air** and let go once it's caught. The screen shows `ARMED` while you hold. Anything thrown while ▶ isn't held is ignored, and one hold keeps one pitch (the faster, if it sees two). The mode is remembered after power-off.

**Downloading.** Before unplugging, open `tools/download.html` in desktop Chrome or Edge, plug the gun into the computer and click **Connect**. It lists the pitches with clock times and saves them as a CSV. From any serial terminal, `list`, `csv` and `clear` do the same jobs.

**Field log.** The pitch list is lost at power-off, but the gun also saves a short entry for every pitch and near miss to its memory, which keeps it. After a session on a power bank, plug into a computer, open **Serial Monitor** and type `log`; `log clear` empties it. The README's "Field log" section explains the columns.

## Troubleshooting

Work down the signal chain: power, resting level, tone test, then the radar. Each check in steps 4 to 7 narrows down where a fault is.

| Symptom | Likely cause | Fix |
| --- | --- | --- |
| Upload never starts | Charge-only cable, or the Teensy isn't in program mode | Use a data cable; press the Teensy's white button once |
| Screen stays blank, but Serial works | SDA and SCL swapped; address isn't 0x3C; SH1106 screen | Swap pins 18 and 19; try `0x3D` in `oled.begin`; buy an SSD1306 module |
| Resting mean far from 2048 | VREF divider or op-amp wiring | Re-measure step 5's table; check pin 8 power and the C2 and C3 grounds |
| Tone test reads nothing | Gain too low, or the input path is broken | Raise the phone volume a little; check C1 and stage 1 |
| Readings appear when nothing is moving | Gain too high, or noise from the supply | Turn RV1 down; check FB1 and FB2 and the single ground point. If that doesn't stop them, raise `cfg.snrDb` (near the end of `setup()` in `radar_gun.ino`) from 11 to 13, or 15 as a last resort |
| Nothing registers from the radar, but the tone test works | Radar unpowered, or the IF wire is on the wrong pin | Measure 5 V at the CDM324; check its pin labels |
| Only reads up close | That's the bare module's range | Turn up the gain, stand behind the pitcher, or fit the horn |
| Reads a few mph low | Angle, or the ball was only seen late in flight | Get in line with the throw; stand behind the pitcher |
| Buttons work the wrong way round | Pins 2 and 3 swapped | Swap the two wires, or swap `kBtnPrev` and `kBtnNext` in the sketch |
| `CHECK SPEED` when saving calibration | GPS speed typo | Correct the number and hold both again |
| Every calibration run says `not steady` | Speed wandered, or the gun was too far from the path | Use cruise control; keep within 3 m of the car's path |

## Optional: add the horn

A copper-lined printed horn narrows the beam and roughly doubles the useful range, which matters if you want to stand behind the catcher. Build the gun without it first and see whether you need it.

1. **Print** `front_shell_horn.stl` in place of `front_shell.stl`, plus one horn: `horn_48.stl` (about 20 dBi, narrower beam) or `horn_36.stl` (about 17–18 dBi, easier to aim). Both gain figures are estimates from the horn formula, not measurements.
2. **Check the opening.** The horn shell has a 23 mm square opening in front of the module. Make sure it clears the antenna patches on your CDM324's face.
3. **Line the horn.** Cover the four inside faces with 2" copper foil tape, overlapping about 2 mm onto the neighbouring faces. Burnish it flat. Each face is a trapezoid:

| Horn | Narrow end | Wide end | Length along the face |
| --- | --- | --- | --- |
| `horn_48` | 23 mm | 48 mm | 46.7 mm + 3 mm straight throat |
| `horn_36` | 23 mm | 36 mm | 35.6 mm + 3 mm straight throat |

4. **Fit it.** Replace the radar strap's two M3 × 6 screws with **2× M3 × 16 screws and 2 nuts**. They run from the horn's flange through the case wall, the bosses and the strap, with the nuts on the strap.
5. **Re-check the gain.** The horn also strengthens nearby reflections, so turn RV1 down if readings appear when nothing is moving.

The horn doesn't change the module's frequency, so there's no need to recalibrate.

## Optional: built-in battery

The battery version charges through its own USB port and runs about 4 hours per 1,000 mAh of battery (an estimate from the roughly 170 mA draw). The case gets a bay under the board and grows from 29.8 to 39.3 mm thick; its length and width stay the same. Decide before step 1, because it changes the front shell you print and adds wiring in step 6.

**Extra parts** (prices in `shopping.md`)

- Adafruit **PowerBoost 1000C**: LiPo charger, 5 V boost and load sharing on one board
- 1S 3.7 V LiPo with a protection circuit and a JST-PH plug, **no larger than 40 × 43 × 8 mm**, such as an "803040" (about 1,000 mAh)
- SS12D00-style mini slide switch
- 2× 1 MΩ resistors and a 100 nF capacitor

**Changes to the build**

1. **Step 1:** print `front_shell_battery.stl` instead of `front_shell.stl` (or `front_shell_horn_battery.stl` with the horn). The rear cover and straps don't change.
2. **Cut the Teensy's VIN–VUSB pads.** They're on the underside; PJRC's pinout card marks them "cut to separate VIN from VUSB, if using battery or external power". Skip this and USB power fights the battery booster. After cutting, check there's no continuity between VIN and VUSB.
3. **PowerBoost.** Its **5V** output goes to the Teensy's **VIN** pin and its **GND** to ground. Everything that took power from VIN before still does.
4. **Switch.** Wire the switch's middle pin and one end pin to the PowerBoost's **EN** and **GND**. Closing the switch pulls EN to ground, which turns the 5 V off. The PowerBoost still charges the battery while it's switched off.
5. **Battery gauge.** From the PowerBoost's **BAT** pin, a **1 MΩ** resistor to the Teensy's **A1** (pin 15), then a **1 MΩ** from A1 to ground and a **100 nF** from A1 to ground. Set `BATTERY 1` near the top of `radar_gun.ino`.
6. **Battery.** Check the plug's polarity against the PowerBoost's markings before connecting it; many batteries from other sellers are wired the opposite way round.
7. **Assembly.** The PowerBoost sits on its ribs at the bottom of the bay, with its micro-USB socket in the lower opening of the bottom wall. The battery goes in the space beyond the divider, and the switch drops into the pocket in the right-hand rail, actuator through the slot (a dab of hot glue holds it). Then the board goes on its rails as usual.

**Using it**

- **Charge** through the **lower** USB port, on the PowerBoost. Charging works whether the gun is switched on or off; a 1,000 mAh battery takes roughly 1–2 hours.
- **Connect to a computer** through the **upper** port, on the Teensy, for uploads and downloads. **Switch the gun on first**: with the pads cut, that port no longer powers the Teensy.
- **Battery level** shows in the top-right corner of the live, summary and message screens, in 5% steps. It reads high while charging. Below 3.45 V the gun shows `LOW BATTERY`; type `bat` in a serial terminal for the exact voltage.
