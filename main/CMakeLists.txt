idf_component_register(
    SRCS "main.cpp"
         "touch_ft6336.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_lcd
             driver
             esp_driver_spi
             esp_driver_gpio
             esp_driver_i2c
             esp_driver_ledc
             esp_mm
             esp_psram
             esp_timer
             nvs_flash
)

# tank.h / pond.h 里有大量 “if (a) x; if (b) y;” 的一行式写法，
# 新版 xtensa-esp-elf 15.2 会把它判成 misleading-indentation 并按错误处理，
# 这里只关掉这一条告警，不改逻辑。
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-misleading-indentation)
