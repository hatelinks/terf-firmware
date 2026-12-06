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
