CC ?= cc
PROJECT_CFLAGS = -std=c99 -Wall -Wextra -pedantic
WARN_CFLAGS ?= -Werror
CFLAGS ?=
LDFLAGS ?=

BUILD = build

# Version single source: the CLI, the core, the generated .info and the
# generated .pc all read it. Never derive it from git at build time; the
# release tarball has no .git.
VERSION := $(shell cat VERSION)

# Install layout, all overridable by a packager.
PREFIX ?= /usr/local
DESTDIR ?=
BINDIR ?= $(PREFIX)/bin
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include
PKGCONFIGDIR ?= $(LIBDIR)/pkgconfig
CORE_DIR ?= $(LIBDIR)/libretro
CORE_INFO_DIR ?= $(CORE_DIR)
INSTALL ?= install

# Platform selectors for the shared libretro artifact and its export control.
UNAME_S := $(shell uname -s)

# Reproducible builds (REPRO=1): strip the build path, enforce the date
# policy and disable link-time build IDs. Off by default so an ordinary build
# keeps its source paths.
REPRO ?= 0
ifeq ($(REPRO),1)
REPRO_CFLAGS = -ffile-prefix-map=$(CURDIR)=. -Wdate-time
ifeq ($(UNAME_S),Darwin)
REPRO_LDFLAGS = -Wl,-no_uuid
else
REPRO_LDFLAGS = -Wl,--build-id=none
endif
else
REPRO_CFLAGS =
REPRO_LDFLAGS =
endif

# Required project flags stay separate from packager overrides: a packager can
# clear WARN_CFLAGS (no forced -Werror) or add hardening flags to CFLAGS
# without losing the C99 standard flags.
MB_CFLAGS = $(PROJECT_CFLAGS) $(WARN_CFLAGS) $(CFLAGS) $(REPRO_CFLAGS)

CPPFLAGS = -Iinclude -DMB_VERSION=\"$(VERSION)\"

# Sources linked into the shipped runner. The mutant target recompiles these
# with the test-only MB_TEST_MUTATE_ADD hook.
CORE_SOURCES = src/bus.c src/cpu.c src/machine.c src/display.c src/input.c \
               src/audio.c src/eeprom.c src/save.c src/report.c src/main.c

# Every target that links machine.o also links display.o, input.o, audio.o and
# eeprom.o. Keeping one shared list means a new machine-linking target cannot
# silently omit a device the machine references.
CORE_OBJS = $(BUILD)/bus.o $(BUILD)/cpu.o $(BUILD)/machine.o \
            $(BUILD)/display.o $(BUILD)/input.o $(BUILD)/audio.o \
            $(BUILD)/eeprom.o

# PIC objects for the shared libretro core: the same CORE_OBJS plus the adapter
# and the embedded synthetic BIOS. Never main.o, report.o or save.o.
PIC_BUILD = $(BUILD)/pic
PIC_OBJS = $(CORE_OBJS:$(BUILD)/%.o=$(PIC_BUILD)/%.o) \
           $(PIC_BUILD)/libretro.o $(PIC_BUILD)/reset_witness_bytes.o

ifeq ($(UNAME_S),Darwin)
LIBRETRO_ARTIFACT = $(BUILD)/minibread_libretro.dylib
LIBRETRO_LINK = $(CC) -dynamiclib \
                -Wl,-exported_symbols_list,libretro/libretro.exp
DLLIB =
else
LIBRETRO_ARTIFACT = $(BUILD)/minibread_libretro.so
LIBRETRO_LINK = $(CC) -shared \
                -Wl,--version-script=libretro/libretro.map \
                -Wl,--no-undefined
DLLIB = -ldl
endif

LIBRETRO_INFO = $(BUILD)/minibread_libretro.info

all: $(BUILD)/minibread $(BUILD)/test_tracer $(BUILD)/test_reset \
     $(BUILD)/test_cpu $(BUILD)/test_bus $(BUILD)/test_report \
     $(BUILD)/test_display $(BUILD)/test_input $(BUILD)/test_audio \
     $(BUILD)/test_eeprom $(BUILD)/test_save $(BUILD)/test_faults \
     $(BUILD)/test_runner $(BUILD)/test_scenario

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/bus.o: src/bus.c include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/bus.c -o $@

$(BUILD)/cpu.o: src/cpu.c include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/cpu.c -o $@

$(BUILD)/machine.o: src/machine.c include/minibread/machine.h include/minibread/display.h include/minibread/input.h include/minibread/audio.h include/minibread/eeprom.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/machine.c -o $@

$(BUILD)/display.o: src/display.c include/minibread/display.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/display.c -o $@

$(BUILD)/input.o: src/input.c include/minibread/input.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/input.c -o $@

$(BUILD)/audio.o: src/audio.c include/minibread/audio.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/audio.c -o $@

$(BUILD)/eeprom.o: src/eeprom.c include/minibread/eeprom.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/eeprom.c -o $@

# save.c owns host file I/O, so it is linked into the runner and its test but
# is never part of CORE_OBJS or the core-purity scan.
$(BUILD)/save.o: src/save.c include/minibread/save.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/save.c -o $@

$(BUILD)/report.o: src/report.c include/minibread/report.h include/minibread/machine.h include/minibread/display.h include/minibread/input.h include/minibread/audio.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/report.c -o $@

$(BUILD)/main.o: src/main.c include/minibread/machine.h include/minibread/input.h include/minibread/audio.h include/minibread/report.h include/minibread/save.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/main.c -o $@

$(BUILD)/reset_witness_bytes.o: fixtures/reset_witness_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/reset_witness_bytes.c -o $@

# --- Shared libretro core -------------------------------------------------
# The adapter links CORE_OBJS + libretro.o + reset_witness_bytes.o only; the
# runner's main.o, report.o and save.o are deliberately absent.

$(PIC_BUILD):
	mkdir -p $(PIC_BUILD)

$(PIC_BUILD)/%.o: src/%.c | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c $< -o $@

$(PIC_BUILD)/libretro.o: src/libretro.c vendor/libretro/libretro.h \
                         include/minibread/machine.h include/minibread/audio.h \
                         include/minibread/input.h include/minibread/profile.h \
                         | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) -Ivendor/libretro $(MB_CFLAGS) -fPIC -c src/libretro.c -o $@

$(PIC_BUILD)/reset_witness_bytes.o: fixtures/reset_witness_bytes.c | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c fixtures/reset_witness_bytes.c -o $@

$(LIBRETRO_ARTIFACT): $(PIC_OBJS) libretro/libretro.map libretro/libretro.exp \
                      | $(BUILD)
	$(LIBRETRO_LINK) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $(PIC_OBJS) -o $@

# Generated from the tracked template; never hand-edit the output.
$(LIBRETRO_INFO): libretro/minibread_libretro.info.in VERSION | $(BUILD)
	sed 's|@VERSION@|$(VERSION)|g' libretro/minibread_libretro.info.in > $@

libretro: $(LIBRETRO_ARTIFACT) $(LIBRETRO_INFO)

$(BUILD)/test_libretro_host: tests/test_libretro_host.c vendor/libretro/libretro.h \
                             include/minibread/input.h include/minibread/profile.h \
                             | $(BUILD)
	$(CC) $(CPPFLAGS) -Ivendor/libretro $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) \
	    tests/test_libretro_host.c $(DLLIB) -o $@

test-libretro: $(BUILD)/test_libretro_host

$(BUILD)/play_scene_bytes.o: fixtures/play_scene_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/play_scene_bytes.c -o $@

$(BUILD)/test_tracer.o: tests/test_tracer.c include/minibread/machine.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_tracer.c -o $@

$(BUILD)/test_reset.o: tests/test_reset.c tests/test.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_reset.c -o $@

$(BUILD)/test_cpu.o: tests/test_cpu.c tests/test.h include/minibread/cpu.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_cpu.c -o $@

$(BUILD)/test_report.o: tests/test_report.c tests/test.h include/minibread/report.h include/minibread/machine.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_report.c -o $@

$(BUILD)/test_bus.o: tests/test_bus.c tests/test.h include/minibread/bus.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_bus.c -o $@

$(BUILD)/test_faults.o: tests/test_faults.c tests/test.h include/minibread/machine.h include/minibread/report.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_faults.c -o $@

$(BUILD)/test_runner.o: tests/test_runner.c tests/test.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_runner.c -o $@

$(BUILD)/test_display.o: tests/test_display.c tests/test.h include/minibread/display.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_display.c -o $@

$(BUILD)/test_input.o: tests/test_input.c tests/test.h include/minibread/input.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_input.c -o $@

$(BUILD)/test_audio.o: tests/test_audio.c tests/test.h include/minibread/audio.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_audio.c -o $@

$(BUILD)/test_eeprom.o: tests/test_eeprom.c tests/test.h include/minibread/eeprom.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_eeprom.c -o $@

$(BUILD)/test_save.o: tests/test_save.c tests/test.h include/minibread/save.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_save.c -o $@

$(BUILD)/test_scenario.o: tests/test_scenario.c tests/test.h include/minibread/machine.h include/minibread/eeprom.h include/minibread/save.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_scenario.c -o $@

$(BUILD)/minibread: $(CORE_OBJS) $(BUILD)/save.o $(BUILD)/report.o $(BUILD)/main.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

# Test-only mutant: same sources as the clean runner plus the deliberate
# ADD A,#imm defect. Never part of `all` and never the gated artifact.
$(BUILD)/minibread-mutant: $(BUILD)/minibread $(CORE_SOURCES)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -DMB_TEST_MUTATE_ADD $(CORE_SOURCES) -o $@

$(BUILD)/test_tracer: $(CORE_OBJS) $(BUILD)/reset_witness_bytes.o \
                      $(BUILD)/test_tracer.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_reset: $(CORE_OBJS) $(BUILD)/reset_witness_bytes.o \
                     $(BUILD)/test_reset.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_cpu: $(CORE_OBJS) $(BUILD)/reset_witness_bytes.o \
                   $(BUILD)/test_cpu.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_report: $(CORE_OBJS) $(BUILD)/report.o $(BUILD)/test_report.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_bus: $(CORE_OBJS) $(BUILD)/test_bus.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_display: $(CORE_OBJS) $(BUILD)/test_display.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_input: $(CORE_OBJS) $(BUILD)/test_input.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_audio: $(CORE_OBJS) $(BUILD)/test_audio.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_eeprom: $(CORE_OBJS) $(BUILD)/test_eeprom.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_save: $(CORE_OBJS) $(BUILD)/save.o $(BUILD)/test_save.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_faults: $(CORE_OBJS) $(BUILD)/report.o $(BUILD)/test_faults.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_runner: $(CORE_OBJS) $(BUILD)/reset_witness_bytes.o \
                      $(BUILD)/play_scene_bytes.o $(BUILD)/test_runner.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

# The fresh-instance persistence test links the save container and the scene
# mirror, so it exercises the host boundary and the authored cartridge.
$(BUILD)/test_scenario: $(CORE_OBJS) $(BUILD)/save.o \
                        $(BUILD)/play_scene_bytes.o $(BUILD)/test_scenario.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

test-tracer: $(BUILD)/test_tracer
	./$(BUILD)/test_tracer

test-unit: $(BUILD)/test_tracer $(BUILD)/test_reset $(BUILD)/test_cpu \
           $(BUILD)/test_bus $(BUILD)/test_report $(BUILD)/test_display \
           $(BUILD)/test_input $(BUILD)/test_audio $(BUILD)/test_eeprom \
           $(BUILD)/test_save
	./$(BUILD)/test_tracer
	./$(BUILD)/test_reset
	./$(BUILD)/test_cpu
	./$(BUILD)/test_bus
	./$(BUILD)/test_report
	./$(BUILD)/test_display
	./$(BUILD)/test_input
	./$(BUILD)/test_audio
	./$(BUILD)/test_eeprom
	./$(BUILD)/test_save

test-integration: test-unit $(BUILD)/test_faults $(BUILD)/test_runner \
                   $(BUILD)/test_scenario
	./tests/run_tests.sh

# Build the clean and mutant runners, then prove every injected defect,
# including the deliberate CPU mutation, turns the expected check red.
planted-fault-check: test-unit $(BUILD)/minibread $(BUILD)/minibread-mutant
	./tests/planted_fault.sh

# Runner-level scenario: clean frames, determinism, fresh-process readback,
# malformed-input/save refusal and the four independent planted faults.
play-scenario: test-integration $(BUILD)/minibread $(BUILD)/test_report
	sh tests/play_scenario.sh

# Also compile and link the shipped runner so the host boundary (file-size and
# CLI validation in src/main.c) is covered by the advertised check target.
check: test-unit test-integration $(BUILD)/minibread

clean:
	rm -rf $(BUILD)

.PHONY: all test-tracer test-unit test-integration planted-fault-check \
        play-scenario check libretro test-libretro clean
