#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "minibread/machine.h"
#include "minibread/audio.h"
#include "minibread/boot.h"
#include "minibread/cart.h"
#include "minibread/input.h"
#include "minibread/profile.h"
#include "minibread/report.h"
#include "minibread/save.h"

/*
 * The Makefile passes the VERSION file through -DMB_VERSION. A direct compile
 * without the Makefile still builds, and --version then says unknown rather
 * than printing nothing.
 */
#ifndef MB_VERSION
#define MB_VERSION "unknown"
#endif

/*
 * Caller-owned audio storage for the --audio-out path. It is file-scope so a
 * 1.1M-sample buffer does not sit on the stack, and it is sized by the
 * declared worst case; --frames is capped at MB_AUDIO_MAX_FRAMES whenever
 * --audio-out is present, so the generator cannot overflow it.
 */
static int16_t audio_samples[MB_AUDIO_MAX_SAMPLES];

/*
 * Caller-owned cartridge storage. It is file-scope so the 512 KiB full-layout
 * buffer never sits on the stack; the loader reads into it and hands the
 * resolved layout to the machine.
 */
static uint8_t cart_image[MB_CART_MAX_SIZE];

static void usage(FILE *out, const char *program)
{
    fprintf(out, "Usage: %s [--bios PATH] [--cart PATH] [--cart-layout MODE] "
                 "[--boot MODE] [--evidence CLASS] [--cycles N] [--frames N] "
                 "[--stop-at handoff] "
                 "[--input PATH] [--frame-out PATH] [--frame-hashes PATH] "
                 "[--audio-out PATH] [--save PATH] [--rtc SECONDS] [--json] "
                 "[--version] [--help]\n",
            program);
    fprintf(out, "  --bios PATH     BIOS image (default fixtures/bios_reset_witness.bin)\n");
    fprintf(out, "  --cart PATH     cartridge image (default fixtures/reset_witness.min)\n");
    fprintf(out, "  --cart-layout MODE  auto (default), full or trimmed\n");
    fprintf(out, "  --boot MODE     authored (default), stock or fast\n");
    fprintf(out, "  --evidence CLASS  SYN (default), REF, HW, FRONTEND or LOCAL\n");
    fprintf(out, "  --cycles N      cycle budget (default %u, or derived "
                 "from --frames)\n",
            (unsigned)MB_DEFAULT_CYCLE_BUDGET);
    fprintf(out, "  --frames N      stop after N declared frames (success stop)\n");
    fprintf(out, "  --stop-at handoff  stop at the $2102 BIOS-to-cartridge handoff\n");
    fprintf(out, "  --input PATH    replay a frame-to-button input script "
                 "(requires --frames)\n");
    fprintf(out, "  --frame-out PATH  write the final 96x64 logical frame as a "
                 "P6 PPM (requires --frames)\n");
    fprintf(out, "  --frame-hashes PATH  write one CRC32 frame hash per "
                 "retained frame (requires --frames)\n");
    fprintf(out, "  --audio-out PATH  write the collected samples as a 22050 Hz mono WAV\n");
    fprintf(out, "  --save PATH     load before reset and store the 8 KiB EEPROM after a pass\n");
    fprintf(out, "  --rtc SECONDS   boot with the clock set, at this 24-bit seconds count\n");
    fprintf(out, "  --json          emit the fixed-schema JSON report\n");
    fprintf(out, "  --version       print the program version and exit\n");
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
                      size_t capacity, size_t min_size, size_t *out_len,
                      bool *size_mismatch)
{
    FILE *file;
    long end;
    size_t length;
    size_t count;

    if (size_mismatch != NULL) {
        *size_mismatch = false;
    }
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
        if (size_mismatch != NULL) {
            *size_mismatch = true;
        }
        fprintf(stderr,
                "error: %s %s is %lu bytes; minimum is %lu bytes\n",
                label, path, (unsigned long)length,
                (unsigned long)min_size);
        fclose(file);
        return -1;
    }
    if (length > capacity) {
        if (size_mismatch != NULL) {
            *size_mismatch = true;
        }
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
 * Load a cartridge image into the fixed buffer and return the closed loader
 * result. The open/seek/length/read sequence mirrors load_image, but the
 * result is a named refusal rather than a bare failure, so a file below
 * MB_CART_MIN_SIZE still produces a machine-readable refusal document before
 * mb_cart_validate ever runs. The path is always passed as a %s argument.
 */
static mb_cart_load_result load_cart_image(const char *path, uint8_t *buffer,
                                           size_t capacity, size_t *out_len)
{
    FILE *file;
    long end;
    size_t length;
    size_t count;

    file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "error: cannot open cartridge %s\n", path);
        return MB_CART_LOAD_UNREADABLE;
    }
    if (fseek(file, 0L, SEEK_END) != 0) {
        fprintf(stderr, "error: cannot size cartridge %s\n", path);
        fclose(file);
        return MB_CART_LOAD_UNREADABLE;
    }
    end = ftell(file);
    if (end < 0) {
        fprintf(stderr, "error: cannot size cartridge %s\n", path);
        fclose(file);
        return MB_CART_LOAD_UNREADABLE;
    }
    length = (size_t)end;
    if (length < (size_t)MB_CART_MIN_SIZE) {
        fprintf(stderr,
                "error: cartridge %s is %lu bytes; minimum is %lu bytes\n",
                path, (unsigned long)length,
                (unsigned long)MB_CART_MIN_SIZE);
        fclose(file);
        return MB_CART_LOAD_TOO_SMALL;
    }
    if (length > capacity) {
        fprintf(stderr,
                "error: cartridge %s is %lu bytes; maximum is %lu bytes\n",
                path, (unsigned long)length, (unsigned long)capacity);
        fclose(file);
        return MB_CART_LOAD_BAD_SIZE;
    }
    if (fseek(file, 0L, SEEK_SET) != 0) {
        fprintf(stderr, "error: cannot read cartridge %s\n", path);
        fclose(file);
        return MB_CART_LOAD_UNREADABLE;
    }
    count = fread(buffer, 1u, length, file);
    if (count != length || ferror(file) != 0) {
        fprintf(stderr, "error: cannot read cartridge %s\n", path);
        fclose(file);
        return MB_CART_LOAD_UNREADABLE;
    }
    fclose(file);

    *out_len = count;
    return MB_CART_LOAD_OK;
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
    if (strcmp(status, "stopped") == 0) {
        return MB_EXIT_FAULT;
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

static void put_le16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void put_le32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
    out[2] = (uint8_t)((value >> 16) & 0xFFu);
    out[3] = (uint8_t)((value >> 24) & 0xFFu);
}

/*
 * Write the collected samples as a canonical 44-byte-header RIFF/WAVE file:
 * PCM, mono, 22,050 Hz, 16-bit, byte rate 44,100, block align 2. The data
 * size is count * 2, so the declared sample count and the file length agree.
 * Samples are written little-endian, low byte first. The path is a %s
 * argument, never a format string.
 */
static int write_wav(const char *path, const mb_audio *audio)
{
    FILE *file;
    uint8_t header[44];
    uint8_t bytes[2];
    uint32_t data_size;
    size_t i;

    if (audio->count > (SIZE_MAX / 2u)) {
        fprintf(stderr, "error: audio output is too large %s\n", path);
        return -1;
    }
    data_size = (uint32_t)(audio->count * 2u);

    file = fopen(path, "wb");
    if (file == NULL) {
        fprintf(stderr, "error: cannot open audio output %s\n", path);
        return -1;
    }

    memcpy(header, "RIFF", 4u);
    put_le32(header + 4, 36u + data_size);
    memcpy(header + 8, "WAVE", 4u);
    memcpy(header + 12, "fmt ", 4u);
    put_le32(header + 16, 16u);
    put_le16(header + 20, 1u);                  /* PCM */
    put_le16(header + 22, 1u);                  /* mono */
    put_le32(header + 24, MB_AUDIO_RATE);       /* sample rate */
    put_le32(header + 28, MB_AUDIO_RATE * 2u);  /* byte rate */
    put_le16(header + 32, 2u);                  /* block align */
    put_le16(header + 34, 16u);                 /* bits per sample */
    memcpy(header + 36, "data", 4u);
    put_le32(header + 40, data_size);

    if (fwrite(header, 1u, sizeof(header), file) != sizeof(header)) {
        fprintf(stderr, "error: cannot write audio output %s\n", path);
        fclose(file);
        return -1;
    }
    for (i = 0u; i < audio->count; i++) {
        uint16_t raw = (uint16_t)audio->samples[i];
        bytes[0] = (uint8_t)(raw & 0xFFu);
        bytes[1] = (uint8_t)((raw >> 8) & 0xFFu);
        if (fwrite(bytes, 1u, sizeof(bytes), file) != sizeof(bytes)) {
            fprintf(stderr, "error: cannot write audio output %s\n", path);
            fclose(file);
            return -1;
        }
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "error: cannot close audio output %s\n", path);
        return -1;
    }
    return 0;
}

/*
 * Write one "frame <n> <8 lowercase hex>" line per retained frame in
 * chronological order. The ring retains at most MB_FRAME_HASH_CAP entries, so
 * the stream starts at frame_hash_count - MB_FRAME_HASH_CAP when older frames
 * have been dropped. The path is a %s argument, never a format string, and the
 * file is opened only here at the host boundary.
 */
static int write_frame_hashes(const char *path, const mb_machine *m)
{
    FILE *file;
    uint32_t start;
    uint32_t n;

    file = fopen(path, "w");
    if (file == NULL) {
        fprintf(stderr, "error: cannot open frame hash output %s\n", path);
        return -1;
    }
    start = m->frame_hash_count > MB_FRAME_HASH_CAP
                ? m->frame_hash_count - MB_FRAME_HASH_CAP
                : 0u;
    for (n = start; n < m->frame_hash_count; n++) {
        uint32_t hash = m->frame_hashes[n % MB_FRAME_HASH_CAP];

        if (fprintf(file, "frame %u %08x\n", (unsigned)n,
                    (unsigned)hash) < 0) {
            fprintf(stderr, "error: cannot write frame hash output %s\n",
                    path);
            fclose(file);
            return -1;
        }
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "error: cannot close frame hash output %s\n", path);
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
    const char *frame_hashes_path = NULL;
    const char *audio_out_path = NULL;
    const char *save_path = NULL;
    uint64_t budget = MB_DEFAULT_CYCLE_BUDGET;
    uint32_t frame_limit = 0u;
    uint32_t rtc_seconds = 0u;
    bool frames_limited = false;
    bool stop_at_handoff = false;
    bool have_cycles = false;
    bool have_rtc = false;
    bool bios_provided = false;
    bool json_output = false;
    mb_bios_identity_detail bios_identity;
    mb_boot_mode boot_mode = MB_BOOT_AUTHORED;
    mb_evidence_class evidence_class = MB_EVIDENCE_SYN;
    mb_cart_layout cart_layout_request = MB_CART_LAYOUT_AUTO;
    mb_cart_layout cart_layout = MB_CART_LAYOUT_UNKNOWN;
    uint8_t bios[MB_BIOS_SIZE];
    size_t bios_len = 0u;
    size_t cart_len = 0u;
    mb_machine machine;
    int i;

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "--help") == 0) {
            usage(stdout, argv[0]);
            return MB_EXIT_PASS;
        } else if (strcmp(arg, "--version") == 0) {
            printf("%s %s\n", argv[0], MB_VERSION);
            return MB_EXIT_PASS;
        } else if (strcmp(arg, "--json") == 0) {
            json_output = true;
        } else if (strcmp(arg, "--bios") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --bios requires a path\n");
                return MB_EXIT_USAGE;
            }
            bios_path = argv[++i];
            bios_provided = true;
        } else if (strcmp(arg, "--cart") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --cart requires a path\n");
                return MB_EXIT_USAGE;
            }
            cart_path = argv[++i];
        } else if (strcmp(arg, "--boot") == 0) {
            const char *text;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --boot requires a mode\n");
                return MB_EXIT_USAGE;
            }
            text = argv[++i];
            if (strcmp(text, "authored") == 0) {
                boot_mode = MB_BOOT_AUTHORED;
            } else if (strcmp(text, "stock") == 0) {
                boot_mode = MB_BOOT_STOCK;
            } else if (strcmp(text, "fast") == 0) {
                boot_mode = MB_BOOT_FAST;
            } else {
                fprintf(stderr, "error: invalid --boot value %s\n", text);
                return MB_EXIT_USAGE;
            }
        } else if (strcmp(arg, "--evidence") == 0) {
            const char *text;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --evidence requires a class\n");
                return MB_EXIT_USAGE;
            }
            text = argv[++i];
            if (strcmp(text, "SYN") == 0) {
                evidence_class = MB_EVIDENCE_SYN;
            } else if (strcmp(text, "REF") == 0) {
                evidence_class = MB_EVIDENCE_REF;
            } else if (strcmp(text, "HW") == 0) {
                evidence_class = MB_EVIDENCE_HW;
            } else if (strcmp(text, "FRONTEND") == 0) {
                evidence_class = MB_EVIDENCE_FRONTEND;
            } else if (strcmp(text, "LOCAL") == 0) {
                evidence_class = MB_EVIDENCE_LOCAL;
            } else {
                fprintf(stderr, "error: invalid --evidence value %s\n", text);
                return MB_EXIT_USAGE;
            }
        } else if (strcmp(arg, "--cart-layout") == 0) {            const char *text;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --cart-layout requires a mode\n");
                return MB_EXIT_USAGE;
            }
            text = argv[++i];
            if (strcmp(text, "auto") == 0) {
                cart_layout_request = MB_CART_LAYOUT_AUTO;
            } else if (strcmp(text, "full") == 0) {
                cart_layout_request = MB_CART_LAYOUT_FULL;
            } else if (strcmp(text, "trimmed") == 0) {
                cart_layout_request = MB_CART_LAYOUT_TRIMMED;
            } else {
                fprintf(stderr, "error: invalid --cart-layout value %s\n",
                        text);
                return MB_EXIT_USAGE;
            }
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
            value = strtoull(text, &end, 10);
            if (end == text || *end != '\0' || errno == ERANGE) {
                fprintf(stderr, "error: invalid --cycles value\n");
                return MB_EXIT_USAGE;
            }
            budget = (uint64_t)value;
            have_cycles = true;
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
        } else if (strcmp(arg, "--stop-at") == 0) {
            const char *text;

            if (i + 1 >= argc) {
                fprintf(stderr, "error: --stop-at requires a value\n");
                return MB_EXIT_USAGE;
            }
            text = argv[++i];
            if (strcmp(text, "handoff") == 0) {
                stop_at_handoff = true;
            } else {
                fprintf(stderr, "error: invalid --stop-at value %s\n", text);
                return MB_EXIT_USAGE;
            }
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
        } else if (strcmp(arg, "--frame-hashes") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --frame-hashes requires a path\n");
                return MB_EXIT_USAGE;
            }
            frame_hashes_path = argv[++i];
        } else if (strcmp(arg, "--audio-out") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --audio-out requires a path\n");
                return MB_EXIT_USAGE;
            }
            audio_out_path = argv[++i];
        } else if (strcmp(arg, "--save") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --save requires a path\n");
                return MB_EXIT_USAGE;
            }
            save_path = argv[++i];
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

    /*
     * --audio-out needs a bounded run so the fixed sample buffer cannot
     * overflow. The MB_AUDIO_MAX_FRAMES cap applies only here: a display-only
     * run keeps --frames independent of the audio bound.
     */
    if (audio_out_path != NULL) {
        if (!frames_limited) {
            fprintf(stderr, "error: --audio-out requires --frames\n");
            return MB_EXIT_USAGE;
        }
        if (frame_limit > MB_AUDIO_MAX_FRAMES) {
            fprintf(stderr,
                    "error: --frames %u exceeds the %u-frame audio bound\n",
                    (unsigned)frame_limit, (unsigned)MB_AUDIO_MAX_FRAMES);
            return MB_EXIT_USAGE;
        }
    }

    /*
     * --frame-out needs a frame boundary: the logical frame is rendered on
     * the frame tick, so without --frames the run would write an all-black
     * PPM. Require the same frame bound as --audio-out.
     */
    if (frame_out_path != NULL && !frames_limited) {
        fprintf(stderr, "error: --frame-out requires --frames\n");
        return MB_EXIT_USAGE;
    }

    /*
     * --frame-hashes needs the frame tick that fills the ring, so it requires
     * the same frame bound as --frame-out.
     */
    if (frame_hashes_path != NULL && !frames_limited) {
        fprintf(stderr, "error: --frame-hashes requires --frames\n");
        return MB_EXIT_USAGE;
    }

    /*
     * --input needs a frame timeline: frame ticks, and therefore every event
     * after frame 0, run only for a frame-limited run. Require --frames so a
     * script is never parsed and then silently ignored.
     */
    if (input_path != NULL && !frames_limited) {
        fprintf(stderr, "error: --input requires --frames\n");
        return MB_EXIT_USAGE;
    }

    /*
     * A frame-limited run must be able to reach its final frame. The default
     * budget only covers about 17 declared frames, so when the caller sets
     * --frames without --cycles, derive a budget that covers the request plus
     * one frame of headroom. An explicit --cycles always wins, so a caller can
     * still bound a frame run more tightly.
     */
    if (frames_limited && !have_cycles) {
        uint64_t needed = (uint64_t)frame_limit *
                              (uint64_t)MB_BUS_CYCLES_PER_FRAME +
                          (uint64_t)MB_BUS_CYCLES_PER_FRAME;

        if (needed > budget) {
            budget = needed;
        }
    }

    /*
     * A stock claim needs an explicitly supplied BIOS. The authored default
     * is never silently reused for a stock run, and a stock run is refused
     * before any guest cycle when --bios is absent.
     */
    if (boot_mode == MB_BOOT_STOCK && !bios_provided) {
        if (json_output) {
            mb_report_boot_refusal_json("bios_required", cart_layout_request,
                                        boot_mode, NULL, stdout);
        } else {
            fprintf(stderr,
                    "error: --boot stock requires an explicit --bios\n");
        }
        return MB_EXIT_USAGE;
    }

    memset(bios, 0, sizeof(bios));
    memset(cart_image, 0, sizeof(cart_image));
    memset(&bios_identity, 0, sizeof(bios_identity));

    {
        bool bios_size_mismatch = false;

        if (load_image("BIOS", bios_path, bios, MB_BIOS_SIZE, MB_BIOS_SIZE,
                       &bios_len, &bios_size_mismatch) != 0) {
            /*
             * A wrong-size BIOS is a boot refusal, not only a usage error.
             * Emit the fixed document so --json never bypasses the refusal
             * contract; the identity detail records the size failure and the
             * later checks did not run.
             */
            if (json_output && bios_size_mismatch) {
                mb_bios_identity_detail detail;

                memset(&detail, 0, sizeof(detail));
                detail.checked = true;
                detail.size_ok = false;
                detail.result = MB_BIOS_IDENTITY_BAD_SIZE;
                mb_report_boot_refusal_json("bios_not_stock",
                                            cart_layout_request, boot_mode,
                                            &detail, stdout);
            }
            return MB_EXIT_USAGE;
        }
    }

    /*
     * Stock boot runs the structural identity checks on the loaded BIOS. A
     * non-stock result refuses before the cartridge is validated or any guest
     * cycle runs; there is no FreeBIOS fallback.
     */
    if (boot_mode == MB_BOOT_STOCK &&
        mb_bios_check_identity(bios, bios_len, &bios_identity) !=
            MB_BIOS_IDENTITY_STOCK) {
        if (json_output) {
            mb_report_boot_refusal_json("bios_not_stock", cart_layout_request,
                                        boot_mode, &bios_identity, stdout);
        } else {
            fprintf(stderr, "error: BIOS %s is not a stock image: %s\n",
                    bios_path,
                    mb_bios_identity_name(bios_identity.result));
        }
        return MB_EXIT_USAGE;
    }

    /*
     * Load and validate the cartridge before construction. The size-first
     * host path refuses a file below MB_CART_MIN_SIZE (TOO_SMALL) or above the
     * buffer (BAD_SIZE); mb_cart_validate then applies the closed refusal set
     * to the in-memory image. Every refusal is machine-readable with --json
     * and stops before mb_machine_init_cart and mb_machine_reset, so no guest
     * cycle runs.
     */
    {
        mb_cart_load_result cart_result =
            load_cart_image(cart_path, cart_image, MB_CART_MAX_SIZE,
                            &cart_len);

        if (cart_result == MB_CART_LOAD_OK) {
            cart_result = mb_cart_validate_for_boot(cart_image, cart_len,
                                                    cart_layout_request,
                                                    boot_mode, &cart_layout);
            if (cart_result != MB_CART_LOAD_OK && !json_output) {
                fprintf(stderr, "error: cartridge %s: %s\n", cart_path,
                        mb_cart_load_result_name(cart_result));
                if (boot_mode == MB_BOOT_STOCK &&
                    cart_result == MB_CART_LOAD_MISSING_HEADER) {
                    fprintf(stderr,
                            "hint: a stock run needs a full image; pass "
                            "--cart-layout trimmed or use --boot "
                            "authored|fast\n");
                }
            }
        }
        if (cart_result != MB_CART_LOAD_OK) {
            if (json_output) {
                mb_report_refusal_json(cart_result, cart_layout_request,
                                       boot_mode, stdout);
            }
            return MB_EXIT_USAGE;
        }
    }

    if (!mb_machine_init_cart(&machine, bios, bios_len, cart_image, cart_len,
                              cart_layout)) {
        fprintf(stderr, "error: cannot construct the machine\n");
        return MB_EXIT_USAGE;
    }
    mb_machine_set_boot_mode(&machine, boot_mode);
    machine.evidence = evidence_class;
    if (boot_mode == MB_BOOT_STOCK) {
        mb_machine_set_bios_identity(&machine, &bios_identity);
    }

    /*
     * Bind the audio buffer after construction and before reset. Reset clears
     * the run counters but keeps the caller-owned pointer and capacity.
     */
    mb_audio_init(&machine.audio, audio_samples, MB_AUDIO_MAX_SAMPLES);

    /*
     * Load the save before reset so the 8 KiB EEPROM payload survives into
     * the run. A missing file is not an error: the array stays zeroed. Any
     * other refusal is bounded and stops before the guest runs.
     */
    if (save_path != NULL) {
        size_t save_len = 0u;
        mb_save_result load_result =
            mb_save_load(save_path, machine.eeprom.data, MB_EEPROM_SIZE,
                         &save_len);

        if (load_result != MB_SAVE_OK && load_result != MB_SAVE_MISSING) {
            if (json_output) {
                mb_report_save_refusal_json(load_result, stdout);
            } else {
                fprintf(stderr, "error: save %s: %s\n", save_path,
                        mb_save_result_name(load_result));
            }
            return MB_EXIT_USAGE;
        }
        if (load_result == MB_SAVE_OK && save_len != MB_EEPROM_SIZE) {
            if (json_output) {
                mb_report_save_refusal_json(MB_SAVE_ERR_LENGTH, stdout);
            } else {
                fprintf(stderr,
                        "error: save %s: expected %u payload bytes, got %lu\n",
                        save_path, (unsigned)MB_EEPROM_SIZE,
                        (unsigned long)save_len);
            }
            return MB_EXIT_USAGE;
        }
        if (load_result == MB_SAVE_OK) {
            machine.save_loaded = true;
            /*
             * Hash the raw 8 KiB payload after the load and before reset.
             * Reset preserves the array; the hash never covers the 14-byte
             * MBSV container header.
             */
            machine.eeprom_before_crc32 =
                mb_crc32(machine.eeprom.data, MB_EEPROM_SIZE);
        }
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
        mb_machine_restore_clock(&machine, rtc_seconds);
    }
    /*
     * Fast boot is the labelled diagnostic exception: it enters the cartridge
     * at the declared vector with the post-BIOS state and never reads the
     * reset vector. Authored and stock boot use the reset path.
     */
    if (boot_mode == MB_BOOT_FAST) {
        mb_machine_fast_boot(&machine);
    } else {
        mb_machine_reset(&machine);
    }

    machine.budget = budget;
    /*
     * Arm the handoff stop after reset: reset clears the latch but leaves the
     * caller-requested stop policy intact, so the flag is set once here.
     */
    machine.stop_at_handoff = stop_at_handoff;
    /*
     * Reset clears the frame fields, so arm the frame limit afterwards. The
     * budget and the frame limit stay independent: whichever is reached first
     * stops the run. No audio frame cap applies without --audio-out.
     */
    if (frames_limited) {
        machine.frames_limited = true;
        machine.frame_limit = frame_limit;
        machine.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    }

    (void)mb_machine_run(&machine);

    if (frame_out_path != NULL) {
        /*
         * A run can stop before the first frame tick (marker, fault or a
         * short budget). Render the current state once so the artifact
         * never silently becomes an all-black frame.
         */
        if (machine.display.frames_rendered == 0u) {
            mb_machine_render_now(&machine);
        }
        if (write_ppm(frame_out_path, &machine.display) != 0) {
            return MB_EXIT_USAGE;
        }
    }

    if (frame_hashes_path != NULL) {
        if (write_frame_hashes(frame_hashes_path, &machine) != 0) {
            return MB_EXIT_USAGE;
        }
    }

    if (audio_out_path != NULL) {
        if (write_wav(audio_out_path, &machine.audio) != 0) {
            return MB_EXIT_USAGE;
        }
    }

    /*
     * Persist the EEPROM only after a passing run, so a fault can never
     * replace a good save with a partial one. A failed store is bounded and
     * leaves any existing save byte-identical.
     */
    if (save_path != NULL && strcmp(mb_report_status_name(&machine), "pass") == 0) {
        mb_save_result store_result;

        /*
         * Hash the raw payload before the store so the report compares the
         * loaded state with the state the guest produced. A failed store is
         * bounded and leaves any existing save byte-identical.
         */
        machine.eeprom_after_crc32 =
            mb_crc32(machine.eeprom.data, MB_EEPROM_SIZE);
        machine.have_eeprom_hashes = true;
        store_result =
            mb_save_store(save_path, machine.eeprom.data, MB_EEPROM_SIZE);

        if (store_result != MB_SAVE_OK) {
            fprintf(stderr, "error: save %s: %s\n", save_path,
                    mb_save_result_name(store_result));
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
