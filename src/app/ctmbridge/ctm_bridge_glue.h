#ifndef CTM_BRIDGE_GLUE_H
#define CTM_BRIDGE_GLUE_H

/* Thin moonlight-facing facade over the embedded CTM bridge core. The app calls
 * only what is declared here; everything else (enumeration, controller
 * bridging, the stopSniff keep-alive) stays inside the ctmbridge lib so the
 * core's headers don't leak into moonlight-lib. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Tell the bridge where the Windows CTM agent is: the PC the stream comes
 * from, by its address or its name. Call before ctm_bridge_start(). NULL or ""
 * clears it, and nothing can bridge until it is set again; there is no
 * discovery any more. Port 0 keeps the default agent port. */
void ctm_bridge_set_host(const char *host, int port);

/* The app's signer for the pairing proof a bridge command carries (the
 * core's shared/agent_proof.inl): signs `message` with the key this TV paired
 * with the PC's streaming host, filling `fingerprint` (32 hex and a NUL) and
 * `signature` (base64, NUL-ended); false when it cannot. NULL: bridge
 * commands go plainly. src/app/stream/bridge_proof.c is the one handed in.
 * Call before ctm_bridge_start(). */
typedef bool (*ctm_bridge_signer_fn)(const unsigned char *message, size_t len,
                                     char *fingerprint, char *signature, size_t signature_len);
void ctm_bridge_use_pairing_signer(ctm_bridge_signer_fn signer);

/* "Enable Device Bridging", handed in. Off, a stream starts nothing of the
 * bridge's own: no agent probe, no stopSniff worker. The
 * stream still counts as up, and the first plug brings the core up as any plug
 * does. Call before ctm_bridge_start(). */
void ctm_bridge_set_enabled(bool enabled);

/* Start the bridge for a stream: enumerate controllers, start the agent probe
 * and the stopSniff keep-alive -- or, with bridging off, only mark the stream
 * up. Idempotent (a second call while active is a no-op).
 * Returns true. */
bool ctm_bridge_start(void);

/* Switch the UNBRIDGE chord on or off. ⭐ The app owns the setting and the
 * bridge half of the gesture; this passes the other half to the core. */
void ctm_bridge_set_gesture_enabled(bool enabled);

/* Which confirmation signals the bridge may make, and whether it captures the
 * controller's microphone. ⭐ Set when a stream starts. */
void ctm_bridge_set_signals(bool light, bool rumble, bool tone);
void ctm_bridge_set_tone_gap(int ms);

void ctm_bridge_set_mic_capture(bool on);

/* Hold a bridged controller's input while the TV's overlay is open, so
 * navigating the panel does not also play the game. ⭐ Reports are blanked, not
 * dropped -- a held button is released rather than left stuck. */
void ctm_bridge_set_input_held(bool held);

/* ⭐ While the TV's own controls hold the bridged pads (a Windows lock, a User Account
 * Control prompt, Desktop Mode: stream/input/lock_keys.h), their PS button still goes to
 * the PC (rhoquinn8217, 2026-11-13: "PS button should go to windows(start steam)"): the
 * core keeps it in each held report's blank. Not while the overlay holds input. */
void ctm_bridge_set_home_passes(bool passes);

/* Who to tell when a bridged keyboard presses the overlay's shortcut,
 * Ctrl+Alt+Shift+S. ⚠️ Called on the keyboard's input thread. */
void bridge_set_overlay_request(void (*cb)(void));

/* Who to tell when a bridged keyboard presses one of the app's other
 * shortcuts, Ctrl+Alt+Shift and 'A', 'C', 'M' or 'N', and when a bridged mouse is
 * first used after its bridge. ⚠️ Both are called on the device's input
 * thread. */
void bridge_set_shortcut_request(void (*cb)(char letter));
void bridge_set_pointer_used_request(void (*cb)(void));

/* ⭐ A bridged device's mouse binding on the TV cursor (2026-12-17,
 * input/host_pointer.h). `bridge_set_tv_cursor`: the TV cursor is on or off,
 * as the app has it now; each bridge's connection tells its listener. It only
 * stores the value, so the app's loop calls it every pass.
 * `bridge_set_host_pointer_request`: who is handed each of the listener's
 * pointer messages, and one with everything 0 when a connection ends with a
 * button held. `key` tells one bridge from another and is never read.
 * ⚠️ Called on the bridge's connection thread. */
void bridge_set_tv_cursor(bool on);
void bridge_set_host_pointer_request(void (*cb)(const void *key, int dx, int dy, unsigned buttons, int wheel));

/* Stop bridging: unplug all sessions and stop the keep-alive thread. Idempotent. */
void ctm_bridge_stop(void);

/* The stop when the app quits: no release signals, so every BRIDGE_STOP goes
 * out before webOS ends the app, about a second after closing it. */
void ctm_bridge_stop_quietly(void);

/* True while the bridge is active. */
bool ctm_bridge_active(void);

/* One detected device, for the overlay's manual plug list. */
typedef struct {
    int index;      /* opaque device index; pass to ctm_bridge_plug/unplug_index */
    char name[128];
    char vid[8];
    char pid[8];
    /* "ds5", "ds5_usb", "ds5e", "ds5e_usb", "ds4", "ds4_usb", "xbox", "puck",
     * "hid". ⓘ Sixteen (code review, 2026-10-05): eight cut "ds5e_usb" to
     * "ds5e_us" in the control port's `devices`. */
    char kind[16];
    char bus[8];    /* "USB" / "BT" */
    char mac[24];   /* BT MAC (e.g. "58:10:31:..."), empty for USB */
    /* ⭐ The hidraw node, which is the identity everything else in this project
     * speaks -- SDL returns it as the controller path on webOS, and the bridge
     * plugs by it. `index` above is only valid until the next enumerate; this
     * is not. */
    char node[64];
    bool plugged;
    /* ⭐ The core's serial for the device: its uniq, or the USB serial number
     * where no driver filled uniq. What every controller but a DualSense is
     * known by. */
    char serial[64];
    /* A game controller rather than a keyboard, mouse or other device. */
    bool controller;
    /* "controller", "keyboard", "mouse" or "other" -- what its HID description
     * says it is, for a person reading the row. */
    char type[12];
    /* ⭐ WHICH PHYSICAL DEVICE THIS PART IS PART OF (2026-09-14). Every part of
     * one USB device has the same `group`; anything not on USB is its own. */
    char group[96];
    char device_name[128];   /* the USB device's maker and product, or "" */
    char usb_serial[64];     /* the USB device's own serial, zeros and all, or "" */
    int iface;               /* the USB interface number, -1 when unknown */
    /* ⭐ A SOUND CARD OF ITS OWN, on its own USB device (2026-11-05), as a
     * second-model DS4 on a cable and the DS4Dongle have. Asked only for a DS4
     * on a cable, the one kind whose Auto Bridge tick waits on it
     * (input/auto_bridge.c); false for every other device. */
    bool own_card;
} ctm_bridge_dev_t;

/* ⭐ Identity strings, answered by the core's own rules so the TV and the bridge
 * cannot disagree. Usable: some letter or digit that is not a zero. Same: equal
 * once case and punctuation are gone. MAC-shaped: six hex pairs. */
bool bridge_identity_usable(const char *s);
bool bridge_identity_same(const char *a, const char *b);
bool bridge_identity_mac_shaped(const char *s);

/* Ask for a fresh reading of whether the USB server is answering. ⭐ Returns at
 * once; the answer lands on the next refresh. */
void ctm_bridge_agent_recheck(void);

/* Whether the last failed plug could not REACH the listener (its connect
 * failed), as against a refusal. The gesture tries once more on this. */
bool ctm_bridge_last_plug_unreachable(void);

/* How many releases are still running on their own threads. ⓘ Asked by the
 * TV's keyboard grab before it looks again: a keyboard still being
 * released counts as bridged, and would be skipped, so the grab waits until
 * none are running. */
int ctm_bridge_releases_in_flight(void);

/* True once a probe or a command has reached a verdict about the USB server.
 * ⭐ Until then the answer to ctm_bridge_agent_online() means nothing. */
bool ctm_bridge_agent_probed(void);

/* Is the USB server answering? ⓘ Its address is reported by ctm_bridge_agent()
 * whether or not it is. */
bool ctm_bridge_agent_online(void);

/* ⭐ Is Windows locked on the PC, as DS5-USBIP says (rhoquinn8217, 2026-11-01)? It
 * takes no new bridge while it is. False when it has not said, or is offline. */
bool ctm_bridge_agent_locked(void);

/* ⭐ DESKTOP MODE HANDED OVER TO DS5-USBIP (rhoquinn8217, 2026-11-12;
 * ui/streaming/desktop_mode.h): while on, each bridge asks DS5-USBIP for its desktop
 * config, default_windows_config, for that bridge alone ("desktop_link=1", the core's
 * g_desktop_link_ask). Off by default. */
void ctm_bridge_set_desktop_link(bool on);

/* ⭐ A User Account Control prompt up on the PC, and its kind, as DS5-USBIP last
 * said (rhoquinn8217, 2026-11-09: "insure that the controller will be able to
 * answer any UAC prompt in any case"). None when it has not said, is offline or
 * is older than the word, and always none while Windows is locked. */
typedef enum {
    CTM_BRIDGE_UAC_NONE = 0,
    CTM_BRIDGE_UAC_CONSENT,       /* Yes or No */
    CTM_BRIDGE_UAC_CREDENTIALS,   /* it can ask for a password or PIN */
} ctm_bridge_uac_t;

ctm_bridge_uac_t ctm_bridge_agent_uac(void);

/* ⭐ Is this device one the PC just restarted (a DS4Dongle whose settings it
 * changed), so it is to be bridged again as it comes back? True once per
 * restart, within seconds of it. */
bool ctm_bridge_expected_back(const ctm_bridge_dev_t *d);

/* ⭐ What the PC dropped when DS5-USBIP stopped answering mid-stream
 * (ctm_bridge_reap_gone_hosts notes it), for Auto Bridge to bridge again once
 * DS5-USBIP answers: ticked or not, and never what was released by hand.
 * Is anything noted? */
bool ctm_bridge_lost_pending(void);
/* Is this device one of them? `has` only looks; `take` is true once, as it
 * comes off the list. */
bool ctm_bridge_lost_has(const ctm_bridge_dev_t *d);
bool ctm_bridge_lost_take(const ctm_bridge_dev_t *d);
/* Forget them all: at a stream's end, and after Auto Bridge has looked. */
void ctm_bridge_lost_forget(void);

/* ⭐ Can this TV app and DS5-USBIP on the PC work together (rhoquinn8217,
 * 2026-10-08)? Read from the listener's answers by the core
 * (protocol_level.inl); not known until one has come, nor while it is offline.
 * When they cannot, the TV refuses to bridge and says which side to update. */
typedef enum {
    CTM_BRIDGE_COMPAT_UNKNOWN = 0,
    CTM_BRIDGE_COMPAT_OK,
    CTM_BRIDGE_COMPAT_UPDATE_PC,   /* DS5-USBIP on the PC is too old for this app */
    CTM_BRIDGE_COMPAT_UPDATE_TV    /* this app is too old for DS5-USBIP on the PC */
} ctm_bridge_compat_t;
ctm_bridge_compat_t ctm_bridge_agent_compat(void);

/* Which side to update and why, in a sentence, or "" when neither needs it. */
const char *ctm_bridge_agent_update_advice(void);

/* Write the Windows agent's host (or "not set") into out (NUL-terminated),
 * whether or not anything answers there: ctm_bridge_agent_online() says that.
 * For the overlay header and the control port's status. */
void ctm_bridge_agent(char *out, size_t out_len);

/* Re-enumerate and fill out[0..max-1] with the detected devices; returns the
 * count. A row is acted on with ctm_bridge_plug_row()/unplug_row(), which find
 * its device again by node, so a scan in between cannot move the press onto
 * another device. */
int ctm_bridge_list(ctm_bridge_dev_t *out, int max);

/* The same list, but WITHOUT bringing the bridge core up: no stopSniff worker
 * and no broadcast for an agent that cannot exist before a host is chosen.
 * ⭐ For the settings pane, which lists devices with no stream running. */
int ctm_bridge_list_quiet(ctm_bridge_dev_t *out, int max);

/* The two lists from the last scan, with no new one (the first ever still
 * scans), and how old that scan is in ms (UINT64_MAX: none yet). A caller that
 * knows when its device appeared reads the last scan when it is younger than
 * that: one scan, not three, for a device that connects mid-stream. */
int ctm_bridge_list_known(ctm_bridge_dev_t *out, int max);
int ctm_bridge_list_quiet_known(ctm_bridge_dev_t *out, int max);
uint64_t ctm_bridge_scan_age_ms(void);

/* Is the controller behind this hidraw node already bridged? A plug attempt
 * cannot answer this -- it returns false both when already plugged and when
 * genuinely refused. */
bool ctm_bridge_node_is_plugged(const char *node);

/* What the HID description behind a hidraw node says the part is, by the
 * core's own rule (the one each row's type comes from): "controller",
 * "keyboard", "mouse", or "" for anything else. NULL when the node is not a
 * hidraw node or cannot be read. ⓘ It opens the node for its description and
 * nothing else: no scan and no report, cheap enough for the moment SDL offers
 * a controller (2026-11-11). */
const char *ctm_bridge_node_says(const char *node);

/* Every bridged mouse part: its hidraw node, and whether a report of it has
 * said something since its bridge. ⓘ A receiver's mouse part with nothing
 * behind it is one too, and is never used. Fills out[0..max-1], returns the
 * count; a walk of the session table, no enumeration. */
typedef struct {
    char node[64];
    bool used;
} ctm_bridge_pointer_t;
int ctm_bridge_bridged_pointers(ctm_bridge_pointer_t *out, int max);

/* ⭐ The overlay's volume (input/overlay_volume.h): every bridged device's
 * node, and for a pad the core reads, its right stick, -32768 up to 32767
 * down, and its click, as read from the pad's own report while the overlay
 * holds input (its held_stick.inl). `reading` false: nothing read since the
 * overlay opened, or a device the core reads no stick from. ⓘ Every bridged
 * device is listed so the app can leave SDL's copy of one alone. Returns how
 * many. */
typedef struct {
    char node[64];
    bool reading;
    int y;
    bool click;
} ctm_bridge_stick_t;
int ctm_bridge_held_sticks(ctm_bridge_stick_t *out, int max);

/* ⭐ The TV's pointer (input/touchpad_pointer.h): every bridged device's
 * node, and for a pad whose touch the core reads, its touchpad as read from
 * the pad's own report while the overlay holds input (the core's
 * held_touch.inl): how many fingers, 0 to 2; the touch's contact count, which
 * a new touch changes; the first touch's X, 0 to 1919, and Y, 0 to 1079; and
 * the click. `reading` false: nothing read since the overlay opened, or a pad
 * whose touch the core does not read. Returns how many.
 * ⭐ Under the TV's own controls too, a lock, a prompt and Desktop Mode, for the
 * PC's mouse (stream/input/bridged_touchpad.h), which needs where each finger
 * is: the second touch alone as well (the core's held_touch_ds5_second), its
 * count and place, and `fingers2` 0 while it is up, 1 while it is down alone, 2
 * while both are. As both count the fingers, two that disagree were read a
 * report apart. */
typedef struct {
    char node[64];
    bool reading;
    int fingers;
    int id;
    int x, y;
    bool click;
    int fingers2;
    int id2;
    int x2, y2;
} ctm_bridge_touch_t;
int ctm_bridge_held_touches(ctm_bridge_touch_t *out, int max);

/* ⭐ A webOS pop-up (input/webos_popup.h): every bridged device's node, and
 * for a pad whose layout the core reads, its d-pad, Cross (A) and Circle (B)
 * and its left stick, as read from the pad's own report while input is held
 * (the core's held_nav.inl). The stick runs -32768 to 32767, Y down, as SDL
 * gives one. `reading` false: nothing read since the hold began, or a pad
 * whose layout the core does not read. Returns how many. */
typedef struct {
    char node[64];
    bool reading;
    bool up, down, left, right;
    bool south, east;
    int lx, ly;
} ctm_bridge_nav_t;
int ctm_bridge_held_navs(ctm_bridge_nav_t *out, int max);

/* True for a Bluetooth DualSense. */
bool ctm_bridge_node_is_bluetooth(const char *node);

/* A colour on a Bluetooth DualSense, written past SDL, with the light's
 * takeover first when take_over is set: the core's ds5_light.inl says why.
 * True when it went out. */
bool ctm_bridge_ds5_bt_paint(const char *node, uint8_t r, uint8_t g, uint8_t b, bool take_over);

/* Has a Bluetooth DualSense finished its connection animation, so that it will
 * take a colour? Read off its own clock in the reports waiting on `fd`: its
 * hidraw node, opened O_RDONLY | O_NONBLOCK and kept open by the caller. Never
 * blocks. 1 over, 0 not yet, -1 nothing to read yet. */
int ctm_bridge_ds5_animation_over(int fd);

/* Will the core signal this controller itself? If so the app leaves it alone,
 * rather than adding a second, coarser signal on top. */
bool ctm_bridge_node_signals_itself(const char *node);

/* Signal a refused plug richly if this controller can be -- true if it did.
 * Bluetooth only: a cable needs a session to reach its sound card. */
bool ctm_bridge_signal_refused(const char *node);

/* The same refusal on a thread of its own, so the app's loop goes on
 * (2026-10-23). _begin says whether it started; _answer says -1 while it
 * plays, then once 1 (the core sounded it) or 0 (it could not: this side
 * signals instead). */
bool ctm_bridge_signal_refused_begin(const char *node);
int ctm_bridge_signal_refused_answer(const char *node);

/* Plug whichever device owns this /dev/hidrawN. When: a local gesture on the
 * controller itself named a device -- its node is the only identifier that
 * separates two otherwise identical controllers. Returns true if it plugged. */
bool ctm_bridge_plug_node(const char *node);

/* The same plug on a thread of its own, so the app's loop goes on (2026-10-28):
 * a plug scans every device and a DS4's plays its handover tone first.
 * _begin says whether it started; _answer says -1 while it runs, then once
 * 1 (plugged), 0 (refused) or 2 (refused: the listener was not reached). */
bool ctm_bridge_plug_node_begin(const char *node);
int ctm_bridge_plug_node_answer(const char *node);

/* Manually plug / unplug the device a row from ctm_bridge_list() names, found
 * again by its node (by name for the TV's remote, which has none). */
bool ctm_bridge_plug_row(const ctm_bridge_dev_t *row);
/* ⭐ Release any controller whose host has gone (T-127). ⓘ Cheap -- walks the
 * session table, never enumerates. Call it from a tick; it returns how many it
 * released so the caller can log only when it acts. */
int ctm_bridge_reap_gone_hosts(void);
/* ⭐ Release any session whose DEVICE has gone: a bridged keyboard asleep, a
 * cable pulled. As cheap as the one above, and called beside it. */
int ctm_bridge_reap_gone_devices(void);

/* ⭐ Ask the USB server on the host to open its settings window, for a device
 * that is bridged: the overlay's DS5-USBIP button. The request goes out on
 * that device's own connection, so the window opens on its tab. With several
 * bridged it is the first controller the panel lists, or the first device
 * when none is a controller. True when it was sent, with the device's name in
 * `name`; false when nothing is bridged and connected. */
bool ctm_bridge_open_config(char *name, size_t name_len);

/* Would ctm_bridge_open_config reach a device right now? The same test,
 * without asking: a live session for a bridged device other than the TV's
 * remote. 1 yes, 0 no, -1 when it cannot say without waiting, because the
 * device list or the core's session table is being worked on. ⓘ For the
 * DS5-USBIP button's look, on the interface thread, which must not wait. */
int bridge_open_config_ready(void);

void ctm_bridge_unplug_row(const ctm_bridge_dev_t *row);

/* TV pointer -> host mouse (synthesizer, kind "hid"): bridged only when asked,
 * from the Magic Remote's row in the panel or the control port. While
 * active, the streaming input path feeds pointer state here INSTEAD of the
 * moonlight mouse channel (single input authority on the host). x/y in
 * surface coords of a w x h surface; buttons bit0=left bit1=right
 * bit2=middle; wheel in detents. */
bool ctm_bridge_pointer_active(void);
void ctm_bridge_pointer_feed(int x, int y, int w, int h, unsigned buttons, int wheel);
/* Send a keyboard key (HID Keyboard/Keypad usage; SDL scancodes for arrows /
 * Enter equal the HID usage) through the pointer device's keyboard report. */
void ctm_bridge_pointer_feed_key(unsigned hid_usage, bool down);

/* The commit of the bridge core this build was made from, as the build
 * recorded it (src/app/ctmbridge/CMakeLists.txt): twelve hex digits, or
 * "unknown". A build made against a core folder that is not the recorded commit
 * says so here too. */
const char *bridge_core_commit(void);

#ifdef __cplusplus
}
#endif

#endif /* CTM_BRIDGE_GLUE_H */
