/* Upstream's button caps as the buttons of what was used last, a pad's or a keyboard's
 * keys, and a hint a pointer can click.
 *
 * Upstream draws every button hint as an Xbox pad's (ui/common/button_hint.c): A, B,
 * X and Y in round caps ringed green, red, blue and yellow, LB and RB in pills. Since
 * its 1.6.0 a setting, "Controller layout", turns them all into PlayStation symbols of
 * upstream's own, by hand and for every pad.
 *
 * ⭐ "CONTROLLER LAYOUT" HAS AUTO, AND IT IS THE DEFAULT (rhoquinn8217, 2026-12-19, with
 * pictures of upstream's two looks and this fork's coloured shapes: "I think we should
 * keep gui's PS symbols but it also looks like the symbols are manually set and don't
 * change. If that is the case, I want the user to be able to select which they want to
 * stay permanently but I also want to add an auto option that functions the way we do
 * in on our now with the symbols changing based on what devices input was read last.",
 * then "controller layout should be set to auto by default"): Xbox and PlayStation stay
 * as chosen, upstream's own drawing whatever is in use. Auto, first in the list, is
 * what was used last: upstream's PlayStation symbols with a DualSense, an Edge or a DS4,
 * upstream's letters with any other pad, and a keyboard's keys with a keyboard.
 * ⓘ From 2026-12-13 to 12-19 a PlayStation pad's caps were this fork's own coloured
 * shapes (ui/common/pad_marks.h) in upstream's cap, whatever the setting; upstream's
 * symbols replaced them at those words.
 *
 * ⭐ WITH A KEYBOARD IN USE THEY ARE ITS KEYS (rhoquinn8217, 2026-12-16: "We have a key
 * for xbox and PS controllers. I want another key for when keyboard is being used."):
 * Enter, Esc, Del, Backspace, Home and End, the keys the interface reads as A, B, X, Y,
 * LB and RB, each in upstream's own LB and RB pill. By what the hint asks for, so
 * "Swap ABXY", which swaps a pad's buttons, leaves Enter where it is.
 *
 * ⭐ WHOSE BUTTONS, ON AUTO: what was used last, and the caps on screen change with it. A key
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
 * LB and RB pill is grey on grey on a focused card. It has a white outline, in either of
 * upstream's looks, and so has every keyboard key.
 *
 * ⓘ THREE LINES IN UPSTREAM'S FILE, AND ITS SETTING'S DEFAULT: button_hint_cap() hands
 * each cap it has made to pad_hint_cap_made(), button_hint_bar_add() each hint to
 * pad_hint_item_made(), and its playstation() asks pad_hint_playstation() first, so that
 * on Auto upstream draws its PlayStation symbols, and writes out what it writes by its
 * setting ("L1", "Options", the word in its Start cap), for the pad in hand. Auto is
 * this fork's value of upstream's setting (app_settings.h), its default and the first
 * of upstream's list (settings/panes/basic.pane.c). The rest is here.
 *
 * ⭐ UPSTREAM'S CAPS IN THIS FORK'S LISTS TOO (rhoquinn8217, 2026-12-19, of Desktop Mode's
 * list, the lock's numpad and the add-a-computer numpad: "Switch to guy's", then "Lets ues
 * gui's symbols during testing and we will see if its feels better"): a face button there
 * is upstream's cap (pad_hint_pad_cap), and a mark upstream has none for, this fork's
 * (pad_marks.h), is drawn in the set "Controller layout" asks for (pad_hint_family). Those
 * lists say what a PAD's buttons do, so their caps are never a keyboard's keys: on Auto
 * they are the pad in hand's, a keyboard used since or not. While upstream draws one of
 * them, pad_hint_playstation() answers for that pad, and for nothing else.
 * ⓘ Until then their face buttons were this fork's coloured shapes, the pad in hand's
 * whatever the setting.
 *
 * ⓘ HOW OURS STANDS IN UPSTREAM'S CAP. Since its 1.6.0 upstream's cap is one object that
 * draws itself, from its setting or pad_hint_playstation(), each time it is drawn. While
 * a keyboard is in use, a handler of ours that runs BEFORE upstream's draws the key's
 * pill and ends the event there, so upstream's never paints under ours, and the key's
 * name is an object of ours inside the cap. Otherwise nothing of ours is in the cap but
 * the outline on LB and RB, drawn over upstream's pill: upstream's looks stay upstream's
 * code, whatever they become. */

#pragma once

#include "lvgl.h"

#include "button_hint.h"
#include "pad_marks.h"

/* What marks a key a hint's click sends, in SDL's window field: no window has this
 * number. ⓘ The keyboard grab's own marks are the two before it
 * (input/bridge_keyboard.c). */
#define PAD_HINT_WINDOW_ID 0x6b626468u

/* Upstream's cap, just made: `button` the one the hint asks for, before "Swap ABXY". */
void pad_hint_cap_made(lv_obj_t *cap, ui_button_t button);

/* "Controller layout" is Auto, a PlayStation pad is what is in hand, and no keyboard was
 * used since: upstream then draws its PlayStation symbols, and its own names and its
 * Start cap are that pad's. */
bool pad_hint_playstation(void);

/* Upstream's hint, its cap and its words, just made: `button` the one it asks for, before
 * "Swap ABXY". */
void pad_hint_item_made(lv_obj_t *item, ui_button_t button);

/* A keyboard is what is in use (the header). ⓘ Safe on any thread: it only stores. */
void pad_hint_keyboard_used(void);

/* Upstream's cap for a pad's button in a list of this fork's (the header): `button` the
 * one asked for, as for button_hint_cap(), `size` high and wide, or upstream's own size
 * with 0. Drawn by upstream in the set pad_hint_family() gives, never as a key. */
lv_obj_t *pad_hint_pad_cap(lv_obj_t *parent, ui_button_t button, lv_coord_t size);

/* What to ask upstream's cap for, to show the face button where `mark` sits: a mark is a
 * button by its place, and "Swap ABXY" moves what upstream's A, B, X and Y are drawn as.
 * False for a mark that is no face button. */
bool pad_hint_face_at(pad_mark_t mark, ui_button_t *button);

/* The set "Controller layout" asks for: Xbox's or PlayStation's as chosen, and on Auto
 * the pad in hand's (pad_marks.h, pad_family_current). */
pad_family_t pad_hint_family(void);
