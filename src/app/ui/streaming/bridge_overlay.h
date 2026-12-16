/* The in-game menu's cards of this fork's: Desktop Mode (desktop_mode.h, 2026-11-11),
 * with a check while it is on; USB Bridge, which opens the panel (ctm_panel.h);
 * DS5-USBIP, which asks the USB server on the host for its settings window; and
 * Bluetooth, which opens the Bluetooth Devices panel (ui/common/bt_panel.h,
 * 2026-10-29).
 *
 * ⭐ CARDS IN UPSTREAM'S PANEL SINCE ITS v1.4.0 (rhoquinn8217, 2026-12-13, of two
 * pictures: "A"). Upstream replaced the row of buttons along the bottom with a panel on
 * the right: cards two to a row, then Settings, Disconnect and Quit game. These four
 * are the first of its cards, in its cards' look, and upstream's Shortcuts and Stats
 * follow them. Until then they were buttons in that row, first to fourth since
 * 2026-11-11.
 *
 * ⭐ UPSTREAM'S KEYBOARD AND MOUSE CARDS ARE HIDDEN, Desktop Mode taking their place as
 * it took the place of the two buttons they were (2026-11-11); Square opens the Full
 * Keyboard in Desktop Mode. Hidden rather than removed, so that upstream's files stay
 * as it wrote them. ⭐ And hidden, they do nothing (rhoquinn8217, 2026-12-13, of Y and
 * X, the buttons upstream's menu gives the two: "do nothing while hidden"): not by
 * those buttons, not by the remote's blue and green keys, which upstream sends to the
 * middle of each card, and the focus never rests on one.
 *
 * ⭐ USB Bridge and DS5-USBIP are HIDDEN RATHER THAN ABSENT when device bridging is
 * switched off. The cards after them close up, and the arrows follow the cards that
 * are shown. Bluetooth is always shown: pairing to the TV is not bridging.
 *
 * ⭐ A CHECK ON DESKTOP MODE WHILE IT IS ON: a white circle with a green check at the
 * card's top right, where upstream's cards name their button, and the card in the
 * theme's violet, as upstream's Stats card is filled while the stats are pinned. The
 * check is the one upstream's Virtual Mouse button had from 2026-10-28 until Desktop
 * Mode replaced it.
 * ⭐ AND THE SAME CHECK ON UPSTREAM'S STATS CARD WHILE THE STATS ARE PINNED
 * (rhoquinn8217, 2026-12-16: "stats needs a checkbox like our Desktop Mode button"), left
 * of its R1, which stays: drawn with the card, so it follows the card's own on state
 * wherever upstream changes it.
 *
 * ⓘ ONE LINE IN UPSTREAM'S FILES makes all of this: the call in streaming.view.c, right
 * after upstream's own four cards. Nothing is in its controller. The arrows are taken
 * on the menu before upstream's handler sees them (LVGL's LV_EVENT_PREPROCESS), a click
 * on a hidden card is stopped the same way, and a focus upstream's own code puts on a
 * hidden card moves on to the first card shown. */

#ifndef BRIDGE_OVERLAY_H
#define BRIDGE_OVERLAY_H

#include <stdbool.h>

#include "lvgl.h"

#include "streaming.controller.h"

/* Makes the four cards first in `cards`, the box that holds the menu's cards, and
 * connects them; hides upstream's Keyboard and Mouse cards; and gives upstream's
 * Shortcuts and Stats, the last two made when this is called, the same height and
 * their place after these in the focus order. */
void bridge_overlay_cards_create(streaming_controller_t *controller, lv_obj_t *cards);

/* Where upstream's stats panel is on the screen while it is shown, in the menu or pinned
 * over the stream; false when it is not shown. Since upstream v1.4.0 the panel sits at
 * the top left, where this fork's lists are (lock_numpad.c), which keep clear of it. */
bool bridge_overlay_stats_area(lv_area_t *area);

/* The stream menu steps aside for a page that stands where it does, and is back as
 * that page closes: the page is a tenth see-through, and the menu's cards showed
 * through it. Only the menu's dock: the overlay it stands on stays, and with it the
 * hold on what reaches the game. Nothing happens with no stream menu made.
 * ⓘ For the Bluetooth Devices page (ui/common/bt_panel.c). The USB Bridge page has
 * its own, by the owner it keeps (ctm_panel.c, ctm_menu_aside). */
void bridge_overlay_menu_aside(bool aside);

#endif /* BRIDGE_OVERLAY_H */
