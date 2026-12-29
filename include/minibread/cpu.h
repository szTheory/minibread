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
    MB_STOP_FRAMES_ELAPSED,
    /*
     * A zero divisor on CE:D9 DIV. The hardware raises its zero-division
     * exception (vector 0002); the interrupt controller that completes that
     * entry is Phase 6, so this closed reason names the stop without
     * classifying a valid instruction as an unsupported opcode.
     */
    MB_STOP_ZERO_DIVISION,
    /*
     * The guest reached the cartridge handoff at MB_CART_VECTOR_ADDR. This is
     * a success stop, not a fault: the report classifies it as pass and the
     * machine may continue on a later call when stop_at_handoff is cleared.
     */
    MB_STOP_HANDOFF_REACHED
} mb_stop_reason;

/*
 * The fault kind is a closed set (D-06). MB_FAULT_NONE = 0 is deliberately the
 * zero value so a non-fault stop (a budget or frame marker) carries "none"
 * after the fault record is cleared; a real fault carries exactly one kind.
 */
typedef enum {
    MB_FAULT_NONE = 0,
    MB_FAULT_FETCH,
    MB_FAULT_DATA_READ,
    MB_FAULT_DATA_WRITE,
    MB_FAULT_UNSUPPORTED,
    MB_FAULT_EXCEPTION,
    MB_FAULT_STALL
} mb_fault_kind;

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

/*
 * A synthetic exception request. vector is the 16-bit address of the low
 * byte of the vector-table entry (00kk, manual section 3.5.2); level is the
 * I1:I0 value the exception loads into SC bits 7-6: 0 = IRQ1, 1 = IRQ2,
 * 2 = IRQ3, 3 = NMI (manual section 3.5.3, Table 3.5.3.2).
 */
typedef struct {
    uint16_t vector;
    uint8_t level;
} mb_exception_request;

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
    /*
     * Instructions retired since reset. The counter is owned by the CPU and
     * advances at the instruction boundary in mb_cpu_step, never per cycle, so
     * the first-fault step index is stable across cycle budgets.
     */
    uint64_t step_index;
    /*
     * CPU-owned exception state (manual sections 3.5.3-3.5.4). irq_level is
     * the current I1:I0 value in SC bits 7-6; irq_pending latches a synthetic
     * request; irq_deferred is the protected-interval flag set by an
     * instruction that writes NB or SC and cleared at the next instruction
     * boundary; halted is the HALT/SLP idle state. The PM priority groups,
     * write-1-to-clear factors and nesting rules belong to Phase 6. sleeping
     * is true only for SLP (0xCE/0xAF): it is the standby state that pauses
     * the PTM, while HALT (0xCE/0xAE) sets halted only and leaves every device
     * running.
     */
    uint8_t irq_level;
    bool irq_pending;
    bool irq_deferred;
    bool halted;
    bool sleeping;
    mb_exception_request irq_request;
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
    /* A real fault's kind; MB_FAULT_NONE for a non-fault stop. */
    mb_fault_kind kind;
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
    /* Instructions retired before the stop; stable across cycle budgets. */
    uint64_t step_index;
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

/*
 * Sample a latched synthetic exception request at an instruction boundary.
 * This is the one boundary entry point: it captures and clears irq_deferred
 * first, so an interrupt generated while an NB/SC-writing instruction ran is
 * deferred exactly one boundary (manual section 3.5.3). When accepted it
 * pushes CB, PC(H), PC(L), SC, reads the vector low/high bytes at
 * irq_request.vector, sets PC, CB <- NB and I0/I1, clears halted and charges
 * MB_EXCEPTION_ENTRY_BUS_CYCLES. *delivered is true only on acceptance; a
 * deferred or absent request leaves irq_pending latched for the next
 * boundary. An unreadable stack or vector returns MB_STOP_ILLEGAL_ACCESS with
 * the fault context filled in.
 */
mb_stop_reason mb_cpu_service_irq(mb_cpu *cpu, mb_bus *bus, mb_fault *fault,
                                  uint32_t *cost_out, bool *delivered);

#endif /* MB_CPU_H */
