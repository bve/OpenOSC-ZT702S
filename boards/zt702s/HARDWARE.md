# ZT-702S hardware

What the XEAST XE-702S (sold as ZOYI ZT-702S) is made of, and how its parts connect to the MCU. This is for anyone who repairs
the device, works on this port or writes other firmware for it.

Where the facts come from: static analysis of the stock firmware (V51 and V58) and measurements on one device, through a
USB monitor that ran beside the stock firmware and through test firmware. Each fact below was checked on the device unless
it is marked *(from the stock firmware)*, *(teardown)*, *(photo)* or *(assumed)*. The part names marked *(teardown)* come from
photos of the board published by others; they were not read off this device's chips. Those marked *(photo)* were read off a
second unit's chips in close-up photos of both sides of its board; nothing was measured on that board. None of the stock firmware's code is in this
repository.

The register-level details are in the drivers: [`drivers/board.h`](drivers/board.h) (pin map, keys, power),
[`drivers/lcd.c`](drivers/lcd.c) (display), [`drivers/scope.c`](drivers/scope.c) and [`src/frontend.cpp`](src/frontend.cpp)
(scope input), [`src/capture.cpp`](src/capture.cpp) (sampling), [`drivers/sflash.c`](drivers/sflash.c) (storage chip).

## Overview

| Part | What | Connection |
| --- | --- | --- |
| MCU | Artery AT32F403AVGT7, Cortex-M4F, LQFP100 (by its chip ID; the marking on the package is not legible *(photo)*) | 8 MHz crystal, PLL ×30 = 240 MHz; APB1 and APB2 at 120 MHz |
| Display | ST7789, 320 × 240, RGB565 | 16-bit parallel bus on the XMC (external memory controller) |
| Scope ADC | MS9280, 10 bits *(teardown)* | read as 8 bits on PB0–PB7, clocked from TMR3 on PA7 |
| Multimeter | DM1109EN, a complete meter chip, LQFP64, with its own 4 MHz crystal, ICL8069 reference and 24C02 EEPROM *(photo)* | USART1 on PA9/PA10, 9600 8N1 |
| Storage | Puya PY25Q128HA, 128 Mbit SPI NOR (ID 0x85 0x17; part number *(photo)*) | SPI2 on PB12–PB15 |
| USB | the MCU's own full-speed device | PA11/PA12 |
| Charger | TP4056 (marked `4056` *(photo)*) | status on PC11, USB power sense on PE3 |
| Battery | one 18650 cell *(manual; 2000 mAh per teardown)* | half its voltage on PA1 |
| Keys | 13, one pin each | see [Keys](#keys) |

## MCU

- Chip ID 0x70050344, 1024 KiB flash. EOPB0 is 0x00, so the chip runs with 224 KiB of RAM. The stock firmware sets EOPB0 to
  0x00 at start if it is not *(from the stock firmware)*.
- **Read protection is on** (FAP = 1). Nothing can be read over SWD, and unlocking erases the whole flash, the bootloader and
  this device's calibration included. A backup can only be made from firmware running on the chip.
- The 32 kHz oscillator is not used: PC14 and PC15 are ordinary pins.

### Internal flash

| Address | Content |
| --- | --- |
| 0x08000000–0x08000FFF | The bootloader's vector table. Do not write: the device would not start. |
| 0x08001000–0x08080FFF | Application, part 1 (the bootloader installs up to 512 KiB here) |
| 0x08081000–0x080BFFFF | Free in the stock layout; this port puts part 2 of its image here |
| 0x080C0000–0x080D1FFF | Bootloader (code, its pictures and fonts). Do not write. |
| 0x080D2000–0x080FEFFF | Free in the stock layout; this port puts part 3 here |
| 0x080FF000 | Stock settings page |
| 0x080FF800 | Stock configuration and calibration page. Do not write: it is this device's own. |

### Bootloader

- Hold **F1** while switching on: the bootloader shows the storage chip as a USB disk, `USB\VID_2E3C&PID_5720`,
  "Artery / AT32 Mass Storage", 16 MiB FAT12 with 4096-byte sectors, label `DISK`. **F2** leaves this mode.
- Firmware can enter the same mode by writing 0xA8C30052 to 0x20037FD0 and 0x760380DE to 0x20037FD4, then resetting through
  AIRCR. This port does that for "Recovery".
- On the next start it installs files from the disk's `firmware` folder and deletes each file it has seen, also one it
  rejected. It accepts only names that `sscanf(name, "ZOYI-702S-FW-V%d.ZTK", &ver)` matches; the number is not compared with
  anything. The file is the `.ZTK` container of [`scripts/bin_to_ztk.py`](../../scripts/bin_to_ztk.py) with the key
  `ZX79AEDK`, at most 256 pages of 2 KiB. The checksum table only covers some values of the reset vector's second byte, so an
  image's reset handler must lie at 0x080011xx.
- The bootloader writes only part 1 (0x08001000 onwards), as far as the header's length. This port's parts 2 and 3 travel in
  the same file behind it; on the first start after an update, [`startup/loader.c`](startup/loader.c) finds them on the
  storage chip and writes them to their two windows, and nowhere else.

## Power

| Pin | Function |
| --- | --- |
| PC14 | Output. High holds the supply on; set it first thing after reset. Low switches the device off once the power key is released. |
| PE2 | The REL / power key. Active **high**, no pull. |
| PE3 | Input. High = USB power present. |
| PC11 | Input. Low = charging (the LED in the power key is lit), high = charge done or no charger. |
| PA1 | Analog, ADC channel 1. Half the cell voltage against 2.5 V: volts = code × 5 / 4096. |

- The charger also charges while the device runs, and it reports "done" in that case too. A full charge from empty took
  about 5 hours with the device on (peak 4.18 V).
- A reset releases every pin, PC14 included; without USB power the device then switches off.
- The stock firmware and this port both run at a fixed 240 MHz. This port lets the core sleep (WFI) between idle passes
  of its main loop; see [Added in this port](README.md#added-in-this-port). On this chip the DWT cycle counter keeps
  counting during WFI sleep, so it can time the sleep.

**Supply parts** *(photo; what they feed is assumed, nothing was measured)*. Beside the display connector: an SMD transformer
marked `VPT 85BB-02A` with two `S4` Schottky diodes (SS14), a 4.7 µH inductor (`4R7`) with a regulator in SOT-23-6, and an
unmarked SOIC-8; presumably the analog front end's supplies, which this document does not yet describe. Along the edge by the
USB-C socket: the TP4056, SOT-23 MOSFETs marked `A2SHB` and `A5SHB` (SI2302 N-channel and SI2305 P-channel, if they follow the
common markings; presumably the power path and the hold switch on PC14), a second `4R7` inductor, `A6` diodes, and `6V8C`
transient suppressors here and at the multimeter's inputs. An SOIC-8 beside the S D G V pads is not identified: a round
logo, then about `T122U3T` / `2309TC` / `YP94V` (the first letter is not legible); see [Photos of a ZT-702S](#photos-of-a-zt-702s).

## Keys

Twelve keys are active **low** with the MCU's internal pull-up; the power key is active high without pull. There is no key
matrix.

| Key on the case | Pin | | Key on the case | Pin |
| --- | --- | --- | --- | --- |
| F1 | PA5 | | MODE | PC13 |
| F2 | PA15 | | AUTO RANGE | PD2 |
| F3 | PE5 | | HOLD / SAVE | PE6 |
| F4 | PC12 | | MENU | PE0 |
| up | PB9 | | left | PD6 |
| down | PE1 | | right | PE4 |
| REL / power | PE2 (active high) | | | |

A key can be pressed from firmware for tests by switching its pull to pull-down (`GPIO_CLR` on the pin in input-pull mode); the
stock firmware reads that as a press.

## Display

- ST7789 controller, 320 × 240, RGB565, landscape. The same controller and pins as the FNIRSI DSO-510.
- **Bus:** XMC bank 1 (NE1), 16-bit data, the register select on address line A16. Commands go to 0x6001FFFE (A16 = 0), data
  to 0x60020000 (A16 = 1). Bank control 0x5011, read timing 0x802, write timing 0x202.

| Signal | Pin |
| --- | --- |
| D0–D3 | PD14, PD15, PD0, PD1 |
| D4–D12 | PE7–PE15 |
| D13–D15 | PD8, PD9, PD10 |
| NOE (read) | PD4 |
| NWE (write) | PD5 |
| NE1 (chip select) | PD7 |
| RS = A16 | PD11 |
| Reset | PD3: high, 10 ms; low, 20 ms; high, 120 ms |
| Backlight | PD13: **low = lit**. TMR4 channel 2, PWM at 20 kHz with 6000 steps (TMR4 remapped to PD12–PD15). |
| PB11 | **The backlight's supply**, high = on. Low turns the screen dark at once; high brings it back as it was, without a new init (the controller keeps its contents and keeps running). The stock firmware sets it low during the display's init and high once before fading the light in, and never again: it only dims. This port also switches it off whenever the light is at 0 (backlight timeout with idle level 0, power-off). |
| PC9 | **The multimeter chip's supply**, high = on. The stock firmware switches it on at the end of the display's init; this port does so in `board_init`, about 0.4 s sooner, so the first reading comes sooner. Low, the chip stops sending at once; high, it sends again after 0.23 s, gives readings after 2 to 3 s and starts in its default function (DC volts). The stock firmware never switches it off. This port keeps it on in every mode and switches it off only to restart a chip that went silent for 5 s (OpenOSC's DMM link watchdog: 1 s off, then on). |

Init sequence (hex, command then parameters): `11` (sleep out), `36 00`, `3A 05` (RGB565), `21` (inversion on),
`B2 0C 0C 00 33 33`, `B7 35`, `BB 21`, `C0 2C`, `C2 01`, `C3 0B`, `C4 20`, `C6 0F`, `D0 A4 A1`, `D6 A1`, `E0 …`, `E1 …`
(gamma, see [`drivers/lcd.c`](drivers/lcd.c)), `29` (display on), `36 B0` (landscape).

## Scope input

One channel. The analog front end is set by a few GPIOs and two PWM/DAC levels; the ADC's eight upper bits sit on one port.

| Signal | Pin | |
| --- | --- | --- |
| ADC data | PB0–PB7 | DMA reads the port's input register (GPIOB IDT, 0x40010C08) byte by byte |
| ADC clock | PA7 | TMR3 channel 2, PWM 50 %; TMR3 also requests the DMA transfers |
| Gain select | PC4 (bit 0), PA3 (bit 1), PA6 (bit 2) | see the ranges below |
| Attenuator relay | PC5, PC6, PC7, PC8 | Hongfa HFD4/2.4-LS, latching, on an H-bridge, see below |
| Coupling | PB10 | high = DC, low = AC |
| Zero line (offset) | PD12 | TMR4 channel 1, PWM at 20 kHz with 6000 steps, filtered to a voltage |
| Trigger level | PA4 | DAC1, 12 bits |
| Trigger comparator | PA0 and PB8 | high while the signal is below the level. PA0 is TMR8's external clock (frequency counter), PB8 an EXINT line. |
| Probe compensation / generator | PA8 | TMR1 channel 1. Stock: always 1 kHz, 50 %. |

**Ranges** (gain select, relay position), the same table as the stock firmware's:

| V/div | 20 mV | 40 mV | 50 mV | 100 mV | 200 mV | 500 mV | 1 V | 2 V | 2.5 V | 5 V | 10 V |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Gain select | 0 | 1 | 6 | 7 | 5 | 3 | 0 | 1 | 6 | 7 | 5 |
| Relay | 1 | 1 | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |

Measured with a lab supply from 200 mV/div up: 26.05 to 26.4 codes per division in every range, linear to 0.25 code. The
zero code is about 134 to 138 depending on the range. The ranges below 200 mV/div were measured only roughly.

**Relay.** At rest PC5 = 1, PC6 = 0, PC7 = 1, PC8 = 0 (no current). Position 0: PC5 = 1, PC6 = 1, PC7 = 0, PC8 = 0. Position 1:
PC5 = 0, PC6 = 0, PC7 = 1, PC8 = 1. Pulse it (30 ms was enough), then return to rest. **Never** set PC5 = 0 with PC6 = 1, or
PC7 = 0 with PC8 = 1: that shorts a half of the bridge.

The relay is a Hongfa **HFD4/2.4-LS** (latching, 2.4 V coil) *(photo)* on an H-bridge of SOT-23 transistors marked `Y1`
and `Y2` (SS8050 NPN and SS8550 PNP by the common markings). It sits beside the multimeter's VΩHz and COM sockets, at the
other end of the board from the BNC socket and its shield can. On the second unit, running this port, it clicks when the
scope steps between 200 mV and 500 mV per division, the step where the relay position changes: it is the scope's attenuator.
Continuity from PC5–PC8 to its transistors was not checked.

**Relay pulse and the ADC.** At more than 24 MS/s the MS9280 could stay at one code after a relay pulse. `relay()` in
[`drivers/scope.c`](drivers/scope.c) therefore stops the ADC clock during the pulse and runs it at 8 MHz for 1 ms before the
old rate returns (a cold start at a fast rate gets the same in `src/capture.cpp`). The cause, presumably a dip in a supply
while the coil draws its current, was not measured.

**Zero line.** The ADC code moves by about one per 9.94 PWM steps, in every range: the offset is added after the amplifier.
With the zero line far off, the ADC reads 0 or 255 and looks dead.

**Sampling.** The ADC needs only its clock; its data are on PB0–PB7. The stock firmware samples at 24 MS/s at most. This port
reaches 34.3 MS/s by giving the clock period to TMR5 too, whose four compare channels request four DMA channels
(DMA1 channels 1 and 2, DMA2 channels 1 and 2) in turn. At 48 MS/s the pins are still read in time, but the ADC is no longer
linear enough (the MS9280's data sheets name 50 and 35 MS/s); see the README's "Why not 48 MS/s?".

**Trigger level.** The comparator's threshold in ADC codes is about (DAC − 0x700) / 6.4 + 25.

## Multimeter

The multimeter is a separate chip (DM1109EN, marked so *(photo)*) that measures, ranges and beeps by itself. The MCU only shows
what it sends and presses its keys.

- Beside it *(photo)*: a 4.000 MHz crystal (HC-49), an **ICL8069** 1.2 V band-gap reference (TO-92) and a **24C02** EEPROM
  (marked `T24C02A`). Presumably the meter's calibration is in that EEPROM, on the meter chip's side: the MCU has no known
  way to it, so this firmware cannot change the multimeter's calibration *(assumed)*.
- The inputs have a PTC thermistor, leaded precision resistors and a `6V8C` suppressor; two ceramic fuses for 10 A and mA.

- USART1, TX on PA9, RX on PA10, 9600 baud, 8N1. The chip sends about three frames a second, also while the scope runs.
- **Frame:** 18 bytes. Byte 0 is 0xFF, bytes 1–16 data, byte 17 the sum of bytes 0–16 with the carry folded back, low 8 bits.
  - Bytes 1–4: main display, last digit first, as seven-segment patterns: `EB` 0, `0A` 1, `AD` 2, `8F` 3, `4E` 4, `C7` 5,
    `E7` 6, `8A` 7, `EF` 8, `CF` 9, `61` L, `00` blank. Bit 0x10 of digit byte n is the decimal point left of digit n; in
    byte 4 it is the minus sign. Bytes 5–8: the second display (frequency), the same way.
  - Byte 9: 0x10 continuity, 0x20 diode, 0x02 AC with frequency, 0x40 REL, 0x80 manual range.
  - Byte 10: 0x08 AUTO, 0x10 HOLD, 0x20 DC, 0x40 AC.
  - Byte 11: 0x02 n (with F); its other bits and bytes 12–15 (low nibble) are the bar graph.
  - Byte 15: 0x80 V, 0x40 F, 0x20 m, 0x10 µ. Byte 16: 0x01 A, 0x08 Ω, 0x04 k, 0x02 M, 0x20 °C.
- **Keys:** the MCU sends the same byte twice. HOLD `10`; AUTO RANGE `20` (manual, next range), `22` (back to auto);
  REL `30`; F2 `40` (Ω → continuity → diode → capacitance); F1 `50` (DC/AC volts); F3 `80` (mA); F4 `60` or `90`
  (mV/°C/°F, or µA at the mA socket). The variants `21`, `41`, `51`, `61`, `91` exist in the stock firmware *(from the
  stock firmware)*.
- In manual range with an overload (`0L`) the chip's buzzer beeps continuously; that is the chip, not the MCU.
- The chip also beeps for each key command it gets, as with the stock firmware: every change of function with F1 to F4
  beeps. Started in the multimeter, the meter beeps twice at power-on while it sets the chip to the remembered function.

## Storage chip

- SPI2, master, mode 3, 8 bits, on PB13 (SCK), PB14 (MISO), PB15 (MOSI); chip select PB12 in software.
- Puya PY25Q128HA *(photo)*, 16 MiB (`90` read ID: 0x85 0x17). Commands 06, 02, 03, 05, 20 and 90 with 3-byte addresses work.
- **Chip select must stay high a little (about 2 µs) between two commands.** Without that pause the chip silently ignored
  write enable, erase and program at 240 MHz.
- The whole chip is the FAT disk the bootloader shows over USB, the same one the firmware uses for screenshots and files.
  That is why this port does not use OpenOSC's block journal on it.
- PB15 is also set up as TMR12 channel 2 in the stock firmware *(from the stock firmware)*; which use is live there is
  unknown. This port uses it only for SPI2.

## USB

- PA11 / PA12, the MCU's own full-speed device. The stock application has no USB code; only the bootloader uses it.
- This port runs a CDC serial port (SCPI) on it, clocked from the internal 48 MHz oscillator trimmed to the host's
  start-of-frame (ACC), because 240 MHz cannot be divided to 48 MHz.

## Other pins

| Pin | Use |
| --- | --- |
| PA13, PA14 | SWDIO, SWCLK, on the pads S (PA14) and D (PA13) beside the battery holder, with G (ground) and V. A user ran an ESP32-C3 module wired that way, and measured 4.15 V on V with the meter on, probably the battery voltage, not 3.3 V *(reported by a user, [#402](https://github.com/bve/OpenOSC/issues/402))*. This port runs the wireless module's UART on PA13/PA14, paced by TMR7 and DMA. |
| PC1, PC2, PC3 | Inputs read once at start by the stock firmware, presumably a board variant ID; this device reads 7 without pull *(from the stock firmware)*. Beside the BNC shield are three footprints marked `0`, `1`, `2`, not all of them fitted *(photo)*: perhaps these straps, perhaps the gain select's three lines (PC4, PA3, PA6). |
| PC10, PC15 | Inputs, read high; no use found |
| ADC1 channel 16 | The MCU's internal temperature sensor (used for the device temperature in Device info) |

## Keypad and board *(photo)*

- The keys are 13 carbon contacts on the board's display side, below the display: eight in two rows (F1–F4, REL, AUTO, HOLD,
  MODE) and five in the circle (the arrows and MENU). A `GND` mark sits between them.
- The MCU, its 8 MHz crystal and the storage chip are on the display side too, under the display, beside an L-shaped shield.
  Four plated holes in a row below the MCU are presumably the S D G V pads seen from that side.
- The display's flexible cable has 40 contacts, numbered 1 and 40 on the board.

## Photos of an XE-702S

The XE-702S this port was developed on (stock firmware 1.03.51), opened. Its board carries the same parts in the same places
as the ZT-702S whose chips the *(photo)* notes above were read from, so the two names are one board. The board is marked
**V4.14** beside the display connector, with the date code `2323` by the UL mark; the transformer says `2120`. The photos are
cropped and colour-corrected; nothing on them was measured.

![The board in the case](images/board/overview.jpg)

*Component side in the case. Left: the BNC input under its shield, the USB-C socket (bottom left) and the generator terminal.
Middle: the 18650 cell, above it the S D G V pads for the wireless module and the transformer `VPT 85BB-02A`. Right: the
multimeter's sockets and fuses, the relay HFD4/2.4-LS, and the multimeter chip with its 4.000 MHz crystal.*

![USB, BNC and the S D G V pads](images/board/usb-bnc-pads.jpg)

*USB-C socket and the generator's lugs (top), the scope input's shield with the `0 1 2` footprints below it, the display
connector and the board revision V4.14 (bottom right), and the S D G V pads (bottom left).*

| | |
| --- | --- |
| ![The upper half](images/board/top-half.jpg) | ![The lower half](images/board/bottom-half.jpg) |
| *Upper half: USB-C, the scope's shield, the display connector, S D G V and the supply parts.* | *Lower half: the multimeter chip, its crystal, the relay by `VCRH`, the sockets COM, mA/µA and 10 A with their fuses, the buzzer.* |

| | |
| --- | --- |
| ![The display side](images/board/keypad-side.jpg) | ![The MCU under the display](images/board/mcu.jpg) |
| *Display side: the 13 key contacts below the display, eight in two rows and five in the circle.* | *Under the display: the MCU (LQFP100, marking not legible), its 8.000 MHz crystal, the storage chip (SOIC-8, left), the L-shaped shield, unlabelled test points, and the S D G V pads seen from this side (four holes).* |

## Photos of a ZT-702S

A ZT-702S, opened: the unit whose chips the *(photo)* notes above were read from. Same board and parts as the XE-702S above.
The photos are cropped, and the location data the camera wrote into them is removed; nothing on them was measured.

![The ZT-702S's board in the case](images/board/zt702s-overview.jpg)

*Component side in the case: the BNC input under its shield (left), the 18650 cell (middle), the multimeter's sockets and
fuses (right). The S D G V pads are above the cell, left of the transformer.*

![The display connector, the S D G V pads and the supply parts](images/board/zt702s-header-supply.jpg)

*The display connector (contacts 1 and 40 marked), the S D G V pads, the transformer `VPT 85BB-02A` with its `S4` diodes,
and the unidentified SOIC-8 (about `T122U3T`, right of the pads). The `0 1 2` footprints are beside the BNC shield's top corner.*

![USB-C, the generator's lugs and the charger](images/board/zt702s-usb-charger.jpg)

*Along the bottom edge: the USB-C socket, the generator's two lugs, the TP4056 (`4056`), the MOSFETs `A5SHB` and `A2SHB`, the
`4R7` inductor and a `6V8C` suppressor. The `0 1 2` footprints are at the top, two of them fitted.*

![The multimeter chip and its parts](images/board/zt702s-multimeter.jpg)

*The multimeter: the DM1109EN (LQFP64), its 4.000 MHz crystal, the ICL8069 reference (TO-92, front), the `T24C02A` EEPROM
(left) and the `Y1`/`Y2` transistors of the relay's H-bridge (right).*

| | |
| --- | --- |
| ![The relay](images/board/zt702s-relay.jpg) | ![The MCU and the storage chip](images/board/zt702s-mcu-flash.jpg) |
| *The relay `HFD4/2.4-LS` by `VCRH`, between the multimeter chip and the sockets COM and V; a `6V8C` suppressor on the right.* | *Under the display: the MCU (LQFP100, marking not legible), two crystals, the Puya `PY25Q128HA` storage chip (front), the L-shaped shield and the four S D G V holes.* |

## Open questions

Pin numbers below assume the LQFP100 pin-out of the STM32F103V, which the AT32F403AV shares *(assumed)*.

- **Why the ADC sticks after a relay pulse.** Watch the front end's supplies (the transformer's outputs and the regulator
  by it) during a range change. If they dip, a shorter pulse than 30 ms (within the HFD4 data sheet's minimum) may do without
  the workaround.
- **Where V comes from**: the battery directly or a switched rail. Measure V against G with the device switched off: if it
  still shows the cell's voltage, a module on V stays powered and drains the cell while the device is off.
- **What the `0 1 2` footprints by the BNC are**: continuity from pins 16–18 (PC1–PC3) or 33, 26, 31 (PC4, PA3, PA6).
- PB15's second configuration.
- The unmarked SOIC-8 by the transformer and the one marked about `T122U3T`: perhaps the switches or converters behind
  PB11 (backlight) and PC9 (multimeter chip). Continuity from their pins to PB11 (pin 48) and PC9 (pin 66) would show it.
- The multimeter frame's remaining symbol bits.
- The 20 mV and 40 mV ranges' exact gain, and negative inputs.
