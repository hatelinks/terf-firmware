# Display and graphics on the T-Embed

The panel is an ST7789, 320x170, RGB565, on the SPI bus it shares with the SD
card, the CC1101 and the nRF24. The GUI has two drawing layers:

| Layer | Size | Who draws |
| --- | --- | --- |
| Compatibility | 128x64, two colors | Flipper applications, unchanged |
| Native | 320x170, RGB565 | system screens and new applications |

## Output pipeline

`furi_hal_display.c` owns the panel. A frame is handed to a flush task and the
caller returns at once; the task cuts the changed area into stripes, fills one
DMA stripe buffer while the previous one is on the wire and takes the SPI bus
lock per stripe, so the SD card and the radios get the bus between stripes.

Only what changed is sent:

- compatibility frames are compared with the previous one, the changed
  rectangle is scaled and sent;
- native frames carry per-row dirty spans computed while drawing, without
  comparing frame buffers.

Native frames are drawn into two alternating buffers in PSRAM, so the GUI can
draw the next frame while the previous one is being sent.

Anything that writes to the panel outside the GUI must use
`furi_hal_display_blit_rgb565()`, which takes the same locks, and must not
talk to the SPI device directly. Code that uses another device on the bus takes
`furi_hal_spi_bus_lock()` around its transfers.

### SPI clock

The panel runs at 40 MHz. Quick settings has a "Display 80 MHz" switch: it
shows a test picture and keeps the faster clock only if OK is pressed within
ten seconds, otherwise it falls back. The choice is stored in NVS
(`furi_display` / `spi_fast`).

## Native canvas

A view asks for the whole panel with `view_set_native(view, true)` (or
`view_port_set_native()` for a bare view port). Its draw callback then gets a
320x170 canvas and no status bar is drawn over it.

All `canvas_*` drawing functions work on the native canvas. In addition:

| Function | Purpose |
| --- | --- |
| `canvas_is_native()` | tells which layer the callback draws on |
| `canvas_set_color_rgb()` | drawing color as `0xRRGGBB` |
| `canvas_clear_rgb()` | fill the canvas with a color |
| `canvas_draw_rgb565()` | draw an RGB565 image |

`ColorBlack` and `ColorWhite` map to the UI theme colors, so a screen that
uses only them follows the theme. Fonts on the native canvas are larger
versions of the standard ones; `canvas_set_custom_u8g2_font()` selects any
other u8g2 font.

A draw callback must check `canvas_is_native()` if it can also be shown on
the compatibility layer: when the color buffers cannot be allocated the view
is drawn at 128x64.

A 128x64 view shown on top of a native one keeps its layout and is drawn in
the middle of the panel.

### Shared modules

These modules draw on the native canvas, so every application that uses them
gets the full screen without changes:

| Module | Native layout |
| --- | --- |
| `Menu`, list style | five rows, icons doubled |
| `Submenu` | six rows (five with a header) |
| `VariableItemList` | six rows (five with a header) |
| `FileBrowser` | seven rows, icons doubled |
| `DialogEx`, `Popup` | positions given in 128x64 are spread over the panel, icons doubled |
| `TextInput` | keyboard over the full width |
| bottom buttons (`elements_button_left/center/right`) | taller, icons doubled |

The archive browser has a native layout of its own: tab bar, six rows and the
action menu as a panel on the right.

Each of them picks the layout from the canvas it is given, so it still draws
correctly at 128x64. Rotated lists and the other menu styles stay on the
compatibility layer. `canvas_draw_icon_zoom()` and its siblings enlarge 1-bit
icons by a whole factor for native layouts.

## Boot console

`boot_console.h` is a command line without input shown while the system
starts. It draws straight to the panel and the GUI presents its first frame
when the console finishes. Modes: off, brief (milestones, warnings, errors)
and full (every line). Colors and the pause on the last screen (up to 2 s) are
part of `BootConsoleConfig`. Every line is recorded with its time stamp and
can be read back with `boot_console_get_line()` to be written to a log.

## Screenshots

The screenshot gesture saves native screens as 24-bit BMP and compatibility
screens as 1-bit BMP in `/ext/screenshots`.

## Host preview

`sh tests/host/run_gui_preview.sh <dir>` builds the real canvas, u8g2 and
screen drawing code for the host and writes the screens as PPM images. It also
checks that partial redraw leaves the panel identical to the frame.
