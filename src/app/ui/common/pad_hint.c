/* Upstream's button caps as a PlayStation pad's own buttons. The why is in the header. */

#include "pad_hint.h"

#include <string.h>

#include <SDL.h>

#include "pad_marks.h"

/* ⓘ The colours of the four shapes are pad_marks.c's (pad_mark_color), which this fork's
 * lists draw the same buttons in. */

/* A shoulder button's outline: three quarters of the ring upstream gives a face cap
 * (button_hint.c: two dpx), as the words inside it are in ordinary type. */
#define SHOULDER_STROKE LV_MAX(2, LV_DPX(2) * 3 / 4)

/* How often the caps on screen ask whose buttons to show. */
#define HINT_PERIOD_MS 250

typedef struct hint_t {
    struct hint_t *next;
    lv_obj_t *cap;
    lv_obj_t *label;     /* upstream's letter */
    lv_obj_t *mark;      /* ours in its place; NULL while the cap is as upstream made it */
    ui_button_t button;
    /* Upstream's own, read from the cap as it was made, to give back. */
    lv_color_t ring;
    lv_opa_t bg_opa;
    lv_coord_t pad_hor;
} hint_t;

/* A face button by where it sits (upstream's A is the one at the foot). */
static const pad_mark_t k_faces[] = {
        [UI_BUTTON_A] = PAD_MARK_SOUTH,
        [UI_BUTTON_B] = PAD_MARK_EAST,
        [UI_BUTTON_X] = PAD_MARK_WEST,
        [UI_BUTTON_Y] = PAD_MARK_NORTH,
};

static hint_t *s_hints = NULL;
static lv_timer_t *s_timer = NULL;
/* What every cap on screen shows now. */
static bool s_playstation = false;
static bool s_watching = false;

static bool playstation_in_hand(void) {
    return pad_family_present() && pad_family_current() == PAD_FAMILY_PLAYSTATION;
}

static bool is_face(ui_button_t button) {
    return button <= UI_BUTTON_Y;
}

static void hint_playstation(hint_t *hint) {
    if (hint->mark != NULL) {
        return;
    }
    lv_obj_t *cap = hint->cap;
    /* Upstream gives a cap its height as a number: the small type's line and a little. */
    const lv_coord_t size = lv_obj_get_style_height(cap, LV_PART_MAIN);
    if (is_face(hint->button)) {
        const lv_color_t color = pad_mark_color(k_faces[hint->button], PAD_FAMILY_PLAYSTATION, lv_color_white());
        const lv_coord_t ring = lv_obj_get_style_border_width(cap, LV_PART_MAIN);
        /* The shape where and as large as in a mark whose own circle, at nine tenths of
         * its height, would lie along the middle of upstream's ring; and in strokes as
         * wide as that ring, so the shape and its ring read as one mark. */
        const lv_coord_t height = (lv_coord_t) ((size - ring) * 10 / 9);
        lv_obj_set_style_border_color(cap, color, 0);
        hint->mark = pad_mark_create_bare(cap, k_faces[hint->button], PAD_FAMILY_PLAYSTATION, height, color,
                                          LV_MAX(2, ring));
    } else {
        /* The shoulder button's own outline in place of upstream's pill. */
        lv_obj_set_style_bg_opa(cap, LV_OPA_TRANSP, 0);
        lv_obj_set_style_pad_hor(cap, 0, 0);
        hint->mark = pad_mark_create_bare(cap, hint->button == UI_BUTTON_LB ? PAD_MARK_L1 : PAD_MARK_R1,
                                          PAD_FAMILY_PLAYSTATION, size, lv_color_white(), SHOULDER_STROKE);
    }
    lv_obj_center(hint->mark);
    lv_obj_add_flag(hint->label, LV_OBJ_FLAG_HIDDEN);
}

static void hint_upstream(hint_t *hint) {
    if (hint->mark == NULL) {
        return;
    }
    lv_obj_del(hint->mark);
    hint->mark = NULL;
    lv_obj_clear_flag(hint->label, LV_OBJ_FLAG_HIDDEN);
    if (is_face(hint->button)) {
        lv_obj_set_style_border_color(hint->cap, hint->ring, 0);
    } else {
        lv_obj_set_style_bg_opa(hint->cap, hint->bg_opa, 0);
        lv_obj_set_style_pad_hor(hint->cap, hint->pad_hor, 0);
    }
}

static void hints_tick(lv_timer_t *timer) {
    (void) timer;
    const bool playstation = playstation_in_hand();
    if (playstation == s_playstation) {
        return;
    }
    s_playstation = playstation;
    for (hint_t *hint = s_hints; hint != NULL; hint = hint->next) {
        if (playstation) {
            hint_playstation(hint);
        } else {
            hint_upstream(hint);
        }
    }
}

/* The cap goes, and its letter and our mark with it. */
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

/* Every pad's press, wherever it lands (the header). ⚠️ Called on the thread that
 * queues the event: it only stores the pad's number. */
static int SDLCALL press_watch(void *userdata, SDL_Event *event) {
    (void) userdata;
    if (event->type == SDL_CONTROLLERBUTTONDOWN) {
        pad_family_note(event->cbutton.which);
    }
    return 1;
}

lv_obj_t *pad_hint_cap_in(const lv_obj_t *parent) {
    for (const hint_t *hint = s_hints; hint != NULL; hint = hint->next) {
        if (lv_obj_get_parent(hint->cap) == parent) {
            return hint->cap;
        }
    }
    return NULL;
}

void pad_hint_cap_made(lv_obj_t *cap, lv_obj_t *label, ui_button_t button) {
    /* A button upstream adds later keeps upstream's cap until it has a mark here. */
    if (cap == NULL || label == NULL || button > UI_BUTTON_RB) {
        return;
    }
    hint_t *hint = lv_mem_alloc(sizeof(hint_t));
    if (hint == NULL) {
        return;
    }
    memset(hint, 0, sizeof(*hint));
    hint->cap = cap;
    hint->label = label;
    hint->button = button;
    hint->ring = lv_obj_get_style_border_color(cap, LV_PART_MAIN);
    hint->bg_opa = lv_obj_get_style_bg_opa(cap, LV_PART_MAIN);
    hint->pad_hor = lv_obj_get_style_pad_left(cap, LV_PART_MAIN);
    hint->next = s_hints;
    s_hints = hint;
    lv_obj_add_event_cb(cap, cap_deleted, LV_EVENT_DELETE, hint);

    if (!s_watching) {
        s_watching = true;
        SDL_AddEventWatch(press_watch, NULL);
    }
    if (s_timer == NULL) {
        /* The first cap on screen: the pad in hand is read now, the caps made after
         * it take the same look, and the timer changes them all together. */
        s_timer = lv_timer_create(hints_tick, HINT_PERIOD_MS, NULL);
        s_playstation = playstation_in_hand();
    }
    if (s_playstation) {
        hint_playstation(hint);
    }
}
