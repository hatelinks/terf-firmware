# Target-specific input driver selection
if(NOT DEFINED FLIPPER_BOARD)
    set(FLIPPER_BOARD "lilygo_t_embed_cc1101" CACHE STRING "Target board")
endif()

set(TARGET_INPUT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../targets/${FLIPPER_BOARD}")

if(NOT EXISTS "${TARGET_INPUT_DIR}/target_input.c")
    message(FATAL_ERROR "No target_input.c found for board '${FLIPPER_BOARD}' at ${TARGET_INPUT_DIR}")
endif()

# Extra target sources (e.g. the T-Embed gesture state machine).
file(GLOB TARGET_INPUT_EXTRA_SRCS "${TARGET_INPUT_DIR}/tembed_*.c")

idf_component_register(
    SRCS
        "input.c"
        "${TARGET_INPUT_DIR}/target_input.c"
        ${TARGET_INPUT_EXTRA_SRCS}
    INCLUDE_DIRS "." "${CMAKE_CURRENT_LIST_DIR}/../../targets"
    REQUIRES furi
    PRIV_REQUIRES furi_hal perf_probe
)
