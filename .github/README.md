# OpenOSC for the ZT-702S / XE-702S

Open firmware for the one-channel **ZOYI ZT-702S** handheld oscilloscope and multimeter, also sold as the **XEAST XE-702S**, the **BSIDE ZT702S**, and the **ANENG AOS02**.
It is [OpenOSC](https://github.com/bve/OpenOSC) (made for the ZT703S and ZT706S) with new drivers for this device's
AT32F403A: the same screens, menus, settings and SCPI commands. Not affiliated with or endorsed by the manufacturer.

**[Download the latest release](https://github.com/bve/OpenOSC-ZT702S/releases)** ·
[Install](../boards/zt702s/README.md#install) · [First update](#first-update) · [Keys](../boards/zt702s/README.md#keys) ·
[Everything it can do](../boards/zt702s/README.md#what-it-has-and-what-it-has-not) · [Hardware](../boards/zt702s/HARDWARE.md) ·
[Issues](https://github.com/bve/OpenOSC-ZT702S/issues)

> [!IMPORTANT]
> **Issues here only for what is specific to the ZT-702S / XE-702S:** its hardware and drivers, its multimeter chip,
> the Wireless Module's wiring on this device, and this port's own changes. Bugs and wishes about **OpenOSC itself** -
> screens, menus, measurements, decoders, SCPI, and the Wireless Module's firmware and web page - belong in
> **[bve/OpenOSC](https://github.com/bve/OpenOSC/issues)**. This port takes over OpenOSC as it is with every release, so a
> fix there reaches the ZT-702S too, and changes made here that help OpenOSC go back to it as pull requests. Not sure?
> Check whether a ZT703S/ZT706S does the same, or open it here and it will be moved.

| | |
| --- | --- |
| ![Scope: the generator's 1 kHz square](../boards/zt702s/images/scope.png) | ![Multimeter](../boards/zt702s/images/multimeter.png) |
| ![FFT with THD](../boards/zt702s/images/fft.png) | ![Generator](../boards/zt702s/images/generator.png) |

## What the device can do with it

- **Oscilloscope:** 20 mV to 10 V per division, up to 34.3 MS/s, records up to 32K points, Roll, every OpenOSC trigger
  that needs one channel, FFT with THD, persistence, density and phosphor traces, history, cursors, reference trace and
  measurements.
- **Equivalent time:** a repetitive signal at 240 MS/s (4.17 ns a point) at 500 ns/div and faster.
- **Decoders:** UART, RS-232, RS-485, LIN, CAN, DMX512, 1-Wire, Modbus, WS2812, infrared (NEC, RC-5, RC-6),
  MAVLink, SBUS, CRSF, DShot, DCF77 and SDI-12, with CSV export. Decoders that need a clock line or a second channel are not possible.
- **Multimeter:** the functions of the stock firmware, with OpenOSC's statistics, trend chart, hold modes, charge counter,
  4-20 mA current loop, CSV logs and sessions (viewed and deleted on the device), dBm, high-voltage warning, diode tones
  (with the Wireless Module) and readings sent as text over the generator terminal.
- **Generator:** a square wave from 0.1 Hz to 5 MHz with adjustable duty on the probe compensation terminal.
- **USB:** a serial port with OpenOSC's SCPI commands, and the drive with recorded files and screenshots.
- **Wireless Module (optional):** an ESP32-C3 or ESP32-S3 SuperMini on four pads adds Wi-Fi, Bluetooth LE, SCPI over the
  network, file access in the browser and diode tones. It shows up on the router as `openosc` (`openosc.local`, a name
  of your own under Wi-Fi > Device name) and returns to its Wi-Fi mode after a restart of its own.
  [Wiring and notes](../boards/zt702s/README.md#wireless-module).
- **Online update (experimental, with the Wireless Module):** Settings > Device > Update checks for a new release or dev build,
  downloads it and installs it without a computer or the bootloader's F2, then updates the module too; also from the
  module's web page. [How it works](#online-update).

Not possible with this hardware: a second channel (and with it X-Y and Math), sine or arbitrary waveforms, and frequency
response. The firmware is in English only.

## First update

Once by hand; from then on Settings > Device > Update does it online. Every file below is in the newest
[release, pre-release or dev build](https://github.com/bve/OpenOSC-ZT702S/releases) (the module's `.bin` files from
`v0.23.20-702s-dev.20261212.4` on; take no module files from older builds). Use `-S3` instead of `-C3` for an ESP32-S3 module.

**1. The device**, from the stock firmware, from `v0.23.20-702s` or older, or from the dev builds `dev.20261211.1` to `.4`:

1. Keep a stock firmware file `ZOYI-702S-FW-V<n>.ZTK` for the way back, and download `OpenOSC-Firmware-ZT702S-<version>.ZTK`.
2. Switch the device off, hold **F1** and switch it on: it shows up as the USB drive `DISK`.
3. **Rename the file to `ZOYI-702S-FW-V90.ZTK` on the computer first**, then copy it into the folder `firmware` (the bootloader deletes a file with any other name at once, unread).
4. Eject the drive and press **F2**. Do not switch off until OpenOSC has started.
5. On a device other than the XE-702S (ZOYI ZT-702S, ANENG AOS02): ground the probe tip on its clip. If the trace is not on
   the zero marker, run **Settings > Calibration > Hardware zero (PWM)** ([why](../boards/zt702s/README.md)).

**2. The Wireless Module**, by what it runs now:

| The module runs | File | How |
| --- | --- | --- |
| Nothing yet, or another firmware | `OpenOSC-Wireless-ESP32-C3-USB.bin`, the whole image | Take it off the device and connect its USB to a computer; hold **BOOT**, press **RESET**. Flash the file at address **0x0**: in Chrome or Edge with [ESP Tool](https://espressif.github.io/esptool-js/) (Connect, Flash Address `0x0`, Program), or `esptool.py --chip esp32c3 write_flash 0x0 OpenOSC-Wireless-ESP32-C3-USB.bin`. Its settings start fresh: Wi-Fi access point `OpenOSC-xxxxxx`, password `12345678`. |
| OpenOSC from before the online update (its page asks to update Recovery) | `OpenOSC-Wireless-ESP32-C3-Recovery.bin`, then `OpenOSC-Wireless-ESP32-C3.bin` | On the module's web page, section **ESP32-C3 Files** (picture below): **Update Recovery** with the first, then **Update module app** with the second. Its settings stay. |
| OpenOSC with the online update | none | Nothing to do: after the device's update it offers **WIRELESS MODULE UPDATE?**. |

| The module's web page, **ESP32-C3 Files**: its files by hand | Then **Update**: the online update from here on |
| --- | --- |
| ![ESP32-C3 Files: Update module app and Update Recovery](../boards/zt702s/images/update-web-files.png) | ![Update: channel, versions, Check for updates](../boards/zt702s/images/update-web.png) |

**3. From then on** the device and the module update online: on the device (Settings > Device > Update) or on the
module's web page, as in [Online update](#online-update).

Wiring and the module's first setup: [Wireless Module](../boards/zt702s/README.md#wireless-module).

## Online update

> [!WARNING]
> **Experimental.** The online update is new and tried on one device only; own links above all can still fail. The web
> page's buttons work from the module of `v0.23.20-702s-dev.20261212.4` on: with an older module, update from the device
> once. Keep a USB cable and the [install from a file](../boards/zt702s/README.md#install)
> at hand, and report what goes wrong in the [issues](https://github.com/bve/OpenOSC-ZT702S/issues).

With the [Wireless Module](../boards/zt702s/README.md#wireless-module) on a Wi-Fi with internet, the device and the
module update themselves, without a computer or the bootloader's F2:

1. Settings > Device > **Update** > **Check for updates**. The page shows the installed and the online versions.
2. Another version is found: **Download**. The device loads it and asks **INSTALL UPDATE?**: **Install**. It installs
   itself and restarts in about a minute.
3. After the restart it offers **WIRELESS MODULE UPDATE?**: **Install**. The module updates in about 2 minutes and
   comes back on the same Wi-Fi.
4. The same from the browser: the module's web page, section **Update**: pick the channel, **Check for updates**
   (a newer version shows in green with *(new)*), then **Update** in the device's row. An older version (going back)
   is asked about in the browser first. The status under *Versions* counts the download up; the device shows nothing
   until it installs and restarts on its own, then the module follows. Reload the page (Ctrl+F5) after the module's
   update.

| Settings > Device > Update | Install after the download |
| --- | --- |
| ![Settings > Device > Update](../boards/zt702s/images/update-settings.png) | ![INSTALL UPDATE?](../boards/zt702s/images/update-install.png) |
| **Module update after the restart** | **The module's web page: a newer version found** |
| ![WIRELESS MODULE UPDATE?](../boards/zt702s/images/update-module.png) | ![Update on the module's web page](../boards/zt702s/images/update-web.png) |
| **The web page during the device's download** | |
| ![Downloading the device update 48 %](../boards/zt702s/images/update-web-progress.png) | |

**Update channel** (on the same page): **Dev build** loads the newest [dev build](https://github.com/bve/OpenOSC-ZT702S/releases/tag/dev-702s);
**Release** the latest `-702s` release, from the first release that has the update files; **Pre-release** the newest
`-702s` release, pre-releases included (also from the first with the update files); **Own links** two `https://`
links, set on the module's page or typed on the device (their rows show with this channel only), and the device always asks first. Changing the channel shows its version at once; an older one (going back) is
marked and asked about first. On battery under 20 % no update starts. A module set up with an older image
needs its Recovery updated once; its web page says so. Details, and updating from a file:
[Update over Wi-Fi](../boards/zt702s/README.md#install).

## PC programs

| Program | Runs on | ZT-702S support |
| --- | --- | --- |
| [zoyi_gui](https://github.com/fletto2/zoyi_gui) | Windows, Linux, macOS | From [release 0.1.17](https://github.com/fletto2/zoyi_gui/releases) on. |
| [OpenOSC Panel](https://github.com/Fyfar/openosc-panel) | Chrome or Edge (Web Serial), nothing to install | From [release 0.40.0](https://github.com/Fyfar/openosc-panel/releases) on. [Open in the browser](https://fyfar.github.io/openosc-panel/). |

Both keep one layout for every model on purpose: what the ZT-702S does not have (CH2, X-Y, Math, Bode,
the generator's other shapes) stays on screen greyed out, and its tooltip says why. zoyi_gui does the same from its
release 0.1.19 on ([fletto2/zoyi_gui#22](https://github.com/fletto2/zoyi_gui/pull/22)).

## Versions

Three kinds, as the online update's channels:

- **Release**: the release marked Latest, `v<OpenOSC version>-702s`, as OpenOSC marks its own.
- **Pre-release**: the newest `v<OpenOSC version>-702s`, or a dev build published as a pre-release
  (`v<version>-702s-dev.<date>.<n>`) when it has proved itself between two OpenOSC releases.
- **[Dev build](https://github.com/bve/OpenOSC-ZT702S/releases/tag/dev-702s)**: every change of the port, each with its own number.

## Source

This repository is OpenOSC's history with the port in [`boards/zt702s`](../boards/zt702s) and small, guarded changes in the
shared code, so that OpenOSC's new features and fixes merge as they are. Changes that help OpenOSC itself go back to it as
pull requests. The [root README](../README.md) is OpenOSC's own and describes the ZT703S/ZT706S.

Licence: GPL-3.0, as OpenOSC.
