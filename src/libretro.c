/*
 * libretro adapter over the pure MiniBread core.
 *
 * This translation unit owns the libretro ABI surface and the frontend
 * callbacks. It links the shared core objects (bus, cpu, machine, display,
 * input, audio, eeprom) plus the embedded synthetic BIOS fixture, and never
 * the runner's main.o, report.o or save.o. The guest clock, bus and devices
 * stay independent of host files, UI, audio devices and wall time; this file
 * is the only place that touches the frontend.
 *
 * The per-frame path uses the three shared core verbs from Phase 3 plan 01:
 * mb_machine_set_buttons, mb_audio_frame_begin and mb_machine_step_frame. It
 * never calls mb_machine_run per frame and never memsets the fault: the
 * one-frame verb already treats only guest faults as sticky.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "libretro.h"
#include "minibread/audio.h"
#include "bios_io.h"
#include "minibread/boot.h"
#include "minibread/cart.h"
#include "minibread/input.h"
#include "minibread/machine.h"
#include "minibread/profile.h"

#ifndef MB_VERSION
#error "MB_VERSION must be defined by the build from the VERSION file"
#endif

/* The embedded synthetic BIOS: original bytes, no retail firmware. */
extern uint8_t mb_fixture_bios_reset_witness[4096];

/* The closed discovery order (D-21): option, then system bios.min. */
#define MB_BIOS_OPTION_KEY "minibread_bios"
#define MB_BIOS_OPTION_SYSTEM "system"
#define MB_BIOS_FILE_NAME "bios.min"
#define MB_BIOS_PATH_MAX 1024u

/*
 * Declared core option. The default "system" sentinel falls through to
 * bios.min in the system directory; any other configured value is treated as
 * a frontend-supplied path and is the only candidate. The option must be
 * declared or a frontend cannot return a value for it, which would make the
 * option-first discovery step unreachable.
 */
static const struct retro_core_option_definition g_core_options[] = {
    {
        MB_BIOS_OPTION_KEY,
        "BIOS image for full retail cartridges",
        "\"system\" uses bios.min in the system directory; any other value "
        "is a path to a 4096-byte stock BIOS and is the only candidate.",
        {
            { MB_BIOS_OPTION_SYSTEM, "bios.min in the system directory" },
            { NULL, NULL }
        },
        MB_BIOS_OPTION_SYSTEM
    },
    { NULL, NULL, NULL, { { NULL, NULL } }, NULL }
};

/* One declared frame emits 306 or 307 mono samples, never more. */
#define MB_LIBRETRO_MAX_SAMPLES 307u

/*
 * The adapter does not impose a per-session cycle budget. The frontend owns
 * how long a session runs; a guest fault still stops it. An exhausted bound
 * would otherwise latch in retro_run and freeze video and input forever after
 * the bound (previously 3600 frames, about 50 seconds at 72 fps).
 */

/*
 * One core instance. Static storage keeps the adapter allocation-free; the
 * purity gate allows memset/memcpy but not host file I/O or printing.
 */
static struct {
    mb_machine m;
    uint8_t cart[MB_CART_MAX_SIZE];
    uint8_t bios[MB_BIOS_SIZE];
    int16_t mono[MB_LIBRETRO_MAX_SAMPLES];
    int16_t stereo[2u * MB_LIBRETRO_MAX_SAMPLES];
    uint16_t video[MB_DISPLAY_WIDTH * MB_DISPLAY_HEIGHT];
    retro_environment_t env;
    retro_video_refresh_t video_refresh;
    retro_audio_sample_t audio_sample;
    retro_audio_sample_batch_t audio_batch;
    retro_input_poll_t input_poll;
    retro_input_state_t input_state;
    enum retro_pixel_format format;
    mb_stop_reason fault;
    bool loaded;
    /* One fixed stock-handoff line per session; cleared on load and reset. */
    bool handoff_logged;
} g;

/* The RetroPad id for each MiniBread button, in the profile's bit order. */
static const struct {
    unsigned id;
    unsigned bit;
} g_button_map[] = {
    { RETRO_DEVICE_ID_JOYPAD_A, (unsigned)MB_BTN_A },
    { RETRO_DEVICE_ID_JOYPAD_B, (unsigned)MB_BTN_B },
    { RETRO_DEVICE_ID_JOYPAD_X, (unsigned)MB_BTN_C },
    { RETRO_DEVICE_ID_JOYPAD_UP, (unsigned)MB_BTN_UP },
    { RETRO_DEVICE_ID_JOYPAD_DOWN, (unsigned)MB_BTN_DOWN },
    { RETRO_DEVICE_ID_JOYPAD_LEFT, (unsigned)MB_BTN_LEFT },
    { RETRO_DEVICE_ID_JOYPAD_RIGHT, (unsigned)MB_BTN_RIGHT },
    { RETRO_DEVICE_ID_JOYPAD_START, (unsigned)MB_BTN_POWER }
};

/* Clear the per-session machine state but keep the frontend callbacks. */
static void reset_session(void)
{
    memset(&g.m, 0, sizeof(g.m));
    g.fault = MB_STOP_NONE;
    g.format = RETRO_PIXEL_FORMAT_0RGB1555;
    g.loaded = false;
    g.handoff_logged = false;
}

static void request_pixel_format(void)
{
    enum retro_pixel_format requested = RETRO_PIXEL_FORMAT_RGB565;
    bool accepted = false;

    if (g.env != NULL) {
        accepted = g.env(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &requested);
    }
    g.format = accepted ? RETRO_PIXEL_FORMAT_RGB565
                        : RETRO_PIXEL_FORMAT_0RGB1555;
}

/* Report a fixed reason through the frontend log, never through printing. */
static void log_fixed_reason(const char *reason)
{
    struct retro_log_callback log;

    if (g.env == NULL) {
        return;
    }
    log.log = NULL;
    if (g.env(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &log) && log.log != NULL) {
        log.log(RETRO_LOG_ERROR, "MiniBread: %s\n", reason);
    }
}

/* Join a system directory and a file name without snprintf. */
static bool join_system_path(char *out, size_t capacity, const char *dir,
                             const char *name)
{
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);

    if (dir_len + 1u + name_len + 1u > capacity) {
        return false;
    }
    memcpy(out, dir, dir_len);
    out[dir_len] = '/';
    memcpy(out + dir_len + 1u, name, name_len);
    out[dir_len + 1u + name_len] = '\0';
    return true;
}

/*
 * Discover the owner-supplied BIOS in the closed order (D-21): the
 * minibread_bios core option first, then bios.min in the system directory,
 * then a closed failure. A configured option value other than the declared
 * "system" sentinel is the only candidate, so a broken override never
 * silently falls through to another image. There is no FreeBIOS fallback.
 */
static bool discover_bios(uint8_t *buf, size_t *out_len)
{
    struct retro_variable variable;
    const char *system_dir = NULL;
    char path[MB_BIOS_PATH_MAX];

    *out_len = 0u;

    variable.key = MB_BIOS_OPTION_KEY;
    variable.value = NULL;
    if (g.env != NULL &&
        g.env(RETRO_ENVIRONMENT_GET_VARIABLE, &variable) &&
        variable.value != NULL && variable.value[0] != '\0' &&
        strcmp(variable.value, MB_BIOS_OPTION_SYSTEM) != 0) {
        return mb_bios_io_load(variable.value, buf, MB_BIOS_SIZE, out_len) ==
               MB_BIOS_IO_OK;
    }

    if (g.env != NULL &&
        g.env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system_dir) &&
        system_dir != NULL && system_dir[0] != '\0' &&
        join_system_path(path, sizeof(path), system_dir, MB_BIOS_FILE_NAME) &&
        mb_bios_io_load(path, buf, MB_BIOS_SIZE, out_len) == MB_BIOS_IO_OK) {
        return true;
    }

    *out_len = 0u;
    return false;
}

/* Declare the BIOS override option so the frontend can return a value. */
static void set_core_options(void)
{
    if (g.env != NULL) {
        (void)g.env(RETRO_ENVIRONMENT_SET_CORE_OPTIONS,
                    (void *)g_core_options);
    }
}

static void set_input_descriptors(void)
{
    static const struct retro_input_descriptor descriptors[] = {
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A, "A" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B, "B" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X, "C" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP, "Up" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN, "Down" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT, "Left" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT, "Right" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START, "Power" },
        { 0, 0, 0, 0, NULL }
    };

    if (g.env != NULL) {
        (void)g.env(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS,
                    (void *)descriptors);
    }
}

/* Read port 0's joypad once and fold it into the MiniBread button mask. */
static uint8_t read_buttons(void)
{
    uint8_t mask = 0u;
    size_t i;

    if (g.input_state == NULL) {
        return 0u;
    }
    for (i = 0u; i < sizeof(g_button_map) / sizeof(g_button_map[0]); i++) {
        if (g.input_state(0u, RETRO_DEVICE_JOYPAD, 0u,
                          g_button_map[i].id) != 0) {
            mask |= (uint8_t)(1u << g_button_map[i].bit);
        }
    }
    return mask;
}

/*
 * Convert the logical 1-bit frame to the frontend's pixel format. A set bit is
 * a dark pixel on the panel, so it draws black on a white background.
 */
static void render_video(void)
{
    uint16_t clear = (g.format == RETRO_PIXEL_FORMAT_RGB565) ? 0xFFFFu : 0x7FFFu;
    uint32_t x;
    uint32_t y;

    for (y = 0u; y < MB_DISPLAY_HEIGHT; y++) {
        for (x = 0u; x < MB_DISPLAY_WIDTH; x++) {
            g.video[y * MB_DISPLAY_WIDTH + x] =
                mb_display_pixel(&g.m.display, x, y) != 0u ? 0u : clear;
        }
    }
    if (g.video_refresh != NULL) {
        g.video_refresh(g.video, MB_DISPLAY_WIDTH, MB_DISPLAY_HEIGHT,
                        MB_DISPLAY_WIDTH * sizeof(uint16_t));
    }
}

/* Duplicate the mono frame to interleaved stereo and pass frames, not samples. */
static void emit_audio(void)
{
    size_t count = g.m.audio.count;
    size_t i;

    if (count > MB_LIBRETRO_MAX_SAMPLES) {
        count = MB_LIBRETRO_MAX_SAMPLES;
    }
    for (i = 0u; i < count; i++) {
        g.stereo[i * 2u] = g.mono[i];
        g.stereo[i * 2u + 1u] = g.mono[i];
    }
    if (g.audio_batch != NULL) {
        (void)g.audio_batch(g.stereo, count);
    }
}

RETRO_API void retro_set_environment(retro_environment_t cb)
{
    g.env = cb;
    set_core_options();
}

RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb)
{
    g.video_refresh = cb;
}

RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb)
{
    g.audio_sample = cb;
}

RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb)
{
    g.audio_batch = cb;
}

RETRO_API void retro_set_input_poll(retro_input_poll_t cb)
{
    g.input_poll = cb;
}

RETRO_API void retro_set_input_state(retro_input_state_t cb)
{
    g.input_state = cb;
}

RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device)
{
    /* One joypad on port 0; the frontend hint changes nothing here. */
    (void)port;
    (void)device;
}

RETRO_API void retro_init(void)
{
    reset_session();
}

RETRO_API void retro_deinit(void)
{
    reset_session();
}

RETRO_API unsigned retro_api_version(void)
{
    return RETRO_API_VERSION;
}

RETRO_API void retro_get_system_info(struct retro_system_info *info)
{
    if (info == NULL) {
        return;
    }
    info->library_name = "MiniBread";
    info->library_version = MB_VERSION;
    info->valid_extensions = "min";
    info->need_fullpath = false;
    info->block_extract = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info *info)
{
    if (info == NULL) {
        return;
    }
    info->geometry.base_width = MB_DISPLAY_WIDTH;
    info->geometry.base_height = MB_DISPLAY_HEIGHT;
    info->geometry.max_width = MB_DISPLAY_WIDTH;
    info->geometry.max_height = MB_DISPLAY_HEIGHT;
    info->geometry.aspect_ratio =
        (float)MB_DISPLAY_WIDTH / (float)MB_DISPLAY_HEIGHT;
    info->timing.fps = (double)MB_FPS;
    info->timing.sample_rate = (double)MB_AUDIO_RATE;
}

RETRO_API bool retro_load_game(const struct retro_game_info *game)
{
    mb_cart_layout layout = MB_CART_LAYOUT_UNKNOWN;
    uint8_t *bios = NULL;
    size_t bios_len = 0u;
    mb_bios_identity_detail identity;

    g.loaded = false;
    g.handoff_logged = false;

    if (game == NULL || game->data == NULL ||
        game->size < (size_t)MB_CART_MIN_SIZE ||
        game->size > (size_t)MB_CART_MAX_SIZE) {
        return false;
    }

    /*
     * Resolve the declared layout from the image itself. A detection failure
     * is a closed refusal: never guess full or trimmed.
     */
    if (mb_cart_detect_layout(game->data, game->size, MB_CART_LAYOUT_AUTO,
                              &layout) == MB_CART_LAYOUT_UNKNOWN) {
        log_fixed_reason("cart_layout_unknown");
        return false;
    }

    /*
     * retro_game_info::data is borrowed for the duration of this call. Copy
     * it into adapter-owned storage and zero the tail; the bus must never
     * point at frontend memory.
     */
    memset(g.cart, 0, sizeof(g.cart));
    memcpy(g.cart, game->data, game->size);

    if (layout == MB_CART_LAYOUT_FULL) {
        /*
         * A full retail image needs an owner-supplied BIOS discovered in the
         * closed order. The embedded synthetic BIOS is for authored content
         * only, and there is no FreeBIOS fallback.
         */
        memset(g.bios, 0, sizeof(g.bios));
        if (!discover_bios(g.bios, &bios_len)) {
            log_fixed_reason("bios_not_found");
            return false;
        }
        if (mb_bios_check_identity(g.bios, bios_len, &identity) !=
            MB_BIOS_IDENTITY_STOCK) {
            log_fixed_reason("bios_not_stock");
            return false;
        }
        bios = g.bios;
    } else {
        /* Authored/trimmed content keeps the embedded synthetic BIOS. */
        bios = mb_fixture_bios_reset_witness;
        bios_len = (size_t)MB_BIOS_SIZE;
    }

    if (!mb_machine_init_cart(&g.m, bios, bios_len, g.cart, game->size,
                              layout)) {
        log_fixed_reason("machine_init_failed");
        return false;
    }

    if (layout == MB_CART_LAYOUT_FULL) {
        mb_machine_set_boot_mode(&g.m, MB_BOOT_STOCK);
        mb_machine_set_bios_identity(&g.m, &identity);
    } else {
        mb_machine_set_boot_mode(&g.m, MB_BOOT_AUTHORED);
        mb_machine_set_bios_identity(&g.m, NULL);
    }

    /*
     * Bind the per-frame mono buffer before reset. Reset clears the run
     * counters but keeps the caller-owned pointer and capacity.
     */
    mb_audio_init(&g.m.audio, g.mono, MB_LIBRETRO_MAX_SAMPLES);
    mb_machine_reset(&g.m);

    /* Reset clears the run-boundary fields; arm them for the first frame. */
    g.m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    g.m.budget = UINT64_MAX;  /* a session is not bounded by the preview length */

    g.fault = MB_STOP_NONE;
    g.loaded = true;

    request_pixel_format();
    set_input_descriptors();
    return true;
}

RETRO_API bool retro_load_game_special(unsigned game_type,
                                       const struct retro_game_info *info,
                                       size_t num_info)
{
    /* No subsystems: the single-file loader is the only path. */
    (void)game_type;
    (void)info;
    (void)num_info;
    return false;
}

RETRO_API void retro_reset(void)
{
    if (!g.loaded) {
        return;
    }

    /* mb_machine_reset preserves the 8 KiB EEPROM array by contract. */
    mb_machine_reset(&g.m);
    g.m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
    g.m.budget = UINT64_MAX;  /* a session is not bounded by the preview length */
    g.fault = MB_STOP_NONE;
    g.handoff_logged = false;
}

RETRO_API void retro_run(void)
{
    mb_stop_reason reason;

    if (!g.loaded) {
        return;
    }

    /* Poll once per frame, before the step, so input never lags a frame. */
    if (g.input_poll != NULL) {
        g.input_poll();
    }

    if (g.fault == MB_STOP_NONE) {
        mb_machine_set_buttons(&g.m, read_buttons());
        mb_audio_frame_begin(&g.m.audio);
        reason = mb_machine_step_frame(&g.m);

        /*
         * frames_elapsed is a normal per-frame return. Only a guest fault or
         * an exhausted bound latches, and a latched fault stops advancing.
         */
        if (reason == MB_STOP_UNSUPPORTED_OPCODE ||
            reason == MB_STOP_ILLEGAL_ACCESS ||
            reason == MB_STOP_ZERO_DIVISION ||
            reason == MB_STOP_CYCLE_BUDGET_EXHAUSTED) {
            g.fault = reason;
            log_fixed_reason("guest fault, stopped");
        }
    }
    /* A stopped machine is silent: never resubmit the last frame's audio. */
    if (g.fault != MB_STOP_NONE) {
        g.m.audio.count = 0u;
    }

    /*
     * Report the stock handoff once per session through the frontend log. The
     * signal is stock-gated: an authored or fast run never emits it, and the
     * fixed line carries no path, filename, hash, title or register values.
     */
    if (!g.handoff_logged && g.m.handoff.reached &&
        g.m.boot_mode == MB_BOOT_STOCK &&
        g.m.bios_identity.result == MB_BIOS_IDENTITY_STOCK) {
        log_fixed_reason("handoff reached");
        g.handoff_logged = true;
    }

    render_video();
    emit_audio();
}

RETRO_API void retro_unload_game(void)
{
    /* Never zero the EEPROM: the frontend owns the .srm lifecycle. */
    g.loaded = false;
}

RETRO_API unsigned retro_get_region(void)
{
    return RETRO_REGION_NTSC;
}

RETRO_API void *retro_get_memory_data(unsigned id)
{
    /* The raw 8 KiB EEPROM is exposed only for a loaded session. */
    if (id == RETRO_MEMORY_SAVE_RAM && g.loaded) {
        return g.m.eeprom.data;
    }
    /* The set clock; the frontend stores it and loads it before the first run. */
    if (id == RETRO_MEMORY_RTC && g.loaded) {
        return g.m.clock_record;
    }
    return NULL;
}

RETRO_API size_t retro_get_memory_size(unsigned id)
{
    if (id == RETRO_MEMORY_RTC) {
        return (size_t)MB_CLOCK_RECORD_SIZE;
    }
    return id == RETRO_MEMORY_SAVE_RAM ? (size_t)MB_EEPROM_SIZE : 0u;
}

RETRO_API size_t retro_serialize_size(void)
{
    /* mb_machine is non-copyable; savestates are unsupported. */
    return 0u;
}

RETRO_API bool retro_serialize(void *data, size_t len)
{
    (void)data;
    (void)len;
    return false;
}

RETRO_API bool retro_unserialize(const void *data, size_t len)
{
    (void)data;
    (void)len;
    return false;
}

RETRO_API void retro_cheat_reset(void)
{
}

RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char *code)
{
    (void)index;
    (void)enabled;
    (void)code;
}
