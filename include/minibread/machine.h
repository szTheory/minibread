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
 * and register arrays. The cartridge region is always mapped at its full
 * declared size; callers zero-fill the backing buffer.
 */
void mb_machine_init(mb_machine *m, uint8_t *bios, uint8_t *cart);

/* Read the reset vector and load the CPU reset state. */
void mb_machine_reset(mb_machine *m);

/* Run until the marker latches, the budget is spent, or the first fault. */
mb_stop_reason mb_machine_run(mb_machine *m);

#endif /* MB_MACHINE_H */
