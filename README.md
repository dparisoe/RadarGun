# DIY Baseball Radar Gun

<p align="center"><img src="docs/photos/ready.jpg" alt="The finished radar gun: a black 3D-printed case with an OLED showing READY, and red ◀ and blue ▶ buttons" width="360"></p>

A Teensy 4.0, a 24 GHz CW Doppler module, a two-stage op-amp, and an FFT.

```
CDM324 ─► Stage 1 (40 dB) ─► Stage 2 (21–41 dB) ─► RC filter ─► Teensy A0
                                                                  │
                                    25 kHz ADC ─► 1024-pt FFT ─► OLED / Serial
```

Doppler at 24.125 GHz is **71.95 Hz per mph**: 90 mph → 6.48 kHz, and 130 mph → 9.35 kHz.

---

**Building one?** Follow the step-by-step [BUILD.md](BUILD.md).

**New to electronics?** [docs/BEGINNER_LAYOUT.md](docs/BEGINNER_LAYOUT.md) gives every part an exact hole on the board, with drawings of both sides and a tick-box checklist. No circuit diagram needed. The gun in the photos was built from it.

<p align="center"><a href="docs/BEGINNER_LAYOUT.md"><img src="docs/layout/layout_front.svg" alt="Beginner layout, parts side: every part drawn in its holes on the 5 × 7 cm perfboard" width="300"></a></p>

> **Safety and the law.** The gun transmits at 24 GHz the whole time it's powered. The CDM324 puts out only a few milliwatts, but don't hold it against your eye or point it at someone's face from close range, and switch it off when you're not measuring. In many countries the 24.00–24.25 GHz band is open to low-power devices like this one without a licence, but the rules vary, and adding a horn antenna raises the effective radiated power. Check your local rules before you use it. You build and use it at your own risk; see [LICENSE](LICENSE).

## Photos

The first finished gun.

| | | |
|---|---|---|
| <img src="docs/photos/auto-mode.jpg" alt="Holding ◀ shows AUTO MODE" width="260"> | <img src="docs/photos/trigger-mode.jpg" alt="Holding ◀ again shows TRIGGER MODE" width="260"> | <img src="docs/photos/no-pitches.jpg" alt="Browsing with no pitches stored shows NO PITCHES" width="260"> |
| Hold ◀ for 4 s: AUTO mode | Hold it again: TRIGGER mode | Browsing before any pitches |
| <img src="docs/photos/back.jpg" alt="The plain radar window side of the case" width="260"> | <img src="docs/photos/side.jpg" alt="Side view of the case showing its depth" width="260"> | |
| The radar window side: aim this at the pitch | Side view | |

## Parts

For prices and where to buy, see [shopping.md](shopping.md).

| Ref | Part | Notes |
|---|---|---|
| — | CDM324 (or IPM-165) | 24.125 GHz, 5 V, about 40 mA |
| — | Teensy 4.0 | 3.3 V ADC, **not 5 V tolerant** |
| U1 | MCP6022 (dual) | Rail-to-rail I/O, 10 MHz GBW, runs on 3.3 V |
| U2 | MCP1700-3.3 | Separate quiet 3.3 V rail for the analog section |
| FB1, FB2 | Ferrite bead (600 Ω @ 100 MHz) | |
| R1 | 100 k | |
| R2, R4 | 1 k | Gain-setting |
| R3 | 100 k | |
| R5 | 10 k | In series with RV1 |
| RV1 | 100 k trimmer | Stage 2 gain |
| R6 | 1 k | ADC drive and anti-alias filter |
| R7, R8 | 10 k | VREF divider |
| C1 | 1 µF film or X7R | Input coupling |
| C2, C3 | 330 nF film or X7R | Sets the 480 Hz high-pass |
| Cf1, Cf2 | 120 pF **C0G** | Sets the ~13 kHz low-pass |
| C5 | 10 nF C0G | At the ADC pin |
| C6 | 10 µF | VREF |
| — | 100 µF + 100 nF | At the CDM324 |
| — | 10 µF + 100 nF | At U1 and U2 |
| — | SSD1306 128×64 I²C OLED | Optional |
| — | 5×7 cm perfboard | The printed case in `enclosure/` is sized for it |
| — | 2× 7 mm panel-mount momentary push buttons | Browse the pitch history |

---

## Circuit

### Power

```
USB 5V (Teensy VIN) ──FB1──┬── CDM324 VCC
                           ├── 100µF ── GND
                           └── 100nF ── GND

USB 5V ── U2 MCP1700-3.3 ──FB2──┬── AVCC (U1 V+)
                                ├── 10µF ── GND
                                └── 100nF ── GND

AVCC ── R7 10k ──┬── R8 10k ── GND
                 │
                 VREF (1.65 V) ── C6 10µF ── GND
```

### Stage 1: gain 101 (40 dB), high-pass 480 Hz, low-pass 13 kHz

```
CDM324 IF ── C1 1µF ──┬──────────── U1A (+)
                      └── R1 100k ── VREF

U1A (−) ──┬── R3 100k ──┬── U1A OUT
          │             └── Cf1 120pF ── (to U1A OUT, i.e. across R3)
          └── R2 1k ── C2 330nF ── GND
```

### Stage 2: gain 11–111 (21–41 dB), DC-coupled

Stage 1's output already sits at VREF, so it feeds Stage 2 directly with no coupling capacitor.

```
U1A OUT ─────────────────────── U1B (+)

U1B (−) ──┬── R5 10k ── RV1 100k ──┬── U1B OUT
          │                         └── Cf2 120pF across (R5+RV1)
          └── R4 1k ── C3 330nF ── GND
```

### ADC drive and anti-alias

```
U1B OUT ── R6 1k ──┬── Teensy A0
                   └── C5 10nF ── GND        (16 kHz pole)
```

### Buttons

```
Teensy pin 2 ── button PREV (left)  ── GND
Teensy pin 3 ── button NEXT (right) ── GND
```

The firmware turns on the internal pull-ups, so no resistors are needed. Run the button GND wires back to the Teensy's GND pin, not to the analog ground.

Tie the CDM324 GND, analog GND and Teensy GND together at **one point** near the Teensy.

**Why it's built this way**
- The Rg–C network to ground gives each stage a DC gain of 1, so the output idles at VREF and offsets never get amplified.
- The two 480 Hz high-pass poles knock out hum, arm motion, and people walking (under about 7 mph).
- There are three low-pass poles at 13–16 kHz in front of the 25 kHz sampler, enough to stop aliasing.
- The total gain range is 61–81 dB.

---

## Firmware

| File | What it does |
|---|---|
| `radar_gun.ino` | Sampling ISR, screens, buttons, serial commands |
| `doppler_dsp.h` | FFT, detection, and the pitch tracker (pure C++) |
| `pitch_history.h` | The last 50 pitches, kept in RAM until power-off |
| `tools/download.html` | Browser page that downloads the pitches over USB |
| `calibration.h` | Car-test calibration: fits each drive-by to get the true speed |
| `test/test_dsp.cpp` | DSP simulation test: `g++ -O2 -std=c++17 test/test_dsp.cpp -o t && ./t` |
| `test/test_ui.cpp` | Sketch test (history, buttons, screens, serial): `g++ -std=gnu++17 -Itest/stub -I. test/test_ui.cpp -o u && ./u` |
| `test/test_battery.cpp` | Battery option test: `g++ -std=gnu++17 -Itest/stub -I. test/test_battery.cpp -o b && ./b` |

**Libraries:** Adafruit_SSD1306 and Adafruit_GFX (only if `USE_OLED 1`).
**Board:** Teensy 4.0, CPU 600 MHz.

**How it detects a pitch**
1. An IntervalTimer samples A0 at 25 kHz into a ring buffer.
2. Every 10.24 ms, the code takes the last 1024 samples, removes DC, applies a Hann window, and runs the FFT.
3. Each bin is compared with its own learned noise floor, so steady hums don't count. Bins near a detected target are frozen out of the noise update.
4. The strongest bin over threshold (11 dB) is refined with Gaussian interpolation and converted to mph.
5. Consecutive agreeing detections form an event, and it takes at least 5 of them (about 50 ms) to count as a pitch. A pitch in view lasts hundreds of milliseconds, while stray echoes and electrical blips last a few frames. The event reports the peak of a running median-of-3, which rejects single-frame glitches.
6. A tone that stays in the same bin longer than 2.5 s (fan, fluorescent ballast, motor) is absorbed into the noise floor and never reported.

**Simulated results (from `test/test_dsp.cpp`)**
- Accuracy is within 0.25 mph from 22 to 120 mph, with a realistic drag slowdown modeled. Readings run about 0.2 mph low because the first frames are smeared over 41 ms.
- There were zero false pitches in 120 s of noise, and none when a strong fan switched on. Even at a 10 dB threshold, 600 s of noise gave none, and a strong 20 ms blip is never reported (with the old 3-frame rule it was, every time).
- Detection is reliable down to about −9 dB per-sample SNR. Below that, it catches the ball late in flight and reads low, then drops out.

### Simulator

`sim/radar_sim.cpp` runs the real `radar_gun.ino` on a Windows PC, without the hardware. A simulated CDM324 signal (pitches with drag, an optional fan hum, a car drive-by) feeds the sampling ISR. The OLED is drawn in the terminal and the buttons are on the keyboard. Build it from the repo root with MinGW g++:

```
g++ -O2 -std=gnu++17 -D_USE_MATH_DEFINES -Isim/stub -Itest/stub -I. sim/radar_sim.cpp -o radar_sim.exe
radar_sim.exe            (interactive)
radar_sim.exe --demo     (throws three scripted pitches, prints the screens and exits)
```

| Key | Does |
|---|---|
| `p` / `r` | Throw a pitch at the set speed / at a random 55–95 mph |
| `+` `-` / `[` `]` | Pitch speed ±1 / ±5 mph |
| `a` `d` | Tap PREV / NEXT |
| `A` `D` | Hold PREV (session summary) / NEXT (back to live) |
| `b` | Hold both for 2 s (enter calibration, save, cancel) |
| `m`, `t` | Hold PREV 4 s (AUTO / TRIGGER mode); hold the trigger and throw a pitch |
| `c`, `<` `>` | Car drive-by for calibration, car speed ±1 mph |
| `n`, `g` `G` | Fan hum on/off, signal strength down/up |
| `:` | Type a serial command (`list`, `csv`, `log`, `cal 1.01`, `clear`, `mode trigger`) |
| `q` | Quit |

---

## Power

By default the gun runs from USB: a power bank in the field, roughly 170 mA (an estimate). For a built-in battery (Adafruit PowerBoost 1000C and a LiPo, about 4 hours per 1,000 mAh, case 39.3 mm thick), see "Optional: built-in battery" in [BUILD.md](BUILD.md) and set `BATTERY 1`.

## Using it

The gun keeps the **last 50 pitches** while it's on. They're lost at power-off, so download them before you unplug.
To keep a different number, change `kHistorySize` in `radar_gun.ino`; each pitch uses about 20 bytes of RAM.

**Screen and buttons**

| Do this | What happens |
|---|---|
| Throw | The new speed shows large, with its pitch number (`#12`) |
| Tap **◀ (left)** | Step back to an older pitch. The top line shows `< #11 (11 of 12) >` and the bottom shows how long ago it was |
| Tap **▶ (right)** | Step forward. Tapping past the newest pitch returns to live |
| Hold **◀** | Session summary: top speed, average, pitch count, average of the last 5 |
| Hold **▶** | Back to live |
| Hold **◀** for 4 s | Switch between AUTO and TRIGGER mode (see below) |
| Hold **both** for 2 s | Calibration (see below) |

A new pitch always jumps back to live so you never miss a reading. After 30 s without a button press, the screen also returns to live.

**AUTO and TRIGGER modes**

In **AUTO** mode (the default) every pitch is recorded, including throws back to the pitcher and warm-up tosses. In **TRIGGER** mode only the pitches you choose are kept:

- On the live screen, **hold ▶ while the ball is in the air**. The screen shows `ARMED` until it sees the pitch, then the speed.
- Let go once it's caught. A pitch still counts if you let go just as it arrives (up to 0.5 s after).
- Anything thrown while ▶ isn't held is ignored, so throws back to the pitcher don't fill the history.
- One hold keeps one pitch. If it sees two in one hold, it keeps the faster.

The top line of the live screen shows `TRIGGER` or `ARMED` in this mode. ◀ and both-buttons work as before, and in browse ▶ still steps forward. The mode is saved and survives power-off. From a serial terminal, `mode` shows it and `mode auto` / `mode trigger` set it. Trigger mode doesn't change range; it only chooses which pitches are kept.

**Downloading**

- **Browser:** open `tools/download.html` in desktop Chrome or Edge, plug the gun in by USB, and click **Connect**. It lists the pitches with clock times and saves them as CSV. The gun has no clock, so the page works out each pitch's time from how long ago it was thrown.
- **Any serial terminal** (Arduino Serial Monitor, 115200 baud):
  - `list` shows a readable table, newest first, with top, average and last-5.
  - `csv` prints the history as CSV, oldest first.
  - `clear` deletes the history.

**Field log**

The gun also writes a short entry for every event to the Teensy's EEPROM, which survives power-off. Use it after a session on a power bank: plug into a computer afterwards and type `log` in a serial terminal. `log clear` empties it.

```
boot  time     kind  mph    SNR  frames    ms
   5   0:12:05  P     78.4   24      38   390
   5   0:12:41  N     45.3   14       3    31
```

- **boot** is the power-on number, so sessions can be told apart. **time** counts from that power-on.
- **kind:** `P` a pitch it recorded; `I` a pitch it ignored in TRIGGER mode (trigger not held, or slower in the same hold); `N` a near miss, an event of 3–4 frames that was too short to count as a pitch. Single noise frames aren't logged.
- It holds the last 103 entries; when full, the oldest are overwritten.

For tuning: a `P` when nothing was thrown is a ghost. `N` entries when you did throw mean the 5-frame rule is turning down faint pitches. SNR shows the headroom on real pitches. A 90 mph pitch seen for its whole flight is about 45 frames, so far fewer means it was only picked up late.

Writing to flash stops the Teensy for a moment, sampling included. So entries wait in RAM until nothing is being tracked and the trigger isn't held, and the frames that overlap a write are skipped.

## Bring-up

1. **Before connecting the CDM324**, set `PRINT_LEVELS 1`. The ADC mean should read about 2048 (VREF).
2. **Connect the module** and wave your hand at it. With `PRINT_FRAMES 1` you should see nothing, because a hand is under the 20 mph floor. Flick your hand fast, or swing a stick, to get readings.
3. **Set the gain.** Start RV1 low, then turn it up until the noise floor in `PRINT_LEVELS` is a few counts of jitter at rest. Back it off if a close throw clips at 0/4095. Light clipping still reads correctly, since the frequency survives, but it adds harmonics.
4. **Check the electronics.** Play a 6,475 Hz tone into stage 1. It should read 90.0 mph. This checks the amp and firmware, not the radar module itself, so still calibrate as described below.
5. **Aim it.** Put the gun directly behind the catcher, or behind the pitcher, in line with the ball's path. At 10° off it reads 1.5% low, and at 20° off it reads 6% low. If you can't get in line, set `cfg.cosineAngleDeg`.

---

## Calibration

The CDM324's carrier can be anywhere from 24.0 to 24.25 GHz. Speed scales directly with it, so an uncalibrated gun can read up to about 0.5% off (±0.5 mph at 100 mph). One car test, done on the gun itself, fixes that for your module. The result is saved in the Teensy's EEPROM and survives power-off.

**What you need:** a car with cruise control, a phone GPS speed app, and an empty straight road or large parking lot. Two people make it easier.

**Setting up:** put the gun on a tripod, box or cone at the side of the road, **no more than 3 m from the car's path**, aimed straight along it. **Nobody stands in the car's path.**

**On the gun**

1. **Hold both buttons for 2 s.** The screen shows `CALIBRATE  runs 0`.
2. **Drive past the gun** on cruise control (25–45 mph) and keep going until you're well past it. Coming toward it, going away, or both all work. While the car is in view, the screen shows the speed it's tracking.
3. When the car has gone, the screen shows the run's speed, for example `run 35.14 > GPS`. If it says `not steady` or `too short`, just drive past again.
4. **Repeat** for 3 or more runs. The big number is the average of the runs so far. Tap **◀** to throw away the last run.
5. **Tap ▶** to enter the true speed, read from the GPS app (not the speedometer, which usually reads high). It starts at the gun's own reading:
   - tap ◀ / ▶ to change it by 0.1
   - hold ◀ / ▶ to change it by 1 (it repeats while held)
6. **Hold both buttons for 2 s** to save. The screen shows `SAVED x0.9960` (your factor), then returns to normal.

Holding both buttons before entering a speed cancels without changing anything. If the factor comes out more than 3% from 1.0, the gun shows `CHECK SPEED` and stays on the entry screen, since that's almost always a typo or a GPS glitch rather than the module.

**How it handles the angle:** next to the gun the car is seen at an angle and reads low. Instead of throwing those readings away, the gun fits each run to the exact curve a car at constant speed makes as it passes, and gets the true speed and the distance to the car's path from that. In simulation this recovered a 0.4% carrier error to within 0.03% with the gun anywhere from 0.5 to 3 m from the path, and whether the car was seen from 15 m or 170 m away. At 5 m from the path it drifted to about 0.2%, which is why 3 m is the limit above.

**How it handles stray readings:** calibration listens at 13 dB even when pitches use a lower threshold (`kCalMinSnrDb`), because a car is a strong target. Any noise that still gets through is thrown out before the fit. A car's reading changes smoothly, so readings are grouped into unbroken stretches, and only a stretch of at least 5 agreeing readings counts as the car. A lone stray can't start a run or show `too short`, can't pull the car's stretch off course, and can't hold a finished pass open. A stray that lands right on the car's stretch is dropped if it doesn't match its neighbours. In simulation, with strays in up to 10% of frames, every drive-by was still accepted once and the factor moved by at most 0.003%.

**From a computer (Serial Monitor):**
- `cal` shows the current factor.
- `cal 0.9960` sets it directly.
- `cal reset` goes back to 1.0.

The gun prints each run's details (speed, misfit, distance to the path) while you calibrate.

**Notes**
- **Temperature:** the module's frequency may drift with temperature, so calibrate at roughly the temperature you'll use it in.
- **Default factor:** `CALIBRATION` in `radar_gun.ino` is only used until a calibration has been saved.

---

## Range

A bare CDM324's patch antenna is broad, and a baseball reflects very little, so expect roughly 5–10 m of reliable range at first (a rough estimate, not measured). That's enough from behind the catcher, though the release point will be at the edge.

Ways to extend range, in order of payoff:
- **A horn antenna** on the module. A small 3D-printed horn lined with copper tape, or a commercial 20 dBi K-band horn, gives the biggest range gain.
- **The detection threshold, `cfg.snrDb`.** It is set to 11 dB, about 20% more range than 13 dB (range goes with the fourth root of SNR). With the old 3-frame rule, 11 dB gave ghost readings on our gun from short blips; the 5-frame rule rejects those. If you still see ghosts, raise it to 12 or 13.
- **A quieter front end.** Use an OPA2365 or AD8656 in stage 1, and keep the IF lead under 2 cm or shielded.
- **A longer FFT** (`kN = 2048`) for more processing gain. The trade-off is coarser time resolution.

## Known limits

- The CDM324 is single-channel, so it can't tell incoming from outgoing. It will also read a throw back to the pitcher.
- If a fan switches on, pitches thrown in the next ~2.5 s may be missed while it's being absorbed.
- If the gun only catches the ball late in flight (out of range at release), it reads the slower late speed, just like a commercial gun at its limit.

## Enclosure

A 3D-printable case is in `enclosure/`. See `enclosure/README.md`.

## License

MIT, for everything in this repo: firmware, tests, tools, case files and docs. See [LICENSE](LICENSE).
