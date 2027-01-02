# DIY Bond Bridge — Artika Ceiling Fan Controller

A custom ESP32-based device that replaces the Bond Bridge to control Artika ceiling fans (remote models REM-ART-1 and REM-ARTC-3) over 433 MHz RF. Supports multiple fans, Alexa voice control, and a web interface. All communication is strictly local — no cloud services, no internet dependency.

## Overview

This firmware turns an ESP32 + CC1101 transceiver module into a fully-featured fan/light controller with:

- **RF Communication** — Direct 433.92 MHz OOK/ASK control of Artika fan receivers
- **Multi-Device** — Control multiple fans (Bedroom, Dining Room) from one ESP32
- **Alexa Voice Control** — "Alexa, turn on bedroom fan" — works locally, no hub or subscription
- **Web UI** — Browser-based control panel and setup wizard (responsive, mobile-friendly)
- **State Tracking** — Alexa and Web UI stay in sync (toggle-aware)
- **OTA Updates** — Firmware updates over WiFi with rollback protection
- **NVS Persistence** — Learned codes survive reboots and power cycles

## Hardware

| Component | Specification |
|-----------|--------------|
| MCU | ACEBOTT ESP32 Max V1.0 (ESP-WROOM-32, 4 MB flash) |
| RF Module | CC1101 433 MHz transceiver module |
| Interface | SPI (VSPI) |
| Frequency | 433.92 MHz (OOK/ASK modulation) |
| Power | 3.3V from ESP32 regulator |

### Wiring

| CC1101 Pin | ESP32 Pin | Function |
|------------|-----------|----------|
| MOSI (SI) | GPIO 23 | SPI Data Out |
| MISO (SO) | GPIO 19 | SPI Data In |
| SCK | GPIO 18 | SPI Clock |
| CSN (CS) | GPIO 27 | Chip Select |
| GDO0 | GPIO 4 | TX/RX Data |
| GDO2 | (not connected) | — |
| VCC | 3.3V | Power |
| GND | GND | Ground |

## Building

### Prerequisites

- [PlatformIO](https://platformio.org/) (CLI or VS Code extension)
- Python 3.x (for PlatformIO)

### Compile Firmware

Builds the firmware binary without uploading. Use this to check for errors.

```bash
pio run -e esp32dev
```

### Upload Firmware

Compiles and flashes the firmware to your ESP32 over USB.

```bash
pio run -e esp32dev --target upload
```

### Update Firmware Over WiFi

Build the firmware, then upload `.pio/build/esp32dev/firmware.bin` on the board's Update page (`http://<board-ip>:8080/ota`). The board restarts into the new firmware by itself. Learned codes and WiFi settings are kept. This doesn't update the web UI files; use `uploadfs` for those.

### Upload Web UI (SPIFFS)

Uploads the HTML/CSS/JS files to the ESP32's flash storage. Run this once, and again if you change any web UI files.

```bash
pio run -e esp32dev --target uploadfs
```

### Serial Monitor

Opens a live connection to the ESP32 at 115200 baud for debug output and serial commands.

```bash
pio device monitor
```

## Getting Started

### 1. Flash the firmware and web UI

```bash
pio run -e esp32dev --target upload
pio run -e esp32dev --target uploadfs
```

### 2. Connect to WiFi

On first boot, the ESP32 starts an access point: **ArtikaBridge-Setup**. Connect and go to `http://192.168.4.1/config` to enter your WiFi credentials. After saving, it joins your network.

### 3. Learn your remote buttons

Each room has its own remote:

| Room | Device | Remote |
|------|--------|--------|
| Bedroom | 0 | REM-ART-1 |
| Dining Room | 1 | REM-ARTC-3 |

Open the Web UI at `http://<device-ip>:8080/setup`:

1. Select the room tab (**Bedroom** or **Dining Room**)
2. Click **Learn** next to "Fan ON/OFF"
3. Press the fan power button on that room's Artika remote
4. Wait for ✓, then click **Test** to verify
5. Repeat for each button (Light, Speeds, Dimmer, CCT, etc.)
6. Switch to the other room tab and learn its remote

### 4. Control your fans

After learning, you can control the fans from:

- **Web UI** — `http://<device-ip>:8080/` (select room tab, press buttons)
- **Alexa** — "Alexa, turn on bedroom fan" / "Alexa, turn off dining room light"
- **Serial** — For debugging and advanced commands

### 5. Pair with Alexa

1. Make sure ESP32 is on the same WiFi as your Echo
2. Say: "Alexa, discover devices"
3. Alexa finds 4 devices: **Bedroom Fan**, **Bedroom Light**, **Dining Room Fan**, **Dining Room Light**

## Web UI

Access at `http://<device-ip>:8080/`:

| Page | URL | Description |
|------|-----|-------------|
| Control | `/` | Fan/light buttons with room selector tabs |
| Setup | `/setup` | Learn remote buttons per room |
| Update | `/ota` | Firmware upload |

## Alexa Voice Commands

| Voice command | Action |
|---------------|--------|
| "Alexa, turn on bedroom fan" | Toggle bedroom fan on |
| "Alexa, turn off bedroom fan" | Toggle bedroom fan off |
| "Alexa, set bedroom fan to 50%" | Set speed (maps to Low/Med/High) |
| "Alexa, turn on dining room light" | Toggle dining room light on |
| "Alexa, turn off dining room light" | Toggle dining room light off |

State tracking: Alexa and the Web UI share state. If you turn the fan on from the Web UI, Alexa knows it's on. Saying "turn off" will only send the toggle if it's currently on.

The fan can't report back, so the bridge tracks what the state should be:

- It is saved to flash, so it survives a restart.
- The bridge listens for the original remotes and follows the buttons you learned on the Setup page.
- It can still go wrong: a command or remote press isn't received, a built-in fan timer runs out, a button that isn't learned (such as All on/off) is used, or the fan loses power.

If on/off acts reversed, tell the bridge what the light is really doing. This doesn't transmit anything:

```
curl -X POST http://<device-ip>:8080/api/light -H "Content-Type: application/json" -d '{"device": 0, "action": "assume_on"}'
```

Use `assume_off` if the light is off, `"device": 1` for the Dining Room, and `/api/fan` for the fan. `GET /api/status?device=0` shows the tracked state.

## Apple Home, Siri and Nest

[homebridge-artika](homebridge-artika/README.md) is a Homebridge plugin for a Raspberry Pi. It puts the fans and lights in Apple Home and runs the fans when a Nest thermostat heats or cools.

### Artika Nest Bridge

Artika Nest Bridge is the name of the plugin's Nest part on Google's sign-in page. With the owner's permission, it asks Google once a minute whether the thermostat is heating or cooling. It runs the ceiling fans on low during that time and stops them 5 minutes after it ends. It only reads the thermostat, and keeps the Google sign-in on the Raspberry Pi. This optional part needs the internet; the ESP32 firmware doesn't.

[Privacy policy](https://github.com/usemam/artika/blob/main/PRIVACY.md) · [Terms of service](https://github.com/usemam/artika/blob/main/TERMS.md)

## Supported Remote Buttons

Based on the Artika REM-ARTC-3 remote (Dining Room). According to its FCC manual, REM-ART-1 (Bedroom) has the same buttons except CCT COOL and CCT WARM, so leave those two as "Not learned" for the Bedroom:

| Button | Function |
|--------|----------|
| LIGHT ON/OFF | Toggle light power |
| FAN ON/OFF | Toggle fan power |
| LOW / MED / HIGH | Set fan speed |
| FWR / REV | Toggle fan direction |
| DIMMER ☀ (up) | Increase brightness |
| DIMMER ☀ (down) | Decrease brightness |
| CCT COOL | Set cool color temperature |
| CCT WARM | Set warm color temperature |
| TIMER 1H | Auto-off timer 1 hour |
| TIMER 4H | Auto-off timer 4 hours |

## Serial Console

For debugging and advanced use (`pio device monitor`):

```
CAPTURE:
  learn <name>     — Learn a remote button
  rawcap           — Raw pulse capture (advanced)
  scanall          — Listen for 433 MHz signals
  sendraw          — Replay last raw capture

CONTROL:
  send <number>    — Send a learned code
  codes            — Show all learned codes

DIAGNOSTICS:
  status           — Show device/radio/WiFi status
  rssi             — Signal strength monitor
  diag             — CC1101 hardware test
  help             — Show all commands
```

## Architecture

```
ESP32 + CC1101 (433 MHz OOK)
  │
  ├── Web UI (port 8080) ─── Control page + Setup page
  ├── Alexa (port 80) ────── fauxmoESP (Hue emulation)
  ├── Serial Console ─────── Debug + manual commands
  │
  └── ArtikaCodeSender ────── Stores raw pulse timings per device
       ├── Device 0 (Bedroom): fan, light, speeds, dimmer, cct, timer
       └── Device 1 (Dining Room): fan, light, speeds, dimmer, cct, timer
```

## How It Works

1. The CC1101 captures raw RF pulse timings from the original Artika remote
2. Pulses are decoded and stored in NVS (flash) per device per button
3. When a command is sent (UI/Alexa/serial), the exact captured timings are replayed
4. State tracking counts toggles to keep UI and Alexa in sync
5. Everything runs locally on your WiFi — no cloud, no internet required

## Partition Table

| Partition | Size | Purpose |
|-----------|------|---------|
| nvs | 20 KB | Configuration + learned codes |
| otadata | 8 KB | OTA boot tracking |
| app0 | 1920 KB | Primary firmware |
| app1 | 1920 KB | OTA update partition |
| spiffs | 192 KB | Web UI static assets |

## Troubleshooting

- **CC1101 not found** — Check SPI wiring (MOSI/MISO/SCK/CSN). Run `diag` command.
- **Learn fails** — Press the remote button close to the CC1101 antenna. Hold for 1-2 seconds. A code is saved only after it was received twice, unchanged.
- **Fan doesn't respond** — Verify with `rawcap` then `sendraw`. `sendraw` should report 24 bits and 49 pulses. If sendraw works, codes are stored correctly.
- **Alexa can't find devices** — Must be on same WiFi. Try "Alexa, discover devices" again.
- **State out of sync** — Power cycle the fan, then toggle via the UI to reset state.

## License

This project is for personal/educational use. The Artika fan protocol details are derived from independent reverse engineering.
