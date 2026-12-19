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

/* ⭐ THE STATS IN FULL WHILE THE MENU IS OPEN (rhoquinn8217, 2026-12-16: "I don't want the
 * stats to show up over the menu when it's turned on. It should remain to the left." and
 * "The stats to the left should never be compact in when menu opens. It should show the
 * full stats"). Upstream builds its stats panel as "Compact stats" says, a bar across the
 * top or the full panel, and the bar stays the bar with the menu open; pinned, it runs
 * over the menu. Here the panel is built as this says: the bar only while the menu is
 * closed, so the menu always has the full panel at the top left, pinned or not. Asked by
 * upstream's lines that read the setting to build, size and place the panel (one-line
 * hooks: ctmbridge/NOTES.md, "The stats while the menu is open"). */
bool bridge_overlay_stats_compact(void);

/* Builds the panel again where the shape it has is not the one the line above asks for,
 * as upstream's own switch does: same parent and place among its siblings, shown or
 * hidden and pinned as it was, the focus on the same button. `bind` is upstream's
 * stats_bind, which connects the new panel's buttons. Called as the menu opens and as it
 * closes. */
void bridge_overlay_stats_reshape(streaming_controller_t *controller, void (*bind)(streaming_controller_t *controller));

/* ⭐ THE COMPACT SWITCH IS WHITE WHILE "Compact stats" IS ON (rhoquinn8217, 2026-12-16:
 * "when switch one is clicked, can you make symbol white instead of gray?"): upstream
 * draws the two marks of its stats panel at half strength unless they are on, and only
 * the pin is ever on, while the stats are pinned. The switch is on now while the setting
 * is, and white as the pin is.
 * ⭐ WITH NO RED BOX BEHIND IT IN THE BAR (rhoquinn8217, 2026-12-18: "the full button when
 * the stats are in compact mode is a red button like the pin button however it shouldn't
 * be. The pin button should be red"): in the bar upstream leaves the look of a button that
 * is on to the theme, which gives it a red box. The pin keeps it.
 * ⭐ AND NO VIOLET RING ON EITHER WHILE THE MENU IS CLOSED, NOR AFTER A CLICK (rhoquinn8217,
 * 2026-12-18: "During the stream there should be no purple hallows"): upstream's switch
 * builds the panel again and focuses the new switch outside any input, and this LVGL gives
 * such a focus the keypad's ring, which then stayed over the stream, and in the menu after a
 * pointer's click on the switch (seen 2026-12-19). In the menu the ring stays where the keys
 * put it: upstream gives it back to a switch the keys had reached. For upstream's two
 * buttons, just made. */
void bridge_overlay_stats_buttons(lv_obj_t *compact_btn, lv_obj_t *pin);

/* ⭐ THE STATS CARD'S THREE STATES (rhoquinn8217, 2026-12-16: "It shouldn't be a toggle. It
 * should cycle through 3 states, off, compact stats and full stats."): what a click on
 * upstream's Stats card does in place of its toggle of the pin, R1's and End's clicks
 * included. Off, then compact (the bar pinned over the game), then full (the full panel
 * pinned), then off. Compact and full are "Compact stats", the setting the panel's switch
 * and Settings turn over too. The card says the state in words after its own: "Stats
 * off", "Stats compact", "Stats full".
 * `bind` is upstream's stats_bind. Called by upstream's handler (one-line hook:
 * ctmbridge/NOTES.md, "The Stats card's three states"). */
void bridge_overlay_stats_cycle(streaming_controller_t *controller, void (*bind)(streaming_controller_t *controller));

/* The Stats card's state, for the control port's `ui`: "off", "compact" or "full", and
 * "none" with no stream menu made. */
const char *bridge_overlay_stats_card(void);

/* ⭐ THE SHORTCUTS PAGE'S BACK BUTTON (rhoquinn8217, 2026-12-16: "shortcuts should have a back
 * button like the bluetooth panel"): the round button this fork's pages have before their
 * title (ui/common/menu_page.h), before upstream's `title` on its Shortcuts page. A click does
 * what Circle does there, closing the page, and so do Circle and L1 while it has the focus.
 * It is reached by the arrows as on this fork's pages: Up from the first row, Down back to
 * it. Upstream's rows, its L1 and its hints are as they were. Called by upstream's view,
 * once its page's title is made (ctmbridge/NOTES.md, "The Shortcuts page's back button"). */
void bridge_overlay_shortcuts_back(streaming_controller_t *controller, lv_obj_t *title);

/* ⭐ THE SAME ON UPSTREAM'S QUICK SETTINGS PAGE, which its 1.6.0 opens from the menu's
 * Settings row: the same kind of page in the same place, so the same button before its
 * title. Circle closes the page as before; no shoulder button opened it, so none closes
 * it. Called by upstream's view, once that page's title is made. */
void bridge_overlay_quick_back(streaming_controller_t *controller, lv_obj_t *title);

/* ⭐ NO "MOUSE MODE" ROW ON THAT PAGE WHILE THE MENU'S MOUSE CARD IS HIDDEN. Upstream's
 * quick settings have a row that turns its virtual mouse on and off, as its Mouse card
 * does. This fork's menu has Desktop Mode in place of that card (rhoquinn8217, 2026-11-11:
 * "I want to replace the full keyboard and virtual mouse buttons with a Desktop Mode
 * button"), and the card does nothing while hidden (2026-12-13). The row would bring the
 * switch back by another door, under Desktop Mode's own use of the virtual mouse. True for
 * the row upstream's page is to leave out: `mouse_row` says whether it is that row. */
bool bridge_overlay_quick_row_hidden(const streaming_controller_t *controller, bool mouse_row);

/* ⭐ A ROW OF UPSTREAM'S PAGES, MADE IN NO FOCUS GROUP (rhoquinn8217, 2026-12-19, of the
 * darker boxes behind the values on upstream's quick settings page: "Fix it"). Upstream
 * makes its Settings and Shortcuts pages' rows while the page is in view, and a button the
 * theme makes joins LVGL's default group as it is made: alone there, it takes the focus,
 * and upstream takes it out at once. The theme's tenth of a second of colour change then
 * runs towards the theme's grey, the colour the row had at that moment, and LVGL paints
 * nothing again when it ends: the row stays grey under upstream's own navy until something
 * on it is drawn again, and a value changed is drawn again alone, in navy, as a box. This
 * makes the row with no default group to join, as this fork's own pages do
 * (ui/common/menu_page.c, button_create, 2026-12-15). Called by upstream's row maker
 * (streaming.view.c, streaming_shortcut_item) in place of lv_btn_create(). */
lv_obj_t *bridge_overlay_row_button(lv_obj_t *list);

/* The stream menu steps aside for a page that stands where it does, and is back as
 * that page closes: the page is a tenth see-through, and the menu's cards showed
 * through it. Only the menu's dock: the overlay it stands on stays, and with it the
 * hold on what reaches the game. Nothing happens with no stream menu made.
 * ⓘ For the Bluetooth Devices page (ui/common/bt_panel.c). The USB Bridge page has
 * its own, by the owner it keeps (ctm_panel.c, ctm_menu_aside). */
void bridge_overlay_menu_aside(bool aside);

#endif /* BRIDGE_OVERLAY_H */
