# Operation AQI — System Architecture

## 1. Sensor data flow

PMS5003 + SHT20
        |
        v
ESP32 XXSR69
        |
        | COFE router / network
        v
Server

The ESP32 reads the four required measurements, timestamps them, stores
them locally and transmits them to the server.

The local storage must retain at least 10 hours of sensor data. The
implementation must support recovery and transmission of queued records
after a network outage.

## 2. Server responsibilities

The server receives and stores sensor readings. It provides the latest
valid measurements to the display-update mechanism and forwards the
applicable measurements and required metadata to the CIDCO government
server.

The CIDCO payload must be based on the approved integration
specification. Unsupported measurements must not be fabricated.

## 3. Display data flow

Server / supported update mechanism
        |
        v
FYBER FY4G-03A router
        |
        v
HUIDU HD-A3L controller
        |
        | Ethernet
        v
HUIDU HD-R712 receiving card
        |
        | HUB75E
        v
24 P10 RGB modules, arranged 6 x 4

The exact method for transferring live readings to the HD-A3L remains
to be verified.

## 4. Required displayed information

- PM2.5
- PM10
- Temperature
- Relative humidity
- Date and time
- Project name

## 5. Unresolved interfaces

Before finalizing the implementation, verify:

- Exact ESP32 board and sensor pin assignments.
- PMS5003 UART configuration and message parsing.
- SHT20 I2C configuration.
- Local storage technology and sampling interval.
- Server transport protocol and authentication.
- CIDCO endpoint, authentication, mandatory fields and payload format.
- HD-A3L method for automatically updating live readings.
- P10 module resolution, power requirements and display mapping.

These items must be verified rather than guessed.
