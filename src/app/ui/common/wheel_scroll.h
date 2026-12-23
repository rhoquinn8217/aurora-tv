/* A mouse's wheel and the remote's scroll move the list under the pointer.
 *
 * rhoquinn8217, 2026-12-16: "scrolling doesn't work on the settings window when it is
 * opened above the stream." Down moved that list to its end; the wheel did not move it.
 *
 * Upstream's wheel (lvgl/input/lv_sdl_drv_wheel_input.c) scrolls the list that holds
 * the FOCUSED row, and otherwise moves the focus. ➡️ Before that, this fork's scrolls
 * the list UNDER THE POINTER, as a browser does: what a person with a mouse in hand
 * expects, wherever the focus is. ONE line in upstream's file, after its game grid and
 * before its focused list. With nothing under the pointer that scrolls, or with the
 * game grid there (upstream pages it), upstream's own ways go on as before.
 *
 * ⚠️ Why upstream's way left that list still is not known yet. ➡️ One line in the log
 * per turn of the wheel says what this did, so a test tells a turn that never reached
 * the interface from one that found nothing to scroll. */

#pragma once

#include <stdbool.h>

#include "lvgl.h"

/* The wheel turned `wheel_y` notches (SDL's sign: up is positive). True when it scrolled
 * the list under `pointer`'s last point. */
bool wheel_scroll_under_pointer(lv_indev_t *pointer, int wheel_y);
