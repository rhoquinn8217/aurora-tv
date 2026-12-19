#include "bridge_pad_audio.h"

#include <stdbool.h>
#include <stdint.h>

#include <SDL.h>

#include "app.h"
#include "ctm_bridge_gesture.h"
#include "logging.h"

#if TARGET_WEBOS
#include "platform/webos/dualsense_audio.h"
#include "platform/webos/dualsense_hid.h"

/* The pads let_go took upstream's audio from: a bit for each of the stream's slots (gs_id). */
static uint16_t s_let_go = 0;

static bool slot_ok(const app_gamepad_state_t *gamepad) {
    return gamepad != NULL && gamepad->gs_id >= 0 && gamepad->gs_id < 16;
}
#endif

void bridge_pad_audio_let_go(app_gamepad_state_t *gamepad) {
#if TARGET_WEBOS
    if (!slot_ok(gamepad) || !gamepad->ds_audio) {
        return;
    }
    /* ⏱️ On the app's loop, so timed: it waits for upstream's writer to end, which is one
     * period of sound over a cable and one report over Bluetooth. */
    const Uint32 began = SDL_GetTicks();
    dualsense_audio_detach(gamepad->gs_id);
    gamepad->ds_audio = false;
    s_let_go |= (uint16_t) (1u << gamepad->gs_id);
    commons_log_info("Input", "Controller %d: upstream's DualSense audio let go for the bridge (%u ms)",
                     gamepad->gs_id, (unsigned) (SDL_GetTicks() - began));
#else
    (void) gamepad;
#endif
}

void bridge_pad_audio_take_back(app_gamepad_state_t *gamepad) {
#if TARGET_WEBOS
    if (!slot_ok(gamepad)) {
        return;
    }
    const uint16_t bit = (uint16_t) (1u << gamepad->gs_id);
    if ((s_let_go & bit) == 0) {
        return;
    }
    /* Not under a plug still waiting for its answer, and not a pad the bridge has: the card
     * is the core's then. The bit stays, for the pad's next arrival. */
    if (ctm_bridge_gesture_pad_is_taken(gamepad->controller)) {
        return;
    }
    s_let_go &= (uint16_t) ~bit;
    if (gamepad->ds_audio || gamepad->ds_hid == NULL || app_configuration == NULL ||
        !app_configuration->dualsense_audio) {
        return;
    }
    /* ⓘ As upstream attaches it when the pad arrives (app_input_gamepad_state_init): a change
     * there is a change here, and tests/merge-guard.sh holds upstream's lines to say so. */
    const Uint32 began = SDL_GetTicks();
    const bool bt = dualsense_hid_is_bluetooth(gamepad->ds_hid);
    const int bt_fd = bt ? dualsense_hid_dup_fd(gamepad->ds_hid) : -1;
    gamepad->ds_audio = (!bt || bt_fd >= 0) &&
                        dualsense_audio_attach(gamepad->gs_id, dualsense_hid_path(gamepad->ds_hid), bt_fd);
    commons_log_info("Input", "Controller %d: upstream's DualSense audio %s after the bridge (%u ms)",
                     gamepad->gs_id, gamepad->ds_audio ? "back" : "NOT back", (unsigned) (SDL_GetTicks() - began));
#else
    (void) gamepad;
#endif
}
