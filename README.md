<p align="center">
  <img src="docs/_static/images/logo.svg" alt="PebbleOS" width="320">
</p>

<p align="center">
  <a href="https://github.com/coredevices/PebbleOS/actions/workflows/build-firmware.yml?query=branch%3Amain"><img src="https://github.com/coredevices/PebbleOS/actions/workflows/build-firmware.yml/badge.svg?branch=main"></a>
  <a href="https://pebbleos.readthedocs.io/latest"><img src="https://readthedocs.org/projects/pebbleos/badge/?version=latest&style=flat"></a>
  <a href="https://forum.repebble.com/"><img src="https://img.shields.io/discourse/posts?server=https%3A%2F%2Fforum.repebble.com&label=forum"></a>
</p>

# PebbleOS for [Watchy](https://watchy.sqfmi.com) (EXPERIMENTAL)

> [!WARNING]
> **This is an EXPERIMENTAL branch of PebbleOS with support for
> [Watchy](https://watchy.sqfmi.com) hardware (v3 ESP32-S3).**
>
> It is not optimized for performance yet: **battery life is sub-optimal**,
> and you may run into **occasional bugs and crashes**. Use it at your own
> risk, and expect things to change.

PebbleOS runs on the Watchy as an ESP-IDF application, with the Watchy's
e-paper display, buttons, vibration motor, accelerometer, battery and
Bluetooth LE. This branch also brings a set of watch faces ported to the
Watchy's 200x200 display (see [Watch faces](#watch-faces)).

## Quick start

You need a Watchy v3, a USB-C **data** cable (not a charge-only cable), and
a browser with Web Serial support: Chrome, Edge or Opera on desktop.

### 1. Download the firmware

Download `pebbleos-watchy-v0.1.0.bin` from the
[v0.1.0 release](https://github.com/sqfmi/PebbleOS/releases/tag/v0.1.0).
It is a single image holding the bootloader, partition table, firmware and
resources, to be written at address `0x0`.

### 2. Put the Watchy into bootloader mode

1. Plug the Watchy into your computer over USB.
2. Press and hold the top two buttons (**Back** and **Up**) for more than
   4 seconds.
3. Release the **Back** button first, then the **Up** button.

The watch now shows up as an ESP32-S3 serial port (for example `COMx` on
Windows, `/dev/cu.usbmodem*` on macOS, `/dev/ttyACM*` on Linux). The screen
does not change in bootloader mode.

### 3. Flash with the web esptool

1. Open <https://espressif.github.io/esptool-js/>.
2. Under **Program**, click **Connect** and select the Watchy's serial port
   (it may be listed as *USB JTAG/serial debug unit*).
3. Optional, recommended on first install: click **Erase Flash** and wait
   for it to finish. This removes any previous firmware and its data.
4. Set **Flash Address** to `0x0`. The page's default, `0x1000`, does not
   work on the ESP32-S3.
5. Click **Choose File** and pick `pebbleos-watchy-v0.1.0.bin`.
6. Make sure to check the box **Erase all**
7. Click **Program** and wait for the write to finish.
8. Reset Watchy (instructions below)

### 4. Reset the Watchy

Press and hold **Back** and **Up** for more than 4 seconds, then release
the **Up** button first. The watch restarts into PebbleOS; the first boot
takes a few seconds before the screen refreshes.

If the serial port does not show up, enter bootloader mode again, and try
another cable or USB port.

To go back to the stock Watchy firmware, put the watch into bootloader mode
and upload it again from the Arduino IDE, as the
[Watchy documentation](https://watchy.sqfmi.com/docs/getting-started)
describes.

## Watch faces

These faces are ported from Pebble watch faces by their authors, and are
built into the firmware for the Watchy:

| Face | Author | Original |
| --- | --- | --- |
| BRUTAL | irek | <https://git.benstokman.me/benjistokman/brutal> |
| Casio AE-20W | PanicMan | <https://github.com/PanicMan/Pebble-Casio-AE-20W> |
| Comic Weather HR | chocholom | <https://github.com/chocholom/pebble_commics_weather_watchface> |
| FireWatch Dynamic | Satvik Maurya | <https://github.com/satvikmaurya/FireWatchDynamic> |
| Pebble Mesh | peerdavid and koichirose | <https://github.com/peerdavid/pebble-mesh> |
| Runtime | Andrew Klitbo (Null Syntax) | <https://github.com/AKlitbo/pebble-watchfaces> |
| Time Traveler (world clock app) | Dan Tilden (freakified) | <https://github.com/freakified/time-traveler> |

Each port keeps the license of its original; see the headers of the files
under [pebble/apps/watch](pebble/apps/watch).

The display driver builds on the fast SSD1681 driver of
[InkBoy](https://github.com/kuslota/InkBoy) (MIT).

## Building from source

The Watchy firmware is the ESP-IDF project in
[boards/watchy/idf](boards/watchy/idf), which builds PebbleOS with its own
build system and links it in. With [ESP-IDF](https://docs.espressif.com/projects/esp-idf/)
v6.0 set up, and the PebbleOS Python environment in `.venv` (see the
[PebbleOS quickstart](https://pebbleos.readthedocs.io/latest/getting_started/index.html)):

```sh
cd boards/watchy/idf
idf.py -D PBL_CMAKE_ARGS=-DCONFIG_RELEASE=y build flash
```

To make a single image to flash at `0x0`, like the release's:

```sh
cd build
esptool.py --chip esp32s3 merge_bin -o pebbleos-watchy.bin @flash_args
```

---

The rest of this README is the upstream PebbleOS one.

## PebbleOS Resources

Here's a quick summary of resources to help you find your way around:

### PebbleOS Getting Started

- 📖 [Documentation](https://pebbleos.readthedocs.io/latest)
- 🚀 [Quickstart](https://pebbleos.readthedocs.io/latest/getting_started/index.html)

### PebbleOS Code and Development

- ⌚ [Source Code Repository](https://github.com/coredevices/PebbleOS)
- 🐛 [Issue Tracker](https://github.com/coredevices/PebbleOS/issues)
- 🤝 [Contribution Guide](CONTRIBUTING.md)

### PebbleOS Community and Support

- 💬 [Discord](https://discordapp.com/invite/aRUAYFN)
- 👥 [Discussions](https://github.com/coredevices/PebbleOS/discussions)
