/* The queue of a bridged device's mouse messages, between the bridges' connection
 * threads and the app's loop (host_pointer.c, which holds the lock around every call
 * here). Its own file so that it can be compiled and tried by itself: nothing in it is
 * SDL's or webOS's (tests/ctmbridge/test_host_pointer_queue.c).
 *
 * ⭐ A FULL QUEUE LOSES NO CLICK AND HOLDS NO BUTTON (2026-12-22). It holds about a
 * second of one device's movement at its fastest (a message each 4 ms), so only an
 * app that stalls that long fills it. Until this, a message that found it full was
 * joined to its own bridge's newest, its buttons replacing that one's: a press and its
 * release both arriving in the stall came out as no click at all. And a bridge with no
 * message of its own in a queue full of another's lost its message, a release
 * included: its button stayed down until that device next moved.
 *
 * Now room is made instead, out of movement: the oldest message that changes no
 * button is joined to its own bridge's next one, which is exact for that bridge (the
 * movement of both is made with the same buttons held, then the later one's buttons
 * are set). A message that changes a button (`edge`) is never joined to anything: a
 * press joined to the movement after it would be made after that movement, and a drag
 * would come out as a click at its end. So what a long stall thins out is movement,
 * and every press and release comes out in order.
 * ⓘ Between two devices moving at once, a joined movement is made a little later than
 * it was. Nothing notices: the cursor ends where both lead.
 * ⓘ Only a queue of nothing but button changes finds no room (128 clicks within one
 * stall). Then the old rule is the last resort, since it at least ends with the right
 * buttons held: joined to its own bridge's newest, or counted as dropped. */

#ifndef HOST_POINTER_QUEUE_H
#define HOST_POINTER_QUEUE_H

#include <stdbool.h>
#include <string.h>

#define HPQ_SIZE 256
/* The bridges whose buttons are followed at once: more than can hold a button
 * (host_pointer.c's BRIDGES) and the control port's own key. */
#define HPQ_KEYS 16

typedef struct {
    const void *key;
    int dx, dy;
    unsigned buttons;
    int wheel;
    bool edge;   /* its buttons are not those of its bridge's message before it */
} hpq_message_t;

typedef struct {
    hpq_message_t at[HPQ_SIZE];
    unsigned head, count;
    /* Each bridge's buttons as last put in, which is what says a message changes one. */
    struct {
        const void *key;
        unsigned buttons;
    } last[HPQ_KEYS];
    unsigned long joined, dropped;
} hpq_t;

static inline int hpq_clamp(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline hpq_message_t *hpq_at(hpq_t *q, unsigned i) {
    return &q->at[(q->head + i) % HPQ_SIZE];
}

static inline void hpq_join(hpq_message_t *into, const hpq_message_t *from) {
    into->dx = hpq_clamp(into->dx + from->dx, -32768, 32767);
    into->dy = hpq_clamp(into->dy + from->dy, -32768, 32767);
    into->wheel = hpq_clamp(into->wheel + from->wheel, -128, 127);
}

/* Does this message change a button of its bridge's? Noted as the bridge's buttons
 * from here on. A bridge that holds nothing needs no note, so its place is free for
 * another; with every place taken by a bridge holding one, the answer is yes, which
 * only keeps the message from being joined. */
static inline bool hpq_is_edge(hpq_t *q, const void *key, unsigned buttons) {
    int spare = -1;
    for (int i = 0; i < HPQ_KEYS; ++i) {
        if (q->last[i].key == key) {
            const bool edge = q->last[i].buttons != buttons;
            q->last[i].buttons = buttons;
            return edge;
        }
        if (spare < 0 && q->last[i].buttons == 0) {
            spare = i;
        }
    }
    if (spare >= 0) {
        q->last[spare].key = key;
        q->last[spare].buttons = buttons;
        return buttons != 0;
    }
    return true;
}

/* Room for one more in a full queue: the oldest message that changes no button, joined
 * to its own bridge's next. False when there is none. */
static inline bool hpq_make_room(hpq_t *q) {
    for (unsigned a = 0; a + 1 < q->count; ++a) {
        hpq_message_t *older = hpq_at(q, a);
        if (older->edge) {
            continue;
        }
        for (unsigned b = a + 1; b < q->count; ++b) {
            hpq_message_t *next = hpq_at(q, b);
            if (next->key != older->key) {
                continue;
            }
            hpq_join(next, older);
            for (unsigned i = a; i + 1 < q->count; ++i) {
                *hpq_at(q, i) = *hpq_at(q, i + 1);
            }
            --q->count;
            ++q->joined;
            return true;
        }
    }
    return false;
}

/* One message in, after the others. False only when it was dropped. */
static inline bool hpq_push(hpq_t *q, const void *key, int dx, int dy, unsigned buttons, int wheel) {
    const hpq_message_t message = {key, dx, dy, buttons, wheel, hpq_is_edge(q, key, buttons)};
    if (q->count >= HPQ_SIZE && !hpq_make_room(q)) {
        /* The last resort: see the top of this file. */
        for (unsigned i = q->count; i-- > 0;) {
            hpq_message_t *own = hpq_at(q, i);
            if (own->key == key) {
                hpq_join(own, &message);
                own->buttons = buttons;
                ++q->joined;
                return true;
            }
        }
        ++q->dropped;
        return false;
    }
    *hpq_at(q, q->count) = message;
    ++q->count;
    return true;
}

/* Every message out, oldest first, into `out` (room for HPQ_SIZE). How many. */
static inline unsigned hpq_drain(hpq_t *q, hpq_message_t *out) {
    unsigned n = 0;
    while (q->count > 0) {
        out[n++] = q->at[q->head];
        q->head = (q->head + 1) % HPQ_SIZE;
        --q->count;
    }
    return n;
}

#endif
