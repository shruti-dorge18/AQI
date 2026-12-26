
<div align="center">

# AQI – Air Quality Monitoring System

### ESP32-Based Air Quality Monitoring & IoT Communication Platform

An embedded IoT solution for particulate matter monitoring, environmental sensing, PM-based AQI computation, persistent data management, and secure cloud communication.

![Platform](https://img.shields.io/badge/Platform-ESP32-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![Framework](https://img.shields.io/badge/Framework-ESP--IDF-00979D?style=for-the-badge)
![Language](https://img.shields.io/badge/Language-Embedded%20C-00599C?style=for-the-badge&logo=c)
![Protocol](https://img.shields.io/badge/Protocol-MQTT-660066?style=for-the-badge)
![Storage](https://img.shields.io/badge/Storage-SD%20Card%20%7C%20LittleFS-4A90E2?style=for-the-badge)

</div>

---

## 1. Project Overview

The Air Quality Monitoring System (AQI) is an ESP32-based embedded monitoring solution designed to measure atmospheric particulate matter and environmental conditions, calculate a PM-based Air Quality Index (AQI), maintain historical measurements, and transmit collected data to a cloud-based MQTT broker.

The firmware integrates sensor drivers, FreeRTOS-based application scheduling, data-processing modules, persistent storage, Wi-Fi connectivity, and a local HTTP interface.

### Primary Objectives

- Monitor atmospheric PM2.5 and PM10 concentrations.
- Measure ambient temperature and relative humidity.
- Calculate PM-based AQI using configured CPCB breakpoint ranges.
- Maintain a rolling 24-hour particulate matter history.
- Store timestamped sensor readings in persistent local storage.
- Transmit pending records through secure MQTT communication.
- Provide local access to live readings and downloadable CSV records.
- Retain pending measurements during temporary network interruptions.
- Recover from sensor and storage initialisation failures.

---

## 2. System Architecture

The firmware follows a modular architecture in which individual components handle sensor acquisition, data processing, storage, and communication.

### High-Level Data Flow

```text
             ENVIRONMENTAL INPUT
                     |
          +----------+----------+
          |                     |
      PMS5003                 SHT20
          |                     |
       UART 1                 I2C
          |                     |
          +----------+----------+
                     |
                  ESP32
                     |
              Sensor Processing
                     |
          +----------+----------+
          |                     |
       PM2.5 / PM10         Temperature /
                            Humidity
          |
    24-Hour PM History
          |
    CPCB AQI Calculation
          |
      AQI Data Manager
          |
     +----+------------------+
     |                       |
 Local HTTP Interface    Persistent Storage
     |                       |
 Live JSON / Display     SD Card Queue
 CSV Export                  |
                             |
                      MQTT Upload Worker
                             |
                        MQTT over TLS
                             |
                         EMQX Cloud
```

### System Operation

1. ESP32 initialises the connected sensors and system peripherals.
2. PMS5003 collects particulate matter readings over a 55-second averaging window.
3. Valid PM2.5 and PM10 frames are averaged.
4. SHT20 provides temperature and relative humidity.
5. Valid particulate measurements are maintained in a persistent rolling 24-hour history.
6. AQI is calculated when sufficient historical measurements are available.
7. Timestamped particulate readings are saved to the persistent queue when storage is available.
8. Latest sensor measurements are published to the shared AQI data component.
9. The HTTP server provides access to live readings.
10. The MQTT worker publishes pending records to EMQX Cloud.
11. A record is removed from the pending queue only after its corresponding MQTT QoS 1 acknowledgement is received.

---

## 3. Hardware Components

| Component | Purpose | Interface |
|---|---|---|
| ESP32 | Main processing and communication controller | Integrated peripherals |
| PMS5003 | PM2.5 and PM10 measurement | UART |
| SHT20 | Temperature and humidity measurement | I2C |
| SD Card Module | Persistent pending-reading storage | SPI |
| Wi-Fi Network | Internet connectivity | Wi-Fi |
| Optional HD-A3L Display | Displays live monitoring data | Local HTTP interface |

### 3.1 PMS5003 Particulate Matter Sensor

The PMS5003 measures atmospheric particulate matter concentrations.

**Measured parameters:**

- PM2.5 – Fine particulate matter.
- PM10 – Coarse particulate matter.

**Communication configuration:**

| Parameter | Configuration |
|---|---|
| Interface | UART1 |
| Baud Rate | 9600 |
| Data Bits | 8 |
| Parity | None |
| Stop Bits | 1 |
| ESP32 RX | GPIO16 |
| ESP32 TX | GPIO17 |
| Frame Size | 32 bytes |

**Firmware implementation:**

- Initialises UART communication.
- Searches for the PMS5003 frame header.
- Receives complete 32-byte data frames.
- Validates frame length and checksum.
- Extracts atmospheric PM2.5 and PM10 values.
- Rejects invalid frames.
- Applies a 2-second frame read timeout.
- Collects valid frames over a 55-second averaging window.
- Requires at least 20 valid frames for a successful averaged reading.

**Acquisition configuration:**

| Parameter | Value |
|---|---|
| Averaging Window | 55 seconds |
| Minimum Valid Frames | 20 |
| Frame Read Timeout | 2 seconds |
| Main Sampling Cycle | 60 seconds |

Source: `components/pms5003/`

### 3.2 SHT20 Environmental Sensor

The SHT20 provides ambient environmental measurements.

**Measured parameters:**

- Temperature in degrees Celsius.
- Relative humidity in percentage.

**Communication configuration:**

| Parameter | Configuration |
|---|---|
| Interface | I2C |
| I2C Address | 0x40 |
| SDA | GPIO21 |
| SCL | GPIO22 |
| Frequency | 100 kHz |

**Firmware implementation:**

- Initialises I2C communication.
- Sends temperature and humidity measurement commands.
- Waits for measurement conversion.
- Receives raw sensor values.
- Validates received measurements using CRC-8.
- Converts raw values into engineering units.
- Checks measurement values against acceptable ranges.

Source: `components/sht20/`

### 3.3 SD Card Storage

The SD card is used as the primary persistent queue for readings awaiting MQTT acknowledgement.

**SPI pin configuration:**

| Signal | ESP32 GPIO |
|---|---|
| SCK | GPIO18 |
| MISO | GPIO19 |
| MOSI | GPIO23 |
| CS | GPIO5 |

Storage functionality includes:

- Persistent binary record storage.
- CRC32 record validation.
- Queue acknowledgement tracking.
- Queue recovery and repair.
- Safe queue compaction.
- CSV export of pending records.
- Recovery from storage initialisation failures.

---

## 4. Software Architecture

The firmware uses a modular component-based architecture built with ESP-IDF and FreeRTOS.

| Component | Responsibility |
|---|---|
| `main` | Application entry point and system orchestration |
| `pms5003` | Particulate matter sensor communication |
| `sht20` | Temperature and humidity acquisition |
| `aqi` | AQI calculation and historical PM management |
| `aqi_data` | Shared latest sensor data management |
| `aqi_mqtt` | MQTT communication and upload worker |
| `storage` | Persistent queue and filesystem management |
| `display` | HTTP server, live display and CSV export |
| `connectivity` | Connectivity component configuration |

### Main Application

Location:

`firmware/esp32/main/main.c`

The main application coordinates:

- Storage initialisation and recovery.
- Wi-Fi station and rescue access point configuration.
- NTP time synchronisation.
- HTTP server startup.
- MQTT client startup.
- Sensor initialisation and recovery.
- Periodic data acquisition.
- Historical PM measurement updates.
- AQI calculation.
- Persistent reading storage.
- Publishing the latest sensor data.

The application uses FreeRTOS scheduling and `vTaskDelayUntil()` to maintain its 60-second acquisition cycle.

### Sensor Recovery

If sensor initialisation fails, the firmware retries initialisation during subsequent measurement cycles.

A failure in one sensor does not automatically stop processing data from the other sensor.

---

## 5. AQI Calculation Methodology

The firmware implements PM2.5 and PM10 pollutant sub-index calculations using configured CPCB breakpoint ranges.

### 5.1 Calculation Inputs

The AQI calculation uses:

- Trailing 24-hour average PM2.5.
- Trailing 24-hour average PM10.

AQI is not calculated directly from one instantaneous particulate measurement.

### 5.2 CPCB Breakpoint Configuration

**PM2.5 Breakpoints**

| PM2.5 Concentration (µg/m³) | AQI Sub-index |
|---|---|
| 0–30 | 0–50 |
| 31–60 | 51–100 |
| 61–90 | 101–200 |
| 91–120 | 201–300 |
| 121–250 | 301–400 |

**PM10 Breakpoints**

| PM10 Concentration (µg/m³) | AQI Sub-index |
|---|---|
| 0–50 | 0–50 |
| 51–100 | 51–100 |
| 101–250 | 101–200 |
| 251–350 | 201–300 |
| 351–430 | 301–400 |

### 5.3 AQI Interpolation

The pollutant sub-index is calculated using linear interpolation:

\[
I = \frac{I_H-I_L}{B_H-B_L}(C-B_L)+I_L
\]

Where:

- `I` = Calculated pollutant sub-index.
- `C` = Pollutant concentration.
- `B_L` = Lower concentration breakpoint.
- `B_H` = Upper concentration breakpoint.
- `I_L` = Lower AQI breakpoint.
- `I_H` = Upper AQI breakpoint.

The final AQI is the maximum of the PM2.5 and PM10 sub-indices:

\[
AQI = \max(I_{PM2.5}, I_{PM10})
\]

Concentrations are rounded to the nearest integer before breakpoint evaluation.

For concentrations exceeding the highest defined breakpoint, the firmware continues the last interpolation slope and caps the resulting sub-index at 500.

### 5.4 Historical Data Requirement

The firmware maintains a rolling 24-hour history.

| Parameter | Configuration |
|---|---|
| Historical Window | 24 hours |
| Total Window | 1,440 minutes |
| Minimum Valid Samples | 960 |
| Minimum Historical Coverage | 16 hours |
| Sampling Interval | 60 seconds |

AQI calculation becomes available only after at least 960 valid minute samples are available in the trailing 24-hour window.

The historical PM readings are persisted in LittleFS, allowing the history to be restored after a restart.

### 5.5 AQI Categories

| AQI Range | Category |
|---|---|
| 0–50 | Good |
| 51–100 | Satisfactory |
| 101–200 | Moderate |
| 201–300 | Poor |
| 301–400 | Very Poor |
| 401–500 | Severe |

**Implementation scope:** This firmware implements PM2.5/PM10-based AQI calculation. It does not currently implement the complete multi-pollutant CPCB AQI methodology.

Sources:

- `components/aqi/aqi_calculation.c`
- `components/aqi/aqi_history.c`

---

## 6. Data Acquisition and Processing

The firmware operates on a periodic measurement cycle.

### Sampling Workflow

| Stage | Operation |
|---|---|
| 1 | Check PMS5003 initialisation |
| 2 | Collect valid PM sensor frames |
| 3 | Calculate PM2.5 and PM10 averages |
| 4 | Check SHT20 initialisation |
| 5 | Acquire temperature and humidity |
| 6 | Validate sensor responses |
| 7 | Update rolling particulate history |
| 8 | Calculate historical PM averages |
| 9 | Evaluate AQI availability |
| 10 | Generate an ISO 8601 timestamp |
| 11 | Store the reading when persistent storage is available |
| 12 | Publish the latest data to the shared data component |
| 13 | Wait for the next sampling cycle |

### Measurement Interval

**One measurement cycle every 60 seconds.**

The PMS5003 averaging window is 55 seconds within this cycle.

### Independent Sensor Availability

The firmware tracks the availability of particulate and environmental measurements independently.

| Measurement | Required for Queueing? |
|---|---|
| PM2.5 | Yes |
| PM10 | Yes |
| AQI | No |
| Temperature | No |
| Humidity | No |

This allows valid particulate readings to be stored even if AQI history is insufficient or the SHT20 sensor is temporarily unavailable.

---

## 7. Persistent Data Management

The firmware uses different storage mechanisms according to operational requirements.

### 7.1 Storage Architecture

| Storage | Purpose |
|---|---|
| SD Card (FAT filesystem) | Persistent pending sensor-reading queue |
| Internal LittleFS | Rolling 24-hour PM history |
| NVS | Queue acknowledgement and compaction state |

### 7.2 Persistent Sensor Records

Each stored record includes:

| Field | Description |
|---|---|
| `timestamp` | Measurement date and time |
| `pm25` | PM2.5 concentration |
| `pm10` | PM10 concentration |
| `aqi` | Calculated AQI, when available |
| `temperature` | Ambient temperature, when available |
| `humidity` | Relative humidity, when available |
| `aqi_available` | Indicates AQI availability |
| `environment_available` | Indicates environmental measurement availability |

Timestamps are generated in ISO 8601 format using Indian Standard Time (IST), with a UTC offset of `+05:30`.

Example:

```text
2026-12-20T12:30:00+05:30
```

### 7.3 Binary Record Format

The current persistent queue uses a versioned 52-byte binary record.

| Offset | Size | Field |
|---|---:|---|
| 0 | 4 bytes | Record magic |
| 4 | 2 bytes | Record version |
| 6 | 2 bytes | Payload size |
| 8 | 26 bytes | ISO 8601 timestamp |
| 34 | 2 bytes | PM2.5 |
| 36 | 2 bytes | PM10 |
| 38 | 2 bytes | AQI and availability flags |
| 40 | 4 bytes | Temperature |
| 44 | 4 bytes | Humidity |
| 48 | 4 bytes | CRC32 |

### 7.4 Queue Integrity and Recovery

The storage module implements:

- Explicit binary record serialization.
- Record identification and version validation.
- CRC32 integrity verification.
- Acknowledgement cursor management.
- Invalid-record detection.
- Queue repair and recovery.
- Temporary and backup files during compaction.
- Persistent compaction state using NVS.
- Recovery from interrupted compaction operations.

### 7.5 Queue Behaviour

The pending queue preserves readings until MQTT QoS 1 acknowledgement is received.

The MQTT worker processes records in FIFO order.

After a matching PUBACK is received, the oldest record is removed from the active queue.

If acknowledgement is not received, the record remains pending for retry.

### 7.6 Storage Failure Recovery

If persistent storage cannot be initialised, the firmware continues operating in live-only mode.

In this mode:

- Sensor acquisition continues.
- Latest readings remain available to the live data component.
- Persistent queue storage is unavailable.
- The firmware retries storage initialisation every 60 seconds.
- Normal persistent queue operation resumes if storage is successfully recovered.

---

## 8. MQTT Cloud Communication

The system uses MQTT to transmit sensor records to EMQX Cloud.

### 8.1 Connection Configuration

| Parameter | Configuration |
|---|---|
| Protocol | MQTT |
| Transport | MQTT over TLS |
| Broker | EMQX Cloud |
| Port | 8883 |
| QoS | 1 |
| Keep Alive | 60 seconds |
| Reconnection Interval | 5 seconds |
| PUBACK Timeout | 20 seconds |
| Retry Delay | 5 seconds |

TLS certificate verification is configured through the ESP-IDF certificate bundle.

### 8.2 MQTT Topic

The firmware constructs the MQTT topic using the configured site identifier.

```text
airquality/{SITE_ID}/sensors
```

Example:

```text
airquality/SITE001/sensors
```

### 8.3 MQTT Payload Structure

Example payload:

```json
{
  "site_id": "SITE001",
  "device_id": "ESP32_001",
  "SITE": "Main Campus",
  "LONGITUDE": 77.59460000,
  "LATITUDE": 12.97160000,
  "timestamp": "2026-12-20T12:30:00+05:30",
  "pm25": 42,
  "pm10": 76,
  "aqi": 85,
  "temperature": 29.50,
  "humidity": 64.20
}
```

The values above are illustrative.

When AQI is unavailable, the payload contains:

```json
"aqi": null
```

When environmental measurements are unavailable:

```json
"temperature": null,
"humidity": null
```

The JSON keys remain present, with `null` indicating unavailable measurements.

### 8.4 MQTT Delivery Workflow

The MQTT upload worker implements QoS 1 delivery acknowledgement.

1. Verify that the MQTT broker connection is available.
2. Check the persistent queue for pending records.
3. Read the oldest pending record.
4. Construct the JSON payload.
5. Publish the record using MQTT QoS 1.
6. Wait for the corresponding PUBACK.
7. Remove the acknowledged record from the pending queue.
8. Retain the record if acknowledgement is not received.
9. Retry transmission after the configured delay.

The implementation also handles broker disconnection and reconnection events.

**Delivery consideration:** MQTT QoS 1 provides at-least-once delivery. Duplicate messages are possible, so downstream systems should use device identity and timestamp-based deduplication when necessary.

Source: `components/aqi_mqtt/`

---

## 9. Wi-Fi Connectivity and Time Synchronisation

The ESP32 supports Wi-Fi station mode and a local rescue access point.

### 9.1 Wi-Fi Station Mode

The device connects to the configured Wi-Fi network for internet connectivity.

The firmware includes:

- Wi-Fi initialisation.
- Network scanning.
- Target SSID detection.
- Connection event handling.
- Automatic reconnection.
- IP address logging.

### 9.2 Rescue Access Point

The firmware also configures a rescue hotspot.

Default example SSID:

```text
AQI-Rescue
```

The access point allows a local client to connect independently of the normal router network.

Example default local gateway address:

```text
192.168.4.1
```

The actual hotspot credentials are configured locally.

### 9.3 Network Time Synchronisation

The firmware uses SNTP to synchronise the device clock with:

```text
pool.ntp.org
```

The system configures Indian Standard Time and generates ISO 8601 timestamps.

Timestamped persistent storage is skipped until valid network time is available.

---

## 10. Local HTTP Interface and Display

The firmware includes an HTTP server running on port `800`.

It provides local access to live readings, the AQI display page, and pending-record CSV export.

### HTTP Endpoints

| Endpoint | Method | Function |
|---|---|---|
| `/aqi.html` | GET | Serves the local AQI display |
| `/data.json` | GET | Returns latest live sensor readings |
| `/export.csv` | GET | Downloads pending readings as CSV |

### 10.1 AQI Display

The firmware includes a lightweight HTML Canvas display designed for a 128 × 96 pixel display layout.

The interface includes:

- AQI value and category.
- PM2.5 concentration.
- PM10 concentration.
- Temperature.
- Relative humidity.
- Colour-based measurement indicators.
- Configurable display title.

The display title can be customised in:

`components/display/display.c`

### 10.2 Live JSON Response

Example response:

```json
{
  "aqi": "85",
  "pm25": "42.0",
  "pm10": "76.0",
  "temp": "29.5",
  "hum": "64.2"
}
```

The values are illustrative.

Unavailable measurements are represented as `--` in the live display response.

### 10.3 CSV Export

The CSV endpoint exports records that are still awaiting MQTT acknowledgement.

Example:

```csv
timestamp,aqi,pm25,pm10,temperature_c,humidity_percent
2026-12-20T12:30:00+05:30,85,42,76,29.50,64.20
```

The export operation:

- Generates a consistent snapshot of pending queue records.
- Streams the CSV file through the HTTP response.
- Does not acknowledge or delete queue entries.
- Uses the filename `aqi_pending_readings.csv`.

---

## 11. Firmware Directory Structure

```text
AQI/
│
├── .github/
│   └── workflows/
│       └── update-readme.yml
│
├── automation/
│   ├── requirements.txt
│   └── update_readme.py
│
├── firmware/
│   └── esp32/
│       │
│       ├── main/
│       │   ├── main.c
│       │   ├── CMakeLists.txt
│       │   └── idf_component.yml
│       │
│       ├── components/
│       │   │
│       │   ├── aqi/
│       │   │   ├── aqi_calculation.c
│       │   │   ├── aqi_calculation.h
│       │   │   ├── aqi_history.c
│       │   │   └── aqi_history.h
│       │   │
│       │   ├── aqi_data/
│       │   │   ├── aqi_data.c
│       │   │   └── aqi_data.h
│       │   │
│       │   ├── aqi_mqtt/
│       │   │   ├── aqi_mqtt.c
│       │   │   ├── aqi_mqtt.h
│       │   │   └── mqtt_config.h.example
│       │   │
│       │   ├── pms5003/
│       │   │   ├── pms5003.c
│       │   │   └── pms5003.h
│       │   │
│       │   ├── sht20/
│       │   │   ├── sht20.c
│       │   │   └── sht20.h
│       │   │
│       │   ├── storage/
│       │   │   ├── aqi_storage.c
│       │   │   ├── aqi_storage.h
│       │   │   └── CMakeLists.txt
│       │   │
│       │   ├── display/
│       │   │   ├── display.c
│       │   │   ├── CMakeLists.txt
│       │   │   └── include/
│       │   │       └── display.h
│       │   │
│       │   └── connectivity/
│       │       └── CMakeLists.txt
│       │
│       ├── .env.example
│       ├── CMakeLists.txt
│       ├── dependencies.lock
│       ├── partitions.csv
│       └── wifi_config.h.in
│
├── .gitignore
└── README.md
```

---

## 12. Development Environment

The firmware is developed using the Espressif IoT Development Framework.

### Required Software

| Software | Requirement |
|---|---|
| ESP-IDF | Version specified by project environment |
| CMake | ESP-IDF supported version |
| Ninja | Build system |
| Python | ESP-IDF supported Python environment |
| Git | Source code management |
| ESP-IDF Tools | Build, flash and monitor utilities |

### ESP-IDF Dependencies

The project includes:

| Dependency | Version |
|---|---|
| ESP-MQTT | 1.1.0 |
| LittleFS | 1.23.1 |

The project targets the ESP32 platform.

---

## 13. Configuration and Setup

### Step 1 – Clone the Repository

```bash
git clone https://github.com/shruti-dorge18/AQI.git

cd AQI/firmware/esp32
```

### Step 2 – Configure Wi-Fi

Create a local environment configuration file:

```bash
cp .env.example .env
```

Update the configuration:

```env
WIFI_SSID=YOUR_WIFI_NAME
WIFI_PASSWORD=YOUR_WIFI_PASSWORD

AQI_EXPORT_AP_SSID=AQI-Rescue
AQI_EXPORT_AP_PASSWORD=YOUR_PRIVATE_PASSWORD
```

The rescue access point password must contain at least eight characters.

### Step 3 – Configure MQTT

Create the local MQTT configuration header:

```bash
cp components/aqi_mqtt/mqtt_config.h.example \
   components/aqi_mqtt/mqtt_config.h
```

Configure the MQTT credentials:

```c
#define MQTT_BROKER_URI "mqtts://YOUR_EMQX_BROKER:8883"
#define MQTT_USERNAME   "YOUR_DEVICE_USERNAME"
#define MQTT_PASSWORD   "YOUR_DEVICE_PASSWORD"
#define MQTT_CLIENT_ID  "YOUR_DEVICE_CLIENT_ID"
#define MQTT_SITE_ID    "YOUR_SITE_ID"
#define MQTT_DEVICE_ID  "YOUR_DEVICE_ID"
#define MQTT_SITE_NAME  "YOUR_SITE_NAME"
#define MQTT_LONGITUDE  77.5946
#define MQTT_LATITUDE   12.9716
```

Set longitude and latitude to the monitoring site's coordinates. These values
are included in every MQTT sensor record as numeric `LONGITUDE` and `LATITUDE`
JSON fields. The configured site name is sent in the `SITE` field.

Use the actual broker endpoint and device credentials supplied for deployment.

**Security:** Never commit `.env` or `mqtt_config.h` containing private credentials.

### Step 4 – Configure ESP-IDF

Activate the ESP-IDF environment.

For a standard Linux installation:

```bash
. $HOME/esp/esp-idf/export.sh
```

### Step 5 – Select the ESP32 Target

```bash
idf.py set-target esp32
```

### Step 6 – Build the Firmware

```bash
idf.py build
```

### Step 7 – Flash the Firmware

Connect the ESP32 through USB and identify the serial port.

Example:

```bash
idf.py -p /dev/ttyUSB0 flash
```

The actual port depends on the connected development board and USB-to-UART interface.

### Step 8 – Monitor Serial Logs

```bash
idf.py -p /dev/ttyUSB0 monitor
```

To build, flash and monitor together:

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

---

## 14. Firmware Partition Configuration

The firmware uses a custom partition table.

| Partition | Type | Size | Purpose |
|---|---|---|---|
| NVS | Data | 24 KB | Persistent system and queue state |
| PHY Init | Data | 4 KB | Wi-Fi PHY configuration |
| OTA Data | Data | 8 KB | OTA boot-selection metadata |
| OTA 0 | Application | 1536 KB | Application image |
| OTA 1 | Application | 1536 KB | Secondary application image |
| Storage | LittleFS | 896 KB | Internal persistent historical data |

**Storage note:** LittleFS maintains historical PM data. The primary pending sensor-record queue is stored on the SD card.

The partition table contains two OTA application slots, but a complete OTA update workflow is not established by the inspected application code.

---

## 15. Operational Monitoring and Troubleshooting

The firmware generates diagnostic messages using ESP-IDF logging.

These logs can be monitored using the serial monitor.

### Important Log Events

| Component | Example Event |
|---|---|
| AQI | Firmware startup |
| PMS5003 | Sensor initialisation and frame failures |
| SHT20 | Sensor initialisation and read failures |
| Wi-Fi | Connection and disconnection |
| SNTP | Time synchronisation status |
| AQI History | Historical-data initialisation |
| Storage | Storage initialisation and queue status |
| MQTT | Broker connection and disconnection |
| MQTT | Publish and PUBACK events |
| Display | HTTP server startup |

### Common Troubleshooting Checks

**Sensor readings unavailable**

- Check sensor power supply and common ground.
- Verify UART and I2C wiring.
- Verify PMS5003 UART configuration.
- Verify SHT20 address and I2C communication.
- Inspect serial logs for sensor communication errors.

**AQI unavailable**

- Check whether the system clock has synchronised.
- Verify historical PM measurement availability.
- Confirm that at least 960 valid minute samples exist.
- Inspect AQI history and calculation logs.

**MQTT messages not reaching the broker**

- Verify Wi-Fi connectivity.
- Check the MQTT broker URI and port.
- Validate device username and password.
- Verify TLS certificate validation.
- Confirm the configured MQTT topic.
- Inspect MQTT connection and PUBACK logs.

**CSV export unavailable**

- Verify SD card detection and mounting.
- Check filesystem accessibility.
- Verify that the HTTP server has started.
- Access the export endpoint using the ESP32 IP address.

**Storage unavailable**

- Check SD card power and SPI wiring.
- Verify card compatibility and filesystem.
- Inspect storage mounting and recovery logs.
- Allow the firmware to retry storage initialisation.

---

## 16. Security and Reliability Considerations

### Communication Security

- MQTT communication over TLS.
- Certificate bundle-based broker verification.
- Separate device credentials.
- Locally configured Wi-Fi credentials.
- Private configuration files excluded from Git.

### Data Integrity

- PMS5003 frame checksum validation.
- SHT20 CRC-8 validation.
- CRC32 verification for persistent records.
- Explicit binary record serialization.
- File validation and queue repair.

### Communication Reliability

- MQTT QoS 1 publishing.
- PUBACK-based queue acknowledgement.
- Automatic MQTT reconnection.
- Pending-record retention when acknowledgement is not received.
- Persistent queue state across device restarts.

### Storage Reliability

- SD card-based persistent queue.
- LittleFS-based historical data.
- NVS-based acknowledgement and compaction state.
- Queue recovery and compaction procedures.
- FreeRTOS mutex-based storage access protection.
- Storage reinitialisation after failures.

---

## 17. Current Implementation Scope

The following table describes functionality visible in the firmware implementation.

| Feature | Status |
|---|---|
| ESP32-based firmware | Implemented |
| PMS5003 sensor integration | Implemented |
| PMS5003 multi-frame averaging | Implemented |
| SHT20 sensor integration | Implemented |
| PM2.5 and PM10 extraction | Implemented |
| CPCB PM-based AQI calculation | Implemented |
| Rolling 24-hour PM history | Implemented |
| Persistent historical storage | Implemented |
| NTP time synchronisation | Implemented |
| IST timestamp generation | Implemented |
| SD card persistent queue | Implemented |
| Queue integrity and recovery | Implemented |
| MQTT over TLS | Implemented |
| MQTT QoS 1 acknowledgement | Implemented |
| Pending-record retry behaviour | Implemented |
| Live-only storage fallback | Implemented |
| Automatic storage recovery attempts | Implemented |
| Local HTTP server | Implemented |
| Live JSON endpoint | Implemented |
| Local AQI HTML display | Implemented |
| Pending-record CSV export | Implemented |
| Direct government/CIDCO API submission | Not established |
| End-to-end OTA update workflow | Not established |

---

## 18. Future Scope

Potential enhancements include:

- Integration of additional pollutant sensors such as CO, NO2, SO2 and O3.
- Complete multi-pollutant AQI computation.
- Advanced sensor fault detection and diagnostics.
- Remote device health monitoring.
- Configurable sampling intervals.
- Secure device provisioning.
- OTA firmware update management.
- Remote configuration and diagnostics.
- Integration with government environmental data ingestion APIs.
- Extended historical reporting and analytics.
- Centralised fleet management for multiple monitoring devices.

These items represent potential extensions and are not claimed as existing deployed features.

---

## 19. Technical Summary

| Category | Specification |
|---|---|
| System Type | IoT-Based Air Quality Monitoring |
| Microcontroller | ESP32 |
| Firmware Framework | ESP-IDF |
| Programming Language | Embedded C |
| Operating Environment | FreeRTOS |
| Particulate Sensor | PMS5003 |
| Environmental Sensor | SHT20 |
| Sensor Communication | UART and I2C |
| Storage | SD Card, LittleFS and NVS |
| Network | Wi-Fi |
| Time Synchronisation | SNTP |
| Cloud Communication | MQTT over TLS |
| MQTT Broker | EMQX Cloud |
| Message Delivery | QoS 1 |
| Local Interface | HTTP Server |
| Data Formats | JSON and CSV |
| Sampling Interval | 60 seconds |
| PMS Averaging Window | 55 seconds |
| Minimum Valid PMS Frames | 20 |
| AQI Methodology | CPCB PM2.5 / PM10 sub-indices |

---

## 20. Repository

**Source Code:**

https://github.com/shruti-dorge18/AQI

The repository contains the ESP32 firmware, modular sensor drivers, AQI processing logic, MQTT communication, persistent storage, local display interface, and README automation.

---

<div align="center">

### AQI – Air Quality Monitoring System

**Reliable Environmental Sensing. Intelligent Data Processing. Connected Monitoring.**

*Designed for continuous environmental data acquisition and IoT-based monitoring.*

</div>
