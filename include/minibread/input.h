#ifndef MB_INPUT_H
#define MB_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Declared keypad model.
 *
 * The keypad status register is MB_KEYPAD_ADDR (0x2052): read-only and
 * active-low, so a clear bit means the button is pressed. The bit order is
 * bit 0 = A, 1 = B, 2 = C, 3 = Up, 4 = Down, 5 = Left, 6 = Right, 7 = Power.
 * This is the register-table / MAME consensus; one community page orders the
 * A/B/C bits differently. The active-low polarity is a cited hardware fact.
 *
 * The latch is frame-boundary state: the machine applies the scripted events
 * for the next frame and latches once, then the guest samples 0x2052. The
 * guest clock, not a host clock, drives the sequence.
 */

typedef enum {
    MB_BTN_A = 0,
    MB_BTN_B,
    MB_BTN_C,
    MB_BTN_UP,
    MB_BTN_DOWN,
    MB_BTN_LEFT,
    MB_BTN_RIGHT,
    MB_BTN_POWER,
    MB_BTN_COUNT
} mb_button;

/* A scripted transition: at frame N, button B is pressed (true) or released. */
typedef struct {
    uint32_t frame;
    uint8_t button;
    bool pressed;
} mb_input_event;

/* Declared script bound. A script with more events is rejected. */
#define MB_INPUT_MAX_EVENTS 64u

typedef struct {
    bool pressed[MB_BTN_COUNT];
    uint8_t latched;
    mb_input_event events[MB_INPUT_MAX_EVENTS];
    size_t event_count;
    size_t next_event;
} mb_input;

/* Zero the whole model and latch the all-released value (0xFF). */
void mb_input_init(mb_input *in);

/*
 * Clear the live state and rewind the script cursor, but keep the loaded
 * events and event_count so a script survives a machine reset.
 */
void mb_input_reset(mb_input *in);

/*
 * Append an event. Rejects an out-of-range button, a frame lower than the
 * last event's frame (stored order must be non-decreasing) and a full table.
 */
bool mb_input_add_event(mb_input *in, uint32_t frame, uint8_t button,
                        bool pressed);

/*
 * Apply every stored event whose frame is at or before the supplied frame, in
 * stored order, then advance the cursor past them.
 */
void mb_input_apply(mb_input *in, uint32_t frame);

/* Recompute the active-low byte from the pressed table. */
void mb_input_latch(mb_input *in);

/* The current active-low keypad byte (0xFF is all released). */
uint8_t mb_input_read(const mb_input *in);

/*
 * Map an exact uppercase button name (A, B, C, UP, DOWN, LEFT, RIGHT, POWER)
 * to its button value. Returns false for any other name or a NULL out pointer.
 */
bool mb_input_button_from_name(const char *name, uint8_t *out_button);

/* The declared uppercase name for a button, or NULL when out of range. */
const char *mb_input_button_name(uint8_t button);

#endif /* MB_INPUT_H */
