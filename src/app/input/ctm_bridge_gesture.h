/* Plug a controller by a gesture on the controller itself -- the mirror of the
 * unplug gesture, which lives in the bridge core. See the .c file for why the
 * two directions are detected differently. */

#ifndef CTM_BRIDGE_GESTURE_H
#define CTM_BRIDGE_GESTURE_H

#include <SDL.h>
#include <stdbool.h>   /* the file declares bool-returning functions */

struct app_input_t;

#ifdef __cplusplus
extern "C" {
#endif

#if defined(TARGET_WEBOS)

/* Look at every open controller's current state. When: once per pass of the
 * app's event loop.
 *
 * Deliberately a tick rather than an event handler. Fingers resting still on
 * the touchpad generate no motion events, so an event-driven check cannot time
 * a hold -- it would take one reading and never hear anything again. The loop
 * also runs regardless of where controller events are routed, which differs
 * between streaming and not.
 *
 * Cheap: reads state SDL has already collected, no allocation, no blocking. */
struct session_t;

/* `session` may be NULL when no stream is running -- the gesture still works,
 * and the moonlight side simply has nothing to be told. */
/* ⓘ overlay_open: whether the TV's own interface is up. Drives the input hold
 * as well as the gesture, so both are decided in one place. */
void ctm_bridge_gesture_tick(struct app_input_t *input, struct session_t *session,
                             bool overlay_open);

/* Forget a controller's gesture progress. When: it is removed, or bridged --
 * once bridged, the bridge core's own gesture takes over. */
void ctm_bridge_gesture_reset(SDL_JoystickID id);

/* ⭐⭐ ASK FOR A BRIDGE AS IF THE CHORD HAD BEEN HELD.
 *
 * The panel used to plug a device itself, and the results diverged from the
 * gesture in ways that were not obvious until they bit: the emulated pad was
 * never retired, so the host saw the controller twice; the watcher did not know
 * it owned the bridge, so it never restored anything afterwards; and unbridging
 * from the panel skipped the sequence that ends a bridge properly.
 *
 * Rather than copy that sequence into the panel and let the two drift, the
 * panel asks for the SAME code to run. This sets exactly what a completed chord
 * sets and returns; the pulse, the plug, the confirmation, the retiring of the
 * emulated pad and the ownership flag all follow on the next ticks, unchanged.
 *
 * Returns false when no controller is behind that node -- a keyboard or a mouse
 * is not an SDL controller and has no gesture path to borrow. */
bool ctm_bridge_gesture_request_bridge(const char *node);

/* Was a bridge refused since this last asked, because DS5-USBIP was not reached,
 * or because Windows is locked? */
typedef enum {
    CTM_BRIDGE_REFUSED_NONE = 0,
    CTM_BRIDGE_REFUSED_OFFLINE,
    CTM_BRIDGE_REFUSED_LOCKED
} ctm_bridge_refused_t;
ctm_bridge_refused_t ctm_bridge_gesture_take_refused(void);

/* Is the input node dev_path (/dev/input/eventN) part of a device that is
 * bridged right now? For the TV's keyboard grab: see bridge_keyboard.h. */
bool ctm_bridge_gesture_event_is_bridged(const char *dev_path);

/* Is the input node dev_path (/dev/input/eventN) the same device part as the
 * hidraw node `node`? For the mice the TV saw move: see mouse_seen.h. */
bool ctm_bridge_gesture_event_on_node(const char *dev_path, const char *node);

/* Repaint the player colour on every watched controller.
 *
 * ⭐ For the two moments a controller returns to the TV's own world: a stream
 * disconnecting, and Aurora being switched away from mid-stream. */
void ctm_bridge_gesture_restore_player_colours(void);

/* True while this side is drawing a pattern on that controller's lightbar. */
bool ctm_bridge_gesture_light_busy(SDL_GameController *controller);

/* True while a confirmation pattern is drawing on this controller or it is
 * bridged. Cheap enough for every host packet; see the definition. */
bool ctm_bridge_gesture_pad_is_ours(SDL_GameController *controller);

/* True from the moment the core is asked to plug this controller until the bridge
 * no longer has it: the pad's own sound card is the core's for that time
 * (bridge_pad_audio.h). */
bool ctm_bridge_gesture_pad_is_taken(SDL_GameController *controller);

/* The player number SDL gave the controller behind this hidraw node, or -1 if
 * nothing there is a controller. Zero-based, as SDL reports it.
 *
 * ⭐ The panel gets its list from the bridge core, which knows nothing about
 * SDL. The hidraw node is what both sides speak, so it is the join. */
int ctm_bridge_gesture_player_for_node(const char *node);

/* Is the controller SDL has at `dev_path` (SDL_GameControllerPath) the one at
 * this hidraw or input node? ⓘ For the overlay's volume (overlay_volume.h),
 * which must not count a bridged pad twice: SDL can still read one. ⚠️ Can
 * look in /sys for an input node's sibling, so not every pass. */
bool ctm_bridge_gesture_path_is_node(const char *dev_path, const char *node);

/* The controller's own ADDRESS -- its Bluetooth MAC -- for the controller
 * behind this hidraw node, written NUL-terminated into out. True if there was
 * one. False leaves out untouched.
 *
 * ⭐⭐ WHY SDL AND NOT THE CORE'S OWN FIELD (rhoquinn8217, 2026-09-08).
 * The core reports the HID `uniq`, and what that holds depends on how the
 * controller arrived: cabled it is the USB serial, over Bluetooth it is the
 * MAC. ⛔ So `uniq` gives ONE CONTROLLER TWO IDENTITIES and nothing can tell
 * that the pad on the cable is the pad that was just on Bluetooth.
 * ➡️ The MAC is the same either way, so it is the identity worth keying on.
 * ⓘ SDL's PlayStation driver reads it from feature report 0x09 and hands it
 * back as the joystick serial, so it is available the moment the controller
 * appears -- cabled included, measured on the C1.
 * ⚠️ Only for devices SDL opens as controllers. A mouse, a keyboard or a
 * headset has none, and the caller falls back to what the core reported. */
bool ctm_bridge_gesture_mac_for_node(const char *node, char *out, size_t out_len);

/* A line in the gesture's own log (logs/ctm-gesture.log), readable over SSH on
 * every set, for the bridging code beside it: an automatic bridge says there
 * what it decided. */
void ctm_bridge_gesture_note(const char *fmt, ...);

/* In place of upstream's two SDL_FlushEvent calls in app_input_scan_gamepads:
 * the same flush, never inside SDL_FilterEvents (see the .c file). */
void ctm_bridge_gesture_flush_device_added(void);

/* ⭐ True when SDL offers a controller at this device index that is really a
 * KEYBOARD OR MOUSE PART of a device (2026-11-11): its hidraw node's HID
 * description says so, by the core's own rule (ctm_bridge_node_says). The app
 * then does not open it, so it holds none of the app's controller slots. The
 * bridge is unaffected: it lists and takes that part with its device from the
 * kernel, never through SDL.
 * ⓘ The case it was made for: SDL's PlayStation driver opens EVERY interface of
 * 054c:0df2 as a DualSense Edge, so the DS5Dongle's keyboard part was player 2
 * with serial 00-00-00-00-00-00, and with a DualSense, the Edge and an Xbox pad
 * a DS4 found all four slots taken. Anything the description does not name as a
 * keyboard or a mouse is opened as before. */
bool ctm_bridge_gesture_not_a_pad(int device_index);

#else

/* ⓘ The desktop build has no bridge gesture. Every call that code compiled for
 * the desktop makes needs a stand-in here, with the same arguments: the tick
 * took two until it took three, and the desktop build stopped compiling
 * (code review, 2026-10-05). */
#define ctm_bridge_gesture_tick(input, session, interface_has_input) ((void)0)
#define ctm_bridge_gesture_note(...) ((void)0)
#define ctm_bridge_gesture_reset(id) ((void)0)
#define ctm_bridge_gesture_light_busy(controller) ((void)(controller), 0)
#define ctm_bridge_gesture_flush_device_added() \
    (SDL_FlushEvent(SDL_JOYDEVICEADDED), SDL_FlushEvent(SDL_CONTROLLERDEVICEADDED))
#define ctm_bridge_gesture_not_a_pad(device_index) ((void)(device_index), false)

#endif

#ifdef __cplusplus
}
#endif


/* ⭐⭐ SILENCE EVERY CONTROLLER'S MICROPHONE, BEFORE SDL OPENS ANY OF THEM.
 *
 * Declared here rather than in a bridge-core header because this is the only
 * one of ours the app already includes -- adding an include to upstream's
 * app.c for one call would be a wider change than the call itself.
 *
 * ⚠️ MUST BE CALLED BEFORE SDL's controller subsystem starts. A DualSense told
 * to stream microphone audio keeps doing it when a program dies -- it forgets
 * only when its Bluetooth link drops. An app that crashed while one was
 * streaming comes back to find SDL reading encoded sound as sticks and
 * buttons. Measured 2026-08-13; the menus activated themselves until the
 * controller was powered off.
 *
 * Nothing in this app arms a microphone. This exists for the state we cannot
 * cause and could not otherwise escape. */
void ctm_mic_safety_disarm_all(void);

#endif /* CTM_BRIDGE_GESTURE_H */
