/* Upstream's button caps as the buttons of the controller in hand or a keyboard's keys,
 * and a hint that does what it says when a pointer clicks it. The why is in the header. */

#include "pad_hint.h"

#include <stdint.h>
#include <string.h>

#include <SDL.h>

#include "app.h"
#include "pad_marks.h"
#include "ui/streaming/keyboard_tabs.h"

/* ⓘ The colours of the four shapes are pad_marks.c's (pad_mark_color), which this fork's
 * lists draw the same buttons in. */

/* Upstream's own cap, which its button_hint.c keeps to itself: a face button's round
 * cap (CAP_BG there) and its ring (two dpx), and the pill of LB, RB and Start
 * (BUMPER_BG, six dpx of corner). ⚠️ Copied, so tests/merge-guard.sh has a rule for
 * each: the day upstream changes one, the guard says so, and it is changed here. */
#define CAP_BG 0x1C1F26
#define CAP_RING LV_DPX(2)
#define KEY_BG 0x2A2E37
#define KEY_ROUND LV_DPX(6)

/* A shoulder button's outline: three quarters of the ring upstream gives a face cap, as
 * the words inside it are in ordinary type. */
#define SHOULDER_STROKE LV_MAX(2, CAP_RING * 3 / 4)

/* How often the caps on screen ask whose buttons to show. */
#define HINT_PERIOD_MS 250

/* What a cap shows. */
typedef enum {
    LOOK_UPSTREAM = 0,  /* upstream's own drawing: its letters, or the symbols of its setting */
    LOOK_PLAYSTATION,   /* a PlayStation pad's shapes */
    LOOK_KEYBOARD,      /* a keyboard's key */
} hint_look_t;

typedef struct hint_t {
    struct hint_t *next;
    lv_obj_t *cap;
    lv_obj_t *mark;      /* ours inside the cap; NULL while the cap is upstream's own */
    ui_button_t button;  /* the one the hint asks for, before "Swap ABXY" */
    hint_look_t look;
    lv_color_t ring;     /* a PlayStation face cap's ring: its shape's colour */
    lv_coord_t width;    /* upstream's own width for the cap, to give back */
} hint_t;

/* A face button by where it sits (upstream's A is the one at the foot). */
static const pad_mark_t k_faces[] = {
        [UI_BUTTON_A] = PAD_MARK_SOUTH,
        [UI_BUTTON_B] = PAD_MARK_EAST,
        [UI_BUTTON_X] = PAD_MARK_WEST,
        [UI_BUTTON_Y] = PAD_MARK_NORTH,
};

/* The keyboard's key the interface reads as each button, by what the hint asks for:
 * Enter, Esc, Delete, Backspace, Home and End are A, B, X, Y, LB and RB to it
 * (lvgl/input/lv_drv_sdl_key.c). ⓘ The names in English, as a keyboard's own are. */
typedef struct {
    const char *name;
    SDL_Keycode sym;
    SDL_Scancode scancode;
} hint_key_t;

static const hint_key_t k_keys[] = {
        [UI_BUTTON_A] = {"Enter", SDLK_RETURN, SDL_SCANCODE_RETURN},
        [UI_BUTTON_B] = {"Esc", SDLK_ESCAPE, SDL_SCANCODE_ESCAPE},
        [UI_BUTTON_X] = {"Del", SDLK_DELETE, SDL_SCANCODE_DELETE},
        [UI_BUTTON_Y] = {"Backspace", SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE},
        [UI_BUTTON_LB] = {"Home", SDLK_HOME, SDL_SCANCODE_HOME},
        [UI_BUTTON_RB] = {"End", SDLK_END, SDL_SCANCODE_END},
};

static hint_t *s_hints = NULL;
static lv_timer_t *s_timer = NULL;
/* What every cap on screen shows now, and whether "Swap ABXY" was on when it was drawn. */
static hint_look_t s_look = LOOK_UPSTREAM;
static bool s_swap = false;
static bool s_watching = false;
/* 1 while a keyboard is what is in use: a key only a keyboard has sets it, and so does
 * every key the keyboard grab hands the interface (pad_hint_keyboard_used); a pad's
 * press clears it. ⓘ Written on the threads that queue events. */
static SDL_atomic_t s_keyboard;

static bool playstation_in_hand(void) {
    return pad_family_present() && pad_family_current() == PAD_FAMILY_PLAYSTATION;
}

static hint_look_t look_wanted(void) {
    if (SDL_AtomicGet(&s_keyboard) != 0) {
        return LOOK_KEYBOARD;
    }
    return playstation_in_hand() ? LOOK_PLAYSTATION : LOOK_UPSTREAM;
}

static bool swap_wanted(void) {
    return app_configuration != NULL && app_configuration->swap_abxy;
}

static bool is_face(ui_button_t button) {
    return button <= UI_BUTTON_Y;
}

/* A button with a mark and a key here. One upstream adds later (Start, since its 1.6.0)
 * keeps upstream's own cap in every look, its word the pad's through
 * pad_hint_playstation(). */
static bool is_ours(ui_button_t button) {
    return button <= UI_BUTTON_RB;
}

/* The button at the place that does what the hint asks for: "Swap ABXY" puts B where A
 * was, and so on (upstream's physical_button()). It swaps a pad's buttons
 * (platform/sdl/navkey_sdl.c) and never a keyboard's keys, so Enter stays Enter. */
static ui_button_t shown_button(ui_button_t asked) {
    if (!swap_wanted()) {
        return asked;
    }
    switch (asked) {
        case UI_BUTTON_A:
            return UI_BUTTON_B;
        case UI_BUTTON_B:
            return UI_BUTTON_A;
        case UI_BUTTON_X:
            return UI_BUTTON_Y;
        case UI_BUTTON_Y:
            return UI_BUTTON_X;
        default:
            return asked;
    }
}

/* The cap as upstream made it, whatever it shows now. */
static void hint_upstream(hint_t *hint) {
    if (hint->look == LOOK_UPSTREAM) {
        return;
    }
    if (hint->mark != NULL) {
        lv_obj_del(hint->mark);
        hint->mark = NULL;
    }
    lv_obj_set_style_pad_hor(hint->cap, 0, 0);
    lv_obj_set_width(hint->cap, hint->width);
    hint->look = LOOK_UPSTREAM;
}

static void hint_playstation(hint_t *hint) {
    lv_obj_t *cap = hint->cap;
    /* Upstream gives a cap its height as a number: the small type's line and a little. */
    const lv_coord_t size = lv_obj_get_style_height(cap, LV_PART_MAIN);
    if (is_face(hint->button)) {
        const pad_mark_t mark = k_faces[shown_button(hint->button)];
        hint->ring = pad_mark_color(mark, PAD_FAMILY_PLAYSTATION, lv_color_white());
        /* The shape where and as large as in a mark whose own circle, at nine tenths of
         * its height, would lie along the middle of the cap's ring; and in strokes as
         * wide as that ring, so the shape and its ring read as one mark. */
        const lv_coord_t height = (lv_coord_t) ((size - CAP_RING) * 10 / 9);
        hint->mark = pad_mark_create_bare(cap, mark, PAD_FAMILY_PLAYSTATION, height, hint->ring,
                                          LV_MAX(2, CAP_RING));
    } else {
        /* The shoulder button's own outline in place of upstream's pill, and the cap as
         * wide as it. */
        lv_obj_set_width(cap, LV_SIZE_CONTENT);
        hint->mark = pad_mark_create_bare(cap, hint->button == UI_BUTTON_LB ? PAD_MARK_L1 : PAD_MARK_R1,
                                          PAD_FAMILY_PLAYSTATION, size, lv_color_white(), SHOULDER_STROKE);
    }
    lv_obj_center(hint->mark);
    hint->look = LOOK_PLAYSTATION;
}

/* The key's name in upstream's pill, white as upstream's LB and RB are, and with the
 * outline this fork gives that pill (cap_outline): every key alike. */
static void hint_keyboard(hint_t *hint) {
    lv_obj_t *cap = hint->cap;
    lv_obj_set_width(cap, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(cap, KEY_ROUND, 0);
    lv_obj_t *name = lv_label_create(cap);
    lv_obj_clear_flag(name, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(name, lv_theme_get_font_small(cap), 0);
    lv_obj_set_style_text_color(name, lv_color_white(), 0);
    lv_label_set_text_static(name, k_keys[hint->button].name);
    lv_obj_center(name);
    hint->mark = name;
    hint->look = LOOK_KEYBOARD;
}

static void hint_show(hint_t *hint, hint_look_t look) {
    hint_upstream(hint);
    if (is_ours(hint->button)) {
        if (look == LOOK_PLAYSTATION) {
            hint_playstation(hint);
        } else if (look == LOOK_KEYBOARD) {
            hint_keyboard(hint);
        }
    }
    /* ⚠️ The whole card is drawn again, not only the cap: anything of ours drawn with the
     * card beside the cap moves with the cap's width. While the Stats card had a check
     * left of its R1, a cap drawn again alone, "End" in place of R1, left the old check
     * behind, cut off where the wider cap began (the lab's picture, 2026-12-16). ⓘ And a
     * cap left as upstream's is drawn again here too: its word is the pad's
     * (pad_hint_playstation). */
    lv_obj_invalidate(lv_obj_get_parent(hint->cap));
}

static void hints_tick(lv_timer_t *timer) {
    (void) timer;
    const hint_look_t look = look_wanted();
    const bool swap = swap_wanted();
    if (look == s_look && swap == s_swap) {
        return;
    }
    s_look = look;
    s_swap = swap;
    for (hint_t *hint = s_hints; hint != NULL; hint = hint->next) {
        hint_show(hint, look);
    }
}

/* ⭐ OUR CAP IN PLACE OF UPSTREAM'S. Since its 1.6.0 upstream's cap is one object that
 * draws itself (button_hint.c, cap_draw). This runs BEFORE that handler, draws the cap
 * of the look in use and ends the event there, so upstream's never paints under ours;
 * with upstream's look in use it does nothing and upstream's draws. What stands in the
 * cap, the shape or the key's name, is an object of ours inside it (hint->mark) and
 * draws itself after. */
static void cap_draw(lv_event_t *event) {
    const hint_t *hint = lv_event_get_user_data(event);
    if (hint->look == LOOK_UPSTREAM) {
        return;
    }
    lv_event_stop_processing(event);
    if (hint->look == LOOK_PLAYSTATION && !is_face(hint->button)) {
        /* A shoulder button's mark is its own outline. */
        return;
    }
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_COVER;
    rect.border_opa = LV_OPA_COVER;
    if (hint->look == LOOK_PLAYSTATION) {
        rect.radius = LV_RADIUS_CIRCLE;
        rect.bg_color = lv_color_hex(CAP_BG);
        rect.border_width = CAP_RING;
        rect.border_color = hint->ring;
    } else {
        rect.radius = KEY_ROUND;
        rect.bg_color = lv_color_hex(KEY_BG);
        rect.border_width = SHOULDER_STROKE;
        rect.border_color = lv_color_white();
    }
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    lv_draw_rect(lv_event_get_draw_ctx(event), &rect, &area);
}

/* ⭐ AN OUTLINE ON UPSTREAM'S LB AND RB PILL (rhoquinn8217, 2026-12-16: "When the
 * shortcuts or stats button is in focus, the L1 and R1 key on the button fades into
 * the brightened button color. Might need to give the L1 and R1 an outline."): the
 * pill's grey (button_hint.c, BUMPER_BG) is all but the grey of a focused card
 * (streaming.view.c, dock_card). White, and as wide as a PlayStation shoulder's
 * outline here, so the pad's look and upstream's read alike; the keyboard's keys have
 * it too (cap_draw). Drawn over upstream's pill once that is drawn, along its edge. */
static void cap_outline(lv_event_t *event) {
    const hint_t *hint = lv_event_get_user_data(event);
    if (hint->look != LOOK_UPSTREAM || (hint->button != UI_BUTTON_LB && hint->button != UI_BUTTON_RB)) {
        return;
    }
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_TRANSP;
    rect.radius = KEY_ROUND;
    rect.border_width = SHOULDER_STROKE;
    rect.border_color = lv_color_white();
    rect.border_opa = LV_OPA_COVER;
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target(event), &area);
    lv_draw_rect(lv_event_get_draw_ctx(event), &rect, &area);
}

/* The cap goes, and our mark with it. */
static void cap_deleted(lv_event_t *event) {
    hint_t *gone = lv_event_get_user_data(event);
    for (hint_t **at = &s_hints; *at != NULL; at = &(*at)->next) {
        if (*at == gone) {
            *at = gone->next;
            break;
        }
    }
    lv_mem_free(gone);
    if (s_hints == NULL && s_timer != NULL) {
        lv_timer_del(s_timer);
        s_timer = NULL;
    }
}

/* A key no TV remote sends: the remote's arrows and OK are a keyboard's arrows and Enter
 * to SDL, and its Back, colour and channel keys have webOS's own numbers. */
static bool keyboard_only(const SDL_Keysym *key) {
    const SDL_Scancode code = key->scancode;
    if ((code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) || (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12)
        || (code >= SDL_SCANCODE_LCTRL && code <= SDL_SCANCODE_RGUI)) {
        return true;
    }
    switch (code) {
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_TAB:
        case SDL_SCANCODE_BACKSPACE:
        case SDL_SCANCODE_DELETE:
        case SDL_SCANCODE_HOME:
        case SDL_SCANCODE_END:
        case SDL_SCANCODE_PAGEUP:
        case SDL_SCANCODE_PAGEDOWN:
        case SDL_SCANCODE_INSERT:
        case SDL_SCANCODE_SPACE:
            return true;
        default:
            return false;
    }
}

/* Every pad's press and every key, wherever they land (the header). ⚠️ Called on the
 * thread that queues the event: it only stores. ⓘ A key a hint's click sends is the
 * pointer's, not a keyboard's. */
static int SDLCALL press_watch(void *userdata, SDL_Event *event) {
    (void) userdata;
    if (event->type == SDL_CONTROLLERBUTTONDOWN) {
        pad_family_note(event->cbutton.which);
        SDL_AtomicSet(&s_keyboard, 0);
    } else if (event->type == SDL_KEYDOWN && event->key.windowID != PAD_HINT_WINDOW_ID
               && keyboard_only(&event->key.keysym)) {
        SDL_AtomicSet(&s_keyboard, 1);
    }
    return 1;
}

void pad_hint_keyboard_used(void) {
    SDL_AtomicSet(&s_keyboard, 1);
}

bool pad_hint_playstation(void) {
    /* What the caps on screen show, while there are any: they change together, four
     * times a second, and upstream's words change with them and never before. */
    return (s_timer != NULL ? s_look : look_wanted()) == LOOK_PLAYSTATION;
}

void pad_hint_cap_made(lv_obj_t *cap, ui_button_t button) {
    if (cap == NULL) {
        return;
    }
    hint_t *hint = lv_mem_alloc(sizeof(hint_t));
    if (hint == NULL) {
        return;
    }
    memset(hint, 0, sizeof(*hint));
    hint->cap = cap;
    hint->button = button;
    hint->look = LOOK_UPSTREAM;
    /* Upstream gives a cap its width as a number too: wide enough for the longer name of
     * either of its layouts. */
    hint->width = lv_obj_get_style_width(cap, LV_PART_MAIN);
    hint->next = s_hints;
    s_hints = hint;
    lv_obj_add_event_cb(cap, cap_deleted, LV_EVENT_DELETE, hint);
    lv_obj_add_event_cb(cap, cap_draw, (lv_event_code_t) (LV_EVENT_DRAW_MAIN | LV_EVENT_PREPROCESS), hint);
    lv_obj_add_event_cb(cap, cap_outline, LV_EVENT_DRAW_POST, hint);

    if (!s_watching) {
        s_watching = true;
        SDL_AddEventWatch(press_watch, NULL);
    }
    if (s_timer == NULL) {
        s_timer = lv_timer_create(hints_tick, HINT_PERIOD_MS, NULL);
    }
    /* What is in hand is read as each cap is made, and every cap on screen takes it, so a
     * menu the keyboard opens shows the keyboard's keys from its first frame rather than
     * a pad's for up to a quarter of a second; the timer changes them all together after. */
    hints_tick(NULL);
    hint_show(hint, s_look);
}

/* ---------------------------------------------------- a hint clicked -- */

/* The hint's own key, pressed and let go, as a keyboard's would be: through the
 * interface's keypad like any key, so the screen does exactly what that key does there,
 * Settings' own handling of Enter included. ⓘ Marked as the pointer's, so it does not
 * turn the caps into a keyboard's (press_watch), and the keyboard grab passes it on
 * (input/bridge_keyboard.c). */
static void item_clicked(lv_event_t *event) {
    const uintptr_t button = (uintptr_t) lv_event_get_user_data(event);
    /* A hint of the on-screen keyboard's own: its buttons are not the interface's keys,
     * and a key sent while it is open goes to the PC (ui/streaming/keyboard_tabs.h). */
    if (keyboard_tabs_hint_clicked(lv_event_get_current_target(event), (ui_button_t) button)) {
        return;
    }
    if (button > UI_BUTTON_RB) {
        return;
    }
    for (int down = 1; down >= 0; down--) {
        SDL_Event key;
        SDL_zero(key);
        key.type = down ? SDL_KEYDOWN : SDL_KEYUP;
        key.key.windowID = PAD_HINT_WINDOW_ID;
        key.key.state = down ? SDL_PRESSED : SDL_RELEASED;
        key.key.keysym.scancode = k_keys[button].scancode;
        key.key.keysym.sym = k_keys[button].sym;
        SDL_PushEvent(&key);
    }
}

void pad_hint_item_made(lv_obj_t *item, ui_button_t button) {
    /* ⓘ Start's hint too: the on-screen keyboard's alone has one, and there it is Enter
     * (item_clicked). Anywhere else the interface has no key for it, and a click does
     * nothing. */
    if (item == NULL || button > UI_BUTTON_START) {
        return;
    }
    /* A pointer's alone: in no focus group, and a click takes no focus, so the arrows
     * and a pad never land on it and the focus stays where the key will act. */
    lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_set_style_opa(item, LV_OPA_60, LV_STATE_PRESSED);
    lv_obj_add_event_cb(item, item_clicked, LV_EVENT_CLICKED, (void *) (uintptr_t) button);
}
