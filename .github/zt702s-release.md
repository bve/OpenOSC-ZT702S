OpenOSC @VERSION@ for the one-channel **ZT-702S** (also sold as the XEAST **XE-702S**). This file is not for the ZT703S or ZT706S: get theirs from [bve/OpenOSC](https://github.com/bve/OpenOSC/releases).

> [!WARNING]
> **Built automatically** from [OpenOSC @TAG@](https://github.com/bve/OpenOSC/releases/tag/@TAG@) and **not yet tried on a device.** Until this note is gone, keep the previous release at hand.
>
> You install this at your own risk. The port was developed and tested on an XE-702S that came with stock firmware 1.03.51; users reported it also starts on ZOYI ZT-702S units with 1.03.55 and 1.03.58. Check that your stock firmware file is named `ZOYI-702S-FW-V<n>.ZTK` before you install this on a similar device.

@CHANGES@

## Install

1. Keep a stock firmware file `ZOYI-702S-FW-V<n>.ZTK` at hand for the way back. The maker offers [ZOYI-702S-FW-V51(3).ZTK](https://www.dropbox.com/s/f971tv34phsw5no/ZOYI-702S-FW-V51%283%29.ZTK?dl=0) (stock 1.03.51, the way back tested with this port; [the maker's page in 2023](http://web.archive.org/web/20230918235506/https://zotektools.com/firmware-update/); SHA-256 `8f6921243d4b94293274a5542b050dc9c2e576c3edc11585745450b53ef22163`) and [ZOYI-702S-FW-V58.ZTK](https://drive.google.com/file/d/1oJkC0Z2enx7rmqYdQQi25L9pnPs8wovW/view) (stock 1.03.58; [the maker's page](http://web.archive.org/web/20260312002537/https://zotektools.com/firmware-update/); SHA-256 `293e1f12aa46f8113e61fa47f2ee6f8b3ec49336b94fdcf84389542609d526b3`).
2. Switch the device off, hold **F1** and switch it on. It appears as a USB drive named `DISK`.
3. **Rename `OpenOSC-Firmware-ZT702S-@FILE@.ZTK` to `ZOYI-702S-FW-V90.ZTK` on the computer first**, then copy it into the folder `firmware` on that drive. The bootloader deletes files with any other form of name without installing them.
4. Eject the drive and leave the mode with **F2**. Do not switch off until the new firmware has started.

**Wireless Module:** a module that already has the online update gets this version offered by the device after its
restart. A new module takes `OpenOSC-Wireless-ESP32-C3-USB.bin` over USB at address 0x0, one with an older OpenOSC first
`-Recovery.bin` and then `OpenOSC-Wireless-ESP32-C3.bin` on its web page (`-S3` for an ESP32-S3): step by step in
[First update](https://github.com/bve/OpenOSC-ZT702S/blob/main/.github/README.md#first-update).

To go back, follow the same steps with the stock file. The port never writes the factory bootloader, settings or calibration.

OpenOSC's storage journal is off on this device: its factory bootloader shows the whole storage chip as its USB disk, so there is no room for it.

Keys, functions and limits are in the [port's README](https://github.com/bve/OpenOSC-ZT702S/blob/@RELEASE@/boards/zt702s/README.md).

Licence: GPL-3.0. The source is the tag `@RELEASE@`; build it with `python boards/zt702s/build.py` and the Arm GNU toolchain 15 (boards/zt702s/README.md, Build).
