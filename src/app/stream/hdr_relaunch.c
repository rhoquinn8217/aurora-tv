/* Whether a session taken up again is launched afresh. The why is in the header. */

#include "hdr_relaunch.h"

#include <Limelight.h>

#include "app.h"
#include "logging.h"
#include "backend/pcmanager.h"
#include "backend/pcmanager/priv.h"

bool hdr_relaunch_wanted(const SERVER_DATA *server, int app_id, int video_formats, bool hdr) {
    if (server == NULL || server->isGfe || server->uuid == NULL) {
        return false;
    }
    uuidstr_t uuid;
    uuidstr_fromstr(&uuid, server->uuid);
    const bool now_10bit = (video_formats & VIDEO_FORMAT_MASK_10BIT) != 0;
    bool known = false, last_10bit = false, last_hdr = false;
    /* The record is written under this lock, by a session's worker as this one is. */
    pcmanager_lock(pcmanager);
    const pclist_t *node = pcmanager_node(pcmanager, &uuid);
    if (node != NULL && node->last_session_known && node->last_session_app_id == app_id) {
        known = true;
        last_10bit = (node->last_session_video_formats & VIDEO_FORMAT_MASK_10BIT) != 0;
        last_hdr = node->last_session_hdr;
    }
    pcmanager_unlock(pcmanager);
    if (!known) {
        return false;
    }
    const bool changed = last_10bit != now_10bit || last_hdr != hdr;
    commons_log_info("Session", "HDR set-up against this host's last session of the app: 10-bit %d (was %d), HDR %d (was %d): %s",
                     now_10bit, last_10bit, hdr, last_hdr,
                     changed ? "changed, so a game still running is launched afresh"
                             : "the same, so a game still running is resumed");
    return changed;
}
