# Operation AQI — Hardware Inventory

## Sensor box

| Component | Intended role | Interface/details to verify |
|---|---|---|
| ESP32 XXSR69 | Sensor acquisition, local storage and network transmission | Exact board/module identification and available interfaces |
| PMS5003 | PM2.5 and PM10 measurement | Power, UART wiring, baud rate and output format |
| SHT20 | Temperature and relative humidity measurement | Power, I2C address and wiring |
| COFE router | Sensor-box network connectivity | Wi-Fi configuration, SIM/network availability and coverage |

## Display system

| Component | Intended role | Interface/details to verify |
|---|---|---|
| FYBER FY4G-03A router | Display-side network connectivity | Network configuration and server reachability |
| HUIDU HD-A3L | LED display controller | Supported live-update method and network-control interface |
| HUIDU HD-R712 | LED receiving card | Ethernet connection, power and HUB75E connections |
| 24 P10 RGB modules | Display output, arranged 6 x 4 | Module resolution, scan mode, power requirements and wiring |

## Known HD-A3L details

- Supports LED display content management.
- Provides Ethernet connectivity to an HD-R-series receiving card.
- Supports Wi-Fi and LedArt application control.
- Supports XiaoHui Cloud remote management.
- Has a sensor input interface.
- Some features depend on the exact hardware version.

These features do not by themselves establish that an arbitrary external
server can push live text updates. The supported control interface must
be verified.

## Known HD-R712 details

- 12 HUB75E interfaces.
- Two Gigabit Ethernet ports.
- Maximum stated loading capacity of 262,144 pixels.
- Input voltage: 4.0–5.5 V DC.
- Stated power consumption: 5 W.

The complete display pixel load must be calculated using the actual
resolution of the P10 modules.

## Important implementation notes

1. Confirm the exact ESP32 board and available GPIO pins before wiring.
2. Verify voltage compatibility before connecting sensors.
3. Use an appropriate power supply for the LED display.
4. Keep router passwords and other credentials out of Git.
5. Do not assume that the sensor-box and display-side networks can
   communicate until routing and server reachability have been tested.
