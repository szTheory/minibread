#ifndef MB_CPU_H
#define MB_CPU_H

#include <stdbool.h>
#include <stdint.h>

#include "bus.h"

typedef enum {
    MB_STOP_NONE = 0,
    MB_STOP_MARKER_REACHED,
    MB_STOP_UNSUPPORTED_OPCODE,
    MB_STOP_ILLEGAL_ACCESS,
    MB_STOP_CYCLE_BUDGET_EXHAUSTED,
    MB_STOP_FRAMES_ELAPSED
} mb_stop_reason;

/*
 * SC (status) flag bits, from Epson S1C88 Core CPU Manual section 2.2.3.
 * Reset value 0xC0 leaves I0 and I1 set and every arithmetic flag clear.
 */
#define MB_SC_FLAG_Z 0x01u
#define MB_SC_FLAG_C 0x02u
#define MB_SC_FLAG_V 0x04u
#define MB_SC_FLAG_N 0x08u
#define MB_SC_FLAG_D 0x10u
#define MB_SC_FLAG_U 0x20u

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
    uint64_t cycles;
} mb_cpu;

/*
 * Register snapshot captured with a stop. It mirrors the reporting contract
 * (BOOT-02): every register the report names, including both bank values.
 */
typedef struct {
    uint8_t a;
    uint8_t b;
    uint8_t l;
    uint8_t h;
    uint16_t ix;
    uint16_t iy;
    uint16_t sp;
    uint8_t br;
    uint8_t sc;
    uint8_t cc;
    uint8_t nb;
    uint8_t cb;
    uint8_t ep;
    uint8_t xp;
    uint8_t yp;
} mb_registers;

typedef struct {
    mb_stop_reason reason;
    uint16_t instr_pc;
    /*
     * The capacity is four bytes for Phase 5; Phase 4 fetches at most two and
     * leaves the remaining slots zero.
     */
    uint8_t opcode[4];
    uint8_t opcode_len;
    uint32_t address;
    bool has_address;
    /*
     * True when the faulting access was an instruction fetch at a 16-bit PC.
     * A data access already carries the EP/XP/YP-composed 24-bit address, so
     * only a fetch composes the code bank.
     */
    bool is_fetch;
    uint8_t code_bank;          /* CB at the stop */
    /*
     * The full 24-bit address of the faulting access: the composed data
     * address unchanged, or, for an instruction fetch, pc below $8000 and
     * (code_bank << 15) | (pc & 0x7FFF) at or above $8000 (manual section
     * 2.3.2, Fig. 2.3.2.1).
     */
    uint32_t effective_address;
    bool has_effective_address;
    uint64_t cycles;      /* cycles accumulated when the stop was recorded */
    mb_registers regs;    /* CPU registers at the stop */
} mb_fault;

/*
 * The step contract is split across two channels and they never share a
 * value: the return carries the stop reason, cost_out carries the
 * instruction's documented bus-cycle count. A caller must not read the
 * return value as a cycle count, nor cost_out as a reason.
 */
void mb_cpu_reset(mb_cpu *cpu, uint16_t entry_pc);
mb_stop_reason mb_cpu_step(mb_cpu *cpu, mb_bus *bus, mb_fault *fault,
                           uint32_t *cost_out);

#endif /* MB_CPU_H */
