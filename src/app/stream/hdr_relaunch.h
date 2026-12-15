/* Whether a session that takes up a game still running on its host is LAUNCHED
 * afresh instead of resumed: upstream's question (1.4.0), asked of the right
 * values.
 *
 * ⓘ WHAT UPSTREAM DOES: on a Sunshine-family host it launches over the running
 * game, where it would resume it, when the HDR set-up differs from that host's
 * last session, so that the host makes its display and HDR profile again
 * (app_session.c decides, gs_start_app() in libgamestream's client.c acts). What
 * it remembers of a session is written when the session starts
 * (session_worker.c): the video formats THAT SESSION offered, and whether IT ran
 * HDR.
 *
 * ⛔ WHAT WAS WRONG: app_session.c compares that record with the app's settings
 * object, before the session exists. Nothing fills that object's formats, so
 * "now" reads 8-bit always, and its HDR is the bare setting, where the record
 * holds the setting AND what the TV can show. After any 10-bit session every
 * later start read as changed, and every resume of a 10-bit stream became a
 * launch.
 *
 * ⛔ WHAT IT COST (2026-12-14, the lab's second run on the merged build): the
 * first run had left its Desktop session on the host, a Vibepollo. The second
 * launched over it. The host answered and sent sound, never a picture, and the
 * start ended in "Failed to start streaming: Network error happened".
 *
 * ➡️ So the session's worker asks here, with the session's own two values, the
 * ones it records a few lines later. Like is compared with like, and a resume
 * stays a resume unless the HDR set-up really changed.
 * ⓘ app_session.c still writes its "HDR config changed" line to the log on such
 * a start. The line after it, from here, is the one that holds. */

#pragma once

#include <stdbool.h>

#include "libgamestream/client.h"

/* The session's worker, before its launch request: true when `server` remembers a
 * last session of this app whose 10-bit or HDR differs from this session's. */
bool hdr_relaunch_wanted(const SERVER_DATA *server, int app_id, int video_formats, bool hdr);
