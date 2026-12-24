/* The in-game menu's cards of this fork's. The why is in the header. */

#include "bridge_overlay.h"

#include <stdio.h>
#include <string.h>

#include "app.h"
#include "logging.h"
#include "util/i18n.h"
#include "util/bus.h"
#include "util/user_event.h"
#include "util/log_overlay.h"
#include "ui/ui_input.h"
#include "util/font.h"   /* app_fonts_t, which the theme's header names */
#include "lvgl/font/material_icons_regular_symbols.h"
#include "lvgl/theme/lv_theme_moonlight.h"
#include "lvgl/theme/lv_theme_moonlight_colors.h"

#include "ctm_bridge_glue.h"
#include "ctm_panel.h"
#include "bridge_prompt.h"
#include "desktop_mode.h"
#include "input/tv_cursor.h"
#include "ui/common/bt_panel.h"
#include "ui/common/button_hint.h"
#include "ui/common/menu_page.h"
#include "ui/common/pad_hint.h"

/* ⭐ THE LOOK OF UPSTREAM'S CARDS, COPIED (its dock_card, dock_focus_style and
 * dock_take_focus in streaming.view.c, which are that file's own): the same width,
 * corners, colours and focus ring, so that these four and upstream's two read as one
 * set. The merge guard says when upstream changes one of the lines copied here.
 * ⓘ Three things differ, each on purpose:
 *   - 64 high on a screen wider than a TV's, upstream's own two with them, where
 *     upstream's are 72 (card_height(), below). ⓘ Until upstream's 1.7.0 its cards were
 *     84 and these 72 on a TV, so that three rows of cards fit above Settings; 1.7.0
 *     made its own 72 to fit its new "On-screen log" row;
 *   - 8 at the sides where upstream has 10, and the words as wide as they are rather
 *     than cut to the card with dots: "Desktop Mode" is as wide as the room 10 leaves;
 *   - a card that is on is the theme's violet (this fork's accent,
 *     lv_theme_moonlight_colors.h) where upstream's is its blue. The focus ring is
 *     upstream's blue, which is this fork's focus colour everywhere too. */
#define CARD_WIDTH LV_PCT(48)
#define CARD_RADIUS LV_DPX(12)
#define CARD_PAD LV_DPX(10)
#define CARD_PAD_SIDE LV_DPX(8)
#define CARD_BG lv_color_hex(0x1C2028)
#define CARD_BG_FOCUS lv_color_hex(0x2A303B)
#define CARD_RING lv_color_hex(0x3B82F6)
#define CARD_RING_WIDTH LV_DPX(3)
#define CARD_ON ml_color_hex(ML_COLOR_PRIMARY_DIM)

/* How high a card is. Three rows of 72, with what stands above and under them (the
 * title, upstream's "On-screen log" row since its 1.7.0, Settings, the two pills, the
 * hints), need a screen 536 units tall. A 16:9 one is 540. One that is wider is 480
 * whatever its size, as the app then takes its scale from the screen's height
 * (ui_display_size() in ui/root.c): on a 3440x1440 monitor the hints under the cards
 * stood half below the screen's edge (2026-12-14). Three rows of 64 fit there, with
 * the two rows under them side by side (bridge_overlay_rows_create).
 * ⓘ The control port's `ui` says by how much the menu is too tall for its screen
 * (menu_over=, bridge_overlay_menu_over()): 0 on every screen is the check. */
#define SCREEN_IS_TALL() (lv_disp_get_ver_res(NULL) >= LV_DPX(500))
static lv_coord_t card_height(void) {
    return SCREEN_IS_TALL() ? LV_DPX(72) : LV_DPX(64);
}

/* The points of the Bluetooth card's mark, which the line goes on reading. */
static lv_point_t s_bt_mark[6];

/* The streaming screen these cards are on, and the box that holds its cards; NULL
 * between streams. */
static streaming_controller_t *s_controller = NULL;
static lv_obj_t *s_cards = NULL;

/* Upstream's "On-screen log" row and its Settings row stand side by side
 * (bridge_overlay_rows_create). */
static bool s_rows_paired = false;

static void open_listener_config(lv_event_t *event);
static void open_bt_devices(lv_event_t *event);
static void toggle_desktop_mode(lv_event_t *event);
static void desktop_look(void);
static void stats_look(void);
static void usb_bridge_look(void);
static void cursor_hint_look(void);

/* ⭐ DS5-USBIP IS FADED WHILE NOTHING IS BRIDGED, AND STILL SELECTABLE
 * (rhoquinn8217, 2026-10-02). Faded, as the USB Bridge panel greys a button it
 * cannot use, but with no disabled state: it keeps its place in the focus
 * order, its focus ring is drawn at full strength, and a press still says what
 * it needs. ⓘ Decided by the same test a press makes
 * (bridge_open_config_ready), asked four times a second, so the look and the
 * press cannot disagree for longer than that. ⓘ As a button in the old row it
 * also turned grey; a card is grey already. */
#define DS5USBIP_CHECK_MS 250
#define DS5USBIP_FADE LV_OPA_40

static lv_obj_t *s_ds5usbip = NULL;
static lv_timer_t *s_ds5usbip_timer = NULL;
/* 1 faded, 0 not, -1 not yet decided. */
static int s_ds5usbip_greyed = -1;

static void ds5usbip_look(bool greyed) {
    if (s_ds5usbip == NULL || (int) greyed == s_ds5usbip_greyed) {
        return;
    }
    s_ds5usbip_greyed = greyed;
    const lv_opa_t opa = greyed ? DS5USBIP_FADE : LV_OPA_COVER;
    lv_obj_set_style_bg_opa(s_ds5usbip, opa, 0);
    const uint32_t count = lv_obj_get_child_cnt(s_ds5usbip);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_set_style_text_opa(lv_obj_get_child(s_ds5usbip, (int32_t) i), opa, 0);
    }
}

static void ds5usbip_tick(lv_timer_t *timer) {
    (void) timer;
    const int ready = bridge_open_config_ready();
    /* ⓘ -1 is "busy, ask again": the look stays as it was until the next tick. */
    if (ready >= 0) {
        ds5usbip_look(ready == 0);
    }
    /* And Desktop Mode's check, the Stats card's state, the USB Bridge card's and the
     * key's TV cursor entry, on the same timer (below). */
    desktop_look();
    stats_look();
    usb_bridge_look();
    cursor_hint_look();
}

/* ⭐ A CHECK ON DESKTOP MODE WHILE IT IS ON (rhoquinn8217, 2026-11-11: "replace the full
 * keyboard and virtual mouse buttons with a Desktop Mode button that shows a check when
 * it's on like how virtual mouse did"): the check Virtual Mouse's button had since
 * 2026-10-28 ("Lets add a check in the mouse mode button in the overlay when it is on",
 * and of three pictures, B: a small white circle with a green check on the button's top
 * right corner, and nothing while it is off).
 * ⭐ On a card since 2026-12-13 it sits inside the corner, where upstream's cards name
 * their button, at that mark's size. Until 2026-12-17 the card was also filled while
 * Desktop Mode was on, as upstream fills its Stats card while the stats are pinned.
 * ⭐ NO FILL (2026-12-17, late: "the check and the purple fill seem redundant", as the
 * Stats card lost its fill the same hour): the check alone says it (card_create).
 * ⓘ Asked with DS5-USBIP's look, four times a second, so every way Desktop Mode is
 * switched (its card, a pop-up, the control port) shows, with no hook in each.
 * ⓘ The badge is a child of the card that takes no focus and no click. */
#define DESKTOP_TICK_COLOUR lv_color_hex(0x2e7d32)

static lv_obj_t *s_desktop = NULL;
static lv_obj_t *s_desktop_badge = NULL;
/* The check's three points: lv_line keeps a pointer to them, not a copy. */
static lv_point_t s_desktop_tick[3];
/* 1 shown as on, 0 as off, -1 not yet decided. */
static int s_desktop_shown = -1;

static void desktop_look(void) {
    if (s_desktop == NULL || s_desktop_badge == NULL) {
        return;
    }
    const bool on = desktop_mode_on();
    if ((int) on == s_desktop_shown) {
        return;
    }
    s_desktop_shown = on;
    if (on) {
        lv_obj_add_state(s_desktop, LV_STATE_CHECKED);
        lv_obj_clear_flag(s_desktop_badge, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_state(s_desktop, LV_STATE_CHECKED);
        lv_obj_add_flag(s_desktop_badge, LV_OBJ_FLAG_HIDDEN);
    }
}

/* The mark's size on `card`: that of upstream's button marks on its cards
 * (button_hint_cap). */
static lv_coord_t check_size(lv_obj_t *card) {
    return lv_font_get_line_height(lv_theme_get_font_small(card)) + LV_DPX(6);
}

/* The check in a circle `size` across: the picture's path (5,12.5) (9.4,16.9) (19,7.4)
 * on a 24 grid, in the middle 70% of the circle. Gives the stroke's width. */
static lv_coord_t check_points(lv_coord_t size, lv_point_t points[3]) {
    const lv_coord_t box = size * 70 / 100;
    const lv_coord_t off = (size - box) / 2;
    points[0] = (lv_point_t) {(lv_coord_t) (off + box * 50 / 240), (lv_coord_t) (off + box * 125 / 240)};
    points[1] = (lv_point_t) {(lv_coord_t) (off + box * 94 / 240), (lv_coord_t) (off + box * 169 / 240)};
    points[2] = (lv_point_t) {(lv_coord_t) (off + box * 190 / 240), (lv_coord_t) (off + box * 74 / 240)};
    return LV_MAX(2, box * 34 / 240);
}

static void desktop_badge_create(lv_obj_t *card) {
    const lv_coord_t size = check_size(card);
    lv_obj_t *badge = lv_obj_create(card);
    lv_obj_remove_style_all(badge);
    lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(badge, size, size);
    lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(badge, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, 0, 0);

    const lv_coord_t stroke = check_points(size, s_desktop_tick);
    lv_obj_t *tick = lv_line_create(badge);
    lv_line_set_points(tick, s_desktop_tick, 3);
    lv_obj_set_style_line_width(tick, stroke, 0);
    lv_obj_set_style_line_color(tick, DESKTOP_TICK_COLOUR, 0);
    lv_obj_set_style_line_rounded(tick, true, 0);

    s_desktop = card;
    s_desktop_badge = badge;
    s_desktop_shown = -1;
    desktop_look();
}

/* ⭐ THE STATS CARD'S THREE STATES (rhoquinn8217, 2026-12-16: "I want to change how the
 * stats button in the overlay side bar looks and works. It shouldn't be a toggle. It
 * should cycle through 3 states, off, compact stats and full stats. Lets not use the
 * check to show it's on or off. Instead Append the title of the button to change based
 * on the it's current state"). Upstream's card pins its stats over the game and unpins
 * them, and the panel's shape is a setting of its own (a switch, "Compact stats", when
 * this was asked; "Statistics style" since its 1.7.0, the last paragraph here). Here a
 * click on the card (R1 and a keyboard's End click it) went off, compact, full, off:
 * compact pins the bar, full pins the full panel, off unpins them
 * (bridge_overlay_stats_cycle, one line in upstream's handler). The check it had earlier
 * that day is gone.
 * ⭐ THE STATE IN WORDS, AFTER THE CARD'S OWN (2026-12-17: "I want to use actual text
 * instead of the symbols. Use, off, compact and full instead of the 3 symbols"): "Stats
 * off", "Stats compact", "Stats full", in upstream's label itself, so the type and the
 * "..." of a title too long are upstream's. The day before, a symbol was drawn after the
 * words (a circle crossed out, and the two marks of the panel's switch).
 * ⭐ IN BRACKETS AND IN COLOUR (2026-12-17, the evening: "Put the off, compact and full in
 * parens. Give "off" a gray color. Give "compact" and "full" appropriate colors green and
 * blue."): "Stats (off)" grey, "(compact)" green, "(full)" blue, the brackets in the
 * word's colour, by the label's own recolour marks (s_stats_colours).
 * ⭐ NO FILL WHILE PINNED (2026-12-17, late: "go with A, no fill on the stats card", of
 * three pictures: as it was, no fill, and a fill in the state's colour; asked about with
 * "blue and green are kind of off against the purple"): until then the card was filled in
 * this fork's violet while pinned, as upstream fills it. Now it keeps its colour in every
 * state and the word alone says which; the blue is a deeper one (60A5FA) than the light
 * shade the violet needed (93C5FD).
 * ⓘ READ OFF THE STATS AS THEY ARE, so every other way they change shows too (the pin
 * and the switch on the panel, Settings' "Statistics style", upstream's toggle of the
 * pin): the words are put on the label again, on the timer above, whenever it holds
 * others.
 * ⓘ With the menu open the panel is always the full one ("The stats while the menu is
 * open", below): the bar or the pill shows once the menu closes.
 * ⭐ A FOURTH STATE SINCE UPSTREAM'S 1.7.0, which made "Compact stats" a choice of three
 * ("Statistics style": Detailed, Compact, and Micro, a small pill with the frame rate and
 * the latency). The card goes off, micro, compact, full, off, smallest first, and says
 * "(micro)" in amber. ⓘ The order is one switch (bridge_overlay_stats_cycle). */
typedef enum {
    STATS_OFF = 0,
    STATS_MICRO,
    STATS_COMPACT,
    STATS_FULL,
    STATS_STATES,
} stats_state_t;

/* Upstream's own words on the card as it made them ("Stats", translated), empty while
 * no menu is up; and the states' words, translated once per menu as this file's others
 * are (bridge_overlay_cards_create). */
static char s_stats_title[48];
static const char *s_stats_words[STATS_STATES];

/* Each state's colour, as LVGL's recolour marks want it (six hex digits, no "#"). */
static const char *const s_stats_colours[STATS_STATES] = {
    [STATS_OFF] = "9CA3AF",     /* grey: upstream's own, its menu's captions */
    [STATS_MICRO] = "FBBF24",   /* amber */
    [STATS_COMPACT] = "4ADE80", /* green */
    [STATS_FULL] = "60A5FA",    /* blue */
};

/* The style the panel was last built in (bridge_overlay_stats_build): upstream's
 * STATS_STYLE_*. ⓘ Kept here because upstream's panel itself does not say: its bar and
 * its pill both have the one-line label. */
static int s_stats_built = STATS_STYLE_DETAILED;

/* Upstream's setting "Statistics style", and Detailed for a value it does not know, as
 * upstream's own lines read it. */
static int stats_setting(void) {
    const int style = app_configuration != NULL ? app_configuration->stats_style : STATS_STYLE_DETAILED;
    return style == STATS_STYLE_COMPACT || style == STATS_STYLE_MICRO ? style : STATS_STYLE_DETAILED;
}

/* Text put outside a recolour mark as it reads: a "#" in it written twice, as LVGL wants. */
static void recolour_plain(char *out, size_t size, const char *text) {
    size_t n = 0;
    for (; text != NULL && *text != '\0' && n + 2 < size; text++) {
        if (*text == '#') {
            out[n++] = '#';
        }
        out[n++] = *text;
    }
    out[n] = '\0';
}

static stats_state_t stats_state(const streaming_controller_t *controller) {
    /* Pinned as upstream tells it (streaming_set_stats_pinned): on the top layer. */
    if (controller == NULL || controller->stats == NULL || lv_obj_get_parent(controller->stats) != lv_layer_top()) {
        return STATS_OFF;
    }
    /* ⓘ By the setting, not by the panel as it is built: with the menu open that is
     * always the full one. */
    switch (stats_setting()) {
        case STATS_STYLE_MICRO:
            return STATS_MICRO;
        case STATS_STYLE_COMPACT:
            return STATS_COMPACT;
        default:
            return STATS_FULL;
    }
}

/* A card's words: the one label in the small type, on upstream's cards (its dock_card)
 * and on ours (card_create). */
static lv_obj_t *card_title(lv_obj_t *card) {
    const lv_font_t *small = lv_theme_get_font_small(card);
    const uint32_t count = lv_obj_get_child_cnt(card);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(card, (int32_t) i);
        if (lv_obj_check_type(child, &lv_label_class) && lv_obj_get_style_text_font(child, LV_PART_MAIN) == small) {
            return child;
        }
    }
    return NULL;
}

/* The card's words as its state wants them, in brackets and its colour after upstream's
 * own: put on its label whenever the label holds others. On the timer above, and at once
 * after a click (bridge_overlay_stats_cycle). */
static void stats_look(void) {
    if (s_controller == NULL || s_controller->stats_btn == NULL || s_stats_title[0] == '\0') {
        return;
    }
    lv_obj_t *title = card_title(s_controller->stats_btn);
    const stats_state_t state = stats_state(s_controller);
    const char *word = s_stats_words[state];
    if (title == NULL || word == NULL) {
        return;
    }
    char plain[96];
    recolour_plain(plain, sizeof(plain), s_stats_title);
    char wanted[160];
    snprintf(wanted, sizeof(wanted), "%s #%s (%s)#", plain, s_stats_colours[state], word);
    if (!lv_label_get_recolor(title)) {
        lv_label_set_recolor(title, true);
    }
    const char *now = lv_label_get_text(title);
    if (now == NULL || strcmp(now, wanted) != 0) {
        lv_label_set_text(title, wanted);
    }
}

/* ⭐ THE USB BRIDGE CARD SAYS ITS SERVER'S STATE (rhoquinn8217, 2026-12-17, late: "should
 * we add ... (online)/(offline) status to the USB Bridge button similar to the stats
 * button. offline being red and online being green?"): "USB Bridge (online)" in green,
 * "(offline)" in red, after the card's own words as the Stats card's state is. The USB
 * Bridge panel's other two states read "(locked)" (Windows is locked on the PC) and
 * "(update)" (one side needs it; the panel says which), red as they are there; and
 * until the first answer the card has no word, as the panel says "N/A". Read off the
 * same flags the panel reads (ctm_bridge_agent_*), in the panel's order, on the timer
 * above. ⓘ The green is the Stats card's, and the red as light, for the dark card. */
typedef enum {
    USB_CARD_UNKNOWN = 0,
    USB_CARD_ONLINE,
    USB_CARD_OFFLINE,
    USB_CARD_LOCKED,
    USB_CARD_UPDATE,
    USB_CARD_STATES,
} usb_state_t;

/* The card's label, its own words as made ("USB Bridge", translated), the states' words
 * (translated once per menu) and what was last put on the label. */
static lv_obj_t *s_usb_label = NULL;
static char s_usb_title[48];
static const char *s_usb_words[USB_CARD_STATES];
static char s_usb_shown[160];

static const char *const s_usb_colours[USB_CARD_STATES] = {
    [USB_CARD_ONLINE] = "4ADE80",  /* green */
    [USB_CARD_OFFLINE] = "F87171", /* red */
    [USB_CARD_LOCKED] = "F87171",
    [USB_CARD_UPDATE] = "F87171",
};

static usb_state_t usb_state(void) {
    if (!ctm_bridge_agent_probed()) {
        return USB_CARD_UNKNOWN;
    }
    if (!ctm_bridge_agent_online()) {
        return USB_CARD_OFFLINE;
    }
    if (ctm_bridge_agent_locked()) {
        return USB_CARD_LOCKED;
    }
    const ctm_bridge_compat_t compat = ctm_bridge_agent_compat();
    if (compat == CTM_BRIDGE_COMPAT_UPDATE_PC || compat == CTM_BRIDGE_COMPAT_UPDATE_TV) {
        return USB_CARD_UPDATE;
    }
    return USB_CARD_ONLINE;
}

/* ⓘ Compared with what was last put on the label, so it is set only on a change. */
static void usb_bridge_look(void) {
    if (s_usb_label == NULL || s_usb_title[0] == '\0') {
        return;
    }
    const usb_state_t state = usb_state();
    char plain[96];
    recolour_plain(plain, sizeof(plain), s_usb_title);
    char wanted[160];
    if (state == USB_CARD_UNKNOWN || s_usb_words[state] == NULL) {
        snprintf(wanted, sizeof(wanted), "%s", plain);
    } else {
        snprintf(wanted, sizeof(wanted), "%s #%s (%s)#", plain, s_usb_colours[state], s_usb_words[state]);
    }
    if (strcmp(s_usb_shown, wanted) == 0) {
        return;
    }
    snprintf(s_usb_shown, sizeof(s_usb_shown), "%s", wanted);
    if (!lv_label_get_recolor(s_usb_label)) {
        lv_label_set_recolor(s_usb_label, true);
    }
    lv_label_set_text(s_usb_label, wanted);
}

/* ⭐ THE KEY'S THIRD ENTRY: OPTIONS SWITCHES THE TV CURSOR FOR THE CONTROLLERS
 * (rhoquinn8217, 2026-12-23: "I have the mouse default to use the TV cursor. I want a
 * quick way to toggle it on or off. I was thinking about another button in the menu but
 * it's full."; and of the places offered, a third entry in the key at the bottom of the
 * menu: "A but use the options button instead."). input/tv_cursor.h says what is
 * switched: the controllers' use of the TV cursor, for this stream, and never the TV's
 * own switch.
 * Options' mark as this fork's lists draw it (Desktop Mode's list has the same button
 * for the same switch), then "TV cursor": green while it is on, dim while it is paused,
 * and dim too while the TV cursor itself is off and there is nothing to switch. A click
 * does what Options does, as a click on the key's other entries does what they say.
 * ⓘ SHORT, AND THE KEY'S ENTRIES CLOSER TOGETHER, BECAUSE THAT LINE IS FULL AS WELL. On
 * a 16:9 screen the menu's line is 326 units and upstream's two entries leave about 90 of
 * them beside a pad's caps and 56 beside a keyboard's (measured on the C1). "TV cursor
 * (on)" with upstream's own cap for the button, a pill sized for the word "Options", is
 * about 170, and the menu has no height for a second line (card_height). So the state is
 * the colour, the mark is this fork's small one, and the entries stand 10 units apart
 * where upstream has 18.
 * ⓘ No mark while the key shows a keyboard's keys: a keyboard has no key for it, and
 * the line is fuller still there. The entry stays, to say the state and to be clicked.
 * ⓘ Read off the switch on the cards' timer, so every way it changes shows (Options in
 * Desktop Mode, the alignment bar, the control port), and at once after a press here. */
#define CURSOR_HINT_ON lv_color_hex(0x4ADE80)  /* the cards' green, "(online)" */
#define CURSOR_HINT_OFF lv_color_hex(0x6B7280) /* dimmer than the key's own words */
#define CURSOR_HINT_GAP LV_DPX(10)

static lv_obj_t *s_cursor_hint = NULL;
static lv_obj_t *s_cursor_mark = NULL;
static lv_obj_t *s_cursor_words = NULL;
/* The colour of the key's own words, read off upstream's first entry. */
static lv_color_t s_cursor_plain;
/* What the entry was last drawn as: the set its mark is in (-1 for none, -2 before the
 * first look), and lit or dim. */
static int s_cursor_set = -2;
static int s_cursor_lit = -1;
/* Options down in the menu, alone: whose, and since when (0 for not). */
static SDL_JoystickID s_cursor_tap_pad = -1;
static uint32_t s_cursor_tap_since = 0;

/* ⓘ NEVER A LINE MORE. Upstream's key wraps, for longer words in another language, and
 * the menu has no height for the line that would add. An entry that does not fit beside
 * upstream's two loses its words, and where its mark alone does not fit either, or it
 * has none, the entry goes: Options still switches. Measured, the line's height with
 * the entry out of it and then in it, whenever the caps beside it change. */
static void cursor_hint_fit(void) {
    lv_obj_t *bar = lv_obj_get_parent(s_cursor_hint);
    lv_obj_add_flag(s_cursor_hint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(bar);
    const lv_coord_t without = lv_obj_get_height(bar);
    lv_obj_clear_flag(s_cursor_hint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_cursor_words, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(bar);
    if (lv_obj_get_height(bar) <= without) {
        return;
    }
    if (s_cursor_mark != NULL) {
        lv_obj_add_flag(s_cursor_words, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(bar);
        if (lv_obj_get_height(bar) <= without) {
            return;
        }
    }
    lv_obj_add_flag(s_cursor_hint, LV_OBJ_FLAG_HIDDEN);
}

static void cursor_hint_look(void) {
    if (s_cursor_hint == NULL || s_cursor_words == NULL) {
        return;
    }
    const int lit = tv_cursor_pads_on() ? 1 : 0;
    const int set = pad_hint_keyboard_look() ? -1 : (int) pad_hint_family();
    if (set == s_cursor_set && lit == s_cursor_lit) {
        return;
    }
    /* The mark is made in one set and one colour: made again when either changes. */
    if (s_cursor_mark != NULL) {
        lv_obj_del(s_cursor_mark);
        s_cursor_mark = NULL;
    }
    if (set >= 0) {
        s_cursor_mark = pad_mark_create(s_cursor_hint, PAD_MARK_MENU, (pad_family_t) set, check_size(s_cursor_hint),
                                        lit ? s_cursor_plain : CURSOR_HINT_OFF);
        lv_obj_move_to_index(s_cursor_mark, 0);
    }
    lv_obj_set_style_text_color(s_cursor_words, lit ? CURSOR_HINT_ON : CURSOR_HINT_OFF, 0);
    const bool caps_changed = set != s_cursor_set;
    s_cursor_set = set;
    s_cursor_lit = lit;
    if (caps_changed) {
        cursor_hint_fit();
    }
}

static void cursor_hint_toggle(const char *how) {
    tv_cursor_pads_toggle(how);
    cursor_hint_look();
}

static void cursor_hint_clicked(lv_event_t *event) {
    (void) event;
    cursor_hint_toggle("its entry in the menu's key clicked");
}

static void cursor_hint_deleted(lv_event_t *event) {
    /* ⓘ Only the entry these name: a screen made before the last one went may go after. */
    if (lv_event_get_target(event) != s_cursor_hint) {
        return;
    }
    s_cursor_hint = NULL;
    s_cursor_mark = NULL;
    s_cursor_words = NULL;
}

/* Everything kept about a streaming screen goes with it, the timer first, or it would
 * fire at freed cards. ⓘ On the DS5-USBIP card's own delete: the four go together. */
static void cards_deleted(lv_event_t *event) {
    if (lv_event_get_target(event) != s_ds5usbip) {
        return;
    }
    if (s_ds5usbip_timer != NULL) {
        lv_timer_del(s_ds5usbip_timer);
        s_ds5usbip_timer = NULL;
    }
    /* ⓘ The key's entry clears its own three as it goes (cursor_hint_deleted). */
    s_ds5usbip = NULL;
    s_ds5usbip_greyed = -1;
    s_desktop = NULL;
    s_desktop_badge = NULL;
    s_desktop_shown = -1;
    s_stats_title[0] = '\0';
    s_usb_label = NULL;
    s_usb_title[0] = '\0';
    s_usb_shown[0] = '\0';
    s_cards = NULL;
    s_controller = NULL;
}

static bool is_shown(const lv_obj_t *obj) {
    return obj != NULL && !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

/* ⭐ THE ARROWS, OVER WHAT IS SHOWN. Upstream's menu moves the focus by a table of its
 * own cards (its dock_navigate), which names its Keyboard and Mouse and none of these.
 * This reads the same grid off the screen instead: the stats panel's two buttons
 * "above" the cards while that panel is shown, as upstream has them; the cards that
 * are shown, two to a row, in the order the panel lays them out; upstream's "On-screen
 * log" row (its 1.7.0) and Settings, in one row where a short screen has them side by
 * side (bridge_overlay_rows_create); Disconnect and Quit game; and last the close
 * button of upstream's log panel while that panel is up, "below" the menu as upstream
 * has it. So it holds with bridging off, and whatever cards a later upstream adds.
 * ⓘ The stats panel's buttons and the log panel's close button are not inside the
 * menu: an arrow pressed ON one of them is upstream's own (its dock_navigate, by its
 * table), which leads back into the menu; only the way TO them is here. */
#define GRID_ROWS 14
/* The rows after the cards: the log row, Settings, Disconnect and Quit game, the log
 * panel's close button. */
#define GRID_ROWS_AFTER 4

typedef struct {
    lv_obj_t *at[GRID_ROWS][2];
    int rows;
    int cards;   /* the first row of cards */
} grid_t;

static void grid_read(const streaming_controller_t *controller, grid_t *grid) {
    memset(grid, 0, sizeof(*grid));
    /* ⓘ Not while upstream hides the two (its pill does, pinned): the focus would go off
     * the screen. */
    if (is_shown(controller->stats) && (controller->stats_buttons == NULL || is_shown(controller->stats_buttons)) &&
        controller->stats_compact_btn != NULL && controller->stats_pin != NULL) {
        grid->at[0][0] = controller->stats_compact_btn;
        grid->at[0][1] = controller->stats_pin;
        grid->rows = 1;
    }
    grid->cards = grid->rows;
    int col = 0;
    const uint32_t count = s_cards != NULL ? lv_obj_get_child_cnt(s_cards) : 0;
    for (uint32_t i = 0; i < count && grid->rows < GRID_ROWS - GRID_ROWS_AFTER; i++) {
        lv_obj_t *card = lv_obj_get_child(s_cards, (int32_t) i);
        if (!is_shown(card)) {
            continue;
        }
        grid->at[grid->rows][col] = card;
        if (++col == 2) {
            col = 0;
            grid->rows++;
        }
    }
    if (col != 0) {
        grid->rows++;
    }
    if (s_rows_paired) {
        grid->at[grid->rows][0] = controller->log_btn;
        grid->at[grid->rows++][1] = controller->settings_btn;
    } else {
        if (is_shown(controller->log_btn)) {
            grid->at[grid->rows++][0] = controller->log_btn;
        }
        grid->at[grid->rows++][0] = controller->settings_btn;
    }
    grid->at[grid->rows][0] = controller->suspend_btn;
    grid->at[grid->rows++][1] = controller->quit_btn;
    lv_obj_t *log_close = log_overlay_is_enabled() ? log_overlay_get_close_btn() : NULL;
    if (log_close != NULL && lv_obj_get_group(log_close) == controller->group) {
        grid->at[grid->rows++][0] = log_close;
    }
}

static void navigate(streaming_controller_t *controller, uint32_t key) {
    grid_t grid;
    grid_read(controller, &grid);
    lv_obj_t *focused = lv_group_get_focused(controller->group);
    int row = -1, col = 0;
    for (int r = 0; r < grid.rows; r++) {
        for (int c = 0; c < 2; c++) {
            if (grid.at[r][c] != NULL && grid.at[r][c] == focused) {
                row = r;
                col = c;
            }
        }
    }
    if (row < 0) {
        /* The focus is on nothing of the grid: the first card, whichever arrow it was. */
        row = grid.cards;
        col = 0;
    } else if (key == LV_KEY_LEFT) {
        col = 0;
    } else if (key == LV_KEY_RIGHT) {
        if (grid.at[row][1] != NULL) {
            col = 1;
        }
    } else if (key == LV_KEY_UP) {
        if (row > 0) {
            row--;
        }
    } else if (row < grid.rows - 1) {
        row++;
    }
    lv_obj_t *target = grid.at[row][col] != NULL ? grid.at[row][col] : grid.at[row][0];
    if (target == NULL) {
        return;
    }
    if (target != focused) {
        lv_group_focus_obj(target);
    }
    /* ⓘ Also when the focus has nowhere further to go, so that any arrow shows where
     * the focus is. */
    lv_obj_add_state(target, LV_STATE_FOCUS_KEY);
}

/* The menu's keys, BEFORE upstream's own handler on the same object: an arrow is taken
 * here and goes no further. Every other key is upstream's, as is every key while its
 * Shortcuts page or its quick Settings page is up, whose rows have their own. */
static void menu_key(lv_event_t *event) {
    streaming_controller_t *controller = lv_event_get_user_data(event);
    if (controller != s_controller || is_shown(controller->page_shortcuts) || is_shown(controller->page_quick)) {
        return;
    }
    const uint32_t key = lv_event_get_key(event);
    if (key != LV_KEY_LEFT && key != LV_KEY_RIGHT && key != LV_KEY_UP && key != LV_KEY_DOWN) {
        return;
    }
    lv_event_stop_processing(event);
    navigate(controller, key);
}

/* ⭐ A HIDDEN CARD DOES NOTHING (rhoquinn8217, 2026-12-13: "do nothing while hidden").
 * Upstream's menu clicks its Keyboard card on Y and its Mouse card on X, hidden or not,
 * and a click is all either card is. So a click on one that is hidden is stopped
 * before any other handler sees it, upstream's own among them.
 * ⭐ BUT X FROM A PAD OPENS THE ON-SCREEN KEYBOARD (rhoquinn8217, 2026-12-20: "if square
 * is not used, I want square to open the aurora-tv on screen keyboard which is consistent
 * with our Desktop Mode"; and of the keyboard's own keys: "It doesn't make sense for a
 * keyboard to open an on screen keyboard when it's already a accessible keyboard").
 * With its Mouse card hidden, X reaches that card only as upstream's quick key: a pad's
 * X (Square; it moves with Swap ABXY like every key of the menu) or the keyboard's
 * Delete. Only the pad's opens the keyboard, by the event the remote's blue key sends.
 * Y and Backspace still do nothing. */
static void hidden_card_clicked(lv_event_t *event) {
    lv_obj_t *card = lv_event_get_current_target(event);
    if (!lv_obj_has_flag(card, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    lv_event_stop_processing(event);
    if (s_controller != NULL && card == s_controller->vmouse_btn &&
        app_ui_get_input_mode(&s_controller->global->ui.input) == UI_INPUT_MODE_GAMEPAD) {
        bus_pushevent(USER_OPEN_SOFT_KEYBOARD, NULL, NULL);
    }
}

/* ⭐ AND THE FOCUS NEVER RESTS ON ONE. Upstream's own code focuses its Keyboard card by
 * name in two places: when the menu closes with the focus on the stats panel's buttons
 * (so that no ring is left on a pinned panel), and with Down from those buttons, which
 * its table sends to the row below them. Each lands here and moves on at once, to the
 * first card shown in that column. ⓘ Which is why the two stay in the focus group. */
static void hidden_card_focused(lv_event_t *event) {
    lv_obj_t *card = lv_event_get_current_target(event);
    if (s_controller == NULL || !lv_obj_has_flag(card, LV_OBJ_FLAG_HIDDEN)) {
        return;
    }
    grid_t grid;
    grid_read(s_controller, &grid);
    const int col = card == s_controller->vmouse_btn ? 1 : 0;
    lv_obj_t *to = grid.at[grid.cards][col] != NULL ? grid.at[grid.cards][col] : grid.at[grid.cards][0];
    if (to != NULL && to != card) {
        lv_group_focus_obj(to);
    }
}

/* ⓘ Off the screen as well as hidden. Upstream sends the remote's green and blue keys to
 * the middle of its Mouse and Keyboard cards, wherever that is (its
 * update_buttons_layout), and a hidden card is laid out at the corner of the box, under
 * Desktop Mode: the two keys would have pressed that. Off the screen there is nothing
 * to press. */
static void card_retire(lv_obj_t *card) {
    if (card == NULL) {
        return;
    }
    lv_obj_add_flag(card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(card, -lv_disp_get_hor_res(NULL), -lv_disp_get_ver_res(NULL));
    lv_obj_add_event_cb(card, hidden_card_clicked, (lv_event_code_t) (LV_EVENT_CLICKED | LV_EVENT_PREPROCESS), NULL);
    lv_obj_add_event_cb(card, hidden_card_focused, LV_EVENT_FOCUSED, NULL);
}

/* One card, as upstream's are (above): its icon at the top left, from upstream's icon
 * font, and its words at the bottom left. With no `symbol` the corner is left for a
 * drawn mark. */
static lv_obj_t *card_create(streaming_controller_t *controller, lv_obj_t *cards, const char *symbol,
                             const char *words) {
    lv_obj_t *card = lv_btn_create(cards);
    if (lv_obj_get_group(card) != NULL) {
        lv_group_remove_obj(card);
    }
    lv_group_add_obj(controller->group, card);

    lv_obj_set_style_border_width(card, CARD_RING_WIDTH, 0);
    lv_obj_set_style_border_color(card, CARD_RING, 0);
    lv_obj_set_style_border_opa(card, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(card, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_transform_width(card, LV_DPX(2), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_transform_height(card, LV_DPX(2), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_EVENT_BUBBLE);

    lv_obj_set_size(card, CARD_WIDTH, card_height());
    lv_obj_set_style_radius(card, CARD_RADIUS, 0);
    lv_obj_set_style_pad_all(card, CARD_PAD, 0);
    lv_obj_set_style_pad_hor(card, CARD_PAD_SIDE, 0);
    lv_obj_set_style_bg_color(card, CARD_BG, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    /* ⭐ On or off, the card keeps its colour (2026-12-17, late: "the check and the purple
     * fill seem redundant"): Desktop Mode's check says it is on. Set for the checked
     * states too, so the theme's colour for a checked button does not show instead. */
    lv_obj_set_style_bg_color(card, CARD_BG, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(card, CARD_BG_FOCUS, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_color(card, CARD_BG_FOCUS, LV_STATE_CHECKED | LV_STATE_FOCUS_KEY);

    if (symbol != NULL) {
        lv_obj_t *icon = lv_label_create(card);
        lv_obj_set_style_text_font(icon, lv_theme_moonlight_get_iconfont_large(card), 0);
        lv_label_set_text_static(icon, symbol);
        lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 0, 0);
    }

    lv_obj_t *text = lv_label_create(card);
    lv_obj_set_style_text_font(text, lv_theme_get_font_small(card), 0);
    lv_label_set_text(text, words);
    lv_obj_align(text, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    return card;
}

void bridge_overlay_cards_create(streaming_controller_t *controller, lv_obj_t *cards) {
    /* ⓘ A timer left by a screen that went without its delete event is replaced
     * rather than trusted. */
    if (s_ds5usbip_timer != NULL) {
        lv_timer_del(s_ds5usbip_timer);
        s_ds5usbip_timer = NULL;
    }
    s_controller = controller;
    s_cards = cards;

    /* ⭐⭐ DESKTOP MODE, FIRST, IN PLACE OF UPSTREAM'S KEYBOARD AND MOUSE
     * (rhoquinn8217, 2026-11-11: "I want to replace the full keyboard and virtual mouse
     * buttons with a Desktop Mode button that shows a check when it's on like how
     * virtual mouse did"): ui/streaming/desktop_mode.h. Shown with bridging off: it
     * needs no bridge. */
    lv_obj_t *desktop = card_create(controller, cards, MAT_SYMBOL_DESKTOP_WINDOWS, locstr("Desktop Mode"));
    lv_obj_add_event_cb(desktop, toggle_desktop_mode, LV_EVENT_CLICKED, NULL);

    /* ⓘ The panel takes the streaming screen from the click, to know whose
     * menu it opens over. */
    lv_obj_t *usb_bridge = card_create(controller, cards, MAT_SYMBOL_SPORTS_ESPORTS, locstr("USB Bridge"));
    lv_obj_add_event_cb(usb_bridge, ctm_panel_open, LV_EVENT_CLICKED, controller);
    /* Its words as made, before its server's state goes after them (usb_bridge_look,
     * from the timer's first tick below). */
    s_usb_label = card_title(usb_bridge);
    s_usb_shown[0] = '\0';
    snprintf(s_usb_title, sizeof(s_usb_title), "%s", s_usb_label != NULL ? lv_label_get_text(s_usb_label) : "");
    s_usb_words[USB_CARD_ONLINE] = locstr("online");
    s_usb_words[USB_CARD_OFFLINE] = locstr("offline");
    s_usb_words[USB_CARD_LOCKED] = locstr("locked");
    s_usb_words[USB_CARD_UPDATE] = locstr("update");

    /* ⭐ DS5-USBIP, after USB Bridge and hidden with it. ⓘ It stands where the
     * Bridge Override switch stood until 2026-10-01, at rhoquinn8217's word; the
     * switch itself went on 2026-10-28 (input/bridge_override.h). */
    lv_obj_t *ds5usbip = card_create(controller, cards, MAT_SYMBOL_TUNE, locstr("DS5-USBIP"));
    lv_obj_add_event_cb(ds5usbip, open_listener_config, LV_EVENT_CLICKED, NULL);

    /* ⭐ Bluetooth, after DS5-USBIP: the Bluetooth Devices panel
     * (ui/common/bt_panel.h). ⓘ Shown whether device bridging is on or not:
     * pairing a controller to the TV has nothing to do with the bridge.
     * ⛔ As a button it read "Controllers" until 2026-10-30, and rhoquinn8217
     * called that misleading: the panel has only Bluetooth devices, not those on
     * a cable. From then it was the Bluetooth mark alone ("replace the button
     * name with just the bluetooth symbol"). A card has an icon and words: the
     * mark is its icon, drawn at the icons' height, and its word is the mark's. */
    lv_obj_t *bluetooth = card_create(controller, cards, NULL, locstr("Bluetooth"));
    lv_obj_t *bt_words = lv_obj_get_child(bluetooth, 0);
    lv_obj_t *bt_mark = bt_panel_mark(bluetooth, s_bt_mark,
                                      lv_font_get_line_height(lv_theme_moonlight_get_iconfont_large(bluetooth)),
                                      lv_obj_get_style_text_color(bt_words, LV_PART_MAIN));
    lv_obj_align(bt_mark, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_add_event_cb(bluetooth, open_bt_devices, LV_EVENT_CLICKED, NULL);

    if (app_configuration && !app_configuration->bridge.enable) {
        lv_obj_add_flag(usb_bridge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ds5usbip, LV_OBJ_FLAG_HIDDEN);
    }

    /* First of the cards: the panel lays them out in this order, two to a row. */
    lv_obj_move_to_index(desktop, 0);
    lv_obj_move_to_index(usb_bridge, 1);
    lv_obj_move_to_index(ds5usbip, 2);
    lv_obj_move_to_index(bluetooth, 3);

    /* Upstream's two that stay: the same height, and after these four in the focus order,
     * which is the order of joining. Shortcuts is filled in this fork's violet while its
     * list is open; Stats is never filled, its word says its state (2026-12-17, late: "go
     * with A, no fill on the stats card"; the colours as upstream's for the rest). */
    lv_obj_t *theirs[] = {controller->shortcuts_btn, controller->stats_btn};
    for (size_t i = 0; i < sizeof(theirs) / sizeof(theirs[0]); i++) {
        if (theirs[i] == NULL) {
            continue;
        }
        const bool fill = theirs[i] != controller->stats_btn;
        lv_obj_set_height(theirs[i], card_height());
        lv_obj_set_style_bg_color(theirs[i], fill ? CARD_ON : CARD_BG, LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(theirs[i], fill ? CARD_ON : CARD_BG_FOCUS, LV_STATE_CHECKED | LV_STATE_FOCUS_KEY);
        lv_group_remove_obj(theirs[i]);
        lv_group_add_obj(controller->group, theirs[i]);
    }
    if (controller->stats_btn != NULL) {
        /* Upstream's words as it made them, before a state's go after them (stats_look,
         * from the timer's first tick below). */
        lv_obj_t *title = card_title(controller->stats_btn);
        const char *words = title != NULL ? lv_label_get_text(title) : NULL;
        snprintf(s_stats_title, sizeof(s_stats_title), "%s", words != NULL ? words : "");
        s_stats_words[STATS_OFF] = locstr("off");
        s_stats_words[STATS_MICRO] = locstr("micro");
        s_stats_words[STATS_COMPACT] = locstr("compact");
        s_stats_words[STATS_FULL] = locstr("full");
    }

    card_retire(controller->kbd_btn);
    card_retire(controller->vmouse_btn);

    lv_obj_add_event_cb(controller->overlay, menu_key, (lv_event_code_t) (LV_EVENT_KEY | LV_EVENT_PREPROCESS),
                        controller);

    /* Its look follows whether anything is bridged. */
    s_ds5usbip = ds5usbip;
    s_ds5usbip_greyed = -1;
    lv_obj_add_event_cb(ds5usbip, cards_deleted, LV_EVENT_DELETE, NULL);
    desktop_badge_create(desktop);
    ds5usbip_tick(NULL);
    s_ds5usbip_timer = lv_timer_create(ds5usbip_tick, DS5USBIP_CHECK_MS, NULL);

    /* Last: the focus upstream's Keyboard card took as the first made goes to Desktop
     * Mode, the first shown. */
    lv_group_focus_obj(desktop);
}

void bridge_overlay_hints_create(streaming_controller_t *controller, lv_obj_t *hints) {
    if (controller == NULL || controller != s_controller || hints == NULL) {
        return;
    }
    lv_obj_t *first = lv_obj_get_child(hints, 0);
    lv_obj_t *first_words = first != NULL ? lv_obj_get_child(first, -1) : NULL;
    s_cursor_plain = first_words != NULL ? lv_obj_get_style_text_color(first_words, LV_PART_MAIN)
                                         : lv_color_hex(0xC8CCD4);

    /* An entry as upstream makes its own (button_hint_bar_add): a row, the mark and then
     * the words. A pointer's alone, as those are (ui/common/pad_hint.c): in no focus
     * group, and a click takes no focus. */
    lv_obj_t *item = lv_obj_create(hints);
    lv_obj_remove_style_all(item);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(item, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(item, LV_DPX(6), 0);
    lv_obj_set_style_opa(item, LV_OPA_60, LV_STATE_PRESSED);
    lv_obj_t *words = lv_label_create(item);
    lv_obj_clear_flag(words, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(words, lv_theme_get_font_small(hints), 0);
    lv_label_set_text(words, locstr("TV cursor"));
    lv_obj_add_event_cb(item, cursor_hint_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(item, cursor_hint_deleted, LV_EVENT_DELETE, NULL);
    /* Three entries on the key's one line: closer together (the note at cursor_hint_look). */
    lv_obj_set_style_pad_column(hints, CURSOR_HINT_GAP, 0);

    /* ⓘ Its mark, its colour and whether it fits come with the cards' timer's first pass
     * (cursor_hint_look), a quarter of a second on and long before the menu is opened:
     * the line is measured once the whole screen is made. */
    s_cursor_hint = item;
    s_cursor_words = words;
    s_cursor_mark = NULL;
    s_cursor_set = -2;
    s_cursor_lit = -1;
    s_cursor_tap_since = 0;
}

/* Does the menu's own page have the buttons: the menu up, not on upstream's Shortcuts or
 * quick Settings pages, and not under a page, a window or a keyboard opened over the
 * menu, each of which has the buttons in a group of its own. */
static bool menu_page_has_buttons(void) {
    if (s_controller == NULL || s_cursor_hint == NULL || s_controller->global == NULL || !streaming_overlay_shown()) {
        return false;
    }
    return !is_shown(s_controller->page_shortcuts) && !is_shown(s_controller->page_quick) &&
           app_input_get_group(&s_controller->global->ui.input) == s_controller->group;
}

/* Is another of that controller's buttons down, as SDL has them now. */
static bool pad_holds_another(SDL_JoystickID which) {
    SDL_GameController *pad = SDL_GameControllerFromInstanceID(which);
    if (pad == NULL) {
        return false;
    }
    for (int button = 0; button < SDL_CONTROLLER_BUTTON_MAX; button++) {
        if (button != SDL_CONTROLLER_BUTTON_START &&
            SDL_GameControllerGetButton(pad, (SDL_GameControllerButton) button)) {
            return true;
        }
    }
    return false;
}

void bridge_overlay_pad_start(const SDL_Event *event) {
    if (event == NULL || (event->type != SDL_CONTROLLERBUTTONDOWN && event->type != SDL_CONTROLLERBUTTONUP) ||
        event->cbutton.button != SDL_CONTROLLER_BUTTON_START) {
        return;
    }
    /* ⭐ A TAP, as over the stream (stream/input/lock_keys.c): down with nothing else
     * held, and up again in time with nothing else held. So the chord that opens the
     * menu, pressed again with the menu up, switches nothing, and neither does Options
     * held, which over the stream stops the rebinds. */
    const uint32_t since = s_cursor_tap_pad == event->cbutton.which ? s_cursor_tap_since : 0;
    s_cursor_tap_since = 0;
    if (!menu_page_has_buttons() || pad_holds_another(event->cbutton.which)) {
        return;
    }
    if (event->type == SDL_CONTROLLERBUTTONDOWN) {
        s_cursor_tap_pad = event->cbutton.which;
        s_cursor_tap_since = SDL_GetTicks() | 1u;
        return;
    }
    if (since != 0 && (Sint32) (SDL_GetTicks() - since) < TV_CURSOR_PADS_TAP_MS) {
        cursor_hint_toggle("Options tapped in the menu");
    }
}

void bridge_overlay_rows_create(streaming_controller_t *controller) {
    s_rows_paired = false;
    lv_obj_t *log = controller->log_btn;
    lv_obj_t *settings = controller->settings_btn;
    if (log == NULL || settings == NULL || SCREEN_IS_TALL()) {
        return;
    }
    /* A row as upstream makes the one for Disconnect and Quit game, where its log row is. */
    lv_obj_t *row = lv_obj_create(lv_obj_get_parent(log));
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(row, LV_DPX(10), 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_EVENT_BUBBLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_move_to_index(row, (int32_t) lv_obj_get_index(log));
    lv_obj_set_parent(log, row);
    lv_obj_set_parent(settings, row);
    lv_obj_set_flex_grow(log, 1);
    lv_obj_set_flex_grow(settings, 1);
    s_rows_paired = true;
}

int bridge_overlay_menu_over(void) {
    if (s_controller == NULL || s_controller->page_main == NULL) {
        return -1;
    }
    lv_obj_t *page = s_controller->page_main;
    lv_obj_update_layout(page);
    lv_area_t box;
    lv_obj_get_content_coords(page, &box);
    lv_coord_t lowest = box.y1;
    const uint32_t count = lv_obj_get_child_cnt(page);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *child = lv_obj_get_child(page, (int32_t) i);
        if (is_shown(child)) {
            lv_area_t at;
            lv_obj_get_coords(child, &at);
            lowest = LV_MAX(lowest, at.y2);
        }
    }
    return lowest > box.y2 ? (int) (lowest - box.y2) : 0;
}

bool bridge_overlay_stats_area(lv_area_t *area) {
    if (s_controller == NULL || !streaming_stats_shown() || !is_shown(s_controller->stats)) {
        return false;
    }
    /* ⓘ Laid out first: a panel just made, or just changed between its two shapes, has
     * no size until then, and the list would jump for a frame. */
    lv_obj_update_layout(s_controller->stats);
    lv_obj_get_coords(s_controller->stats, area);
    return true;
}

int bridge_overlay_stats_style(void) {
    return streaming_overlay_shown() ? STATS_STYLE_DETAILED : stats_setting();
}

int bridge_overlay_stats_build(void) {
    s_stats_built = bridge_overlay_stats_style();
    return s_stats_built;
}

int bridge_overlay_stats_built(void) {
    return s_stats_built;
}

/* A style's name, for the log. */
static const char *stats_style_name(int style) {
    return style == STATS_STYLE_MICRO ? "micro" : style == STATS_STYLE_COMPACT ? "compact" : "full";
}

const char *bridge_overlay_stats_panel(void) {
    return s_controller == NULL || s_controller->stats == NULL ? "none" : stats_style_name(s_stats_built);
}

void bridge_overlay_stats_reshape(streaming_controller_t *controller, void (*bind)(streaming_controller_t *controller)) {
    lv_obj_t *old_stats = controller->stats;
    if (old_stats == NULL) {
        return;
    }
    if (s_stats_built == bridge_overlay_stats_style()) {
        /* The same panel, but its place follows the menu: beside it while it is open, and
         * back where "Statistics position" has a pinned panel once it closes. Upstream
         * places the panel as the menu opens and never as it closes, its pinned panel
         * staying where it is. */
        streaming_stats_fit(controller);
        return;
    }
    lv_obj_t *parent = lv_obj_get_parent(old_stats);
    const uint32_t index = lv_obj_get_index(old_stats);
    const bool hidden = lv_obj_has_flag(old_stats, LV_OBJ_FLAG_HIDDEN);
    /* Pinned as upstream tells it (streaming_set_stats_pinned): over the stream, on the top layer. */
    const bool pinned = parent == lv_layer_top();
    lv_obj_t *focused = lv_group_get_focused(controller->group);
    const bool on_switch = focused != NULL && focused == controller->stats_compact_btn;
    const bool on_pin = focused != NULL && focused == controller->stats_pin;
    const bool key_focus = (on_switch || on_pin) && lv_obj_has_state(focused, LV_STATE_FOCUS_KEY);

    commons_log_info("Streaming", "The stats as the menu %s: the %s panel", streaming_overlay_shown() ? "opens" : "closes",
                     stats_style_name(bridge_overlay_stats_style()));
    lv_obj_del(old_stats);
    streaming_stats_create(controller, parent);
    bind(controller);
    lv_obj_move_to_index(controller->stats, (int32_t) index);
    if (hidden) {
        lv_obj_add_flag(controller->stats, LV_OBJ_FLAG_HIDDEN);
    }
    if (pinned) {
        lv_obj_add_state(controller->stats, LV_STATE_USER_1);
        lv_obj_add_state(controller->stats_pin, LV_STATE_CHECKED);
    }
    if (on_switch || on_pin) {
        lv_obj_t *again = on_switch ? controller->stats_compact_btn : controller->stats_pin;
        lv_group_focus_obj(again);
        /* The ring again only in the menu: none over the stream (bridge_overlay_stats_buttons). */
        if (key_focus && streaming_overlay_shown()) {
            lv_obj_add_state(again, LV_STATE_FOCUS_KEY);
        }
    }
    streaming_refresh_stats();
}

/* A focus on one of the two while the menu is closed, or one that no input made: no keypad
 * ring. Upstream gives it back to a switch the keys had reached. The why is in the header. */
static void stats_button_focused(lv_event_t *event) {
    if (!streaming_overlay_shown() || lv_indev_get_act() == NULL) {
        lv_obj_clear_state(lv_event_get_current_target(event), LV_STATE_FOCUS_KEY);
    }
}

void bridge_overlay_stats_buttons(lv_obj_t *compact_btn, lv_obj_t *pin) {
    if (compact_btn == NULL || pin == NULL) {
        return;
    }
    if (stats_setting() != STATS_STYLE_DETAILED) {
        lv_obj_add_state(compact_btn, LV_STATE_CHECKED);
    }
    if (s_stats_built != STATS_STYLE_DETAILED) {
        /* The bar's switch, on: nothing behind its mark, as with the menu's full panel. */
        lv_obj_set_style_bg_opa(compact_btn, LV_OPA_TRANSP, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(compact_btn, stats_button_focused, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(pin, stats_button_focused, LV_EVENT_FOCUSED, NULL);
}

void bridge_overlay_stats_cycle(streaming_controller_t *controller, void (*bind)(streaming_controller_t *controller)) {
    if (controller == NULL || controller->stats == NULL) {
        return;
    }
    /* ⓘ Saved with the other settings as the app leaves Settings or closes, as upstream's
     * switch on the panel saves it. */
    switch (stats_state(controller)) {
        case STATS_OFF:
            app_configuration->stats_style = STATS_STYLE_MICRO;
            streaming_toggle_stats_pin();
            break;
        case STATS_MICRO:
            app_configuration->stats_style = STATS_STYLE_COMPACT;
            break;
        case STATS_COMPACT:
            app_configuration->stats_style = STATS_STYLE_DETAILED;
            break;
        case STATS_FULL:
        default:
            streaming_toggle_stats_pin();
            break;
    }
    /* The panel in the shape the setting now asks for: with the menu open it is the full
     * one whatever the setting, and nothing is built again. */
    bridge_overlay_stats_reshape(controller, bind);
    /* The switch on the panel says the setting by its colour, and is only set so as it is
     * built (bridge_overlay_stats_buttons). */
    if (controller->stats_compact_btn != NULL) {
        if (stats_setting() != STATS_STYLE_DETAILED) {
            lv_obj_add_state(controller->stats_compact_btn, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(controller->stats_compact_btn, LV_STATE_CHECKED);
        }
    }
    commons_log_info("Streaming", "The Stats card: %s", bridge_overlay_stats_card());
    stats_look();
}

const char *bridge_overlay_stats_card(void) {
    if (s_controller == NULL) {
        return "none";
    }
    switch (stats_state(s_controller)) {
        case STATS_MICRO:
            return "micro";
        case STATS_COMPACT:
            return "compact";
        case STATS_FULL:
            return "full";
        default:
            return "off";
    }
}

/* A back button of ours on one of upstream's own pages of the menu: Shortcuts, and since
 * upstream's 1.6.0 its quick Settings. One for each, while its page exists. */
typedef struct {
    lv_obj_t *back;
    streaming_controller_t *controller;
    lv_group_t **group;  /* upstream's own for the page's rows, made after the menu (on_view_created) */
    uint32_t close_key;  /* the key of the button that opened the page, which closes it too; 0 for none */
} page_back_t;

static page_back_t s_shortcuts_back;
static page_back_t s_quick_back;

/* What Circle does on the page: upstream's own Cancel on its screen, which closes the page
 * that is up (on_cancel_key), as the DS5-USBIP card closes the menu. */
static void page_back_close(const page_back_t *page) {
    lv_event_send(page->controller->base.obj, LV_EVENT_CANCEL, NULL);
}

static void page_back_clicked(lv_event_t *event) {
    page_back_close(lv_event_get_user_data(event));
}

static void page_back_cancel(lv_event_t *event) {
    page_back_close(lv_event_get_user_data(event));
}

/* As upstream's rows take their keys (shortcut_row_key, quick_row_key): Down to the next in
 * the group, the first row; the button that opened the page, L1 on Shortcuts, closes it. Up
 * has nothing above. */
static void page_back_key(lv_event_t *event) {
    const page_back_t *page = lv_event_get_user_data(event);
    lv_group_t *group = *page->group;
    const uint32_t key = lv_event_get_key(event);
    if (key == LV_KEY_DOWN) {
        if (group == NULL) {
            return;
        }
        lv_group_focus_next(group);
        lv_obj_t *focused = lv_group_get_focused(group);
        if (focused != NULL) {
            lv_obj_add_state(focused, LV_STATE_FOCUS_KEY);
            lv_obj_scroll_to_view(focused, LV_ANIM_ON);
        }
    } else if (page->close_key != 0 && key == page->close_key) {
        page_back_close(page);
    }
}

static void page_back_deleted(lv_event_t *event) {
    page_back_t *page = lv_event_get_user_data(event);
    page->back = NULL;
}

/* The page's group is upstream's, made after the menu (on_view_created) and filled with the
 * page's rows as it opens, each time after emptying it of the last ones (shortcuts_rebuild,
 * quick_rebuild). The button joins it as the card that opens the page is pressed, before
 * upstream opens the page: so it is first in the group, before every row, at every opening. */
static void page_back_opening(lv_event_t *event) {
    page_back_t *page = lv_event_get_user_data(event);
    lv_group_t *group = *page->group;
    if (page->back == NULL || group == NULL || lv_obj_get_group(page->back) == group) {
        return;
    }
    lv_group_add_obj(group, page->back);
}

static void page_back_make(page_back_t *page, streaming_controller_t *controller, lv_obj_t *title,
                           lv_group_t **group, lv_obj_t *opener, uint32_t close_key) {
    lv_obj_t *back = menu_page_back_before(title);
    page->back = back;
    page->controller = controller;
    page->group = group;
    page->close_key = close_key;
    /* Its keys and its Cancel stay on it, as on upstream's rows: the page passes events up
     * to the menu, whose Cancel would then close the menu after the page. */
    lv_obj_clear_flag(back, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_event_cb(back, page_back_clicked, LV_EVENT_CLICKED, page);
    lv_obj_add_event_cb(back, page_back_cancel, LV_EVENT_CANCEL, page);
    lv_obj_add_event_cb(back, page_back_key, LV_EVENT_KEY, page);
    lv_obj_add_event_cb(back, page_back_deleted, LV_EVENT_DELETE, page);
    /* ⓘ Ours on the card before upstream's own (on_view_created), so it runs first. */
    if (opener != NULL) {
        lv_obj_add_event_cb(opener, page_back_opening, LV_EVENT_CLICKED, page);
    }
}

void bridge_overlay_shortcuts_back(streaming_controller_t *controller, lv_obj_t *title) {
    page_back_make(&s_shortcuts_back, controller, title, &controller->shortcuts_group, controller->shortcuts_btn,
                   UI_KEY_LB);
}

void bridge_overlay_quick_back(streaming_controller_t *controller, lv_obj_t *title) {
    page_back_make(&s_quick_back, controller, title, &controller->quick_group, controller->settings_btn, 0);
}

bool bridge_overlay_quick_row_hidden(const streaming_controller_t *controller, bool mouse_row) {
    return mouse_row && controller != NULL && controller->vmouse_btn != NULL &&
           lv_obj_has_flag(controller->vmouse_btn, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *bridge_overlay_row_button(lv_obj_t *list) {
    lv_group_t *joined = lv_group_get_default();
    lv_group_set_default(NULL);
    lv_obj_t *button = lv_btn_create(list);
    lv_group_set_default(joined);
    return button;
}

void bridge_overlay_menu_aside(bool aside) {
    /* ⓘ Upstream shows its dock at every opening of the menu (show_overlay), so a
     * menu opened afresh is never without it, whatever was left here. */
    if (s_controller == NULL || s_controller->dock == NULL) {
        return;
    }
    if (aside) {
        lv_obj_add_flag(s_controller->dock, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(s_controller->dock, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ⭐ The card turns Desktop Mode on or off, and the menu stays open: its check and its
 * list show the change at once (ui/streaming/lock_numpad.h). Turned on, its warning
 * comes, as every time (bridge_prompt.h). */
static void toggle_desktop_mode(lv_event_t *event) {
    lv_event_stop_bubbling(event);
    const bool on = !desktop_mode_on();
    commons_log_info("Streaming", "The Desktop Mode card: Desktop Mode %s", on ? "on" : "off");
    desktop_mode_set(on, "the overlay's button");
    if (on) {
        bridge_prompt_say_desktop_on();
    }
    desktop_look();
}

/* ⭐ THE DS5-USBIP CARD (rhoquinn8217, 2026-09-28: "I want the DS5-USBIP
 * overlay button to work for any pad"). The USB server on the host opens its
 * settings window by itself when a device is bridged. This asks it to do the
 * same again for a device that already is (ctm_bridge_open_config), and the
 * menu closes behind the press, so the window is what the person sees next.
 * ⓘ Closed as Back closes it, by the menu's own Cancel: since upstream v1.4.0 a
 * click that reaches the menu no longer closes it, each of upstream's cards
 * doing that itself.
 * ⛔ With nothing bridged there is nobody to ask. The card is faded then
 * (above), and a press keeps the menu open and says what it needs, rather
 * than closing on a press that did nothing: at the bottom left, where the
 * pop-up a bridge raises leaves its message, in rhoquinn8217's words
 * (2026-10-02). */
static void open_listener_config(lv_event_t *event) {
    lv_event_stop_bubbling(event);
    char name[128];
    if (ctm_bridge_open_config(name, sizeof(name))) {
        commons_log_info("Streaming", "DS5-USBIP: asked the host for its settings window on %s", name);
        if (s_controller != NULL && s_controller->overlay != NULL) {
            lv_event_send(s_controller->overlay, LV_EVENT_CANCEL, NULL);
        }
        return;
    }
    commons_log_info("Streaming", "DS5-USBIP: nothing is bridged, so nothing was asked");
    bridge_prompt_note(locstr("Bridge a device to use DS5-USBIP"));
}

/* ⭐ THE MENU STAYS OPEN BEHIND THE PANEL (rhoquinn8217, 2026-10-29: "keep
 * it open"), and while the menu is up a bridged controller's presses stay out
 * of the game. Closing the panel lands back on this card. */
static void open_bt_devices(lv_event_t *event) {
    lv_event_stop_bubbling(event);
    commons_log_info("Streaming", "The Bluetooth card: the Bluetooth Devices panel");
    bt_panel_open(true);
}
