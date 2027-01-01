# HELIO-1 firmware

Firmware of **HELIO-1**, a CubeSat-shaped object you can hold in one hand (1U, 10 × 10 × 11.35 cm). It opens two solar panels, turns them towards the light, and only takes orders from a ground station it has authenticated.

It is a learning project on the security of space systems: the satellite is small, the questions are real. Who may command it? What happens if someone replays an order, opens the case or cuts the power?

The other half is the [ground station](https://github.com/KiiroCode/helio-1-station-sol), a web page with a [simulation you can try](https://kiirocode.github.io/helio-1-station-sol/) without any hardware.

> **Design change**: HELIO-1 is moving to a **single solar panel on the roof**, tilted on two axes by the two servos. The code in this repository still drives the earlier design, two panels on the sides, and this page describes the code as it is.

## Modes

| Mode | What happens |
|---|---|
| Start-up | Screen on, checks |
| Deployment | The panels open one after the other |
| Nominal | Each panel follows the strongest light, or a "virtual sun" computed from the tilt |
| Folded | Panels folded on order from the ground |
| Safe | Panels folded, beacon on, waiting for the ground: fast spin, low battery, abnormal voltage, case opened or restart after a crash |

Safe mode survives a power cut. Outside development mode, only an authenticated ground station can end it.

## Security

- **Pairing by code**: LE Secure Connections with protection against a man in the middle. A random 6-digit code appears on the satellite's own screen, after a press on its button.
- **One code, one attempt**: right or wrong, the window closes.
- **No stored keys**: every connection needs a new code.
- **Encrypted, authenticated access only**: telemetry, commands and log all refuse an unpaired device, and a connection that never authenticates is cut after 60 s.
- **Anti-replay counter** on every command.
- **Tamper response**: opening the case is logged and triggers safe mode, even if it happened while the power was off and the case is still open at start-up.

## Hardware

ESP32-C3 SuperMini, MPU6050 motion sensor, 0.96" OLED screen, two MG90S servos, two BH1750 light sensors. A buzzer, two LEDs and a LiPo battery are supported by the code.

**Status (20 December 2026)**: running on a breadboard powered over USB, without the battery, the buzzer or the LEDs. All bench tests pass except the fast-spin one, postponed until the parts are in their case.

## Code

One header per part of the satellite: `attitude.h`, `panneaux.h`, `liaison.h` (Bluetooth), `journal.h` (log and flash memory), `ecran.h`, `alarmes.h`, `alimentation.h`, `boitier.h`, `bus_i2c.h`. Every setting is in `config.h`; `helio1_v2.ino` ties them together in a loop that never blocks.

## Build

Arduino IDE 2 with the esp32 package 3.x, board **ESP32C3 Dev Module**, **USB CDC On Boot** enabled. The sketch folder must be named `helio1_v2`:

```
git clone https://github.com/KiiroCode/helio-1-firmware helio1_v2
```

The libraries, wiring, calibration and test procedure are in [LISEZMOI.md](LISEZMOI.md), and the bench measurements in [TESTS.md](TESTS.md). Both, like the code comments, are in French.
