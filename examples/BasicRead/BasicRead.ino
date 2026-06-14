/**
 * BasicRead — PS2Controller_AVR example
 *
 * Reads digital buttons and analog stick axes from a DualShock 2 controller
 * and prints them to the Serial monitor at 115200 baud.
 *
 * Wiring (Arduino UNO / Nano):
 * ┌──────────────────────────────────────────────────────────────────────┐
 * │  PS2 Connector      Wire colour   Arduino UNO / Nano pin             │
 * ├──────────────────────────────────────────────────────────────────────┤
 * │  1  DATA            brown         pin 12 (MISO)                      │
 * │                                   + 1–10 kΩ pull-up to 3.3 V        │
 * │  2  CMD             orange        pin 11 (MOSI)                      │
 * │  3  VMOTOR          grey          6–9 V  (separate supply, optional) │
 * │  4  GND             black         GND                                │
 * │  5  VCC             red           3.3 V  (see voltage note below)    │
 * │  6  ATT             yellow        pin 10 (configurable, see ATT_PIN) │
 * │  7  CLK             blue          pin 13 (SCK)                       │
 * │  8  N/C             white         —                                  │
 * │  9  ACK             green         not used                           │
 * └──────────────────────────────────────────────────────────────────────┘
 *
 * Wiring (Arduino Mega 2560):
 * ┌──────────────────────────────────────────────────────────────────────┐
 * │  1  DATA            brown         pin 50 (MISO) + pull-up to 3.3 V  │
 * │  2  CMD             orange        pin 51 (MOSI)                      │
 * │  6  ATT             yellow        pin 10 (configurable, see ATT_PIN) │
 * │  7  CLK             blue          pin 52 (SCK)                       │
 * └──────────────────────────────────────────────────────────────────────┘
 *
 * Voltage note:
 *   The PS2 controller runs at 3.3 V.  Most Arduino AVR boards run at 5 V.
 *   Direct connection works in practice (5 V signals drive the 3.3 V
 *   controller inputs, and the 3.3 V DATA output is read correctly by the
 *   AVR's 5 V input threshold).  For guaranteed compatibility use a 3.3 V
 *   level shifter or run the Arduino at 3.3 V (e.g. 3.3 V Pro Mini).
 *
 * Pull-up note:
 *   The DATA (MISO) line is open-collector on the controller side and MUST
 *   have a pull-up resistor (1–10 kΩ) to VCC.  Use 3.3 V for the pull-up
 *   to keep the controller DATA pin safe.
 *
 * SS pin note:
 *   SPI.begin() (called inside ps2.begin()) configures pin 10 on UNO /
 *   Nano (pin 53 on Mega) as OUTPUT HIGH to keep the AVR in SPI Master
 *   mode.  Do NOT drive that pin LOW from other code while SPI is active.
 */

#include <PS2Controller_AVR.h>

/* ── Configuration ── */
static const uint8_t ATT_PIN = 2;   /* Change to any free digital output */

PS2Controller ps2(ATT_PIN);

/* ── Helpers ── */
static void printError(uint8_t code)
{
    switch (code) {
        case PS2X_ERR_NO_CONTROLLER:
            Serial.println(F("Error 1: No controller found."));
            Serial.println(F("         Check wiring and DATA pull-up resistor."));
            break;
        case PS2X_ERR_NOT_ACCEPTING:
            Serial.println(F("Error 2: Controller found but not accepting commands."));
            Serial.println(F("         Try: ps2.byteDelayUs = 30  before ps2.begin()"));
            Serial.println(F("         Or lower clock: ps2.spiClockHz = 62500UL"));
            break;
        case PS2X_ERR_NO_PRESSURE:
            Serial.println(F("Error 3: Pressures requested but not available on this controller."));
            break;
        default:
            Serial.print(F("Unknown error code: "));
            Serial.println(code);
            break;
    }
}

/* ─────────────────────────────────────────────────────────────────────────── */

void setup()
{
    Serial.begin(115200);

    Serial.println(F("PS2Controller_AVR — BasicRead example"));
    Serial.println(F("--------------------------------------"));

    /* ── Tuning (change BEFORE begin() if needed) ───────────────────── *
     * The default 125 kHz clock samples MISO 4 µs after SCK falls,        *
     * matching the proven PS2X_lib bit-bang timing.  This maximises        *
     * compatibility with clones and wireless adapters.                      *
     * If the controller IS detected but produces unstable readings, or      *
     * you want faster polling, try PS2X_CLK_FREQ_FAST (250 kHz).          */
    // ps2.spiClockHz  = PS2X_CLK_FREQ_FAST;   /* 250 kHz — genuine DS2    */
    // ps2.spiClockHz  = PS2X_CLK_FREQ_FASTEST; /* 500 kHz — verified HW   */
    // ps2.byteDelayUs = PS2X_BYTE_DELAY_FAST;  /* 12 µs — faster polling  */

    uint8_t err = ps2.begin(/* pressures= */ false, /* rumble= */ false);

    if (err != PS2X_OK) {
        printError(err);
        Serial.println(F("Halting. Fix the issue then reset the board."));
        while (true) { ; }
    }

    Serial.print(F("Controller found. Type: "));
    switch (ps2.readType()) {
        case PS2X_DUALSHOCK:   Serial.println(F("DualShock 2"));               break;
        case PS2X_WIRELESS_DS: Serial.println(F("Wireless DualShock"));        break;
        case PS2X_GUITAR_HERO: Serial.println(F("Guitar Hero"));               break;
        case PS2X_GH_DIGITAL:  Serial.println(F("Guitar Hero (digital mode)")); break;
        default:               Serial.println(F("Unknown"));                   break;
    }
    Serial.println();
}

void loop()
{
    /* Poll the controller every 50 ms */
    bool ok = ps2.read();

    if (!ok) {
        Serial.println(F("[read() returned false — controller not in analog mode]"));
        delay(50);
        return;
    }

    /* ── Print all state on one line ── */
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

    delay(50);
}
