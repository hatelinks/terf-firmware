<p align="right"><b>English</b> | <a href="README.uk.md">Українська</a></p>

# TERF firmware

Furi OS firmware for the **LilyGo T-Embed CC1101 Plus**: ESP32-S3, 16 MB flash, 8 MB PSRAM,
CC1101, PN532, nRF24L01, IR, microphone, RGB ring, microSD.

[![Language: English](https://img.shields.io/badge/lang-English-blue)](README.md)
[![Мова: українська](https://img.shields.io/badge/%D0%BC%D0%BE%D0%B2%D0%B0-%D1%83%D0%BA%D1%80%D0%B0%D1%97%D0%BD%D1%81%D1%8C%D0%BA%D0%B0-yellow)](README.uk.md)
[![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-green)](LICENSE)

TERF is a fork of [Momentum T-Embed](https://github.com/ElicoftZ/Momuntum_Flipper_For_T_Embed),
built on [Sor3nt's Flipper Zero ESP32 port](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port)
and the [Momentum](https://github.com/Next-Flip/Momentum-Firmware) feature set. It targets one
device only and is tuned for it.

> Use it only on your own hardware, or with written permission from the owner.

## Status

Early development. Expect breaking changes. Back up the full flash before the first install
(see [docs/FLASHING.md](docs/FLASHING.md)).

## Features

- **Controls built for the wheel.** Interrupt-driven rotary encoder, push, and a back key, with
  gestures such as home, lock and screenshot ([docs/INPUT_T_EMBED.md](docs/INPUT_T_EMBED.md)).
- **Bruce JavaScript API.** Runs Bruce-compatible `.js` scripts next to the Flipper JS runtime.
- **Color UI** on the 320x170 display, with a main menu sized for the wheel, its own TERF mark and color themes (Bruce theme files work too)
  in place of the Flipper mascot.
- **Speed.** A perf probe and a CI perf budget keep frame time and size under control.
- **Radios and interfaces:** Sub-GHz (CC1101), NFC (PN532), nRF24L01, infrared, BLE, Wi-Fi, USB,
  microphone, RGB ring, microSD.

## What is different from the upstream fork

- **One board.** Only the T-Embed CC1101 (Plus). Waveshare C6 and DIY ESP32-S3 are removed.
- **No jammers.** Sub-GHz, IR and nRF24 jammers are removed from the firmware and the SD package.
  CI fails if jammer strings appear in a build.
- **One firmware on the chip.** No Dual Boot, no OTA. Updates are flashed over USB.
- **Removed:** Streaming (AirPlay, Chromecast, DLNA), Wi-Fi firmware and SD updates.
- **Optional Wi-Fi modules, off by default.** Switch them on in Momentum Settings > Wi-Fi Modules:
  - **Scanner:** channel survey, Wi-Fi status and signal history in the Wi-Fi app.
  - **Probe log PCAP:** records probe requests to a `.pcap` file on the SD card.
  - **Wardriving:** logs Wi-Fi networks, BLE and Sub-GHz activity to CSV. An optional NMEA GPS
    receiver on the serial header (GPIO43/44, 9600 baud) adds latitude and longitude; without it
    those columns stay empty.
  - **SMB Browser:** browse and download files from your own SMB shares.

## Flash layout (16 MB)

| Partition | Offset | Size | Purpose |
|---|---|---|---|
| bootloader | `0x0` | 32 KB | second-stage bootloader |
| partition table | `0x8000` | 4 KB | |
| `nvs` | `0x9000` | 24 KB | settings, BT bonds |
| `phy_init` | `0xF000` | 4 KB | RF calibration |
| `factory` | `0x10000` | 8 MB | the firmware |
| `coredump` | `0x810000` | 128 KB | crash dump (ELF) |
| `storage` | `0x830000` | 7.8 MB | internal data |

Source: [`partitions.csv`](partitions.csv).

## Install

- **Browser:** the web flasher on this repository's GitHub Pages site (Chrome or Edge).
- **esptool:** see [docs/FLASHING.md](docs/FLASHING.md). It covers the full flash backup you
  should take first, and how to go back to the previous firmware.

After flashing, extract [`sdcard.zip`](sdcard.zip) to the root of a FAT32 microSD card.

## Build

The firmware builds with **ESP-IDF 5.4.1** only.

```sh
. ~/esp/esp-idf/export.sh
pip install Pillow
./build.sh --build-only            # output in build_t_embed/
./build.sh -p /dev/cu.usbmodem101  # build and flash
```

Every push and pull request is built by GitHub Actions. The artifact contains `furi_esp32.bin`,
`furi_esp32.elf`, `furi_esp32.map`, the bootloader, the partition table, a merged image for
`0x0` and a size report. Tags `vX.Y.Z` publish a GitHub Release and update the web flasher.

To read a crash dump, use the `furi_esp32.elf` from the same build as the firmware on the device:

```sh
idf.py -B build_t_embed coredump-info -p /dev/cu.usbmodem101
```

## Repository layout

| Path | Contents |
|---|---|
| `applications/` | system and main apps |
| `applications_user/` | external apps |
| `components/`, `lib/` | Furi core and libraries |
| `targets/` | board support for the T-Embed CC1101 |
| `main/` | ESP-IDF entry point |
| `sdcard/`, `sdcard.zip` | files for the microSD card |
| `docs/` | flashing, input and design notes |
| `tests/`, `tools/` | host tests and build tooling |
| `web/` | web flasher |

## Legal

Transmitting, jamming or connecting to systems you do not own is illegal in most countries,
and owning a jammer is illegal in Switzerland. Radio, Wi-Fi, BadUSB and NFC emulation features
are for your own devices or with written permission. You are responsible for how you use this
firmware.

## License

TERF as a whole is distributed under the **GNU Affero General Public License v3.0**
([LICENSE](LICENSE)). It combines GPL-3.0 code from the Flipper Zero firmware, Momentum and the
ESP32 ports ([LICENSES/GPL-3.0.txt](LICENSES/GPL-3.0.txt)) with AGPL-3.0 code ported from Bruce;
GPL-3.0 section 13 allows this combination. Third-party code and its licenses are listed in
[THIRD_PARTY.md](THIRD_PARTY.md) and per directory in [CREDITS.md](CREDITS.md).

## Acknowledgements

[Momentum](https://github.com/Next-Flip/Momentum-Firmware),
[Sor3nt](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port),
[Momentum T-Embed](https://github.com/ElicoftZ/Momuntum_Flipper_For_T_Embed),
[Flipper Zero](https://github.com/flipperdevices/flipperzero-firmware) and
[Bruce](https://github.com/pr3y/Bruce).
