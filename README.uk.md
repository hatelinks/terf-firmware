<p align="right"><a href="README.md">English</a> | <b>Українська</b></p>

# Прошивка TERF

Прошивка Furi OS для **LilyGo T-Embed CC1101 Plus**: ESP32-S3, 16 МБ флешу, 8 МБ PSRAM,
CC1101, PN532, nRF24L01, ІЧ, мікрофон, RGB-кільце, microSD.

[![Language: English](https://img.shields.io/badge/lang-English-blue)](README.md)
[![Мова: українська](https://img.shields.io/badge/%D0%BC%D0%BE%D0%B2%D0%B0-%D1%83%D0%BA%D1%80%D0%B0%D1%97%D0%BD%D1%81%D1%8C%D0%BA%D0%B0-yellow)](README.uk.md)
[![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-green)](LICENSE)

TERF є форком [Momentum T-Embed](https://github.com/ElicoftZ/Momuntum_Flipper_For_T_Embed),
який збудовано на [порті Flipper Zero для ESP32 від Sor3nt](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port)
і наборі можливостей [Momentum](https://github.com/Next-Flip/Momentum-Firmware). Прошивка
розрахована лише на один пристрій і налаштована саме під нього.

> Використовуйте її тільки на власному обладнанні або з письмового дозволу власника.

## Стан проєкту

Рання розробка. Можливі несумісні зміни. Перед першим встановленням зробіть повну резервну
копію флешу (див. [docs/FLASHING.md](docs/FLASHING.md)).

## Можливості

- **Керування під колесо.** Енкодер на перериваннях, натискання та клавіша «назад», жести
  (домівка, блокування, знімок екрана): [docs/INPUT_T_EMBED.md](docs/INPUT_T_EMBED.md).
- **JavaScript API Bruce.** Запускає сумісні з Bruce скрипти `.js` поруч із середовищем JS
  від Flipper.
- **Кольоровий інтерфейс** на дисплеї 320x170: головне меню під колесо, власний знак TERF і колірні теми (теми Bruce теж підходять)
  замість талісмана Flipper.
- **Швидкість.** Перевірка продуктивності та бюджет у CI тримають під контролем час кадру
  і розмір прошивки.
- **Радіо та інтерфейси:** Sub-GHz (CC1101), NFC (PN532), nRF24L01, інфрачервоний порт, BLE,
  Wi-Fi, USB, мікрофон, RGB-кільце, microSD.

## Відмінності від вихідного форку

- **Одна плата.** Лише T-Embed CC1101 (Plus). Підтримку Waveshare C6 і DIY ESP32-S3 прибрано.
- **Без глушилок.** Глушилки Sub-GHz, ІЧ і nRF24 прибрано з прошивки та пакета для SD-карти.
  CI завершується помилкою, якщо в збірці з'являються рядки глушилок.
- **Одна прошивка на чипі.** Без Dual Boot і OTA. Оновлення прошивається через USB.
- **Прибрано:** Streaming (AirPlay, Chromecast, DLNA), оновлення прошивки через Wi-Fi та з SD-карти.
- **Необов'язкові Wi-Fi модулі, типово вимкнені.** Вмикаються в Momentum Settings > Wi-Fi Modules:
  сканер, запис probe-запитів у PCAP, Wardriving (опційно з GPS NMEA на послідовному роз'ємі
  GPIO43/44, 9600 бод) та SMB-оглядач для власних мережевих ресурсів.

## Розмітка флешу (16 МБ)

| Розділ | Зсув | Розмір | Призначення |
|---|---|---|---|
| bootloader | `0x0` | 32 КБ | завантажувач другого рівня |
| partition table | `0x8000` | 4 КБ | |
| `nvs` | `0x9000` | 24 КБ | налаштування, ключі BT |
| `phy_init` | `0xF000` | 4 КБ | калібрування радіо |
| `factory` | `0x10000` | 8 МБ | прошивка |
| `coredump` | `0x810000` | 128 КБ | дамп збою (ELF) |
| `storage` | `0x830000` | 7,8 МБ | внутрішні дані |

Джерело: [`partitions.csv`](partitions.csv).

## Встановлення

- **Браузер:** веб-прошивальник на сторінці GitHub Pages цього репозиторію (Chrome або Edge).
- **esptool:** див. [docs/FLASHING.md](docs/FLASHING.md). Там описано повну резервну копію
  флешу, яку слід зробити першою, і повернення до попередньої прошивки.

Після прошивання розпакуйте [`sdcard.zip`](sdcard.zip) у корінь microSD-карти з FAT32.

## Збирання

Прошивка збирається лише в **ESP-IDF 5.4.1**.

```sh
. ~/esp/esp-idf/export.sh
pip install Pillow
./build.sh --build-only            # результат у build_t_embed/
./build.sh -p /dev/cu.usbmodem101  # збирання і прошивання
```

Кожен push і pull request збирається в GitHub Actions. Артефакт містить `furi_esp32.bin`,
`furi_esp32.elf`, `furi_esp32.map`, завантажувач, таблицю розділів, об'єднаний образ для
адреси `0x0` і звіт про розмір. Теги `vX.Y.Z` публікують реліз на GitHub і оновлюють
веб-прошивальник.

Щоб прочитати дамп збою, використовуйте `furi_esp32.elf` з тієї самої збірки, що й прошивка
на пристрої:

```sh
idf.py -B build_t_embed coredump-info -p /dev/cu.usbmodem101
```

## Структура репозиторію

| Шлях | Вміст |
|---|---|
| `applications/` | системні та основні застосунки |
| `applications_user/` | зовнішні застосунки |
| `components/`, `lib/` | ядро Furi та бібліотеки |
| `targets/` | підтримка плати T-Embed CC1101 |
| `main/` | точка входу ESP-IDF |
| `sdcard/`, `sdcard.zip` | файли для microSD-карти |
| `docs/` | нотатки про прошивання, керування, дизайн |
| `tests/`, `tools/` | тести на хості та інструменти збирання |
| `web/` | веб-прошивальник |

## Правові застереження

Передавати сигнал, глушити або підключатися до систем, які вам не належать, незаконно в
більшості країн, а володіння глушилкою заборонене в Швейцарії. Функції радіо, Wi-Fi, BadUSB
та емуляції NFC призначені для ваших власних пристроїв або для використання з письмового
дозволу. Відповідальність за використання прошивки несете ви.

## Ліцензія

TERF загалом поширюється за ліцензією **GNU Affero General Public License v3.0**
([LICENSE](LICENSE)). Вона поєднує код під GPL-3.0 із прошивки Flipper Zero, Momentum та
портів для ESP32 ([LICENSES/GPL-3.0.txt](LICENSES/GPL-3.0.txt)) з кодом під AGPL-3.0,
портованим із Bruce; розділ 13 GPL-3.0 дозволяє таке поєднання. Сторонній код і його ліцензії
перелічено в [THIRD_PARTY.md](THIRD_PARTY.md) і для кожного каталогу в [CREDITS.md](CREDITS.md).

## Подяки

[Momentum](https://github.com/Next-Flip/Momentum-Firmware),
[Sor3nt](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port),
[Momentum T-Embed](https://github.com/ElicoftZ/Momuntum_Flipper_For_T_Embed),
[Flipper Zero](https://github.com/flipperdevices/flipperzero-firmware) і
[Bruce](https://github.com/pr3y/Bruce).
