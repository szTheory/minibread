/*
 * dlopen harness for the packaged libretro core.
 *
 * This is the primary behavioral proof for the exact artifact: it opens
 * build/minibread_libretro.so (or .dylib) with dlopen, resolves the retro_*
 * symbols with dlsym, installs recording callbacks and drives the core. A
 * missing symbol fails the run and prints its name.
 *
 * Modes:
 *   --smoke     ART CART          two retro_run calls, video and audio present
 *   --metadata  ART               static system/AV metadata and version
 *   --lifecycle ART CART          init/load/run/unload/deinit and negatives
 *   --bios-discovery ART CART     declared option wins, broken override fails
 *                                 closed, system-directory bios.min accepted
 *   --handoff   ART BIOS CART     stock BIOS + full cart reach the fixed
 *                                 handoff log once; missing/non-stock BIOS
 *                                 refuse closed; authored content makes no claim
 *   --scenario  ART CART INPUT OUT 12 frames compared against the runner
 *   --long-run  ART CART          run past the retired session bound, then
 *                                 prove a button release still advances
 *
 * Paths are relative to the repository root; the Makefile and the plan's
 * verify command run it from there.
 */

#define _POSIX_C_SOURCE 200809L

#include <dlfcn.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "libretro.h"
#include "minibread/input.h"
#include "minibread/profile.h"

#define MB_SCENARIO_FRAMES 12u
#define MB_SCENARIO_TOTAL_SAMPLES 3675u
#define MB_SCENARIO_PEAK 16384
#define MB_SCRIPT_MAX_EVENTS 64u
#define MB_PATH_SIZE 512u
/* Past the retired 3600-frame per-session budget, with margin. */
#define MB_LONG_RUN_FRAMES 3700u
/* Declared handoff bound: the stock BIOS reaches $2102 near frame 16. */
#define MB_HANDOFF_FRAMES 180u
#define MB_LOG_MAX_LINES 32u
#define MB_LOG_LINE_SIZE 256u

typedef struct {
    unsigned (*api_version)(void);
    void (*set_environment)(retro_environment_t);
    void (*set_video_refresh)(retro_video_refresh_t);
    void (*set_audio_sample)(retro_audio_sample_t);
    void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
    void (*set_input_poll)(retro_input_poll_t);
    void (*set_input_state)(retro_input_state_t);
    void (*init)(void);
    void (*deinit)(void);
    void (*get_system_info)(struct retro_system_info *);
    void (*get_system_av_info)(struct retro_system_av_info *);
    void (*set_controller_port_device)(unsigned, unsigned);
    void (*reset)(void);
    void (*run)(void);
    bool (*load_game)(const struct retro_game_info *);
    bool (*load_game_special)(unsigned, const struct retro_game_info *,
                              size_t);
    void (*unload_game)(void);
    unsigned (*get_region)(void);
    void *(*get_memory_data)(unsigned);
    size_t (*get_memory_size)(unsigned);
    size_t (*serialize_size)(void);
    bool (*serialize)(void *, size_t);
    bool (*unserialize)(const void *, size_t);
    void (*cheat_reset)(void);
    void (*cheat_set)(unsigned, bool, const char *);
} mb_core;

static void *g_lib;
static mb_core g_core;

static int video_calls;
static int audio_batch_calls;
static int audio_sample_calls;
static int poll_calls;
static size_t audio_frames_total;
static int env_pixel_format_requests;
static int env_input_descriptor_calls;
static int env_core_option_calls;
static const char *env_core_option_key;
static const char *env_core_option_default;
static enum retro_pixel_format env_requested_format;
static bool env_allow_pixel_format = true;
static const char *g_system_dir;
static const char *g_bios_option;

static uint16_t last_frame[MB_DISPLAY_WIDTH * MB_DISPLAY_HEIGHT];
static unsigned last_width;
static unsigned last_height;
static size_t last_pitch;

static uint8_t current_mask;

static int16_t mono_accum[MB_SCENARIO_FRAMES * 307u + 16u];
static size_t mono_accum_count;
static int16_t mono_peak;

/* The core's fixed log lines, captured through the frontend log interface. */
static char g_log_lines[MB_LOG_MAX_LINES][MB_LOG_LINE_SIZE];
static unsigned g_log_line_count;

static void log_cb(enum retro_log_level level, const char *fmt, ...)
{
    va_list args;

    (void)level;
    if (fmt == NULL || g_log_line_count >= (unsigned)MB_LOG_MAX_LINES) {
        return;
    }
    va_start(args, fmt);
    (void)vsnprintf(g_log_lines[g_log_line_count], MB_LOG_LINE_SIZE, fmt,
                    args);
    va_end(args);
    g_log_line_count++;
}

static unsigned count_log_matches(const char *needle)
{
    unsigned count = 0u;
    unsigned i;

    for (i = 0u; i < g_log_line_count; i++) {
        if (strstr(g_log_lines[i], needle) != NULL) {
            count++;
        }
    }
    return count;
}

static void reset_recording(void)
{
    video_calls = 0;
    audio_batch_calls = 0;
    audio_sample_calls = 0;
    poll_calls = 0;
    audio_frames_total = 0u;
    env_pixel_format_requests = 0;
    env_input_descriptor_calls = 0;
    env_core_option_calls = 0;
    env_core_option_key = NULL;
    env_core_option_default = NULL;
    env_requested_format = RETRO_PIXEL_FORMAT_0RGB1555;
    g_system_dir = NULL;
    g_bios_option = NULL;
    memset(last_frame, 0, sizeof(last_frame));
    last_width = 0u;
    last_height = 0u;
    last_pitch = 0u;
    current_mask = 0u;
    mono_accum_count = 0u;
    mono_peak = 0;
    g_log_line_count = 0u;
}

#define LOAD(field, name)                                                 \
    do {                                                                  \
        *(void **)(&g_core.field) = dlsym(g_lib, name);                   \
        if (g_core.field == NULL) {                                       \
            fprintf(stderr, "FAIL: missing symbol: %s\n", name);          \
            return 1;                                                     \
        }                                                                 \
    } while (0)

static int load_core(const char *path)
{
    g_lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (g_lib == NULL) {
        fprintf(stderr, "FAIL: dlopen %s: %s\n", path, dlerror());
        return 1;
    }

    LOAD(api_version, "retro_api_version");
    LOAD(set_environment, "retro_set_environment");
    LOAD(set_video_refresh, "retro_set_video_refresh");
    LOAD(set_audio_sample, "retro_set_audio_sample");
    LOAD(set_audio_sample_batch, "retro_set_audio_sample_batch");
    LOAD(set_input_poll, "retro_set_input_poll");
    LOAD(set_input_state, "retro_set_input_state");
    LOAD(init, "retro_init");
    LOAD(deinit, "retro_deinit");
    LOAD(get_system_info, "retro_get_system_info");
    LOAD(get_system_av_info, "retro_get_system_av_info");
    LOAD(set_controller_port_device, "retro_set_controller_port_device");
    LOAD(reset, "retro_reset");
    LOAD(run, "retro_run");
    LOAD(load_game, "retro_load_game");
    LOAD(load_game_special, "retro_load_game_special");
    LOAD(unload_game, "retro_unload_game");
    LOAD(get_region, "retro_get_region");
    LOAD(get_memory_data, "retro_get_memory_data");
    LOAD(get_memory_size, "retro_get_memory_size");
    LOAD(serialize_size, "retro_serialize_size");
    LOAD(serialize, "retro_serialize");
    LOAD(unserialize, "retro_unserialize");
    LOAD(cheat_reset, "retro_cheat_reset");
    LOAD(cheat_set, "retro_cheat_set");
    return 0;
}

static bool env_cb(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        env_pixel_format_requests++;
        if (data != NULL) {
            env_requested_format = *(const enum retro_pixel_format *)data;
        }
        return env_allow_pixel_format;
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        env_input_descriptor_calls++;
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS: {
        const struct retro_core_option_definition *definitions =
            (const struct retro_core_option_definition *)data;

        env_core_option_calls++;
        if (definitions != NULL) {
            env_core_option_key = definitions[0].key;
            env_core_option_default = definitions[0].default_value;
        }
        return true;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *variable = (struct retro_variable *)data;

        if (variable == NULL || variable->key == NULL) {
            return false;
        }
        if (strcmp(variable->key, "minibread_bios") == 0) {
            variable->value = g_bios_option;
            return true;
        }
        variable->value = NULL;
        return false;
    }
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        if (data == NULL) {
            return false;
        }
        *(const char **)data = g_system_dir;
        return g_system_dir != NULL;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
        struct retro_log_callback *log = (struct retro_log_callback *)data;

        if (log == NULL) {
            return false;
        }
        log->log = log_cb;
        return true;
    }
    default:
        return false;
    }
}

static void video_cb(const void *data, unsigned width, unsigned height,
                     size_t pitch)
{
    unsigned y;

    video_calls++;
    last_width = width;
    last_height = height;
    last_pitch = pitch;
    if (data == NULL || width > MB_DISPLAY_WIDTH || height > MB_DISPLAY_HEIGHT) {
        return;
    }
    for (y = 0u; y < height; y++) {
        memcpy(&last_frame[y * MB_DISPLAY_WIDTH],
               (const uint8_t *)data + (size_t)y * pitch,
               (size_t)width * sizeof(uint16_t));
    }
}

static void audio_sample_cb(int16_t left, int16_t right)
{
    (void)right;
    audio_sample_calls++;
    audio_frames_total++;
    if (mono_accum_count < sizeof(mono_accum) / sizeof(mono_accum[0])) {
        mono_accum[mono_accum_count++] = left;
    }
}

static size_t audio_batch_cb(const int16_t *data, size_t frames)
{
    size_t i;

    audio_batch_calls++;
    audio_frames_total += frames;
    for (i = 0u; i < frames; i++) {
        int16_t sample = data[i * 2u];
        int32_t magnitude = sample < 0 ? -(int32_t)sample : (int32_t)sample;

        if (mono_accum_count <
            sizeof(mono_accum) / sizeof(mono_accum[0])) {
            mono_accum[mono_accum_count++] = sample;
        }
        if (magnitude > (int32_t)mono_peak) {
            mono_peak = (int16_t)magnitude;
        }
    }
    return frames;
}

static void poll_cb(void)
{
    poll_calls++;
}

static int16_t state_cb(unsigned port, unsigned device, unsigned index,
                        unsigned id)
{
    unsigned bit;

    if (port != 0u || device != RETRO_DEVICE_JOYPAD || index != 0u) {
        return 0;
    }
    switch (id) {
    case RETRO_DEVICE_ID_JOYPAD_A:
        bit = (unsigned)MB_BTN_A;
        break;
    case RETRO_DEVICE_ID_JOYPAD_B:
        bit = (unsigned)MB_BTN_B;
        break;
    case RETRO_DEVICE_ID_JOYPAD_X:
        bit = (unsigned)MB_BTN_C;
        break;
    case RETRO_DEVICE_ID_JOYPAD_UP:
        bit = (unsigned)MB_BTN_UP;
        break;
    case RETRO_DEVICE_ID_JOYPAD_DOWN:
        bit = (unsigned)MB_BTN_DOWN;
        break;
    case RETRO_DEVICE_ID_JOYPAD_LEFT:
        bit = (unsigned)MB_BTN_LEFT;
        break;
    case RETRO_DEVICE_ID_JOYPAD_RIGHT:
        bit = (unsigned)MB_BTN_RIGHT;
        break;
    case RETRO_DEVICE_ID_JOYPAD_START:
        bit = (unsigned)MB_BTN_POWER;
        break;
    default:
        return 0;
    }
    return (current_mask & (uint8_t)(1u << bit)) != 0u ? 1 : 0;
}

static void install_callbacks(void)
{
    g_core.set_environment(env_cb);
    g_core.set_video_refresh(video_cb);
    g_core.set_audio_sample(audio_sample_cb);
    g_core.set_audio_sample_batch(audio_batch_cb);
    g_core.set_input_poll(poll_cb);
    g_core.set_input_state(state_cb);
}

/* Read a file into a fixed buffer with an explicit size window. */
static int load_file(const char *path, uint8_t *buffer, size_t capacity,
                     size_t *out_len)
{
    FILE *file;
    long end;
    size_t length;
    size_t count;

    file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    if (fseek(file, 0L, SEEK_END) != 0) {
        fprintf(stderr, "FAIL: cannot size %s\n", path);
        fclose(file);
        return 1;
    }
    end = ftell(file);
    if (end < 0) {
        fprintf(stderr, "FAIL: cannot size %s\n", path);
        fclose(file);
        return 1;
    }
    length = (size_t)end;
    if (length > capacity) {
        fprintf(stderr, "FAIL: %s is %lu bytes; maximum is %lu\n", path,
                (unsigned long)length, (unsigned long)capacity);
        fclose(file);
        return 1;
    }
    if (fseek(file, 0L, SEEK_SET) != 0) {
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        fclose(file);
        return 1;
    }
    count = fread(buffer, 1u, length, file);
    if (count != length || ferror(file) != 0) {
        fprintf(stderr, "FAIL: cannot read %s\n", path);
        fclose(file);
        return 1;
    }
    fclose(file);
    *out_len = count;
    return 0;
}

/* Read the single-line VERSION file; the core must report the same string. */
static int read_version(char *out, size_t capacity)
{
    FILE *file;
    size_t length;

    file = fopen("VERSION", "rb");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open VERSION\n");
        return 1;
    }
    if (fgets(out, (int)capacity, file) == NULL) {
        fprintf(stderr, "FAIL: cannot read VERSION\n");
        fclose(file);
        return 1;
    }
    fclose(file);
    length = strlen(out);
    while (length > 0u && (out[length - 1u] == '\n' || out[length - 1u] == '\r')) {
        out[--length] = '\0';
    }
    return 0;
}

static int same_string(const char *a, const char *b)
{
    return a != NULL && b != NULL && strcmp(a, b) == 0;
}

static uint16_t max_pixel(void)
{
    uint16_t maximum = 0u;
    size_t i;

    for (i = 0u; i < sizeof(last_frame) / sizeof(last_frame[0]); i++) {
        if (last_frame[i] > maximum) {
            maximum = last_frame[i];
        }
    }
    return maximum;
}

static size_t count_lit(void)
{
    size_t i;
    size_t lit = 0u;

    for (i = 0u; i < sizeof(last_frame) / sizeof(last_frame[0]); i++) {
        if (last_frame[i] == 0u) {
            lit++;
        }
    }
    return lit;
}

static int run_smoke(const char *core_path, const char *cart_path)
{
    static uint8_t cart[MB_CART_MAX_SIZE];
    size_t cart_len = 0u;
    struct retro_game_info game;

    reset_recording();
    if (load_core(core_path) != 0) {
        return 1;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (cart_len < (size_t)MB_CART_MIN_SIZE) {
        fprintf(stderr, "FAIL: %s is too short for a cartridge\n", cart_path);
        return 1;
    }

    install_callbacks();
    g_core.init();

    game.path = cart_path;
    game.data = cart;
    game.size = cart_len;
    game.meta = NULL;
    if (!g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: retro_load_game rejected %s\n", cart_path);
        return 1;
    }

    g_core.run();
    g_core.run();

    if (video_calls != 2) {
        fprintf(stderr, "FAIL: expected 2 video callbacks, got %d\n",
                video_calls);
        return 1;
    }
    if (audio_frames_total == 0u) {
        fprintf(stderr, "FAIL: expected a nonzero audio frame total\n");
        return 1;
    }

    g_core.unload_game();
    g_core.deinit();
    dlclose(g_lib);
    g_lib = NULL;

    printf("PASS: smoke (video calls %d, audio frames %lu)\n", video_calls,
           (unsigned long)audio_frames_total);
    return 0;
}

static int run_metadata(const char *core_path)
{
    struct retro_system_info info;
    struct retro_system_av_info av;
    char version[64];
    double delta;

    reset_recording();
    if (load_core(core_path) != 0) {
        return 1;
    }
    if (read_version(version, sizeof(version)) != 0) {
        return 1;
    }

    if (g_core.api_version() != RETRO_API_VERSION) {
        fprintf(stderr, "FAIL: retro_api_version is not %d\n",
                RETRO_API_VERSION);
        return 1;
    }

    memset(&info, 0, sizeof(info));
    g_core.get_system_info(&info);
    if (!same_string(info.library_name, "MiniBread")) {
        fprintf(stderr, "FAIL: library_name is not MiniBread\n");
        return 1;
    }
    if (!same_string(info.library_version, version)) {
        fprintf(stderr, "FAIL: library_version %s is not VERSION %s\n",
                info.library_version != NULL ? info.library_version : "(null)",
                version);
        return 1;
    }
    if (!same_string(info.valid_extensions, "min")) {
        fprintf(stderr, "FAIL: valid_extensions is not min\n");
        return 1;
    }
    if (info.need_fullpath) {
        fprintf(stderr, "FAIL: need_fullpath is true\n");
        return 1;
    }
    if (info.block_extract) {
        fprintf(stderr, "FAIL: block_extract is true\n");
        return 1;
    }

    memset(&av, 0, sizeof(av));
    g_core.get_system_av_info(&av);
    if (av.geometry.base_width != MB_DISPLAY_WIDTH ||
        av.geometry.base_height != MB_DISPLAY_HEIGHT ||
        av.geometry.max_width != MB_DISPLAY_WIDTH ||
        av.geometry.max_height != MB_DISPLAY_HEIGHT) {
        fprintf(stderr, "FAIL: geometry is not %ux%u\n", MB_DISPLAY_WIDTH,
                MB_DISPLAY_HEIGHT);
        return 1;
    }
    delta = av.timing.fps - (double)MB_FPS;
    if (delta < 0.0) {
        delta = -delta;
    }
    if (delta > 0.000001) {
        fprintf(stderr, "FAIL: fps is not %u\n", (unsigned)MB_FPS);
        return 1;
    }
    delta = av.timing.sample_rate - (double)MB_AUDIO_RATE;
    if (delta < 0.0) {
        delta = -delta;
    }
    if (delta > 0.000001) {
        fprintf(stderr, "FAIL: sample_rate is not %u\n",
                (unsigned)MB_AUDIO_RATE);
        return 1;
    }
    delta = (double)av.geometry.aspect_ratio -
            ((double)MB_DISPLAY_WIDTH / (double)MB_DISPLAY_HEIGHT);
    if (delta < 0.0) {
        delta = -delta;
    }
    if (delta > 0.0001) {
        fprintf(stderr, "FAIL: aspect ratio is not %u/%u\n", MB_DISPLAY_WIDTH,
                MB_DISPLAY_HEIGHT);
        return 1;
    }

    if (g_core.get_region() != RETRO_REGION_NTSC) {
        fprintf(stderr, "FAIL: retro_get_region is not NTSC\n");
        return 1;
    }
    if (g_core.serialize_size() != 0u) {
        fprintf(stderr, "FAIL: retro_serialize_size is not 0\n");
        return 1;
    }
    g_core.cheat_reset();
    g_core.cheat_set(0u, true, "00");
    if (env_cb(0x7FFFFFFFu, NULL)) {
        fprintf(stderr, "FAIL: unknown environment command returned true\n");
        return 1;
    }

    dlclose(g_lib);
    g_lib = NULL;
    printf("PASS: metadata (api 1, version %s, 96x64, 72.0 fps, 22050 Hz, "
           "min)\n", version);
    return 0;
}

static int run_lifecycle(const char *core_path, const char *cart_path)
{
    static uint8_t cart[MB_CART_MAX_SIZE];
    uint8_t short_cart[16];
    uint8_t *oversized;
    size_t cart_len = 0u;
    struct retro_game_info game;
    void *sram_loaded;
    void *sram_after_run;
    void *sram_after_unload;

    reset_recording();
    if (load_core(core_path) != 0) {
        return 1;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (cart_len < (size_t)MB_CART_MIN_SIZE) {
        fprintf(stderr, "FAIL: %s is too short for a cartridge\n", cart_path);
        return 1;
    }
    oversized = (uint8_t *)malloc((size_t)MB_CART_MAX_SIZE + 1u);
    if (oversized == NULL) {
        fprintf(stderr, "FAIL: cannot allocate the oversized content\n");
        return 1;
    }
    memset(short_cart, 0, sizeof(short_cart));
    memset(oversized, 0, (size_t)MB_CART_MAX_SIZE + 1u);

    install_callbacks();
    g_core.init();

    /* SRAM is unavailable before a game is loaded. */
    if (g_core.get_memory_data(RETRO_MEMORY_SAVE_RAM) != NULL) {
        fprintf(stderr, "FAIL: SRAM is non-NULL before load\n");
        free(oversized);
        return 1;
    }

    if (g_core.load_game(NULL)) {
        fprintf(stderr, "FAIL: retro_load_game(NULL) returned true\n");
        free(oversized);
        return 1;
    }
    game.path = NULL;
    game.data = short_cart;
    game.size = sizeof(short_cart);
    game.meta = NULL;
    if (g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: short content was accepted\n");
        free(oversized);
        return 1;
    }
    game.data = oversized;
    game.size = (size_t)MB_CART_MAX_SIZE + 1u;
    if (g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: oversized content was accepted\n");
        free(oversized);
        return 1;
    }
    if (g_core.load_game_special(0u, &game, 1u)) {
        fprintf(stderr, "FAIL: retro_load_game_special returned true\n");
        free(oversized);
        return 1;
    }

    game.path = cart_path;
    game.data = cart;
    game.size = cart_len;
    game.meta = NULL;
    if (!g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: retro_load_game rejected %s\n", cart_path);
        free(oversized);
        return 1;
    }

    sram_loaded = g_core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if (sram_loaded == NULL) {
        fprintf(stderr, "FAIL: SRAM is NULL after load\n");
        free(oversized);
        return 1;
    }
    if (g_core.get_memory_size(RETRO_MEMORY_SAVE_RAM) !=
        (size_t)MB_EEPROM_SIZE) {
        fprintf(stderr, "FAIL: SRAM size is not %u\n", (unsigned)MB_EEPROM_SIZE);
        free(oversized);
        return 1;
    }
    if (g_core.get_memory_data(RETRO_MEMORY_RTC) == NULL ||
        g_core.get_memory_size(RETRO_MEMORY_RTC) != 4u) {
        fprintf(stderr, "FAIL: clock record is not exposed as 4 bytes\n");
        free(oversized);
        return 1;
    }
    if (g_core.get_memory_size(RETRO_MEMORY_SYSTEM_RAM) != 0u) {
        fprintf(stderr, "FAIL: non-SRAM memory size is not 0\n");
        free(oversized);
        return 1;
    }
    if (g_core.serialize_size() != 0u) {
        fprintf(stderr, "FAIL: retro_serialize_size is not 0\n");
        free(oversized);
        return 1;
    }
    if (g_core.serialize(NULL, 0u) || g_core.unserialize(NULL, 0u)) {
        fprintf(stderr, "FAIL: serialize/unserialize returned true\n");
        free(oversized);
        return 1;
    }

    g_core.run();
    if (video_calls != 1) {
        fprintf(stderr, "FAIL: expected 1 video callback, got %d\n",
                video_calls);
        free(oversized);
        return 1;
    }
    if (audio_frames_total == 0u) {
        fprintf(stderr, "FAIL: expected a nonzero audio frame total\n");
        free(oversized);
        return 1;
    }
    if (poll_calls < 1) {
        fprintf(stderr, "FAIL: retro_run did not poll input\n");
        free(oversized);
        return 1;
    }
    if (env_pixel_format_requests != 1) {
        fprintf(stderr, "FAIL: expected one SET_PIXEL_FORMAT request, got %d\n",
                env_pixel_format_requests);
        free(oversized);
        return 1;
    }
    if (env_requested_format != RETRO_PIXEL_FORMAT_RGB565) {
        fprintf(stderr, "FAIL: core did not request RGB565\n");
        free(oversized);
        return 1;
    }
    if (env_input_descriptor_calls != 1) {
        fprintf(stderr, "FAIL: expected one SET_INPUT_DESCRIPTORS call, got "
                        "%d\n", env_input_descriptor_calls);
        free(oversized);
        return 1;
    }
    if (max_pixel() != 0xFFFFu || count_lit() == 0u ||
        count_lit() > MB_DISPLAY_WIDTH * MB_DISPLAY_HEIGHT / 2u) {
        fprintf(stderr, "FAIL: RGB565 frame is not black on white\n");
        free(oversized);
        return 1;
    }

    sram_after_run = g_core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if (sram_after_run != sram_loaded) {
        fprintf(stderr, "FAIL: SRAM pointer changed across a run\n");
        free(oversized);
        return 1;
    }

    g_core.unload_game();
    sram_after_unload = g_core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if (sram_after_unload != NULL) {
        fprintf(stderr, "FAIL: SRAM is non-NULL after unload\n");
        free(oversized);
        return 1;
    }
    g_core.deinit();

    /* Fallback: a frontend that refuses RGB565 still gets a frame. */
    reset_recording();
    env_allow_pixel_format = false;
    install_callbacks();
    g_core.init();
    if (!g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: load failed in the pixel-format fallback\n");
        free(oversized);
        return 1;
    }
    if (env_requested_format != RETRO_PIXEL_FORMAT_RGB565) {
        fprintf(stderr, "FAIL: fallback run did not request RGB565 first\n");
        free(oversized);
        return 1;
    }
    g_core.run();
    if (video_calls != 1) {
        fprintf(stderr, "FAIL: fallback run delivered no frame\n");
        free(oversized);
        return 1;
    }
    if (max_pixel() != 0x7FFFu || count_lit() == 0u ||
        count_lit() > MB_DISPLAY_WIDTH * MB_DISPLAY_HEIGHT / 2u) {
        fprintf(stderr, "FAIL: fallback frame is not black on white\n");
        free(oversized);
        return 1;
    }
    g_core.unload_game();
    g_core.deinit();
    env_allow_pixel_format = true;

    free(oversized);
    dlclose(g_lib);
    g_lib = NULL;
    printf("PASS: lifecycle (negatives, SRAM lifetime, pixel-format "
           "fallback)\n");
    return 0;
}

/*
 * Regression for the retired 3600-frame session budget. The adapter used to
 * arm a cycle budget equal to 3600 frames; once reached, retro_run latched a
 * cycle-budget stop and stopped stepping, so video and input froze while the
 * last frame kept being re-delivered. Run past that old bound with A held,
 * release it, and require the next frame to change.
 */
static int run_long_run(const char *core_path, const char *cart_path)
{
    static uint8_t cart[MB_CART_MAX_SIZE];
    size_t cart_len = 0u;
    struct retro_game_info game;
    uint32_t frame;

    reset_recording();
    if (load_core(core_path) != 0) {
        return 1;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (cart_len < (size_t)MB_CART_MIN_SIZE) {
        fprintf(stderr, "FAIL: %s is too short for a cartridge\n", cart_path);
        return 1;
    }

    install_callbacks();
    g_core.init();

    game.path = cart_path;
    game.data = cart;
    game.size = cart_len;
    game.meta = NULL;
    if (!g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: retro_load_game rejected %s\n", cart_path);
        return 1;
    }

    current_mask = (uint8_t)(1u << MB_BTN_A);
    for (frame = 0u; frame < MB_LONG_RUN_FRAMES; frame++) {
        g_core.run();
    }
    if (video_calls != (int)MB_LONG_RUN_FRAMES) {
        fprintf(stderr, "FAIL: expected %u video callbacks, got %d\n",
                (unsigned)MB_LONG_RUN_FRAMES, video_calls);
        return 1;
    }
    if (count_lit() != 4u) {
        fprintf(stderr,
                "FAIL: the held-A frame has %lu lit pixels, expected 4\n",
                (unsigned long)count_lit());
        return 1;
    }

    current_mask = 0u;
    g_core.run();
    if (count_lit() != 2u) {
        fprintf(stderr,
                "FAIL: the core stopped advancing after %u frames: a button "
                "release left %lu lit pixels, expected 2\n",
                (unsigned)MB_LONG_RUN_FRAMES, (unsigned long)count_lit());
        return 1;
    }

    g_core.unload_game();
    g_core.deinit();
    dlclose(g_lib);
    g_lib = NULL;

    printf("PASS: long run (%u frames, button release still advances)\n",
           (unsigned)MB_LONG_RUN_FRAMES);
    return 0;
}

/* Write a fixture image to a host path for the discovery test. */
static int write_file(const char *path, const uint8_t *data, size_t len)
{
    FILE *file;

    file = fopen(path, "wb");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    if (fwrite(data, 1u, len, file) != len) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        fclose(file);
        return 1;
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "FAIL: cannot close %s\n", path);
        return 1;
    }
    return 0;
}

/*
 * Prove the closed BIOS discovery order (D-21): a BIOS-shaped bios.min in the
 * system directory lets a full-layout cartridge load, and an empty system
 * directory fails closed. The fixture is synthetic and redistributable; no
 * real firmware is read.
 */
static int run_bios_discovery(const char *core_path, const char *cart_path)
{
    static uint8_t cart[MB_CART_MAX_SIZE];
    uint8_t bios[MB_BIOS_SIZE];
    size_t cart_len = 0u;
    size_t bios_len = 0u;
    struct retro_game_info game;
    char bios_dir[MB_PATH_SIZE];
    char empty_dir[MB_PATH_SIZE];
    char bios_path[MB_PATH_SIZE];
    char missing_path[MB_PATH_SIZE];
    bool bios_dir_created = false;
    bool empty_dir_created = false;
    bool initialized = false;
    int written;
    int failed = 0;

    bios_dir[0] = '\0';
    empty_dir[0] = '\0';
    bios_path[0] = '\0';
    missing_path[0] = '\0';

    reset_recording();
    if (load_core(core_path) != 0) {
        return 1;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (load_file("fixtures/bios_stock_shaped.bin", bios, sizeof(bios),
                  &bios_len) != 0) {
        return 1;
    }
    if (bios_len != (size_t)MB_BIOS_SIZE) {
        fprintf(stderr, "FAIL: the BIOS fixture is %lu bytes, expected %u\n",
                (unsigned long)bios_len, (unsigned)MB_BIOS_SIZE);
        return 1;
    }

    written = snprintf(bios_dir, sizeof(bios_dir), "build/bios-discovery-%ld",
                       (long)getpid());
    if (written < 0 || (size_t)written >= sizeof(bios_dir)) {
        fprintf(stderr, "FAIL: cannot build the temporary system path\n");
        return 1;
    }
    written = snprintf(empty_dir, sizeof(empty_dir),
                       "build/bios-discovery-empty-%ld", (long)getpid());
    if (written < 0 || (size_t)written >= sizeof(empty_dir)) {
        fprintf(stderr, "FAIL: cannot build the empty system path\n");
        return 1;
    }

    if (mkdir(bios_dir, 0700) != 0) {
        fprintf(stderr, "FAIL: cannot create a temporary system directory\n");
        return 1;
    }
    bios_dir_created = true;
    if (mkdir(empty_dir, 0700) != 0) {
        fprintf(stderr, "FAIL: cannot create an empty system directory\n");
        goto cleanup;
    }
    empty_dir_created = true;
    if (snprintf(bios_path, sizeof(bios_path), "%s/bios.min", bios_dir) < 0) {
        fprintf(stderr, "FAIL: cannot build the bios.min path\n");
        failed = 1;
        goto cleanup;
    }
    if (snprintf(missing_path, sizeof(missing_path), "%s/missing.bin",
                 bios_dir) < 0) {
        fprintf(stderr, "FAIL: cannot build the broken-override path\n");
        failed = 1;
        goto cleanup;
    }
    if (write_file(bios_path, bios, bios_len) != 0) {
        failed = 1;
        goto cleanup;
    }

    install_callbacks();
    if (env_core_option_calls == 0 || env_core_option_key == NULL ||
        strcmp(env_core_option_key, "minibread_bios") != 0 ||
        env_core_option_default == NULL ||
        strcmp(env_core_option_default, "system") != 0) {
        fprintf(stderr,
                "FAIL: the minibread_bios core option was not declared\n");
        failed = 1;
    }
    g_core.init();
    initialized = true;

    game.path = cart_path;
    game.data = cart;
    game.size = cart_len;
    game.meta = NULL;

    /* 1. The system-directory bios.min loads a full cartridge. */
    g_bios_option = NULL;
    g_system_dir = bios_dir;
    if (!g_core.load_game(&game)) {
        fprintf(stderr,
                "FAIL: a full cartridge with a discovered bios.min was "
                "rejected\n");
        failed = 1;
    } else {
        g_core.unload_game();
    }

    /* 2. The declared "system" default still falls through to bios.min. */
    g_bios_option = "system";
    g_system_dir = bios_dir;
    if (!g_core.load_game(&game)) {
        fprintf(stderr,
                "FAIL: the declared system default did not fall through to "
                "bios.min\n");
        failed = 1;
    } else {
        g_core.unload_game();
    }

    /* 3. A valid option path wins with no usable system directory. */
    g_bios_option = bios_path;
    g_system_dir = empty_dir;
    if (!g_core.load_game(&game)) {
        fprintf(stderr,
                "FAIL: a valid minibread_bios override was not used\n");
        failed = 1;
    } else {
        g_core.unload_game();
    }

    /*
     * 4. A broken override fails closed even when a valid bios.min is
     * present, proving the option is exclusive rather than a hint.
     */
    g_bios_option = missing_path;
    g_system_dir = bios_dir;
    if (g_core.load_game(&game)) {
        fprintf(stderr,
                "FAIL: a broken minibread_bios override fell through to "
                "bios.min\n");
        failed = 1;
    }

    /* 5. No option and an empty system directory fails closed. */
    g_bios_option = NULL;
    g_system_dir = empty_dir;
    if (g_core.load_game(&game)) {
        fprintf(stderr,
                "FAIL: an empty system directory was accepted for a full "
                "cartridge\n");
        failed = 1;
    }

cleanup:
    g_system_dir = NULL;
    g_bios_option = NULL;
    if (initialized) {
        g_core.deinit();
    }
    if (g_lib != NULL) {
        dlclose(g_lib);
        g_lib = NULL;
    }
    if (bios_path[0] != '\0') {
        (void)unlink(bios_path);
    }
    if (bios_dir_created) {
        (void)rmdir(bios_dir);
    }
    if (empty_dir_created) {
        (void)rmdir(empty_dir);
    }

    if (failed != 0) {
        return 1;
    }
    printf("PASS: bios discovery (declared option wins, broken override "
           "fails closed, bios.min accepted)\n");
    return 0;
}

/*
 * Prove the shipped core reports the stock handoff headlessly and fails closed
 * on a missing or non-stock BIOS.
 *
 * Positive: the minibread_bios option names the supplied BIOS and the full
 * cartridge loads. After the declared frame bound the log holds exactly one
 * fixed MiniBread: handoff reached line.
 *
 * Negatives: no BIOS refuses with bios_not_found, a 4096-byte image with a
 * wrong reset word refuses with bios_not_stock, and a trimmed authored cart
 * uses the embedded synthetic BIOS and never makes a stock handoff claim.
 * None of the negatives emits the handoff line.
 */
static int run_handoff(const char *core_path, const char *bios_path,
                       const char *cart_path)
{
    static uint8_t cart[MB_CART_MAX_SIZE];
    uint8_t nonstock[MB_BIOS_SIZE];
    uint8_t trimmed[1024];
    size_t cart_len = 0u;
    size_t trimmed_len = 0u;
    struct retro_game_info game;
    char nonstock_path[MB_PATH_SIZE];
    uint32_t frame;
    int written;
    int failed = 0;
    int positive_video_calls = 0;
    bool initialized = false;

    nonstock_path[0] = '\0';
    memset(nonstock, 0, sizeof(nonstock));

    reset_recording();
    if (load_core(core_path) != 0) {
        return 1;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (cart_len < (size_t)MB_CART_MIN_SIZE) {
        fprintf(stderr, "FAIL: %s is too short for a cartridge\n", cart_path);
        return 1;
    }

    install_callbacks();
    g_core.init();
    initialized = true;

    game.path = cart_path;
    game.data = cart;
    game.size = cart_len;
    game.meta = NULL;

    /* 1. A supplied stock BIOS and a full cart reach the handoff once. */
    g_bios_option = bios_path;
    g_system_dir = NULL;
    if (!g_core.load_game(&game)) {
        fprintf(stderr,
                "FAIL: a full cartridge with a supplied BIOS was rejected\n");
        failed = 1;
        goto cleanup;
    }
    for (frame = 0u; frame < MB_HANDOFF_FRAMES; frame++) {
        g_core.run();
    }
    /* Capture the positive run's video callbacks before the negatives reset
     * the recording. The count is evidence that the shipped core delivered
     * video; it is never a substitute for the handoff line. */
    positive_video_calls = video_calls;
    if (count_log_matches("MiniBread: handoff reached") != 1u) {
        fprintf(stderr, "FAIL: expected exactly one stock handoff line, got "
                        "%u\n",
                count_log_matches("MiniBread: handoff reached"));
        failed = 1;
        goto cleanup;
    }
    g_core.unload_game();

    /* 2. No BIOS fails closed with bios_not_found and no handoff line. */
    reset_recording();
    if (g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: a full cartridge with no BIOS was accepted\n");
        failed = 1;
        goto cleanup;
    }
    if (count_log_matches("bios_not_found") != 1u) {
        fprintf(stderr, "FAIL: the no-BIOS refusal did not log bios_not_found\n");
        failed = 1;
        goto cleanup;
    }
    if (count_log_matches("handoff reached") != 0u) {
        fprintf(stderr, "FAIL: the no-BIOS refusal emitted a handoff line\n");
        failed = 1;
        goto cleanup;
    }

    /* 3. A non-stock 4096-byte image refuses with bios_not_stock. */
    written = snprintf(nonstock_path, sizeof(nonstock_path),
                       "build/handoff-nonstock-%ld.bin", (long)getpid());
    if (written < 0 || (size_t)written >= sizeof(nonstock_path)) {
        fprintf(stderr, "FAIL: cannot build the non-stock BIOS path\n");
        failed = 1;
        goto cleanup;
    }
    if (write_file(nonstock_path, nonstock, sizeof(nonstock)) != 0) {
        failed = 1;
        goto cleanup;
    }
    reset_recording();
    g_bios_option = nonstock_path;
    g_system_dir = NULL;
    if (g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: a non-stock BIOS was accepted\n");
        failed = 1;
        goto cleanup;
    }
    if (count_log_matches("bios_not_stock") != 1u) {
        fprintf(stderr,
                "FAIL: the non-stock refusal did not log bios_not_stock\n");
        failed = 1;
        goto cleanup;
    }
    if (count_log_matches("handoff reached") != 0u) {
        fprintf(stderr, "FAIL: the non-stock refusal emitted a handoff line\n");
        failed = 1;
        goto cleanup;
    }

    /* 4. A trimmed authored cart uses the synthetic BIOS and makes no claim. */
    if (load_file("fixtures/reset_witness.min", trimmed, sizeof(trimmed),
                  &trimmed_len) != 0) {
        failed = 1;
        goto cleanup;
    }
    reset_recording();
    g_bios_option = "build/missing-handoff-bios.bin";
    g_system_dir = NULL;
    game.path = "fixtures/reset_witness.min";
    game.data = trimmed;
    game.size = trimmed_len;
    game.meta = NULL;
    if (!g_core.load_game(&game)) {
        fprintf(stderr,
                "FAIL: a trimmed cartridge did not use the synthetic BIOS\n");
        failed = 1;
        goto cleanup;
    }
    for (frame = 0u; frame < MB_HANDOFF_FRAMES; frame++) {
        g_core.run();
    }
    if (count_log_matches("MiniBread: handoff reached") != 0u) {
        fprintf(stderr,
                "FAIL: an authored run emitted the stock handoff line\n");
        failed = 1;
        goto cleanup;
    }
    g_core.unload_game();

cleanup:
    g_bios_option = NULL;
    g_system_dir = NULL;
    if (initialized) {
        g_core.deinit();
    }
    if (g_lib != NULL) {
        dlclose(g_lib);
        g_lib = NULL;
    }
    if (nonstock_path[0] != '\0') {
        (void)unlink(nonstock_path);
    }

    if (failed != 0) {
        return 1;
    }
    printf("handoff_log_lines: 1\n");
    printf("handoff_video_calls: %d\n", positive_video_calls);
    printf("handoff_negative_bios_not_found: 1\n");
    printf("handoff_negative_bios_not_stock: 1\n");
    printf("handoff_negative_authored_no_stock: 1\n");
    printf("PASS: handoff (stock line once; missing and non-stock BIOS "
           "refused; authored cart makes no stock claim)\n");
    return 0;
}

#define MB_SCRIPT_MAX_FRAME 1000000u
#define MB_SCRIPT_LINE_SIZE 256u

typedef struct {
    uint32_t frame;
    unsigned bit;
    bool pressed;
} script_event;

static int button_bit(const char *name, unsigned *bit)
{
    static const struct {
        const char *name;
        unsigned bit;
    } names[] = {
        { "A", (unsigned)MB_BTN_A },
        { "B", (unsigned)MB_BTN_B },
        { "C", (unsigned)MB_BTN_C },
        { "UP", (unsigned)MB_BTN_UP },
        { "DOWN", (unsigned)MB_BTN_DOWN },
        { "LEFT", (unsigned)MB_BTN_LEFT },
        { "RIGHT", (unsigned)MB_BTN_RIGHT },
        { "POWER", (unsigned)MB_BTN_POWER }
    };
    size_t i;

    for (i = 0u; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(name, names[i].name) == 0) {
            *bit = names[i].bit;
            return 0;
        }
    }
    return 1;
}

/*
 * Parse the same declarative script grammar as src/main.c: one
 * "<frame> <BUTTON> <down|up>" per non-blank, non-comment line, non-decreasing
 * frames and at most MB_SCRIPT_MAX_EVENTS events.
 */
static int parse_script(const char *path, script_event *events, size_t *count)
{
    FILE *file;
    char line[MB_SCRIPT_LINE_SIZE];
    unsigned long line_no = 0u;
    uint32_t last_frame = 0u;
    bool have_last = false;
    size_t event_count = 0u;

    file = fopen(path, "r");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open input script %s\n", path);
        return 1;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *cursor = line;
        char *token;
        char *end = NULL;
        unsigned long frame_value;
        unsigned bit = 0u;
        bool pressed;

        line_no++;

        if (strchr(line, '\n') == NULL && !feof(file)) {
            fprintf(stderr, "FAIL: %s:%lu: line is too long\n", path, line_no);
            fclose(file);
            return 1;
        }
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r') {
            cursor++;
        }
        if (*cursor == '\0' || *cursor == '\n' || *cursor == '#') {
            continue;
        }

        token = strtok(cursor, " \t\r\n");
        if (token == NULL || token[0] < '0' || token[0] > '9') {
            fprintf(stderr, "FAIL: %s:%lu: malformed frame\n", path, line_no);
            fclose(file);
            return 1;
        }
        errno = 0;
        frame_value = strtoul(token, &end, 10);
        if (end == token || *end != '\0' || errno == ERANGE ||
            frame_value > (unsigned long)MB_SCRIPT_MAX_FRAME) {
            fprintf(stderr, "FAIL: %s:%lu: invalid frame\n", path, line_no);
            fclose(file);
            return 1;
        }

        token = strtok(NULL, " \t\r\n");
        if (token == NULL || button_bit(token, &bit) != 0) {
            fprintf(stderr, "FAIL: %s:%lu: unknown button\n", path, line_no);
            fclose(file);
            return 1;
        }

        token = strtok(NULL, " \t\r\n");
        if (token == NULL ||
            (strcmp(token, "down") != 0 && strcmp(token, "up") != 0)) {
            fprintf(stderr, "FAIL: %s:%lu: state must be down or up\n", path,
                    line_no);
            fclose(file);
            return 1;
        }
        pressed = strcmp(token, "down") == 0;

        if (strtok(NULL, " \t\r\n") != NULL) {
            fprintf(stderr, "FAIL: %s:%lu: trailing tokens\n", path, line_no);
            fclose(file);
            return 1;
        }
        if (have_last && (uint32_t)frame_value < last_frame) {
            fprintf(stderr, "FAIL: %s:%lu: frames must not decrease\n", path,
                    line_no);
            fclose(file);
            return 1;
        }
        if (event_count >= (size_t)MB_SCRIPT_MAX_EVENTS) {
            fprintf(stderr, "FAIL: %s:%lu: more than %u events\n", path,
                    line_no, (unsigned)MB_SCRIPT_MAX_EVENTS);
            fclose(file);
            return 1;
        }

        events[event_count].frame = (uint32_t)frame_value;
        events[event_count].bit = bit;
        events[event_count].pressed = pressed;
        event_count++;
        last_frame = (uint32_t)frame_value;
        have_last = true;
    }

    if (ferror(file) != 0) {
        fprintf(stderr, "FAIL: cannot read input script %s\n", path);
        fclose(file);
        return 1;
    }
    fclose(file);
    *count = event_count;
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

/* Write the final frame exactly like src/main.c: a P6 PPM, 13-byte header. */
static int write_ppm(const char *out_dir)
{
    char path[MB_PATH_SIZE];
    FILE *file;
    uint32_t x;
    uint32_t y;

    if (snprintf(path, sizeof(path), "%s/frame.ppm", out_dir) < 0) {
        fprintf(stderr, "FAIL: cannot build the frame path\n");
        return 1;
    }
    file = fopen(path, "wb");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    if (fputs("P6\n96 64\n255\n", file) == EOF) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        fclose(file);
        return 1;
    }
    for (y = 0u; y < MB_DISPLAY_HEIGHT; y++) {
        for (x = 0u; x < MB_DISPLAY_WIDTH; x++) {
            uint8_t value =
                last_frame[y * MB_DISPLAY_WIDTH + x] == 0u ? 255u : 0u;
            uint8_t rgb[3];

            rgb[0] = value;
            rgb[1] = value;
            rgb[2] = value;
            if (fwrite(rgb, 1u, sizeof(rgb), file) != sizeof(rgb)) {
                fprintf(stderr, "FAIL: cannot write %s\n", path);
                fclose(file);
                return 1;
            }
        }
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "FAIL: cannot close %s\n", path);
        return 1;
    }
    return 0;
}

/* Write the collected mono samples like src/main.c: 44-byte RIFF header. */
static int write_wav(const char *out_dir, const int16_t *samples, size_t count)
{
    char path[MB_PATH_SIZE];
    FILE *file;
    uint8_t header[44];
    uint8_t bytes[2];
    uint32_t data_size;
    size_t i;

    if (count > (SIZE_MAX / 2u)) {
        fprintf(stderr, "FAIL: audio output is too large\n");
        return 1;
    }
    data_size = (uint32_t)(count * 2u);
    if (snprintf(path, sizeof(path), "%s/audio.wav", out_dir) < 0) {
        fprintf(stderr, "FAIL: cannot build the audio path\n");
        return 1;
    }
    file = fopen(path, "wb");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }

    memcpy(header, "RIFF", 4u);
    put_le32(header + 4, 36u + data_size);
    memcpy(header + 8, "WAVE", 4u);
    memcpy(header + 12, "fmt ", 4u);
    put_le32(header + 16, 16u);
    put_le16(header + 20, 1u);                 /* PCM */
    put_le16(header + 22, 1u);                 /* mono */
    put_le32(header + 24, (uint32_t)MB_AUDIO_RATE);
    put_le32(header + 28, (uint32_t)MB_AUDIO_RATE * 2u);
    put_le16(header + 32, 2u);                 /* block align */
    put_le16(header + 34, 16u);                /* bits per sample */
    memcpy(header + 36, "data", 4u);
    put_le32(header + 40, data_size);

    if (fwrite(header, 1u, sizeof(header), file) != sizeof(header)) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        fclose(file);
        return 1;
    }
    for (i = 0u; i < count; i++) {
        uint16_t raw = (uint16_t)samples[i];

        bytes[0] = (uint8_t)(raw & 0xFFu);
        bytes[1] = (uint8_t)((raw >> 8) & 0xFFu);
        if (fwrite(bytes, 1u, sizeof(bytes), file) != sizeof(bytes)) {
            fprintf(stderr, "FAIL: cannot write %s\n", path);
            fclose(file);
            return 1;
        }
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "FAIL: cannot close %s\n", path);
        return 1;
    }
    return 0;
}

/* Write the raw 8 KiB EEPROM payload the frontend would store as .srm. */
static int write_save(const char *out_dir)
{
    char path[MB_PATH_SIZE];
    FILE *file;
    void *sram = g_core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t size = g_core.get_memory_size(RETRO_MEMORY_SAVE_RAM);

    if (sram == NULL || size != (size_t)MB_EEPROM_SIZE) {
        fprintf(stderr, "FAIL: SRAM is unavailable for the save output\n");
        return 1;
    }
    if (snprintf(path, sizeof(path), "%s/save.srm", out_dir) < 0) {
        fprintf(stderr, "FAIL: cannot build the save path\n");
        return 1;
    }
    file = fopen(path, "wb");
    if (file == NULL) {
        fprintf(stderr, "FAIL: cannot open %s\n", path);
        return 1;
    }
    if (fwrite(sram, 1u, size, file) != size) {
        fprintf(stderr, "FAIL: cannot write %s\n", path);
        fclose(file);
        return 1;
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "FAIL: cannot close %s\n", path);
        return 1;
    }
    return 0;
}

/*
 * Run the authored 12-frame scenario through the artifact and write the same
 * PPM, WAV and raw EEPROM payload the headless runner writes. The per-frame
 * output, not an internal counter, proves frame advancement.
 */
static int run_scenario(const char *core_path, const char *cart_path,
                        const char *input_path, const char *out_dir)
{
    static uint8_t cart[MB_CART_MAX_SIZE];
    size_t cart_len = 0u;
    struct retro_game_info game;
    script_event events[MB_SCRIPT_MAX_EVENTS];
    size_t event_count = 0u;
    size_t next_event = 0u;
    bool pressed[MB_BTN_COUNT];
    unsigned lit_by_frame[MB_SCENARIO_FRAMES];
    uint32_t frame;
    size_t i;
    size_t lit;
    void *sram;

    memset(pressed, 0, sizeof(pressed));
    reset_recording();
    if (load_core(core_path) != 0) {
        return 1;
    }
    if (load_file(cart_path, cart, sizeof(cart), &cart_len) != 0) {
        return 1;
    }
    if (cart_len < (size_t)MB_CART_MIN_SIZE) {
        fprintf(stderr, "FAIL: %s is too short for a cartridge\n", cart_path);
        return 1;
    }
    if (parse_script(input_path, events, &event_count) != 0) {
        return 1;
    }

    install_callbacks();
    g_core.init();

    game.path = cart_path;
    game.data = cart;
    game.size = cart_len;
    game.meta = NULL;
    if (!g_core.load_game(&game)) {
        fprintf(stderr, "FAIL: retro_load_game rejected %s\n", cart_path);
        return 1;
    }

    for (frame = 0u; frame < MB_SCENARIO_FRAMES; frame++) {
        /*
         * Apply every event whose frame is at or before the frame about to
         * run, the same rule mb_input_apply uses.
         */
        while (next_event < event_count &&
               events[next_event].frame <= frame) {
            pressed[events[next_event].bit] = events[next_event].pressed;
            next_event++;
        }
        current_mask = 0u;
        for (i = 0u; i < (size_t)MB_BTN_COUNT; i++) {
            if (pressed[i]) {
                current_mask |= (uint8_t)(1u << i);
            }
        }
        g_core.run();

        lit = 0u;
        for (i = 0u; i < sizeof(last_frame) / sizeof(last_frame[0]); i++) {
            if (last_frame[i] == 0u) {
                lit++;
            }
        }
        lit_by_frame[frame] = (unsigned)lit;
    }

    if (video_calls != (int)MB_SCENARIO_FRAMES) {
        fprintf(stderr, "FAIL: expected %u video callbacks, got %d\n",
                (unsigned)MB_SCENARIO_FRAMES, video_calls);
        return 1;
    }
    if (last_width != MB_DISPLAY_WIDTH || last_height != MB_DISPLAY_HEIGHT ||
        last_pitch != MB_DISPLAY_WIDTH * sizeof(uint16_t)) {
        fprintf(stderr, "FAIL: unexpected geometry or pitch\n");
        return 1;
    }
    if (lit_by_frame[5] != 4u) {
        fprintf(stderr, "FAIL: the pressed frame has %u lit pixels, expected 4\n",
                lit_by_frame[5]);
        return 1;
    }
    if (lit_by_frame[11] != 2u) {
        fprintf(stderr, "FAIL: the final frame has %u lit pixels, expected 2\n",
                lit_by_frame[11]);
        return 1;
    }
    if (mono_accum_count != (size_t)MB_SCENARIO_TOTAL_SAMPLES) {
        fprintf(stderr, "FAIL: %lu mono samples, expected %u\n",
                (unsigned long)mono_accum_count,
                (unsigned)MB_SCENARIO_TOTAL_SAMPLES);
        return 1;
    }
    if (mono_peak != (int16_t)MB_SCENARIO_PEAK) {
        fprintf(stderr, "FAIL: peak %d, expected %d\n", (int)mono_peak,
                MB_SCENARIO_PEAK);
        return 1;
    }

    sram = g_core.get_memory_data(RETRO_MEMORY_SAVE_RAM);
    if (sram == NULL) {
        fprintf(stderr, "FAIL: SRAM is unavailable after the scenario\n");
        return 1;
    }
    if (((const uint8_t *)sram)[0] != 0xA5u) {
        fprintf(stderr, "FAIL: EEPROM byte 0 is 0x%02X, expected 0xA5\n",
                (unsigned)((const uint8_t *)sram)[0]);
        return 1;
    }

    if (write_ppm(out_dir) != 0 || write_wav(out_dir, mono_accum,
                                             mono_accum_count) != 0 ||
        write_save(out_dir) != 0) {
        return 1;
    }

    g_core.unload_game();
    g_core.deinit();
    dlclose(g_lib);
    g_lib = NULL;

    printf("PASS: scenario (video %d, lit %u, samples %lu, peak %d, "
           "eeprom 0xA5)\n", video_calls, lit_by_frame[11],
           (unsigned long)mono_accum_count, (int)mono_peak);
    return 0;
}

static void usage(const char *program)
{
    fprintf(stderr,
            "Usage: %s --smoke ART CART\n"
            "       %s --metadata ART\n"
            "       %s --lifecycle ART CART\n"
            "       %s --bios-discovery ART CART\n"
            "       %s --handoff ART BIOS CART\n"
            "       %s --scenario ART CART INPUT OUTDIR\n"
            "       %s --long-run ART CART\n",
            program, program, program, program, program, program, program);
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--smoke") == 0) {
        return run_smoke(argv[2], argv[3]);
    }
    if (argc >= 3 && strcmp(argv[1], "--metadata") == 0) {
        return run_metadata(argv[2]);
    }
    if (argc >= 4 && strcmp(argv[1], "--lifecycle") == 0) {
        return run_lifecycle(argv[2], argv[3]);
    }
    if (argc >= 4 && strcmp(argv[1], "--bios-discovery") == 0) {
        return run_bios_discovery(argv[2], argv[3]);
    }
    if (argc >= 5 && strcmp(argv[1], "--handoff") == 0) {
        return run_handoff(argv[2], argv[3], argv[4]);
    }
    if (argc >= 6 && strcmp(argv[1], "--scenario") == 0) {
        return run_scenario(argv[2], argv[3], argv[4], argv[5]);
    }
    if (argc >= 4 && strcmp(argv[1], "--long-run") == 0) {
        return run_long_run(argv[2], argv[3]);
    }
    usage(argv[0]);
    return 2;
}
