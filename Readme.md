
<div align="center">

# AQI – Air Quality Monitoring System

### ESP32-Based Real-Time Environmental Monitoring & Data Communication

**An IoT-enabled embedded system for particulate matter monitoring, environmental sensing, AQI computation, local data management, and cloud connectivity.**

<br/>

![Platform](https://img.shields.io/badge/Platform-ESP32-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![Framework](https://img.shields.io/badge/Framework-ESP--IDF-00979D?style=for-the-badge)
![Language](https://img.shields.io/badge/Language-C-00599C?style=for-the-badge&logo=c)
![Protocol](https://img.shields.io/badge/Protocol-MQTT-660066?style=for-the-badge)
![Storage](https://img.shields.io/badge/Storage-SD%20Card%20%7C%20LittleFS-4A90E2?style=for-the-badge)

</div>

---

## 1. Project Overview

The **Air Quality Monitoring System (AQI)** is an ESP32-based embedded monitoring solution designed to measure particulate matter concentrations and environmental conditions, calculate the Air Quality Index (AQI), store collected readings locally, and transmit monitoring data to a cloud-based MQTT broker.

The firmware integrates multiple hardware peripherals, sensor interfaces, data-processing modules, storage mechanisms, and communication protocols to provide a complete embedded monitoring workflow.

The system continuously collects environmental measurements, processes the sensor data, evaluates particulate pollution levels, and makes the latest readings available through a local HTTP interface and MQTT communication.

### Primary Objectives

- Monitor atmospheric particulate matter concentrations (PM2.5 and PM10).
- Measure ambient temperature and relative humidity.
- Calculate a PM-based AQI using CPCB breakpoint ranges.
- Maintain a rolling 24-hour particulate matter history.
- Preserve timestamped readings in persistent local storage.
- Transmit pending monitoring records using secure MQTT communication.
- Provide local HTTP access to live readings and downloadable CSV data.
- Support continued data collection during temporary network outages.

---

## 2. System Architecture

The system is organised into independent firmware components, each responsible for a specific hardware or software function.

### High-Level Data Flow

```text
                  ENVIRONMENTAL INPUT
                          |
             +------------+------------+
             |                         |
        PMS5003 Sensor             SHT20 Sensor
             |                         |
         UART 9600                  I2C 100 kHz
             |                         |
             +------------+------------+
                          |
                     ESP32 MCU
                          |
                   Sensor Processing
                          |
             +------------+------------+
             |                         |
         PM2.5 / PM10             Temperature /
                                 Relative Humidity
             |
       24-Hour PM History
             |
       CPCB AQI Calculation
             |
        AQI Data Manager
             |
      +------+------------------+
      |                         |
 Local HTTP Interface       Persistent Storage
      |                         |
  Live Display              SD Card Queue
  JSON Endpoint             Pending Readings
  CSV Export                     |
                                 |
                          MQTT Upload Worker
                                 |
                         MQTT over TLS
                                 |
                           EMQX Cloud
                                 |
                       Remote Data Consumer
```

### System Operation

1. The ESP32 initialises the connected sensors and system peripherals.
2. Sensor measurements are collected once every 60 seconds.
3. The PMS5003 provides PM2.5 and PM10 concentrations.
4. The SHT20 provides temperature and relative humidity.
5. Valid particulate measurements are maintained in a rolling 24-hour history.
6. AQI is calculated when sufficient historical data is available.
7. Complete, timestamped readings are stored in the local upload queue.
8. Latest readings are made available to the HTTP display interface.
9. The MQTT worker publishes queued readings to the configured cloud broker.
10. A successfully acknowledged MQTT record is removed from the pending queue.

---

## 3. Hardware Components

| Component | Purpose | Communication Interface |
|---|---|---|
| ESP32 | Main processing and communication controller | Integrated peripherals |
| PMS5003 | PM2.5 and PM10 measurement | UART |
| SHT20 | Temperature and humidity measurement | I2C |
| SD Card Module | Persistent storage of pending sensor records | SPI |
| Wi-Fi Network | Internet connectivity | 2.4 GHz Wi-Fi |
| Optional HD-A3L Display | Displays live AQI and environmental readings | Local HTTP interface |

### 3.1 PMS5003 Particulate Matter Sensor

The PMS5003 is responsible for measuring atmospheric particulate matter concentrations.

**Measured parameters:**
- PM2.5 – Fine particulate matter concentration.
- PM10 – Coarse particulate matter concentration.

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

The PMS5003 driver:
- Initialises UART communication.
- Searches for the sensor frame header.
- Receives complete 32-byte data frames.
- Verifies the expected frame length.
- Validates the frame checksum.
- Extracts atmospheric PM2.5 and PM10 measurements.
- Rejects invalid frames and continues searching for valid sensor data.
- Applies a reading timeout to prevent indefinite blocking.

Source: `components/pms5003/`

### 3.2 SHT20 Environmental Sensor

The SHT20 sensor provides environmental measurements for monitoring ambient conditions.

**Measured parameters:**
- Temperature in degrees Celsius (°C).
- Relative humidity in percentage (% RH).

**Communication configuration:**

| Parameter | Configuration |
|---|---|
| Interface | I2C |
| I2C Address | 0x40 |
| SDA | GPIO21 |
| SCL | GPIO22 |
| Frequency | 100 kHz |

**Firmware implementation:**

The SHT20 driver:
- Initialises the I2C master interface.
- Communicates with the sensor using temperature and humidity measurement commands.
- Waits for measurement conversion.
- Receives raw sensor values.
- Validates measurement data using CRC-8.
- Converts raw measurements into engineering units.
- Checks the resulting values against acceptable measurement ranges.

Source: `components/sht20/`

### 3.3 SD Card Storage

The SD card is used to maintain locally collected readings that are awaiting successful MQTT acknowledgement.

**SPI configuration:**

| Signal | ESP32 GPIO |
|---|---|
| SCK | GPIO18 |
| MISO | GPIO19 |
| MOSI | GPIO23 |
| CS | GPIO5 |

The storage implementation includes:
- Persistent binary record storage.
- Record validation using CRC32.
- Queue acknowledgement tracking.
- Recovery and file validation.
- Safe queue compaction.
- Pending-data CSV export.

---

## 4. Software Architecture

The firmware follows a modular component-based architecture using ESP-IDF.

| Component | Responsibility |
|---|---|
| `main` | Application entry point and system orchestration |
| `pms5003` | Particulate matter sensor communication |
| `sht20` | Temperature and humidity acquisition |
| `aqi` | AQI computation and particulate history management |
| `aqi_data` | Shared latest sensor data management |
| `aqi_mqtt` | MQTT communication and upload worker |
| `storage` | Persistent reading queue and filesystem management |
| `display` | HTTP server, live data interface, and CSV export |
| `connectivity` | Connectivity component configuration |

### Main Application

The main application is implemented in:

`firmware/esp32/main/main.c`

It coordinates:
- Storage initialisation.
- Wi-Fi station and access point configuration.
- NTP time synchronisation.
- HTTP server startup.
- MQTT client startup.
- Sensor initialisation and recovery.
- Periodic data acquisition.
- Historical measurement updates.
- AQI computation.
- Persistent reading storage.
- Publishing the latest sensor data.

The application runs on FreeRTOS and schedules its regular measurement cycle using `vTaskDelayUntil()`.

---

## 5. AQI Calculation Methodology

The firmware implements PM2.5 and PM10 pollutant sub-index calculations using the configured Central Pollution Control Board (CPCB) breakpoint ranges.

### 5.1 Calculation Inputs

The system uses:
- Trailing 24-hour average PM2.5.
- Trailing 24-hour average PM10.

The AQI is not calculated from a single instantaneous particulate measurement.

Instead, a rolling history is maintained to calculate the corresponding particulate averages.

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

For each pollutant, the sub-index is calculated using linear interpolation:

\[
I = \frac{I_H-I_L}{B_H-B_L}(C-B_L)+I_L
\]

Where:

- \(I\) = Calculated pollutant sub-index.
- \(C\) = Measured pollutant concentration.
- \(B_L\) = Lower concentration breakpoint.
- \(B_H\) = Upper concentration breakpoint.
- \(I_L\) = Lower AQI breakpoint.
- \(I_H\) = Upper AQI breakpoint.

The final AQI is selected as the higher of the two pollutant sub-indices:

\[
AQI = \max(I_{PM2.5}, I_{PM10})
\]

Concentrations are rounded to the nearest integer before breakpoint evaluation.

For concentrations exceeding the highest defined breakpoint, the firmware continues the last interpolation slope and caps the resulting sub-index at 500.

### 5.4 Historical Data Requirement

The firmware maintains:

| Parameter | Configuration |
|---|---|
| Historical Window | 24 hours |
| Total Window | 1,440 minutes |
| Minimum Valid Samples | 960 |
| Minimum Historical Coverage | 16 hours |
| Sampling Interval | 60 seconds |

AQI calculation is enabled only after at least 960 valid minute samples are available in the trailing 24-hour window.

This prevents the system from calculating a 24-hour-based particulate AQI prematurely when insufficient measurement history is available.

### 5.5 AQI Categories

| AQI Range | Category |
|---|---|
| 0–50 | Good |
| 51–100 | Satisfactory |
| 101–200 | Moderate |
| 201–300 | Poor |
| 301–400 | Very Poor |
| 401–500 | Severe |

Source:
- `components/aqi/aqi_calculation.c`
- `components/aqi/aqi_history.c`

**Important:** This firmware implements a PM2.5/PM10-based AQI calculation. It does not currently implement the complete multi-pollutant CPCB AQI methodology covering all regulated pollutants.

---

## 6. Data Acquisition and Processing

The firmware operates on a periodic measurement cycle.

### Sampling Workflow

| Stage | Operation |
|---|---|
| 1 | Check PMS5003 initialisation state |
| 2 | Acquire PM2.5 and PM10 |
| 3 | Check SHT20 initialisation state |
| 4 | Acquire temperature and humidity |
| 5 | Validate sensor responses |
| 6 | Update rolling particulate history |
| 7 | Calculate historical averages |
| 8 | Evaluate AQI availability |
| 9 | Generate an ISO 8601 timestamp |
| 10 | Store complete readings when valid |
| 11 | Update shared AQI data |
| 12 | Make the latest measurements available to other components |

### Measurement Interval

The main acquisition cycle is configured for:

**60 seconds per measurement cycle.**

This interval is controlled in the main application and is independent of the MQTT acknowledgement interval.

### Sensor Recovery

The firmware includes basic sensor recovery behaviour.

If a sensor fails initialisation, its initialisation is retried during subsequent acquisition cycles.

Individual sensor failures are also logged, allowing the application to continue processing measurements available from the other sensor.

---

## 7. Persistent Data Management

The firmware uses different storage mechanisms for different operational requirements.

### 7.1 Storage Architecture

| Storage | Purpose |
|---|---|
| SD Card (FAT filesystem) | Persistent pending-reading queue |
| Internal LittleFS | Rolling PM history |
| NVS | Queue acknowledgement and compaction state |

### 7.2 Persistent Sensor Records

The stored sensor record includes:

| Field | Description |
|---|---|
| `timestamp` | Measurement date and time |
| `aqi` | Calculated AQI |
| `pm25` | PM2.5 concentration |
| `pm10` | PM10 concentration |
| `temperature` | Ambient temperature |
| `humidity` | Relative humidity |

The timestamp is generated in ISO 8601 format using Indian Standard Time (IST), with a UTC offset of `+05:30`.

Example:

```text
2026-11-11T01:10:00+05:30
```

### 7.3 Record Integrity

Stored binary records use:
- Record identification magic.
- Record version information.
- Explicit field serialization.
- CRC32 verification.
- File validation and recovery mechanisms.

The current record format uses 52 bytes per stored record.

### 7.4 Persistent Queue Behaviour

The local reading queue is designed to retain measurements until successful MQTT delivery acknowledgement.

The upload worker reads the oldest pending record first.

Once the broker acknowledgement is received, the record is marked as acknowledged through the queue's persistent acknowledgement mechanism.

This supports recovery after temporary network interruptions and device restarts.

---

## 8. MQTT Cloud Communication

The system uses MQTT to transmit collected monitoring records to EMQX Cloud.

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
| Publish Acknowledgement Timeout | 20 seconds |

TLS certificate verification is configured through the ESP-IDF certificate bundle.

### 8.2 MQTT Topic

The firmware constructs its MQTT topic using the configured site identifier.

```text
airquality/{SITE_ID}/sensors
```

Example:

```text
airquality/SITE001/sensors
```

The site identifier is configurable through the MQTT configuration header.

### 8.3 MQTT Payload Structure

Each published reading follows a JSON structure similar to:

```json
{
  "site_id": "SITE001",
  "device_id": "ESP32_001",
  "timestamp": "2026-11-11T01:10:00+05:30",
  "aqi": 85,
  "pm25": 42,
  "pm10": 76,
  "temperature": 29.50,
  "humidity": 64.20
}
```

The values above are illustrative examples, not live measurements.

### 8.4 MQTT Delivery and Acknowledgement

The MQTT upload worker implements QoS 1 delivery acknowledgement.

The workflow is:

1. Verify that the MQTT broker connection is available.
2. Check the persistent queue for pending records.
3. Read the oldest pending record.
4. Construct the JSON payload.
5. Publish the record using MQTT QoS 1.
6. Wait for the corresponding PUBACK.
7. Remove the acknowledged record from the pending queue.
8. Retain the record when acknowledgement is not received and retry transmission.

The implementation also handles MQTT reconnection events.

**Delivery consideration:** MQTT QoS 1 provides at-least-once delivery. Duplicate delivery is possible, so downstream systems should use device identity and timestamp-based deduplication when necessary.

Source: `components/aqi_mqtt/`

---

## 9. Wi-Fi Connectivity and Time Synchronisation

The ESP32 supports both Wi-Fi station mode and a local rescue access point.

### 9.1 Wi-Fi Station Mode

The device connects to the configured Wi-Fi network to provide internet connectivity.

The firmware includes:
- Wi-Fi initialisation.
- Network scanning.
- Target SSID detection in scan results.
- Connection event handling.
- Automatic reconnection after disconnection.
- IP address logging.

### 9.2 Rescue Access Point

The firmware also configures a rescue hotspot.

Default example SSID:

```text
AQI-Rescue
```

The hotspot allows a local client to connect to the device independently of the normal router network.

Example local address:

```text
192.168.4.1
```

### 9.3 Network Time Synchronisation

The firmware uses SNTP to synchronise the device clock with:

```text
pool.ntp.org
```

The system configures Indian Standard Time (IST) and uses the synchronised clock to generate timestamps.

Timestamped persistent storage is skipped until valid network time is available.

---

## 10. Local HTTP Interface and Display

The firmware includes an HTTP server running on port 800.

It provides local access to the live readings, display page, and pending-record export.

### HTTP Endpoints

| Endpoint | Method | Function |
|---|---|---|
| `/aqi.html` | GET | Serves the local AQI display |
| `/data.json` | GET | Returns the latest live sensor readings |
| `/export.csv` | GET | Downloads pending readings as CSV |

### 10.1 AQI Display

The firmware includes a lightweight HTML Canvas display designed for a 128 × 96 pixel display layout.

The page periodically retrieves live measurements from `/data.json` and updates the display.

The interface includes:
- AQI value and category.
- PM2.5 concentration.
- PM10 concentration.
- Temperature.
- Relative humidity.
- Colour-based measurement indicators.
- Configurable display title.

The display title can be customised directly in `components/display/display.c`.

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

The above response is illustrative.

### 10.3 CSV Export

The CSV export endpoint provides access to records that are still awaiting MQTT acknowledgement.

Example:

```csv
timestamp,aqi,pm25,pm10,temperature_c,humidity_percent
2026-11-11T01:10:00+05:30,85,42,76,29.50,64.20
```

The CSV file is generated as a snapshot of the pending queue and delivered as a downloadable attachment.

The export operation does not acknowledge or delete the pending sensor records.

---

## 11. Firmware Directory Structure

```text
AQI/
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
└── README.md
```

---

## 12. Development Environment

The firmware is developed using the Espressif IoT Development Framework (ESP-IDF).

### Required Software

| Software | Requirement |
|---|---|
| ESP-IDF | Version 6.2.0 (repository lockfile) |
| CMake | ESP-IDF supported version |
| Ninja | Build system |
| Python | ESP-IDF supported Python environment |
| Git | Source code management |
| ESP-IDF Tools | Build, flash, monitor and debugging utilities |

### ESP-IDF Dependencies

The project includes the following component dependencies:

| Dependency | Version |
|---|---|
| ESP-IDF | 6.2.0 |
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

Update the values:

```env
WIFI_SSID=YOUR_WIFI_NAME
WIFI_PASSWORD=YOUR_WIFI_PASSWORD

AQI_EXPORT_AP_SSID=AQI-Rescue
AQI_EXPORT_AP_PASSWORD=YOUR_PRIVATE_PASSWORD
```

Replace all example credentials with actual deployment values.

### Step 3 – Configure MQTT

Create a local MQTT configuration header:

```bash
cp components/aqi_mqtt/mqtt_config.h.example \
   components/aqi_mqtt/mqtt_config.h
```

Configure the broker credentials:

```c
#define MQTT_BROKER_URI "mqtts://YOUR_EMQX_BROKER:8883"
#define MQTT_USERNAME   "YOUR_DEVICE_USERNAME"
#define MQTT_PASSWORD   "YOUR_DEVICE_PASSWORD"
#define MQTT_CLIENT_ID  "YOUR_DEVICE_CLIENT_ID"
#define MQTT_SITE_ID    "YOUR_SITE_ID"
#define MQTT_DEVICE_ID  "YOUR_DEVICE_ID"
```

Use the actual broker endpoint and device credentials supplied for the deployment.

Do not commit private credentials to the public repository.

### Step 4 – Configure ESP-IDF

Activate the ESP-IDF environment.

For a standard Linux ESP-IDF installation:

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

Connect the ESP32 board through USB and identify its serial port.

Example:

```bash
idf.py -p /dev/ttyUSB0 flash
```

The actual port depends on the connected development board and USB-to-UART interface.

### Step 8 – Monitor Serial Logs

```bash
idf.py -p /dev/ttyUSB0 monitor
```

To build, flash and monitor in one operation:

```bash
idf.py -p /dev/ttyUSB0 flash monitor
```

---

## 14. Firmware Partition Configuration

The firmware uses a custom partition table.

| Partition | Type | Size | Purpose |
|---|---|---|---|
| NVS | Data | 24 KB | Persistent system configuration and queue state |
| PHY Init | Data | 4 KB | Wi-Fi PHY configuration |
| OTA Data | Data | 8 KB | OTA boot selection metadata |
| OTA 0 | Application | 1536 KB | Application image |
| OTA 1 | Application | 1536 KB | Secondary application image |
| Storage | LittleFS | 896 KB | Internal persistent historical data |

**Storage note:** The internal LittleFS partition is used for the rolling particulate history and selected recovery functions. The primary pending sensor-record queue is stored on the SD card.

Although two OTA application partitions are configured, an end-to-end OTA update workflow is not demonstrated by the inspected application code.

---

## 15. Operational Monitoring and Troubleshooting

The firmware generates diagnostic messages through ESP-IDF logging.

These logs can be monitored using the serial monitor.

### Important Log Events

| Component | Example Event |
|---|---|
| AQI | Firmware startup |
| PMS5003 | Sensor initialisation and read failures |
| SHT20 | Sensor initialisation and read failures |
| Wi-Fi | Connection and disconnection events |
| SNTP | Time synchronisation status |
| AQI History | Historical-data initialisation |
| Storage | Storage initialisation and queue status |
| MQTT | Broker connection and disconnection |
| MQTT | Publish and acknowledgement events |
| Display | HTTP server and endpoint startup |

### Common Troubleshooting Checks

**Sensor readings unavailable**
- Check sensor power supply and common ground.
- Verify UART and I2C wiring.
- Verify PMS5003 UART configuration.
- Verify SHT20 address and I2C communication.
- Inspect serial logs for sensor communication errors.

**AQI not available**
- Check whether the system clock has synchronised.
- Verify historical PM measurement availability.
- Confirm that at least 960 valid minute samples exist in the rolling window.
- Inspect AQI history and calculation logs.

**MQTT messages not reaching the broker**
- Verify Wi-Fi connectivity.
- Check the MQTT broker URI and port.
- Validate device username and password.
- Verify TLS certificate validation.
- Confirm that the correct topic is being used.
- Inspect MQTT connection and PUBACK logs.

**CSV export unavailable**
- Verify SD card detection and mounting.
- Check filesystem accessibility.
- Verify that the HTTP server has started.
- Access the export endpoint through the ESP32's IP address.

---

## 16. Security and Reliability Considerations

The firmware incorporates several mechanisms designed to support dependable embedded operation.

### Communication Security
- MQTT communication over TLS.
- Certificate bundle-based broker verification.
- Separate device credentials.
- Configurable Wi-Fi credentials.

### Data Integrity
- PMS5003 frame checksum validation.
- SHT20 CRC-8 validation.
- CRC32 validation for persistent storage records.
- Explicit binary record serialization.
- File validation and queue recovery.

### Communication Reliability
- MQTT QoS 1 publishing.
- PUBACK-based queue acknowledgement.
- Reconnection handling.
- Pending-record retention when acknowledgements are not received.
- Persistent queue state across device restarts.

### Storage Reliability
- SD card-based persistent queue.
- LittleFS-based historical data.
- NVS-based acknowledgement state.
- Recovery and compaction procedures.
- Storage access protection using FreeRTOS mutexes.

---

## 17. Current Implementation Scope

The following table describes functionality visible in the repository's firmware implementation.

| Feature | Implementation |
|---|---|
| ESP32-based firmware | Implemented |
| PMS5003 sensor integration | Implemented |
| SHT20 sensor integration | Implemented |
| PM2.5 and PM10 extraction | Implemented |
| CPCB PM-based AQI calculation | Implemented |
| Rolling 24-hour PM history | Implemented |
| NTP time synchronisation | Implemented |
| IST timestamp generation | Implemented |
| SD card persistent queue | Implemented |
| LittleFS historical storage | Implemented |
| MQTT over TLS | Implemented |
| MQTT QoS 1 acknowledgement | Implemented |
| Pending-record retry behaviour | Implemented |
| Local HTTP server | Implemented |
| Live JSON endpoint | Implemented |
| Local AQI HTML display | Implemented |
| Pending-record CSV export | Implemented |
| Direct government/CIDCO API submission | Not established in this firmware repository |
| End-to-end OTA update workflow | Not established in inspected application code |

---

## 18. Future Scope

The architecture can be extended to support additional monitoring and deployment capabilities.

Potential enhancements include:

- Integration of additional pollutant sensors such as CO, NO2, SO2 and O3.
- Complete multi-pollutant AQI computation.
- Advanced sensor fault detection and diagnostics.
- Remote device health monitoring.
- Configurable sampling intervals.
- Secure device provisioning and credential management.
- OTA firmware update management.
- Remote configuration and diagnostics.
- Integration with government environmental data ingestion APIs.
- Extended historical reporting and analytics.
- Centralised fleet management for multiple monitoring devices.

These items represent potential extensions and should not be interpreted as existing deployed features.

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
| Data Format | JSON and CSV |
| Sampling Interval | 60 seconds |
| AQI Methodology | CPCB PM2.5 / PM10 sub-indices |

---

## 20. Repository

**Source Code:**  
https://github.com/shruti-dorge18/AQI

The repository contains the ESP32 firmware, modular sensor drivers, AQI processing logic, communication modules, and supporting storage and display components.

---

<div align="center">

### AQI – Air Quality Monitoring System

**Reliable Environmental Sensing. Intelligent Data Processing. Connected Monitoring.**

*Designed for continuous environmental data acquisition and IoT-based monitoring.*

</div>
