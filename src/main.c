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
 * Load an image into a fixed, zero-filled buffer with an explicit size
 * window. The size is checked before any bytes are read, mapped or executed:
 * a file shorter than min_size or longer than capacity is rejected. Only the
 * loaded bytes are written, so a shorter accepted cartridge keeps the zeros
 * that already fill the rest of its declared window. The path is always
 * passed as a %s argument, never as a format string.
 */
static int load_image(const char *label, const char *path, uint8_t *buffer,
                      size_t capacity, size_t min_size, size_t *out_len)
{
    FILE *file;
    long end;
    size_t length;
    size_t count;

    file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "error: cannot open %s %s\n", label, path);
        return -1;
    }
    if (fseek(file, 0L, SEEK_END) != 0) {
        fprintf(stderr, "error: cannot size %s %s\n", label, path);
        fclose(file);
        return -1;
    }
    end = ftell(file);
    if (end < 0) {
        fprintf(stderr, "error: cannot size %s %s\n", label, path);
        fclose(file);
        return -1;
    }
    length = (size_t)end;
    if (length < min_size) {
        fprintf(stderr,
                "error: %s %s is %lu bytes; minimum is %lu bytes\n",
                label, path, (unsigned long)length,
                (unsigned long)min_size);
        fclose(file);
        return -1;
    }
    if (length > capacity) {
        fprintf(stderr,
                "error: %s %s is %lu bytes; maximum is %lu bytes\n",
                label, path, (unsigned long)length,
                (unsigned long)capacity);
        fclose(file);
        return -1;
    }
    if (fseek(file, 0L, SEEK_SET) != 0) {
        fprintf(stderr, "error: cannot read %s %s\n", label, path);
        fclose(file);
        return -1;
    }
    count = fread(buffer, 1u, length, file);
    if (count != length || ferror(file) != 0) {
        fprintf(stderr, "error: cannot read %s %s\n", label, path);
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
    /* Reaching the declared frame limit is a success stop, not a fault. */
    if (m->fault.reason == MB_STOP_FRAMES_ELAPSED) {
        return MB_EXIT_PASS;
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
            const char *text;
            char *end = NULL;
            unsigned long long value;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --cycles requires a number\n");
                return MB_EXIT_USAGE;
            }
            text = argv[++i];
            /*
             * strtoull accepts a leading sign, so "--cycles -1" would wrap to
             * ULLONG_MAX and remove the hard run bound. Require a digit first
             * so a negative, empty or otherwise non-numeric value is a usage
             * error before conversion.
             */
            if (text[0] < '0' || text[0] > '9') {
                fprintf(stderr, "error: invalid --cycles value\n");
                return MB_EXIT_USAGE;
            }
            errno = 0;
            value = strtoull(text, &end, 0);
            if (end == text || *end != '\0' || errno == ERANGE) {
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

    if (load_image("BIOS", bios_path, bios, MB_BIOS_SIZE, MB_BIOS_SIZE,
                   &bios_len) != 0) {
        return MB_EXIT_USAGE;
    }
    if (load_image("cartridge", cart_path, cart, MB_CART_SIZE,
                   MB_CART_MIN_SIZE, &cart_len) != 0) {
        return MB_EXIT_USAGE;
    }

    if (!mb_machine_init(&machine, bios, cart)) {
        fprintf(stderr, "error: cannot construct the machine\n");
        return MB_EXIT_USAGE;
    }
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
