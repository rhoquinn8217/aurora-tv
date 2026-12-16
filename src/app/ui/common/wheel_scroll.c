/* The wheel scrolls the list under the pointer. The why is in the header. */

#include "wheel_scroll.h"

#include <SDL.h>

#include "logging.h"
#include "lv_gridview.h"

/* A turn's notches come closer together than this: one line in the log per turn. */
#define WHEEL_LOG_GAP_MS 1500

/* The nearest of `obj` and its parents that scrolls up and down and has more to show
 * (upstream's own test, wheel_handle_scrollable), or NULL. NULL inside the game grid
 * too, which upstream pages. */
static lv_obj_t *list_of(lv_obj_t *obj) {
    for (; obj != NULL; obj = lv_obj_get_parent(obj)) {
        if (lv_obj_check_type(obj, &lv_gridview_class)) {
            return NULL;
        }
        if (lv_obj_has_flag(obj, LV_OBJ_FLAG_SCROLLABLE) && (lv_obj_get_scroll_dir(obj) & LV_DIR_VER)
            && lv_obj_get_scroll_top(obj) + lv_obj_get_scroll_bottom(obj) > 0) {
            return obj;
        }
    }
    return NULL;
}

bool wheel_scroll_under_pointer(lv_indev_t *pointer, int wheel_y) {
    if (pointer == NULL || wheel_y == 0) {
        return false;
    }
    lv_point_t point;
    lv_indev_get_point(pointer, &point);
    /* What is on top first: Settings over a stream is on the top layer. */
    lv_obj_t *under = lv_indev_search_obj(lv_layer_top(), &point);
    if (under == NULL) {
        under = lv_indev_search_obj(lv_scr_act(), &point);
    }
    lv_obj_t *list = list_of(under);

    static Uint32 s_turn_at = 0;
    const Uint32 now = SDL_GetTicks();
    if (s_turn_at == 0 || now - s_turn_at > WHEEL_LOG_GAP_MS) {
        commons_log_info("Input", "Wheel %+d at %d,%d: %s", wheel_y, (int) point.x, (int) point.y,
                         list != NULL ? "scrolling the list under the pointer"
                                      : "no list under the pointer, upstream's own way");
    }
    s_turn_at = now;

    if (list == NULL) {
        return false;
    }
    /* Upstream's step and direction: up toward the top. */
    const lv_coord_t step = LV_MAX(lv_dpx(48), lv_obj_get_height(list) / 6);
    lv_obj_scroll_by_bounded(list, 0, wheel_y > 0 ? step : -step, LV_ANIM_OFF);
    return true;
}
