#!/bin/sh
# ⭐⭐ MERGE GUARD — run this immediately after merging GuiDev1994, before building.
#
# ⛔ WHAT IT EXISTS TO CATCH, and it nearly happened on 2026-08-21: his v1.2.2
# commit DELETED our USB Bridge pane registration from settings.controller.c.
# Git happened to keep our side. It could as easily have taken his, and the
# build would have compiled cleanly with the entire settings section gone.
#
# ⚠️ A MERGE THAT DROPS OUR CODE DOES NOT FAIL. It compiles, it runs, and the
# feature is simply absent. That is the failure mode this catches -- nothing
# here tests behaviour, and nothing here would have caught the v1.2.2 crash.
#
# ⓘ Grep rather than the C harness on purpose: no build, no toolchain, one
# second, and it can run on a tree that does not compile yet.
#
# Usage:  ./tests/merge-guard.sh
# Exit:   0 all present, 1 something was lost

fail=0
pass=0

need() {           # need <description> <file> <pattern>
    if grep -q "$3" "$2" 2>/dev/null; then
        pass=$((pass + 1))
    else
        echo "⛔ LOST: $1"
        echo "   expected in $2 : $3"
        fail=$((fail + 1))
    fi
}

absent() {         # absent <description> <file> <pattern>
    if grep -q "$3" "$2" 2>/dev/null; then
        echo "⛔ PRESENT AND SHOULD NOT BE: $1"
        echo "   found in $2 : $3"
        fail=$((fail + 1))
    else
        pass=$((pass + 1))
    fi
}

need_count() {     # need_count <description> <file> <pattern> <lines>
    n=$(grep -c "$3" "$2" 2>/dev/null)
    if [ "${n:-0}" = "$4" ]; then
        pass=$((pass + 1))
    else
        echo "⛔ LOST: $1"
        echo "   expected $4 lines in $2 matching : $3 (found ${n:-0})"
        fail=$((fail + 1))
    fi
}

# The two below read one function: from the line that begins with <start> to
# the first line that begins with "}". Texts are matched as they are written,
# not as patterns. A function that is not there counts as lost.
in_order() {       # in_order <description> <file> <start> <first text> <second text>
    if awk -v s="$3" -v a="$4" -v b="$5" '
        index($0, s) == 1 { inside = 1 }
        inside && !ia && index($0, a) { ia = NR }
        inside && !ib && index($0, b) { ib = NR }
        inside && /^}/ { inside = 0 }
        END { exit !(ia && ib && ia < ib) }' "$2" 2>/dev/null; then
        pass=$((pass + 1))
    else
        echo "⛔ LOST: $1"
        echo "   expected in $2, inside $3 : \"$4\" before \"$5\""
        fail=$((fail + 1))
    fi
}

absent_in_function() {   # absent_in_function <description> <file> <start> <text>
    if awk -v s="$3" -v t="$4" '
        index($0, s) == 1 { inside = 1; seen = 1 }
        inside && index($0, t) { hit = 1 }
        inside && /^}/ { inside = 0 }
        END { exit !(seen && !hit) }' "$2" 2>/dev/null; then
        pass=$((pass + 1))
    else
        echo "⛔ LOST: $1"
        echo "   expected in $2, inside $3, no \"$4\" (or the function is gone)"
        fail=$((fail + 1))
    fi
}

# --- the settings section ------------------------------------------------
# ⛔ This exact line was deleted by his v1.2.2. Everything else in the section
# can survive a merge and still be unreachable if this one goes.
need "USB Bridge pane registered" \
     src/app/ui/settings/settings.controller.c "settings_pane_usbbridge_cls"
need "USB Bridge pane declared" \
     src/app/ui/settings/settings.controller.h "settings_pane_usbbridge_cls"
need "USB Bridge pane compiled" \
     src/app/ctmbridge/app_sources.cmake "usbbridge.pane.c"

# --- the fork's own identity ---------------------------------------------
# ⛔ A merge taking upstream's id would install over GuiDev1994's Aurora and
# read its settings and hosts (code review, 2026-10-23).
# ⓘ Since upstream v1.3.1 both are overridable cache defaults in CMakeLists.txt,
# and appinfo.json takes the title from the build (merge of upstream v1.3.4-beta.1).
need "the fork's own app id" \
     CMakeLists.txt 'set(WEBOS_APPINFO_ID "com.aurora.gamestream.rhqn" CACHE STRING'
need "... and its own title in the TV's launcher" \
     CMakeLists.txt 'set(WEBOS_APPINFO_TITLE "Aurora RHQN" CACHE STRING'
need "... which the launcher's appinfo.json takes from the build" \
     deploy/webos/appinfo.json '"title": "@WEBOS_APPINFO_TITLE@"'

# --- the fork's build files ----------------------------------------------
# ⛔ EVERYTHING OF OURS HANGS OFF ONE LINE IN A FILE OF UPSTREAM'S. If a merge
# takes upstream's side of src/app/CMakeLists.txt, nothing of ours is compiled.
# ⓘ That fails the build loudly, which the other cases in this file do not; the
# check is here because it names the cause in one second.
need "the bridge's build file is still called" \
     src/app/CMakeLists.txt "add_subdirectory(ctmbridge)"
need "our source list is read" \
     src/app/ctmbridge/CMakeLists.txt "app_sources.cmake"
need "the build number's file is read" \
     src/app/ctmbridge/CMakeLists.txt "build_number.cmake"

# ⓘ The build number lives in a file of ours and nowhere else. On the line under
# upstream's version it conflicted with every release that was merged (13 of
# 13), so a merge that brings it back there has undone the move.
need "the build number is in our file" \
     src/app/ctmbridge/build_number.cmake "^set(CTM_BUILD_NUMBER [0-9][0-9]*)"
absent "the build number is NOT back in upstream's build file" \
       CMakeLists.txt "CTM_BUILD_NUMBER"

# ⓘ A build people download has no command port and carries its debug symbols.
# Both lines are in upstream's files, and losing either still builds.
need "a release build leaves the command port out" \
     scripts/webos/docker_build_inner.sh "AURORA_RELEASE_BUILD.*\|AURORA_TERMINAL_CONTROL=OFF"
need_count "a test build and a release build each say what the port does" \
     scripts/webos/docker_build_inner.sh "AURORA_TERMINAL_CONTROL=" 2
need "the debug symbols' strip leaves the crash record its function names" \
     cmake/ArchiveDebugSymbols.cmake "strip-debug"

# Every source file our list names is in the tree.
for f in $(grep -o 'src/app/[A-Za-z0-9_./]*\.c' src/app/ctmbridge/app_sources.cmake 2>/dev/null); do
    if [ -f "$f" ]; then
        pass=$((pass + 1))
    else
        echo "⛔ LOST: $f"
        echo "   named in src/app/ctmbridge/app_sources.cmake and not in the tree"
        fail=$((fail + 1))
    fi
done

# ⚠️ A FILE THAT SHOWS A VERSION MUST BE NAMED IN build_number.cmake, which gives
# it the header that carries the build number. One that upstream adds, printing
# APP_VERSION, would compile and show the version WITHOUT the build number.
for f in $(grep -rl "APP_VERSION" src/app --include='*.c' 2>/dev/null); do
    need "the build number reaches the version $f shows" \
         src/app/ctmbridge/build_number.cmake "$f"
done

# --- the bridge core -----------------------------------------------------
# ⭐ THE CORE IS A SUBMODULE, third_party/ctm-bridge-webos, and every commit here
# records exactly which commit of it is built. It used to be read from the folder
# beside the checkout, which a clone does not have and which built whatever it
# held, committed or not. A merge that took upstream's .gitmodules, or brought
# the old path back into the bridge's build file, would undo that.
need "the core is declared as a submodule" \
     .gitmodules "third_party/ctm-bridge-webos"
need "the build reads the core from inside the tree" \
     src/app/ctmbridge/CMakeLists.txt "CMAKE_SOURCE_DIR}/third_party/ctm-bridge-webos"
absent "the build does NOT read the folder beside the checkout" \
       src/app/ctmbridge/CMakeLists.txt "/\.\./ctm-bridge-webos"
if git ls-files -s third_party/ctm-bridge-webos 2>/dev/null | grep -q '^160000 '; then
    pass=$((pass + 1))
else
    echo "⛔ LOST: the core's commit is recorded"
    echo "   expected: third_party/ctm-bridge-webos as a submodule entry (git ls-files -s)"
    fail=$((fail + 1))
fi

# --- the settings themselves ---------------------------------------------
# ⓘ The bridge's settings are one member of upstream's settings struct, and
# src/app/bridge_settings.c holds the rest. Upstream's settings code makes
# three calls into it, and losing any of them compiles: without the defaults
# every switch starts off and the auto-bridge list is unset, without the save
# a change is gone at the next start, and without the read every TV is back
# to the defaults.
need "the bridge's settings are a member of the app's" \
     src/app/app_settings.h "bridge_settings_t bridge;"
in_order "the bridge's defaults are set after the settings are cleared" \
     src/app/app_settings.c "void settings_initialize" \
     "memset(config, 0, sizeof(CONFIGURATION));" "bridge_settings_defaults(&config->bridge);"
in_order "the bridge's settings are saved while the file is open" \
     src/app/app_settings.c "bool settings_save" \
     'fopen(config->ini_path, "w");' "bridge_settings_write(fp, &config->bridge);"
in_order "the bridge's settings are saved before the file is closed" \
     src/app/app_settings.c "bool settings_save" \
     "bridge_settings_write(fp, &config->bridge);" "return fclose(fp) == 0;"
in_order "the bridge's settings are read with the rest" \
     src/app/app_settings.c "static int settings_parse" \
     "if (bridge_settings_parse(&config->bridge, name, value)) {" 'INI_FULL_MATCH("streaming", "width")'

# --- the per-controller exclusion ----------------------------------------
# ⚠️ HIS FILE, AND HE REWROTE THIS FUNCTION IN v1.2.2. Without the mask a
# bridged controller keeps sending to Moonlight as well as to the bridge, and
# the game sees every input twice.
need "bridged controllers excluded from Moonlight" \
     src/app/stream/input/session_gamepad.c "moonlightExcludedMask"

# ⚠️ WE LEAN ON UPSTREAM'S OWN CODE HERE. The announce at stream start has no
# check of ours any more: session_input_started() is upstream's text, and an
# excluded controller is refused inside stream_input_send_gamepad_arrive(),
# which asks stream_input_gamepad_sends_moonlight(), where the mask is read.
# If a release stops the arrive from asking, a controller that is still
# excluded is announced to the host as well, and the host has two.
if awk '/^void stream_input_send_gamepad_arrive/,/^}/' \
       src/app/stream/input/session_gamepad.c 2>/dev/null |
   grep -q "stream_input_gamepad_sends_moonlight"; then
    pass=$((pass + 1))
else
    echo "⛔ LOST: the announce asks whether a controller is excluded"
    echo "   expected inside stream_input_send_gamepad_arrive() in"
    echo "   src/app/stream/input/session_gamepad.c : stream_input_gamepad_sends_moonlight"
    fail=$((fail + 1))
fi

# --- the overlay input hold ----------------------------------------------
# ⓘ Took three attempts to get right. The condition lives in bridge_app.c now,
# and app.c, upstream's file, keeps the one call that runs it.
# ⚠️ Matched on the assignment, not on the call alone: the comment above it
# names streaming_overlay_shown() too, and a check on the bare name passed
# with the code itself broken (found 2026-10-02 by breaking it on purpose).
need "input hold driven by the real overlay state" \
     src/app/bridge_app.c "interface_has_input = streaming_overlay_shown()"
need "input hold handed to the core" \
     src/app/ctmbridge/ctm_bridge_glue.c "ctm_bridge_set_input_held"

# --- the calls app.c makes into bridge_app.c --------------------------------
# ⓘ app.c is upstream's application file and edited in most releases. The
# fork's code there is six one-line calls into src/app/bridge_app.c, and a
# merge that takes upstream's side of app.c drops them without a sound.
need "app.c disarms a microphone left streaming, at start" \
     src/app/app.c "bridge_app_before_sdl();"
in_order "... and does it before SDL_Init" \
     src/app/app.c "int app_init" "bridge_app_before_sdl();" "SDL_Init(0);"
need "app.c asks PlayStation controllers for their full report" \
     src/app/app.c "bridge_app_sdl_hints();"
need "app.c starts the command port" \
     src/app/app.c "bridge_app_started(app);"
need "app.c stops the command port" \
     src/app/app.c "bridge_app_stopping();"
in_order "app.c runs the bridge's turn after SDL's events are filtered" \
     src/app/app.c "void app_process_events" "bridge_app_filter_events(app_event_filter, app);" "bridge_app_events(app);"

# --- the calls the stream files make into files of ours ------------------------
# ⓘ session.c and session_events.c are upstream's stream files. The bridge's
# start and stop and the remote's pointer are a call each into
# src/app/stream/bridge_session.c and bridge_pointer.c, and the order of each
# call against upstream's own line beside it is what makes it work.
# ⓘ Virtual Mouse needs no call of ours in session.c since 2026-10-28: what is
# kept of it is followed from bridge_app.c (input/bridge_override.h).
in_order "session.c starts the bridge after the input has started" \
     src/app/stream/session.c "bool session_start_input" \
     "session_input_started(&session->input);" "bridge_session_started(session);"
in_order "session.c stops the bridge after the input has stopped" \
     src/app/stream/session.c "void session_stop_input" \
     "session_input_stopped(&session->input);" "bridge_session_stopped();"
in_order "the remote's pointer takes its events before the stream's own input" \
     src/app/stream/session_events.c "bool session_handle_input_event" \
     "bridge_pointer_event(session, event)" "switch (event->type)"

# --- the calls upstream's input and interface files make into files of ours ----
# ⓘ One line each, in five more of upstream's files, and a merge that takes his
# side of any of them compiles and runs with the behaviour quietly gone. They
# were missing from this file until the code review of 2026-10-05.
# ⛔ The TV's keyboard grab must never take a bridged keyboard: when it did,
# every key arrived twice (seen on the C1, 2026-09-30). input/bridge_keyboard.h
# has the whole story.
in_order "the keyboard grab leaves a bridged keyboard alone, before it grabs" \
     src/app/platform/webos/keyboard_evdev.c "static int open_keyboards(keyboard_evdev_t *kbd) {" \
     "if (bridge_keyboard_node_is_bridged(path)) {" "if (kbd->grabbed && ioctl(fd, EVIOCGRAB, 1) < 0) {"
# ⛔ Nor webOS's own virtual devices (CHECK INPUT, IoT keypad and the like),
# which upstream's name list does not catch: input/bridge_keyboard.c says why.
in_order "the keyboard grab leaves webOS's own devices alone, before it grabs" \
     src/app/platform/webos/keyboard_evdev.c "static int open_keyboards(keyboard_evdev_t *kbd) {" \
     "if (bridge_keyboard_node_is_webos_own(fd, path)) {" "if (kbd->grabbed && ioctl(fd, EVIOCGRAB, 1) < 0) {"
# ⓘ And the grab's own test of a keyboard, which upstream keeps to itself, handed out
# for the keyboards this fork watches while no stream runs, so the launcher's key shows a
# keyboard's keys (input/bridge_keyboard.h, "A KEYBOARD IN USE WITH NO STREAM"). A merge
# that drops the three lines in upstream's file stops the build; one that drops the call
# leaves the launcher's key a controller's for good.
need "the grab's test of a keyboard is handed out for the watch with no stream" \
     src/app/platform/webos/keyboard_evdev.c "^bool keyboard_evdev_is_keyboard(int fd) {"
need "... and declared for it" \
     src/app/platform/webos/keyboard_evdev.h "^bool keyboard_evdev_is_keyboard(int fd);"
need "the keyboards watched with no stream are the grab's own" \
     src/app/input/bridge_keyboard.c "if (!keyboard_evdev_is_keyboard(fd) || !node_has_physical_path(fd)) {"
need "a node that cannot be a keyboard is never opened by the watch: a close stalls the loop" \
     src/app/input/bridge_keyboard.c "if (idle_holds(number) || !idle_may_be_keyboard(number)) {"
need "with no stream a keyboard in use is looked for" \
     src/app/input/bridge_keyboard.c "^        idle_watch();"
in_order "the keyboard grab records what it took" \
     src/app/platform/webos/keyboard_evdev.c "static int open_keyboards(keyboard_evdev_t *kbd) {" \
     "if (kbd->grabbed && ioctl(fd, EVIOCGRAB, 1) < 0) {" "bridge_keyboard_took(path, held);"
# ⓘ Aurora's shortcuts and the overlay's turn with the keyboard live in that
# call: upstream's grab sends the keys straight to the host, around the place
# they used to be found.
in_order "a grabbed keyboard's keys are asked about before they go to the host" \
     src/app/stream/input/session_input.c "static void session_keyboard_evdev_cb" \
     "if (bridge_keyboard_evdev_key(input, vk, down, modifiers)) {" "stream_input_send_key_event(input, vk, down, modifiers);"
in_order "the interface drops a key the keyboard grab already fed it" \
     src/app/lvgl/input/lv_drv_sdl_key.c "static void sdl_input_read(lv_indev_drv_t *drv, lv_indev_data_t *data) {" \
     "const int fed = bridge_keyboard_sdl_key(&e.key);" "webos_key_input_mode(input, &e.key);"
need "the bridge's question holds the input as the overlay does" \
     src/app/ui/root.c "streaming_soft_keyboard_shown() || bridge_prompt_shown()"
need "a removed controller's gesture is forgotten" \
     src/app/input/input_event.c "ctm_bridge_gesture_reset(event->jdevice.which);"

# --- the branch switch ---------------------------------------------------
# ⛔ THE ONE LINE THAT SEPARATES THE BRANCHES. On stable it must be absent, so
# every gated block compiles out. On the Bluetooth microphone's branch,
# ds5-bt-mic-capture, it must be 1.
# ⚠️ BY CONTENT, NOT BY BRANCH NAME. A working copy checked out under any other
# name -- a bisect branch, a local experiment -- would otherwise be judged
# against the wrong rules and report a loss that is not one.
# ⓘ The switch may sit in any of the fork's build files: on a branch cut before
# the build number moved, it and the suffix are still in the root CMakeLists.txt.
BUILD_FILES="CMakeLists.txt src/app/ctmbridge/CMakeLists.txt src/app/ctmbridge/app_sources.cmake src/app/ctmbridge/build_number.cmake"

build_files_have() {   # build_files_have <pattern>
    cat $BUILD_FILES 2>/dev/null | grep -q "$1"
}

need_built() {     # need_built <description> <pattern>
    if build_files_have "$2"; then
        pass=$((pass + 1))
    else
        echo "⛔ LOST: $1"
        echo "   expected in one of the build files ($BUILD_FILES) : $2"
        fail=$((fail + 1))
    fi
}

absent_built() {   # absent_built <description> <pattern>
    if build_files_have "$2"; then
        echo "⛔ PRESENT AND SHOULD NOT BE: $1"
        echo "   found in one of the build files ($BUILD_FILES) : $2"
        fail=$((fail + 1))
    else
        pass=$((pass + 1))
    fi
}

if build_files_have "CTM_BT_MIC_ARMING=1"; then
    branch=ds5-bt-mic-capture
else
    branch=stable
fi
case "$branch" in
    ds5-bt-mic-capture)
        need_built "experimental arms the BT microphone" "CTM_BT_MIC_ARMING=1"
        need_built "experimental marks its packages" 'CTM_BUILD_SUFFIX "_EXP"'
        ;;
    *)
        absent_built "stable must NOT define CTM_BT_MIC_ARMING" \
                     "add_compile_definitions(CTM_BT_MIC_ARMING"
        ;;
esac

# --- the places ctmbridge/NOTES.md explains ------------------------------
# ⓘ Each change below was explained by a long comment in a file of upstream's.
# The explanation is in src/app/ctmbridge/NOTES.md now, one line at the place
# points to it, and these checks take over the warnings it carried.
need "a pad already opened is not opened again" \
     src/app/input/input_event.c "app_input_gamepad_state_by_instance_id(input, joy_instance_id) != NULL"
need "sixteen controllers, as the host takes" \
     src/app/input/app_input.c "input->max_num_gamepads = 16;"
in_order "a keyboard or mouse part is not opened as a controller" \
     src/app/input/input_gamepad.c "bool app_input_init_gamepad(" \
     "if (ctm_bridge_gesture_not_a_pad(device_index)) { return false; }" \
     "SDL_GameControllerOpen(device_index)"
need "the pad scan's flush waits until SDL's walk of its event queue is over" \
     src/app/input/input_gamepad.c "ctm_bridge_gesture_flush_device_added();"
absent "the pad scan does NOT flush SDL's event queue itself (inside the walk, it tangles the queue)" \
     src/app/input/input_gamepad.c "SDL_FlushEvent(SDL_JOYDEVICEADDED)"
need "SDL's walk of its event queue goes through ours" \
     src/app/app.c "bridge_app_filter_events(app_event_filter, app);"
absent "app.c does NOT start SDL's walk itself (a change of the mouse's mode during it tangles the queue)" \
     src/app/app.c "SDL_FilterEvents("
in_order "a change of the mouse's mode asked during SDL's walk waits until it is over" \
     src/app/input/app_input.c "static void apply_mouse_grab(" \
     "bridge_app_mouse_grab_later(input, grab)" "SDL_SetRelativeMouseMode("
in_order "... and runs as the walk ends" \
     src/app/bridge_app.c "void bridge_app_filter_events(" \
     "SDL_FilterEvents(popup_first, userdata);" "app_input_apply_held_mouse_grab("
# ⓘ Any other caller would flush from inside the walk with nothing to stop it.
other_mode_callers=$(grep -rl "SDL_SetRelativeMouseMode(" src/app --include='*.c' 2>/dev/null | grep -v '^src/app/input/app_input\.c$')
if [ -z "$other_mode_callers" ] && [ -f src/app/input/app_input.c ]; then
    pass=$((pass + 1))
else
    echo "⛔ LOST: only apply_mouse_grab changes the mouse's mode"
    echo "   also called from: $other_mode_callers"
    fail=$((fail + 1))
fi
in_order "Connecting... closes an older box first" \
     src/app/ui/streaming/streaming.controller.c "static bool on_event(lv_fragment_t *self, int code, void *userdata) {" \
     "/* This fork: an older box goes first." "progress_dialog_create(locstr(\"Connecting...\"));"
in_order "Disconnecting... closes a Connecting box still up first" \
     src/app/ui/streaming/streaming.controller.c "static bool on_event(lv_fragment_t *self, int code, void *userdata) {" \
     "/* This fork: a Connecting box still up goes first." "progress_dialog_create(locstr(\"Disconnecting...\"));"
need "discovery takes only the streaming service's port" \
     src/app/backend/pcmanager/discovery/impl/microdns.c '"._nvstream._tcp.local") != 0'
in_order "the bitrate service stops before the connection does" \
     src/app/stream/session_worker.c "int session_worker(session_t *session) {" \
     "adaptive_bitrate_stop(session->abr);" "LiStopConnection();"
need "... and sends nothing once stopping" \
     src/app/stream/adaptive_bitrate.c "Once stopping, never send"
absent_in_function "... not even the old bitrate back, which wedged the host" \
     src/app/stream/adaptive_bitrate.c "void adaptive_bitrate_stop(" "abr_set_bitrate("
need "the bitrate service sees a stop within 50 ms" \
     src/app/stream/adaptive_bitrate.c "This fork: in steps, so a stop is seen in 50 ms"
need "a Cancel ends with its session on the desktop path too" \
     src/app/stream/session_worker_embedded.c "connect_cancel_done(session, NULL);"
# ⓘ The hardware mouse's stop latch (2026-10-23) went with upstream's rewrite of that
# reader in v1.3.5: nothing there waits for a mouse to open, and a stop does not
# wait for the reader's thread, so there is no stop left to lose.
need "the host's lightbar waits while a bridge signal draws" \
     src/app/input/input_gamepad.c "ctm_bridge_gesture_light_busy(state->controller)"
# ⓘ Five since upstream's v1.5.0: its four feedback calls (the light, the triggers, the
# player light and the microphone light, on a cable or Bluetooth through dualsense_hid.c
# now) and its loop that gives a pad's motors the rumble held back for a waveform.
need_count "upstream's DualSense feedback stays off a pad the bridge is using, at its four entry points and in its haptics loop" \
     src/app/input/input_gamepad.c "ctm_bridge_gesture_pad_is_ours(state->controller)" 5
in_order "... the haptics loop before it asks whether a waveform plays" \
     src/app/input/input_gamepad.c "void app_input_gamepad_haptics_tick" \
     "if (ctm_bridge_gesture_pad_is_ours(state->controller)) { continue; }" "bool active = dualsense_audio_haptics_active(state->gs_id);"
need "the rumble upstream held back for a waveform is not owed to a pad the bridge has" \
     src/app/stream/input/session_input.c "gamepad->rumble_held = false;"

# --- Upstream's DualSense audio and the bridge: one pad's sound, one user (2026-12-18) ---
# Since its v1.5.0 upstream plays a host's waveform haptics and controller speaker on a
# DualSense itself, over a cable through the pad's own sound card. The bridge's core opens
# that card too, once, as it plugs the pad, and a card upstream's writer holds is refused
# it. src/app/input/bridge_pad_audio.c takes upstream's audio off a pad before its plug
# and gives it back as the pad is announced again: ONE line of ours in upstream's arrival.
# Losing any of these compiles, and a pad bridged while a game plays its haptics has no
# tone at the bridge and no speaker or haptics from the PC until the next bridge.
in_order "upstream's DualSense audio lets go of a pad before the core is asked to plug it" \
     src/app/input/ctm_bridge_gesture.c "static bool gesture_poll_one(SDL_GameController *controller, SDL_JoystickID id) {" \
     "bridge_pad_audio_let_go(gesture_pad_state(controller));" "if (ctm_bridge_plug_node_begin(w->prep_node)) {"
need "... and is back on a pad whose plug was refused" \
     src/app/input/ctm_bridge_gesture.c "bridge_pad_audio_take_back(gesture_pad_state(controller));"
in_order "... and on a pad announced again, before the arrival names what it plays" \
     src/app/stream/input/session_gamepad.c "void stream_input_send_gamepad_arrive" \
     "bridge_pad_audio_take_back(gamepad);" "dualsense_audio_available(gamepad->gs_id)"
need "... never under a plug still waiting for its answer, nor on a pad the bridge has" \
     src/app/input/bridge_pad_audio.c "if (ctm_bridge_gesture_pad_is_taken(gamepad->controller)) {"
need "... which is the plug itself, asked or done" \
     src/app/input/ctm_bridge_gesture.c "return w->plug_waiting || w->ours_plugged;"
need "the handover's file is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/input/bridge_pad_audio.c"
# ⓘ These two read UPSTREAM'S file: how it attaches its audio as a pad arrives, which
# bridge_pad_audio.c repeats to give it back. One that fails after a merge means upstream
# changed its attach, and the copy is changed to match.
need "upstream attaches its DualSense audio as the copy does" \
     src/app/input/input_gamepad.c "dualsense_audio_attach(state->gs_id, dualsense_hid_path(state->ds_hid), bt_fd);"
need "... its Bluetooth descriptor too" \
     src/app/input/input_gamepad.c "int bt_fd = bt ? dualsense_hid_dup_fd(state->ds_hid) : -1;"
need "... and the copy is the same" \
     src/app/input/bridge_pad_audio.c "dualsense_audio_attach(gamepad->gs_id, dualsense_hid_path(gamepad->ds_hid), bt_fd);"
need "Select and Start are held back while both bumpers are down" \
     src/app/stream/input/session_gamepad.c "CHORD_GATE_HELD) == CHORD_GATE_HELD"
in_order "a controller is removed from the host before its bit is set" \
     src/app/stream/input/session_input.c "void stream_input_exclude_gamepad" \
     "stream_input_send_gamepad_remove(input, gamepad)" "moonlightExcludedMask |="
in_order "its bit is cleared before it is announced again" \
     src/app/stream/input/session_input.c "void stream_input_restore_gamepad" \
     "moonlightExcludedMask &=" "stream_input_send_gamepad_arrive(input, gamepad)"
absent_in_function "the remove path does not consult the mask" \
     src/app/stream/input/session_gamepad.c "void stream_input_send_gamepad_remove" "moonlightExcludedMask"
need "the overlay's shortcut acts at once" \
     src/app/stream/input/session_keyboard.c "_pending_key_combo == KeyComboToggleStatsOverlay"
need "the stream boost is a setting" \
     src/app/ui/settings/panes/experimental.pane.c "app_configuration->stream_priority"
need "the stream boost setting is read before the connection starts" \
     src/app/stream/session_worker.c "settings.stream_priority"
in_order "rounded pictures keep their corners: the drawing is wrapped once the display exists" \
     src/app/ui/root.c "void app_ui_open(" \
     "lv_disp_t *disp = lv_disp_drv_register(driver);" "image_corners_install(disp);"
in_order "a line draws with the argument LVGL reads: the drawing is wrapped once the display exists" \
     src/app/ui/root.c "void app_ui_open(" \
     "lv_disp_t *disp = lv_disp_drv_register(driver);" "draw_line_fix_install(disp);"

# ⓘ The notes and the code stay in step: every "This fork:" line names a section
# that exists, and every section is named by at least one such line.
NOTES=src/app/ctmbridge/NOTES.md
named=$(grep -rho --exclude=NOTES.md 'ctmbridge/NOTES\.md, "[^"]*"' src 2>/dev/null | sed 's/^.*, "//; s/"$//' | sort -u)
written=$(tr -d '\r' < "$NOTES" 2>/dev/null | sed -n 's/^## //p' | sort -u)
if [ -n "$named" ] && [ "$named" = "$written" ]; then
    pass=$((pass + 1))
else
    echo "⛔ LOST: the one-line notes and $NOTES name the same sections"
    echo "   named in the code but not a section there:"
    printf '%s\n' "$named" | while IFS= read -r s; do
        printf '%s\n' "$written" | grep -qxF "$s" || echo "     $s"
    done
    echo "   a section there that no line of code names:"
    printf '%s\n' "$written" | while IFS= read -r s; do
        printf '%s\n' "$named" | grep -qxF "$s" || echo "     $s"
    done
    fail=$((fail + 1))
fi

# --- the panel -----------------------------------------------------------
need "USB Bridge panel present" \
     src/app/ui/streaming/ctm_panel.c "ctm_panel_open"

# --- what the control port says is on the screen (2026-10-17) -------------
# ⓘ Tests that drive the TV with nobody at it read the overlay, the panel and
# the rest through `ui`; losing the command or the panel's answer compiles.
need "the control port answers ui" \
     src/app/control_server.c 'strcasecmp(verb, "ui")'
need "the panel says whether it is open" \
     src/app/ui/streaming/ctm_panel.c "bool ctm_panel_shown(void)"
# ⓘ The in-game menu's cards of this fork's (Desktop Mode, USB Bridge, DS5-USBIP and
# Bluetooth) are made by src/app/ui/streaming/bridge_overlay.c, called from
# upstream's view: ONE line, after upstream's own four cards and before its Settings
# row (since upstream v1.4.0, whose panel on the right replaced the row of buttons).
# After the four: ours hides upstream's Keyboard and Mouse and takes its Shortcuts
# and Stats into the same height and focus order, so all four must exist by then.
# Before Settings: the focus order ends Settings, Disconnect, Quit game.
in_order "the menu's cards of ours are made after upstream's four" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t *streaming_scene_create" \
     "controller->stats_btn = dock_card(" "bridge_overlay_cards_create(controller, cards);"
in_order "... and before upstream's Settings row" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t *streaming_scene_create" \
     "bridge_overlay_cards_create(controller, cards);" "lv_obj_t *settings_btn = dock_row_btn("
# ⭐ Desktop Mode stands in place of upstream's Keyboard and Mouse cards (2026-11-11,
# of the two buttons they were), and hidden, the two do nothing (rhoquinn8217,
# 2026-12-13: "do nothing while hidden").
need "upstream's Keyboard card is hidden, and does nothing while it is" \
     src/app/ui/streaming/bridge_overlay.c "card_retire(controller->kbd_btn);"
need "... and its Mouse card" \
     src/app/ui/streaming/bridge_overlay.c "card_retire(controller->vmouse_btn);"
# ⓘ Which rests on two lines of upstream's: it opens its keyboard and its mouse by
# CLICKING their cards, and that click is what ours stops. Were either opened another
# way, its button would work again with the card hidden. And upstream takes the
# menu's keys on the overlay, where ours takes the arrows first, to move over the
# cards that are shown.
need "upstream's menu opens its keyboard by a click on its card" \
     src/app/ui/streaming/streaming.controller.c "lv_event_send(controller->kbd_btn, LV_EVENT_CLICKED, NULL);"
need "... and its mouse the same way" \
     src/app/ui/streaming/streaming.controller.c "lv_event_send(controller->vmouse_btn, LV_EVENT_CLICKED, NULL);"
need "... and takes the menu's keys on the overlay" \
     src/app/ui/streaming/streaming.controller.c "lv_obj_add_event_cb(controller->overlay, overlay_key_cb, LV_EVENT_KEY, controller);"
# ⓘ The four are in the look of upstream's cards, copied into bridge_overlay.c because
# upstream's card functions are its view's own. Each line below is upstream's, as
# ours copies it. One LOST means upstream restyled its cards: change ours to match
# (the constants at the top of bridge_overlay.c), then the line here.
need "upstream's card is half a row wide, as ours are" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_size(card, LV_PCT(48), LV_DPX(72));"
# ⓘ Ours are as tall as upstream's on a TV (72 since its 1.7.0, 84 before), and lower on a
# screen too short for three rows of them: the comment at card_height() has the sums.
need "... and ours as tall on a TV, lower on a screen too short for three rows" \
     src/app/ui/streaming/bridge_overlay.c "return SCREEN_IS_TALL() ? LV_DPX(72) : LV_DPX(64);"
need "... with these corners" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_radius(card, LV_DPX(12), 0);"
need "... this colour" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_bg_color(card, lv_color_hex(0x1C2028), 0);"
need "... this colour under the focus" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_bg_color(card, lv_color_hex(0x2A303B), LV_STATE_FOCUS_KEY);"
need "... and this ring around the focus" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_border_color(btn, lv_color_hex(0x3B82F6), 0);"

# --- the pop-up a bridge raises, in upstream's streaming screen ----------------
# ⓘ Each is one line in streaming.controller.c, and losing any of them
# compiles: no question when a controller is bridged, a question left sitting
# on top of the overlay holding the input, or one outliving its stream.
in_order "a bridged controller raises the pop-up" \
     src/app/ui/streaming/streaming.controller.c "static bool on_event" \
     "case USER_CTM_MOUSE_MODE_WARN:" "bridge_prompt_request();"
in_order "the overlay sends the pop-up away as it opens" \
     src/app/ui/streaming/streaming.controller.c "bool show_overlay" \
     "bridge_prompt_dismiss();" "overlay_showing = true;"
in_order "the pop-up, its message and the TV cursor's align bar go with the stream" \
     src/app/ui/streaming/streaming.controller.c "static void controller_dtor" \
     "bridge_prompt_stream_ended();" "fragment->soft_kbd = NULL;"
in_order "the USB Bridge panel goes before the screen's focus group" \
     src/app/ui/streaming/streaming.controller.c "static void on_delete_obj" \
     "ctm_panel_on_owner_deleted(controller);" "lv_group_del(controller->group);"

# --- nothing held at a switch (rhoquinn8217, 2026-10-09) -------------------
# ⓘ A release switches controllers: what is held as a pad comes back from a
# bridge reaches the stream released until it is let go (bridge_switch_hold.c).
# Losing any of these compiles, and a button held at the release is held on
# the stream's controller.
need "the switch's file is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/stream/input/bridge_switch_hold.c"
need_count "what the stream is sent leaves out what was held at the switch" \
     src/app/stream/input/session_gamepad.c "bridge_switch_hold_send(gamepad, (short) stream_input_moonlight_active_mask(input)" 2
need "a button held at the switch works again once let go" \
     src/app/stream/input/session_gamepad.c "bridge_switch_hold_note_button(gamepad, button"
need "a stick or trigger held at the switch works again once at rest" \
     src/app/stream/input/session_gamepad.c "bridge_switch_hold_note_axes(gamepad);"
need "a finger down at the switch stays off the stream until lifted" \
     src/app/stream/input/session_gamepad.c "bridge_switch_hold_skips_finger(gamepad, event->finger"

# --- a controller's buttons type while Windows is locked (rhoquinn8217, 2026-11-01) ---
# Windows ignores the pad at a lock reached by a new stream, so the TV turns its
# buttons into keys (stream/input/lock_keys.h), with a numpad on the screen and
# Create moving the on-screen keyboard. Losing any of these compiles: the buttons
# go on being a controller, and nothing unlocks without a keyboard.
in_order "while Windows is locked the buttons type, before the stream's own handling" \
     src/app/stream/input/session_gamepad.c "void stream_input_handle_cbutton" \
     "if (lock_keys_button(input, gamepad, event)) { return; }" "Physical Y/Triangle opens the soft keyboard"
in_order "... and the triggers" \
     src/app/stream/input/session_gamepad.c "void stream_input_handle_caxis" \
     "lock_keys_axis(input, gamepad, event);" "bridge_switch_hold_note_axes(gamepad);"
need "nothing goes as a controller meanwhile, or a PIN types twice" \
     src/app/stream/input/bridge_switch_hold.c "if (lock_keys_active()) {"
# ⓘ "The on-screen keyboard's Circle does not send Esc at a lock" was a line of ours until
# upstream's keyboard of v1.6.0, whose Circle closes the keyboard itself and sends no key,
# at a lock or anywhere. This reads UPSTREAM'S line: a Circle that sends Esc again needs
# that rule back.
need "upstream's Circle closes its keyboard and sends the PC no key" \
     src/app/lvgl/input/lv_drv_sdl_key.c "soft_keyboard_request_close();"
need "Create moves the on-screen keyboard" \
     src/app/lvgl/input/lv_drv_sdl_key.c "keyboard_place_button(e.cbutton.which, e.cbutton.button, pressed)"
need "... from where it was put" \
     src/app/ui/streaming/soft_keyboard.c "keyboard_place_attach(panel);"
need "the buttons type, and the numpad shows, from the app's loop" \
     src/app/bridge_app.c "lock_keys_tick(app);"
need "... the numpad" \
     src/app/bridge_app.c "lock_numpad_tick();"
need "a mouse's click on the lock list's Close or its question stays off the PC" \
     src/app/lvgl/input/lv_sdl_drv_pointer_input.c "!lock_numpad_mouse_takes(e.button.button"
need "... and Virtual Mouse's left click there, R2's at a lock, when the right stick took the TV cursor to it" \
     src/app/stream/input/session_virt_mouse.c "touchpad_pointer_stream_press(&s_left_auroras, true, ldown)"
need "the typing is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/stream/input/lock_keys.c"

# --- Desktop Mode's Window Select: Alt held by L1 and R1 (rhoquinn8217, 2026-11-11) ---
# Anything else pressed lets it go (stream/input/window_select.h). Losing one of these
# compiles: Alt stays down on the PC after a key or a click, and the next key is Alt+key.
need "Window Select is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/stream/input/window_select.c"
need "a keyboard's key lets go of Window Select's Alt first" \
     src/app/stream/input/session_keyboard.c "window_select_before_key(input, keyCode);"
need "... a keyboard's key on webOS's own keyboard path too" \
     src/app/stream/input/session_input.c "window_select_before_key(input, vk);"
need "a mouse's click lets go of it after the click" \
     src/app/stream/input/session_mouse.c "window_select_after_click();"
need_count "... and the touchpad's press, tap and held tap" \
     src/app/stream/input/session_gamepad.c "window_select_after_click();" 3
# --- Press and drag at the sign-in, a prompt and in Desktop Mode (rhoquinn8217, 2026-11-13) ---
# The left button stays down until the last finger lifts (stream/input/touchpad_drag_lock.h).
# Losing the click's hook compiles, and a drag stops as the click comes up; losing the
# other two leaves the button down on the PC.
need "press and drag is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/stream/input/touchpad_drag_lock.c"
need "the touchpad's click keeps the left button down while a finger stays on the pad" \
     src/app/stream/input/session_gamepad.c "touchpad_drag_lock_click(state, event->type == SDL_CONTROLLERBUTTONDOWN"
need "... the last finger lifted lets it go" \
     src/app/stream/input/session_gamepad.c "touchpad_drag_lock_finger_up(state, state->active_fingers);"
need "... and the touchpad's reset lets it go" \
     src/app/stream/input/session_gamepad.c "touchpad_drag_lock_drop(state);"
# --- A bridged pad's touchpad as the PC's mouse under the TV's controls (rhoquinn8217, 2026-11-13) ---
# The core's reading of it is handed to the stream's own touchpad handling
# (stream/input/bridged_touchpad.h). Losing a hook compiles, and a bridged pad's
# touchpad does nothing under the controls again, or SDL's copy of its click clicks
# twice, or a finger stays down on the PC as the controls end.
need "a bridged pad's touchpad is handed to the mouse" \
     src/app/ctmbridge/app_sources.cmake "src/app/stream/input/bridged_touchpad.c"
need "... its touches are taken by the stream's touchpad handling" \
     src/app/stream/input/session_gamepad.c "&& !bridged_touchpad_feeding()) {"
need_count "... and SDL's copy of its touches and its click is not" \
     src/app/stream/input/session_gamepad.c "if (bridged_touchpad_owns(gamepad) && !bridged_touchpad_feeding()) { return; }" 2
need "... handed over every pass the controls are up" \
     src/app/stream/input/lock_keys.c "bridged_touchpad_tick(input, input != NULL && !interface_has_input);"
need "... and let go when they are off" \
     src/app/stream/input/lock_keys.c "bridged_touchpad_tick(input, false);"
# --- A click on Aurora's button over the stream is Aurora's alone: the stats' pin (rhoquinn8217, 2026-11-13) ---
# Losing either compiles, and a click on the pinned stats' pin clicks the PC behind it too.
need "the pinned stats' pin is one of Aurora's buttons over the stream" \
     src/app/ui/streaming/lock_numpad.c "{streaming_stats_pin_shown(), \"the stats' pin\"}"
need "... found while the stats are pinned" \
     src/app/ui/streaming/streaming.controller.c "streaming_stats_pin_shown() {"
# The switch beside the pin since upstream v1.4.0 (rhoquinn8217, 2026-12-17: "DualSense
# touchpad as mouse using the the TV cursor does not click the stat full/compact and pin
# buttons like the mouse does"). Losing either compiles, and its clicks reach the PC.
need "the pinned stats' compact switch is one of Aurora's buttons too" \
     src/app/ui/streaming/lock_numpad.c "{streaming_stats_compact_shown(), \"the stats' compact switch\"}"
need "... found while the stats are pinned" \
     src/app/ui/streaming/streaming.controller.c "streaming_stats_compact_shown() {"
# --- A right click on Aurora's button over the stream is nobody's (rhoquinn8217, 2026-11-13) ---
# Losing either compiles, and a two-finger tap or a trigger's right click on Aurora's
# button right-clicks the PC behind it.
need "a two-finger tap's right click on Aurora's button is not the host's" \
     src/app/stream/input/session_gamepad.c "if (mouse_button == BUTTON_RIGHT && touchpad_pointer_stream_right_tap()) { return; }"
need "... nor a trigger's right press there" \
     src/app/stream/input/session_virt_mouse.c "if (!touchpad_pointer_stream_press(&s_right_auroras, false, rdown)) {"
# --- The legend's categories, its Touchpad | Stick choice and the sticks' marks (rhoquinn8217, 2026-11-14) ---
# Losing the first compiles, and the legend is one long list again; losing the second, and
# a click on the choice clicks the PC behind it; losing the third, and the sticks have no marks.
need "the legend's Mouse category has its Touchpad | Stick choice" \
     src/app/ui/streaming/lock_numpad.c "toggle_create(mouse_head);"
need "... a click on either half is Aurora's alone" \
     src/app/ui/streaming/lock_numpad.c "{s_tog_stick, \"the Stick choice\"}"
need "the sticks are drawn" \
     src/app/ui/common/pad_marks.c "draw_stick_press(&pen, font, mark, family);"
need "R3 switches the Mouse category's choice" \
     src/app/stream/input/lock_keys.c "lock_numpad_mouse_choice_toggle();"
# --- PS and the Xbox button to Windows, the list by a two-finger press or Share (rhoquinn8217, 2026-11-13) ---
# Losing the first compiles, and a two-finger press right-clicks again; losing the second
# compiles, and a bridged pad's PS button is held from the PC again.
need "a two-finger press is the list's at a lock, a prompt and in Desktop Mode, never a right click" \
     src/app/stream/input/session_gamepad.c "if (two_finger_press && lock_keys_active())"
need "the PS button goes through the bridge's hold while the TV's own controls hold the pads" \
     src/app/input/ctm_bridge_gesture.c "ctm_bridge_set_home_passes(held && prompt && !overlay_open);"
need "the numpad is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/streaming/lock_numpad.c"
need "the keyboard's place is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/streaming/keyboard_place.c"
need "the marks are built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/common/pad_marks.c"

# --- "Controller layout": Auto, the default (rhoquinn8217, 2026-12-19) ---
# "I think we should keep gui's PS symbols but ... I want the user to be able to select which
# they want to stay permanently but I also want to add an auto option that functions the way
# we do in on our now with the symbols changing based on what devices input was read last",
# then "controller layout should be set to auto by default".
# ⓘ SINCE ITS 1.7.0 THE AUTO IS UPSTREAM'S OWN: "Controller layout" is Auto, Xbox, PlayStation
# or Nintendo, Auto the default, following the pad used last (input/controller_layout.h).
# This fork's third value of the old setting went with that setting. What is left of ours: a
# keyboard's keys with a keyboard in use (src/app/ui/common/pad_hint.c), on Auto only, and a
# set forced for a picture (below).
# ⓘ The first two read UPSTREAM'S file: the default is upstream's to change now, and their
# word was for Auto. One that fails after a merge means it did change: put it to them.
need "upstream's Controller layout has an Auto" \
     src/app/app_settings.h "^#define CONTROLLER_LAYOUT_AUTO 0"
need "... which is its default" \
     src/app/app_settings.c "config->controller_layout = CONTROLLER_LAYOUT_AUTO;"
need_count "... and only on Auto does a keyboard in use, or a set forced for a picture, decide" \
     src/app/ui/common/pad_hint.c "app_configuration->controller_layout != CONTROLLER_LAYOUT_AUTO" 2
# Since its v1.6.0 upstream's cap is one object that draws itself, in the set its setting
# names or, on Auto, that of the pad used last (its family(), since 1.7.0). TWO lines in
# upstream's file: the cap handed over once it has its size (ours reads its width), and its
# family() asking ours first for a set forced for a picture (the control port's "numpad",
# which the lab's pictures of both sets rest on). Losing either compiles: the caps never
# become a keyboard's, or a forced set is not drawn.
need "upstream's button caps are handed to ours" \
     src/app/ui/common/button_hint.c "pad_hint_cap_made(cap, button);"
in_order "... once each has its size" \
     src/app/ui/common/button_hint.c "lv_obj_t *button_hint_cap" \
     "lv_obj_set_size(cap, cap_width(font, button, size), size);" "pad_hint_cap_made(cap, button);"
need "... ours draws a keyboard's key before upstream's own drawing" \
     src/app/ui/common/pad_hint.c "lv_obj_add_event_cb(cap, cap_draw, (lv_event_code_t) (LV_EVENT_DRAW_MAIN | LV_EVENT_PREPROCESS), hint);"
need "... and ends the event there, so upstream's never paints under it" \
     src/app/ui/common/pad_hint.c "lv_event_stop_processing(event);"
in_order "on Auto upstream draws a set forced for a picture, asked before its own answer" \
     src/app/ui/common/button_hint.c "static controller_family_t family(void) {" \
     "if (pad_hint_forced() >= 0) { return (controller_family_t) pad_hint_forced(); }" "return controller_family_resolve(app_configuration->controller_layout,"
absent "... and this fork's own question of the pad in hand is not back: upstream's Auto answers it" \
       src/app/ui/common/button_hint.c "pad_hint_playstation"
# ⓘ These three read UPSTREAM'S file: the cap's look, which pad_hint.c repeats for the keys
# it draws in upstream's place. One that fails after a merge means upstream changed that
# value, and the copy in pad_hint.c is changed to match.
need "upstream's LB and RB pill is the grey the copy has" \
     src/app/ui/common/button_hint.c "^#define BUMPER_BG 0x2A2E37"
need "... its ring as wide" \
     src/app/ui/common/button_hint.c "rect.border_width = LV_DPX(2);"
need "... and its pill as round" \
     src/app/ui/common/button_hint.c "rect.radius = LV_DPX(6);"
need "... and the copy of the grey is the same" \
     src/app/ui/common/pad_hint.c "^#define KEY_BG 0x2A2E37"
need "... of the ring" \
     src/app/ui/common/pad_hint.c "^#define CAP_RING LV_DPX(2)"
need "... and of the pill's corners" \
     src/app/ui/common/pad_hint.c "^#define KEY_ROUND LV_DPX(6)"
need "the hints' code is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/common/pad_hint.c"

# --- A keyboard's keys in upstream's caps, and a hint a pointer can click (rhoquinn8217, 2026-12-16) ---
# "I want another key for when keyboard is being used." and "the button symbols in the key
# at the bottom of the menu should be clickable and do what it says" ("with a mouse or
# remote ... You shouldn't be able to navigate the key symbols"). src/app/ui/common/pad_hint.c
# does both. ONE more line in upstream's button_hint_bar_add() hands it each hint, once the
# hint has its words. Losing it compiles, and a click on a hint does nothing again.
need "upstream's hints are handed to ours" \
     src/app/ui/common/button_hint.c "pad_hint_item_made(item, button);"
in_order "... once each has its words" \
     src/app/ui/common/button_hint.c "lv_obj_t *button_hint_bar_add" \
     "lv_label_set_text(text, label);" "pad_hint_item_made(item, button);"
need "a hint is a pointer's alone: no focus group, and a click takes no focus" \
     src/app/ui/common/pad_hint.c "lv_obj_clear_flag(item, LV_OBJ_FLAG_CLICK_FOCUSABLE"
need "a hint's click presses its key, marked as the pointer's" \
     src/app/ui/common/pad_hint.c "key.key.windowID = PAD_HINT_WINDOW_ID;"
need "... which the keyboard grab passes on untouched" \
     src/app/input/bridge_keyboard.c "if (event->windowID == PAD_HINT_WINDOW_ID) {"
need_count "the keyboard grab's shortcut and its keys, and a keyboard used with no stream, make the caps a keyboard's" \
     src/app/input/bridge_keyboard.c "pad_hint_keyboard_used();" 3
# A cap that changes its look draws its whole card again: anything of ours drawn with the
# card beside the cap moves with its width (the lab's picture showed an old one left behind).
need "a cap that changes its look draws its whole card again" \
     src/app/ui/common/pad_hint.c "lv_obj_invalidate(lv_obj_get_parent(hint->cap));"
# LB and RB have a white outline in every look (rhoquinn8217, 2026-12-16: "the L1 and R1
# key on the button fades into the brightened button color"). Upstream's pill draws
# itself since its v1.6.0, so ours is drawn over it once it is drawn.
need "upstream's LB and RB pill has its white outline, drawn over it" \
     src/app/ui/common/pad_hint.c "lv_obj_add_event_cb(cap, cap_outline, LV_EVENT_DRAW_POST, hint);"

# --- The wheel scrolls the list under the pointer (rhoquinn8217, 2026-12-16) ---
# "scrolling doesn't work on the settings window when it is opened above the stream."
# src/app/ui/common/wheel_scroll.c scrolls the list under the pointer: ONE line of ours in
# upstream's wheel driver, after its game grid and before its focused list (and its
# include). Losing it compiles, and the wheel scrolls only the focused row's list again.
in_order "the wheel scrolls the list under the pointer, after upstream's game grid" \
     src/app/lvgl/input/lv_sdl_drv_wheel_input.c "static void sdl_input_read" \
     "wheel_handle_gridview(input, &e.wheel)" "wheel_scroll_under_pointer(input->pointer.indev, e.wheel.y)"
in_order "... and before upstream's focused list" \
     src/app/lvgl/input/lv_sdl_drv_wheel_input.c "static void sdl_input_read" \
     "wheel_scroll_under_pointer(input->pointer.indev, e.wheel.y)" "wheel_handle_scrollable(input, &e.wheel)"
need "the wheel's file is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/common/wheel_scroll.c"

# --- An Xbox pad's four colours in this fork's lists are upstream's (rhoquinn8217, 2026-12-14) ---
# The lists at a locked Windows, at a prompt and in Desktop Mode draw a face button in
# its own colour: a PlayStation pad's in ours, an Xbox pad's in the four of upstream's
# button caps. Upstream's table keeps them to itself, so src/app/ui/common/pad_marks.c
# holds a copy. ⓘ These four read UPSTREAM'S file: one that fails after a merge means
# upstream changed that colour, and the copy in pad_marks.c is changed to match.
need "upstream's A is the green the lists copy" \
     src/app/ui/common/button_hint.c '{"A", 0x5DC21E}'
need "upstream's B is the red the lists copy" \
     src/app/ui/common/button_hint.c '{"B", 0xE8403A}'
need "upstream's X is the blue the lists copy" \
     src/app/ui/common/button_hint.c '{"X", 0x3A8BF0}'
need "upstream's Y is the yellow the lists copy" \
     src/app/ui/common/button_hint.c '{"Y", 0xF2C318}'
need "... and the lists' copy of A is the same" \
     src/app/ui/common/pad_marks.c "^#define COLOR_A 0x5DC21E"
need "... and of B" \
     src/app/ui/common/pad_marks.c "^#define COLOR_B 0xE8403A"
need "... and of X" \
     src/app/ui/common/pad_marks.c "^#define COLOR_X 0x3A8BF0"
need "... and of Y" \
     src/app/ui/common/pad_marks.c "^#define COLOR_Y 0xF2C318"
need "the lists draw a mark upstream has no cap for in the lists' own colour" \
     src/app/ui/streaming/lock_numpad.c "pad_mark_color(mark, look, NUMPAD_MARK)"
# ⓘ Upstream's caps took a PlayStation pad's four from the same place from 2026-12-13 until
# 2026-12-19, when its own PlayStation symbols replaced them ("Controller layout", Auto).
# ⓘ And from 2026-12-19 the lists' face buttons are upstream's own caps too ("Lets ues
# gui's symbols during testing and we will see if its feels better"; ui/common/pad_hint.h,
# pad_hint_pad_cap): the copies above are kept for this fork's shapes, should it go back.
need "the lists draw a face button as upstream's cap" \
     src/app/ui/streaming/lock_numpad.c "return pad_hint_pad_cap(parent, face, height);"
need "... and so does the add-a-computer numpad's legend" \
     src/app/ui/launcher/add_server_box.c "pad_hint_pad_cap(item, button, 0);"
# ⓘ The first and the last read UPSTREAM'S file. A list's caps and this fork's own marks
# beside them are of one set because both ask upstream's family(): upstream as each face cap
# is drawn, ours through button_hint_family(). And the caps over a running game are drawn
# again when that set changes, which upstream does only in its menus (pad_hint.c, hints_tick).
in_order "... which upstream draws in the set of the moment, asking as each is drawn" \
     src/app/ui/common/button_hint.c "static void cap_draw(lv_event_t *e) {" \
     "if (button <= UI_BUTTON_Y) {" "controller_family_t layout = family();"
need "... this fork's marks beside them asking the same" \
     src/app/ui/common/pad_hint.c "return button_hint_family() == CONTROLLER_FAMILY_PLAYSTATION ? PAD_FAMILY_PLAYSTATION : PAD_FAMILY_XBOX;"
need "... the caps over a running game drawn again when the set changes" \
     src/app/ui/common/pad_hint.c "const int set = ((int) button_hint_family() << 1) | (button_hint_labels_crossed() ? 1 : 0);"
need "... as upstream lets ours ask" \
     src/app/ui/common/button_hint.c "^controller_family_t button_hint_family(void) {"

# --- A focused button's ring stays violet (rhoquinn8217, 2026-12-14) ---
# Upstream v1.4.0 gave a focused button the ring of its focus colour, which is blue.
# This fork's theme is violet (ML_COLOR_PRIMARY in the colours header), and a button's
# ring was violet up to v1.4.0: ONE word of ours in upstream's theme. It arrives with no
# conflict. Losing it compiles, and every focused button's ring is blue.
need "the theme's violet" \
     src/app/lvgl/theme/lv_theme_moonlight_colors.h "#define ML_COLOR_PRIMARY  *0x8B5CF6"
need "a focused button's ring is the theme's violet" \
     src/app/lvgl/theme/lv_theme_moonlight.c "lv_obj_set_style_outline_color(obj, ml_color_hex(ML_COLOR_PRIMARY), LV_STATE_FOCUS_KEY);"

# --- The settings file keeps its name (rhoquinn8217, 2026-12-15) ---
# Since its v1.3.2 upstream names the settings file aurora.ini, and a build's first
# start moves moonlight.ini to it: a build from before the merge, put on a TV after a
# merged one, then finds no settings and starts on defaults. Here the two names change
# places, TWO lines of ours side by side in upstream's header. They arrive with no
# conflict. Taking upstream's back compiles, and every TV's settings move to aurora.ini
# at its next start.
need "the settings file keeps its name" \
     src/app/app_settings.h '^#define CONF_NAME_SETTINGS "moonlight.ini"'
need "... and upstream's name is the one taken in, once" \
     src/app/app_settings.h '^#define CONF_NAME_LEGACY_SETTINGS "aurora.ini"'
# ⓘ Which rests on three lines of upstream's: the file is read from the first name, and
# its move goes from the second name to that path. Were any written with a name itself,
# changing the two round would no longer turn the move round.
need "upstream reads the settings from the first name" \
     src/app/app_settings.c "config->ini_path = path_join(conf_dir, CONF_NAME_SETTINGS);"
need "... and its move takes the file of the second name" \
     src/app/app_settings.c "path_join(config->conf_dir, CONF_NAME_LEGACY_SETTINGS);"
need "... to the path the settings are read from" \
     src/app/app_settings.c "if (rename(legacy_path, config->ini_path) == 0) {"

# --- The stream menu's width, and this fork's page of it (rhoquinn8217, 2026-12-14) ---
# "Change the USB Bridge Overlay panel to use or look like gui's side panel. Push out
# gui's overlay panel to match the USB Bridge overlays panel width." ONE number of ours
# in upstream's view: its menu is 38% of the screen wide, where upstream has 30. It
# arrives with no conflict. Taking upstream's back compiles: the menu and the USB
# Bridge page are 30% wide again, and a device's name on that page is cut short.
need "the menu is as wide as the USB Bridge panel was" \
     src/app/ui/streaming/streaming.view.c "lv_coord_t width = hor \* 38 / 100;"
need "the USB Bridge panel is a page of the menu" \
     src/app/ui/streaming/ctm_panel.c "lv_obj_t \*page = menu_page_create(panel);"
need "... with the menu aside while it is up" \
     src/app/ui/streaming/ctm_panel.c "ctm_menu_aside(true);"
need "... and back as it closes" \
     src/app/ui/streaming/ctm_panel.c "ctm_menu_aside(false);"
need "the page's frame is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/common/menu_page.c"
# ⓘ The Bluetooth Devices panel is a page too (rhoquinn8217, 2026-12-15: "same look"),
# wider than the menu by what a DualSense Edge's name needs beside its Forget ("Stretch
# it so at least the Dual Sense Edge's name fits"), with the menu aside under it as under
# the USB Bridge page. All three lines are in a file of ours; they are here because they
# rest on the same dock of upstream's.
need "the Bluetooth Devices panel is a page of the menu, as wide as a name needs" \
     src/app/ui/common/bt_panel.c "lv_obj_t \*page = menu_page_create_wide(s_win, btp_row_room(s_win));"
need "... with the menu aside while it is up" \
     src/app/ui/common/bt_panel.c "bridge_overlay_menu_aside(true);"
need "... and back as it closes" \
     src/app/ui/common/bt_panel.c "bridge_overlay_menu_aside(false);"
# ⓘ Desktop Mode's list kept off the wider menu here from 2026-12-15 until 2026-12-18,
# when it left the menu ("Desktop Mode's list over the stream", below).
# ⓘ Which rests on upstream showing its menu at every opening: ours hides the menu's
# dock under its page, and puts it back only as the page closes.
in_order "upstream shows its menu's dock at every opening" \
     src/app/ui/streaming/streaming.controller.c "bool show_overlay(" \
     "overlay_showing = true;" "lv_obj_clear_flag(controller->dock, LV_OBJ_FLAG_HIDDEN);"
# ⓘ The page is in the look of upstream's menu, copied into
# src/app/ui/common/menu_page.c because upstream's dock, page, ring, pill and hint
# functions are its view's own. Each line below is upstream's, as ours copies it. One
# LOST means upstream restyled its menu: change ours to match (menu_page.c, and the
# colours in menu_page.h), then the line here.
need "upstream's menu is as wide as its width function says, and as high as the screen" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_size(dock, streaming_dock_width(), LV_PCT(100));"
need "... at the right edge" \
     src/app/ui/streaming/streaming.view.c "lv_obj_align(dock, LV_ALIGN_RIGHT_MID, 0, 0);"
need "... in this colour" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_bg_color(dock, lv_color_hex(0x0E1116), 0);"
need "... a tenth see-through" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_bg_opa(dock, LV_OPA_90, 0);"
need "... with an edge this wide" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_border_width(dock, LV_DPX(1), 0);"
need "... in this colour" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_border_color(dock, lv_color_hex(0x2A2E37), 0);"
need "upstream's page starts this far in" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_pad_hor(page, LV_DPX(18), 0);"
need "... this far down" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_pad_top(page, LV_DPX(22), 0);"
need "... ends this far up" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_pad_bottom(page, LV_DPX(14), 0);"
need "... with this much between its rows" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_pad_gap(page, LV_DPX(8), 0);"
need "upstream's caption is this grey" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_text_color(caption, lv_color_hex(0x9CA3AF), 0);"
need "upstream's focus ring is this wide" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_border_width(btn, LV_DPX(3), 0);"
need "... and what has it grows by this much across" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_transform_width(btn, LV_DPX(2), LV_STATE_FOCUS_KEY);"
need "... and down" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_transform_height(btn, LV_DPX(2), LV_STATE_FOCUS_KEY);"
need "upstream's pill is this high" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_height(btn, LV_DPX(48));"
need "... round at its ends" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);"
need "... with a white ring" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_border_color(btn, lv_color_white(), 0);"
need "... this far from the pill beside it" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_pad_gap(session_row, LV_DPX(10), 0);"
need "... and its Quit game is this red" \
     src/app/ui/streaming/streaming.view.c "lv_color_hex(0xB3261E));"
need "a row of upstream's Shortcuts list has these corners, as a device's row has" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_radius(btn, LV_DPX(10), 0);"
need "upstream's button hints wrap" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW_WRAP);"
need "... this far apart" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_pad_row(bar, LV_DPX(6), 0);"
need "... this far under what is above them" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_pad_top(bar, LV_DPX(6), 0);"

# --- the touchpad follows Virtual Mouse (rhoquinn8217, 2026-10-20) ---
# While Virtual Mouse lends the touchpad, two fingers pressed are the bridge
# gesture, not upstream's right click (input/bridge_override.h). Losing either
# line compiles, and every bridge presses the host's right button.
in_order "two fingers pressed are the bridge gesture while Virtual Mouse lends the touchpad" \
     src/app/stream/input/session_gamepad.c "void stream_input_handle_cbutton" \
     "bridge_override_two_finger_press_is_gesture(input)" "if (two_finger_press || touchpad_lower_right_press(state))"
in_order "... and that press's release sends nothing either" \
     src/app/stream/input/session_gamepad.c "void stream_input_handle_cbutton" \
     "if (state->physical_mouse_button < 0)" "mouse_button = state->physical_mouse_button > 0"
in_order "Virtual Mouse takes a bridged pad's touchpad as the mouse, as it takes its sticks" \
     src/app/stream/input/session_gamepad.c "void stream_input_handle_ctouchpad" \
     "!bridge_override_vmouse_lends_touchpad(input)" "if (input->touchpad_mode == TOUCHPAD_MODE_NATIVE) {"
in_order "with the TV cursor on, the touchpad moves it and tells the host the point" \
     src/app/stream/input/session_gamepad.c "void stream_input_handle_ctouchpad" \
     "if (touchpad_pointer_stream_move(input, finger_dx, finger_dy * touchpad_aspect(gamepad)))" "LiSendMouseMoveEvent(dx, dy);"
in_order "what a pad holds is noted before it is announced again" \
     src/app/stream/input/session_input.c "void stream_input_restore_gamepad" \
     "bridge_switch_hold_begin(input, gamepad);" "stream_input_send_gamepad_arrive(input, gamepad)"

# --- the wheel in the overlay (rhoquinn8217, 2026-10-11) --------------------
# ⓘ Upstream's file: the encoder fallback moved the focus against the wheel.
# Taking upstream's line back compiles, and the wheel runs backwards again in
# the streaming overlay.
need "the overlay's focus moves the way the wheel turns" \
     src/app/lvgl/input/lv_sdl_drv_wheel_input.c "data->enc_diff = (e.wheel.y > 0) ? -1 : 1;"

# --- the TV's cursor in the stream (rhoquinn8217, 2026-10-11) ---------------
# ⓘ Upstream's file: the stream hid the TV's cursor below webOS 9. Taking
# upstream's function back compiles, and the C1 hides it again.
need "the TV's cursor stays beside the host's in an absolute-mouse stream" \
     src/app/input/app_input.c "if (grab && app_configuration->absmouse && !app_configuration->hardware_mouse) {"
# ⓘ Upstream v1.4.0 put a webOS 6 rule at the top of that function: absolute
# input, with the cursor hidden for as long as the stream holds the mouse. Taking
# it compiles, and a C1's stream loses the TV's cursor and the relative mouse
# its off switch gives (rhoquinn8217, 2026-12-13; ctmbridge/NOTES.md, "The TV's
# cursor on webOS 6").
absent_in_function "upstream's webOS 6 rule does not hide the TV's cursor" \
     src/app/input/app_input.c "static void apply_mouse_grab(" "version.major == 6"

# --- the TV cursor's shortcuts and align bar (rhoquinn8217, 2026-10-11) -----
# ⓘ Lines of ours in upstream's files. Taking upstream's back compiles, and:
# root.c's, the bar that aligns the TV cursor no longer takes the keys, so the
# arrows go to the PC and the bar never sees one; session_keyboard.c's,
# Ctrl+Alt+Shift+M, Ctrl+Alt+Shift+A and Ctrl+Alt+Shift+C do nothing again on
# a keyboard webOS hands to the app (one the TV holds is
# input/bridge_keyboard.c's, a bridged one the bridge core's).
need "the bar that aligns the TV cursor takes the input as the overlay does" \
     src/app/ui/root.c "|| cursor_align_shown();"
need "Ctrl+Alt+Shift+M switches the TV cursor on a keyboard webOS hands over" \
     src/app/stream/input/session_keyboard.c "tv_cursor_toggle_mode();"
need "Ctrl+Alt+Shift+A is one of the stream's shortcuts" \
     src/app/stream/input/session_keyboard.c "{KeyComboAlignCursor,        SDLK_a, SDL_SCANCODE_A, true},"
in_order "Ctrl+Alt+Shift+A opens the align bar" \
     src/app/stream/input/session_keyboard.c "void performPendingSpecialKeyCombo" \
     "case KeyComboAlignCursor:" "cursor_align_request();"
in_order "Ctrl+Alt+Shift+C, upstream's show-the-mouse, switches the sharp and regular TV cursors" \
     src/app/stream/input/session_keyboard.c "void performPendingSpecialKeyCombo" \
     "case KeyComboToggleCursorHide:" "tv_cursor_toggle_look();"

# --- Stream actions: Vibepollo's control tiles in a menu (rhoquinn8217, 2026-10-17)
# ⓘ Lines of ours in upstream's launcher. Taking upstream's back compiles, and:
# apps.controller.c's, Resume, Terminate, Remote Input, Remote Monitor and a
# second copy of the running app are tiles in the grid again; launcher.view.c's,
# the "Stream actions" button is gone from the top bar (src/app/ui/launcher/
# stream_actions.c).
in_order "the host's controls leave each list before the grid shows it" \
     src/app/ui/launcher/apps.controller.c "static void appload_loaded" \
     "stream_actions_take(&fragment->uuid, apps);" "lv_gridview_set_data_advanced(fragment->applist,"
in_order "the running app's badge shows on every TV, not only the one that started it" \
     src/app/ui/launcher/apps.controller.c "static void appitem_bind" \
     "stream_actions_running_id(&controller->uuid, pcmanager_server_current_app(" "lv_obj_clear_flag(holder->play_indicator, LV_OBJ_FLAG_HIDDEN);"
in_order "... and on this TV's Remote Monitor or Remote Input tile (2026-10-20)" \
     src/app/ui/launcher/apps.controller.c "static void appitem_bind" \
     "if (stream_actions_tile_badged(&controller->uuid, current_id, app->base.id, holder->play_indicator)) {" "lv_obj_clear_flag(holder->play_indicator, LV_OBJ_FLAG_HIDDEN);"
in_order "a tile pressed while another app runs asks first" \
     src/app/ui/launcher/apps.controller.c "static void item_click_cb" \
     "if (stream_actions_tile_pressed(&controller->uuid, controller->apploader_apps, holder->app_id)) { return; }" \
     "int current_app = pcmanager_server_current_app(pcmanager, &controller->uuid);"
in_order "the Stream actions button sits right after the host button" \
     src/app/ui/launcher/launcher.view.c "lv_obj_t *launcher_win_create" \
     "lv_label_set_text_static(srv_chevron, MAT_SYMBOL_ARROW_DROP_DOWN);" "stream_actions_button(controller, topbar);"
# ⓘ Taking upstream's back compiles, and the controller button that opens the
# Bluetooth controllers panel is gone from the top bar (ui/common/bt_panel.h,
# 2026-10-29). The overlay's Bluetooth button is in bridge_overlay.c, ours.
in_order "the Bluetooth controllers button sits right after Stream actions" \
     src/app/ui/launcher/launcher.view.c "lv_obj_t *launcher_win_create" \
     "stream_actions_button(controller, topbar);" "bt_panel_topbar_button(controller, topbar);"

# --- the server window gives the controls back (rhoquinn8217, 2026-10-17) ---
# ⓘ A fix of ours inside upstream's server.popup.c. Taking upstream's back
# compiles, and: closing "Select server" with Esc, Back, Circle or Close leaves
# the pad, the keyboard and the remote dead until a mouse click.
in_order "closing the server window without a pick hands focus back to the top bar" \
     src/app/ui/launcher/server.popup.c "static void server_popup_deleted" \
     "app_input_remove_modal_group(" "launcher_restore_nav_focus(popup->launcher);"
# ⛔ Without the second half, a window opened from it (the PIN window, a host's
# menu) crashes the app when it closes: the input's own group is left freed.
in_order "... and so does closing it under a window it opened (2026-10-22)" \
     src/app/ui/launcher/server.popup.c "static void server_popup_deleted" \
     "|| input->app_group == popup->group) {" "launcher_restore_nav_focus(popup->launcher);"

# --- Select server: Down and closing with Close focused (rhoquinn8217, 2026-12-21) ---
# ⓘ Two fixes of ours inside upstream's server.popup.c; both bugs are in
# upstream's v1.6.0. Taking upstream's back compiles, and: Down from the first
# row jumps to Close, so with more than four servers the second row is out of
# reach by Down; and closing the window with Close focused crashes the app on
# the B4 (Close reads labels lv_msgbox_create_i18n has already freed).
need "Down in Select server is decided before the grid moves" \
     src/app/ui/launcher/server.popup.c "server_popup_grid_down_cb, LV_EVENT_KEY | LV_EVENT_PREPROCESS, popup);"
need "Select server's group goes while its window is still whole" \
     src/app/ui/launcher/server.popup.c "server_popup_deleted, LV_EVENT_DELETE | LV_EVENT_PREPROCESS, popup);"

# --- the running badge (rhoquinn8217, 2026-10-20) ---
# ⓘ A line of ours in upstream's launcher. Taking upstream's back compiles, and
# the running app's badge is the large purple circle in the middle of the tile
# again. (The server cards that stood here, each computer's Desktop picture in
# "Select server", were dropped at the upstream merge for upstream's own cards,
# at rhoquinn8217's word, 2026-10-26: "I like gui's so lets use his".)
in_order "the running badge is a ringed circle in the tile's top-left corner" \
     src/app/ui/launcher/appitem.view.c "lv_obj_t *appitem_view" \
     "lv_obj_center(play_indicator);" "stream_actions_badge_style(play_indicator, controller->col_width);"

# --- the touchpad as the TV's mouse (rhoquinn8217, 2026-10-20) ---
# ⓘ Lines of ours in upstream's root.c. Taking upstream's back compiles, and:
# no pad's touchpad moves a pointer in Aurora's screens or the overlay, or, the
# second one lost, the pointer outlives the display it was made for
# (src/app/input/touchpad_pointer.c).
in_order "the touchpad's pointer comes with the interface's display" \
     src/app/ui/root.c "void app_ui_open" \
     "app_ui_input_init(&ui->input, ui);" "touchpad_pointer_ui_opened(ui->app);"
in_order "the touchpad's pointer goes before the interface's display" \
     src/app/ui/root.c "void app_ui_close" \
     "touchpad_pointer_ui_closing();" "app_ui_input_deinit(&ui->input);"

# --- a click of DS5-USBIP's where the TV cursor is now (rhoquinn8217, 2026-12-22) ---
# ⓘ A line of ours in upstream's session_mouse.c. Taking upstream's back compiles, and
# a click while the cursor moves takes the PC's pointer back behind it while the button
# is held (src/app/input/touchpad_pointer.h).
need "a warp's report from before a click's point is not sent behind it" \
     src/app/stream/input/session_mouse.c "touchpad_pointer_echo_overtaken(event->x, event->y)"

# --- the stats' pin by keys (rhoquinn8217, 2026-10-20) ---
# ⓘ No line of ours since upstream v1.3.3: its own overlay_key_cb takes Up from
# the row to the pin and Down back (f1f93da6, a port of moonlight-tv#616), with
# a compact button beside it. Ours (bridge_overlay.c's stats_pin_overlay_key)
# was taken out at that merge, the two being unable to share the pin.

# --- clicking outside a window closes it (rhoquinn8217, 2026-10-20) ---
# ⓘ Lines of ours in three of upstream's windows. Taking upstream's back
# compiles, and that window then stays open when the screen around it is
# clicked (src/app/ui/common/click_away.c).
in_order "clicking outside Select server closes it" \
     src/app/ui/launcher/server.popup.c "void server_popup_open" \
     "lv_msgbox_create_i18n(NULL, locstr(\"Select server\")" "click_away_closes(msgbox);"
in_order "clicking outside the add-a-computer window closes it" \
     src/app/ui/launcher/launcher.controller.c "static void open_manual_add" \
     "lv_fragment_create_obj(fragment, NULL);" "click_away_closes(msgbox);"
in_order "clicking outside Help closes it" \
     src/app/ui/help/help.dialog.c "lv_obj_t *help_dialog_create" \
     "lv_msgbox_create(NULL, locstr(\"Help\")" "click_away_closes(msgbox);"

# --- the Settings windows, taller (rhoquinn8217, 2026-10-22) ---
# ⓘ A line of ours in each of two functions of upstream's. Taking upstream's
# back compiles, and that window is upstream's again: centred and shorter
# (src/app/ui/settings/settings_card.c). Each must come AFTER upstream's
# centring, which would otherwise move it back.
in_order "the gear's Settings window reaches from under the top bar" \
     src/app/ui/settings/settings.controller.c "lv_obj_t *settings_launcher_embedded_create" \
     "lv_obj_center(panel);" "settings_window_under_topbar(panel);"
in_order "a Settings section opens in a card from under the top bar" \
     src/app/ui/settings/settings.controller.c "static void settings_show_pane_popup" \
     "lv_obj_center(mbox);" "settings_card_under_topbar(mbox);"

# --- a keyboard types into the add-a-computer box (rhoquinn8217, 2026-10-22) ---
# ⓘ A line of ours in each of two upstream files. Taking upstream's back
# compiles, and a keyboard's keys reach the box only while it has focus, with
# webOS's on-screen keyboard over the screen (src/app/ui/common/type_into_box.c).
in_order "the add-a-computer box takes a keyboard's keys" \
     src/app/ui/launcher/add.dialog.c "static lv_obj_t *create_dialog" \
     "controller->input = ip_input;" "type_into_box(dialog, ip_input, btns, 1);"
in_order "... which the interface's key reader hands it first" \
     src/app/lvgl/input/lv_drv_sdl_key.c "static bool read_keyboard" \
     "bool pressed = event->type == SDL_KEYDOWN;" "if (type_into_box_key(event)) {"

# --- Cancel while pairing and while connecting (rhoquinn8217, 2026-10-22) ---
# ⓘ Lines of ours in upstream's pairing window, pairing worker, streaming screen,
# session worker and libgamestream. Taking upstream's back compiles, and:
# pair.dialog.c's, the PIN window has no button again and nothing closes it
# (or its late answer touches a window already freed); pairing.c's or
# libgamestream's, a Cancel leaves the request waiting for a PIN for ever;
# streaming.controller.c's, "Connecting..." has no Cancel; session_worker.c's,
# a Cancel waits for the launch, or shows "Failed to start streaming"
# (src/app/backend/pcmanager/pair_cancel.c, src/app/stream/connect_cancel.c).
in_order "the PIN window shows Cancel while it waits, and its answer comes by token" \
     src/app/ui/launcher/pair.dialog.c "static lv_obj_t *pair_dialog(lv_fragment_t *self, lv_obj_t *parent) {" \
     "static const char *btn_texts[] = {translatable(\"Cancel\"), \"\"};" "pair_result_cb, pair_cancel_begin(controller))) {"
absent_in_function "... and does not hide its button while it waits" \
     src/app/ui/launcher/pair.dialog.c "static lv_obj_t *pair_dialog(lv_fragment_t *self, lv_obj_t *parent) {" \
     "lv_obj_add_flag(controller->btns, LV_OBJ_FLAG_HIDDEN);"
in_order "a cancelled pairing's late answer finds nothing" \
     src/app/ui/launcher/pair.dialog.c "static void pair_result_cb(int result, const char *error, const uuidstr_t *uuid, void *userdata) {" \
     "pair_dialog_controller_t *controller = pair_cancel_answer(userdata);" "if (controller == NULL) {"
need "a pairing still waiting is cancelled with its window" \
     src/app/ui/launcher/pair.dialog.c "pair_cancel_end(self);"
in_order "the pairing worker's request can be cut short" \
     src/app/backend/pcmanager/worker/pairing.c "int worker_pairing(worker_context_t *context) {" \
     "pair_cancel_watch(client, context->userdata);" "pair_cancel_unwatch(client);"
need "libgamestream's requests can be cut short" \
     core/libgamestream/src/http.c "CURLOPT_XFERINFOFUNCTION, xferinfo_fn"
need "... from the app (gs_abort)" \
     core/libgamestream/src/client.c "void gs_abort(GS_CLIENT hnd) {"
in_order "Connecting... has a Cancel" \
     src/app/ui/streaming/streaming.controller.c "static bool on_event(lv_fragment_t *self, int code, void *userdata) {" \
     "lv_obj_set_height(controller->progress, LV_DPX(100));" "connecting_cancel_button(controller->progress, controller->global);"
in_order "the session's launch request can be cut short" \
     src/app/stream/session_worker.c "int session_worker(session_t *session) {" \
     "GS_CLIENT client = app_gs_client_new(app);" "connect_cancel_watch(client);"
in_order "... and a cancelled start ends with no error shown" \
     src/app/stream/session_worker.c "int session_worker(session_t *session) {" \
     "connect_cancel_done(session, client);" "gs_destroy(client);"

# --- One HTTPS request at a time to each host (2026-10-22) ---
# ⓘ libgamestream's http.c sends every request through our host_gate.c. Taking
# upstream's back compiles, and the TV again overlaps its own HTTPS requests,
# which Vibepollo 2.0 answers as if the TV were not paired: the launcher shows a
# paired PC as "Not paired" with a Pair button, or one "Permission denied" app
# (core/libgamestream/src/host_gate.c).
need "an HTTPS request waits for the host's previous one, and a spoiled answer is asked again" \
     core/libgamestream/src/http.c "} while (host_gate_ask_again(url, ret, data, attempt++, &http->aborted));"
need "... and a JSON post waits too" \
     core/libgamestream/src/http.c "int ret = post_json_once(http, url, payload, data);"
need "libgamestream builds the gate" \
     core/libgamestream/src/CMakeLists.txt "host_gate.c"

# --- The launch does not ask for continuous audio (2026-11-02) ---
# ⓘ Vibepollo 2.0.3 and 2.0.4 honour the request by placing each captured packet
# at its timestamp, and every stream's sound comes out scratchy (Vibepollo issue
# #703). Upstream's line, back from a merge, still compiles.
absent "the launch does NOT ask for continuous audio" \
     core/libgamestream/src/client.c '"continuousAudio"'

# --- The add-a-computer box opens filled in, with a clear button; the stream's
# keyboard has a Move tab (rhoquinn8217, 2026-10-23 and 2026-11-06) ---
# ⓘ A line of ours in each of two upstream files. Taking upstream's back
# compiles, and the box opens empty with nothing to empty it in one click, or
# the keyboard has nothing a pointer can move it with
# (src/app/ui/launcher/add_server_box.c, src/app/ui/streaming/keyboard_tabs.c).
# ⓘ Its Close tab went with upstream's keyboard of v1.6.0, which has a Close key of its
# own at the right end of its top row.
in_order "the add-a-computer box opens with the TV's own network, and a clear button" \
     src/app/ui/launcher/add.dialog.c "static lv_obj_t *create_dialog" \
     "type_into_box(dialog, ip_input, btns, 1);" "add_server_box(ip_input, btns, 1);"
in_order "the stream's keyboard has its Move tab, made once the keyboard is" \
     src/app/ui/streaming/soft_keyboard.c "lv_obj_t *soft_keyboard_create(lv_obj_t *parent, session_t *session," \
     "keyboard_place_attach(panel);" "keyboard_tabs_create(cont, panel);"
need "a click on one of the keyboard's own hints acts through the keyboard, not as a key to the PC" \
     src/app/ui/common/pad_hint.c "if (keyboard_tabs_hint_clicked(lv_event_get_current_target(event), (ui_button_t) button)) {"
need "... its Circle closing it as upstream closes it" \
     src/app/ui/streaming/keyboard_tabs.c "soft_keyboard_request_close();"
need "the box's filling is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/launcher/add_server_box.c"
need "the tabs are built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/streaming/keyboard_tabs.c"

# --- A controller types into the add-a-computer box: a number pad, and
# aurora-tv's own keyboard for a name (rhoquinn8217, 2026-11-06) ---
# ⓘ The keyboard is the stream's, opened with no stream, and what a key would
# send to a host goes into the box (src/app/ui/common/keyboard_text.c). ONE line of
# ours in upstream's keyboard since its v1.6.0, where every key it sends passes one
# function, and one in its key driver. Taking upstream's back compiles: then a key
# sends nothing anywhere, and a controller's buttons do nothing on the keyboard.
in_order "the keyboard's keys go into a box while it types into one, before upstream asks for a stream" \
     src/app/ui/streaming/soft_keyboard.c "static void kbd_send(soft_kbd_t *kbd, uint16_t vk, bool down, char held, uint8_t flags) {" \
     "if (keyboard_text_send((short) vk, down, (held & MODIFIER_SHIFT) != 0, kbd->caps)) { return; }" "if (kbd->input == NULL) {"
# ⓘ These three read UPSTREAM'S file: what its keyboard does with no stream behind it,
# which typing into a box relies on. One that fails after a merge means upstream's
# keyboard asks for a stream somewhere new: read it before the box's keyboard is trusted.
need "upstream's keyboard sends nothing with no stream, and does not fall over" \
     src/app/ui/streaming/soft_keyboard.c "    if (kbd->input == NULL) {"
need "... closes without touching one" \
     src/app/ui/streaming/soft_keyboard.c "    if (kbd->input != NULL) {"
need "... and its controller shortcuts ask only for the keyboard" \
     src/app/ui/streaming/soft_keyboard.c "    if (!kbd || !kbd->board) {"
need "... and a controller's buttons reach it" \
     src/app/lvgl/input/lv_drv_sdl_key.c "if (!keyboard_text_button(&e)) {"
need "the box's keyboard closes by upstream's own Close key, Back and Circle" \
     src/app/ui/common/keyboard_text.c "soft_keyboard_create(lv_layer_top(), NULL, keyboard_asks_to_close, NULL);"
need "... and is not deleted a second time from inside its own deletion" \
     src/app/ui/common/keyboard_text.c "if (!keyboard->being_deleted) {"
need "the keyboard that types into a box is built" \
     src/app/ctmbridge/app_sources.cmake "src/app/ui/common/keyboard_text.c"

# --- One key at a time, the newer one winning (rhoquinn8217, 2026-11-07) ---
# ⓘ With Cross still held on a key, the d-pad did not move: LVGL's keypad reads
# a second key as the first still held. Lines of ours in an upstream file;
# taking upstream's back compiles, and the d-pad waits for Cross again.
need "a key pressed while another is held lets the held one go first" \
     src/app/lvgl/input/lv_drv_sdl_key.c "if (key_handover(input, state, data)) {"
need "... and goes in on the next read" \
     src/app/lvgl/input/lv_drv_sdl_key.c "if (handover_pending) {"

# --- The Stats card's three states (rhoquinn8217, 2026-12-16) ---
# "It shouldn't be a toggle. It should cycle through 3 states, off, compact stats and full
# stats." A line of ours in upstream's controller, in place of its toggle of the pin: a
# click on the card (R1 and End click it) goes off, compact, full in turn
# (src/app/ui/streaming/bridge_overlay.c, bridge_overlay_stats_cycle). The card's title
# says the state after its own word (2026-12-17: "Use, off, compact and full instead of
# the 3 symbols"), in upstream's label; that evening in brackets and in colour ("Give
# "off" a gray color. Give "compact" and "full" appropriate colors green and blue."), by
# the label's recolour marks. Taking upstream's line back compiles, and the card pins
# and unpins again.
# ⓘ A FOURTH STATE since upstream's 1.7.0, whose "Statistics style" has a third style, a
# small pill: off, micro, compact, full, off, and "(micro)" in amber. The order is one
# switch in a file of ours.
in_order "the Stats card goes off, micro, compact, full in turn" \
     src/app/ui/streaming/streaming.controller.c "static void stats_card_clicked(lv_event_t *event) {" \
     "streaming_controller_t *controller = lv_event_get_user_data(event);" "bridge_overlay_stats_cycle(controller, stats_bind);"
in_order "... micro first after off" \
     src/app/ui/streaming/bridge_overlay.c "void bridge_overlay_stats_cycle(" \
     "case STATS_OFF:" "app_configuration->stats_style = STATS_STYLE_MICRO;"
need "... and the card has a word for each of the four" \
     src/app/ui/streaming/bridge_overlay.c "s_stats_words\[STATS_MICRO\] = locstr(\"micro\");"
absent_in_function "... and upstream's toggle of the pin does not come back there" \
     src/app/ui/streaming/streaming.controller.c "static void stats_card_clicked(lv_event_t *event) {" \
     "streaming_set_stats_pinned(controller, !overlay_pinned);"
need "the state's word goes after the Stats card's own, in brackets and in its colour" \
     src/app/ui/streaming/bridge_overlay.c 'snprintf(wanted, sizeof(wanted), "%s #%s (%s)#", plain, s_stats_colours\[state\], word);'
need "... by the recolour marks of upstream's label" \
     src/app/ui/streaming/bridge_overlay.c "lv_label_set_recolor(title, true);"
need "... in upstream's one label in the small type on its card" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_text_font(text, lv_theme_get_font_small(card), 0);"
# Since late that day the card is never filled ("go with A, no fill on the stats card"):
# upstream still checks it while pinned, and the colours for checked are its plain ones.
need "... and the card is never filled: its word says the state" \
     src/app/ui/streaming/bridge_overlay.c 'lv_obj_set_style_bg_color(theirs\[i\], fill ? CARD_ON : CARD_BG, LV_STATE_CHECKED);'

# --- What our cards say (rhoquinn8217, 2026-12-17, late) ---
# "the check and the purple fill seem redundant": Desktop Mode's card keeps its colour
# while on, and its check says it. "should we add ... (online)/(offline) status to the
# USB Bridge button similar to the stats button. offline being red and online being
# green?": the USB Bridge card says its server's state after its words, off the flags
# its panel reads. Both in a file of ours (src/app/ui/streaming/bridge_overlay.c).
need "Desktop Mode's card is not filled while it is on: its check says it" \
     src/app/ui/streaming/bridge_overlay.c "lv_obj_set_style_bg_color(card, CARD_BG, LV_STATE_CHECKED);"
need "the USB Bridge card says its server's state after its words, in brackets and in colour" \
     src/app/ui/streaming/bridge_overlay.c 'snprintf(wanted, sizeof(wanted), "%s #%s (%s)#", plain, s_usb_colours\[state\], s_usb_words\[state\]);'
need "... asked on the cards' timer" \
     src/app/ui/streaming/bridge_overlay.c "    usb_bridge_look();"

# --- The stats in full while the menu is open (rhoquinn8217, 2026-12-16) ---
# "I don't want the stats to show up over the menu when it's turned on. It should remain
# to the left." and "The stats to the left should never be compact in when menu opens.
# It should show the full stats". Lines of ours in two upstream files. Since its 1.7.0
# upstream's setting is "Statistics style" (Detailed, Compact, Micro) with a place of its own
# ("Statistics position", six of them): the panel is built in the style
# bridge_overlay_stats_build() gives, Detailed while the menu is open, and everything that
# spaces, styles, sizes and places it asks bridge_overlay_stats_built(), the style it stands
# in. With the menu open it is placed as upstream places an unpinned panel, clear of the
# menu, whatever the pin. And it is built again as the menu opens and as it closes. Taking
# upstream's lines back compiles: the bar or the pill shows with the menu open again, and a
# pinned panel at the right stands over the menu.
in_order "the stats are in full while the menu is open: built in the style ours gives" \
     src/app/ui/streaming/streaming.view.c "void streaming_stats_create(" \
     "const int style = bridge_overlay_stats_build();" "if (style == STATS_STYLE_MICRO) {"
need "... their marks spaced as it is built" \
     src/app/ui/streaming/streaming.view.c "bool compact = bridge_overlay_stats_built() != STATS_STYLE_DETAILED;"
need "... the switch's mark that of the style it is built in" \
     src/app/ui/streaming/streaming.view.c "bool last = bridge_overlay_stats_built() == STATS_STYLE_MICRO;"
need "... their marks styled so" \
     src/app/ui/streaming/streaming.view.c "    if (bridge_overlay_stats_built() != STATS_STYLE_DETAILED) {"
in_order "... sized and placed so" \
     src/app/ui/streaming/streaming.view.c "void streaming_stats_fit(streaming_controller_t *controller) {" \
     "const int style = bridge_overlay_stats_built();" "if (style == STATS_STYLE_COMPACT) {"
in_order "... and beside the menu while it is open, pinned or not" \
     src/app/ui/streaming/streaming.view.c "void streaming_stats_fit(streaming_controller_t *controller) {" \
     "if (streaming_overlay_shown()) { pinned = false; }" "lv_coord_t dock = pinned ? 0 : streaming_dock_width();"
in_order "... built again as the menu opens, once it counts as open" \
     src/app/ui/streaming/streaming.controller.c "bool show_overlay(streaming_controller_t *controller) {" \
     "overlay_showing = true;" "bridge_overlay_stats_reshape(controller, stats_bind);"
in_order "... and as it closes, once it counts as closed" \
     src/app/ui/streaming/streaming.controller.c "static void hide_overlay_impl(streaming_controller_t *controller) {" \
     "overlay_showing = false;" "bridge_overlay_stats_reshape(controller, stats_bind);"
# ⓘ And no other read of the setting: a new one in a merge would build, size or place
# the panel by the setting alone. Look at what it does, and ask the functions above if
# it is about the panel's shape.
absent "upstream's view reads its Statistics style only through ours" \
     src/app/ui/streaming/streaming.view.c "app_configuration->stats_style"
# ⓘ Five lines since upstream's 1.7.0: the pill's own line of numbers in its refresh (the
# pill is built only with the menu closed, where the setting is the style built), the
# style's name in its quick settings row (two lines), and its switch, which turns the
# setting over (two lines).
need_count "... and its controller only for the pill's numbers, the style's name and its turn" \
     src/app/ui/streaming/streaming.controller.c "app_configuration->stats_style" 5
# ⓘ In a file of ours: a panel that needs no building again is still placed again, so one
# pinned at the right goes back over the picture's edge as the menu closes.
in_order "... and a panel of the right style is placed again all the same" \
     src/app/ui/streaming/bridge_overlay.c "void bridge_overlay_stats_reshape(" \
     "if (s_stats_built == bridge_overlay_stats_style()) {" "streaming_stats_fit(controller);"

# --- The compact switch is white while "Compact stats" is on (rhoquinn8217, 2026-12-16) ---
# "when switch one is clicked, can you make symbol white instead of gray?" A line of ours
# in upstream's view. Taking upstream's back compiles, and the switch is grey whatever
# the setting. It rests on upstream drawing a mark of the panel white while it is on.
in_order "the stats' switch is white while the setting is a small style, the bar or the pill" \
     src/app/ui/streaming/streaming.view.c "static lv_obj_t *stats_header_buttons(" \
     "controller->stats_pin = stats_header_btn(" "bridge_overlay_stats_buttons(controller->stats_compact_btn, controller->stats_pin);"
need "... as upstream draws a mark of the panel white while it is on" \
     src/app/ui/streaming/streaming.view.c "lv_obj_set_style_text_opa(btn, LV_OPA_COVER, LV_STATE_CHECKED);"
# (rhoquinn8217, 2026-12-18) "the full button when the stats are in compact mode is a red
# button like the pin button however it shouldn't be. The pin button should be red": in
# the bar the theme gave the switch that is on a red box. And "During the stream there
# should be no purple hallows": upstream's switch focuses its new switch outside any
# input, which this LVGL rings as the keypad's focus. Both through the same line, in a
# file of ours.
need "... with no red box behind it in the bar" \
     src/app/ui/streaming/bridge_overlay.c "lv_obj_set_style_bg_opa(compact_btn, LV_OPA_TRANSP, LV_STATE_CHECKED);"
need "... and no violet ring on the switch over the stream" \
     src/app/ui/streaming/bridge_overlay.c "lv_obj_add_event_cb(compact_btn, stats_button_focused, LV_EVENT_FOCUSED, NULL);"
need "... nor on the pin" \
     src/app/ui/streaming/bridge_overlay.c "lv_obj_add_event_cb(pin, stats_button_focused, LV_EVENT_FOCUSED, NULL);"
# 2026-12-19, seen on the C1: a click on the switch with the menu open left the ring too.
need "... nor in the menu from a focus no input made, a click's" \
     src/app/ui/streaming/bridge_overlay.c "if (!streaming_overlay_shown() || lv_indev_get_act() == NULL) {"
need "... nor put back as the menu closes" \
     src/app/ui/streaming/bridge_overlay.c "if (key_focus && streaming_overlay_shown()) {"

# --- Desktop Mode's list over the stream (rhoquinn8217, 2026-12-18) ---
# "Lets not show the Desktop Mode Legend when the streaming overlay is open", "Lets move
# the Desktop Mode Key over the stream to the right side if gui now has the stats on the
# left side", and "change the "Hide" button on the Desktop Mode Legend to a pin icon like
# the full stats has", with "yes" to the pin in the sign-in and User Account Control lists
# too. In a file of ours (src/app/ui/streaming/lock_numpad.c). It rests on upstream's
# menu blocking the input while it is open, which is what takes every list down then.
need "Desktop Mode's list is not in the menu: a list shows only while nothing blocks the input" \
     src/app/ui/streaming/lock_numpad.c "const bool showing = up && !lock_keys_list_hidden();"
need "... as upstream's menu blocks the input while it is open" \
     src/app/ui/root.c "return streaming_overlay_shown() || streaming_soft_keyboard_shown()"
# ⭐ At the left since 2026-12-23 (rhoquinn8217: "Desktop Modes Legend should Default to the
# Left.  It should be on the left in Micro, and compact mode.  When Full Mode is up, the
# legend goes to the opposite side if it is opened but if stats are closed, it goes to the
# left."). Losing the first line compiles, and the list never leaves the left, under or
# beside a full panel that is there too.
need "Desktop Mode's list is at the top left, and at the top right only opposite a full stats panel on the left" \
     src/app/ui/streaming/lock_numpad.c "const bool right = mode == LOCK_KEYS_DESKTOP && panel && (stats.x1 + stats.x2) / 2 < hor \* 2 / 5;"
need "... as far from the right edge there as the lists are from the left" \
     src/app/ui/streaming/lock_numpad.c "\*x = right ? (lv_coord_t) LV_MAX(NUMPAD_MARGIN_X, hor - NUMPAD_MARGIN_X - width) : NUMPAD_MARGIN_X;"
# ⓘ Since upstream's 1.7.0 its stats have six places and a small pill, so a list moves only
# where the stats reach it: under a bar across the top, beside the full panel (as a list at
# the left always went), under the pill. All in a file of ours.
need "... and a list moves only where the stats reach it" \
     src/app/ui/streaming/lock_numpad.c "if (stats.x2 < \*x || stats.x1 >= \*x + width || stats.y2 < \*y || stats.y1 >= \*y + height) {"
need "... beside the full panel where there is room, under the pill" \
     src/app/ui/streaming/lock_numpad.c "if (fits_under && !(panel && fits_beside)) {"
need "a pin in Hide's place, in all three lists" \
     src/app/ui/streaming/lock_numpad.c "s_hide = pin_create(heading);"

# --- The Shortcuts page's back button (rhoquinn8217, 2026-12-16) ---
# "shortcuts should have a back button like the bluetooth panel". A line of ours in
# upstream's view, once its page's title is made: the title moves into a row behind this
# fork's round back button (src/app/ui/streaming/bridge_overlay.c,
# bridge_overlay_shortcuts_back). Taking upstream's line back compiles, and the page has
# no back button again. It rests on the lines of upstream's below.
in_order "the Shortcuts page has a back button before its title" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t *streaming_scene_create" \
     "lv_label_set_text(sc_title, locstr(\"Shortcuts\"));" "bridge_overlay_shortcuts_back(controller, sc_title);"
in_order "... which closes the page by upstream's own Cancel on its screen" \
     src/app/ui/streaming/streaming.controller.c "static void on_cancel_key(lv_event_t *event) {" \
     "} else if (shortcuts_page_shown(controller)) {" "shortcuts_page_close(controller);"
need "... joins the page's group as the card is clicked, before upstream opens the page" \
     src/app/ui/streaming/streaming.controller.c "lv_obj_add_event_cb(controller->shortcuts_btn, open_shortcuts, LV_EVENT_CLICKED, self);"
need "... and L1 opens the page by the same click" \
     src/app/ui/streaming/streaming.controller.c "lv_event_send(controller->shortcuts_btn, LV_EVENT_CLICKED, NULL);"

# --- Upstream's quick settings page (2026-12-18) ---
# Since its v1.6.0 the menu's Settings row opens a short page of upstream's own, built
# like its Shortcuts page. TWO lines of ours in upstream's files: the same back button
# before its title (bridge_overlay_quick_back), and no "Mouse mode" row while the menu's
# Mouse card is hidden, which Desktop Mode replaced (rhoquinn8217, 2026-11-11). Losing
# either compiles: the page has no back button, or the row turns the virtual mouse on
# and off under Desktop Mode's own use of it.
in_order "upstream's quick settings page has a back button before its title" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t *streaming_scene_create" \
     "lv_label_set_text(quick_title, locstr(\"Settings\"));" "bridge_overlay_quick_back(controller, quick_title);"
in_order "... which closes the page by upstream's own Cancel on its screen" \
     src/app/ui/streaming/streaming.controller.c "static void on_cancel_key(lv_event_t *event) {" \
     "} else if (quick_page_shown(controller)) {" "quick_page_close(controller);"
need "... joins the page's group as the Settings row is clicked, before upstream opens the page" \
     src/app/ui/streaming/streaming.controller.c "lv_obj_add_event_cb(controller->settings_btn, open_quick_settings, LV_EVENT_CLICKED, self);"
need "... and the menu's own arrows leave that page alone" \
     src/app/ui/streaming/bridge_overlay.c "is_shown(controller->page_quick)"
in_order "no Mouse mode row on it while the menu's Mouse card is hidden" \
     src/app/ui/streaming/streaming.controller.c "static void quick_rebuild(streaming_controller_t *controller, int focus_index) {" \
     "if (bridge_overlay_quick_row_hidden(controller, item == QUICK_MOUSE)) { continue; }" "streaming_shortcut_item(list, quick_title(item)"
# ⓘ These two read UPSTREAM'S code: it focuses a row by its place in the list, counted
# as its item's number, which holds with a row left out only from the first row. A
# rebuild from any other row, new in a merge, must count the row left out.
need "upstream rebuilds that page from its first row" \
     src/app/ui/streaming/streaming.controller.c "quick_rebuild(controller, 0);"
need_count "... and nowhere else" \
     src/app/ui/streaming/streaming.controller.c "quick_rebuild(" 2
in_order "... stays first in the group, which upstream empties of its rows before each filling" \
     src/app/ui/streaming/streaming.controller.c "static void shortcuts_rebuild(streaming_controller_t *controller, int focus_index) {" \
     "lv_obj_clean(list);" "shortcut_row_bind(btn, controller, (int) i, -1);"
in_order "... and Up from the first row reaches it" \
     src/app/ui/streaming/streaming.controller.c "static void shortcut_row_key(lv_event_t *e) {" \
     "case LV_KEY_UP:" "lv_group_focus_prev(group);"

# --- Upstream's rows painted grey (rhoquinn8217, 2026-12-19) ---
# ⓘ A line of ours in upstream's streaming.view.c, in place of its lv_btn_create():
# the row is made in no focus group, so it never takes and loses the focus before
# upstream gives it its colour. Taking upstream's back compiles, and a value changed
# on its quick settings page shows a darker box behind it again.
need "upstream's rows are made in no focus group" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t \*btn = bridge_overlay_row_button(list);"
absent_in_function "... and upstream's row maker makes none of its own" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t *streaming_shortcut_item(" "lv_btn_create("

# --- A key's name too long for its key (rhoquinn8217, 2026-12-19; upstream's since its 1.7.0) ---
# ⓘ Until upstream's 1.7.0 a line of ours in its soft_keyboard.c drew "Pause", "Home" and
# "NumLk" in a font three quarters of the small size, so that they did not wrap under their
# keys. 1.7.0 does the same itself, with a tiny font of its own in its font set: ours came
# out whole, line, function and theme getter. Either coming back means a merge put the old
# side in again.
absent "the keyboard's own fit of a long key name is not back: upstream draws those smaller itself" \
     src/app/ui/streaming/soft_keyboard.c "keyboard_tabs_fit_name"
absent "... nor its theme getter" \
     src/app/lvgl/theme/lv_theme_moonlight.c "lv_theme_moonlight_get_font_tiny"

# --- a Settings window's X closes as Select comes up (rhoquinn8217, 2026-12-16) ---
# ⓘ A line of ours in upstream's settings.controller.c, in place of upstream's
# close. Taking upstream's back compiles, and Select on the X of Input, Host,
# Experimental or USB Bridge closes the window as it goes down and opens it again
# as it comes up: the row behind has the focus by then.
in_order "a Settings window's X is not closed as Select goes down" \
     src/app/ui/settings/settings.controller.c "static void on_detail_key(lv_event_t *e) {" \
     "target == lv_msgbox_get_close_btn(controller->pane_mbox)) {" "/* This fork: not closed as Select goes down;"
absent_in_function "... and upstream's close call does not come back in that function" \
     src/app/ui/settings/settings.controller.c "static void on_detail_key(lv_event_t *e) {" \
     "settings_request_close_pane_popup(controller);"

# --- Upstream's PlayStation symbols, drawn even (rhoquinn8217, 2026-12-19) ---
# "the cross symbol seem too thin while the other are thicker. The circle symbol doesn't
# seem centered" / "Fix gui's so that the button look better." draw_ps_symbol() in upstream's
# button_hint.c draws the cross as thick as the other three symbols' stroke, and every
# symbol on the cap's true middle (half a pixel up and left on an even cap before, the cross
# and the triangle a whole pixel). A merge that takes upstream's side of that function or of
# fill_diagonal() brings both faults back.
need "the PlayStation cross as thick as the other symbols' stroke" \
     src/app/ui/common/button_hint.c "1000 + 707) / 1414"
need "... its bars' odd thickness split half a pixel along the bar" \
     src/app/ui/common/button_hint.c "lv_coord_t o = (lv_coord_t) (k & 1);"
need "... and every PlayStation symbol on the cap's middle" \
     src/app/ui/common/button_hint.c "lv_coord_t e = (lv_coord_t) ((size & 1) == 0);"
# "the triangle and square symbol seem a bit small. The line thickness is fine but they could
# expand out little more." The two as this fork's own marks have them beside the circle.
need "the PlayStation square nine tenths of the circle's width" \
     src/app/ui/common/button_hint.c "lv_coord_t s = (lv_coord_t) ((r \* 10 + 5) / 11);"
need "... and the triangle equilateral, a little wider than the circle" \
     src/app/ui/common/button_hint.c "lv_coord_t w = (lv_coord_t) (r + r / 4);"

# --- One mask for every packet (2026-12-22, the merge of upstream's 1.7.0) ---
# ⓘ Since its 1.7.0 upstream announces a pad turned on while the app runs only once its own
# DualSense code has it, about two seconds in, and every packet of its own names only the
# pads announced so far, never one handed to the bridge (session_gamepad.c,
# stream_input_moonlight_active_mask). A packet that names a pad the host has not been told
# of makes the host create a plain pad for it. This fork's own packets (the lock's and the
# lists', and the release of what was held at a switch, above) name the same pads, through
# one function of ours beside upstream's. Losing a line compiles.
need "this fork's packets ask for the mask upstream's own carry" \
     src/app/stream/input/session_gamepad.c "^short stream_input_gamepad_mask(const stream_input_t \*input) {"
need_count "... the lock's and the lists', three of them" \
     src/app/stream/input/lock_keys.c "stream_input_gamepad_mask(input)" 3
absent "... none of them the mask of every pad connected" \
     src/app/stream/input/lock_keys.c "activeGamepadMask"

# --- Upstream's late DualSense code and the bridge (2026-12-22, upstream's 1.7.0) ---
# ⓘ Two lines of ours in upstream's input_gamepad.c. Since 1.7.0 a pad turned on while the
# app runs gets upstream's own DualSense code two seconds after SDL opens it
# (app_input_gamepad_tick). A pad the bridge took in those two seconds is the bridge's: the
# tick passes over it, pass after pass, until it is back. And upstream's scan now closes a
# pad that left without a REMOVED event: the gesture's record of that pad goes there too,
# as it does on the event. Losing either compiles.
in_order "upstream's late DualSense code passes over a pad the bridge has" \
     src/app/input/input_gamepad.c "void app_input_gamepad_tick(app_input_t *input) {" \
     "if (ctm_bridge_gesture_pad_is_taken(state->controller)) { continue; }" "gamepad_attach_extras(state);"
in_order "a pad closed by upstream's scan takes the gesture's record of it along" \
     src/app/input/input_gamepad.c "int app_input_scan_gamepads(app_input_t *input) {" \
     "ctm_bridge_gesture_reset(state->instance_id);" "app_input_close_gamepad(input, state->instance_id);"

# --- The menu's two rows on a short screen (2026-12-22, upstream's 1.7.0) ---
# ⓘ One line of ours in upstream's view. 1.7.0 adds a row, "On-screen log", above Settings,
# and says of its own menu that it nearly fills its 480 units of height. Ours has a third
# row of cards. On a TV (540 units) all of it fits with the cards at upstream's height; on a
# screen wider than 16:9 (480 units) it does not, so there the log row and Settings share
# one row (bridge_overlay_rows_create). Losing the line compiles, and on such a screen the
# foot of the menu is cut off. ⓘ The control port's `ui` says by how much: menu_over=.
in_order "upstream's log row and Settings share a row on a short screen, once both are made" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t *streaming_scene_create(" \
     "controller->settings_btn = settings_btn;" "bridge_overlay_rows_create(controller);"
need "... and the menu's keys know the pair" \
     src/app/ui/streaming/bridge_overlay.c "    if (s_rows_paired) {"
need "... the menu's height measured for the control port" \
     src/app/control_server.c "bridge_overlay_menu_over()"

# --- The pill's hidden buttons are no click targets (2026-12-22, upstream's 1.7.0) ---
# ⓘ In a function of ours inside upstream's controller. Upstream hides the pill's two
# buttons while it is pinned, and a hidden button still has a place: without the line a
# click of the TV cursor beside the pill's numbers would be Aurora's and press nothing.
need "the pinned pill's hidden buttons are not Aurora's buttons over the stream" \
     src/app/ui/streaming/streaming.controller.c "lv_obj_has_flag(current_controller->stats_buttons, LV_OBJ_FLAG_HIDDEN)"

# --- A click made while the app stalls is not lost (rhoquinn8217, 2026-12-22) ---
# "Rolls those fixes in with the merge with 1.7.0." In files of ours. DS5-USBIP's pointer
# messages wait in a queue between its connection and the app's loop
# (src/app/input/host_pointer_queue.h). A full one joined a new message to its bridge's
# newest, buttons and all: a press and its release came out as no click, and another
# device's release could be dropped. Now room is made out of movement, and a message that
# changes a button is never joined. ⭐ Its test needs no TV: tests/ctmbridge/run-tests.sh.
need "the pointer's messages wait in the queue that keeps every click" \
     src/app/input/host_pointer.c "const bool in = hpq_push(&s_queue, key, dx, dy, buttons, wheel);"
need "... room made out of movement, never out of a message that changes a button" \
     src/app/input/host_pointer_queue.h "if (older->edge) {"
need "... and its test is there to run" \
     tests/ctmbridge/test_host_pointer_queue.c "src/app/input/host_pointer_queue.h"
need "... by a runner that needs only cc" \
     tests/ctmbridge/run-tests.sh "for src in tests/ctmbridge/test_\*.c; do"

# --- A controller's own click where the TV cursor is now (rhoquinn8217, 2026-12-22) ---
# The fix for DS5-USBIP's clicks ("a click of DS5-USBIP's where the TV cursor is now",
# above), for the clicks a controller on the stream makes itself: its touchpad pressed in,
# held, tapped and let go, and its triggers while the stick is the mouse. FIVE lines of
# ours in upstream's session_gamepad.c and two in its session_virt_mouse.c, each right
# before the click it leads. Losing one compiles, and that click lands behind a moving
# cursor again.
need_count "the touchpad's press, hold, tap and their releases tell the host the cursor's point first" \
     src/app/stream/input/session_gamepad.c "touchpad_pointer_stream_click_point();" 5
in_order "... the pad pressed in: after press and drag has had its say, right before the click" \
     src/app/stream/input/session_gamepad.c "void stream_input_handle_cbutton(" \
     "touchpad_drag_lock_click(state, event->type == SDL_CONTROLLERBUTTONDOWN" "touchpad_pointer_stream_click_point();"
in_order "... a tap: before its press" \
     src/app/stream/input/session_gamepad.c "static void touchpad_send_mouse_click(int mouse_button) {" \
     "touchpad_pointer_stream_click_point();" "LiSendMouseButtonEvent(BUTTON_ACTION_PRESS, mouse_button);"
in_order "... a hold let go: before its release" \
     src/app/stream/input/session_gamepad.c "static void touchpad_end_tap(session_input_touchpad_t *state) {" \
     "touchpad_pointer_stream_click_point();" "LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, BUTTON_LEFT);"
need_count "... and so do the triggers while the stick is the mouse" \
     src/app/stream/input/session_virt_mouse.c "touchpad_pointer_stream_click_point();" 2
in_order "... and a drag's end as the last finger lifts" \
     src/app/stream/input/touchpad_drag_lock.c "void touchpad_drag_lock_finger_up(" \
     "touchpad_pointer_stream_click_point();" "LiSendMouseButtonEvent(BUTTON_ACTION_RELEASE, BUTTON_LEFT);"
need "... only a warp just sent is run ahead of: a click long after one sends no point" \
     src/app/input/touchpad_pointer.c "if (!due && (s_warp_at == 0 || (Sint32) (SDL_GetTicks() - s_warp_at) > TOLD_MAX_MS)) {"

# --- The log panel's close button over the stream (2026-12-23, upstream's 1.7.0) ---
# ⓘ In a file of ours. Upstream's 1.7.0 log panel stays up over the stream, with a close
# button. Not in the list, a mouse's click on it closed the log and clicked the PC behind
# it as well (measured on the C1), and a controller's click with the TV cursor reached
# the PC alone.
need "the log panel's close button is one of Aurora's buttons over the stream" \
     src/app/ui/streaming/lock_numpad.c "log_overlay_get_close_btn() : NULL, \"the log's close\""

# --- The press that opens a Settings section (2026-12-23, upstream's 1.7.0) ---
# ⓘ A line of ours in upstream's settings_show_pane_popup(), right after its forced
# release of the key. LVGL takes that release as a click on the new window's first row,
# and since 1.7.0 the first row of Input is a plain button: one Select on Input opened
# the section and the Gamepad settings page over it (seen on the C1). Taking upstream's
# function back compiles, and it does again.
in_order "the press that opened a Settings section clicks nothing in it" \
     src/app/ui/settings/settings.controller.c "static void settings_show_pane_popup" \
     "lv_sdl_key_input_release_key(c->app->ui.input.key.indev);" "lv_indev_wait_release(c->app->ui.input.key.indev);"

# --- With no controller connected, the PlayStation set (2026-12-23, upstream's 1.7.0) ---
# ⓘ Two lines of ours in upstream's files. Upstream's Automatic starts on an Xbox
# controller's icons and keeps the last controller's when it goes. rhoquinn8217,
# 2026-12-23: "Our default will be PS symbols". Taking upstream's lines back compiles:
# Xbox letters at the start, and the last controller's icons with none connected.
need "with no controller connected Automatic starts on the PlayStation set" \
     src/app/input/app_input.c "input->last_used_family = CONTROLLER_FAMILY_PLAYSTATION;"
in_order "... and goes back to it when the last controller goes" \
     src/app/input/input_gamepad.c "void app_input_close_gamepad" \
     "input->last_used_family = CONTROLLER_FAMILY_PLAYSTATION;" "set_last_used_gamepad(input, other);"

# --- The TV cursor off for the controllers, by Options (rhoquinn8217, 2026-12-23) ---
# "I want a quick way to toggle it on or off", and "A but use the options button instead.
# Add this to the Desktop Mode too." TWO lines of ours in upstream's files: its view gives
# the menu's key a third entry, and its key reader hands a controller's Options to the
# switch (upstream's menu has no use for that button). Losing either compiles: no entry in
# the key, or Options does nothing in the menu.
# ⛔ What is switched is the controllers' use of the TV cursor (tv_cursor_pads_*), NEVER
# the TV's own switch: switching that off and on left webOS 23 and 24 freezing until the
# TV was unplugged. The last rule here says so of the two ways in.
in_order "the menu's key has its TV cursor entry, after upstream's two" \
     src/app/ui/streaming/streaming.view.c "lv_obj_t *streaming_scene_create(" \
     "button_hint_bar_add(hints, UI_BUTTON_B, locstr(\"Return to game\"));" "bridge_overlay_hints_create(controller, hints);"
in_order "a controller's Options reaches the menu's TV cursor switch" \
     src/app/lvgl/input/lv_drv_sdl_key.c "static bool read_event(" \
     "default:" "bridge_overlay_pad_start(event);"
need "... a tap of it in Desktop Mode, at the lock and at a prompt too" \
     src/app/stream/input/lock_keys.c "tv_cursor_pads_toggle(\"Options tapped\");"
need "... with its row in the list" \
     src/app/ui/streaming/lock_numpad.c "locstr(\"- tap to toggle TV cursor\")"
need "a controller's mouse asks whether the TV cursor is on for the controllers: DS5-USBIP's" \
     src/app/input/host_pointer.c "bridge_set_tv_cursor(tv_cursor_pads_on());"
need "... and this app's own touchpad and stick" \
     src/app/input/touchpad_pointer.c "if (!tv_cursor_pads_on() || s_indev == NULL"
absent_in_function "Options never switches the TV's own cursor switch: in the menu" \
     src/app/ui/streaming/bridge_overlay.c "static void cursor_hint_toggle(" "tv_cursor_set_mode"
absent_in_function "... nor the pause itself, which leaves SDL's mouse alone" \
     src/app/input/tv_cursor.c "bool tv_cursor_pads_set(" "app_set_mouse_grab"

echo
if [ "$fail" -eq 0 ]; then
    echo "⭐ merge guard: $pass checks, nothing lost"
    exit 0
fi
echo "⛔ merge guard: $fail LOST, $pass intact"
echo "   ⚠️ A merge dropped our code. Do NOT build and test around it --"
echo "      find what took the other side and put it back."
exit 1
