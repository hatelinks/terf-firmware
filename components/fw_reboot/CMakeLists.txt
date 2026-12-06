# Reboot helpers shared by RPC, desktop and About. This firmware has no OTA:
# updates are flashed over USB only.
idf_component_register(
    SRCS "fw_reboot.c"
    INCLUDE_DIRS "." ".."
    REQUIRES furi app_update esp_partition esp_system soc
)
