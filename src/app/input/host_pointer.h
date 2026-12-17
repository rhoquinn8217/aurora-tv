/* ⭐ A BRIDGED DEVICE'S MOUSE BINDING ON THE TV CURSOR (rhoquinn8217, 2026-12-17:
 * "I want to add a settings option for each controller. A toggle switch to turn
 * to make the controller's mouse binding to use the TV cursor or not", off by
 * default; and "need to make sure that when the controller uses the TV cursor,
 * the cursor can click the compact and pin buttons when the stats are show on the
 * stream").
 *
 * The switch is DS5-USBIP's, one per controller. While it is on and the TV says
 * its cursor is on, DS5-USBIP sends the device's mouse binding here instead of
 * moving Windows' own pointer: the bridge core's POINTER message, on the bridge's
 * own connection (its ctm_bridge_protocol.h). Here it moves the TV cursor as the
 * touchpad and the right stick do (input/touchpad_pointer.h):
 *   - movement: the TV cursor, by the host's pixels, as the stream's frame
 *     scales them, and the host is told the point;
 *   - a button: Aurora's own button under the cursor first (the stats' pin and
 *     compact switch, the lock list: ui/streaming/lock_numpad.h), as the
 *     touchpad's click; anything else the host's click. A press Aurora took keeps
 *     its release, and a right or middle press on Aurora's button is nobody's;
 *   - the wheel: the host's.
 * ⓘ With the TV cursor off, or nothing of the stream to take it (no stream, the
 * overlay up), movement, a press and the wheel are dropped, and a button held is
 * still let go. A bridge that ends lets go of its buttons too (the core sends one
 * last message with none held). */

#ifndef HOST_POINTER_H
#define HOST_POINTER_H

#include <stdbool.h>
#include <stddef.h>

/* Once, as the app starts: the core is told where to hand the messages. */
void host_pointer_init(void);

/* Once per pass of the app's loop: tells the core whether the TV cursor is on,
 * and hands on, in order, every message that came since the last pass. */
void host_pointer_tick(void);

/* A test, from the control port (`cursor host`): a message as if a bridge had
 * sent it, under a key of its own. False when there was no room for it. */
bool host_pointer_inject(int dx, int dy, unsigned buttons, int wheel);

/* For the control port's `cursor` reply: "pointer=<messages> taken=<presses
 * Aurora took> host=<presses sent to the host>". */
void host_pointer_describe(char *out, size_t len);

#endif
