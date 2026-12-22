/* The Bluetooth controllers panel. The why and where are in the header. */

#include "bt_panel.h"

/* ⭐ THE BUTTONS ARE A BLUETOOTH MARK, DRAWN (rhoquinn8217, 2026-10-29: "change the
 * controller icon that opens the panel to just a bluetooth symbol"; and the
 * overlay's, 2026-10-30: "replace the button name with just the bluetooth
 * symbol"). The icon font holds only the glyphs upstream chose, and one more
 * means regenerating upstream's font files, so the mark is drawn as the Search
 * switch is: the middle line of Material's "bluetooth" picture, two units wide
 * on its 24 grid. Each point is its distance from the middle in hundredths of a
 * unit, rounded the same way on both sides so it stays symmetrical: arm,
 * bottom-right corner, foot, head, top-right corner, arm. */
static const int16_t BTP_RUNE[6][2] = {
        {-629, -629}, {429, 429}, {0, 859}, {0, -859}, {429, -429}, {-629, 629},
};

static lv_coord_t btp_rune_at(lv_coord_t box, int hundredths) {
    const int scaled = (box * (hundredths < 0 ? -hundredths : hundredths) + 1200) / 2400;
    return (lv_coord_t) (box / 2 + (hundredths < 0 ? -scaled : scaled));
}

lv_obj_t *bt_panel_mark(lv_obj_t *parent, lv_point_t *points, lv_coord_t box, lv_color_t colour) {
    for (int i = 0; i < 6; i++) {
        points[i] = (lv_point_t) {btp_rune_at(box, BTP_RUNE[i][0]), btp_rune_at(box, BTP_RUNE[i][1])};
    }
    lv_obj_t *rune = lv_line_create(parent);
    lv_line_set_points(rune, points, 6);
    lv_obj_set_size(rune, box, box);
    lv_obj_set_style_line_width(rune, LV_MAX(2, box / 12), 0);
    lv_obj_set_style_line_color(rune, colour, 0);
    lv_obj_set_style_line_rounded(rune, true, 0);
    lv_obj_center(rune);
    lv_obj_clear_flag(rune, LV_OBJ_FLAG_CLICKABLE);
    return rune;
}

#if defined(TARGET_WEBOS)

#include <stdio.h>
#include <string.h>

#include "app.h"
#include "app_settings.h"   /* the check box's setting, saved at once */
#include "ui/ui_input.h"
#include "ui/common/menu_page.h"
#include "ui/streaming/bridge_overlay.h"   /* the menu steps aside under the page */
#include "util/i18n.h"
#include "input/bt_pairing.h"
#include "lvgl/font/material_icons_regular_symbols.h"
#include "lvgl/theme/lv_theme_moonlight.h"
#include "lvgl/theme/lv_theme_moonlight_colors.h"

/* ⓘ The stream menu's colours since 2026-12-15 (ui/common/menu_page.h). These are
 * the page's own, where the menu has none: green for what is connected, a dark red
 * for a device's Forget and a dark green for its Pair. Until then the USB Bridge
 * panel's palette of that time, as the Auto Bridge window has it. */
#define BTP_COL_ON      lv_color_hex(0x4ade80)
#define BTP_COL_FORGET  lv_color_hex(0x3a2326)
#define BTP_COL_FORGET_TXT lv_color_hex(0xfca5a5)
#define BTP_COL_PAIR    lv_color_hex(0x1f3a2b)
#define BTP_COL_PAIR_TXT lv_color_hex(0x86efac)

/* A device's row: the icon's place, the gap between its parts, and the padding at
 * the sides of its button. ⓘ One set of numbers for building a row and for working
 * out the room a row needs (btp_row_room), so the two cannot drift apart. */
#define BTP_ICON_WIDTH LV_DPX(24)
#define BTP_ROW_GAP    LV_DPX(10)
#define BTP_CHIP_PAD   LV_DPX(13)
/* ⭐ THE NAME THE PAGE IS MADE WIDE ENOUGH FOR (rhoquinn8217, 2026-12-15: "Stretch it
 * so at least the Dual Sense Edge's name fits. Anything longer should be cut off and
 * with a "..." to indicate it's name is longer"): what a TV calls a DualSense Edge. */
#define BTP_NAME_YARDSTICK "DualSense Edge Wireless Controller"

/* The top bar's icon size, as launcher.view.c and stream_actions.c have it. */
#define TOPBAR_BTN_SIZE 40

static lv_obj_t   *s_win;
static bool        s_over_stream;    /* opened over a stream, so the menu was put aside */
static lv_group_t *s_group;
static lv_obj_t   *s_close;
static lv_obj_t   *s_count;
static lv_obj_t   *s_list;
static lv_obj_t   *s_all;
static lv_obj_t   *s_search;
static lv_obj_t   *s_search_label;
static const char *s_search_idle;   /* its words while the search is off */
static lv_timer_t *s_dots;          /* steps the dots of "Searching ..." */
static int         s_dot_count;
static lv_obj_t   *s_switch;
static lv_obj_t   *s_knob;
static lv_obj_t   *s_status;
static lv_obj_t   *s_full;            /* the line that says why Search is greyed */
static lv_obj_t   *s_auto_row;
static lv_obj_t   *s_auto_box;
/* The registered devices' Forget buttons, and the found ones' Pair buttons. */
static lv_obj_t   *s_forget[BT_PAIRING_MAX];
static char        s_addr[BT_PAIRING_MAX][24];
static int         s_rows;
static lv_obj_t   *s_pair[BT_PAIRING_MAX];
static char        s_found_addr[BT_PAIRING_MAX][24];
static int         s_found_rows;

static void btp_close_cb(lv_event_t *e) {
    LV_UNUSED(e);
    bt_panel_close();
}

/* ⭐ webOS 26's one pill: the TV's own Bluetooth page, and this page closes
 * behind it, so Back there lands where the page was opened from. A launch the
 * TV refuses leaves the page as it was: bt-pairing.log has the answer. */
static void btp_tv_page_cb(lv_event_t *e) {
    LV_UNUSED(e);
    if (bt_pairing_open_tv_page()) {
        bt_panel_close();
    }
}

/* ⭐ A CLICK OUTSIDE THE PANEL CLOSES IT (rhoquinn8217, 2026-10-29: "When
 * clicking outside of the panel, the panel should close like the USB Bridge
 * panel"), as its X does: over a stream the overlay stays. Only a click on the
 * backdrop itself; one on the panel lands on the panel, as ctm_panel.c's
 * ctm_backdrop_clicked has it. */
static void btp_backdrop_cb(lv_event_t *e) {
    if (lv_event_get_target(e) != lv_event_get_current_target(e)) {
        return;
    }
    bt_panel_close();
}

/* ⭐ LEFT AND RIGHT MOVE TOO, as in the Auto Bridge window: Forget all and the
 * Search switch sit side by side, and the key that points that way should go
 * there. */
static void btp_key_cb(lv_event_t *e) {
    switch (lv_event_get_key(e)) {
        case LV_KEY_UP:
        case LV_KEY_LEFT:
            lv_group_focus_prev(s_group);
            lv_obj_scroll_to_view(lv_group_get_focused(s_group), LV_ANIM_ON);
            break;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
            lv_group_focus_next(s_group);
            lv_obj_scroll_to_view(lv_group_get_focused(s_group), LV_ANIM_ON);
            break;
        default:
            break;
    }
}

static void btp_keys(lv_obj_t *obj) {
    lv_obj_add_event_cb(obj, btp_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(obj, btp_close_cb, LV_EVENT_CANCEL, NULL);
}

static void btp_forget_cb(lv_event_t *e) {
    const int i = (int) (intptr_t) lv_event_get_user_data(e);
    if (i >= 0 && i < s_rows) {
        bt_pairing_forget(s_addr[i]);
    }
}

static void btp_forget_all_cb(lv_event_t *e) {
    LV_UNUSED(e);
    if (s_rows > 0) {
        bt_pairing_forget(NULL);
    }
}

static void btp_search_cb(lv_event_t *e) {
    LV_UNUSED(e);
    bt_pairing_search(!lv_obj_has_state(s_switch, LV_STATE_CHECKED));
}

static void btp_auto_look(void) {
    if (app_configuration->bridge.bt_auto_pair) {
        lv_obj_add_state(s_auto_box, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(s_auto_box, LV_STATE_CHECKED);
    }
}

/* Saved at once, as Bridge Override's answer was: a TV that closes the app
 * without leaving Settings would otherwise forget it. */
static void btp_auto_cb(lv_event_t *e) {
    LV_UNUSED(e);
    app_configuration->bridge.bt_auto_pair = !app_configuration->bridge.bt_auto_pair;
    settings_save(app_configuration);
    btp_auto_look();
}

/* A line of the page's. ⭐ One that does not wrap is ONE LINE HIGH, and what does
 * not fit on it ends in "..." (rhoquinn8217, 2026-12-15, of a device's name).
 * ⓘ The height is what makes it so: a label as high as its words takes a second
 * line instead, and LVGL puts its dots only where the words run past a height the
 * label was given (lv_label.c, LV_LABEL_LONG_DOT). */
static lv_obj_t *btp_text(lv_obj_t *parent, const char *text, lv_color_t color, const lv_font_t *font, bool wrap) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_font(l, font, 0);
    lv_label_set_long_mode(l, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
    lv_obj_set_width(l, LV_PCT(100));
    if (!wrap) {
        lv_obj_set_height(l, lv_font_get_line_height(font));
    }
    lv_label_set_text(l, text);
    return l;
}

/* A row's own button, Forget or Pair: a small pill in its colour, with the menu's
 * ring when the keys are on it. ⓘ Its colour with the focus too: the theme gives a
 * focused button its own grey, which took the red from a Forget just as the keys
 * reached it. */
static lv_obj_t *btp_chip(lv_obj_t *parent, lv_color_t bg, lv_color_t fg, const char *text) {
    lv_obj_t *b = menu_page_button(parent);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(b, BTP_CHIP_PAD, 0);
    lv_obj_set_style_pad_ver(b, LV_DPX(2), 0);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, bg, 0);
    lv_obj_set_style_bg_color(b, bg, LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, lv_theme_get_font_small(b), 0);
    lv_obj_set_style_text_color(l, fg, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    btp_keys(b);
    return b;
}

static lv_coord_t btp_text_width(const char *text, const lv_font_t *font) {
    lv_point_t size;
    lv_txt_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

/* ⭐ THE ROOM A ROW NEEDS FOR THE YARDSTICK NAME ON ONE LINE, beside the wider of
 * its two buttons. Measured in the fonts the page is drawn in, so it holds at every
 * screen size and in every language Forget and Pair are written in. The page asks
 * the menu's frame for this much (menu_page_create_wide), and is the menu's own
 * width wherever that already gives it: on a 16:9 TV the page comes out near 46% of
 * the screen against the menu's 38, and on a 21:9 monitor hardly wider than the
 * menu, a name being narrower against a wider screen.
 * ⓘ The box this page took the place of was 52% wide over a stream and 62% on the
 * dashboard, for the same name (rhoquinn8217, 2026-10-29: "widen the panel for
 * longer controller names"). */
static lv_coord_t btp_row_room(lv_obj_t *obj) {
    const lv_font_t *small = lv_theme_get_font_small(obj);
    const lv_coord_t name = btp_text_width(BTP_NAME_YARDSTICK, lv_theme_get_font_normal(obj));
    const lv_coord_t button = (lv_coord_t) (LV_MAX(btp_text_width(locstr("Forget"), small),
                                                   btp_text_width(locstr("Pair"), small)) +
                                            2 * (BTP_CHIP_PAD + MENU_PAGE_RING_WIDTH));
    /* ⓘ And LV_DPX(4) over: a name that fits to the pixel by this sum can still be
     * a pixel short where LVGL breaks the line, and would show the dots. */
    return (lv_coord_t) (2 * (MENU_PAGE_RING_WIDTH + MENU_PAGE_CARD_PAD) + BTP_ICON_WIDTH + BTP_ROW_GAP + name +
                         LV_DPX(4) + BTP_ROW_GAP + button);
}

static void btp_pair_cb(lv_event_t *e) {
    const int i = (int) (intptr_t) lv_event_get_user_data(e);
    if (i >= 0 && i < s_found_rows) {
        bt_pairing_pair(s_found_addr[i]);
    }
}

/* One device, on a card of the menu's: the controller icon or its space, its name
 * with a line under it, and one button, which this returns.
 * ⭐ THE NAME BESIDE THE BUTTON, on one line, as the box before the page had it:
 * the page is made wide enough for that (btp_row_room). At the menu's own width the
 * name had to go on a line of its own, over the button. */
static lv_obj_t *btp_row(const char *name, bool gamepad, const char *line, lv_color_t line_color,
                         lv_color_t bg, lv_color_t fg, const char *button) {
    lv_obj_t *row = menu_page_card(s_list);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(row, BTP_ROW_GAP, 0);

    /* A controller shows the controller icon; anything else, the same space. */
    lv_obj_t *icon = lv_label_create(row);
    lv_obj_set_width(icon, BTP_ICON_WIDTH);
    lv_obj_set_style_text_font(icon, lv_theme_moonlight_get_iconfont_small(row), 0);
    lv_obj_set_style_text_color(icon, lv_color_white(), 0);
    lv_label_set_text_static(icon, gamepad ? MAT_SYMBOL_SPORTS_ESPORTS : "");

    lv_obj_t *col = lv_obj_create(row);
    lv_obj_remove_style_all(col);
    lv_obj_set_width(col, 1);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_height(col, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(col, LV_DPX(1), 0);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_CLICKABLE);
    btp_text(col, name, lv_color_white(), lv_theme_get_font_normal(col), false);
    btp_text(col, line, line_color, lv_theme_get_font_small(col), false);

    return btp_chip(row, bg, fg, button);
}

/* A registered device: whether it is connected, and Forget. ⓘ A record with no
 * name and no address reads "Unnamed device": the C1 left one a second after an
 * install closed the app (2026-10-29), and its Forget removes it. */
static void btp_device_row(int i, const bt_pairing_device_t *dev) {
    const char *name = dev->name[0] != '\0' ? dev->name : locstr("Unnamed device");
    lv_obj_t *forget = btp_row(name, dev->gamepad, dev->connected ? locstr("Connected") : locstr("Not connected"),
                               dev->connected ? BTP_COL_ON : MENU_PAGE_SUB, BTP_COL_FORGET, BTP_COL_FORGET_TXT,
                               locstr("Forget"));
    lv_obj_add_event_cb(forget, btp_forget_cb, LV_EVENT_CLICKED, (void *) (intptr_t) i);
    snprintf(s_addr[i], sizeof s_addr[i], "%s", dev->addr);
    s_forget[i] = forget;
}

/* ⭐ A device the search found and did not pair by itself: Pair (rhoquinn8217,
 * 2026-10-29). Once it has paired, it is a registered device with Forget. */
static void btp_found_row(int i, const bt_pairing_found_t *f) {
    lv_obj_t *pair = btp_row(f->name, f->gamepad, f->pairing ? locstr("Pairing...") : locstr("Found, not paired"),
                             f->pairing ? BTP_COL_PAIR_TXT : MENU_PAGE_SUB, BTP_COL_PAIR, BTP_COL_PAIR_TXT,
                             locstr("Pair"));
    lv_obj_add_event_cb(pair, btp_pair_cb, LV_EVENT_CLICKED, (void *) (intptr_t) i);
    snprintf(s_found_addr[i], sizeof s_found_addr[i], "%s", f->addr);
    s_pair[i] = pair;
}

/* ⭐ WHILE IT SEARCHES THE BUTTON SAYS SO (rhoquinn8217, 2026-10-29): "Searching
 * ." then "Searching .." then "Searching ...", a dot a second, and round again.
 * ⓘ The label keeps the width of the longest of the three meanwhile, so the
 * switch beside it stays still as the dots come and go. */
static void btp_dots_show(void) {
    char line[64];
    snprintf(line, sizeof line, "%s %.*s", locstr("Searching"), s_dot_count, "...");
    lv_label_set_text(s_search_label, line);
}

static void btp_dots_tick(lv_timer_t *timer) {
    LV_UNUSED(timer);
    s_dot_count = s_dot_count % 3 + 1;
    btp_dots_show();
}

static void btp_dots(bool searching) {
    if (searching && s_dots == NULL) {
        char widest[64];
        snprintf(widest, sizeof widest, "%s ...", locstr("Searching"));
        lv_point_t size;
        lv_txt_get_size(&size, widest, lv_obj_get_style_text_font(s_search_label, LV_PART_MAIN),
                        lv_obj_get_style_text_letter_space(s_search_label, LV_PART_MAIN), 0, LV_COORD_MAX,
                        LV_TEXT_FLAG_NONE);
        lv_obj_set_width(s_search_label, size.x);
        s_dot_count = 1;
        btp_dots_show();
        s_dots = lv_timer_create(btp_dots_tick, 1000, NULL);
    } else if (!searching && s_dots != NULL) {
        lv_timer_del(s_dots);
        s_dots = NULL;
        lv_obj_set_width(s_search_label, LV_SIZE_CONTENT);
        lv_label_set_text(s_search_label, s_search_idle);
    }
}

/* ⭐ Built again from the state at every change, with the selection kept on
 * what it was on: the same device's button (a found device that has paired
 * lands on its Forget), the row that took its place, or the same button. The
 * group is refilled in the order the panel reads, top to bottom, so Up and Down
 * walk it as it is drawn. */
static void btp_refresh(void) {
    if (s_win == NULL) {
        return;
    }
    bt_pairing_state_t st;
    bt_pairing_state(&st);

    lv_obj_t *focused = lv_group_get_focused(s_group);
    char was_addr[24] = "";
    int was_row = -1;
    bool was_found = false;
    for (int i = 0; i < s_rows; i++) {
        if (focused == s_forget[i]) {
            was_row = i;
            snprintf(was_addr, sizeof was_addr, "%s", s_addr[i]);
        }
    }
    for (int i = 0; i < s_found_rows; i++) {
        if (focused == s_pair[i]) {
            was_row = i;
            was_found = true;
            snprintf(was_addr, sizeof was_addr, "%s", s_found_addr[i]);
        }
    }

    lv_group_remove_all_objs(s_group);
    lv_obj_clean(s_list);
    memset(s_forget, 0, sizeof s_forget);
    memset(s_pair, 0, sizeof s_pair);
    s_rows = 0;
    s_found_rows = 0;
    for (int i = 0; i < st.count && i < BT_PAIRING_MAX; i++) {
        btp_device_row(i, &st.devices[i]);
        s_rows++;
    }
    /* ⓘ No heading over what the search found: its rows read "Found, not
     * paired" and carry Pair (rhoquinn8217, 2026-10-29: "Remove the 'Found by
     * Search' that will be obvious"). */
    for (int i = 0; i < st.found_count && i < BT_PAIRING_MAX; i++) {
        btp_found_row(i, &st.found[i]);
        s_found_rows++;
    }

    /* ⓘ ONE LINE FOR THE COUNT, and none in the empty list beneath it
     * (rhoquinn8217, 2026-10-29: "You have two lines that say the same thing
     * about 0 devices registered"). Until the TV first answers, the line says
     * it is asking. */
    char count[80];
    if (st.listed) {
        snprintf(count, sizeof count, "%s %d", locstr("Registered on this TV:"), st.count);
    } else {
        snprintf(count, sizeof count, "%s", locstr("Asking the TV for its devices..."));
    }
    lv_label_set_text(s_count, count);
    /* ⓘ Hidden while there is nothing to say, so it leaves no empty line. No
     * standing hint in its place (rhoquinn8217, 2026-10-29: "Remove the
     * 'Forget a controller that will not pair...' sentences"). */
    lv_label_set_text(s_status, st.status);
    if (st.status[0] == '\0') {
        lv_obj_add_flag(s_status, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(s_status, LV_OBJ_FLAG_HIDDEN);
    }

    if (st.searching) {
        lv_obj_add_state(s_switch, LV_STATE_CHECKED);
        lv_obj_align(s_knob, LV_ALIGN_RIGHT_MID, -LV_DPX(3), 0);
    } else {
        lv_obj_clear_state(s_switch, LV_STATE_CHECKED);
        lv_obj_align(s_knob, LV_ALIGN_LEFT_MID, LV_DPX(3), 0);
    }
    btp_dots(st.searching);
    /* ⭐ AT FOUR, SEARCH AND EVERY PAIR GREY, and a line says why
     * (bt_pairing.h, BT_PAIRING_LIMIT). A search already running stays
     * reachable, to switch off. */
    const bool full = bt_pairing_full(&st);
    const bool can_search = st.searching || !full;
    lv_obj_set_style_opa(s_search, can_search ? LV_OPA_COVER : LV_OPA_40, 0);
    if (can_search) {
        lv_obj_clear_state(s_search, LV_STATE_DISABLED);
    } else {
        lv_obj_add_state(s_search, LV_STATE_DISABLED);
    }
    for (int i = 0; i < s_found_rows && full; i++) {
        lv_obj_set_style_opa(s_pair[i], LV_OPA_40, 0);
        lv_obj_add_state(s_pair[i], LV_STATE_DISABLED);
    }
    if (full) {
        lv_obj_clear_flag(s_full, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_full, LV_OBJ_FLAG_HIDDEN);
    }
    const bool can_forget = st.count > 0 && !st.searching;
    lv_obj_set_style_opa(s_all, can_forget ? LV_OPA_COVER : LV_OPA_40, 0);
    if (can_forget) {
        lv_obj_clear_state(s_all, LV_STATE_DISABLED);
    } else {
        lv_obj_add_state(s_all, LV_STATE_DISABLED);
    }

    lv_group_add_obj(s_group, s_close);
    for (int i = 0; i < s_rows; i++) {
        lv_group_add_obj(s_group, s_forget[i]);
    }
    for (int i = 0; i < s_found_rows; i++) {
        lv_group_add_obj(s_group, s_pair[i]);
    }
    /* ⓘ The check box before the two pills since 2026-12-15: it stands over them on
     * the page. */
    lv_group_add_obj(s_group, s_auto_row);
    lv_group_add_obj(s_group, s_search);
    lv_group_add_obj(s_group, s_all);
    btp_auto_look();

    lv_obj_t *target = NULL;
    if (was_row >= 0) {
        /* The same device, wherever it is now: a found one that paired is a
         * registered one. */
        for (int i = 0; i < s_rows && target == NULL; i++) {
            if (strcmp(s_addr[i], was_addr) == 0) {
                target = s_forget[i];
            }
        }
        for (int i = 0; i < s_found_rows && target == NULL; i++) {
            if (strcmp(s_found_addr[i], was_addr) == 0) {
                target = s_pair[i];
            }
        }
        if (target == NULL && was_found) {
            target = was_row < s_found_rows ? s_pair[was_row]
                                            : (s_found_rows > 0 ? s_pair[s_found_rows - 1] : s_search);
        } else if (target == NULL) {
            target = was_row < s_rows ? s_forget[was_row] : (s_rows > 0 ? s_forget[s_rows - 1] : s_search);
        }
    } else if (focused == s_close || focused == s_all || focused == s_search || focused == s_auto_row) {
        target = focused;
    } else {
        target = s_search;
    }
    /* ⛔ Never back onto a greyed button (code review, 2026-10-31). Forget all
     * greys itself once the list is empty, and a greyed object with the focus
     * takes no key, Back included (lv_indev.c, "!dis"): the arrows, OK and Back
     * all stopped until a pointer clicked something. Search is where the panel
     * opens; at four devices it greys too (BT_PAIRING_LIMIT), and then the back
     * button, where the X was. */
    if (lv_obj_has_state(target, LV_STATE_DISABLED)) {
        target = lv_obj_has_state(s_search, LV_STATE_DISABLED) ? s_close : s_search;
    }
    lv_group_focus_obj(target);
}

static void btp_changed(void) {
    btp_refresh();
}

bool bt_panel_shown(void) {
    return s_win != NULL;
}

void bt_panel_close(void) {
    if (s_win == NULL) {
        return;
    }
    bt_pairing_set_listener(NULL);
    bt_pairing_state_t st;
    bt_pairing_state(&st);
    if (st.searching) {
        bt_pairing_search(false);
    }
    /* ⛔ Remove the modal group rather than restoring another: the stack owns
     * what is focused, and popping it hands the keys back (auto_bridge_window.c
     * says why). */
    app_input_remove_modal_group(&global->ui.input, s_group);
    if (s_dots != NULL) {
        lv_timer_del(s_dots);
        s_dots = NULL;
    }
    lv_obj_del(s_win);
    s_win = NULL;
    /* The menu is back as its page closes, where the page stood over it. */
    if (s_over_stream) {
        bridge_overlay_menu_aside(false);
        s_over_stream = false;
    }
    if (s_group != NULL) {
        lv_group_del(s_group);
        s_group = NULL;
    }
    s_rows = 0;
    s_found_rows = 0;
}

void bt_panel_open(bool over_stream) {
    if (s_win != NULL) {
        return;
    }
    s_rows = 0;
    s_found_rows = 0;
    memset(s_forget, 0, sizeof s_forget);
    memset(s_pair, 0, sizeof s_pair);
    s_group = lv_group_create();
    s_over_stream = over_stream;

    /* ⓘ On the top layer, so it sits over the dashboard or the overlay without
     * being part of either. Over a stream the backdrop is clear: the picture
     * stays as it is. Over the dashboard it dims what the page is not on. */
    s_win = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_win);
    lv_obj_set_size(s_win, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_win, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_win, over_stream ? LV_OPA_TRANSP : LV_OPA_50, 0);
    lv_obj_clear_flag(s_win, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_win, LV_OBJ_FLAG_CLICKABLE);   /* nothing behind it is clicked */
    lv_obj_add_event_cb(s_win, btp_backdrop_cb, LV_EVENT_CLICKED, NULL);

    /* ⭐⭐ A PAGE OF THE STREAM MENU, SINCE 2026-12-15 (ui/common/menu_page.h), as the
     * USB Bridge panel is (rhoquinn8217, 2026-12-15, of this panel: "same look"): at
     * the right edge, as high as the screen, in the menu's colours, with the menu's
     * pills and button hints, and a round back button before the title where the X
     * was. ⭐ And the same page on the dashboard, at the same edge (their word the
     * same day, of two pictures: "Same page as the right").
     * ⭐ WIDER THAN THE MENU, BY AS MUCH AS A DUALSENSE EDGE'S NAME NEEDS
     * (btp_row_room has their words and the sum).
     * ⓘ WHAT IT WAS, FROM 2026-10-29 TO THAT DAY: a box in colours of its own, 52%
     * of the screen wide at the top right over a stream and 62% in the middle of
     * the dashboard, as high as its rows up to four fifths of the screen. */
    lv_obj_t *page = menu_page_create_wide(s_win, btp_row_room(s_win));
    const lv_font_t *small = lv_theme_get_font_small(page);
    /* ⓘ Solid over the dashboard. The menu's page is a tenth see-through for the
     * game's sake; of the dashboard that tenth was its top bar's icons behind the
     * title and its own button hints behind the page's, on the same line (the lab's
     * monitor, 2026-12-15). */
    if (!over_stream) {
        lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    }

    /* ⭐ BACK, WHERE THE X WAS, and first in the order the keys walk: Up from the
     * first row reaches it, Select closes. Circle and Back close as before. */
    s_close = menu_page_title(page, locstr("Bluetooth Devices"));
    lv_obj_add_event_cb(s_close, btp_close_cb, LV_EVENT_CLICKED, NULL);
    btp_keys(s_close);

    /* ⭐⭐ webOS 26 AND LATER: THE TITLE, ONE PILL TO THE TV'S OWN PAGE, AND THE
     * HINTS (rhoquinn8217, 2026-12-22, of two pictures: "Lets do B"). webOS 26
     * refuses every call the rest of this page makes (bt_pairing.h), so its count,
     * list, search, automatic pairing and Forget all would stand there doing
     * nothing. The pill is the width of the row, at the page's foot where the
     * pills always are: an empty object takes the room the list would. */
    if (bt_pairing_tv_page_only()) {
        lv_obj_t *room = lv_obj_create(page);
        lv_obj_remove_style_all(room);
        lv_obj_set_width(room, LV_PCT(100));
        lv_obj_set_flex_grow(room, 1);
        lv_obj_clear_flag(room, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *tv_page = menu_page_pill(menu_page_pill_row(page), locstr("Pair in TV settings"), MENU_PAGE_GREY);
        lv_obj_add_event_cb(tv_page, btp_tv_page_cb, LV_EVENT_CLICKED, NULL);
        btp_keys(tv_page);
        menu_page_hints(page);
        if (over_stream) {
            bridge_overlay_menu_aside(true);
        }
        app_input_push_modal_group(&global->ui.input, s_group);
        lv_group_focus_obj(tv_page);
        return;
    }

    s_count = btp_text(page, "", MENU_PAGE_SUB, small, false);

    /* ⭐ THE LIST TAKES THE ROOM THE PAGE HAS LEFT, AND SCROLLS IN IT, so what is
     * under it stays at the page's foot however many devices there are.
     * ⓘ Right only because the page has a height of its own. In the box, sized to
     * its rows, the list was sized to them too and capped (ctm_panel.c says what a
     * list that grows does in a box with no room to give: it is drawn into
     * nothing). */
    s_list = lv_obj_create(page);
    lv_obj_remove_style_all(s_list);
    lv_obj_set_width(s_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_list, 1);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(s_list, LV_DPX(6), 0);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_AUTO);

    s_full = btp_text(page, locstr("4 devices are paired. You can't pair another until you forget one or more."),
                      MENU_PAGE_SUB, small, true);
    lv_obj_add_flag(s_full, LV_OBJ_FLAG_HIDDEN);

    s_status = btp_text(page, "", MENU_PAGE_SUB, small, true);

    /* ⭐ THE CHECK BOX (rhoquinn8217, 2026-10-29): "Automatically pair
     * DualSense/DualSense Edge Controllers", on by default. A card with the box,
     * as the Auto Bridge window's rows are: ⛔ not checkable, its state set by
     * hand, since a checkable one ticks itself as the selection moves onto it.
     * ⓘ Over the two pills since 2026-12-15, where it was under them: the pills
     * are the page's foot, as on the menu's own pages. With the keys on it, it
     * is a card of the menu's with the focus: a shade lighter, in the ring. */
    s_auto_row = menu_page_card(page);
    lv_obj_set_flex_flow(s_auto_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_auto_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(s_auto_row, BTP_ROW_GAP, 0);
    lv_obj_set_style_border_opa(s_auto_row, LV_OPA_COVER, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_color(s_auto_row, MENU_PAGE_CARD_FOCUS, LV_STATE_FOCUS_KEY);
    lv_obj_add_flag(s_auto_row, LV_OBJ_FLAG_CLICKABLE);
    s_auto_box = lv_checkbox_create(s_auto_row);
    lv_checkbox_set_text(s_auto_box, "");
    lv_obj_clear_flag(s_auto_box, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_clear_flag(s_auto_box, LV_OBJ_FLAG_CLICKABLE);
    /* ⓘ Out of every group: a check box joins the screen's default one as it is
     * made, and over the overlay that drew its focus ring (2026-10-29, the C1).
     * The row is what the keys reach. */
    lv_group_remove_obj(s_auto_box);
    lv_obj_set_style_bg_color(s_auto_box, lv_palette_main(LV_PALETTE_PURPLE), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(s_auto_box, MENU_PAGE_SUB, LV_PART_INDICATOR);
    lv_obj_t *auto_text = lv_label_create(s_auto_row);
    lv_label_set_text(auto_text, locstr("Automatically pair DualSense/DualSense Edge Controllers"));
    lv_label_set_long_mode(auto_text, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(auto_text, 1);
    lv_obj_set_flex_grow(auto_text, 1);
    lv_obj_set_style_text_font(auto_text, small, 0);
    lv_obj_add_event_cb(s_auto_row, btp_auto_cb, LV_EVENT_CLICKED, NULL);
    btp_keys(s_auto_row);

    /* ⭐ Over a stream, the note (rhoquinn8217, 2026-10-29), on a line of its own
     * over the pills since 2026-12-15, where it stood between the two buttons.
     * Nothing is bridged on the dashboard, so nothing stands there. */
    if (over_stream) {
        btp_text(page, locstr("Forgetting a bridged device releases it."), MENU_PAGE_SUB, small, true);
    }

    /* The foot: two pills of the menu's, the Search switch on the left and Forget
     * all on the right (rhoquinn8217, 2026-10-29: "switch the position of the
     * Forget all and the Search for controllers button"). Search in the grey of
     * the menu's Disconnect, Forget all in the red of its Quit game.
     * ⓘ "Search" on the dashboard too since 2026-12-15, where it read "Search
     * for devices": one page in both places, and half a row for the words and
     * the switch. */
    lv_obj_t *pills = menu_page_pill_row(page);
    s_search_idle = locstr("Search");
    s_search = menu_page_pill(pills, s_search_idle, MENU_PAGE_GREY);
    s_search_label = lv_obj_get_child(s_search, 0);
    lv_obj_set_flex_flow(s_search, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_search, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(s_search, BTP_ROW_GAP, 0);
    /* ⓘ Drawn by hand, a track and a knob: this LVGL is built without its switch
     * widget. ⛔ Not clickable: its state is set from the search's, as the Auto
     * Bridge window's boxes are (a checkable one ticked itself as the selection
     * moved onto it). Green when on. */
    s_switch = lv_obj_create(s_search);
    lv_obj_remove_style_all(s_switch);
    lv_obj_set_size(s_switch, LV_DPX(40), LV_DPX(22));
    lv_obj_set_style_radius(s_switch, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_switch, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_switch, lv_color_hex(0x4b5563), 0);
    lv_obj_set_style_bg_color(s_switch, BTP_COL_ON, LV_STATE_CHECKED);
    lv_obj_clear_flag(s_switch, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    s_knob = lv_obj_create(s_switch);
    lv_obj_remove_style_all(s_knob);
    lv_obj_set_size(s_knob, LV_DPX(16), LV_DPX(16));
    lv_obj_set_style_radius(s_knob, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_knob, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_knob, lv_color_white(), 0);
    lv_obj_clear_flag(s_knob, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(s_knob, LV_ALIGN_LEFT_MID, LV_DPX(3), 0);
    lv_obj_add_event_cb(s_search, btp_search_cb, LV_EVENT_CLICKED, NULL);
    btp_keys(s_search);

    s_all = menu_page_pill(pills, locstr("Forget all"), MENU_PAGE_RED);
    lv_obj_add_event_cb(s_all, btp_forget_all_cb, LV_EVENT_CLICKED, NULL);
    btp_keys(s_all);

    /* What the buttons do, at the foot as on the menu's own pages: Select presses
     * what the ring is on, Back closes the page. */
    menu_page_hints(page);

    /* ⭐ THE MENU STEPS ASIDE UNDER THE PAGE, as it does under the USB Bridge page
     * (ctm_panel.c, ctm_menu_aside): the page is a tenth see-through and wider
     * than the menu, and the menu's cards showed through it. ⓘ Still open behind
     * it (rhoquinn8217, 2026-10-29: "keep it open"), so a bridged controller's
     * presses stay out of the game, and back as the page closes. */
    if (over_stream) {
        bridge_overlay_menu_aside(true);
    }

    /* ⛔⛔ A MODAL GROUP, pushed, as the Auto Bridge window's is: the stack is
     * what decides where the keys go, over the dashboard and over the overlay. */
    app_input_push_modal_group(&global->ui.input, s_group);
    bt_pairing_set_listener(btp_changed);
    btp_refresh();
    /* ⛔ OPENS ON SEARCH, never on a Forget (2026-10-29, the C1): over the
     * overlay it opened on the second row's Forget, one Enter from forgetting a
     * controller. Forget all is one step away. At four devices Search is
     * greyed, and it opens on the back button. */
    lv_group_focus_obj(lv_obj_has_state(s_search, LV_STATE_DISABLED) ? s_close : s_search);
    bt_pairing_refresh();
}

/* ---------------------------------------------------------------------------
 * The dashboard's button.
 * ------------------------------------------------------------------------- */

static void btp_topbar_clicked(lv_event_t *e) {
    LV_UNUSED(e);
    bt_panel_open(false);
}

static lv_point_t s_rune[6];

void bt_panel_topbar_button(launcher_fragment_t *launcher, lv_obj_t *topbar) {
    /* Styled as the icons after it (launcher.view.c, create_topbar_icon_btn). A
     * child of the top bar joins its focus group, and its keys bubble to the
     * bar. */
    lv_obj_t *btn = lv_btn_create(topbar);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(btn, LV_DPX(TOPBAR_BTN_SIZE), LV_DPX(TOPBAR_BTN_SIZE));
    lv_obj_add_style(btn, &launcher->topbar_btn_style, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_70, 0);
    /* At the icon font's small size, util/font.c. */
    bt_panel_mark(btn, s_rune, LV_DPX(14), ml_color_hex(ML_COLOR_TEXT));
    lv_obj_add_event_cb(btn, btp_topbar_clicked, LV_EVENT_CLICKED, NULL);
}

#else

void bt_panel_topbar_button(launcher_fragment_t *launcher, lv_obj_t *topbar) {
    (void) launcher;
    (void) topbar;
}

void bt_panel_open(bool over_stream) {
    (void) over_stream;
}

void bt_panel_close(void) {
}

bool bt_panel_shown(void) {
    return false;
}

#endif
