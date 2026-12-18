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
