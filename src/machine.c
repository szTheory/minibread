#include "minibread/machine.h"
#include "minibread/profile.h"

#include <string.h>

/* Copy the stop context (cycles and register snapshot) into the fault. */
static void fill_context(mb_fault *fault, const mb_cpu *cpu, uint16_t instr_pc)
{
    fault->instr_pc = instr_pc;
    fault->cycles = cpu->cycles;
    /*
     * The step index is always the CPU's retired-instruction count, so a
     * budget or frame stop reports the same stable value for the same state.
     * The fault kind is owned by the recorder: a real fault sets it in
     * src/cpu.c and a non-fault stop leaves the cleared MB_FAULT_NONE.
     */
    fault->step_index = cpu->step_index;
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

    /*
     * The effective address is already 24 bits wide. A data access carries
     * its EP/XP/YP-composed address unchanged; only an instruction fetch is a
     * 16-bit PC that needs the code bank composed. Stops without an address
     * carry no effective address.
     */
    if (fault->has_address) {
        if (fault->is_fetch) {
            uint32_t pc = (uint32_t)fault->address;

            /*
             * Manual section 2.3.2, Fig. 2.3.2.1: the common area is bank 0
             * and only PC at or above $8000 composes the code bank.
             */
            if (pc < MB_CODE_AREA_BASE) {
                fault->effective_address = pc;
            } else {
                fault->effective_address =
                    ((uint32_t)fault->code_bank << MB_CODE_BANK_SHIFT) |
                    (pc & (MB_CODE_AREA_BASE - 1u));
            }
        } else {
            fault->effective_address = fault->address;
        }
        fault->has_effective_address = true;
    } else {
        fault->effective_address = 0u;
        fault->has_effective_address = false;
    }
}

/*
 * A real guest fault is the only sticky stop. A budget stop and a frame stop
 * are non-sticky markers: they may be cleared to make a later call progress,
 * but they can never overwrite a recorded real fault.
 */
static bool is_real_fault(mb_stop_reason reason)
{
    return reason == MB_STOP_UNSUPPORTED_OPCODE ||
           reason == MB_STOP_ILLEGAL_ACCESS ||
           reason == MB_STOP_ZERO_DIVISION;
}

/*
 * Sample a latched synthetic exception request at an instruction boundary,
 * before the next fetch (manual section 3.5.4: the interrupt is sampled at
 * the rising edge of SYNC at the start of the first opcode fetch). The CPU
 * owns the protected-interval capture, the push/vector sequence and the
 * I0/I1 update; the machine only adds the exception cost and continues.
 */
static mb_stop_reason service_irq(mb_machine *m, uint32_t *cost_out,
                                  bool *accepted)
{
    mb_fault fault;
    mb_stop_reason reason;

    memset(&fault, 0, sizeof(fault));
    reason = mb_cpu_service_irq(&m->cpu, &m->bus, &fault, cost_out, accepted);
    if (reason != MB_STOP_NONE) {
        m->fault = fault;
        fill_context(&m->fault, &m->cpu, m->cpu.pc);
    }
    return reason;
}

/*
 * The declared handoff requires every byte of the 4 KiB RAM window to be
 * zero. Read the machine's per-instance array directly; the latch is the only
 * consumer, so no second RAM copy is kept.
 */
static bool ram_is_cleared(const mb_machine *m)
{
    size_t i;

    for (i = 0u; i < (size_t)MB_RAM_SIZE; i++) {
        if (m->ram[i] != 0u) {
            return false;
        }
    }
    return true;
}

/* Put a stored, set clock back into the hardware. */
static void apply_clock_record(mb_machine *m)
{
    const uint8_t *r = m->clock_record;

    if (r[0] != 1u) {
        return;
    }
    m->regs[MB_SYS_CTRL3_ADDR - MB_REG_BASE] |= MB_SYS_CTRL3_CLOCK_SET;
    m->rtc.seconds = (uint32_t)r[1] | ((uint32_t)r[2] << 8) |
                     ((uint32_t)r[3] << 16);
}

/* Mirror the hardware clock into the record a consumer stores. */
static void update_clock_record(mb_machine *m)
{
    uint8_t flags = m->regs[MB_SYS_CTRL3_ADDR - MB_REG_BASE];

    /* Before the stock handoff the BIOS has cleared the clock: keep ours. */
    if (m->boot_mode == MB_BOOT_STOCK && !m->handoff.reached) {
        return;
    }
    /*
     * A stored clock is never downgraded to unset: the mark only clears when
     * the guest runs the BIOS cold boot again, which would lose the time.
     */
    if ((flags & MB_SYS_CTRL3_CLOCK_SET) == 0u) {
        return;
    }
    m->clock_record[0] = 1u;
    m->clock_record[1] = (uint8_t)(m->rtc.seconds & 0xFFu);
    m->clock_record[2] = (uint8_t)((m->rtc.seconds >> 8) & 0xFFu);
    m->clock_record[3] = (uint8_t)((m->rtc.seconds >> 16) & 0xFFu);
}

/*
 * Latch the BIOS-to-cartridge handoff snapshot exactly once. The boundary is
 * reached when the guest stands at MB_CART_VECTOR_ADDR with at least one
 * retired instruction behind it. Fast boot is a labelled diagnostic that
 * enters the same address directly, so it must never latch. The capture runs
 * before IRQ service, so the snapshot is the BIOS state at $2102 and cannot
 * be replaced by a handler entry.
 */
static mb_stop_reason capture_handoff(mb_machine *m)
{
    if (m->handoff.reached || m->boot_mode == MB_BOOT_FAST ||
        m->cpu.step_index == 0u || m->cpu.pc != MB_CART_VECTOR_ADDR) {
        return MB_STOP_NONE;
    }
    m->handoff.reached = true;
    apply_clock_record(m);
    m->handoff.cycles = m->cpu.cycles;
    m->handoff.instr_pc = m->cpu.pc;
    m->handoff.sp = m->cpu.sp;
    m->handoff.b = m->cpu.b;
    m->handoff.a = m->cpu.a;
    m->handoff.br = m->cpu.br;
    m->handoff.hl = (uint16_t)(((uint16_t)m->cpu.h << 8) | m->cpu.l);
    m->handoff.sc = m->cpu.sc;
    m->handoff.cb = m->cpu.cb;
    m->handoff.nb = m->cpu.nb;
    m->handoff.ram_cleared = ram_is_cleared(m);
    m->handoff.prc_mode =
        m->regs[(size_t)(MB_PRC_MODE_ADDR - MB_REG_BASE)];
    m->handoff.prc_rate =
        m->regs[(size_t)(MB_PRC_RATE_ADDR - MB_REG_BASE)];
    /* Cartridge type is $2001 bits 3-0, never A (which holds RemainingPlays). */
    m->handoff.cart_type = (uint8_t)(m->regs[1] & 0x0Fu);
    m->handoff.cart_type_raw = m->regs[1];
    /*
     * --stop-at handoff records the success stop with the full stop context
     * and returns before any IRQ service, so a handler entry cannot replace
     * the BIOS state snapshot.
     */
    if (m->stop_at_handoff) {
        memset(&m->fault, 0, sizeof(m->fault));
        m->fault.reason = MB_STOP_HANDOFF_REACHED;
        fill_context(&m->fault, &m->cpu, m->cpu.pc);
        return MB_STOP_HANDOFF_REACHED;
    }
    return MB_STOP_NONE;
}

/*
 * Advance every guest-cycle-driven device by the cycles one instruction (or,
 * from plan 06-04, one exception entry) consumed. Both run loops call this
 * immediately after charging the cost, so a one-second run stops with the
 * same device state whether or not a frame tick occurred.
 */
static void advance_devices(mb_machine *m, uint32_t cycles)
{
    mb_rtc_advance(&m->rtc, cycles);
    mb_timer256_advance(&m->timer256, cycles, &m->timer_raised);
    /*
     * The EEPROM's self-timed write window advances with instruction time, so
     * a guest poll loop inside one frame sees the named window elapse. The
     * retired per-frame tick made the window invisible until the next frame
     * boundary, so a 36-poll loop NACKed all 36 times.
     */
    mb_eeprom_tick(&m->eeprom, cycles);
    /*
     * The PTM advances first so the speaker line the sampler reads is the
     * level at the end of this instruction's cycles. A guest write in the
     * instruction is therefore visible at the next sample boundary, not at the
     * next frame. SLP pauses the PTM; HALT does not. The RTC above advances
     * through both states because it is the guest time authority.
     */
    mb_ptm_advance(&m->ptm, cycles, m->cpu.sleeping, &m->ptm_raised);
    mb_audio_advance(&m->audio, cycles, mb_ptm_speaker(&m->ptm),
                     m->regs[MB_AUD_VOL_ADDR - MB_REG_BASE],
                     m->regs[MB_AUD_CTRL_ADDR - MB_REG_BASE]);
}

/*
 * Forward every PTM raised-factor bit that has a vector to the PM controller
 * and clear the mask. The controller latches the factor until the handler
 * writes 1 to clear it, so one edge is reported exactly once.
 */
static const struct {
    uint16_t bit;
    uint8_t vector;
} mb_ptm_vector_map[] = {
    { MB_PTM_RAISE_A_UNDERFLOW, MB_PTM_VECTOR_A_LO_UNDERFLOW },
    { MB_PTM_RAISE_A_HI_UNDERFLOW, MB_PTM_VECTOR_A_HI_UNDERFLOW },
    { MB_PTM_RAISE_B_UNDERFLOW, MB_PTM_VECTOR_B_LO_UNDERFLOW },
    { MB_PTM_RAISE_B_HI_UNDERFLOW, MB_PTM_VECTOR_B_HI_UNDERFLOW },
    { MB_PTM_RAISE_C_HI_UNDERFLOW, MB_PTM_VECTOR_C_HI_UNDERFLOW },
    { MB_PTM_RAISE_C_HI_COMPARE, MB_PTM_VECTOR_C_PIVOT }
};

static void forward_ptm_raised(mb_machine *m)
{
    uint16_t raised = m->ptm_raised;
    size_t i;

    if (raised == 0u) {
        return;
    }
    for (i = 0u; i < sizeof(mb_ptm_vector_map) / sizeof(mb_ptm_vector_map[0]);
         i++) {
        if ((raised & mb_ptm_vector_map[i].bit) != 0u) {
            mb_irq_raise(&m->irq, mb_ptm_vector_map[i].vector);
        }
    }
    m->ptm_raised = 0u;
}

/*
 * Forward the 256 Hz timer's raised-factor mask to the PM controller and
 * clear it. Each mask bit names one vector (1/2/8/32 Hz -> 0x16/0x18/0x1A/
 * 0x1C); the controller latches the factor until the handler writes 1 to
 * clear it. Forwarding twice cannot double a latch, and the mask is cleared
 * so one edge is reported exactly once.
 */
static void forward_timer_raised(mb_machine *m)
{
    uint8_t raised = m->timer_raised;

    if (raised == 0u) {
        return;
    }
    if ((raised & MB_TIMER256_RAISE_1HZ) != 0u) {
        mb_irq_raise(&m->irq, (uint8_t)MB_TIMER256_VECTOR_1HZ);
    }
    if ((raised & MB_TIMER256_RAISE_2HZ) != 0u) {
        mb_irq_raise(&m->irq, (uint8_t)MB_TIMER256_VECTOR_2HZ);
    }
    if ((raised & MB_TIMER256_RAISE_8HZ) != 0u) {
        mb_irq_raise(&m->irq, (uint8_t)MB_TIMER256_VECTOR_8HZ);
    }
    if ((raised & MB_TIMER256_RAISE_32HZ) != 0u) {
        mb_irq_raise(&m->irq, (uint8_t)MB_TIMER256_VECTOR_32HZ);
    }
    m->timer_raised = 0u;
}

/*
 * Per-key keypad edges -> declared keypad vectors (D-04). Bit 7 is Power and
 * maps to $2A; bits 6..0 map to $2C..$38 in the controller's table order. The
 * existing $2025 enable and $2029 factor bytes are the keypad group, so the
 * controller already gates delivery; this only latches the factor. The mask is
 * cleared after forwarding so one edge is reported exactly once, and a held
 * key raises once because the input latch raises only on a real transition.
 */
static const struct {
    uint8_t bit;
    uint8_t vector;
} mb_input_vector_map[] = {
    { 0x80u, MB_KEYPAD_VECTOR_POWER },
    { 0x40u, MB_KEYPAD_VECTOR_RIGHT },
    { 0x20u, MB_KEYPAD_VECTOR_LEFT },
    { 0x10u, MB_KEYPAD_VECTOR_DOWN },
    { 0x08u, MB_KEYPAD_VECTOR_UP },
    { 0x04u, MB_KEYPAD_VECTOR_C },
    { 0x02u, MB_KEYPAD_VECTOR_B },
    { 0x01u, MB_KEYPAD_VECTOR_A }
};

static void forward_input_raised(mb_machine *m)
{
    uint8_t raised = m->input.raised;
    size_t i;

    if (raised == 0u) {
        return;
    }
    for (i = 0u;
         i < sizeof(mb_input_vector_map) / sizeof(mb_input_vector_map[0]);
         i++) {
        if ((raised & mb_input_vector_map[i].bit) != 0u) {
            mb_irq_raise(&m->irq, mb_input_vector_map[i].vector);
        }
    }
    m->input.raised = 0u;
}

/*
 * Instruction-boundary interrupt service, shared by both run loops. Device
 * factors are latched first, then:
 *   - a protected interval (the boundary after an NB/SC write) is cleared
 *     without delivery, so acceptance waits exactly one instruction;
 *   - a synthetic request latched by the test hook is routed through the same
 *     CPU entry, so the test and controller paths cannot diverge;
 *   - otherwise the PM controller selects a vector subject to group priority,
 *     the SC mask and CB == NB.
 * A delivered exception is normal control flow, never a fault: the caller
 * charges the entry cost, advances the devices by that cost and continues.
 */
static mb_stop_reason service_boundary(mb_machine *m, uint32_t *cost_out,
                                       bool *accepted)
{
    uint16_t vector = 0u;
    uint8_t level = 0u;

    *cost_out = 0u;
    *accepted = false;
    forward_timer_raised(m);
    forward_ptm_raised(m);
    forward_input_raised(m);

    if (m->cpu.irq_deferred || m->cpu.irq_pending) {
        return service_irq(m, cost_out, accepted);
    }
    if (!mb_irq_select(&m->irq, m->cpu.irq_level, m->cpu.cb, m->cpu.nb,
                       &vector, &level)) {
        return MB_STOP_NONE;
    }
    m->cpu.irq_request.vector = vector;
    m->cpu.irq_request.level = level;
    m->cpu.irq_pending = true;
    return service_irq(m, cost_out, accepted);
}

/*
 * Keypad register device over $2050-$2052.
 *
 * $2052 is the read-only active-low status byte: a read counts a guest poll
 * and returns the value latched for the current frame. $2050 is the writable
 * per-key IRQ edge byte. $2051 is not modelled and falls through to the plain
 * register array (MB_DEV_PASS). A write to $2052 is rejected with a bus fault
 * rather than silently changing the latch.
 */
static mb_dev_result keypad_read(void *ctx, uint32_t addr, uint8_t *out)
{
    mb_machine *m = ctx;

    if (addr == MB_KEYPAD_EDGE_ADDR) {
        *out = m->input.edge;
        return MB_DEV_HANDLED;
    }
    if (addr == MB_KEYPAD_ADDR) {
        *out = mb_input_poll(&m->input);
        return MB_DEV_HANDLED;
    }
    return MB_DEV_PASS;
}

static mb_dev_result keypad_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_machine *m = ctx;

    if (addr == MB_KEYPAD_EDGE_ADDR) {
        m->input.edge = value;
        return MB_DEV_HANDLED;
    }
    if (addr == MB_KEYPAD_ADDR) {
        return MB_DEV_FAULT;
    }
    return MB_DEV_PASS;
}

/*
 * IO-pin device for the serial EEPROM. The guest bit-bangs SDA (bit 2) and
 * SCL (bit 3) by writing IO_DIR (0x2060) and IO_DATA (0x2061). A write to
 * either register forwards the new pair to the target and returns PASS so the
 * plain register array still stores the guest-written value.
 *
 * The read composes the mapped byte from the register array and the target's
 * line state: when the guest has released SDA (the direction bit is clear),
 * the SDA bit reflects mb_eeprom_sda so the guest can sample ACK and read
 * data through the mapped register without any host-only call. A released SCL
 * reads high. Every other bit is the guest-written register value.
 */
static mb_dev_result io_read(void *ctx, uint32_t addr, uint8_t *out)
{
    mb_machine *m = ctx;
    uint8_t value;

    if (addr != MB_IO_DATA_ADDR) {
        return MB_DEV_PASS;
    }

    value = m->regs[addr - MB_REG_BASE];

    if ((m->eeprom.io_dir & MB_EEPROM_SDA_BIT) == 0u) {
        value = (uint8_t)((value & (uint8_t)~MB_EEPROM_SDA_BIT) |
                          (mb_eeprom_sda(&m->eeprom) ? MB_EEPROM_SDA_BIT
                                                     : 0u));
    } else {
        value = (uint8_t)((value & (uint8_t)~MB_EEPROM_SDA_BIT) |
                          (m->eeprom.io_data & MB_EEPROM_SDA_BIT));
    }

    if ((m->eeprom.io_dir & MB_EEPROM_SCL_BIT) == 0u) {
        value = (uint8_t)(value | MB_EEPROM_SCL_BIT);
    } else {
        value = (uint8_t)((value & (uint8_t)~MB_EEPROM_SCL_BIT) |
                          (m->eeprom.io_data & MB_EEPROM_SCL_BIT));
    }

    *out = value;
    return MB_DEV_HANDLED;
}

static mb_dev_result io_write(void *ctx, uint32_t addr, uint8_t value)
{
    mb_machine *m = ctx;

    if (addr == MB_IO_DIR_ADDR) {
        mb_eeprom_io_write(&m->eeprom, value, m->eeprom.io_data);
    } else if (addr == MB_IO_DATA_ADDR) {
        mb_eeprom_io_write(&m->eeprom, m->eeprom.io_dir, value);
    }
    /* PASS: the register array stores the guest-written value as usual. */
    return MB_DEV_PASS;
}

bool mb_machine_init_cart(mb_machine *m, uint8_t *bios, size_t bios_len,
                          uint8_t *cart, size_t cart_len,
                          mb_cart_layout layout)
{
    mb_device rtc;
    mb_device timer;
    mb_device irq;
    mb_device keypad;
    mb_device io;
    mb_device prc;
    mb_device lcd;
    mb_device ptm;
    size_t cart_region;
    uint8_t *cart_base;
    bool full_layout = layout == MB_CART_LAYOUT_FULL;

    memset(m, 0, sizeof(*m));
    mb_bus_init(&m->bus);
    mb_input_init(&m->input);
    mb_audio_init(&m->audio, NULL, 0u);
    mb_ptm_init(&m->ptm, m->regs);
    mb_eeprom_init(&m->eeprom);
    mb_irq_init(&m->irq);

    if (bios == NULL || bios_len < MB_BIOS_SIZE || cart == NULL ||
        cart_len == 0u || cart_len > MB_CART_MAX_SIZE) {
        return false;
    }
    /* The full layout is defined only for the exact retail image size. */
    if (full_layout && cart_len != (size_t)MB_RETAIL_CART_SIZE) {
        return false;
    }

    if (full_layout) {
        /*
         * File offset == cartridge address: the linear window starts at the
         * header offset and the image is indexed from there. The first
         * MB_CART_HEADER_OFFSET bytes stay reachable only through the mirror.
         */
        cart_region = cart_len - (size_t)MB_CART_HEADER_OFFSET;
        cart_base = cart + (size_t)MB_CART_HEADER_OFFSET;
    } else {
        /* Map the loaded cartridge length, never below the Phase 1 window. */
        cart_region =
            cart_len < MB_CART_SIZE ? (size_t)MB_CART_SIZE : cart_len;
        cart_base = cart;
    }

    if (mb_bus_map(&m->bus, MB_BIOS_BASE, MB_BIOS_SIZE, bios, false) !=
            MB_BUS_OK ||
        mb_bus_map(&m->bus, MB_RAM_BASE, MB_RAM_SIZE, m->ram, true) !=
            MB_BUS_OK ||
        mb_bus_map(&m->bus, MB_REG_BASE, MB_REG_SIZE, m->regs, true) !=
            MB_BUS_OK ||
        mb_bus_map(&m->bus, MB_CART_BASE, (uint32_t)cart_region, cart_base,
                   false) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    if (full_layout) {
        mb_bus_set_cart_image(&m->bus, cart, (uint32_t)cart_len);
        m->bus.cart_mirror_enabled = true;
    }

    /*
     * Full layout is retail: cartridge writes are ignored and counted, the
     * marker latch is disabled and an unmodeled read is open bus (0x00).
     * Trimmed/authored keeps the strict preview policy.
     */
    m->bus.cart_writes_fault = !full_layout;
    m->bus.open_bus_zero = full_layout;
    m->bus.unmodeled_reads = &m->unmodeled_reads;

    /*
     * Register the RTC device once per machine instance, after the region
     * mappings and never in mb_machine_reset: reset runs repeatedly and a
     * second registration would append a duplicate device. The device context
     * is the embedded mb_rtc, the one seconds authority.
     */
    rtc.base = MB_RTC_CTRL_ADDR;
    rtc.size = 4u;
    rtc.read = mb_rtc_read;
    rtc.write = mb_rtc_write;
    rtc.ctx = &m->rtc;
    if (mb_bus_add_device(&m->bus, &rtc) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    /*
     * Register the 256 Hz clock timer once per instance. It raises factor
     * bits into m->timer_raised; plan 06-04 forwards them to the controller,
     * so the timer module never depends on it. Like the RTC device it is
     * registered here and never in reset.
     */
    timer.base = MB_TIMER256_CTRL_ADDR;
    timer.size = 2u;
    timer.read = mb_timer256_read;
    timer.write = mb_timer256_write;
    timer.ctx = &m->timer256;
    if (mb_bus_add_device(&m->bus, &timer) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    /*
     * Register the PM interrupt controller once per instance at
     * $2020-$202A. Like the RTC and timer it is registered here and never in
     * reset, so repeated resets cannot append a duplicate device.
     */
    irq.base = MB_IRQ_PRIORITY_ADDR;
    irq.size = MB_IRQ_REG_SIZE;
    irq.read = mb_irq_read;
    irq.write = mb_irq_write;
    irq.ctx = &m->irq;
    if (mb_bus_add_device(&m->bus, &irq) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    /*
     * Register the keypad once per instance over $2050-$2052, after the
     * region mappings. It is one device, so the eight-device bound is
     * unchanged. Like the RTC device it is never registered from reset, which
     * runs repeatedly and would append a duplicate device.
     */
    keypad.base = MB_KEYPAD_EDGE_ADDR;
    keypad.size = 3u;
    keypad.read = keypad_read;
    keypad.write = keypad_write;
    keypad.ctx = m;
    if (mb_bus_add_device(&m->bus, &keypad) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    /*
     * Register the IO-pin device once per instance. It spans both the IO_DIR
     * and IO_DATA bytes (0x2060/0x2061); the read override makes the target's
     * SDA line visible through the mapped register.
     */
    io.base = MB_IO_DIR_ADDR;
    io.size = 2u;
    io.read = io_read;
    io.write = io_write;
    io.ctx = m;
    if (mb_bus_add_device(&m->bus, &io) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    /*
     * Bind and register the PRC device once per instance at $2080-$208A. It
     * stores through to the already-mapped register array, so no second
     * register authority is created. Like the other devices it is never
     * registered from reset, which runs repeatedly and would append a
     * duplicate.
     */
    mb_prc_init(&m->prc, m->regs);
    prc.base = MB_PRC_BASE;
    prc.size = MB_PRC_REG_SIZE;
    prc.read = mb_prc_read;
    prc.write = mb_prc_write;
    prc.ctx = &m->prc;
    if (mb_bus_add_device(&m->bus, &prc) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    /*
     * Bind and register the direct LCD command/data device once per instance
     * at $20FE-$20FF. It owns its GDRAM and never touches the mapped register
     * array, so the plain register window ends at $20FD.
     */
    mb_lcd_init(&m->lcd);
    lcd.base = MB_LCD_CMD_ADDR;
    lcd.size = 2u;
    lcd.read = mb_lcd_read;
    lcd.write = mb_lcd_write;
    lcd.ctx = &m->lcd;
    if (mb_bus_add_device(&m->bus, &lcd) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    /*
     * Register the PTM once per instance as the eighth and final device over
     * $2018-$204F. It is registered after the IRQ controller and the 256 Hz
     * timer, so those earlier devices keep their sub-ranges; the PTM returns
     * PASS there. One device keeps MB_BUS_MAX_DEVICES at 8.
     */
    ptm.base = MB_PTM_BASE;
    ptm.size = MB_PTM_REG_SIZE;
    ptm.read = mb_ptm_read;
    ptm.write = mb_ptm_write;
    ptm.ctx = &m->ptm;
    if (mb_bus_add_device(&m->bus, &ptm) != MB_BUS_OK) {
        memset(m, 0, sizeof(*m));
        return false;
    }

    m->budget = MB_DEFAULT_CYCLE_BUDGET;
    m->instr_pc = MB_RESET_VECTOR_ADDR;
    m->boot_mode = MB_BOOT_AUTHORED;
    m->evidence = MB_EVIDENCE_SYN;
    m->cart_layout = layout;
    return true;
}

bool mb_machine_init_sized(mb_machine *m, uint8_t *bios, size_t bios_len,
                           uint8_t *cart, size_t cart_len)
{
    return mb_machine_init_cart(m, bios, bios_len, cart, cart_len,
                                MB_CART_LAYOUT_TRIMMED);
}

bool mb_machine_init(mb_machine *m, uint8_t *bios, uint8_t *cart)
{
    return mb_machine_init_sized(m, bios, MB_BIOS_SIZE, cart, MB_CART_SIZE);
}

void mb_machine_set_rtc(mb_machine *m, uint32_t seconds)
{
    /* Wrapper over the embedded counter; mb_machine_reset preserves it. */
    m->rtc.seconds = seconds & 0xFFFFFFu;
}

void mb_machine_restore_clock(mb_machine *m, uint32_t seconds)
{
    m->clock_record[0] = 1u;
    m->clock_record[1] = (uint8_t)(seconds & 0xFFu);
    m->clock_record[2] = (uint8_t)((seconds >> 8) & 0xFFu);
    m->clock_record[3] = (uint8_t)((seconds >> 16) & 0xFFu);
}

void mb_machine_set_boot_mode(mb_machine *m, mb_boot_mode mode)
{
    m->boot_mode = mode;
}

void mb_machine_set_bios_identity(mb_machine *m,
                                  const mb_bios_identity_detail *detail)
{
    if (detail == NULL) {
        memset(&m->bios_identity, 0, sizeof(m->bios_identity));
        m->bios_identity.result = MB_BIOS_IDENTITY_UNKNOWN;
        return;
    }
    m->bios_identity = *detail;
}

void mb_machine_fast_boot(mb_machine *m)
{
    /*
     * Declared post-BIOS state (D-08). This is a labelled diagnostic: it
     * never reads the reset vector, never records a BIOS identity and never
     * claims a stock boot. The RTC start injected before the call survives,
     * exactly as it survives mb_machine_reset.
     */
    mb_cpu_reset(&m->cpu, MB_CART_VECTOR_ADDR);
    m->cpu.a = (uint8_t)MB_FAST_BOOT_A;
    m->cpu.b = (uint8_t)MB_FAST_BOOT_B;
    m->cpu.l = (uint8_t)(MB_FAST_BOOT_HL & 0xFFu);
    m->cpu.h = (uint8_t)((MB_FAST_BOOT_HL >> 8) & 0xFFu);
    m->cpu.sp = (uint16_t)MB_FAST_BOOT_SP;
    m->cpu.br = (uint8_t)MB_FAST_BOOT_BR;
    m->cpu.sc = (uint8_t)MB_FAST_BOOT_SC;
    m->cpu.nb = 0u;
    m->cpu.cb = 0u;

    memset(m->ram, 0, sizeof(m->ram));
    /*
     * Zero the whole PRC window before applying the declared fast-boot state,
     * so a fast run after a previous run cannot inherit a stale scroll origin,
     * sprite base or map base.
     */
    memset(&m->regs[(size_t)(MB_PRC_BASE - MB_REG_BASE)], 0,
           (size_t)MB_PRC_REG_SIZE);
    m->regs[(size_t)(MB_PRC_MODE_ADDR - MB_REG_BASE)] =
        (uint8_t)MB_FAST_BOOT_PRC_MODE;
    m->regs[(size_t)(MB_PRC_RATE_ADDR - MB_REG_BASE)] =
        (uint8_t)MB_FAST_BOOT_PRC_RATE;
    mb_prc_reset(&m->prc);
    mb_lcd_reset(&m->lcd);

    mb_display_init(&m->display);
    mb_audio_reset(&m->audio);
    mb_eeprom_reset(&m->eeprom);
    mb_input_reset(&m->input);
    mb_input_apply(&m->input, 0u);
    mb_input_latch(&m->input);

    memset(&m->fault, 0, sizeof(m->fault));
    /* Fast boot never latches a handoff; clear any earlier snapshot too. */
    memset(&m->handoff, 0, sizeof(m->handoff));
    /* Fast boot records no BIOS identity: checked=false, result=unknown. */
    memset(&m->bios_identity, 0, sizeof(m->bios_identity));
    m->instr_pc = MB_CART_VECTOR_ADDR;
    m->bus.marker_written = false;
    m->bus.marker_value = 0u;
    m->bus.cart_writes = 0u;
    m->unmodeled_reads = 0u;

    m->frame_index = 0u;
    m->next_frame_cycle = 0u;
    m->frame_limit = 0u;
    m->frames_limited = false;
    m->frame_hash_count = 0u;
    memset(m->frame_hashes, 0, sizeof(m->frame_hashes));
    /* Fast boot preserves an injected RTC start and arms the run bit. */
    mb_rtc_reset(&m->rtc);
    /* Fast boot has no handoff, so a stored clock goes back here. */
    apply_clock_record(m);
    mb_timer256_reset(&m->timer256);
    m->timer_raised = 0u;
    mb_ptm_reset(&m->ptm);
    m->ptm_raised = 0u;
    mb_irq_reset(&m->irq);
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
    mb_display_init(&m->display);
    mb_audio_reset(&m->audio);
    /*
     * Reset clears the EEPROM runtime state but preserves its 8 KiB array, so
     * a payload loaded before reset (from --save) survives into the run.
     */
    mb_eeprom_reset(&m->eeprom);

    /*
     * Reset the latch and rewind the script cursor. Frame 0's events are
     * applied and latched here, before the guest runs the first frame; the
     * frame tick applies each later frame at the preceding boundary.
     */
    mb_input_reset(&m->input);
    mb_input_apply(&m->input, 0u);
    mb_input_latch(&m->input);

    memset(&m->fault, 0, sizeof(m->fault));
    /* A reset-then-run must not inherit a previous handoff snapshot. */
    memset(&m->handoff, 0, sizeof(m->handoff));
    m->instr_pc = entry;
    m->bus.marker_written = false;
    m->bus.marker_value = 0u;
    m->bus.cart_writes = 0u;
    m->unmodeled_reads = 0u;

    /*
     * Reset clears the run-boundary fields; callers arm them after reset.
     * The RTC reset preserves the injected seconds counter, clears the phase
     * accumulator and re-arms the run bit, so the counter restarts cleanly
     * from the fresh CPU cycle count.
     */
    m->frame_index = 0u;
    m->next_frame_cycle = 0u;
    m->frame_limit = 0u;
    m->frames_limited = false;
    m->frame_hash_count = 0u;
    memset(m->frame_hashes, 0, sizeof(m->frame_hashes));
    /*
     * Clear the PRC register window before the device reset, mirroring fast
     * boot. A reset-reuse consumer (the libretro adapter resets in place) must
     * not inherit a stale mode, map base, sprite base or latched scroll origin
     * from a previous run. The stock BIOS rewrites these registers itself.
     */
    memset(&m->regs[(size_t)(MB_PRC_BASE - MB_REG_BASE)], 0,
           (size_t)MB_PRC_REG_SIZE);
    mb_prc_reset(&m->prc);
    mb_lcd_reset(&m->lcd);
    mb_rtc_reset(&m->rtc);
    /* The 256 Hz timer starts disabled and raises nothing until the guest runs it. */
    mb_timer256_reset(&m->timer256);
    m->timer_raised = 0u;
    /* The PTM starts stopped and clears its register window (device reset). */
    mb_ptm_reset(&m->ptm);
    m->ptm_raised = 0u;
    mb_irq_reset(&m->irq);
    /* Stock boot waits for the handoff, after the BIOS has cleared it. */
    if (m->boot_mode != MB_BOOT_STOCK) {
        apply_clock_record(m);
    }

    if (!vector_ok) {
        /*
         * An unreadable reset vector is a fault, not a reason to execute from
         * address 0. Record it so the next run stops at the first fault.
         */
        m->fault.reason = MB_STOP_ILLEGAL_ACCESS;
        m->fault.kind = MB_FAULT_DATA_READ;
        m->fault.address = MB_RESET_VECTOR_ADDR;
        m->fault.has_address = true;
        fill_context(&m->fault, &m->cpu, MB_RESET_VECTOR_ADDR);
    }
}

void mb_machine_inject_irq(mb_machine *m, uint16_t vector, uint8_t level)
{
    m->cpu.irq_request.vector = vector;
    m->cpu.irq_request.level = (uint8_t)(level & 0x03u);
    m->cpu.irq_pending = true;
}

/*
 * Advance the declared 4-bit frame counter in PRC_RATE bits 7-4 so a guest
 * poll of 0x2081 observes a frame change. This is a declared profile
 * behavior, not a hardware-verified divider.
 */
static void advance_frame_counter(uint8_t *regs)
{
    size_t index = (size_t)(MB_PRC_RATE_ADDR - MB_REG_BASE);
    uint8_t count = (uint8_t)((regs[index] >> 4) + 1u);

    regs[index] = (uint8_t)((regs[index] & 0x0Fu) | ((count & 0x0Fu) << 4));
}

void mb_machine_render_now(mb_machine *m)
{
    /*
     * Stage selection is derived inside the renderer from the PRC_MODE bits,
     * so the machine and the renderer can never disagree about which stage is
     * active. The runner reuses this entry point so a --frame-out write sees
     * the same frame the frame tick would produce.
     */
    mb_display_render(&m->display, &m->bus, &m->prc);
    /*
     * The stock BIOS clears the panel and turns the display on through the
     * direct LCD port before the PRC copy gate opens. Apply that path after
     * the unchanged PRC render so the frame hash and lit-pixel counts see it.
     */
    mb_display_apply_lcd(&m->display, &m->prc, &m->lcd);
}

/*
 * Declared frame tick order: the guest has just run for a frame of cycles, so
 * the render sees the frame it produced. The frame counter and input/audio
 * advance on this same boundary. The RTC and the 256 Hz timer do not: they are
 * advanced per instruction by advance_devices, so a run that stops before a
 * frame tick still has exact device time. Both mb_machine_run and
 * mb_machine_step_frame call this one function, so the two consumers share a
 * single frame timeline.
 */
static void frame_tick(mb_machine *m)
{
    mb_machine_render_now(m);
    update_clock_record(m);

    /*
     * Raise the LCD copy-complete factor (vector 0x06, active bit $2027 bit 7)
     * when a copy ran this frame. The retail title polls this bit before it
     * draws; without the factor it spins forever. The frame-accurate model
     * raises it once per declared frame, and never while PRC_MODE bit 3 gates
     * the copy off, so the BIOS boot window does not see a spurious factor.
     */
    if (m->prc.regs != NULL &&
        (m->prc.regs[MB_PRC_MODE_ADDR - MB_REG_BASE] &
         MB_PRC_MODE_LCD_ENABLE) != 0u) {
        mb_irq_raise(&m->irq, (uint8_t)MB_PRC_VECTOR_COPY);
    }

    /*
     * Store the finished frame's CRC32 in the bounded ring. The ring is the
     * only per-frame hash authority; the report and the runner both read it.
     */
    m->frame_hashes[m->frame_hash_count % MB_FRAME_HASH_CAP] =
        mb_display_frame_hash(&m->display);
    m->frame_hash_count++;

    /*
     * The audio sampler already emitted this frame's samples per instruction
     * from the PTM_C speaker line. Close the window evidence on the declared
     * 72-frame boundary after the frame index advances; 4,320 frames yield
     * exactly 60 windows.
     */
    m->frame_index++;
    if (m->frame_index % MB_AUDIO_WINDOW_FRAMES == 0u) {
        mb_audio_window_close(&m->audio);
    }
    m->next_frame_cycle += (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    /*
     * In stock mode the BIOS owns the PRC registers until the handoff. The
     * declared handoff snapshot is the BIOS-written $2081=$07; advancing the
     * host-frame counter before the handoff would make that snapshot depend on
     * the arbitrary frame phase and would fail a correct BIOS. After the
     * handoff the game code sees the counter advance as before, and authored
     * and fast runs are unchanged.
     */
    if (m->boot_mode != MB_BOOT_STOCK || m->handoff.reached) {
        advance_frame_counter(m->regs);
    }

    /*
     * Apply the events for the next frame and latch before the guest runs it.
     * The render above shows the frame the guest just produced; that frame's
     * input was latched at the previous boundary (frame 0 is applied during
     * reset).
     */
    mb_input_apply(&m->input, m->frame_index);
    mb_input_latch(&m->input);
}

mb_stop_reason mb_machine_run(mb_machine *m)
{
    /*
     * Only a guest fault is sticky, matching mb_machine_step_frame. The
     * frame-complete and budget returns are non-sticky markers recorded in the
     * same field, so a consumer that raises frame_limit or budget and calls
     * again must make progress instead of returning the stale marker. A
     * reset-vector fault is an illegal access, so it stays sticky.
     */
    if (is_real_fault(m->fault.reason)) {
        return m->fault.reason;
    }
    memset(&m->fault, 0, sizeof(m->fault));

    /*
     * A consumer may set frames_limited and frame_limit directly after reset,
     * which leaves next_frame_cycle at zero. Arm the boundary here, exactly as
     * mb_machine_step_frame does, so the frame limit does not tick after every
     * instruction. The public fields stay usable without an undocumented
     * second step.
     */
    if (m->frames_limited && m->next_frame_cycle == 0u) {
        m->next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    }

    for (;;) {
        mb_fault fault;
        uint32_t cost = 0u;
        mb_stop_reason reason;

        if (m->frames_limited && m->frame_index >= m->frame_limit) {
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_FRAMES_ELAPSED;
            fill_context(&m->fault, &m->cpu, m->cpu.pc);
            return MB_STOP_FRAMES_ELAPSED;
        }

        if (m->cpu.cycles >= m->budget) {
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_CYCLE_BUDGET_EXHAUSTED;
            fill_context(&m->fault, &m->cpu, m->cpu.pc);
            return MB_STOP_CYCLE_BUDGET_EXHAUSTED;
        }

        /* Latch the BIOS handoff at the instruction boundary, before IRQ service. */
        reason = capture_handoff(m);
        if (reason != MB_STOP_NONE) {
            return reason;
        }

        /*
         * Instruction boundary: forward device factors and sample the
         * controller before the next fetch. A delivered exception has already
         * loaded the handler PC and bank; the loop continues at the next
         * boundary.
         */
        {
            bool accepted = false;
            uint32_t exc_cost = 0u;

            reason = service_boundary(m, &exc_cost, &accepted);
            if (reason != MB_STOP_NONE) {
                return reason;
            }
            if (accepted) {
                m->cpu.cycles += (uint64_t)exc_cost;
                /*
                 * Advance device time by the same cost the CPU charged, not a
                 * second copy of the constant, so a change in the exception
                 * entry cost cannot drift the RTC or the 256 Hz timer.
                 */
                advance_devices(m, exc_cost);
                continue;
            }
        }

        memset(&fault, 0, sizeof(fault));
        m->instr_pc = m->cpu.pc;
        reason = mb_cpu_step(&m->cpu, &m->bus, &fault, &cost);
        m->cpu.cycles += (uint64_t)cost;
        /* Devices advance by this instruction's cost, before the next boundary. */
        advance_devices(m, cost);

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
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_MARKER_REACHED;
            fill_context(&m->fault, &m->cpu, m->instr_pc);
            return MB_STOP_MARKER_REACHED;
        }

        /*
         * The run-level frame_limit guard stays here; frame_tick contains
         * only the boundary body, so mb_machine_step_frame never inherits it.
         * The cycle budget above wins when it expires first.
         */
        if (m->frames_limited && m->cpu.cycles >= m->next_frame_cycle) {
            frame_tick(m);

            if (m->frame_index >= m->frame_limit) {
                memset(&m->fault, 0, sizeof(m->fault));
                m->fault.reason = MB_STOP_FRAMES_ELAPSED;
                fill_context(&m->fault, &m->cpu, m->cpu.pc);
                return MB_STOP_FRAMES_ELAPSED;
            }
        }
    }
}

mb_stop_reason mb_machine_step_frame(mb_machine *m)
{
    /*
     * Only a guest fault is sticky. The frame-complete and budget returns are
     * non-sticky so a consumer can call this once per frontend frame without
     * erasing real fault context or memset-ing the fault.
     */
    if (is_real_fault(m->fault.reason)) {
        return m->fault.reason;
    }
    memset(&m->fault, 0, sizeof(m->fault));

    /* mb_machine_reset leaves the boundary unarmed; arm it on first use. */
    if (m->next_frame_cycle == 0u) {
        m->next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    }

    for (;;) {
        mb_fault fault;
        uint32_t cost = 0u;
        mb_stop_reason reason;

        if (m->cpu.cycles >= m->next_frame_cycle) {
            frame_tick(m);
            /*
             * Record the success stop, not just the return value, so a
             * step-based consumer's single report authority classifies the
             * completed frame as pass/frames_elapsed instead of fault/none.
             * The next call clears it: only a guest fault is sticky.
             */
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_FRAMES_ELAPSED;
            fill_context(&m->fault, &m->cpu, m->cpu.pc);
            return MB_STOP_FRAMES_ELAPSED; /* one frame done; non-sticky */
        }

        if (m->cpu.cycles >= m->budget) {
            memset(&m->fault, 0, sizeof(m->fault));
            m->fault.reason = MB_STOP_CYCLE_BUDGET_EXHAUSTED;
            fill_context(&m->fault, &m->cpu, m->cpu.pc);
            return MB_STOP_CYCLE_BUDGET_EXHAUSTED;
        }

        /* Latch the BIOS handoff at the instruction boundary, before IRQ service. */
        reason = capture_handoff(m);
        if (reason != MB_STOP_NONE) {
            return reason;
        }

        /* Instruction boundary: forward factors and sample the controller. */
        {
            bool accepted = false;
            uint32_t exc_cost = 0u;

            reason = service_boundary(m, &exc_cost, &accepted);
            if (reason != MB_STOP_NONE) {
                return reason;
            }
            if (accepted) {
                m->cpu.cycles += (uint64_t)exc_cost;
                /*
                 * Advance device time by the same cost the CPU charged, not a
                 * second copy of the constant, so a change in the exception
                 * entry cost cannot drift the RTC or the 256 Hz timer.
                 */
                advance_devices(m, exc_cost);
                continue;
            }
        }

        memset(&fault, 0, sizeof(fault));
        m->instr_pc = m->cpu.pc;
        reason = mb_cpu_step(&m->cpu, &m->bus, &fault, &cost);
        m->cpu.cycles += (uint64_t)cost;
        /* Devices advance by this instruction's cost, before the next boundary. */
        advance_devices(m, cost);

        if (reason != MB_STOP_NONE) {
            m->fault = fault;
            fill_context(&m->fault, &m->cpu, m->instr_pc);
            return reason;
        }
    }
}

void mb_machine_set_buttons(mb_machine *m, uint8_t mask)
{
    size_t i;

    for (i = 0u; i < (size_t)MB_BTN_COUNT; i++) {
        m->input.pressed[i] = ((mask >> i) & 1u) != 0u;
    }
    mb_input_latch(&m->input);
}
