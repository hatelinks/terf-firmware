# Bruce JS

The Bruce JS app runs scripts written for the Bruce firmware (JS API of
Bruce 1.17) on the MicroQuickJS engine. Flipper JS apps keep running on mJS
in the separate JS app.

The engine and its screen buffer are allocated from PSRAM when a script
starts and released when it ends.

## Running scripts

- App menu: **Run Script** opens a file browser in `/scripts` (Bruce's
  folder), or `/BruceJS`, or the SD card root.
- **App Store** downloads the Bruce App Store script to
  `/BruceJS/Tools/App Store.js` and runs it. **Update App Store** downloads
  it again.
- Archive and the Loader file browser open `.js` and `.bjs` files directly.
- Long press Back stops a script.

Console commands (`js` is registered only when the Flipper `js` command is
not built in):

```
brucejs run_from_file /scripts/test.js
brucejs run_from_buffer        # paste the script, then a line EOF
brucejs 1 + 2                  # evaluates an expression
```

Console runs have no screen or keys; `print`/`serial.println` go to the
console.

## Modules

`require()` returns these modules, which are also globals:

| Module | Functions |
| --- | --- |
| display | color, fill, setCursor, print, println, setTextColor, setTextSize, setTextAlign, drawText, drawString, drawPixel, drawLine, drawWideLine, drawFastVLine, drawFastHLine, drawRect, drawFillRect, drawFillRectGradient, drawRoundRect, drawFillRoundRect, drawTriangle, drawFillTriangle, drawCircle, drawFillCircle, drawArc, drawBitmap, drawXBitmap, width, height, getRotation, getBrightness, setBrightness, restoreBrightness, createSprite (Sprite: pushSprite, deleteSprite and the drawing functions) |
| keyboard | keyboard, numKeyboard, hexKeyboard, getPrevPress, getSelPress, getEscPress, getNextPress, getAnyPress, getKeysPressed, setLongPress |
| dialog | message, info, success, warning, error, choice, prompt, pickFile, viewFile, viewText, createTextViewer (TextViewer), drawStatusBar |
| storage | readdir, read, write, append, exists, rename, remove, mkdir, rmdir, spaceLittleFS, spaceSDCard |
| serial | print, println, readln, cmd, write |
| device | getName, getBoard, getModel, getBruceVersion, getBatteryCharge, getBatteryDetailed, getFreeHeapSize, getEEPROMSize |
| notification | blink |
| led | setColor, setBrightness, off |
| audio | tone, playFile |
| gpio | pinMode, digitalRead, digitalWrite, analogRead |
| ir | transmitFile, transmit, read, readRaw |
| subghz | setFrequency, transmitFile, read, readRaw |
| wifi | connected, connectDialog, connect, disconnect, scan, httpFetch, getMACAddress, getIPAddress |
| runtime | toBackground, toForeground, isForeground, main |

Globals: `now`, `delay`, `random`, `parse_int`, `to_string`,
`to_hex_string`, `to_lower_case`, `to_upper_case`, `atob`, `btoa`,
`atob_bin`, `btoa_bin`, `print`, `println`, `exit`, `assert`,
`setTimeout`, `setInterval`, `clearTimeout`, `clearInterval`, `console`,
`performance`, `exports`, `__filepath`, `__dirpath`, `BRUCE_VERSION`,
`BRUCE_PRICOLOR`, `BRUCE_SECCOLOR`, `BRUCE_BGCOLOR`. The pre-1.0 global
functions (`drawString`, `getNextPress`, `storageRead`, `wifiScan`,
`httpFetch`, ...) are kept for old scripts.

## Differences from Bruce 1.17

- **Transmitting.** The first `subghz.transmitFile` of a run shows a notice
  that transmitting is allowed only on your own devices or with written
  permission. Console runs print the notice instead. There is no jamming API.
- **storage.write** without a mode replaces the file (Bruce appends). Use
  mode `"append"` or `storage.append` to add to a file. A number or a search
  string as the mode inserts the data at that position. `storage.exists` is
  added.
- **Paths.** A plain path goes to the SD card when one is mounted, otherwise
  to internal flash. `{fs: "littlefs", path: ...}` always uses internal flash.
- **wifi.scan** also returns `RSSI` and `channel` for each network.
- **Input.** The wheel gives Prev/Next, the wheel button Sel, Back Esc.
  `getKeysPressed()` returns `[]` (no keyboard on this board).
- **notification.blink** flashes the RGB LEDs (the Bruce blink pin is a USB
  line on this board).
- **GPIO.** Only GPIO43 and GPIO44 (the UART header, shared with the nRF24)
  can be written. `analogRead` returns 0.
- **serial.readln** reads only in console runs. `serial.cmd` returns false.
- **drawJpg, drawGif, gifOpen** draw nothing.
- **Font.** Built-in 6x8 font, Latin only.

## Not available

`require()` throws for `badusb`, `ble`, `i2c`, `menu`, `mic`, `nrf24`,
`rfid` and `uart`.

## Development

- `bjs/` holds the runtime. All hardware access goes through `bjs_port.h`;
  `bjs_port_furi.c` implements it for the device and
  `tests/host/bruce_js/port_host.c` with fakes for a PC.
- The ROM tables in `gen/` are generated: after changing a binding table in
  `gen/bjs_stdlib_gen.c`, run `python3 tools/bruce_js/gen_stdlib.py`.
- Host tests: `sh tests/host/bruce_js/run_tests.sh [scripts_dir]` runs the
  API test in a normal and a GC stress build, checks the start time of a
  10 KB script, and runs every script in `scripts_dir`.
- `tests/host/bruce_js/bjs_host` options: `--root DIR` (holds `ext/` and
  `int/`), `--input "500:sel,3000:esc:long"`, `--ppm FILE` (last frame),
  `--wifi`, `--no-sd`, `--eval EXPR`, `--limit MS`.
