# OpenOSC for the ZT-702S

Open-source firmware for the **ZOYI/Zotek ZT-702S**, a one-channel handheld oscilloscope and multimeter. It is also sold as the **XEAST XE-702S**, on which it was developed; as far as known the two are the same device, and it may be sold under other names too. See [Which devices](../boards/zt702s/README.md#openosc-on-the-zt-702s).

This is a port of [OpenOSC](https://github.com/bve/OpenOSC), with the same screens, menus, settings and SCPI commands. The drivers are new, because the ZT-702S has a different microcontroller (AT32F403AVGT7). For the ZT703S and ZT706S, use [bve/OpenOSC](https://github.com/bve/OpenOSC).

| | |
| --- | --- |
| ![Scope: the generator's 1 kHz square](../boards/zt702s/images/scope.png) | ![Multimeter](../boards/zt702s/images/multimeter.png) |
| ![FFT with THD](../boards/zt702s/images/fft.png) | ![Generator](../boards/zt702s/images/generator.png) |

> [!WARNING]
> You install this at your own risk. It was developed on an XE-702S that came with stock firmware 1.03.51; a user reported it also starts on a ZOYI ZT-702S with 1.03.55.

**Added in this port:** labelled menu keys for Measure, Generator, FFT and Device settings, so nothing is hidden behind
a long hold, a battery percent that learns the cell's run time, and a CPU that sleeps when it has nothing to do. See [Added in this port](../boards/zt702s/README.md#added-in-this-port).

- **[Download](https://github.com/bve/OpenOSC-ZT702S/releases)** and **[install, or go back to the stock firmware](../boards/zt702s/README.md#install)**
- [Keys](../boards/zt702s/README.md#keys)
- [What it has and what it has not](../boards/zt702s/README.md#what-it-has-and-what-it-has-not)
- [Wireless Module](../boards/zt702s/README.md#wireless-module)
- [Build](../boards/zt702s/README.md#build): `pio run -e zt702s_firmware`
- [Take over a newer OpenOSC](../boards/zt702s/README.md#taking-over-a-newer-openosc)
- [Hardware](../boards/zt702s/HARDWARE.md): pins, display, keys, front end, multimeter chip, flash map
- [Origin and licences](../boards/zt702s/README.md#origin-and-licences): GPL-3.0

The [OpenOSC wiki](https://github.com/bve/OpenOSC/wiki) explains the instruments and the SCPI commands. It describes the two-channel devices, so not everything there applies here.

The rest of this repository is OpenOSC's own source with its history, so that new versions can be merged. Its README is [here](../README.md).
