/* A bridged device's mouse binding on the TV cursor. The why is in the header. */

#include "host_pointer.h"

#include <stdio.h>
#include <string.h>

#include <SDL.h>

#if defined(TARGET_WEBOS)
#include <Limelight.h>

#include "app.h"
#include "ctmbridge/ctm_bridge_glue.h"
#include "host_pointer_queue.h"
#include "stream/session.h"
#include "touchpad_pointer.h"
#include "tv_cursor.h"

/* The messages, from the bridges' connection threads to the app's loop: the queue
 * and what it does when a stalled loop fills it are host_pointer_queue.h's. Each
 * message carries every button held now. */
/* The bridges that can hold a button at once. */
#define BRIDGES 8
/* The buttons a message carries: bit 0 left, 1 right, 2 middle. */
#define BUTTONS 3

typedef hpq_message_t message_t;

static hpq_t s_queue;
static SDL_SpinLock s_lock = 0;

/* What one bridge holds, as handed on here. `taken`: that button's press was
 * Aurora's (touchpad_pointer_stream_host_press), so its release is too. */
typedef struct {
    const void *key;
    unsigned held;
    bool taken[BUTTONS];
} bridge_t;

static bridge_t s_bridges[BRIDGES];
static message_t s_batch[HPQ_SIZE];
static unsigned long s_messages = 0, s_taken = 0, s_host = 0;
/* The control port's own key (host_pointer_inject): an address no bridge has. */
static const char s_port_key = 'p';

/* Any thread: one message in, after the others. */
static bool push(const void *key, int dx, int dy, unsigned buttons, int wheel) {
    SDL_AtomicLock(&s_lock);
    const bool in = hpq_push(&s_queue, key, dx, dy, buttons, wheel);
    SDL_AtomicUnlock(&s_lock);
    return in;
}

/* The core's callback, on a bridge's connection thread (ctm_bridge_glue.h). */
static void from_bridge(const void *key, int dx, int dy, unsigned buttons, int wheel) {
    (void) push(key, dx, dy, buttons, wheel);
}

/* The bridge `key`'s state, or a new one for it: a slot with nothing held is
 * free, whoever had it. NULL when every slot holds a button. */
static bridge_t *bridge_of(const void *key) {
    bridge_t *spare = NULL;
    for (int i = 0; i < BRIDGES; ++i) {
        if (s_bridges[i].key == key) {
            return &s_bridges[i];
        }
        if (spare == NULL && s_bridges[i].held == 0) {
            spare = &s_bridges[i];
        }
    }
    if (spare != NULL) {
        memset(spare, 0, sizeof *spare);
        spare->key = key;
    }
    return spare;
}

/* The stream's input, when the TV cursor can take a message now: a stream that
 * takes input (no overlay up) and the TV cursor on, and not paused for the
 * controllers (tv_cursor.h). NULL otherwise. */
static stream_input_t *stream_takes_it(void) {
    if (global == NULL || global->session == NULL || !tv_cursor_pads_on() ||
        !session_accepting_input(global->session)) {
        return NULL;
    }
    return session_get_input(global->session);
}

/* One button pressed or let go: Aurora's button under the cursor first, else
 * the host's, told the cursor's point first (touchpad_pointer.h says why). */
static void button(bridge_t *b, int i, bool down, stream_input_t *input) {
    static const int which[BUTTONS] = {BUTTON_LEFT, BUTTON_RIGHT, BUTTON_MIDDLE};
    const unsigned bit = 1u << (unsigned) i;
    if (touchpad_pointer_stream_host_press(&b->taken[i], i == 0, down)) {
        if (down) {
            ++s_taken;
        }
    } else {
        touchpad_pointer_stream_host_point(input);
        LiSendMouseButtonEvent(down ? BUTTON_ACTION_PRESS : BUTTON_ACTION_RELEASE, which[i]);
        if (down) {
            ++s_host;
        }
    }
    b->held = down ? (b->held | bit) : (b->held & ~bit);
}

/* One message, handed on: the movement first, so a press lands where it
 * leads; then each button that changed; then the wheel. */
static void hand_on(const message_t *m) {
    ++s_messages;
    stream_input_t *input = stream_takes_it();
    if (input != NULL && (m->dx != 0 || m->dy != 0)) {
        touchpad_pointer_stream_host(input, m->dx, m->dy);
    }
    bridge_t *b = bridge_of(m->key);
    if (b != NULL) {
        for (int i = 0; i < BUTTONS; ++i) {
            const unsigned bit = 1u << (unsigned) i;
            const bool down = (m->buttons & bit) != 0;
            if (down == ((b->held & bit) != 0)) {
                continue;
            }
            /* A press with nothing to take it is dropped; a release always goes. */
            if (down && input == NULL) {
                continue;
            }
            button(b, i, down, input);
        }
    }
    if (input != NULL && m->wheel != 0) {
        LiSendScrollEvent((signed char) m->wheel);
    }
}

void host_pointer_init(void) {
    bridge_set_host_pointer_request(from_bridge);
}

void host_pointer_tick(void) {
    /* The TV cursor's on or off, for every bridge's listener. ⭐ Off as well while it is
     * paused for the controllers (tv_cursor.h; rhoquinn8217, 2026-12-23): DS5-USBIP then
     * moves the PC's own pointer with a "Use TV cursor" binding, as it does with the TV
     * cursor off, and no message comes here. */
    bridge_set_tv_cursor(tv_cursor_pads_on());
    SDL_AtomicLock(&s_lock);
    const unsigned n = hpq_drain(&s_queue, s_batch);
    SDL_AtomicUnlock(&s_lock);
    for (unsigned i = 0; i < n; ++i) {
        hand_on(&s_batch[i]);
    }
}

bool host_pointer_inject(int dx, int dy, unsigned buttons, int wheel) {
    return push(&s_port_key, hpq_clamp(dx, -32768, 32767), hpq_clamp(dy, -32768, 32767), buttons & 7u,
                hpq_clamp(wheel, -128, 127));
}

void host_pointer_describe(char *out, size_t len) {
    /* ⓘ Read without the lock: two counts for a person to read, a pass old at worst. */
    const unsigned long joined = s_queue.joined, dropped = s_queue.dropped;
    if (joined != 0 || dropped != 0) {
        snprintf(out, len, "pointer=%lu taken=%lu host=%lu joined=%lu dropped=%lu", s_messages, s_taken, s_host,
                 joined, dropped);
    } else {
        snprintf(out, len, "pointer=%lu taken=%lu host=%lu", s_messages, s_taken, s_host);
    }
}

#else

void host_pointer_init(void) {
}

void host_pointer_tick(void) {
}

bool host_pointer_inject(int dx, int dy, unsigned buttons, int wheel) {
    (void) dx;
    (void) dy;
    (void) buttons;
    (void) wheel;
    return false;
}

void host_pointer_describe(char *out, size_t len) {
    snprintf(out, len, "pointer=0 taken=0 host=0");
}

#endif
