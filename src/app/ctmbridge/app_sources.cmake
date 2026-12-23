# The app-side sources the bridge adds to moonlight-lib.
#
# They sit in upstream's folders, beside the code they work with, but they are
# listed HERE and not in each folder's own CMakeLists.txt. Upstream's lists
# stay exactly as upstream wrote them, so a release that reorders or rewrites
# one cannot drop a file of ours, and cannot conflict with one either.
#
# !! A new source file of the fork's goes in this list. tests/merge-guard.sh
# !! checks that every one named here still exists.
target_sources(moonlight-lib PRIVATE
        ${CMAKE_SOURCE_DIR}/src/app/backend/pcmanager/pair_cancel.c
        ${CMAKE_SOURCE_DIR}/src/app/bridge_app.c
        ${CMAKE_SOURCE_DIR}/src/app/bridge_settings.c
        ${CMAKE_SOURCE_DIR}/src/app/control_server.c
        ${CMAKE_SOURCE_DIR}/src/app/crash_recorder.c
        ${CMAKE_SOURCE_DIR}/src/app/ctm_screenshot.c
        ${CMAKE_SOURCE_DIR}/src/app/input/auto_bridge.c
        ${CMAKE_SOURCE_DIR}/src/app/input/bridge_keyboard.c
        ${CMAKE_SOURCE_DIR}/src/app/input/bridge_override.c
        ${CMAKE_SOURCE_DIR}/src/app/input/bridge_pad_audio.c
        ${CMAKE_SOURCE_DIR}/src/app/input/bridge_request.c
        ${CMAKE_SOURCE_DIR}/src/app/input/bt_pairing.c
        ${CMAKE_SOURCE_DIR}/src/app/input/ctm_bridge_gesture.c
        ${CMAKE_SOURCE_DIR}/src/app/input/device_groups.c
        ${CMAKE_SOURCE_DIR}/src/app/input/host_pointer.c
        ${CMAKE_SOURCE_DIR}/src/app/input/mouse_seen.c
        ${CMAKE_SOURCE_DIR}/src/app/input/overlay_volume.c
        ${CMAKE_SOURCE_DIR}/src/app/input/touchpad_pointer.c
        ${CMAKE_SOURCE_DIR}/src/app/input/tv_cursor.c
        ${CMAKE_SOURCE_DIR}/src/app/input/webos_popup.c
        ${CMAKE_SOURCE_DIR}/src/app/lvgl/image_corners.c
        ${CMAKE_SOURCE_DIR}/src/app/lvgl/draw_line_fix.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/bridge_pointer.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/bridge_proof.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/bridge_session.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/connect_cancel.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/input/bridge_switch_hold.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/input/lock_keys.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/input/window_select.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/input/touchpad_drag_lock.c
        ${CMAKE_SOURCE_DIR}/src/app/stream/input/bridged_touchpad.c
        ${CMAKE_SOURCE_DIR}/src/app/input/loop_watch.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/bt_panel.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/click_away.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/keyboard_text.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/menu_page.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/pad_hint.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/pad_marks.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/type_into_box.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/common/wheel_scroll.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/launcher/add_server_box.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/launcher/stream_actions.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/settings/auto_bridge_window.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/settings/settings_card.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/settings/panes/usbbridge.pane.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/bridge_overlay.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/bridge_prompt.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/connecting_cancel.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/ctm_panel.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/cursor_align.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/desktop_mode.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/keyboard_place.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/keyboard_tabs.c
        ${CMAKE_SOURCE_DIR}/src/app/ui/streaming/lock_numpad.c)

# The pairing proof's signer (src/app/stream/bridge_proof.c) reads this TV's
# paired key with mbedtls, which libgamestream links for itself, privately.
target_include_directories(moonlight-lib SYSTEM PRIVATE ${MBEDTLS_INCLUDE_DIRS})
target_link_libraries(moonlight-lib PRIVATE ${MBEDX509_LIBRARY} ${MBEDCRYPTO_LIBRARY})

# A command port on 127.0.0.1 that lets a terminal on the TV launch a stream
# and bridge devices without the remote. Loopback only; see
# src/app/control_server.h. ⛔ Not in a build people download: anything running
# on a TV could use it, as it has no password. AURORA_RELEASE_BUILD=1 in
# scripts/webos/docker_build_inner.sh turns it off (2026-11-02).
option(AURORA_TERMINAL_CONTROL "Listen on 127.0.0.1 for commands from a terminal on the TV" ON)
if (AURORA_TERMINAL_CONTROL)
    target_compile_definitions(moonlight-lib PUBLIC AURORA_TERMINAL_CONTROL=1)
    # ⭐ The sharp TV cursor goes with the port (2026-11-17): rhoquinn8217 keeps
    # it for test builds and does not ship it, as it could fail on TVs nobody
    # here can test. A build people download shows the TV's regular cursor
    # alone, has no Ctrl+Alt+Shift+C to switch to the sharp one and ignores a
    # saved "sharp" (src/app/input/tv_cursor.h). ⓘ One switch for both, so a
    # release build cannot leave either of them on.
    target_compile_definitions(moonlight-lib PUBLIC AURORA_SHARP_CURSOR=1)
endif ()
