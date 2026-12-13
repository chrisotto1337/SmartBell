# SmartBell firmware: host tests for the core and the browser simulator build.
#   make test   compiles the core with gcc and runs the tests
#   make sim    builds the simulator as WebAssembly into app/public/sim/

CORE_SRC := $(wildcard core/src/*.c)
CJSON := third_party/cjson/cJSON.c
# Lua core and only the libraries apps may use (no io, os, package, debug).
LUA_SRC := $(addprefix third_party/lua/,lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c llex.c \
	lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c ltable.c ltm.c lundump.c lvm.c lzio.c \
	lauxlib.c lbaselib.c lmathlib.c lstrlib.c ltablib.c lutf8lib.c)
INCLUDES := -Icore/include -Icore/src -Ithird_party/cjson -Ithird_party/lua

# One stamp file, so parallel make (-j) runs fetch.sh only once.
FETCHED := third_party/.fetched
$(FETCHED):
	./third_party/fetch.sh
	touch $@

.PHONY: test sim clean
test: $(FETCHED)
	mkdir -p build/lua
	$(CC) -std=gnu11 -O1 -g -fsanitize=address,undefined -w -Ithird_party/lua -c $(LUA_SRC) && mv *.o build/lua/
	$(CC) -std=c11 -Wall -Wextra -Werror -Wno-missing-field-initializers -fsanitize=address,undefined -g \
		$(INCLUDES) $(CORE_SRC) $(CJSON) build/lua/*.o tests/fake_hal.c tests/test_core.c -lm -o build/test_core
	./build/test_core

sim: $(FETCHED)
	$(MAKE) -f sim/sim.mk

clean:
	rm -rf build
