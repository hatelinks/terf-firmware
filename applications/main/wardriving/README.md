# Wardriving

Optional module, off by default. Turn it on in Momentum Settings > Wi-Fi Modules.
Sub-GHz, BLE and Wi-Fi logging are available from the app menu. Every session
writes a CSV file to `/wardriving` on the SD card.

Wi-Fi scanning turns Wi-Fi on; this board has a Wi-Fi-vs-Bluetooth memory
conflict where BLE controller init can fail while Wi-Fi is running, so run one
mode at a time.

## GPS

Settings > GPS (serial hdr) enables an optional NMEA receiver (RMC and GGA
sentences, 9600 baud) on the serial header: GPIO44 is the module's TX input
(device RX), GPIO43 is the device TX. The CSV always has `latitude` and
`longitude` columns; they hold decimal degrees while a fix is at most five
seconds old and stay empty otherwise, so the log works the same without GPS.
The header shares its UART with the 125 kHz reader, so do not use both at once.

Wi-Fi and BLE results show the vendor/brand first, followed by the full MAC
address, the advertised name/SSID, and signal/channel details. Up/Down selects
another result. Random/local addresses remain visible and are logged.

Copy `sdcard/apps_data/wifi/mac-vendor.txt` to `/apps_data/wifi/mac-vendor.txt`
on the SD card. The table contains IEEE MA-L vendor assignments downloaded from
https://standards-oui.ieee.org/oui/oui.csv. Without the table, MAC addresses still
work and the scanner reports `OUI DB missing` for public addresses.

Public addresses use the OUI table. Locally administered Wi-Fi addresses and
random BLE addresses do not use OUI guesses. Apple/Samsung manufacturer data
in BLE advertisements supplies a company hint even for random addresses.
These hints identify an advertised company, not a verified phone brand/model.
Wi-Fi scanning discovers access points/hotspots, not all nearby client phones.
CSV `vendor` values retain `OUI:` or `Adv:` to distinguish the source.

BLE scan interruptions and startup errors remain visible instead of being
overwritten.

## FindMy tracker settings

BLE wardriving always tags AirTag, Google, and Samsung tracker hits as they are
detected — Apple FindMy mfg `0x004C` type `0x12`; Samsung mfg `0x0075` or
service `0xFD5A`; Google FindMy-Device company `0x00E0` or Fast Pair service
`0xFE2C`. Every BLE device is still logged; tagged hits show the brand in the
scrollable list.

The **Settings** screen (a scrollable `variable_item_list`)
has a single choice:

- **Save map on detect** — Yes/No. When Yes, each tagged hit is appended to
  `/wardriving/findmy_<date>.csv` (timestamp, brand, name, id, rssi,
  best_rssi, channel) in addition to the normal wardriving log.

The choice is stored in `/apps_data/wardriving/findmy.txt`.

The FindMy CSV records the RTC timestamp of
each detection, not coordinates; use the main session log for GPS positions. Real coordinates come from the FindMy cloud
(Apple/Google/Samsung) after the tag is located by nearby phones; that lookup
runs on a PC/phone, not on the device.
