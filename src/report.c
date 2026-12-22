#include "minibread/report.h"

#include <inttypes.h>
#include <stddef.h>
#include <string.h>

#include "minibread/profile.h"

/*
 * Report formatting. Every value is a fixed reason string, a number or a
 * caller-owned path passed as an argument; nothing from an input file is
 * used as a format string.
 */

const char *mb_report_reason_name(mb_stop_reason reason)
{
    switch (reason) {
    case MB_STOP_NONE:
        return "none";
    case MB_STOP_MARKER_REACHED:
        return "marker_reached";
    case MB_STOP_UNSUPPORTED_OPCODE:
        return "unsupported_opcode";
    case MB_STOP_ILLEGAL_ACCESS:
        return "illegal_access";
    case MB_STOP_CYCLE_BUDGET_EXHAUSTED:
        return "cycle_budget_exhausted";
    case MB_STOP_FRAMES_ELAPSED:
        return "frames_elapsed";
    case MB_STOP_ZERO_DIVISION:
        return "zero_division";
    case MB_STOP_HANDOFF_REACHED:
        return "handoff_reached";
    }
    return "unknown";
}

const char *mb_fault_kind_name(mb_fault_kind kind)
{
    switch (kind) {
    case MB_FAULT_NONE:
        return "none";
    case MB_FAULT_FETCH:
        return "fetch";
    case MB_FAULT_DATA_READ:
        return "data_read";
    case MB_FAULT_DATA_WRITE:
        return "data_write";
    case MB_FAULT_UNSUPPORTED:
        return "unsupported";
    case MB_FAULT_EXCEPTION:
        return "exception";
    case MB_FAULT_STALL:
        return "stall";
    }
    return "unknown";
}

const char *mb_evidence_class_name(mb_evidence_class evidence)
{
    switch (evidence) {
    case MB_EVIDENCE_SYN:
        return "SYN";
    case MB_EVIDENCE_REF:
        return "REF";
    case MB_EVIDENCE_HW:
        return "HW";
    case MB_EVIDENCE_FRONTEND:
        return "FRONTEND";
    case MB_EVIDENCE_LOCAL:
        return "LOCAL";
    }
    return "unknown";
}

/*
 * Cart mode is derived from the resolved layout and the boot mode. Only a
 * full retail image on a non-fast boot is "retail"; a trimmed/preview image
 * and the labelled fast diagnostic are always "preview", so a fast or preview
 * run can never carry a stock/retail tag.
 */
static const char *cart_mode_name(const mb_machine *m)
{
    if (m->cart_layout == MB_CART_LAYOUT_FULL && m->boot_mode != MB_BOOT_FAST) {
        return "retail";
    }
    return "preview";
}

/*
 * One fault_phase mapping for every stop kind. The latch and the current stop
 * are read together: the handoff stop itself is "none" even though the latch
 * is set; any stop after the handoff is "game"; every earlier stop (marker,
 * unsupported, illegal, zero-division, budget or frames) is "bios".
 */
static const char *fault_phase_name(const mb_machine *m)
{
    if (m->fault.reason == MB_STOP_HANDOFF_REACHED) {
        return "none";
    }
    if (m->handoff.reached) {
        return "game";
    }
    return "bios";
}

/* Retained per-frame hash entries: the ring never holds more than the cap. */
static uint32_t retained_frame_count(const mb_machine *m)
{
    return m->frame_hash_count < MB_FRAME_HASH_CAP ? m->frame_hash_count
                                                   : MB_FRAME_HASH_CAP;
}

/* Distinct CRC32 values over the retained ring window. */
static uint32_t distinct_frame_hashes(const mb_machine *m)
{
    uint32_t count = retained_frame_count(m);
    uint32_t distinct = 0u;
    uint32_t i;
    uint32_t j;

    for (i = 0u; i < count; i++) {
        bool seen = false;

        for (j = 0u; j < i; j++) {
            if (m->frame_hashes[i] == m->frame_hashes[j]) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            distinct++;
        }
    }
    return distinct;
}

/* Assemble a 24-bit little-endian value from the device's last[] values. */
static uint32_t prc_last24(const mb_prc *prc, uint32_t addr)
{
    uint32_t index = addr - MB_PRC_BASE;

    return (uint32_t)prc->last[index] |
           ((uint32_t)prc->last[index + 1u] << 8) |
           ((uint32_t)prc->last[index + 2u] << 16);
}

/*
 * Audio window evidence. The ring stores at index (chronological % cap), so a
 * full ring drops the oldest window. The retained chronological range starts at
 * window_count - retained.
 */
static uint32_t audio_retained_count(const mb_audio *a)
{
    return a->window_count < MB_AUDIO_WINDOW_CAP ? a->window_count
                                                 : MB_AUDIO_WINDOW_CAP;
}

static uint32_t audio_retained_start(const mb_audio *a)
{
    return a->window_count > MB_AUDIO_WINDOW_CAP
               ? a->window_count - MB_AUDIO_WINDOW_CAP
               : 0u;
}

static const mb_audio_window *audio_window_at(const mb_audio *a,
                                              uint32_t chronological)
{
    return &a->windows[chronological % MB_AUDIO_WINDOW_CAP];
}

static bool audio_window_audible(const mb_audio_window *w)
{
    return w->mean_abs >= MB_AUDIO_AUDIBLE_MEAN_ABS && w->zcr > 0u;
}

typedef struct {
    uint32_t active_windows;
    uint32_t audible_windows;
    uint32_t distinct_zcr;
    uint32_t clip_permille_max;
    bool have_first_audible;
    uint32_t first_audible_frame;
} mb_audio_summary;

static mb_audio_summary audio_summarize(const mb_audio *a)
{
    mb_audio_summary s;
    uint32_t start = audio_retained_start(a);
    uint32_t end = a->window_count;
    uint32_t i;

    memset(&s, 0, sizeof(s));
    for (i = start; i < end; i++) {
        const mb_audio_window *w = audio_window_at(a, i);

        if (w->mean_abs >= MB_AUDIO_ACTIVE_MEAN_ABS) {
            s.active_windows++;
        }
        if (w->clip_permille > s.clip_permille_max) {
            s.clip_permille_max = w->clip_permille;
        }
        if (audio_window_audible(w)) {
            uint32_t j;
            bool seen = false;

            s.audible_windows++;
            if (!s.have_first_audible) {
                s.have_first_audible = true;
                s.first_audible_frame = i * MB_AUDIO_WINDOW_FRAMES;
            }
            for (j = start; j < i; j++) {
                const mb_audio_window *prev = audio_window_at(a, j);

                if (audio_window_audible(prev) && prev->zcr == w->zcr) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                s.distinct_zcr++;
            }
        }
    }
    return s;
}

/*
 * Declared stock handoff expectations (D-09). These are the observed stock
 * values, not the fast-boot profile constants: the stock SC is $80, while the
 * fast-boot constant is $C0. Keeping them here gives state_ok one definition.
 */
#define MB_STOCK_HANDOFF_SP 0x2000u
#define MB_STOCK_HANDOFF_B 0xFFu
#define MB_STOCK_HANDOFF_A 0xFFu
#define MB_STOCK_HANDOFF_BR 0x00u
#define MB_STOCK_HANDOFF_HL 0x0000u
#define MB_STOCK_HANDOFF_SC 0x80u
#define MB_STOCK_HANDOFF_PRC_MODE 0x00u
#define MB_STOCK_HANDOFF_PRC_RATE 0x07u
#define MB_STOCK_HANDOFF_CART_TYPE 0x00u

bool mb_report_state_ok(const mb_machine *m)
{
    const mb_handoff *h = &m->handoff;

    /*
     * state_ok is a stock-mode assertion only. An authored or fast run can
     * never claim a stock pass, even when its register snapshot happens to
     * match; the report names boot_mode separately.
     */
    if (m->boot_mode != MB_BOOT_STOCK || !h->reached) {
        return false;
    }
    return h->sp == MB_STOCK_HANDOFF_SP &&
           h->b == MB_STOCK_HANDOFF_B &&
           h->a == MB_STOCK_HANDOFF_A &&
           h->br == MB_STOCK_HANDOFF_BR &&
           h->hl == MB_STOCK_HANDOFF_HL &&
           h->sc == MB_STOCK_HANDOFF_SC &&
           h->ram_cleared &&
           h->prc_mode == MB_STOCK_HANDOFF_PRC_MODE &&
           h->prc_rate == MB_STOCK_HANDOFF_PRC_RATE &&
           h->cart_type == MB_STOCK_HANDOFF_CART_TYPE;
}

const char *mb_report_status_name(const mb_machine *m)
{
    if (m->fault.reason == MB_STOP_MARKER_REACHED) {
        if (m->bus.marker_written &&
            m->bus.marker_value == MB_CART_MARKER_VALUE) {
            return "pass";
        }
        return "check_failure";
    }
    /* Reaching the declared frame limit is a success stop, not a fault. */
    if (m->fault.reason == MB_STOP_FRAMES_ELAPSED) {
        return "pass";
    }
    /* Reaching the cartridge handoff is the authored path's success stop. */
    if (m->fault.reason == MB_STOP_HANDOFF_REACHED) {
        return "pass";
    }
    /*
     * A budget stop is a non-fault device-wait marker, not a fault. It keeps
     * its own status so a real first fault is never confused with the budget.
     */
    if (m->fault.reason == MB_STOP_CYCLE_BUDGET_EXHAUSTED) {
        return "stopped";
    }
    return "fault";
}

void mb_report_human(const mb_machine *m, FILE *out)
{
    const mb_fault *f = &m->fault;
    const mb_registers *r = &f->regs;
    size_t i;

    fprintf(out, "status: %s\n", mb_report_status_name(m));
    fprintf(out, "reason: %s\n", mb_report_reason_name(f->reason));
    fprintf(out, "cart_layout: %s\n", mb_cart_layout_name(m->cart_layout));
    fprintf(out, "boot_mode: %s\n", mb_boot_mode_name(m->boot_mode));
    fprintf(out, "evidence: %s\n", mb_evidence_class_name(m->evidence));
    fprintf(out, "cart_mode: %s\n", cart_mode_name(m));
    fprintf(out, "predicate_profile: %s\n", MB_PREDICATE_PROFILE);
    fprintf(out, "fault_phase: %s\n", fault_phase_name(m));
    fprintf(out,
            "handoff: reached=%s cycles=%" PRIu64 " instr_pc=0x%04X "
            "sp=0x%04X b=0x%02X a=0x%02X br=0x%02X hl=0x%04X sc=0x%02X "
            "cb=0x%02X nb=0x%02X ram_cleared=%s prc_mode=0x%02X "
            "prc_rate=0x%02X cart_type=%u cart_type_raw=0x%02X state_ok=%s\n",
            m->handoff.reached ? "true" : "false", m->handoff.cycles,
            (unsigned)m->handoff.instr_pc, (unsigned)m->handoff.sp,
            (unsigned)m->handoff.b, (unsigned)m->handoff.a,
            (unsigned)m->handoff.br, (unsigned)m->handoff.hl,
            (unsigned)m->handoff.sc, (unsigned)m->handoff.cb,
            (unsigned)m->handoff.nb, m->handoff.ram_cleared ? "true" : "false",
            (unsigned)m->handoff.prc_mode, (unsigned)m->handoff.prc_rate,
            (unsigned)m->handoff.cart_type,
            (unsigned)m->handoff.cart_type_raw,
            mb_report_state_ok(m) ? "true" : "false");
    fprintf(out,
            "bios_identity: checked=%s result=%s size_ok=%s vector_ok=%s "
            "nintendo_ok=%s\n",
            m->bios_identity.checked ? "true" : "false",
            mb_bios_identity_name(m->bios_identity.result),
            m->bios_identity.size_ok ? "true" : "false",
            m->bios_identity.vector_ok ? "true" : "false",
            m->bios_identity.nintendo_ok ? "true" : "false");
    fprintf(out, "cart: writes=%" PRIu64 " write_policy=%s\n",
            m->bus.cart_writes,
            m->bus.cart_writes_fault ? "fault" : "ignore");
    fprintf(out, "unmodeled_reads: %" PRIu64 "\n", m->unmodeled_reads);
    fprintf(out, "pc: 0x%04X\n", (unsigned)f->instr_pc);
    fprintf(out, "cycles: %" PRIu64 "\n", f->cycles);
    fprintf(out, "fault_kind: %s\n", mb_fault_kind_name(f->kind));
    fprintf(out, "step_index: %" PRIu64 "\n", f->step_index);
    fprintf(out, "frames: %u\n", (unsigned)m->frame_index);
    {
        uint32_t histogram[16];
        uint32_t bit6 = 0u;
        uint8_t mode = m->regs[MB_PRC_MODE_ADDR - MB_REG_BASE];
        uint32_t map_nonzero = mb_prc_map_nonzero(m->ram, mode);

        mb_prc_oam_histogram(m->ram, histogram, &bit6);
        fprintf(out,
                "display: lit_pixels=%lu width=%u height=%u "
                "frame_hash=0x%08X distinct=%u\n",
                (unsigned long)mb_display_lit_pixels(&m->display),
                (unsigned)MB_DISPLAY_WIDTH, (unsigned)MB_DISPLAY_HEIGHT,
                (unsigned)mb_display_frame_hash(&m->display),
                (unsigned)distinct_frame_hashes(m));
        fprintf(out,
                "prc: mode_writes=%u mode_last=0x%02X rate_writes=%u "
                "rate_last=0x%02X scroll_x_writes=%u scroll_y_writes=%u "
                "scroll_x_last=0x%02X scroll_y_last=0x%02X origin_x=%u "
                "origin_y=%u map_base_last=0x%06X sprite_base_last=0x%06X "
                "map_nonzero=%u copy_enabled_writes=%u oam_bit6_set=%u\n",
                (unsigned)m->prc.writes[MB_PRC_MODE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_MODE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.writes[MB_PRC_RATE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_RATE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.writes[MB_PRC_SCROLL_X_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.writes[MB_PRC_SCROLL_Y_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_SCROLL_X_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_SCROLL_Y_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.origin_x, (unsigned)m->prc.origin_y,
                (unsigned)prc_last24(&m->prc, MB_PRC_MAP_ADDR),
                (unsigned)prc_last24(&m->prc, MB_PRC_SPR_ADDR),
                (unsigned)map_nonzero,
                (unsigned)m->prc.mode_copy_writes,
                (unsigned)bit6);
        fprintf(out,
                "lcd: command_writes=%u data_writes=%u unknown_commands=%u "
                "out_of_range_writes=%u reads=%u display_on=%u "
                "page_last=%u column_last=%u\n",
                (unsigned)m->lcd.command_writes,
                (unsigned)m->lcd.data_writes,
                (unsigned)m->lcd.unknown_commands,
                (unsigned)m->lcd.out_of_range_writes,
                (unsigned)m->lcd.reads,
                (unsigned)m->lcd.display_on,
                (unsigned)m->lcd.page,
                (unsigned)m->lcd.column);
    }
    fprintf(out,
            "rtc: seconds=%u ctrl_last=%u writes=%u reads=%u\n",
            (unsigned)m->rtc.seconds, (unsigned)m->rtc.ctrl_last,
            (unsigned)m->rtc.writes, (unsigned)m->rtc.reads);
    fprintf(out, "audio: samples=%" PRIu64 " rate=%u peak=%d clipped=%s\n",
            m->audio.generated, (unsigned)MB_AUDIO_RATE,
            (int)m->audio.peak, m->audio.clipped ? "true" : "false");
    {
        mb_audio_summary s = audio_summarize(&m->audio);

        fprintf(out,
                "audio_windows: retained=%u total=%u active=%u audible=%u "
                "distinct_zcr=%u clip_permille_max=%u first_audible_frame=",
                (unsigned)audio_retained_count(&m->audio),
                (unsigned)m->audio.window_count, (unsigned)s.active_windows,
                (unsigned)s.audible_windows, (unsigned)s.distinct_zcr,
                (unsigned)s.clip_permille_max);
        if (s.have_first_audible) {
            fprintf(out, "%u\n", (unsigned)s.first_audible_frame);
        } else {
            fprintf(out, "null\n");
        }
    }
    if (m->eeprom.has_last_read) {
        fprintf(out, "eeprom: writes=%u reads=%u readback=0x%02X\n",
                (unsigned)m->eeprom.writes, (unsigned)m->eeprom.reads,
                (unsigned)m->eeprom.last_read);
    } else {
        fprintf(out, "eeprom: writes=%u reads=%u readback=none\n",
                (unsigned)m->eeprom.writes, (unsigned)m->eeprom.reads);
    }
    /*
     * Save evidence: the raw-payload before/after hashes and the first/last
     * written addresses. Hash fields print none when no save was loaded or
     * stored; addresses print none when no byte was written.
     */
    fprintf(out, "eeprom_save: before_crc32=");
    if (m->save_loaded) {
        fprintf(out, "%u", (unsigned)m->eeprom_before_crc32);
    } else {
        fprintf(out, "none");
    }
    fprintf(out, " after_crc32=");
    if (m->have_eeprom_hashes) {
        fprintf(out, "%u", (unsigned)m->eeprom_after_crc32);
    } else {
        fprintf(out, "none");
    }
    fprintf(out, " changed=");
    if (m->save_loaded && m->have_eeprom_hashes) {
        fprintf(out, "%s",
                m->eeprom_before_crc32 != m->eeprom_after_crc32 ? "true"
                                                                : "false");
    } else {
        fprintf(out, "none");
    }
    fprintf(out, " first_write_addr=");
    if (m->eeprom.writes > 0u) {
        fprintf(out, "%u", (unsigned)m->eeprom.first_write_addr);
    } else {
        fprintf(out, "none");
    }
    fprintf(out, " last_write_addr=");
    if (m->eeprom.writes > 0u) {
        fprintf(out, "%u\n", (unsigned)m->eeprom.last_write_addr);
    } else {
        fprintf(out, "none\n");
    }
    fprintf(out,
            "eeprom_fresh: loaded=%s reads=%u writes=%u before_crc32=",
            m->save_loaded ? "true" : "false", (unsigned)m->eeprom.reads,
            (unsigned)m->eeprom.writes);
    if (m->save_loaded) {
        fprintf(out, "%u", (unsigned)m->eeprom_before_crc32);
    } else {
        fprintf(out, "none");
    }
    fprintf(out, " after_crc32=");
    if (m->have_eeprom_hashes) {
        fprintf(out, "%u\n", (unsigned)m->eeprom_after_crc32);
    } else {
        fprintf(out, "none\n");
    }

    /*
     * Input causality counters: the loaded script, the applied events, the
     * guest polls and the two first frames. The frame fields print null
     * before the first apply.
     */
    fprintf(out,
            "input: events=%u events_delivered=%u polls=%u edge=0x%02X "
            "first_event_frame=",
            (unsigned)m->input.event_count,
            (unsigned)m->input.events_delivered,
            (unsigned)m->input.polls, (unsigned)m->input.edge);
    if (m->input.have_first_event) {
        fprintf(out, "%u", (unsigned)m->input.first_event_frame);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, " first_applied_frame=");
    if (m->input.have_first_applied) {
        fprintf(out, "%u\n", (unsigned)m->input.first_applied_frame);
    } else {
        fprintf(out, "null\n");
    }

    fprintf(out,
            "ptm: unit_writes=%u,%u,%u underflow_raises=%u compare_raises=%u\n",
            (unsigned)m->ptm.writes[0], (unsigned)m->ptm.writes[1],
            (unsigned)m->ptm.writes[2],
            (unsigned)m->ptm.underflow_raises,
            (unsigned)m->ptm.compare_raises);

    if (m->bus.marker_written) {
        fprintf(out, "marker: 0x%04X = 0x%02X\n",
                (unsigned)m->bus.marker_addr, (unsigned)m->bus.marker_value);
    }

    fprintf(out,
            "registers: a=0x%02X b=0x%02X l=0x%02X h=0x%02X "
            "ix=0x%04X iy=0x%04X sp=0x%04X br=0x%02X "
            "sc=0x%02X cc=0x%02X nb=0x%02X cb=0x%02X "
            "ep=0x%02X xp=0x%02X yp=0x%02X\n",
            (unsigned)r->a, (unsigned)r->b, (unsigned)r->l, (unsigned)r->h,
            (unsigned)r->ix, (unsigned)r->iy, (unsigned)r->sp,
            (unsigned)r->br, (unsigned)r->sc, (unsigned)r->cc,
            (unsigned)r->nb, (unsigned)r->cb, (unsigned)r->ep,
            (unsigned)r->xp, (unsigned)r->yp);
    fprintf(out, "bank: 0x%02X\n", (unsigned)r->cb);
    fprintf(out, "code_bank: 0x%02X\n", (unsigned)f->code_bank);

    if (f->opcode_len > 0u) {
        size_t len = (size_t)f->opcode_len;
        if (len > 4u) {
            len = 4u;
        }
        fprintf(out, "opcode:");
        for (i = 0u; i < len; i++) {
            fprintf(out, " 0x%02X", (unsigned)f->opcode[i]);
        }
        fprintf(out, "\n");
    }

    if (f->has_address) {
        /*
         * A data fault carries a full 24-bit address; keep the hex form the
         * same width as the value instead of dropping the page byte.
         */
        if (f->address > 0xFFFFu) {
            fprintf(out, "address: 0x%06X\n", (unsigned)f->address);
        } else {
            fprintf(out, "address: 0x%04X\n", (unsigned)f->address);
        }
    }
    if (f->has_effective_address) {
        fprintf(out, "effective_address: 0x%06X\n",
                (unsigned)f->effective_address);
    }
}

void mb_report_json(const mb_machine *m, FILE *out)
{
    const mb_fault *f = &m->fault;
    const mb_registers *r = &f->regs;
    size_t i;
    size_t len = (size_t)f->opcode_len;

    if (len > 4u) {
        len = 4u;
    }

    fprintf(out, "{\n");
    fprintf(out, "  \"schema\": %d,\n", MB_JSON_SCHEMA_VERSION);
    fprintf(out, "  \"status\": \"%s\",\n", mb_report_status_name(m));
    fprintf(out, "  \"reason\": \"%s\",\n",
            mb_report_reason_name(f->reason));
    fprintf(out, "  \"cart_layout\": \"%s\",\n",
            mb_cart_layout_name(m->cart_layout));
    fprintf(out, "  \"boot_mode\": \"%s\",\n",
            mb_boot_mode_name(m->boot_mode));
    fprintf(out, "  \"evidence\": \"%s\",\n",
            mb_evidence_class_name(m->evidence));
    fprintf(out, "  \"cart_mode\": \"%s\",\n", cart_mode_name(m));
    fprintf(out, "  \"predicate_profile\": \"%s\",\n", MB_PREDICATE_PROFILE);
    fprintf(out, "  \"fault_phase\": \"%s\",\n", fault_phase_name(m));
    fprintf(out,
            "  \"bios_identity\": {\"checked\": %s, \"result\": \"%s\", "
            "\"size_ok\": %s, \"vector_ok\": %s, \"nintendo_ok\": %s},\n",
            m->bios_identity.checked ? "true" : "false",
            mb_bios_identity_name(m->bios_identity.result),
            m->bios_identity.size_ok ? "true" : "false",
            m->bios_identity.vector_ok ? "true" : "false",
            m->bios_identity.nintendo_ok ? "true" : "false");
    fprintf(out,
            "  \"cart\": {\"writes\": %" PRIu64 ", "
            "\"write_policy\": \"%s\"},\n",
            m->bus.cart_writes,
            m->bus.cart_writes_fault ? "fault" : "ignore");
    fprintf(out, "  \"unmodeled_reads\": %" PRIu64 ",\n",
            m->unmodeled_reads);
    fprintf(out, "  \"instr_pc\": %u,\n", (unsigned)f->instr_pc);
    fprintf(out, "  \"instr_pc_hex\": \"0x%04X\",\n", (unsigned)f->instr_pc);
    fprintf(out, "  \"cycles\": %" PRIu64 ",\n", f->cycles);
    fprintf(out, "  \"fault_kind\": \"%s\",\n", mb_fault_kind_name(f->kind));
    fprintf(out, "  \"step_index\": %" PRIu64 ",\n", f->step_index);
    fprintf(out,
            "  \"handoff\": {\"reached\": %s, \"cycles\": %" PRIu64 ", "
            "\"instr_pc\": %u, \"instr_pc_hex\": \"0x%04X\", "
            "\"sp\": %u, \"b\": %u, \"a\": %u, \"br\": %u, \"hl\": %u, "
            "\"sc\": %u, \"cb\": %u, \"nb\": %u, \"ram_cleared\": %s, "
            "\"prc_mode\": %u, \"prc_rate\": %u, \"cart_type\": %u, "
            "\"cart_type_raw\": %u, \"state_ok\": %s},\n",
            m->handoff.reached ? "true" : "false", m->handoff.cycles,
            (unsigned)m->handoff.instr_pc, (unsigned)m->handoff.instr_pc,
            (unsigned)m->handoff.sp, (unsigned)m->handoff.b,
            (unsigned)m->handoff.a, (unsigned)m->handoff.br,
            (unsigned)m->handoff.hl, (unsigned)m->handoff.sc,
            (unsigned)m->handoff.cb, (unsigned)m->handoff.nb,
            m->handoff.ram_cleared ? "true" : "false",
            (unsigned)m->handoff.prc_mode, (unsigned)m->handoff.prc_rate,
            (unsigned)m->handoff.cart_type,
            (unsigned)m->handoff.cart_type_raw,
            mb_report_state_ok(m) ? "true" : "false");
    fprintf(out, "  \"frames\": %u,\n", (unsigned)m->frame_index);
    fprintf(out,
            "  \"display\": {\"lit_pixels\": %lu, \"width\": %u, "
            "\"height\": %u, \"frame_hash\": %u, \"frame_hash_count\": %u, "
            "\"distinct_frame_hashes\": %u},\n",
            (unsigned long)mb_display_lit_pixels(&m->display),
            (unsigned)MB_DISPLAY_WIDTH, (unsigned)MB_DISPLAY_HEIGHT,
            (unsigned)mb_display_frame_hash(&m->display),
            (unsigned)retained_frame_count(m),
            (unsigned)distinct_frame_hashes(m));
    {
        uint32_t histogram[16];
        uint32_t bit6 = 0u;
        uint8_t mode = m->regs[MB_PRC_MODE_ADDR - MB_REG_BASE];
        uint32_t map_nonzero = mb_prc_map_nonzero(m->ram, mode);

        mb_prc_oam_histogram(m->ram, histogram, &bit6);
        fprintf(out,
                "  \"prc\": {\"mode_writes\": %u, \"mode_last\": %u, "
                "\"rate_writes\": %u, \"rate_last\": %u, "
                "\"scroll_x_writes\": %u, \"scroll_y_writes\": %u, "
                "\"scroll_x_last\": %u, \"scroll_y_last\": %u, "
                "\"origin_x\": %u, \"origin_y\": %u, "
                "\"map_base_last\": %u, \"sprite_base_last\": %u, "
                "\"map_nonzero\": %u, \"copy_enabled_writes\": %u, "
                "\"oam_flag_histogram\": [%u, %u, %u, %u, %u, %u, %u, %u, "
                "%u, %u, %u, %u, %u, %u, %u, %u], \"oam_bit6_set\": %u},\n",
                (unsigned)m->prc.writes[MB_PRC_MODE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_MODE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.writes[MB_PRC_RATE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_RATE_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.writes[MB_PRC_SCROLL_X_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.writes[MB_PRC_SCROLL_Y_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_SCROLL_X_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.last[MB_PRC_SCROLL_Y_ADDR - MB_PRC_BASE],
                (unsigned)m->prc.origin_x, (unsigned)m->prc.origin_y,
                (unsigned)prc_last24(&m->prc, MB_PRC_MAP_ADDR),
                (unsigned)prc_last24(&m->prc, MB_PRC_SPR_ADDR),
                (unsigned)map_nonzero,
                (unsigned)m->prc.mode_copy_writes,
                (unsigned)histogram[0], (unsigned)histogram[1],
                (unsigned)histogram[2], (unsigned)histogram[3],
                (unsigned)histogram[4], (unsigned)histogram[5],
                (unsigned)histogram[6], (unsigned)histogram[7],
                (unsigned)histogram[8], (unsigned)histogram[9],
                (unsigned)histogram[10], (unsigned)histogram[11],
                (unsigned)histogram[12], (unsigned)histogram[13],
                (unsigned)histogram[14], (unsigned)histogram[15],
                (unsigned)bit6);
        fprintf(out,
                "  \"lcd\": {\"command_writes\": %u, \"data_writes\": %u, "
                "\"unknown_commands\": %u, \"out_of_range_writes\": %u, "
                "\"reads\": %u, \"display_on\": %u, \"page_last\": %u, "
                "\"column_last\": %u},\n",
                (unsigned)m->lcd.command_writes,
                (unsigned)m->lcd.data_writes,
                (unsigned)m->lcd.unknown_commands,
                (unsigned)m->lcd.out_of_range_writes,
                (unsigned)m->lcd.reads,
                (unsigned)m->lcd.display_on,
                (unsigned)m->lcd.page,
                (unsigned)m->lcd.column);
    }
    fprintf(out,
            "  \"rtc\": {\"seconds\": %u, \"ctrl_last\": %u, \"writes\": %u, "
            "\"reads\": %u},\n",
            (unsigned)m->rtc.seconds, (unsigned)m->rtc.ctrl_last,
            (unsigned)m->rtc.writes, (unsigned)m->rtc.reads);
    {
        mb_audio_summary s = audio_summarize(&m->audio);
        uint32_t start = audio_retained_start(&m->audio);
        uint32_t end = m->audio.window_count;
        uint32_t i;

        fprintf(out,
                "  \"audio\": {\"samples\": %" PRIu64 ", \"rate\": %u, "
                "\"peak\": %d, \"clipped\": %s, \"windows\": [",
                m->audio.generated, (unsigned)MB_AUDIO_RATE,
                (int)m->audio.peak, m->audio.clipped ? "true" : "false");
        for (i = start; i < end; i++) {
            const mb_audio_window *w = audio_window_at(&m->audio, i);

            fprintf(out,
                    "%s{\"samples\": %" PRIu64 ", \"peak\": %d, "
                    "\"mean_abs\": %u, \"zcr\": %u, \"clip_samples\": %u, "
                    "\"clip_permille\": %u}",
                    i == start ? "" : ", ", w->samples, (int)w->peak,
                    (unsigned)w->mean_abs, (unsigned)w->zcr,
                    (unsigned)w->clip_samples, (unsigned)w->clip_permille);
        }
        fprintf(out,
                "], \"summary\": {\"active_windows\": %u, "
                "\"audible_windows\": %u, \"distinct_zcr\": %u, "
                "\"clip_permille_max\": %u, \"first_audible_frame\": ",
                (unsigned)s.active_windows, (unsigned)s.audible_windows,
                (unsigned)s.distinct_zcr, (unsigned)s.clip_permille_max);
        if (s.have_first_audible) {
            fprintf(out, "%u", (unsigned)s.first_audible_frame);
        } else {
            fprintf(out, "null");
        }
        fprintf(out, "}},\n");
    }
    /*
     * Fixed eeprom object: counts, decoded readback and the raw-payload save
     * evidence. readback is the decoded stored value and is null when no byte
     * was read. The hashes are null when no save was loaded or stored; the
     * addresses are null when no byte was written. fresh_process repeats the
     * runner-set load state and hashes for the second-process proof.
     */
    fprintf(out, "  \"eeprom\": {\"writes\": %u, \"reads\": %u, "
                 "\"readback\": ",
            (unsigned)m->eeprom.writes, (unsigned)m->eeprom.reads);
    if (m->eeprom.has_last_read) {
        fprintf(out, "%u", (unsigned)m->eeprom.last_read);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"before_crc32\": ");
    if (m->save_loaded) {
        fprintf(out, "%u", (unsigned)m->eeprom_before_crc32);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"after_crc32\": ");
    if (m->have_eeprom_hashes) {
        fprintf(out, "%u", (unsigned)m->eeprom_after_crc32);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"changed\": ");
    if (m->save_loaded && m->have_eeprom_hashes) {
        fprintf(out, "%s",
                m->eeprom_before_crc32 != m->eeprom_after_crc32 ? "true"
                                                                : "false");
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"first_write_addr\": ");
    if (m->eeprom.writes > 0u) {
        fprintf(out, "%u", (unsigned)m->eeprom.first_write_addr);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"last_write_addr\": ");
    if (m->eeprom.writes > 0u) {
        fprintf(out, "%u", (unsigned)m->eeprom.last_write_addr);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"fresh_process\": {\"loaded\": %s, \"reads\": %u, "
                 "\"writes\": %u, \"before_crc32\": ",
            m->save_loaded ? "true" : "false", (unsigned)m->eeprom.reads,
            (unsigned)m->eeprom.writes);
    if (m->save_loaded) {
        fprintf(out, "%u", (unsigned)m->eeprom_before_crc32);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"after_crc32\": ");
    if (m->have_eeprom_hashes) {
        fprintf(out, "%u", (unsigned)m->eeprom_after_crc32);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, "}},\n");
    /*
     * Fixed input object: the loaded event count, the delivered count, the
     * poll count, the fixed edge byte and the two causality frames. The frame
     * fields are null before the first apply.
     */
    fprintf(out,
            "  \"input\": {\"events\": %u, \"events_delivered\": %u, "
            "\"polls\": %u, \"edge\": %u, \"first_event_frame\": ",
            (unsigned)m->input.event_count,
            (unsigned)m->input.events_delivered,
            (unsigned)m->input.polls, (unsigned)m->input.edge);
    if (m->input.have_first_event) {
        fprintf(out, "%u", (unsigned)m->input.first_event_frame);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, ", \"first_applied_frame\": ");
    if (m->input.have_first_applied) {
        fprintf(out, "%u", (unsigned)m->input.first_applied_frame);
    } else {
        fprintf(out, "null");
    }
    fprintf(out, "},\n");
    /*
     * Fixed ptm object: per-unit register write counts and the total
     * underflow/compare raise events. Counts only, never a register value.
     */
    fprintf(out,
            "  \"ptm\": {\"unit_writes\": [%u, %u, %u], "
            "\"underflow_raises\": %u, \"compare_raises\": %u},\n",
            (unsigned)m->ptm.writes[0], (unsigned)m->ptm.writes[1],
            (unsigned)m->ptm.writes[2],
            (unsigned)m->ptm.underflow_raises,
            (unsigned)m->ptm.compare_raises);

    if (m->bus.marker_written) {
        fprintf(out,
                "  \"marker\": {\"address\": %u, \"address_hex\": \"0x%04X\", "
                "\"value\": %u},\n",
                (unsigned)m->bus.marker_addr, (unsigned)m->bus.marker_addr,
                (unsigned)m->bus.marker_value);
    } else {
        fprintf(out, "  \"marker\": null,\n");
    }

    fprintf(out, "  \"registers\": {\n");
    fprintf(out, "    \"a\": %u, \"b\": %u, \"l\": %u, \"h\": %u,\n",
            (unsigned)r->a, (unsigned)r->b, (unsigned)r->l, (unsigned)r->h);
    fprintf(out, "    \"ix\": %u, \"iy\": %u, \"sp\": %u, \"br\": %u,\n",
            (unsigned)r->ix, (unsigned)r->iy, (unsigned)r->sp,
            (unsigned)r->br);
    fprintf(out, "    \"sc\": %u, \"cc\": %u, \"nb\": %u, \"cb\": %u,\n",
            (unsigned)r->sc, (unsigned)r->cc, (unsigned)r->nb,
            (unsigned)r->cb);
    fprintf(out, "    \"ep\": %u, \"xp\": %u, \"yp\": %u\n",
            (unsigned)r->ep, (unsigned)r->xp, (unsigned)r->yp);
    fprintf(out, "  },\n");
    fprintf(out, "  \"bank\": %u,\n", (unsigned)r->cb);
    fprintf(out, "  \"code_bank\": %u,\n", (unsigned)f->code_bank);

    fprintf(out, "  \"opcode\": [");
    for (i = 0u; i < len; i++) {
        fprintf(out, "%s%u", (i == 0u) ? "" : ", ",
                (unsigned)f->opcode[i]);
    }
    fprintf(out, "],\n");

    fprintf(out, "  \"opcode_hex\": \"");
    for (i = 0u; i < len; i++) {
        fprintf(out, "%s0x%02X", (i == 0u) ? "" : " ",
                (unsigned)f->opcode[i]);
    }
    fprintf(out, "\"");

    if (f->has_address) {
        if (f->address > 0xFFFFu) {
            fprintf(out,
                    ",\n  \"address\": %u,\n  \"address_hex\": \"0x%06X\"",
                    (unsigned)f->address, (unsigned)f->address);
        } else {
            fprintf(out,
                    ",\n  \"address\": %u,\n  \"address_hex\": \"0x%04X\"",
                    (unsigned)f->address, (unsigned)f->address);
        }
    }
    if (f->has_effective_address) {
        fprintf(out,
                ",\n  \"effective_address\": %u,\n"
                "  \"effective_address_hex\": \"0x%06X\"",
                (unsigned)f->effective_address,
                (unsigned)f->effective_address);
    }

    fprintf(out, "\n}\n");
}

void mb_report_refusal_json(mb_cart_load_result result,
                            mb_cart_layout requested, mb_boot_mode boot_mode,
                            FILE *out)
{
    /*
     * Every value is a fixed string. The requested layout name is reported
     * because no detection ran; the boot mode is the one the caller asked
     * for, never a placeholder.
     */
    fprintf(out, "{\n");
    fprintf(out, "  \"schema\": %d,\n", MB_JSON_SCHEMA_VERSION);
    fprintf(out, "  \"status\": \"refused\",\n");
    fprintf(out, "  \"reason\": \"%s\",\n",
            mb_cart_load_result_name(result));
    fprintf(out, "  \"cart_layout\": \"%s\",\n",
            mb_cart_layout_name(requested));
    fprintf(out, "  \"boot_mode\": \"%s\"\n",
            mb_boot_mode_name(boot_mode));
    fprintf(out, "}\n");
}

void mb_report_save_refusal_json(mb_save_result result, FILE *out)
{
    /*
     * A malformed --save is refused before the guest runs. Every value is a
     * fixed string or the closed reason name; the path, filename and any hash
     * are deliberately absent.
     */
    fprintf(out, "{\n");
    fprintf(out, "  \"schema\": %d,\n", MB_JSON_SCHEMA_VERSION);
    fprintf(out, "  \"status\": \"refused\",\n");
    fprintf(out, "  \"reason\": \"%s\"\n", mb_save_result_name(result));
    fprintf(out, "}\n");
}

void mb_report_boot_refusal_json(const char *reason, mb_cart_layout requested,
                                 mb_boot_mode boot_mode,
                                 const mb_bios_identity_detail *detail,
                                 FILE *out)
{
    bool checked = false;
    bool size_ok = false;
    bool vector_ok = false;
    bool nintendo_ok = false;
    mb_bios_identity result = MB_BIOS_IDENTITY_UNKNOWN;

    /*
     * The identity booleans come from the stored detail; only a refusal that
     * never ran the check (bios_required) reports the zeroed defaults.
     */
    if (detail != NULL) {
        checked = detail->checked;
        size_ok = detail->size_ok;
        vector_ok = detail->vector_ok;
        nintendo_ok = detail->nintendo_ok;
        result = detail->result;
    }

    fprintf(out, "{\n");
    fprintf(out, "  \"schema\": %d,\n", MB_JSON_SCHEMA_VERSION);
    fprintf(out, "  \"status\": \"refused\",\n");
    fprintf(out, "  \"reason\": \"%s\",\n", reason);
    fprintf(out, "  \"cart_layout\": \"%s\",\n",
            mb_cart_layout_name(requested));
    fprintf(out, "  \"boot_mode\": \"%s\",\n", mb_boot_mode_name(boot_mode));
    fprintf(out,
            "  \"bios_identity\": {\"checked\": %s, \"result\": \"%s\", "
            "\"size_ok\": %s, \"vector_ok\": %s, \"nintendo_ok\": %s}\n",
            checked ? "true" : "false", mb_bios_identity_name(result),
            size_ok ? "true" : "false", vector_ok ? "true" : "false",
            nintendo_ok ? "true" : "false");
    fprintf(out, "}\n");
}
