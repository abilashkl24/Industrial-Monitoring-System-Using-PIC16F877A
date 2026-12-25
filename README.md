# Industrial Monitoring System Using PIC16F877A

An embedded monitoring and protection prototype that measures temperature, DC load current, simulated AC voltage and gas level, displays live readings, automatically disconnects a load when a fault occurs, and records timestamped fault history.

The system is developed in **Embedded C** for the **PIC16F877A**, compiled using **HI-TECH C in MPLAB IDE**, and simulated in **Proteus 8**. A 12V relay controls a DC motor or a demonstration lamp.

> **Project scope:** The current Proteus implementation uses an LM35 and an ACS712 20A sensor; voltage and gas inputs are represented by potentiometers. ZMPT101B and MQ-2 are intended sensor integrations requiring further calibration and validation. This is an educational low-voltage prototype, not a certified industrial safety system.

## Contents

- [Features](#features)
- [System architecture](#system-architecture)
- [Technologies and hardware](#technologies-and-hardware)
- [Pin configuration and circuit connections](#pin-configuration-and-circuit-connections)
- [Firmware and working principle](#firmware-and-working-principle)
- [Protection thresholds and fault codes](#protection-thresholds-and-fault-codes)
- [LCD, UART and EEPROM](#lcd-uart-and-eeprom)
- [Build and simulation guide](#build-and-simulation-guide)
- [Testing and troubleshooting](#testing-and-troubleshooting)
- [Project screenshots](#project-screenshots)
- [Limitations and future enhancements](#limitations-and-future-enhancements)

## Features

- Four-channel, 10-bit ADC sensor acquisition.
- Temperature monitoring using LM35.
- DC current measurement using the ACS712ELCTR-20A-T sensor model, with zero-current offset compensation and 16-sample averaging.
- Simulated AC voltage and gas-level monitoring.
- Threshold-based overtemperature, overcurrent, undervoltage, overvoltage and high-gas detection.
- Relay-based load disconnection and buzzer alarm during faults.
- Green and red LEDs indicating relay control state.
- I2C-based 16×2 LCD using PCF8574.
- UART serial monitoring at 9600 baud.
- DS1307 real-time clock for fault timestamps.
- Persistent circular fault history using internal EEPROM.
- Interrupt-based emergency stop and manual restart with latched protection.
- Load-current diagnostics that distinguish relay commands from electrical load detection.

## System architecture

```mermaid
flowchart TD
    T["LM35 temperature (AN0)"] --> ADC
    C["ACS712 20A current (AN1)"] --> ADC
    V["Voltage input (AN2)"] --> ADC
    G["Gas input (AN3)"] --> ADC
    ADC["PIC16F877A · 10-bit ADC"] --> P["Sensor conversion and fault detection"]
    E["Emergency stop · RB0"] --> P
    R["Manual restart · RB1"] --> P
    P --> L["PCF8574 · 16×2 LCD"]
    P <--> RTC["DS1307 RTC"]
    P --> U["UART · Virtual Terminal"]
    P --> H["Internal EEPROM · Fault history"]
    P --> B["Buzzer and status LEDs"]
    P --> Q["2N2222 relay driver · RC0"]
    Q --> RL["12V relay · NO contact"]
    RL --> M["12V DC motor / lamp"]
```

## Technologies and hardware

| Category | Technology / component |
| --- | --- |
| Microcontroller | PIC16F877A, 40-pin DIP, 20 MHz |
| Firmware | Embedded C, HI-TECH C PIC10/12/16, MPLAB IDE 8.x |
| Simulation | Proteus 8 Professional (ISIS) |
| Analog acquisition | LM35, ACS712ELCTR-20A-T, 10-bit ADC |
| Voltage and gas | Potentiometer inputs in current simulation; ZMPT101B and MQ-2 planned |
| Communication | I2C (100 kHz), USART (9600 baud, 8N1) |
| Display | LM016L / HD44780-compatible LCD, PCF8574 |
| Timekeeping and storage | DS1307, internal 256-byte EEPROM |
| Protection | 2N2222, 12V relay, 1N4007, active buzzer, LEDs, emergency stop |

### Components to select in Proteus

| Search name | Purpose |
| --- | --- |
| `PIC16F877A` | Main microcontroller |
| `LM35` | Temperature input |
| `ACS712ELCTR-20A-T` | Current sensor |
| `POT-HG` | Voltage, gas and LCD contrast adjustment |
| `LM016L` | 16×2 LCD |
| `PCF8574` | I2C GPIO expander |
| `DS1307` | RTC |
| `CRYSTAL` | 20 MHz controller oscillator and 32.768 kHz RTC crystal |
| `RELAY` | 12V SPDT relay |
| `2N2222` | Relay and buzzer driver transistors |
| `1N4007` | Relay flyback diode |
| `MOTOR` or `LAMP` | 12V demonstration load |
| `BUZZER` | Audible fault alarm |
| `LED-GREEN`, `LED-RED` | Status indicators |
| `SW-SPST`, `BUTTON` | Normally closed stop switch and normally open restart button |
| `RES`, `CAP`, `BATTERY` | Resistors, capacitors and DC supplies |
| Virtual Terminal | UART monitoring |

Sensor model availability depends on the installed Proteus libraries.

## Pin configuration and circuit connections

### PIC16F877A pin mapping

| Peripheral | PIC port | DIP pin |
| --- | --- | ---: |
| LM35 output | RA0 / AN0 | 2 |
| ACS712 output | RA1 / AN1 | 3 |
| Voltage input | RA2 / AN2 | 4 |
| Gas input | RA3 / AN3 | 5 |
| Relay driver | RC0 | 15 |
| Buzzer driver | RC1 | 16 |
| I2C SCL | RC3 | 18 |
| I2C SDA | RC4 | 23 |
| UART TX | RC6 | 25 |
| UART RX | RC7 | 26 |
| Emergency stop | RB0 / INT | 33 |
| Manual restart | RB1 | 34 |
| Green LED | RD0 | 19 |
| Red LED | RD1 | 20 |
| MCLR | Reset | 1 |
| OSC1 / OSC2 | External oscillator | 13 / 14 |
| Supply | VDD | 11, 32 |
| Ground | VSS | 12, 31 |

### Power and oscillator

- Use a regulated 5V supply for the PIC, LM35, ACS712, PCF8574, LCD and DS1307.
- Use a separate 12V DC supply for the relay coil and 12V demonstration load. Connect supply grounds together; do not connect their positive rails together.
- Connect MCLR to +5V through a 10kΩ resistor.
- For physical hardware, connect a 20 MHz crystal and suitable load capacitors (22 pF is a starting design value). Set the Proteus PIC clock property to 20 MHz.
- Use 100 nF decoupling capacitors near IC power pins.

### LM35 and simulation inputs

| Component | Connection |
| --- | --- |
| LM35 | VCC → +5V; VOUT → RA0; GND → GND |
| Voltage potentiometer | Outer terminals → +5V and GND; wiper → RA2 |
| Gas potentiometer | Outer terminals → +5V and GND; wiper → RA3 |

A 10kΩ potentiometer is a suitable starting value for each simulated sensor input.

### ACS712 current sensor

| Sensor pin | Signal | Connection |
| ---: | --- | --- |
| 1, 2 | IP+ | Relay NO |
| 3, 4 | IP− | Motor or lamp positive |
| 5 | GND | Common ground |
| 6 | FILTER | 1 nF capacitor to GND |
| 7 | VIOUT | PIC RA1 / AN1 |
| 8 | VCC | +5V |

Add a 100 nF bypass capacitor between VCC and GND. The current-carrying pins must be in series with the load, not connected across it.

### Relay driver and motor circuit

| Component / terminal | Connection |
| --- | --- |
| PIC RC0 | R7 (1kΩ) → 2N2222 base |
| R3 | **Standard 10kΩ RES** between base and GND |
| 2N2222 emitter | GND |
| 2N2222 collector | Relay coil low-side terminal |
| Relay coil high-side terminal | +12V |
| 1N4007 cathode | +12V |
| 1N4007 anode | Transistor collector |
| Relay COM | +12V load supply |
| Relay NO | ACS712 IP+ |
| Relay NC | Unconnected |
| ACS712 IP− | Load positive |
| Load negative | Supply GND |

```text
+12V ── Relay COM ── Relay NO ── ACS712 IP+ / IP− ── Motor ── GND
```

Identify the NO contact by verifying that it is open with the coil de-energized. Do not infer NO/NC from left or right placement alone.

The base resistor limits base current, the 10kΩ pull-down ensures the transistor switches OFF when its input is floating, and the flyback diode protects against inductive voltage spikes. The 1kΩ resistor is a simulation starting value; size the driver for the actual coil current before building physical hardware.

### I2C LCD and RTC

Both I2C devices share RC3 (SCL) and RC4 (SDA). Each bus line has a 4.7kΩ pull-up to +5V.

| Device | 7-bit I2C address |
| --- | --- |
| PCF8574 (A0, A1, A2 connected to +5V) | `0x27` |
| DS1307 | `0x68` |

| PCF8574 output | LCD connection |
| --- | --- |
| P0 | RS |
| P2 | E |
| P4–P7 | D4–D7, respectively |

LCD VSS → GND, VDD → +5V, VEE → contrast-pot wiper, RW → GND. LCD D0–D3 remain unused. P1 and P3 are not required for the bare LM016L display.

DS1307 uses a 32.768 kHz crystal between X1 and X2, a 3V backup battery at VBAT, +5V at VCC and common GND.

### UART, indicators and controls

- RC6/TX → Virtual Terminal RXD; RC7/RX → Virtual Terminal TXD.
- Set the Virtual Terminal to 9600 baud, 8 data bits, no parity, 1 stop bit.
- RD0 → green LED through a suitable series resistor (e.g., 330Ω); RD1 → red LED similarly.
- RC1 → active buzzer through an appropriate driver.
- RB0 and RB1 each have an external 10kΩ pull-up to +5V.
- RB0 is connected to a normally closed stop switch to GND. Opening it triggers the external interrupt.
- RB1 is connected to a normally open manual-restart button to GND.

## Firmware and working principle

The main firmware file is `Industrial_Monitoring_Corrected_HITECH.c`.

### ADC processing

At a 5V reference, the 10-bit ADC produces values from 0 to 1023.

```text
ADC input voltage = ADC count × 5 / 1023
LM35 temperature (°C) = ADC count × 500 / 1023
ACS712 20A DC current (A) = |VOUT − VZERO| / 0.100
Simulated voltage (V) = ADC count × 300 / 1023
Simulated gas level (%) = ADC count × 100 / 1023
```

The DC current conversion averages 16 samples, removes the nominal zero-current offset (approximately 2.5V / ADC count 512) and uses the 20A variant's nominal sensitivity of 100mV/A. Current is stored in tenths of an ampere to avoid floating-point arithmetic. Calibrate the offset using a raw ADC reading with the load disconnected.

### Control sequence

1. Initialize GPIO, ADC, I2C, UART, RTC, LCD and EEPROM indexing.
2. Keep the relay OFF at startup.
3. Acquire and convert the four analog inputs.
4. Read the RTC and compare sensor readings against configured thresholds.
5. On a fault, de-energize the relay, activate the buzzer, latch the fault and record a new fault event.
6. When all conditions are safe, the relay can energize only after a manual restart.
7. Update the LCD and serial terminal with sensor readings, fault masks and relay/load diagnostics.
8. An RB0 emergency-stop interrupt immediately commands the relay OFF; clearing the switch alone does not restart the load.

### Main firmware functions

| Function | Responsibility |
| --- | --- |
| `init_hw()` | Peripheral initialization |
| `adc()`, `sample_sensors()` | Sensor acquisition and conversion |
| `read_dc_current10()` | Averaged ACS712 DC current |
| `faults()` | Build active fault mask |
| `outputs()`, `isr()` | Relay and buzzer switching; emergency stop |
| `lcd_init()`, `show_lcd()` | LCD initialization and status display |
| `rtc_read()`, `rtc_set()` | DS1307 date/time operations |
| `show_uart()` | Serial telemetry and diagnostics |
| `log_fault()`, `history_show()` | Persistent fault history |

## Protection thresholds and fault codes

These are **configurable demonstration thresholds**, not validated equipment safety limits.

| Parameter | Normal range | Fault condition | Code |
| --- | --- | --- | --- |
| Temperature | Up to 50°C | Above 50°C | `0x01` |
| Current | Up to 2.5A | Above 2.5A | `0x02` |
| Voltage | 200–250V | Below 200V | `0x04` |
| Voltage | 200–250V | Above 250V | `0x08` |
| Gas input | Up to 40% ADC scale | Above 40% | `0x10` |
| Emergency stop | Switch closed | Switch open / latched event | `0x20` |
| ADC | Valid measurements | ADC timeout or clipping | `0x40` |
| RTC | Valid communication/data | Read or data failure | `0x80` |

The code combines simultaneous fault bits (for example, `0x03` represents temperature and current faults). `0x00` means no active fault.

The firmware also uses a 0.2A load-detection threshold for diagnostics and an off-current restart interlock.

## LCD, UART and EEPROM

### LCD display

Illustrative normal-load output:

```text
T:021C I:01.2A
V0231 G020 LOAD
```

| Status | Meaning |
| --- | --- |
| `STOP` | Relay commanded OFF |
| `WAIT` | Awaiting current measurement after a relay-command change |
| `NOCUR` | Relay commanded ON, current below load-detection threshold |
| `LOAD` | Electrical load current detected |
| `PIN!` | Relay commanded ON, RC0 reads LOW |
| `OFF+I` | Unexpected current with relay commanded OFF |
| `TRIP` | Latched fault or emergency stop |

**Important:** `LOAD` indicates measured electrical current, not proof of motor shaft rotation. Actual speed feedback requires an encoder or tachometer.

### UART serial monitoring

Illustrative output (not a measured test result):

```text
24/12/2026 10:38:11 T=021C I=01.2A V=0231V G=020% F=0x00 L=0x00 CMD=1 RC0=1 ADC1=0537 ST=LOAD
```

- `F`: active fault mask.
- `L`: latched fault mask.
- `CMD`: commanded relay state.
- `RC0`: controller pin readback.
- `ADC1`: raw averaged current-channel count in DC mode.
- `ST`: diagnostic status.
- `OFF_CURRENT=1`: unexpected off-state current warning, when detected.

### EEPROM fault history

The 256-byte internal EEPROM is organized as a ring of 16 records, each 16 bytes long. A record contains a validity marker, sequence number, fault mask, date/time, temperature, current, voltage and gas reading.

The oldest record is overwritten when the log is full. A commit marker indicates that a record has been fully written. Type `H` in the UART Virtual Terminal when the relay is commanded OFF and RC0 reads LOW to display the stored history.

## Build and simulation guide

### 1. Prepare the project files

Suggested repository layout (create the folders and add your actual files):

```text
Industrial-Monitoring-System/
├── README.md
├── firmware/
│   └── Industrial_Monitoring_Corrected_HITECH.c
├── proteus/
│   └── Industrial_Monitoring_System.pdsprj
└── images/
    ├── circuit.png
    ├── normal-operation.png
    └── fault-condition.png
```

Use the actual filename of your Proteus project. The HEX file is generated by MPLAB and can optionally be included as a build artifact.

### 2. Compile with MPLAB IDE

1. Open MPLAB IDE 8.x and create a project using PIC16F877A as the target device.
2. Select the installed HI-TECH C PIC10/12/16 compiler toolsuite.
3. Add the firmware C file under Source Files.
4. Verify the build uses the following settings:

```c
#include <pic.h>
#define _XTAL_FREQ 20000000UL
__CONFIG(0x3F72);
#define SIM_POTS 1
```

5. Select **Project → Build All**.
6. Locate the generated HEX file in the project/build directory.

The default mode uses actual ACS712 DC measurement with simulated voltage and gas. `SIM_POTS=0` enables the alternate AC waveform processing branch, which requires independently calibrated inputs. Do not select that mode for the current DC motor demonstration.

### 3. Run in Proteus

1. Open the Proteus schematic.
2. Double-click PIC16F877A.
3. Under Program File, select the newly generated HEX file.
4. Set Clock Frequency to 20 MHz.
5. Configure the Virtual Terminal to 9600 baud, 8N1.
6. Run the simulation with the stop switch closed and the manual-restart button released.
7. Check that sensor readings are normal and current is near zero with the load unpowered.
8. Press and release manual restart to energize the relay.
9. Observe LCD status, load operation, LEDs and UART output.

## Testing and troubleshooting

### Suggested validation cases

| Test | Action | Expected result |
| --- | --- | --- |
| Power-on | Start the simulation | Relay remains OFF until manual restart |
| Normal operation | Set 30°C, 230V, gas 20%; load current within limit | Relay ON, green LED ON; healthy electrical load detected |
| Overtemperature | Raise LM35 above 50°C | Relay OFF, buzzer ON, fault `0x01` |
| Overcurrent | Safely simulate a current above 2.5A | Relay OFF, fault `0x02` |
| Undervoltage | Set simulated voltage below 200V | Fault `0x04` |
| Overvoltage | Set simulated voltage above 250V | Fault `0x08` |
| High gas | Raise gas pot above 40% ADC scale | Fault `0x10` |
| Emergency stop | Open SW1 | Relay OFF, fault `0x20` |
| Fault recovery | Restore safe readings | Relay stays OFF until manual restart |
| No current | Relay ON with load disconnected | `NOCUR` status |
| RTC and history | Trigger a fault, then type H while stopped | Timestamped EEPROM history appears on UART |

These are expected acceptance tests; record your actual observed results before claiming each test passed.

### Resolved relay switching issue

During Proteus development, the PIC issued a valid relay command, but the load remained disconnected. The issue was resolved by replacing the Proteus `PULLDOWN` component at R3 with a **standard 10kΩ resistor (`RES`)** connected from the 2N2222 base to GND. The corrected circuit successfully switched the load. A normal resistor provides a defined resistive pull-down without relying on the analogue behaviour of a digital pull-down simulation component.

### Common issues

| Symptom | Check |
| --- | --- |
| LCD blank | VSS, VDD, VEE/contrast, RW grounding, I2C address and wiring |
| `NOCUR` with `CMD=1 RC0=1` | Measure relay coil and load voltage; verify NO contact and wiring |
| `OFF+I` or `OFF_CURRENT=1` | Check NC/NO selection and calibrate zero-current offset with load disconnected |
| Current is high with load OFF | Check ACS712 supply, zero offset and current conversion |
| PIC output HIGH but relay fails | Standard 10kΩ R3, 1kΩ base resistor, Q1 wiring, actual coil voltage and diode polarity |
| `TRIP` persists after fault clears | Release emergency stop and press manual restart |
| UART blank | TX/RX cross-connection, 9600 baud, PIC power and clock |

## Project screenshots

<!--
Add your own Proteus screenshots to the images/ folder and uncomment the
corresponding Markdown lines below once those filenames exist.

### Complete Proteus schematic
![Complete schematic](images/circuit.png)

### Normal operation
![Normal operation with relay and LCD](images/normal-operation.png)

### Fault condition and UART monitoring
![Fault condition](images/fault-condition.png)
-->

Add screenshots of the complete circuit, normal load operation and a fault condition to demonstrate the project visually.

## Limitations and future enhancements

- Voltage and gas inputs in the present simulation are scaled potentiometer readings, not calibrated ZMPT101B or MQ-2 measurements. Gas percentage is ADC full scale, not ppm or percentage of LEL.
- Calibrate ACS712 zero offset and sensitivity for the actual sensor and supply conditions.
- Integrate calibrated ZMPT101B AC RMS measurement and MQ-2 gas sensing.
- Add shaft speed feedback, relay contact feedback and motor-start/stall diagnostics.
- Add hysteresis and application-specific startup/inrush handling after evaluating the motor.
- Extend monitoring through a PC dashboard or IoT module, and expand persistent logging if required.

**Safety:** Use only isolated low-voltage simulation or bench test supplies for this prototype. Do not connect live mains or rely on this firmware as an industrial safety controller. Real installations require appropriately rated protection, certified emergency-stop circuitry, electrical isolation and professional validation.

## References

- [Microchip PIC16F877A product information](https://www.microchip.com/en-us/product/pic16f877a)
- [Allegro ACS712 current sensor](https://www.allegromicro.com/en/products/sense/current-sensor-ics/integrated-current-sensors/acs712)
- [TI LM35 temperature sensor](https://www.ti.com/product/LM35)
- [NXP PCF8574 / PCF8574A datasheet](https://www.nxp.com/docs/en/data-sheet/PCF8574_PCF8574A.pdf)
- [Analog Devices DS1307 RTC datasheet](https://www.analog.com/media/en/technical-documentation/data-sheets/ds1307.pdf)


## Circuit diagram screenshot

![Circuit diagram screenshot](Circuit diagram screenshot image.png)

## Normal and fault condition simulation screenshots

![image](<Not Started Condition.png>)

![image](<on normal condition.png>)

![image](<trip condition .png>)