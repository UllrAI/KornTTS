CC ?= cc
CFLAGS ?= -Os
CPPFLAGS += -Iinclude -Isrc -Imodel
WARN := -std=c11 -Wall -Wextra -Wpedantic
PIO ?= pio
ESP_BOARD ?= esp32c3
WASI_SDK_PATH ?= /opt/wasi-sdk
WASI_CC ?= $(WASI_SDK_PATH)/bin/clang
ENGINE := src/acoustic.c src/speak.c src/text.c src/renderer.c
HEADERS := $(wildcard include/*.h src/*.h src/data/*.h model/*.h) Makefile
ifeq ($(shell uname -s),Darwin)
export MACOSX_DEPLOYMENT_TARGET ?= 12.0
CFLAGS += -Oz -flto
LDFLAGS += -Wl,-dead_strip,-x
else
LDFLAGS += -s
endif

.PHONY: all wasm test test-wasm test-stream esp32 clean check-offset site
all: build/korntts
wasm: build/korntts.wasm
build:
	mkdir -p $@

build/korntts: cli/main.c $(ENGINE) $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) cli/main.c $(ENGINE) $(LDFLAGS) -lm -o $@
	@wc -c $@

build/korntts.wasm: wasm/api.c $(ENGINE) $(HEADERS) | build
	$(WASI_CC) $(CPPFLAGS) $(WARN) -Oz -flto -mexec-model=reactor \
	    -Wl,--compress-relocations,--strip-all,-z,stack-size=131072,--max-memory=100663296 \
	    wasm/api.c $(ENGINE) -lm -o $@
	@wc -c $@

test: build/korntts
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) tests/text.c src/text.c -o build/text
	./build/text
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) tests/phones.c src/text.c src/renderer.c -lm -o build/phones
	./build/phones
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) tests/api.c $(ENGINE) -lm -o build/api
	./build/api
	python3 tests/cli.py ./build/korntts 24000
	python3 tests/voices.py ./build/korntts

build/esp32/flash_weights.h: tools/flash.c $(HEADERS) | build
	mkdir -p build/esp32
	$(CC) $(CPPFLAGS) -std=c11 -O2 tools/flash.c -lm -o build/esp32/pack
	build/esp32/pack > $@.tmp && mv $@.tmp $@

build/esp32/fast_weights.h: build/esp32/flash_weights.h
	build/esp32/pack fast > $@.tmp && mv $@.tmp $@

esp32: build/esp32/fast_weights.h
	$(PIO) run -d examples/esp32 -e $(ESP_BOARD)

test-stream: build/esp32/fast_weights.h all
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) -DKORN_STREAM -Ibuild/esp32 cli/main.c $(ENGINE) $(LDFLAGS) -lm -o build/esp32/stream
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) -DKORN_STREAM -DKORN_FAST -Ibuild/esp32 cli/main.c $(ENGINE) $(LDFLAGS) -lm -o build/esp32/fast
	python3 tests/stream.py
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) -DKORN_STREAM -DKORN_FAST -Ibuild/esp32 -Iexamples/esp32 tests/embedded.c $(ENGINE) $(LDFLAGS) -lm -o build/esp32/embedded
	./build/esp32/embedded
	$(CC) $(CPPFLAGS) $(WARN) $(CFLAGS) -DKORN_STREAM -Ibuild/esp32 tests/api.c $(ENGINE) -lm -o build/esp32/api
	./build/esp32/api

check-offset: | build
	$(CC) $(CPPFLAGS) $(WARN) -O2 tools/offset.c src/renderer.c -lm -o build/offset
	python3 tools/offset.py ./build/offset > build/offset.h
	cmp model/offset.h build/offset.h

test-wasm: wasm all
	node tests/wasm.mjs

site: wasm
	python3 tools/site.py

clean:
	rm -rf build
