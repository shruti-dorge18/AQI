# Operation AQI

Operation AQI is an air-quality monitoring project intended to collect particulate and environmental measurements, retain readings during connectivity outages, forward supported data to a server and CIDCO, and present current conditions on a P10 RGB LED display.

The repository currently contains ESP32 sensor-acquisition firmware and project documentation. The server, display-update mechanism, and CIDCO integration are not implemented here yet; interface details that have not been verified are called out rather than assumed.

## System overview

```text
PMS5003 + SHT20
       |
       v
ESP32 (sensor acquisition and local queue)
       |
       v
Server (planned: storage, latest readings, CIDCO forwarding)
       |
       v
HUIDU HD-A3L -> HD-R712 -> 24 P10 RGB modules (planned display)
```

The sensor box is intended to connect through a COFE router. The display side is intended to use a FYBER FY4G-03A router. Network reachability between the two sides still needs verification.

## Measurements and shared data

The current scope is:

- PM2.5 and PM10 from the PMS5003
- Temperature and relative humidity from the SHT20
- A timestamp for each reading

The internal ESP32-to-server data format is described in [`shared/data_format.md`](shared/data_format.md). This is not the CIDCO payload. CIDCO field mapping, units, endpoint, authentication, and error handling must follow the approved integration specification; unmeasured values must not be fabricated.

The target display information is PM2.5, PM10, temperature, relative humidity, date and time, and project name.

## Repository layout

| Path | Contents |
| --- | --- |
| `firmware/esp32/` | ESP-IDF project and ESP32 firmware |
| `firmware/esp32/main/main.c` | Sensor initialization, Wi-Fi/NTP setup, and periodic acquisition loop |
| `firmware/esp32/main/pms5003.c` | PMS5003 UART frame parsing and particulate readings |
| `firmware/esp32/main/sht20.c` | SHT20 I2C readings, CRC check, and unit conversion |
| `firmware/esp32/main/aqi_storage.c` | SPIFFS-backed reading log and NVS acknowledgement cursor |
| `shared/data_format.md` | Proposed internal sensor record format and data-handling rules |
| `docs/requirements/system_requirements.md` | System objectives and functional requirements |
| `docs/architecture/system_architecture.md` | Planned sensor, server, and display data flow |
| `docs/hardware/hardware_inventory.md` | Hardware inventory and interface details to verify |
| `docs/integration/README.md` | Reserved for integration notes; currently empty |
| `docs/testing/test_plan.md` | Testing requirements and plan |
| `server/` | Reserved server area; no server implementation is present |
| `display/` | Reserved display area; no display-control implementation is present |
| `scripts/` | Reserved scripts area; no scripts are present |
| `CONTRIBUTING.md` | Branch and contribution workflow |

## Firmware status and behavior

The ESP32 firmware currently:

- Initializes the SHT20, PMS5003, and SPIFFS/NVS storage.
- Reads both sensors every 60 seconds.
- Starts station-mode Wi-Fi and NTP synchronization.
- Saves valid sensor readings locally once the clock passes the firmware's validity threshold.
- Limits the queue to 600 records and provides APIs to read and acknowledge queued readings.
- Checks stored records with a CRC and avoids automatically formatting SPIFFS after a mount failure.

At the one-minute sampling interval, 600 records represent a nominal ten hours of capacity. The current firmware does **not** transmit readings to a server or drain the queue; network upload and acknowledgement integration remain to be implemented. Firmware timestamps are stored as Unix seconds; the shared document describes the intended API representation as ISO 8601 UTC.

The current sensor pin assignments are PMS5003 UART1 RX GPIO 16/TX GPIO 17 at 9600 baud, and SHT20 I2C SDA GPIO 21/SCL GPIO 22 at address `0x40`. These assignments and the exact ESP32 board must be checked against the actual hardware before deployment.

## Build the ESP32 firmware

Install and configure Espressif's ESP-IDF toolchain for the target board, then open an ESP-IDF terminal. Wi-Fi credentials are deliberately excluded from version control in `firmware/esp32/main/wifi_config.h`; provide a local header defining `WIFI_SSID` and `WIFI_PASSWORD` before building. Do not commit credentials.

From the firmware directory:

```bash
cd firmware/esp32
idf.py set-target esp32
idf.py build
```

The project has no committed `sdkconfig`; configure project options for the actual board as needed. Confirm the ESP-IDF version and hardware configuration against the target before flashing or deploying.

## Planned components and open integration work

- **Server:** receive and store readings, handle retries/duplicates, expose the latest valid data, and forward the approved fields to CIDCO. No server code is currently present.
- **Display:** automatically update live readings using a verified HD-A3L interface. The controller-to-server update mechanism remains unconfirmed; no display-control code is currently present.
- **Hardware:** verify the ESP32 board and wiring, sensor interfaces, P10 resolution/power, and network routing. See [`docs/hardware/hardware_inventory.md`](docs/hardware/hardware_inventory.md).
- **Reliability and validation:** test sensor readings, local queue recovery, network outage behavior, server receipt, CIDCO mapping, and end-to-end display updates. See [`docs/testing/test_plan.md`](docs/testing/test_plan.md).

## Contributing

Follow [`CONTRIBUTING.md`](CONTRIBUTING.md): work on `main`, pull with fast-forward only before editing, keep commits focused, and never commit credentials or local environment files.