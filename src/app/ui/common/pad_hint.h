/* Upstream's button caps as the buttons of the controller in hand.
 *
 * Upstream draws every button hint as an Xbox pad's (ui/common/button_hint.c): A, B,
 * X and Y in round caps ringed green, red, blue and yellow, LB and RB in pills.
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
 * ⭐ WHOSE BUTTONS: the pad that pressed last, as for every mark of ours
 * (pad_marks.h), and the caps on screen change with it. So that this holds in the
 * app's own screens, where nothing else notes a press, every pad's press is noted
 * here.
 * ⛔ With no pad connected the caps stay upstream's letters: a remote has neither
 * set. pad_marks.h's "the PlayStation set with none" is for lists that only a pad
 * can raise.
 *
 * ⓘ ONE LINE IN UPSTREAM'S FILE: button_hint_cap() hands each cap it has made to
 * pad_hint_cap_made(). The rest is here. A cap is changed in place, and given back
 * as upstream made it when the pad in hand is not a PlayStation one, so upstream's
 * look stays upstream's code, whatever it becomes. */

#pragma once

#include "lvgl.h"

#include "button_hint.h"

/* Upstream's cap, just made: `label` its letter, `button` the one it shows, after
 * "Swap ABXY". */
void pad_hint_cap_made(lv_obj_t *cap, lv_obj_t *label, ui_button_t button);

/* The cap upstream made on `parent` (a card of its stream menu names its button with
 * one), or NULL. For a mark of ours that stands beside it (ui/streaming/bridge_overlay.c). */
lv_obj_t *pad_hint_cap_in(const lv_obj_t *parent);
