#ifndef MB_ISA_REF_H
#define MB_ISA_REF_H

/*
 * Independent reference model for the SYN conformance vectors.
 *
 * This is a deliberately simple second implementation of the S1C88 semantics
 * used by tools/gen-vectors.c. It never calls into src/cpu.c and shares no
 * decoder helper with it. It is a development tool: it is not part of
 * CORE_OBJS, the shipped runner or the libretro artifact.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * PUSH ALL/ALE writes twelve bytes (PUSH ALE writes BA, HL, IX, IY, BR, EP
 * and the XP/YP pair), so the differential needs room for the full stack
 * frame instead of reporting a spurious overflow.
 */
#define MB_REF_MAX_DIFF 20

typedef struct {
    uint8_t a;
    uint8_t b;
    uint8_t l;
    uint8_t h;
    uint16_t ix;
    uint16_t iy;
    uint16_t sp;
    uint16_t pc;
    uint8_t br;
    uint8_t sc;
    uint8_t cc;
    uint8_t nb;
    uint8_t cb;
    uint8_t ep;
    uint8_t xp;
    uint8_t yp;
    uint8_t *mem;
    uint32_t mem_size;
} mb_ref_state;

typedef enum {
    MB_REF_STOP_NONE = 0,
    MB_REF_STOP_UNSUPPORTED,
    MB_REF_STOP_ILLEGAL
} mb_ref_stop;

typedef struct {
    uint32_t addr;
    uint8_t value;
} mb_ref_diff;

typedef struct {
    mb_ref_state state;
    mb_ref_diff diff[MB_REF_MAX_DIFF];
    size_t diff_count;
    bool diff_overflow;
    uint32_t cycles;
    mb_ref_stop stop;
    uint32_t stop_addr;
} mb_ref_result;

/*
 * Execute exactly one instruction from the supplied code bytes. The state's
 * pc is the instruction start; the code array is the full instruction. The
 * caller supplies a flat memory array in the state. The state is updated in
 * place and also returned in the result.
 */
mb_ref_result mb_ref_step(mb_ref_state *state, const uint8_t *code, size_t len,
                          uint32_t *cycles_out);

#endif /* MB_ISA_REF_H */
