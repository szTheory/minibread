#ifndef MB_MACHINE_H
#define MB_MACHINE_H

#include <stdbool.h>
#include <stdint.h>

#include "profile.h"
#include "boot.h"
#include "bus.h"
#include "cart.h"
#include "cpu.h"
#include "display.h"
#include "lcd.h"
#include "prc.h"
#include "input.h"
#include "audio.h"
#include "eeprom.h"
#include "rtc.h"
#include "timer256.h"
#include "ptm.h"
#include "irq.h"

/* Bound on the retained per-frame CRC32 ring (covers the 120-frame window). */
#define MB_FRAME_HASH_CAP 128u

/*
 * Evidence class (D-14): a closed set naming what produced a report. Authored
 * fixtures are SYN; a reference-emulator comparison is REF; actual hardware is
 * HW; an installed frontend is FRONTEND; the owner's local stock-BIOS plus
 * retail-cartridge trace is LOCAL. The runner sets it explicitly with
 * --evidence and never infers it from a path or a hash. It is a tag only:
 * Phase 9 classifies the rungs and this schema does not.
 */
typedef enum {
    MB_EVIDENCE_SYN = 0,
    MB_EVIDENCE_REF,
    MB_EVIDENCE_HW,
    MB_EVIDENCE_FRONTEND,
    MB_EVIDENCE_LOCAL
} mb_evidence_class;

/*
 * The stock-BIOS handoff snapshot (D-09). The machine latches it exactly once
 * when the guest reaches MB_CART_VECTOR_ADDR from a non-fast boot after at
 * least one retired instruction. Every field is the guest state at the
 * handoff boundary, captured before any IRQ service. mb_machine_reset clears
 * the latch so a reset-then-run cannot inherit a previous one.
 *
 * The complete declared stock state is SP=$2000, B=startup keypad ($FF with
 * no key held), A=$FF (RemainingPlays), BR=0, HL=0, SC=$80, RAM $1000-$1FFF
 * cleared, $2080=0, $2081=$07 and cartridge type 0 (retail) from $2001 bits
 * 3-0. $C0 is the declared fast-boot SC only, never the stock handoff.
 */
typedef struct {
    bool reached;
    uint64_t cycles;
    uint16_t instr_pc;
    uint16_t sp;
    uint8_t b;
    uint8_t a;
    uint8_t br;
    uint16_t hl;
    uint8_t sc;
    uint8_t cb;
    uint8_t nb;
    bool ram_cleared;
    uint8_t prc_mode;
    uint8_t prc_rate;
    uint8_t cart_type;
    uint8_t cart_type_raw;
} mb_handoff;

/*
 * mb_machine is non-copyable: it embeds the bus region table, its own RAM and
 * register arrays, and device context pointers that point back into the same
 * instance. A struct copy would leave the copy's bus and devices addressing the
 * original, so savestates are unsupported; construct a fresh instance instead.
 *
 * The authoritative cartridge-marker latch is m->bus.marker_written. There is
 * deliberately no duplicate machine-level field: a second writer could diverge
 * from the bus copy that the marker write actually sets.
 */
typedef struct {
    mb_cpu cpu;
    mb_bus bus;
    uint8_t ram[MB_RAM_SIZE];   /* per-instance; never file-static or global */
    uint8_t regs[MB_REG_SIZE];  /* per-instance; never file-static or global */
    mb_display display;
    /*
     * PRC register device over $2080-$208A. It stores through to regs[], so
     * the handoff capture, the report and fast boot keep one authority.
     */
    mb_prc prc;
    /*
     * Direct LCD command/data device over $20FE-$20FF. The stock BIOS clears
     * the panel and turns the display on through this path before the PRC copy
     * stage is enabled.
     */
    mb_lcd lcd;
    /*
     * The keypad latch, the writable $2050 edge byte and the per-key raised
     * mask. The boundary forwards every raised bit to its declared keypad
     * vector and clears the mask, exactly as the PTM and timer masks are
     * forwarded; the existing $2025/$2029 controller bytes gate delivery.
     */
    mb_input input;
    mb_audio audio;
    mb_eeprom eeprom;
    /*
     * Runner-set save evidence. The core never reads a file: src/main.c loads
     * before reset, computes the raw 8 KiB payload CRC32 after a successful
     * load and before reset, and computes the after hash before the store.
     * Both hashes cover the raw payload, never the 14-byte MBSV container.
     */
    bool save_loaded;
    uint32_t eeprom_before_crc32;
    uint32_t eeprom_after_crc32;
    bool have_eeprom_hashes;
    /* Explicit boot mode (D-08); always reported and never inferred. */
    mb_boot_mode boot_mode;
    /* Explicit evidence class; defaults to SYN and is set only by the runner. */
    mb_evidence_class evidence;
    /*
     * Stored stock-BIOS identity detail. Every report boolean is read from
     * this struct; fast boot leaves it checked=false/result=unknown, so a
     * fast run can never report a stock identity.
     */
    mb_bios_identity_detail bios_identity;
    /* Resolved by the loader and reported as cart_layout; never inferred. */
    mb_cart_layout cart_layout;
    /* BIOS-to-cartridge handoff latch; cleared by reset, never set in fast mode. */
    mb_handoff handoff;
    /* When set, the boundary capture stops the run with MB_STOP_HANDOFF_REACHED. */
    bool stop_at_handoff;
    /*
     * Retail-mode count of reads that no device, region or cartridge decode
     * served. The bus increments it through a pointer; authored/preview mode
     * faults on the same read, so this stays zero.
     */
    uint64_t unmodeled_reads;
    uint32_t frame_index;
    uint64_t next_frame_cycle;  /* zero after reset; the next run arms it */
    uint32_t frame_limit;
    bool frames_limited;
    /*
     * Per-frame CRC32 ring. The frame tick stores one hash per rendered frame;
     * 128 entries cover the 120-frame attribution window. A ring keeps the
     * frame tick pure and needs no host callback.
     */
    uint32_t frame_hashes[MB_FRAME_HASH_CAP];
    uint32_t frame_hash_count;
    /*
     * The RTC is the single seconds authority: its embedded counter replaces
     * the retired machine-level seconds/next-cycle/enabled fields, so the bus
     * device and the advance path can never disagree.
     */
    mb_rtc rtc;
    /*
     * The clock a consumer keeps between sessions: byte 0 is 1 once the guest
     * has marked it set, bytes 1-3 are the seconds, little-endian. A cold boot
     * clears both in the hardware, so the record is applied again at handoff.
     */
    uint8_t clock_record[MB_CLOCK_RECORD_SIZE];
    /*
     * The 256 Hz clock timer and the factor mask it raised since the last
     * boundary. The boundary forwards each bit to the PM controller and clears
     * the mask; the timer module itself has no controller dependency.
     */
    mb_timer256 timer256;
    uint8_t timer_raised;
    /*
     * The PTM timebase and the factor mask it raised since the last boundary.
     * It stores through to regs[] and drives the 22,050 Hz audio sampler; the
     * boundary forwards every unit/channel bit to its declared PM-controller
     * vector and clears the mask, exactly as the 256 Hz timer mask is
     * forwarded.
     */
    mb_ptm ptm;
    uint16_t ptm_raised;
    /*
     * The PM interrupt controller. The machine owns it and registers it as a
     * device at $2020-$202A; the CPU keeps only its entry/return state.
     */
    mb_irq irq;
    uint64_t budget;
    uint16_t instr_pc;
    mb_fault fault;
} mb_machine;

/*
 * Layout-aware construction. FULL requires exactly MB_RETAIL_CART_SIZE bytes:
 * the image is indexed by cartridge address (file offset == cartridge
 * address), the linear window starts at MB_CART_BASE with the header at
 * MB_CART_HEADER_OFFSET, and the masked 21-bit mirror is enabled. TRIMMED and
 * every other value keep the Phase 1 window mapping with no mirror, so the
 * authored witness path is byte-identical.
 *
 * Bind caller-owned BIOS and cartridge buffers and map the per-instance RAM
 * and register arrays. bios must point to at least bios_len bytes (and at
 * least MB_BIOS_SIZE); cart must point to at least max(cart_len, MB_CART_SIZE)
 * bytes so the declared minimum cartridge window is always addressable.
 * Callers zero-fill the backing buffers. On any failure the machine is
 * cleared and false is returned, so no partial mapping survives.
 */
bool mb_machine_init_cart(mb_machine *m, uint8_t *bios, size_t bios_len,
                          uint8_t *cart, size_t cart_len,
                          mb_cart_layout layout);

/*
 * Phase 1-3 wrapper: layout-aware construction with MB_CART_LAYOUT_TRIMMED,
 * so every existing call site and the 44-cycle witness are unchanged.
 */
bool mb_machine_init_sized(mb_machine *m, uint8_t *bios, size_t bios_len,
                           uint8_t *cart, size_t cart_len);

/*
 * Convenience wrapper for the Phase 1 call sites: sized with MB_BIOS_SIZE and
 * MB_CART_SIZE, so the short-fixture window is unchanged.
 */
bool mb_machine_init(mb_machine *m, uint8_t *bios, uint8_t *cart);

/*
 * Inject the starting RTC seconds into the embedded counter. The value
 * survives mb_machine_reset and is then advanced from guest bus cycles only;
 * the core never reads a host clock.
 */
void mb_machine_set_rtc(mb_machine *m, uint32_t seconds);

/*
 * Boot with the clock already set at these seconds. Fills clock_record; a
 * consumer that stored a record copies it into clock_record instead. Either
 * works until the handoff (stock boot) or the next reset.
 */
void mb_machine_restore_clock(mb_machine *m, uint32_t seconds);

/* Set the explicit boot mode reported by the machine. */
void mb_machine_set_boot_mode(mb_machine *m, mb_boot_mode mode);

/*
 * Store the stock-BIOS identity detail the report reads. A NULL detail resets
 * it to checked=false/result=unknown.
 */
void mb_machine_set_bios_identity(mb_machine *m,
                                  const mb_bios_identity_detail *detail);

/*
 * Fast boot (D-08): the labelled diagnostic exception. Clear RAM, load the
 * declared post-BIOS register state from the profile constants, set the two
 * PRC register bytes, and enter the cartridge at MB_CART_VECTOR_ADDR. It
 * never reads the reset vector and records no BIOS identity. The EEPROM array
 * is preserved exactly as reset preserves it.
 */
void mb_machine_fast_boot(mb_machine *m);

/*
 * Read the reset vector and load the CPU reset state. If the vector is
 * unreadable, record an illegal_access fault at MB_RESET_VECTOR_ADDR instead
 * of silently executing from address 0.
 */
void mb_machine_reset(mb_machine *m);

/*
 * Test-only synthetic exception entry (CPU-03). Latch a pending request for
 * the vector-table address 00kk with the I1:I0 level (0 IRQ1, 1 IRQ2,
 * 2 IRQ3, 3 NMI). The run loop samples it at the next instruction boundary,
 * before the next fetch, so the conformance tests can drive the CPU-level
 * exception sequence without the Phase 6 PM interrupt controller. A request
 * latched while an NB/SC-writing instruction runs is deferred one boundary.
 */
void mb_machine_inject_irq(mb_machine *m, uint16_t vector, uint8_t level);

/*
 * Run until the marker latches, the budget is spent, the declared frame limit
 * is reached, or the first fault. When frames_limited is set and
 * next_frame_cycle is zero (the state mb_machine_reset leaves), the run arms
 * the boundary to MB_BUS_CYCLES_PER_FRAME, so a caller only sets frames_limited
 * and frame_limit.
 */
mb_stop_reason mb_machine_run(mb_machine *m);

/*
 * Execute exactly one declared frame and return MB_STOP_FRAMES_ELAPSED (or the
 * first fault). Unlike mb_machine_run, the frame-complete return is
 * non-sticky: a later call clears it and runs the next frame, so a consumer
 * that steps once per frontend frame sees advancing video and audio.
 * MB_STOP_UNSUPPORTED_OPCODE and MB_STOP_ILLEGAL_ACCESS remain sticky and are
 * returned unchanged on every call. The run-level frame_limit guard does not
 * apply here. When next_frame_cycle is zero (the state mb_machine_reset
 * leaves), the first call arms it to MB_BUS_CYCLES_PER_FRAME.
 */
mb_stop_reason mb_machine_step_frame(mb_machine *m);

/*
 * Set the pressed state of all MB_BTN_COUNT buttons from the mask bits (bit i
 * maps to button i) and latch the active-low keypad byte. Call it before
 * mb_machine_step_frame so the scripted press reaches the frame being run
 * instead of arriving one frame late.
 */
void mb_machine_set_buttons(mb_machine *m, uint8_t mask);

/*
 * Render the current frame immediately through the same PRC_MODE-derived
 * stage selection as the frame tick. The runner calls this before a
 * --frame-out write when the run stopped before rendering any frame, so the
 * artifact reflects the machine state instead of a blank buffer. It does not
 * add an entry to the per-frame hash ring.
 */
void mb_machine_render_now(mb_machine *m);

#endif /* MB_MACHINE_H */
