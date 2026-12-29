/*
 * Keypad polarity, bit order, event application and machine transition.
 *
 * The latch is active-low with bit 0 = A through bit 7 = Power. A scripted
 * A press at frame 5 must change the authored tile scene to the 2x2 block and
 * a release at frame 6 must restore the two-pixel base scene. The frame
 * boundary ordering is proven by asserting the exact lit-pixel count at
 * frames 5, 6 and 7.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/input.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

#define MB_TEST_CART_SIZE 512u
#define MB_INPUT_FIXTURE_CART_SIZE 1024u

/* The byte-for-byte C mirror of fixtures/diag_input_irq.min. */
extern const size_t mb_fixture_diag_input_irq_size;
extern uint8_t mb_fixture_diag_input_irq[];

/* Latch one or more pressed buttons and return the active-low byte. */
static uint8_t latch_of(const mb_button *buttons, size_t count)
{
    mb_input in;
    size_t i;

    mb_input_init(&in);
    for (i = 0u; i < count; i++) {
        in.pressed[buttons[i]] = true;
    }
    mb_input_latch(&in);
    return mb_input_read(&in);
}

static uint8_t latch_one(mb_button button)
{
    return latch_of(&button, 1u);
}

static int test_latch_values(void)
{
    static const mb_button both[2] = { MB_BTN_A, MB_BTN_B };

    TEST_ASSERT_EQ(0xFF, latch_of(NULL, 0u));
    TEST_ASSERT_EQ(0xFE, latch_one(MB_BTN_A));
    TEST_ASSERT_EQ(0xFD, latch_one(MB_BTN_B));
    TEST_ASSERT_EQ(0xFB, latch_one(MB_BTN_C));
    TEST_ASSERT_EQ(0xF7, latch_one(MB_BTN_UP));
    TEST_ASSERT_EQ(0xEF, latch_one(MB_BTN_DOWN));
    TEST_ASSERT_EQ(0xDF, latch_one(MB_BTN_LEFT));
    TEST_ASSERT_EQ(0xBF, latch_one(MB_BTN_RIGHT));
    TEST_ASSERT_EQ(0x7F, latch_one(MB_BTN_POWER));
    TEST_ASSERT_EQ(0xFC, latch_of(both, 2u));
    return 0;
}

static int test_event_application(void)
{
    mb_input in;

    mb_input_init(&in);
    TEST_ASSERT_TRUE(mb_input_add_event(&in, 5u, MB_BTN_A, true));
    TEST_ASSERT_TRUE(mb_input_add_event(&in, 6u, MB_BTN_A, false));

    mb_input_apply(&in, 4u);
    mb_input_latch(&in);
    TEST_ASSERT_EQ(0xFF, mb_input_read(&in));

    mb_input_apply(&in, 5u);
    mb_input_latch(&in);
    TEST_ASSERT_EQ(0xFE, mb_input_read(&in));

    mb_input_apply(&in, 6u);
    mb_input_latch(&in);
    TEST_ASSERT_EQ(0xFF, mb_input_read(&in));

    /* A reset rewinds the cursor but keeps the loaded script. */
    TEST_ASSERT_EQ(2u, in.event_count);
    mb_input_reset(&in);
    TEST_ASSERT_EQ(2u, in.event_count);
    TEST_ASSERT_EQ(0u, in.next_event);
    mb_input_apply(&in, 5u);
    mb_input_latch(&in);
    TEST_ASSERT_EQ(0xFE, mb_input_read(&in));
    return 0;
}

static int test_event_rejections(void)
{
    mb_input in;
    mb_input full;
    size_t i;

    mb_input_init(&in);
    TEST_ASSERT_TRUE(!mb_input_add_event(&in, 0u, (uint8_t)MB_BTN_COUNT,
                                         true));
    TEST_ASSERT_TRUE(mb_input_add_event(&in, 5u, MB_BTN_A, true));
    TEST_ASSERT_TRUE(!mb_input_add_event(&in, 4u, MB_BTN_B, true));

    mb_input_init(&full);
    for (i = 0u; i < (size_t)MB_INPUT_MAX_EVENTS; i++) {
        TEST_ASSERT_TRUE(mb_input_add_event(&full, (uint32_t)i, MB_BTN_A,
                                            (i % 2u) == 0u));
    }
    TEST_ASSERT_EQ(MB_INPUT_MAX_EVENTS, full.event_count);
    TEST_ASSERT_TRUE(!mb_input_add_event(&full, MB_INPUT_MAX_EVENTS,
                                         MB_BTN_A, true));
    return 0;
}

static int test_button_names(void)
{
    static const char *const names[MB_BTN_COUNT] = {
        "A", "B", "C", "UP", "DOWN", "LEFT", "RIGHT", "POWER"
    };
    uint8_t button = 0xFFu;
    size_t i;

    for (i = 0u; i < (size_t)MB_BTN_COUNT; i++) {
        TEST_ASSERT_TRUE(mb_input_button_from_name(names[i], &button));
        TEST_ASSERT_EQ(i, button);
        TEST_ASSERT_TRUE(mb_input_button_name((uint8_t)i) != NULL);
        TEST_ASSERT_TRUE(strcmp(mb_input_button_name((uint8_t)i),
                                names[i]) == 0);
    }
    TEST_ASSERT_TRUE(!mb_input_button_from_name("X", &button));
    TEST_ASSERT_TRUE(!mb_input_button_from_name("a", &button));
    TEST_ASSERT_TRUE(!mb_input_button_from_name("POWERUP", &button));
    TEST_ASSERT_TRUE(mb_input_button_name((uint8_t)MB_BTN_COUNT) == NULL);
    return 0;
}

static uint8_t device_bios[MB_BIOS_SIZE];
static uint8_t device_cart[MB_TEST_CART_SIZE];

static int test_keypad_device(void)
{
    mb_machine m;
    uint8_t value = 0u;

    memset(device_bios, 0, sizeof(device_bios));
    memset(device_cart, 0, sizeof(device_cart));
    device_bios[0] = 0x02u;
    device_bios[1] = 0x21u;

    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, device_bios, MB_BIOS_SIZE,
                                           device_cart, MB_TEST_CART_SIZE));
    mb_machine_reset(&m);

    /* No script: the register reads the all-released value. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&m.bus, MB_KEYPAD_ADDR, &value));
    TEST_ASSERT_EQ(0xFF, value);

    /* Press A and read it back through the bus device. */
    TEST_ASSERT_TRUE(mb_input_add_event(&m.input, 0u, MB_BTN_A, true));
    mb_input_apply(&m.input, 0u);
    mb_input_latch(&m.input);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&m.bus, MB_KEYPAD_ADDR, &value));
    TEST_ASSERT_EQ(0xFE, value);

    /* 0x2052 is read-only: a guest write is a bus fault. */
    TEST_ASSERT_EQ(MB_BUS_FAULT,
                   mb_bus_write8(&m.bus, MB_KEYPAD_ADDR, 0x00u));
    return 0;
}

/*
 * Authored transition scene, byte-identical to fixtures/play_scene.min.
 *
 * 0x21D0 sets PRC_MAP = 0x2200 and PRC_MODE = 0x0A, writes map entry 0 = 1,
 * then polls PRC_RATE. When the 4-bit counter changes it reads 0x2052, masks
 * bit 0 (A), and jumps to the pressed path (map entry 2) when the active-low
 * bit is clear, or rewrites map entry 1 on the released path.
 */
static void put(uint8_t *cart, uint16_t addr, const uint8_t *bytes, size_t len)
{
    memcpy(cart + (size_t)(addr - MB_CART_BASE), bytes, len);
}

static void build_input_cart(uint8_t *cart)
{
    static const uint8_t marker[2] = { 0x4Du, 0x4Eu };
    static const uint8_t handoff[6] = { 0xCEu, 0xC4u, 0x00u,
                                        0xF3u, 0xC9u, 0x00u };
    static const uint8_t setup[] = {
        0xB4u, 0x20u,             /* LD BR,#0x20 */
        0xB0u, 0x00u, 0x78u, 0x82u, /* PRC_MAP low  = 0x00 */
        0xB0u, 0x22u, 0x78u, 0x83u, /* PRC_MAP mid  = 0x22 */
        0xB0u, 0x00u, 0x78u, 0x84u, /* PRC_MAP high = 0x00 */
        0xB0u, 0x0Au, 0x78u, 0x80u, /* PRC_MODE = LCD | map enable */
        0xB4u, 0x13u,             /* map-write block at 0x21E2 */
        0xB0u, 0x01u, 0x78u, 0x60u, /* map entry 0 = 1 */
        0xB4u, 0x20u, 0x44u, 0x81u, /* LD A,[BR:0x81] PRC_RATE */
        0x22u, 0xF0u, 0x31u,       /* AND A,#0xF0; CP A,B */
        0xE6u, 0xF8u,             /* JRS Z,loop */
        0x48u,                    /* LD B,A (new counter) */
        0x44u, 0x52u,             /* LD A,[BR:0x52] keypad */
        0x22u, 0x01u, 0x32u, 0x00u, /* AND A,#1; CP A,#0 */
        0xE6u, 0x1Fu,             /* JRS Z,pressed */
        0xF1u, 0xE7u              /* JRS map-write block (released) */
    };
    static const uint8_t tiles[24] = {
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x01u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x03u, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
    };
    static const uint8_t pressed[8] = {
        0xB4u, 0x13u, 0xB0u, 0x02u, 0x78u, 0x60u, 0xF1u, 0xC9u
    };

    memset(cart, 0, MB_TEST_CART_SIZE);
    put(cart, 0x2100u, marker, sizeof(marker));
    put(cart, 0x2102u, handoff, sizeof(handoff));
    put(cart, 0x21D0u, setup, sizeof(setup));
    put(cart, 0x2200u, tiles, sizeof(tiles));
    put(cart, 0x2218u, pressed, sizeof(pressed));
}

static uint8_t scene_bios[MB_BIOS_SIZE];
static uint8_t scene_cart[MB_TEST_CART_SIZE];

static int run_scene(uint32_t limit, size_t *lit_out)
{
    mb_machine m;
    mb_stop_reason reason;

    memset(scene_bios, 0, sizeof(scene_bios));
    scene_bios[0] = 0x02u;
    scene_bios[1] = 0x21u;
    build_input_cart(scene_cart);

    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, scene_bios, MB_BIOS_SIZE,
                                           scene_cart, MB_TEST_CART_SIZE));

    /* Load the script before reset so it survives the reset. */
    TEST_ASSERT_TRUE(mb_input_add_event(&m.input, 5u, MB_BTN_A, true));
    TEST_ASSERT_TRUE(mb_input_add_event(&m.input, 6u, MB_BTN_A, false));
    mb_machine_reset(&m);

    /* Reset clears the run-boundary fields, so arm them afterwards. */
    m.budget = 5000000u;
    m.frames_limited = true;
    m.frame_limit = limit;
    m.next_frame_cycle = (uint64_t)MB_BUS_CYCLES_PER_FRAME;

    reason = mb_machine_run(&m);
    TEST_ASSERT_EQ(MB_STOP_FRAMES_ELAPSED, reason);
    TEST_ASSERT_EQ(limit, m.frame_index);
    *lit_out = mb_display_lit_pixels(&m.display);
    return 0;
}

static int test_scene_transition(void)
{
    size_t lit = 0u;

    /* Frame 5 renders the released scene the guest produced in frame 4. */
    if (run_scene(5u, &lit) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(2u, lit);

    /* Frame 6 renders the pressed 2x2 block the guest produced in frame 5. */
    if (run_scene(6u, &lit) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(4u, lit);

    /* Frame 7 renders the released scene again. */
    if (run_scene(7u, &lit) != 0) {
        return 1;
    }
    TEST_ASSERT_EQ(2u, lit);
    return 0;
}

/*
 * Polling increments the poll counter and returns the active-low latch. The
 * const accessor stays non-counting so a test read is not a guest poll.
 */
static int test_poll_counter(void)
{
    mb_input in;

    mb_input_init(&in);
    TEST_ASSERT_EQ(0u, in.polls);
    TEST_ASSERT_EQ(0xFF, mb_input_poll(&in));
    TEST_ASSERT_EQ(1u, in.polls);

    in.pressed[MB_BTN_A] = true;
    mb_input_latch(&in);
    TEST_ASSERT_EQ(0xFE, mb_input_poll(&in));
    TEST_ASSERT_EQ(2u, in.polls);
    TEST_ASSERT_EQ(0xFE, mb_input_read(&in));
    TEST_ASSERT_EQ(2u, in.polls);
    return 0;
}

/*
 * Applying a scripted event counts it and records both causality frames: the
 * event's own frame and the frame argument of the first applying call.
 */
static int test_apply_counters(void)
{
    mb_input in;

    mb_input_init(&in);
    TEST_ASSERT_TRUE(mb_input_add_event(&in, 5u, MB_BTN_A, true));
    TEST_ASSERT_TRUE(mb_input_add_event(&in, 6u, MB_BTN_A, false));

    mb_input_apply(&in, 4u);
    TEST_ASSERT_EQ(0u, in.events_delivered);
    TEST_ASSERT_TRUE(!in.have_first_event);
    TEST_ASSERT_TRUE(!in.have_first_applied);

    mb_input_apply(&in, 5u);
    TEST_ASSERT_EQ(1u, in.events_delivered);
    TEST_ASSERT_TRUE(in.have_first_event);
    TEST_ASSERT_EQ(5u, in.first_event_frame);
    TEST_ASSERT_TRUE(in.have_first_applied);
    TEST_ASSERT_EQ(5u, in.first_applied_frame);

    /* The first frames stay pinned when later events apply. */
    mb_input_apply(&in, 9u);
    TEST_ASSERT_EQ(2u, in.events_delivered);
    TEST_ASSERT_EQ(5u, in.first_event_frame);
    TEST_ASSERT_EQ(5u, in.first_applied_frame);

    /* A reset clears the counters and the edge state, keeping the script. */
    in.edge = 0x80u;
    in.raised = 0xFFu;
    mb_input_reset(&in);
    TEST_ASSERT_EQ(0u, in.polls);
    TEST_ASSERT_EQ(0u, in.events_delivered);
    TEST_ASSERT_TRUE(!in.have_first_event);
    TEST_ASSERT_TRUE(!in.have_first_applied);
    TEST_ASSERT_EQ(0u, in.edge);
    TEST_ASSERT_EQ(0u, in.raised);
    TEST_ASSERT_EQ(0xFF, in.prev_latched);
    TEST_ASSERT_EQ(2u, in.event_count);
    return 0;
}

/*
 * Per-key edge detection. A clear edge bit selects the falling (press)
 * transition and a set bit selects the rising (release) transition; a held key
 * raises once and the opposite transition raises nothing.
 */
static int test_latch_edge_detection(void)
{
    mb_input in;
    uint8_t bit;

    for (bit = 0u; bit < (uint8_t)MB_BTN_COUNT; bit++) {
        mb_input_init(&in);
        in.edge = 0x00u;
        in.pressed[bit] = true;
        mb_input_latch(&in);
        TEST_ASSERT_EQ((uint8_t)(1u << bit), in.raised);

        /* A held key raises nothing more. */
        in.raised = 0u;
        mb_input_latch(&in);
        TEST_ASSERT_EQ(0u, in.raised);

        /* A release under falling-edge selection raises nothing. */
        in.pressed[bit] = false;
        mb_input_latch(&in);
        TEST_ASSERT_EQ(0u, in.raised);
    }

    for (bit = 0u; bit < (uint8_t)MB_BTN_COUNT; bit++) {
        mb_input_init(&in);
        in.edge = (uint8_t)(1u << bit);

        /* The press is not the selected edge. */
        in.pressed[bit] = true;
        mb_input_latch(&in);
        TEST_ASSERT_EQ(0u, in.raised);

        /* The release is. */
        in.pressed[bit] = false;
        mb_input_latch(&in);
        TEST_ASSERT_EQ((uint8_t)(1u << bit), in.raised);
    }
    return 0;
}

/* A script with no events raises nothing. */
static int test_no_event_raises_nothing(void)
{
    mb_input in;

    mb_input_init(&in);
    mb_input_apply(&in, 100u);
    mb_input_latch(&in);
    TEST_ASSERT_EQ(0u, in.raised);
    TEST_ASSERT_EQ(0u, in.events_delivered);
    return 0;
}

/*
 * The expanded keypad device spans $2050-$2052: $2050 stores the edge byte,
 * $2051 falls through to the register array, $2052 counts polls and rejects a
 * guest write.
 */
static int test_keypad_register_device(void)
{
    mb_machine m;
    uint8_t value = 0u;

    memset(device_bios, 0, sizeof(device_bios));
    memset(device_cart, 0, sizeof(device_cart));
    device_bios[0] = 0x02u;
    device_bios[1] = 0x21u;

    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, device_bios, MB_BIOS_SIZE,
                                           device_cart, MB_TEST_CART_SIZE));
    mb_machine_reset(&m);

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_KEYPAD_EDGE_ADDR, 0xA5u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&m.bus, MB_KEYPAD_EDGE_ADDR, &value));
    TEST_ASSERT_EQ(0xA5u, value);
    TEST_ASSERT_EQ(0xA5u, m.input.edge);

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_KEYPAD_EDGE_ADDR + 1u, 0x33u));
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&m.bus, MB_KEYPAD_EDGE_ADDR + 1u, &value));
    TEST_ASSERT_EQ(0x33u, value);

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&m.bus, MB_KEYPAD_ADDR, &value));
    TEST_ASSERT_EQ(0xFF, value);
    TEST_ASSERT_EQ(1u, m.input.polls);
    TEST_ASSERT_EQ(MB_BUS_FAULT,
                   mb_bus_write8(&m.bus, MB_KEYPAD_ADDR, 0x00u));
    return 0;
}

static uint8_t fixture_bios[MB_BIOS_SIZE];
static uint8_t fixture_cart[MB_INPUT_FIXTURE_CART_SIZE];

static void run_fixture_cycles(mb_machine *m, uint64_t target)
{
    m->budget = target;
    (void)mb_machine_run(m);
}

/*
 * The authored diag_input_irq probe enables every keypad factor, selects the
 * edge polarity from a RAM mode byte and records the $2029 factor byte it
 * observes. The test drives the buttons: a press under falling-edge selection
 * raises the press vector, a release under rising-edge selection raises the
 * release vector, and the power key raises $2A.
 */
static int test_authored_input_irq_probe(void)
{
    mb_machine m;
    uint8_t observed = 0u;

    TEST_ASSERT_EQ(MB_INPUT_FIXTURE_CART_SIZE,
                   mb_fixture_diag_input_irq_size);
    memset(fixture_bios, 0, sizeof(fixture_bios));
    fixture_bios[0] = 0x02u;
    fixture_bios[1] = 0x21u;
    memcpy(fixture_cart, mb_fixture_diag_input_irq,
           MB_INPUT_FIXTURE_CART_SIZE);
    TEST_ASSERT_TRUE(mb_machine_init_sized(&m, fixture_bios, MB_BIOS_SIZE,
                                           fixture_cart,
                                           MB_INPUT_FIXTURE_CART_SIZE));
    mb_machine_reset(&m);

    /* Let the probe enable $2025 and enter its recording loop. */
    run_fixture_cycles(&m, 100u);

    /* Falling edge (mode 0): pressing A raises vector $38. */
    mb_machine_set_buttons(&m, (uint8_t)(1u << MB_BTN_A));
    run_fixture_cycles(&m, 200u);
    TEST_ASSERT_TRUE(mb_irq_pending(&m.irq, (uint8_t)MB_KEYPAD_VECTOR_A));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&m.bus, 0x1500u, &observed));
    TEST_ASSERT_TRUE((observed & 0x01u) != 0u);

    /* Clear the factor: a release under falling-edge selection raises none. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_IRQ_ACTIVE_ADDR + 2u, 0xFFu));
    mb_machine_set_buttons(&m, 0u);
    run_fixture_cycles(&m, 300u);
    TEST_ASSERT_TRUE(!mb_irq_pending(&m.irq, (uint8_t)MB_KEYPAD_VECTOR_A));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&m.bus, 0x1500u, &observed));
    TEST_ASSERT_EQ(0u, observed & 0x01u);

    /* The power key is bit 7 and raises $2A. */
    mb_machine_set_buttons(&m, (uint8_t)(1u << MB_BTN_POWER));
    run_fixture_cycles(&m, 400u);
    TEST_ASSERT_TRUE(mb_irq_pending(&m.irq,
                                    (uint8_t)MB_KEYPAD_VECTOR_POWER));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&m.bus, 0x1500u, &observed));
    TEST_ASSERT_TRUE((observed & 0x80u) != 0u);

    /* Rising edge (mode 0xFF): the release raises and the press raises none. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&m.bus, MB_IRQ_ACTIVE_ADDR + 2u, 0xFFu));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&m.bus, 0x1501u, 0xFFu));
    run_fixture_cycles(&m, 500u);
    mb_machine_set_buttons(&m, (uint8_t)(1u << MB_BTN_A));
    run_fixture_cycles(&m, 600u);
    TEST_ASSERT_TRUE(!mb_irq_pending(&m.irq, (uint8_t)MB_KEYPAD_VECTOR_A));
    mb_machine_set_buttons(&m, 0u);
    run_fixture_cycles(&m, 700u);
    TEST_ASSERT_TRUE(mb_irq_pending(&m.irq, (uint8_t)MB_KEYPAD_VECTOR_A));
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&m.bus, 0x1500u, &observed));
    TEST_ASSERT_TRUE((observed & 0x01u) != 0u);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_latch_values();
    failures += test_event_application();
    failures += test_event_rejections();
    failures += test_button_names();
    failures += test_keypad_device();
    failures += test_scene_transition();
    failures += test_poll_counter();
    failures += test_apply_counters();
    failures += test_latch_edge_detection();
    failures += test_no_event_raises_nothing();
    failures += test_keypad_register_device();
    failures += test_authored_input_irq_probe();

    if (failures != 0) {
        fprintf(stderr, "FAIL: input suite had %d failing case(s)\n",
                failures);
        return 1;
    }

    printf("PASS: keypad polarity, event order, script bounds, the "
           "frame-5/6/7 scene transition and the authored keypad IRQ probe\n");
    return 0;
}

TEST_MAIN(run_tests)
