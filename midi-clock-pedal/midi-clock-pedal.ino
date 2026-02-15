/*
 * MIDI Clock Pedal
 *
 * ESP32-based MIDI master clock generator with OLED display.
 * Outputs MIDI clock on up to 3 TRS Type A jacks simultaneously.
 *
 * Hardware:
 *   - ESP32 DevKit V1 (WROOM-32)
 *   - SH1106 128x64 OLED (SPI) — same as Ornament & Crime
 *   - 3x 3.5mm TRS jacks (Type A MIDI)
 *   - 4x tactile buttons
 *   - 1x LED (tempo indicator)
 *
 * Dependencies (install via Arduino Library Manager):
 *   - midilab/uClock  (https://github.com/midilab/uClock)
 *   - olikraus/U8g2   (https://github.com/olikraus/U8g2)
 */

#include <uClock.h>
#include <U8g2lib.h>
#include <SPI.h>

// ── Configuration ──────────────────────────────────────────────
// Set to true to keep USB Serial for debugging (disables MIDI OUT 3).
// Set to false for production use with all 3 MIDI outputs.
#define DEBUG_MODE false

// ── Pin Assignments ────────────────────────────────────────────
// OLED display (hardware SPI: SCK=GPIO18, MOSI=GPIO23)
#define PIN_OLED_CS    5
#define PIN_OLED_DC    2
#define PIN_OLED_RST   15

// MIDI TRS outputs (UART TX at 31250 baud)
#define PIN_MIDI_TX1   4      // HardwareSerial(1)
#define PIN_MIDI_TX2   17     // HardwareSerial(2)
#define PIN_MIDI_TX3   25     // Serial (UART0 remapped) — DEBUG_MODE must be false

// Buttons (active LOW, internal pull-up)
#define PIN_BTN_UP         26
#define PIN_BTN_DOWN       27
#define PIN_BTN_STARTSTOP  14
#define PIN_BTN_MODE       13

// Tempo LED
#define PIN_LED            33

// ── MIDI Protocol Bytes ────────────────────────────────────────
#define MIDI_CLOCK   0xF8
#define MIDI_START   0xFA
#define MIDI_STOP    0xFC

// ── Hardware Serial Ports ──────────────────────────────────────
HardwareSerial MidiOut1(1);
HardwareSerial MidiOut2(2);

// ── OLED Display ───────────────────────────────────────────────
U8G2_SH1106_128X64_NONAME_F_4W_HW_SPI display(
    U8G2_R0, PIN_OLED_CS, PIN_OLED_DC, PIN_OLED_RST);

// ── Clock Division Table ───────────────────────────────────────
// uClock fires the sync callback at 24 PPQN (standard MIDI rate).
// The divisor reduces the output rate for non-standard applications.
struct Division {
    uint8_t     divisor;
    const char *label;
};

static const Division DIVISIONS[] = {
    { 1, "24 PPQN"},   // standard MIDI clock
    { 2, "12 PPQN"},
    { 3,  "8 PPQN"},
    { 4,  "6 PPQN"},
    { 6,  "4 PPQN"},
    { 8,  "3 PPQN"},
    {12,  "2 PPQN"},
    {24,  "1 PPQN"},   // quarter notes only
};
static const uint8_t NUM_DIVISIONS = sizeof(DIVISIONS) / sizeof(DIVISIONS[0]);

// ── Application State ──────────────────────────────────────────
static float    bpm          = 120.0f;
static bool     running      = false;
static uint8_t  divIndex     = 0;

static volatile bool     beatPulse = false;
static volatile uint32_t tickCount = 0;

static bool          displayDirty = true;
static unsigned long ledOffAt     = 0;

// ── BPM Limits ─────────────────────────────────────────────────
static const float BPM_MIN = 20.0f;
static const float BPM_MAX = 300.0f;

// ── Timing Constants ───────────────────────────────────────────
static const unsigned long LED_PULSE_MS   = 40;
static const unsigned long DEBOUNCE_MS    = 50;
static const unsigned long HOLD_DELAY_MS  = 500;
static const unsigned long REPEAT_MS      = 80;

// ── Button Handling ────────────────────────────────────────────
enum BtnId : uint8_t {
    BTN_UP        = 0,
    BTN_DOWN      = 1,
    BTN_STARTSTOP = 2,
    BTN_MODE      = 3
};

static const uint8_t BTN_PINS[] = {
    PIN_BTN_UP, PIN_BTN_DOWN, PIN_BTN_STARTSTOP, PIN_BTN_MODE
};
static const uint8_t NUM_BTNS = 4;

static bool          btnState[NUM_BTNS];
static bool          btnPrev[NUM_BTNS];
static bool          btnReading[NUM_BTNS];
static unsigned long btnDebounceAt[NUM_BTNS];
static unsigned long btnHoldStart[2];    // UP and DOWN only
static unsigned long btnLastRepeat[2];

// ════════════════════════════════════════════════════════════════
//  MIDI Output
// ════════════════════════════════════════════════════════════════

inline void midiSend(uint8_t b) {
    MidiOut1.write(b);
    MidiOut2.write(b);
#if !DEBUG_MODE
    Serial.write(b);
#endif
}

// ════════════════════════════════════════════════════════════════
//  uClock Callbacks (called from timer task context)
// ════════════════════════════════════════════════════════════════

void onSync24(uint32_t tick) {
    // Send MIDI clock at the configured division rate
    if (tick % DIVISIONS[divIndex].divisor == 0) {
        midiSend(MIDI_CLOCK);
    }
    // Flag a beat pulse every quarter note (24 ticks)
    if (tick % 24 == 0) {
        beatPulse = true;
    }
    tickCount = tick;
}

void onClockStart() {
    midiSend(MIDI_START);
}

void onClockStop() {
    midiSend(MIDI_STOP);
}

// ════════════════════════════════════════════════════════════════
//  Button Functions
// ════════════════════════════════════════════════════════════════

void buttonsInit() {
    for (uint8_t i = 0; i < NUM_BTNS; i++) {
        pinMode(BTN_PINS[i], INPUT_PULLUP);
        btnState[i]     = HIGH;
        btnPrev[i]      = HIGH;
        btnReading[i]   = HIGH;
        btnDebounceAt[i] = 0;
    }
    btnHoldStart[0] = btnHoldStart[1] = 0;
    btnLastRepeat[0] = btnLastRepeat[1] = 0;
}

void buttonsRead() {
    unsigned long now = millis();
    for (uint8_t i = 0; i < NUM_BTNS; i++) {
        bool r = digitalRead(BTN_PINS[i]);
        if (r != btnReading[i]) {
            btnDebounceAt[i] = now;
        }
        btnReading[i] = r;
        if ((now - btnDebounceAt[i]) > DEBOUNCE_MS) {
            btnPrev[i]  = btnState[i];
            btnState[i] = r;
        }
    }
}

static inline bool btnPressed(uint8_t id) {
    return (btnState[id] == LOW) && (btnPrev[id] == HIGH);
}

static inline bool btnHeld(uint8_t id) {
    return (btnState[id] == LOW);
}

void adjustBpm(float delta) {
    bpm = constrain(bpm + delta, BPM_MIN, BPM_MAX);
    uClock.setTempo(bpm);
    displayDirty = true;
}

void buttonsHandle() {
    unsigned long now = millis();

    // ── BPM UP ──
    if (btnPressed(BTN_UP)) {
        adjustBpm(1.0f);
        btnHoldStart[0]  = now;
        btnLastRepeat[0] = now;
    } else if (btnHeld(BTN_UP) && (now - btnHoldStart[0]) > HOLD_DELAY_MS) {
        if ((now - btnLastRepeat[0]) > REPEAT_MS) {
            adjustBpm(1.0f);
            btnLastRepeat[0] = now;
        }
    }

    // ── BPM DOWN ──
    if (btnPressed(BTN_DOWN)) {
        adjustBpm(-1.0f);
        btnHoldStart[1]  = now;
        btnLastRepeat[1] = now;
    } else if (btnHeld(BTN_DOWN) && (now - btnHoldStart[1]) > HOLD_DELAY_MS) {
        if ((now - btnLastRepeat[1]) > REPEAT_MS) {
            adjustBpm(-1.0f);
            btnLastRepeat[1] = now;
        }
    }

    // ── START / STOP ──
    if (btnPressed(BTN_STARTSTOP)) {
        if (running) {
            uClock.stop();
            running = false;
        } else {
            uClock.start();
            running = true;
        }
        displayDirty = true;
    }

    // ── MODE (cycle PPQN division) ──
    if (btnPressed(BTN_MODE)) {
        divIndex = (divIndex + 1) % NUM_DIVISIONS;
        displayDirty = true;
    }
}

// ════════════════════════════════════════════════════════════════
//  Display
// ════════════════════════════════════════════════════════════════

void displaySplash() {
    display.clearBuffer();
    display.setFont(u8g2_font_helvB12_tr);
    display.drawStr(10, 26, "MIDI  Clock");
    display.setFont(u8g2_font_helvR08_tr);
    display.drawStr(36, 42, "Pedal  v1.0");
    display.drawStr(12, 58, "midilab/uClock");
    display.sendBuffer();
}

void displayUpdate() {
    display.clearBuffer();

    // ── Top bar: "BPM" label + play/stop icon ──
    display.setFont(u8g2_font_helvR08_tr);
    display.drawStr(2, 9, "BPM");

    if (running) {
        // Filled play triangle
        display.drawTriangle(116, 1, 116, 10, 126, 5);
    } else {
        // Filled stop square
        display.drawBox(117, 1, 9, 9);
    }

    // ── Center: large BPM value ──
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", (int)bpm);
    display.setFont(u8g2_font_logisoso32_tn);
    int w = display.getStrWidth(buf);
    display.drawStr((128 - w) / 2, 46, buf);

    // ── Bottom bar: PPQN mode + beat dots ──
    display.setFont(u8g2_font_helvR08_tr);
    display.drawStr(2, 62, DIVISIONS[divIndex].label);

    // 4 beat indicator dots (4/4 time)
    uint8_t beat = (tickCount / 24) % 4;
    for (uint8_t i = 0; i < 4; i++) {
        int x = 88 + i * 11;
        int y = 59;
        if (running && i == beat) {
            display.drawDisc(x, y, 3);   // filled = current beat
        } else {
            display.drawCircle(x, y, 3); // outline
        }
    }

    display.sendBuffer();
}

// ════════════════════════════════════════════════════════════════
//  Setup
// ════════════════════════════════════════════════════════════════

void setup() {
    // ── MIDI serial ports ──
    MidiOut1.begin(31250, SERIAL_8N1, -1, PIN_MIDI_TX1);
    MidiOut2.begin(31250, SERIAL_8N1, -1, PIN_MIDI_TX2);

#if DEBUG_MODE
    Serial.begin(115200);
    Serial.println("MIDI Clock Pedal — DEBUG MODE");
    Serial.println("MIDI OUT 3 disabled, USB Serial active.");
#else
    // Remap UART0 TX to GPIO25 for 3rd MIDI output
    Serial.begin(31250, SERIAL_8N1, -1, PIN_MIDI_TX3);
#endif

    // ── LED ──
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, LOW);

    // ── Buttons ──
    buttonsInit();

    // ── OLED display ──
    display.begin();
    display.setContrast(200);
    displaySplash();
    delay(1500);

    // ── uClock ──
    uClock.setOnSync(uClock.PPQN_24, onSync24);
    uClock.setOnClockStart(onClockStart);
    uClock.setOnClockStop(onClockStop);
    uClock.init();
    uClock.setTempo(bpm);

    // Initial display
    displayUpdate();
}

// ════════════════════════════════════════════════════════════════
//  Main Loop
// ════════════════════════════════════════════════════════════════

void loop() {
    unsigned long now = millis();

    // ── Buttons ──
    buttonsRead();
    buttonsHandle();

    // ── Beat LED pulse ──
    if (beatPulse) {
        beatPulse = false;
        digitalWrite(PIN_LED, HIGH);
        ledOffAt = now + LED_PULSE_MS;
        displayDirty = true;
    }
    if (now >= ledOffAt && digitalRead(PIN_LED)) {
        digitalWrite(PIN_LED, LOW);
    }

    // ── Display ──
    if (displayDirty) {
        displayUpdate();
        displayDirty = false;
    }
}
