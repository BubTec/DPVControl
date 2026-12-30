# Parts list and weights

Rebuild of the Aquazepp LT30: original parts, upgrade parts, weight distribution, dimensions and shopping list.
Replaces the former `Teileliste.xlsx`.

## Weight summary

| Position | Original (g) | Upgrade (g) | Difference (g) |
|---|---:|---:|---:|
| Rear | 7,594 | 9,580 | +1,986 |
| Middle | 15,120 | 11,180 | -3,940 |
| Front | 1,710 | 2,660 | +950 |
| **Total** | **24,424** | **23,420** | **-1,004** |

The upgrade is about 1 kg lighter, with more weight at the rear and front and less in the middle.
The original scooter is listed with a total weight of 24,000 g; the sum of its parts is 424 g higher.

> The spreadsheet showed 100 g (original) and 1,050 g (upgrade) for the front, because its formulas left out the
> nose cone (1,610 g). The table above includes it.

## Original parts

| Part | Weight (g) | Position |
|---|---:|---|
| Motor 12 V, 300 W, 3500 rpm | 2,200 | Rear |
| Lamp | 100 | Front |
| Lead-acid battery 12 V, 33 Ah | 11,000 | Middle |
| Electronics | 414 | Rear |
| Screws | 120 | Middle |
| Handles | 780 | Rear |
| Tail section | 4,200 | Rear |
| Tube | 4,000 | Middle |
| Nose cone | 1,610 | Front |
| **Total** | **24,424** | |

## Upgrade parts

| Part | Weight (g) | Position |
|---|---:|---|
| Li-ion battery | 5,600 | Middle |
| Brushless motor 48 V, 2000 W, 4500 rpm | 4,700 | Rear |
| LED lamp | 600 | Front |
| Handle | 300 | Rear |
| Electronics | 300 | Front |
| Motor controller (VESC) | 150 | Front |
| Battery screws | 270 | Middle |
| Battery case | 540 | Middle |
| Emergency stop | 90 | Middle |
| Magnetic switches | 160 | Middle |
| Ring gear | 280 | Rear |
| Cables | 300 | Middle |
| Relay | 100 | Rear |
| Fuse | 100 | Middle |
| Screws (reused) | 120 | Middle |
| Tail section (reused) | 4,200 | Rear |
| Tube (reused) | 4,000 | Middle |
| Nose cone (reused) | 1,610 | Front |
| **Total** | **23,420** | |

## Dimensions and mechanics

| Item | Value |
|---|---|
| Gear ratio | 1:5 |
| Propeller speed without load (original motor) | 700 rpm |
| Shaft thread | M6, left-hand |
| Shaft steps | 7.8 mm and 12 mm |
| Tube, outside | 22.44 cm (see note) |
| Tube, inside | 20 cm (see note) |
| Battery tube | 25 cm |
| Motor tube | 16 cm |
| Motor cover | 6 cm |
| Front | 13 cm |

> **To be measured:** the spreadsheet called the two tube values *circumference*. They are probably *diameters*,
> because the tube seal in the shopping list is 210 mm wide.

## Shopping list

Links checked on 2026-12-30. "Not verified" means that the shop blocks automated checks, so open the link yourself.

| Part | Specification | Link | Status |
|---|---|---|---|
| Shaft seal | 10 mm x 1 mm (size from a separate entry without link) | [eBay](https://www.ebay.de/itm/265634840181) | Not verified |
| Ball bearing, stainless steel | S6001-2RS, 12 x 28 x 8 mm | [Amazon](https://www.amazon.de/dp/B00OV13F4C) | Available |
| Deep groove ball bearing | 6001-Z, 12 x 28 x 8 mm | [Kugellager-Express](https://www.kugellager-express.de/rillenkugellager-6001-z-12x28x8-mm) | Not verified |
| Tube seal | EPDM, 210 x 3 mm | [Hydraulikdichtungen24](https://www.hydraulikdichtungen24.de/) | Shop start page only |
| Thread locker | Loctite 243, medium strength | [Amazon](https://www.amazon.de/dp/B00Y8DOMCC) | Available |
| Grease for the ring gear | Liqui Moly LM 47 with MoS2 | [Amazon](https://www.amazon.de/dp/B00295CR0U) | Available |
| Battery | 48 V Li-ion e-bike battery (page title: 20 Ah) | [Amazon](https://www.amazon.de/dp/B08LVLPVJ5) | Available, see below |
| Motor | Brushless, 48 V, 2000 W | [Amazon](https://www.amazon.de/dp/B0857HSF2P) | **Page no longer exists** |
| Motor controller | Flipsky Mini FSESC6.7, see [VESC](VESC/README.md) | [AliExpress](https://de.aliexpress.com/item/1005003432486308.html) | Not verified |
| Battery connector | XT90-S | [Amazon](https://www.amazon.de/dp/B07NW9RX9M) | Available |
| Motor connector | MR60, 3-pin | [Amazon](https://www.amazon.de/dp/B07ZQN1V63) | Available |
| Lamp LED | Lumileds L2C5-50701211F1900, 5000 K | [Mouser](https://www.mouser.de/ProductDetail/Lumileds/L2C5-50701211F1900) | Not verified |
| Lamp MOSFET | IRFZ44N, see [wiring](wiring.md#lamp) | [Infineon](https://www.infineon.com/part/IRFZ44N) | Available |

**Battery capacity:** the linked battery has 20 Ah, but the saved VESC configuration is set to 24 Ah. Check which
one is installed.

**Not in the original list, but used by the firmware or the build:** ESP32 NodeMCU board, DHT22 (AM2302), LED strips
(WS2812B), beeper, reed switches and magnets, leak sensors, main fuse, relay, main switch and the lamp driver
(a datasheet for the Mean Well NLDD-1050HW is stored in this folder).
