idf_component_register(
  SRCS main.c display.c touch.c audio.c net.c hal.c battery.c
  INCLUDE_DIRS .
  WHOLE_ARCHIVE
  REQUIRES core lvgl nvs_flash esp_wifi esp_netif esp_event esp_lcd esp_driver_i2c esp_driver_i2s esp_driver_spi
           esp_driver_gpio esp_https_ota esp_app_format app_update mbedtls esp_timer esp_adc)
