CC ?= cc
PROJECT_CFLAGS = -std=c99 -Wall -Wextra -pedantic
WARN_CFLAGS ?= -Werror
CFLAGS ?= -O2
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
LICENSEDIR ?= $(PREFIX)/share/licenses/minibread
INSTALL ?= install

# Platform selectors for the shared libretro artifact and its export control.
UNAME_S := $(shell uname -s)

# Reproducible builds (REPRO=1): strip the build path, enforce the date
# policy and disable link-time build IDs. Off by default so an ordinary build
# keeps its source paths.
#
# Darwin note: dyld refuses to run or dlopen an executable or dylib without an
# LC_UUID load command, so -Wl,-no_uuid cannot be used on macOS. ld64 derives
# the UUID from the linked image, so two builds of the same source carry the
# same UUID and stay byte-identical; the two-directory rehearsal proves it.
REPRO ?= 0
ifeq ($(REPRO),1)
REPRO_CFLAGS = -ffile-prefix-map=$(CURDIR)=. -Wdate-time
ifeq ($(UNAME_S),Darwin)
REPRO_LDFLAGS =
else
REPRO_LDFLAGS = -Wl,--build-id=none
endif
else
REPRO_CFLAGS =
REPRO_LDFLAGS =
endif

# GNU make predefines ARFLAGS=rv, so a conditional (?=) would never take
# effect. Assign directly; a command-line override still wins. cctools ar has
# no -D, so macOS sets ZERO_AR_DATE in the recipe instead.
AR ?= ar
ifeq ($(UNAME_S),Darwin)
ARFLAGS := rcs
AR_CMD = ZERO_AR_DATE=1 $(AR) $(ARFLAGS)
else
ARFLAGS := rcsD
AR_CMD = $(AR) $(ARFLAGS)
endif

# Source tarball tag.
TAG ?= v$(VERSION)

# Required project flags stay separate from packager overrides: a packager can
# clear WARN_CFLAGS (no forced -Werror) or add hardening flags to CFLAGS
# without losing the C99 standard flags.
MB_CFLAGS = $(PROJECT_CFLAGS) $(WARN_CFLAGS) $(CFLAGS) $(REPRO_CFLAGS)

CPPFLAGS = -Iinclude -DMB_VERSION=\"$(VERSION)\"

# Sources linked into the shipped runner. The mutant target recompiles these
# with the test-only MB_TEST_MUTATE_ADD hook.
CORE_SOURCES = src/bus.c src/boot.c src/cart.c src/cpu.c src/machine.c \
               src/display.c src/prc.c src/lcd.c src/input.c src/audio.c \
               src/eeprom.c src/rtc.c src/timer256.c src/ptm.c src/irq.c \
               src/save.c src/report.c src/main.c

# Every target that links machine.o also links display.o, input.o, audio.o and
# eeprom.o. Keeping one shared list means a new machine-linking target cannot
# silently omit a device the machine references.
CORE_OBJS = $(BUILD)/bus.o $(BUILD)/boot.o $(BUILD)/cart.o $(BUILD)/cpu.o \
            $(BUILD)/machine.o $(BUILD)/display.o $(BUILD)/prc.o \
            $(BUILD)/lcd.o $(BUILD)/input.o $(BUILD)/audio.o \
            $(BUILD)/eeprom.o $(BUILD)/rtc.o $(BUILD)/timer256.o \
            $(BUILD)/ptm.o $(BUILD)/irq.o

# PIC objects for the shared libretro core: the same CORE_OBJS plus the adapter
# and the embedded synthetic BIOS. Never main.o, report.o or save.o.
PIC_BUILD = $(BUILD)/pic
PIC_OBJS = $(CORE_OBJS:$(BUILD)/%.o=$(PIC_BUILD)/%.o) \
           $(PIC_BUILD)/libretro.o $(PIC_BUILD)/bios_io.o \
           $(PIC_BUILD)/reset_witness_bytes.o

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
     $(BUILD)/test_cpu $(BUILD)/test_bus $(BUILD)/test_loader \
     $(BUILD)/test_boot $(BUILD)/test_report \
     $(BUILD)/test_display $(BUILD)/test_input $(BUILD)/test_audio \
     $(BUILD)/test_ptm $(BUILD)/test_eeprom $(BUILD)/test_save \
     $(BUILD)/test_eeprom_slots \
     $(BUILD)/test_faults $(BUILD)/test_runner $(BUILD)/test_scenario \
     $(BUILD)/test_fault_contract $(BUILD)/test_handoff $(BUILD)/test_rtc \
     $(BUILD)/test_rtc_halt $(BUILD)/test_timer256 $(BUILD)/test_irq \
     $(BUILD)/test_irq_stub \
     $(BUILD)/test_prc $(BUILD)/test_prc_probe $(BUILD)/test_prc_boot \
     $(BUILD)/test_lcd

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/bus.o: src/bus.c include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/bus.c -o $@

# boot.c is pure boot-mode and identity logic: no host I/O, so it is core.
$(BUILD)/boot.o: src/boot.c include/minibread/boot.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/boot.c -o $@

# cart.c is pure layout detection: no host I/O, so it is part of the core.
$(BUILD)/cart.o: src/cart.c include/minibread/cart.h include/minibread/boot.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/cart.c -o $@

$(BUILD)/cpu.o: src/cpu.c include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h src/isa_spec.inc | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/cpu.c -o $@

$(BUILD)/machine.o: src/machine.c include/minibread/machine.h include/minibread/boot.h include/minibread/cart.h include/minibread/display.h include/minibread/lcd.h include/minibread/prc.h include/minibread/input.h include/minibread/audio.h include/minibread/eeprom.h include/minibread/rtc.h include/minibread/timer256.h include/minibread/ptm.h include/minibread/irq.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/machine.c -o $@

$(BUILD)/display.o: src/display.c include/minibread/display.h include/minibread/lcd.h include/minibread/prc.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/display.c -o $@

# prc.c is the pure PRC register device: no host I/O, no allocation, no clock.
$(BUILD)/prc.o: src/prc.c include/minibread/prc.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/prc.c -o $@

$(BUILD)/lcd.o: src/lcd.c include/minibread/lcd.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/lcd.c -o $@

$(BUILD)/input.o: src/input.c include/minibread/input.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/input.c -o $@

$(BUILD)/audio.o: src/audio.c include/minibread/audio.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/audio.c -o $@

$(BUILD)/eeprom.o: src/eeprom.c include/minibread/eeprom.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/eeprom.c -o $@

# rtc.c and timer256.c are pure guest-cycle devices: no host clock, so core.
$(BUILD)/rtc.o: src/rtc.c include/minibread/rtc.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/rtc.c -o $@

$(BUILD)/timer256.o: src/timer256.c include/minibread/timer256.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/timer256.c -o $@

# ptm.c is the pure PTM timebase: no host I/O, no allocation, no clock.
$(BUILD)/ptm.o: src/ptm.c include/minibread/ptm.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/ptm.c -o $@

# irq.c is the pure PM controller: no host I/O, no allocation, no clock.
$(BUILD)/irq.o: src/irq.c include/minibread/irq.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/irq.c -o $@

# save.c owns host file I/O, so it is linked into the runner and its test but
# is never part of CORE_OBJS or the core-purity scan. src/bios_io.c is the
# adapter's only host-I/O module: it is linked only into the libretro artifact
# and is likewise absent from CORE_OBJS and the core-purity scan.
$(BUILD)/save.o: src/save.c include/minibread/save.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/save.c -o $@

$(BUILD)/report.o: src/report.c include/minibread/report.h include/minibread/save.h include/minibread/machine.h include/minibread/boot.h include/minibread/cart.h include/minibread/display.h include/minibread/input.h include/minibread/audio.h include/minibread/rtc.h include/minibread/timer256.h include/minibread/ptm.h include/minibread/irq.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/report.c -o $@

$(BUILD)/main.o: src/main.c include/minibread/machine.h include/minibread/boot.h include/minibread/cart.h include/minibread/input.h include/minibread/audio.h include/minibread/report.h include/minibread/save.h include/minibread/rtc.h include/minibread/timer256.h include/minibread/ptm.h include/minibread/irq.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c src/main.c -o $@

# These embed mb_machine, so any public header change rebuilds them.
$(BUILD)/main.o $(BUILD)/report.o $(PIC_BUILD)/libretro.o: $(wildcard include/minibread/*.h)

# --- ISA fact table, reference model and SYN vectors ----------------------
# gen-spec validates the original cited table and emits src/isa_spec.inc;
# gen-vectors drives the independent reference model and emits the committed
# MBV1 baseline. isa_ref.o and the generators stay out of CORE_OBJS so the
# shipped runner and libretro artifact never link the reference model.
$(BUILD)/isa_ref.o: src/isa_ref.c src/isa_ref.h | $(BUILD)
	$(CC) $(CPPFLAGS) -Isrc $(MB_CFLAGS) -c src/isa_ref.c -o $@

$(BUILD)/gen-spec: tools/gen-spec.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) $(LDFLAGS) tools/gen-spec.c -o $@

$(BUILD)/gen-vectors: tools/gen-vectors.c $(BUILD)/isa_ref.o src/isa_ref.h | $(BUILD)
	$(CC) $(CPPFLAGS) -Isrc $(MB_CFLAGS) $(LDFLAGS) tools/gen-vectors.c \
	    $(BUILD)/isa_ref.o -o $@

src/isa_spec.inc: tools/isa/s1c88_spec.inc $(BUILD)/gen-spec | $(BUILD)
	$(BUILD)/gen-spec tools/isa/s1c88_spec.inc src/isa_spec.inc

tests/vectors/s1c88_syn.inc: tools/isa/s1c88_spec.inc \
                              tests/vectors/s1c88_syn.vec \
                              $(BUILD)/gen-vectors
	$(BUILD)/gen-vectors tools/isa/s1c88_spec.inc \
	    tests/vectors/s1c88_syn.vec tests/vectors/s1c88_syn.inc

cpu-vectors: $(BUILD)/gen-vectors
	$(BUILD)/gen-vectors tools/isa/s1c88_spec.inc \
	    tests/vectors/s1c88_syn.vec tests/vectors/s1c88_syn.inc

# Regenerate-and-compare the committed SYN baseline. tools/check.sh runs this
# as part of the full gate so a fact-table edit cannot leave the vectors stale.
cpu-vectors-check: $(BUILD)/gen-vectors $(BUILD)/test_isa
	sh tools/check-vectors.sh

$(BUILD)/reset_witness_bytes.o: fixtures/reset_witness_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/reset_witness_bytes.c -o $@

$(BUILD)/prc_map_scene_bytes.o: fixtures/prc_map_scene_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/prc_map_scene_bytes.c -o $@

$(BUILD)/bios_stock_shaped_bytes.o: fixtures/bios_stock_shaped_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/bios_stock_shaped_bytes.c -o $@

# --- Shared libretro core -------------------------------------------------
# The adapter links CORE_OBJS + libretro.o + reset_witness_bytes.o only; the
# runner's main.o, report.o and save.o are deliberately absent.

$(PIC_BUILD):
	mkdir -p $(PIC_BUILD)

# Mirror the non-PIC header prerequisites so an edited header also rebuilds the
# shared core. Without them an incremental `make libretro` or `install-core`
# can ship a PIC object built from a stale header set (WR-11).
$(PIC_BUILD)/bus.o: src/bus.c include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/bus.c -o $@

$(PIC_BUILD)/boot.o: src/boot.c include/minibread/boot.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/boot.c -o $@

$(PIC_BUILD)/cart.o: src/cart.c include/minibread/cart.h include/minibread/boot.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/cart.c -o $@

$(PIC_BUILD)/cpu.o: src/cpu.c include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h src/isa_spec.inc | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/cpu.c -o $@

$(PIC_BUILD)/machine.o: src/machine.c include/minibread/machine.h include/minibread/boot.h include/minibread/cart.h include/minibread/display.h include/minibread/lcd.h include/minibread/prc.h include/minibread/input.h include/minibread/audio.h include/minibread/eeprom.h include/minibread/rtc.h include/minibread/timer256.h include/minibread/ptm.h include/minibread/irq.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/machine.c -o $@

$(PIC_BUILD)/display.o: src/display.c include/minibread/display.h include/minibread/lcd.h include/minibread/prc.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/display.c -o $@

$(PIC_BUILD)/prc.o: src/prc.c include/minibread/prc.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/prc.c -o $@

$(PIC_BUILD)/lcd.o: src/lcd.c include/minibread/lcd.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/lcd.c -o $@

$(PIC_BUILD)/input.o: src/input.c include/minibread/input.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/input.c -o $@

$(PIC_BUILD)/audio.o: src/audio.c include/minibread/audio.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/audio.c -o $@

$(PIC_BUILD)/eeprom.o: src/eeprom.c include/minibread/eeprom.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/eeprom.c -o $@

$(PIC_BUILD)/rtc.o: src/rtc.c include/minibread/rtc.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/rtc.c -o $@

$(PIC_BUILD)/timer256.o: src/timer256.c include/minibread/timer256.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/timer256.c -o $@

$(PIC_BUILD)/ptm.o: src/ptm.c include/minibread/ptm.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/ptm.c -o $@

$(PIC_BUILD)/irq.o: src/irq.c include/minibread/irq.h include/minibread/bus.h include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/irq.c -o $@

$(PIC_BUILD)/bios_io.o: src/bios_io.c include/minibread/bios_io.h \
                        include/minibread/profile.h | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c src/bios_io.c -o $@

$(PIC_BUILD)/libretro.o: src/libretro.c vendor/libretro/libretro.h \
                         include/minibread/machine.h include/minibread/audio.h \
                         include/minibread/input.h include/minibread/profile.h \
                         include/minibread/bios_io.h include/minibread/boot.h \
                         include/minibread/cart.h \
                         | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) -Ivendor/libretro $(MB_CFLAGS) -fPIC -c src/libretro.c -o $@

# The adapter embeds mb_machine, whose layout depends on the mb_cpu and mb_bus
# structs. make does not parse #includes, so list them explicitly: a core
# struct change (for example a new mb_cpu field) must rebuild the adapter or it
# reads the old field offsets.
$(PIC_BUILD)/libretro.o: include/minibread/cpu.h include/minibread/bus.h \
                          include/minibread/rtc.h include/minibread/timer256.h \
                          include/minibread/ptm.h \
                          include/minibread/irq.h include/minibread/lcd.h

$(PIC_BUILD)/reset_witness_bytes.o: fixtures/reset_witness_bytes.c | $(PIC_BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -fPIC -c fixtures/reset_witness_bytes.c -o $@

$(LIBRETRO_ARTIFACT): $(PIC_OBJS) libretro/libretro.map libretro/libretro.exp \
                      | $(BUILD)
	$(LIBRETRO_LINK) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $(PIC_OBJS) -o $@

# Generated from the tracked template; never hand-edit the output.
$(LIBRETRO_INFO): libretro/minibread_libretro.info.in VERSION | $(BUILD)
	sed 's|@VERSION@|$(VERSION)|g' libretro/minibread_libretro.info.in > $@

libretro: $(LIBRETRO_ARTIFACT) $(LIBRETRO_INFO)

# Generated from the tracked template; never hand-edit the output. This is the
# default-layout copy for local validation; install regenerates it with the
# requested PREFIX, LIBDIR and INCLUDEDIR.
$(BUILD)/minibread.pc: minibread.pc.in VERSION | $(BUILD)
	sed -e 's|@PREFIX@|$(PREFIX)|g' -e 's|@LIBDIR@|$(LIBDIR)|g' \
	    -e 's|@INCLUDEDIR@|$(INCLUDEDIR)|g' -e 's|@VERSION@|$(VERSION)|g' \
	    minibread.pc.in > $@

$(BUILD)/test_libretro_host: tests/test_libretro_host.c vendor/libretro/libretro.h \
                             include/minibread/input.h include/minibread/profile.h \
                             | $(BUILD)
	$(CC) $(CPPFLAGS) -Ivendor/libretro $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) \
	    tests/test_libretro_host.c $(DLLIB) -o $@

test-libretro: $(BUILD)/test_libretro_host $(LIBRETRO_ARTIFACT)
	$(BUILD)/test_libretro_host --handoff "$(LIBRETRO_ARTIFACT)" \
	    fixtures/bios_handoff.bin fixtures/cart_irq_stub.min

$(BUILD)/play_scene_bytes.o: fixtures/play_scene_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/play_scene_bytes.c -o $@

$(BUILD)/diag_audio_t3_bytes.o: fixtures/diag_audio_t3_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/diag_audio_t3_bytes.c -o $@

$(BUILD)/diag_ptm_bytes.o: fixtures/diag_ptm_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/diag_ptm_bytes.c -o $@

$(BUILD)/diag_input_irq_bytes.o: fixtures/diag_input_irq_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/diag_input_irq_bytes.c -o $@

$(BUILD)/diag_eeprom_bytes.o: fixtures/diag_eeprom_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/diag_eeprom_bytes.c -o $@

$(BUILD)/diag_rtc_bytes.o: fixtures/diag_rtc_bytes.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c fixtures/diag_rtc_bytes.c -o $@

$(BUILD)/test_tracer.o: tests/test_tracer.c include/minibread/machine.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_tracer.c -o $@

$(BUILD)/test_reset.o: tests/test_reset.c tests/test.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_reset.c -o $@

$(BUILD)/test_cpu.o: tests/test_cpu.c tests/test.h include/minibread/cpu.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_cpu.c -o $@

$(BUILD)/test_isa.o: tests/test_isa.c tests/test.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h src/isa_spec.inc | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_isa.c -o $@

$(BUILD)/test_bank.o: tests/test_bank.c tests/test.h include/minibread/cpu.h include/minibread/bus.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_bank.c -o $@

$(BUILD)/test_exception.o: tests/test_exception.c tests/test.h include/minibread/cpu.h include/minibread/bus.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_exception.c -o $@

$(BUILD)/test_report.o: tests/test_report.c tests/test.h include/minibread/report.h include/minibread/machine.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_report.c -o $@

$(BUILD)/test_bus.o: tests/test_bus.c tests/test.h include/minibread/bus.h include/minibread/machine.h include/minibread/cart.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_bus.c -o $@

$(BUILD)/test_loader.o: tests/test_loader.c tests/test.h include/minibread/cart.h include/minibread/boot.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_loader.c -o $@

$(BUILD)/test_boot.o: tests/test_boot.c tests/test.h include/minibread/boot.h include/minibread/cart.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_boot.c -o $@

$(BUILD)/test_faults.o: tests/test_faults.c tests/test.h include/minibread/machine.h include/minibread/report.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_faults.c -o $@

$(BUILD)/test_fault_contract.o: tests/test_fault_contract.c tests/test.h include/minibread/machine.h include/minibread/report.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_fault_contract.c -o $@

$(BUILD)/test_runner.o: tests/test_runner.c tests/test.h include/minibread/machine.h include/minibread/boot.h include/minibread/cart.h include/minibread/report.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_runner.c -o $@

$(BUILD)/test_display.o: tests/test_display.c tests/test.h include/minibread/display.h include/minibread/machine.h include/minibread/prc.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_display.c -o $@

$(BUILD)/test_prc.o: tests/test_prc.c tests/test.h include/minibread/prc.h include/minibread/display.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_prc.c -o $@

$(BUILD)/test_lcd.o: tests/test_lcd.c tests/test.h include/minibread/lcd.h include/minibread/display.h include/minibread/prc.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_lcd.c -o $@

$(BUILD)/test_prc_probe.o: tests/test_prc_probe.c tests/test.h include/minibread/display.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_prc_probe.c -o $@

$(BUILD)/test_prc_boot.o: tests/test_prc_boot.c tests/test.h include/minibread/display.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_prc_boot.c -o $@

$(BUILD)/test_input.o: tests/test_input.c tests/test.h include/minibread/input.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_input.c -o $@

$(BUILD)/test_audio.o: tests/test_audio.c tests/test.h include/minibread/audio.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_audio.c -o $@

$(BUILD)/test_ptm.o: tests/test_ptm.c tests/test.h include/minibread/ptm.h include/minibread/audio.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_ptm.c -o $@

$(BUILD)/test_eeprom.o: tests/test_eeprom.c tests/test.h include/minibread/eeprom.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_eeprom.c -o $@

$(BUILD)/test_eeprom_slots.o: tests/test_eeprom_slots.c tests/test.h include/minibread/eeprom.h include/minibread/machine.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_eeprom_slots.c -o $@

$(BUILD)/test_rtc.o: tests/test_rtc.c tests/test.h include/minibread/rtc.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_rtc.c -o $@

$(BUILD)/test_rtc_halt.o: tests/test_rtc_halt.c tests/test.h include/minibread/machine.h include/minibread/rtc.h include/minibread/ptm.h include/minibread/cpu.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_rtc_halt.c -o $@

$(BUILD)/test_timer256.o: tests/test_timer256.c tests/test.h include/minibread/timer256.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_timer256.c -o $@

$(BUILD)/test_irq.o: tests/test_irq.c tests/test.h include/minibread/irq.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_irq.c -o $@

$(BUILD)/test_irq_stub.o: tests/test_irq_stub.c tests/test.h include/minibread/irq.h include/minibread/timer256.h include/minibread/machine.h include/minibread/bus.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_irq_stub.c -o $@

$(BUILD)/test_save.o: tests/test_save.c tests/test.h include/minibread/save.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_save.c -o $@

$(BUILD)/test_scenario.o: tests/test_scenario.c tests/test.h include/minibread/machine.h include/minibread/eeprom.h include/minibread/save.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_scenario.c -o $@

$(BUILD)/test_handoff.o: tests/test_handoff.c tests/test.h include/minibread/machine.h include/minibread/boot.h include/minibread/report.h include/minibread/profile.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(MB_CFLAGS) -c tests/test_handoff.c -o $@

# machine.h includes cpu.h; make tracks the transitive dependency explicitly so
# a change to the CPU struct cannot leave a stale test object behind.
$(BUILD)/test_tracer.o $(BUILD)/test_reset.o $(BUILD)/test_bus.o \
$(BUILD)/test_boot.o $(BUILD)/test_display.o $(BUILD)/test_input.o \
$(BUILD)/test_eeprom.o $(BUILD)/test_scenario.o $(BUILD)/test_ptm.o \
$(BUILD)/test_eeprom_slots.o $(BUILD)/test_rtc_halt.o: include/minibread/cpu.h
$(BUILD)/test_irq.o $(BUILD)/test_exception.o: include/minibread/irq.h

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

$(BUILD)/test_isa: $(CORE_OBJS) $(BUILD)/test_isa.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_bank: $(CORE_OBJS) $(BUILD)/test_bank.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_exception: $(CORE_OBJS) $(BUILD)/test_exception.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_report: $(CORE_OBJS) $(BUILD)/save.o $(BUILD)/report.o $(BUILD)/test_report.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_bus: $(CORE_OBJS) $(BUILD)/test_bus.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_loader: $(CORE_OBJS) $(BUILD)/test_loader.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_boot: $(CORE_OBJS) $(BUILD)/reset_witness_bytes.o \
                    $(BUILD)/test_boot.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_display: $(CORE_OBJS) $(BUILD)/test_display.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_prc: $(CORE_OBJS) $(BUILD)/reset_witness_bytes.o \
                   $(BUILD)/prc_map_scene_bytes.o $(BUILD)/test_prc.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_prc_probe: $(CORE_OBJS) $(BUILD)/reset_witness_bytes.o \
                         $(BUILD)/test_prc_probe.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_prc_boot: $(CORE_OBJS) $(BUILD)/test_prc_boot.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_lcd: $(CORE_OBJS) $(BUILD)/test_lcd.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_input: $(CORE_OBJS) $(BUILD)/diag_input_irq_bytes.o \
                     $(BUILD)/test_input.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_audio: $(CORE_OBJS) $(BUILD)/test_audio.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_ptm: $(CORE_OBJS) $(BUILD)/diag_audio_t3_bytes.o \
                   $(BUILD)/diag_ptm_bytes.o $(BUILD)/test_ptm.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_eeprom: $(CORE_OBJS) $(BUILD)/test_eeprom.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_eeprom_slots: $(CORE_OBJS) $(BUILD)/diag_eeprom_bytes.o \
                            $(BUILD)/diag_rtc_bytes.o $(BUILD)/test_eeprom_slots.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_rtc: $(CORE_OBJS) $(BUILD)/test_rtc.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_rtc_halt: $(CORE_OBJS) $(BUILD)/test_rtc_halt.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_timer256: $(CORE_OBJS) $(BUILD)/test_timer256.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_irq: $(CORE_OBJS) $(BUILD)/test_irq.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_irq_stub: $(CORE_OBJS) $(BUILD)/test_irq_stub.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_save: $(CORE_OBJS) $(BUILD)/save.o $(BUILD)/test_save.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_faults: $(CORE_OBJS) $(BUILD)/save.o $(BUILD)/report.o $(BUILD)/test_faults.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_fault_contract: $(CORE_OBJS) $(BUILD)/save.o \
                              $(BUILD)/report.o $(BUILD)/test_fault_contract.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_handoff: $(CORE_OBJS) $(BUILD)/save.o $(BUILD)/report.o $(BUILD)/test_handoff.o
	$(CC) $(MB_CFLAGS) $(LDFLAGS) $(REPRO_LDFLAGS) $^ -o $@

$(BUILD)/test_runner: $(CORE_OBJS) $(BUILD)/save.o $(BUILD)/report.o \
                      $(BUILD)/reset_witness_bytes.o \
                      $(BUILD)/bios_stock_shaped_bytes.o \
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
           $(BUILD)/test_isa $(BUILD)/test_bank $(BUILD)/test_exception \
           $(BUILD)/test_bus \
           $(BUILD)/test_loader \
           $(BUILD)/test_boot $(BUILD)/test_report $(BUILD)/test_display \
           $(BUILD)/test_input $(BUILD)/test_audio $(BUILD)/test_ptm \
           $(BUILD)/test_eeprom $(BUILD)/test_eeprom_slots $(BUILD)/test_save \
           $(BUILD)/test_fault_contract \
           $(BUILD)/test_handoff $(BUILD)/test_rtc $(BUILD)/test_rtc_halt \
           $(BUILD)/test_timer256 \
           $(BUILD)/test_irq $(BUILD)/test_irq_stub $(BUILD)/test_prc \
           $(BUILD)/test_prc_probe $(BUILD)/test_prc_boot \
           $(BUILD)/test_lcd
	./$(BUILD)/test_tracer
	./$(BUILD)/test_reset
	./$(BUILD)/test_cpu
	./$(BUILD)/test_isa
	./$(BUILD)/test_bank
	./$(BUILD)/test_exception
	./$(BUILD)/test_bus
	./$(BUILD)/test_loader
	./$(BUILD)/test_boot
	./$(BUILD)/test_report
	./$(BUILD)/test_display
	./$(BUILD)/test_input
	./$(BUILD)/test_audio
	./$(BUILD)/test_ptm
	./$(BUILD)/test_eeprom
	./$(BUILD)/test_eeprom_slots
	./$(BUILD)/test_save
	./$(BUILD)/test_fault_contract
	./$(BUILD)/test_handoff
	./$(BUILD)/test_rtc
	./$(BUILD)/test_rtc_halt
	./$(BUILD)/test_timer256
	./$(BUILD)/test_irq
	./$(BUILD)/test_irq_stub
	./$(BUILD)/test_prc
	./$(BUILD)/test_prc_probe
	./$(BUILD)/test_prc_boot
	./$(BUILD)/test_lcd

# PRC lane: the register-device latch, the map stage, the copy gate, the
# authored probe scenes and the direct LCD command/data path. It is the
# per-task quick command for Phase 7 and stays out of check-fast so that lane
# remains the fast CPU/runner gate.
prc-smoke: $(BUILD)/test_prc $(BUILD)/test_prc_probe $(BUILD)/test_prc_boot \
           $(BUILD)/test_lcd $(BUILD)/test_display
	./$(BUILD)/test_prc
	./$(BUILD)/test_prc_probe
	./$(BUILD)/test_prc_boot
	./$(BUILD)/test_lcd
	./$(BUILD)/test_display

# Audio/video lane: the PTM timebase, the 22,050 Hz sampler and window evidence,
# the report schema, and the authored scene's display/input/EEPROM/audio
# independence. It is the per-task quick command for Phase 8 and stays out of
# check-fast so that lane remains the fast CPU/runner gate. Later Phase 8 plans
# extend this list as their device binaries land.
av-smoke: $(BUILD)/test_ptm $(BUILD)/test_audio $(BUILD)/test_report \
          $(BUILD)/test_scenario $(BUILD)/test_input $(BUILD)/test_eeprom \
          $(BUILD)/test_eeprom_slots $(BUILD)/test_rtc \
          $(BUILD)/test_rtc_halt
	./$(BUILD)/test_ptm
	./$(BUILD)/test_audio
	./$(BUILD)/test_report
	./$(BUILD)/test_scenario
	./$(BUILD)/test_input
	./$(BUILD)/test_eeprom
	./$(BUILD)/test_eeprom_slots
	./$(BUILD)/test_rtc
	./$(BUILD)/test_rtc_halt

# Coverage manifest: derive the eight counts from the fact table and the
# committed vectors. A missing valid cell, an undefined cell with an exec
# vector, or zero execution fails. The full planted-case gate is
# tests/test_syn_coverage.sh; this target is the cheap membership check.
cpu-coverage: $(BUILD)/gen-vectors
	./$(BUILD)/gen-vectors --coverage tools/isa/s1c88_spec.inc \
	    tests/vectors/s1c88_syn.vec

# Fast CPU lane: the coverage manifest, the fact-table vector suite, the
# hand-computed CPU suite and the runner first-fault assertion. It stays under
# five seconds.
cpu-smoke: cpu-coverage $(BUILD)/test_isa $(BUILD)/test_cpu \
           $(BUILD)/test_runner $(BUILD)/test_bank $(BUILD)/test_exception \
           $(BUILD)/test_fault_contract $(BUILD)/test_rtc \
           $(BUILD)/test_timer256 $(BUILD)/test_irq $(BUILD)/test_irq_stub
	./$(BUILD)/test_isa
	./$(BUILD)/test_cpu
	./$(BUILD)/test_runner
	./$(BUILD)/test_bank
	./$(BUILD)/test_exception
	./$(BUILD)/test_fault_contract
	./$(BUILD)/test_rtc
	./$(BUILD)/test_timer256
	./$(BUILD)/test_irq
	./$(BUILD)/test_irq_stub

# Full mutant matrix: every test-only decoder mutation must make its suite
# fail, and the clean build must pass with no mutant flag. Slower than
# cpu-smoke; never part of check-fast or a shipped artifact.
cpu-mutant-check:
	sh tests/mutant_check.sh

# Phase 6 local handoff gate: the CI-safe self-test, the private-content gate
# and its self-test. The default handoff mode is local-only and refuses in CI,
# so it is never part of this target.
phase6-handoff-check: $(BUILD)/minibread $(BUILD)/test_handoff $(BUILD)/test_report
	sh tools/phase6-handoff.sh --self-test
	sh tools/check-private-content.sh
	sh tests/test_private_content.sh

# Phase 7 PRC evidence gate: the CI-safe provenance and counts-only record
# checks and the record-only self-test. The fixture-gate self-test joins with
# the authored fixtures. The local trace modes refuse in CI and stay out.
phase7-prc-trace-check: $(BUILD)/minibread
	sh tools/phase7-prc-trace.sh --record-check
	sh tools/phase7-prc-trace.sh --self-test
	sh tools/phase7-prc-trace.sh --self-test-fixtures

# Phase 8 audio/input/saves evidence gate: the CI-safe authored-fixture
# self-test and the counts-only record check. The local trace mode refuses in
# CI and stays out; the private 4,320-frame run is the plan 08-07 checkpoint.
phase8-av-trace-check: $(BUILD)/minibread $(BUILD)/test_ptm \
                       $(BUILD)/test_audio $(BUILD)/test_input \
                       $(BUILD)/test_eeprom $(BUILD)/test_eeprom_slots \
                       $(BUILD)/test_rtc $(BUILD)/test_rtc_halt
	sh tests/phase8-av-trace.sh

test-integration: test-unit $(BUILD)/test_faults $(BUILD)/test_runner \
                   $(BUILD)/test_scenario $(BUILD)/minibread
	./tests/run_tests.sh
	sh tests/prc_scene.sh
	sh tests/save_fresh_process.sh

# Build the clean and mutant runners, then prove every injected defect,
# including the deliberate CPU mutation, turns the expected check red.
planted-fault-check: test-unit $(BUILD)/minibread $(BUILD)/minibread-mutant
	./tests/planted_fault.sh

# Runner-level scenario: clean frames, determinism, fresh-process readback,
# malformed-input/save refusal and the four independent planted faults.
play-scenario: test-integration $(BUILD)/minibread $(BUILD)/test_report
	sh tests/play_scenario.sh

# Fast hygiene lane: the unit subset plus one clean runner witness, measured
# under five seconds by tools/check-fast.sh. It never runs the integration
# suite, the libretro artifact or the shell scenarios.
check-fast: $(BUILD)/test_tracer $(BUILD)/test_bus $(BUILD)/test_loader \
            $(BUILD)/test_report $(BUILD)/minibread
	./tools/check-fast.sh

# Also compile and link the shipped runner so the host boundary (file-size and
# CLI validation in src/main.c) is covered by the advertised check target.
# The fast CPU lane joins here; the slower mutant matrix stays out of check and
# runs from tools/check.sh and make cpu-mutant-check.
check: cpu-smoke test-unit test-integration $(BUILD)/minibread

# Local-only cartridge sweep: it reads the owner's private corpus under
# .local/ and is deliberately absent from check, check-fast and tools/check.sh.
sweep-local: $(BUILD)/minibread
	tools/sweep-local.sh

# --- Static library, staged install and the source tarball ----------------
# The archive holds the non-PIC core objects plus the report and save families.
# The runner's main.o is never included. report.o and save.o are host-boundary
# code, but every header installed under include/minibread/ must be backed by
# a symbol in the archive, so they ship together. The libretro adapter still
# links only CORE_OBJS and never report.o or save.o.
lib: $(BUILD)/libminibread.a

$(BUILD)/libminibread.a: $(CORE_OBJS) $(BUILD)/report.o $(BUILD)/save.o \
                         | $(BUILD)
	$(AR_CMD) $@ $^

# Stage the complete binary tree under DESTDIR/PREFIX. The pkg-config file is
# regenerated here so its prefix, libdir and includedir always match the
# overridden install locations.
install: $(BUILD)/minibread lib $(BUILD)/minibread.pc
	$(INSTALL) -d -m 755 "$(DESTDIR)$(BINDIR)"
	$(INSTALL) -d -m 755 "$(DESTDIR)$(LIBDIR)"
	$(INSTALL) -d -m 755 "$(DESTDIR)$(INCLUDEDIR)/minibread"
	$(INSTALL) -d -m 755 "$(DESTDIR)$(PKGCONFIGDIR)"
	$(INSTALL) -d -m 755 "$(DESTDIR)$(LICENSEDIR)"
	$(INSTALL) -m 755 "$(BUILD)/minibread" "$(DESTDIR)$(BINDIR)/minibread"
	$(INSTALL) -m 644 "$(BUILD)/libminibread.a" "$(DESTDIR)$(LIBDIR)/libminibread.a"
	$(INSTALL) -m 644 include/minibread/*.h "$(DESTDIR)$(INCLUDEDIR)/minibread/"
	$(INSTALL) -m 644 LICENSE "$(DESTDIR)$(LICENSEDIR)/LICENSE"
	$(INSTALL) -m 644 PROVENANCE.md "$(DESTDIR)$(LICENSEDIR)/PROVENANCE.md"
	sed -e 's|@PREFIX@|$(PREFIX)|g' -e 's|@LIBDIR@|$(LIBDIR)|g' \
	    -e 's|@INCLUDEDIR@|$(INCLUDEDIR)|g' -e 's|@VERSION@|$(VERSION)|g' \
	    minibread.pc.in > "$(DESTDIR)$(PKGCONFIGDIR)/minibread.pc"

# Stage the shared core and its matching generated .info.
install-core: libretro
	$(INSTALL) -d -m 755 "$(DESTDIR)$(CORE_DIR)"
	$(INSTALL) -d -m 755 "$(DESTDIR)$(CORE_INFO_DIR)"
	$(INSTALL) -d -m 755 "$(DESTDIR)$(LICENSEDIR)"
	$(INSTALL) -m 755 "$(LIBRETRO_ARTIFACT)" \
	    "$(DESTDIR)$(CORE_DIR)/$(notdir $(LIBRETRO_ARTIFACT))"
	$(INSTALL) -m 644 "$(LIBRETRO_INFO)" \
	    "$(DESTDIR)$(CORE_INFO_DIR)/minibread_libretro.info"
	$(INSTALL) -m 644 LICENSE "$(DESTDIR)$(LICENSEDIR)/LICENSE"
	$(INSTALL) -m 644 PROVENANCE.md "$(DESTDIR)$(LICENSEDIR)/PROVENANCE.md"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/minibread"
	rm -f "$(DESTDIR)$(LIBDIR)/libminibread.a"
	rm -f "$(DESTDIR)$(INCLUDEDIR)/minibread/"*.h
	rm -f "$(DESTDIR)$(PKGCONFIGDIR)/minibread.pc"
	rm -f "$(DESTDIR)$(CORE_DIR)/$(notdir $(LIBRETRO_ARTIFACT))"
	rm -f "$(DESTDIR)$(CORE_INFO_DIR)/minibread_libretro.info"
	rm -f "$(DESTDIR)$(LICENSEDIR)/LICENSE"
	rm -f "$(DESTDIR)$(LICENSEDIR)/PROVENANCE.md"

# The release input is the tagged commit, never a working-tree tar or a GitHub
# auto archive. git archive writes to a checked temporary file first, so a git
# failure cannot leave a truncated .tar.gz; gzip -9 -n drops the timestamp.
dist:
	@test "$$(git describe --tags --exact-match 2>/dev/null)" = "$(TAG)" \
	    || { printf '%s\n' "error: tag $(TAG) is required for make dist" >&2; exit 1; }
	@mkdir -p dist
	@set -eu; \
	    export LC_ALL=C TZ=UTC; \
	    umask 022; \
	    tmp=dist/minibread-$(VERSION).tar; \
	    trap 'rm -f "$$tmp"' EXIT HUP INT TERM; \
	    epoch=$$(git log -1 --format=%ct "$(TAG)" 2>/dev/null || true); \
	    if [ -n "$$epoch" ]; then export SOURCE_DATE_EPOCH="$$epoch"; fi; \
	    git archive --format=tar --prefix=minibread-$(VERSION)/ "$(TAG)" > "$$tmp"; \
	    gzip -9 -n -f "$$tmp"; \
	    rm -f "$$tmp"

# --- Release rehearsal ----------------------------------------------------
# The release bundle is built from the tagged source tarball, not the working
# tree: the recipe unpacks dist/minibread-$(VERSION).tar.gz and runs the
# tagged Makefile against it in a dedicated REPRO=1 build tree, so an
# uncommitted working tree cannot leak into the shipped bytes. A bundle
# carries only the CLI, the static library, the headers, the .pc file, the
# shared core, its matching .info, and the LICENSE and PROVENANCE.md notices:
# never fixtures, BIOS, ROMs, saves or anything named bios*.
DIST = dist
UNAME_M := $(shell uname -m)
ifeq ($(UNAME_S),Darwin)
RELEASE_PLATFORM := macos-$(UNAME_M)
else
RELEASE_PLATFORM := linux-$(UNAME_M)
endif
RELEASE_BUILD = $(BUILD)/release

# Both spellings run the same exact-artifact rehearsal. Release-only, not a
# per-PR check.
dist-check repro-check:
	sh tests/test_tarball_build.sh

release: dist
	@test "$(REPRO)" = "1" || { \
	    printf '%s\n' "error: make release requires REPRO=1" >&2; exit 1; }
	@command -v zip >/dev/null 2>&1 || { \
	    printf '%s\n' "error: zip is required for make release" >&2; exit 1; }
	@set -eu; \
	    export LC_ALL=C TZ=UTC; \
	    umask 022; \
	    srcroot="$(DIST)/release-src"; \
	    rm -rf "$$srcroot"; \
	    mkdir -p "$$srcroot"; \
	    trap 'rm -rf "$$srcroot"' EXIT HUP INT TERM; \
	    tar -xzf "$(DIST)/minibread-$(VERSION).tar.gz" -C "$$srcroot"; \
	    src="$$srcroot/minibread-$(VERSION)"; \
	    rm -rf "$(RELEASE_BUILD)"; \
	    $(MAKE) --no-print-directory -C "$$src" \
	        BUILD="$(CURDIR)/$(RELEASE_BUILD)" REPRO=1 \
	        "$(CURDIR)/$(RELEASE_BUILD)/minibread" lib libretro \
	        "$(CURDIR)/$(RELEASE_BUILD)/minibread.pc"; \
	    mkdir -p "$(DIST)"; \
	    stage="$(DIST)/stage"; \
	    rm -rf "$$stage"; \
	    mkdir -p "$$stage/minibread-$(VERSION)/bin" \
	             "$$stage/minibread-$(VERSION)/lib/pkgconfig" \
	             "$$stage/minibread-$(VERSION)/include/minibread"; \
	    $(INSTALL) -m 755 "$(RELEASE_BUILD)/minibread" \
	        "$$stage/minibread-$(VERSION)/bin/minibread"; \
	    $(INSTALL) -m 644 "$(RELEASE_BUILD)/libminibread.a" \
	        "$$stage/minibread-$(VERSION)/lib/libminibread.a"; \
	    $(INSTALL) -m 644 "$$src/include/minibread/"*.h \
	        "$$stage/minibread-$(VERSION)/include/minibread/"; \
	    $(INSTALL) -m 644 "$(RELEASE_BUILD)/minibread.pc" \
	        "$$stage/minibread-$(VERSION)/lib/pkgconfig/minibread.pc"; \
	    $(INSTALL) -m 644 "$$src/LICENSE" \
	        "$$stage/minibread-$(VERSION)/LICENSE"; \
	    $(INSTALL) -m 644 "$$src/PROVENANCE.md" \
	        "$$stage/minibread-$(VERSION)/PROVENANCE.md"; \
	    COPYFILE_DISABLE=1 tar -czf "$(DIST)/minibread-$(VERSION)-bin.tar.gz" \
	        -C "$$stage" "minibread-$(VERSION)"; \
	    rm -rf "$$stage"; \
	    $(INSTALL) -m 644 "$$src/LICENSE" "$(RELEASE_BUILD)/LICENSE"; \
	    $(INSTALL) -m 644 "$$src/PROVENANCE.md" "$(RELEASE_BUILD)/PROVENANCE.md"; \
	    rm -f "$(DIST)/minibread_libretro-$(VERSION)-$(RELEASE_PLATFORM).zip"; \
	    ( cd "$(RELEASE_BUILD)" && zip -X -q \
	        "$(CURDIR)/$(DIST)/minibread_libretro-$(VERSION)-$(RELEASE_PLATFORM).zip" \
	        "$(notdir $(LIBRETRO_ARTIFACT))" "$(notdir $(LIBRETRO_INFO))" \
	        LICENSE PROVENANCE.md ); \
	    cp "$(RELEASE_BUILD)/minibread_libretro.info" \
	        "$(DIST)/minibread_libretro.info"; \
	    if command -v sha256sum >/dev/null 2>&1; then hash=sha256sum; \
	    else hash='shasum -a 256'; fi; \
	    ( cd "$(DIST)" && $$hash "minibread-$(VERSION).tar.gz" \
	        "minibread-$(VERSION)-bin.tar.gz" \
	        "minibread_libretro-$(VERSION)-$(RELEASE_PLATFORM).zip" \
	        minibread_libretro.info > SHA256SUMS ); \
	    ld_desc=$$(ld --version 2>/dev/null | head -n 1); \
	    if [ -z "$$ld_desc" ]; then ld_desc=$$(ld -v 2>&1 | head -n 1); fi; \
	    { \
	        printf 'VERSION: %s\n' "$(VERSION)"; \
	        printf 'SOURCE_COMMIT: %s\n' "$$(git rev-parse HEAD)"; \
	        printf 'SOURCE_DATE_EPOCH: %s\n' \
	            "$$(git log -1 --format=%ct "$(TAG)")"; \
	        printf 'HOST: %s\n' "$$(uname -srm)"; \
	        printf 'CC: %s\n' "$$($(CC) --version 2>/dev/null | head -n 1)"; \
	        printf 'MAKE: %s\n' "$$(make --version 2>/dev/null | head -n 1)"; \
	        printf 'LD: %s\n' "$$ld_desc"; \
	    } > "$(DIST)/MANIFEST"

clean:
	rm -rf $(BUILD)

.PHONY: all test-tracer test-unit test-integration planted-fault-check \
        play-scenario check check-fast sweep-local libretro test-libretro \
        cpu-smoke cpu-coverage cpu-vectors cpu-vectors-check cpu-mutant-check \
        prc-smoke av-smoke phase6-handoff-check phase7-prc-trace-check \
        phase8-av-trace-check \
        lib install \
        install-core uninstall dist dist-check repro-check release clean
