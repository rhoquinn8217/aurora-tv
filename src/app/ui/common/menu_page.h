/* A page in the look of upstream's stream menu.
 *
 * Upstream v1.4.0 put the stream's menu in a panel down the right edge of the screen
 * (its "dock", ui/streaming/streaming.view.c), with pages of its own: the cards, and
 * Shortcuts. This fork's USB Bridge panel was then a box in colours of its own,
 * floating over that menu and wider than it.
 *
 * ⭐ rhoquinn8217, 2026-12-14: "Change the USB Bridge Overlay panel to use or look like
 * gui's side panel. Push out gui's overlay panel to match the USB Bridge overlays panel
 * width. Replace the (x) button at the top with a go back button symbol instead."
 * So a panel of this fork's is a page where the menu is: the menu's place, width,
 * colours and spacing, its pills and its button hints, and at the top a round back
 * button before the title, where the X was (of three pictures, "A": the angle, at
 * the left; 2026-12-15).
 *
 * ⓘ Upstream's page, card and pill functions are its view's own, so what they set is
 * copied here. tests/merge-guard.sh names every line copied and says when upstream
 * changes one: change this to match, then the line there.
 * ⓘ The page has the menu's own background, a tenth see-through, so the menu itself
 * steps aside while a page is up (ctm_panel.c, ctm_menu_aside): one over the other
 * showed the menu's cards through the page.
 *
 * ⭐ A PAGE MAY BE WIDER THAN THE MENU, WHERE WHAT IT SHOWS NEEDS THE ROOM
 * (rhoquinn8217, 2026-12-15, of the Bluetooth Devices page: "A reason why the menu
 * can't be a stretch longer when we need it to be?", and then "Stretch it so at least
 * the Dual Sense Edge's name fits"). There was none: the page is this fork's own
 * object, drawn where the menu is, and its width is one number here. So a page says
 * how much room it needs between its margins (menu_page_create_wide), and is as wide
 * as that asks and never narrower than the menu. ⓘ The menu itself keeps its width:
 * the left edge moves out as such a page opens and back as it closes. */

#pragma once

#include "lvgl.h"

/* The menu's colours, for what a page puts on it. */
#define MENU_PAGE_BG lv_color_hex(0x0E1116)
#define MENU_PAGE_EDGE lv_color_hex(0x2A2E37)
#define MENU_PAGE_CARD lv_color_hex(0x1C2028)
#define MENU_PAGE_CARD_FOCUS lv_color_hex(0x2A303B)
#define MENU_PAGE_RING lv_color_hex(0x3B82F6)
#define MENU_PAGE_RING_WIDTH LV_DPX(3)
/* Its grey for a caption, and for words that are not the row's first. */
#define MENU_PAGE_SUB lv_color_hex(0x9CA3AF)
/* The red of its Quit game: for what takes back or ends. */
#define MENU_PAGE_RED lv_color_hex(0xB3261E)
/* The grey of its Disconnect: for a pill that does neither. */
#define MENU_PAGE_GREY lv_color_hex(0x2A2E37)
/* A card's padding at its sides, inside the place of its ring. */
#define MENU_PAGE_CARD_PAD LV_DPX(9)

/* The page: at the right edge of `parent`, as wide as the menu and as high as the
 * screen. A column to fill from the top; a child that grows takes the room left. */
lv_obj_t *menu_page_create(lv_obj_t *parent);

/* The same page with `room` between its margins, where that is more than the menu's
 * width gives: wider than the menu then, and never wider than the screen. */
lv_obj_t *menu_page_create_wide(lv_obj_t *parent, lv_coord_t room);

/* A card of the page's, across `parent`: a card's colour and corners, and round it the
 * place of the menu's ring, unseen. No layout and no focus of its own: its caller
 * says how its children stand, and in which state the ring shows. */
lv_obj_t *menu_page_card(lv_obj_t *parent);

/* A button of the page's, with the ring and nothing else: its size, colour and words
 * are the caller's. In no focus group. ⛔ Make a page's buttons with this, not with
 * lv_btn_create: menu_page.c says what goes wrong (a button that stays grey). */
lv_obj_t *menu_page_button(lv_obj_t *parent);

/* Its first row: a round button with the back mark, then `title`. Returns the
 * button, in no focus group and with no event: both are the caller's. */
lv_obj_t *menu_page_title(lv_obj_t *page, const char *title);

/* The same round button before a title already on a page, upstream's on its Shortcuts
 * page (rhoquinn8217, 2026-12-16: "shortcuts should have a back button like the bluetooth
 * panel"): a row takes the title's place, the button first, then the title, which keeps
 * its own words and look. Returns the button, as menu_page_title does. */
lv_obj_t *menu_page_back_before(lv_obj_t *title);

/* The menu's ring round what has the focus by the keys, on a button of the page's. */
void menu_page_ring(lv_obj_t *button);

/* A pill, as the menu's Disconnect and Quit game are, in `colour`: one of a row of
 * them, each taking an equal share of it. In no focus group. */
lv_obj_t *menu_page_pill(lv_obj_t *row, const char *text, lv_color_t colour);

/* The row a page's pills stand in. */
lv_obj_t *menu_page_pill_row(lv_obj_t *page);

/* The button hints at the page's foot: Select, and Back. */
lv_obj_t *menu_page_hints(lv_obj_t *page);
