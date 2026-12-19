#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/profile.h"

static const char *reason_name(mb_stop_reason reason)
{
    switch (reason) {
    case MB_STOP_NONE:
        return "none";
    case MB_STOP_MARKER_REACHED:
        return "marker_reached";
    case MB_STOP_UNSUPPORTED_OPCODE:
        return "unsupported_opcode";
    case MB_STOP_ILLEGAL_ACCESS:
        return "illegal_access";
    case MB_STOP_CYCLE_BUDGET_EXHAUSTED:
        return "cycle_budget_exhausted";
    }
    return "unknown";
}

static void usage(FILE *out, const char *program)
{
    fprintf(out, "Usage: %s [--bios PATH] [--cart PATH] [--cycles N] [--help]\n",
            program);
    fprintf(out, "  --bios PATH  BIOS image (default fixtures/bios_reset_witness.bin)\n");
    fprintf(out, "  --cart PATH  cartridge image (default fixtures/reset_witness.min)\n");
    fprintf(out, "  --cycles N   cycle budget (default %u)\n",
            (unsigned)MB_DEFAULT_CYCLE_BUDGET);
    fprintf(out, "  --help       show this help\n");
}

/*
 * Load a file into a fixed, zero-filled buffer. A file larger than the buffer
 * is rejected rather than truncated, so no load can run past the buffer.
 */
static int load_file(const char *path, uint8_t *buffer, size_t capacity,
                     size_t *out_len)
{
    FILE *file;
    size_t count;
    int extra;

    file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "error: cannot open %s\n", path);
        return -1;
    }

    count = fread(buffer, 1u, capacity, file);
    if (ferror(file) != 0) {
        fprintf(stderr, "error: cannot read %s\n", path);
        fclose(file);
        return -1;
    }

    extra = fgetc(file);
    if (extra != EOF) {
        fprintf(stderr, "error: %s exceeds %zu bytes\n", path, capacity);
        fclose(file);
        return -1;
    }
    fclose(file);

    *out_len = count;
    return 0;
}

int main(int argc, char **argv)
{
    const char *bios_path = "fixtures/bios_reset_witness.bin";
    const char *cart_path = "fixtures/reset_witness.min";
    uint64_t budget = MB_DEFAULT_CYCLE_BUDGET;
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    size_t bios_len = 0u;
    size_t cart_len = 0u;
    mb_machine machine;
    mb_stop_reason reason;
    int exit_code;
    int i;

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "--help") == 0) {
            usage(stdout, argv[0]);
            return 0;
        } else if (strcmp(arg, "--bios") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --bios requires a path\n");
                return 2;
            }
            bios_path = argv[++i];
        } else if (strcmp(arg, "--cart") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --cart requires a path\n");
                return 2;
            }
            cart_path = argv[++i];
        } else if (strcmp(arg, "--cycles") == 0) {
            char *end = NULL;
            unsigned long long value;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --cycles requires a number\n");
                return 2;
            }
            errno = 0;
            value = strtoull(argv[++i], &end, 0);
            if (end == argv[i] || *end != '\0' || errno == ERANGE) {
                fprintf(stderr, "error: invalid --cycles value\n");
                return 2;
            }
            budget = (uint64_t)value;
        } else {
            fprintf(stderr, "error: unknown argument %s\n", arg);
            usage(stderr, argv[0]);
            return 2;
        }
    }

    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));

    if (load_file(bios_path, bios, sizeof(bios), &bios_len) != 0) {
        return 2;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return 2;
    }
    if (bios_len == 0u || cart_len == 0u) {
        fprintf(stderr, "error: empty fixture image\n");
        return 1;
    }

    mb_machine_init(&machine, bios, cart);
    mb_machine_reset(&machine);
    machine.budget = budget;

    reason = mb_machine_run(&machine);

    printf("status: %s\n", reason_name(reason));
    printf("reason: %s\n", reason_name(reason));
    printf("pc: 0x%04X\n", (unsigned)machine.fault.instr_pc);
    printf("cycles: %" PRIu64 "\n", machine.cpu.cycles);
    printf("marker: 0x%04X = 0x%02X\n", (unsigned)machine.bus.marker_addr,
           (unsigned)machine.bus.marker_value);

    if (reason == MB_STOP_UNSUPPORTED_OPCODE) {
        if (machine.fault.opcode_len >= 2u) {
            printf("opcode: 0x%02X 0x%02X\n",
                   (unsigned)machine.fault.opcode[0],
                   (unsigned)machine.fault.opcode[1]);
        } else if (machine.fault.opcode_len == 1u) {
            printf("opcode: 0x%02X\n", (unsigned)machine.fault.opcode[0]);
        }
    }

    if (reason == MB_STOP_ILLEGAL_ACCESS && machine.fault.has_address) {
        printf("address: 0x%04X\n", (unsigned)machine.fault.address);
    }

    if (reason == MB_STOP_MARKER_REACHED) {
        if (machine.bus.marker_value == MB_CART_MARKER_VALUE) {
            exit_code = 0;
        } else {
            printf("check: marker_value_mismatch\n");
            exit_code = 1;
        }
    } else {
        exit_code = 3;
    }

    return exit_code;
}
