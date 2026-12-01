# SmartBell firmware: host tests for the core and the browser simulator build.
#   make test   compiles the core with gcc and runs the tests
#   make sim    builds the simulator as WebAssembly into app/public/sim/

CORE_SRC := $(wildcard core/src/*.c)
CJSON := third_party/cjson/cJSON.c
INCLUDES := -Icore/include -Icore/src -Ithird_party/cjson

third_party/cjson/cJSON.c third_party/lvgl/lvgl.h:
	./third_party/fetch.sh

.PHONY: test sim clean
test: third_party/cjson/cJSON.c
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -Wno-missing-field-initializers -fsanitize=address,undefined -g \
		$(INCLUDES) $(CORE_SRC) $(CJSON) tests/fake_hal.c tests/test_core.c -o build/test_core
	./build/test_core

sim: third_party/cjson/cJSON.c third_party/lvgl/lvgl.h
	$(MAKE) -f sim/sim.mk

clean:
	rm -rf build
