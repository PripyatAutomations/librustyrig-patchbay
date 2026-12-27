# Bootstrap development targets. This repo will grow independent Debian
# source-package directories per component; do not pretend that one
# dpkg-buildpackage invocation can rebuild just one binary package.
CC ?= cc
PKG_CFLAGS := $(shell pkg-config --cflags gmodule-2.0)
PKG_LIBS := $(shell pkg-config --libs gmodule-2.0)
CFLAGS ?= -O2 -g -Wall -Wextra -Werror
CPPFLAGS += -Iinclude
BUILD ?= build
GENERATION ?= $(shell date -u +%Y%m%d)01
REVISION ?= $(shell git rev-parse --short=12 HEAD 2>/dev/null || echo unknown)
all: $(BUILD)/librrpb-core.so $(BUILD)/rrpb-logic-$(GENERATION).so
$(BUILD):
	mkdir -p $(BUILD)
$(BUILD)/librrpb-core.so: core/loader.c include/rrpb/abi.h include/rrpb/loader.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared $(PKG_CFLAGS) $< -o $@ $(PKG_LIBS)
$(BUILD)/rrpb-logic-$(GENERATION).so: blocks/logic/module.c include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' $< -o $@
$(BUILD)/smoke: tests/smoke.c include/rrpb/loader.h $(BUILD)/librrpb-core.so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
test: all $(BUILD)/smoke
	./$(BUILD)/smoke ./$(BUILD)/rrpb-logic-$(GENERATION).so
clean:
	rm -rf $(BUILD)
.PHONY: all test clean
