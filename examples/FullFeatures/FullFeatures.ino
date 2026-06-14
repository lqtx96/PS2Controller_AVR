/**
 * FullFeatures — PS2Controller_AVR example
 *
 * Demonstrates:
 *   • Analog button pressure values (requires genuine DualShock 2)
 *   • Vibration motor control (requires a 6–9 V VMOTOR supply)
 *   • buttonPressed() / buttonReleased() edge-detection
 *   • readType() controller identification
 *   • Runtime feature enable after begin()
 *
 * Wiring (Arduino UNO / Nano):
 * ┌──────────────────────────────────────────────────────────────────────┐
 * │  PS2 Connector      Wire colour   Arduino UNO / Nano pin             │
 * ├──────────────────────────────────────────────────────────────────────┤
 * │  1  DATA            brown         pin 12 (MISO)                      │
 * │                                   + 1–10 kΩ pull-up to 3.3 V        │
 * │  2  CMD             orange        pin 11 (MOSI)                      │
 * │  3  VMOTOR          grey          6–9 V  (separate supply)           │
 * │  4  GND             black         GND  (common with motor supply)    │
 * │  5  VCC             red           3.3 V  (see voltage note in        │
 * │                                   BasicRead example)                 │
 * │  6  ATT             yellow        pin 10 (configurable, see ATT_PIN) │
 * │  7  CLK             blue          pin 13 (SCK)                       │
 * │  8  N/C             white         —                                  │
 * │  9  ACK             green         not used                           │
 * └──────────────────────────────────────────────────────────────────────┘
 *
 * Wiring (Arduino Mega 2560):
 *   DATA → pin 50 (MISO) + pull-up,  CMD → pin 51 (MOSI),
 *   ATT  → pin 10 (configurable),    CLK → pin 52 (SCK)
 */

#include <PS2Controller_AVR.h>

/* ── Configuration ── */
static const uint8_t ATT_PIN = 10;

PS2Controller ps2(ATT_PIN);

/* ── Demo state ── */
static uint8_t  largeMotor = 0;      /* 0x00–0xFF; values < 0x40 won't spin */
static bool     smallMotor = false;
static uint32_t motorOffAt = 0;      /* millis() when to stop large motor    */

/* ── Helpers ── */
static void printType()
{
    Serial.print(F("Controller type: "));
    switch (ps2.readType()) {
        case PS2X_DUALSHOCK:   Serial.println(F("DualShock 2"));               break;
        case PS2X_WIRELESS_DS: Serial.println(F("Wireless DualShock 2"));      break;
        case PS2X_GUITAR_HERO: Serial.println(F("Guitar Hero"));               break;
        case PS2X_GH_DIGITAL:  Serial.println(F("Guitar Hero (digital mode)")); break;
        default:               Serial.println(F("Unknown"));                   break;
    }
}

/* ─────────────────────────────────────────────────────────────────────────── */

void setup()
{
    Serial.begin(115200);

    Serial.println(F("PS2Controller_AVR — FullFeatures example"));
    Serial.println(F("-----------------------------------------"));

    /* Request both pressure values and rumble in begin().
     * If the controller does not support pressure mode (e.g. a cheap clone),
     * begin() returns PS2X_ERR_NO_PRESSURE — handled gracefully below. */
    uint8_t err = ps2.begin(/* pressures= */ true, /* rumble= */ true);

    if (err == PS2X_ERR_NO_CONTROLLER) {
        Serial.println(F("FATAL: No controller found. Check wiring and pull-up."));
        while (true) { ; }
    }
    if (err == PS2X_ERR_NOT_ACCEPTING) {
        Serial.println(F("FATAL: Controller not accepting commands."));
        Serial.println(F("       Try: ps2.byteDelayUs = 30  before ps2.begin()"));
        Serial.println(F("       Or:  ps2.spiClockHz = 62500UL  before ps2.begin()"));
        while (true) { ; }
    }
    if (err == PS2X_ERR_NO_PRESSURE) {
        Serial.println(F("Note: Pressure mode not available on this controller."));
        Serial.println(F("      Continuing in standard analog mode."));
    }

    printType();

    Serial.println(F("\nControls:"));
    Serial.println(F("  CROSS    -> pulse large motor (half-power, 500 ms)"));
    Serial.println(F("  CIRCLE   -> pulse large motor (full-power, 500 ms)"));
    Serial.println(F("  SQUARE   -> toggle small motor on/off"));
    Serial.println(F("  SELECT   -> print raw button word (hex)"));
    Serial.println(F("  TRIANGLE -> print analog button pressures (if available)"));
    Serial.println();
}

void loop()
{
    /* Auto-stop large motor after the pulse duration expires */
    if (largeMotor != 0 && millis() >= motorOffAt) {
        largeMotor = 0;
    }

    bool ok = ps2.read(smallMotor, largeMotor);

    if (!ok) {
        delay(100);
        return;
    }

    /* ── Edge-detection: button pressed events ── */
    if (ps2.buttonPressed(PSB_CROSS)) {
        Serial.println(F("CROSS  -> large motor half-power for 500 ms"));
        largeMotor = 128;
        motorOffAt = millis() + 500UL;
    }
    if (ps2.buttonPressed(PSB_CIRCLE)) {
        Serial.println(F("CIRCLE -> large motor full-power for 500 ms"));
        largeMotor = 255;
        motorOffAt = millis() + 500UL;
    }
    if (ps2.buttonPressed(PSB_SQUARE)) {
        smallMotor = !smallMotor;
        Serial.print(F("SQUARE -> small motor "));
        Serial.println(smallMotor ? F("ON") : F("OFF"));
    }
    if (ps2.buttonPressed(PSB_SELECT)) {
        Serial.print(F("SELECT -> raw button word = 0x"));
        Serial.println(ps2.buttonData(), HEX);
    }
    if (ps2.buttonPressed(PSB_TRIANGLE)) {
        /* Pressure values are only valid when begin(pressures=true) succeeded
         * with a genuine DS2 controller (mode byte 0x79). */
        Serial.println(F("TRIANGLE -> button pressures:"));
        Serial.print(F("  D-Pad R/L/U/D : "));
        Serial.print(ps2.analog(PSAB_PAD_RIGHT)); Serial.print('/');
        Serial.print(ps2.analog(PSAB_PAD_LEFT));  Serial.print('/');
        Serial.print(ps2.analog(PSAB_PAD_UP));    Serial.print('/');
        Serial.println(ps2.analog(PSAB_PAD_DOWN));
        Serial.print(F("  Tri/Cir/Cro/Sqr: "));
        Serial.print(ps2.analog(PSAB_TRIANGLE));  Serial.print('/');
        Serial.print(ps2.analog(PSAB_CIRCLE));    Serial.print('/');
        Serial.print(ps2.analog(PSAB_CROSS));     Serial.print('/');
        Serial.println(ps2.analog(PSAB_SQUARE));
        Serial.print(F("  L1/R1/L2/R2   : "));
        Serial.print(ps2.analog(PSAB_L1)); Serial.print('/');
        Serial.print(ps2.analog(PSAB_R1)); Serial.print('/');
        Serial.print(ps2.analog(PSAB_L2)); Serial.print('/');
        Serial.println(ps2.analog(PSAB_R2));
    }

    /* ── Print all state on one line (compact for 16-char-wide terminals) ── */
    Serial.print(F("SEL:"));  Serial.print(ps2.button(PSB_SELECT));    Serial.print(F(" "));
    Serial.print(F("STA:"));  Serial.print(ps2.button(PSB_START));     Serial.print(F(" "));
    Serial.print(F("U:"));    Serial.print(ps2.button(PSB_PAD_UP));    Serial.print(F(" "));
    Serial.print(F("D:"));    Serial.print(ps2.button(PSB_PAD_DOWN));  Serial.print(F(" "));
    Serial.print(F("L:"));    Serial.print(ps2.button(PSB_PAD_LEFT));  Serial.print(F(" "));
    Serial.print(F("R:"));    Serial.print(ps2.button(PSB_PAD_RIGHT)); Serial.print(F(" "));
    Serial.print(F("TRI:"));  Serial.print(ps2.button(PSB_TRIANGLE));  Serial.print(F(" "));
    Serial.print(F("CIR:"));  Serial.print(ps2.button(PSB_CIRCLE));    Serial.print(F(" "));
    Serial.print(F("CRO:"));  Serial.print(ps2.button(PSB_CROSS));     Serial.print(F(" "));
    Serial.print(F("SQR:"));  Serial.print(ps2.button(PSB_SQUARE));    Serial.print(F(" "));
    Serial.print(F("L1:"));   Serial.print(ps2.button(PSB_L1));        Serial.print(F(" "));
    Serial.print(F("L2:"));   Serial.print(ps2.button(PSB_L2));        Serial.print(F(" "));
    Serial.print(F("L3:"));   Serial.print(ps2.button(PSB_L3));        Serial.print(F(" "));
    Serial.print(F("R1:"));   Serial.print(ps2.button(PSB_R1));        Serial.print(F(" "));
    Serial.print(F("R2:"));   Serial.print(ps2.button(PSB_R2));        Serial.print(F(" "));
    Serial.print(F("R3:"));   Serial.print(ps2.button(PSB_R3));        Serial.print(F(" "));
    Serial.print(F("LX:"));   Serial.print(ps2.analog(PSS_LX));        Serial.print(F(" "));
    Serial.print(F("LY:"));   Serial.print(ps2.analog(PSS_LY));        Serial.print(F(" "));
    Serial.print(F("RX:"));   Serial.print(ps2.analog(PSS_RX));        Serial.print(F(" "));
    Serial.print(F("RY:"));   Serial.println(ps2.analog(PSS_RY));

    delay(20);  /* ~50 Hz poll rate */
}
