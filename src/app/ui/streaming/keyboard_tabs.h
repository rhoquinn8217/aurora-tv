/* The stream's on-screen keyboard has a tab at its edge: Move.
 *
 * ⭐ MOVE (rhoquinn8217, 2026-11-06, of the button that switches its place: "yes,
 * make it clickable"). Create moves the keyboard between the bottom of the screen
 * and the top (keyboard_place.h), and a line beside the keys said so. That line
 * is this tab now: a click moves the keyboard as Create does. It shows with no
 * controller connected too, without Create's mark then.
 *
 * ⓘ WHERE (their picture, the same day): at the right end, its right end over the
 * keys' right end, on the side that faces the middle of the screen: above the keys
 * while the keyboard is at the bottom, below them while it is at the top.
 *
 * ⭐ NO BOX (rhoquinn8217, the same day: "can you have them floating and not
 * inside of a button?"). A tab is its mark and its words alone, on the panel, in
 * the strip between the panel's edge and the keys, so they read over any picture.
 * Its padding stays as the target a pointer aims at, and a press turns it purple.
 *
 * ⓘ THERE WAS A CLOSE TAB BESIDE IT, until upstream's 1.6.0 (rhoquinn8217,
 * 2026-10-23: "for gui's aurora-tv on screen keyboard add a button to close it";
 * its keyboard then closed with the remote's Back or a pad's Circle alone, and a
 * pointer had no way out). Upstream's full-size keyboard of 1.6.0 has a Close key
 * of its own, at the right end of its top row, where that tab sat, and its line of
 * hints, which a pointer can click here (ui/common/pad_hint.h), names Circle for
 * it. So the tab is gone, and with it the fix for the two purple halos on the old
 * keyboard's selected key (2026-11-07): the new one draws its keys itself.
 *
 * ⓘ A click on the picture does NOT close the keyboard, on purpose (rhoquinn8217,
 * 2026-10-23): keys are clicked with the remote's pointer, and a click that missed
 * a key would close the keyboard and force it open again, often.
 *
 * ⭐ THE KEYBOARD'S OWN HINTS, CLICKED (keyboard_tabs_hint_clicked). Upstream's
 * keyboard of 1.6.0 names its buttons in a line of hints under the keys, and this
 * fork's hints do what they say when a pointer clicks them (ui/common/pad_hint.h).
 * Anywhere else a hint sends the key the interface reads as its button: Esc for
 * Circle, Delete for Square. On the keyboard the buttons are not those keys: Square
 * is Backspace, Triangle latches Shift, L1 types a space, R1 switches the layout,
 * Options is Enter and Circle closes it (lvgl/input/lv_drv_sdl_key.c), and a key
 * sent while it is open goes to the PC. So a click on one of its hints does what
 * the button does there, through the keyboard itself.
 *
 * ⭐ A KEY'S NAME TOO LONG FOR ITS KEY (keyboard_tabs_fit_name; rhoquinn8217,
 * 2026-12-19, shown "Pause", "Home" and "NumLk" wrapped on the C1 and a mockup of them
 * smaller on one line: "fix it"). Upstream draws a name of more than two letters in
 * the small font and does not measure it again: on the C1 those three are wider than
 * their keys in it, so their end went to a second line, under the key and cut off. A
 * name still too wide is drawn in three quarters of the small size (util/font.h), on one
 * line; a name that fits is drawn as upstream chose. */

#pragma once

#include <stdbool.h>

#include "lvgl.h"

#include "ui/common/button_hint.h"

/* For upstream's keyboard (soft_keyboard.c), once it has made its full-screen
 * container and the panel that holds the keys. */
void keyboard_tabs_create(lv_obj_t *keyboard, lv_obj_t *panel);

/* To the edge that faces the middle now, with the words for where it goes next
 * (keyboard_place.c, after each move). Nothing while no keyboard is up. */
void keyboard_tabs_place(void);

/* For ui/common/pad_hint.c: a hint was clicked. True when `item` is one of the
 * keyboard's own, and what its button does on the keyboard is done; false for any
 * other hint, and for the keyboard's Cross, which the interface's Enter presses. */
bool keyboard_tabs_hint_clicked(const lv_obj_t *item, ui_button_t button);

/* For upstream's keyboard (soft_keyboard.c, kbd_draw), once it has chosen a key's font
 * and measured `name` in it: a name wider than `width`, the key's own, where LVGL would
 * wrap it, gets the tiny font, and `size` its size in that (the header). Nothing changes
 * for a name that fits. ⓘ Not upstream's own room, 4 px less: "ScrLk", "PgUp" and
 * "PgDn" are wider than that and still fit on one line, and stay as they were. */
void keyboard_tabs_fit_name(lv_obj_t *board, const char *name, lv_coord_t width, const lv_font_t **font,
                            lv_point_t *size);
