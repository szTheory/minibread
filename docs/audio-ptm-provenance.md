# PTM and Timer 3 provenance

This record captures the declared programmable timer module (PTM) facts, the
community-source conflicts, the chosen starting layout and the values the
implementation and the authored probes use. Every value is a declared profile
value for this machine, not a hardware-verified description of any retail
system. The implementation is original project code; no reference-emulator
code or table was copied.

The local title trace in plan 08-07 pins the real PTM layout and the EEPROM
busy value. This record contains no title, path, filename, image hash or BIOS
hash.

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
authority. The CNT bytes return the live 8-bit or 16-bit counter. The schema 8
`ptm` object reports only the per-unit register write counts and the total
underflow and compare raise counts; it never emits a register value.

## Prescaler rates

OSC register bit 0 selects the clock for the low half and bit 1 for the
upper half: set is the 32.768 kHz crystal, clear is the 4 MHz oscillator.
Each half takes its divider from its own PST field. Rates are integer Hz; the
4 MHz / 1,024 and 4 MHz / 4,096 rows truncate the fractional rate.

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

TMR1's OSC register also carries the global oscillator enables: bit 4 for the
32.768 kHz crystal and bit 5 for the 4 MHz oscillator. The community pages do
not settle which bit is which; the assignment follows the 08-07 trace, where a
title uses 4 MHz timers with only bit 5 set. A half whose prescaler or selected
clock is disabled does not advance. `tests/test_ptm.c` proves every PST/OSC
pair over one declared second.

## Oscillator naming aliases

The community sources disagree on oscillator names. One source calls
32.768 kHz `OSC1` and 4 MHz `OSC3`; another calls 4 MHz `OSC1` and 32.768 kHz
`OSC2`. The code never branches on an oscillator number. It uses the
frequency-named constants `MB_CLK_32K` and `MB_CLK_4M`, and the OSC
select bitss. This is conflict C11.

## Source conflicts

### C1: PST and PRPRT positions

The low half has PST in bits 2-0 and its enable (`PRPRT`) in bit 3. The upper
half has PST in bits 6-4 and its enable in bit 7. Both halves need their
enable set to run.

### C2: Control bit positions

- One community page places `PTRUN` at bit 2; an earlier reading of the
  register map placed it at bit 4.

`PTRUN` is bit 2. `PSET` is bit 1: it loads the counter from the preset and
reads back as zero. `MODE16` is bit 7 of CTRL_L, `PTOUT` bit 3 and `CKSEL`
bit 0. The first declared layout used bit 4 for `PTRUN`, so no retail timer
ever ran and the 08-07 title was silent. A black-box comparison of register
writes against a local reference emulator found it: the title reads a control
register back and rewrites it, and the values differed in the `PSET` bit.
The `PSET` and `PTOUT` positions are read from the register map's field order.

A preset write still loads the counter immediately. The community pages load
it only on `PSET` or underflow; this difference is open.

### C3: EEPROM poll direction

- Community page: poll the control byte until NACK.
- I2C standard and the existing model: ACK when ready, NACK while busy.

The chosen direction is ACK-when-ready. While the named write window runs, a
`0xA0` control byte is NACKed; when the window elapses the same control byte is
ACKed. The authored EEPROM scene polls up to 36 times and completes; the 08-07
title trace pins the real direction.

### C4: EEPROM erased state

The 24xx family erases to `0xFF`. The target shifts out the stored bits
MSB first. The 08-07 trace showed that inverting SDA made the guest read
the complement of its own slot header. Direct readback restored the
header. `tests/test_eeprom.c` checks erased, zero and mixed-bit bytes
through the device and mapped I/O paths.

### C5: EEPROM busy duration

The community page states no write-cycle duration. The chosen value is the
named `MB_EEPROM_WRITE_BUSY_BUS_CYCLES` = 4,096 bus cycles, advanced per
instruction by `advance_devices`, so a tight poll loop inside one frame sees
the window elapse. The authored scene completes its 36-poll bound. The 08-07
title trace pins the observed poll budget; the value may only be shortened.

### C6: Audio volume bit span

- Audio page: volume values 0-3.
- Registers page: bits 3-0 plus bit 4 as cart power.
- Project dossier: bits 0-1.

The chosen mask is `0x03` (0/50/50/100%). Bit 4 is ignored so a volume write
can never power down the cartridge. `tests/test_audio.c` proves the volume
map.

### C7: Mute bit span

The chosen rule is mute when `(AUD_CTRL & 0x03) != 0`, matching the declared
dossier rule. `tests/test_audio.c` proves the muted and unmuted cases.

### C8: Underflow and compare vectors

| Source | Vector |
|--------|--------|
| PTM_A low / upper underflow | `$10` / `$0E` |
| PTM_B low / upper underflow | `$0C` / `$0A` |
| PTM_C upper underflow | `$12` |
| PTM_C upper compare (pivot) | `$14` |

A 16-bit pair reports through its upper half. Other compare matches and the
PTM_C low underflow have no vector. The 08-07 comparison confirms the PTM_B
upper vector: the title's sound tick is acknowledged at about 61 Hz. A
community source also lists software stubs at `$212C`/`$2132`; those are not
modeled here.

### C9: 4,320-frame cycle count

The scoping dossier's 240,001,920 figure is in clocks. The canonical unit is
bus cycles: 4,320 x 27,778 + 27,778 = 120,028,738 bus cycles. The runner
derives the budget from `--frames`; the audio cap is 4,320 frames and 4,321 is
refused.

### C10: RTC through HALT and PTM on SLP

The declared RTC is the guest time authority and counts through both HALT and
SLP; the PTM pauses on SLP and resumes when an accepted interrupt clears the
idle state. `tests/test_rtc_halt.c` proves the HALT advance, the SLP pause and
the resume.

### C11: Oscillator naming

The naming aliases are recorded in the oscillator naming section above. The
code uses frequency-named constants and never an oscillator number.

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
inaudibility, not a vendor fact. The 22,050 Hz sampler emits silence for a low
line and the volume-mapped amplitude for a high line, so a low line cannot
produce a DC offset that looks audible.

## EEPROM decisions

The device is a 24xx64-like 8 KiB target on PIO bits 2/3 with control bytes
`0xA0`/`0xA1`, a two-byte address, 32-byte pages and the named write window.
The guest data format is the declared six-slot layout: `GBMN` at `$0000`, six
18-byte headers at `$0004 + i*18`, six 1,280-byte data blocks at
`$0082 + i*1280`, settings at `$1FF2` and the timestamp at `$1FF6`. The core
keeps a flat array and does not enforce the layout; the constants and offset
helpers are for tests and the local evidence tool.

The chosen decisions are the erased `0xFF` blank (C4), the named 4,096-bus-
cycle write window advanced per instruction (C5), ACK-when-ready (C3) and the
36-poll bound. The authored `diag_eeprom` scene writes an 8-byte marker, the
four settings bytes and a ten-byte timestamp in three transactions, polls each
up to 36 times, reads the marker back and renders a distinct second-boot
frame. `tests/test_eeprom_slots.c` proves the first-boot and second-boot paths;
`tests/save_fresh_process.sh` proves the fresh-process read and the
malformed-storage refusal.

## RTC decision

The RTC is a guest-cycle 24-bit seconds counter at `$2009-$200B`, with the
enable/reset control at `$2008`. It never reads a host clock. HALT and SLP are
distinct: SLP pauses the PTM, HALT does not, and the RTC counts through both
(C10). The guest writes the timestamp to `$1FF6-$1FFF`; the checksum rule is
`(sum of the first nine bytes) & 0xFF`, computed by the guest and re-derived by
the test. The core does not validate the layout. `tests/test_rtc_halt.c` and
the authored `diag_rtc` probe prove the paths.

## Stored but not modeled

`PSET`, `PTOUT` and `CKSEL` are stored as written but have no modeled
semantics. `PRPRT` is stored in the SCALE byte but its pivot-reset behavior is
not modeled. The PTM engine reads only the OSC select, the PST field, the
run/MODE16 bits, the preset, the pivot and the counters.

## Authored probes

`fixtures/diag_ptm.asm`, `.min` and `_bytes.c` are original synthetic bytes
(no firmware, retail cartridge data or owner save) with a 1,024-byte trimmed
layout: the `MN` marker at offset 0 and the declared cartridge discriminator
at `$A4`. The probe configures three candidate layouts and the test advances a
fixed number of guest cycles:

- PTM_A uses the declared PST field (PST 1) and the declared PTRUN bit 2. It
  runs at 500 kHz.
- PTM_B sets only the alternate PTRUN bit 4. It must not run.
- PTM_C uses the alternate PST encoding (SCALE bit 2). The declared field
  reads value 4, so it runs at 31,250 Hz, not the alternate layout's 500 kHz.

The test reads the live CNT_L bytes through the bus. PTM_A decreases about 100
counts over 400 bus cycles, PTM_B does not change, and PTM_C decreases about
6 counts. That proves the declared PTRUN and PST positions in both directions.
The probe is exercised through the machine, not only the device.

`fixtures/diag_audio_t3.min` programs a 16-bit 440 Hz tone at 50% duty and the
100% volume map; a 72-frame run produces one audible window. `tests/test_ptm.c`
and `tests/test_audio.c` carry the volume-0, 0%-pulse and 100%-pulse
inaudible negatives.

`fixtures/diag_input_irq.min` enables every keypad factor, selects the edge
polarity from a RAM byte and records the observed factor byte; the test proves
the falling press, the rising release and the power key. The runner reports the
event and delivered counters; the unit suite proves the poll counter.

`fixtures/diag_eeprom.min` and `fixtures/diag_rtc.min` are the authored EEPROM
and RTC scenes described above.

## Assumption status

| # | Claim | Status |
|---|-------|--------|
| A1 | The EEPROM erased state is `0xFF` | Pinned by the authored blank-read test (C4); the 08-07 title wrote and reloaded a blank start |
| A2 | The busy window starts at 4,096-8,192 bus cycles | Pinned at 4,096 by the authored 36-poll scene (C5); the 08-07 title save completed |
| A3 | ACK-when-ready is the poll direction | Pinned by the authored scene (C3); the 08-07 title save completed |
| A4 | `$2050` clear selects the falling press edge | Pinned by the authored keypad probe; the 08-07 title responded to its presses |
| A5 | The speaker is high while the counter is at or below the pivot | Pinned by the authored tone and the inaudible-pulse negatives |
| A6 | The declared PTRUN/PST positions are correct | Pinned by the 08-07 register-write comparison (C2), which rejected the first declared `PTRUN` bit |
| A7 | PTM_C upper underflow and pivot map to `$12`/`$14` | Pending: from the community pages; the 08-07 comparison did not isolate them |
| A8 | The RTC counts through HALT and the PTM pauses on SLP | Pinned by `tests/test_rtc_halt.c` |
| A9 | The primary title is audible within 4,320 frames with the input script | Pinned by the 08-07 local trace and owner listening |
| A10 | 4,320 frames is 120,028,738 bus cycles | Pinned by the declared profile arithmetic (C9) |

## After the 08-07 trace

The local trace pinned audibility, save and restart, input response and the
timer run bit. The timer 3 vectors and the oscillator enable order stay
declared values. This record is updated only from counts and fixed facts; no
title, path, filename, image hash or BIOS hash enters it.
