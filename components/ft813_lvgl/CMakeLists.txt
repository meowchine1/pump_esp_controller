idf_component_register(
    SRCS "ft813_lvgl.c"
    INCLUDE_DIRS "."
    REQUIRES driver lvgl  # <-- Драйвер жестко зависит от LVGL и периферии ESP32
)
