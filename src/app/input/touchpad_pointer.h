/* The touchpad as the TV's mouse, in Aurora's own screens and its overlay.
 *
 * ⭐⭐ WHY (rhoquinn8217, 2026-10-20): "All touchpads on ds5/ds5e/ds4 control
 * the mouse in the dashboard and when the streaming overlay is up. The
 * controllers can be bridge or released." and, for Settings > USB Bridge,
 * "Enable touchpad as mouse in dashboard and streaming overlay". Default is
 * checked. The dashboard is Aurora's home screen, the one that shows which
 * computer the TV is on.
 *
 * ➡️ So, whenever Aurora's interface has the input -- no stream, or the
 * streaming overlay or a bridge's question up -- a DualSense's, an Edge's or a
 * DualShock 4's touchpad moves a pointer of Aurora's:
 *   - one finger slides it, as on a laptop: a stroke across the whole pad
 *     crosses the screen about one and a quarter times;
 *   - pressing the touchpad in clicks, and held in, it drags (a list scrolls);
 *   - a light tap clicks too ("Light touch tap should click"), except while
 *     the pointer is hidden: then the tap only shows where it is;
 *   - with two fingers down it neither moves nor clicks: two fingers and a
 *     press are the bridge gesture.
 * With the overlay closed in a stream the touchpad goes to the host, as it
 * always has.
 *
 * ⓘ THE POINTER IS AURORA'S, NOT webOS's. webOS draws its pointer for the
 * remote and for mice, and a pad's touchpad never reaches it (upstream grabs
 * the touchpad's event node: gamepad_touchpad_grab). So this is an input
 * device of LVGL's with a cursor LVGL draws: the TV cursor's own picture
 * (input/tv_cursor.h), its tip on the point. It shows while the touchpad is
 * used and goes after a few seconds untouched.
 *
 * ⓘ WHICH PADS. Any the TV holds through SDL, all moving the one pointer, and
 * a bridged one in the overlay: the PC stops seeing its touchpad while the
 * overlay is up (the core's blank), and the core reads where its finger is
 * from the pad's own report (the bridge core's held_touch.inl), measured on a
 * DualSense Edge through its DS5Dongle, 2026-10-20. ⚠️ A bridged DualSense on
 * Bluetooth or a bridged DS4 does not move it yet: their touch bytes are not
 * captured. */

#ifndef TOUCHPAD_POINTER_H
#define TOUCHPAD_POINTER_H

#include <stdbool.h>

typedef struct app_t app_t;
struct app_input_t;

/* At the app's start, before the interface has a display: begins the log. */
void touchpad_pointer_init(app_t *app);

/* The interface's display has just been made (root.c, app_ui_open): the input
 * device and its cursor. */
void touchpad_pointer_ui_opened(app_t *app);

/* The interface's display is about to go (root.c, app_ui_close): both go
 * first. */
void touchpad_pointer_ui_closing(void);

/* At the app's end. */
void touchpad_pointer_deinit(void);

/* Once per pass of the app's loop. `ui_has_input`: Aurora's own screens have
 * the input, not a stream. */
void touchpad_pointer_tick(struct app_input_t *input, bool ui_has_input);

/* ⭐ THE TOUCHPAD AS A CONNECTED MOUSE, IN A STREAM (rhoquinn8217, 2026-10-20):
 * "can you make the touch pad to mouse work the same way as a connected mouse?
 * The intent is to to have the TV cursor come up when I press shift+ctrl+alt+M
 * for the touch pad mouse movement." With the TV cursor on (upstream's
 * absolute mouse mode, input/tv_cursor.h) a connected mouse moves the TV's own
 * pointer and the host is told the point, so the two cursors meet. The
 * touchpad as the host's mouse (Virtual Mouse, or Input's "Send as mouse")
 * told the host only how far it moved. Now, with the TV cursor on, one
 * finger's movement moves the cursor above, the TV cursor's own picture, at
 * this file's speed, and the host is told the point; the touchpad's taps,
 * presses, drags and two-finger scrolls stay upstream's and land there. The
 * cursor goes 4 seconds after the last movement, and the next starts where a
 * connected mouse last left the pointer, if one moved since. With the TV
 * cursor off nothing changes: the host is told the movement only, for games.
 * ⓘ Not for DS5-USBIP's touchpad_to_mouse: there the PC makes the mouse, and
 * the TV never learns where its cursor went.
 * `dx`, `dy`: the finger's movement, in widths of the touchpad. True when it
 * was handled here; false, and upstream sends the movement as before. */
typedef struct stream_input_t stream_input_t;

bool touchpad_pointer_stream_move(stream_input_t *input, float dx, float dy);

/* ⭐ AND THE RIGHT STICK, WHILE WINDOWS IS LOCKED OR A USER ACCOUNT CONTROL
 * PROMPT IS UP (rhoquinn8217, 2026-11-10: "during windows log in and UAC, right
 * stick to mouse isn't using aurora-tv mouse and can't click the close
 * button"). There the stick is the mouse (stream/input/lock_keys.h), and it
 * moved the host's pointer alone, as Virtual Mouse does, so the lock list's
 * Close was out of its reach. With the TV cursor on it moves this cursor
 * instead, as the touchpad does, by `dx_px`, `dy_px` of the interface's pixels,
 * and the host is told the point. True when it was moved. */
bool touchpad_pointer_stream_stick(stream_input_t *input, float dx_px, float dy_px);

/* ⭐ THE CURSOR ABOVE GONE AT ONCE AS DESKTOP MODE HANDS OVER TO DS5-USBIP
 * (rhoquinn8217, 2026-11-12: the switch between the two "needs to be seemless";
 * ui/streaming/desktop_mode.h). From then DS5-USBIP moves Windows' own pointer, which
 * sits under it, and this cursor would stay behind for its 4 seconds. ⓘ webOS's own
 * pointer, when a mouse has moved it, goes by itself within 5 s: this app cannot
 * hide it.
 * ⭐ And as the TV cursor is paused for the controllers (2026-12-23, input/tv_cursor.h):
 * from then their mouse moves the PC's own pointer too. `why` is for the log. */
void touchpad_pointer_stream_hide(const char *why);

/* ⭐ THE TOUCHPAD'S CLICK ON AURORA'S OWN BUTTON, IN A STREAM (rhoquinn8217,
 * 2026-11-10, at a User Account Control prompt: "the touchpad's cursor goes
 * behind the overlay button and isn't able to click the button. The mouse's
 * cursor's above the overlay button and can click the button."). Two faults:
 *   - the cursor above was drawn under the button: both are on LVGL's system
 *     layer and the button came later. The cursor now moves back in front
 *     whenever it shows or moves;
 *   - the touchpad's clicks in a stream went to the host alone, so nothing of
 *     Aurora's could ever be clicked with it. A connected mouse's click reaches
 *     Aurora's interface as well (webOS draws its pointer, above everything).
 * ➡️ So while the cursor above is up over the lock list's Close
 * (ui/streaming/lock_numpad.h), the touchpad's left click is Aurora's: Close is
 * pressed, and the host is NOT told, so the click cannot land on whatever of
 * the PC's sits under the button (the list being up when it should not be is
 * what Close is for). Anywhere else the host is told, as before. And the
 * cursor stays up while it is on Close, so a click there never goes to the
 * PC unseen.
 * `touchpad_pointer_stream_tap`: a light tap, clicked here, held long enough
 * for LVGL to read it. True when Aurora took it; false, and upstream tells the
 * host as before.
 * `touchpad_pointer_stream_press`: the pad pressed in (`down`) or let go, the
 * press `left_button` or not. `taken` is the pad's own note of whether its
 * press was Aurora's, so its release goes the same way, and only its own.
 * True when the press or release was Aurora's.
 * ⭐ A RIGHT CLICK ON AURORA'S BUTTON IS NOBODY'S (rhoquinn8217, 2026-11-13,
 * "Yes" to right clicks on Aurora's buttons staying on the TV too): not the
 * host's, behind the button, and no press of the button either. So
 * `touchpad_pointer_stream_press` takes a right press there (`left_button`
 * false) and its release, and `touchpad_pointer_stream_right_tap` a two-finger
 * tap's right click: true when taken, false and the host is told as before. */
bool touchpad_pointer_stream_tap(void);
bool touchpad_pointer_stream_right_tap(void);
bool touchpad_pointer_stream_press(bool *taken, bool left_button, bool down);

/* ⭐ A BRIDGED DEVICE'S MOUSE BINDING ON THE TV CURSOR (rhoquinn8217, 2026-12-17;
 * input/host_pointer.h). DS5-USBIP's "Use TV cursor" moves this cursor as the
 * touchpad does: `touchpad_pointer_stream_host` by `dx`, `dy` of the host's
 * pixels, which the stream's frame scales to the interface's, and the host is
 * told the point; true when it was moved. `touchpad_pointer_stream_host_press`
 * its buttons, as touchpad_pointer_stream_press takes the touchpad's, and a left
 * press Aurora takes stays pressed for LVGL at least as long as a tap's click:
 * DS5-USBIP's tap comes as a press and a release about 30 ms apart, two messages
 * one pass of the app's loop can hand on together, and LVGL would read neither. */
bool touchpad_pointer_stream_host(stream_input_t *input, int dx, int dy);
bool touchpad_pointer_stream_host_press(bool *taken, bool left_button, bool down);

/* ⭐ A CLICK OF DS5-USBIP'S WHERE THE CURSOR IS NOW, NOT WHERE IT WAS (rhoquinn8217,
 * 2026-12-22: "as expected, yes fix the flaw before the release"). On webOS's own pointer
 * the host hears the point only when SDL reports the warp, up to WARP_MIN_MS and then as
 * long as webOS takes later, while a press or a release goes at once: on the C3 a press
 * in the same message as the movement landed 2 to 18 px behind the cursor, at 500 to
 * 1050 px a second (at rest, on it). So right before a press or a release goes to the
 * host, `touchpad_pointer_stream_host_point` tells it the point the cursor is going to,
 * as the warp's own report will (stream/input/session_mouse.c), while a warp of ours has
 * the last word on where the pointer is: a mouse that moved since keeps its own point, and
 * a warp older than a quarter of a second has no report left to run ahead of.
 * ⛔ And the reports of the warps before that point, still on their way, would take the
 * PC's pointer back while the button is held: `touchpad_pointer_echo_overtaken`, on
 * their path, is true for one of those, and it is not sent. A report of the click's own
 * point or a later one, a mouse's, or none for 250 ms, ends that. */
void touchpad_pointer_stream_host_point(stream_input_t *input);
bool touchpad_pointer_echo_overtaken(int x, int y);

/* ⭐ AND A CONTROLLER'S OWN CLICK (rhoquinn8217, 2026-12-22, of this and the full queue:
 * "Rolls those fixes in with the merge with 1.7.0"). A controller on the stream moves the
 * same pointer (its touchpad, and its stick while Windows is locked or asks) and clicked
 * the same way: the press or the release at once, the point a pass or more behind. So its
 * touchpad pressed in, held, tapped and let go, a drag's end, and its triggers while the
 * stick is the mouse all tell the host the point first, with the call above.
 * `touchpad_pointer_stream_click_point` is that call for the stream that is running, for
 * the places that have a click to send and no stream's input at hand. Nothing is sent
 * where the call above sends nothing: no stream, relative mouse mode, a mouse's own point
 * newer than the controller's, the host already told. */
void touchpad_pointer_stream_click_point(void);

#endif
