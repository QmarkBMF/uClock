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

#### OLED Display (SPI Module) — Detailed

You need a **7-pin SPI** SH1106 module (not the 4-pin I2C version). These are
usually sold as "1.3 inch OLED SPI SH1106" or "0.96 inch SH1106 SPI 7pin".

**Why SPI instead of I2C?** SPI is significantly faster for display updates
(~8 MHz vs ~400 kHz). This matters for smooth beat dot animation at high BPM.
It also matches the Ornament & Crime hardware.

**Module pin labels vary between manufacturers.** Here are the common ones:

```
7-Pin SPI OLED Module (typical pinout, left to right):
┌──────────────────────────────────────┐
│  GND  VCC  D0  D1  RES  DC  CS      │
│   │    │    │   │    │    │   │      │
│   ○    ○    ○   ○    ○    ○   ○      │
└──────────────────────────────────────┘
```

| OLED Module Pin | Also Labeled As | ESP32 Pin | GPIO | Why This Pin? |
|-----------------|-----------------|-----------|------|---------------|
| **GND** | GND | GND | — | Ground reference |
| **VCC** | VDD, 3V3 | 3.3V | — | Power supply (3.3V only! Not 5V) |
| **D0** | SCL, CLK, SCK, SCLK | D18 | 18 | ESP32 VSPI clock — **hardware SPI, fixed pin** |
| **D1** | SDA, MOSI, SI | D23 | 23 | ESP32 VSPI data out — **hardware SPI, fixed pin** |
| **RES** | RST, RESET | D15 | 15 | Display reset — any GPIO works |
| **DC** | D/C, A0, RS | D2 | 2 | Data/Command select — any GPIO works |
| **CS** | CE, SS | D5 | 5 | Chip select — any GPIO works |

**Key points for the display wiring:**

1. **D0 (SCK) and D1 (MOSI) are fixed** — GPIO 18 and GPIO 23 are the ESP32's
   hardware VSPI bus. Using these pins enables fast hardware SPI. Software SPI
   on other pins would work but be much slower.

2. **CS, DC, RST can be any free GPIO** — we picked 5, 2, and 15 because they
   don't conflict with UART, buttons, or boot strapping (with caveats below).

3. **GPIO 2 note** — GPIO 2 is the onboard LED on most ESP32 DevKit boards.
   Using it for OLED DC is fine; the onboard LED may flicker during display
   updates, which is harmless. GPIO 2 must be LOW during boot (which it will
   be since the display isn't initialized yet).

4. **GPIO 15 note** — Controls debug log output at boot. Pulling it LOW
   suppresses boot messages on Serial. The OLED module typically has a pull-up
   on RST, so this is usually fine. If you see boot issues, add a 10K pull-up
   to 3.3V on this pin.

5. **Power: 3.3V ONLY** — Most SH1106 SPI modules run on 3.3V. Do NOT connect
   VCC to 5V unless your specific module has a voltage regulator (check the
   datasheet). The ESP32's 3.3V rail provides enough current for the OLED.

**Wiring the display step by step:**

```
    OLED Module                ESP32 DevKit V1
    ┌─────────┐              ┌──────────────────┐
    │         │              │                  │
    │ GND ────┼──────────────┤ GND              │
    │ VCC ────┼──────────────┤ 3.3V             │
    │ D0  ────┼──────────────┤ GPIO 18 (VSPI CLK)
    │ D1  ────┼──────────────┤ GPIO 23 (VSPI MOSI)
    │ RES ────┼──────────────┤ GPIO 15          │
    │ DC  ────┼──────────────┤ GPIO 2           │
    │ CS  ────┼──────────────┤ GPIO 5           │
    │         │              │                  │
    └─────────┘              └──────────────────┘
```

That's it for the display — 7 wires, no resistors needed.

---

#### MIDI TRS Output (Type A — per jack)

Each of the 3 TRS outputs uses the same circuit with its respective TX pin.
Two 220 ohm resistors per jack provide current limiting per the MIDI spec.

```
                      220 ohm
   ESP32 5V ─────────[===]─────────── Tip    (TRS jack)
                                        │
                      220 ohm           │    3.5mm TRS Jack
   ESP32 TX ─────────[===]─────────── Ring   (front view)
                                        │       ┌───┐
                                        │    Tip│ ○ │
   ESP32 GND ────────────────────────── Sleeve  │ ○ │Ring
                                             GND│ ═ │
                                                └───┘
```

The 5V rail comes from the ESP32 dev board's USB power pin. This provides
standard MIDI-level current (~5mA) through the optocoupler in the receiving
device.

**Build this circuit 3 times, one for each TX pin:**

```
  MIDI OUT 1:                    MIDI OUT 2:                    MIDI OUT 3:

  5V ──[220R]── Tip              5V ──[220R]── Tip              5V ──[220R]── Tip
  GPIO4─[220R]── Ring            GPIO17─[220R]── Ring           GPIO25─[220R]── Ring
  GND ────────── Sleeve          GND ──────────  Sleeve         GND ──────────  Sleeve
```

**TRS Type A pin mapping** (MIDI Manufacturers Association standard):

```
  3.5mm TRS plug           DIN-5 equivalent
  ┌──────────┐
  │ Tip  ────┼──── Pin 5 ──── +5V source (through 220R)
  │ Ring ────┼──── Pin 4 ──── TX data    (through 220R)
  │ Sleeve ──┼──── Pin 2 ──── Ground
  └──────────┘
```

---

#### Buttons

Each button connects between its GPIO pin and GND. No external pull-up
resistors needed — the firmware enables the ESP32's internal ~45K pull-ups.

```
  Single button wiring:

  ESP32 GPIO ──────┤ ○  ○ ├────── ESP32 GND
                    └──────┘
                   (tactile sw)
```

**All 4 buttons share the same GND rail:**

```
  GPIO 26 ──── BTN UP ─────────┐
  GPIO 27 ──── BTN DOWN ───────┤
  GPIO 14 ──── BTN START/STOP ─┼──── GND (common)
  GPIO 13 ──── BTN MODE ───────┘
```

---

#### Tempo LED

```
                 330 ohm        LED
  GPIO 33 ──────[===]────────│>|────── GND
                           (anode) (cathode)
```

The 330 ohm resistor sets the LED current to ~4mA at 3.3V — visible but
power-efficient. Use 220 ohm for a brighter LED, or 470 ohm for dimmer.

---

### Full Wiring Diagram

```
                          ┌────────────────────────────────────────────────────────┐
                          │              ESP32 DevKit V1 (WROOM-32)               │
                          │                                                        │
                          │    3.3V ○─────────────── OLED VCC                      │
                          │     GND ○──┬──────────── OLED GND                      │
                          │            ├──────────── All 3 TRS Sleeves             │
                          │            ├──────────── All 4 button commons          │
                          │            └──────────── LED cathode (through 330R)    │
                          │      5V ○──┬──[220R]──── TRS 1 Tip                     │
                          │            ├──[220R]──── TRS 2 Tip                     │
                          │            └──[220R]──── TRS 3 Tip                     │
                          │                                                        │
       OLED CS ───────────┤ GPIO 5                              GPIO 26 ├──── BTN UP
       OLED DC ───────────┤ GPIO 2                              GPIO 27 ├──── BTN DOWN
       OLED RST ──────────┤ GPIO 15                             GPIO 14 ├──── BTN START/STOP
                          │                                     GPIO 13 ├──── BTN MODE
   ┌── TRS1 Ring ─[220R]─┤ GPIO 4                                      │
   │                      │                              GPIO 33 ├─[330R]─── LED+ ─── LED- ─┐
   ├── TRS2 Ring ─[220R]─┤ GPIO 17                                     │                    │
   │                      │                                             │                GND ┘
   ├── TRS3 Ring ─[220R]─┤ GPIO 25                                     │
   │                      │                                             │
   │   OLED SCK ──────────┤ GPIO 18  (VSPI CLK  — fixed for HW SPI)    │
   │   OLED MOSI ─────────┤ GPIO 23  (VSPI MOSI — fixed for HW SPI)    │
   │                      │                                             │
   │                      └─────────────────────────────────────────────┘
   │
   │  ┌─── TRS Jack 1 ───┐   ┌─── TRS Jack 2 ───┐   ┌─── TRS Jack 3 ───┐
   │  │ Tip ──── 5V(220R) │   │ Tip ──── 5V(220R) │   │ Tip ──── 5V(220R) │
   │  │ Ring ─── GPIO4    │   │ Ring ─── GPIO17   │   │ Ring ─── GPIO25   │
   │  │ Sleeve ─ GND      │   │ Sleeve ─ GND      │   │ Sleeve ─ GND      │
   │  └───────────────────┘   └───────────────────┘   └───────────────────┘
   │              (220R on each Tip and Ring line)
   │
   │  Total resistors:  6x 220 ohm (MIDI)  +  1x 330 ohm (LED)  =  7 resistors
   └──────────────────────────────────────────────────────────────────────────────
```

### Breadboard Prototype Hookup

For prototyping, here's the suggested breadboard layout:

```
  Power rails:
    ESP32 3.3V ──── breadboard + rail (red)
    ESP32 5V   ──── breadboard + rail (orange) ← MIDI power only
    ESP32 GND  ──── breadboard - rail (blue)

  OLED (7 wires, no components):
    GND  → blue rail
    VCC  → red rail (3.3V)
    D0   → GPIO 18 (yellow wire)
    D1   → GPIO 23 (green wire)
    RES  → GPIO 15 (white wire)
    DC   → GPIO 2  (gray wire)
    CS   → GPIO 5  (purple wire)

  MIDI (per jack: 2 resistors + 3 wires):
    Place 220R from orange rail (+5V) to TRS Tip
    Place 220R from GPIO TX to TRS Ring
    Wire blue rail (GND) to TRS Sleeve

  Buttons (4 wires each, no components):
    One leg to GPIO pin
    Other leg to blue rail (GND)

  LED (1 resistor + 2 wires):
    GPIO 33 → 330R → LED anode (+)
    LED cathode (-) → blue rail (GND)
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
