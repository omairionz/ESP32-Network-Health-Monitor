# ESP32 Network Health Monitor

An ESP32 device that continuously monitors a home network and diagnoses whether problems are local, ISP-related, or DNS-related.

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/images/Page_1.jpg" width="100%" alt="Breadboard Network Monitor displaying network information." />
    </td>
    <td width="50%" align="center">
      <img src="docs/images/Perfboard_Front.jpg" width="100%" alt="Perfboard Network Monitor displaying latency information." />
    </td>
  </tr>
</table>

## What it does
- Pings three targets every 2 seconds: The Gateway (router), `1.1.1.1` (Cloudflare), and `google.com`.
- Names the likely location and reason for a failure by comparing which targets respond and which do not.
- Shows the live results on three OLED screens across four pages with red, yellow, and green LEDs for overall health.
- Logs network outages with their duration and cause, and attempts to reconnect to WiFi automatically.

## How it diagnoses problems

The reason for including a specific diagnosis rather than just stating `THE INTERNET IS DOWN!` is that it can mean several things. Each target that is being pinged sits one step farther from the monitor, so the first one to fail can show where the connection path breaks. 

| Target | What it tests | If it fails while the targets above it work |
|---|---|---|
| The Gateway (router) | Wi-Fi and the local network | The problem is local: Wi-Fi or the router |
| `1.1.1.1` - Cloudflare (by IP address) | The path past the router | The connection beyond the router is down, likely the ISP |
| `google.com` (by name) | DNS lookup, plus one specific service | DNS or that service is failing |

## The four pages

A tactile pushbutton cycles through the pages, and the onboard blue LED blinks to show a page change. After 60 seconds without a press, the OLEDs return to page 1.

### Page 1: Overview

WiFi status and signal strength, IP and gateway address, DNS server, 2.4 GHz channel, connection up time, and WiFi drop count.

<p align="center">
  <img src="docs/images/Page_1.jpg" alt="Page 1: Wi-Fi, network, and device information." width="100%">
</p>
Page 1: Wi-Fi, network, and device information.

### Page 2: Individual Target Latency

One screen per target, with its health, average latency, jitter, packet loss, and latency threshold before the connection is considered `DEGRADED`. The overall diagnosis runs along the bottom.

<p align="center">
  <img src="docs/images/Page_2.jpg" alt="Page 2: latency, jitter, and packet loss for each target." width="100%">
</p>
Page 2: latency, jitter, and packet loss for each target.

### Page 3: Latency Graphs for each Target

The last 60 pings to each target. The dashed line marks that target's latency limit, and a gap in the line is a lost ping. The vertical scale adjusts automatically.

<p align="center">
  <img src="docs/images/Page_3.jpg" alt="Page 3: latency history graph for each target." width="100%">
</p>
Page 3: latency history graph for each target.

### Page 4: Network Statistics and Outage Log

Minimum, average, and maximum latency since boot, packet loss since boot, recent jitter, and the last three outages with how long ago they ended, their duration, and their cause.

<p align="center">
  <img src="docs/images/Page_4.jpg" alt="Page 4: lifetime latency, stability, and outage history." width="100%">
</p>
Page 4: lifetime latency, stability, and outage history.

## Health Rules
 
### Health of each target
 
Average latency and packet loss are calculated over the **last 20 pings**, which is about 40 seconds of data. One slow reply barely moves the average, but a real problem shows up quickly.
 
| State | Rule |
|---|---|
| `UNKNOWN` | Fewer than 3 pings recorded, or the latest result is more than 10 seconds old |
| `OFFLINE` | 3 lost pings in a row. Stays OFFLINE until 3 pings in a row succeed |
| `DEGRADED` | Packet loss of 10% or more, or average latency above the target's limit |
| `HEALTHY` | None of the above |
 
| Target | Latency threshold | Why |
|---|---|---|
| Gateway | 30 ms | It is one wireless hop away, so even a small delay points to a local problem |
| `1.1.1.1` | 100 ms | Traffic has to cross the ISP's network |
| `google.com` | 150 ms | The route and the responding server can vary, so it gets the most room |

Why 3 in, 3 out? A single lost ping is normal on Wi-Fi. Requiring three losses to enter OFFLINE and three successes to leave it (hysteresis) stops the status from flickering on an unstable connection.
 
After an outage, a target usually goes from `OFFLINE` to `DEGRADED` before it reaches `HEALTHY`, because the lost pings are still inside the 20-ping window.
 
### Overall diagnosis
 
The rules are checked from top to bottom, and the first match wins. Local causes come first because a local failure makes every target beyond it fail too.
 
| Order | Condition | Diagnosis | LED |
|---|---|---|---|
| 1 | Wi-Fi is not connected | `WIFI DISCONNECTED` | Red |
| 2 | Gateway is OFFLINE | `LOCAL NETWORK` | Red |
| 3 | 1.1.1.1 **and** google.com are OFFLINE | `INTERNET DOWN` | Red |
| 4 | Any target is UNKNOWN | `CHECKING` | Yellow |
| 5 | Only 1.1.1.1 is OFFLINE | `CLOUDFLARE UNREACHABLE` | Yellow |
| 6 | Only google.com is OFFLINE | `GOOGLE UNREACHABLE` | Yellow |
| 7 | Any target is DEGRADED, or Wi-Fi signal is below -70 dBm | `DEGRADED` | Yellow |
| 8 | None of the above | `INTERNET OK` | Green |
 
The LEDs always show overall health, regardless of which page is on screen. When the health state changes, the new color blinks three times.

## Software architecture
 
The firmware runs three FreeRTOS tasks across the ESP32's two cores.
 
- **Why is it split this way?** A ping blocks until a reply arrives or it times out, which takes about a second. If all three targets are down, one round takes several seconds. In a single loop, that would freeze the screens and the button during an outage. Running the pings on their own core keeps the display responsive.
- **Why does the button have its own task?** Redrawing three screens takes time. A separate, higher-priority task counts presses during a redraw, so none are missed.
- **How is data shared safely?** A mutex stops one task from reading results while another is halfway through writing them. The ping task never holds the mutex while waiting for a reply; it holds it only while storing results and updating health. The display code copies what it needs, releases the mutex, and then draws from the copy.
- **How is history stored?** Each target has a 128-entry ring buffer. New results overwrite the oldest ones, so memory use stays fixed for as long as the device runs.

## Hardware

The build powered off, showing the ESP32, three OLEDs, LEDs, button, and wiring.

<p align="center">
  <img src="docs/images/Off.jpg" alt="The breadboard build powered off, showing the ESP32, three OLEDs, LEDs, button, and wiring." width="100%">
</p>

### Pin map
 
| Component | Signal | GPIO | Notes |
|---|---|---|---|
| OLED 1 | SDA | 21 | Hardware I2C |
| OLED 1 | SCL | 22 | Hardware I2C |
| OLED 2 | SDA | 18 | Software I2C |
| OLED 2 | SCL | 19 | Software I2C |
| OLED 3 | SDA | 32 | Software I2C |
| OLED 3 | SCL | 33 | Software I2C |
| Green LED | Anode, through a resistor | 25 | On when HIGH |
| Yellow LED | Anode, through a resistor | 26 | On when HIGH |
| Red LED | Anode, through a resistor | 27 | On when HIGH |
| Button | Other side to GND | 13 | Internal pull-up, reads LOW when pressed |
| Blue LED | Onboard | 2 | Blinks on each button press |
 
The OLEDs are powered from the ESP32's 3.3 V pin, and all grounds are connected together.
 
### Parts for Breadboard Build
 
| Qty | Part |
|---|---|
| 1 | ESP32 development board (30-pin, USB-C) |
| 3 | 0.96" SSD1306 OLED, 128x64, I2C |
| 3 | LED (green, yellow, red) |
| 3 | 330 Ω resistor |
| 1 | Tactile Push button |
| 2 | Breadboard |
| 1 | Jumper Wire Kit |
| 1 | USB-C data cable |

### Parts for Perfboard Build
 
| Qty | Part |
|---|---|
| 1 | ESP32 development board (30-pin, USB-C) |
| 3 | 0.96" SSD1306 OLED, 128x64, I2C |
| 3 | LED (green, yellow, red) |
| 3 | 330 Ω resistor |
| 1 | Tactile Push button |
| 1 | 7x9 cm Perfboard |
| 2 | 40-pin female socket headers |
| 1 | Hookwire set OR jumper wires from kit |
| 1 | Soldering kit |
| 1 | USB-C data cable |
| 1 | USB-C Wall Charger (optional) |

See the [Bill of Materials](hardware/BOM.md) for more details.

### Perfboard

The same breadboard network monitor built on a perfboard.

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/images/Perfboard_Front.jpg" width="100%" alt="Perfboard Network Monitor displaying latency information." />
    </td>
    <td width="50%" align="center">
      <img src="docs/images/Perfboard_Back.jpg" width="100%" alt="Backside of the Perfboard build displaying wiring and connections." />
    </td>
  </tr>
</table>

Powered over USB-C from a computer or any 5V USB wall charger.

### KiCad

The ESP32 network health monitor was also converted into a KiCad schematic to potentially design and manufacture a PCB.

<p align="center">
  <img src="hardware/Schematic.png" alt="KiCad schematic to be later used to design and manufacture a PCB." width="100%">
</p>

### Design notes
 
**Three screens with the same address.** All three OLEDs use I2C address `0x3C`. Two devices with the same address can't be controlled separately on one bus, so each screen has its own pair of pins.
 
**One hardware bus, two software buses.** The ESP32 has two hardware I2C controllers, so the original plan was to use both. The second screen stayed blank because U8g2's second hardware bus was not supported on this setup. OLEDs 2 and 3 now use software I2C, where the CPU toggles the pins itself. The trade-off is slower redraws and more CPU time. That is acceptable here because the screens refresh once per second and the pings run on the other core.

**Modular.** The ESP32 and all three OLED displays are mounted to the perfboard using female socket headers, allowing each module to be easily removed for updates, maintenance, or replacement.

 
## Build it yourself
 
1. **Wire the hardware** using the pin map above.
2. **Install the [Arduino IDE](https://www.arduino.cc/en/software).**
3. **Add the ESP32 board package.** Open **File > Preferences** and add this to **Additional boards manager URLs**:
   ```
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
   Then open the **Boards Manager** and install **esp32** by Espressif Systems.
4. **Install the libraries** from the **Library Manager**:
 
   | Library | Author | Tested version |
   |---|---|---|
   | U8g2 | oliver | 2.36.19 |
   | ESPping | dvarrel | 1.0.5 |
 
   Tested with ESP32 board package version 4.0.0
5. **Clone this repository:**
   ```
   git clone https://github.com/omairionz/ESP32-Network-Health-Monitor.git
   ```
6. **Add your Wi-Fi details.** In `firmware`, copy `secrets_example.h` to `secrets.h` and fill it in with your own information:
   ```cpp
   #pragma once

   const char* WIFI_SSID = "WIFI_SSID";
   const char* WIFI_PASSWORD = "WIFI_PASSWORD";
   ```
   The network must be 2.4 GHz.
7. **Upload.** Open `esp32-network-health-monitor.ino`, select **ESP32 Dev Module** and your port, and click **Upload**.
8. **Note** The firmware must be in `esp32-network-health-monitor/esp32-network-health-monitor.ino`. In essence, the folder of the file must match the filename.
 
On startup, the green, yellow, and red LEDs each light for half a second as a self-test. Connection details are printed to the Serial Monitor at 115200 baud.

## Known limitations
 
- **Ping only.** Some servers ignore pings, and a successful ping doesn't prove that websites load.
- **DNS failures aren't separated from Google failures.** Both appear as `GOOGLE UNREACHABLE`. A cached DNS result can also briefly hide a DNS problem.
- **Sampling slows during outages.** When every ping times out, samples are about 3 seconds apart instead of 2, or longer if a DNS lookup is slow to fail.
- **The outage log is lost on reboot.** Nothing is saved to flash memory, and only the last three outages are listed.
- **2.4 GHz Wi-Fi only.** The ESP32 has no 5 GHz radio.
- **No enterprise Wi-Fi.** Networks that need a username and password, such as eduroam, are not supported.
 
## Future work
 
- Time DNS lookups and HTTP requests separately, to catch cases where pings work but websites are slow
- Serve a web dashboard from the ESP32
- Send readings to AWS for long-term history and alerts
- Save the outage log to flash, with real timestamps from NTP
- Design a custom PCB and an enclosure

## License
 
Released under the [MIT License](LICENSE).















