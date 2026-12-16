/* The Bluetooth Devices panel (its title since 2026-10-29): what the TV has
 * registered, Forget on each
 * and Forget all, and a Search switch that pairs a fresh device and turns
 * itself off (input/bt_pairing.h has the why and the TV's calls).
 *
 * ⭐ WHERE IT OPENS (rhoquinn8217, 2026-10-29, the picture they said "build" to):
 *   - the dashboard: a button in the top bar, after Stream actions and before
 *     Add, Help, Settings and Close, drawn as a Bluetooth mark since
 *     2026-10-29;
 *   - the streaming overlay: a button in the overlay's row, after DS5-USBIP, drawn
 *     as the same mark since 2026-10-30, with the overlay left open behind the
 *     panel, so a bridged controller's presses stay out of the game.
 * ⭐ WHAT IT IS, SINCE 2026-12-15: a page in the look of the stream menu
 * (ui/common/menu_page.h), at the right edge of the screen in both places, as wide
 * as a DualSense Edge's name needs beside its Forget and never narrower than the
 * menu; a longer name ends in "...". Until then a box in colours of its own, in the
 * middle of the dashboard and at the top right over a stream.
 * ⓘ Closing the panel turns the search off. */

#pragma once

#include <stdbool.h>

#include "lvgl.h"
#include "ui/launcher/launcher.controller.h"

/* The dashboard's button, made in the top bar `topbar` in its own place, and
 * styled as the icons beside it. When: as the launcher builds its top bar. */
void bt_panel_topbar_button(launcher_fragment_t *launcher, lv_obj_t *topbar);

/* The Bluetooth mark, drawn in the middle of `parent`, `box` wide and high.
 * `points` is six points the line goes on reading, so it must outlive the mark. */
lv_obj_t *bt_panel_mark(lv_obj_t *parent, lv_point_t *points, lv_coord_t box, lv_color_t colour);

/* Open the panel, at the right edge: over the dimmed dashboard, or over a stream
 * with the picture left as it is and the stream menu put aside under it.
 * Nothing happens if it is open already. */
void bt_panel_open(bool over_stream);

/* Close it, and turn the search off with it. */
void bt_panel_close(void);

/* Whether it is open. */
bool bt_panel_shown(void);
