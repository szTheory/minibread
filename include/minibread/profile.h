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
 * Reset and authored entry points. The authored BIOS jumps to
 * MB_CART_VECTOR_ADDR, the executable handoff just past the cartridge magic.
 */
#define MB_RESET_VECTOR_ADDR 0x0000u
#define MB_BIOS_ENTRY 0x0010u
#define MB_CART_VECTOR_ADDR 0x2102u

/* Declared cartridge marker. The bus latches a write to this address. */
#define MB_CART_MARKER_ADDR 0x21FFu
#define MB_CART_MARKER_VALUE 0xA5u

/*
 * Declared stack page and default run bound. The stack page extends the
 * 16-bit SP to the full bus address; zero is the declared profile value.
 */
#define MB_STACK_PAGE 0x00u
#define MB_DEFAULT_CYCLE_BUDGET 1000000u

/* Minimum cartridge header length accepted by the loader (Plan 01-03). */
#define MB_CART_MIN_SIZE 0xD0u

#endif /* MB_PROFILE_H */
