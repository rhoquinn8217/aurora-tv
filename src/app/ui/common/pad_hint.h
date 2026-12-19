/* Upstream's button caps as the buttons of the controller in hand, or as a keyboard's
 * keys, and a hint a pointer can click.
 *
 * Upstream draws every button hint as an Xbox pad's (ui/common/button_hint.c): A, B,
 * X and Y in round caps ringed green, red, blue and yellow, LB and RB in pills. Since
 * its 1.6.0 a setting, "Controller layout", turns them all into PlayStation symbols of
 * upstream's own, by hand and for every pad.
 *
 * ⭐ WITH A DUALSENSE, AN EDGE OR A DS4 THEY ARE THAT PAD'S OWN (rhoquinn8217,
 * 2026-12-13: "Lets add user our PS button symbols when a DS4/DualSense is detected
 * and lets add color to the PS buttons symbols like how gui does for the xbox ones.
 * Use this image as for the colors of the PS button symbols"): the cross, circle,
 * square and triangle of ui/common/pad_marks.h inside upstream's own cap, the shape
 * and the cap's ring in the shape's colour, and L1 and R1 as that file's shoulder
 * button, white as upstream's LB and RB are. The four colours are measured from the
 * picture sent with those words.
 *
 * ⭐ WITH A KEYBOARD IN USE THEY ARE ITS KEYS (rhoquinn8217, 2026-12-16: "We have a key
 * for xbox and PS controllers. I want another key for when keyboard is being used."):
 * Enter, Esc, Del, Backspace, Home and End, the keys the interface reads as A, B, X, Y,
 * LB and RB, each in upstream's own LB and RB pill. By what the hint asks for, so
 * "Swap ABXY", which swaps a pad's buttons, leaves Enter where it is.
 *
 * ⭐ WHOSE BUTTONS: what was used last, and the caps on screen change with it. A key
 * only a keyboard has (not the arrows or Enter, which the TV's remote sends as well),
 * the keyboard grab's shortcut and every key it hands the interface
 * (input/bridge_keyboard.c) make it the keyboard's; a pad's press makes it that pad's,
 * as for every mark of ours (pad_marks.h). So that this holds in the app's own
 * screens, where nothing else notes a press, every pad's press and every key are
 * noted here.
 * ⛔ With no pad connected and no keyboard used the caps stay upstream's letters: a
 * remote has neither set. pad_marks.h's "the PlayStation set with none" is for lists
 * that only a pad can raise.
 *
 * ⭐ A POINTER CAN CLICK A HINT (rhoquinn8217, 2026-12-16: "the button symbols in the
 * key at the bottom of the menu should be clickable and do what it says", then "When I
 * say clickable, I mean with a mouse or remote. You shouldn't be able to navigate the
 * key symbols"): a hint in upstream's bar of hints, its cap and its words, is a
 * mouse's or the remote's pointer's alone, in no focus group, and its click presses
 * that hint's keyboard key, so it does exactly what the key or the button does there.
 *
 * ⭐ A SHOULDER'S CAP HAS AN OUTLINE IN EVERY LOOK (rhoquinn8217, 2026-12-16: "When the
 * shortcuts or stats button is in focus, the L1 and R1 key on the button fades into the
 * brightened button color. Might need to give the L1 and R1 an outline."): upstream's
 * LB and RB pill is grey on grey on a focused card. It has a white outline as wide as
 * the PlayStation shoulder's, which had one already, and so has every keyboard key.
 *
 * ⓘ THREE LINES IN UPSTREAM'S FILE: button_hint_cap() hands each cap it has made to
 * pad_hint_cap_made(), button_hint_bar_add() each hint to pad_hint_item_made(), and its
 * playstation() asks pad_hint_playstation() first, so that what upstream writes out by
 * its setting ("L1", "Options", the word in its Start cap) is the pad's in hand as the
 * caps are. The rest is here.
 *
 * ⓘ HOW OURS STANDS IN UPSTREAM'S CAP. Since its 1.6.0 upstream's cap is one object that
 * draws itself, from its setting, each time it is drawn. While a PlayStation pad or a
 * keyboard is in use, a handler of ours that runs BEFORE upstream's draws the cap and
 * ends the event there, so upstream's never paints under ours, and the shape or the
 * key's name is an object of ours inside the cap. With neither in use nothing of ours
 * is in the cap but the outline on LB and RB, drawn over upstream's pill: upstream's
 * look stays upstream's code, whatever it becomes, and its setting still decides it. */

#pragma once

#include "lvgl.h"

#include "button_hint.h"

/* What marks a key a hint's click sends, in SDL's window field: no window has this
 * number. ⓘ The keyboard grab's own marks are the two before it
 * (input/bridge_keyboard.c). */
#define PAD_HINT_WINDOW_ID 0x6b626468u

/* Upstream's cap, just made: `button` the one the hint asks for, before "Swap ABXY". */
void pad_hint_cap_made(lv_obj_t *cap, ui_button_t button);

/* A PlayStation pad is what is in hand, and no keyboard was used since: upstream's own
 * names and its Start cap are then that pad's, whatever its "Controller layout" says. */
bool pad_hint_playstation(void);

/* Upstream's hint, its cap and its words, just made: `button` the one it asks for, before
 * "Swap ABXY". */
void pad_hint_item_made(lv_obj_t *item, ui_button_t button);

/* A keyboard is what is in use (the header). ⓘ Safe on any thread: it only stores. */
void pad_hint_keyboard_used(void);
