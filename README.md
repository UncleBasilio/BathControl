# BathControl

English | [Русский](README.ru.md)

A Modbus client (master) demo project for **Zephyr 4.5.0** on **ESP32-S3**.
An educational example from a Modbus programming video course: the controller runs
a "smart bathroom" — humidity-driven ventilation and motion-activated lighting.

> **Counterpart:** [kimi-modbus-sim](https://github.com/UncleBasilio/kimi-modbus-sim) —
> a Modbus device simulator for PC (Python + web dashboard). The firmware is built
> around its exact set of virtual devices.
>
> The firmware was deliberately written by hand, without AI, as a learning exercise.
> Magic constants (addresses, thresholds, timeouts) are left in on purpose:
> they become the teaching material for the next episode about KConfig.

---

## What the firmware does

The controller is a Modbus master running two poll cycles once per second.

### Ventilation (by humidity)

Reads humidity: device **2**, input register **1** (function 04), value ×10.

| Raw value | Humidity | Mode |
| --- | --- | --- |
| ≤ 200 | ≤ 20 % | Both fans off |
| 201–500 | 20–50 % | "Silent" fan, proportional speed |
| > 500 | > 50 % | Both fans |

Commands are sent only when the state **changes**: speed goes to device **1**,
holding 0 (function 06), both fans in a single frame — coils 0–1 (function 0F).

### Lighting (by presence sensors)

Reads 4 sensors: device **4**, discrete inputs **0–3** (function 02) — in one request.

| Situation | Action |
| --- | --- |
| Motion detected | Lamp on (coil 0), brightness 100 % (holding 0 = 1000) |
| 5 s without motion | Brightness 70 % (holding 0 = 700) |
| 2 more quiet seconds | Lamp off (coil 0) |

---

## Devices on the bus

| Address | Device | Registers | Functions |
| --- | --- | --- | --- |
| 1 | Fans | holding 0 — speed (0–1000); coils 0–1 — silent/noisy | 06, 0F |
| 2 | Climate | input 1 — humidity ×10 (input 0 — temperature, unused) | 04 |
| 3 | Bathroom light | coil 0 — lamp; holding 0 — brightness (0–1000) | 05, 06 |
| 4 | Presence sensors | discrete 0–3 — bathtub, toilet, washer, sink | 02 |

---

## Hardware

- Board: **ESP32-S3-DevKitC** (target `esp32s3_devkitc/esp32s3/procpu`).
- Bus: **Modbus RTU** over the native USB port (`usb_serial`), **19200 8N1**.
- The ESP32-S3 native USB disappears on every reset — the PC simulator
  survives this by reopening the port automatically.

## Build and flash

```
west build -b esp32s3_devkitc/esp32s3/procpu path/to/BathControl
west flash
```

## Running the PC counterpart

```
pip install pyserial
python modbus_sim.py --port COM4 --baud 19200
```

Open the dashboard: http://127.0.0.1:8080

The dashboard user plays the role of the **environment**: drags the humidity slider
and "walks around the bathroom" toggling presence sensors. The devices themselves
(fan speed, lamp) are controlled only by the controller — the dashboard
shows them read-only.

---

## Pitfalls demonstrated

- Zephyr's `modbus_write_coils()` expects bits **pre-packed** into bytes
  (wire format, as in the frame) — not one byte per coil like libmodbus.
- The allocation order of bit-fields in a `union` is implementation-defined;
  the demo's trick works on GCC/ESP32 (little-endian) but is not guaranteed portable.
- A single Modbus frame mixes three ordering conventions: 16-bit values are
  big-endian, coil bits are LSB-first, and the CRC is little-endian.

## Video

📺 Overview of the companion simulator: https://www.youtube.com/watch?v=TKPXtqSF3es
