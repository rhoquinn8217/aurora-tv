/*
 * The fork's calls from app.c, GuiDev1994's application file, gathered here so
 * that app.c carries one line for each instead of the code and its reasoning.
 * Each is called from exactly one place in app.c, named beside it below.
 */
#pragma once

#include <stdbool.h>

#include "app.h"

/* In app_init(), BEFORE SDL_Init(): a DualSense that a crash left streaming
 * microphone audio is told to stop before SDL can read it as input, and the
 * crash recorder is armed. */
void bridge_app_before_sdl(void);

/* In app_init(), with the other webOS SDL hints: PlayStation controllers are
 * asked for their full input report, which the bridge's gesture reads. */
void bridge_app_sdl_hints(void);

/* In app_init(), once the interface and the bus are up: the crash recorder,
 * the command port, the TV cursor, the touchpad as a mouse, the overlay's
 * volume and the bridged keyboard's and mouse's callbacks. */
void bridge_app_started(app_t *app);

/* First thing in app_deinit(): the settings and hosts saved, a stop still
 * asked run, a stream's bridge stopped quietly, and the command port and the
 * rest bridge_app_started brought up taken down. */
void bridge_app_stopping(void);

/* In app_process_events(), in place of SDL_FilterEvents: SDL's walk of its
 * event queue, then a change of the mouse's mode that was asked for during it. */
void bridge_app_filter_events(SDL_EventFilter filter, void *userdata);

/* ⓘ The one call here that is not from app.c: first thing in
 * apply_mouse_grab() (input/app_input.c), which both a stream's grab and a
 * change of the window's focus reach. True means the request came inside that
 * walk and is kept for its end; false, that the caller goes on. */
bool bridge_app_mouse_grab_later(app_input_t *input, bool grab);

/* In input/app_input.c: the mode kept by the call above, applied as the walk
 * ends (bridge_app_filter_events). */
void app_input_apply_held_mouse_grab(app_input_t *input, bool grab);

/* In app_process_events(), after SDL's events are filtered: the bridge's
 * gesture and the TV's keyboard grab take their turn. */
void bridge_app_events(app_t *app);
