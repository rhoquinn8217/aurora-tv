#include "button_hint.h"
#include "pad_hint.h"

#include "app.h"
#include "app_settings.h"

#include <stdint.h>

#define CAP_BG 0x1C1F26
#define BUMPER_BG 0x2A2E37
#define HINT_TEXT 0xC8CCD4

typedef struct {
    const char *letter;
    uint32_t color;
} face_t;

static const face_t xbox_faces[] = {
        {"A", 0x5DC21E},
        {"B", 0xE8403A},
        {"X", 0x3A8BF0},
        {"Y", 0xF2C318},
};

/* Cross, circle, square, triangle, in the colours of the symbols on a DualShock. */
static const face_t ps_faces[] = {
        {"Cross", 0x7CB2E8},
        {"Circle", 0xFF6B6B},
        {"Square", 0xE29AC8},
        {"Triangle", 0x40D9A8},
};

/* A Switch Pro Controller's buttons are all the same colour. */
#define NINTENDO_FACE 0xF2F4F8
#define NEUTRAL_RING 0x4B5060

static controller_family_t family(void) {
    if (app_configuration == NULL) {
        return CONTROLLER_FAMILY_XBOX;
    }
    if (pad_hint_forced() >= 0) { return (controller_family_t) pad_hint_forced(); }   /* This fork: on Auto, a set forced for a picture of it (the control port's "numpad"); see pad_hint.h. */
    return controller_family_resolve(app_configuration->controller_layout,
                                     global != NULL ? global->input.last_used_family : CONTROLLER_FAMILY_XBOX);
}

controller_family_t button_hint_family(void) {
    return family();
}

bool button_hint_labels_crossed(void) {
    return global != NULL && controller_labels_crossed(family(), global->input.last_used_gamepad >= 0,
                                                       global->input.last_used_family);
}

/* Swap ABXY puts B where A was, and so on. Labels that differ from SDL's names do the same, and
 * both at once cancel out. */
static bool faces_crossed(void) {
    bool swapped = app_configuration != NULL && app_configuration->swap_abxy;
    return swapped != button_hint_labels_crossed();
}

/* The face button whose label does this. */
static ui_button_t physical_button(ui_button_t button) {
    if (!faces_crossed()) {
        return button;
    }
    switch (button) {
        case UI_BUTTON_A:
            return UI_BUTTON_B;
        case UI_BUTTON_B:
            return UI_BUTTON_A;
        case UI_BUTTON_X:
            return UI_BUTTON_Y;
        case UI_BUTTON_Y:
            return UI_BUTTON_X;
        default:
            return button;
    }
}

/* Name of a bumper or Start in a layout. */
static const char *cap_name(controller_family_t layout, ui_button_t button) {
    static const char *const names[][3] = {
            [CONTROLLER_FAMILY_XBOX] = {"LB", "RB", "Start"},
            [CONTROLLER_FAMILY_PLAYSTATION] = {"L1", "R1", "Options"},
            [CONTROLLER_FAMILY_NINTENDO] = {"L", "R", "+"},
    };
    return names[layout][button - UI_BUTTON_LB];
}

const char *button_hint_name(ui_button_t button) {
    controller_family_t layout = family();
    button = physical_button(button);
    switch (button) {
        case UI_BUTTON_A:
        case UI_BUTTON_B:
        case UI_BUTTON_X:
        case UI_BUTTON_Y:
            return layout == CONTROLLER_FAMILY_PLAYSTATION ? ps_faces[button].letter : xbox_faces[button].letter;
        case UI_BUTTON_LB:
        case UI_BUTTON_RB:
        case UI_BUTTON_START:
            return cap_name(layout, button);
        default:
            return "";
    }
}

static void draw_text(lv_draw_ctx_t *ctx, const lv_area_t *area, const lv_font_t *font, lv_color_t color,
                      const char *text) {
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = font;
    dsc.color = color;
    dsc.align = LV_TEXT_ALIGN_CENTER;
    lv_coord_t h = lv_font_get_line_height(font);
    lv_area_t text_area = *area;
    text_area.y1 = (lv_coord_t) ((area->y1 + area->y2 + 1 - h) / 2);
    text_area.y2 = (lv_coord_t) (text_area.y1 + h - 1);
    lv_draw_label(ctx, &dsc, &text_area, text, NULL);
}

/* Only filled rectangles, circles and polygons: the paths the rest of the UI (and the keyboard's
 * arrows) already draw with LVGL's SDL renderer. Its line drawing (round-capped line textures
 * made on the fly) crashed the app on the TV, so no lv_draw_line here. Outlines are a filled
 * shape in the symbol's colour with a smaller one in the cap's colour on top. */
static void fill_rect(lv_draw_ctx_t *ctx, lv_coord_t x1, lv_coord_t y1, lv_coord_t x2, lv_coord_t y2,
                      lv_coord_t radius, lv_color_t color) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_COVER;
    rect.bg_color = color;
    rect.radius = radius;
    lv_area_t area = {x1, y1, x2, y2};
    lv_draw_rect(ctx, &rect, &area);
}

static void fill_polygon(lv_draw_ctx_t *ctx, const lv_point_t *points, uint16_t count, lv_color_t color) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_COVER;
    rect.bg_color = color;
    lv_draw_polygon(ctx, &rect, points, count);
}

/* A bar of the cross from (ax, ay) to (bx, by) along a diagonal, k * sqrt(2) pixels thick
 * (k = 3: 4.2). The points are pixels' corners, as every polygon's are. */
static void fill_diagonal(lv_draw_ctx_t *ctx, lv_coord_t ax, lv_coord_t ay, lv_coord_t bx, lv_coord_t by,
                          lv_coord_t k, lv_color_t color) {
    /* Offset perpendicular to a 45-degree bar: k/2 along (sy, -sx), which keeps the same winding
     * for both bars; an offset along the bar gives a polygon with no area, which is how the
     * second bar of the cross went missing. An odd k has no whole half: each end then moves half
     * a pixel out along the bar (o), which keeps both sides at 45 degrees, the ends square and
     * the bar on its diagonal. (This fork, 2026-12-19: the offset was t * 7 / 20 rounded down,
     * 1 px, so the bars were 2.8 px beside the 4 or 5 px stroke of the other three symbols.) */
    lv_coord_t sx = bx > ax ? 1 : -1, sy = by > ay ? 1 : -1;
    lv_coord_t o = (lv_coord_t) (k & 1);
    lv_point_t p[4] = {
            {(lv_coord_t) (ax + (k * sy - o * sx) / 2), (lv_coord_t) (ay + (-k * sx - o * sy) / 2)},
            {(lv_coord_t) (bx + (k * sy + o * sx) / 2), (lv_coord_t) (by + (-k * sx + o * sy) / 2)},
            {(lv_coord_t) (bx + (-k * sy + o * sx) / 2), (lv_coord_t) (by + (k * sx + o * sy) / 2)},
            {(lv_coord_t) (ax + (-k * sy - o * sx) / 2), (lv_coord_t) (ay + (k * sx - o * sy) / 2)},
    };
    fill_polygon(ctx, p, 4, color);
}

static void draw_ps_symbol(lv_draw_ctx_t *ctx, const lv_area_t *area, ui_button_t button, lv_color_t color,
                           lv_color_t bg) {
    lv_coord_t size = lv_area_get_width(area);
    /* The cap's middle is the pixel (cx, cy) when its size is odd, and the corner below and right
     * of it when the size is even (e = 1), as it usually is. So a box runs from cx - n to
     * cx + n + e, and a polygon, whose points are pixels' corners, from cx - n + e to cx + n + 1.
     * (This fork, 2026-12-19: drawn about cx alone, every symbol sat half a pixel up and to the
     * left on an even cap, and the cross and the triangle a whole pixel.) */
    lv_coord_t cx = (lv_coord_t) (area->x1 + (size - 1) / 2), cy = (lv_coord_t) (area->y1 + (size - 1) / 2);
    lv_coord_t e = (lv_coord_t) ((size & 1) == 0);
    lv_coord_t r = (lv_coord_t) (size * 24 / 100);
    lv_coord_t stroke = (lv_coord_t) LV_MAX(2, size / 10);
    if (r <= stroke) {
        return;
    }
    switch (button) {
        case UI_BUTTON_A: { /* cross */
            /* As thick as the others' stroke, to the nearest k * sqrt(2) that fill_diagonal draws,
             * with arms an eighth shorter than the circle's radius, so the thicker cross is no
             * wider than the circle (this fork's own marks drew it so). */
            lv_coord_t k = (lv_coord_t) LV_MAX(1, (stroke * 1000 + 707) / 1414);
            lv_coord_t arm = (lv_coord_t) (r - r / 8);
            lv_coord_t x1 = (lv_coord_t) (cx - arm + e), x2 = (lv_coord_t) (cx + arm + 1);
            lv_coord_t y1 = (lv_coord_t) (cy - arm + e), y2 = (lv_coord_t) (cy + arm + 1);
            fill_diagonal(ctx, x1, y1, x2, y2, k, color);
            fill_diagonal(ctx, x1, y2, x2, y1, k, color);
            break;
        }
        case UI_BUTTON_B: /* circle */
            fill_rect(ctx, (lv_coord_t) (cx - r), (lv_coord_t) (cy - r), (lv_coord_t) (cx + r + e),
                      (lv_coord_t) (cy + r + e), LV_RADIUS_CIRCLE, color);
            fill_rect(ctx, (lv_coord_t) (cx - r + stroke), (lv_coord_t) (cy - r + stroke),
                      (lv_coord_t) (cx + r - stroke + e), (lv_coord_t) (cy + r - stroke + e), LV_RADIUS_CIRCLE, bg);
            break;
        case UI_BUTTON_X: { /* square */
            /* A side about nine tenths of the circle's width, as this fork's own marks have it.
             * (This fork, 2026-12-19: upstream's r * 9 / 10 was five sixths, and looked small.) */
            lv_coord_t s = (lv_coord_t) ((r * 10 + 5) / 11);
            fill_rect(ctx, (lv_coord_t) (cx - s), (lv_coord_t) (cy - s), (lv_coord_t) (cx + s + e),
                      (lv_coord_t) (cy + s + e), 0, color);
            fill_rect(ctx, (lv_coord_t) (cx - s + stroke), (lv_coord_t) (cy - s + stroke),
                      (lv_coord_t) (cx + s - stroke + e), (lv_coord_t) (cy + s - stroke + e), 0, bg);
            break;
        }
        default: { /* triangle */
            /* Equilateral and a little wider than the circle, as this fork's own marks draw it,
             * with its centre of weight (two thirds of the way down from the apex) on the cap's
             * middle. (This fork, 2026-12-19: upstream's was as wide as the circle and flatter,
             * and looked small beside it.) The apex: one corner on an even cap; on an odd one a
             * pixel wide, the fourth point, which an even cap leaves out. */
            lv_coord_t w = (lv_coord_t) (r + r / 4);
            lv_coord_t height = (lv_coord_t) (((2 * w + 1 - e) * 866 + 500) / 1000);
            lv_coord_t top = (lv_coord_t) (cy + e - (2 * height + 1) / 3), bottom = (lv_coord_t) (top + height);
            lv_coord_t left = (lv_coord_t) (cx - w + e), right = (lv_coord_t) (cx + w + 1);
            uint16_t points = (uint16_t) (e ? 3 : 4);
            lv_point_t outer[4] = {{(lv_coord_t) (cx + 1), top}, {right, bottom}, {left, bottom}, {cx, top}};
            fill_polygon(ctx, outer, points, color);
            /* The inner triangle: the outer one pulled in by the stroke, twice at the apex, once at
             * the base and sqrt(3) times across at the base's corners, so all three sides are as
             * thick as the circle's ring. */
            lv_coord_t in = stroke, across = (lv_coord_t) ((stroke * 1732 + 500) / 1000);
            lv_point_t inner[4] = {{(lv_coord_t) (cx + 1), (lv_coord_t) (top + in * 2)},
                                   {(lv_coord_t) (right - across), (lv_coord_t) (bottom - in)},
                                   {(lv_coord_t) (left + across), (lv_coord_t) (bottom - in)},
                                   {cx, (lv_coord_t) (top + in * 2)}};
            if (inner[1].x > inner[2].x && inner[1].y > inner[0].y) {
                fill_polygon(ctx, inner, points, bg);
            }
            break;
        }
    }
}

static void cap_draw(lv_event_t *e) {
    lv_obj_t *cap = lv_event_get_target(e);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
    ui_button_t button = physical_button((ui_button_t) (uintptr_t) lv_event_get_user_data(e));
    const lv_font_t *font = lv_theme_get_font_small(cap);
    lv_area_t area;
    lv_obj_get_coords(cap, &area);

    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_COVER;

    if (button <= UI_BUTTON_Y) {
        /* The face caps are square: draw the circle in the middle of the object. */
        lv_coord_t size = LV_MIN(lv_area_get_width(&area), lv_area_get_height(&area));
        lv_area_t circle = area;
        circle.x1 = (lv_coord_t) (area.x1 + (lv_area_get_width(&area) - size) / 2);
        circle.x2 = (lv_coord_t) (circle.x1 + size - 1);
        circle.y1 = (lv_coord_t) (area.y1 + (lv_area_get_height(&area) - size) / 2);
        circle.y2 = (lv_coord_t) (circle.y1 + size - 1);
        controller_family_t layout = family();
        bool ps = layout == CONTROLLER_FAMILY_PLAYSTATION;
        bool nintendo = layout == CONTROLLER_FAMILY_NINTENDO;
        lv_color_t color = lv_color_hex(ps ? ps_faces[button].color
                                           : nintendo ? NINTENDO_FACE : xbox_faces[button].color);
        rect.radius = LV_RADIUS_CIRCLE;
        rect.bg_color = lv_color_hex(CAP_BG);
        rect.border_width = LV_DPX(2);
        rect.border_color = ps || nintendo ? lv_color_hex(NEUTRAL_RING) : color;
        rect.border_opa = LV_OPA_COVER;
        lv_draw_rect(ctx, &rect, &circle);
        if (ps) {
            draw_ps_symbol(ctx, &circle, button, color, lv_color_hex(CAP_BG));
        } else {
            draw_text(ctx, &circle, font, color, xbox_faces[button].letter);
        }
    } else {
        rect.radius = LV_DPX(6);
        rect.bg_color = lv_color_hex(BUMPER_BG);
        lv_draw_rect(ctx, &rect, &area);
        draw_text(ctx, &area, font, lv_color_white(), button_hint_name(button));
    }
}

void button_hint_draw_face(lv_draw_ctx_t *ctx, const lv_area_t *circle, int face, bool lit, const lv_font_t *font) {
    if (face < 0 || face > 3) {
        return;
    }
    controller_family_t layout = family();
    bool ps = layout == CONTROLLER_FAMILY_PLAYSTATION;
    bool nintendo = layout == CONTROLLER_FAMILY_NINTENDO;
    lv_color_t color = lv_color_hex(ps ? ps_faces[face].color : nintendo ? NINTENDO_FACE : xbox_faces[face].color);
    lv_color_t bg = lit ? lv_color_mix(color, lv_color_hex(CAP_BG), LV_OPA_50) : lv_color_hex(CAP_BG);
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_opa = LV_OPA_COVER;
    rect.radius = LV_RADIUS_CIRCLE;
    rect.bg_color = bg;
    rect.border_width = lit ? LV_DPX(4) : LV_DPX(2);
    rect.border_color = lit ? lv_color_white() : ps || nintendo ? lv_color_hex(NEUTRAL_RING) : color;
    rect.border_opa = LV_OPA_COVER;
    lv_draw_rect(ctx, &rect, circle);
    if (ps) {
        draw_ps_symbol(ctx, circle, (ui_button_t) face, lit ? lv_color_white() : color, bg);
    } else {
        draw_text(ctx, circle, font, lit ? lv_color_white() : color, xbox_faces[face].letter);
    }
}

/* Wide enough for the longest name in any layout, so switching never needs a relayout. */
static lv_coord_t cap_width(const lv_font_t *font, ui_button_t button, lv_coord_t height) {
    if (button <= UI_BUTTON_Y) {
        return height;
    }
    lv_coord_t widest = 0;
    for (int i = CONTROLLER_FAMILY_XBOX; i <= CONTROLLER_FAMILY_NINTENDO; i++) {
        lv_point_t size;
        lv_txt_get_size(&size, cap_name((controller_family_t) i, button), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        widest = LV_MAX(widest, size.x);
    }
    return (lv_coord_t) (widest + LV_DPX(12));
}

lv_obj_t *button_hint_cap(lv_obj_t *parent, ui_button_t button) {
    const lv_font_t *font = lv_theme_get_font_small(parent);
    lv_coord_t size = (lv_coord_t) (lv_font_get_line_height(font) + LV_DPX(6));

    lv_obj_t *cap = lv_obj_create(parent);
    lv_obj_remove_style_all(cap);
    lv_obj_clear_flag(cap, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    /* Swap ABXY can turn a face into another, but never a face into a bumper. */
    lv_obj_set_size(cap, cap_width(font, button, size), size);
    lv_obj_add_event_cb(cap, cap_draw, LV_EVENT_DRAW_MAIN, (void *) (uintptr_t) button);
    pad_hint_cap_made(cap, button);   /* This fork: the cap of the pad in hand, or a keyboard's key, in place of this drawing; see pad_hint.h. */
    return cap;
}

void button_hint_refresh_all(void) {
    lv_disp_t *disp = lv_disp_get_default();
    if (disp == NULL) {
        return;
    }
    lv_obj_invalidate(lv_disp_get_scr_act(disp));
    lv_obj_invalidate(lv_disp_get_layer_top(disp));
    lv_obj_invalidate(lv_disp_get_layer_sys(disp));
}

void button_hint_sync(void) {
    static int drawn = -1;
    int wanted = ((int) family() << 1) | (faces_crossed() ? 1 : 0);
    if (wanted == drawn) {
        return;
    }
    drawn = wanted;
    button_hint_refresh_all();
}

lv_obj_t *button_hint_bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_remove_style_all(bar);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(bar, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bar, LV_DPX(18), 0);
    return bar;
}

lv_obj_t *button_hint_bar_add(lv_obj_t *bar, ui_button_t button, const char *label) {
    lv_obj_t *item = lv_obj_create(bar);
    lv_obj_remove_style_all(item);
    lv_obj_clear_flag(item, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(item, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(item, LV_DPX(6), 0);

    button_hint_cap(item, button);
    lv_obj_t *text = lv_label_create(item);
    lv_obj_set_style_text_font(text, lv_theme_get_font_small(bar), 0);
    lv_obj_set_style_text_color(text, lv_color_hex(HINT_TEXT), 0);
    lv_label_set_text(text, label);
    pad_hint_item_made(item, button);   /* This fork: a pointer's click on the hint does what it says. Why: ctmbridge/NOTES.md, "The hints: a keyboard's keys, and a pointer's click". */
    return text;
}
