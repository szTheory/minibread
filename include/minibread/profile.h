#ifndef MB_PROFILE_H
#define MB_PROFILE_H

/*
 * MiniBread declared machine profile.
 *
 * This file is the single source of truth for the authored address map,
 * reset entry, cartridge marker, stack page and cycle budget. The values
 * are a declared profile, not a hardware-verified description of any
 * retail system. Cycle values used by the core are declared bus cycles.
 *
 * Register naming: the Epson S1C88 Core CPU Manual names the registers
 * BR, EP, IX, IY, CB, NB, SC and CC. Community documentation uses the
 * aliases N, I, X, Y, V, U, F and E. The mapping is:
 *   BR = N, EP = I, IX = X, IY = Y, CB = V, NB = U, SC = F, CC = E.
 */

/*
 * Code-bank composition (D-05). Epson S1C88 Core CPU Manual section 2.3.2
 * page 13 and Fig. 2.3.2.1: the common area $0000-$7FFF is fixed to bank 0,
 * while the bank area $8000-$FFFF composes (CB << 15) | PC[14:0]. These are
 * the declared code-bank composition used by the core, not a
 * hardware-verified description of any retail system.
 */
#define MB_CODE_AREA_BASE 0x8000u
#define MB_CODE_BANK_SHIFT 15u

/* Address map. */
#define MB_BIOS_BASE 0x0000u
#define MB_BIOS_SIZE 4096u
#define MB_RAM_BASE 0x1000u
#define MB_RAM_SIZE 4096u
#define MB_REG_BASE 0x2000u
#define MB_REG_SIZE 256u
#define MB_CART_BASE 0x2100u
#define MB_CART_SIZE 256u

/*
 * Declared full-address-space cartridge seam (D-07). These are declared
 * profile values describing the documented layout: a retail image is indexed
 * by cartridge address (file offset == cartridge address, header at
 * 0x2100), the internal 24-bit address is masked to 21 external bits for
 * cartridge decode, and the first 0x2100 bytes are reachable only through
 * mirrors at 0x200000 and above. They are not a hardware-verified
 * description of any retail system.
 */
#define MB_BUS_ADDR_MASK 0x1FFFFFu
#define MB_CART_MIRROR_BASE 0x200000u
#define MB_CART_HEADER_OFFSET 0x2100u
#define MB_RETAIL_CART_SIZE 524288u
#define MB_CART_HEADER_DISCRIMINATOR_OFFSET 0xA4u

/*
 * Reset and authored entry points. The authored BIOS jumps to
 * MB_CART_VECTOR_ADDR, the executable handoff just past the cartridge magic.
 */
#define MB_RESET_VECTOR_ADDR 0x0000u
#define MB_BIOS_ENTRY 0x0010u
#define MB_CART_VECTOR_ADDR 0x2102u

/*
 * Declared fast-boot state (D-08). Fast boot is a labelled diagnostic that
 * enters the cartridge at MB_CART_VECTOR_ADDR with this post-BIOS register
 * and register-window state. Every value is a declared profile value, not a
 * hardware-verified description of any retail system.
 */
#define MB_FAST_BOOT_SP 0x2000u
#define MB_FAST_BOOT_B 0xFFu
#define MB_FAST_BOOT_A 0xFFu
#define MB_FAST_BOOT_BR 0x00u
#define MB_FAST_BOOT_HL 0x0000u
#define MB_FAST_BOOT_SC 0xC0u
#define MB_FAST_BOOT_PRC_MODE 0x00u
#define MB_FAST_BOOT_PRC_RATE 0x07u

/* Declared cartridge marker. The bus latches a write to this address. */
#define MB_CART_MARKER_ADDR 0x21FFu
#define MB_CART_MARKER_VALUE 0xA5u

/* Declared stack page: extends the 16-bit SP to the full bus address. */
#define MB_STACK_PAGE 0x00u

/* Default run bound: 1,000,000 bus cycles (declared profile). */
#define MB_DEFAULT_CYCLE_BUDGET 1000000u

/* Minimum cartridge header length accepted by the loader (Plan 01-03). */
#define MB_CART_MIN_SIZE 0xD0u

/*
 * Stock-BIOS structural identity (D-08). These are declared check offsets,
 * not a copy of any firmware: the image must be exactly 4096 bytes, the
 * little-endian word at offset 0 must be the reset entry, and the header
 * discriminator must sit at 0x0E1A. A FreeBIOS-like image omits that
 * discriminator and is rejected structurally; no firmware hash is used.
 */
#define MB_BIOS_IDENTITY_SIZE 4096u
#define MB_BIOS_RESET_WORD 0x009Au
#define MB_BIOS_DISCRIMINATOR_OFFSET 0x0E1Au

/*
 * Phase 2 declared profile.
 *
 * Every value below is a declared profile value for the authored machine,
 * not a hardware-verified description of any retail system. The Pokémon-Mini
 * register map, display layout and timing are community reverse-engineering;
 * they are recorded here as testable assumptions, not vendor facts.
 *
 * The PRC_MODE map-enable bit is no longer a free choice: the stock BIOS
 * writes $2080=$02 at $00D0, which pins map enable on bit 1 (0x02). The
 * earlier "bit 1 or bit 2" disagreement is therefore resolved in favour of
 * bit 1. Likewise $2087 is the low byte of the 24-bit sprite-base register
 * at $2087-$2089, not scroll Y; the scroll pair is $2085 (Y) and $2086 (X).
 * These remain declared, testable assumptions, not vendor facts.
 */

/*
 * Cartridge buffer capacity. The full retail layout is 512 KiB; a trimmed
 * image is still mapped from MB_CART_BASE upward with the Phase 1 minimum
 * window.
 */
#define MB_CART_MAX_SIZE 524288u

/* Display: one 96x64 1-bit panel and its guest-visible frame buffer. */
#define MB_DISPLAY_WIDTH 96u
#define MB_DISPLAY_HEIGHT 64u
#define MB_FRAMEBUFFER_BASE 0x1000u
#define MB_FRAMEBUFFER_SIZE 768u
#define MB_TILEMAP_BASE 0x1360u
#define MB_TILE_BYTES 8u

/* OAM: 24 entries of four bytes at $1300-$135F (declared profile). */
#define MB_OAM_BASE 0x1300u
#define MB_OAM_ENTRIES 24u
#define MB_OAM_ENTRY_BYTES 4u

/* Sprites: 16x16 built from eight 64-byte tile groups (declared profile). */
#define MB_SPRITE_TILE_BYTES 64u
#define MB_SPRITE_SIZE 16u
#define MB_SPRITE_ORIGIN 16u

/*
 * OAM flag bits (declared profile): bit 3 enables the sprite, bit 2 inverts
 * its data, bit 1 is the vertical flip and bit 0 the horizontal flip. The
 * shifted wiki table that places these under bits 6-3 is a recorded
 * disagreement; the pinned map is measured by the authored probe and the OAM
 * flag histogram.
 */
#define MB_SPRITE_FLAG_HFLIP 0x01u
#define MB_SPRITE_FLAG_VFLIP 0x02u
#define MB_SPRITE_FLAG_INVERT 0x04u
#define MB_SPRITE_FLAG_ENABLE 0x08u

/*
 * The only map mode Phase 2 renders is mode 0: a 12x16 tile map with the
 * visible 12x8 window, no scroll, no sprites and no inversion. A tile is
 * 8x8 1 bpp: eight bytes, one per column, LSB = the top pixel. The map entry
 * at MB_TILEMAP_BASE + row*12 + column selects a tile at PRC_MAP + index*8.
 * Both the tile format and the map layout are cited community facts; the
 * hardware frame-buffer formula remains a declared profile value.
 */
#define MB_PRC_MAP_MASK 0xFFFFFFu

/* PRC registers in the declared register window ($2080-$208A, 11 bytes). */
#define MB_PRC_BASE 0x2080u
#define MB_PRC_REG_SIZE 11u
#define MB_PRC_MODE_ADDR 0x2080u
#define MB_PRC_RATE_ADDR 0x2081u
#define MB_PRC_MAP_ADDR 0x2082u
#define MB_PRC_SCROLL_Y_ADDR 0x2085u
#define MB_PRC_SCROLL_X_ADDR 0x2086u
/* $2087-$2089: 24-bit little-endian sprite tile-graphic base. */
#define MB_PRC_SPR_ADDR 0x2087u
#define MB_PRC_CNT_ADDR 0x208Au
#define MB_PRC_MODE_INVERT 0x01u
#define MB_PRC_MODE_MAP_ENABLE 0x02u
#define MB_PRC_MODE_SPRITES 0x04u
#define MB_PRC_MODE_LCD_ENABLE 0x08u
#define MB_PRC_MODE_SIZE_SHIFT 4u
#define MB_PRC_MODE_SIZE_MASK 0x30u

/*
 * Declared cadence. The canonical unit is the bus cycle: 1 bus cycle = 4
 * states = 2 clocks. The CPU is treated as 4 MHz and the panel as 72 frames
 * per second; 27,778 bus cycles per frame is the declared profile value (the
 * community figure is about 27,817 bus cycles, or about 55,634 clocks, per
 * frame), so no hardware timing accuracy is claimed. The retired 55,556 value
 * counted clocks, not bus cycles, and gave the guest twice the intended
 * instruction budget.
 */
/* MB_FPS: frames per second (declared profile). */
#define MB_FPS 72u
/* MB_BUS_CYCLES_PER_FRAME: bus cycles per frame (declared profile). */
#define MB_BUS_CYCLES_PER_FRAME 27778u
/* MB_CYCLES_PER_SECOND: bus cycles per second, derived from the frame unit. */
#define MB_CYCLES_PER_SECOND (MB_BUS_CYCLES_PER_FRAME * MB_FPS)

/*
 * External exception acceptance cost (declared profile, D-01). Epson S1C88
 * Core CPU Manual section 3.5.4 (Figs. 3.5.4.2-3.5.4.5) shows the acceptance
 * sequence as four push bus cycles (CB, PC(H), PC(L), SC) plus two
 * vector-read bus cycles, for six bus cycles. The handler's first instruction
 * fetch is excluded from this constant and is charged as that instruction's
 * own cost, so a handler NOP adds its documented 2 bus cycles on top. The
 * value is a declared constant to verify against the REF differential or
 * hardware; it is not a hardware-verified count.
 */
#define MB_EXCEPTION_ENTRY_BUS_CYCLES 6u

/* Declared audio output: signed 16-bit mono with headroom below full scale. */
/* MB_AUDIO_RATE: samples per second (declared profile). */
#define MB_AUDIO_RATE 22050u
#define MB_AUDIO_AMP 16384
/* MB_AUDIO_MAX_FRAMES: frames of output bound (declared profile). */
#define MB_AUDIO_MAX_FRAMES 4320u

/*
 * Worst-case sample buffer for MB_AUDIO_MAX_FRAMES. The 22,050 Hz sampler
 * emits at most one extra sample per declared frame beyond the exact
 * rate/frame ratio, so the declared rate over the declared frame bound plus
 * one sample per frame is a hard upper bound: 22050 * 4320 / 72 + 4320 =
 * 1,327,320 samples. The runner's --audio-out path caps --frames at
 * MB_AUDIO_MAX_FRAMES, so this buffer can never overflow.
 *
 * Unit: samples.
 */
#define MB_AUDIO_MAX_SAMPLES \
    (MB_AUDIO_RATE * MB_AUDIO_MAX_FRAMES / MB_FPS + MB_AUDIO_MAX_FRAMES)

/*
 * Audio window evidence (declared profile, D-03/D-14). A window closes after
 * every MB_AUDIO_WINDOW_FRAMES declared frames; 4,320 frames yield exactly 60
 * windows. Each window records its sample count, peak absolute sample, integer
 * mean absolute amplitude, zero-crossing count, clip count and clip permille.
 * At most MB_AUDIO_WINDOW_CAP closed windows are retained; the total closed
 * count is kept separately. The thresholds classify a window for the Phase 9
 * predicate; this phase only emits the counts.
 */
#define MB_AUDIO_WINDOW_FRAMES 72u
#define MB_AUDIO_WINDOW_CAP 64u
#define MB_AUDIO_ACTIVE_MEAN_ABS 128u
#define MB_AUDIO_AUDIBLE_MEAN_ABS 1024u
#define MB_AUDIO_MIN_DISTINCT_ZCR 2u
#define MB_AUDIO_MAX_CLIP_PERMILLE 1u

/* Declared input register. */
#define MB_KEYPAD_ADDR 0x2052u
/* Declared keypad IRQ-edge register (plan 08-03 consumes it). */
#define MB_KEYPAD_EDGE_ADDR 0x2050u

/*
 * Declared keypad per-key interrupt vectors (D-04). Bit 7 is Power and maps
 * to $2A; bits 6..0 map to $2C, $2E, $30, $32, $34, $36 and $38 in that order,
 * matching the existing controller table. The $2050 edge byte selects, per
 * key, the transition that raises the vector: a clear bit selects the falling
 * (press) edge and a set bit selects the rising (release) edge. These are
 * declared profile values, not vendor facts.
 */
#define MB_KEYPAD_VECTOR_POWER 0x2Au
#define MB_KEYPAD_VECTOR_RIGHT 0x2Cu
#define MB_KEYPAD_VECTOR_LEFT 0x2Eu
#define MB_KEYPAD_VECTOR_DOWN 0x30u
#define MB_KEYPAD_VECTOR_UP 0x32u
#define MB_KEYPAD_VECTOR_C 0x34u
#define MB_KEYPAD_VECTOR_B 0x36u
#define MB_KEYPAD_VECTOR_A 0x38u

/* Declared serial EEPROM: 8 KiB, 32-byte page, 13-bit address. */
#define MB_EEPROM_SIZE 8192u
#define MB_EEPROM_PAGE 32u
#define MB_EEPROM_ADDR_MASK 0x1FFFu

/*
 * The EEPROM self-timed write window, in bus cycles.
 *
 * The cited community page gives no write-cycle duration, so this is a
 * declared profile value calibrated from the local title trace (D-09, D-15).
 * It starts at 4,096 bus cycles (~2 ms at 2,000,016 bus cycles/s), short
 * enough that the title's 36-poll loop completes inside one frame. It may
 * only be shortened to fit that budget, never lengthened past it. The busy
 * window advances per instruction from advance_devices, not at the frame
 * tick, so a poll loop inside one frame sees it elapse.
 *
 * Unit: bus cycles.
 */
#define MB_EEPROM_WRITE_BUSY_BUS_CYCLES 4096u
#define MB_IO_DIR_ADDR 0x2060u
#define MB_IO_DATA_ADDR 0x2061u
#define MB_EEPROM_SDA_BIT 0x04u
#define MB_EEPROM_SCL_BIT 0x08u

/* Declared audio control registers. */
#define MB_AUD_VOL_ADDR 0x2071u
#define MB_AUD_CTRL_ADDR 0x2070u

/* Declared Timer 3 preset/pivot registers and clock. */
#define MB_TMR3_PRESET_LO_ADDR 0x204Au
#define MB_TMR3_PRESET_HI_ADDR 0x204Bu
#define MB_TMR3_PIVOT_LO_ADDR 0x204Cu
#define MB_TMR3_PIVOT_HI_ADDR 0x204Du
/* MB_TIMER3_CLOCK_HZ: clocks per second (declared profile, not bus cycles). */
#define MB_TIMER3_CLOCK_HZ 2000000u

/*
 * Declared programmable timer module (PTM) map, $2018-$204F.
 *
 * The PTM is ONE bus device over the whole range; the machine registers eight
 * devices in total (MB_BUS_MAX_DEVICES stays 8). It holds three units, each
 * with a low and a high 8-bit channel:
 *
 *   TMR1 / PTM_A: SCALE $2018, OSC $2019, block $2030-$2037
 *   TMR2 / PTM_B: SCALE $201A, OSC $201B, block $2038-$203F
 *   TMR3 / PTM_C: SCALE $201C, OSC $201D, block $2048-$204F
 *
 * Each block is CTRL_L, CTRL_H, PRE_L, PRE_H, PVT_L, PVT_H, CNT_L, CNT_H.
 * $2040-$2047 is the Phase 6 256 Hz timer and unused space, so unit 2's block
 * is at $2048, not a simple stride from $2030. The PTM device returns PASS for
 * $2020-$202A (PM interrupt controller) and $2040-$2041 (256 Hz timer), so the
 * earlier devices keep their ranges.
 *
 * Clock selection: the OSC register's PRTF bit selects the 32.768 kHz crystal
 * (PRTF=1) or the 4 MHz oscillator (PRTF=0). The PST field selects a
 * prescaler. The rates are declared profile values from the cited community
 * timer tables; the two community sources disagree on the PST/PTRUN bit
 * positions, so the chosen layout below is declared, not vendor-verified.
 * TMR1's OSC register also holds the global oscillator enables (bit 5 for the
 * 32.768 kHz crystal, bit 6 for the 4 MHz oscillator); a cleared enable stops
 * every unit that selected that clock.
 */
#define MB_PTM_BASE 0x2018u
#define MB_PTM_REG_SIZE 0x38u
#define MB_PTM_UNIT_COUNT 3u

#define MB_PTM_UNIT0_SCALE_ADDR 0x2018u
#define MB_PTM_UNIT0_OSC_ADDR 0x2019u
#define MB_PTM_UNIT1_SCALE_ADDR 0x201Au
#define MB_PTM_UNIT1_OSC_ADDR 0x201Bu
#define MB_PTM_UNIT2_SCALE_ADDR 0x201Cu
#define MB_PTM_UNIT2_OSC_ADDR 0x201Du

#define MB_PTM_UNIT0_BLOCK 0x2030u
#define MB_PTM_UNIT1_BLOCK 0x2038u
#define MB_PTM_UNIT2_BLOCK 0x2048u
#define MB_PTM_CTRL_L_OFF 0x00u
#define MB_PTM_CTRL_H_OFF 0x01u
#define MB_PTM_PRE_L_OFF 0x02u
#define MB_PTM_PRE_H_OFF 0x03u
#define MB_PTM_PVT_L_OFF 0x04u
#define MB_PTM_PVT_H_OFF 0x05u
#define MB_PTM_CNT_L_OFF 0x06u
#define MB_PTM_CNT_H_OFF 0x07u

/* Declared clock constants; branch on frequency names, never an OSC number. */
#define MB_CLK_32K 32768u
#define MB_CLK_4M 4000000u

/*
 * Declared SCALE layout (the chosen starting layout, source conflict C1).
 *
 * The timers page places the 3-bit PST field at bits 0-2 and PRPRT at bit 3;
 * the registers page places a 2-bit PST field at bits 3-2 and PRPRT at bit 4.
 * The declared field is the timers-page 3-bit PST because it is the only one
 * that can encode the cited eight-rate prescaler table the engine uses; the
 * registers-page 2-bit field is the rejected alternate. The control layout
 * below follows the registers page. Plan 08-02's authored probe proves the
 * declared field in both directions and the local title trace pins the real
 * one. These are declared profile values, not vendor facts.
 */
#define MB_PTM_SCALE_PST_SHIFT 0u
#define MB_PTM_SCALE_PST_MASK 0x07u
#define MB_PTM_SCALE_PRPRT 0x08u
/* Rejected alternate SCALE layout (registers page): PST bits 3-2, PRPRT bit 4. */
#define MB_PTM_SCALE_PST_ALT_SHIFT 2u
#define MB_PTM_SCALE_PST_ALT_MASK 0x0Cu
#define MB_PTM_SCALE_PRPRT_ALT 0x10u

/* OSC register: bit 3 selects the 32.768 kHz crystal (clear = 4 MHz). */
#define MB_PTM_OSC_PRTF 0x08u
/* TMR1 OSC global oscillator enables: bit 5 crystal, bit 6 4 MHz. */
#define MB_PTM_OSC1_EN 0x20u
#define MB_PTM_OSC3_EN 0x40u

/*
 * Declared control bit positions. The registers-page starting layout is
 * chosen: MODE16 in CTRL_L bit 7, PTRUN bit 4, PSET bit 3, PTOUT bit 2 and
 * CKSEL bit 0. The timers page places PTRUN at bit 2; plan 08-02's authored
 * probe and the title trace pin the winner. Only PTRUN is exercised for the
 * Phase 8 audio path. PSET, PTOUT and CKSEL are stored as written but not
 * modeled; the provenance record marks them stored-not-modeled.
 */
#define MB_PTM_CTRL_MODE16 0x80u
#define MB_PTM_CTRL_PTRUN 0x10u
#define MB_PTM_CTRL_PSET 0x08u
#define MB_PTM_CTRL_PTOUT 0x04u
#define MB_PTM_CTRL_CKSEL 0x01u
/* Rejected alternate PTRUN position (timers page). */
#define MB_PTM_CTRL_PTRUN_ALT 0x04u

/*
 * Raised-factor mask bits, 12 in total (3 units x 2 channels x 2 events).
 * Plan 08-01 wires only the PTM_C low-channel underflow/compare bits to the
 * PM controller vectors $12/$14; plan 08-02 adds PTM_A/B and the high
 * channels. The low/high event split is declared; the underflow-vs-compare
 * vector assignment is a declared assumption pinned by the title trace.
 */
#define MB_PTM_RAISE_A_UNDERFLOW 0x0001u
#define MB_PTM_RAISE_A_COMPARE 0x0002u
#define MB_PTM_RAISE_A_HI_UNDERFLOW 0x0004u
#define MB_PTM_RAISE_A_HI_COMPARE 0x0008u
#define MB_PTM_RAISE_B_UNDERFLOW 0x0010u
#define MB_PTM_RAISE_B_COMPARE 0x0020u
#define MB_PTM_RAISE_B_HI_UNDERFLOW 0x0040u
#define MB_PTM_RAISE_B_HI_COMPARE 0x0080u
#define MB_PTM_RAISE_C_UNDERFLOW 0x0100u
#define MB_PTM_RAISE_C_COMPARE 0x0200u
#define MB_PTM_RAISE_C_HI_UNDERFLOW 0x0400u
#define MB_PTM_RAISE_C_HI_COMPARE 0x0800u

/*
 * PTM vectors forwarded to the PM controller. Each unit owns one underflow
 * and one compare vector; the low and high channels of a unit share that
 * pair. The underflow-vs-compare assignment within each pair is a declared
 * choice (source conflict C8) pinned by the authored probe and the local
 * title trace. These are declared profile values, not vendor facts.
 */
#define MB_PTM_VECTOR_A_UNDERFLOW 0x0Eu
#define MB_PTM_VECTOR_A_COMPARE 0x10u
#define MB_PTM_VECTOR_B_UNDERFLOW 0x0Au
#define MB_PTM_VECTOR_B_COMPARE 0x0Cu
#define MB_PTM_VECTOR_C_UNDERFLOW 0x12u
#define MB_PTM_VECTOR_C_COMPARE 0x14u

/* Declared RTC: control byte then a 24-bit little-endian seconds counter. */
#define MB_RTC_CTRL_ADDR 0x2008u
/* MB_RTC_SECONDS_ADDR: seconds, advanced from bus cycles (declared profile). */
#define MB_RTC_SECONDS_ADDR 0x2009u
/* $2008 bit 1: write-1 reset strobe; bit 0: run enable (declared profile). */
#define MB_RTC_CTRL_RESET 0x02u
#define MB_RTC_CTRL_RUN 0x01u

/*
 * Declared 256 Hz clock timer: control at $2040, 8-bit count at $2041. Bit 1
 * of the control is the write-1 reset strobe and bit 0 is the run enable. The
 * count increments 256 times per declared second (32,768 Hz / 128); count bits
 * 7/6/4/2 raise the 1/2/8/32 Hz vectors 0x16/0x18/0x1A/0x1C.
 */
#define MB_TIMER256_CTRL_ADDR 0x2040u
#define MB_TIMER256_COUNT_ADDR 0x2041u
#define MB_TIMER256_CTRL_RESET 0x02u
#define MB_TIMER256_CTRL_RUN 0x01u
/* MB_TIMER256_TICKS_PER_SECOND: count increments per declared second. */
#define MB_TIMER256_TICKS_PER_SECOND 256u
/* Raised-factor mask bits, one per rate, in vector order. */
#define MB_TIMER256_RAISE_1HZ 0x01u
#define MB_TIMER256_RAISE_2HZ 0x02u
#define MB_TIMER256_RAISE_8HZ 0x04u
#define MB_TIMER256_RAISE_32HZ 0x08u
/* Vector addresses the raised-factor bits map to (plan 06-04 forwards them). */
#define MB_TIMER256_VECTOR_1HZ 0x16u
#define MB_TIMER256_VECTOR_2HZ 0x18u
#define MB_TIMER256_VECTOR_8HZ 0x1Au
#define MB_TIMER256_VECTOR_32HZ 0x1Cu

/*
 * LCD copy-complete vector (0x06). The frame tick raises it once per declared
 * frame after a copy runs, so the active bit $2027 bit 7 latches. The retail
 * title polls that bit before it draws; the frame-accurate model does not
 * model the frame divider, so one raise per declared frame is the declared
 * boundary. The vector is not raised while PRC_MODE bit 3 gates the copy off.
 */
#define MB_PRC_VECTOR_COPY 0x06u

/*
 * Declared PM interrupt-controller profile ($2020-$202A).
 *
 * Every value below is a declared profile value for the authored machine, not
 * a hardware-verified description of any retail system. The register window,
 * the nine priority groups, the 32 even vectors, the enable/active bit map and
 * the SC mask rule are derived from the majority map in the cited community
 * documentation (logicplace.com PM dev docs; pokemon-mini.net interrupt
 * hardware). The implementation is original project code.
 *
 *   $2020  priority 1: LCD (7-6), PTM_B (5-4), PTM_A (3-2), PTM_C (1-0)
 *   $2021  priority 2: clock timer (7-6), cart (5-4), keypad (3-2), unknown (1-0)
 *   $2022  priority 3: I/O (1-0)
 *   $2023-$2026  enable, one bit per vector
 *   $2027-$202A  active/factor, one bit per vector; write 1 to clear
 *
 * Vectors 0x00/0x02/0x04 are NMI and are not selectable through the
 * enable/factor path. Vectors 0x22/0x24 have no enable/active bit: their
 * register bits are stored but never select. A group whose priority is zero
 * is disabled. Selection requires priority > the current I1:I0 value and
 * CB == NB, then the highest priority and the lowest vector number win.
 */
#define MB_IRQ_PRIORITY_ADDR 0x2020u
#define MB_IRQ_ENABLE_ADDR 0x2023u
#define MB_IRQ_ACTIVE_ADDR 0x2027u
/* MB_IRQ_REG_SIZE: bytes in the closed $2020-$202A register window. */
#define MB_IRQ_REG_SIZE 11u
/* MB_IRQ_VECTOR_COUNT: even vectors 0x00-0x3E, including NMI and reserved. */
#define MB_IRQ_VECTOR_COUNT 32u
#define MB_IRQ_VECTOR_LAST 0x3Eu

/* Declared project save-container format (not a hardware format). */
#define MB_SAVE_MAGIC "MBSV"
#define MB_SAVE_VERSION 1u
#define MB_SAVE_HEADER_SIZE 14u

#endif /* MB_PROFILE_H */
