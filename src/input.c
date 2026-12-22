/*
 * Keypad latch and scripted event application.
 *
 * Provenance: the keypad register address (0x2052), the read-only active-low
 * polarity and the bit order (0 = A .. 7 = Power) are community
 * reverse-engineering facts recorded in the Phase 2 research. The bit order
 * is the register-table / MAME consensus; one community page orders A/B/C
 * differently, and the register-table order is the declared working layout.
 * No code or table was copied from a reference emulator.
 *
 * This module is pure: it uses only standard integer types and string
 * comparison. It performs no host I/O, printing, randomness or clock reads.
 */

#include "minibread/input.h"

#include <string.h>

static const char *const mb_button_names[MB_BTN_COUNT] = {
    "A", "B", "C", "UP", "DOWN", "LEFT", "RIGHT", "POWER"
};

void mb_input_init(mb_input *in)
{
    memset(in, 0, sizeof(*in));
    in->latched = 0xFFu;
    in->prev_latched = 0xFFu;
}

void mb_input_reset(mb_input *in)
{
    memset(in->pressed, 0, sizeof(in->pressed));
    in->latched = 0xFFu;
    in->prev_latched = 0xFFu;
    in->edge = 0u;
    in->raised = 0u;
    in->next_event = 0u;
    in->polls = 0u;
    in->events_delivered = 0u;
    in->first_event_frame = 0u;
    in->first_applied_frame = 0u;
    in->have_first_event = false;
    in->have_first_applied = false;
    /* events and event_count survive so a loaded script can replay. */
}

bool mb_input_add_event(mb_input *in, uint32_t frame, uint8_t button,
                        bool pressed)
{
    if (button >= (uint8_t)MB_BTN_COUNT) {
        return false;
    }
    if (in->event_count >= MB_INPUT_MAX_EVENTS) {
        return false;
    }
    if (in->event_count > 0u &&
        frame < in->events[in->event_count - 1u].frame) {
        return false;
    }

    in->events[in->event_count].frame = frame;
    in->events[in->event_count].button = button;
    in->events[in->event_count].pressed = pressed;
    in->event_count++;
    return true;
}

void mb_input_apply(mb_input *in, uint32_t frame)
{
    bool applied = false;

    while (in->next_event < in->event_count &&
           in->events[in->next_event].frame <= frame) {
        const mb_input_event *event = &in->events[in->next_event];

        in->pressed[event->button] = event->pressed;
        if (!in->have_first_event) {
            in->first_event_frame = event->frame;
            in->have_first_event = true;
        }
        in->next_event++;
        in->events_delivered++;
        applied = true;
    }
    /*
     * first_applied_frame is the frame argument of the first apply call that
     * delivered an event, so a scripted frame and the machine's applied frame
     * stay distinguishable for the causality predicate.
     */
    if (applied && !in->have_first_applied) {
        in->first_applied_frame = frame;
        in->have_first_applied = true;
    }
}

void mb_input_latch(mb_input *in)
{
    uint8_t value = 0xFFu;
    uint8_t changed;
    size_t i;

    /* Active-low: clearing bit i means button i is pressed. */
    for (i = 0u; i < (size_t)MB_BTN_COUNT; i++) {
        if (in->pressed[i]) {
            value &= (uint8_t)~(1u << i);
        }
    }

    /*
     * Raise only on an actual transition. A clear edge bit selects the
     * falling (press) edge, a 1 -> 0 change on the active-low wire; a set bit
     * selects the rising (release) edge, a 0 -> 1 change. Comparing against
     * prev_latched makes a held key raise once, not once per latch call.
     */
    changed = (uint8_t)(in->prev_latched ^ value);
    for (i = 0u; i < (size_t)MB_BTN_COUNT; i++) {
        uint8_t bit = (uint8_t)(1u << i);

        if ((changed & bit) == 0u) {
            continue;
        }
        if ((in->edge & bit) == 0u) {
            if ((in->prev_latched & bit) != 0u) {
                in->raised |= bit;
            }
        } else {
            if ((in->prev_latched & bit) == 0u) {
                in->raised |= bit;
            }
        }
    }
    in->prev_latched = value;
    in->latched = value;
}

uint8_t mb_input_read(const mb_input *in)
{
    return in->latched;
}

uint8_t mb_input_poll(mb_input *in)
{
    in->polls++;
    return in->latched;
}

bool mb_input_button_from_name(const char *name, uint8_t *out_button)
{
    size_t i;

    if (name == NULL || out_button == NULL) {
        return false;
    }
    for (i = 0u; i < (size_t)MB_BTN_COUNT; i++) {
        if (strcmp(name, mb_button_names[i]) == 0) {
            *out_button = (uint8_t)i;
            return true;
        }
    }
    return false;
}

const char *mb_input_button_name(uint8_t button)
{
    if (button >= (uint8_t)MB_BTN_COUNT) {
        return NULL;
    }
    return mb_button_names[button];
}
