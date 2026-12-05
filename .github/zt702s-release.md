OpenOSC @VERSION@ for the one-channel **ZT-702S** (also sold as the XEAST **XE-702S**). This file is not for the ZT703S or ZT706S: get theirs from [bve/OpenOSC](https://github.com/bve/OpenOSC/releases).

> [!WARNING]
> **Built automatically** from [OpenOSC @TAG@](https://github.com/bve/OpenOSC/releases/tag/@TAG@) and **not yet tried on a device.** Until this note is gone, keep the previous release at hand.
>
> You install this at your own risk. The port was developed and tested on **one** device, an XE-702S that came with stock firmware 1.03.51. Check that your stock firmware file is named `ZOYI-702S-FW-V<n>.ZTK` before you install this on a similar device.

What changed in OpenOSC: see [its release notes](https://github.com/bve/OpenOSC/releases/tag/@TAG@).

## Install

1. Keep a stock firmware file `ZOYI-702S-FW-V<n>.ZTK` at hand for the way back. It is not included here.
2. Switch the device off, hold **F1** and switch it on. It appears as a USB drive named `DISK`.
3. Copy `OpenOSC-Firmware-ZT702S-@TAG@.ZTK` into the folder `firmware` on that drive and **rename it to `ZOYI-702S-FW-V90.ZTK`**. The bootloader deletes files with any other form of name without installing them.
4. Eject the drive and leave the mode with **F2**. Do not switch off until the new firmware has started.

To go back, follow the same steps with the stock file. The port never writes the factory bootloader, settings or calibration.

OpenOSC's storage journal is off on this device: its factory bootloader shows the whole storage chip as its USB disk, so there is no room for it.

Keys, functions and limits are in the [port's README](https://github.com/bve/OpenOSC-ZT702S/blob/@TAG@-702s/boards/zt702s/README.md).

Licence: GPL-3.0. The source is the tag `@TAG@-702s`; build it with `pio run -e zt702s_firmware`.
