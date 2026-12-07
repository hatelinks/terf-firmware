# T-Embed CC1101 input: keys and gestures

## Keys

| Key | Wired to | Readable |
|---|---|---|
| Wheel turn | GPIO4 / GPIO5 (A/B) | yes, interrupt driven |
| Wheel push | GPIO0 (also BOOT) | yes |
| Back (side key) | GPIO6 | yes |
| PWR | charger power path | to be confirmed with Button Probe |
| RST | chip EN pin | no, it resets the chip |

## Gestures

| Gesture | Result |
|---|---|
| Turn | Up / Down; fast turns accelerate (Momentum > General > Scroll Accel, on by default) |
| Wheel click | Ok, on release |
| Wheel hold 0.5 s | Ok Long while held |
| Wheel hold + turn | Left / Right |
| Back click | Back, on release |
| Back hold + turn | Left / Right, no Back event |
| Back hold 0.5-5 s | Back Long, sent on release |
| Back hold 5 s | power off, countdown from 1.5 s; release or turn cancels |
| Back x2 (within 300 ms) | home: the first click already went back, the second walks back to the desktop |
| Back x3 (within 450 ms) | lock / unlock all keys except the power-off hold |
| Back hold + wheel click | screenshot to `/ext/screenshots/` (BMP, color on native screens) |

Release rule: while back is held, nothing is sent. A turn makes it Left/Right,
a release decides short or long. At 0.5 s a hint shows both options.

Multi-click windows are measured from the release of the first click.

## Code

- `targets/lilygo_t_embed_cc1101/tembed_gestures.c`: timing rules, no
  hardware dependencies.
- `targets/lilygo_t_embed_cc1101/target_input.c`: GPIO interrupts, step queue,
  publishing.
- `applications/services/input_gestures/`: home, lock notices, screenshot,
  power off, hint overlay.
- `applications/debug/button_probe/`: key diagnostics.

## Tests

```sh
sh tests/host/run_tembed_gestures_test.sh
```

Covers 200 clicks with contact bounce and shaft wobble (no lost click, no stray
Left/Right), the release rule, power-off countdown and cancel, multi-click,
lock, screenshot chord, acceleration and timer wraparound.

## Checking PWR

1. Open Apps > Tools > Button Probe.
2. Keep hands off for 3 s while it learns pins and registers that change on
   their own.
3. Press PWR a few times. Lines marked `NEW` are candidates.
4. Hold back and release to exit; the log is appended to `/ext/button_probe.log`.
