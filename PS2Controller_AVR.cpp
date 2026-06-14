/**
 * @file    PS2Controller_AVR.cpp
 * @brief   Sony PlayStation 2 DualShock controller driver for Arduino AVR
 *          boards (UNO, Nano, Mega, Pro Mini, …) — implementation.
 *
 * See PS2Controller_AVR.h for full documentation, wiring, and usage.
 *
 * Protocol references:
 *   https://store.curiousinventor.com/guides/PS2
 *   https://gamesx.com/controldata/psxcont/psxcont.htm
 *
 * Key difference from the DUE (SAM3X8E) version:
 *   The AVR SPI peripheral natively supports LSB-first transmission via the
 *   DORD bit in SPCR.  The Arduino SPI library exposes this through
 *   SPISettings(freq, LSBFIRST, mode).  Therefore this implementation does
 *   NOT need the software _reverseBits() helper that the DUE version
 *   requires to work around the SAM3X8E's MSB-only hardware.
 *
 * License: GNU GPL v3 or later
 */

#include "PS2Controller_AVR.h"

/* ─────────────────────────────────────────────────────────────────────────── *
 *  Configuration command byte arrays (sent while controller is in config      *
 *  mode, i.e. after CMD_ENTER_CONFIG and before CMD_EXIT_CONFIG).             *
 *                                                                             *
 *  All bytes are expressed in their natural (LSB-first) protocol order.      *
 *  The AVR SPI hardware transmits them LSB-first automatically.              *
 * ─────────────────────────────────────────────────────────────────────────── */

/** Enter configuration (escape) mode — cmd 0x43 with byte4 = 0x01 */
static const uint8_t CMD_ENTER_CONFIG[]    = { 0x01, 0x43, 0x00, 0x01, 0x00 };

/** Switch to analog mode and LOCK it so the user cannot revert with the
 *  ANALOG button — cmd 0x44, mode=0x01 (analog), lock=0x03 */
static const uint8_t CMD_SET_MODE[]        = { 0x01, 0x44, 0x00, 0x01, 0x03,
                                               0x00, 0x00, 0x00, 0x00 };

/** Enable all 18 analog response bytes (4 stick axes + 12 button pressures,
 *  plus the two digital button bytes that are always present) — cmd 0x4F */
static const uint8_t CMD_SET_BYTES_LARGE[] = { 0x01, 0x4F, 0x00, 0xFF, 0xFF,
                                               0x03, 0x00, 0x00, 0x00 };

/** Exit configuration mode — cmd 0x43 with byte4 = 0x00 */
static const uint8_t CMD_EXIT_CONFIG[]     = { 0x01, 0x43, 0x00, 0x00, 0x5A,
                                               0x5A, 0x5A, 0x5A, 0x5A };

/** Map poll bytes 4 and 5 to the small (0x00) and large (0x01) motors
 *  respectively — cmd 0x4D.  Only the first 5 bytes are required. */
static const uint8_t CMD_ENABLE_RUMBLE[]   = { 0x01, 0x4D, 0x00, 0x00, 0x01 };

/** Read controller type information — cmd 0x45 (used inside config mode) */
static const uint8_t CMD_TYPE_READ[]       = { 0x01, 0x45, 0x00, 0x5A, 0x5A,
                                               0x5A, 0x5A, 0x5A, 0x5A };


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Constructor                                                                *
 * ═══════════════════════════════════════════════════════════════════════════ */

PS2Controller::PS2Controller(uint8_t att_pin)
    : byteDelayUs(PS2X_BYTE_DELAY_DEFAULT),
      spiClockHz(PS2X_CLK_FREQ),
      _attPin(att_pin),
      _buttons(0xFFFFU),
      _lastButtons(0xFFFFU),
      _lastRead(0UL),
      _readDelay(1U),
      _controllerType(0U),
      _enRumble(false),
      _enPressures(false)
{
    memset(_PS2data, 0, sizeof(_PS2data));
}


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Private helpers                                                            *
 * ═══════════════════════════════════════════════════════════════════════════ */

uint8_t PS2Controller::_transfer(uint8_t tx)
{
    /*  Clock one byte out to the controller and return the simultaneously
     *  received byte.
     *
     *  The SPISettings passed to beginTransaction() set LSBFIRST, so the
     *  AVR SPI hardware transmits and receives LSB-first automatically —
     *  no software bit-reversal is necessary.
     *
     *  A short delay after the transfer lets the controller generate its
     *  ACK pulse (~12 µs) and prepare the next response byte.
     *
     *  Pre-condition: SPI.beginTransaction() called, ATT is LOW.
     */
    uint8_t rx = SPI.transfer(tx);
    delayMicroseconds(byteDelayUs);
    return rx;
}

void PS2Controller::_sendCommandString(const uint8_t *cmd, uint8_t len)
{
    /*  Full SPI transaction for one configuration command:
     *   1. Acquire bus and configure SPI hardware (LSBFIRST, Mode 3).
     *   2. Assert ATT (active LOW) to address the controller.
     *   3. Clock out every byte; responses are discarded here (they are
     *      only inspected in the polling path inside read()).
     *   4. Deassert ATT.
     *   5. Release bus.
     *   6. Wait _readDelay ms before the next command so the controller has
     *      time to process the request.
     */
    SPISettings settings(spiClockHz, LSBFIRST, SPI_MODE3);
    SPI.beginTransaction(settings);

    digitalWrite(_attPin, LOW);
    delayMicroseconds(byteDelayUs);         /* ATT setup time */

    for (uint8_t i = 0; i < len; i++) {
        _transfer(cmd[i]);
    }

    digitalWrite(_attPin, HIGH);
    SPI.endTransaction();

    delay(_readDelay);                      /* inter-command pause */
}


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Button state helpers                                                       *
 * ═══════════════════════════════════════════════════════════════════════════ */

bool PS2Controller::button(uint16_t btn) const
{
    /* _buttons stores the raw protocol value: a SET bit means NOT pressed
     * (active-low).  Invert it so a SET bit means the button IS pressed. */
    return ((~_buttons & btn) > 0U);
}

bool PS2Controller::buttonPressed(uint16_t btn) const
{
    return newButtonState(btn) && button(btn);
}

bool PS2Controller::buttonReleased(uint16_t btn) const
{
    /* State changed AND the button was pressed in the previous state */
    return newButtonState(btn) && ((~_lastButtons & btn) > 0U);
}

bool PS2Controller::newButtonState() const
{
    return ((_lastButtons ^ _buttons) > 0U);
}

bool PS2Controller::newButtonState(uint16_t btn) const
{
    return (((_lastButtons ^ _buttons) & btn) > 0U);
}

uint16_t PS2Controller::buttonData() const
{
    /* Return inverted word so callers get SET-bit-means-pressed semantics */
    return (~_buttons);
}

uint8_t PS2Controller::analog(uint8_t index) const
{
    return _PS2data[index];
}


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Main polling function                                                      *
 * ═══════════════════════════════════════════════════════════════════════════ */

bool PS2Controller::read(bool motor1, uint8_t motor2)
{
    /* ── Timing guard ───────────────────────────────────────────────────── */
    uint32_t elapsed = millis() - _lastRead;

    /* If the controller has not been polled in over 1.5 s it may have
     * reverted to digital mode.  Reconfigure it before polling. */
    if (elapsed > 1500UL) {
        reconfigure();
    }

    /* Honour minimum inter-poll interval */
    if (elapsed < (uint32_t)_readDelay) {
        delay(_readDelay - (uint8_t)elapsed);
    }

    /* ── Scale motor2 ───────────────────────────────────────────────────── *
     * The large motor does not spin reliably below 0x40.  Map the 0-255      *
     * input range to 0x40-0xFF so that any non-zero value produces motion.   */
    if (motor2 != 0x00U) {
        motor2 = (uint8_t)(0x40U + ((uint32_t)motor2 * (0xFFU - 0x40U)) / 0xFFU);
    }

    /* ── Build poll command ─────────────────────────────────────────────── *
     * Byte layout:                                                            *
     *  [0] 0x01  – start byte                                                *
     *  [1] 0x42  – main poll command                                         *
     *  [2] 0x00  – padding                                                   *
     *  [3] WW    – small motor: 0xFF=on, anything else=off                   *
     *  [4] YY    – large motor: 0x00=off … 0xFF=full power                   *
     *  [5-8]     – padding / unused                                           */
    uint8_t poll[9]  = { 0x01, 0x42, 0x00,
                         (uint8_t)(motor1 ? 0xFFU : 0x00U),
                         motor2,
                         0x00, 0x00, 0x00, 0x00 };
    uint8_t extra[12] = { 0 };   /* padding for 0x79 (pressure) mode */

    SPISettings settings(spiClockHz, LSBFIRST, SPI_MODE3);

    /* ── Retry loop ─────────────────────────────────────────────────────── *
     * Try up to 5 times to obtain a valid analog-mode response (mode byte    *
     * high nibble == 0x7_).  On failure, call reconfigure() and try again.   */
    for (uint8_t retry = 0; retry < 5U; retry++) {

        SPI.beginTransaction(settings);
        digitalWrite(_attPin, LOW);
        delayMicroseconds(byteDelayUs);         /* ATT setup time */

        /* Send 9-byte poll command, capturing the response in _PS2data[] */
        for (uint8_t i = 0; i < 9U; i++) {
            _PS2data[i] = _transfer(poll[i]);
        }

        /* In full-data mode (0x79) the controller sends 12 additional bytes
         * containing analog button pressures.  Keep ATT LOW and read them
         * within the same transaction. */
        if (_PS2data[1] == 0x79U) {
            for (uint8_t i = 0; i < 12U; i++) {
                _PS2data[i + 9U] = _transfer(extra[i]);
            }
        }

        digitalWrite(_attPin, HIGH);
        SPI.endTransaction();

        /* Valid response: high nibble of mode byte is 0x7 (analog mode) */
        if ((_PS2data[1] & 0xF0U) == 0x70U) {
            break;
        }

        /* Not in analog mode — try to recover */
        reconfigure();
        delay(_readDelay);
    }

    /* If still not in analog mode after all retries, slow down polling
     * slightly; the adaptive delay may help marginal controllers. */
    if ((_PS2data[1] & 0xF0U) != 0x70U) {
        if (_readDelay < 10U) {
            _readDelay++;
        }
    }

    /* ── Update button state ────────────────────────────────────────────── *
     * Only update when the mode byte is a recognisable PS2 response.         *
     * An unrecognised byte (e.g. 0x00 or 0xFF from an incomplete transfer)   *
     * means the SPI transaction failed; we preserve the last known-good      *
     * button state rather than letting garbage flip button bits.             */
    {
        uint8_t modeByte = _PS2data[1];
        if ((modeByte & 0xF0U) == 0x70U ||  /* analog mode  (0x73, 0x79 …) */
             modeByte == 0x41U             ||  /* digital mode                */
             modeByte == 0x42U)               /* Guitar Hero digital         */
        {
            _lastButtons = _buttons;
            _buttons = (uint16_t)(((uint16_t)_PS2data[4] << 8U) | _PS2data[3]);
        }
    }

    _lastRead = millis();

    /* ── Optional debug output ──────────────────────────────────────────── */
#ifdef PS2_AVR_DEBUG
    Serial.print(F("PS2 [cmd:rsp]  poll: "));
    for (uint8_t i = 0; i < 9U; i++) {
        Serial.print(poll[i], HEX);
        Serial.print(':');
        Serial.print(_PS2data[i], HEX);
        Serial.print(' ');
    }
    if (_PS2data[1] == 0x79U) {
        Serial.print(F("extra: "));
        for (uint8_t i = 0; i < 12U; i++) {
            Serial.print(_PS2data[i + 9U], HEX);
            Serial.print(' ');
        }
    }
    Serial.println();
#endif

    return ((_PS2data[1] & 0xF0U) == 0x70U);
}


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Initialisation                                                             *
 * ═══════════════════════════════════════════════════════════════════════════ */

uint8_t PS2Controller::begin(bool pressures, bool rumble)
{
    /* Configure the ATT pin as a push-pull output, deselect the controller */
    pinMode(_attPin, OUTPUT);
    digitalWrite(_attPin, HIGH);

    /* SPI.begin() on AVR also configures the hardware SS pin as OUTPUT HIGH,
     * keeping the peripheral in Master mode for the lifetime of the sketch. */
    SPI.begin();

    /* ── MISO pull-up ───────────────────────────────────────────────────── *
     * The PS2 DATA line is open-collector: the controller can only pull it  *
     * LOW; it cannot drive it HIGH.  A pull-up resistor is therefore        *
     * MANDATORY for the line to read HIGH when no button/byte is being      *
     * driven.  Enable the AVR's internal pull-up as a safety measure even   *
     * if an external resistor is already fitted.  SPI.begin() configures    *
     * MISO as an input but does NOT enable the pull-up — we must do it      *
     * manually by writing the PORT bit HIGH while DDR remains 0 (input).    *
     * Equivalent to PS2X_lib's  digitalWrite(dat, HIGH)  call.             */
    digitalWrite(MISO, HIGH);          /* enable internal pull-up on MISO   */

    /* ── MOSI idle-HIGH warm-up ─────────────────────────────────────────── *
     * After SPI.begin() MOSI is an output but its level is undefined (the   *
     * shift register holds the power-on state, usually 0).  The PS2X_lib    *
     * bit-bang sets CMD HIGH (CMD_SET()) before any ATT assertion.           *
     * We replicate this by sending 0xFF with ATT still HIGH so the          *
     * controller ignores it: the last bit of 0xFF is 1, leaving MOSI HIGH   *
     * (LSB-first: bits 0-7 are all 1, last shifted-out bit = bit 7 = 1).   */
    {
        SPISettings warmup(spiClockHz, LSBFIRST, SPI_MODE3);
        SPI.beginTransaction(warmup);
        SPI.transfer(0xFFU);            /* MOSI ends HIGH; ATT is HIGH → ignored */
        SPI.endTransaction();
    }

    delay(10);  /* let power rails and controller settle */

    /* ── Initial probes ─────────────────────────────────────────────────── *
     * Read the controller twice to see if it responds at all.               *
     * Valid mode bytes on first contact: 0x41 (digital), 0x73 (analog),     *
     * 0x79 (full / pressure mode), 0x42 (used by some Guitar Hero clones).  */
    read(false, 0x00);
    read(false, 0x00);

    if (_PS2data[1] != 0x41U &&
        _PS2data[1] != 0x42U &&
        _PS2data[1] != 0x73U &&
        _PS2data[1] != 0x79U)
    {
#ifdef PS2_AVR_DEBUG
        Serial.print(F("PS2 begin(): no controller. Mode byte = 0x"));
        Serial.println(_PS2data[1], HEX);
#endif
        return PS2X_ERR_NO_CONTROLLER;
    }

    /* ── Configuration loop ─────────────────────────────────────────────── *
     * Attempt to enter analog mode with the requested feature set.          *
     * The inter-command delay (_readDelay) is incremented each iteration    *
     * to accommodate controllers that are slow to process commands.         */
    _readDelay = 1U;
    uint8_t temp[sizeof(CMD_TYPE_READ)];

    for (uint8_t attempt = 0U; attempt <= 10U; attempt++) {

        /* Step 1: Enter configuration mode */
        _sendCommandString(CMD_ENTER_CONFIG, sizeof(CMD_ENTER_CONFIG));

        /* Step 2: Read controller type (cmd 0x45, inside config mode) */
        {
            SPISettings settings(spiClockHz, LSBFIRST, SPI_MODE3);
            SPI.beginTransaction(settings);
            digitalWrite(_attPin, LOW);
            delayMicroseconds(byteDelayUs);

            for (uint8_t i = 0; i < (uint8_t)sizeof(CMD_TYPE_READ); i++) {
                temp[i] = _transfer(CMD_TYPE_READ[i]);
            }

            digitalWrite(_attPin, HIGH);
            SPI.endTransaction();
            delay(_readDelay);
        }
        _controllerType = temp[3];  /* byte 3 of 0x45 response = type */

        /* Step 3: Switch to analog mode (locked) */
        _sendCommandString(CMD_SET_MODE, sizeof(CMD_SET_MODE));

        /* Step 4: Optional features */
        if (rumble) {
            _sendCommandString(CMD_ENABLE_RUMBLE, sizeof(CMD_ENABLE_RUMBLE));
            _enRumble = true;
        }
        if (pressures) {
            _sendCommandString(CMD_SET_BYTES_LARGE, sizeof(CMD_SET_BYTES_LARGE));
            _enPressures = true;
        }

        /* Step 5: Exit configuration mode */
        _sendCommandString(CMD_EXIT_CONFIG, sizeof(CMD_EXIT_CONFIG));

        /* Step 6: Poll once to verify the mode transition */
        read(false, 0x00);

        if (pressures) {
            if (_PS2data[1] == 0x79U) {
                break;  /* success: full pressure mode */
            }
            if (_PS2data[1] == 0x73U) {
                /* Controller accepted analog mode but doesn't support pressures */
                return PS2X_ERR_NO_PRESSURE;
            }
        } else {
            if (_PS2data[1] == 0x73U) {
                break;  /* success: standard analog mode */
            }
        }

        if (attempt == 10U) {
#ifdef PS2_AVR_DEBUG
            Serial.print(F("PS2 begin(): controller not accepting commands. Mode = 0x"));
            Serial.println(_PS2data[1], HEX);
#endif
            return PS2X_ERR_NOT_ACCEPTING;
        }

        _readDelay++;   /* give the controller more time between commands */
    }

#ifdef PS2_AVR_DEBUG
    Serial.print(F("PS2 begin(): OK. Mode = 0x"));
    Serial.print(_PS2data[1], HEX);
    Serial.print(F("  Type = 0x"));
    Serial.println(_controllerType, HEX);
#endif

    return PS2X_OK;
}


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Controller type                                                            *
 * ═══════════════════════════════════════════════════════════════════════════ */

uint8_t PS2Controller::readType() const
{
    if (_controllerType == 0x03U) {
        return PS2X_DUALSHOCK;
    }
    if (_controllerType == 0x01U && _PS2data[1] == 0x42U) {
        return PS2X_GH_DIGITAL;
    }
    if (_controllerType == 0x01U && _PS2data[1] != 0x42U) {
        return PS2X_GUITAR_HERO;
    }
    if (_controllerType == 0x0CU) {
        return PS2X_WIRELESS_DS;
    }
    return PS2X_UNKNOWN_CONTROLLER;
}


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Runtime feature enable                                                     *
 * ═══════════════════════════════════════════════════════════════════════════ */

void PS2Controller::enableRumble()
{
    _sendCommandString(CMD_ENTER_CONFIG,    sizeof(CMD_ENTER_CONFIG));
    _sendCommandString(CMD_ENABLE_RUMBLE,   sizeof(CMD_ENABLE_RUMBLE));
    _sendCommandString(CMD_EXIT_CONFIG,     sizeof(CMD_EXIT_CONFIG));
    _enRumble = true;
}

bool PS2Controller::enablePressures()
{
    _sendCommandString(CMD_ENTER_CONFIG,      sizeof(CMD_ENTER_CONFIG));
    _sendCommandString(CMD_SET_BYTES_LARGE,   sizeof(CMD_SET_BYTES_LARGE));
    _sendCommandString(CMD_EXIT_CONFIG,       sizeof(CMD_EXIT_CONFIG));

    /* Poll twice to let the controller stabilise in the new mode */
    read(false, 0x00);
    read(false, 0x00);

    if (_PS2data[1] != 0x79U) {
        return false;
    }

    _enPressures = true;
    return true;
}


/* ═══════════════════════════════════════════════════════════════════════════ *
 *  Recovery / reconfigure                                                     *
 * ═══════════════════════════════════════════════════════════════════════════ */

void PS2Controller::reconfigure()
{
    /*  Re-enter configuration mode and re-apply the currently active feature
     *  set.  This is called automatically by read() when the controller has
     *  not been polled for more than 1.5 s (watchdog timeout on the
     *  controller may have reverted it to digital mode).                     */
    _sendCommandString(CMD_ENTER_CONFIG,  sizeof(CMD_ENTER_CONFIG));
    _sendCommandString(CMD_SET_MODE,      sizeof(CMD_SET_MODE));

    if (_enRumble) {
        _sendCommandString(CMD_ENABLE_RUMBLE,   sizeof(CMD_ENABLE_RUMBLE));
    }
    if (_enPressures) {
        _sendCommandString(CMD_SET_BYTES_LARGE, sizeof(CMD_SET_BYTES_LARGE));
    }

    _sendCommandString(CMD_EXIT_CONFIG,   sizeof(CMD_EXIT_CONFIG));
}
