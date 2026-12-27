# SPDX-License-Identifier: MIT
CC ?= cc
PKG_CFLAGS := $(shell pkg-config --cflags gmodule-2.0 gio-2.0)
PKG_LIBS := $(shell pkg-config --libs gmodule-2.0 gio-2.0)
CFLAGS ?= -O2 -g -Wall -Wextra -Werror
CPPFLAGS += -Iinclude
BUILD ?= build
PREFIX ?= /usr
LIBDIR ?= $(PREFIX)/lib/$(shell dpkg-architecture -qDEB_HOST_MULTIARCH 2>/dev/null || echo)
DESTDIR ?=
GENERATION ?= $(shell date -u +%Y%m%d)01
REVISION ?= $(shell git rev-parse --short=12 HEAD 2>/dev/null || echo unknown)
MODULE_DIR = $(LIBDIR)/rustyrig/patchbay
MODULES ?= logic routing timers audio dsp
BUILD_CORE ?= 1
INSTALL_DEV ?= 1
CORE_TARGETS = $(if $(filter 1,$(BUILD_CORE)),$(BUILD)/librrpb-core.so.1)
MODULE_TARGETS = $(foreach m,$(MODULES),$(BUILD)/rrpb-$(m)-$(GENERATION).so)
all: $(CORE_TARGETS) $(MODULE_TARGETS)
$(BUILD):
	mkdir -p $(BUILD)
# Export the canonical module directory through pkg-config so clients,
# servers and cross-compilers never guess the Debian multiarch path.
$(BUILD)/rrpb-core.pc: Makefile | $(BUILD)
	@printf '%s\n' \
		'prefix=$(PREFIX)' \
		'libdir=$(LIBDIR)' \
		'includedir=$(PREFIX)/include' \
		'module_dir=$(MODULE_DIR)' \
		'' 'Name: rrpb-core' 'Description: RustyRig patchbay module runtime' \
		'Version: 0.1.0' 'Requires.private: gmodule-2.0 gio-2.0' \
		'Libs: -L$${libdir} -lrrpb-core' \
		'Cflags: -I$${includedir}' > $@
$(BUILD)/librrpb-core.so: core/loader.c core/instance.c core/watch.c include/rrpb/abi.h include/rrpb/loader.h include/rrpb/instance.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -Wl,-soname,librrpb-core.so.1 $(PKG_CFLAGS) core/loader.c core/instance.c core/watch.c -o $@ $(PKG_LIBS)
$(BUILD)/librrpb-core.so.1: $(BUILD)/librrpb-core.so
	ln -sfn librrpb-core.so $(BUILD)/librrpb-core.so.1
$(BUILD)/rrpb-%-$(GENERATION).so: blocks/%/module.c include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' $< -o $@
$(BUILD)/smoke: tests/smoke.c include/rrpb/loader.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/watch-test: tests/watch.c include/rrpb/loader.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/instance-test: tests/instance.c include/rrpb/instance.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/test-generations/rrpb-audio-2026122701.so: blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c include/rrpb/block.runtime.h | $(BUILD)
	mkdir -p $(BUILD)/test-generations
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_UTILITY_FAMILY=1 -DRRPB_GENERATION=2026122701ULL '-DRRPB_SOURCE_REVISION="generation-test-1"' blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/test-generations/rrpb-audio-2026122702.so: blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c include/rrpb/block.runtime.h | $(BUILD)
	mkdir -p $(BUILD)/test-generations
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_UTILITY_FAMILY=1 -DRRPB_GENERATION=2026122702ULL '-DRRPB_SOURCE_REVISION="generation-test-2"' blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/generation-test: tests/generation.c include/rrpb/loader.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/test-generations/rrpb-logic-2026122701.so: blocks/logic/module.c include/rrpb/abi.h | $(BUILD)
	mkdir -p $(BUILD)/test-generations
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=2026122701ULL '-DRRPB_SOURCE_REVISION="generation-test-1"' $< -o $@
$(BUILD)/test-generations/rrpb-logic-2026122702.so: blocks/logic/module.c include/rrpb/abi.h | $(BUILD)
	mkdir -p $(BUILD)/test-generations
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=2026122702ULL '-DRRPB_SOURCE_REVISION="generation-test-2"' $< -o $@
$(BUILD)/scan: tests/scan.c include/rrpb/loader.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
test: all $(BUILD)/smoke $(BUILD)/scan $(BUILD)/test-utility-plugin $(BUILD)/generation-test $(BUILD)/test-generations/rrpb-logic-2026122701.so $(BUILD)/test-generations/rrpb-logic-2026122702.so $(BUILD)/instance-test $(BUILD)/test-generations/rrpb-audio-2026122701.so $(BUILD)/test-generations/rrpb-audio-2026122702.so $(BUILD)/watch-test
	./$(BUILD)/generation-test ./$(BUILD)/test-generations/rrpb-logic-2026122701.so ./$(BUILD)/test-generations/rrpb-logic-2026122702.so
	./$(BUILD)/watch-test ./$(BUILD)/rrpb-logic-$(GENERATION).so
	./$(BUILD)/instance-test ./$(BUILD)/test-generations/rrpb-audio-2026122701.so ./$(BUILD)/test-generations/rrpb-audio-2026122702.so
	./$(BUILD)/scan $(BUILD)
	./$(BUILD)/smoke ./$(BUILD)/rrpb-logic-$(GENERATION).so
	./$(BUILD)/smoke ./$(BUILD)/rrpb-audio-$(GENERATION).so rr-core:audio/squelch rrpb.audio
	./$(BUILD)/smoke ./$(BUILD)/rrpb-dsp-$(GENERATION).so rr-core:dsp/beep-buster rrpb.dsp
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-audio-$(GENERATION).so 2
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-dsp-$(GENERATION).so 2
install: all $(if $(filter 1,$(INSTALL_DEV)),$(BUILD)/rrpb-core.pc)
	install -d $(DESTDIR)$(LIBDIR) $(DESTDIR)$(MODULE_DIR)
ifeq ($(BUILD_CORE),1)
	install -m 0755 $(BUILD)/librrpb-core.so $(DESTDIR)$(LIBDIR)/librrpb-core.so.1
endif
ifneq ($(strip $(MODULES)),)
	install -m 0755 $(MODULE_TARGETS) $(DESTDIR)$(MODULE_DIR)/
endif
ifeq ($(INSTALL_DEV),1)
	install -d $(DESTDIR)$(LIBDIR)/pkgconfig
	install -m 0644 $(BUILD)/rrpb-core.pc $(DESTDIR)$(LIBDIR)/pkgconfig/
	install -d $(DESTDIR)$(PREFIX)/include/rrpb
	ln -sfn librrpb-core.so.1 $(DESTDIR)$(LIBDIR)/librrpb-core.so
	install -m 0644 include/rrpb/*.h $(DESTDIR)$(PREFIX)/include/rrpb/
endif
# Shared DSP implementation is compiled into each family with hidden symbols.
# No librustyrig, GTK, server, fwdsp, or external plugin SDK required.
$(BUILD)/rrpb-audio-$(GENERATION).so: blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c include/rrpb/audio.processors.h include/rrpb/block.runtime.h include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared \
		-DRRPB_UTILITY_FAMILY=1 -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' \
		blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/rrpb-dsp-$(GENERATION).so: blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c include/rrpb/audio.processors.h include/rrpb/block.runtime.h include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared \
		-DRRPB_UTILITY_FAMILY=2 -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' \
		blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/test-utility-plugin: tests/utility_plugin.c include/rrpb/block.runtime.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -o $@ $(PKG_LIBS) -lm
utility-dsp: $(BUILD)/rrpb-audio-$(GENERATION).so $(BUILD)/rrpb-dsp-$(GENERATION).so
test-utility-dsp: utility-dsp $(BUILD)/test-utility-plugin
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-audio-$(GENERATION).so 2
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-dsp-$(GENERATION).so 2
deb:
	dpkg-buildpackage -b -us -uc
clean:
	rm -rf $(BUILD)
.PHONY: all test install deb clean utility-dsp test-utility-dsp
