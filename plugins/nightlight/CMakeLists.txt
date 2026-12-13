# SmartBell plugin, built as an ELF file for the ESP32-S3 (see plugins/README.md).
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(nightlight)
include(elf_loader)
project_elf(nightlight)
