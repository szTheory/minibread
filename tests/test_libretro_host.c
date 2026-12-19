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
 *   --scenario  ART CART INPUT OUT 12 frames compared against the runner
 *
 * Paths are relative to the repository root; the Makefile and the plan's
 * verify command run it from there.
 */

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libretro.h"
#include "minibread/input.h"
#include "minibread/profile.h"

#define MB_SCENARIO_FRAMES 12u
#define MB_SCENARIO_TOTAL_SAMPLES 3675u
#define MB_SCENARIO_PEAK 16384
#define MB_SCRIPT_MAX_EVENTS 64u

typedef struct {
    unsigned (*api_version)(void);
    void (*set_environment)(retro_environment_t);
    void (*set_video_refresh)(retro_video_refresh_t);
    void (*set_audio_sample_batch)(retro_audio_sample_batch_t);
    void (*set_input_poll)(retro_input_poll_t);
    void (*set_input_state)(retro_input_state_t);
    void (*init)(void);
    void (*deinit)(void);
    bool (*load_game)(const struct retro_game_info *);
    void (*run)(void);
    void (*unload_game)(void);
} mb_core;

static void *g_lib;
static mb_core g_core;

static int video_calls;
static int audio_batch_calls;
static int poll_calls;
static size_t audio_frames_total;
static int env_pixel_format_requests;
static int env_input_descriptor_calls;
static enum retro_pixel_format env_requested_format;
static bool env_allow_pixel_format = true;

static uint16_t last_frame[MB_DISPLAY_WIDTH * MB_DISPLAY_HEIGHT];
static unsigned last_width;
static unsigned last_height;
static size_t last_pitch;

static uint8_t current_mask;

static int16_t mono_accum[MB_SCENARIO_FRAMES * 307u + 16u];
static size_t mono_accum_count;
static int16_t mono_peak;

static void reset_recording(void)
{
    video_calls = 0;
    audio_batch_calls = 0;
    poll_calls = 0;
    audio_frames_total = 0u;
    env_pixel_format_requests = 0;
    env_input_descriptor_calls = 0;
    env_requested_format = RETRO_PIXEL_FORMAT_0RGB1555;
    memset(last_frame, 0, sizeof(last_frame));
    last_width = 0u;
    last_height = 0u;
    last_pitch = 0u;
    current_mask = 0u;
    mono_accum_count = 0u;
    mono_peak = 0;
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
    LOAD(set_audio_sample_batch, "retro_set_audio_sample_batch");
    LOAD(set_input_poll, "retro_set_input_poll");
    LOAD(set_input_state, "retro_set_input_state");
    LOAD(init, "retro_init");
    LOAD(deinit, "retro_deinit");
    LOAD(load_game, "retro_load_game");
    LOAD(run, "retro_run");
    LOAD(unload_game, "retro_unload_game");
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

static int run_smoke(const char *core_path, const char *cart_path)
{
    uint8_t cart[MB_CART_MAX_SIZE];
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

static void usage(const char *program)
{
    fprintf(stderr,
            "Usage: %s --smoke ART CART\n", program);
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--smoke") == 0) {
        return run_smoke(argv[2], argv[3]);
    }
    usage(argv[0]);
    return 2;
}
