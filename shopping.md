# Shopping List

Everything needed to build the radar gun and its case. Prices are US single-unit prices as listed in November 2026, before shipping and tax. Entries marked *(est.)* weren't checked and are rough guesses.

**Total: about $55–60 for the parts, plus about $10–30 for the optional horn and $30–35 for the optional built-in battery.** Add shipping, and the kits at the end if you don't already have a parts drawer.

You'll also need a soldering iron, a 3D printer, and filament (PLA or PETG, about 75 g, or about 105 g with the horn).

---

## Main parts

| Qty | Item | Part number | Price | Where |
|---|---|---|---|---|
| 1 | Teensy 4.0 | — | $23.80 | [PJRC](https://www.pjrc.com/store/teensy40.html), [RobotShop](https://www.robotshop.com/products/teensy-40-usb-microcontroller-development-board), [Envistia Mall](https://envistiamall.com/products/pjrc-teensy-4-0-imxrt1062-microcontroller-development-board) |
| 1 | Pin headers + sockets for the Teensy (2× 14-pin each) | — | $2.36 | [PJRC](https://www.pjrc.com/store/) |
| 1 | CDM324 24 GHz radar module | CDM324 | $10–18 | [Abra Electronics](https://abra-electronics.com/sensors/sensors-proximity-en/mw-sens-1-125ghz-microwave-radar-automatic-face-recognition-cdm324.html) $12.69, or eBay ~$9.60 + $8 shipping from China |
| 1 | 0.96" SSD1306 OLED, 128×64, I²C | — | ~$5.50 | Amazon (DIYmall 2-pack, $10.99), eBay |
| 2 | 7 mm panel-mount momentary push button, normally open (PBS-110 style) | — | ~$1 each *(est.)* | Amazon or eBay packs of 10 for ~$6–8 *(est.)*, Tayda, DigiKey |

- **Teensy price:** PJRC sometimes runs a Black Friday sale. Their 2024 sale had the Teensy 4.0 at $16.99.
- **Teensy headers:** the sockets let you pull the Teensy out, and the case is sized for them. If you solder the Teensy straight to the board, change one setting in the enclosure (see `enclosure/README.md`).
- **CDM324:** this is the only part that's hard to get from a big US distributor.
- **OLED:** check the listing says SSD1306, not SH1106, since the firmware is written for the SSD1306. Get the I²C version with 4 pins (GND, VCC, SCL, SDA).
- **Buttons:** get *momentary* (not latching), *normally open*, with a 7 mm threaded body and nut. Check the listing's depth below the panel is 15 mm or less.

## Chips

| Qty | Item | Part number | Price | Where |
|---|---|---|---|---|
| 1 | Dual op-amp, 8-pin DIP | MCP6022-I/P | ~$1.86 | DigiKey `MCP6022-I/P-ND`, Mouser `579-MCP6022IP` |
| 1 | 3.3 V regulator, TO-92 | MCP1700-3302E/TO | ~$0.50 | DigiKey `MCP1700-3302E/TO-ND`, Mouser `579-MCP1700-3302E/TO`, Tayda $0.72 |
| 1 | 8-pin DIP socket | — | ~$0.20 *(est.)* | DigiKey, Mouser, Tayda |

## Resistors (¼ W, 1% metal film)

| Qty | Value | Used as |
|---|---|---|
| 2 | 100 kΩ | R1, R3 |
| 3 | 10 kΩ | R5, R7, R8 |
| 3 | 1 kΩ | R2, R4, R6 |
| 1 | 100 kΩ trimmer pot (single-turn or multi-turn) | RV1, stage 2 gain |

About $2–3 in total *(est.)*, or nothing if you have a resistor kit.

## Capacitors

| Qty | Value | Type | Used as |
|---|---|---|---|
| 1 | 1 µF | Film or X7R ceramic | C1, input coupling |
| 2 | 330 nF | Film or X7R ceramic | C2, C3 |
| 2 | 120 pF | **C0G / NP0** ceramic | Cf1, Cf2 |
| 1 | 10 nF | **C0G / NP0** ceramic | C5, at the ADC pin |
| 3 | 10 µF | Electrolytic, 10 V or more | VREF and supply decoupling |
| 3 | 100 nF | Ceramic | Supply decoupling |
| 1 | 100 µF | Electrolytic, 10 V or more | At the CDM324 |

About $3–4 in total *(est.)*.

**Get C0G (also called NP0) for the 120 pF and 10 nF parts.** They set the filters, and cheap ceramic types change value with temperature and voltage. Many cheap kits leave C0G out, so check.

## Other electronics

| Qty | Item | Price | Where |
|---|---|---|---|
| 2 | Ferrite bead, about 600 Ω at 100 MHz, through-hole | ~$0.50 *(est.)* | DigiKey, Mouser |
| 1 | 5 × 7 cm double-sided perfboard | $1.69 each, or ~$7 for a 7-pack | [Addicore](https://m.reach.dog/shop/addicore/products/5-x-7cm-perfboard-double-sided-and-through-hole-plated), [Electronix Express](https://www.elexp.com/products/double-sided-breadboard-5x7cm-7pk) ($6.95 for 7), Amazon |
| — | Hookup wire (26–30 AWG, silicone or solid) | ~$5 *(est.)* | Anywhere |
| 1 | Micro-USB cable (Teensy 4.0 is micro-B) | You likely have one | |
| 1 | USB power bank | You likely have one | |

## Case hardware

| Qty | Item | Used for |
|---|---|---|
| 4 | M3 × 10 countersunk screw | Lid |
| 4 | M3 × 6 screw (any head) | Radar and OLED clamps |
| — | Thin double-sided foam tape | Under the clamps |

**With the horn**, add 2× M3 × 16 screws and 2× M3 nuts. They replace two of the M3 × 6 screws.

An M3 countersunk screw and nut kit covers all of these. Look for one with 6, 10 and 16 mm lengths, which run about $10–15 on Amazon *(est.)*. You'll use the leftovers on future projects.

## Built-in battery (optional)

About $30–35 extra. Skip this section to run the gun from a USB power bank instead.

| Qty | Item | Price | Where |
|---|---|---|---|
| 1 | Adafruit PowerBoost 1000C (LiPo charger + 5 V boost, load sharing) | $19.95 | [Adafruit 2465](https://adafruit.com/products/2465), Jameco ($19.49), Pi Shop |
| 1 | 1S 3.7 V LiPo, protected, JST-PH plug, **max 40 × 43 × 8 mm** (e.g. "803040", ~1,000 mAh) | ~$8–12 *(est.)* | Adafruit, Amazon |
| 1 | SS12D00-style mini slide switch | ~$0.20 *(est.)* | DigiKey, Tayda, Amazon packs |
| 2 | 1 MΩ resistor | cents | With the other resistors |
| 1 | 100 nF ceramic capacitor | cents | With the other capacitors |

- **Battery size:** the bay is 40 mm long, 43 mm wide and 8 mm deep; check the battery's listed size, not just its capacity.
- **Battery plug:** check the polarity against the PowerBoost before plugging in. Many third-party LiPos are wired the opposite way to Adafruit's boards.
- **Why the PowerBoost 1000C:** the smaller Adafruit bq25185 charger/boost board's boost converter can stall if more than 200 mA is drawn the instant it turns on, and the gun is close to that.

## Horn (optional, for range)

| Qty | Item | Price | Where |
|---|---|---|---|
| 1 | Copper foil tape with **conductive adhesive**, 2" (50 mm) wide | ~$10–30 | [SparkFun PRT-13828](https://www.sparkfun.com/copper-tape-conductive-adhesive-2-50ft.html) $29.95 (50 ft); Amazon or Walmart ~$10 for 33 ft |

- **Width:** buy the 2" width, since each inside face of the 48 mm horn is up to 48 mm wide and one strip covers it.
- **Adhesive:** conductive adhesive is better, but plain copper tape also works if you overlap the seams.
- **Aluminium tape:** aluminium HVAC tape from a hardware store also works.

---

## Starter kits (if you don't have a parts drawer)

| Item | Price |
|---|---|
| ¼ W 1% resistor assortment | ~$10 *(est.)* |
| Ceramic capacitor assortment that includes C0G values | ~$10–15 *(est.)* |
| Electrolytic capacitor assortment | ~$8–10 *(est.)* |
| Solderless breadboard and jumper wires, for testing before soldering | ~$10 *(est.)* |

---

## Where to order

- **One distributor order for the small parts.** DigiKey or Mouser covers the chips, sockets, resistors, capacitors, ferrite beads and trimmer in one order. Shipping is usually free over a minimum, so filling the cart from one place saves the most. [digikey_bom.csv](digikey_bom.csv) lists them all by manufacturer part number, with a few spares; upload it to DigiKey's BOM Manager (digikey.com/BOM) and check any line it can't match.
- **Teensy:** buy from PJRC or an authorized reseller (RobotShop, Envistia Mall, SparkFun, Adafruit). Avoid marketplace listings at very high or very low prices.
- **CDM324:** Abra if you want it quickly from North America, or AliExpress or eBay if you can wait 2–3 weeks.
- **OLED, perfboard, tape, screws:** Amazon is fastest. Buy multi-packs, since spares cost almost nothing.

## Sources for the prices

- Teensy 4.0: [RobotShop](https://www.robotshop.com/products/teensy-40-usb-microcontroller-development-board), [Envistia Mall](https://envistiamall.com/products/pjrc-teensy-4-0-imxrt1062-microcontroller-development-board), [PJRC Black Friday 2024 page](https://pjrc.com/store/blackfriday2024.html) (normal prices for the board and headers)
- CDM324: [Abra Electronics](https://abra-electronics.com/sensors/sensors-proximity-en/mw-sens-1-125ghz-microwave-radar-automatic-face-recognition-cdm324.html), [eBay listing](https://www.ebay.com/itm/375555274065)
- MCP6022 distributor prices: [electronicsdatasheets.com](https://www.electronicsdatasheets.com/manufacturers/microchip-technology-ltd/parts/mcp6022-i-p)
- MCP1700 distributor prices: [electronicsdatasheets.com](https://www.electronicsdatasheets.com/manufacturers/microchip-technology-ltd/parts/mcp1700-3302e-to), [Tayda](https://www.taydaelectronics.com/mcp1700-positive-voltage-regulator-microchip-to-92.html)
- Perfboard: [Addicore via reach.dog](https://m.reach.dog/shop/addicore/products/5-x-7cm-perfboard-double-sided-and-through-hole-plated), [Electronix Express](https://www.elexp.com/products/double-sided-breadboard-5x7cm-7pk)
- Copper tape: [SparkFun](https://www.sparkfun.com/copper-tape-conductive-adhesive-2-50ft.html), [Walmart](https://www.walmart.com/ip/994683011)
- OLED: Amazon DIYmall 2-pack listing (via [hackster.io](https://hackster.io/products/buy/21377))
