/* Upstream's button caps as a keyboard's keys while a keyboard is what is in use, and a
 * hint a pointer can click.
 *
 * Upstream draws every button hint itself (ui/common/button_hint.c): A, B, X and Y in
 * round caps, LB and RB in pills. Its setting "Controller layout" names the set: an Xbox
 * pad's letters ringed green, red, blue and yellow, PlayStation symbols of upstream's
 * own, or a Nintendo pad's letters.
 *
 * ⭐ "CONTROLLER LAYOUT" HAS AUTO, AND IT IS THE DEFAULT. Upstream's own since its 1.7.0:
 * Auto follows the pad used last (input/input_gamepad.c, app_input_track_gamepad_use),
 * and a set chosen by hand stays as chosen.
 * ⓘ From 2026-12-19 until that release was merged, Auto was this fork's, a third value
 * of upstream's 1.6.0 setting, at rhoquinn8217's words (2026-12-19, with pictures of
 * upstream's two looks and this fork's coloured shapes): "I think we should keep gui's
 * PS symbols but it also looks like the symbols are manually set and don't change. If
 * that is the case, I want the user to be able to select which they want to stay
 * permanently but I also want to add an auto option that functions the way we do in on
 * our now with the symbols changing based on what devices input was read last.", then
 * "controller layout should be set to auto by default". Upstream's Auto does all of
 * that for a pad, so this fork's went at the merge. What is left here is the keyboard.
 * ⓘ From 2026-12-13 to 12-19 a PlayStation pad's caps were this fork's own coloured
 * shapes (ui/common/pad_marks.h) in upstream's cap, whatever the setting; upstream's
 * symbols replaced them at those words.
 *
 * ⭐ WITH A KEYBOARD IN USE THEY ARE ITS KEYS (rhoquinn8217, 2026-12-16: "We have a key
 * for xbox and PS controllers. I want another key for when keyboard is being used."):
 * Enter, Esc, Del, Backspace, Home and End, the keys the interface reads as A, B, X, Y,
 * LB and RB, each in upstream's own LB and RB pill. By what the hint asks for, so
 * "Swap ABXY", which swaps a pad's buttons, leaves Enter where it is. Only on Auto: a
 * set chosen in "Controller layout" stays as chosen, a keyboard in use or not.
 *
 * ⭐ WHOSE BUTTONS, ON AUTO: what was used last, and the caps on screen change with it.
 * A pad's press, or a stick pushed, makes it that pad's: upstream's own tracking. A key
 * only a keyboard has (not the arrows or Enter, which the TV's remote sends as well),
 * the keyboard grab's shortcut and every key it hands the interface
 * (input/bridge_keyboard.c) make it the keyboard's until a pad's next press: that half
 * is noted here, from every key and every pad's press, wherever they land.
 * ⓘ With no pad connected the caps keep the set of the pad used last, which is
 * upstream's Auto: an Xbox pad's letters until a pad has been connected at all. (Until
 * upstream's 1.7.0 was merged, this fork's Auto went back to the letters whenever no
 * pad was connected.)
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
 * LB and RB pill is grey on grey on a focused card. It has a white outline, in every
 * one of upstream's sets, and so has every keyboard key.
 *
 * ⓘ THREE LINES IN UPSTREAM'S FILE: button_hint_cap() hands each cap it has made to
 * pad_hint_cap_made(), button_hint_bar_add() each hint to pad_hint_item_made(), and its
 * family() asks pad_hint_forced() first, for a picture of a set that is not in hand.
 * The setting, its default and its row in Settings are all upstream's. The rest is
 * here.
 *
 * ⭐ UPSTREAM'S CAPS IN THIS FORK'S LISTS TOO (rhoquinn8217, 2026-12-19, of Desktop Mode's
 * list, the lock's numpad and the add-a-computer numpad: "Switch to guy's", then "Lets ues
 * gui's symbols during testing and we will see if its feels better"): a face button there
 * is upstream's cap (pad_hint_pad_cap), and a mark upstream has none for, this fork's
 * (pad_marks.h), is drawn in the set upstream's caps are in (pad_hint_family). Those
 * lists say what a PAD's buttons do, so their caps are never a keyboard's keys: on Auto
 * they are those of the pad used last, a keyboard used since or not, which is what
 * upstream's Auto draws by itself.
 * ⚠️ Upstream draws its caps again at a change of set only in its menus, never over a
 * running game (app.c, sync_button_hints). These lists stand OVER the game, so every cap
 * is drawn again from here when the set changes, four times a second at most
 * (pad_hint.c, hints_tick).
 * ⓘ Until 2026-12-19 their face buttons were this fork's coloured shapes, the pad in
 * hand's whatever the setting.
 *
 * ⓘ HOW OURS STANDS IN UPSTREAM'S CAP. Since its 1.6.0 upstream's cap is one object that
 * draws itself, from its setting and the pad used last, each time it is drawn. While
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

/* A set forced for a picture of it (pad_marks.h, pad_family_force: the control port's
 * "numpad ps" and "numpad xbox"), as one of upstream's controller_family_t, and -1 with
 * none forced. Only on Auto: -1 too whenever "Controller layout" names a set. Upstream's
 * family() asks this first. */
int pad_hint_forced(void);

/* Upstream's hint, its cap and its words, just made: `button` the one it asks for, before
 * "Swap ABXY". */
void pad_hint_item_made(lv_obj_t *item, ui_button_t button);

/* A keyboard is what is in use (the header). ⓘ Safe on any thread: it only stores. */
void pad_hint_keyboard_used(void);

/* The caps on screen show a keyboard's keys now, not a pad's buttons: for a hint of this
 * fork's own that only a pad has a button for (ui/streaming/bridge_overlay.c, the menu's
 * TV cursor entry), which then shows no mark. */
bool pad_hint_keyboard_look(void);

/* Upstream's cap for a pad's button in a list of this fork's (the header): `button` the
 * one asked for, as for button_hint_cap(), `size` high and wide, or upstream's own size
 * with 0. Drawn by upstream in the set pad_hint_family() gives, never as a key. */
lv_obj_t *pad_hint_pad_cap(lv_obj_t *parent, ui_button_t button, lv_coord_t size);

/* What to ask upstream's cap for, to show the face button where `mark` sits: a mark is a
 * button by its place, and "Swap ABXY" moves what upstream's A, B, X and Y are drawn as.
 * False for a mark that is no face button. */
bool pad_hint_face_at(pad_mark_t mark, ui_button_t *button);

/* The set upstream's caps are drawn in, for this fork's marks beside them: PlayStation's,
 * or an Xbox pad's. ⓘ This fork's marks have no Nintendo set: an Xbox pad's stand in. */
pad_family_t pad_hint_family(void);
