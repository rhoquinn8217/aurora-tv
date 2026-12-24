# Why this fork changes these files of GuiDev1994's aurora-tv

This fork adds a DualSense bridge to GuiDev1994's
[aurora-tv](https://github.com/GuiDev1994/aurora-tv). Most of it lives in files
of its own. Where it has to change one of GuiDev1994's files, it leaves one line
at the place, in this form:

    /* This fork: <what it does>. Why: ctmbridge/NOTES.md, "<section>". */

The section of that name, below, holds the reasoning, so the file itself
carries as few lines of the fork as possible. `tests/merge-guard.sh` checks
after a merge that each change is still in place, and that every line of this
kind names a section that exists here.

---

## A pad opened twice

**Where:** `src/app/input/input_event.c`, `app_input_handle_event()`, on
`SDL_JOYDEVICEADDED`.

This is the same guard upstream gives the controller event below it. It is
needed since v1.2.10, which has three other openers: the scan at init, at
session start and before launch, and `SDL_CONTROLLERDEVICEADDED`. A pad the scan
has already opened arrives here again on its own queued event. Without the
guard it is opened a second time and takes a second `gs_id`, so the launch mask
carries two bits and the host makes two pads for one controller.

Measured on 2026-09-21 on an LG C1, in Apollo's own log: `Gamepad 0 will be
DualShock 4` and `Gamepad 1 will be DualShock 4`, two milliseconds apart, with
a single DualSense Edge connected.

**Merge guard:** "a pad already opened is not opened again".

## The scan's flush

**Where:** `src/app/input/input_gamepad.c`, `app_input_scan_gamepads()`, where
upstream calls `SDL_FlushEvent` for the two ADDED events.

Upstream drops the ADDED events its scan made redundant. It also runs that scan
when a stream opens (`session_input_started`), which is reached from inside
`SDL_FilterEvents`, the app's event loop. SDL takes the next entry of its queue
before it hands over the current one. When the flush cuts that next entry, SDL
moves it to its list of spent entries with its link pointing there, so the walk
goes on through spent entries, delivering old events a second time, and SDL's
two lists end up tangled.

Seen on 2026-10-21 on the C1 (573), the best fit and not yet proven: a
Connecting box and its hint over a running stream (an old
`USER_STREAM_CONNECTING` delivered after the stream opened), then SIGABRT at
each quit, glibc finding a double free while `SDL_StopEventLoop` frees those
lists.

`ctm_bridge_gesture_flush_device_added()` (input/ctm_bridge_gesture.c) flushes
at once from any other thread, where the queue's lock keeps it out of a walk, and
on the event loop's thread waits for the next tick, after the walk. An ADDED
event delivered meanwhile does no harm: "A pad opened twice" above, and the
stream announces a pad once (`announcedGamepadMask`).

The merge guard keeps the call and checks that upstream's two `SDL_FlushEvent`
lines do not come back there. If an upstream release drops the flush, drop the
call with it.

Since its 1.7.0 the same scan first closes a pad that left without a REMOVED event,
which otherwise keeps its slot and its place on the host. The bridge gesture keeps a
record of each pad by SDL's id, and drops it on `SDL_JOYDEVICEREMOVED`
(`input_event.c`). A pad closed by the scan never gets that event, so one line of ours
drops the record there too, before upstream closes the pad
(`ctm_bridge_gesture_reset()`). Losing it compiles: the gesture keeps the record of a
pad that is gone, and with it the pad's place among the controllers left out of the
stream.

**Merge guard:** "the pad scan's flush waits until SDL's walk of its event queue is
over" and the rule after it; "a pad closed by upstream's scan takes the gesture's record
of it along".

## The mouse mode's flush

**Where:** `src/app/app.c`, `app_process_events()`, and
`src/app/input/app_input.c`, `apply_mouse_grab()`, which a stream's grab and,
since upstream v1.3.4, a change of the window's focus both reach. (Before that
merge the check sat in `app_set_mouse_grab()`, then the only way in.)

When the mouse's mode really changes, `SDL_SetRelativeMouseMode` ends by
dropping the mouse moves waiting in SDL's queue. Upstream changes it while
handling a stream's open and close, the overlay opening and the on-screen
keyboard, all inside `SDL_FilterEvents`. If the pointer is moving, the next entry
SDL has already taken can be one of those moves, and the walk goes on through
its spent entries, as in "The scan's flush" above. With "Absolute mouse mode" (the
TV cursor) or "Use mouse hardware" on, the mode never changes and SDL flushes
nothing.

Seen on 2026-10-31 on the C1 (603), TV cursor off, as a stream opened: SIGSEGV
at address 0xd, locking the mutex of a sync post delivered a second time, whose
struct lay on a stack that had moved on (`app_bus_post_sync`). The next stream's
main loop stopped at the same moment, which fits and is not proven; a stale
callback stopped the same way in the lab's probe on 2026-10-21. No log says
whether the pointer moved at that instant.

Proven on 603's own SDL with the C1's own C library, under emulation, five runs
each: an old event delivered twice with a move behind the request and once with
none; the crash's address, `pc` and `lr`; and glibc's double free when SDL's event
loop stopped afterwards, the C1's abort at quit on 2026-10-21. Moving the
request past the walk cured all three.

Proven on a real set on 2026-11-01, the rooted monitor, by a test-only probe on
two branches never merged, one run each: without this change the flush ran inside
the walk and 13 of 16 old events were delivered again; with it the flush waited
for the walk's end and none were.

`bridge_app_filter_events()` (bridge_app.c) runs the walk and marks it, and
`bridge_app_mouse_grab_later()` keeps a request made during it for the walk's end,
the last one winning. The moves still waiting then are dropped, as upstream
intends. Outside the walk nothing changes: `session_mouse.c` sends a pointer event
read in the old mode to the host as an absolute position, so a request from the
interface's own timers must not wait.

⛔ Nothing inside the walk may make SDL drop queued events. In build 603 this was
the last call that did: `SDL_StopTextInput` also flushes, and runs from an LVGL
async call, after the walk.

**Merge guard:** "SDL's walk of its event queue goes through ours", "a change of
the mouse's mode asked during SDL's walk waits until it is over", "only
app_set_mouse_grab changes the mouse's mode".

## One box at a time

**Where:** `src/app/ui/streaming/streaming.controller.c`, `on_event()`, the
`USER_STREAM_CONNECTING` and `USER_STREAM_CLOSE` cases.

Upstream's stream screen keeps ONE pointer to its box: "Connecting..." from
`USER_STREAM_CONNECTING`, "Disconnecting..." from `USER_STREAM_CLOSE`, and
`USER_STREAM_OPEN` and `USER_STREAM_FINISHED` close whichever it points to. Both
openers replaced the pointer without closing a box already up, and the screen's
destructor closes none. The box has no parent (it sits on the top layer, over
everything), so the older one stayed with nothing left to close it.

Seen on 2026-10-21 on the C1 (573): an old `USER_STREAM_CONNECTING` delivered a
second time after the stream opened ("The scan's flush" above) put a Connecting
box over the running stream, and the stream's stop replaced it with
"Disconnecting...", so it stayed until the app was closed. The scan's flush
removed that cause. Each opener now closes a box still up first, whatever
brought it.

**Merge guard:** "Connecting... closes an older box first", "Disconnecting...
closes a Connecting box still up first".

## The host's lightbar

**Where:** `src/app/input/input_gamepad.c`,
`app_input_gamepad_set_controller_led()`, which returns while
`ctm_bridge_gesture_light_busy()` says the bridge is drawing on that
controller.

Moonlight's emulated pad has a lightbar, so Windows and Steam paint it. That
colour arrives over the stream and lands on the physical controller through
this function. So the host is a second writer on that light the whole time a
stream is running, whatever the bridge does.

That is not the host taking the light. The call is the app's, and the TV
chooses to pass it on, in the same way that the overlay stays reachable while
streaming. So it can equally choose not to, and it does not while the bridge is
drawing one of its signals: two writers on one light is what every flicker
report turned out to be, and no amount of care on one side fixes a second
writer.

Once a controller is bridged, its emulated pad is retired. Nothing comes through
here for it at all, and the host owns the light properly, over its own
connection.

The writes are always dropped while a signal draws. A switch that forwarded
them anyway served the search for the flicker, and was removed on 2026-09-15.

Upstream v1.2.10 looks the pad up by `gs_id` rather than by its slot in the
array, because the host's `controllerNumber` is the `gs_id` and the slots are
sparse, the same correction it made to rumble. That is taken as it stands, and
the check here sits on the controller it hands back.

**Merge guard:** "the host's lightbar waits while a bridge signal draws".

## Upstream's wired DualSense feedback

**Where:** `src/app/input/input_gamepad.c`, the four calls into
`dualsense_hid.c`: the lightbar, the adaptive triggers, the player LEDs and the
microphone LED. Each is skipped while `ctm_bridge_gesture_pad_is_ours()` says
the bridge is using the pad. A fifth line, in
`app_input_gamepad_haptics_tick()`, passes such a pad over.

Upstream v1.3.0 added its own wired DualSense feedback, `dualsense_usb.c`, which
writes the host's lightbar, trigger and LED packets straight to hidraw. Since
v1.5.0 it is `dualsense_hid.c`, and it writes to a pad on Bluetooth as well (this
section keeps its name: the one-line notes in the code point here by it). That is
a second writer on the same node and the same report as the bridge, and its
state is sticky: every write re-asserts every field it has ever been given, so
a trigger packet repaints the lightbar too.

So it stays off a pad the bridge is using: while a signal draws, and while the
pad is bridged. The same check sits on all four entry points, because any one
of them re-asserts the lightbar. Outside those windows it runs exactly as
upstream wrote it.

v1.5.0 also holds a host's rumble back while its waveform haptics play on a pad,
and gives it to the motors when they end (`app_input_gamepad_haptics_tick()`,
every pass of the app's loop). A pad the bridge is using is passed over there,
and what was held back for it is dropped as the pad is handed to the bridge
(`stream_input_exclude_gamepad()`): that rumble was the host's for a controller
the host no longer has.

**Merge guard:** "upstream's DualSense feedback stays off a pad the bridge is
using, at its four entry points and in its haptics loop" and the two rules after
it.

## Upstream's DualSense audio and the bridge

**Where:** `src/app/stream/input/session_gamepad.c`,
`stream_input_send_gamepad_arrive()`, one line once the pad counts as announced;
`src/app/input/input_gamepad.c`, `app_input_gamepad_tick()`, one line since upstream's
1.7.0; the rest in `src/app/input/bridge_pad_audio.c`, and two calls in
`src/app/input/ctm_bridge_gesture.c`.

Since v1.5.0 upstream plays a host's waveform haptics and controller speaker on a
DualSense itself (`platform/webos/dualsense_audio.c`; Gamepad settings, "DualSense
features", on by default; until 1.7.0 the row was Input's "DualSense haptics and
speaker"): over a cable through the pad's own sound card, over
Bluetooth in output reports. It attaches to a pad as the pad arrives in the app,
names what the pad can play in the pad's arrival at the host, and plays what the
host then sends for that controller. Its comments name Vibepollo as that host.

The bridge uses the same two things on the same pad. The core opens the pad's
sound card as it plugs the pad, for its tone and for the PC's sound, and over
Bluetooth it writes the pad's reports. The card takes one writer. The core opens
it as the plug starts and does not ask again while the bridge lasts; upstream's
writer holds it for as long as the host sends that pad sound, and 1.5 s after
(`IDLE_CLOSE_MS`). The pad is taken from the host only after the plug, so the
host may be sending all through it. A pad bridged in that time, which the bridge
gesture in the middle of a game is, would get no card: no tone at the bridge, and
no speaker or haptics from the PC until the next bridge. Found by reading both
sides as v1.6.0 was merged, before any set showed it.

So upstream's audio steps off a pad the bridge takes, through upstream's own
calls and with nothing changed in its module:

- just before the core is asked to plug the pad (`gesture_poll_one()`) it is
  detached, which closes the card (`bridge_pad_audio_let_go()`);
- as the pad is announced to a host again, after a release or at the next
  stream, it is attached again, before the arrival names what the pad can play
  (the line in `stream_input_send_gamepad_arrive()`);
- when the plug was refused the pad never left the host, and it is attached
  again at once (`plug_answered()`).

Only a pad the bridge took it from is given it back, and never while a plug
waits for its answer or the bridge has the pad
(`ctm_bridge_gesture_pad_is_taken()`).

What it does not do. After a refused plug the pad's haptics go on at once, but
the host still sends its speaker's sound under the id of the arrival before,
which the new attach does not have, so upstream drops it
(`dualsense_audio_push_speaker()`): that speaker is back at the pad's next
arrival. And a stream started within a second or two of the last one's end may
find the pad still counted as the bridge's, and then that stream has no audio of
upstream's on it.

The attach repeats upstream's own lines (`gamepad_attach_extras()` since 1.7.0,
`app_input_gamepad_state_init()` before). The merge guard reads upstream's, so a change
there shows.

**The late attach, since 1.7.0.** A DualSense turned on while the app runs gets
upstream's own code (its raw device, this audio, the lightbar and the triggers) two
seconds after SDL opens it, from `app_input_gamepad_tick()`, and is announced to the
host only then, once (`GAMEPAD_EXTRAS_DELAY_MS`); pads there when the app starts get it
at once. A change of "DualSense features" during a stream goes the same way, a second
on. A pad the bridge takes inside that time is the bridge's when the time is up: with a
DualSense, ticked for Auto Bridge as it comes, that is a stream started within two
seconds of turning the pad on. Attaching then would open the sound card the core
holds, and announce to the host a pad the PC already has as a USB device. So the tick
passes over a pad the bridge has (`ctm_bridge_gesture_pad_is_taken()`), pass after
pass, and attaches and announces it at the first pass after its return. The return's
own announcement does nothing until then: upstream holds a pad back while its code is
still owed (`stream_input_gamepad_sends_moonlight()`).

Taking that line back compiles: such a pad is announced to the host while bridged, and
the PC has the controller twice.

Taking upstream's line back compiles: a pad that was bridged once plays no
waveform haptics or speaker of upstream's until it is connected again.

**Merge guard:** "upstream's DualSense audio lets go of a pad before the core is
asked to plug it" and the rules after it; "upstream's late DualSense code passes over a
pad the bridge has".

## Select and Start held back

**Where:** `src/app/stream/input/session_gamepad.c`, `CHORD_GATED_BUTTONS` and
`CHORD_GATE_HELD`, used in `stream_input_handle_cbutton()`.

Select and Start, View and Menu on an Xbox pad, are the two buttons of the
overlay's chord that the host acts on by itself: Steam opens its on-screen
keyboard and an app switcher from them. Every press goes to the host the moment
it arrives, and the chord is only recognised once all four buttons are down, so
rolling through the chord left Steam's keyboard and the app switcher sitting
behind the overlay, every time.

The rule, from rhoquinn8217 on 2026-09-18: while both bumpers are held, these
two buttons belong to the chord and are not sent at all. Nobody holds LB and RB
together and then reaches for Start in a game, so nothing real is taken away,
and it costs no latency anywhere, which a delay on the bumpers would have.

It does mean the chord is pressed bumpers first. Press View before the bumpers
are down and the host still sees it, because at that moment it is an ordinary
press and there is no way to know otherwise. The button state is still updated,
so the chord check that follows a later press still sees them. Only the send is
withheld.

**Merge guard:** "Select and Start are held back while both bumpers are down".

## One controller left out

**Where:** `src/app/stream/input/session_gamepad.c`,
`stream_input_gamepad_sends_moonlight()`, and the `moonlightExcludedMask` field
in `src/app/stream/input/session_input.h`.

The bridge takes a controller away from Moonlight one controller at a time, not
for the whole session. A switch for the whole session used to do this whenever
the bridge was enabled, and it turned Moonlight's gamepad input off for every
controller, even ones nobody had bridged, leaving them unusable for no reason.
It was never set after 2026-08-19, and it has been removed.

The per-controller mask is the only suppression there is, and upstream's code
has none at all, so a stream behaves exactly as upstream's does until a
controller is actually bridged, and only that controller changes.

The mask is stored, deliberately, rather than asked of the bridge on every send.
Deriving the answer live meant calling into the bridge from inside Limelight's
send path, and that crashed the app on 2026-08-10. The working prototype stored
it too.

The announce at stream start needs no check of the fork's: upstream's
`stream_input_send_gamepad_arrive()` asks
`stream_input_gamepad_sends_moonlight()`, which reads the mask, so a controller
that is still excluded is refused there.

Since its 1.7.0 upstream's function has a reason of its own to say no, after ours: a
DualSense turned on while the app runs, not announced yet ("Upstream's DualSense audio
and the bridge"). And upstream now builds the controller mask of every packet from this
function, so a controller handed to the bridge is left out of that mask as well ("One
mask for every packet").

**Merge guard:** "bridged controllers excluded from Moonlight", and "the
announce asks whether a controller is excluded".

## Handing a controller over, in order

**Where:** `src/app/stream/input/session_input.c`,
`stream_input_exclude_gamepad()` and `stream_input_restore_gamepad()`.

The order inside each is what makes them work. Done the other way round, both do
nothing: the send paths consult the mask, so a remove sent after the bit is set
would be refused, and an arrive sent before the bit is cleared would be refused
too. Each line carries a short note saying which comes first.

`started` is checked so that neither path talks to a host before the stream's
input has started or after it has stopped. Neither happens in use: a bridge
needs a running stream, and stopping the input clears the mask with it. It is a
guard, not a case. (This used to say a controller can be bridged before a
stream begins. It cannot: bridging is stream-only, because the bridge needs the
stream's host. Code review, 2026-10-05.)

The remove path itself, `stream_input_send_gamepad_remove()` in
`session_gamepad.c`, deliberately does not consult the mask. Being handed to the
bridge is the commonest reason to send a remove, and refusing there would leave
the host holding a pad that never sends anything again.

**Merge guard:** "a controller is removed from the host before its bit is set",
"its bit is cleared before it is announced again", and "the remove path does
not consult the mask".

## One mask for every packet

**Where:** `src/app/stream/input/session_gamepad.c`, `stream_input_gamepad_mask()`, a
function of ours right under upstream's `stream_input_moonlight_active_mask()`, and its
line in `src/app/stream/input/session_input.h`; in the same file, the two calls of
`bridge_switch_hold_send()`.

Every controller packet to the host carries a mask of the controllers the host should
have, and a Sunshine-family host makes and removes its controllers from that mask,
whichever controller the packet is for. Until its 1.7.0 upstream sent the mask of every
pad connected, and so did this fork's own packets: the buttons the lock and the lists
send (`lock_keys.c`), and the release of what was held at a switch
(`bridge_switch_hold.c`).

Since 1.7.0 a DualSense turned on while the app runs is announced to the host only once
upstream's own DualSense code has it, about two seconds in ("Upstream's DualSense audio
and the bridge"), and upstream's packets name only the pads the host should know by
then: `stream_input_moonlight_active_mask()` leaves out every pad its
`stream_input_gamepad_sends_moonlight()` says no to. Its comment says why: input sent
before the arrival would make the host create a plain pad first. With this fork's test
in that function ("One controller left out"), a pad handed to the bridge is left out of
the mask as well. Before 1.7.0 the packets of every other pad went on naming it.

So this fork's packets carry upstream's mask too. Upstream's function is static, and a
file of ours cannot ask it, so one function of ours stands under it and returns it
(`stream_input_gamepad_mask()`). `lock_keys.c` asks that where it read the mask of
every pad, and the two calls in upstream's own file pass upstream's mask, as upstream's
lines beside them do.

Taking the function out does not compile (`lock_keys.c` asks it). A read of the old
mask put back in a packet of ours does: with a second DualSense turned on during a
stream, a button typed at the lock in its first two seconds makes the host create a
plain pad for it, and its haptics and speaker never arrive; and a bridged pad is named
to the host again.

**Merge guard:** "this fork's packets ask for the mask upstream's own carry" and the
two rules after it; "what the stream is sent leaves out what was held at the switch".

## The overlay's keyboard shortcut

**Where:** `src/app/stream/input/session_keyboard.c`,
`stream_input_handle_key()`.

The overlay's shortcut acts at once. It does not wait for every key to be up.
On 2026-09-15 (build 346) rhoquinn8217 found that typing worked until the
shortcut was used, and then the keyboard stopped working for good. A pending
combo ignores every key press until SDL's own keyboard state shows all keys
released, and on webOS a key release does not always arrive (see
`session_events.c`). So one key stayed down, the combo never ran, and the
keyboard was dead for the rest of the stream.

So the shortcut releases on the host whatever it saw pressed, opens the
overlay, and leaves nothing pending. The releases still to come land on the
overlay, or on the stream as harmless key-ups.

The shortcut is Ctrl+Alt+Shift+S, Moonlight's stats shortcut, which has always
opened the overlay here. O sat beside it from 2026-09-15 to 2026-10-01, added in
the belief that there was none, and this was written for it. A bridged
keyboard's S is found by the bridge core.

**Merge guard:** "the overlay's shortcut acts at once".

## The player colour on an app switch

**Where:** `src/app/app.c`, `app_event_filter()`, on
`SDL_APP_WILLENTERBACKGROUND`. The fork adds no code here, only the line that
says why.

The player colour is not painted on this event, and it was tried. Painting
here puts the colour up before the teardown that follows it, so a bridged
controller went blue and then black as the bridge came down (measured
2026-08-19). `session_stop_input()` paints instead, after the bridge has
actually stopped, which is the right moment both for this path and for a
normal end of a stream.

If the colour does not appear on an app switch, the teardown never reached
`session_stop_input()`. That is worth knowing, and it has been an open
question for a while.

## Stream boost

**Where:** `src/app/ui/settings/panes/experimental.pane.c`, the "Stream boost"
row, and `src/app/stream/session_worker.c`, which reads it before the
connection starts.

The stream boost restarts a rooted LG 34SR65QC at every stream start. Until it
was a setting, the only way round that was a second package built for rooted
sets, and that cost the same mistake twice: two builds were overwritten,
because only the path that made the rooted package took a new build number.
The setting retires the second package, so one build serves every set.

The row is shown on rooted sets only. On an unrooted TV the boost never runs,
so the row would be a control that does nothing.

**Merge guard:** "the stream boost is a setting".

## One service's port

**Where:** `src/app/backend/pcmanager/discovery/impl/microdns.c`,
`discovery_callback()`, its `RR_SRV` case.

libmicrodns hands over a whole answer when any record in it is the streaming
service's, and upstream took the port of EVERY service record in it, so the
last one read won. A Windows PC answers a network browse (a Cast or AirPlay
device on the network sends one every minute) with Delivery Optimization's
service first and the streaming service second, in one answer, and libmicrodns
lists them backwards: the app took port 7680, its status check there failed,
and the PC showed "offline" for a few seconds once a minute (CAELUM,
2026-10-23, caught on the rooted monitor). Only a record whose name ends in
`._nvstream._tcp.local` gives the port now.

**Merge guard:** "discovery takes only the streaming service's port".

## The bitrate service at a stream's end

**Where:** `src/app/stream/session_worker.c` at the stream's end, and
`src/app/stream/adaptive_bitrate.c`, its thread's sleep.

A `/bitrate` request that reaches the host after its stream has ended wedged
Vibepollo 1.18.4 until it restarted (`adaptive_bitrate_stop` says how), so the
service is stopped, and sends nothing once stopping, before
`LiStopConnection`. "Disconnecting..." is posted before that stop, since it
asks nothing of the host, and the thread sleeps in 50 ms steps, so the stop
takes 50 ms rather than up to a second (2026-10-23).

**Merge guard:** "the bitrate service stops before the connection does", "the
bitrate service sees a stop within 50 ms".

## Cover corners after a stream

**Where:** `src/app/ui/root.c`, `app_ui_open()`, right after the display is
registered; the fix is `src/app/lvgl/image_corners.c`.

After a stream, every cover in the launcher had a black square at each corner
where the rounding should be. LVGL's SDL renderer cuts a rounded picture's
corners with the mask a rounded background of the same radius is drawn with,
and the background leaves its own colour and opacity on that mask. The
stream's statistics box is black, with the covers' radius, so covers whose
corners were made after it got black ones, and kept them from the cache.
LVGL is a submodule of someone else's, so the fix wraps the display's
rectangle drawing instead: after each rounded background, the mask is set back
to plain white and fully opaque (2026-10-26).

**Merge guard:** "rounded pictures keep their corners: the drawing is wrapped
once the display exists".

## Drawing a line

**Where:** `src/app/ui/root.c`, `app_ui_open()`, right after the display is
registered; the fix is `src/app/lvgl/draw_line_fix.c`.

LVGL's SDL renderer defines `lv_draw_sdl_draw_line` with five arguments and
calls it with four, so the last, a `bool *` it writes whenever a line has no
texture yet, is whatever the stack holds. The overlay's Bluetooth mark crashed
the app on it (the lab, 2026-10-30); the top bar's mark and the Virtual Mouse
tick wrote through the same pointer and got away with it. LVGL is a submodule
of someone else's, so the display draws through a function that passes a real
one.

**Merge guard:** "a line draws with the argument LVGL reads: the drawing is
wrapped once the display exists". Taking upstream's `root.c` back compiles, and
any line in the app can write through a stray pointer again.

## Sixteen controllers

**Where:** `src/app/input/app_input.c`, `app_input_init()`, where upstream sets
`max_num_gamepads` to four.

The app opens as many controllers as it has slots and ignores the rest. Four
was NVIDIA GameStream's limit. Sunshine and its forks, Vibepollo among them,
take sixteen, and the streaming library already folds a GameStream host back to
four (`controllerNumber %= 4` in moonlight-common-c's `InputStream.c`). A
bridged pad keeps its slot, because the app still reads it at a Windows lock
and a User Account Control prompt. So on an LG C1 on 2026-11-11, with a
DualSense and an Edge bridged and an Xbox pad on the stream, a DS4 found all
four taken and was ignored, and reconnecting it could not help. Everything the
fork keeps per slot already holds sixteen (`gamepads[16]`, `PADS` in
`touchpad_pointer.c`, `LOCK_SLOTS` in `lock_keys.c`).

**Merge guard:** "sixteen controllers, as the host takes".

## A keyboard part is no controller

**Where:** `src/app/input/input_gamepad.c`, `app_input_init_gamepad()`, before
upstream opens the controller.

SDL's PlayStation driver opens every HID interface with a PlayStation id as a
pad. A DualSense Edge on a DS5Dongle has a keyboard part beside its pad
(interface 4 of `054c:0df2`), and SDL offered it as a second "DualSense Edge
Wireless Controller" with the serial `00-00-00-00-00-00`, which took one of the
app's slots. `ctm_bridge_gesture_not_a_pad()` reads the HID description of the
node SDL offers, by the core's own rule (`ctm_bridge_node_says()`), and the app
does not open a part that says keyboard or mouse. The bridge never needed SDL
for it: it lists that part from the kernel and takes it with its device, as it
takes any keyboard (2026-11-11).

**Merge guard:** "a keyboard or mouse part is not opened as a controller".

## The TV's cursor on webOS 6

**Where:** `src/app/input/app_input.c`, `apply_mouse_grab()`, at its top, where
upstream v1.4.0 returns early on webOS 6.

Upstream's rule, part of a contributor's fix for Bluetooth mice and keyboards on
webOS 6, never changes the mouse's mode there and hides the TV's cursor for as
long as the stream holds the mouse. Every stream on a webOS 6 set, an LG C1
among them, would then send positions with no cursor of the TV's on the screen.

This fork decided the opposite on a C1 on 2026-10-11, in the block further down
that function: in an absolute-mouse stream the TV's cursor stays, beside the
host's, and switching the TV's cursor off makes the mouse relative, for games
(`input/tv_cursor.c`). Asked at the merge of v1.4.0 which of the two a C1
should do, rhoquinn8217 (2026-12-13): "Using the TV cursor on the C1 is
necessary to use a stream for a desktop because it gives a better feeling to
track the instantaneous TV cursor rather that the windows slightly lagging
mouse cursor."

So the early return is left out, and a webOS 6 set goes through the same lines
as every set below webOS 9. Upstream's other webOS 6 rules from that fix are
kept as they came: no keyboard grab through evdev, "Use mouse hardware" off for
the stream, and no window grab.

**Merge guard:** "upstream's webOS 6 rule does not hide the TV's cursor".

## A focused button's ring

**Where:** `src/app/lvgl/theme/lv_theme_moonlight.c`, `apply_cb()`, the rule for
a button: the colour of its outline while it has the focus.

Upstream v1.4.0 changed that colour from the theme's primary to its focus
colour ("One focus colour across the app"). In upstream's theme the two are
both blue, so little changes there. This fork's primary is violet
(`ML_COLOR_PRIMARY` in `lv_theme_moonlight_colors.h`, ours since 2026-10-27)
and its focus colour is upstream's blue, so with upstream's line every focused
button on the app's own screens went from a violet ring to a blue one. The
change arrives in a merge with no conflict.

Shown the two side by side at the merge of v1.4.0, rhoquinn8217 (2026-12-14):
"violet". So that one line names the primary colour again, as it did before
v1.4.0.

Left as upstream has them, blue: the Settings rows and the server window's
cards (blue here before v1.4.0 too), the boxes for typing and a message
window's buttons (new looks of v1.4.0), and the cards of the menu over a
stream (their own colours, never the theme's).

**Merge guard:** "a focused button's ring is the theme's violet".

## The settings file's name

**Where:** `src/app/app_settings.h`, the two names of the settings file,
`CONF_NAME_SETTINGS` and `CONF_NAME_LEGACY_SETTINGS`.

Since its v1.3.2 upstream keeps the settings in `aurora.ini`, where they were in
`moonlight.ini`, and the first start of a build with the new name moves the old
file to it. A move, not a copy: a build that reads `moonlight.ini` then finds
none, and starts with every setting at its default.

On this fork that is every build from before the merge of v1.4.0: the one a TV
has today, a branch cut before the merge, a build put back after one that went
wrong. The file holds more here than upstream's does, the marks of the devices
Auto Bridge takes among it, and this fork's tools and written procedures read
and write `moonlight.ini` by name. It happened on the test lab's monitor during
the merge (2026-12-14): a merged build moved the file, and the builds of the
trunk installed after it ran on defaults.

Asked at the merge which name the file should have, rhoquinn8217 chose to keep
`moonlight.ini` (2026-12-15). So the two names change places. The file is
`moonlight.ini`, as on every TV; `aurora.ini` is the name looked for once, and
only where there is no `moonlight.ini`, which takes in the file of a TV that a
build with upstream's name has run on (the lab's monitor is the only one
known). Upstream's move is left as it is written, and its two tests of the
move hold unchanged, since they name neither file.

Upstream's comments and its `AGENTS.md` go on saying `aurora.ini`. They are
left as they are: on this fork, read them as `moonlight.ini`.

**Merge guard:** "the settings file keeps its name".

## The menu's width

**Where:** `src/app/ui/streaming/streaming.view.c`, `streaming_dock_width()`.

Since v1.4.0 upstream's stream menu is a panel down the right edge of the
screen, 30% of it wide. This fork's USB Bridge panel was then a box of its own
floating over that menu, 38% wide: a width measured on a TV for what one of its
rows has to hold, a device's name beside its two badges (2026-09-08).

rhoquinn8217, 2026-12-14: "Change the USB Bridge Overlay panel to use or look
like gui's side panel. Push out gui's overlay panel to match the USB Bridge
overlays panel width." So the panel is a page of the menu, standing where the
menu does and in its look (`ui/common/menu_page.h`, `ui/streaming/ctm_panel.c`),
and the menu is as wide as the panel was: ONE number of ours in upstream's
function, 38 where it has 30. Upstream's floor of 260 units stays. Everything
of upstream's that asks the function follows: the menu itself, the stats, which
keep clear of the menu while it is open (`streaming_stats_fit()`), and since 1.7.0
the on-screen log's panel, which leaves the menu's width free
(`log_overlay_set_right_inset()`).

What it costs: less of the game shows beside the menu while it is open. From
2026-12-15 until 2026-12-18 the list of what a controller does in Desktop Mode
stood in the menu beside the stats, and on a 16:9 screen the three were a little
wider than the screen, so that list moved left to keep off the menu's cards. No
list is in the menu since then; where Desktop Mode's stands over the stream is in
"The Stats card's states", below (`ui/streaming/lock_numpad.c`, a file of ours).

A page may be wider than the menu, where what it shows needs the room
(rhoquinn8217, 2026-12-15: "A reason why the menu can't be a stretch longer
when we need it to be?"). The page is this fork's own object, drawn where the
menu is, so that takes no line in upstream's files: `menu_page_create_wide` in
`ui/common/menu_page.c`. The Bluetooth Devices page (`ui/common/bt_panel.c`)
asks for the room a DualSense Edge's name needs on one line beside its Forget
("Stretch it so at least the Dual Sense Edge's name fits"), near 46% of a 16:9
screen. The menu itself keeps its 38: the left edge moves out as that page
opens and back as it closes.

Taking upstream's number back compiles: the menu and the page are 30% wide
again, and a device's name on the USB Bridge page is cut short with dots.

**Merge guard:** "the menu is as wide as the USB Bridge panel was".

## The menu's two rows on a short screen

**Where:** `src/app/ui/streaming/streaming.view.c`, `streaming_scene_create()`, one line
once upstream's "On-screen log" row and its Settings row are both made; the rest in
`src/app/ui/streaming/bridge_overlay.c` (`bridge_overlay_rows_create()`).

Upstream's 1.7.0 adds a row to its stream menu, "On-screen log", between the cards and
Settings, and lowers its cards from 84 units to 72 to make the room. Its notes say the
page "nearly fills the 480 DPX of height: another row means shrinking something". This
fork's menu has a third row of cards (Desktop Mode, USB Bridge, DS5-USBIP and Bluetooth
before upstream's Shortcuts and Stats), where upstream has two.

How tall a screen is in the app's units depends on its shape (`ui_display_size()` in
`ui/root.c`): a 16:9 screen is 540, at any resolution, and a wider one is 480, the
scale then coming from its height. Three rows of cards at upstream's 72, with the
title, the log row, Settings, the two pills and the hints, need 536. So on a TV
nothing changes: the cards are as tall as upstream's and the rows stand as upstream
has them. On a wider screen the cards are 64, as this fork had them there already
(2026-12-14: on a 3440x1440 monitor the hints stood half below the screen's edge), and
the menu would still be 32 too tall. There the log row and Settings share one row, the
log row at the left, each half as wide. Both stay upstream's own buttons, moved into a
row made where the log row was, so every handler of upstream's on them is untouched;
the menu's own keys know the pair (`bridge_overlay.c`, `s_rows_paired`).

The control port's `ui` says by how many pixels the menu's page is taller than its
screen (`menu_over=`, 0 when all of it fits): the check on a set nobody is at, and the
first thing to read after a merge that adds a row.

Taking upstream's line back compiles: on a screen wider than 16:9 the foot of the menu,
Disconnect, Quit and the hints, is cut off.

**Merge guard:** "upstream's log row and Settings share a row on a short screen, once
both are made" and the two rules after it.

## The stats while the menu is open

**Where:** `src/app/ui/streaming/streaming.view.c`: `streaming_stats_create()` builds
the panel in the style ours gives; `stats_header_buttons()` and `stats_header_btn()`
space, mark and style its two buttons, and `streaming_stats_fit()` sizes and places it,
all by the style it was built in, with one more line there for its place while the menu
is open. `src/app/ui/streaming/streaming.controller.c`: a line each in `show_overlay()`
and `hide_overlay_impl()`.

Upstream's stats come in three styles since its 1.7.0, by the setting "Statistics
style" (Settings, the quick settings page, and the switch at the top of the panel):
the Detailed panel, the Compact bar across the top or the foot of the screen, and the
Micro pill, a few numbers in a corner. "Statistics position" puts them at one of six
places, the corners and the middle of the top and of the foot. (From v1.4.0 until then
there were two shapes, by a switch called "Compact stats", at the top left and across
the top.) The style is the setting's whatever else is on the screen. While the menu is
open and the stats are not pinned, upstream moves them clear of the menu. Pinned, they
are on the screen's top layer and stay where the setting has them, over the menu when
that is at the right.

rhoquinn8217, 2026-12-16: "I don't want the stats to show up over the menu when
it's turned on. It should remain to the left." and "The stats to the left should
never be compact in when menu opens. It should show the full stats". So with the
menu open the panel is the full one, clear of the menu, pinned or not, whatever the
two settings say. With the menu closed it is as upstream has it.

Neither setting is changed for this. The style is asked of
`bridge_overlay_stats_style()` (`ui/streaming/bridge_overlay.c`): the setting while the
menu is closed, Detailed while it is open. `streaming_stats_create()` builds in the
style `bridge_overlay_stats_build()` gives, which keeps it, and every line that spaces,
styles, sizes or places the panel asks `bridge_overlay_stats_built()`, the style the
panel in hand was built in. That is a question about the panel, not about the moment,
so nothing sizes a bar as a panel between a change of the menu and the rebuild. In
`streaming_stats_fit()` a panel counts as not pinned while the menu is open, so
upstream's own sums keep it clear of the menu at the place "Statistics position" names:
at a right-hand place it stands beside the menu, not at the far left.

The panel is built again as the menu opens and as it closes wherever its style is not
the one wanted (`bridge_overlay_stats_reshape()`: upstream's own switch's steps,
without the switch). Where it is, it is placed again all the same, so a pinned panel
goes back to the screen's edge as the menu closes: upstream places the panel as the
menu opens and never as it closes.

The switch at the top of the panel still turns the setting over with the menu open.
What it changes shows once the menu closes, and the switch tells the setting by its
colour ("The compact switch's colour"). Built in full, the panel shows the full
panel's mark on the switch, as upstream's Detailed panel does.

Upstream's own reads of the setting that are left are all in its controller: the
pill's line of numbers in its refresh (the pill is built only with the menu closed,
where the setting is the style built), the style's name in its quick settings row, and
its switch, which turns the setting over. The merge guard counts them, so a new one
shows.

This fork's lists over the stream (Desktop Mode's, the lock's numpad) keep clear of the
stats wherever those are: under a bar across the top, beside the full panel, under the
pill (`ui/streaming/lock_numpad.c`, `list_place()`, a file of ours).

Desktop Mode's list is at the top left, and changes sides for one thing only
(rhoquinn8217, 2026-12-23: "Desktop Modes Legend should Default to the Left.  It should
be on the left in Micro, and compact mode.  When Full Mode is up, the legend goes to
the opposite side if it is opened but if stats are closed, it goes to the left."): while
the full panel is up on the left it stands at the top right, opposite the panel, and it
comes back as the panel goes or becomes the pill or the bar. A full panel on the right
has the list at the left already; one in the middle has no opposite side, and the list
stays left. From 2026-12-18 until then it was always at the top right, which dated from
upstream's stats having one place, the top left.

Upstream's comment on `streaming_stats_create()` in `streaming.controller.h` goes
on saying the setting selects the layout. It is left as it is: read it as "the
setting, while the menu is closed".

Taking upstream's lines back compiles: the bar or the pill shows with the menu open
again, and a pinned panel at the right stands over the menu. With only some of them
back, a full panel takes the bar's width or place, or the bar the full panel's.

**Merge guard:** "the stats are in full while the menu is open: built in the style ours
gives" and the rules after it.

## The compact switch's colour

**Where:** `src/app/ui/streaming/streaming.view.c`, `stats_header_buttons()`, one
line after its two marks are made.

Upstream draws the two marks at the top of its stats panel, the switch and the pin,
at half strength, and white while one is on (`LV_STATE_CHECKED`). The switch turns
"Statistics style" over, Detailed, Compact, Micro and round again; until upstream's
1.7.0 it switched between the full panel and the bar, by "Compact stats". Only the pin
is ever on, while the stats are pinned, so the switch was always grey.

rhoquinn8217, 2026-12-16, of the switch: "when switch one is clicked, can you make
symbol white instead of gray?" So the switch is on while the setting is a small style,
the bar or, since 1.7.0, the pill: white as the pin is while pinned
(`bridge_overlay_stats_buttons()` in `ui/streaming/bridge_overlay.c`). With the menu
open the panel is always the full one ("The stats while the menu is open"), so there
the colour is what says whether the stats are a small style while playing.

In the bar the switch then came out on a red box. Upstream gives its two marks no
box in the bar, and for a button that is on it sets nothing, so the theme's look for
a button that is on shows: the red of LVGL's default theme, which is the parent of
this app's. The pin is red there for the same reason while pinned. rhoquinn8217,
2026-12-18: "the full button when the stats are in compact mode is a red button like
the pin button however it shouldn't be. The pin button should be red". So a small
style's switch has nothing behind its mark while it is on: white, with no box. The pin
keeps its red.

And the same day: "During the stream the stats compact/full and pin buttons get a
purple halo that lingers. During the stream there should be no purple hallows."
Upstream's switch builds the panel again and focuses the new switch, outside any
input. This app's LVGL gives a focus set outside input the focus of the group's
input, the keypad, and with it the theme's violet ring ("A focused button's ring"),
which then stayed over the stream until something else took the focus. Upstream's
comment there says the opposite, true of other LVGL builds. So the two marks take
no keypad ring while the menu is closed: a focus on either clears it as it comes.
In the menu the ring is as it was, the keys' way around the panel.

Seen 2026-12-19 on the C1, after upstream's 1.6.0: a mouse click on the switch with
the menu open left the same ring on it, the panel built again for the click and its
new switch focused outside any input. So a focus that no input made takes no ring in
the menu either (`lv_indev_get_act()` is NULL then), and upstream's own line gives it
back when the keys had reached the switch before (its `key_focus`). A click leaves
no ring, as on every other card; the keys keep theirs.

Taking upstream's line back compiles: the switch is grey whatever the setting, red
in the bar when it is on, and a violet ring stays on it over the stream.

**Merge guard:** "the stats' switch is white while the setting is a small style, the
bar or the pill" and the rules after it.

## The Shortcuts page's back button

**Where:** `src/app/ui/streaming/streaming.view.c`, `streaming_scene_create()`, one
line once the Shortcuts page's title is made.

Since v1.4.0 upstream's stream menu has a page of shortcuts, opened by its Shortcuts
card or L1: its title, a list of rows, and its button hints at the foot. Circle or
L1 closes it. This fork's pages of the menu, USB Bridge and Bluetooth Devices, have a
round back button before their title, which a click or the arrows reach
(`ui/common/menu_page.h`).

rhoquinn8217, 2026-12-16: "shortcuts should have a back button like the bluetooth
panel". So the line hands upstream's title to `bridge_overlay_shortcuts_back()`
(`ui/streaming/bridge_overlay.c`): a row takes the title's place, this fork's back
button first, then the title as upstream made it. A click on the button does what
Circle does on the page, upstream's own Cancel on its screen, which closes the page
(`on_cancel_key`); Circle and L1 do the same while it has the focus. The arrows reach
it as on this fork's pages: Up from the first row, where upstream's rows go up their
group, and Down from it to the first row.

The page's focus group is upstream's own, made after the menu and filled with the
rows each time the page opens. The button joins it as the Shortcuts card is clicked
(L1 clicks the card too), before upstream's own handler opens the page, so it is
first in the group. Upstream empties the group of its rows before each filling, so it
stays first. No line of ours is in upstream's controller for any of this.

Taking upstream's line back compiles: the page has no back button again, and Circle
and L1 still close it.

Since v1.6.0 upstream's quick settings page, which the menu's Settings row opens, is
the same kind of page in the same place. It has the same button by the same code
(`bridge_overlay_quick_back()`, one line once that page's title is made), joined to
that page's own group as the Settings row is clicked. No shoulder button opens that
page, so none closes it from the button; Circle does.

**Merge guard:** "the Shortcuts page has a back button before its title" and the
rules after it; "upstream's quick settings page has a back button before its title"
and the three after it.

## Upstream's quick settings page

**Where:** `src/app/ui/streaming/streaming.controller.c`, `quick_rebuild()`, one
line as each row is about to be made. (The page's back button is the section above.)

Since v1.6.0 the menu's Settings row opens a short page of upstream's own inside the
menu, built like its Shortcuts page: the statistics on or off, their style and, since
1.7.0, their position, whether they show at a stream's start, "Mouse mode", the
on-screen keyboard's layout, the on-screen log, the picture calibration rows with a
reset (since 1.7.0 with a row for the method, and no longer for a rooted TV alone), and
"All settings", which opens the Settings card as the row did before.

Its "Mouse mode" row turns upstream's virtual mouse on and off, as its Mouse card in
the menu does. This fork's menu has Desktop Mode in place of that card (rhoquinn8217,
2026-11-11: "I want to replace the full keyboard and virtual mouse buttons with a
Desktop Mode button that shows a check when it's on like how virtual mouse did"), and
the card does nothing while hidden (2026-12-13). The row would bring the switch back
by another door, under Desktop Mode's own use of the virtual mouse. So the line leaves
that row out while the Mouse card is hidden (`bridge_overlay_quick_row_hidden()`,
`ui/streaming/bridge_overlay.c`).

Upstream focuses a row by its place in the list, counted as its item's number. That
holds with a row left out only from the first row, which is the only row upstream
rebuilds the page from; the merge guard reads that. Its refresh reads each row's item
off the row itself, so a row left out moves nothing.

Its statistics rows work on the same state as this fork's Stats card (off, micro,
compact, full), which follows them on its own timer. They are upstream's, unchanged.

Taking upstream's line back compiles, and the row is there again.

**Merge guard:** "no Mouse mode row on it while the menu's Mouse card is hidden" and
the two rules after it.

## The hints: a keyboard's keys, and a pointer's click

**Where:** `src/app/ui/common/button_hint.c`: `button_hint_cap()` and
`button_hint_bar_add()`, a line each once a cap or a hint is made, and one line in
`family()`; the rest in `src/app/ui/common/pad_hint.c`, and two calls in
`src/app/input/bridge_keyboard.c`.

Since v1.4.0 upstream draws a hint for each button a screen answers to, a cap with the
words beside it, in a bar at the foot of the stream menu, the Shortcuts page, Settings
and the game grid, and a cap on two of the menu's cards.

rhoquinn8217, 2026-12-19, shown upstream's two looks and this fork's coloured shapes side
by side: "I think we should keep gui's PS symbols but it also looks like the symbols are
manually set and don't change. If that is the case, I want the user to be able to select
which they want to stay permanently but I also want to add an auto option that functions
the way we do in on our now with the symbols changing based on what devices input was
read last.", then "controller layout should be set to auto by default". So from that day
upstream's "Controller layout" had a third value of this fork's, **Auto**, its default.

**Since its 1.7.0 the Auto is upstream's own.** "Controller layout", now a row of
Gamepad settings, is Auto, Xbox, PlayStation or Nintendo, Auto the default, and Auto
draws the set of the pad used last (`input/controller_layout.h`,
`app_input_track_gamepad_use()`). This fork's value, its default and its place in the
Stream pane's list went out with the old setting: nothing of ours is in the setting,
its file or its row. What Auto still gets from this fork is a keyboard's keys (below)
while a keyboard is what is in use. A set chosen by name stays as chosen, whatever is
in use, keyboard included. One thing differs from this fork's Auto: with no pad
connected upstream's keeps the set of the pad used last, where ours went back to an
Xbox pad's letters. This fork's own coloured shapes in the caps, from 2026-12-13, are
gone; the shapes stay in this fork's own lists (`pad_marks.h`).

rhoquinn8217, 2026-12-16: "We have a key for xbox and PS controllers. I want another key
for when keyboard is being used." So while a keyboard is what is in use, each cap shows
the key the interface reads as its button: Enter, Esc, Del, Backspace, Home and End for
A, B, X, Y, LB and RB (`lvgl/input/lv_drv_sdl_key.c`), each in upstream's own LB and RB
pill. By what the hint asks for, so "Swap ABXY", which swaps a pad's buttons and never a
keyboard's keys, leaves Enter on the hint for Select. A key only a keyboard has makes it
the keyboard's (not the arrows or Enter: the TV's remote sends those as well); so does
the keyboard grab's Ctrl+Alt+Shift+S and every key it hands the menu, arrows included;
a pad's press makes it the pad's again.

The same day: "the button symbols in the key at the bottom of the menu should be
clickable and do what it says", then "When I say clickable, I mean with a mouse or
remote. You shouldn't be able to navigate the key symbols". So a hint, its cap and its
words, takes a pointer's click: in no focus group, and the click takes no focus, so the
arrows and a pad never land on it. The click presses that hint's keyboard key and lets
it go, through the interface's keypad as any key, so the screen does exactly what the
key does there; Settings handles Enter itself, and a press made of LVGL calls would not
have matched it. The key is marked as the pointer's (`PAD_HINT_WINDOW_ID`): it does not
turn the caps into a keyboard's, and the keyboard grab passes it on untouched.

Taking upstream's line back compiles: a click on a hint does nothing again, and the
keyboard's caps stay.

The same day: "When the shortcuts or stats button is in focus, the L1 and R1 key on the
button fades into the brightened button color. Might need to give the L1 and R1 an
outline." Upstream's LB and RB pill is grey (`BUMPER_BG` in `button_hint.c`) on a
focused card that is nearly the same grey. So the pill has a white outline, in every
one of upstream's sets, and so has every keyboard key (`pad_hint.c`). No line of
upstream's for it.

Since v1.6.0 upstream's cap is one object that draws itself, from the setting and, on
Auto, the pad used last, and its file was rewritten. Three lines of ours are in it: the
cap handed over once it has its size (`button_hint_cap()`), the hint handed over once
it has its words (`button_hint_bar_add()`), and upstream's `family()` asking ours first
(`pad_hint_forced()`). That last one is for pictures: on Auto, a set the control port
forces ("numpad ps", "numpad xbox", which the lab's pictures of both sets rest on) is
the set drawn, whatever pad was used last. (Until 1.7.0 the third line was in
upstream's `playstation()` and asked whether a PlayStation pad was in hand, which
upstream's Auto answers itself now.) Ours no longer dresses upstream's label. With a
keyboard in use it draws the key's pill BEFORE upstream's own drawing and ends the
event there (`LV_EVENT_PREPROCESS`, `lv_event_stop_processing()`); otherwise it does
nothing and upstream's draws. Upstream draws its caps again at a change of set only in
its menus (`app.c`, `sync_button_hints()`); the caps this fork shows over a running
game are drawn again from ours when the set or "Swap ABXY" changes (`pad_hint.c`,
`hints_tick()`, four times a second at most). The LB and RB outline is drawn over
upstream's pill once that is drawn (`LV_EVENT_DRAW_POST`). The pill's grey, its ring's
width and its pill's corners are copied from upstream's file, and the merge guard
reads both.

Upstream's Start cap, which only its keyboard's "Enter" hint uses, stays upstream's in
every look. A click on a hint of the on-screen keyboard's own does not press the
interface's key, which would go to the PC while that keyboard is open: it acts through
the keyboard (`keyboard_tabs_hint_clicked()`, `ui/streaming/keyboard_tabs.h`).

rhoquinn8217, 2026-12-19, of this fork's own lists, which showed this fork's coloured
shapes: "Switch to guy's", then "Lets ues gui's symbols during testing and we will see
if its feels better". So Desktop Mode's list, the lock's numpad and the add-a-computer
numpad show upstream's cap for each of the four face buttons (`pad_hint_pad_cap()`), in
the set "Controller layout" asks for, and on Auto that of the pad used last, a keyboard
used or not: those lists say what a pad's buttons do. The marks upstream has none for
(the d-pad, the shoulders and triggers, the sticks, the touchpad and the pad's middle
buttons) stay this fork's (`pad_marks.h`), drawn in the set upstream's caps are in
(`pad_hint_family()`, which asks upstream's `button_hint_family()`; this fork's marks
have no Nintendo set, and an Xbox pad's stand in). No line of upstream's for it.

**Merge guard:** "upstream's hints are handed to ours" and the rules after it;
"upstream's button caps are handed to ours" and the rules after it.

## The wheel and the list under the pointer

**Where:** `src/app/lvgl/input/lv_sdl_drv_wheel_input.c`, `sdl_input_read()`, one line
after upstream's game grid and before its focused list (and its include); the rest in
`src/app/ui/common/wheel_scroll.c`.

rhoquinn8217, 2026-12-16: "scrolling doesn't work on the settings window when it is
opened above the stream." Down moved that list to its end; the wheel did not move it.
Upstream's wheel scrolls the list that holds the focused row, and otherwise moves the
focus. This fork's line first scrolls the list under the pointer, as a browser does,
wherever the focus is. With nothing under the pointer that scrolls, or with the game
grid there (upstream pages it), upstream's own ways go on as before.

Why upstream's way left that list still is not known yet. One line in the log per turn
of the wheel ("Wheel +1 at x,y: ...") says what this did, so a test tells a turn that
never reached the interface from one that found nothing to scroll.

Taking upstream's line back compiles, and the wheel scrolls only the focused row's list
again.

**Merge guard:** "the wheel scrolls the list under the pointer, after upstream's game
grid" and the two rules after it.

## A Settings window's X closes as Select comes up

**Where:** `src/app/ui/settings/settings.controller.c`, `on_detail_key()`, one line in
place of upstream's close, in its branch for Select (`LV_KEY_ENTER`) on a window's X.

The rows Input, Host, Experimental and USB Bridge open a window over Settings, with an X
in its corner. Upstream closed it as Select went DOWN on the X (a pad's A, or Enter),
which hands the keys back to Settings, where the row that opened the window still has the
focus. LVGL clicks whatever has the focus as Select comes UP, so the same press opened the
window again. rhoquinn8217, 2026-12-16, over a stream on the B4: "The x button in the
corner doesn't work when you select it with the x button when I use the edge".

This fork's line returns without closing, and the X's own click (LVGL's message-box
close) closes the window as Select comes up, with nothing of the press left to land on the
row. A pointer's click closed it that way already, and Back is unchanged: its release
makes no click. It is the rule this fork's USB Bridge panel has followed since 2026-10-01
(`ctm_close_key_cb` in `src/app/ui/streaming/ctm_panel.c`): nothing that hands the keys
to another group acts on Select going down.

Taking upstream's line back compiles, and Select on the X closes the window and opens it
again.

**Merge guard:** "a Settings window's X is not closed as Select goes down" and the rule
after it.

## The press that opens a Settings section

**Where:** `src/app/ui/settings/settings.controller.c`, `settings_show_pane_popup()`,
one line after upstream's forced release of the key.

The rows Input, USB Bridge, Host and Experimental open a section in a window over
Settings as Select goes DOWN (a pad's A, or Enter). Upstream then tells its key driver
that the key is up (`lv_sdl_key_input_release_key()`), so a held Select does not repeat
into the new window. LVGL reads that as Select coming UP and clicks whatever has the
focus then: the new window's first row. Upstream guards its check boxes and its lists
against that click (`suppress_item_activate`). Since its 1.7.0 the first row of Input is
a plain button, "Gamepad settings", with no guard. Seen on the C1 on 2026-12-23, with a
keyboard's Enter: one press on Input opened the section and the Gamepad settings page
over it. Every file on that path is upstream's own and unchanged here, so by its code
upstream's build does the same (not seen on a build of upstream's).

This fork's line has LVGL wait for that release and pass it over
(`lv_indev_wait_release()`): the press that opened the section ends with no click,
whatever the section's first row is. Upstream's own key driver pairs the same two calls
for a controller that disconnects (`lv_sdl_key_input_release_gamepad()`). A pointer's
click opens a section with no key down, and then the line does nothing.

Taking upstream's function back compiles, and Select on Input lands in Gamepad settings
again, unless upstream guards that button by then: then this line can go.

**Merge guard:** "the press that opened a Settings section clicks nothing in it".

## With no controller connected, the PlayStation set

**Where:** `src/app/input/app_input.c`, `app_input_init()`, the value `last_used_family`
starts with; and `src/app/input/input_gamepad.c`, `app_input_close_gamepad()`, one line
before upstream's look for another controller.

Since its 1.7.0 upstream's "Controller layout" has Automatic, its default: the button
icons are those of the controller connected or used last (`last_used_family`). Upstream
starts that value as an Xbox controller's, so with no controller connected the icons are
Xbox letters; and when the last controller goes, upstream keeps that controller's icons.

rhoquinn8217, 2026-12-23, asked what Automatic shows with no controller connected: "Our
default will be PS symbols". So the value starts as the PlayStation set, and it is the
PlayStation set again when the controller in use goes and no other is connected. With
another one connected, upstream's own lines right after take that one's icons, as
before. This fork's own marks already did the same (`ui/common/pad_marks.c`,
`pad_family_current()`: with no pad at all, the PlayStation set).

A bridged controller is still connected here: SDL keeps it open, and its presses set
the icons as an unbridged one's do (`app.c`, `app_input_track_gamepad_use()`).

A layout chosen by hand (Xbox, PlayStation, Nintendo) is not touched: this is the value
Automatic reads.

Taking upstream's two lines back compiles: with no controller connected the icons are
Xbox letters at the start, and the last controller's after it goes.

**Merge guard:** "with no controller connected Automatic starts on the PlayStation set"
and the rule after it.

## The Stats card's states

**Where:** `src/app/ui/streaming/streaming.controller.c`, `stats_card_clicked()`, one
line in place of upstream's toggle of the pin; the rest in
`src/app/ui/streaming/bridge_overlay.c`.

Since v1.4.0 upstream's stream menu has a Stats card. A click, or R1 (a keyboard's End),
pins the stats over the game or unpins them, and the card is filled while they are
pinned. Their shape is a setting of its own: a switch, "Compact stats", when this was
asked, and "Statistics style" (Detailed, Compact or Micro) since upstream's 1.7.0.

rhoquinn8217, 2026-12-16: "It shouldn't be a toggle. It should cycle through 3 states,
off, compact stats and full stats. Lets not use the check to show it's on or off.
Instead Append the title of the button to change based on the it's current state". So a
click went off, compact, full, off (`bridge_overlay_stats_cycle()`): compact turned the
setting on and pinned the stats, full turned it off, off unpinned them. The check this
fork drew on the card while pinned, earlier the same day, is gone. Until late on
2026-12-17 the card kept upstream's fill while pinned, in this fork's violet (below).

**A fourth state since upstream's 1.7.0**, whose setting has a third style, the Micro
pill: off, micro, compact, full, off, the styles from the smallest up. From off the card
sets Micro and pins the stats; the next two clicks set Compact and Detailed; the last
unpins. Nobody asked for the order: the new style had to stand somewhere in the round.

rhoquinn8217, 2026-12-17: "I want to use actual text instead of the symbols. Use, off,
compact and full instead of the 3 symbols." So the card's title says the state after
its own word: "Stats off", "Stats compact", "Stats full". The words go into upstream's
label itself (its one label in the small type), so the type and the "..." of a title
too long stay upstream's; upstream's word is read off the label as the menu is made, and
the words are translated once per menu, as this fork's other card words are. The day
before, a symbol was drawn after the title instead: a circle crossed out, and the two
marks of the panel's switch.

rhoquinn8217, 2026-12-17, the evening: "Put the off, compact and full in parens. Give
"off" a gray color. Give "compact" and "full" appropriate colors green and blue." So the
word goes in brackets, in its colour with the brackets: "Stats (off)" grey (`#9CA3AF`,
upstream's own grey for its menu's captions), "(compact)" green (`#4ADE80`), "(full)"
blue (`#93C5FD`), by LVGL's recolour marks on upstream's label (`lv_label_set_recolor`;
a "#" in upstream's word is written twice, as LVGL wants). Light shades, because while
the stats were pinned the card was filled in this fork's violet. Since 1.7.0 "(micro)"
is amber (`#FBBF24`), the one of the four colours nobody chose.

rhoquinn8217, later that night, of the green and the blue on the violet: "blue and green
are kind of off against the purple". Of three pictures (as it was; no fill; a fill in the
state's colour with a white word): "go with A, no fill on the stats card". So the card
keeps its colour in every state (the checked states get upstream's plain colours) and the
word alone says which; the blue is a deeper one (`#60A5FA`) now that it sits on the dark
card. Green and violet clash at any shade, and blue blurs into violet.

What the card shows is read off the stats as they are, so the other ways to change them
show too: the pin and the switch on the panel, Settings, upstream's quick settings rows,
and upstream's own toggle of the pin (`streaming_toggle_stats_pin()`, which pins in the
style the setting has). With the menu open the panel is always the full one ("The stats
while the menu is open"): a small style shows once the menu closes. The control port's
`ui` names the card's state (`stats_card=`) and the style the panel in hand was built
in (`stats_style=`).

Taking upstream's line back compiles: the card pins and unpins again, and its title
still says off, or the style the setting has.

**Merge guard:** "the Stats card goes off, micro, compact, full in turn" and the rules
after it.

## A click on the pinned stats' buttons is Aurora's alone

**Where:** `src/app/ui/streaming/streaming.controller.c`, `streaming_stats_pin_shown()`
and `streaming_stats_compact_shown()`, two functions after `streaming_soft_keyboard_shown()`;
the rest in `src/app/ui/streaming/lock_numpad.c` (`button_at()`) and
`src/app/input/touchpad_pointer.c`.

rhoquinn8217, 2026-11-13: "clicking buttons when they are presented over the stream (the
stats pin button and the close button) ... stop the click from clicking what's behind the
button". So while the stats are pinned over the game, a click on their pin is Aurora's
and the PC is not told: a mouse's (`lock_numpad_mouse_takes()`), and a controller's that
moves the TV cursor (the touchpad, or the right stick and R2 in Desktop Mode).

Since v1.4.0 upstream's panel has a second button beside the pin, the switch between
the bar and the full panel. rhoquinn8217, 2026-12-17: "DualSense touchpad as mouse using
the the TV cursor does not click the stat full/compact and pin buttons like the mouse
does." The switch was not in the list, so a touchpad's click on it went to the PC alone
and a mouse's to both; now it is in the list too. And when a mouse has moved webOS's own
pointer since the app started, the touchpad moves that pointer, which counted as "up"
for only 4 seconds after its last movement: a click on the pin after a pause went to
the PC. Now a click there stays Aurora's while the pointer rests on Aurora's button
where the controller left it, as a mouse's click there does. webOS still hides the
pointer 5 seconds after its last movement, as it hides a mouse's: kept showing, a
pointer parked in a corner over the pin would never go.

Since its 1.7.0 upstream's Micro pill hides its two buttons while it is pinned. A
hidden button still has a place on the screen, so `streaming_stats_pin_shown()` gives
none while the buttons' row is hidden: a click beside the pill's numbers is the PC's,
as anywhere else on the game.

Since its 1.7.0 upstream's log panel (`src/app/util/log_overlay.c`) stays up over the
stream, with a close button at its right. By the same rule that button is in the list
while the log is up (`button_at()`). Measured on the C1 before that, on 2026-12-23: a
mouse's click on it closed the log and clicked the PC behind it as well; by the code a
controller's click with the TV cursor reached the PC alone and closed nothing. The
panel's text is no button: a click on it is the PC's, as anywhere else on the game.

Taking either function back compiles: that button's clicks reach the PC behind it again.

**Merge guard:** "the pinned stats' pin is one of Aurora's buttons over the stream" and
the rules after it, and "the log panel's close button is one of Aurora's buttons over
the stream".

## Upstream's rows painted grey

**Where:** `src/app/ui/streaming/streaming.view.c`, `streaming_shortcut_item()`, the
line that makes the row; the rest in `src/app/ui/streaming/bridge_overlay.c`
(`bridge_overlay_row_button()`).

Since v1.6.0 upstream's quick settings page shows each row's value at its right. On the
C1 a value changed had a darker box behind it, and rhoquinn8217, shown the picture
(2026-12-19): "Fix it". Upstream paints its rows a dark blue, `0x1C2028`, and those rows
were still painted the theme's grey, `0x1A1A1A`, under it; a value changed is drawn
again alone, in the dark blue, so it showed as a box.

The row is a button the theme makes, and LVGL puts a new button in its default group,
where it takes the focus if the group has none. Upstream takes it out of the group at
once, and losing the focus starts the theme's tenth of a second of colour change
towards the colour the row had then: the theme's grey, since upstream gives the row its
own colour only after. When that change ends, LVGL draws nothing again, so the row
stays grey on screen until something on it is drawn again. This fork's own pages met
the same on 2026-12-15 (`ui/common/menu_page.c`, `button_create()`) and make their
buttons with no default group to join. So does upstream's row maker now. Upstream's
own line after it takes the row out of its group only when it is in one, which it no
longer is.

Taking upstream's line back compiles, and the boxes are back.

**Merge guard:** "upstream's rows are made in no focus group".

## The menu's TV cursor entry

**Where:** `src/app/ui/streaming/streaming.view.c`, `streaming_scene_create()`, the line
after the main page's two hints; `src/app/lvgl/input/lv_drv_sdl_key.c`, `read_event()`,
the first line of its `default:` branch, and the include that line needs; the rest in
`src/app/ui/streaming/bridge_overlay.c` (`bridge_overlay_hints_create()`,
`bridge_overlay_pad_start()`) and `src/app/input/tv_cursor.c` (`tv_cursor_pads_*`).

rhoquinn8217, 2026-12-23: "I have the mouse default to use the TV cursor. I want a quick
way to toggle it on or off. I was thinking about another button in the menu but it's
full." And of the places offered, a third entry in the key at the bottom of the menu: "A
but use the options button instead. Add this to the Desktop Mode too. Tapping options
toggles the TV cursor and holding options stops the rebinds."

What is switched is the controllers' use of the TV cursor, for the stream that is
running. It is never the TV's own switch, upstream's "Absolute mouse mode": switching
that off and on left webOS 23 and 24 freezing the app's screen for seconds at a time
until the TV was unplugged (`src/app/ui/streaming/desktop_mode.c`, at L3). Paused, a
controller's mouse moves the PC's own pointer, and a mouse connected to the TV keeps the
TV cursor. Nothing is saved: the next stream starts with it on.

Upstream's menu has no use for a controller's Start (Options on a DualSense): its key
reader gives that button no key, and `read_event()` returns false for it. The line there
hands every event the reader does not know to `bridge_overlay_pad_start()`, which acts
only on a tap of that button while the menu's own page has the buttons: down with nothing
else held and up again within 700 ms, as over the stream, where Options held stops the
rebinds. No key is made up for it: LVGL's text boxes type a key they do not know as a
letter.

The entry is short, "TV cursor", green while it is on and dim while it is paused, and
the key's entries stand closer together than upstream's. On a 16:9 screen the key's line
is 326 units and upstream's two entries leave about 90 of them beside a pad's caps and
56 beside a keyboard's (measured on the C1, 2026-12-23); "TV cursor (on)" with upstream's
own cap for the button is about 170, and the menu has no height for a second line. While
the key shows a keyboard's keys the entry has no mark: a keyboard has no key for it.
Upstream's key wraps when its words are long, as in another language: an entry that
would add a line loses its words, and then goes (`cursor_hint_fit()`).

Taking either line back compiles. Without the view's, the key has no third entry and
Options still switches. Without the reader's, Options does nothing in the menu, and the
entry still shows the state and takes a click.

**Merge guard:** "the menu's key has its TV cursor entry, after upstream's two", "a
controller's Options reaches the menu's TV cursor switch" and the rules after them.
