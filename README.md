# MIDI Clock Pedal

ESP32-based MIDI master clock generator with OLED display and 3 simultaneous TRS MIDI outputs. Built with the [midilab/uClock](https://github.com/midilab/uClock) library for high-precision timing.

## Features

- **3 TRS MIDI outputs** (Type A) — clock all your gear simultaneously
- **OLED display** (SH1106 128x64, SPI) — same display used in Ornament & Crime
- **Tap-friendly BPM control** — UP/DOWN buttons with auto-repeat on hold
- **Start/Stop** — sends standard MIDI Start (0xFA) and Stop (0xFC)
- **Configurable clock division** — 8 PPQN modes from 24 (standard) down to 1
- **Visual beat indicator** — LED pulse + on-screen beat dots (4/4)
- **BPM range** — 20 to 300 BPM

## Hardware

### Parts List

| Component | Qty | Notes |
|-----------|-----|-------|
| ESP32 DevKit V1 (WROOM-32) | 1 | Any ESP32 dev board works |
| SH1106 128x64 OLED (SPI) | 1 | Same as Ornament & Crime display |
| 3.5mm TRS jacks | 3 | For MIDI Type A output |
| 220 ohm resistors | 6 | 2 per MIDI output |
| Tactile push buttons | 4 | Momentary, normally open |
| LED (any color) | 1 | Tempo/beat indicator |
| 330 ohm resistor | 1 | LED current limiter |

### Pin Assignments

| Function | GPIO | Notes |
|----------|------|-------|
| OLED SCK | 18 | ESP32 default VSPI CLK |
| OLED MOSI | 23 | ESP32 default VSPI MOSI |
| OLED CS | 5 | Chip select |
| OLED DC | 2 | Data/Command |
| OLED RST | 15 | Reset |
| MIDI OUT 1 | 4 | HardwareSerial(1) TX |
| MIDI OUT 2 | 17 | HardwareSerial(2) TX |
| MIDI OUT 3 | 25 | Serial (UART0) TX remapped |
| BTN BPM UP | 26 | Internal pull-up, active LOW |
| BTN BPM DOWN | 27 | Internal pull-up, active LOW |
| BTN START/STOP | 14 | Internal pull-up, active LOW |
| BTN MODE | 13 | Internal pull-up, active LOW |
| Tempo LED | 33 | Through 330 ohm resistor |

### Wiring

#### MIDI TRS Output (Type A — per jack)

Each of the 3 TRS outputs uses the same circuit with its respective TX pin:

```
                  220 ohm
ESP32 5V ────────[===]──────── Tip   (TRS jack)

                  220 ohm
ESP32 TX ────────[===]──────── Ring  (TRS jack)

ESP32 GND ───────────────────── Sleeve (TRS jack)
```

The 5V rail comes from the ESP32 dev board's USB power pin. This provides
standard MIDI-level current (~5-8 mA) for reliable operation with any
MIDI-compatible receiver.

**TX pin per jack:**
- MIDI OUT 1: GPIO 4
- MIDI OUT 2: GPIO 17
- MIDI OUT 3: GPIO 25

#### Buttons

Each button connects between its GPIO pin and GND. No external resistors
needed — the firmware enables internal pull-ups.

```
GPIO ──────┤ Button ├────── GND
```

#### Tempo LED

```
GPIO 33 ────[330 ohm]────│>|──── GND
                          LED
```

#### OLED Display (SPI module)

| OLED Pin | ESP32 GPIO |
|----------|------------|
| VCC | 3.3V |
| GND | GND |
| SCL/D0 | 18 |
| SDA/D1 | 23 |
| CS | 5 |
| DC | 2 |
| RST | 15 |

### Full Wiring Diagram

```
                         ESP32 DevKit V1
                     ┌───────────────────────┐
                     │                       │
    OLED CS ─────────┤ GPIO5          GPIO26 ├──── BTN UP ──── GND
    OLED DC ─────────┤ GPIO2          GPIO27 ├──── BTN DOWN ── GND
    OLED RST ────────┤ GPIO15         GPIO14 ├──── BTN START ─ GND
                     │                GPIO13 ├──── BTN MODE ── GND
    MIDI TX1 ────────┤ GPIO4                 │
    MIDI TX2 ────────┤ GPIO17         GPIO33 ├──[330R]──LED──GND
    OLED SCK ────────┤ GPIO18                │
    OLED MOSI ───────┤ GPIO23                │
    MIDI TX3 ────────┤ GPIO25           3.3V ├──── OLED VCC
                     │                  GND  ├──── OLED GND
                     │                   5V  ├──── MIDI 5V (all 3 jacks)
                     │                  GND  ├──── MIDI GND (all 3 jacks)
                     └───────────────────────┘
```

## Software Setup

### Dependencies

Install these libraries via Arduino Library Manager (Sketch > Include Library > Manage Libraries):

1. **uClock** by midilab — [GitHub](https://github.com/midilab/uClock)
2. **U8g2** by olikraus — [GitHub](https://github.com/olikraus/U8g2)

### Arduino IDE

1. Install [ESP32 board support](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)
2. Select board: **ESP32 Dev Module**
3. Install the dependencies above
4. Open `midi-clock-pedal/midi-clock-pedal.ino`
5. Upload

### PlatformIO

Create a `platformio.ini` in this repo root:

```ini
[env:esp32]
platform = espressif32
board = esp32dev
framework = arduino
lib_deps =
    midilab/uClock
    olikraus/U8g2
monitor_speed = 115200
```

Then copy `midi-clock-pedal/midi-clock-pedal.ino` to `src/main.cpp` and build.

## Usage

### Controls

| Button | Action |
|--------|--------|
| **UP** | Increase BPM by 1 (hold for auto-repeat) |
| **DOWN** | Decrease BPM by 1 (hold for auto-repeat) |
| **START/STOP** | Toggle MIDI clock on/off |
| **MODE** | Cycle through clock division (PPQN) modes |

### Display Layout

```
┌────────────────┐
│ BPM          ▶ │  ← status icon (▶ play / ■ stop)
│                │
│     120        │  ← current BPM (large)
│                │
│ 24 PPQN  ●○○○ │  ← division mode + beat position
└────────────────┘
```

### Clock Division Modes

The MODE button cycles through these output rates:

| Mode | Output Rate | Use Case |
|------|-------------|----------|
| 24 PPQN | 24 clocks/beat | Standard MIDI clock |
| 12 PPQN | 12 clocks/beat | Half-rate |
| 8 PPQN | 8 clocks/beat | Triplet-based |
| 6 PPQN | 6 clocks/beat | 16th notes |
| 4 PPQN | 4 clocks/beat | Dotted 16th |
| 3 PPQN | 3 clocks/beat | Triplet 8th |
| 2 PPQN | 2 clocks/beat | 8th notes |
| 1 PPQN | 1 clock/beat | Quarter notes only |

### Debug Mode

Set `DEBUG_MODE` to `true` in the sketch to keep USB Serial active at 115200 baud for debugging. This disables MIDI OUT 3 (GPIO 25) since UART0 stays on the USB pins.

## TRS MIDI Type A Standard

This project uses **TRS Type A** wiring as standardized by the MIDI Manufacturers Association:

| TRS | DIN-5 Pin | Signal |
|-----|-----------|--------|
| Tip | Pin 5 | Current source (+5V through 220R) |
| Ring | Pin 4 | Current sink (TX through 220R) |
| Sleeve | Pin 2 | Shield / Ground |

Compatible with all TRS MIDI Type A gear (Korg, Arturia, Make Noise, etc.). For Type B gear, a Type A-to-B adapter cable swaps Tip and Ring.

## License

MIT
