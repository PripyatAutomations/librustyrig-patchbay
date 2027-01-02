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
GENERATION ?= $(shell date -u +%Y%m%d)000001
REVISION ?= $(shell git rev-parse --short=12 HEAD 2>/dev/null || echo unknown)
NEXT_GENERATION := $(shell expr $(GENERATION) + 1)
MODULE_DIR = $(LIBDIR)/rustyrig/patchbay
MODULES ?= logic routing slew tx-sequence timers meters generators audio dsp filters detectors switches
BUILD_CORE ?= 1
INSTALL_DEV ?= 1
CORE_TARGETS = $(if $(filter 1,$(BUILD_CORE)),$(BUILD)/librrpb-core.so.1)
MODULE_TARGETS = $(foreach m,$(MODULES),$(BUILD)/rrpb-$(m)-$(GENERATION).so) $(if $(filter audio,$(MODULES)),$(BUILD)/rrpb-engine-$(GENERATION).so)
all: $(CORE_TARGETS) $(MODULE_TARGETS)
$(BUILD):
	mkdir -p $(BUILD)
$(BUILD)/librrpb-core.so: core/loader.c core/pcm.c core/radio.dsp.c core/switch.c core/provenance.c core/handoff.c core/multiport.handoff.c core/control.handoff.c core/timer.handoff.c core/slew.handoff.c core/slew.graph.c core/meter.handoff.c core/generator.handoff.c core/watch.c include/rrpb/abi.h include/rrpb/loader.h include/rrpb/radio.dsp.h include/rrpb/handoff.h include/rrpb/watch.h include/rrpb/block.runtime.h include/rrpb/slew.graph.h include/rrpb/engine.h include/rrpb/audio.engine.h include/rrpb/switch.h include/rrpb/provenance.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -Wl,-soname,librrpb-core.so.1 $(PKG_CFLAGS) core/loader.c core/pcm.c core/radio.dsp.c core/switch.c core/provenance.c core/handoff.c core/multiport.handoff.c core/control.handoff.c core/timer.handoff.c core/slew.handoff.c core/slew.graph.c core/meter.handoff.c core/generator.handoff.c core/watch.c -o $@ $(PKG_LIBS) -lm
$(BUILD)/librrpb-core.so.1: $(BUILD)/librrpb-core.so
	ln -sfn librrpb-core.so $(BUILD)/librrpb-core.so.1
$(BUILD)/rrpb-%-$(GENERATION).so: blocks/%/module.c include/rrpb/abi.h include/rrpb/control.h include/rrpb/logic.signal.h include/rrpb/band.selector.h include/rrpb/slew.h include/rrpb/tx.sequence.h include/rrpb/timer.h include/rrpb/meters.h include/rrpb/generator.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' $< -o $@ -lm
$(BUILD)/smoke: tests/smoke.c include/rrpb/loader.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/control-cli: examples/control-cli.c include/rrpb/control.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/next/rrpb-meters-$(NEXT_GENERATION).so: blocks/meters/module.c include/rrpb/meters.h
	mkdir -p $(BUILD)/next
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(NEXT_GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/meters/module.c -o $@ -lm
$(BUILD)/meter-handoff: tests/meter_handoff.c include/rrpb/handoff.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/meter-test: tests/meters.c include/rrpb/meters.h $(BUILD)/librrpb-core.so.1 $(BUILD)/rrpb-meters-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/next/rrpb-timers-$(NEXT_GENERATION).so: blocks/timers/module.c include/rrpb/timer.h
	mkdir -p $(BUILD)/next
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(NEXT_GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/timers/module.c -o $@ -lm
$(BUILD)/timer-handoff: tests/timer_handoff.c include/rrpb/handoff.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/timer-test: tests/timers.c include/rrpb/timer.h $(BUILD)/librrpb-core.so.1 $(BUILD)/rrpb-timers-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/tx-sequence-test: tests/tx_sequence.c include/rrpb/tx.sequence.h $(BUILD)/librrpb-core.so.1 $(BUILD)/rrpb-tx-sequence-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/slew-graph-test: tests/slew_graph.c include/rrpb/slew.graph.h $(BUILD)/librrpb-core.so.1 $(BUILD)/rrpb-slew-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/slew-test: tests/slew.c include/rrpb/slew.h $(BUILD)/librrpb-core.so.1 $(BUILD)/rrpb-slew-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/logic-signal-test: tests/logic_signal.c include/rrpb/logic.signal.h $(BUILD)/rrpb-logic-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -L$(BUILD) -l:rrpb-logic-$(GENERATION).so -Wl,-rpath,'$ORIGIN' -o $@ -lm
$(BUILD)/band-selector-test: tests/band_selector.c include/rrpb/band.selector.h $(BUILD)/rrpb-routing-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -L$(BUILD) -l:rrpb-routing-$(GENERATION).so -Wl,-rpath,'$ORIGIN' -o $@ -lm
$(BUILD)/control-test: tests/control.c include/rrpb/control.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS) -lm
# Optional integration; standalone rrpb builds never require librustyrig.
# Run explicitly when BOTH SDKs are installed.
.PHONY: test-graph-adapter
test-graph-adapter: $(BUILD)/librrpb-core.so.1 $(BUILD)/rrpb-dsp-$(GENERATION).so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) \
		$(pkg-config --cflags librustyrig) tests/graph_adapter.c \
		-L$(BUILD) -lrrpb-core -Wl,-rpath,'$ORIGIN' \
		$(pkg-config --libs librustyrig) $(PKG_LIBS) \
		-o $(BUILD)/graph-adapter
	./$(BUILD)/graph-adapter $(abspath $(BUILD)/rrpb-dsp-$(GENERATION).so)

$(BUILD)/scan: tests/scan.c include/rrpb/loader.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/handoff: tests/handoff.c include/rrpb/handoff.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/next/rrpb-logic-$(NEXT_GENERATION).so: blocks/logic/module.c include/rrpb/abi.h include/rrpb/control.h
	mkdir -p $(BUILD)/next
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(NEXT_GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/logic/module.c -o $@ -lm
$(BUILD)/control-handoff: tests/control_handoff.c include/rrpb/handoff.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/next/rrpb-audio-$(NEXT_GENERATION).so: blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c include/rrpb/abi.h
	mkdir -p $(BUILD)/next
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_UTILITY_FAMILY=1 -DRRPB_GENERATION=$(NEXT_GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/live-reload: tests/live_reload.c include/rrpb/watch.h include/rrpb/handoff.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/watch-test: tests/watch.c include/rrpb/watch.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/provenance-test: tests/provenance.c include/rrpb/provenance.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/pcm-execution: tests/pcm_execution.c include/rrpb/loader.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$ORIGIN' -o $@ $(PKG_LIBS)
$(BUILD)/rrpb-engine-$(GENERATION).so: blocks/engine/module.c blocks/engine/audio.engine.c include/rrpb/engine.h include/rrpb/audio.engine.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/engine/module.c blocks/engine/audio.engine.c -o $@ $(PKG_LIBS) -lm
$(BUILD)/engine-test: tests/engine.c include/rrpb/engine.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/engine-buffer-test: tests/audio_engine_buffer.c blocks/engine/audio.engine.c include/rrpb/audio.engine.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -o $@ $(PKG_LIBS) -lm
test: all $(BUILD)/band-selector-test $(BUILD)/logic-signal-test $(BUILD)/slew-graph-test $(BUILD)/tx-sequence-test $(BUILD)/slew-test $(BUILD)/provenance-test $(BUILD)/engine-test $(BUILD)/engine-buffer-test $(BUILD)/pcm-execution $(BUILD)/smoke $(BUILD)/control-cli $(BUILD)/control-test $(BUILD)/control-handoff $(BUILD)/next/rrpb-logic-$(NEXT_GENERATION).so $(BUILD)/scan $(BUILD)/handoff $(BUILD)/watch-test $(BUILD)/live-reload $(BUILD)/timer-test $(BUILD)/timer-handoff $(BUILD)/next/rrpb-timers-$(NEXT_GENERATION).so $(BUILD)/meter-test $(BUILD)/meter-handoff $(BUILD)/next/rrpb-meters-$(NEXT_GENERATION).so $(BUILD)/generator-test $(BUILD)/generator-handoff $(BUILD)/next/rrpb-generators-$(NEXT_GENERATION).so $(BUILD)/next/rrpb-audio-$(NEXT_GENERATION).so $(BUILD)/test-utility-plugin $(BUILD)/switch-test $(BUILD)/multiport-handoff $(BUILD)/next/rrpb-switches-$(NEXT_GENERATION).so
	./$(BUILD)/tx-sequence-test ./$(BUILD)/rrpb-tx-sequence-$(GENERATION).so
	./$(BUILD)/slew-graph-test ./$(BUILD)/rrpb-slew-$(GENERATION).so
	./$(BUILD)/slew-test ./$(BUILD)/rrpb-slew-$(GENERATION).so
	./$(BUILD)/provenance-test
	./$(BUILD)/engine-test ./$(BUILD)/rrpb-engine-$(GENERATION).so
	./$(BUILD)/engine-test --missing
	./$(BUILD)/engine-buffer-test
	./$(BUILD)/pcm-execution ./$(BUILD)/rrpb-audio-$(GENERATION).so ./$(BUILD)/rrpb-switches-$(GENERATION).so
	./$(BUILD)/timer-test ./$(BUILD)/rrpb-timers-$(GENERATION).so
	./$(BUILD)/timer-handoff ./$(BUILD)/rrpb-timers-$(GENERATION).so ./$(BUILD)/next/rrpb-timers-$(NEXT_GENERATION).so
	./$(BUILD)/meter-test ./$(BUILD)/rrpb-meters-$(GENERATION).so
	./$(BUILD)/generator-test ./$(BUILD)/rrpb-generators-$(GENERATION).so
	./$(BUILD)/generator-handoff ./$(BUILD)/rrpb-generators-$(GENERATION).so ./$(BUILD)/next/rrpb-generators-$(NEXT_GENERATION).so
	./$(BUILD)/meter-handoff ./$(BUILD)/rrpb-meters-$(GENERATION).so ./$(BUILD)/next/rrpb-meters-$(NEXT_GENERATION).so
	./$(BUILD)/control-cli $(abspath $(BUILD)) 10 9
	./$(BUILD)/band-selector-test
	./$(BUILD)/logic-signal-test
	./$(BUILD)/control-test ./$(BUILD)/rrpb-logic-$(GENERATION).so ./$(BUILD)/rrpb-routing-$(GENERATION).so
	./$(BUILD)/control-handoff ./$(BUILD)/rrpb-logic-$(GENERATION).so ./$(BUILD)/next/rrpb-logic-$(NEXT_GENERATION).so
	./$(BUILD)/scan $(BUILD)
	./$(BUILD)/smoke ./$(BUILD)/rrpb-logic-$(GENERATION).so
	./$(BUILD)/smoke ./$(BUILD)/rrpb-audio-$(GENERATION).so rr-core:audio/squelch rrpb.audio
	./$(BUILD)/smoke ./$(BUILD)/rrpb-dsp-$(GENERATION).so rr-core:dsp/beep-buster rrpb.dsp
	./$(BUILD)/smoke ./$(BUILD)/rrpb-detectors-$(GENERATION).so rr-core:dsp/tone-detector rrpb.detectors
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-detectors-$(GENERATION).so 1
	./$(BUILD)/smoke ./$(BUILD)/rrpb-switches-$(GENERATION).so rr-core:audio/output-switch-1x8 rrpb.switches
	./$(BUILD)/switch-test ./$(BUILD)/rrpb-switches-$(GENERATION).so
	./$(BUILD)/multiport-handoff ./$(BUILD)/rrpb-switches-$(GENERATION).so ./$(BUILD)/next/rrpb-switches-$(NEXT_GENERATION).so
	./$(BUILD)/smoke ./$(BUILD)/rrpb-filters-$(GENERATION).so rr-core:filter/low-pass rrpb.filters
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-audio-$(GENERATION).so 5
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-dsp-$(GENERATION).so 2
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-filters-$(GENERATION).so 3
	./$(BUILD)/handoff ./$(BUILD)/rrpb-audio-$(GENERATION).so ./$(BUILD)/next/rrpb-audio-$(NEXT_GENERATION).so
	./$(BUILD)/watch-test ./$(BUILD)/rrpb-audio-$(GENERATION).so
	./$(BUILD)/live-reload ./$(BUILD)/rrpb-audio-$(GENERATION).so ./$(BUILD)/next/rrpb-audio-$(NEXT_GENERATION).so
install: all
	install -d $(DESTDIR)$(LIBDIR) $(DESTDIR)$(MODULE_DIR)
ifeq ($(BUILD_CORE),1)
	install -m 0755 $(BUILD)/librrpb-core.so $(DESTDIR)$(LIBDIR)/librrpb-core.so.1
endif
ifneq ($(strip $(MODULES)),)
	install -m 0755 $(MODULE_TARGETS) $(DESTDIR)$(MODULE_DIR)/
endif
ifeq ($(INSTALL_DEV),1)
	install -d $(DESTDIR)$(PREFIX)/include/rrpb
	ln -sfn librrpb-core.so.1 $(DESTDIR)$(LIBDIR)/librrpb-core.so
	install -m 0644 include/rrpb/*.h $(DESTDIR)$(PREFIX)/include/rrpb/
	install -d $(DESTDIR)$(LIBDIR)/pkgconfig
	sed -e 's|@PREFIX@|$(PREFIX)|g' -e 's|@LIBDIR@|$(LIBDIR)|g' pkgconfig/librustyrig-patchbay.pc.in > $(DESTDIR)$(LIBDIR)/pkgconfig/librustyrig-patchbay.pc
endif
# Shared DSP implementation is compiled into each family with hidden symbols.
# No librustyrig, GTK, server, fwdsp, or external plugin SDK required.
$(BUILD)/rrpb-audio-$(GENERATION).so: blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c include/rrpb/audio.processors.h include/rrpb/block.runtime.h include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared \
		-DRRPB_UTILITY_FAMILY=1 -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' \
		blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/rrpb-switches-$(GENERATION).so: blocks/switches/module.c include/rrpb/switch.h include/rrpb/pcm.multiport.h include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/switches/module.c -o $@ -lm
$(BUILD)/rrpb-detectors-$(GENERATION).so: blocks/detectors/module.c blocks/shared/audio.processors.c include/rrpb/audio.processors.h include/rrpb/block.runtime.h include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/detectors/module.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/rrpb-filters-$(GENERATION).so: blocks/filters/module.c blocks/shared/audio.processors.c include/rrpb/audio.processors.h include/rrpb/block.runtime.h include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/filters/module.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/rrpb-dsp-$(GENERATION).so: blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c include/rrpb/audio.processors.h include/rrpb/block.runtime.h include/rrpb/abi.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared \
		-DRRPB_UTILITY_FAMILY=2 -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' \
		blocks/dsp/utility-dsp.c blocks/shared/audio.processors.c -o $@ -lm
$(BUILD)/next/rrpb-switches-$(NEXT_GENERATION).so: blocks/switches/module.c include/rrpb/switch.h include/rrpb/pcm.multiport.h
	mkdir -p $(BUILD)/next
	$(CC) $(CPPFLAGS) $(CFLAGS) -fvisibility=hidden -fPIC -shared -DRRPB_GENERATION=$(NEXT_GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/switches/module.c -o $@ -lm
$(BUILD)/multiport-handoff: tests/multiport_handoff.c include/rrpb/handoff.h include/rrpb/pcm.multiport.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) tests/multiport_handoff.c -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/switch-test: tests/switches.c include/rrpb/loader.h include/rrpb/switch.h include/rrpb/pcm.multiport.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) tests/switches.c -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/test-utility-plugin: tests/utility_plugin.c include/rrpb/block.runtime.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -o $@ $(PKG_LIBS) -lm
utility-dsp: $(BUILD)/rrpb-audio-$(GENERATION).so $(BUILD)/rrpb-dsp-$(GENERATION).so
test-utility-dsp: utility-dsp $(BUILD)/test-utility-plugin
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-audio-$(GENERATION).so 5
	./$(BUILD)/test-utility-plugin ./$(BUILD)/rrpb-dsp-$(GENERATION).so 2
deb:
	dpkg-buildpackage $(if $(filter 1,$(RRPK_INCREMENTAL_PACKAGE)),-nc,) -b -us -uc
clean:
	rm -rf $(BUILD)
.PHONY: all test install deb clean utility-dsp test-utility-dsp

$(BUILD)/rrpb-generators-$(GENERATION).so: blocks/generators/module.c blocks/generators/audio.test-generators.h include/rrpb/generator.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/generators/module.c -o $@ -lm
$(BUILD)/generator-test: tests/generators.c include/rrpb/generator.h $(BUILD)/librrpb-core.so.1 $(BUILD)/rrpb-generators-$(GENERATION).so | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS) -lm
$(BUILD)/next/rrpb-generators-$(NEXT_GENERATION).so: blocks/generators/module.c blocks/generators/audio.test-generators.h include/rrpb/generator.h
	mkdir -p $(BUILD)/next
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC -shared -DRRPB_GENERATION=$(NEXT_GENERATION)ULL '-DRRPB_SOURCE_REVISION="$(REVISION)"' blocks/generators/module.c -o $@ -lm
$(BUILD)/generator-handoff: tests/generator_handoff.c include/rrpb/handoff.h $(BUILD)/librrpb-core.so.1 | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PKG_CFLAGS) $< -L$(BUILD) -lrrpb-core -Wl,-rpath,'$$ORIGIN' -o $@ $(PKG_LIBS)
