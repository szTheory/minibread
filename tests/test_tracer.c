#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/machine.h"

/* Byte-for-byte mirrors of the tracked fixtures, compiled without file I/O. */
extern const size_t mb_fixture_bios_reset_witness_size;
extern const size_t mb_fixture_reset_witness_size;
extern uint8_t mb_fixture_bios_reset_witness[];
extern uint8_t mb_fixture_reset_witness[];

static int failures = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,       \
                    #cond);                                               \
            failures++;                                                   \
        }                                                                 \
    } while (0)

int main(void)
{
    mb_machine machine;
    mb_stop_reason reason;

    CHECK(mb_fixture_bios_reset_witness_size == (size_t)MB_BIOS_SIZE);
    CHECK(mb_fixture_reset_witness_size == (size_t)MB_CART_SIZE);

    mb_machine_init(&machine, mb_fixture_bios_reset_witness,
                    mb_fixture_reset_witness);
    mb_machine_reset(&machine);

    CHECK(machine.cpu.pc == MB_BIOS_ENTRY);
    CHECK(machine.cpu.cb == 0x01u);
    CHECK(machine.cpu.nb == 0x01u);
    CHECK(machine.cpu.sc == 0xC0u);
    CHECK(machine.cpu.sp == 0x0000u);

    reason = mb_machine_run(&machine);
    CHECK(reason == MB_STOP_MARKER_REACHED);
    CHECK(machine.bus.marker_written);
    CHECK(machine.bus.marker_addr == MB_CART_MARKER_ADDR);
    CHECK(machine.bus.marker_value == MB_CART_MARKER_VALUE);
    CHECK(machine.cpu.cycles == 44u);
    CHECK(machine.fault.instr_pc == 0x21D6u);

    /* A valid but unimplemented opcode reports unsupported_opcode. */
    {
        mb_machine probe;
        mb_fault fault;
        uint32_t cost = 0u;
        mb_stop_reason probe_reason;

        mb_machine_init(&probe, mb_fixture_bios_reset_witness,
                        mb_fixture_reset_witness);
        mb_machine_reset(&probe);
        probe.ram[0] = 0xFEu; /* 0xFE is an undefined S1C88 opcode */
        probe.cpu.pc = 0x1000u;
        memset(&fault, 0, sizeof(fault));
        probe_reason = mb_cpu_step(&probe.cpu, &probe.bus, &fault, &cost);
        CHECK(probe_reason == MB_STOP_UNSUPPORTED_OPCODE);
        CHECK(fault.instr_pc == 0x1000u);
        CHECK(fault.opcode_len == 1u);
        CHECK(fault.opcode[0] == 0xFEu);
    }

    /* An unmapped fetch reports illegal_access with the faulting address. */
    {
        mb_machine probe;
        mb_fault fault;
        uint32_t cost = 0u;
        mb_stop_reason probe_reason;

        mb_machine_init(&probe, mb_fixture_bios_reset_witness,
                        mb_fixture_reset_witness);
        mb_machine_reset(&probe);
        probe.cpu.pc = 0x5000u;
        memset(&fault, 0, sizeof(fault));
        probe_reason = mb_cpu_step(&probe.cpu, &probe.bus, &fault, &cost);
        CHECK(probe_reason == MB_STOP_ILLEGAL_ACCESS);
        CHECK(fault.has_address);
        CHECK(fault.address == 0x5000u);
    }

    if (failures != 0) {
        fprintf(stderr, "FAILED: %d assertion(s)\n", failures);
        return 1;
    }

    printf("PASS: tracer marker_reached cycles=44 marker=0xA5\n");
    return 0;
}
