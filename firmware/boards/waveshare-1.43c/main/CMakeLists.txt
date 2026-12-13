# Shared SmartBell board code is in ../../common; this board adds its pins (board.h),
# its touch controller and its battery measurement.
set(COMMON ${CMAKE_CURRENT_LIST_DIR}/../../common)
idf_component_register(
  SRCS ${COMMON}/main.c ${COMMON}/display.c ${COMMON}/audio.c ${COMMON}/net.c ${COMMON}/net_settings.c ${COMMON}/wifi.c ${COMMON}/wifi_phone.c ${COMMON}/hal.c ${COMMON}/plugins.c
       ${COMMON}/voice.c touch.c battery.c
  INCLUDE_DIRS . ${COMMON}
  WHOLE_ARCHIVE
  REQUIRES core lvgl nvs_flash esp_wifi esp_netif esp_event esp_lcd esp_driver_i2c esp_driver_i2s esp_driver_spi
           esp_driver_gpio esp_https_ota esp_app_format app_update mbedtls esp_timer esp_adc esp_partition esp_http_client efuse esp_http_server
           smartbell_config)

# The public key that plugin signatures are checked against. It is not secret.
# Empty file: this clock loads no plugins.
file(READ ${CMAKE_CURRENT_LIST_DIR}/../../../../plugins/public-key.txt PLUGIN_KEY)
string(STRIP "${PLUGIN_KEY}" PLUGIN_KEY)
target_compile_definitions(${COMPONENT_LIB} PRIVATE SB_PLUGIN_PUBLIC_KEY="${PLUGIN_KEY}")
