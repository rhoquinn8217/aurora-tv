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

#include <SDL.h>

#include "lvgl.h"

#include "streaming.controller.h"

/* Makes the four cards first in `cards`, the box that holds the menu's cards, and
 * connects them; hides upstream's Keyboard and Mouse cards; and gives upstream's
 * Shortcuts and Stats, the last two made when this is called, the same height and
 * their place after these in the focus order. */
void bridge_overlay_cards_create(streaming_controller_t *controller, lv_obj_t *cards);

/* ⭐ UPSTREAM'S "ON-SCREEN LOG" ROW AND ITS SETTINGS ROW SIDE BY SIDE ON A SHORT SCREEN.
 * Upstream's 1.7.0 put a row under its cards that shows and hides its log panel, and
 * made its cards and rows smaller to fit it: its menu nearly fills a screen 480 units
 * tall. This fork's menu has a third row of cards. On a 16:9 screen (540 tall) all of it
 * still fits. On a wider one (480 tall) it does not, by 32 units, so there the two rows
 * share one: the log row at the left, Settings at the right, each half as wide. Both
 * stay upstream's own buttons, moved into a row made where the log row was.
 * Called by upstream's view once both rows are made (one-line hook: ctmbridge/NOTES.md,
 * "The menu's two rows on a short screen"). */
void bridge_overlay_rows_create(streaming_controller_t *controller);

/* ⭐ THE KEY'S THIRD ENTRY, AND OPTIONS IN THE MENU: THE TV CURSOR FOR THE CONTROLLERS
 * (rhoquinn8217, 2026-12-23, asking for "a quick way to toggle it on or off" with the
 * menu full of buttons, and of a third entry in the key at the bottom of the menu: "A
 * but use the options button instead."). input/tv_cursor.h says what is switched, and
 * that it is not the TV's own switch.
 *   - _hints_create(): after upstream's two entries in `hints`, the main page's key:
 *     Options' mark and "TV cursor", green while it is on for the controllers and dim
 *     while it is not. A click on it switches it. Called by upstream's view once its
 *     two entries are made.
 *   - _pad_start(): a controller's Options (Menu on an Xbox pad) tapped while the
 *     menu's own page has the buttons switches it too: down with nothing else held and
 *     up again within TV_CURSOR_PADS_TAP_MS, as over the stream. Upstream's menu has
 *     no use for that button, so its key reader hands every button it does not know
 *     here, and nothing is taken from it. A bridged controller's reaches the menu as
 *     any other's.
 * One line each in upstream's files (ctmbridge/NOTES.md, "The menu's TV cursor entry"). */
void bridge_overlay_hints_create(streaming_controller_t *controller, lv_obj_t *hints);

void bridge_overlay_pad_start(const SDL_Event *event);

/* By how many pixels the menu's main page is taller than its screen: 0 when all of it
 * fits, and -1 with no stream menu made. For the control port's `ui` (menu_over=), so
 * that a set nobody is at can be checked after upstream adds a row. */
int bridge_overlay_menu_over(void);

/* Where upstream's stats panel is on the screen while it is shown, in the menu or pinned
 * over the stream; false when it is not shown. Since upstream v1.4.0 the panel sits at
 * the top left, where this fork's lists are (lock_numpad.c), which keep clear of it. */
bool bridge_overlay_stats_area(lv_area_t *area);

/* ⭐ THE STATS IN FULL WHILE THE MENU IS OPEN (rhoquinn8217, 2026-12-16: "I don't want the
 * stats to show up over the menu when it's turned on. It should remain to the left." and
 * "The stats to the left should never be compact in when menu opens. It should show the
 * full stats"). Upstream builds its stats panel as its setting says ("Statistics style"
 * since its 1.7.0: the full panel, a bar across the screen, or a small pill; "Compact
 * stats" before that), and a bar stays a bar with the menu open; pinned, the panel is
 * placed over the menu. Here the panel is the setting's only while the menu is closed:
 * the menu always has the full panel, pinned or not, and beside the menu, never over it
 * (in the place "Statistics position" names, moved clear of the menu as upstream moves a
 * panel that is not pinned). Three calls, for upstream's lines that read the setting to
 * build, style, size and place the panel (one-line hooks: ctmbridge/NOTES.md, "The stats
 * while the menu is open"):
 *   - _style(): the style the panel is to have now, upstream's STATS_STYLE_*: Detailed
 *     while the menu is open, else the setting;
 *   - _build(): the same, and noted as the style the panel is built in: the first line
 *     of upstream's streaming_stats_create();
 *   - _built(): the style it was last built in, for everything that sizes, places or
 *     fills the panel as it stands. */
int bridge_overlay_stats_style(void);

int bridge_overlay_stats_build(void);

int bridge_overlay_stats_built(void);

/* The style the panel stands in, for the control port's `ui` (stats_style=): "micro",
 * "compact" or "full", and "none" with no stream menu made. ⓘ Beside stats_card=, which
 * says the setting: with the menu open the two differ, and that is the rule above. */
const char *bridge_overlay_stats_panel(void);

/* Builds the panel again where the style it was built in is not the one _style() asks
 * for, as upstream's own switch does: same parent and place among its siblings, shown or
 * hidden and pinned as it was, the focus on the same button. `bind` is upstream's
 * stats_bind, which connects the new panel's buttons. Called as the menu opens and as it
 * closes. */
void bridge_overlay_stats_reshape(streaming_controller_t *controller, void (*bind)(streaming_controller_t *controller));

/* ⭐ THE COMPACT SWITCH IS WHITE WHILE "Compact stats" IS ON (rhoquinn8217, 2026-12-16:
 * "when switch one is clicked, can you make symbol white instead of gray?"): upstream
 * draws the two marks of its stats panel at half strength unless they are on, and only
 * the pin is ever on, while the stats are pinned. The switch is on now while the setting
 * is, and white as the pin is. ⓘ Since upstream's 1.7.0 the setting is one of three
 * styles: the switch is on for the two small ones, the bar and the pill, and the Stats
 * card says which.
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
 * pinned), then off. Compact and full are upstream's setting, which the panel's switch
 * and Settings turn over too. The card says the state in words after its own: "Stats
 * (off)", "Stats (compact)", "Stats (full)".
 * ⭐ AND MICRO, FIRST AFTER OFF, since upstream's 1.7.0 gave the setting a third style, a
 * small pill: off, micro, compact, full, off, and "Stats (micro)".
 * `bind` is upstream's stats_bind. Called by upstream's handler (one-line hook:
 * ctmbridge/NOTES.md, "The Stats card's states"). */
void bridge_overlay_stats_cycle(streaming_controller_t *controller, void (*bind)(streaming_controller_t *controller));

/* The Stats card's state, for the control port's `ui`: "off", "micro", "compact" or
 * "full", and "none" with no stream menu made. */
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
