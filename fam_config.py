MANIFEST_ROOTS = [
    "components",
    "applications",
    "applications_user",
]

APP_SOURCE_OVERRIDES = {
    "desktop": "applications",
    "storage": "applications",
}

APPS = [
    "input",
    "notification",
    "gui",
    "dialogs",
    "locale",
    "cli",
    "cli_vcp",
    "storage",
    "storage_start",
    "power",
    "power_start",
    "power_settings",
    "desktop_settings",
    "loader",
    "loader_start",
    "namechanger_srv",
    "spoofing_settings",
    "notification_settings",
    "system_settings",
    "backup_settings",
    "power_profiler",
    "interface_settings",
    "desktop",
    "archive",
    "about",
    "bt_settings",
    "example_apps_data",
    "example_apps_assets",
    "example_number_input",
    "clock",
    # Registers the alarm callback at boot; the Clock & Alarm settings app
    # itself stays an SD app.
    "clock_settings_start",
    "bad_usb",
    "subghz",
    "cli_subghz",
    "subghz_load_dangerous_settings",
    "passport",
    "nfc",
    "infrared",
    # 125 kHz RFID is NOT built: the T-Embed has NFC only, no LF antenna. The
    # app would open, find no hardware and mislead. The archive keeps its
    # .rfid tab, exactly as it already does for the unbuilt iButton app.
    "wlan",
    "wifi",
    "wlan_prepare",
    "nrf24",
    "ble_spam",
    "ble_detector",
    "findmy",
    "findmy_startup",
    # Applies the custom Device Name at boot. The Momentum app has always
    # written the name to NAMECHANGER_PATH and read it back to seed its own
    # field, so the setting LOOKED like it stuck -- but this service, the only
    # thing that ever applies it to the running device, was never in the build.
    # The name therefore reverted on every boot and every deep-sleep wake.
    "namechanger_srv",
    "js_app",
    "bruce_js_app",
    "bruce_js_app_start",
    "js_event_loop",
    "js_gui",
    "js_gui__loading",
    "js_gui__empty_screen",
    "js_gui__submenu",
    "js_gui__text_input",
    "js_gui__number_input",
    "js_gui__button_panel",
    "js_gui__popup",
    "js_gui__button_menu",
    "js_gui__menu",
    "js_gui__vi_list",
    "js_gui__byte_input",
    "js_gui__text_box",
    "js_gui__dialog",
    "js_gui__file_picker",
    "js_gui__widget",
    "js_gui__icon",
    "js_notification",
    "js_math",
    "js_storage",
    "js_subghz",
    "js_infrared",
    "js_blebeacon",
    # js_serial, js_gpio, js_i2c, js_spi excluded - need HAL porting
]

# Only board: LilyGo T-Embed CC1101 (Plus). Removed on purpose: jammers
# (illegal to own in Switzerland), Dual Boot, OTA, Streaming and every other
# board. Wardriving and the SMB browser are optional modules, off by default.
APPS += [
    "momentum_app",
    # Wheel/back-key gestures: actions (home, lock, screenshot, power off)
    # and the on-screen hints. The driver side lives in target_input.c.
    "input_gestures",
    # Diagnostic: shows which GPIO or charger register reacts to a key press.
    "button_probe",
    # Configurable macro controller (BLE HID or native USB HID).
    "macro_pad",
    # Wi-Fi/BLE/Sub-GHz logger (optional module, off by default).
    "wardriving",
    # FIDO U2F over USB HID (USB-OTG on the ESP32-S3).
    "u2f",
    # PMKID capture + probe-request menu app on the WiFi HAL.
    "marauder",
]

# NOTE: cli_vcp and dolphin look like easy RAM wins (~4KB stack each) but both
# are hard-wired into the desktop service: desktop.c calls cli_vcp_enable/disable
# directly (USB-Storage/qFlipper toggles) and lists "dolphin" in its `requires`
# while opening RECORD_DOLPHIN. Dropping either breaks the link / hangs the UI,
# so they stay.

# qFlipper and USB-Storage live in the desktop lock menu
# (applications/services/desktop), not as standalone apps. Nothing installs the
# TinyUSB composite at boot: that would switch the internal USB PHY to OTG and
# kill the USB-Serial-JTAG bridge esptool uses. The composite is installed
# lazily, only when the user enables qFlipper / opens USB-Storage.

EXTRA_EXT_APPS = []
TARGET_HW = 32
AUTORUN_APP = ""
