# Builds the simulator as WebAssembly with zig (pip install ziglang).
# Called from the firmware Makefile: make sim

ZIGCC ?= python3 -m ziglang cc
OUT_DIR := ../app/public/sim
OBJ_DIR := build/sim

LVGL_SRC := $(shell find third_party/lvgl/src -name '*.c')
LUA_SRC := $(addprefix third_party/lua/,lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c llex.c \
	lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c ltable.c ltm.c lundump.c lvm.c lzio.c \
	lauxlib.c lbaselib.c lmathlib.c lstrlib.c ltablib.c lutf8lib.c)
OUR_SRC := $(wildcard core/src/*.c core/ui/*.c core/ui/fonts/*.c) sim/sim_main.c sim/sim_wifi.c sim/wasm_sjlj.c third_party/cjson/cJSON.c
SRC := $(LVGL_SRC) $(LUA_SRC) $(OUR_SRC)
OBJ := $(patsubst %.c,$(OBJ_DIR)/%.o,$(SRC))

# Lua reports errors with setjmp/longjmp: WebAssembly exception handling (all current browsers).
EH := -mexception-handling -mllvm -wasm-enable-sjlj

CFLAGS := -target wasm32-wasi -mexec-model=reactor -O2 -std=gnu11 $(EH) -Dl_signalT=int '-Dl_randomizePivot()=0' \
	-DLV_CONF_INCLUDE_SIMPLE -Isim -Ithird_party/lvgl -Ithird_party/cjson -Ithird_party/lua \
	-Icore/include -Icore/src -Icore/ui \
	-Wno-unknown-pragmas

LDFLAGS := -target wasm32-wasi -mexec-model=reactor -O2 $(EH) \
	-Wl,-z,stack-size=1048576 -Wl,--initial-memory=16777216 -Wl,--strip-all

$(OUT_DIR)/smartbell.wasm: $(OBJ)
	mkdir -p $(OUT_DIR)
	$(ZIGCC) $(LDFLAGS) $(OBJ) -o $@
	@echo "simulator: $@ ($$(du -k $@ | cut -f1) KB)"

$(OBJ_DIR)/%.o: %.c sim/lv_conf.h
	@mkdir -p $(dir $@)
	@$(ZIGCC) $(CFLAGS) -c $< -o $@
