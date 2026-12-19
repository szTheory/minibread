#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/input.h"
#include "minibread/profile.h"
#include "minibread/report.h"

static void usage(FILE *out, const char *program)
{
    fprintf(out, "Usage: %s [--bios PATH] [--cart PATH] [--cycles N] "
                 "[--frames N] [--input PATH] [--frame-out PATH] "
                 "[--rtc SECONDS] [--json] [--help]\n", program);
    fprintf(out, "  --bios PATH     BIOS image (default fixtures/bios_reset_witness.bin)\n");
    fprintf(out, "  --cart PATH     cartridge image (default fixtures/reset_witness.min)\n");
    fprintf(out, "  --cycles N      cycle budget (default %u)\n",
            (unsigned)MB_DEFAULT_CYCLE_BUDGET);
    fprintf(out, "  --frames N      stop after N declared frames (success stop)\n");
    fprintf(out, "  --input PATH    replay a frame-to-button input script\n");
    fprintf(out, "  --frame-out PATH  write the final 96x64 logical frame as a P6 PPM\n");
    fprintf(out, "  --rtc SECONDS   inject the initial 24-bit RTC seconds counter\n");
    fprintf(out, "  --json          emit the fixed-schema JSON report\n");
    fprintf(out, "  --help          show this help\n");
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

/*
 * Declarative input script: each non-blank, non-comment line is
 * "<frame> <BUTTON> <down|up>". The frame is base-10 0..1000000, BUTTON is an
 * exact uppercase name and the state is exactly down or up. The first
 * malformed line is rejected with the path and 1-based line number. The path
 * is always a %s argument, never a format string, and the line buffer is a
 * fixed 256 bytes so a long line cannot grow the parse.
 */
#define MB_INPUT_MAX_FRAME 1000000u
#define MB_INPUT_LINE_SIZE 256u

static int parse_input_script(mb_machine *m, const char *path)
{
    FILE *file;
    char line[MB_INPUT_LINE_SIZE];
    unsigned long line_no = 0u;
    uint32_t last_frame = 0u;
    bool have_last = false;
    size_t event_count = 0u;

    file = fopen(path, "r");
    if (file == NULL) {
        fprintf(stderr, "error: cannot open input script %s\n", path);
        return -1;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *cursor = line;
        char *token;
        char *end = NULL;
        unsigned long frame_value;
        uint8_t button = 0u;
        bool pressed;

        line_no++;

        /* A line that fills the buffer without a newline is overlong. */
        if (strchr(line, '\n') == NULL && !feof(file)) {
            fprintf(stderr, "error: %s:%lu: line is too long\n", path,
                    line_no);
            fclose(file);
            return -1;
        }

        /* Skip leading whitespace, then blank and comment lines. */
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r') {
            cursor++;
        }
        if (*cursor == '\0' || *cursor == '\n' || *cursor == '#') {
            continue;
        }

        /* Frame: base-10, no sign, at most MB_INPUT_MAX_FRAME. */
        token = strtok(cursor, " \t\r\n");
        if (token == NULL || token[0] < '0' || token[0] > '9') {
            fprintf(stderr, "error: %s:%lu: malformed frame\n", path,
                    line_no);
            fclose(file);
            return -1;
        }
        errno = 0;
        frame_value = strtoul(token, &end, 10);
        if (end == token || *end != '\0' || errno == ERANGE ||
            frame_value > (unsigned long)MB_INPUT_MAX_FRAME) {
            fprintf(stderr, "error: %s:%lu: invalid frame\n", path, line_no);
            fclose(file);
            return -1;
        }

        /* Button: one exact uppercase name. */
        token = strtok(NULL, " \t\r\n");
        if (token == NULL || !mb_input_button_from_name(token, &button)) {
            fprintf(stderr, "error: %s:%lu: unknown button\n", path, line_no);
            fclose(file);
            return -1;
        }

        /* State: exactly down or up. */
        token = strtok(NULL, " \t\r\n");
        if (token == NULL ||
            (strcmp(token, "down") != 0 && strcmp(token, "up") != 0)) {
            fprintf(stderr, "error: %s:%lu: state must be down or up\n", path,
                    line_no);
            fclose(file);
            return -1;
        }
        pressed = strcmp(token, "down") == 0;

        /* No trailing tokens after the state. */
        if (strtok(NULL, " \t\r\n") != NULL) {
            fprintf(stderr, "error: %s:%lu: trailing tokens\n", path,
                    line_no);
            fclose(file);
            return -1;
        }

        /* Frames must not decrease; the table holds at most 64 events. */
        if (have_last && (uint32_t)frame_value < last_frame) {
            fprintf(stderr, "error: %s:%lu: frame %lu is before frame %lu\n",
                    path, line_no, frame_value, (unsigned long)last_frame);
            fclose(file);
            return -1;
        }
        if (event_count >= (size_t)MB_INPUT_MAX_EVENTS) {
            fprintf(stderr, "error: %s:%lu: more than %u events\n", path,
                    line_no, (unsigned)MB_INPUT_MAX_EVENTS);
            fclose(file);
            return -1;
        }
        if (!mb_input_add_event(&m->input, (uint32_t)frame_value, button,
                                pressed)) {
            fprintf(stderr, "error: %s:%lu: cannot add event\n", path,
                    line_no);
            fclose(file);
            return -1;
        }
        event_count++;
        last_frame = (uint32_t)frame_value;
        have_last = true;
    }

    if (ferror(file) != 0) {
        fprintf(stderr, "error: cannot read input script %s\n", path);
        fclose(file);
        return -1;
    }
    fclose(file);
    return 0;
}

/*
 * Map the finished run to an exit code exactly once. The report module is the
 * only classifier; the runner translates its three status strings.
 */
static int exit_code_for(const mb_machine *m)
{
    const char *status = mb_report_status_name(m);

    if (strcmp(status, "pass") == 0) {
        return MB_EXIT_PASS;
    }
    if (strcmp(status, "check_failure") == 0) {
        return MB_EXIT_CHECK_FAILURE;
    }
    return MB_EXIT_FAULT;
}

/*
 * Write the logical framebuffer as a binary P6 PPM: the fixed 13-byte header
 * "P6\n96 64\n255\n", then one RGB triple per pixel, top-to-bottom and
 * left-to-right. A lit bit is white and a clear bit is black, so the file is
 * exactly 13 + 96*64*3 = 18445 bytes. The path is a %s argument, never a
 * format string.
 */
static int write_ppm(const char *path, const mb_display *display)
{
    FILE *file;
    uint8_t row[MB_DISPLAY_WIDTH * 3u];
    uint32_t x;
    uint32_t y;

    file = fopen(path, "wb");
    if (file == NULL) {
        fprintf(stderr, "error: cannot open frame output %s\n", path);
        return -1;
    }
    if (fputs("P6\n96 64\n255\n", file) == EOF) {
        fprintf(stderr, "error: cannot write frame output %s\n", path);
        fclose(file);
        return -1;
    }
    for (y = 0u; y < MB_DISPLAY_HEIGHT; y++) {
        for (x = 0u; x < MB_DISPLAY_WIDTH; x++) {
            uint8_t value = mb_display_pixel(display, x, y) != 0u ? 255u : 0u;
            row[x * 3u] = value;
            row[x * 3u + 1u] = value;
            row[x * 3u + 2u] = value;
        }
        if (fwrite(row, 1u, sizeof(row), file) != sizeof(row)) {
            fprintf(stderr, "error: cannot write frame output %s\n", path);
            fclose(file);
            return -1;
        }
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "error: cannot close frame output %s\n", path);
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *bios_path = "fixtures/bios_reset_witness.bin";
    const char *cart_path = "fixtures/reset_witness.min";
    const char *input_path = NULL;
    const char *frame_out_path = NULL;
    uint64_t budget = MB_DEFAULT_CYCLE_BUDGET;
    uint32_t frame_limit = 0u;
    uint32_t rtc_seconds = 0u;
    bool frames_limited = false;
    bool have_rtc = false;
    bool json_output = false;
    uint8_t bios[MB_BIOS_SIZE];
    uint8_t cart[MB_CART_MAX_SIZE];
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
        } else if (strcmp(arg, "--frames") == 0) {
            const char *text;
            char *end = NULL;
            unsigned long long value;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --frames requires a number\n");
                return MB_EXIT_USAGE;
            }
            text = argv[++i];
            /*
             * Base 10 only: a leading zero is not octal here, and a leading
             * sign would wrap past the hard frame bound. Require a digit and
             * reject 0 and any value wider than uint32_t.
             */
            if (text[0] < '0' || text[0] > '9') {
                fprintf(stderr, "error: invalid --frames value\n");
                return MB_EXIT_USAGE;
            }
            errno = 0;
            value = strtoull(text, &end, 10);
            if (end == text || *end != '\0' || errno == ERANGE ||
                value == 0u || value > (unsigned long long)UINT32_MAX) {
                fprintf(stderr, "error: invalid --frames value\n");
                return MB_EXIT_USAGE;
            }
            frame_limit = (uint32_t)value;
            frames_limited = true;
        } else if (strcmp(arg, "--input") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --input requires a path\n");
                return MB_EXIT_USAGE;
            }
            input_path = argv[++i];
        } else if (strcmp(arg, "--frame-out") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --frame-out requires a path\n");
                return MB_EXIT_USAGE;
            }
            frame_out_path = argv[++i];
        } else if (strcmp(arg, "--rtc") == 0) {
            const char *text;
            char *end = NULL;
            unsigned long long value;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --rtc requires a number\n");
                return MB_EXIT_USAGE;
            }
            text = argv[++i];
            if (text[0] < '0' || text[0] > '9') {
                fprintf(stderr, "error: invalid --rtc value\n");
                return MB_EXIT_USAGE;
            }
            errno = 0;
            value = strtoull(text, &end, 10);
            if (end == text || *end != '\0' || errno == ERANGE ||
                value > 0xFFFFFFu) {
                fprintf(stderr, "error: invalid --rtc value\n");
                return MB_EXIT_USAGE;
            }
            rtc_seconds = (uint32_t)value;
            have_rtc = true;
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
    if (load_image("cartridge", cart_path, cart, MB_CART_MAX_SIZE,
                   MB_CART_MIN_SIZE, &cart_len) != 0) {
        return MB_EXIT_USAGE;
    }

    if (!mb_machine_init_sized(&machine, bios, bios_len, cart, cart_len)) {
        fprintf(stderr, "error: cannot construct the machine\n");
        return MB_EXIT_USAGE;
    }

    /*
     * Parse the script after the machine is constructed and before reset, so
     * the loaded events survive the reset and frame 0 sees them.
     */
    if (input_path != NULL) {
        if (parse_input_script(&machine, input_path) != 0) {
            return MB_EXIT_USAGE;
        }
    }

    /*
     * Inject the RTC start before reset: reset keeps the injected counter and
     * re-arms the cycle-driven advance from the fresh cycle count.
     */
    if (have_rtc) {
        mb_machine_set_rtc(&machine, rtc_seconds);
    }
    mb_machine_reset(&machine);

    machine.budget = budget;
    /*
     * Reset clears the frame fields, so arm the frame limit afterwards. The
     * budget and the frame limit stay independent: whichever is reached first
     * stops the run. No audio frame cap applies without --audio-out.
     */
    if (frames_limited) {
        machine.frames_limited = true;
        machine.frame_limit = frame_limit;
        machine.next_frame_cycle = (uint64_t)MB_CYCLES_PER_FRAME;
    }

    (void)mb_machine_run(&machine);

    if (frame_out_path != NULL) {
        if (write_ppm(frame_out_path, &machine.display) != 0) {
            return MB_EXIT_USAGE;
        }
    }

    if (json_output) {
        mb_report_json(&machine, stdout);
    } else {
        mb_report_human(&machine, stdout);
    }

    return exit_code_for(&machine);
}
