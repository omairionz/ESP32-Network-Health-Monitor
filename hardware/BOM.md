# Bill of Materials (BOM)

Bill of materials for the ESP32 Network Health Monitor breadboard prototype.

## KiCad Schematic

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

| Qty. | Item | Specification / description |
|---|---|---|
| 1 | ESP32 development board (30-pin, USB-C) | ESP-WROOM-32 module and USB-C connector (Hosyond ESP32 ESP-32S, CP2102) |
| 3 | OLED display modules | 0.96-inch, 128 × 64 pixel, 4-pin I²C OLED modules |
| 3 | LED (green, yellow, red) | Standard 3 mm or 5 mm indicator LED |
| 3 | 330 Ω resistor | 330 Ω, ¼ W; one resistor in series with each external status LED |
| 1 | Tactile Push button | Normally-open tactile pushbutton |
| 2 | Solderless breadboards | ELEGOO 830-point breadboards |
| 1 | Jumper Wire Kit| Breadboard jumper wires in suitable lengths. No Dupont connector leads are required |
| 1 | USB Data Cable | USB-C data cable for powering and programming the ESP32 development board |

## Perfboards and Soldering

| Qty. | Item | Specification / description |
|---|---|---|
| 1 | ESP32 development board (30-pin, USB-C) | ESP-WROOM-32 module and USB-C connector (Hosyond ESP32 ESP-32S, CP2102) |
| 3 | OLED display modules | 0.96-inch, 128 × 64 pixel, 4-pin I²C OLED modules |
| 3 | LED (green, yellow, red) | Standard 3 mm or 5 mm indicator LED |
| 3 | 330 Ω resistor | 330 Ω, ¼ W; one resistor in series with each external status LED |
| 1 | Tactile Push button | Normally-open tactile pushbutton |
| 1 | 7x9 cm Perfboard | General-purpose prototyping PCB kit for a soldered version of the circuit |
| 2 | Hookup wire | 22–26 AWG insulated wire for permanent point-to-point connections |
| 2 | Female Pin headers | 2.54 mm breakaway headers, if removable module connections are desired (highly recommended) |
| 1 | Soldering Kit | The kit should include a soldering iron, leaded or lead-free solder, solder sucker or desoldering wick, tweezers, rosin flux, a soldering stand, a wet sponge, and a wire stripper/cutter. You can also buy these items separately. |
| 1 | USB Data Cable | USB-C data cable for powering and programming the ESP32 development board |
| 1 | USB-C Wall Charger (optional) | USB-C wall charger to connect the monitor to a wall outlet |
| 1 | Enclosure | 3D printed or prebuilt Project enclosure sized to fit the ESP32 board, displays, and final assembly |
| As needed | Mounting hardware | Standoffs and screws suitable for the selected enclosure and board (optional) |

## Notes

- The ESP32 development board is specified as the **30-pin ESP-32S** version. Do not substitute a 38-pin board without checking the physical layout and pin mapping.
- The three external LEDs each require their own 330 Ω series resistor.
- The three OLED modules are separate items. Verify their exact controller, supply-voltage compatibility, and pin labels before wiring.
- The breadboards, jumper wires, and USB cable are build supplies rather than individually placed schematic components, so they do not have KiCad reference designators.
- Display references are shown as U2,U3,U4 and the pushbutton as SW1.
- Many of these components, including LEDs, resistors, and jumper wires, come inside of a bigger electronics kit. Otherwise, I would recommend buying the remaining components like the ESP32, OLEDs, and Perfboard, along with other equipment you may find useful, à la carte.
