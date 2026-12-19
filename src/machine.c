#include "minibread/machine.h"
#include "minibread/profile.h"

#include <string.h>

/* Copy the stop context (cycles and register snapshot) into the fault. */
static void fill_context(mb_fault *fault, const mb_cpu *cpu, uint16_t instr_pc)
{
    fault->instr_pc = instr_pc;
    fault->cycles = cpu->cycles;
    fault->regs.a = cpu->a;
    fault->regs.b = cpu->b;
    fault->regs.l = cpu->l;
    fault->regs.h = cpu->h;
    fault->regs.ix = cpu->ix;
    fault->regs.iy = cpu->iy;
    fault->regs.sp = cpu->sp;
    fault->regs.br = cpu->br;
    fault->regs.sc = cpu->sc;
    fault->regs.cc = cpu->cc;
    fault->regs.nb = cpu->nb;
    fault->regs.cb = cpu->cb;
    fault->regs.ep = cpu->ep;
    fault->regs.xp = cpu->xp;
    fault->regs.yp = cpu->yp;
}

void mb_machine_init(mb_machine *m, uint8_t *bios, uint8_t *cart)
{
    memset(m, 0, sizeof(*m));
    mb_bus_init(&m->bus);

    (void)mb_bus_map(&m->bus, MB_BIOS_BASE, MB_BIOS_SIZE, bios, false);
    (void)mb_bus_map(&m->bus, MB_RAM_BASE, MB_RAM_SIZE, m->ram, true);
    (void)mb_bus_map(&m->bus, MB_REG_BASE, MB_REG_SIZE, m->regs, true);
    (void)mb_bus_map(&m->bus, MB_CART_BASE, MB_CART_SIZE, cart, false);

    m->budget = MB_DEFAULT_CYCLE_BUDGET;
    m->instr_pc = MB_RESET_VECTOR_ADDR;
    m->marker_written = false;
}

void mb_machine_reset(mb_machine *m)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;
    uint16_t entry = 0u;

    if (mb_bus_read8(&m->bus, MB_RESET_VECTOR_ADDR, &lo) == MB_BUS_OK &&
        mb_bus_read8(&m->bus, MB_RESET_VECTOR_ADDR + 1u, &hi) == MB_BUS_OK) {
        entry = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
    }

    mb_cpu_reset(&m->cpu, entry);
    memset(&m->fault, 0, sizeof(m->fault));
    m->instr_pc = entry;
    m->marker_written = false;
    m->bus.marker_written = false;
    m->bus.marker_value = 0u;
}

mb_stop_reason mb_machine_run(mb_machine *m)
{
    for (;;) {
        mb_fault fault;
        uint32_t cost = 0u;
        mb_stop_reason reason;

        if (m->cpu.cycles >= m->budget) {
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_CYCLE_BUDGET_EXHAUSTED;
            fill_context(&m->fault, &m->cpu, m->cpu.pc);
            return MB_STOP_CYCLE_BUDGET_EXHAUSTED;
        }

        memset(&fault, 0, sizeof(fault));
        m->instr_pc = m->cpu.pc;
        reason = mb_cpu_step(&m->cpu, &m->bus, &fault, &cost);
        m->cpu.cycles += (uint64_t)cost;

        if (m->bus.marker_written) {
            m->marker_written = true;
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_MARKER_REACHED;
            fill_context(&m->fault, &m->cpu, m->instr_pc);
            return MB_STOP_MARKER_REACHED;
        }

        if (reason != MB_STOP_NONE) {
            m->fault = fault;
            fill_context(&m->fault, &m->cpu, m->instr_pc);
            return reason;
        }
    }
}
