# Bruce modules: NFC, Wire Tools, SD folders

## PN532 bring-up

`components/furi_hal/pn532_link.c` runs the start-up sequence for the onboard PN532 (I2C 0x24,
RST IO45, IRQ IO17):

1. pulse RST low for 20 ms and release it,
2. wait for the chip to boot,
3. wait until the I2C address is acknowledged,
4. ask for the firmware version.

A failed attempt frees the I2C bus (up to nine clock pulses and a STOP) and retries with longer
waits, four attempts at most. If bring-up still fails at boot, `furi_hal_nfc_acquire()` repeats it
the next time the NFC app starts, at most once every two seconds, so the reader no longer stays dead
until the next reboot. The boot log says how it went:

```
PN532 IC=0x32 FW=1.6 Support=0x07 (attempt 1)
PN532 not found after 4 attempts: no ACK at 0x24 (power, wiring or stuck bus)
```

## Wire Tools

App `Wire Tools` (Tools category). Wheel = Up/Down, press = OK, Back + wheel = Left/Right.

| Tool | What it does |
|---|---|
| I2C scan | Scans 0x08 to 0x77 on the board bus (IO8 SDA, IO18 SCL) or on the serial header pins in either order (IO43 SDA + IO44 SCL, or IO44 SDA + IO43 SCL). Hold OK to rescan, OK on a device to read 16 registers, Up/Down to page. |
| SPI chip probe | Reads CC1101 PARTNUM and VERSION and the nRF24 SETUP_AW and STATUS over the shared bus, under the bus lock. Read only. |
| UART terminal | RX IO44, TX IO43. Left/Right changes the baud rate, OK sends a typed line, hold OK switches text and hex, Up clears. |
| Logic monitor | Counts edges and shows level and frequency on IO44/IO43, IO8/IO18 or IO1 (IR receiver). OK pauses. |

The serial header pins are shared with the nRF24 CE and CSN lines. Close the tool before using the
nRF24 app.

## Bruce files on SD

The Infrared and Sub-GHz apps have an entry for the Bruce folders next to their own:

| Folder | Content | Where to open it |
|---|---|---|
| `/BruceIR` | `.ir` remotes and signals | Infrared > Bruce Remotes |
| `/BruceRF` | `.sub` signals | Sub-GHz > Saved (Bruce) |
| `/BruceRFID` | RFID and NFC dumps | reserved, no reader yet |

`.ir` files use the same text format as Flipper, so remote files and Flipper-IRDB folders load
unchanged. Raw files with up to 1024 timings are supported, which covers the 144-bit Mitsubishi
frames.

Bruce writes `.sub` files with the header `Filetype: Bruce SubGhz File`, sometimes `Version 1`
without a colon, and preset names without the `FuriHalSubGhzPreset` prefix. When such a file is
opened, its header lines are rewritten to the Flipper form once. Bruce still reads the converted file.
