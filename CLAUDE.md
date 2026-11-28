# Notes for Claude

## Keep the build guide in sync

Any change that affects how the gun is built (parts, wiring, pins, case files, firmware options, calibration or test steps) must update all of these in the same piece of work:

1. `BUILD.md` in this repo
2. The Google Doc "RadarGun Build Guide":
   https://docs.google.com/document/d/(removed)/edit
   (document ID `(removed)`). Edit it in place with the Google Docs connector; never recreate it, so the link stays the same.
3. `shopping.md` and `README.md` too, where the change touches parts or the circuit.
4. `PRINTING.md` too, where the change touches the case files or print settings (it repeats BUILD.md step 1 for whoever prints the case).

The Google Doc follows BUILD.md section for section; keep their wording matched.

## Tests

```
g++ -O2 -std=c++17 test/test_dsp.cpp -o /tmp/t_dsp && /tmp/t_dsp
g++ -std=gnu++17 -Itest/stub -I. test/test_ui.cpp -o /tmp/t_ui && /tmp/t_ui
g++ -std=gnu++17 -Itest/stub -I. test/test_battery.cpp -o /tmp/t_bat && /tmp/t_bat
```
