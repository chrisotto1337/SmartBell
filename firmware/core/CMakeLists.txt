# The SmartBell core as an ESP-IDF component. The same sources build for the
# simulator (sim/sim.mk) and the host tests (Makefile).
set(TP ${CMAKE_CURRENT_LIST_DIR}/../third_party)
file(GLOB CORE_SRCS ${CMAKE_CURRENT_LIST_DIR}/src/*.c ${CMAKE_CURRENT_LIST_DIR}/ui/*.c ${CMAKE_CURRENT_LIST_DIR}/ui/fonts/*.c)
set(LUA_NAMES lapi lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable
    ltm lundump lvm lzio lauxlib lbaselib lmathlib lstrlib ltablib lutf8lib)
set(LUA_SRCS "")
foreach(name ${LUA_NAMES})
  list(APPEND LUA_SRCS ${TP}/lua/${name}.c)
endforeach()

idf_component_register(
  SRCS ${CORE_SRCS} ${TP}/cjson/cJSON.c ${LUA_SRCS}
  INCLUDE_DIRS include src ui ${TP}/cjson ${TP}/lua
  REQUIRES lvgl)

# Lua and cJSON are third-party code: warnings stay warnings.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error -Wno-error=format-truncation -Wno-unused-function -Wno-missing-field-initializers)
if(DEFINED SMARTBELL_VERSION)
  target_compile_definitions(${COMPONENT_LIB} PUBLIC SB_FIRMWARE_VERSION="${SMARTBELL_VERSION}")
endif()
