# Builds the simulator as WebAssembly with zig (pip install ziglang).
# Called from the firmware Makefile: make sim

ZIGCC ?= python3 -m ziglang cc
OUT_DIR := ../app/public/sim
OBJ_DIR := build/sim

LVGL_SRC := $(shell find third_party/lvgl/src -name '*.c')
OUR_SRC := $(wildcard core/src/*.c core/ui/*.c core/ui/fonts/*.c) sim/sim_main.c third_party/cjson/cJSON.c
SRC := $(LVGL_SRC) $(OUR_SRC)
OBJ := $(patsubst %.c,$(OBJ_DIR)/%.o,$(SRC))

CFLAGS := -target wasm32-wasi -mexec-model=reactor -O2 -std=gnu11 \
	-DLV_CONF_INCLUDE_SIMPLE -Isim -Ithird_party/lvgl -Ithird_party/cjson \
	-Icore/include -Icore/src -Icore/ui \
	-Wno-unknown-pragmas

LDFLAGS := -target wasm32-wasi -mexec-model=reactor -O2 \
	-Wl,-z,stack-size=1048576 -Wl,--initial-memory=16777216 -Wl,--strip-all

$(OUT_DIR)/smartbell.wasm: $(OBJ)
	mkdir -p $(OUT_DIR)
	$(ZIGCC) $(LDFLAGS) $(OBJ) -o $@
	@echo "simulator: $@ ($$(du -k $@ | cut -f1) KB)"

$(OBJ_DIR)/%.o: %.c sim/lv_conf.h
	@mkdir -p $(dir $@)
	@$(ZIGCC) $(CFLAGS) -c $< -o $@
