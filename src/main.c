#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/report.h"

static void usage(FILE *out, const char *program)
{
    fprintf(out, "Usage: %s [--bios PATH] [--cart PATH] [--cycles N] "
                 "[--json] [--help]\n", program);
    fprintf(out, "  --bios PATH  BIOS image (default fixtures/bios_reset_witness.bin)\n");
    fprintf(out, "  --cart PATH  cartridge image (default fixtures/reset_witness.min)\n");
    fprintf(out, "  --cycles N   cycle budget (default %u)\n",
            (unsigned)MB_DEFAULT_CYCLE_BUDGET);
    fprintf(out, "  --json       emit the fixed-schema JSON report\n");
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

/* Map the finished run to an exit code exactly once. */
static int exit_code_for(const mb_machine *m)
{
    if (m->fault.reason == MB_STOP_MARKER_REACHED) {
        if (m->bus.marker_written &&
            m->bus.marker_value == MB_CART_MARKER_VALUE) {
            return MB_EXIT_PASS;
        }
        return MB_EXIT_CHECK_FAILURE;
    }
    return MB_EXIT_FAULT;
}

int main(int argc, char **argv)
{
    const char *bios_path = "fixtures/bios_reset_witness.bin";
    const char *cart_path = "fixtures/reset_witness.min";
    uint64_t budget = MB_DEFAULT_CYCLE_BUDGET;
    bool json_output = false;
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_SIZE];
    size_t bios_len = 0u;
    size_t cart_len = 0u;
    mb_machine machine;
    int i;

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "--help") == 0) {
            usage(stdout, argv[0]);
            return MB_EXIT_PASS;
        } else if (strcmp(arg, "--json") == 0) {
            json_output = true;
        } else if (strcmp(arg, "--bios") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --bios requires a path\n");
                return MB_EXIT_USAGE;
            }
            bios_path = argv[++i];
        } else if (strcmp(arg, "--cart") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --cart requires a path\n");
                return MB_EXIT_USAGE;
            }
            cart_path = argv[++i];
        } else if (strcmp(arg, "--cycles") == 0) {
            char *end = NULL;
            unsigned long long value;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --cycles requires a number\n");
                return MB_EXIT_USAGE;
            }
            errno = 0;
            value = strtoull(argv[++i], &end, 0);
            if (end == argv[i] || *end != '\0' || errno == ERANGE) {
                fprintf(stderr, "error: invalid --cycles value\n");
                return MB_EXIT_USAGE;
            }
            budget = (uint64_t)value;
        } else {
            fprintf(stderr, "error: unknown argument %s\n", arg);
            usage(stderr, argv[0]);
            return MB_EXIT_USAGE;
        }
    }

    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));

    if (load_file(bios_path, bios, sizeof(bios), &bios_len) != 0) {
        return MB_EXIT_USAGE;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return MB_EXIT_USAGE;
    }
    if (bios_len == 0u || cart_len == 0u) {
        fprintf(stderr, "error: empty fixture image\n");
        return MB_EXIT_USAGE;
    }

    mb_machine_init(&machine, bios, cart);
    mb_machine_reset(&machine);
    machine.budget = budget;

    (void)mb_machine_run(&machine);

    if (json_output) {
        mb_report_json(&machine, stdout);
    } else {
        mb_report_human(&machine, stdout);
    }

    return exit_code_for(&machine);
}
