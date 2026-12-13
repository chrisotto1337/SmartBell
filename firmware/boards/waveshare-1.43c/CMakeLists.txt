# SmartBell firmware for the Waveshare ESP32-S3-Touch-AMOLED-1.43C.
# Build: ../../third_party/fetch.sh && idf.py set-target esp32s3 build
cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../core ${CMAKE_CURRENT_LIST_DIR}/../../third_party/lvgl
    ${CMAKE_CURRENT_LIST_DIR}/../common/smartbell_config)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(smartbell)
