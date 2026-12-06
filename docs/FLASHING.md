# Flashing TERF

Covers the first install on a T-Embed CC1101 (Plus) that runs another firmware (for example
Bruce), and how to go back.

## What you need

- USB-C data cable.
- `esptool` 4.8 or newer: `pip install esptool` (or `brew install esptool` on macOS). Older
  installs name the command `esptool.py`.
- The serial port of the board: `/dev/cu.usbmodem*` on macOS, `/dev/ttyACM*` on Linux,
  `COMx` on Windows. Below it is written as `PORT`.

### Download mode

If esptool cannot connect, put the chip into the ROM bootloader:

1. Hold the wheel button (it is the BOOT pin).
2. Press and release RST.
3. Release the wheel.

The screen stays dark in download mode. Press RST after flashing to start the firmware.

## 1. Back up everything first

### Full flash dump (16 MB)

```sh
esptool --chip esp32s3 --port PORT --baud 921600 read_flash 0 0x1000000 backup-16mb.bin
```

This takes a few minutes. Check that the dump is complete and readable:

```sh
ls -l backup-16mb.bin            # must be exactly 16777216 bytes
esptool --chip esp32s3 --port PORT --baud 921600 verify_flash 0 backup-16mb.bin
```

`verify_flash` must report that the digest matches. Keep the file and its SHA-256 sum
(`shasum -a 256 backup-16mb.bin`) in two places.

### SD card

Copy the whole card to a computer. TERF expects its own files on the card
([`sdcard.zip`](../sdcard.zip)), so start with a fresh FAT32 card or a separate folder.

## 2. Install TERF

### Option A: browser

Open the web flasher on the GitHub Pages site of this repository in Chrome or Edge,
click **Connect**, choose the port, then **Install**. Allow it to erase the flash on the
first install.

### Option B: esptool, merged image

Download `terf-firmware-X.Y.Z-merged.bin` from the latest release (or from a CI artifact).

```sh
esptool --chip esp32s3 --port PORT erase_flash
esptool --chip esp32s3 --port PORT --baud 921600 write_flash 0x0 terf-firmware-X.Y.Z-merged.bin
```

### Option C: esptool, separate files

From the CI artifact or release zip:

```sh
esptool --chip esp32s3 --port PORT --baud 921600 write_flash \
  --flash_mode dio --flash_freq 80m --flash_size 16MB \
  0x0 bootloader/bootloader.bin \
  0x8000 partition_table/partition-table.bin \
  0x10000 furi_esp32.bin
```

`flash_linux.sh` and `flash_windows.bat` in the package do the same.

Then extract `sdcard.zip` to the root of the FAT32 card and insert it.

## 3. Go back to the previous firmware

Write the full dump back. It restores bootloader, partition table, firmware and all settings
exactly as they were.

```sh
esptool --chip esp32s3 --port PORT erase_flash
esptool --chip esp32s3 --port PORT --baud 921600 write_flash 0x0 backup-16mb.bin
```

Press RST, then put the original SD card contents back.

## Crash dumps

After a crash the firmware stores a dump in the `coredump` partition. Read it with the
`furi_esp32.elf` of the exact same build:

```sh
idf.py -B build_t_embed coredump-info -p PORT
# or without a build tree:
esp-coredump --chip esp32s3 -p PORT info_corefile furi_esp32.elf
```

## Troubleshooting

- **No port appears:** use a data cable, then enter download mode as above.
- **`Failed to connect`:** lower the baud rate (`--baud 115200`) and retry in download mode.
- **Boot loop after install:** run `erase_flash` and flash again; settings from another
  firmware in `nvs` can confuse the first boot.
