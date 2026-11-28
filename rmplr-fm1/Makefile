CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -O2

CORE := \
	firmware/engine/mul.c \
	firmware/engine/envelope.c \
	firmware/engine/voices.c \
	firmware/engine/sample_cache.c \
	firmware/engine/sampler.c \
	firmware/library/categories.c \
	firmware/library/patches.c \
	firmware/library/sets.c \
	firmware/performance/keyboard.c \
	firmware/performance/recorder.c \
	firmware/performance/sequencer.c \
	firmware/performance/arp.c \
	firmware/performance/fx.c \
	firmware/performance/dispatch.c \
	firmware/ui/model.c \
	firmware/ui/browser.c \
	firmware/platform/fm1_glue.c

.PHONY: all test clean

all: build/rmplr-fm1-host build/rmplr-roles build/rmplr-test

build:
	mkdir -p build

build/rmplr-fm1-host: $(CORE) firmware/app/main_host.c | build
	$(CC) $(CFLAGS) -o $@ $(CORE) firmware/app/main_host.c

build/rmplr-roles: firmware/library/categories.c firmware/app/roles_main.c | build
	$(CC) $(CFLAGS) -o $@ firmware/library/categories.c firmware/app/roles_main.c

build/rmplr-test: $(CORE) tests/test_engine.c | build
	$(CC) $(CFLAGS) -o $@ $(CORE) tests/test_engine.c

test: all
	./build/rmplr-test
	python3 -m unittest discover -s tests -v

clean:
	rm -rf build
