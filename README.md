# PS2Controller_AVR

Hardware SPI-based Sony DualShock 2 controller library for **Arduino AVR boards**

---

## Features

- Digital button reading for all 16 PS2 buttons
- Analog stick axes (left and right, X and Y)
- Analog button pressure values — genuine DS2 hardware only (optional)
- Dual vibration motor control — small (on/off) and large (variable speed)
- Automatic reconfiguration after 1.5 s timeout (controller watchdog recovery)
- Adaptive inter-poll delay to accommodate slow or wireless controllers
- Guitar Hero controller support
- Compatible with genuine Sony DualShock 2 and most clone / wireless controllers
- Debug output via `#define PS2_AVR_DEBUG`
- Uses the AVR SPI hardware peripheral natively in **LSB-first mode** — no software bit-reversal required

---

## Hardware Requirements

- Arduino board based on AVR (ATmega328P, ATmega2560, ATmega32U4, etc.)
- PS2 DualShock 2 controller (genuine or compatible clone)
- **1–10 kΩ pull-up resistor** on the DATA (MISO) line — see [Wiring](#wiring)
- Separate 6–9 V supply for the rumble motors (optional, share GND with the Arduino)

> **Voltage note:**  
> Most AVR Arduinos operate at **5 V**, while the PS2 controller runs at **3.3 V**.  
> Direct connection works in practice because:  
> - The controller input lines (CMD, CLK, ATT) tolerate 5 V signals.  
> - The controller's 3.3 V DATA output is above the AVR's 5 V HIGH threshold (≥ 3.0 V).  
>
> For guaranteed long-term safety use a **level shifter** (e.g. TXB0104) or power your  
> Arduino at 3.3 V (e.g. 3.3 V Pro Mini at 8 MHz).

> **SS pin note:**  
> `SPI.begin()` configures the hardware SS pin as OUTPUT HIGH so the AVR SPI peripheral  
> stays in Master mode. Do **not** drive that pin LOW externally while SPI is active.  
> Affected pins: **pin 10** on UNO/Nano/Pro Mini, **pin 53** on Mega 2560.

---

## Wiring

### Arduino UNO / Nano / Pro Mini

| PS2 Pin | Wire colour | Function    | Arduino pin                                        |
|---------|-------------|-------------|----------------------------------------------------|
| 1       | Brown       | DATA (MISO) | **12** + 1–10 kΩ pull-up resistor to 3.3 V        |
| 2       | Orange      | CMD (MOSI)  | **11**                                             |
| 3       | Grey        | VMOTOR      | 6–9 V (separate supply, optional)                  |
| 4       | Black       | GND         | GND (common with motor supply if used)             |
| 5       | Red         | VCC         | **3.3 V** (recommended) or 5 V — see voltage note  |
| 6       | Yellow      | ATT (CS)    | Any free digital output, e.g. **10**               |
| 7       | Blue        | CLK (SCK)   | **13**                                             |
| 8       | White       | N/C         | —                                                  |
| 9       | Green       | ACK         | Not used                                           |

### Arduino Mega 2560

| PS2 Pin | Function    | Arduino pin                                     |
|---------|-------------|-------------------------------------------------|
| 1       | DATA (MISO) | **50** + 1–10 kΩ pull-up resistor to 3.3 V     |
| 2       | CMD (MOSI)  | **51**                                          |
| 6       | ATT (CS)    | Any free digital output, e.g. **10**            |
| 7       | CLK (SCK)   | **52**                                          |

> **Pull-up is mandatory.**  
> The DATA line is open-collector on the controller — without a pull-up the line floats  
> and the AVR reads random garbage. Use a **1 kΩ** resistor for best signal integrity at  
> higher clock rates; 10 kΩ is acceptable at 125–250 kHz.

---

## Installation

### Manual installation

1. Download or clone this repository.
2. Copy the `PS2Controller_AVR` folder into your Arduino `libraries` directory  
   (usually `Documents/Arduino/libraries/`).
3. Restart the Arduino IDE.

---

## Quick Start

```cpp
#include <PS2Controller_AVR.h>

PS2Controller ps2(10);   // ATT connected to pin 10 (UNO/Nano)

void setup() {
    Serial.begin(115200);

    uint8_t err = ps2.begin();
    if (err != PS2X_OK) {
        Serial.println(F("Controller not found!"));
        while (true) { ; }
    }
}

void loop() {
    ps2.read();

    if (ps2.button(PSB_CROSS))        Serial.println(F("Cross held"));
    if (ps2.buttonPressed(PSB_START)) Serial.println(F("Start just pressed"));

    Serial.print(F("Left stick X: ")); Serial.println(ps2.analog(PSS_LX));

    delay(50);
}
```

---

## API Reference

### Constructor

```cpp
PS2Controller ps2(uint8_t att_pin);
```

Creates a controller instance. `att_pin` is the Arduino pin wired to the PS2 ATT line (pin 6, yellow wire). Any free digital output pin may be used.

---

### `begin()`

```cpp
uint8_t begin(bool pressures = false, bool rumble = false);
```

Initialises SPI and configures the controller. Call once in `setup()`. Do **not** call `SPI.begin()` yourself — `begin()` calls it internally and also enables the MISO internal pull-up.

| Parameter   | Description |
|-------------|-------------|
| `pressures` | `true` to request 21-byte mode with per-button pressure values (genuine DS2 only) |
| `rumble`    | `true` to map the vibration motors to the poll command bytes |

**Return values:**

| Code                       | Value | Meaning |
|----------------------------|-------|---------|
| `PS2X_OK`                  | 0     | Success |
| `PS2X_ERR_NO_CONTROLLER`   | 1     | Nothing responded — check wiring, pull-up, and VCC |
| `PS2X_ERR_NOT_ACCEPTING`   | 2     | Controller found but ignoring config commands |
| `PS2X_ERR_NO_PRESSURE`     | 3     | `pressures=true` but this controller does not support it |

---

### `read()`

```cpp
bool read(bool motor1 = false, uint8_t motor2 = 0x00);
```

Polls the controller. Call this regularly (every 20–100 ms is typical).

| Parameter | Description |
|-----------|-------------|
| `motor1`  | Small vibration motor: `true` = on, `false` = off |
| `motor2`  | Large vibration motor speed: `0x00` = off, `0xFF` = full. Values below `0x40` will not spin the motor. |

Returns `true` if the controller responded in analog mode (data valid), `false` otherwise.

---

### Button methods

```cpp
bool button(uint16_t btn) const;         // true while button is held
bool buttonPressed(uint16_t btn) const;  // true on the read() it was first pressed
bool buttonReleased(uint16_t btn) const; // true on the read() it was released
bool newButtonState() const;             // true if ANY button changed this read()
bool newButtonState(uint16_t btn) const; // true if this button changed this read()
uint16_t buttonData() const;             // raw 16-bit word, SET bit = pressed
```

`buttonPressed()` and `buttonReleased()` detect single-read edge transitions and are useful for triggering one-shot actions.

#### Button constants

| Constant        | Button           |
|-----------------|------------------|
| `PSB_SELECT`    | Select           |
| `PSB_START`     | Start            |
| `PSB_L3`        | Left stick push  |
| `PSB_R3`        | Right stick push |
| `PSB_PAD_UP`    | D-pad Up         |
| `PSB_PAD_DOWN`  | D-pad Down       |
| `PSB_PAD_LEFT`  | D-pad Left       |
| `PSB_PAD_RIGHT` | D-pad Right      |
| `PSB_L1`        | L1               |
| `PSB_L2`        | L2               |
| `PSB_R1`        | R1               |
| `PSB_R2`        | R2               |
| `PSB_TRIANGLE`  | Triangle         |
| `PSB_CIRCLE`    | Circle           |
| `PSB_CROSS`     | Cross            |
| `PSB_SQUARE`    | Square           |

Colour aliases `PSB_GREEN`, `PSB_RED`, `PSB_BLUE`, `PSB_PINK` map to Triangle, Circle, Cross, Square respectively.

---

### Analog values

```cpp
uint8_t analog(uint8_t index) const;
```

Returns a value in the range `0x00`–`0xFF`. Sticks rest at approximately `0x7F`.

#### Stick indices

| Constant | Axis          | Range                   |
|----------|---------------|-------------------------|
| `PSS_LX` | Left stick X  | `0x00` = left,  `0xFF` = right |
| `PSS_LY` | Left stick Y  | `0x00` = up,    `0xFF` = down  |
| `PSS_RX` | Right stick X | `0x00` = left,  `0xFF` = right |
| `PSS_RY` | Right stick Y | `0x00` = up,    `0xFF` = down  |

#### Pressure indices (requires `pressures=true` in `begin()`)

`PSAB_PAD_UP`, `PSAB_PAD_DOWN`, `PSAB_PAD_LEFT`, `PSAB_PAD_RIGHT`,  
`PSAB_TRIANGLE`, `PSAB_CIRCLE`, `PSAB_CROSS`, `PSAB_SQUARE`,  
`PSAB_L1`, `PSAB_R1`, `PSAB_L2`, `PSAB_R2`  

`0x00` = not pressed, `0xFF` = fully pressed.

---

### Controller identification

```cpp
uint8_t readType() const;
```

| Return value              | Controller |
|---------------------------|------------|
| `PS2X_DUALSHOCK`          | DualShock 2 |
| `PS2X_WIRELESS_DS`        | 2.4 GHz wireless DualShock clone |
| `PS2X_GUITAR_HERO`        | Guitar Hero controller |
| `PS2X_GH_DIGITAL`         | Guitar Hero controller in digital mode |
| `PS2X_UNKNOWN_CONTROLLER` | Not identified |

---

### Runtime feature control

```cpp
void enableRumble();       // Enable vibration motors at runtime
bool enablePressures();    // Enable pressure mode at runtime; returns false if unsupported
void reconfigure();        // Force re-entry into analog mode (called automatically after 1.5 s)
```

---

### Tuneable parameters

Set these **before** calling `begin()`:

```cpp
// SPI clock presets (choose one)
ps2.spiClockHz = PS2X_CLK_FREQ;         // 125 kHz — default, maximum compatibility
ps2.spiClockHz = PS2X_CLK_FREQ_FAST;    // 250 kHz — genuine DS2 and most OEM pads
ps2.spiClockHz = PS2X_CLK_FREQ_FASTEST; // 500 kHz — spec maximum, test first

// Inter-byte delay presets (choose one)
ps2.byteDelayUs = PS2X_BYTE_DELAY_DEFAULT; // 20 µs — default
ps2.byteDelayUs = PS2X_BYTE_DELAY_FAST;    // 12 µs — faster polling on confirmed hardware
```

Or supply any numeric value:

```cpp
ps2.spiClockHz  = 62500;  // very slow for difficult wireless adapters
ps2.byteDelayUs = 30;     // extra delay for particularly slow clones
```

---

## Examples

Two examples are included under **File → Examples → PS2Controller_AVR** in the Arduino IDE:

- **BasicRead** — reads digital buttons and analog sticks, prints to Serial at 115200 baud.
- **FullFeatures** — demonstrates pressure values, rumble motor control, edge-detection, and controller identification.

---

## SPI Configuration Details

| Parameter | Value |
|-----------|-------|
| Mode      | SPI Mode 3 (CPOL = 1, CPHA = 1) — clock idle HIGH, data launched on falling edge, sampled on rising edge |
| Bit order | LSB first — configured natively via the AVR SPCR DORD bit; no software bit-reversal required |
| Default clock | 125 kHz (`PS2X_CLK_FREQ`) |
| Maximum clock | 500 kHz (`PS2X_CLK_FREQ_FASTEST`) |

### Why 125 kHz default?

The reference bit-bang implementation (PS2X_lib) uses a 4 µs delay after each falling clock edge before sampling DATA (`CTRL_CLK = 4` on AVR). This means DATA is read **4 µs** after the clock falls.

With hardware SPI in Mode 3, MISO is sampled on the **rising edge**, which occurs at half the clock period after the falling edge:

| Clock    | Rising edge (= MISO sample point) |
|----------|-----------------------------------|
| 500 kHz  | 1 µs after falling edge           |
| 250 kHz  | 2 µs after falling edge           |
| **125 kHz** | **4 µs after falling edge** ← matches PS2X_lib |

At 125 kHz, hardware SPI samples MISO at exactly the same moment as the proven bit-bang library, ensuring maximum compatibility with clone controllers that need extra stabilisation time.

---

## Troubleshooting

| Symptom | Likely cause | Fix |
|---------|-------------|-----|
| `PS2X_ERR_NO_CONTROLLER` | Missing or incorrect pull-up on DATA | Add a **1–10 kΩ** resistor from DATA (MISO) to **3.3 V** (not 5 V) |
| `PS2X_ERR_NO_CONTROLLER` | Controller powered at wrong voltage | Confirm pin 5 of PS2 connector is connected to 3.3 V |
| `PS2X_ERR_NO_CONTROLLER` | Wrong SPI pins | UNO/Nano: MISO=12, MOSI=11, SCK=13. Mega: MISO=50, MOSI=51, SCK=52 |
| `PS2X_ERR_NOT_ACCEPTING` | Controller too slow for config commands | Try `ps2.byteDelayUs = 30` and/or `ps2.spiClockHz = 62500` before `begin()` |
| `read()` returns `false` repeatedly | Controller dropped out of analog mode | `reconfigure()` is called automatically after 1.5 s; check for power noise |
| Analog sticks always read `0x7F` | Controller stayed in digital mode | Call `begin()` again; verify the ATT pin is wired correctly |
| Rumble not working | No VMOTOR supply | Provide 6–9 V on PS2 connector pin 3; share GND with the Arduino |
| Unstable data at 250 kHz / 500 kHz | Pull-up too weak for higher clock rates | Use a **1 kΩ** pull-up instead of 10 kΩ, or reduce clock to 125 kHz |
| Works with genuine DS2, fails with clone | Clone needs longer hold times | Set `ps2.spiClockHz = PS2X_CLK_FREQ` (125 kHz) and `ps2.byteDelayUs = 20` |

Enable `#define PS2_AVR_DEBUG` at the top of `PS2Controller_AVR.h` to print every raw command/response packet to the Serial monitor.

---

## Protocol References

- [CuriousInventor PS2 Controller Interface Guide](https://store.curiousinventor.com/guides/PS2)
- [PSX Controller Interface (gamesx.com)](https://gamesx.com/controldata/psxcont/psxcont.htm)

---

## License

GNU General Public License v3.0 or later.
