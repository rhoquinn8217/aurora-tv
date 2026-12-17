/* moonlight-facing glue for the embedded CTM bridge core. Replicates the startup
 * the core's standalone app did (stopSniff worker -> agent probe -> enumerate
 * -> bridge; that app left the core's repo on 2026-10-07), minus the LVGL UI. Runs the bridge in-process; the
 * controller threads own the physical HID (hidraw + EVIOCGRAB), so moonlight
 * stops forwarding a controller while it is bridged: one controller at a time,
 * by the app (gesture_moonlight_set_excluded in input/ctm_bridge_gesture.c). */

#include "ctm_bridge_glue.h"

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#include "ctm_state.h"   /* core API + shared globals (g_running, g_scan, ...) */
#include "ctm_hid.h"     /* a node's HID description, read as the core reads it */
#include "ctm_hostmouse.h" /* TV-pointer synthesizer feed (kind "hid") */
#include "device_identity.inl" /* the identity rules, shared with the core */
#include "protocol_level.inl"   /* whether this app and the listener can work together */
#include "held_touch.inl"       /* a bridged pad's touchpad, for the TV's pointer */
#include "held_nav.inl"         /* a bridged pad's d-pad and buttons, for a webOS pop-up */

static bool s_active = false;

void ctm_bridge_set_host(const char *host, int port)
{
    ctm_bridge_set_agent_host(host, port);
}

void ctm_bridge_use_pairing_signer(ctm_bridge_signer_fn signer)
{
    ctm_bridge_set_proof_signer(signer);
}
/* ⓘ AUTO-PLUG IS GONE, and so is the switch that kept it off. It plugged ALL
 * recognised controllers on stream start. On a TV with one controller that is a
 * convenience; on a hub carrying a keyboard, a mouse and a controller it takes
 * all of them --
 * bridging claims a device exclusively, so the keyboard and mouse stop working
 * on the TV, and every session opens with a cascade of connect chimes and a
 * cleanup. Observed on three TVs.
 *
 * Nothing needs it now: a controller is bridged by its gesture, the overlay
 * panel or the user's own Auto Bridge marks. ⛔ The pinned `s_autoplug = false`
 * and the three branches it guarded were removed 2026-09-15 (a switch nobody
 * can turn on reads as a choice somebody is making). */

/* When the last scan began, on the monotonic clock: a device that connects
 * mid-stream was scanned for up to three times in a few seconds (its bus,
 * Auto Bridge's look, the arrival watch), each 0.25 to 0.85 s on the U5s and
 * far more with a Bluetooth DS4 bridged. A caller that knows when its device
 * appeared reads the last scan when it is younger than that (2026-10-23).
 * ⓘ 32 bits, which the TV's 32-bit CPU reads and writes whole from any thread;
 * the age wraps every 49 days, harmless for an age that matters for seconds. */
static volatile uint32_t s_scan_at_ms;
static volatile bool s_scanned;

static uint32_t glue_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

uint64_t ctm_bridge_scan_age_ms(void)
{
    return s_scanned ? (uint64_t)(uint32_t)(glue_now_ms() - s_scan_at_ms) : UINT64_MAX;
}

/* ⏱️ EVERY SCAN TIMED, AND A SLOW ONE NAMED (2026-10-28). With a Bluetooth DS4
 * bridged, a write to it holds the kernel's lock over every hidraw node for up
 * to five seconds, and a scan opens and asks every node: on the rooted monitor
 * the app's loop went still for 15 s after one was bridged, and nothing said
 * which scan it had been. Past this, the scan is logged with what asked. */
#define SCAN_SLOW_MS 300

/* Enumerate + build the logical model + Stage-1 puck enumeration capture. The
 * Steam puck only exposes its full composite if g_puck_enum is cached BEFORE the
 * plug; the standalone app did this in its refresh_devices(), so the glue must too.
 * `why` is what asked, for the log of a slow one. */
static void ctm_glue_enumerate(const char *why)
{
    const uint32_t started = glue_now_ms();
    s_scan_at_ms = started;
    s_scanned = true;
    enumerate_devices(&g_scan);
    build_logical_devices(&g_scan, &g_devices);
    bool puck = false;
    for (int i = 0; i < g_devices.count; ++i) {
        if (strcmp(bridge_kind_for_item(&g_devices.items[i]), "puck") == 0) {
            puck_enum_capture(g_devices.items[i].vid, g_devices.items[i].pid);
            puck = true;
            break;
        }
    }
    if (!puck) {
        g_puck_enum.valid = 0;
    }
    const uint32_t took = glue_now_ms() - started;
    if (took > SCAN_SLOW_MS) {
        log_append("ctm glue: slow scan, %u ms, for %s", (unsigned)took, why ? why : "?");
    }
}

/* Serialises every g_devices/g_scan access: the scan and the lists built from
 * it are read and rebuilt from more than one thread. */
static pthread_mutex_t s_dev_mutex = PTHREAD_MUTEX_INITIALIZER;

/* ⓘ NO HOTPLUG MONITOR (code review, 2026-10-05). The core's monitor thread
 * walked sysfs once a second through every stream and called a callback that
 * did nothing: what it once did, plugging everything that appeared, was taken
 * out because bridging claims a device the TV is using. Noticing is left to
 * the device scans that already run. */

/* Core bring-up shared by ctm_bridge_start(), the two plug calls and the
 * in-stream device list: the stopSniff worker and a scan. Without the worker,
 * a controller plugged from the overlay panel alone attaches over usbip but
 * falls into BT sniff mode -- enumerates on the host yet feels dead.
 * Idempotent.
 * ⛔ NOTHING THAT IS ASKED OUTSIDE A STREAM CALLS THIS (code review,
 * 2026-10-05). The questions below -- is this node plugged, is it Bluetooth,
 * will the core signal it, signal its refusal -- are asked there too: the
 * gesture checks a pad it bridged until it reads unplugged, which is after the
 * stream has ended, and a bridge gesture held in the launcher asks about its
 * refusal. Each one brought the core back up, until the next stream ended.
 * They scan for themselves. ⓘ Every caller of ctm_bridge_list() runs in a
 * stream. */
static bool s_core_up = false;

/* ⭐ Who to tell when a bridged keyboard presses Ctrl+Alt+Shift+S (rhoquinn8217,
 * 2026-09-13). Its grab keeps the keys from Aurora's own shortcuts, so the core
 * finds the shortcut and calls this from the keyboard's input thread. ⓘ Set by
 * the app, which owns the event bus; this library cannot include it. */
void bridge_set_overlay_request(void (*cb)(void))
{
    controller_set_overlay_cb(cb);
}

/* ⭐ The same for the app's other shortcuts, A, M and N, and for a bridged
 * mouse's first use (rhoquinn8217, 2026-10-11): the core's kbd_chord.inl and
 * pointer_layout.inl say what each is. */
void bridge_set_shortcut_request(void (*cb)(char letter))
{
    controller_set_shortcut_cb(cb);
}

void bridge_set_pointer_used_request(void (*cb)(void))
{
    controller_set_pointer_used_cb(cb);
}

/* ⭐ A device's mouse binding on the TV cursor (rhoquinn8217, 2026-12-17): the
 * core's ctm_controller.h says what each is. */
void bridge_set_tv_cursor(bool on)
{
    ctm_controller_set_tv_cursor(on ? 1 : 0);
}

void bridge_set_host_pointer_request(void (*cb)(const void *key, int dx, int dy, unsigned buttons, int wheel))
{
    controller_set_host_pointer_cb(cb);
}

static void ctm_glue_ensure_core(void)
{
    if (s_core_up) {
        return;
    }
    g_running = true;

    /* Keep every bridged BT controller out of sniff mode for the session.
     * ⓘ The worker reads the core's session table itself, so a plug has
     * nothing to tell it. */
    if (!g_stop_sniff_thread_started) {
        if (pthread_create(&g_stop_sniff_thread, NULL, stop_sniff_worker, NULL) == 0) {
            g_stop_sniff_thread_started = true;
            log_append("ctm glue: stopSniff worker started");
        } else {
            log_append("ctm glue: stopSniff worker start failed");
        }
    }

    if (!agent_is_known()) {
        log_append("ctm glue: no agent address yet -- a stream sets it");
    }
    ctm_glue_enumerate("the bridge's start");
    s_core_up = true;
}

/* ⭐⭐ THE GESTURE SETTING, HANDED IN RATHER THAN READ.
 *
 * ⛔ This target cannot see the app's headers on purpose -- it is the seam that
 * has to stay thin if a bridge is ever contributed upstream -- so the setting
 * arrives the same way the host address does: the caller reads it and passes
 * it, and nothing here knows what a preference file is.
 *
 * ⓘ The gesture has two halves in two places: the app detects the BRIDGE chord,
 * and the core detects the UNBRIDGE chord, because once bridged a controller's
 * touchpad reports come through the bridge and the app cannot see them. ➡️ One
 * user setting, so both are told; this is the core's half.
 *
 * ⓘ Set once when a stream starts, which is right: it cannot change during one,
 * and leaving a stream by any route unbridges everything anyway. */
void ctm_bridge_set_gesture_enabled(bool enabled)
{
    ctm_gesture_set_enabled(enabled ? 1 : 0);
}

/* ⭐⭐ "ENABLE DEVICE BRIDGING", HANDED IN THE SAME WAY (code review,
 * 2026-10-05). Only Auto Bridge asked it, so every stream started the agent
 * probe, the hotplug watch and the stopSniff worker, fresh installs included,
 * where bridging was off by default then.
 * ⓘ Off, ctm_bridge_start() still marks the stream up: the control port is
 * ungated by design and bridges with the switch off, and a plug brings the
 * core up itself. */
static bool s_enabled = true;

void ctm_bridge_set_enabled(bool enabled)
{
    s_enabled = enabled;
}

/* ⭐ WHICH SIGNALS THIS SIDE MAY MAKE, and whether the microphone is captured.
 *
 * ⓘ Handed in rather than read here: this target cannot see the app's headers
 * on purpose, and that seam is what has to stay thin if a bridge is ever
 * contributed upstream. Same shape as the host address and the gesture switch. */
void ctm_bridge_set_signals(bool light, bool rumble, bool tone)
{
    ctm_signals_set_enabled(light ? 1 : 0, rumble ? 1 : 0, tone ? 1 : 0);
}

/* The settle before a Bluetooth DS4's handback tone, in ms. Memory only. */
void ctm_bridge_set_tone_gap(int ms)
{
    ctm_tone_gap_set_ms(ms);
}

void ctm_bridge_set_mic_capture(bool on)
{
    ctm_mic_capture_set_enabled(on ? 1 : 0);
}

/* ⭐⭐ HOLD OR RELEASE A BRIDGED CONTROLLER'S INPUT.
 *
 * ⓘ Called as the TV's own overlay opens and closes -- see app_ui_open. The
 * core blanks each report while held rather than dropping it, so a button that
 * was down when the overlay opened is actually released in the game instead of
 * staying stuck. ⭐ Audio, rumble, the lightbar and the unbridge chord all keep
 * working throughout.
 *
 * ⓘ Safe with nothing bridged: the flag is only read in the relay path, and
 * with no session there is nothing to relay. */
void ctm_bridge_set_input_held(bool held)
{
    ctm_input_set_held(held ? 1 : 0);
}

void ctm_bridge_set_home_passes(bool passes)
{
    ctm_input_set_home_passes(passes ? 1 : 0);
}

/* Defined below, with the pads that come straight back. */
static void glue_pad_will_return(const ctm_controller_dev_t *dev);

bool ctm_bridge_start(void)
{
    if (s_active) {
        return true;
    }
    if (!s_enabled) {
        s_active = true;
        /* ⭐ BUT THE PROBE STILL ASKS THE PC (2026-11-09). Windows' lock and its
         * User Account Control prompts are answered with the controller whether
         * bridging is on or off (stream/input/lock_keys.h), and only the probe
         * hears of them. It never started with bridging off, so neither did the
         * lock's controls. Nothing else starts: no worker, no scan, no bridge. */
        ctm_agent_probe_start();
        ctm_agent_probe_park(false);
        log_append("ctm glue: stream up, bridging off -- only the probe started, for the lock and its prompts");
        return true;
    }
    ctm_glue_ensure_core();
    /* A DS4Dongle the PC restarts is taken again when it returns. */
    ctm_controller_set_return_cb(glue_pad_will_return);

    /* ⭐⭐ START THE AGENT PROBE WHEN THE BRIDGE COMES UP, not when something is
     * first plugged.
     *
     * ⛔ THE FAULT: ctm_bridge_gesture_init is called from plug_in_item -- the
     * PLUG path -- so the probe only ever started once a device had actually
     * been bridged. ⚠️ With the USB server down you cannot bridge anything, so
     * the probe never started, so the panel never learned it was down and
     * showed its default instead. ➡️ It was worst exactly when it mattered most.
     *
     * ⓘ Found 2026-08-20 after the panel read ONLINE with the listener stopped:
     * the log had no `agent probe thread started` line for that run at all.
     *
     * ⓘ Safe to call more than once -- it starts a worker only if one is not
     * already running. */
    ctm_bridge_gesture_init();
    /* The probe asks the PC only during a stream: woken here, with a probe at
     * once, and parked again by ctm_bridge_stop (2026-10-23). */
    ctm_agent_probe_park(false);

    /* The TV pointer used to be bridged here unconditionally, whatever the
     * auto-plug setting said -- the third path that claimed a device without
     * being asked, and the one that kept appearing in the host's log as
     * ctm-remote.
     *
     * It is also redundant now. It existed because enabling the bridge put the
     * session into view-only, which silenced moonlight's own mouse; bridging
     * the pointer was the only way to get one to the host. That was fixed on
     * 2026-08-05 -- moonlight's mouse works with the bridge on -- so this was
     * claiming a device for a job already done.
     *
     * The overlay row still plugs it deliberately for anyone who wants it. */

    s_active = true;
    return true;
}

/* The listing itself. Enumerates and fills; brings NOTHING up. */
static int glue_list_locked_body(ctm_bridge_dev_t *out, int max, bool scan)
{
    pthread_mutex_lock(&s_dev_mutex);
    if (scan || !s_scanned) {
        ctm_glue_enumerate("a device list");
    }
    int n = 0;
    for (int i = 0; i < g_devices.count && n < max; ++i) {
        logical_device_t *item = &g_devices.items[i];
        /* Skip phantom / unconnected entries the enumerate surfaces (no VID:PID).
         * (Pre-existing in the shared enumerate; we just don't show the junk.) */
        if (item->vid[0] == '\0' || item->pid[0] == '\0') {
            continue;
        }
        const char *kind = bridge_kind_for_item(item);
        out[n].index = i;   /* g_devices index, stable for plug/unplug this call */
        snprintf(out[n].name, sizeof(out[n].name), "%s", item->name);
        snprintf(out[n].vid, sizeof(out[n].vid), "%s", item->vid);
        snprintf(out[n].pid, sizeof(out[n].pid), "%s", item->pid);
        snprintf(out[n].kind, sizeof(out[n].kind), "%s", kind ? kind : "hid");
        snprintf(out[n].bus, sizeof(out[n].bus), "%s", item->bus);
        snprintf(out[n].mac, sizeof(out[n].mac), "%s", item->mac);
        snprintf(out[n].serial, sizeof(out[n].serial), "%s", item->serial);
        out[n].controller = item_is_controller(item);
        snprintf(out[n].type, sizeof(out[n].type), "%s", item_type_label(item));
        /* The first backing node is the one the bridge plugs, and the device it
         * belongs to is read from it. */
        out[n].node[0] = '\0';
        out[n].group[0] = '\0';
        out[n].device_name[0] = '\0';
        out[n].usb_serial[0] = '\0';
        out[n].iface = -1;
        out[n].own_card = false;
        for (int k = 0; k < item->device_count; ++k) {
            int j = item->device_indices[k];
            if (j >= 0 && j < g_scan.count && g_scan.devices[j].node[0]) {
                const device_info_t *dev = &g_scan.devices[j];
                snprintf(out[n].node, sizeof(out[n].node), "%s", dev->node);
                snprintf(out[n].group, sizeof(out[n].group), "%s", dev->group);
                snprintf(out[n].device_name, sizeof(out[n].device_name), "%s", dev->device_name);
                snprintf(out[n].usb_serial, sizeof(out[n].usb_serial), "%s", dev->usb_serial);
                out[n].iface = dev->iface_num;
                /* ⓘ A DS4 on a cable only: its Auto Bridge tick waits on this,
                 * and nothing else reads it. A few small files, no card opened. */
                if (strcmp(out[n].kind, "ds4_usb") == 0) {
                    out[n].own_card = ctm_controller_own_card_of(dev->node, dev->phys,
                                                                 (unsigned) strtoul(item->vid, NULL, 16),
                                                                 (unsigned) strtoul(item->pid, NULL, 16)) >= 0;
                }
                break;
            }
        }
        if (!out[n].group[0]) {
            snprintf(out[n].group, sizeof(out[n].group), "item:%s", item->key);
        }
        /* The TV's own Magic Remote row IS the pointer synthesizer (raw relay
         * of its LG-vendor descriptor would code-10 on Windows). */
        out[n].plugged = item_is_tv_remote(item) ? ctm_tv_pointer_active()
                                                 : (session_index_for_key(item->key) >= 0);
        n++;
    }
    pthread_mutex_unlock(&s_dev_mutex);
    return n;
}

int ctm_bridge_list(ctm_bridge_dev_t *out, int max)
{
    if (out == NULL || max <= 0) {
        return 0;
    }
    ctm_glue_ensure_core();
    return glue_list_locked_body(out, max, true);
}

int ctm_bridge_list_known(ctm_bridge_dev_t *out, int max)
{
    if (out == NULL || max <= 0) {
        return 0;
    }
    ctm_glue_ensure_core();
    return glue_list_locked_body(out, max, false);
}

/* ⭐⭐ THE SAME LIST WITHOUT WAKING ANYTHING (T-135, 2026-09-08).
 *
 * ⛔ ctm_bridge_list() calls ctm_glue_ensure_core(), which starts the stopSniff
 * worker: work that showing a list is no reason to start. ⓘ Until 2026-09-15
 * it also ran a broadcast probe for an agent that cannot exist before a host is
 * chosen; that probe is gone, and the address now only ever comes from a
 * stream starting.
 * ⚠️ The settings pane lists devices with no stream running, so it must not go
 * through that door.
 * ➡️ This enumerates and reports, and nothing else. */
int ctm_bridge_list_quiet(ctm_bridge_dev_t *out, int max)
{
    if (out == NULL || max <= 0) {
        return 0;
    }
    return glue_list_locked_body(out, max, true);
}

int ctm_bridge_list_quiet_known(ctm_bridge_dev_t *out, int max)
{
    if (out == NULL || max <= 0) {
        return 0;
    }
    return glue_list_locked_body(out, max, false);
}

/* The row behind a node in the last enumeration, or NULL. Caller holds
 * s_dev_mutex. */
static logical_device_t *item_for_node_locked(const char *node)
{
    for (int i = 0; i < g_devices.count; ++i) {
        logical_device_t *item = &g_devices.items[i];
        for (int k = 0; k < item->device_count; ++k) {
            int j = item->device_indices[k];
            if (j < 0 || j >= g_scan.count) {
                continue;
            }
            if (strcmp(g_scan.devices[j].node, node) == 0) {
                return item;
            }
        }
    }
    return NULL;
}

/* Is the controller behind this hidraw node already bridged?
 *
 * The same lookup a plug does, asked as a question instead. It exists because
 * a plug attempt cannot answer it: plugging something already plugged comes
 * back false, exactly like a genuine failure, so the gesture watcher showed a
 * refusal for something that had not failed.
 *
 * Answered here rather than in the bridge core deliberately -- the behaviour
 * being fixed is this app's, and the core is the part heading upstream.
 *
 * When: the gesture watcher at the moment it would otherwise plug, and every
 * 500 ms for each controller it bridged (PLUG_CHECK_MS).
 *
 * ⛔⛔ THE LAST SCAN FIRST, AND A NEW ONE ONLY FOR A NODE IT DOES NOT HAVE
 * (U5s, 2026-09-14, build 329). This used to enumerate on every call, and a
 * scan of fourteen parts took 0.25 to 0.85 s on the interface thread: with a
 * DualShock 4 and a GameSir's pad bridged through the gesture, the overlay and
 * the USB Bridge panel barely moved, and releasing those two -- not the Razer,
 * which is plugged directly and never checked -- is what freed it.
 * ⭐ Whether a device is bridged is the session table's answer, and that is
 * live. The scan only maps the node to its row's key, which a connected device
 * keeps, so a stale scan cannot make a live bridge look gone -- which also
 * removes the "a scan blinked" misses PLUG_MISSES exists for. */
/* ⭐ THE KEY OF A NODE THE GESTURE PLUGGED, NOTED AT THE PLUG (2026-10-28).
 * The check above runs every 500 ms for each pad the gesture bridged, and took
 * the device lock to turn the node into its row's key. A plug now runs on its
 * own thread (ctm_bridge_plug_node_begin) and holds that lock through its scan
 * and a Bluetooth DS4's handover tone, so the check would have held the app's
 * loop just as long. The key is noted when the plug succeeds, and the session
 * table, which has a lock of its own, answers. A node no longer bridged is
 * forgotten the first time it is asked about. */
#define PLUGGED_NODES_MAX 8
static struct {
    char node[64];
    char key[96];
} s_plugged_nodes[PLUGGED_NODES_MAX];
static pthread_mutex_t s_plugged_nodes_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Notes the key of the row behind `node`. Under s_dev_mutex. */
static void plugged_node_note_locked(const char *node)
{
    const logical_device_t *item = item_for_node_locked(node);
    if (item == NULL || !node || !node[0]) {
        return;
    }
    pthread_mutex_lock(&s_plugged_nodes_mutex);
    int slot = -1;
    for (int i = 0; i < PLUGGED_NODES_MAX; ++i) {
        if (strcmp(s_plugged_nodes[i].node, node) == 0) {
            slot = i;
            break;
        }
        if (slot < 0 && !s_plugged_nodes[i].node[0]) {
            slot = i;
        }
    }
    if (slot >= 0) {
        snprintf(s_plugged_nodes[slot].node, sizeof(s_plugged_nodes[slot].node), "%s", node);
        snprintf(s_plugged_nodes[slot].key, sizeof(s_plugged_nodes[slot].key), "%s", item->key);
    }
    pthread_mutex_unlock(&s_plugged_nodes_mutex);
}

/* 1 bridged, 0 not (and forgotten), -1 not a node noted at a plug. */
static int plugged_node_answer(const char *node)
{
    char key[96] = "";
    pthread_mutex_lock(&s_plugged_nodes_mutex);
    int slot = -1;
    for (int i = 0; i < PLUGGED_NODES_MAX; ++i) {
        if (s_plugged_nodes[i].node[0] && strcmp(s_plugged_nodes[i].node, node) == 0) {
            slot = i;
            snprintf(key, sizeof(key), "%s", s_plugged_nodes[i].key);
            break;
        }
    }
    pthread_mutex_unlock(&s_plugged_nodes_mutex);
    if (slot < 0) {
        return -1;
    }
    if (session_index_for_key(key) >= 0) {
        return 1;
    }
    pthread_mutex_lock(&s_plugged_nodes_mutex);
    if (strcmp(s_plugged_nodes[slot].node, node) == 0) {
        s_plugged_nodes[slot].node[0] = '\0';
    }
    pthread_mutex_unlock(&s_plugged_nodes_mutex);
    return 0;
}

bool ctm_bridge_node_is_plugged(const char *node)
{
    if (!node || !node[0]) {
        return false;
    }
    const int noted = plugged_node_answer(node);
    if (noted >= 0) {
        return noted == 1;
    }
    pthread_mutex_lock(&s_dev_mutex);
    logical_device_t *item = item_for_node_locked(node);
    if (item == NULL) {
        ctm_glue_enumerate("an is-plugged check");
        item = item_for_node_locked(node);
    }
    const bool plugged = item != NULL && session_index_for_key(item->key) >= 0;
    pthread_mutex_unlock(&s_dev_mutex);
    return plugged;
}

const char *ctm_bridge_node_says(const char *node)
{
    if (!node || strncmp(node, "/dev/hidraw", 11) != 0) {
        return NULL;
    }
    const int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return NULL;
    }
    uint8_t desc[4096];
    const uint32_t len = read_report_descriptor(fd, desc, sizeof(desc));
    close(fd);
    if (len == 0) {
        return NULL;
    }
    uint16_t page = 0, usage = 0;
    ctm_hid_top_usage(desc, len, &page, &usage, NULL);
    return identity_type_for_usage(page, usage);
}

/* The bridge kind of the row behind a node, or NULL. Caller holds s_dev_mutex
 * and has enumerated. */
static const char *kind_for_node_locked(const char *node)
{
    const logical_device_t *item = item_for_node_locked(node);
    return item != NULL ? bridge_kind_for_item(item) : NULL;
}

bool bridge_identity_usable(const char *s)
{
    return identity_usable(s) != 0;
}

bool bridge_identity_same(const char *a, const char *b)
{
    return identity_same(a, b) != 0;
}

bool bridge_identity_mac_shaped(const char *s)
{
    return identity_mac_shaped(s) != 0;
}

/* Signal a REFUSED plug richly, on whichever transport this is.
 *
 * Returns true if it did, false if the caller should fall back to SDL.
 *
 * ⭐ A refusal is the moment the user most needs telling, and until now it got
 * the coarsest signal we had -- because a failed plug leaves no session to
 * play through. Neither transport actually needs one:
 *
 *   Bluetooth: the signal is bytes to a device node, and the node is still
 *     there. Nothing about it depends on the host, which is the point, since
 *     the host being unreachable is WHY the plug failed.
 *
 *   Wired: the sound card exists because the controller is plugged into the
 *     TV, not because a bridge succeeded. ⚠️ But with two plugged in there is
 *     no telling which card is which, so that case declines and falls back. */
bool ctm_bridge_signal_refused(const char *node)
{
    if (!node || !node[0]) return false;
    char kind[16] = "";
    pthread_mutex_lock(&s_dev_mutex);
    /* The last scan first, as its siblings ask (2026-10-23): this ran right
     * after the plug's own scan, and a node's kind does not change. */
    if (item_for_node_locked(node) == NULL) {
        ctm_glue_enumerate("a refusal signal");
    }
    const char *k = kind_for_node_locked(node);
    if (k) {
        snprintf(kind, sizeof(kind), "%s", k);
    }
    pthread_mutex_unlock(&s_dev_mutex);

    if (strcmp(kind, "ds5") == 0 || strcmp(kind, "ds5e") == 0) {
        return ctm_signal_refused_bt(node) == 0;
    }
    /* ⭐⭐ A BLUETOOTH DS4 GETS ITS OWN TONE NOW (T-238). Its audio is SBC in a
     * 0x14 report rather than Opus in a 0x36, so it is a separate player --
     * but the same idea, and the same two notes, so one pad does not mean
     * something different from the other.
     * ⛔ "ds4" ONLY, never "ds4_usb": a cabled DS4 reaches its speaker through
     * a USB sound card and the pads here have none, so it falls through to the
     * SDL buzz below, which is correct rather than a gap. 🔗 T-229 item C. */
    if (strcmp(kind, "ds4") == 0) {
        return ds4_signal_refused_bt(node) == 0;
    }
    /* ⛔ The wired signal plays through a DualSense's sound card, taken by
     * elimination when the node's own cannot be told apart. For any other
     * controller that meant the refusal played on whichever DualSense was
     * free. ➡️ Anything that is not a DualSense returns false, and gets the SDL
     * buzz, which reaches every pad. */
    if (strcmp(kind, "ds5_usb") == 0 || strcmp(kind, "ds5e_usb") == 0) {
        return ctm_signal_wired_no_session(node, 2 /* BTSIG_REFUSED */) == 0;
    }
    return false;
}

/* ⭐ THE REFUSAL OFF THE APP'S LOOP (2026-10-23). Its tones and flashes take
 * 1.6 to 2.9 s on a Bluetooth DualSense, about 2.5 s on a DS4 and up to about
 * 5 s on a cable, and the gesture played them on the app's loop: nothing drew
 * and no pad was read meanwhile. Played on a thread of its own now; the
 * gesture asks for the answer each tick. A few pads at once at most. */
#define REFUSALS_MAX 4
enum { REFUSAL_FREE, REFUSAL_PLAYING, REFUSAL_SOUNDED, REFUSAL_SILENT };
static struct {
    char node[64];
    int state;
} s_refusals[REFUSALS_MAX];
static pthread_mutex_t s_refusal_mutex = PTHREAD_MUTEX_INITIALIZER;

static void *refusal_thread(void *arg)
{
    const int i = (int)(intptr_t)arg;
    char node[64];
    pthread_mutex_lock(&s_refusal_mutex);
    snprintf(node, sizeof(node), "%s", s_refusals[i].node);
    pthread_mutex_unlock(&s_refusal_mutex);
    const bool sounded = ctm_bridge_signal_refused(node);
    pthread_mutex_lock(&s_refusal_mutex);
    s_refusals[i].state = sounded ? REFUSAL_SOUNDED : REFUSAL_SILENT;
    pthread_mutex_unlock(&s_refusal_mutex);
    return NULL;
}

bool ctm_bridge_signal_refused_begin(const char *node)
{
    if (!node || !node[0]) return false;
    pthread_mutex_lock(&s_refusal_mutex);
    int slot = -1;
    int done = -1;
    for (int i = 0; i < REFUSALS_MAX; ++i) {
        const bool same = strcmp(s_refusals[i].node, node) == 0;
        if (s_refusals[i].state == REFUSAL_PLAYING && same) {
            pthread_mutex_unlock(&s_refusal_mutex);
            return true;   /* already playing for this pad */
        }
        /* ⓘ An answer nobody collected (its pad left while it played) is
         * stale: this node's goes now, another's when no slot is free. */
        if (s_refusals[i].state == REFUSAL_SOUNDED || s_refusals[i].state == REFUSAL_SILENT) {
            if (same) {
                s_refusals[i].state = REFUSAL_FREE;
            } else if (done < 0) {
                done = i;
            }
        }
        if (slot < 0 && s_refusals[i].state == REFUSAL_FREE) slot = i;
    }
    if (slot < 0) slot = done;
    if (slot < 0) {
        pthread_mutex_unlock(&s_refusal_mutex);
        return false;
    }
    snprintf(s_refusals[slot].node, sizeof(s_refusals[slot].node), "%s", node);
    s_refusals[slot].state = REFUSAL_PLAYING;
    pthread_mutex_unlock(&s_refusal_mutex);
    pthread_t thread;
    if (pthread_create(&thread, NULL, refusal_thread, (void *)(intptr_t)slot) != 0) {
        pthread_mutex_lock(&s_refusal_mutex);
        s_refusals[slot].state = REFUSAL_FREE;
        pthread_mutex_unlock(&s_refusal_mutex);
        return false;
    }
    pthread_detach(thread);
    return true;
}

int ctm_bridge_signal_refused_answer(const char *node)
{
    int answer = 0;   /* none asked for this pad: nothing sounded */
    pthread_mutex_lock(&s_refusal_mutex);
    for (int i = 0; i < REFUSALS_MAX; ++i) {
        if (!node || strcmp(s_refusals[i].node, node) != 0 || s_refusals[i].state == REFUSAL_FREE) {
            continue;
        }
        if (s_refusals[i].state == REFUSAL_PLAYING) {
            answer = -1;
        } else {
            answer = s_refusals[i].state == REFUSAL_SOUNDED ? 1 : 0;
            s_refusals[i].state = REFUSAL_FREE;
        }
        break;
    }
    pthread_mutex_unlock(&s_refusal_mutex);
    return answer;
}

/* Does the CORE have a connected signal for the pad on this node? (T-212)
 *
 * ⓘ The core answers, from the same two ops fields its own branch uses. The
 * device it is asked about carries this NODE's path, because a type's matches()
 * can depend on it -- the Bluetooth Xbox type takes hidraw nodes and the xpad
 * type takes js/event ones. */
static bool core_signals_node_locked(const char *node)
{
    const logical_device_t *item = item_for_node_locked(node);
    if (item == NULL) return false;

    ctm_controller_dev_t dev;
    memset(&dev, 0, sizeof dev);
    snprintf(dev.vid, sizeof dev.vid, "%s", item->vid);
    snprintf(dev.pid, sizeof dev.pid, "%s", item->pid);
    /* ⛔⛔ THE LABEL, NOT THE KERNEL NUMBER. A type's matches() compares
     * dev.bus against "USB" and "BT", while item->bus holds sysfs's "0003" or
     * "0005". ⚠️ Passed raw, EVERY DualSense matcher failed, the registry fell
     * through to generic, and the TV pulsed a pad the core was about to sing to
     * -- felt on the monitor 2026-09-18 as a rumble with no sound, then the
     * core's own tone and rumble seconds later. ⭐ bus_label() is the conversion
     * the real bridge path has always used (ui_bridge.c, plug_in_item). */
    snprintf(dev.bus, sizeof dev.bus, "%s", bus_label(item->bus));
    snprintf(dev.name, sizeof dev.name, "%s", item->name);
    snprintf(dev.mac, sizeof dev.mac, "%s", item->mac);
    snprintf(dev.serial, sizeof dev.serial, "%s", item->serial);
    snprintf(dev.driver, sizeof dev.driver, "%s", item->driver);
    snprintf(dev.path, sizeof dev.path, "%s", node);
    return ctm_controller_will_signal_connect(&dev) != 0;
}

bool ctm_bridge_node_signals_itself(const char *node)
{
    /* ⛔⛔ T-212: ASK WHETHER THE CORE WILL, NOT WHETHER THE PAD IS PLUGGED.
     *
     * This said "plugged, so the core has it" -- and for a Bluetooth Xbox pad
     * or a Bluetooth DS4 the core has NO connected signal at all, so the TV
     * stood aside for nobody and the bridge was silent. Measured 2026-09-18:
     * both pads logged "NOT SENT BY US -- the core claims the signal here",
     * and neither pad's core log held a signal line.
     *
     * ⭐ A pad the core cannot signal now falls through to the TV's own pulse,
     * which is what the caller does when this is false. */
    /* ⛔⛔ THE LAST SCAN FIRST, AND A NEW ONE ONLY FOR A NODE IT DOES NOT HAVE
     * (rooted monitor, 2026-10-05). The bridge's confirmation asks this on the
     * interface thread right after a plug, and the plug has just scanned.
     * Scanning again took 20.7 s and 25.6 s with a Bluetooth DS4 bridged:
     * the kernel holds ONE lock for every hidraw node across each write, a
     * write to a bridged DS4 blocks for up to five seconds there, and a scan
     * opens and asks every node. The interface stalled for that long, and the
     * bridge's own pop-up came up at the release instead. 🔗
     * ctm_bridge_node_is_plugged, which learned the same on the U5s. */
    pthread_mutex_lock(&s_dev_mutex);
    if (item_for_node_locked(node) == NULL) {
        ctm_glue_enumerate("a will-the-core-signal check");
    }
    const bool core_has_one = core_signals_node_locked(node);
    pthread_mutex_unlock(&s_dev_mutex);
    /* ⏱️ ONE ENUMERATION, NOT THREE. This ended in
     * `ctm_bridge_node_is_bluetooth(node) || ctm_bridge_node_is_plugged(node)`,
     * and each of those takes the lock and enumerates every device again.
     * Both were only ever asking "is this pad really here", which the core's
     * answer above already settles -- it returns false for a node it cannot
     * find. ⚠️ The extra passes were measured at 5079ms on the monitor
     * 2026-09-18: five seconds between the bridge and the pulse confirming it. */
    return core_has_one;
}

bool ctm_bridge_ds5_bt_paint(const char *node, uint8_t r, uint8_t g, uint8_t b, bool take_over)
{
    return ctm_ds5_bt_paint(node, r, g, b, take_over ? 1 : 0) == 0;
}

int ctm_bridge_ds5_animation_over(int fd)
{
    return ctm_ds5_animation_over(fd);
}

/* Is this node a Bluetooth controller rather than a wired one? The device kind
 * says -- "ds5" is the Bluetooth DualSense, "ds5_usb" the wired one -- so
 * nothing new has to be worked out to answer it. ⓘ Whether the core signals a
 * pad is ctm_bridge_node_signals_itself's question, not this one's. */
bool ctm_bridge_node_is_bluetooth(const char *node)
{
    if (!node || !node[0]) {
        return false;
    }
    pthread_mutex_lock(&s_dev_mutex);
    /* ⭐ THE LAST SCAN FIRST, as ctm_bridge_node_signals_itself() learned to
     * (code review, 2026-10-05). Every bridge request asked this on the
     * interface thread, and it scanned every device each time to fill a field
     * that only log lines read. A pad's bus does not change while it is in the
     * list, so a new scan is made only for a node the last one does not have. */
    if (item_for_node_locked(node) == NULL) {
        ctm_glue_enumerate("an is-Bluetooth check");
    }
    /* ⛔⛔ THE BUS SAYS THIS, NOT A LIST OF TWO KINDS.
     *
     * It tested for "ds5" and "ds5e" and nothing else, from when a
     * DualSense was the only pad that could be bridged over Bluetooth. Every
     * other Bluetooth pad has answered WIRED ever since -- the T-212 run
     * logged a Bluetooth Xbox pad as `transport=wired` on 2026-09-18.
     *
     * ⭐ item->bus is sysfs's bustype and bus_label() turns "0005" into
     * "BT", which is the same conversion the bridge path uses to decide a
     * pad's type. So this now answers for any pad, including ones no type
     * exists for yet. */
    const logical_device_t *item = item_for_node_locked(node);
    const bool bt = item != NULL && strcmp(bus_label(item->bus), "BT") == 0;
    pthread_mutex_unlock(&s_dev_mutex);
    return bt;
}

/* The plug, and whether a failed one never reached the listener, read under
 * the same lock: two plugs on two threads cannot then swap their answers. */
static bool plug_node_reached(const char *node, bool *unreachable)
{
    /* ⓘ Said before any way out, as in the core's own entry points (code
     * review, 2026-10-05): a stale "not reached" schedules a retry. */
    g_last_plug_unreachable = false;
    *unreachable = false;
    if (!s_active) return false;
    ctm_glue_ensure_core();
    pthread_mutex_lock(&s_dev_mutex);
    bool ok = plug_in_by_node(node);
    /* ⓘ The plug scanned every device into the same list (plug_in_by_node),
     * so that is the last scan: the control port reads it rather than
     * scanning again while the new session starts. On the lab's monitor a
     * Bluetooth DS4 hung up 0.6 s after its bridge, with a 607 ms scan
     * running through those 0.6 s (2026-10-28). */
    s_scan_at_ms = glue_now_ms();
    s_scanned = true;
    if (ok) {
        plugged_node_note_locked(node);
    } else {
        *unreachable = g_last_plug_unreachable;
    }
    pthread_mutex_unlock(&s_dev_mutex);
    return ok;
}

bool ctm_bridge_plug_node(const char *node)
{
    bool unreachable;
    return plug_node_reached(node, &unreachable);
}

/* ⭐⭐ THE PLUG OFF THE APP'S LOOP (2026-10-28). The gesture plugged on the
 * app's loop, and a plug scans every device (plug_in_by_node) and, for a
 * DualShock 4, plays its handover tone before the session starts (about 2.5 s,
 * ui_bridge.c). With a Bluetooth DS4 the scan waits behind its writes too, so
 * a bridge froze the picture and every pad for seconds; the lab's monitor went
 * still for 15 s around one. Played as the refusal is (above): on a thread of
 * its own, the gesture asking for the answer each tick. ⓘ The tone still
 * comes before the session, on the same thread, as the core requires. */
#define PLUGS_MAX 4
enum { PLUG_FREE, PLUG_RUNNING, PLUG_DONE };
static struct {
    char node[64];
    int state;
    bool ok;
    bool unreachable;
} s_plugs[PLUGS_MAX];
static pthread_mutex_t s_plug_mutex = PTHREAD_MUTEX_INITIALIZER;

static void *plug_thread(void *arg)
{
    const int i = (int)(intptr_t)arg;
    char node[64];
    pthread_mutex_lock(&s_plug_mutex);
    snprintf(node, sizeof(node), "%s", s_plugs[i].node);
    pthread_mutex_unlock(&s_plug_mutex);
    bool unreachable = false;
    const bool ok = plug_node_reached(node, &unreachable);
    pthread_mutex_lock(&s_plug_mutex);
    s_plugs[i].ok = ok;
    s_plugs[i].unreachable = unreachable;
    s_plugs[i].state = PLUG_DONE;
    pthread_mutex_unlock(&s_plug_mutex);
    return NULL;
}

bool ctm_bridge_plug_node_begin(const char *node)
{
    if (!node || !node[0]) return false;
    pthread_mutex_lock(&s_plug_mutex);
    int slot = -1;
    int done = -1;
    for (int i = 0; i < PLUGS_MAX; ++i) {
        const bool same = strcmp(s_plugs[i].node, node) == 0;
        if (s_plugs[i].state == PLUG_RUNNING && same) {
            pthread_mutex_unlock(&s_plug_mutex);
            return true;   /* already plugging this pad */
        }
        /* ⓘ An answer nobody collected (its pad left while it plugged) is
         * stale: this node's goes now, another's when no slot is free. */
        if (s_plugs[i].state == PLUG_DONE) {
            if (same) {
                s_plugs[i].state = PLUG_FREE;
            } else if (done < 0) {
                done = i;
            }
        }
        if (slot < 0 && s_plugs[i].state == PLUG_FREE) slot = i;
    }
    if (slot < 0) slot = done;
    if (slot < 0) {
        pthread_mutex_unlock(&s_plug_mutex);
        return false;
    }
    snprintf(s_plugs[slot].node, sizeof(s_plugs[slot].node), "%s", node);
    s_plugs[slot].state = PLUG_RUNNING;
    s_plugs[slot].ok = false;
    s_plugs[slot].unreachable = false;
    pthread_mutex_unlock(&s_plug_mutex);
    pthread_t thread;
    if (pthread_create(&thread, NULL, plug_thread, (void *)(intptr_t)slot) != 0) {
        pthread_mutex_lock(&s_plug_mutex);
        s_plugs[slot].state = PLUG_FREE;
        pthread_mutex_unlock(&s_plug_mutex);
        return false;
    }
    pthread_detach(thread);
    return true;
}

int ctm_bridge_plug_node_answer(const char *node)
{
    int answer = 0;   /* none asked for this pad: nothing plugged */
    pthread_mutex_lock(&s_plug_mutex);
    for (int i = 0; i < PLUGS_MAX; ++i) {
        if (!node || strcmp(s_plugs[i].node, node) != 0 || s_plugs[i].state == PLUG_FREE) {
            continue;
        }
        if (s_plugs[i].state == PLUG_RUNNING) {
            answer = -1;
        } else {
            answer = s_plugs[i].ok ? 1 : (s_plugs[i].unreachable ? 2 : 0);
            s_plugs[i].state = PLUG_FREE;
        }
        break;
    }
    pthread_mutex_unlock(&s_plug_mutex);
    return answer;
}

/* ⛔ A BRIDGE CANNOT OUTLIVE ITS STREAM, SO THE STOP WAITS FOR A PLUG UNDER
 * WAY (2026-10-28). A plug on its thread could add its session after the stop
 * had released every session, and leave that pad bridged with no stream. A
 * plug only begins on the app's loop, as the stop runs, so none can start
 * while this waits. ⓘ Bounded: a plug past it is said in the log. */
#define PLUG_STOP_WAIT_MS 20000

static void plugs_wait_finished(void)
{
    const uint32_t started = glue_now_ms();
    for (;;) {
        bool running = false;
        pthread_mutex_lock(&s_plug_mutex);
        for (int i = 0; i < PLUGS_MAX; ++i) {
            if (s_plugs[i].state == PLUG_RUNNING) {
                running = true;
                break;
            }
        }
        pthread_mutex_unlock(&s_plug_mutex);
        const uint32_t waited = glue_now_ms() - started;
        if (!running) {
            if (waited > 0) {
                log_append("ctm glue: the stop waited %u ms for a plug under way", (unsigned)waited);
            }
            return;
        }
        if (waited > PLUG_STOP_WAIT_MS) {
            log_append("ctm glue: a plug still under way after %u ms; the stop goes on", (unsigned)waited);
            return;
        }
        usleep(10 * 1000);
    }
}

/* ⭐⭐ THE DEVICE A ROW NAMES, AS THE LIST STANDS NOW (code review,
 * 2026-10-05). A row's index is a place in the list as it was when the row
 * was made, and any scan since -- a plug, the panel's refresh, the control
 * port, Auto Bridge -- can rebuild that list, so a press could act on whatever
 * had moved into the place. A device's node does not move: the index is
 * trusted only while it still names the row's node, and otherwise the node is
 * looked for. The TV's remote has no node and is found by its name.
 * Returns NULL when the device is no longer listed. Under s_dev_mutex. */
static logical_device_t *item_for_row_locked(const ctm_bridge_dev_t *row)
{
    if (row == NULL) {
        return NULL;
    }
    if (row->node[0] == '\0') {
        for (int i = 0; i < g_devices.count; ++i) {
            if (item_is_tv_remote(&g_devices.items[i]) &&
                strcmp(g_devices.items[i].name, row->name) == 0) {
                return &g_devices.items[i];
            }
        }
        return NULL;
    }
    if (row->index >= 0 && row->index < g_devices.count) {
        logical_device_t *at = &g_devices.items[row->index];
        if (item_for_node_locked(row->node) == at) {
            return at;
        }
    }
    return item_for_node_locked(row->node);
}

bool ctm_bridge_plug_row(const ctm_bridge_dev_t *row)
{
    /* ⓘ As above: a row that names nothing must not answer with the last
     * plug's "not reached". */
    g_last_plug_unreachable = false;
    /* ⛔ Not outside a stream's bridge, as ctm_bridge_plug_node (2026-10-23). */
    if (!s_active) return false;
    ctm_glue_ensure_core();
    pthread_mutex_lock(&s_dev_mutex);
    bool ok = false;
    logical_device_t *item = item_for_row_locked(row);
    if (item != NULL) {
        if (item_is_tv_remote(item)) {
            ok = ctm_tv_pointer_plug();
        } else {
            ok = plug_in_item(item);
        }
        log_append("ctm glue: manual plug '%s' (%s) -> %s", item->name,
                   bridge_kind_for_item(item), ok ? "ok" : "failed");
    } else if (row != NULL) {
        log_append("ctm glue: manual plug '%s' -- no longer listed, nothing done", row->name);
    }
    pthread_mutex_unlock(&s_dev_mutex);
    return ok;
}

/* ⭐⭐ A RELEASE RUNS ON ITS OWN THREAD (code review, 2026-10-05).
 *
 * ⛔ stop_session() is synchronous end to end -- the plug-out, the release
 * signal, the listener's BRIDGE_STOP -- about 2.5 to 3.5 s for a DualSense,
 * and the panel's Release, the control port's and the two reapers below ran it
 * on the app's loop: the whole interface froze that long, once per pad.
 * ➡️ They hand the key to a thread of its own now and return at once. The
 * chord's release worker in the core has always run it off the loop, and
 * stop_session() claims its entry first, so two paths cannot release one pad
 * twice. ⓘ Nothing waits for the result: once the session is gone the device
 * reports unplugged, and the gesture's watcher does the app's half, as it
 * does for the chord.
 * ⓘ `s_releasing` is the keys handed over and not yet finished, so a reaper
 * that runs every frame does not start a second thread for a pad whose first
 * has not yet claimed it. */
static pthread_mutex_t s_releasing_mutex = PTHREAD_MUTEX_INITIALIZER;
static char s_releasing[MAX_SESSIONS][96];
static int s_releasing_count = 0;

static void releasing_forget(const char *key)
{
    pthread_mutex_lock(&s_releasing_mutex);
    for (int i = 0; i < s_releasing_count; ++i) {
        if (strcmp(s_releasing[i], key) == 0) {
            memmove(&s_releasing[i], &s_releasing[i + 1],
                    (size_t)(s_releasing_count - i - 1) * sizeof(s_releasing[0]));
            s_releasing_count--;
            break;
        }
    }
    pthread_mutex_unlock(&s_releasing_mutex);
}

static void *release_thread(void *arg)
{
    char *key = (char *)arg;
    stop_session(key);
    releasing_forget(key);
    free(key);
    return NULL;
}

/* How many releases are under way: handed to their thread and not finished. */
int ctm_bridge_releases_in_flight(void)
{
    pthread_mutex_lock(&s_releasing_mutex);
    const int n = s_releasing_count;
    pthread_mutex_unlock(&s_releasing_mutex);
    return n;
}

/* Starts the release of one session, and says whether it started one: false
 * when that key's release is already under way. */
static bool release_soon(const char *key)
{
    if (!key || !key[0]) return false;
    pthread_mutex_lock(&s_releasing_mutex);
    for (int i = 0; i < s_releasing_count; ++i) {
        if (strcmp(s_releasing[i], key) == 0) {
            pthread_mutex_unlock(&s_releasing_mutex);
            return false;
        }
    }
    if (s_releasing_count < MAX_SESSIONS) {
        snprintf(s_releasing[s_releasing_count], sizeof(s_releasing[0]), "%s", key);
        s_releasing_count++;
    }
    pthread_mutex_unlock(&s_releasing_mutex);
    const size_t size = strlen(key) + 1;
    char *copy = (char *)malloc(size);
    if (copy) memcpy(copy, key, size);
    pthread_t thread;
    if (copy && pthread_create(&thread, NULL, release_thread, copy) == 0) {
        pthread_detach(thread);
        return true;
    }
    /* No thread to be had: here and now, as before. */
    free(copy);
    stop_session(key);
    releasing_forget(key);
    return true;
}

/* ------------------------------------------ what the PC dropped as it went --
 *
 * ⭐ DS5-USBIP STOPPED ANSWERING IN THE MIDDLE OF A STREAM (rhoquinn8217,
 * 2026-11-05: "Can aurora-tv trigger autobridge when the DS5-USBIP is detected
 * to be on?"). It quit, crashed, or was restarted by its own setup, and the
 * reaper below released what it held. Those devices are still connected to
 * the TV, at the same nodes, so a node is all that is kept: Auto Bridge
 * bridges each again once DS5-USBIP answers (input/auto_bridge.c), ticked or
 * not, since the PC ended those bridges and the person did not. A device
 * released by hand is never on this list.
 * ⓘ Matched on the node alone. A device that left and came back meanwhile
 * has a new connection, which Auto Bridge's own look at arrivals takes when
 * it is ticked. Kept for the rest of the stream at most. */
static char s_lost[MAX_SESSIONS][64];
static int s_lost_count;
static pthread_mutex_t s_lost_mutex = PTHREAD_MUTEX_INITIALIZER;

static void glue_lost_note(const char *node)
{
    if (node == NULL || node[0] == '\0') {
        return;
    }
    pthread_mutex_lock(&s_lost_mutex);
    bool known = false;
    for (int i = 0; i < s_lost_count && !known; ++i) {
        known = strcmp(s_lost[i], node) == 0;
    }
    if (!known && s_lost_count < MAX_SESSIONS) {
        snprintf(s_lost[s_lost_count], sizeof s_lost[0], "%s", node);
        ++s_lost_count;
    }
    pthread_mutex_unlock(&s_lost_mutex);
}

bool ctm_bridge_lost_pending(void)
{
    pthread_mutex_lock(&s_lost_mutex);
    const bool any = s_lost_count > 0;
    pthread_mutex_unlock(&s_lost_mutex);
    return any;
}

bool ctm_bridge_lost_has(const ctm_bridge_dev_t *d)
{
    if (d == NULL || d->node[0] == '\0') {
        return false;
    }
    bool found = false;
    pthread_mutex_lock(&s_lost_mutex);
    for (int i = 0; i < s_lost_count && !found; ++i) {
        found = strcmp(s_lost[i], d->node) == 0;
    }
    pthread_mutex_unlock(&s_lost_mutex);
    return found;
}

bool ctm_bridge_lost_take(const ctm_bridge_dev_t *d)
{
    if (d == NULL || d->node[0] == '\0') {
        return false;
    }
    bool found = false;
    pthread_mutex_lock(&s_lost_mutex);
    for (int i = 0; i < s_lost_count && !found; ++i) {
        if (strcmp(s_lost[i], d->node) == 0) {
            --s_lost_count;
            if (i != s_lost_count) {
                memcpy(s_lost[i], s_lost[s_lost_count], sizeof s_lost[0]);
            }
            found = true;
        }
    }
    pthread_mutex_unlock(&s_lost_mutex);
    return found;
}

void ctm_bridge_lost_forget(void)
{
    pthread_mutex_lock(&s_lost_mutex);
    s_lost_count = 0;
    pthread_mutex_unlock(&s_lost_mutex);
}

/* ⭐⭐ RELEASE A CONTROLLER WHOSE HOST HAS GONE. T-127, 2026-08-23.
 *
 * ⛔ THE FAULT: close the listener's window and the controller stayed claimed by
 * a host that no longer exists -- no speaker, no triggers, no microphone, and
 * nothing on screen saying why. **The only way out was knowing to press
 * Release.**
 *
 * ⓘ THE CORE ALREADY GIVES UP. After three seconds of a host that will not
 * answer (fifteen until 2026-10-08) it stops retrying and reports `host_gone`
 * in its status. ⛔ But it
 * CANNOT release itself: retiring the emulated pad, restoring moonlight's input,
 * updating the panel row and pulsing the light are all app-side, and
 * `stop_session()` joins the session thread -- **which that thread cannot do to
 * itself.** ➡️ So the core raises a flag and this reaps it, from a safe thread.
 *
 * ⭐ WHY THIS NEEDS NOTHING ELSE: `plug_key_is_set()` asks whether a SESSION
 * EXISTS rather than reading a stored flag -- its own comment says so, *"it
 * mirrors live pointer state rather than a persisted flag so a stale 'plugged'
 * cannot strand the row"*. ➡️ **Once the session is stopped the device reports
 * unplugged, and the gesture's existing watcher does the whole app-side release
 * on its own.**
 *
 * ⚠️ DELIBERATELY CHEAP. It walks the session table -- an in-memory array of at
 * most a handful of entries -- and does NOT enumerate. ⓘ The gesture tick calls
 * this every frame, and `ctm_glue_enumerate()` has been measured at 5,144 ms on
 * a C3. **Anything that enumerated here would be a freeze of its own.**
 *
 * ➡️ Returns the number released, so the caller can log it once rather than per
 * frame. */
int ctm_bridge_reap_gone_hosts(void)
{
    int reaped = 0;
    char gone[MAX_SESSIONS][96];
    char gone_node[MAX_SESSIONS][64];
    int gone_count = 0;

    pthread_mutex_lock(&s_dev_mutex);
    /* ⛔ Under the core's table lock too, and past a stopping entry: the chord's
     * release worker tears controllers down without s_dev_mutex, so this read a
     * controller's status while it could be freed. */
    pthread_mutex_lock(&g_sessions_mutex);
    for (int i = 0; i < g_session_count && gone_count < MAX_SESSIONS; ++i) {
        ctm_controller_t *c = g_sessions[i].controller;
        if (!c || g_sessions[i].stopping) continue;
        ctm_controller_status_t st;
        ctm_controller_get_status(c, &st);
        if (!st.host_gone) continue;
        snprintf(gone[gone_count], sizeof(gone[gone_count]), "%s", g_sessions[i].key);
        snprintf(gone_node[gone_count], sizeof(gone_node[gone_count]), "%s", g_sessions[i].node);
        ++gone_count;
    }
    pthread_mutex_unlock(&g_sessions_mutex);
    /* ⚠️ Collected first, stopped second. `stop_session()` removes entries from
     * the very table being walked, so stopping inside the loop would skip the
     * entry that shifts down into the current index. */
    for (int i = 0; i < gone_count; ++i) {
        if (!release_soon(gone[i])) continue;
        log_append("ctm glue: host gone -- releasing '%s'", gone[i]);
        /* ⭐ And noted, so it bridges again when DS5-USBIP is back. */
        glue_lost_note(gone_node[i]);
        ++reaped;
    }
    /* ⭐ WHAT THE PROBE READ BEFORE IS NOT AN ANSWER NOW (2026-11-05). The core
     * gives up after three seconds without one, and the probe asks every ten,
     * so its last ONLINE can be from before the PC went. Auto Bridge would take
     * that for DS5-USBIP back, ask at once, be refused, and the pad would stay
     * with the TV. Unknown until the probe asks again, which it does now. */
    if (reaped > 0) {
        g_agent_probed = false;
        ctm_agent_probe_soon();
    }
    pthread_mutex_unlock(&s_dev_mutex);
    return reaped;
}

/* ⭐⭐ RELEASE ANYTHING WHOSE DEVICE HAS GONE. 2026-10-01.
 *
 * The twin of the reaper above, for the other end of the bridge: a bridged
 * device that drops off, such as a Bluetooth keyboard gone to sleep or a cable
 * pulled. The core ends that session itself and raises `device_gone`. Its
 * entry, and the device's own node, are still held until someone stops it, and
 * `stop_session()` joins the session thread, so it is done from here.
 *
 * ⛔ IT MUST NOT WAIT. Until the entry is stopped the device's node stays open,
 * and on a set that keeps its device files permanently, an open handle on a
 * device that has gone stops anything opening the one that takes its number
 * next. The core's input thread says how that was found.
 *
 * ⓘ Cheap for the same reason as the reaper above: a walk of the session
 * table, no enumeration. */
int ctm_bridge_reap_gone_devices(void)
{
    int reaped = 0;
    char gone[MAX_SESSIONS][96];
    int gone_count = 0;

    pthread_mutex_lock(&s_dev_mutex);
    /* Under the core's table lock too, and past a stopping entry, as above. */
    pthread_mutex_lock(&g_sessions_mutex);
    for (int i = 0; i < g_session_count && gone_count < MAX_SESSIONS; ++i) {
        ctm_controller_t *c = g_sessions[i].controller;
        if (!c || g_sessions[i].stopping) continue;
        ctm_controller_status_t st;
        ctm_controller_get_status(c, &st);
        if (!st.device_gone) continue;
        snprintf(gone[gone_count], sizeof(gone[gone_count]), "%s", g_sessions[i].key);
        ++gone_count;
    }
    pthread_mutex_unlock(&g_sessions_mutex);
    /* Collected first, stopped second, for the reason given above. */
    for (int i = 0; i < gone_count; ++i) {
        if (!release_soon(gone[i])) continue;
        log_append("ctm glue: device gone -- releasing '%s'", gone[i]);
        ++reaped;
    }
    pthread_mutex_unlock(&s_dev_mutex);
    return reaped;
}

/* ⓘ Cheap for the same reason as the reapers above: a walk of the session
 * table, no enumeration. */
int ctm_bridge_bridged_pointers(ctm_bridge_pointer_t *out, int max)
{
    int count = 0;
    if (out == NULL || max <= 0) {
        return 0;
    }
    pthread_mutex_lock(&s_dev_mutex);
    pthread_mutex_lock(&g_sessions_mutex);
    for (int i = 0; i < g_session_count && count < max; ++i) {
        ctm_controller_t *c = g_sessions[i].controller;
        if (!c || g_sessions[i].stopping) continue;
        ctm_controller_status_t st;
        ctm_controller_get_status(c, &st);
        if (!st.pointer) continue;
        snprintf(out[count].node, sizeof(out[count].node), "%s", g_sessions[i].node);
        out[count].used = st.pointer_used;
        ++count;
    }
    pthread_mutex_unlock(&g_sessions_mutex);
    pthread_mutex_unlock(&s_dev_mutex);
    return count;
}

/* ⓘ The same walk, every pass of the event loop while the overlay is up, so
 * no enumeration and nothing that waits. */
int ctm_bridge_held_sticks(ctm_bridge_stick_t *out, int max)
{
    int count = 0;
    if (out == NULL || max <= 0) {
        return 0;
    }
    pthread_mutex_lock(&s_dev_mutex);
    pthread_mutex_lock(&g_sessions_mutex);
    for (int i = 0; i < g_session_count && count < max; ++i) {
        ctm_controller_t *c = g_sessions[i].controller;
        if (!c || g_sessions[i].stopping) continue;
        ctm_controller_status_t st;
        ctm_controller_get_status(c, &st);
        snprintf(out[count].node, sizeof(out[count].node), "%s", g_sessions[i].node);
        out[count].reading = st.held_stick;
        out[count].y = st.held_stick ? st.held_stick_y : 0;
        out[count].click = st.held_stick && st.held_stick_click;
        ++count;
    }
    pthread_mutex_unlock(&g_sessions_mutex);
    pthread_mutex_unlock(&s_dev_mutex);
    return count;
}

/* ⓘ The same walk, for the TV's pointer while the overlay is up. */
int ctm_bridge_held_touches(ctm_bridge_touch_t *out, int max)
{
    int count = 0;
    if (out == NULL || max <= 0) {
        return 0;
    }
    pthread_mutex_lock(&s_dev_mutex);
    pthread_mutex_lock(&g_sessions_mutex);
    for (int i = 0; i < g_session_count && count < max; ++i) {
        ctm_controller_t *c = g_sessions[i].controller;
        if (!c || g_sessions[i].stopping) continue;
        ctm_controller_status_t st;
        ctm_controller_get_status(c, &st);
        const uint32_t w = st.held_touch ? st.held_touch_word : 0;
        snprintf(out[count].node, sizeof(out[count].node), "%s", g_sessions[i].node);
        out[count].reading = st.held_touch;
        out[count].fingers = HELD_TOUCH_FINGERS(w);
        out[count].id = HELD_TOUCH_ID(w);
        out[count].x = HELD_TOUCH_X(w);
        out[count].y = HELD_TOUCH_Y(w);
        out[count].click = st.held_touch && HELD_TOUCH_CLICK(w);
        const uint32_t w2 = st.held_touch ? st.held_touch_second : 0;
        out[count].fingers2 = HELD_TOUCH_FINGERS(w2);
        out[count].id2 = HELD_TOUCH_ID(w2);
        out[count].x2 = HELD_TOUCH_X(w2);
        out[count].y2 = HELD_TOUCH_Y(w2);
        ++count;
    }
    pthread_mutex_unlock(&g_sessions_mutex);
    pthread_mutex_unlock(&s_dev_mutex);
    return count;
}

/* ⓘ The same walk, for a webOS pop-up while input is held. */
int ctm_bridge_held_navs(ctm_bridge_nav_t *out, int max)
{
    int count = 0;
    if (out == NULL || max <= 0) {
        return 0;
    }
    pthread_mutex_lock(&s_dev_mutex);
    pthread_mutex_lock(&g_sessions_mutex);
    for (int i = 0; i < g_session_count && count < max; ++i) {
        ctm_controller_t *c = g_sessions[i].controller;
        if (!c || g_sessions[i].stopping) continue;
        ctm_controller_status_t st;
        ctm_controller_get_status(c, &st);
        const uint32_t w = st.held_nav ? st.held_nav_word : held_nav_word(0, 128, 128);
        const unsigned keys = HELD_NAV_KEYS(w);
        snprintf(out[count].node, sizeof(out[count].node), "%s", g_sessions[i].node);
        out[count].reading = st.held_nav;
        out[count].up = (keys & HELD_NAV_UP) != 0;
        out[count].down = (keys & HELD_NAV_DOWN) != 0;
        out[count].left = (keys & HELD_NAV_LEFT) != 0;
        out[count].right = (keys & HELD_NAV_RIGHT) != 0;
        out[count].south = (keys & HELD_NAV_SOUTH) != 0;
        out[count].east = (keys & HELD_NAV_EAST) != 0;
        out[count].lx = ((int) HELD_NAV_LX(w) - 128) * 256;
        out[count].ly = ((int) HELD_NAV_LY(w) - 128) * 256;
        ++count;
    }
    pthread_mutex_unlock(&g_sessions_mutex);
    pthread_mutex_unlock(&s_dev_mutex);
    return count;
}

/* ⭐ THE DS5-USBIP BUTTON'S REQUEST (rhoquinn8217, 2026-09-28: "a bridge opens
 * the config window. Can we use the same mechanism?"). The USB server opens its
 * settings window by itself when a device is bridged, whatever the device is.
 * This asks it to do the same again for one that already is, with one message
 * on that device's own connection, so nothing has to be bridged a second time
 * and the game never sees a controller leave.
 *
 * ⓘ WHICH DEVICE. A button on the overlay's bar has no row in hand, so it is
 * the first bridged CONTROLLER in the order the panel lists them, or the first
 * bridged device of any kind when no controller is. The window has a tab for
 * each device, so the others are one press away.
 *
 * ⓘ The rows come from the last scan and nothing is enumerated here: whether
 * a device is bridged is the session table's answer, and a connected device
 * keeps its key (ctm_bridge_node_is_plugged says the same). */
bool ctm_bridge_open_config(char *name, size_t name_len)
{
    if (name != NULL && name_len > 0) {
        name[0] = '\0';
    }
    /* ⛔ Not before the bridge is running: nothing can be bridged outside a
     * stream, so there is nothing to look for. */
    if (!ctm_bridge_active()) {
        return false;
    }
    bool sent = false;
    pthread_mutex_lock(&s_dev_mutex);
    for (int pass = 0; pass < 2 && !sent; ++pass) {
        for (int i = 0; i < g_devices.count && !sent; ++i) {
            const logical_device_t *item = &g_devices.items[i];
            /* The TV's own remote is not a session, and has no settings there. */
            if (item_is_tv_remote(item) || item_is_controller(item) != (pass == 0)) {
                continue;
            }
            /* Under the core's table lock, and past a stopping entry: its
             * controller may be freed by the path tearing it down. */
            pthread_mutex_lock(&g_sessions_mutex);
            for (int s = 0; s < g_session_count; ++s) {
                if (g_sessions[s].stopping || g_sessions[s].controller == NULL ||
                    strcmp(g_sessions[s].key, item->key) != 0) {
                    continue;
                }
                sent = ctm_controller_open_config(g_sessions[s].controller) == 0;
                break;
            }
            pthread_mutex_unlock(&g_sessions_mutex);
            if (sent) {
                if (name != NULL && name_len > 0) {
                    snprintf(name, name_len, "%s", item->name);
                }
                log_append("ctm glue: asked the USB server to open its settings window on '%s'",
                           item->name);
            }
        }
    }
    pthread_mutex_unlock(&s_dev_mutex);
    return sent;
}

int bridge_open_config_ready(void)
{
    if (!ctm_bridge_active()) {
        return 0;
    }
    /* ⛔ Never waits: a device scan holds the list for a quarter of a second
     * and more, and the interface thread asks this four times a second. */
    if (pthread_mutex_trylock(&s_dev_mutex) != 0) {
        return -1;
    }
    if (pthread_mutex_trylock(&g_sessions_mutex) != 0) {
        pthread_mutex_unlock(&s_dev_mutex);
        return -1;
    }
    int ready = 0;
    for (int i = 0; i < g_devices.count && !ready; ++i) {
        const logical_device_t *item = &g_devices.items[i];
        /* As ctm_bridge_open_config: the TV's own remote is not a session. */
        if (item_is_tv_remote(item)) {
            continue;
        }
        for (int s = 0; s < g_session_count; ++s) {
            if (!g_sessions[s].stopping && g_sessions[s].controller != NULL &&
                strcmp(g_sessions[s].key, item->key) == 0) {
                ready = 1;
                break;
            }
        }
    }
    pthread_mutex_unlock(&g_sessions_mutex);
    pthread_mutex_unlock(&s_dev_mutex);
    return ready;
}

void ctm_bridge_unplug_row(const ctm_bridge_dev_t *row)
{
    char key[96] = "";
    pthread_mutex_lock(&s_dev_mutex);
    /* ⓘ The device the row names now, not the place it had: see
     * item_for_row_locked(). */
    logical_device_t *item = item_for_row_locked(row);
    if (item != NULL) {
        if (item_is_tv_remote(item)) {
            ctm_tv_pointer_unplug();
        } else {
            snprintf(key, sizeof(key), "%s", item->key);
        }
        log_append("ctm glue: manual unplug '%s'", item->name);
    } else if (row != NULL) {
        log_append("ctm glue: manual unplug '%s' -- no longer listed, nothing done", row->name);
    }
    pthread_mutex_unlock(&s_dev_mutex);
    /* ⓘ Off the app's loop: see release_soon(). */
    (void) release_soon(key);
}

bool ctm_bridge_pointer_active(void)
{
    return ctm_tv_pointer_active();
}

void ctm_bridge_pointer_feed(int x, int y, int w, int h, unsigned buttons, int wheel)
{
    ctm_hostmouse_feed(x, y, w, h, buttons, wheel);
}

void ctm_bridge_pointer_feed_key(unsigned hid_usage, bool down)
{
    ctm_hostmouse_feed_key((uint8_t) hid_usage, down);
}

void ctm_bridge_stop(void)
{
    if (!s_active && !s_core_up) {
        return;
    }
    plugs_wait_finished();
    release_local_sessions_on_exit();
    ctm_agent_probe_park(true);
    g_running = false;
    if (g_stop_sniff_thread_started) {
        pthread_join(g_stop_sniff_thread, NULL);
        g_stop_sniff_thread_started = false;
    }
    log_append("ctm glue: bridge stopped");
    s_active = false;
    s_core_up = false;
}

void ctm_bridge_stop_quietly(void)
{
    ctm_unplug_quietly = true;
    ctm_bridge_stop();
}

bool ctm_bridge_active(void)
{
    return s_active;
}

/* Is the USB server answering? ⭐ Separate from its address, which is known
 * whether or not anything is listening at it. */
/* ⭐ Ask for a fresh reading. ⓘ The panel calls this as it opens, so a listener
 * started mid-stream is noticed at once rather than up to ten seconds later. */
void ctm_bridge_agent_recheck(void)
{
    ctm_agent_probe_soon();
}

bool ctm_bridge_last_plug_unreachable(void)
{
    return g_last_plug_unreachable;
}

/* ⭐ Has anything actually reached a verdict yet? ⓘ Separate from the verdict
 * itself, so the panel can say "not known" instead of asserting "offline"
 * before a single probe has completed. */
bool ctm_bridge_agent_probed(void)
{
    return g_agent_probed;
}

bool ctm_bridge_agent_online(void)
{
    return g_agent_online != 0;
}

/* ⓘ The core's four answers, in the same order. */
_Static_assert((int) CTM_BRIDGE_COMPAT_OK == (int) PROTOCOL_OK &&
               (int) CTM_BRIDGE_COMPAT_UPDATE_PC == (int) PROTOCOL_UPDATE_PC &&
               (int) CTM_BRIDGE_COMPAT_UPDATE_TV == (int) PROTOCOL_UPDATE_TV,
               "ctm_bridge_compat_t follows protocol_compat_t");

ctm_bridge_compat_t ctm_bridge_agent_compat(void)
{
    const int compat = g_agent_compat;
    return (compat >= PROTOCOL_OK && compat <= PROTOCOL_UPDATE_TV) ? (ctm_bridge_compat_t) compat
                                                                  : CTM_BRIDGE_COMPAT_UNKNOWN;
}

bool ctm_bridge_agent_locked(void)
{
    return g_agent_locked != 0;
}

void ctm_bridge_set_desktop_link(bool on)
{
    g_desktop_link_ask = on ? 1 : 0;
}

/* ⓘ The core's kinds, in the same order. */
_Static_assert((int) CTM_BRIDGE_UAC_NONE == PROTOCOL_UAC_NONE &&
               (int) CTM_BRIDGE_UAC_CONSENT == PROTOCOL_UAC_CONSENT &&
               (int) CTM_BRIDGE_UAC_CREDENTIALS == PROTOCOL_UAC_CREDENTIALS,
               "ctm_bridge_uac_t follows the core's PROTOCOL_UAC_ kinds");

ctm_bridge_uac_t ctm_bridge_agent_uac(void)
{
    const int uac = g_agent_uac;
    return (uac == PROTOCOL_UAC_CONSENT || uac == PROTOCOL_UAC_CREDENTIALS) ? (ctm_bridge_uac_t) uac
                                                                            : CTM_BRIDGE_UAC_NONE;
}

/* ---------------------------------------------- a pad that comes straight back --
 *
 * ⭐ A DS4DONGLE RESTARTED BY THE PC (2026-11-04). DS5-USBIP changes a DS4Dongle's
 * "speaker without headphones" by restarting it, which takes the pad off USB and
 * ends its bridge; rhoquinn8217 asked for the bridge to come back by itself. The
 * core says so just before the restart (ctm_controller_set_return_cb), and Auto
 * Bridge takes the pad again when it reappears, as if it were ticked.
 * ⓘ Matched on its vendor and product, and on its MAC where both sides know it:
 * the window is seconds, and nothing else of a DS4Dongle's ids comes back then. */
#define RETURN_SLOTS      4
#define RETURN_WINDOW_MS  15000u

typedef struct {
    char vid[8];
    char pid[8];
    char mac[64];
    uint32_t until_ms;   /* glue_now_ms(), which wraps: compared by difference */
    bool live;
} glue_return_t;

static glue_return_t s_returning[RETURN_SLOTS];
static pthread_mutex_t s_returning_mutex = PTHREAD_MUTEX_INITIALIZER;

static bool glue_return_live(const glue_return_t *r, uint32_t now)
{
    return r->live && (int32_t) (r->until_ms - now) > 0;
}

/* On the pad's session thread: note it, nothing more. */
static void glue_pad_will_return(const ctm_controller_dev_t *dev)
{
    if (dev == NULL) {
        return;
    }
    const uint32_t now = glue_now_ms();
    pthread_mutex_lock(&s_returning_mutex);
    int slot = 0;
    for (int i = 0; i < RETURN_SLOTS; ++i) {
        if (!glue_return_live(&s_returning[i], now)) {
            slot = i;
            break;
        }
        if ((int32_t) (s_returning[i].until_ms - s_returning[slot].until_ms) < 0) {
            slot = i;
        }
    }
    glue_return_t *r = &s_returning[slot];
    snprintf(r->vid, sizeof r->vid, "%s", dev->vid);
    snprintf(r->pid, sizeof r->pid, "%s", dev->pid);
    /* ⓘ A DS4's serial is the pad's MAC once the core has read it (0x12). */
    snprintf(r->mac, sizeof r->mac, "%s", dev->serial);
    r->until_ms = now + RETURN_WINDOW_MS;
    r->live = true;
    pthread_mutex_unlock(&s_returning_mutex);
}

bool ctm_bridge_expected_back(const ctm_bridge_dev_t *d)
{
    if (d == NULL) {
        return false;
    }
    const uint32_t now = glue_now_ms();
    bool back = false;
    pthread_mutex_lock(&s_returning_mutex);
    for (int i = 0; i < RETURN_SLOTS && !back; ++i) {
        glue_return_t *r = &s_returning[i];
        if (!glue_return_live(r, now) || strcasecmp(r->vid, d->vid) != 0 || strcasecmp(r->pid, d->pid) != 0) {
            continue;
        }
        if (r->mac[0] != '\0' && d->serial[0] != '\0' && !identity_same(r->mac, d->serial)) {
            continue;
        }
        r->live = false;   /* once */
        back = true;
    }
    pthread_mutex_unlock(&s_returning_mutex);
    return back;
}

const char *ctm_bridge_agent_update_advice(void)
{
    return protocol_advice((protocol_compat_t) ctm_bridge_agent_compat());
}

void ctm_bridge_agent(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }
    /* ⛔ THE ADDRESS IS REPORTED EITHER WAY. It used to be replaced by "offline",
     * which made the panel drop the IP when the server went down -- and the
     * address does not change just because nothing is answering at it. ⓘ rhoquinn8217,
     * 2026-08-20. ➡️ Callers ask ctm_bridge_agent_online() for the state. */
    snprintf(out, out_len, "%s", g_agent_host[0] ? g_agent_host : "not set");
}

#ifndef BRIDGE_CORE_COMMIT
#define BRIDGE_CORE_COMMIT "unknown"
#endif

const char *bridge_core_commit(void)
{
    return BRIDGE_CORE_COMMIT;
}
