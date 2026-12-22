# PTM and Timer 3 provenance

This record captures the declared programmable timer module (PTM) facts, the
community-source conflicts, the chosen starting layout and the values the
implementation and the authored probe use. Every value is a declared profile
value for this machine, not a hardware-verified description of any retail
system. The implementation is original project code; no reference-emulator
code or table was copied.

The local title trace in plan 08-07 pins the real layout. This record contains
no title, path, filename, image hash or other private evidence.

## Register map

The PTM is one bus device over `$2018-$204F`. The machine registers eight bus
devices in total; the PTM is the eighth, so `MB_BUS_MAX_DEVICES` stays 8. The
device returns `MB_DEV_PASS` for `$2020-$202A` (PM interrupt controller) and
`$2040-$2041` (256 Hz clock timer), so the earlier devices keep their ranges.

| Unit | SCALE | OSC | CTRL_L | CTRL_H | PRE_L | PRE_H | PVT_L | PVT_H | CNT_L | CNT_H |
|------|-------|-----|--------|--------|-------|-------|-------|-------|-------|-------|
| PTM_A | `$2018` | `$2019` | `$2030` | `$2031` | `$2032` | `$2033` | `$2034` | `$2035` | `$2036` | `$2037` |
| PTM_B | `$201A` | `$201B` | `$2038` | `$2039` | `$203A` | `$203B` | `$203C` | `$203D` | `$203E` | `$203F` |
| PTM_C | `$201C` | `$201D` | `$2048` | `$2049` | `$204A` | `$204B` | `$204C` | `$204D` | `$204E` | `$204F` |

The low and high channels are the L/H bytes of the same unit block; there is
no second register block. Scale, OSC, control, preset and pivot write through
to the machine register array, so the handoff, report and fast boot keep one
authority. The CNT bytes return the live 8-bit or 16-bit counter.

## Prescaler rates

The OSC register bit 3 (`PRTF`) selects the 32.768 kHz crystal when set and
the 4 MHz oscillator when clear. The PST field selects the divider. Rates are
integer Hz; the 4 MHz / 1,024 and 4 MHz / 4,096 rows truncate the fractional
rate.

| PST | 32.768 kHz divider / rate | 4 MHz divider / rate |
|-----|---------------------------|----------------------|
| 0 | /1 = 32,768 Hz | /2 = 2,000,000 Hz |
| 1 | /2 = 16,384 Hz | /8 = 500,000 Hz |
| 2 | /4 = 8,192 Hz | /32 = 125,000 Hz |
| 3 | /8 = 4,096 Hz | /64 = 62,500 Hz |
| 4 | /16 = 2,048 Hz | /128 = 31,250 Hz |
| 5 | /32 = 1,024 Hz | /256 = 15,625 Hz |
| 6 | /64 = 512 Hz | /1,024 = 3,906 Hz |
| 7 | /128 = 256 Hz | /4,096 = 976 Hz |

TMR1's OSC register also carries the global oscillator enables: bit 5 for the
32.768 kHz crystal and bit 6 for the 4 MHz oscillator. A unit whose selected
clock has no enabled oscillator does not advance.

## Oscillator naming aliases

The community sources disagree on oscillator names. One source calls
32.768 kHz `OSC1` and 4 MHz `OSC3`; another calls 4 MHz `OSC1` and 32.768 kHz
`OSC2`. The code never branches on an oscillator number. It uses the
frequency-named constants `MB_CLK_32K` and `MB_CLK_4M`, and the OSC `PRTF`
select bit.

## Source conflicts

### C1: PST and PRPRT positions

- Timers page: the PST field is bits 0-2 and PRPRT is bit 3.
- Registers page: the PST field is bits 3-2 and PRPRT is bit 4.

The declared starting layout uses the timers-page 3-bit PST field at bits 0-2
and PRPRT at bit 3. The registers-page 2-bit PST field cannot encode the cited
eight-rate table the engine implements, so the SCALE field keeps the 3-bit
layout while the control bits below follow the registers page. This is a
declared hybrid starting layout, not a claim that either page is correct. The
registers-page field is the rejected alternate
(`MB_PTM_SCALE_PST_ALT_SHIFT`/`MB_PTM_SCALE_PST_ALT_MASK`).

### C2: PTRUN position

- Timers page: PTRUN is bit 2.
- Registers page: PTRUN is bit 4.

The declared starting layout uses bit 4 (`MB_PTM_CTRL_PTRUN`); bit 2 is the
rejected alternate (`MB_PTM_CTRL_PTRUN_ALT`). MODE16 is bit 7 of CTRL_L.

### C8: Underflow and compare vectors

The PM controller table already maps PTM_A to `$0E`/`$10`, PTM_B to
`$0A`/`$0C` and PTM_C to `$12`/`$14`. The chosen assignment is:

| Unit | Underflow | Compare |
|------|-----------|---------|
| PTM_A | `$0E` | `$10` |
| PTM_B | `$0A` | `$0C` |
| PTM_C | `$12` | `$14` |

Each unit owns one underflow and one compare vector; the low and high
channels of a unit share that pair. Which event is which is a declared choice
pinned by the authored probe and the local title trace. A community source
also lists software stubs at `$212C`/`$2132`; those are not modeled here.

## 8-bit and 16-bit rules

In 8-bit mode the low and high halves are independent channels. Each has its
own control run bit, preset, pivot, counter and phase accumulator, and each
raises its own underflow and compare factor.

In 16-bit mode the pair is one channel:

- the low control supplies the clock;
- the high control is ignored;
- the preset reloads only on the full 16-bit underflow;
- the low underflow interrupt is disabled;
- the high channel supplies the underflow and compare factors.

A compare match raises its factor and does not reset the counter. An
underflow reloads the preset and raises its factor. A stopped channel raises
nothing. A zero preset has no period and is not advanced.

## Timer 3 speaker line

PTM_C drives the speaker. In 16-bit mode the combined counter and pivot
decide; in 8-bit mode the low channel decides. The line is high only while
the channel is running, the preset is nonzero and the counter is at or below
the pivot. A pivot of 0 is a one-tick pulse and a pivot at or above the preset
is a constant high level; both are inaudible under the audio window criteria.
The speaker polarity is a derived choice from the documented 0% and 100%
inaudibility, not a vendor fact.

## Stored but not modeled

`PSET`, `PTOUT` and `CKSEL` are stored as written but have no modeled
semantics. `PRPRT` is stored in the SCALE byte but its pivot-reset behavior is
not modeled. The PTM engine reads only the OSC select, the PST field, the
run/MODE16 bits, the preset, the pivot and the counters.

## Authored probe

`fixtures/diag_ptm.asm`, `.min` and `_bytes.c` are original synthetic bytes
(no firmware, retail cartridge data or owner save) with a 1,024-byte trimmed
layout: the `MN` marker at offset 0 and the declared cartridge discriminator
at `$A4`. The probe configures three candidate layouts and the test advances
a fixed number of guest cycles:

- PTM_A uses the declared PST field (PST 1) and the declared PTRUN bit 4. It
  runs at 500 kHz.
- PTM_B sets only the alternate PTRUN bit 2. It must not run.
- PTM_C uses the alternate PST encoding (SCALE bit 2). The declared field
  reads value 4, so it runs at 31,250 Hz, not the alternate layout's 500 kHz.

The test reads the live CNT_L bytes through the bus. PTM_A decreases about 100
counts over 400 bus cycles, PTM_B does not change, and PTM_C decreases about
6 counts. That proves the declared PTRUN and PST positions in both
directions. The probe is exercised through the machine, not only the device.
