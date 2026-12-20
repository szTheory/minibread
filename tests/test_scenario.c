/*
 * Fresh-instance persistence test.
 *
 * This integration test proves the SAVE-01 meaning at the C layer: one machine
 * runs the authored scene, writes 0xA5 to EEPROM address 0x0000 and records
 * the matching read-back in the scene status cell; the 8 KiB array is stored
 * in the versioned container; and a second, fresh machine loads that container,
 * runs a read-only variant of the same scene and reads back 0xA5 with zero
 * EEPROM writes.
 *
 * The read-only variant is the authored image with the state-init immediate at
 * cartridge offset 0x103 changed from 0x00 to 0x03, so the scene starts in the
 * read state and never issues a write. Because the fresh instance performs no
 * write, the 0xA5 it reads and records can only come from the loaded
 * container. This is stronger than comparing two runs that both write.
 *
 * The BIOS is a synthetic 4096-byte image whose reset vector is 0x2102. The
 * scene sets its own stack pointer before using the stack.
 *
 * Paths are relative to the repository root; tests/run_tests.sh changes to the
 * root before running. The save file lives under build/ and is removed at the
 * end and on every failure.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "minibread/eeprom.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "minibread/save.h"
#include "test.h"

#define MB_SCENARIO_CART_SIZE 1024u
#define MB_SCENARIO_SAVE_PATH "build/test_scenario.save"
#define MB_SCENARIO_FRAMES 12u
#define MB_SCENARIO_AUDIO_SAMPLES 3675u
#define MB_SCENARIO_STATUS_INDEX 0x502u /* 0x1502 minus the 0x1000 RAM base */
#define MB_SCENARIO_STATE_INIT_OFFSET 0x103u
#define MB_SCENARIO_READ_STATE 0x03u

/* The byte-for-byte C mirror of fixtures/play_scene.min. */
extern const size_t mb_fixture_play_scene_size;
extern uint8_t mb_fixture_play_scene[];

static uint8_t bios[MB_BIOS_SIZE];
static uint8_t cart_a[MB_SCENARIO_CART_SIZE];
static uint8_t cart_b[MB_SCENARIO_CART_SIZE];
static uint8_t fault_cart[MB_CART_SIZE];
static mb_machine machine_a;
static mb_machine machine_b;
static mb_machine step_machine;
static mb_machine fault_machine;
static mb_machine button_machine;

static void build_bios(void)
{
    memset(bios, 0, sizeof(bios));
    /* Reset vector is a little-endian word: 0x2102. */
    bios[0] = 0x02u;
    bios[1] = 0x21u;
}

/* Build the authored image and the read-only variant from the C mirror. */
static int build_carts(void)
{
    if (mb_fixture_play_scene_size != MB_SCENARIO_CART_SIZE) {
        fprintf(stderr, "FAIL: play scene mirror is %lu bytes; expected %u\n",
                (unsigned long)mb_fixture_play_scene_size,
                (unsigned)MB_SCENARIO_CART_SIZE);
        return 1;
    }
    memcpy(cart_a, mb_fixture_play_scene, MB_SCENARIO_CART_SIZE);
    memcpy(cart_b, mb_fixture_play_scene, MB_SCENARIO_CART_SIZE);
    /* Start the fresh instance in the read state so it never writes. */
    cart_b[MB_SCENARIO_STATE_INIT_OFFSET] = MB_SCENARIO_READ_STATE;
    return 0;
}

/* The same scripted A press and release used by the runner scenario. */
static int add_input(mb_machine *m)
{
    if (!mb_input_add_event(&m->input, 5u, MB_BTN_A, true) ||
        !mb_input_add_event(&m->input, 6u, MB_BTN_A, false)) {
        fprintf(stderr, "FAIL: cannot add the scenario input events\n");
        return 1;
    }
    return 0;
}

/* Arm the frame-limited run after reset, which clears the boundary fields. */
static void arm_frames(mb_machine *m)
{
    m->frames_limited = true;
    m->frame_limit = MB_SCENARIO_FRAMES;
    m->next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;
}

/* Build, reset and arm a machine over the shared BIOS and one cartridge. */
static int init_armed(mb_machine *m, uint8_t *cart, size_t cart_len)
{
    if (!mb_machine_init_sized(m, bios, MB_BIOS_SIZE, cart, cart_len)) {
        fprintf(stderr, "FAIL: cannot construct a scenario machine\n");
        return 1;
    }
    mb_machine_reset(m);
    arm_frames(m);
    return 0;
}

/*
 * The one-frame verb is resumable: the first call runs frame 1 and returns
 * frames_elapsed, and the second call runs frame 2 instead of returning the
 * previous frame's non-sticky stop immediately.
 */
static int test_step_frame_resumes(void)
{
    mb_machine *m = &step_machine;

    if (init_armed(m, cart_a, MB_SCENARIO_CART_SIZE) != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(1u, m->frame_index);
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m->display));
    /* The success stop is recorded, so the report authority sees pass. */
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, m->fault.reason);

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(2u, m->frame_index);
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m->display));
    TEST_ASSERT_EQ(612u, m->audio.generated);
    return 0;
}

/*
 * A cycle-budget stop is non-sticky: clearing it lets the next call run the
 * next frame once the caller raises the bound again.
 */
static int test_step_frame_budget_is_not_sticky(void)
{
    mb_machine *m = &step_machine;

    if (init_armed(m, cart_a, MB_SCENARIO_CART_SIZE) != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(1u, m->frame_index);

    m->budget = m->cpu.cycles;
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(MB_STOP_CYCLE_BUDGET_EXHAUSTED, m->fault.reason);
    TEST_ASSERT_EQ(1u, m->frame_index);

    m->budget = MB_DEFAULT_CYCLE_BUDGET;
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(2u, m->frame_index);
    return 0;
}

/* An unsupported opcode stays sticky across a second one-frame call. */
static int test_step_frame_keeps_unsupported_sticky(void)
{
    mb_machine *m = &fault_machine;
    uint64_t cycles;

    memset(fault_cart, 0, sizeof(fault_cart));
    fault_cart[2] = 0xCEu; /* 0x2102: CE prefix */
    fault_cart[3] = 0xD8u; /* unsupported CE second byte */
    if (init_armed(m, fault_cart, MB_CART_SIZE) != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, mb_machine_step_frame(m));
    cycles = m->cpu.cycles;
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(MB_STOP_UNSUPPORTED_OPCODE, m->fault.reason);
    TEST_ASSERT_EQ(cycles, m->cpu.cycles);
    TEST_ASSERT_EQ(0u, m->frame_index);
    return 0;
}

/* An illegal access stays sticky across a second one-frame call. */
static int test_step_frame_keeps_illegal_sticky(void)
{
    mb_machine *m = &fault_machine;
    uint64_t cycles;

    memset(fault_cart, 0, sizeof(fault_cart));
    fault_cart[2] = 0xB4u; /* LD NB,#0x22 */
    fault_cart[3] = 0x22u;
    fault_cart[4] = 0x44u; /* LD A,[0x2200]: past the 256-byte window */
    fault_cart[5] = 0x00u;
    if (init_armed(m, fault_cart, MB_CART_SIZE) != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, mb_machine_step_frame(m));
    cycles = m->cpu.cycles;
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(MB_STOP_ILLEGAL_ACCESS, m->fault.reason);
    TEST_ASSERT_EQ(cycles, m->cpu.cycles);
    TEST_ASSERT_EQ(0u, m->frame_index);
    return 0;
}

/*
 * The button verb latches before the frame: holding A changes the tile the
 * authored scene writes for the frame the step renders (4 lit pixels instead
 * of the released 2).
 */
static int test_set_buttons_before_frame(void)
{
    mb_machine *m = &button_machine;

    if (init_armed(m, cart_a, MB_SCENARIO_CART_SIZE) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m->display));

    mb_machine_reset(m);
    arm_frames(m);
    mb_machine_set_buttons(m, (uint8_t)(1u << MB_BTN_A));
    TEST_ASSERT_TRUE(m->input.pressed[MB_BTN_A]);
    TEST_ASSERT_EQ(0u, (unsigned)(m->input.latched & 0x01u));
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, mb_machine_step_frame(m));
    TEST_ASSERT_EQ(4u, mb_display_lit_pixels(&m->display));
    return 0;
}

/*
 * Machine A: authored image. It must write 0xA5, read it back and record the
 * match, while the display, input and audio behavior stays intact.
 */
static int run_write_instance(void)
{
    mb_machine *m = &machine_a;

    if (!mb_machine_init_sized(m, bios, MB_BIOS_SIZE, cart_a,
                               MB_SCENARIO_CART_SIZE)) {
        fprintf(stderr, "FAIL: cannot construct the write instance\n");
        return 1;
    }
    if (add_input(m) != 0) {
        return 1;
    }
    mb_machine_reset(m);
    arm_frames(m);
    (void)mb_machine_run(m);

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, m->fault.reason);
    TEST_ASSERT_EQ(0xA5u, m->eeprom.data[0x0000u]);
    TEST_ASSERT_TRUE(m->eeprom.writes >= 1u);
    TEST_ASSERT_TRUE(m->eeprom.has_last_read);
    TEST_ASSERT_EQ(0xA5u, m->eeprom.last_read);
    TEST_ASSERT_EQ(0xA5u, m->ram[MB_SCENARIO_STATUS_INDEX]);
    TEST_ASSERT_EQ(MB_SCENARIO_AUDIO_SAMPLES, m->audio.generated);
    TEST_ASSERT_TRUE(m->audio.peak > 0);
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m->display));
    return 0;
}

/*
 * Machine B: read-only variant. The payload is loaded from the container
 * before reset (reset preserves the array), then the scene reads it back with
 * zero writes and records the same status cell.
 */
static int run_read_instance(void)
{
    mb_machine *m = &machine_b;
    size_t loaded_len = 0u;

    if (!mb_machine_init_sized(m, bios, MB_BIOS_SIZE, cart_b,
                               MB_SCENARIO_CART_SIZE)) {
        fprintf(stderr, "FAIL: cannot construct the read instance\n");
        return 1;
    }
    if (add_input(m) != 0) {
        return 1;
    }

    TEST_ASSERT_EQ(MB_SAVE_OK,
                   mb_save_load(MB_SCENARIO_SAVE_PATH, m->eeprom.data,
                                MB_EEPROM_SIZE, &loaded_len));
    TEST_ASSERT_EQ(MB_EEPROM_SIZE, loaded_len);
    TEST_ASSERT_EQ(0xA5u, m->eeprom.data[0x0000u]);

    mb_machine_reset(m);
    arm_frames(m);
    (void)mb_machine_run(m);

    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, m->fault.reason);
    TEST_ASSERT_EQ(0u, m->eeprom.writes);
    TEST_ASSERT_TRUE(m->eeprom.reads >= 1u);
    TEST_ASSERT_TRUE(m->eeprom.has_last_read);
    TEST_ASSERT_EQ(0xA5u, m->eeprom.last_read);
    TEST_ASSERT_EQ(0xA5u, m->ram[MB_SCENARIO_STATUS_INDEX]);
    TEST_ASSERT_EQ(2u, mb_display_lit_pixels(&m->display));
    return 0;
}

static int run_tests(void)
{
    build_bios();
    if (build_carts() != 0) {
        remove(MB_SCENARIO_SAVE_PATH);
        return 1;
    }

    if (run_write_instance() != 0) {
        remove(MB_SCENARIO_SAVE_PATH);
        return 1;
    }
    if (mb_save_store(MB_SCENARIO_SAVE_PATH, machine_a.eeprom.data,
                      MB_EEPROM_SIZE) != MB_SAVE_OK) {
        fprintf(stderr, "FAIL: cannot store the scenario save\n");
        remove(MB_SCENARIO_SAVE_PATH);
        return 1;
    }
    if (run_read_instance() != 0) {
        remove(MB_SCENARIO_SAVE_PATH);
        return 1;
    }

    remove(MB_SCENARIO_SAVE_PATH);

    if (test_step_frame_resumes() != 0 ||
        test_step_frame_budget_is_not_sticky() != 0 ||
        test_step_frame_keeps_unsupported_sticky() != 0 ||
        test_step_frame_keeps_illegal_sticky() != 0 ||
        test_set_buttons_before_frame() != 0) {
        return 1;
    }

    printf("PASS: EEPROM write then fresh-instance read-back, resumable "
           "step_frame, sticky faults and pre-frame buttons\n");
    return 0;
}

TEST_MAIN(run_tests)
