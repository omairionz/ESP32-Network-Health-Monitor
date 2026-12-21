# Bill of Materials (BOM)

Bill of materials for the ESP32 Network Health Monitor breadboard prototype.

## Components

| KiCad reference | Qty. | Component | Specification / description |
|---|---:|---|---|
| U1 | 1 | 30-pin ESP32 development board | ESP-WROOM-32 module and USB-C connector (Hosyond ESP32 ESP-32S, CP2102). |
| U2,U3,U4 | 3 | OLED display modules | 0.96-inch, 128 × 64 pixel, 4-pin I²C OLED modules. |
| D1_RED1 | 1 | Red LED | Standard 5 mm indicator LED. |
| D1_YELLOW1 | 1 | Yellow LED | Standard 5 mm indicator LED. |
| D1_GREEN1 | 1 | Green LED | Standard 5 mm indicator LED. |
| R1,R2,R3 | 3 | Current-limiting resistors | 330 Ω, ¼ W; one resistor in series with each external status LED. |
| SW1 | 1 | Momentary pushbutton | Normally-open tactile pushbutton. |

## Breadboard and wiring

| KiCad reference | Qty. | Item | Specification / description |
|---|---:|---|---|
| N/A | 2 | Solderless breadboards | 830-point breadboards. |
| N/A | 1 set | Jumper wires | Breadboard jumper wires in suitable lengths. No Dupont connector leads are required. |
| N/A | 1 | USB cable | USB-C data cable for powering and programming the ESP32 development board. |

## Optional items for a permanent build

| KiCad reference | Qty. | Item | Specification / description |
|---|---:|---|---|
| N/A | 1 | Perfboard | General-purpose prototyping PCB for a soldered version of the circuit. |
| N/A | As needed | Hookup wire | 22–26 AWG insulated wire for permanent point-to-point connections. |
| N/A | As needed | Pin headers | 2.54 mm breakaway headers, if removable module connections are desired. |
| N/A | 1 | Enclosure | Project enclosure sized to fit the ESP32 board, displays, and final assembly. |
| N/A | As needed | Mounting hardware | Standoffs and screws suitable for the selected enclosure and board. |

## Notes

- The ESP32 development board is specified as the **30-pin ESP-32S** version. Do not substitute a 38-pin board without checking the physical layout and pin mapping.
- The three external LEDs each require their own 330 Ω series resistor.
- The three OLED modules are separate items. Verify their exact controller, supply-voltage compatibility, and pin labels before wiring.
- The breadboards, jumper wires, and USB cable are build supplies rather than individually placed schematic components, so they do not have KiCad reference designators.
- Display references are shown as U2,U3,U4 and the pushbutton as SW1.

## Purchasing checklist

- [ ] 1 × 30-pin ESP-32S development board (U1)
- [ ] 3 × 0.96-inch, 128 × 64 I²C OLED modules (U2,U3,U4)
- [ ] 1 × red LED (D1_RED1)
- [ ] 1 × yellow LED (D1_YELLOW1)
- [ ] 1 × green LED (D1_GREEN1)
- [ ] 3 × 330 Ω, ¼ W resistors (R1–R3)
- [ ] 1 × normally-open momentary pushbutton (SW1)
- [ ] 2 × 830-point solderless breadboards
- [ ] 1 set of breadboard jumper wires (no Dupont leads)
- [ ] 1 × USB-C data cable
