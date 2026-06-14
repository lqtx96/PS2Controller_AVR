/**
 * @file    PS2Controller_AVR.h
 * @brief   Sony PlayStation 2 DualShock controller library for Arduino AVR
 *          boards (UNO, Nano, Mega, Pro Mini, …) using hardware SPI.
 *
 * Protocol references:
 *   https://store.curiousinventor.com/guides/PS2
 *   https://gamesx.com/controldata/psxcont/psxcont.htm
 *
 * ── Hardware notes (Arduino AVR boards) ──────────────────────────────────
 *
 *  ⚠ VOLTAGE WARNING ────────────────────────────────────────────────────
 *  Most AVR-based Arduinos operate at 5 V.  The PS2 controller runs at
 *  3.3 V.  Direct connection is broadly safe in practice because:
 *    • CMD, CLK, ATT lines: 5 V HIGH from the AVR drives the controller's
 *      3.3 V logic inputs — most official Sony and clone DS2 pads accept
 *      5 V on their input lines without damage.
 *    • DATA line: the controller outputs 3.3 V; an AVR 5 V digital input
 *      reads HIGH at ≥ 0.6 × VCC = 3.0 V, so 3.3 V is read reliably.
 *  For guaranteed long-term safety, use a 3.3 V level shifter (e.g. TXB0104
 *  or a simple voltage divider on the DATA line) or run the AVR at 3.3 V
 *  (e.g. 3.3 V Pro Mini at 8 MHz).
 *  ───────────────────────────────────────────────────────────────────────
 *
 *  Hardware SPI pins:
 *
 *    Board        MOSI   MISO   SCK    SS (hardware — kept OUTPUT HIGH)
 *    ─────────    ────   ────   ───    ────────────────────────────────
 *    UNO / Nano   11     12     13     10
 *    Mega 2560    51     50     52     53
 *    Leonardo /
 *    Micro        ICSP-4 ICSP-1 ICSP-3 (no dedicated header pin for SS)
 *    Pro Mini     11     12     13     10
 *
 *  ATT (Attention/CS, PS2 connector pin 6) → any free digital output pin.
 *
 *  The DATA (MISO) line on the controller is open-collector and REQUIRES a
 *  pull-up resistor (1–10 kΩ) to VCC (3.3 V recommended; 5 V works too,
 *  but 3.3 V is gentler on the controller).
 *
 *  Motor power (PS2 connector pin 3, grey wire) requires a separate
 *  6–9 V supply.  Connect its GND in common with the Arduino GND.
 *
 * PS2 connector pin-out (looking at plug):
 *   1  DATA   (brown)  → SPI MISO + 1-10 kΩ pull-up
 *   2  CMD    (orange) → SPI MOSI
 *   3  VMOTOR (grey)   → 6–9 V  (for rumble motors, optional)
 *   4  GND    (black)  → GND
 *   5  VCC    (red)    → 3.3 V  (or 5 V — see voltage warning above)
 *   6  ATT    (yellow) → any GPIO output  (e.g. pin 10 on UNO)
 *   7  CLK    (blue)   → SPI SCK
 *   8  N/C    (white)
 *   9  ACK    (green)  → optional, not used by this driver
 *
 * SPI configuration:
 *   - Mode 3  (CPOL = 1, CPHA = 1): clock idle HIGH, data launched on
 *     the falling edge, sampled on the rising edge.
 *   - Clock ≤ 500 kHz  (250 kHz recommended for Guitar Hero controllers
 *     and problematic wireless adapters).
 *   - LSB first — AVR SPI hardware natively supports LSB-first transmission
 *     via the DORD bit in SPCR.  The Arduino SPI library exposes this
 *     through SPISettings(freq, LSBFIRST, mode).  No software bit-reversal
 *     is required (unlike the SAM3X8E / DUE version of this library).
 *
 *  ⚠ SS PIN NOTE ─────────────────────────────────────────────────────────
 *  SPI.begin() configures the hardware SS pin (pin 10 on UNO, pin 53 on
 *  Mega) as OUTPUT HIGH so that the AVR SPI peripheral remains in Master
 *  mode.  Do NOT drive this pin LOW externally or use it as a general
 *  output while SPI is active.  Any free pin can be used for ATT instead.
 *  ───────────────────────────────────────────────────────────────────────
 *
 * Ported / re-written from:
 *   - Bill Porter's PS2X AVR library  (http://www.billporter.info/?p=240)
 *   - Arduino DUE port in this repository (PS2Controller_DUE)
 *
 * License: GNU GPL v3 or later
 */

#ifndef PS2CONTROLLER_AVR_H
#define PS2CONTROLLER_AVR_H

#include <Arduino.h>
#include <SPI.h>
#include <stdint.h>
#include <string.h>

/* ── Optional debug output ────────────────────────────────────────────────── *
 * Uncomment to echo every command/response packet to the Serial monitor.      *
 * Note: F() macro stores strings in flash (PROGMEM) to save SRAM.            */
// #define PS2_AVR_DEBUG

/* ── Button bitmasks (active HIGH after inversion) ───────────────────────── */
/** @defgroup PS2_Buttons Button bit-masks
 *  Bits are SET when the button IS pressed (protocol is active-low;
 *  the library inverts the word before returning it to callers).
 * @{ */
#define PSB_SELECT      0x0001U  /**< Select                  */
#define PSB_L3          0x0002U  /**< Left  stick push        */
#define PSB_R3          0x0004U  /**< Right stick push        */
#define PSB_START       0x0008U  /**< Start                   */
#define PSB_PAD_UP      0x0010U  /**< D-pad Up                */
#define PSB_PAD_RIGHT   0x0020U  /**< D-pad Right             */
#define PSB_PAD_DOWN    0x0040U  /**< D-pad Down              */
#define PSB_PAD_LEFT    0x0080U  /**< D-pad Left              */
#define PSB_L2          0x0100U  /**< L2 trigger              */
#define PSB_R2          0x0200U  /**< R2 trigger              */
#define PSB_L1          0x0400U  /**< L1 shoulder             */
#define PSB_R1          0x0800U  /**< R1 shoulder             */
#define PSB_TRIANGLE    0x1000U  /**< Triangle / Green        */
#define PSB_CIRCLE      0x2000U  /**< Circle   / Red          */
#define PSB_CROSS       0x4000U  /**< Cross    / Blue         */
#define PSB_SQUARE      0x8000U  /**< Square   / Pink         */

/* Colour aliases */
#define PSB_GREEN   PSB_TRIANGLE
#define PSB_RED     PSB_CIRCLE
#define PSB_BLUE    PSB_CROSS
#define PSB_PINK    PSB_SQUARE
/** @} */

/* ── Guitar Hero button bitmasks ─────────────────────────────────────────── */
/** @defgroup PS2_GH Guitar Hero button bit-masks
 * @{ */
#define GH_UP_STRUM     0x0010U
#define GH_DOWN_STRUM   0x0040U
#define GH_LEFT_STRUM   0x0080U
#define GH_RIGHT_STRUM  0x0020U
#define GH_STAR_POWER   0x0100U
#define GH_GREEN_FRET   0x0200U
#define GH_YELLOW_FRET  0x1000U
#define GH_RED_FRET     0x2000U
#define GH_BLUE_FRET    0x4000U
#define GH_ORANGE_FRET  0x8000U
#define GH_WHAMMY_BAR   8U       /**< Index into PS2data[] for whammy bar */
/** @} */

/* ── Analog stick byte indices into the raw data buffer ──────────────────── */
/** @defgroup PS2_Sticks Stick indices (use with analog())
 * @{ */
#define PSS_RX  5U   /**< Right stick X-axis  (0x00=left,  0xFF=right) */
#define PSS_RY  6U   /**< Right stick Y-axis  (0x00=up,    0xFF=down)  */
#define PSS_LX  7U   /**< Left  stick X-axis  (0x00=left,  0xFF=right) */
#define PSS_LY  8U   /**< Left  stick Y-axis  (0x00=up,    0xFF=down)  */
/** @} */

/* ── Analog button pressure byte indices ─────────────────────────────────── */
/** @defgroup PS2_Pressure Pressure indices (use with analog(), requires pressures=true)
 * @{ */
#define PSAB_PAD_RIGHT   9U
#define PSAB_PAD_LEFT   10U
#define PSAB_PAD_UP     11U
#define PSAB_PAD_DOWN   12U
#define PSAB_TRIANGLE   13U
#define PSAB_CIRCLE     14U
#define PSAB_CROSS      15U
#define PSAB_SQUARE     16U
#define PSAB_L1         17U
#define PSAB_R1         18U
#define PSAB_L2         19U
#define PSAB_R2         20U

/* Colour aliases */
#define PSAB_GREEN  PSAB_TRIANGLE
#define PSAB_RED    PSAB_CIRCLE
#define PSAB_BLUE   PSAB_CROSS
#define PSAB_PINK   PSAB_SQUARE
/** @} */

/* ── Controller type codes returned by readType() ────────────────────────── */
#define PS2X_UNKNOWN_CONTROLLER  0U
#define PS2X_DUALSHOCK           1U
#define PS2X_GUITAR_HERO         2U
#define PS2X_WIRELESS_DS         3U  /**< 2.4 GHz wireless DualShock clone */
#define PS2X_GH_DIGITAL          4U  /**< Guitar Hero in digital mode       */

/* ── Return codes from begin() ───────────────────────────────────────────── */
#define PS2X_OK                  0U  /**< Configuration successful                    */
#define PS2X_ERR_NO_CONTROLLER   1U  /**< No controller detected                      */
#define PS2X_ERR_NOT_ACCEPTING   2U  /**< Controller found but ignoring config cmds   */
#define PS2X_ERR_NO_PRESSURE     3U  /**< Pressures requested but not available       */

/* ── Default timing constants ────────────────────────────────────────────── */
/**
 * SPI clock frequency (Hz).
 *
 * 125 kHz is the safe default for maximum compatibility.  At this rate,
 * the hardware SPI rising edge (where MISO is sampled in Mode 3) falls
 * 4 µs after the clock falls — exactly matching the 4 µs delay used by
 * the reference PS2X_lib bit-bang implementation (CTRL_CLK = 4 on AVR).
 * This ensures clone and slow third-party controllers have enough time
 * to drive a stable DATA bit before sampling occurs.
 *
 * The PS2 specification allows up to 500 kHz; genuine DualShock 2
 * controllers usually work at 250 kHz or 500 kHz.  Use 250 kHz or
 * 500 kHz (PS2X_CLK_FREQ_FAST / PS2X_CLK_FREQ_FASTEST below) only
 * after confirming your specific controller accepts the higher rate.
 *
 * For Guitar Hero controllers use 125 kHz or lower.
 */
#define PS2X_CLK_FREQ            125000UL   /* default: max compatibility     */
#define PS2X_CLK_FREQ_FAST       250000UL   /* genuine DS2, most OEM pads     */
#define PS2X_CLK_FREQ_FASTEST    500000UL   /* spec maximum, verified HW only */

/**
 * Default inter-byte delay (µs).
 *
 * After each byte transfer the controller needs ~12 µs to assert its
 * ACK pulse and prepare the next response byte.  20 µs provides a
 * comfortable margin for slow clones and wireless adapters.
 *
 * Reduce to 12 µs (PS2X_BYTE_DELAY_FAST) for genuine DS2 at higher
 * clock rates if low-latency polling matters.
 */
#define PS2X_BYTE_DELAY_DEFAULT  20U
#define PS2X_BYTE_DELAY_FAST     12U


/**
 * @brief Arduino AVR driver for the Sony PlayStation 2 DualShock controller.
 *
 * Usage (minimal):
 * @code
 *   #include <PS2Controller_AVR.h>
 *
 *   PS2Controller ps2(10);   // ATT connected to pin 10 (UNO/Nano)
 *
 *   void setup() {
 *     uint8_t err = ps2.begin();
 *     if (err) { Serial.println(F("Controller not found!")); while(1); }
 *   }
 *
 *   void loop() {
 *     ps2.read();
 *     if (ps2.button(PSB_CROSS))        Serial.println(F("Cross pressed"));
 *     if (ps2.buttonPressed(PSB_START)) Serial.println(F("Start just pressed"));
 *     Serial.println(ps2.analog(PSS_LX));  // Left stick X
 *     delay(50);
 *   }
 * @endcode
 */
class PS2Controller {
public:
    // ── Constructor ─────────────────────────────────────────────────────────

    /**
     * @brief Create a controller driver instance.
     * @param att_pin  Arduino pin wired to the controller ATT line (PS2 pin 6).
     *                 This pin is driven LOW during each SPI transaction.
     *                 Any free digital output pin may be used.
     */
    explicit PS2Controller(uint8_t att_pin);

    // ── Initialisation ──────────────────────────────────────────────────────

    /**
     * @brief Initialise SPI and configure the controller.
     *
     * Must be called once in setup().  This function calls SPI.begin()
     * internally; do NOT call SPI.begin() yourself beforehand.
     *
     * On AVR boards, SPI.begin() configures the hardware SS pin (pin 10 on
     * UNO, pin 53 on Mega) as an output held HIGH.  Do not use that pin for
     * other purposes while SPI is active.
     *
     * @param pressures  true → request 21-byte mode with analog button
     *                   pressure values (requires genuine DS2 hardware).
     * @param rumble     true → map vibration motors to poll command bytes 4/5.
     *
     * @return  PS2X_OK (0) on success.
     *          PS2X_ERR_NO_CONTROLLER  (1) if nothing responds.
     *          PS2X_ERR_NOT_ACCEPTING  (2) if controller ignores config cmds.
     *          PS2X_ERR_NO_PRESSURE    (3) if pressures=true but unavailable.
     */
    uint8_t begin(bool pressures = false, bool rumble = false);

    // ── Main polling ────────────────────────────────────────────────────────

    /**
     * @brief Poll the controller for the latest button and analog state.
     *
     * Call this regularly (e.g. every 20–100 ms).  The internal adaptive
     * read-delay will slow down polling automatically if the controller
     * struggles to keep up.
     *
     * If no valid response is received for > 1.5 s the library will
     * automatically attempt to reconfigure the controller.
     *
     * @param motor1  Small vibration motor on/off  (true = on).
     * @param motor2  Large vibration motor power   (0x00 = off, 0xFF = full).
     *                Values below 0x40 will not spin the motor reliably.
     *
     * @return  true if the controller responded in analog mode (data valid).
     *          false if the response was in digital mode or missing.
     */
    bool read(bool motor1 = false, uint8_t motor2 = 0x00);

    // ── Button state ────────────────────────────────────────────────────────

    /** @return true if the button is currently held. */
    bool button(uint16_t btn) const;

    /** @return true if the button was just pressed (off→on transition). */
    bool buttonPressed(uint16_t btn) const;

    /** @return true if the button was just released (on→off transition). */
    bool buttonReleased(uint16_t btn) const;

    /** @return true if ANY button changed state since the last read(). */
    bool newButtonState() const;

    /** @return true if the given button changed state since the last read(). */
    bool newButtonState(uint16_t btn) const;

    /**
     * @return Raw 16-bit button word where a SET bit means the button IS
     *         pressed.  (The PS2 wire protocol is active-low; this value is
     *         already inverted for convenience.)
     */
    uint16_t buttonData() const;

    // ── Analog values ───────────────────────────────────────────────────────

    /**
     * @brief Read an analog value from the last received packet.
     * @param index  PSS_RX / PSS_RY / PSS_LX / PSS_LY for sticks.
     *               PSAB_* constants for pressure-sensitive buttons
     *               (only valid when pressures were requested in begin()).
     * @return  0x00–0xFF.  Sticks rest at approximately 0x7F.
     *          Pressure 0x00 = not pressed, 0xFF = fully pressed.
     */
    uint8_t analog(uint8_t index) const;

    // ── Controller identification ────────────────────────────────────────────

    /**
     * @return  PS2X_DUALSHOCK, PS2X_GUITAR_HERO, PS2X_WIRELESS_DS,
     *          PS2X_GH_DIGITAL, or PS2X_UNKNOWN_CONTROLLER.
     */
    uint8_t readType() const;

    // ── Runtime feature control ─────────────────────────────────────────────

    /**
     * @brief Enable rumble (vibration motor mapping) at runtime.
     *        May also be enabled by passing rumble=true to begin().
     */
    void enableRumble();

    /**
     * @brief Enable analog button pressure reporting at runtime.
     *        May also be enabled by passing pressures=true to begin().
     * @return  true  → successfully entered 21-byte pressure mode.
     *          false → controller does not support pressure mode.
     */
    bool enablePressures();

    /**
     * @brief Re-enter analog mode and re-apply the active feature set.
     *        Called automatically by read() after a 1.5 s timeout.
     *        You can call it manually to force recovery.
     */
    void reconfigure();

    // ── Tuneable parameters ─────────────────────────────────────────────────

    /**
     * @brief Inter-byte delay in microseconds.
     *
     * After each SPI.transfer() the controller needs time to assert its
     * ACK pulse (~12 µs) and prepare the next byte.  Default: 20 µs.
     * Reduce to PS2X_BYTE_DELAY_FAST (12 µs) for genuine DS2 with a
     * confirmed low-latency link.  Change before calling begin().
     */
    uint8_t byteDelayUs;

    /**
     * @brief SPI clock frequency in Hz.
     *
     * Default: 125 000 Hz (PS2X_CLK_FREQ) for maximum compatibility.
     * At 125 kHz, MISO is sampled 4 µs after SCK falls — matching the
     * timing of the proven PS2X_lib bit-bang reference (CTRL_CLK = 4).
     * Increase to PS2X_CLK_FREQ_FAST (250 kHz) or PS2X_CLK_FREQ_FASTEST
     * (500 kHz) only after testing with your specific controller.
     * Change this BEFORE calling begin().
     */
    uint32_t spiClockHz;

private:
    // ── Hardware ─────────────────────────────────────────────────────────────
    uint8_t  _attPin;

    // ── Internal state ───────────────────────────────────────────────────────
    uint8_t  _PS2data[21];    /**< Raw receive buffer (up to 21 bytes)       */
    uint16_t _buttons;        /**< Current raw button word (active-low)      */
    uint16_t _lastButtons;    /**< Previous raw button word                  */
    uint32_t _lastRead;       /**< millis() timestamp of last successful read */
    uint8_t  _readDelay;      /**< Adaptive inter-command delay (ms)         */
    uint8_t  _controllerType; /**< Type byte returned by cmd 0x45            */
    bool     _enRumble;       /**< Rumble feature currently active           */
    bool     _enPressures;    /**< Pressure feature currently active         */

    // ── Private helpers ──────────────────────────────────────────────────────

    /**
     * @brief Exchange one byte with the controller over hardware SPI.
     *
     * The AVR SPI peripheral is configured for LSBFIRST via SPISettings,
     * so no software bit-reversal is needed.  A short busy-wait of
     * byteDelayUs microseconds follows the transfer to allow the controller
     * time to assert its ACK pulse and prepare the next byte.
     *
     * @pre  SPI.beginTransaction() must have been called and ATT must
     *       already be LOW.
     */
    uint8_t _transfer(uint8_t tx);

    /**
     * @brief Send a complete command string to the controller.
     *
     * Pulls ATT LOW, clocks out every byte in @p cmd while capturing
     * responses (which are discarded for configuration commands), then
     * raises ATT HIGH and waits _readDelay milliseconds before returning.
     *
     * The function handles beginTransaction / endTransaction internally.
     */
    void _sendCommandString(const uint8_t *cmd, uint8_t len);
};

#endif  /* PS2CONTROLLER_AVR_H */
