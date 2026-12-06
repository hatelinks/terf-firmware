# Third-party code

TERF is distributed under the GNU Affero General Public License v3.0 ([LICENSE](LICENSE)).
Most of the code comes from the projects below. Each keeps its own copyright and license;
license files stay next to the code they cover. [CREDITS.md](CREDITS.md) lists the origin of
every directory inherited from the upstream fork.

## Firmware base

| Project | Used for | License |
|---|---|---|
| [Flipper Zero firmware](https://github.com/flipperdevices/flipperzero-firmware) | Furi OS, services, apps, libraries | GPL-3.0 |
| [Momentum Firmware](https://github.com/Next-Flip/Momentum-Firmware) | Momentum settings, menu styles, Control Center | GPL-3.0 |
| [Sor3nt / Flipper-Zero-ESP32-Port](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port) | ESP-IDF HAL, WiFi suite, nRF24, U2F, most ESP32 apps | GPL-3.0 |
| [ElicoftZ / Momentum T-Embed](https://github.com/ElicoftZ/Momuntum_Flipper_For_T_Embed) | T-Embed board support, Bruce JS app, tools | GPL-3.0 |
| [Bruce](https://github.com/pr3y/Bruce) | JavaScript API and modules ported into this firmware | AGPL-3.0 |

GPL-3.0 text: [LICENSES/GPL-3.0.txt](LICENSES/GPL-3.0.txt). GPL-3.0 section 13 allows
combining GPL-3.0 code with AGPL-3.0 code; the combined work is under AGPL-3.0.

Every file ported from Bruce keeps its original copyright header and gets a line naming the
source file and commit it came from.

## Derived from Bruce

Source: [pr3y/Bruce](https://github.com/pr3y/Bruce), AGPL-3.0, commit
`2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`. The code below was written for Furi in C; it
follows the behavior, file formats or sequences of the Bruce files named here and contains
no copied source lines. Authors are taken from the Bruce file headers and commit history.

| File here | Based on | Authors |
|---|---|---|
| `components/furi_hal/pn532_link.c` (reset, wake-up, retry order) | `src/modules/rfid/PN532.cpp` and the Adafruit_PN532 library (BSD-3-Clause) | Rennan Cockles, Dawi, Pirata, lshaf, R3Ck (Bruce); Adafruit Industries |
| `applications_user/wire_tools/` (I2C scan, SPI probe, UART terminal, logic monitor) | `src/modules/wire/i2c_bus.cpp`, `spi_bus.cpp`, `uart_terminal.cpp`, `logic_analyzer.cpp` | pr3y, Pirata |
| `lib/subghz/bruce_sub_compat*.c` (header and preset names of Bruce .sub files) | `src/modules/rf/save.cpp`, `rf_send.cpp`, `protocols/rf_presets.cpp` | Pirata, DevEclipse, R3Ck, Pablo Ortiz Lopez, vd, salik khan, pr3y |
| `components/toolbox/bruce_paths.h` (SD folder names) | folder names used across `src/modules/` | pr3y and contributors |

## Libraries linked into the firmware

| Library | Path | License |
|---|---|---|
| ESP-IDF 5.4.1 | build dependency | Apache-2.0 |
| TinyUSB, esp_tinyusb, led_strip | ESP-IDF component registry | MIT / Apache-2.0 |
| MicroQuickJS (Fabrice Bellard) | `lib/mquickjs` | MIT |
| mJS (Cesanta) | `lib/mjs` | GPL-2.0 (dual licensed, see `lib/mjs/mjs_license.h`) |
| u8g2 | `components/u8g2` | BSD-2-Clause |
| nanopb | `components/nanopb` | Zlib |
| heatshrink | `components/heatshrink` | ISC |
| M\*LIB | `components/mlib` | BSD-2-Clause |
| Hotspot Arcade runtime | `components/hotspot_arcade_service` | MIT |
| Whisper Pair | `applications/main/ble_spam/whisper_pair` | Apache-2.0 |
| ESP32 Marauder parts | `applications/main/ble_spam` | MIT |
| Sub-GHz Remote | `applications/main/subghz_remote` | MIT |

## Apps shipped as separate .fap files (SD card package)

These are separate programs loaded from the SD card, not linked into the firmware image.

| App | License |
|---|---|
| Doom (doomgeneric) | GPL-2.0 |
| Wolfenstein 3D (wolf4sdl) | GPL-2.0 for the engine; game data under the id Software limited use license |
| TOTP authenticator (includes wolfSSL) | GPL-3.0; wolfSSL GPL-2.0 |
| Tamagotchi P1 (tamalib) | GPL-2.0 |
| Flipper XRemote, ProtoPirate, TagTinker, WMBuster | GPL-3.0 |
| Blackjack, Hotspot Arcade assets | MIT |

## Known license questions

- mJS is GPL-2.0 and is linked into the same image as GPL-3.0 code. This is inherited from the
  Flipper Zero firmware. Review before relying on it for distribution.
- The Wolfenstein 3D game data is not free software. It ships only in the SD package.
