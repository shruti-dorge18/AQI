# Operation AQI — Shared Sensor Data Format

## 1. Purpose

This document defines the initial internal data format shared by the
ESP32 and the server.

This is an internal project format. It is not the CIDCO government-server
payload. CIDCO's required format must be implemented separately.

## 2. Initial JSON example

{
  "device_id": "XXSR69",
  "timestamp": "2026-10-25T12:00:00Z",
  "sequence": 1,
  "measurements": {
    "pm2_5_ug_m3": 12.0,
    "pm10_ug_m3": 20.0,
    "temperature_c": 29.5,
    "relative_humidity_pct": 65.0
  }
}

The values above are examples only, not actual sensor readings.

## 3. Field definitions

| Field | Meaning | Unit/format |
|---|---|---|
| device_id | Identifier assigned to the sensor device | String |
| timestamp | Time associated with the measurement record | ISO 8601 UTC |
| sequence | Increasing record number for identifying queued records | Integer |
| pm2_5_ug_m3 | PM2.5 concentration | Micrograms per cubic metre |
| pm10_ug_m3 | PM10 concentration | Micrograms per cubic metre |
| temperature_c | Temperature | Degrees Celsius |
| relative_humidity_pct | Relative humidity | Percent |

The supplied identifier XXSR69 is used provisionally as the device ID.
Confirm whether it is the actual device identifier or a hardware model
designation before deployment.

## 4. Data handling rules

- Do not replace missing or invalid readings with invented values.
- Validate sensor data before accepting it as a valid measurement.
- Preserve the original timestamp when retrying queued records.
- Use sequence numbers to help detect duplicate or missing records.
- The server should handle repeated transmission of the same record
  safely.
- Keep sensor units consistent throughout the internal system.
- Convert or map fields only where the destination specification
  requires it.

## 5. Time handling

Use UTC timestamps internally where reliable time is available.
The display may present date and time in Indian Standard Time (IST).

The implementation must account for startup before network time
synchronization is available. Do not label an unknown clock value as a
verified timestamp.

## 6. CIDCO mapping

The server will map internal records to the fields required by CIDCO.
The exact mapping, authentication, endpoint, request format and handling
of mandatory metadata must follow the approved integration specification.
