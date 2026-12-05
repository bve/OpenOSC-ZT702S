# ZT-702S hardware

What the XEAST XE-702S (sold as ZOYI ZT-702S) is made of, and how its parts connect to the MCU. This is for anyone who repairs
the device, works on this port or writes other firmware for it.

Where the facts come from: static analysis of the stock firmware (V51 and V58) and measurements on one device, through a
USB monitor that ran beside the stock firmware and through test firmware. Each fact below was checked on the device unless
it is marked *(from the stock firmware)*, *(teardown)* or *(assumed)*. The part names marked *(teardown)* come from photos of
the board published by others; they were not read off this device's chips. None of the stock firmware's code is in this
repository.

The register-level details are in the drivers: [`drivers/board.h`](drivers/board.h) (pin map, keys, power),
[`drivers/lcd.c`](drivers/lcd.c) (display), [`drivers/scope.c`](drivers/scope.c) and [`src/frontend.cpp`](src/frontend.cpp)
(scope input), [`src/capture.cpp`](src/capture.cpp) (sampling), [`drivers/sflash.c`](drivers/sflash.c) (storage chip).

## Overview

| Part | What | Connection |
| --- | --- | --- |
| MCU | Artery AT32F403AVGT7, Cortex-M4F | 8 MHz crystal, PLL ×30 = 240 MHz; APB1 and APB2 at 120 MHz |
| Display | ST7789, 320 × 240, RGB565 | 16-bit parallel bus on the XMC (external memory controller) |
| Scope ADC | MS9280, 10 bits *(teardown)* | read as 8 bits on PB0–PB7, clocked from TMR3 on PA7 |
| Multimeter | DM1109EN, a complete meter chip *(teardown)* | USART1 on PA9/PA10, 9600 8N1 |
| Storage | Puya 128 Mbit SPI NOR (ID 0x85 0x17) | SPI2 on PB12–PB15 |
| USB | the MCU's own full-speed device | PA11/PA12 |
| Charger | TP4056 *(teardown)* | status on PC11, USB power sense on PE3 |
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
| PB11 | Low during the display's init, high after *(from the stock firmware; purpose unknown)* |
| PC9 | High at the end of the display's init *(from the stock firmware; purpose unknown)* |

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
| Attenuator relay | PC5, PC6, PC7, PC8 | latching relay on an H-bridge, see below |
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

**Zero line.** The ADC code moves by about one per 9.94 PWM steps, in every range: the offset is added after the amplifier.
With the zero line far off, the ADC reads 0 or 255 and looks dead.

**Sampling.** The ADC needs only its clock; its data are on PB0–PB7. The stock firmware samples at 24 MS/s at most. This port
reaches 34.3 MS/s by giving the clock period to TMR5 too, whose four compare channels request four DMA channels
(DMA1 channels 1 and 2, DMA2 channels 1 and 2) in turn. At 48 MS/s the pins are still read in time, but the ADC is no longer
linear enough (the MS9280's data sheets name 50 and 35 MS/s); see the README's "Why not 48 MS/s?".

**Trigger level.** The comparator's threshold in ADC codes is about (DAC − 0x700) / 6.4 + 25.

## Multimeter

The multimeter is a separate chip (DM1109EN per teardown) that measures, ranges and beeps by itself. The MCU only shows what
it sends and presses its keys.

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

## Storage chip

- SPI2, master, mode 3, 8 bits, on PB13 (SCK), PB14 (MISO), PB15 (MOSI); chip select PB12 in software.
- Puya, 16 MiB (`90` read ID: 0x85 0x17). Commands 06, 02, 03, 05, 20 and 90 with 3-byte addresses work.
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
| PC1, PC2, PC3 | Inputs read once at start by the stock firmware, presumably a board variant ID; this device reads 7 without pull *(from the stock firmware)* |
| PC10, PC15 | Inputs, read high; no use found |
| ADC1 channel 16 | The MCU's internal temperature sensor (used for the device temperature in Device info) |

## Open questions

- What PB11 and PC9 switch, and PB15's second configuration.
- Where V comes from: the battery directly or a switched rail.
- The multimeter frame's remaining symbol bits.
- The 20 mV and 40 mV ranges' exact gain, and negative inputs.
