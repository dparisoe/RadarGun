# Notes for Claude

## Keep the build guide in sync

Any change that affects how the gun is built (parts, wiring, pins, case files, firmware options, calibration or test steps) must update all of these in the same piece of work:

1. `BUILD.md` in this repo
2. `shopping.md` and `README.md` too, where the change touches parts or the circuit.
3. `PRINTING.md` too, where the change touches the case files or print settings (it repeats BUILD.md step 1 for whoever prints the case).

`radar_gun/doppler_dsp.h`, `radar_gun/calibration.h` and `radar_gun/pitch_history.h` are copies of the top-level headers (Arduino only compiles files inside the sketch folder). Change both copies together; CI checks that they match.

## Tests

```
g++ -O2 -std=c++17 test/test_dsp.cpp -o /tmp/t_dsp && /tmp/t_dsp
g++ -std=gnu++17 -Itest/stub -I. test/test_ui.cpp -o /tmp/t_ui && /tmp/t_ui
g++ -std=gnu++17 -Itest/stub -I. test/test_battery.cpp -o /tmp/t_bat && /tmp/t_bat
```
