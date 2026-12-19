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

bool mb_machine_init(mb_machine *m, uint8_t *bios, uint8_t *cart)
{
    bool ok = true;

    memset(m, 0, sizeof(*m));
    mb_bus_init(&m->bus);

    if (mb_bus_map(&m->bus, MB_BIOS_BASE, MB_BIOS_SIZE, bios, false) !=
        MB_BUS_OK) {
        ok = false;
    }
    if (mb_bus_map(&m->bus, MB_RAM_BASE, MB_RAM_SIZE, m->ram, true) !=
        MB_BUS_OK) {
        ok = false;
    }
    if (mb_bus_map(&m->bus, MB_REG_BASE, MB_REG_SIZE, m->regs, true) !=
        MB_BUS_OK) {
        ok = false;
    }
    if (mb_bus_map(&m->bus, MB_CART_BASE, MB_CART_SIZE, cart, false) !=
        MB_BUS_OK) {
        ok = false;
    }

    m->budget = MB_DEFAULT_CYCLE_BUDGET;
    m->instr_pc = MB_RESET_VECTOR_ADDR;
    m->marker_written = false;
    return ok;
}

void mb_machine_reset(mb_machine *m)
{
    uint8_t lo = 0u;
    uint8_t hi = 0u;
    uint16_t entry = 0u;
    bool vector_ok;

    vector_ok = mb_bus_read8(&m->bus, MB_RESET_VECTOR_ADDR, &lo) == MB_BUS_OK &&
                mb_bus_read8(&m->bus, MB_RESET_VECTOR_ADDR + 1u, &hi) ==
                    MB_BUS_OK;
    if (vector_ok) {
        entry = (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
    }

    mb_cpu_reset(&m->cpu, entry);
    memset(&m->fault, 0, sizeof(m->fault));
    m->instr_pc = entry;
    m->marker_written = false;
    m->bus.marker_written = false;
    m->bus.marker_value = 0u;

    if (!vector_ok) {
        /*
         * An unreadable reset vector is a fault, not a reason to execute from
         * address 0. Record it so the next run stops at the first fault.
         */
        m->fault.reason = MB_STOP_ILLEGAL_ACCESS;
        m->fault.address = MB_RESET_VECTOR_ADDR;
        m->fault.has_address = true;
        fill_context(&m->fault, &m->cpu, MB_RESET_VECTOR_ADDR);
    }
}

mb_stop_reason mb_machine_run(mb_machine *m)
{
    /* A fault recorded during reset (unreadable vector) stops the run first. */
    if (m->fault.reason != MB_STOP_NONE) {
        return m->fault.reason;
    }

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

        /*
         * Ordering rule: a stop reason from this instruction wins over a
         * marker write it performed first. The marker is a success signal
         * only when the instruction completed cleanly; checking
         * m->bus.marker_written before this branch would mask a fault raised
         * by the same instruction (for example a stack push that latches the
         * marker high byte and then faults on the low byte) as a pass.
         */
        if (reason != MB_STOP_NONE) {
            m->fault = fault;
            fill_context(&m->fault, &m->cpu, m->instr_pc);
            return reason;
        }

        if (m->bus.marker_written) {
            m->marker_written = true;
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_MARKER_REACHED;
            fill_context(&m->fault, &m->cpu, m->instr_pc);
            return MB_STOP_MARKER_REACHED;
        }
    }
}
