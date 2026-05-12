# Sesame Robot

A personal fork of [dorianborian/sesame-robot](https://github.com/dorianborian/sesame-robot), adapted for Lolin S2 Mini hardware.

## Original Project

This firmware is based on [dorianborian/sesame-robot](https://github.com/dorianborian/sesame-robot) (Apache 2.0).

## What I Changed

### Firmware
- **Hardware adaptation** — Migrated to Lolin S2 Mini (ESP32-S2), rewired GPIO pin layout, updated I2C pins (SDA=33, SCL=35)
- **Memory optimization** — Replaced all `String` objects with fixed `char[16]` buffers to eliminate ESP32 heap fragmentation
- **Command architecture** — Refactored from queue-based to single `currentCommand` model; all poses auto-clear their command on completion
- **Stability** — Async WiFi reconnect (non-blocking), movement timeout watchdog
- **Subtrim commands** — Simplified and added range validation

### Hardware
- **Custom wiring** — Full pinout and power architecture redesigned for S2 Mini form factor
- **Power solution** — 7.4V 18650 Li-ion → DC-DC 5V/3A buck, dedicated power rails for servos and ESP32

## Build

Board: `LOLIN S2 Mini` | Upload Speed: `921600` | Partition: `Default 4MB with spiffs`

Libraries: ESP32Servo **v3.0.9**, Adafruit SSD1306, Adafruit GFX

## License

Apache 2.0 — same as original project.
