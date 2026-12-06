# TERF firmware

Furi OS firmware for the **LilyGo T-Embed CC1101 Plus** (ESP32-S3, 16 MB flash, 8 MB PSRAM,
CC1101, PN532, nRF24L01, IR, microphone, RGB ring, microSD).

TERF is a fork of [Momentum T-Embed](https://github.com/ElicoftZ/Momuntum_Flipper_For_T_Embed),
which is built on [Sor3nt's Flipper Zero ESP32 port](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port)
and the [Momentum](https://github.com/Next-Flip/Momentum-Firmware) feature set. The goal is a
firmware tuned for this one device, with the Bruce JavaScript API on top of Furi OS.

> Use it only on your own hardware, or with written permission from the owner.

## What is different from the upstream fork

- **One board.** Only the T-Embed CC1101 (Plus). Waveshare C6 and DIY ESP32-S3 support is removed.
- **No jammers.** Sub-GHz, IR and nRF24 jammers are removed from the firmware and the SD package.
  Owning a jammer is illegal in Switzerland. CI fails if jammer strings appear in a build.
- **One firmware on the chip.** No Dual Boot, no OTA. The firmware gets one 8 MB app partition,
  a coredump partition and a large data partition. Updates are flashed over USB.
- **Removed:** Wardriving, SMB browser, Streaming (AirPlay, Chromecast, DLNA), WiFi firmware and
  SD updates.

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
- **esptool:** see [docs/FLASHING.md](docs/FLASHING.md). It also covers the full flash backup
  you should take first, and how to go back to the previous firmware.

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

### Reading a crash dump

```sh
idf.py -B build_t_embed coredump-info -p /dev/cu.usbmodem101
```

Use the `furi_esp32.elf` from the same build as the firmware on the device.

## License

TERF as a whole is distributed under the **GNU Affero General Public License v3.0**
([LICENSE](LICENSE)). It combines GPL-3.0 code from the Flipper Zero firmware, Momentum and the
ESP32 ports ([LICENSES/GPL-3.0.txt](LICENSES/GPL-3.0.txt)) with AGPL-3.0 code ported from Bruce;
GPL-3.0 section 13 allows this combination. Third-party code and its licenses are listed in
[THIRD_PARTY.md](THIRD_PARTY.md) and per directory in [CREDITS.md](CREDITS.md).
