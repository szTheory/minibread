#ifndef MB_MACHINE_H
#define MB_MACHINE_H

#include <stdbool.h>
#include <stdint.h>

#include "profile.h"
#include "bus.h"
#include "cpu.h"

typedef struct {
    mb_cpu cpu;
    mb_bus bus;
    uint8_t ram[MB_RAM_SIZE];   /* per-instance; never file-static or global */
    uint8_t regs[MB_REG_SIZE];  /* per-instance; never file-static or global */
    uint64_t budget;
    uint16_t instr_pc;
    bool marker_written;
    mb_fault fault;
} mb_machine;

/*
 * Bind caller-owned BIOS and cartridge buffers and map the per-instance RAM
 * and register arrays. bios must point to at least MB_BIOS_SIZE bytes and
 * cart to at least MB_CART_SIZE bytes; callers zero-fill the backing buffer.
 * Returns false if any region cannot be mapped (a NULL buffer or a full
 * region table), so a construction failure is not silently degraded.
 */
bool mb_machine_init(mb_machine *m, uint8_t *bios, uint8_t *cart);

/*
 * Read the reset vector and load the CPU reset state. If the vector is
 * unreadable, record an illegal_access fault at MB_RESET_VECTOR_ADDR instead
 * of silently executing from address 0.
 */
void mb_machine_reset(mb_machine *m);

/* Run until the marker latches, the budget is spent, or the first fault. */
mb_stop_reason mb_machine_run(mb_machine *m);

#endif /* MB_MACHINE_H */
