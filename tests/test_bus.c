/*
 * Bus boundary, permission and marker-latch assertions.
 *
 * The declared authored/trimmed map is contiguous: BIOS 0x0000-0x0FFF
 * (read-only), RAM 0x1000-0x1FFF (read-write), registers 0x2000-0x20FF
 * (read-write) and cartridge 0x2100-0x21FF (read-only, with the declared
 * marker exception at 0x21FF). Every address above the cartridge window is
 * unmapped in those layouts. The full layout additionally maps the image
 * linearly from 0x2100 and decodes the 21-bit mirror at 0x200000.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "minibread/bus.h"
#include "minibread/machine.h"
#include "minibread/profile.h"
#include "test.h"

static uint8_t bios[MB_BIOS_SIZE];
static uint8_t cart[MB_CART_SIZE];
static uint8_t full_cart[MB_RETAIL_CART_SIZE];
static mb_machine machine;

static void setup(void)
{
    memset(bios, 0, sizeof(bios));
    memset(cart, 0, sizeof(cart));
    mb_machine_init(&machine, bios, cart);
}

static int setup_full(void)
{
    memset(bios, 0, sizeof(bios));
    memset(full_cart, 0, sizeof(full_cart));
    if (!mb_machine_init_cart(&machine, bios, MB_BIOS_SIZE, full_cart,
                              MB_RETAIL_CART_SIZE, MB_CART_LAYOUT_FULL)) {
        return 1;
    }
    return 0;
}

static int read8(uint32_t addr, uint8_t *out)
{
    if (mb_bus_read8(&machine.bus, addr, out) != MB_BUS_OK) {
        return -1;
    }
    return 0;
}

static int test_region_ends(void)
{
    uint8_t value = 0u;

    setup();
    bios[0] = 0x11u;
    bios[MB_BIOS_SIZE - 1u] = 0x22u;
    cart[0] = 0x33u;
    cart[MB_CART_SIZE - 1u] = 0x44u;

    /* First and last BIOS byte read back. */
    TEST_ASSERT_EQ(0, read8(0x0000u, &value));
    TEST_ASSERT_EQ(0x11u, value);
    TEST_ASSERT_EQ(0, read8(0x0FFFu, &value));
    TEST_ASSERT_EQ(0x22u, value);

    /* RAM accepts writes at both ends. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&machine.bus, 0x1000u, 0x55u));
    TEST_ASSERT_EQ(0, read8(0x1000u, &value));
    TEST_ASSERT_EQ(0x55u, value);
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&machine.bus, 0x1FFFu, 0x66u));
    TEST_ASSERT_EQ(0, read8(0x1FFFu, &value));
    TEST_ASSERT_EQ(0x66u, value);

    /* Registers accept writes at both ends. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&machine.bus, 0x2000u, 0x77u));
    TEST_ASSERT_EQ(0, read8(0x2000u, &value));
    TEST_ASSERT_EQ(0x77u, value);
    /*
     * $20FE-$20FF are the direct LCD command/data port; $20FD is the last
     * plain register byte.
     */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&machine.bus, 0x20FDu, 0x88u));
    TEST_ASSERT_EQ(0, read8(0x20FDu, &value));
    TEST_ASSERT_EQ(0x88u, value);

    /* Cartridge reads at both ends, including the marker cell. */
    TEST_ASSERT_EQ(0, read8(0x2100u, &value));
    TEST_ASSERT_EQ(0x33u, value);
    TEST_ASSERT_EQ(0, read8(0x21FFu, &value));
    TEST_ASSERT_EQ(0x44u, value);
    return 0;
}

static int test_region_boundaries(void)
{
    uint8_t value = 0u;

    setup();

    /* Each inter-region boundary resolves to the correct region. */
    TEST_ASSERT_EQ(0, read8(0x0FFFu, &value)); /* last BIOS byte */
    TEST_ASSERT_EQ(0, read8(0x1000u, &value)); /* first RAM byte */
    TEST_ASSERT_EQ(0, read8(0x1FFFu, &value)); /* last RAM byte */
    TEST_ASSERT_EQ(0, read8(0x2000u, &value)); /* first register byte */
    TEST_ASSERT_EQ(0, read8(0x20FDu, &value)); /* last plain register byte */
    TEST_ASSERT_EQ(0, read8(0x2100u, &value)); /* first cartridge byte */
    return 0;
}

static int test_unmapped_access(void)
{
    uint8_t value = 0xABu;

    setup();

    /* No region covers 0x2200 or 0xFFFF. */
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_read8(&machine.bus, 0x2200u, &value));
    TEST_ASSERT_EQ(0xABu, value); /* no synthetic value was written */
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_write8(&machine.bus, 0x2200u, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_read8(&machine.bus, 0xFFFFu, &value));
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_write8(&machine.bus, 0xFFFFu, 0x01u));
    return 0;
}

static int test_read_only_writes(void)
{
    setup();

    /* BIOS and cartridge are read-only; writes fault and change nothing. */
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_write8(&machine.bus, 0x0000u, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_write8(&machine.bus, 0x0FFFu, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_write8(&machine.bus, 0x2100u, 0x01u));
    TEST_ASSERT_EQ(MB_BUS_FAULT, mb_bus_write8(&machine.bus, 0x21FEu, 0x01u));
    TEST_ASSERT_EQ(0u, bios[0]);
    TEST_ASSERT_EQ(0u, bios[MB_BIOS_SIZE - 1u]);
    TEST_ASSERT_EQ(0u, cart[0]);
    TEST_ASSERT_EQ(0u, cart[MB_CART_SIZE - 2u]);
    return 0;
}

static int test_marker_latch(void)
{
    setup();
    cart[MB_CART_SIZE - 1u] = 0x44u;

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&machine.bus, MB_CART_MARKER_ADDR, 0xA5u));
    TEST_ASSERT_TRUE(machine.bus.marker_written);
    TEST_ASSERT_EQ(MB_CART_MARKER_ADDR, machine.bus.marker_addr);
    TEST_ASSERT_EQ(0xA5u, machine.bus.marker_value);
    /* The latch does not modify the read-only cartridge backing array. */
    TEST_ASSERT_EQ(0x44u, cart[MB_CART_SIZE - 1u]);
    return 0;
}

static int test_short_cartridge_zero_fill(void)
{
    uint32_t addr;
    uint8_t value = 0xFFu;

    setup();

    /*
     * A 208-byte cartridge loaded into the zero-filled 256-byte backing
     * buffer keeps the bus region at its full declared size: bytes past the
     * loaded length read 0x00.
     */
    memset(cart, 0xAAu, MB_CART_MIN_SIZE);
    memset(cart + MB_CART_MIN_SIZE, 0, MB_CART_SIZE - MB_CART_MIN_SIZE);

    TEST_ASSERT_EQ(0, read8(MB_CART_BASE + MB_CART_MIN_SIZE - 1u, &value));
    TEST_ASSERT_EQ(0xAAu, value);
    for (addr = MB_CART_BASE + MB_CART_MIN_SIZE;
         addr < MB_CART_BASE + MB_CART_SIZE; addr++) {
        TEST_ASSERT_EQ(0, read8(addr, &value));
        TEST_ASSERT_EQ(0u, value);
    }
    return 0;
}

/* A NULL backing buffer cannot be mapped; construction reports the failure. */
static int test_init_rejects_null_buffers(void)
{
    TEST_ASSERT_TRUE(!mb_machine_init(&machine, NULL, cart));
    TEST_ASSERT_TRUE(!mb_machine_init(&machine, bios, NULL));
    return 0;
}

/*
 * A device whose range covers 0x2000 intercepts that read. A PASS result at
 * 0x2001 (outside the device range) falls through to the mapped register
 * byte, proving the hook is narrow rather than a whole-region override.
 */
static mb_dev_result stub_read(void *ctx, uint32_t addr, uint8_t *out)
{
    (void)ctx;
    if (addr == 0x2000u) {
        *out = 0x5Au;
        return MB_DEV_HANDLED;
    }
    return MB_DEV_PASS;
}

static int test_device_hook(void)
{
    uint8_t regs[MB_REG_SIZE];
    mb_bus bus;
    mb_device dev;
    uint8_t value = 0u;

    memset(regs, 0, sizeof(regs));
    regs[1] = 0x77u;
    mb_bus_init(&bus);
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, 0x2000u, MB_REG_SIZE, regs, true));

    dev.base = 0x2000u;
    dev.size = 1u;
    dev.read = stub_read;
    dev.write = NULL;
    dev.ctx = NULL;
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_add_device(&bus, &dev));

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&bus, 0x2000u, &value));
    TEST_ASSERT_EQ(0x5Au, value);

    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&bus, 0x2001u, &value));
    TEST_ASSERT_EQ(0x77u, value);
    return 0;
}

/* An overlapping map is rejected and leaves the region table unchanged. */
static int test_overlapping_map_rejected(void)
{
    uint8_t ram[MB_RAM_SIZE];
    uint8_t other[MB_REG_SIZE];
    mb_bus bus;

    memset(ram, 0, sizeof(ram));
    memset(other, 0, sizeof(other));
    mb_bus_init(&bus);

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, MB_RAM_BASE, MB_RAM_SIZE, ram, true));
    TEST_ASSERT_EQ(1u, bus.region_count);

    TEST_ASSERT_EQ(MB_BUS_FAULT,
                   mb_bus_map(&bus, 0x1800u, MB_REG_SIZE, other, true));
    TEST_ASSERT_EQ(1u, bus.region_count);

    /* An adjacent map is still accepted: the check is overlap, not proximity. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_map(&bus, MB_RAM_BASE + MB_RAM_SIZE, MB_REG_SIZE,
                              other, true));
    TEST_ASSERT_EQ(2u, bus.region_count);
    return 0;
}

/*
 * The full layout indexes the image by cartridge address and exposes the
 * first 0x2100 bytes through the 21-bit mirror. The mask aliases 0x202100 to
 * the same byte as the linear 0x2100.
 */
static int test_full_layout_mirror(void)
{
    uint8_t value = 0u;
    uint8_t linear = 0u;

    TEST_ASSERT_EQ(0, setup_full());
    full_cart[0] = 0x11u;
    full_cart[MB_CART_HEADER_OFFSET - 1u] = 0x22u;
    full_cart[MB_CART_HEADER_OFFSET] = 0x33u;
    full_cart[MB_RETAIL_CART_SIZE - 1u] = 0x44u;

    /* First cartridge byte at 0x200000. */
    TEST_ASSERT_EQ(0, read8(MB_CART_MIRROR_BASE, &value));
    TEST_ASSERT_EQ(0x11u, value);

    /* Last byte of the first-0x2100 mirror window. */
    TEST_ASSERT_EQ(0, read8(MB_CART_MIRROR_BASE + MB_CART_HEADER_OFFSET - 1u,
                            &value));
    TEST_ASSERT_EQ(0x22u, value);

    /* The linear window starts at 0x2100. */
    TEST_ASSERT_EQ(0, read8(MB_CART_BASE, &value));
    TEST_ASSERT_EQ(0x33u, value);

    /* The last linear cartridge byte. */
    TEST_ASSERT_EQ(0,
                   read8(MB_CART_BASE +
                             (MB_RETAIL_CART_SIZE - MB_CART_HEADER_OFFSET) -
                             1u,
                         &value));
    TEST_ASSERT_EQ(0x44u, value);

    /* The mask aliases 0x202100 to the same byte as 0x2100. */
    TEST_ASSERT_EQ(0, read8(MB_CART_MIRROR_BASE + MB_CART_HEADER_OFFSET,
                            &value));
    TEST_ASSERT_EQ(0x33u, value);
    TEST_ASSERT_EQ(0, read8(MB_CART_BASE, &linear));
    TEST_ASSERT_EQ(linear, value);

    TEST_ASSERT_EQ(MB_CART_LAYOUT_FULL, machine.cart_layout);
    return 0;
}

/*
 * The 21-bit mask boundaries: the last mirrored bytes resolve, and an
 * address whose masked value equals cart_len is open bus rather than a read
 * of the next byte.
 */
static int test_full_layout_boundaries(void)
{
    uint8_t value = 0xABu;
    uint64_t before;

    TEST_ASSERT_EQ(0, setup_full());
    full_cart[MB_CART_HEADER_OFFSET - 1u] = 0x22u;
    full_cart[MB_RETAIL_CART_SIZE - 1u] = 0x44u;

    /* Last byte of the first-0x2100 mirror window. */
    TEST_ASSERT_EQ(0, read8(MB_CART_MIRROR_BASE + MB_CART_HEADER_OFFSET - 1u,
                            &value));
    TEST_ASSERT_EQ(0x22u, value);

    /* Last byte of the whole image through the mirror. */
    TEST_ASSERT_EQ(0,
                   read8(MB_CART_MIRROR_BASE + (MB_RETAIL_CART_SIZE - 1u),
                         &value));
    TEST_ASSERT_EQ(0x44u, value);

    /*
     * Masked address == cart_len: retail open bus is 0x00 and counted, never
     * the next byte.
     */
    value = 0xABu;
    before = machine.unmodeled_reads;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&machine.bus,
                                MB_CART_MIRROR_BASE + MB_RETAIL_CART_SIZE,
                                &value));
    TEST_ASSERT_EQ(0x00u, value);
    TEST_ASSERT_EQ(before + 1u, machine.unmodeled_reads);
    value = 0xABu;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&machine.bus, MB_RETAIL_CART_SIZE, &value));
    TEST_ASSERT_EQ(0x00u, value);
    TEST_ASSERT_EQ(before + 2u, machine.unmodeled_reads);
    return 0;
}

/*
 * Retail mode ignores and counts cartridge writes: the linear window, the
 * marker address and the masked image. No backing byte changes and the
 * marker never latches.
 */
static int test_retail_write_policy(void)
{
    uint64_t before;

    TEST_ASSERT_EQ(0, setup_full());
    TEST_ASSERT_TRUE(!machine.bus.cart_writes_fault);
    TEST_ASSERT_TRUE(machine.bus.open_bus_zero);

    full_cart[0] = 0x11u;
    full_cart[MB_CART_HEADER_OFFSET] = 0x22u;
    full_cart[MB_CART_MARKER_ADDR] = 0x44u;
    before = machine.bus.cart_writes;

    /* A write to the linear window returns OK, counts and changes nothing. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&machine.bus, MB_CART_BASE, 0x99u));
    TEST_ASSERT_EQ(before + 1u, machine.bus.cart_writes);
    TEST_ASSERT_EQ(0x22u, full_cart[MB_CART_HEADER_OFFSET]);

    /* The marker address is a cartridge write in retail mode, never a latch. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&machine.bus, MB_CART_MARKER_ADDR, 0xA5u));
    TEST_ASSERT_EQ(before + 2u, machine.bus.cart_writes);
    TEST_ASSERT_TRUE(!machine.bus.marker_written);
    TEST_ASSERT_EQ(0x44u, full_cart[MB_CART_MARKER_ADDR]);

    /* A mirrored cartridge write is counted too. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&machine.bus, MB_CART_MIRROR_BASE, 0x77u));
    TEST_ASSERT_EQ(before + 3u, machine.bus.cart_writes);
    TEST_ASSERT_EQ(0x11u, full_cart[0]);

    /*
     * The masked image is reachable only above MB_CART_MIRROR_BASE. A retail
     * write to RAM or to the register window must reach storage and must not
     * be miscounted as a cartridge write (regression: the pre-fix classifier
     * matched every address whose 21-bit mask fell below cart_len).
     */
    before = machine.bus.cart_writes;
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&machine.bus, MB_RAM_BASE, 0x5Au));
    {
        uint8_t readback = 0x00u;
        TEST_ASSERT_EQ(MB_BUS_OK,
                       mb_bus_read8(&machine.bus, MB_RAM_BASE, &readback));
        TEST_ASSERT_EQ(0x5Au, readback);
    }
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_write8(&machine.bus, MB_REG_BASE, 0x3Cu));
    {
        uint8_t readback = 0x00u;
        TEST_ASSERT_EQ(MB_BUS_OK,
                       mb_bus_read8(&machine.bus, MB_REG_BASE, &readback));
        TEST_ASSERT_EQ(0x3Cu, readback);
    }
    TEST_ASSERT_EQ(before, machine.bus.cart_writes);
    return 0;
}

/* Authored/preview mode keeps the strict fault and the marker latch. */
static int test_authored_write_policy(void)
{
    setup();
    TEST_ASSERT_TRUE(machine.bus.cart_writes_fault);
    TEST_ASSERT_TRUE(!machine.bus.open_bus_zero);

    cart[0] = 0x11u;
    TEST_ASSERT_EQ(MB_BUS_FAULT,
                   mb_bus_write8(&machine.bus, MB_CART_BASE, 0x99u));
    TEST_ASSERT_EQ(0u, machine.bus.cart_writes);
    TEST_ASSERT_EQ(0x11u, cart[0]);

    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_write8(&machine.bus, MB_CART_MARKER_ADDR, 0xA5u));
    TEST_ASSERT_TRUE(machine.bus.marker_written);
    TEST_ASSERT_EQ(0xA5u, machine.bus.marker_value);
    return 0;
}

/*
 * Retail mode returns 0x00 for an unmodeled read and counts it; authored mode
 * faults on the same read and leaves the counter untouched.
 */
static int test_unmodeled_reads(void)
{
    uint8_t value = 0xABu;
    uint64_t before;

    TEST_ASSERT_EQ(0, setup_full());
    before = machine.unmodeled_reads;
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&machine.bus,
                                MB_CART_MIRROR_BASE + MB_RETAIL_CART_SIZE,
                                &value));
    TEST_ASSERT_EQ(0x00u, value);
    TEST_ASSERT_EQ(before + 1u, machine.unmodeled_reads);

    setup();
    value = 0xABu;
    before = machine.unmodeled_reads;
    TEST_ASSERT_EQ(MB_BUS_FAULT,
                   mb_bus_read8(&machine.bus, 0xFFFFu, &value));
    TEST_ASSERT_EQ(0xABu, value);
    TEST_ASSERT_EQ(before, machine.unmodeled_reads);
    return 0;
}

/* The region table accepts exactly MB_BUS_MAX_REGIONS maps, then faults. */
static int test_bus_table_capacity(void)
{
    uint8_t bytes[MB_BUS_MAX_REGIONS];
    mb_bus bus;
    size_t i;

    memset(bytes, 0, sizeof(bytes));
    mb_bus_init(&bus);

    for (i = 0u; i < (size_t)MB_BUS_MAX_REGIONS; i++) {
        TEST_ASSERT_EQ(MB_BUS_OK,
                       mb_bus_map(&bus, (uint32_t)(i * 2u), 1u, &bytes[i],
                                  true));
    }
    TEST_ASSERT_EQ(MB_BUS_MAX_REGIONS, bus.region_count);

    TEST_ASSERT_EQ(MB_BUS_FAULT,
                   mb_bus_map(&bus, 0x1000u, 1u, &bytes[0], true));
    TEST_ASSERT_EQ(MB_BUS_MAX_REGIONS, bus.region_count);
    return 0;
}

/*
 * The read mirror requires MB_CART_MIRROR_BASE, matching the write
 * classifier. A low address whose 21-bit mask is below cart_len must not
 * serve hidden header bytes even when no region shadows it.
 */
static int test_mirror_requires_mirror_base(void)
{
    mb_bus bus;
    uint8_t image[MB_CART_SIZE];
    uint8_t value = 0xABu;

    memset(image, 0, sizeof(image));
    image[0x10] = 0x5Au;
    mb_bus_init(&bus);
    mb_bus_set_cart_image(&bus, image, sizeof(image));
    bus.cart_mirror_enabled = true;
    bus.open_bus_zero = true;  /* retail read policy */

    /* No regions mapped: 0x0010 is below the mirror base and unshadowed. */
    TEST_ASSERT_EQ(MB_BUS_OK, mb_bus_read8(&bus, 0x0010u, &value));
    TEST_ASSERT_EQ(0x00u, value);

    /* The same byte is still served through the mirror. */
    TEST_ASSERT_EQ(MB_BUS_OK,
                   mb_bus_read8(&bus, MB_CART_MIRROR_BASE + 0x10u, &value));
    TEST_ASSERT_EQ(0x5Au, value);
    return 0;
}

static int run_tests(void)
{
    int failures = 0;

    failures += test_region_ends();
    failures += test_region_boundaries();
    failures += test_unmapped_access();
    failures += test_read_only_writes();
    failures += test_marker_latch();
    failures += test_short_cartridge_zero_fill();
    failures += test_init_rejects_null_buffers();
    failures += test_device_hook();
    failures += test_overlapping_map_rejected();
    failures += test_full_layout_mirror();
    failures += test_full_layout_boundaries();
    failures += test_mirror_requires_mirror_base();
    failures += test_retail_write_policy();
    failures += test_authored_write_policy();
    failures += test_unmodeled_reads();
    failures += test_bus_table_capacity();

    if (failures != 0) {
        fprintf(stderr, "FAIL: bus suite had %d failing case(s)\n", failures);
        return 1;
    }

    printf("PASS: bus regions, boundaries, devices, overlap and marker latch\n");
    return 0;
}

TEST_MAIN(run_tests)
