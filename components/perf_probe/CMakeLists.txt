idf_component_register(
    SRCS "perf_probe.c" "sd_bench.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_timer esp_hw_support heap
)
