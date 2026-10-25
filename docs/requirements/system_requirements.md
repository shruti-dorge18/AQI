# Operation AQI — System Requirements

## 1. Project objective

Build an air-quality monitoring system that collects environmental
measurements, sends them to a server, forwards the applicable data to
the CIDCO government server, and displays live readings on a P10 RGB
LED display.

## 2. Scope of the first implementation

The system will measure and display:

- PM2.5
- PM10
- Temperature
- Relative humidity

Other environmental parameters are outside the current implementation
scope.

## 3. Sensor requirements

### PMS5003
- Measure particulate matter.
- Obtain PM2.5 and PM10 readings.
- Validate readings before transmitting them.

### SHT20
- Measure temperature.
- Measure relative humidity.
- Validate readings before transmitting them.

## 4. ESP32 requirements

The ESP32 identifier supplied for this project is XXSR69.

The firmware must:
- Read measurements from the PMS5003 and SHT20.
- Associate measurements with timestamps.
- Store sensor data locally for at least 10 hours.
- Transmit data to the server through the available network connection.
- Preserve unsent measurements during connectivity outages.
- Retry transmission when connectivity returns.
- Avoid silently discarding stored measurements.

The exact sampling interval and local storage implementation remain to
be decided during firmware development.

## 5. Server requirements

The server must:
- Receive measurements from the sensor box.
- Store incoming measurements and timestamps.
- Handle duplicate transmissions safely where practical.
- Make the latest valid measurements available to the display system.
- Forward the applicable measurements and required metadata to CIDCO.
- Record communication failures and provide useful diagnostic logs.

## 6. CIDCO integration

The government-server integration must follow the applicable CIDCO
specification and the integration document supplied for this project.

The endpoint, authentication, request format, mandatory fields, units,
and error-handling rules must be verified against the actual integration
requirements before implementation.

Measurements not collected by this project must not be fabricated.

## 7. LED display requirements

The display uses 24 P10 RGB modules arranged in a 6 x 4 configuration.

The display must show:
- PM2.5
- PM10
- Temperature
- Relative humidity
- Date and time
- Project name

The intended controller chain is:
FYBER router -> HUIDU HD-A3L -> HUIDU HD-R712 -> P10 modules.

The supported method for automatically updating live measurements on
the HD-A3L must be verified before selecting a display-control protocol.

## 8. Connectivity and recovery

The sensor box uses the COFE router for network connectivity.
The display side uses the FYBER FY4G-03A router.

The system must handle temporary network loss without losing sensor
measurements that are within the required local retention period.

## 9. Testing requirements

Testing must cover:
- Sensor communication and reading validation.
- Local data storage and recovery.
- Sensor-box-to-server communication.
- Server storage and duplicate handling.
- CIDCO integration using the approved interface.
- Automatic display updates.
- Recovery after network interruption.
- End-to-end operation.

