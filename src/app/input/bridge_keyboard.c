/* A bridged keyboard is the bridge's. The why is in the header. */

#include "bridge_keyboard.h"

#include <stdio.h>

#if defined(TARGET_WEBOS)

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <SDL.h>

#include "app.h"            /* global */
#include "logging.h"
#include "ctm_bridge_glue.h"
#include "ctm_bridge_gesture.h"
#include "tv_cursor.h"
#include "webos_popup.h"
#include "platform/webos/keyboard_evdev.h"
#include "ui/common/pad_hint.h"
#include "ui/streaming/cursor_align.h"
#include "stream/session.h"
#include "stream/session_priv.h"
#include "stream/input/session_input.h"
#include "stream/input/vk.h"
#include "util/bus.h"
#include "util/user_event.h"

/* How long after the last bridge or release the TV's grab looks again. Long
 * enough for every part of one device to be plugged or let go (they follow each
 * other about 130 ms apart), short enough that nobody waits for a keyboard. */
#define LOOK_AGAIN_MS 600u
/* How often a look-again waiting on a release asks again, and the longest it
 * waits for one before looking anyway. */
#define RELEASE_POLL_MS 200u
#define RELEASE_WAIT_MAX_MS 10000u

/* When the look-again is due, in SDL ticks. 0: nothing is due. */
static Uint32 s_look_again_at = 0;
static Uint32 s_look_waiting_since = 0;   /* 0 while not waiting on a release */

/* The overlay is open: the reader gives it the keys it understands and sends
 * the host nothing. ⓘ Written by the app's loop, read by the reader thread; a
 * key that crosses the change either way is harmless. */
static volatile bool s_overlay_open = false;

/* A shortcut the reader thread found, waiting for the app's loop to act on it:
 * ending a stream and opening the overlay both belong to that loop. ⓘ One
 * slot is enough, since the loop comes round every millisecond. */
enum {
    SHORTCUT_NONE = 0,
    SHORTCUT_OVERLAY,   /* Ctrl+Alt+Shift+S, Moonlight's stats shortcut: here it opens the overlay */
    SHORTCUT_QUIT,      /* Ctrl+Alt+Shift+Q, Moonlight's: ends the stream */
    SHORTCUT_MOUSE,     /* Ctrl+Alt+Shift+M, Moonlight's mouse mode: the TV cursor on or off */
    SHORTCUT_ALIGN,     /* Ctrl+Alt+Shift+A: the bar that aligns the TV cursor */
    SHORTCUT_HOST_CURSOR, /* a BRIDGED keyboard's Ctrl+Alt+Shift+N, for the host: see send_host_shortcut */
    SHORTCUT_LOOK,      /* Ctrl+Alt+Shift+C, Moonlight's "show the mouse": the sharp TV cursor or the regular one
                         * (a test build's alone: input/tv_cursor.h) */
};
static SDL_atomic_t s_shortcut;
/* 1 when the shortcut waiting came from a bridged keyboard, by the bridge core
 * (bridge_keyboard_bridged_shortcut), for the record. */
static SDL_atomic_t s_shortcut_bridged;

/* The keys the interface understands from a keyboard (read_keyboard() in
 * lvgl/input/lv_drv_sdl_key.c), as the grab's reader names them and as SDL
 * does. These are the ones the reader feeds the overlay itself. */
typedef struct {
    short vk;
    SDL_Keycode sym;
    SDL_Scancode scancode;
    unsigned short code;    /* the kernel's number for the key: linux/input-event-codes.h */
} nav_key_t;

static const nav_key_t k_nav[] = {
        {VK_UP,     SDLK_UP,        SDL_SCANCODE_UP,        103},
        {VK_DOWN,   SDLK_DOWN,      SDL_SCANCODE_DOWN,      108},
        {VK_LEFT,   SDLK_LEFT,      SDL_SCANCODE_LEFT,      105},
        {VK_RIGHT,  SDLK_RIGHT,     SDL_SCANCODE_RIGHT,     106},
        {VK_RETURN, SDLK_RETURN,    SDL_SCANCODE_RETURN,    28},
        {VK_ESCAPE, SDLK_ESCAPE,    SDL_SCANCODE_ESCAPE,    1},
        {VK_TAB,    SDLK_TAB,       SDL_SCANCODE_TAB,       15},
        {VK_BACK,   SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE, 14},
        {VK_DELETE, SDLK_DELETE,    SDL_SCANCODE_DELETE,    111},
        {VK_HOME,   SDLK_HOME,      SDL_SCANCODE_HOME,      102},
        {VK_END,    SDLK_END,       SDL_SCANCODE_END,       107},
};
#define NAV_KEYS ((int) (sizeof(k_nav) / sizeof(k_nav[0])))
#define NAV_CODE_KP_ENTER 96    /* the keypad's Enter is the same key to the interface */

/* What marks a key event as one the reader fed, in SDL's window field: no
 * window has this number, and nothing in the app reads the field. ⓘ The
 * second marks a key read from a BRIDGED keyboard's own nodes, the one source
 * webOS can also deliver; see bridge_keyboard_sdl_key. */
#define FED_WINDOW_ID 0x6b626466u
#define FED_BRIDGED_WINDOW_ID 0x6b626467u
/* ⓘ The next number marks the key a hint's click presses: PAD_HINT_WINDOW_ID. */

/* How long a key taken from one source waits for the same key from the other
 * before it is forgotten. ⓘ Long, and counted rather than timed: the app's loop
 * can stall for a second on the very key press that asked for a bridge, and a
 * copy that turned up after a short window was taken as a second press
 * (build 454 on the C3: one Enter bridged a pad and released it again). */
#define TWIN_MS 2000u
#define TWINS_MAX 4

/* The keys whose press was fed, so their release is too, and whether the
 * overlay was open at the last key the reader saw. ⓘ The reader thread's, and
 * the app's loop's only while there is no reader (let_go, and between streams). */
static bool s_fed_down[NAV_KEYS];
static bool s_reader_in_overlay = false;

/* A bridged keyboard's own input nodes, opened by the app's loop while the
 * overlay is up and read there without being taken, and the keys of theirs
 * that are down. App's loop only. */
#define BRIDGED_NODES_MAX 8
#define BRIDGED_NODE_NUMBERS 64
static int s_bridged_fds[BRIDGED_NODES_MAX];
static int s_bridged_n = 0;
static bool s_bridged_down[NAV_KEYS];

/* ⭐ WHILE THE ALIGN BAR IS UP, A BRIDGED KEYBOARD IS THE APP'S ALONE
 * (rhoquinn8217, 2026-10-11: "align is unusable because the cursor disappears
 * whenever I click an arrow key. I want the cursor to persist during the
 * alignment adjustment"). The bridge core lets a bridged keyboard go while the
 * interface has the input, so the app can read it here, and webOS reads it as
 * well: it handed the bar each arrow a second time, and webOS hides its
 * pointer at every key it reads, as it does for the remote's arrows. The
 * overlay does not mind that; the bar does, as the pointer is what it is for.
 * So while the bar is up the nodes read here are taken (EVIOCGRAB), and webOS
 * hears none of their keys. ⓘ A keyboard the TV holds needs nothing: the TV's
 * own grab keeps webOS out already.
 * ⛔ Let go before the core takes them back: a node the app still holds
 * refuses the core's grab, and the core does not ask twice, so the keyboard
 * would reach the TV and the PC both. The bar lets go as it closes, before its
 * hold ends (ui/streaming/cursor_align.c). */
static bool s_take_bridged = false;
static bool s_bridged_taken[BRIDGED_NODES_MAX];

/* The kernel's input event as it is laid out for a program, and its type for a
 * key. ⓘ Written out rather than taken from linux/input.h: that header's KEY_
 * and BTN_ names have no business meeting the rest of what this file includes. */
struct evdev_event {
    unsigned long sec;
    unsigned long usec;
    unsigned short type;
    unsigned short code;
    int value;
};
#define EVDEV_TYPE_KEY 1
#define EVDEV_VALUE_REPEAT 2
/* Two questions for a node, asked of the kernel: its name, and which keys it
 * can send. ⓘ Written out for the same reason: they are linux/input.h's
 * EVIOCGNAME and EVIOCGBIT(EV_KEY). */
#define EVDEV_GET_NAME(len) _IOC(_IOC_READ, 'E', 0x06, len)
#define EVDEV_GET_KEYS(len) _IOC(_IOC_READ, 'E', 0x20 + EVDEV_TYPE_KEY, len)
/* linux/input.h's EVIOCGPHYS: where the device is attached, empty for one that
 * software made. */
#define EVDEV_GET_PHYS(len) _IOC(_IOC_READ, 'E', 0x07, len)
/* linux/input.h's EVIOCGRAB: take a node, or let it go. */
#define EVDEV_GRAB _IOW('E', 0x90, int)
#define NAV_CODE_MAX 111    /* the highest of the numbers in k_nav */
/* Left Ctrl (29) and A (30) in the lowest word of a device's key list: what the
 * grab's own test asks of a keyboard first (is_usb_keyboard in
 * platform/webos/keyboard_evdev.c). */
#define KEYBOARD_LOW_KEYS 0x60000000ull

/* Keys taken from one source and not yet matched by their twin from the other:
 * how many, and when the last was taken. By source (fed, webOS), by press or
 * release, by key. App's loop only. */
static int s_owed[2][2][NAV_KEYS];
static Uint32 s_owed_at[2][2][NAV_KEYS];

/* Counts for the control port and the log. The first two are the reader
 * thread's; the rest belong to the app's loop. */
static SDL_atomic_t s_evdev_keys;
static SDL_atomic_t s_fed;
static int s_sdl_keys = 0;
static int s_sdl_nav = 0;
static int s_echoes = 0;
static int s_open_fed = 0, s_open_nav = 0, s_open_echoes = 0;
/* What the SDL count is made of, for a count that climbs with nobody typing (the B4
 * under SDL 3, 2026-12-16: 40 a second, none of it sent to the host): how many were a
 * held key's repeats, and the last one's scancode, key, press or release, and window.
 * App's loop only. */
static int s_sdl_repeats = 0;
static int s_sdl_last_scancode = -1;
static int s_sdl_last_sym = 0;
static bool s_sdl_last_up = false;
static Uint32 s_sdl_last_window = 0;

/* How often the input devices are looked at for one arriving or going. */
#define NODES_POLL_MS 500u
static Uint32 s_nodes_poll_at = 0;
static Uint32 s_nodes_hash = 0;
static Uint32 s_keyboards_hash = 0;
static bool s_nodes_known = false;

/* The record a person can read on any set: logs/tv-keyboard.log, beside the
 * bridge core's own logs and stamped with the same clock. ⓘ commons_log goes
 * to PmLog, which a C1 or a C3 does not let the developer account read.
 * ⓘ The core builds the path in a buffer of each thread's own (log_path.inl). */
#define KEYBOARD_LOG "tv-keyboard.log"
#define KEYBOARD_LOG_MAX_BYTES (128L * 1024L)
FILE *ctm_log_open(const char *name, const char *mode);

static void keyboard_log(const char *fmt, ...) {
    FILE *f = ctm_log_open(KEYBOARD_LOG, "a");
    if (f == NULL) {
        return;
    }
    /* Started again rather than left to grow: it is a few lines a stream. */
    if (fseek(f, 0, SEEK_END) == 0 && ftell(f) > KEYBOARD_LOG_MAX_BYTES) {
        fclose(f);
        f = ctm_log_open(KEYBOARD_LOG, "w");
        if (f == NULL) {
            return;
        }
    }
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    fprintf(f, "%lld.%03ld ", (long long) ts.tv_sec, ts.tv_nsec / 1000000L);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static stream_input_t *live_input(void) {
    if (global == NULL || global->session == NULL) {
        return NULL;
    }
    return session_get_input(global->session);
}

static int nav_slot_for_vk(short vk) {
    for (int i = 0; i < NAV_KEYS; i++) {
        if (k_nav[i].vk == vk) {
            return i;
        }
    }
    return -1;
}

static int nav_slot_for_sym(SDL_Keycode sym) {
    if (sym == SDLK_KP_ENTER || sym == SDLK_RETURN2) {
        sym = SDLK_RETURN;
    }
    for (int i = 0; i < NAV_KEYS; i++) {
        if (k_nav[i].sym == sym) {
            return i;
        }
    }
    return -1;
}

bool bridge_keyboard_node_is_bridged(const char *event_path) {
    /* ⛔ Not before the bridge is running: nothing can be bridged outside a
     * stream, so there is nothing to look for. */
    if (event_path == NULL || !ctm_bridge_active()) {
        return false;
    }
    if (!ctm_bridge_gesture_event_is_bridged(event_path)) {
        return false;
    }
    keyboard_log("the TV's grab leaves %s to the bridge", event_path);
    return true;
}

/* ⭐⭐ webOS'S OWN DEVICES ARE webOS'S (2026-10-21).
 *
 * The grab takes anything with letters and a Ctrl key, and keeps the Magic
 * Remote's devices out by name (name_denied, upstream's). On the C1 it still
 * took three devices webOS makes for itself and feeds keys through: CHECK
 * INPUT, IoT keypad and Bluetooth-audio-source, all virtual, two of them
 * calling themselves USB. Held for a whole stream, nothing webOS sends through
 * them arrives.
 * ⛔⛔ AND WHILE THEY WERE HELD, webOS NEVER SET UP A MOUSE PLUGGED IN DURING
 * A STREAM: dead from the first second, through the end of the stream and an
 * app restart, until it was plugged in again with no stream running
 * (rhoquinn8217, 2026-10-20, a Razer Orochi V2: 0 of 13 replugs over three
 * tests). Not the bridge core, the stream's priority boost, or the grab of the
 * new device's own keyboard parts: each was ruled out with these three still
 * held. Leaving them to webOS, 5 of 5 (2026-10-21, C1).
 * ⓘ Known by what every keyboard a person connects has and these lack: a
 * physical path. A USB keyboard's is its port, a Bluetooth one's its adapter's
 * address, and the lab's virtual keyboard sets one too. */
static bool node_has_physical_path(int fd) {
    char phys[64] = "";
    return ioctl(fd, EVDEV_GET_PHYS(sizeof phys - 1), phys) >= 0 && phys[0] != '\0';
}

bool bridge_keyboard_node_is_webos_own(int fd, const char *event_path) {
    if (node_has_physical_path(fd)) {
        return false;
    }
    char name[64] = "";
    if (ioctl(fd, EVDEV_GET_NAME(sizeof name - 1), name) < 0) {
        name[0] = '\0';
    }
    keyboard_log("the TV's grab leaves %s (%s) to webOS: one of its own, with no physical path",
                 event_path != NULL ? event_path : "?", name[0] != '\0' ? name : "no name");
    return true;
}

void bridge_keyboard_took(const char *event_path, const char *name) {
    keyboard_log("the TV's grab holds %s (%s)", event_path != NULL ? event_path : "?",
                 name != NULL && name[0] != '\0' ? name : "no name");
}

void bridge_keyboard_changed(void) {
    s_look_again_at = SDL_GetTicks() + LOOK_AGAIN_MS;
    if (s_look_again_at == 0) {
        s_look_again_at = 1;
    }
}

static void feed_overlay(int slot, bool down, char modifiers);
static void feed_overlay_from(int slot, bool down, char modifiers, bool bridged);

/* The grab lets go of every keyboard, and the host lets go of every key.
 *
 * ⛔ THE TWO GO TOGETHER. Until the grab has looked again nobody reads the
 * keyboards it held, so a key released in that time would never come up on the
 * host, and the host repeats a held key by itself. Whatever the host holds
 * comes up here instead; a key still down afterwards is simply pressed again.
 * ⓘ Joins the TV's reader thread, which wakes at least every 200 ms, so the
 * list of keys the host holds is this thread's to touch. With nothing grabbed
 * it returns at once, so several parts of one device cost this once. */
static void let_go(stream_input_t *input) {
    if (input->keyboard_evdev == NULL) {
        return;
    }
    session_input_set_keyboard_grab(input, false);
    stream_input_flush_pressed_keys(input);
    /* The interface as well: a key the reader had given it would never come
     * up there either, and it repeats a held arrow by itself. */
    for (int slot = 0; slot < NAV_KEYS; slot++) {
        if (s_fed_down[slot]) {
            s_fed_down[slot] = false;
            feed_overlay(slot, false, 0);
        }
    }
}

void bridge_keyboard_before_plug(void) {
    stream_input_t *input = live_input();
    if (input == NULL) {
        return;
    }
    let_go(input);
    bridge_keyboard_changed();
}

/* Reader thread: one key for the overlay, as an SDL key event of the kind
 * webOS would have sent. ⓘ `bridged` when it was read from a bridged
 * keyboard's own nodes. */
static void feed_overlay_from(int slot, bool down, char modifiers, bool bridged) {
    SDL_Event event;
    SDL_zero(event);
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.windowID = bridged ? FED_BRIDGED_WINDOW_ID : FED_WINDOW_ID;
    event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.key.keysym.scancode = k_nav[slot].scancode;
    event.key.keysym.sym = k_nav[slot].sym;
    event.key.keysym.mod = (modifiers & MODIFIER_SHIFT) ? KMOD_LSHIFT : KMOD_NONE;
    if (down) {
        /* A keyboard's key, arrows and Enter too: the hints show its keys
         * (ui/common/pad_hint.h). */
        pad_hint_keyboard_used();
    }
    SDL_PushEvent(&event);
    SDL_AtomicAdd(&s_fed, 1);
}

static void feed_overlay(int slot, bool down, char modifiers) {
    feed_overlay_from(slot, down, modifiers, false);
}

static int nav_slot_for_code(unsigned short code) {
    if (code == NAV_CODE_KP_ENTER) {
        code = 28;
    }
    for (int i = 0; i < NAV_KEYS; i++) {
        if (k_nav[i].code == code) {
            return i;
        }
    }
    return -1;
}

/* ⭐ A BRIDGED KEYBOARD WORKS THE OVERLAY TOO (rhoquinn8217, 2026-10-01: "If a
 * bridged keyboard enters the overlay, results in no control and I have to
 * rely on a different input"). The bridge core holds such a keyboard for the
 * stream and lets it go while the overlay is open, sending the host nothing;
 * it left webOS to hand the keys to the app, which a C3 did not do. So while
 * the overlay is open the app's loop opens the keyboard's own input nodes and
 * reads them, WITHOUT taking them. ⓘ Nothing can reach the host this way:
 * the nodes are closed again as the overlay closes, and while the core holds
 * them a reader that has not taken them hears nothing anyway. */
static void close_bridged_nodes(void) {
    /* The interface must not be left holding a key the core is about to take
     * back unseen. */
    for (int slot = 0; slot < NAV_KEYS; slot++) {
        if (s_bridged_down[slot]) {
            s_bridged_down[slot] = false;
            feed_overlay(slot, false, 0);
        }
    }
    for (int i = 0; i < s_bridged_n; i++) {
        close(s_bridged_fds[i]);   /* ⓘ which lets go of one the bar took */
        s_bridged_taken[i] = false;
    }
    s_bridged_n = 0;
}

/* Can this node send any key the interface reads? ⓘ A bridged controller has
 * input nodes too (a DualSense has three) and none of them can. Read here
 * they would only take the places a keyboard needs: build 456 on the C3 opened
 * a DualSense's three beside the keyboard's four, and there are eight. */
static bool node_has_nav_key(int fd) {
    const unsigned word_bits = 8u * (unsigned) sizeof(unsigned long);
    unsigned long keys[NAV_CODE_MAX / (8 * sizeof(unsigned long)) + 1];
    memset(keys, 0, sizeof(keys));
    if (ioctl(fd, EVDEV_GET_KEYS(sizeof(keys)), keys) < 0) {
        return true;   /* it cannot be asked: read it, as before */
    }
    for (int i = 0; i <= NAV_KEYS; i++) {
        const unsigned code = i < NAV_KEYS ? k_nav[i].code : NAV_CODE_KP_ENTER;
        if ((keys[code / word_bits] & (1ul << (code % word_bits))) != 0) {
            return true;
        }
    }
    return false;
}

static void open_bridged_nodes(void) {
    close_bridged_nodes();
    if (!ctm_bridge_active()) {
        return;
    }
    for (int number = 0; number < BRIDGED_NODE_NUMBERS && s_bridged_n < BRIDGED_NODES_MAX; number++) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/input/event%d", number);
        if (!ctm_bridge_gesture_event_is_bridged(path)) {
            continue;
        }
        const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        if (!node_has_nav_key(fd)) {
            close(fd);
            continue;
        }
        char name[96] = "";
        (void) ioctl(fd, EVDEV_GET_NAME(sizeof(name) - 1), name);
        s_bridged_taken[s_bridged_n] = false;
        s_bridged_fds[s_bridged_n++] = fd;
        keyboard_log("the overlay reads %s (%s) itself: it is bridged", path, name[0] != '\0' ? name : "no name");
    }
}

static void read_bridged_nodes(void) {
    for (int i = 0; i < s_bridged_n; i++) {
        /* ⓘ A bounded burst, so a node with a great deal to say cannot hold
         * the app's loop. */
        for (int burst = 0; burst < 64; burst++) {
            struct evdev_event ev;
            const ssize_t got = read(s_bridged_fds[i], &ev, sizeof(ev));
            if (got != (ssize_t) sizeof(ev)) {
                if (got < 0 && errno == ENODEV) {
                    /* The device went: its place is taken by the last one. */
                    close(s_bridged_fds[i]);
                    s_bridged_fds[i] = s_bridged_fds[--s_bridged_n];
                    s_bridged_taken[i] = s_bridged_taken[s_bridged_n];
                    i--;
                }
                break;
            }
            if (ev.type != EVDEV_TYPE_KEY || ev.value == EVDEV_VALUE_REPEAT) {
                continue;
            }
            const int slot = nav_slot_for_code(ev.code);
            const bool down = ev.value != 0;
            if (slot < 0 || down == s_bridged_down[slot]) {
                continue;
            }
            /* ⭐ Not to the overlay behind a webOS pop-up: webOS reads this
             * keyboard itself while the core has let it go, and answers with
             * it. Unless the align bar holds it: then the key is the remote's
             * (input/webos_popup.h). */
            if (down && webos_popup_up()) {
                if (s_bridged_taken[i]) {
                    (void) webos_popup_take_key(k_nav[slot].vk, true);
                }
                continue;
            }
            s_bridged_down[slot] = down;
            feed_overlay_from(slot, down, 0, true);
        }
    }
}

/* While the align bar wants them: each node read here taken, once the core
 * has let it go (until then the kernel refuses, and the next pass asks again). */
static void take_bridged_nodes(void) {
    for (int i = 0; i < s_bridged_n; i++) {
        if (s_bridged_taken[i]) {
            continue;
        }
        if (ioctl(s_bridged_fds[i], EVDEV_GRAB, 1) == 0) {
            s_bridged_taken[i] = true;
            char name[96] = "";
            (void) ioctl(s_bridged_fds[i], EVDEV_GET_NAME(sizeof(name) - 1), name);
            keyboard_log("the align bar takes a bridged keyboard's node (%s): webOS hears none of its keys",
                         name[0] != '\0' ? name : "no name");
        }
    }
}

void bridge_keyboard_take_bridged(bool take) {
    s_take_bridged = take;
    if (take) {
        return;
    }
    int let_go_n = 0;
    for (int i = 0; i < s_bridged_n; i++) {
        if (s_bridged_taken[i]) {
            (void) ioctl(s_bridged_fds[i], EVDEV_GRAB, 0);
            s_bridged_taken[i] = false;
            let_go_n++;
        }
    }
    if (let_go_n > 0) {
        keyboard_log("the align bar lets go of %d bridged keyboard node(s), for the core to take back", let_go_n);
    }
}

bool bridge_keyboard_evdev_key(stream_input_t *input, short vk, bool down, char modifiers) {
    SDL_AtomicAdd(&s_evdev_keys, 1);
    /* ⭐ A webOS pop-up has the focus: a key going down is the pop-up's, sent
     * on as the remote's or nowhere, and never to the host or the overlay
     * behind it (input/webos_popup.h). A key let go goes on below, so the
     * host lets go of one it was holding. */
    if (webos_popup_take_key(vk, down)) {
        return true;
    }
    const bool overlay = s_overlay_open;
    if (overlay && !s_reader_in_overlay) {
        /* ⛔ The first key since the overlay opened: whatever the host still
         * holds comes up now. From here the overlay swallows every key, the
         * releases too, so a key that was down as the overlay opened (from a
         * controller or the remote, with a key held) would stay down on the
         * host, which repeats a held key by itself. ⓘ A shortcut does this
         * itself, below; here on this thread for the same reason. */
        stream_input_flush_pressed_keys(input);
    }
    s_reader_in_overlay = overlay;
    const int slot = nav_slot_for_vk(vk);
    if (slot >= 0) {
        if (down && overlay) {
            s_fed_down[slot] = true;
            feed_overlay(slot, true, modifiers);
            return true;
        }
        if (!down && s_fed_down[slot]) {
            /* Its release follows it even when the overlay closed in between
             * (Escape does exactly that), so the interface never keeps a key
             * down. */
            s_fed_down[slot] = false;
            feed_overlay(slot, false, modifiers);
            return true;
        }
    }
    if (overlay) {
        return true;   /* the overlay has the keyboard */
    }
    const char chord = MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_SHIFT;
    if (!down || (modifiers & chord) != chord) {
        return false;
    }
    int shortcut;
    switch (vk) {
        case VK_S:
            shortcut = SHORTCUT_OVERLAY;
            break;
        case VK_Q:
            shortcut = SHORTCUT_QUIT;
            break;
        case VK_M:
            shortcut = SHORTCUT_MOUSE;
            break;
        case VK_A:
            shortcut = SHORTCUT_ALIGN;
            break;
#if defined(AURORA_SHARP_CURSOR)
        case VK_C:
            shortcut = SHORTCUT_LOOK;
            break;
#endif
        default:
            /* ⓘ Moonlight's Z, X and D only write a log line in this app
             * (performPendingSpecialKeyCombo), so they stay the host's. O is
             * a letter like any other again. ⓘ So does N, which the host
             * itself answers: it shows or hides its cursor in the stream.
             * ⓘ And C in a build people download, which has no sharp TV
             * cursor to switch to (input/tv_cursor.h). */
            return false;
    }
    /* The host saw Ctrl, Alt and Shift go down and will not see them come up
     * in time: the overlay takes the keyboard, or the stream ends. ⓘ Here and
     * not on the app's loop, because this thread is the one that keeps the
     * list of keys the host holds. */
    stream_input_flush_pressed_keys(input);
    SDL_AtomicSet(&s_shortcut_bridged, 0);
    SDL_AtomicSet(&s_shortcut, shortcut);
    return true;
}

int bridge_keyboard_sdl_key(const struct SDL_KeyboardEvent *event) {
    /* A hint's click presses its key (ui/common/pad_hint.h): the pointer's, never a
     * keyboard's twin, and never owed one. */
    if (event->windowID == PAD_HINT_WINDOW_ID) {
        return BRIDGE_KEYBOARD_KEY_PASS;
    }
    const bool fromBridged = event->windowID == FED_BRIDGED_WINDOW_ID;
    const bool ours = event->windowID == FED_WINDOW_ID || fromBridged;
    if (!ours) {
        s_sdl_keys++;
        if (event->repeat) {
            s_sdl_repeats++;
        }
        s_sdl_last_scancode = (int) event->keysym.scancode;
        s_sdl_last_sym = (int) event->keysym.sym;
        s_sdl_last_up = event->type == SDL_KEYUP;
        s_sdl_last_window = event->windowID;
    }
    const int slot = nav_slot_for_sym(event->keysym.sym);
    if (slot < 0) {
        return BRIDGE_KEYBOARD_KEY_PASS;
    }
    const int state = event->type == SDL_KEYUP ? 1 : 0;
    const int source = ours ? 0 : 1;
    const int other = 1 - source;
    const Uint32 now = SDL_GetTicks();
    /* Is this the twin of a key already taken from the other source? ⓘ A key
     * the grab fed never is: webOS has no copy of a held keyboard's keys. */
    if ((!ours || fromBridged) && s_owed[other][state][slot] > 0) {
        if (now - s_owed_at[other][state][slot] < TWIN_MS) {
            s_owed[other][state][slot]--;
            s_echoes++;
            return BRIDGE_KEYBOARD_KEY_DROP;
        }
        s_owed[other][state][slot] = 0;   /* too old to be this key again */
    }
    if (ours && !s_overlay_open) {
        /* Fed for an overlay that has closed since. A release still has to
         * reach the interface, or the key stays down in it. */
        return state == 1 ? BRIDGE_KEYBOARD_KEY_RELEASE : BRIDGE_KEYBOARD_KEY_DROP;
    }
    if (!s_overlay_open) {
        /* An ordinary key for the stream: nothing is fed outside the overlay,
         * so nothing is owed for it. */
        return BRIDGE_KEYBOARD_KEY_PASS;
    }
    /* Taken, and its twin from the other source is owed, if that source
     * delivers this keyboard at all.
     * ⭐ AND ONLY WHERE A TWIN CAN EXIST (code review, 2026-10-05). Every key
     * owed one, so the Magic Remote's Down within two seconds of a keyboard's
     * Down was dropped as its copy, and the other way round: up to four
     * presses lost. The one keyboard both sources deliver is a BRIDGED one,
     * read from its own nodes while webOS hands its keys over as well (the C1
     * does; build 458). A keyboard the grab holds stays held while the overlay
     * is open, so webOS has no copy of its keys to send. ➡️ So a fed key owes
     * a twin only when it came from a bridged keyboard's nodes, and a webOS
     * key only while such nodes are being read. */
    const bool twinPossible = ours ? fromBridged : s_bridged_n > 0;
    if (!twinPossible) {
        if (!ours) {
            s_sdl_nav++;
        }
        return BRIDGE_KEYBOARD_KEY_PASS;
    }
    if (s_owed[source][state][slot] > 0 && now - s_owed_at[source][state][slot] >= TWIN_MS) {
        s_owed[source][state][slot] = 0;
    }
    if (s_owed[source][state][slot] < TWINS_MAX) {
        s_owed[source][state][slot]++;
    }
    s_owed_at[source][state][slot] = now;
    if (!ours) {
        s_sdl_nav++;
    }
    return BRIDGE_KEYBOARD_KEY_PASS;
}

void bridge_keyboard_counts(char *buf, size_t len) {
    if (buf == NULL || len == 0) {
        return;
    }
    /* The keys SDL holds down now, by scancode, the first eight. */
    char held[64] = "-";
    int numkeys = 0;
    const Uint8 *state = SDL_GetKeyboardState(&numkeys);
    size_t used = 0;
    int listed = 0;
    for (int code = 0; state != NULL && code < numkeys && listed < 8; code++) {
        if (state[code]) {
            const int wrote = snprintf(held + used, sizeof(held) - used, "%s%d", listed ? "," : "", code);
            if (wrote < 0 || (size_t) wrote >= sizeof(held) - used) {
                break;
            }
            used += (size_t) wrote;
            listed++;
        }
    }
    snprintf(buf, len,
             "evdev_keys=%d fed=%d sdl_keys=%d sdl_nav_in_overlay=%d echoes=%d sdl_repeats=%d "
             "sdl_last=%d/0x%x/%s/w%u sdl_held=%s",
             SDL_AtomicGet(&s_evdev_keys), SDL_AtomicGet(&s_fed), s_sdl_keys, s_sdl_nav, s_echoes, s_sdl_repeats,
             s_sdl_last_scancode, (unsigned) s_sdl_last_sym, s_sdl_last_up ? "up" : "down",
             (unsigned) s_sdl_last_window, held);
}

/* ⭐ A BRIDGED KEYBOARD'S Ctrl+Alt+Shift+N, SENT TO THE HOST AS THE STREAM'S
 * OWN KEYS (rhoquinn8217, 2026-10-11, of hiding the PC's cursor so only the
 * TV's shows: "begin work on hid windows cursor with chord"). Apollo and
 * Sunshine show or hide the PC's cursor in the stream on that shortcut, but
 * only from the stream's keyboard: a bridged keyboard reaches Windows as a USB
 * keyboard and passes them by, and the bridge sends Windows its keys with
 * nothing pressed while the shortcut is held. A keyboard the TV holds needs
 * none of this: its N goes to the host as it is.
 * ⓘ The modifiers as keys of their own, down and up around it, as the host
 * reads its shortcuts off the keys it has seen go down; everything is up
 * again at the end. Not through stream_input_send_key_event, whose list of
 * held keys is the reader thread's alone. */
static void send_host_shortcut(short vk) {
    const char all = MODIFIER_CTRL | MODIFIER_ALT | MODIFIER_SHIFT;
    LiSendKeyboardEvent((short) (0x8000 | VK_LCONTROL), KEY_ACTION_DOWN, MODIFIER_CTRL);
    LiSendKeyboardEvent((short) (0x8000 | VK_LMENU), KEY_ACTION_DOWN, MODIFIER_CTRL | MODIFIER_ALT);
    LiSendKeyboardEvent((short) (0x8000 | VK_LSHIFT), KEY_ACTION_DOWN, all);
    LiSendKeyboardEvent((short) (0x8000 | vk), KEY_ACTION_DOWN, all);
    LiSendKeyboardEvent((short) (0x8000 | vk), KEY_ACTION_UP, all);
    LiSendKeyboardEvent((short) (0x8000 | VK_LSHIFT), KEY_ACTION_UP, MODIFIER_CTRL | MODIFIER_ALT);
    LiSendKeyboardEvent((short) (0x8000 | VK_LMENU), KEY_ACTION_UP, MODIFIER_CTRL);
    LiSendKeyboardEvent((short) (0x8000 | VK_LCONTROL), KEY_ACTION_UP, 0);
}

/* What a shortcut does, the same as on the keyboard path SDL feeds
 * (performPendingSpecialKeyCombo in session_keyboard.c). `bridged`: it came
 * from a bridged keyboard, through the bridge core, for the record. */
static void act_on_shortcut(int shortcut, bool bridged) {
    const char *which = bridged ? "a bridged keyboard" : "a keyboard the TV has";
    /* The hints show a keyboard's keys from the overlay's first frame
     * (ui/common/pad_hint.h). */
    pad_hint_keyboard_used();
    switch (shortcut) {
        case SHORTCUT_OVERLAY:
            commons_log_info("Input", "Keyboard evdev: Ctrl+Alt+Shift+S, opening the overlay");
            keyboard_log("shortcut Ctrl+Alt+Shift+S on %s: opening the overlay", which);
            bus_pushevent(USER_OPEN_OVERLAY, NULL, NULL);
            break;
        case SHORTCUT_QUIT:
            commons_log_info("Input", "Keyboard evdev: Ctrl+Alt+Shift+Q, ending the stream");
            keyboard_log("shortcut Ctrl+Alt+Shift+Q on %s: ending the stream", which);
            /* The overlay's own Disconnect: the host keeps the game running. */
            session_interrupt(global->session, false, STREAMING_INTERRUPT_USER);
            break;
        case SHORTCUT_MOUSE:
            commons_log_info("Input", "Keyboard: Ctrl+Alt+Shift+M, the TV cursor on or off");
            if (tv_cursor_toggle_mode()) {
                keyboard_log("shortcut Ctrl+Alt+Shift+M on %s: the TV cursor %s", which,
                             tv_cursor_mode_on() ? "on" : "off");
            } else if (tv_cursor_mode_switchable()) {
                keyboard_log("shortcut Ctrl+Alt+Shift+M on %s: the TV cursor stays off while a mouse"
                             " is bridged", which);
            } else {
                keyboard_log("shortcut Ctrl+Alt+Shift+M on %s: the TV cursor cannot be"
                             " switched while Use mouse hardware is on", which);
            }
            break;
        case SHORTCUT_ALIGN:
            commons_log_info("Input", "Keyboard: Ctrl+Alt+Shift+A, the bar that aligns the TV cursor");
            keyboard_log("shortcut Ctrl+Alt+Shift+A on %s: the bar that aligns the TV cursor", which);
            cursor_align_request();
            break;
#if defined(AURORA_SHARP_CURSOR)
        case SHORTCUT_LOOK:
            commons_log_info("Input", "Keyboard: Ctrl+Alt+Shift+C, the sharp TV cursor or the regular one");
            if (tv_cursor_toggle_look()) {
                keyboard_log("shortcut Ctrl+Alt+Shift+C on %s: the %s TV cursor", which,
                             tv_cursor_regular() ? "regular" : "sharp");
            } else {
                keyboard_log("shortcut Ctrl+Alt+Shift+C on %s: the TV cursor could not be switched"
                             " (logs/tv-cursor.log says why)", which);
            }
            break;
#endif
        case SHORTCUT_HOST_CURSOR:
            commons_log_info("Input", "Keyboard: a bridged keyboard's Ctrl+Alt+Shift+N, sent to the host");
            keyboard_log("shortcut Ctrl+Alt+Shift+N on %s: sent to the host as the stream's own keys,"
                         " for its cursor", which);
            send_host_shortcut(VK_N);
            break;
        default:
            break;
    }
}

void bridge_keyboard_bridged_shortcut(char letter) {
    int shortcut;
    switch (letter) {
        case 'A':
            shortcut = SHORTCUT_ALIGN;
            break;
        case 'M':
            shortcut = SHORTCUT_MOUSE;
            break;
        case 'N':
            shortcut = SHORTCUT_HOST_CURSOR;
            break;
#if defined(AURORA_SHARP_CURSOR)
        case 'C':
            shortcut = SHORTCUT_LOOK;
            break;
#endif
        default:
            return;
    }
    SDL_AtomicSet(&s_shortcut_bridged, 1);
    SDL_AtomicSet(&s_shortcut, shortcut);
}

/* Every input device the kernel has, as one number that changes when one
 * arrives, goes, or comes back. ⓘ From the kernel's own list and not from
 * /dev/input: a C3 keeps all 32 event nodes there from boot, so neither that
 * folder nor its entries change when a keyboard connects (measured
 * 2026-10-01). In /sys/class/input a device that comes back gets a new
 * inputNN name even when its event number is the same. */
static Uint32 input_devices_hash(const char **source) {
    DIR *dir = opendir("/sys/class/input");
    if (dir != NULL) {
        Uint32 sum = 0;
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            if (ent->d_name[0] == '.') {
                continue;
            }
            Uint32 h = 2166136261u;
            for (const char *p = ent->d_name; *p != '\0'; ++p) {
                h = (h ^ (unsigned char) *p) * 16777619u;
            }
            sum += h;   /* a sum, so the order they are listed in does not matter */
        }
        closedir(dir);
        *source = "/sys/class/input";
        return sum | 1u;
    }
    FILE *f = fopen("/proc/bus/input/devices", "r");
    if (f != NULL) {
        Uint32 h = 2166136261u;
        int c;
        while ((c = fgetc(f)) != EOF) {
            h = (h ^ (unsigned char) c) * 16777619u;
        }
        fclose(f);
        *source = "/proc/bus/input/devices";
        return h | 1u;
    }
    *source = NULL;
    return 0;
}

/* The keyboards among them, as one number: every input device with letter keys
 * and a left Ctrl. ⓘ Wider than the grab's own test, which also goes by name;
 * looking again once too often costs little, and missing a keyboard costs the
 * keyboard. 0 when they cannot be listed. */
static Uint32 keyboards_hash(void) {
    DIR *dir = opendir("/sys/class/input");
    if (dir == NULL) {
        return 0;
    }
    static char keys[4096];   /* app's loop only; the kernel gives a page at most */
    Uint32 sum = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (strncmp(ent->d_name, "input", 5) != 0) {
            continue;
        }
        char path[320];
        snprintf(path, sizeof(path), "/sys/class/input/%s/capabilities/key", ent->d_name);
        FILE *f = fopen(path, "r");
        if (f == NULL) {
            continue;
        }
        size_t len = fread(keys, 1, sizeof(keys) - 1, f);
        fclose(f);
        while (len > 0 && (keys[len - 1] == '\n' || keys[len - 1] == ' ')) {
            len--;
        }
        keys[len] = '\0';
        /* Words in hexadecimal, the lowest keys in the LAST one. */
        const char *last = strrchr(keys, ' ');
        last = last != NULL ? last + 1 : keys;
        if ((strtoull(last, NULL, 16) & KEYBOARD_LOW_KEYS) != KEYBOARD_LOW_KEYS) {
            continue;
        }
        Uint32 h = 2166136261u;
        for (const char *p = ent->d_name; *p != '\0'; ++p) {
            h = (h ^ (unsigned char) *p) * 16777619u;
        }
        sum += h;
    }
    closedir(dir);
    return sum | 1u;
}

/* ⭐ A KEYBOARD THAT CONNECTS MID-STREAM IS TAKEN TOO (rhoquinn8217, 2026-10-01:
 * "connecting a keyboard while the stream has already started doesn't
 * register"). Upstream's grab looks for keyboards once, as the stream starts,
 * so one that arrives later, or a wireless one that slept and came back as a
 * new device, was nobody's. A keyboard that goes leaves the reader a dead
 * handle, and its loop then spins on it; looking again drops that as well.
 *
 * ⛔ ONLY FOR A KEYBOARD. Looking again leaves every keyboard unread for about
 * half a second, and a key pressed in that time is lost. A controller that
 * switches itself off while someone is typing must not cost them that. */
static void watch_input_devices(void) {
    const Uint32 now = SDL_GetTicks();
    if (s_nodes_known && !SDL_TICKS_PASSED(now, s_nodes_poll_at)) {
        return;
    }
    s_nodes_poll_at = now + NODES_POLL_MS;
    const char *source = NULL;
    const Uint32 hash = input_devices_hash(&source);
    if (hash == 0) {
        if (!s_nodes_known) {
            keyboard_log("the input devices cannot be listed here: a keyboard that connects"
                         " mid-stream waits for the next bridge, release or stream start");
            s_nodes_known = true;
            s_nodes_hash = 0;
        }
        return;
    }
    if (!s_nodes_known) {
        keyboard_log("watching %s for a keyboard arriving or going", source);
        s_keyboards_hash = keyboards_hash();
    } else if (hash != s_nodes_hash) {
        const Uint32 keyboards = keyboards_hash();
        if (keyboards == 0 || keyboards != s_keyboards_hash) {
            keyboard_log("a keyboard connected or went away: the grab looks again");
            bridge_keyboard_changed();
        } else {
            keyboard_log("an input device that is not a keyboard connected or went away:"
                         " the grab stays as it is");
        }
        s_keyboards_hash = keyboards;
    }
    s_nodes_hash = hash;
    s_nodes_known = true;
}

/* ⭐ A KEYBOARD IN USE WITH NO STREAM (rhoquinn8217, 2026-12-23: "The key in the main
 * aurora-tv dash needs to switch to keyboard keys when using the keyboard"). The why is
 * in the header. The keyboards the grab would take over a stream are opened here while
 * none runs and read WITHOUT being taken; a key going down on one says a keyboard is
 * what is in use (ui/common/pad_hint.h), and nothing else is done with what is read.
 * App's loop only, but for s_background, which the threads that queue events write. */
#define IDLE_NODES_MAX 8
#define IDLE_NODE_NUMBERS 64
#define IDLE_SCAN_MS 1000u   /* how often the device list is asked whether it changed */
#define IDLE_READ_MS 20u     /* how often the keyboards are read: which is in use, not what is typed */
/* linux/input.h's BTN_MISC: from here up a "key" is a mouse's or a controller's button. */
#define EVDEV_FIRST_BUTTON 0x100
static int s_idle_fds[IDLE_NODES_MAX];
static int s_idle_numbers[IDLE_NODES_MAX];   /* each one's event node, beside its handle */
static int s_idle_n = 0;
static bool s_idle_looked = false;
static Uint32 s_idle_hash = 0;
static Uint32 s_idle_scan_at = 0;
static Uint32 s_idle_read_at = 0;
static bool s_state_watching = false;
static SDL_atomic_t s_background;

/* Aurora behind another app, or in front again. ⚠️ Called on the thread that queues the
 * event: it only stores. */
static int SDLCALL app_state_watch(void *userdata, SDL_Event *event) {
    (void) userdata;
    if (event->type == SDL_APP_WILLENTERBACKGROUND) {
        SDL_AtomicSet(&s_background, 1);
    } else if (event->type == SDL_APP_DIDENTERFOREGROUND) {
        SDL_AtomicSet(&s_background, 0);
    }
    return 1;
}

/* Every keyboard watched is closed, and the next look opens them again. */
static void idle_stop(void) {
    if (!s_idle_looked && s_idle_n == 0) {
        return;
    }
    for (int i = 0; i < s_idle_n; i++) {
        close(s_idle_fds[i]);
    }
    if (s_idle_n > 0) {
        keyboard_log("no longer watching %d keyboard node(s) for use outside a stream", s_idle_n);
    }
    s_idle_n = 0;
    s_idle_looked = false;
    s_idle_scan_at = 0;
}

/* One watched keyboard closed, its place taken by the last one. */
static void idle_drop(int at) {
    close(s_idle_fds[at]);
    s_idle_n--;
    s_idle_fds[at] = s_idle_fds[s_idle_n];
    s_idle_numbers[at] = s_idle_numbers[s_idle_n];
}

static bool idle_holds(int number) {
    for (int i = 0; i < s_idle_n; i++) {
        if (s_idle_numbers[i] == number) {
            return true;
        }
    }
    return false;
}

/* A sysfs file's one line, its end trimmed. False when it cannot be read. */
static bool idle_sysfs_line(const char *path, char *line, size_t size) {
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return false;
    }
    size_t len = fread(line, 1, size - 1, f);
    const bool failed = ferror(f) != 0;
    fclose(f);
    if (failed) {
        return false;
    }
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == ' ')) {
        len--;
    }
    line[len] = '\0';
    return true;
}

/* ⛔ A NODE THAT CANNOT BE ONE OF THE GRAB'S KEYBOARDS IS NEVER OPENED. On these sets
 * every CLOSE of an event node waits some 40 ms for the kernel. Measured on the C1,
 * 2026-12-23: its 21 nodes opened and tested, and the 18 that were no keyboard closed
 * again, took 738 ms of ONE pass of the app's loop, at every start of the app and
 * every time a device came or went. So two of the grab's own questions are put to
 * sysfs first, which costs nothing: a physical path (webOS's own devices have none),
 * and left Ctrl and A among the keys (KEYBOARD_LOW_KEYS, what is_usb_keyboard asks
 * first). What passes is opened and put to the grab's test itself. Where sysfs cannot
 * be read, the node is asked as before. */
static bool idle_may_be_keyboard(int number) {
    char path[80];
    char line[512];
    snprintf(path, sizeof(path), "/sys/class/input/event%d/device/phys", number);
    if (!idle_sysfs_line(path, line, sizeof(line))) {
        return true;
    }
    if (line[0] == '\0') {
        return false;
    }
    snprintf(path, sizeof(path), "/sys/class/input/event%d/device/capabilities/key", number);
    if (!idle_sysfs_line(path, line, sizeof(line))) {
        return true;
    }
    /* Words in hexadecimal, the lowest keys in the LAST one (keyboards_hash). */
    const char *last = strrchr(line, ' ');
    last = last != NULL ? last + 1 : line;
    return (strtoull(last, NULL, 16) & KEYBOARD_LOW_KEYS) == KEYBOARD_LOW_KEYS;
}

/* The grab's own keyboards (platform/webos/keyboard_evdev.c), webOS's own left out as
 * the grab leaves them: the remote must not count as a keyboard. ⓘ A keyboard already
 * watched stays open, as a close is what costs (above). One that went is dropped
 * first: its node's number may be another device's by now. */
static void idle_open(void) {
    for (int i = 0; i < s_idle_n; i++) {
        char name[8] = "";
        if (ioctl(s_idle_fds[i], EVDEV_GET_NAME(sizeof(name) - 1), name) < 0) {
            idle_drop(i);
            i--;
        }
    }
    for (int number = 0; number < IDLE_NODE_NUMBERS && s_idle_n < IDLE_NODES_MAX; number++) {
        if (idle_holds(number) || !idle_may_be_keyboard(number)) {
            continue;
        }
        char path[32];
        snprintf(path, sizeof(path), "/dev/input/event%d", number);
        const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        if (!keyboard_evdev_is_keyboard(fd) || !node_has_physical_path(fd)) {
            close(fd);
            continue;
        }
        char name[96] = "";
        (void) ioctl(fd, EVDEV_GET_NAME(sizeof(name) - 1), name);
        s_idle_fds[s_idle_n] = fd;
        s_idle_numbers[s_idle_n] = number;
        s_idle_n++;
        keyboard_log("watching %s (%s) for use outside a stream, not taken", path,
                     name[0] != '\0' ? name : "no name");
    }
}

static void idle_watch(void) {
    if (!s_state_watching) {
        s_state_watching = true;
        SDL_AddEventWatch(app_state_watch, NULL);
    }
    /* ⛔ Nothing is read, or held open, while another app is in front: what is typed
     * there is not Aurora's to hear. */
    if (SDL_AtomicGet(&s_background) != 0) {
        idle_stop();
        return;
    }
    const Uint32 now = SDL_GetTicks();
    if (!s_idle_looked || SDL_TICKS_PASSED(now, s_idle_scan_at)) {
        s_idle_scan_at = now + IDLE_SCAN_MS;
        const char *source = NULL;
        const Uint32 hash = input_devices_hash(&source);
        if (!s_idle_looked || hash != s_idle_hash) {
            /* ⓘ The keyboards watched already stay; the new ones are added (idle_open). */
            s_idle_looked = true;
            s_idle_hash = hash;
            idle_open();
        }
    }
    if (s_idle_n == 0 || !SDL_TICKS_PASSED(now, s_idle_read_at)) {
        return;
    }
    s_idle_read_at = now + IDLE_READ_MS;
    bool pressed = false;
    for (int i = 0; i < s_idle_n; i++) {
        /* ⓘ A bounded burst, as the bridged nodes are read. */
        for (int burst = 0; burst < 64; burst++) {
            struct evdev_event ev;
            const ssize_t got = read(s_idle_fds[i], &ev, sizeof(ev));
            if (got != (ssize_t) sizeof(ev)) {
                if (got < 0 && errno == ENODEV) {
                    /* ⛔ The device went: closed at once (the header), its place taken
                     * by the last one. */
                    idle_drop(i);
                    i--;
                }
                break;
            }
            if (ev.type == EVDEV_TYPE_KEY && ev.value == 1 && ev.code < EVDEV_FIRST_BUTTON) {
                pressed = true;
            }
        }
    }
    if (pressed) {
        pad_hint_keyboard_used();
    }
}

void bridge_keyboard_tick(bool overlay_shown) {
    stream_input_t *input = live_input();
    if (overlay_shown != s_overlay_open) {
        /* ⓘ Nothing is let go: the keyboards the grab holds stay held and its
         * reader feeds the overlay from them. A bridged keyboard is read from
         * here for as long as the overlay is up. */
        s_overlay_open = overlay_shown;
        if (overlay_shown) {
            open_bridged_nodes();
        } else {
            close_bridged_nodes();
        }
        const int fed = SDL_AtomicGet(&s_fed);
        if (overlay_shown) {
            s_open_fed = fed;
            s_open_nav = s_sdl_nav;
            s_open_echoes = s_echoes;
        } else if (fed != s_open_fed || s_sdl_nav != s_open_nav || s_echoes != s_open_echoes) {
            /* The record of who gave the overlay its keys: webOS hands some
             * keyboards' keys to the app and not others. */
            keyboard_log("overlay closed: the reader fed it %d key event(s); %d came from webOS"
                         " (a keyboard or the remote), and %d more were the same key twice",
                         fed - s_open_fed, s_sdl_nav - s_open_nav, s_echoes - s_open_echoes);
        }
    }
    const int shortcut = SDL_AtomicGet(&s_shortcut);
    if (shortcut != SHORTCUT_NONE) {
        SDL_AtomicSet(&s_shortcut, SHORTCUT_NONE);
        /* ⓘ Not once the stream it was pressed in has gone. */
        if (input != NULL) {
            act_on_shortcut(shortcut, SDL_AtomicGet(&s_shortcut_bridged) != 0);
        }
    }
    if (s_overlay_open) {
        if (s_take_bridged) {
            take_bridged_nodes();
        }
        read_bridged_nodes();
    }
    if (input == NULL) {
        /* No stream: nothing is held, so nothing is watched or owed, and no
         * reader is left to remember a key from the stream before. */
        s_nodes_known = false;
        s_look_again_at = 0;
        s_look_waiting_since = 0;
        memset(s_fed_down, 0, sizeof(s_fed_down));
        s_reader_in_overlay = false;
        /* A keyboard in use on Aurora's own screens: the launcher's key follows it. */
        idle_watch();
        return;
    }
    /* A stream: the grab reads the keyboards now, and says so itself. */
    idle_stop();
    watch_input_devices();
    if (s_look_again_at == 0 || !SDL_TICKS_PASSED(SDL_GetTicks(), s_look_again_at)) {
        return;
    }
    /* ⭐ NOT WHILE A RELEASE IS STILL RUNNING (code review, 2026-10-05). A
     * release finishes on a thread of its own now, and can take longer than
     * the wait above, a slow link's BRIDGE_STOP alone up to a second. Looked
     * at then, a keyboard still being released is skipped as bridged, and when
     * its release ends nothing looks again: held by nobody for the rest of
     * the stream. So the look waits for every release in flight, ten seconds
     * at most. */
    if (ctm_bridge_releases_in_flight() > 0) {
        const Uint32 now = SDL_GetTicks();
        if (s_look_waiting_since == 0) {
            s_look_waiting_since = now ? now : 1;
        }
        if (!SDL_TICKS_PASSED(now, s_look_waiting_since + RELEASE_WAIT_MAX_MS)) {
            s_look_again_at = now + RELEASE_POLL_MS;
            if (s_look_again_at == 0) {
                s_look_again_at = 1;
            }
            return;
        }
    }
    s_look_waiting_since = 0;
    s_look_again_at = 0;
    /* Let go of everything, then look again: the scan skips what is bridged
     * (bridge_keyboard_node_is_bridged) and takes what has been released or
     * has just connected. */
    let_go(input);
    session_input_set_keyboard_grab(input, true);
    const bool holding = input->keyboard_evdev != NULL;
    commons_log_info("Input", "Keyboard grab looked again: %s",
                     holding ? "holding the keyboards that are not bridged" : "no keyboard to hold");
    keyboard_log("grab looked again: %s",
                 holding ? "holding the keyboards that are not bridged" : "no keyboard to hold");
    /* What is bridged may just have changed, from the overlay's own panel. */
    if (s_overlay_open) {
        open_bridged_nodes();
    }
}

#else /* !TARGET_WEBOS */

bool bridge_keyboard_node_is_bridged(const char *event_path) {
    (void) event_path;
    return false;
}

bool bridge_keyboard_node_is_webos_own(int fd, const char *event_path) {
    (void) fd;
    (void) event_path;
    return false;
}

void bridge_keyboard_took(const char *event_path, const char *name) {
    (void) event_path;
    (void) name;
}

void bridge_keyboard_before_plug(void) {
}

void bridge_keyboard_changed(void) {
}

void bridge_keyboard_tick(bool overlay_shown) {
    (void) overlay_shown;
}

bool bridge_keyboard_evdev_key(stream_input_t *input, short vk, bool down, char modifiers) {
    (void) input;
    (void) vk;
    (void) down;
    (void) modifiers;
    return false;
}

int bridge_keyboard_sdl_key(const struct SDL_KeyboardEvent *event) {
    (void) event;
    return BRIDGE_KEYBOARD_KEY_PASS;
}

void bridge_keyboard_counts(char *buf, size_t len) {
    if (buf != NULL && len != 0) {
        snprintf(buf, len, "n/a");
    }
}

void bridge_keyboard_bridged_shortcut(char letter) {
    (void) letter;
}

void bridge_keyboard_take_bridged(bool take) {
    (void) take;
}

#endif /* TARGET_WEBOS */
