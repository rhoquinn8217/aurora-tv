/* The queue of a bridged device's mouse messages (src/app/input/host_pointer_queue.h),
 * tried by itself: what comes out of a queue that a stalled app let fill. No hardware,
 * no television, no stream: tests/ctmbridge/run-tests.sh compiles it with ordinary cc.
 *
 * What it is for: a quick click made while the app stalled came out as no click at
 * all, and with two devices a release could be held until its device next moved
 * (checks 2, 3, 5, 6 and 7 fail on the queue as it was). */
#include <stdio.h>
#include <stdlib.h>
#include "../../src/app/input/host_pointer_queue.h"

static int fails = 0, checks = 0;
#define CHECK(what, cond) do { ++checks; if (!(cond)) { ++fails; printf("FAIL  %s\n", what); } else { printf("ok    %s\n", what); } } while (0)

static hpq_t q;
static hpq_message_t out[HPQ_SIZE];
static const char A = 'a', B = 'b', C = 'c';

/* What handing the messages on does, as host_pointer.c's hand_on: the movement, then
 * the buttons. Per key: presses, releases, the movement made with a button held, the
 * cursor's place at each press, in order. */
typedef struct { unsigned held; int presses, releases; long moved_held, moved_all; long press_at[64]; } seen_t;
static long cursor;
static void replay(unsigned n, const void *key, seen_t *s) {
    for (unsigned i = 0; i < n; ++i) {
        if (out[i].key == key) {
            if (s->held) s->moved_held += out[i].dx;
            s->moved_all += out[i].dx;
        }
        cursor += out[i].dx;
        if (out[i].key != key) continue;
        if ((out[i].buttons & 1u) && !(s->held & 1u)) { if (s->presses < 64) s->press_at[s->presses] = cursor; ++s->presses; }
        if (!(out[i].buttons & 1u) && (s->held & 1u)) ++s->releases;
        s->held = out[i].buttons;
    }
}
static void fresh(void) { memset(&q, 0, sizeof q); cursor = 0; }

int main(void) {
    unsigned n;
    seen_t a, b;

    /* 1. Not full: out as it went in. */
    fresh();
    for (int i = 0; i < 100; ++i) hpq_push(&q, &A, i, -i, (unsigned) (i == 50), i == 7);
    n = hpq_drain(&q, out);
    int same = n == 100;
    for (int i = 0; same && i < 100; ++i) same = out[i].dx == i && out[i].dy == -i && out[i].buttons == (unsigned) (i == 50) && out[i].wheel == (i == 7);
    CHECK("1 not full: 100 in, the same 100 out, in order", same && q.joined == 0 && q.dropped == 0);

    /* 2. A quick click in a long stall: 400 moves, press, release, 400 moves. */
    fresh();
    for (int i = 0; i < 400; ++i) hpq_push(&q, &A, 1, 0, 0, 0);
    hpq_push(&q, &A, 0, 0, 1, 0);
    hpq_push(&q, &A, 0, 0, 0, 0);
    for (int i = 0; i < 400; ++i) hpq_push(&q, &A, 1, 0, 0, 0);
    n = hpq_drain(&q, out);
    memset(&a, 0, sizeof a); replay(n, &A, &a);
    CHECK("2 a click in a stall: one press and one release come out", a.presses == 1 && a.releases == 1);
    CHECK("2 ... the press lands where the movement before it led (400)", a.press_at[0] == 400);
    CHECK("2 ... no movement is lost (800) and nothing is dropped", a.moved_all == 800 && q.dropped == 0 && n <= HPQ_SIZE);

    /* 3. Two devices: A fills the queue, then B clicks without moving. */
    fresh();
    for (int i = 0; i < 300; ++i) hpq_push(&q, &A, 2, 0, 0, 0);
    int in1 = hpq_push(&q, &B, 0, 0, 1, 0);
    for (int i = 0; i < 300; ++i) hpq_push(&q, &A, 2, 0, 0, 0);
    int in2 = hpq_push(&q, &B, 0, 0, 0, 0);
    for (int i = 0; i < 300; ++i) hpq_push(&q, &A, 2, 0, 0, 0);
    n = hpq_drain(&q, out);
    memset(&b, 0, sizeof b); replay(n, &B, &b);
    CHECK("3 another device's press and release get in a full queue", in1 && in2 && q.dropped == 0);
    CHECK("3 ... and come out, press then release, nothing held after", b.presses == 1 && b.releases == 1 && b.held == 0);
    cursor = 0; memset(&a, 0, sizeof a); replay(n, &A, &a);
    CHECK("3 ... with all of the first device's movement (1800)", a.moved_all == 1800);

    /* 4. A drag through a stall: press, 600 moves with the button held, release. */
    fresh();
    for (int i = 0; i < 50; ++i) hpq_push(&q, &A, 1, 0, 0, 0);
    hpq_push(&q, &A, 0, 0, 1, 0);
    for (int i = 0; i < 600; ++i) hpq_push(&q, &A, 1, 0, 1, 0);
    hpq_push(&q, &A, 0, 0, 0, 0);
    n = hpq_drain(&q, out);
    memset(&a, 0, sizeof a); replay(n, &A, &a);
    CHECK("4 a drag in a stall: the press is where it was made (50)", a.presses == 1 && a.press_at[0] == 50);
    CHECK("4 ... and all 600 of its movement is made with the button held", a.moved_held == 600 && a.releases == 1 && a.held == 0);

    /* 5. A press with movement in the same message, then held movement (the first message of a drag). */
    fresh();
    for (int i = 0; i < 300; ++i) hpq_push(&q, &A, 1, 0, 0, 0);
    hpq_push(&q, &A, 5, 0, 1, 0);
    for (int i = 0; i < 300; ++i) hpq_push(&q, &A, 1, 0, 1, 0);
    n = hpq_drain(&q, out);
    memset(&a, 0, sizeof a); replay(n, &A, &a);
    CHECK("5 a press that moves: made after its own movement only (305), then 300 held", a.press_at[0] == 305 && a.moved_held == 300);

    /* 6. A bridge that ends in a full queue: its last message, nothing held. */
    fresh();
    hpq_push(&q, &B, 0, 0, 1, 0);
    for (int i = 0; i < 700; ++i) hpq_push(&q, &A, 1, 0, 0, 0);
    int in3 = hpq_push(&q, &B, 0, 0, 0, 0);
    n = hpq_drain(&q, out);
    memset(&b, 0, sizeof b); replay(n, &B, &b);
    CHECK("6 a bridge's last message, nothing held, gets in and comes out", in3 && b.presses == 1 && b.releases == 1 && b.held == 0);

    /* 7. Three devices, each clicking twice between the others' movement. */
    fresh();
    for (int round = 0; round < 2; ++round) {
        for (int i = 0; i < 200; ++i) { hpq_push(&q, &A, 1, 0, 0, 0); hpq_push(&q, &B, 1, 0, 0, 0); }
        hpq_push(&q, &C, 0, 0, 1, 0);
        hpq_push(&q, &A, 0, 0, 1, 0);
        hpq_push(&q, &C, 0, 0, 0, 0);
        hpq_push(&q, &A, 0, 0, 0, 0);
    }
    n = hpq_drain(&q, out);
    seen_t c; memset(&a, 0, sizeof a); memset(&c, 0, sizeof c);
    replay(n, &A, &a); cursor = 0; replay(n, &C, &c);
    CHECK("7 three devices: every click of two of them comes out (2 and 2)", a.presses == 2 && a.releases == 2 && c.presses == 2 && c.releases == 2 && q.dropped == 0);

    /* 8. Nothing but button changes, more than the queue holds: the last resort ends with the right buttons. */
    fresh();
    for (int i = 0; i < 601; ++i) hpq_push(&q, &A, 0, 0, (unsigned) (i & 1) ^ 1u, 0);   /* ends held (i = 600: 1) */
    n = hpq_drain(&q, out);
    memset(&a, 0, sizeof a); replay(n, &A, &a);
    CHECK("8 only button changes, 601 of them: ends with the last buttons (held), nothing dropped", a.held == 1 && q.dropped == 0 && n == HPQ_SIZE);

    /* 9. The wheel through a stall: its steps add up. */
    fresh();
    for (int i = 0; i < 500; ++i) hpq_push(&q, &A, 0, 0, 0, i % 50 == 0);
    n = hpq_drain(&q, out);
    int wheel = 0; for (unsigned i = 0; i < n; ++i) wheel += out[i].wheel;
    CHECK("9 the wheel's steps in a stall add up (10)", wheel == 10);

    /* 10. Seventeen bridges at once, each holding a button: the one past the notes still gets through. */
    fresh();
    static const char keys[17];
    for (int k = 0; k < 17; ++k) hpq_push(&q, &keys[k], 0, 0, 1, 0);
    for (int k = 0; k < 17; ++k) hpq_push(&q, &keys[k], 0, 0, 0, 0);
    n = hpq_drain(&q, out);
    int downs = 0, ups = 0; for (unsigned i = 0; i < n; ++i) { downs += out[i].buttons == 1; ups += out[i].buttons == 0; }
    CHECK("10 seventeen bridges press and release: all 34 messages out", n == 34 && downs == 17 && ups == 17);

    printf("%d check(s), %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
