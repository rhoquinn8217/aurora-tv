/* A page in the look of upstream's stream menu. The why is in the header.
 *
 * ⓘ Every number here is one of upstream's, from ui/streaming/streaming.view.c: its
 * dock and dock_page for the page, dock_focus_style for the ring, dock_pill for the
 * pills, dock_hint_bar_wrap for the hints. tests/merge-guard.sh holds the lines. */

#include "menu_page.h"

#include "util/font.h"   /* app_fonts_t, which the theme's header names */
#include "lvgl/font/material_icons_regular_symbols.h"
#include "lvgl/theme/lv_theme_moonlight.h"
#include "ui/common/button_hint.h"
#include "ui/streaming/streaming.controller.h"   /* streaming_dock_width(), the menu's own width */
#include "util/i18n.h"

/* The back button: the size of the X it took the place of. */
#define BACK_SIZE LV_DPX(30)

/* A row across the page that is no more than a place for its children. */
static lv_obj_t *row_create(lv_obj_t *page) {
    lv_obj_t *row = lv_obj_create(page);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    /* A click on it is the page's, and a focused button's ring may reach past it. */
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(row, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    return row;
}

/* The page's margins at its sides, and its one edge. ⓘ LVGL counts a border's width in
 * from every side, the sides it does not draw included. */
#define PAGE_PAD LV_DPX(18)
#define PAGE_EDGE LV_DPX(1)

lv_obj_t *menu_page_create(lv_obj_t *parent) {
    return menu_page_create_wide(parent, 0);
}

lv_obj_t *menu_page_create_wide(lv_obj_t *parent, lv_coord_t room) {
    /* As wide as the menu, or as the room asked for takes with the margins round it. */
    lv_coord_t width = streaming_dock_width();
    const lv_coord_t asked = (lv_coord_t) (room + 2 * (PAGE_PAD + PAGE_EDGE));
    if (asked > width) {
        width = asked;
    }
    const lv_coord_t screen = lv_disp_get_hor_res(lv_disp_get_default());
    if (width > screen) {
        width = screen;
    }
    lv_obj_t *page = lv_obj_create(parent);
    lv_obj_remove_style_all(page);
    /* The dock: where it is, how wide, its colour a tenth see-through, its one edge. */
    lv_obj_set_size(page, width, LV_PCT(100));
    lv_obj_align(page, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(page, MENU_PAGE_BG, 0);
    lv_obj_set_style_bg_opa(page, LV_OPA_90, 0);
    lv_obj_set_style_border_side(page, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(page, PAGE_EDGE, 0);
    lv_obj_set_style_border_color(page, MENU_PAGE_EDGE, 0);
    lv_obj_set_style_text_color(page, lv_color_white(), 0);
    /* Its page: a column, with the menu's own margins and gap. ⓘ One object for the
     * two of upstream's: LVGL counts a border's width in from every side, so what
     * the page holds starts where the menu's cards do. */
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(page, PAGE_PAD, 0);
    lv_obj_set_style_pad_top(page, LV_DPX(22), 0);
    lv_obj_set_style_pad_bottom(page, LV_DPX(14), 0);
    lv_obj_set_style_pad_gap(page, LV_DPX(8), 0);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    /* A click on the page itself is not a click beside it. */
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    return page;
}

void menu_page_ring(lv_obj_t *button) {
    lv_obj_set_style_border_width(button, MENU_PAGE_RING_WIDTH, 0);
    lv_obj_set_style_border_color(button, MENU_PAGE_RING, 0);
    lv_obj_set_style_border_opa(button, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(button, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_transform_width(button, LV_DPX(2), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_transform_height(button, LV_DPX(2), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_shadow_width(button, 0, 0);
}

/* A button of the theme's joins the default focus group as it is made, where there is
 * one, and in an empty group it takes the focus at once. Taken out again it loses that
 * focus, and the theme's change of colour over a tenth of a second starts, towards the
 * colour the button had at that moment: the theme's grey. A button made on a page that
 * is in view is first painted during that change, and LVGL paints nothing again when the
 * change ends, so a pill stayed grey until the focus had been on it once (2026-12-15).
 * ➡️ So a page's button is made with no default group to join: it never has that focus.
 * Its page puts it into the group the page walks. */
static lv_obj_t *button_create(lv_obj_t *parent) {
    lv_group_t *joined = lv_group_get_default();
    lv_group_set_default(NULL);
    lv_obj_t *button = lv_btn_create(parent);
    lv_group_set_default(joined);
    menu_page_ring(button);
    return button;
}

lv_obj_t *menu_page_button(lv_obj_t *parent) {
    return button_create(parent);
}

lv_obj_t *menu_page_card(lv_obj_t *parent) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    /* What a device's row on the USB Bridge page has (ctm_panel.c, ctm_make_dev_row):
     * the corners of a row in the menu's Shortcuts list, and the ring's width of edge,
     * there all along and unseen, so a card neither grows nor shifts with the focus. */
    lv_obj_set_style_pad_hor(card, MENU_PAGE_CARD_PAD, 0);
    lv_obj_set_style_pad_ver(card, LV_DPX(5), 0);
    lv_obj_set_style_radius(card, LV_DPX(10), 0);
    lv_obj_set_style_border_width(card, MENU_PAGE_RING_WIDTH, 0);
    lv_obj_set_style_border_color(card, MENU_PAGE_RING, 0);
    lv_obj_set_style_border_opa(card, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(card, MENU_PAGE_CARD, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

/* The row a page's title stands in: the back button, then the title's words. */
static lv_obj_t *title_row_create(lv_obj_t *page) {
    lv_obj_t *row = row_create(page);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(row, LV_DPX(10), 0);
    return row;
}

/* Round, in a card's colours, and the mark in the icon font: the text fonts have no such
 * mark. */
static lv_obj_t *back_create(lv_obj_t *row) {
    lv_obj_t *back = button_create(row);
    lv_obj_set_size(back, BACK_SIZE, BACK_SIZE);
    lv_obj_set_style_radius(back, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_all(back, 0, 0);
    lv_obj_set_style_bg_color(back, MENU_PAGE_CARD, 0);
    lv_obj_set_style_bg_color(back, MENU_PAGE_CARD_FOCUS, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
    lv_obj_t *mark = lv_label_create(back);
    lv_obj_set_style_text_font(mark, lv_theme_moonlight_get_iconfont_large(back), 0);
    lv_obj_set_style_text_color(mark, lv_color_white(), 0);
    lv_label_set_text_static(mark, MAT_SYMBOL_KEYBOARD_ARROW_LEFT);
    lv_obj_clear_flag(mark, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(mark);
    return back;
}

lv_obj_t *menu_page_title(lv_obj_t *page, const char *title) {
    lv_obj_t *row = title_row_create(page);
    lv_obj_t *back = back_create(row);

    lv_obj_t *words = lv_label_create(row);
    lv_obj_set_flex_grow(words, 1);
    lv_obj_set_style_text_font(words, lv_theme_get_font_large(row), 0);
    lv_label_set_long_mode(words, LV_LABEL_LONG_DOT);
    lv_label_set_text(words, title);
    return back;
}

lv_obj_t *menu_page_back_before(lv_obj_t *title) {
    lv_obj_t *row = title_row_create(lv_obj_get_parent(title));
    lv_obj_move_to_index(row, (int32_t) lv_obj_get_index(title));
    lv_obj_t *back = back_create(row);
    lv_obj_set_parent(title, row);
    lv_obj_set_flex_grow(title, 1);
    return back;
}

lv_obj_t *menu_page_pill_row(lv_obj_t *page) {
    lv_obj_t *row = row_create(page);
    lv_obj_set_style_pad_gap(row, LV_DPX(10), 0);
    return row;
}

lv_obj_t *menu_page_pill(lv_obj_t *row, const char *text, lv_color_t colour) {
    lv_obj_t *pill = button_create(row);
    lv_obj_set_height(pill, LV_DPX(48));
    lv_obj_set_flex_grow(pill, 1);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(pill, LV_DPX(10), 0);
    lv_obj_set_style_bg_color(pill, colour, 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    /* White, where a card's ring is blue: on a pill's own colour the blue is lost. */
    lv_obj_set_style_border_color(pill, lv_color_white(), 0);
    lv_obj_t *words = lv_label_create(pill);
    lv_obj_set_style_text_font(words, lv_theme_get_font_small(pill), 0);
    lv_obj_set_style_text_color(words, lv_color_white(), 0);
    lv_label_set_text(words, text);
    lv_obj_clear_flag(words, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(words);
    return pill;
}

lv_obj_t *menu_page_hints(lv_obj_t *page) {
    lv_obj_t *bar = button_hint_bar_create(page);
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(bar, LV_DPX(6), 0);
    lv_obj_set_style_pad_top(bar, LV_DPX(6), 0);
    button_hint_bar_add(bar, UI_BUTTON_A, locstr("Select"));
    button_hint_bar_add(bar, UI_BUTTON_B, locstr("Back"));
    return bar;
}
