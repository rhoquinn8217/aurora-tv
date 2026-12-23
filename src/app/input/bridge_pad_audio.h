#pragma once

#include "app_input.h"

/* ⭐ ONE PAD'S SOUND HAS ONE USER AT A TIME: UPSTREAM'S DUALSENSE AUDIO STEPS OFF A
 * PAD THE BRIDGE TAKES, AND BACK ON WHEN THE PAD RETURNS (2026-12-18).
 *
 * Since its 1.5.0 upstream plays a host's waveform haptics and controller speaker on
 * a DualSense itself (platform/webos/dualsense_audio.c): over a cable through the
 * pad's own sound card, over Bluetooth in output reports. The bridge uses the same
 * two things on the same pad: the core opens that sound card as it plugs the pad,
 * and over Bluetooth it writes the pad's reports.
 *
 * Left alone the two meet in the plug. The card takes one writer. The core opens it
 * as the plug starts and does not ask again while the bridge lasts; upstream's
 * writer holds it for as long as the host sends that pad sound, and 1.5 s after.
 * A pad bridged in that time, which the bridge gesture in the middle of a game is,
 * would get no card: no tone at the bridge, and no speaker or haptics from the PC
 * until the next bridge. Over Bluetooth upstream's reports would run into the
 * core's own signal for the length of the plug. Found by reading both sides as
 * upstream's 1.6.0 was merged, before any set showed it.
 *
 * So, through upstream's own calls and with nothing changed in its module:
 *   - let_go, just before the core is asked to plug the pad: upstream's audio is
 *     detached from it, which closes the card (dualsense_audio_detach);
 *   - take_back, as the pad is announced to a host again (after a release, at the
 *     next stream) or when its plug was refused: attached again, as upstream
 *     attaches it when a pad arrives (app_input_gamepad_state_init), so that the
 *     arrival names what the pad can play.
 *
 * ⓘ Only a pad let_go took upstream's audio from is given it back. One upstream
 * itself found no way to play on stays as upstream left it.
 * ⓘ After a REFUSED plug the pad was never away from the host, so no arrival
 * follows (a pad the host has is not announced again, announcedGamepadMask). Its
 * haptics go on at once. The host still sends the speaker's sound under the id of
 * the arrival before, which the new attach does not have, and upstream drops it
 * (dualsense_audio_push_speaker): that speaker is back at the pad's next arrival. */
void bridge_pad_audio_let_go(app_gamepad_state_t *gamepad);
void bridge_pad_audio_take_back(app_gamepad_state_t *gamepad);
