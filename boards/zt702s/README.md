# OpenOSC on the ZT-702S

A port of [OpenOSC](https://github.com/bve/OpenOSC) to the ZOYI/Zotek **ZT-702S**, also sold as the XEAST **XE-702S**:
a one-channel handheld oscilloscope and multimeter. It keeps OpenOSC's screens, menus, settings and SCPI commands. The
drivers below them are new, because the hardware is not that of the ZT703S: an AT32F403AVGT7 (Cortex-M4F, 240 MHz, 224 KB
RAM, 1 MB flash) in place of the STM32H7B0.

It is not affiliated with or endorsed by the manufacturer.

**Which devices.** It was developed on an **XEAST XE-702S**. A user reported it running on a **ZOYI ZT-702S** too
([#402](https://github.com/bve/OpenOSC/issues/402)), and the XE-702S's own updates are named `ZOYI-702S-FW-V<n>.ZTK`: as far
as known they are the same device under two brands. Opened, the XE-702S shows the same board as photos of a ZT-702S
([photos](HARDWARE.md#photos-of-an-xe-702s)). The same device may be sold under other names. What counts is the
firmware file name: if the maker's update for your device is a `ZOYI-702S-FW-V<n>.ZTK`, this firmware is meant for it.
An **ANENG AOS02** (stock firmware 1.03.55) installs and runs it too
([#41](https://github.com/bve/OpenOSC-ZT702S/issues/41)). Please report other names and stock firmware versions in an
[issue](https://github.com/bve/OpenOSC-ZT702S/issues).

**After the first install** on a device other than the XE-702S, check the scope's zero: probe tip on its own ground clip,
the trace on the zero marker. If it sits beside it, run **Settings > Calibration > Hardware zero (PWM)** with the tip still
grounded (about 50 s; `SYST:CAL:ZERO HARD` over SCPI). It saves the unit's own zero and leaves the factory page alone. An
XE-702S on its factory zero alone sits within 0.003 div; an AOS02 was 0.7 div low until Hardware zero.

| | |
| --- | --- |
| ![Scope: the generator's 1 kHz square](images/scope.png) | ![Multimeter](images/multimeter.png) |
| ![FFT with THD](images/fft.png) | ![Analyze menu](images/analyze.png) |
| ![Generator](images/generator.png) | ![Settings](images/settings.png) |

Taken on the device with OpenOSC 0.23.16, the probe on the generator's own terminal.

> [!WARNING]
> You install this at your own risk. It was developed and tried on an XE-702S that came with firmware 1.03.51. Users
> reported that it also installs and starts on ZOYI-branded ZT-702S units with stock firmware 1.03.55
> ([#402](https://github.com/bve/OpenOSC/issues/402)) and 1.03.58 ([#6](https://github.com/bve/OpenOSC-ZT702S/issues/6)), and on an ANENG AOS02 with 1.03.55 ([#41](https://github.com/bve/OpenOSC-ZT702S/issues/41)). Check your device's inside or its stock firmware's file name
> (`ZOYI-702S-FW-V<n>.ZTK`) before you install it on a similar one.

## Install

> [!TIP]
> **First update to the online update, device and Wireless Module:** the steps and which module file to use are in
> [First update](../../.github/README.md#first-update). Below: installing the device's file over USB.

1. Keep a stock firmware file `ZOYI-702S-FW-V<n>.ZTK` at hand, for the way back. The maker offers [ZOYI-702S-FW-V51(3).ZTK](https://www.dropbox.com/s/f971tv34phsw5no/ZOYI-702S-FW-V51%283%29.ZTK?dl=0) (stock 1.03.51, the way back tested with this port; [the maker's page in 2023](http://web.archive.org/web/20230918235506/https://zotektools.com/firmware-update/); SHA-256 `8f6921243d4b94293274a5542b050dc9c2e576c3edc11585745450b53ef22163`) and [ZOYI-702S-FW-V58.ZTK](https://drive.google.com/file/d/1oJkC0Z2enx7rmqYdQQi25L9pnPs8wovW/view) (stock 1.03.58; [the maker's page](http://web.archive.org/web/20260312002537/https://zotektools.com/firmware-update/); SHA-256 `293e1f12aa46f8113e61fa47f2ee6f8b3ec49336b94fdcf84389542609d526b3`).
2. Switch the device off, hold **F1** and switch it on: it appears as a USB drive named `DISK`.
3. Download `OpenOSC-Firmware-ZT702S-v<version>.ZTK` from the [releases](https://github.com/bve/OpenOSC-ZT702S/releases)
   (or build it, see below). The newest changes come first as a dev build: the pre-release
   [`dev-702s`](https://github.com/bve/OpenOSC-ZT702S/releases/tag/dev-702s), see [Dev builds](#dev-builds). Rename it to `ZOYI-702S-FW-V90.ZTK` on the computer first, then copy it into the folder `firmware` of that drive. Keep
   the number 90 for every file: the bootloader installs a number equal to or above the last one it installed, not a lower
   one. It deletes files with any other form of name without installing them.
4. Eject the drive and leave the mode with **F2**. The factory bootloader installs the first part, then the new firmware
   installs the rest out of the same file and starts. Do not switch off meanwhile.

**Update over Wi-Fi** (with the [Wireless Module](#wireless-module)), no cable or computer needed. The meter installs the
update itself and restarts, in about a minute; no F2. Keep it on meanwhile. On its battery under 20 % no update starts.

| | |
| --- | --- |
| ![Settings > Device > Update: channel and versions](images/update-settings.png) | ![INSTALL UPDATE? after the download or upload](images/update-install.png) |
| ![WIRELESS MODULE UPDATE? after the device's update](images/update-module.png) | ![The module's web page: Update](images/update-web.png) |

- **Online (experimental, tried on one device; keep the install from a file at hand):** Settings > Device > **Update** > **Check for updates**. When another version is found, choose **Download**:
  the meter loads it, asks **INSTALL UPDATE?** and installs it. After the restart it offers the Wireless Module's update
  of the same version (about 2 minutes, the module restarts). The page always shows the version online; an older one
  (after a change of channel, or to go back) is offered too, and the meter says it is older first. Changing the channel
  checks it at once. **Update channel** picks where it looks:
  - **Release**: the latest `-702s` release. GitHub counts only a release marked Latest, not a pre-release: until a
    `-702s` release with the update files is the latest, use Dev build.
  - **Pre-release**: the newest `-702s` release, pre-releases included (the module asks GitHub's release list for
    it). Like Release, it works from the first release published with the update files.
  - **Dev build**: the newest build of [`dev-702s`](https://github.com/bve/OpenOSC-ZT702S/releases/tag/dev-702s).
  - **Own links**: two `https://` links, for the meter's `.ZTK` and the module's `.OSM`: set on the module's page, or on
    the meter under **Device link** and **Module link** (page 2, shown with this channel only), where MENU opens the keyboard with the link to change.
    The meter always asks before it installs a file from them.

  The module's web page does the same under **Update** with one click, the meter first and then the module; from
  Release and Dev build the meter installs without asking again. Its buttons work from the module of
  `v0.23.20-702s-dev.20261212.4` on (before, a click went nowhere): update an older module from the meter once.
- **From a file:** upload the `.ZTK` into `UPDATE` in the module's web admin (any name ending in `.ZTK`), or under
  **Update** > **Device file from this computer**. Once the upload is complete, the meter asks **INSTALL UPDATE?** with the
  file's name. Later, Settings > Files and USB > **Recovery / USB files** asks the same while a `.ZTK` waits in `UPDATE`.
  The meter checks the file before it writes anything: a damaged one is deleted and the meter stays as it is. A `.ZTK` of
  an older build has no such check and goes the bootloader's way, as does `SYST:REC`: it moves into `firmware` as
  `ZOYI-702S-FW-V90.ZTK`, the bootloader's drive opens, and its screen only says `Press F2 to EXIT`: press **F2**, and it
  installs the file as in step 4 above. If this device was ever installed under a number above 90, the bootloader
  ignores the file named V90: install over USB under that number instead.
- **The Wireless Module, once:** a module set up with an older image has a Recovery that cannot install the module's
  update; its page says so next to the installed versions. Install the release's `OpenOSC-Wireless-ESP32-C3-Recovery.bin`
  (or `-S3-`) under **Module Recovery** on that page once. The application keeps running.

**Back to the stock firmware:** the same steps with the stock file, renamed to `ZOYI-702S-FW-V90.ZTK` as well. This was done from an early test build, not yet from the
current version; the factory bootloader does it in both cases. Nothing here writes the factory bootloader, the
factory settings or the calibration; `startup/loader.c` checks every address it erases or programs.

## Keys

| Key | Scope | Multimeter |
| --- | --- | --- |
| F1 | Scale (arrows: volts and time) | V, again: AC |
| F2 | Position (arrows) | Ω, continuity, diode, capacitance |
| F3 | Trigger; hold: level to 50 % | A, again: AC |
| F4 | Analyze: FFT, cursors, measurements, decoder | mV, temperature; mA and µA |
| MENU | Channel | Multimeter options |
| **MENU, hold 2 s** | **Settings**: brightness, USB, power off, calibration | the same |
| MODE | to the multimeter | to the scope |
| **MODE, hold 2 s** | **Generator** | the same |
| AUTO | Auto setup; hold: zoom and pan | Auto range |
| HOLD | Run/stop; hold: screenshot to the drive | Hold |
| REL, hold | Power off | Power off |

In menus, up and down choose a row, right and left raise and lower its value, F4 goes back. OpenOSC's other devices use
left for back by default; it is the setting Settings > Display > Left key in menus (**Step** here, or Back).

The holds are OpenOSC's. Because nobody finds them without a manual, the menus here also have them as labelled keys: see
[Added in this port](#added-in-this-port).

## Added in this port

Seven things that OpenOSC does not have (yet):

| | |
| --- | --- |
| ![Battery: full charge in run time, relearn](images/battery.png) | |

- **Labelled menu keys** are OpenOSC's own since 0.23.27, so this port's earlier ones are gone: Channel F1 Measure, F2
  Probe; Trigger F1 Measure, F2 Level 50%; Analyze F1 Measure, F2 Cursors; the multimeter's menu F1 Log, F2 Digits; F3
  Settings in each.
- **Battery percent from run time.** OpenOSC turns the cell voltage into percent with a fixed curve. Here the percent is the
  share of the run time left, and the device learns it from ordinary use: each 20 mV step a discharge passes through without
  charging counts, also across several days and partial discharges. It starts from one measured discharge (2 h 57 min) and
  is saved at power-off. Settings > Device > Power shows **Full battery lasts** (the run time and how much of it is learned)
  and **Relearn battery** (after a new cell). While charging the top bar shows CHG, as in OpenOSC. Checked on a computer with
  the recorded discharge (`tests/battery_curve.cpp`), not yet over days on battery. If PE3 (USB power) stays high on battery
  while the cell keeps falling, the percent no longer trusts it and the run time is still learned (GitHub #12).
- **Battery log.** Settings > Device > Power > **Battery log** writes a line a minute, and at each change of USB power or
  charging, to `/openosc/LOGS/BATTERY.CSV`: cell voltage, percent, the PE3 and PC11 lines, what was learned. It stays on
  until the next start and stops at 512 KiB. For battery reports, without a build of its own.
- **Sleep when idle.** The clock stays at 240 MHz; it is not lowered. Instead, after a pass of the main loop that had
  nothing to do (under 300 µs), the CPU sleeps (WFI) until the next interrupt. Timers, DMA and the display go on, so the
  frame rate is the same. Measured: asleep 77 % of the time in the multimeter, 15 % in the scope at 1 µs/div, less on slower
  time bases, none in roll mode; the chip runs about 2 °C cooler in the multimeter. It does not sleep with a computer
  connected over USB, with the wireless module on, or while the scope times edges. The current saved is not measured.
  Code: `Board::sleep()` in `src/platform.cpp`, called at the end of the main loop in `src/application/controller.cpp`
  (only for this board).
- **The factory flash backed up to the disk.** The chip cannot be read over SWD (FAP = 1), so the factory
  bootloader and this device's own calibration page exist nowhere outside the chip, and unprotecting it for a
  debugger erases them. At its first start this firmware copies the regions no update ever writes - the
  bootloader's vector table (0x08000000) and code (0x080C0000), the stock settings page and the factory
  configuration and calibration page ([HARDWARE.md](HARDWARE.md#internal-flash)) - into `/openosc/BACKUP` on
  the disk, each checked by readback before it is committed, with `FACTORY_702S.txt` naming each file's
  address, size and CRC32. Copy that folder to a computer and keep it: after an unprotect-erase (a repair
  with a debugger), programming the files back at their addresses restores the bootloader and the
  calibration. Later starts only see that the files are there and write nothing.
  Code: `src/factory_backup.cpp`, run from `src/main.cpp` before USB can reach the disk.
- **Backlight supply off when dark, multimeter chip restarted when silent.** Two pins whose purpose was unknown were
  measured: PB11 switches the backlight's supply, PC9 the multimeter chip's ([HARDWARE.md](HARDWARE.md#display)). The
  backlight's supply now goes off whenever the screen is dark (Display > Backlight timeout with idle level 0, power-off) and
  comes back with the first key, the screen as it was; the stock firmware only dims it. The multimeter chip stays on in
  every mode as with the stock firmware, so entering the multimeter waits for no power-on; but a chip that stops sending
  for 5 s is now switched off for 1 s and on again by OpenOSC's watchdog, which had no switch on this board before.
  Code: `PowerControl` in `src/platform.cpp`, `AnalogFrontend` in `src/frontend.cpp`.
- **A faster USB serial driver.** The device's sending endpoint is double-buffered: the USB sends one packet while the
  next one is filled, instead of refusing the computer's request while it fills. Large replies come about a third faster
  (a screenshot, 154 KB: 1.18 s before, 0.87 s now). For that the computer-to-device endpoint moved from 0x02 to 0x01;
  programs that open the serial port (the OpenOSC Panel, terminals, Python) see no difference. The OpenOSC Panel's frame
  rate stays about the same: it fetches 2 KB a frame, and OpenOSC holds each record until the Panel has read it.
  Code: `drivers/usbcdc.c`.

## What it has and what it has not

- **Scope:** 20 mV to 10 V per division, up to 34.3 MS/s, records up to 32K points, Roll, all of OpenOSC's triggers that
  need one channel, FFT with THD, persistence, density, history, cursors, reference, UART and other one-wire decoders,
  pop-ups while adjusting (Settings > Display > Adjustment pop-ups).
- **Equivalent time:** Settings > Device > Performance > Equivalent time (off by default) shows a repetitive signal
  at 240 MS/s, 4.17 ns a point, where the ADC samples at 34.3 MS/s: at 500 ns/div and faster, with an Edge trigger.
  TMR2 counts the 240 MHz from the capture's start in step with the ADC's clock and captures the comparator's
  edge on PA0: that one count is the edge's sample and its place within the sample period, and 2048 points
  around the trigger are folded from the records. Signals up to 8 MHz were folded. [docs/EQUIVALENT_TIME.md](../../docs/EQUIVALENT_TIME.md)
  has when it runs and what to keep in mind; the code is `src/ets.cpp`.

  | Real time, 100 ns/div | Equivalent time, 100 ns/div |
  |---|---|
  | ![The generator's edge in real time](images/equivalent-time-off.png) | ![The same edge in equivalent time](images/equivalent-time-on.png) |

  ![Settings > Device > Performance > Equivalent time](images/equivalent-time-menu.png)
- **Multimeter:** the functions of the stock firmware, with OpenOSC's statistics, charge counter, hold modes, log and
  dBm (AC voltage). The meter chip measures by itself and sends about three readings a second, as with the stock firmware,
  so the top bar's fps counter shows 3 to 4 there: it counts redraws, and the screen is redrawn only when something on it
  changes. The analog dial's needle moves between readings at the full frame rate.
- **Generator:** the probe compensation terminal beside the USB socket. It gives 1 kHz at about 3 V as with the stock
  firmware, or a square wave of 0.1 Hz to 5 MHz with adjustable duty.
- **Multimeter readings as text:** Multimeter > MENU > Serial 115200 sends them from the same terminal (8N1, 3 V, at most
  three a second, e.g. `Voltage:000.2 mV`, without a line end), as OpenOSC does on the ZT703S. Not for temperature, and not with the generator on.
- **PC programs:** the meter has OpenOSC's USB id 0483:572A. Two programs know the ZT-702S (one channel, square-only
  generator, its clock):
  - [zoyi_gui](https://github.com/fletto2/zoyi_gui), a desktop program for Windows, Linux and macOS, from its release
    [0.1.17](https://github.com/fletto2/zoyi_gui/releases) on.
  - [OpenOSC Panel](https://github.com/Fyfar/openosc-panel), in the browser over Web Serial (Chrome or Edge), from its
    release [0.40.0](https://github.com/Fyfar/openosc-panel/releases) on: [open it](https://fyfar.github.io/openosc-panel/).
  What the ZT-702S does not have stays visible in both, greyed out with the reason in its tooltip (one layout for
  every model; zoyi_gui from its release 0.1.19 on).
- **USB:** a serial port with OpenOSC's SCPI commands, or the drive with the recorded files.
  A mode change (`SYST:MODE` or the MODE key) keeps the serial session: the port does not reconnect as on the ZT703S,
  `*IDN?` names the new profile, and a reply under way is sent to the end.
  **USB controller** (Settings > Files & USB) starts in **Auto** here, not Enabled as on the ZT703S. With the controller
  on and no cable, its D+ pull-up leaks through the USB-C socket's protection diodes onto VBUS (about 2.2 V measured).
  That reads as USB power, keeps the battery at "charged" and stops USB-C chargers from switching on (GitHub #12). Auto
  switches the controller off a few seconds after no computer answers. A meter that already saved its settings keeps
  its choice: set it to Auto by hand if a USB-C charger does not charge.
- **Not possible with one channel:** CH2, X-Y, Math, and decoders that need a clock line. A digital pin makes the
  generator's signal, so there is no sine and no AWG, and with those no frequency response.
- **Wireless Module:** OpenOSC's ESP32-C3 and ESP32-S3 add-ons are supported in the firmware, with the diode tones, see below.
- **Left out:** other languages than English, and OpenOSC's storage journal (0.23.16): the factory bootloader shows the
  whole 16 MiB storage chip as its USB disk, so there is no room outside it. With it goes the check and repair of 0.23.32 (`VolumeGuard`):
  its copies need the journal, and the 702's bootloader writes its volume label only when it opens the USB disk or
  installs an update, not at every power-on as the ZT703S's does.

## Wireless Module

The firmware has OpenOSC's Wireless Module menu (MENU > F3 Device > Wireless Module), its wireless SCPI and its file access,
for the same ESP32-C3 or ESP32-S3 SuperMini and the same module image of the OpenOSC release this is built on. Follow
[the wiki page](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module), and measure the supply first as it says.

**Tried with a real module by one user** ([#402](https://github.com/bve/OpenOSC/issues/402#issuecomment-7445468288)): an
ESP32-C3 SuperMini marked `V1601` on a ZOYI ZT-702S (stock firmware 1.03.55 before). Wi-Fi worked as access point and as
station, and Bluetooth LE worked. The four pads beside the battery holder are marked **S D G V**, wired as below.

> [!WARNING]
> **V is not 3.3 V.** That user measured **4.15 V** between V and G with the meter on, probably the battery's voltage (up to
> 4.2 V when full). Do not connect V to the SuperMini's 3.3 V pin: connect it to its **5V** input, which goes through the
> module's regulator, and leave 3.3 V unconnected. Measure your own unit first: this is one meter and one module.

| ESP32-C3 SuperMini | ZT-702S pad | MCU pin | |
| --- | --- | --- | --- |
| GPIO4 | **S** | PA14 (SWCLK) | Instrument to module, and the wake pulse |
| GPIO3 | **D** | PA13 (SWDIO) | Module to instrument |
| GND | **G** | | |
| 5V (input of the module's regulator), **not** 3.3 V | **V** | | 4.15 V measured with the meter on |

On an ESP32-S3 SuperMini (OpenOSC 0.23.19 and later) the link is on **GPIO13** (to S) and **GPIO12** (to D) instead; the
rest is the same. This firmware talks to both alike, but an S3 on a ZT-702S has not been tried yet.

### ESP32-C5 (2.4 and 5 GHz)

An ESP32-C5 board or module sees and joins 5 GHz networks too. Its module images come from the ESP32-C5 target of the
[Wireless Module](https://github.com/bve/OpenOSC/tree/main/src/esp32#esp32-c5) (build them as described there). The link
uses the ESP32-C3's pins: **GPIO4** to S and **GPIO3** to D.

![ESP32-C5 wiring on the ZT-702S: a board with a 5 V input, and a bare module with a low-dropout regulator](images/esp32c5-wiring.svg)

| ESP32-C5 | ZT-702S pad | MCU pin | |
| --- | --- | --- | --- |
| GPIO4 | **S** | PA14 (SWCLK) | Instrument to module, and the wake pulse |
| GPIO3 | **D** | PA13 (SWDIO) | Module to instrument |
| GND | **G** | | |
| a board's 5 V input, or a low-dropout 3.3 V regulator for a bare module | **V** | | about 4.15 V with the meter on |

- **A board with a 5 V input** (such as the ESP32-C5-DevKitC-1, which brings out all its free GPIOs): V to its 5 V pin,
  through its own regulator, as for the C3 SuperMini. Check that the board exposes GPIO3 and GPIO4: the XIAO ESP32-C5's
  edge pins, for one, don't.
- **A bare module** (WROOM-1 style, for example an ESPC5-32 taken off its carrier): V through a low-dropout regulator to
  3V3, a pull-up of 10 to 12 kΩ with 1 µF to ground on EN, and 220 to 470 µF next to the module's 3V3 pin. Flash it over
  USB first (GPIO13 and GPIO14 are USB D− and D+).
- **Not an AMS1117.** Tried: from V it gives only about 2.8 to 3.0 V. The ESP32-C5 needs 3.0 to 3.6 V and draws about
  300 mA peaks when its radio starts, so it reset in a loop, never answered the meter ("No reply") and the meter's screen
  flickered, worse with a higher Wi-Fi TX power and a lower cell. Use an AP2112K-3.3 or ME6211C33 (SOT-23-5, pin 1 VIN, 2
  GND, 3 EN tied to VIN, 5 VOUT). Never connect V straight to 3V3: a full cell's 4.2 V is above the ESP32-C5's 3.6 V.
- **Keep GPIO10 free.** It is the ESP32-C5's Recovery pin: held low at power-up, the module starts ESP Recovery (its
  hotspot for updates) and not the link, and the meter says "No reply". A wire from S landed on GPIO10 by mistake did
  exactly that; GPIO28 is a strapping pin, leave it free too.

Tried by one user on a ZOYI ZT-702S with an ESPC5-32 module (ESP32-C5HF4, 4 MiB in-package flash), first behind an
AMS1117 (see above), with the module images of an ESP32-C5 port of OpenOSC 0.23.10 and this port 0.23.10-702s: the
module's access point, 5 GHz networks in its scan, the link and the wake from the meter.

Tried on a second XE-702S with an ESP32-C3 SuperMini, V to its 5V pin:
- **V is switched.** With the cell in and the meter off, the module gets no power: its red LED is dark. So it does not drain
  the cell while the meter is off. The 4.15 V above is with the meter on, or on USB without a cell, which the meter also
  runs on.
- **The red LED** is the SuperMini's power LED, wired to its 3.3 V: no firmware can switch it off, only removing it or its
  resistor. It costs 1 to 3 mA while the meter is on, against the meter's several hundred.
- **Choose the Wi-Fi mode on the meter.** The meter remembers the mode chosen under Wireless Module and sets it again at
  each start; a network joined or a mode set in the module's web page is kept by the module but not by the meter, so after
  the next start the module is back in the meter's mode (OpenOSC's design, see [the module's README](../../src/esp32/README.md)).
  If the menu already shows Station, choose another mode and then Station again, so that the meter stores it. The meter
  also sets its mode again when the module restarts on its own (a crash or the watchdog).
- **Its name on the network** is `openosc`, reachable as `openosc.local`; the module's web page changes it under
  **Wi-Fi > Device name**.
- **File uploads in the browser** say what went wrong: an upload that stopped arriving (408, retry it), an instrument that
  did not answer (504, check that it is on and connected), busy (503, another file operation is open) or the SPI flash
  (500, or 507 when full).

**Diode tones** (Measurement > Diode tones in the multimeter menu, off by default, OpenOSC 0.23.19 and later): in the diode
test the module's buzzer output sounds a held tone up to 0.100 V, two beeps from 0.101 to 0.449 V and one from 0.450 to
0.900 V. The ZT-702S has no buzzer of its own for this: the multimeter chip drives the built-in one, and the MCU cannot. So it
works as on the ZT703S: the module's **GPIO1** drives the base of the buzzer's driver transistor through a PC817
optocoupler, as [the wiki](https://github.com/bve/OpenOSC/wiki/Mod-ESP32-C3-Wireless-Module#connect-the-built-in-buzzer-on-the-zt703s)
shows. Where that transistor sits on the ZT-702S board has not been traced yet; without the wire the menu row is there and
nothing sounds.

Before that report the link was tried only against a simulated module on the same two pins: 12,800 transactions from
500 kbit/s to 2 Mbit/s without an error, then SCPI, screenshots and file reads.

Without a module the pins are left alone; switching Power on then says "No reply" after a second. The link runs at 2 Mbit/s at
most (the ZT703S: 4). While it is on, the scope's frame rate is about a sixth lower, because the module's buffers take a third of
the display's strip. The flash is read protected, so the add-on's SWD debugger is not offered.

**From the manufacturer's manual:** 9999 counts; 1000 V DC, 750 V AC, 10 A (A socket), 99.99 mA (mA socket, 200 mA at
most), 99.99 MΩ, 9.999 mF. The battery is one 18650 cell. For the scope input the manual names 400 V in one place and 150 V
(DC + AC peak) in its specifications: keep to the lower one. Its longest record is 64K points, ours is 32K because the RAM
also holds OpenOSC's screens.

**Tried with the probe on the generator's own terminal:** 0.5 Hz to 5 MHz, 1 to 99 % duty, auto setup from 37 Hz to 5 MHz,
edge and pulse width triggers, single, roll, FFT, cursors, UART decoding, and the same 3 V square on every range from 0.5 to
10 V per division. Both sides run from one crystal, and no other instrument was at hand: absolute accuracy is not verified.
The stock firmware always gives 1 kHz on that terminal; here it is at
0 V until the output is switched on (F4 on the generator page), where 1 kHz and 50 % are the default.

**Why not 48 MS/s?** The box names this rate, and the ADC (an MS9280 according to a teardown) has data sheets that say 50 MSPS
(V1.2) and 35 MSPS (V1.3). Measured here, four DMA channels read the pins in time at 48 MHz, but the ADC's line is bent by 9
codes of 256. A 1 MHz square compared with the same at 24 MS/s, gave an error of 0.6 codes rms at 34.3 MS/s, 1.2 at
40 and 3.5 (single values 17 off) at 48, after a correction table for each rate. The stock firmware V51 ran at 24 MS/s at
most on every time base it was observed on.

## Build

With Python 3.9 or newer and the Arm GNU toolchain 15 ([xPack](https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases)
15.2.1-1.1, as on GitHub), on the `PATH` or named by `ARM_GCC_BIN`:

```sh
ARM_GCC_BIN=/path/to/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin python boards/zt702s/build.py
```

The result is `build/zt702s/702S-OPENOSC.ZTK`. `pio run -e zt702s_firmware` starts the same script with PlatformIO's GCC 12,
whose code no longer fits part 1 since OpenOSC 0.23.22. `pio run` alone builds the other two devices.

Since 0.23.22 the build keeps only the English texts the code of this device names, links with one LTO partition, and
its faces carry no Cyrillic: the device shows English alone. `startup/libm.c` replaces newlib's pow, sin, cos, sinf and
cosf with smaller ones for the arguments OpenOSC uses (`tests/libm_check.c` compares them on a computer).

| Path | |
| --- | --- |
| `drivers/` | Board, display, USB, disk chip, multimeter link, scope front end; a monitor behind `!` on the serial port |
| `startup/` | Start-up code, the loader for the second and third part, system calls |
| `src/`, `include/` | What replaces OpenOSC's STM32 layer, with its interfaces |
| `exclude.txt` | OpenOSC's files that are not built here |
| `link.ld`, `hot_code.txt` | The three parts of the image; the functions that go into the 128 KB of flash without wait states |
| `fonts/`, `fonts.py`, `pack_fonts.py` | OpenOSC's faces with the English characters alone, run-length coded |

`tests/battery_curve.cpp` checks the battery percent on a computer, with the recorded discharge beside it. Two aids are for the wireless part: `build.py --wire-test` and `--fake-module` build a firmware with the module
simulated. Touch `src/companion_uart.cpp` when you change between them and the normal build.

### Taking over a newer OpenOSC

This runs by itself on GitHub. Twice a day `.github/workflows/zt702s-follow.yml` looks for a new release of
bve/OpenOSC and, if there is one:

1. **Merges it** with `boards/zt702s/follow_merge.py <tag>`. Each conflicting file is sorted out by what it is:
   - the translation tables (`text_id.hpp`, `catalog.cpp`): generated again, so they never stop a merge;
   - a file this device does not build (tests, docs, ZT703S/ZT706S-only sources): OpenOSC's version is taken and named
     in the summary;
   - any other Markdown file outside `boards/`: both texts are kept (`git merge-file --union`);
   - anything else (shared code the ZT-702S builds): the merge is undone and the files are listed for a hand merge.
2. **Adds the port's own texts.** OpenOSC's `locales/` stay exactly as OpenOSC has them; the texts only this port has
   are in `boards/zt702s/locales/<language>.json` and `i18n_overlay.py` puts them in. A text OpenOSC gets itself later
   wins. A language OpenOSC adds gets the English text until someone translates it (the summary says how many).
3. **Checks it against the port as it is**, the baseline: no function this hardware lacks, no other language, the port's
   own changes kept, room left in flash. New 703/706-only code (see below) or new source files stop the run.
4. **Builds** the ZT-702S firmware and the Wireless Module, checks that the 702 guards are still in place and stops if a
   flash part has under 8 KB left.
5. **Publishes** it on `main` and as the pre-release `v<version>-702s`, marked as not yet tried on a device. Its notes
   carry OpenOSC's "What's new" of every release since the port's last one, without other languages, the OpenOSC
   Recovery, ZT703S/ZT706S-only items and what needs a second channel or a clock line (`.github/zt702s-notes.sh`,
   `.github/zt702s-notes.awk`), and this port's own commits since the last release.
6. **Gives every `-702s` release OpenOSC's status** for its version: pre-release, release, or the latest release.

After the checks of step 5 below, edit the release and replace the note. If something fails, the run stops before it
pushes anything and opens an issue with the reason; then do the steps below by hand (`python
boards/zt702s/follow_merge.py <tag>` does the merge part on a computer too). "Run workflow" in the Actions tab starts it
at once; with "Merge and build only" it publishes nothing.

Rules for a hand merge (from v0.23.22 and v0.23.27):
- Resolve conflict by conflict. `git checkout --theirs` takes the whole file and drops the port's other changes in it.
- Where OpenOSC now does what a port change did (the compact text tables of #478, its own F1–F3 menu keys in 0.23.27),
  take OpenOSC's and drop the port's; keep only the 702 guards.
- Keep OpenOSC's lists and their order. Hide what one channel cannot use where the list is read (`count - 1` for a
  last entry, a skip in the loop), not by rewriting the list.
- Put the port's own entries (Update page, battery, continuity and lead notice rows) at the same place in OpenOSC's new
  structure.
- Something new this hardware lacks (a language, Bode, CH2, Math, XY, interleave) stays out behind `OPENOSC_BOARD != 702`.
- Then: `python boards/zt702s/i18n_overlay.py generate`, `sh .github/zt702s-guards.sh` against the list, the build
  (every flash part 8 KB free or more), `pio test -e native`.

Code OpenOSC builds for the ZT703S or ZT706S alone (`#if OPENOSC_BOARD == 703` and the like) and new board capabilities
may suit this device too. `.github/zt702s-guards.txt` lists the spots already checked; the run compares it with
`.github/zt702s-guards.sh` after the merge and stops with the new ones in its summary and in an issue.
Check each against the hardware, enable what fits in `include/openosc/board/zt702s.hpp` or the guard, and add the line to
the list.

### Dev builds

Changes of the port alone between two OpenOSC releases come out as dev builds, each with a number of its own, so that a
device tells which one it runs. Build with `OPENOSC_DEV=dev.<YYYYMMDD>.<n>` set, `<n>` counting the builds of that day:

```sh
OPENOSC_DEV=dev.20261207.1 python boards/zt702s/build.py
```

The version, in Settings > Device > About and in the reply to `*IDN?`, is then `<version>-702s-dev.<YYYYMMDD>.<n>`.
`.github/workflows/zt702s-dev.yml` does it once a day on GitHub when `main` changed the firmware since the tag
`dev-702s` (documentation alone does not count): it builds, adds
`OpenOSC-Firmware-ZT702S-v<version>-702s-dev.<YYYYMMDD>.<n>.ZTK` to the pre-release `dev-702s` with a line in its notes
(the commits, the SHA-256, "not yet tried on a device") and moves the tag. "Run workflow" starts it at once; with "dry
run" it builds and shows the line without publishing. Each build also replaces the files with fixed names that the
online update loads: `OpenOSC-ZT702S.ZTK`, the module's `OpenOSC-Wireless-ESP32-C3.OSM` and `-S3.OSM` of the same version,
and their `-Recovery.bin`. The `-702s` releases carry them as well. After trying a build on a device, say so in its line. Earlier dev
builds stay there. The release `v<version>-702s` stays as it is: the next OpenOSC
release brings the dev builds' changes into its own `-702s` release.

### Release, Pre-release and Dev build

The online update's three channels each read one kind of release here:

| Channel | Reads | Made by |
|---|---|---|
| Release | the release marked Latest | `zt702s-follow.yml`, which gives each `-702s` release OpenOSC's status for its version |
| Pre-release | the newest `v<version>-702s` or `v<version>-702s-dev.<date>.<n>` | `zt702s-follow.yml`: a new OpenOSC release, or by hand from the newest dev build |
| Dev build | `dev-702s` | `zt702s-dev.yml`, once a day or by hand |

Between two OpenOSC releases a dev build that has proved itself becomes the **pre-release**: Actions > "Follow OpenOSC
releases" > Run workflow with **prerelease** ticked. It merges nothing, builds the newest dev build's commit again with
its number (the same version, `<version>-702s-dev.<date>.<n>`) and publishes it with all the update files as the
pre-release `v<version>-702s-dev.<date>.<n>`. When OpenOSC marks its version the latest, the newest release of that
version here becomes the latest, so the Release channel finds the update files there too. Releases up to
`v0.23.20-702s` have no update files: Release and Pre-release work from the first that has them.

Every build ends with `Flash free:` for the three parts of the image. They cannot grow, since the bootloader and the
calibration sit between them; under 4096 bytes in one of them the build warns (on GitHub in the run's summary), as a newer
OpenOSC may then no longer fit. When one part is short, move functions between the parts in `link.ld`: anything in C++
may go to part 2 or 3, since the loader installs them before the constructors and `main` run; keep what runs most in
part 1's zero-wait start (`hot_code.txt`). Room made for later updates so far:

| Since | What | Gained |
|---|---|---|
| 0.23.19 | The 80 px reading digits left out (`DROPPED_FACES` in `build.py`): the reading without statistics and bar graph is drawn at 72 px, as without the bar graph alone | 16.5 KB |
| 0.23.19 | `companion` from part 3 to part 2; `ScreenshotWriter`, `Csv` and `FileCatalog` from part 1 to part 3 | the room shared out: 9.0, 11.0 and 7.8 KB free instead of 5.3, 20.9 and 1.6 KB |
| 0.23.23 | The real FFT of 2048 points in `src/rfft.cpp`, its twiddles from `sinf`/`cosf` as needed, instead of CMSIS-DSP's FFT and its tables (`tests/rfft_check.cpp`: within 3e-7 of the largest bin, CMSIS-DSP 2e-7; about 3 times slower, a few ms per spectrum) | 21.4 KB |
| 0.23.23 | `numeric_32` and `numeric_40` with only the reading's digits and signs (`fonts.py`), as upstream does for 52..64 px; other characters at these sizes come from `ui_24` | 18.8 KB |
| 0.23.23 | `PreferencesJson`, `InstrumentJson` and `GeneratorEditor` from part 3 to part 1, `Sdi12Decoder` from part 1 to part 2 | the room shared out: 18.8, 19.9 and 19.4 KB free instead of 34.0, 22.2 and 1.9 KB |
| 0.23.24 | The frequency response's dead remnants left out: `BODE:*` undefined headers, no Bode soft keys, no `BodeView` in `ApplicationView` | 0.7 KB, 128 B of RAM |
| 0.23.31 | The SMBus decoder's texts left out (`smbus()` in `table_text.cpp` and `smbusPec()` in `csv_stream.cpp` false on the 702, which offers no SMBus) | 1.6 KB |
| 0.23.31 | The DMM logs, sessions and 4-20 mA loop of OpenOSC 0.23.30 from part 1 to part 2 | the room shared out: 8.4, 8.9 and 9.5 KB free instead of -0.4, 17.6 and 9.5 KB |
| 0.23.31 | The 72 px reading digits left out too: the reading without statistics and bar graph is drawn at 64 px | 14.6 KB |
| 0.23.31 | zlib built with `FASTEST` (`build.py`): gzip recordings are compressed at level 1 as screenshots already were, a little larger | 1.3 KB |

```sh
git remote add upstream https://github.com/bve/OpenOSC.git      # once
git fetch upstream && git merge --no-commit upstream/main
```

1. Conflicts are in the few shared files with `#if OPENOSC_BOARD == 702`: keep both sides. `git grep "OPENOSC_BOARD == 702\|OPENOSC_BOARD != 702"` lists them.
2. Build. New files of `src/` are taken by themselves. One that needs the STM32, a second channel or the waveform generator goes
   into `exclude.txt`, and functions the linker then misses get a stand-in in `src/no_waveforms.cpp`.
3. A change to an interface of a file in `exclude.txt` has to be carried over by hand to its counterpart in `src/` and `include/`.
   `git diff <old> <new> -- $(files in exclude.txt)` shows whether there is one.
4. The version comes from OpenOSC's `VERSION` with `-702s` added; `MON_NAME` in `build.py` is the port's own count. Look at
   the sizes it prints: if a part of the flash is full, move functions to another part in
   `link.ld`; if the RAM is full, the linker says so.
5. On the device: the scope and its trigger, all multimeter functions, the analog dial (it needs the most of the display's
   memory: the peak in `SYST:MEM?` should stay 2 KB below the total), saving a file, a restart.
6. Build the other two devices as well: `pio run -e firmware -e zt706s_firmware`.
7. When the build warns that `hot_code.txt` was measured on another version, measure it again (below).

The flash has the factory bootloader in its middle (0x080C0000) and it installs at most 512 KB. Hence the three parts: the
bootloader installs the first, and `startup/loader.c` finds the others behind it in the same file.

### Zero-wait flash

With the 224 KB of RAM this port uses, only the first 128 KB of the flash run without wait states; past them the CPU waits on
every fetch, in all three parts alike. `link.ld` puts there first the interrupt handlers and the trigger's path (the build stops
if they ever lie past it), then what `hot_code.txt` names: the functions that use the most run time for their size, measured by
running the image in an emulator through scope, menu, FFT and multimeter scenes. The rest of the code, about 55 KB of
what `link.ld` lists after them, runs from the slow flash.

`hot_code.version` is the OpenOSC version the profile was measured on, and every build prints how much of its run time lies in
the fast flash. A newer OpenOSC brings code the profile does not know, which then runs slowly: the build warns, and the profile
is measured again. The emulator is not in this repository, since it starts from a dump of the device's own flash. Measured
again on 0.23.19 (it dated from 0.7): the run time in the slow flash fell from 9.6 % to 3.2 % and the scope draws 20-35 % more
frames per second.

## Origin and licences

GPL-3.0 as OpenOSC. The pins, register values and the multimeter's frames were found by analysing the stock firmware and by
measuring on the device; none of its code, pictures or fonts is in here.
They are written up in [HARDWARE.md](HARDWARE.md): the MCU and its flash, display bus, keys, scope front end, multimeter
chip, storage chip, power and charger.

- `drivers/usbcdc.c`, `drivers/bytefifo.*` and the structure of `drivers/lcd.c`: from Jacob Rossel's FNIRSI DSO-510
  firmware, MIT (`drivers/LICENSE-DSO510-MIT.txt`).
- `drivers/font8x16.h`: made from DejaVu Sans Mono Bold (free licence, derived from Bitstream Vera).
- `fonts/`: IBM Plex Sans and Noto Sans Mono, SIL Open Font License; the licence texts lie beside them.
- The container of the update file: OpenOSC's `scripts/bin_to_ztk.py`.
