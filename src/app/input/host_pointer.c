/* A bridged device's mouse binding on the TV cursor. The why is in the header. */

#include "host_pointer.h"

#include <stdio.h>
#include <string.h>

#include <SDL.h>

#if defined(TARGET_WEBOS)
#include <Limelight.h>

#include "app.h"
#include "ctmbridge/ctm_bridge_glue.h"
#include "stream/session.h"
#include "touchpad_pointer.h"
#include "tv_cursor.h"

/* The messages, from the bridges' connection threads to the app's loop. ⓘ About
 * a second of one device's movement at its fastest (one each 4 ms): only a loop
 * stalled that long fills it, and then a message joins its own bridge's newest.
 * Each carries every button held now, so a joined one still ends right. */
#define RING 256
/* The bridges that can hold a button at once. */
#define BRIDGES 8
/* The buttons a message carries: bit 0 left, 1 right, 2 middle. */
#define BUTTONS 3

typedef struct {
    const void *key;
    int dx, dy;
    unsigned buttons;
    int wheel;
} message_t;

static message_t s_ring[RING];
static unsigned s_head = 0, s_count = 0;
static SDL_SpinLock s_lock = 0;
static unsigned long s_joined = 0, s_dropped = 0;

/* What one bridge holds, as handed on here. `taken`: that button's press was
 * Aurora's (touchpad_pointer_stream_host_press), so its release is too. */
typedef struct {
    const void *key;
    unsigned held;
    bool taken[BUTTONS];
} bridge_t;

static bridge_t s_bridges[BRIDGES];
static message_t s_batch[RING];
static unsigned long s_messages = 0, s_taken = 0, s_host = 0;
/* The control port's own key (host_pointer_inject): an address no bridge has. */
static const char s_port_key = 'p';

static int clamp(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Any thread: one message in, after the others. */
static bool push(const void *key, int dx, int dy, unsigned buttons, int wheel) {
    bool in = true;
    SDL_AtomicLock(&s_lock);
    if (s_count < RING) {
        message_t *m = &s_ring[(s_head + s_count) % RING];
        m->key = key;
        m->dx = dx;
        m->dy = dy;
        m->buttons = buttons;
        m->wheel = wheel;
        ++s_count;
    } else {
        message_t *own = NULL;
        for (unsigned i = s_count; i-- > 0;) {
            message_t *m = &s_ring[(s_head + i) % RING];
            if (m->key == key) {
                own = m;
                break;
            }
        }
        if (own != NULL) {
            own->dx = clamp(own->dx + dx, -32768, 32767);
            own->dy = clamp(own->dy + dy, -32768, 32767);
            own->wheel = clamp(own->wheel + wheel, -128, 127);
            own->buttons = buttons;
            ++s_joined;
        } else {
            ++s_dropped;
            in = false;
        }
    }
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
 * takes input (no overlay up) and the TV cursor on. NULL otherwise. */
static stream_input_t *stream_takes_it(void) {
    if (global == NULL || global->session == NULL || !tv_cursor_mode_on() ||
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
    /* The TV cursor's on or off, for every bridge's listener. */
    bridge_set_tv_cursor(tv_cursor_mode_on());
    unsigned n = 0;
    SDL_AtomicLock(&s_lock);
    while (s_count > 0) {
        s_batch[n++] = s_ring[s_head];
        s_head = (s_head + 1) % RING;
        --s_count;
    }
    SDL_AtomicUnlock(&s_lock);
    for (unsigned i = 0; i < n; ++i) {
        hand_on(&s_batch[i]);
    }
}

bool host_pointer_inject(int dx, int dy, unsigned buttons, int wheel) {
    return push(&s_port_key, clamp(dx, -32768, 32767), clamp(dy, -32768, 32767), buttons & 7u,
                clamp(wheel, -128, 127));
}

void host_pointer_describe(char *out, size_t len) {
    if (s_joined != 0 || s_dropped != 0) {
        snprintf(out, len, "pointer=%lu taken=%lu host=%lu joined=%lu dropped=%lu", s_messages, s_taken, s_host,
                 s_joined, s_dropped);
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
