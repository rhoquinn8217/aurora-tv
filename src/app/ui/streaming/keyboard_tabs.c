/* The on-screen keyboard's Move tab. The why is in the header. */

#include "keyboard_tabs.h"

#include "app.h"
#include "input/input_gamepad.h"
#include "keyboard_place.h"
#include "soft_keyboard.h"
#include "ui/common/pad_marks.h"
#include "util/font.h"   /* app_fonts_t, which the theme's header names without declaring */
#include "lvgl/theme/lv_theme_moonlight.h"
#include "util/i18n.h"

/* Words on the panel, with no box: light, and while pressed this fork's purple. */
#define TAB_TEXT    0xEBEBEB
#define TAB_PRESS   0x8B5CF6
/* Around the words, the target a pointer aims at: what the boxed tabs had. */
#define TAB_PAD_HOR LV_DPX(12)
#define TAB_PAD_VER LV_DPX(6)
#define TAB_MARK    LV_DPX(18)

static lv_obj_t *s_row;
static lv_obj_t *s_panel;
static lv_obj_t *s_move;

static void move_clicked(lv_event_t *event) {
    LV_UNUSED(event);
    /* As Create: keyboard_place.c moves it, and the tabs with it. */
    keyboard_place_toggle();
}

/* A plain object, not a button, and in no group: the pad and the arrows keep
 * walking the keys alone; a tab is for a pointer. No fill and no border: the
 * words float on the panel (rhoquinn8217, 2026-11-06). */
static lv_obj_t *tab_create(lv_obj_t *row, lv_event_cb_t clicked) {
    lv_obj_t *tab = lv_obj_create(row);
    lv_obj_remove_style_all(tab);
    lv_obj_add_flag(tab, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(tab, LV_OBJ_FLAG_CLICK_FOCUSABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(tab, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tab, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(tab, TAB_PAD_HOR, 0);
    lv_obj_set_style_pad_ver(tab, TAB_PAD_VER, 0);
    lv_obj_set_style_pad_column(tab, LV_DPX(6), 0);
    /* All of a tab takes its colour from the tab, so a press turns all of it purple. */
    lv_obj_set_style_text_color(tab, lv_color_hex(TAB_TEXT), 0);
    lv_obj_set_style_text_color(tab, lv_color_hex(TAB_PRESS), LV_STATE_PRESSED);
    lv_obj_add_event_cb(tab, clicked, LV_EVENT_CLICKED, NULL);
    return tab;
}

static void tab_words(lv_obj_t *tab, const char *words) {
    lv_obj_t *label = lv_label_create(tab);
    lv_obj_set_style_text_font(label, lv_theme_get_font_small(tab), 0);
    lv_label_set_text_static(label, words);
}

/* The controller button that does what the tab does, only while a controller is
 * connected: without one, nothing can press it. */
static void tab_mark(lv_obj_t *tab, pad_mark_t button) {
    if (global != NULL && app_input_get_gamepads_count(&global->input) > 0) {
        lv_obj_t *mark = pad_mark_create(tab, button, pad_family_current(), TAB_MARK, lv_color_hex(TAB_TEXT));
        /* The tab's colour instead, pressed or not, as the words take it. */
        lv_obj_remove_local_style_prop(mark, LV_STYLE_TEXT_COLOR, 0);
    }
}

/* Move says where it goes next, with Create's mark. */
static void move_fill(void) {
    lv_obj_clean(s_move);
    tab_mark(s_move, PAD_MARK_VIEW);
    tab_words(s_move, keyboard_place_at_top() ? locstr("Move to bottom") : locstr("Move to top"));
}

/* The board that draws the keys, inside the panel: since upstream's 1.6.0 one object
 * that takes all the height its title line above and its hints below leave it, so
 * the tallest of the panel's children. */
static lv_obj_t *keys_of(lv_obj_t *panel) {
    lv_obj_t *tallest = NULL;
    const uint32_t children = lv_obj_get_child_cnt(panel);
    for (uint32_t i = 0; i < children; ++i) {
        lv_obj_t *child = lv_obj_get_child(panel, (int32_t) i);
        if (tallest == NULL || lv_obj_get_height(child) > lv_obj_get_height(tallest)) {
            tallest = child;
        }
    }
    return tallest;
}

/* Inside the panel, in the strip between its edge and the keys on the side that
 * faces the middle, centred across that strip, the words' right end over the
 * keys' right end. That strip is the keyboard's title line while it is at the
 * bottom of the screen and its line of hints while it is at the top: both leave
 * their right end free. */
static void row_place(void) {
    if (s_row == NULL || s_panel == NULL) {
        return;
    }
    /* The panel is placed by layout, and Move's words change the row's width: lay
     * out first, then measure and place. */
    lv_obj_update_layout(s_panel);
    lv_area_t panel;
    lv_area_t keys;
    lv_obj_get_coords(s_panel, &panel);
    lv_obj_t *board = keys_of(s_panel);
    if (board != NULL) {
        lv_obj_get_coords(board, &keys);
    } else {
        lv_obj_get_content_coords(s_panel, &keys);
    }
    const bool top = keyboard_place_at_top();
    const lv_coord_t width = lv_obj_get_width(s_row);
    const lv_coord_t height = lv_obj_get_height(s_row);
    const lv_coord_t strip = top ? panel.y2 - keys.y2 : keys.y1 - panel.y1;
    /* A strip lower than the row would be: past the panel's edge, never over the keys. */
    const lv_coord_t spare = strip - height;
    const lv_coord_t in = spare >= 0 ? spare / 2 : spare;
    /* Where the row starts on the screen; the tab's own padding reaches past its
     * words, so past the keys' end too. ⛔ Not lv_obj_align_to: its inside
     * alignments count from inside the panel's padding, which put the words 20 px
     * in from here on the C1 (Build 650). */
    const lv_coord_t x1 = keys.x2 + TAB_PAD_HOR - width + 1;
    const lv_coord_t y1 = top ? panel.y2 - in - height + 1 : panel.y1 + in;
    lv_area_t frame;
    lv_obj_get_content_coords(lv_obj_get_parent(s_row), &frame);
    lv_obj_set_pos(s_row, x1 - frame.x1, y1 - frame.y1);
}

static void panel_resized(lv_event_t *event) {
    LV_UNUSED(event);
    row_place();
}

static void row_deleted(lv_event_t *event) {
    LV_UNUSED(event);
    s_row = NULL;
    s_panel = NULL;
    s_move = NULL;
}

void keyboard_tabs_place(void) {
    if (s_row == NULL) {
        return;
    }
    move_fill();
    row_place();
}

bool keyboard_tabs_hint_clicked(const lv_obj_t *item, ui_button_t button) {
    if (s_panel == NULL || item == NULL) {
        return false;
    }
    const lv_obj_t *above = item;
    while (above != NULL && above != s_panel) {
        above = lv_obj_get_parent(above);
    }
    if (above == NULL) {
        return false;
    }
    soft_kbd_gp_action_t action;
    switch (button) {
        case UI_BUTTON_A:
            /* The selected key, as Cross presses it: the interface's own Enter does that
             * here too, so the hint sends it as it does anywhere. */
            return false;
        case UI_BUTTON_B:
            soft_keyboard_request_close();
            return true;
        case UI_BUTTON_X:
            action = SOFT_KBD_GP_BACKSPACE;
            break;
        case UI_BUTTON_Y:
            action = SOFT_KBD_GP_SHIFT;
            break;
        case UI_BUTTON_LB:
            action = SOFT_KBD_GP_SPACE;
            break;
        case UI_BUTTON_RB:
            action = SOFT_KBD_GP_LAYOUT;
            break;
        case UI_BUTTON_START:
            action = SOFT_KBD_GP_ENTER;
            break;
        default:
            return true;
    }
    /* Pressed and let go, as the button would be. */
    soft_keyboard_gamepad_shortcut(action, true);
    soft_keyboard_gamepad_shortcut(action, false);
    return true;
}

void keyboard_tabs_create(lv_obj_t *keyboard, lv_obj_t *panel) {
    if (keyboard == NULL || panel == NULL) {
        return;
    }
    /* Not clickable itself: a click between the tabs lands where it would without them.
     * ⛔ START, not END: a row as wide as its content counts only how far its tabs
     * reach to the right, so END packed Move past its left edge and cut it to "top"
     * (Build 645 on the rooted monitor). Where the row sits is row_place()'s job. */
    lv_obj_t *row = lv_obj_create(keyboard);
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, LV_DPX(6), 0);
    s_row = row;
    s_panel = panel;

    s_move = tab_create(row, move_clicked);
    move_fill();

    lv_obj_add_event_cb(row, row_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(panel, panel_resized, LV_EVENT_SIZE_CHANGED, NULL);
    row_place();
}

void keyboard_tabs_fit_name(lv_obj_t *board, const char *name, lv_coord_t width, const lv_font_t **font,
                            lv_point_t *size) {
    if (board == NULL || name == NULL || font == NULL || size == NULL || size->x <= width) {
        return;
    }
    const lv_font_t *tiny = lv_theme_moonlight_get_font_tiny(board);
    if (tiny == NULL) {
        return;
    }
    *font = tiny;
    lv_txt_get_size(size, name, tiny, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
}
