/* The USB Bridge settings pane.
 *
 * ⭐ Its own section rather than three switches loose in Input: the feature has
 * more than one setting and the settings only make sense together.
 *
 * ⓘ Bridging is not a mode. A stream behaves exactly as GuiDev1994's does --
 * keyboards, mice and controllers all go to the PC automatically -- and
 * bridging is something done ON TOP of that, to one device at a time. The
 * switch here does not change how a stream works; it decides whether a device
 * can be handed over at all.
 */

#include "app.h"
#include "config.h"

#include "pref_obj.h"

/* ⭐ 0 on this branch: the Bluetooth microphone arming code does not exist here.
 * The experimental branch defines it 1. ⓘ See upstream-direction.md in the docs
 * repo, ds5-webos-bridge,
 * 2026-08-21 -- the branches are meant to differ by the arming and nothing
 * else, so anything that has to change with it is gated on this rather than
 * kept in step by hand. */
#ifndef CTM_BT_MIC_ARMING
#define CTM_BT_MIC_ARMING 0
#endif

#include "util/i18n.h"
#include "ui/settings/settings.controller.h"

#if defined(TARGET_WEBOS)
#include "ui/settings/auto_bridge_window.h"
#endif
#include "ui/streaming/desktop_mode.h"
#include "ui/common/pad_marks.h"
#include "lvgl/theme/lv_theme_moonlight_colors.h"

typedef struct {
    lv_fragment_t base;
    /* ⭐ Everything that depends on bridging being enabled, so one callback can
     * grey the lot. Add to this rather than to a second mechanism.
     * ⓘ Sized for the fixed switches plus a device list; auto-bridge rows
     * register here too, so they grey with everything else. */
    lv_obj_t *dependent[8];
    int dependent_count;
} usbbridge_pane_t;

static void pane_ctor(lv_fragment_t *self, void *args);

static void enable_state_update_cb(lv_event_t *e);

/* ⭐⭐ Grey out everything below the master switch when it is off.
 *
 * ⓘ Disabled rather than hidden: the settings stay visible, so it is obvious
 * they exist and obvious why they cannot be changed. Hiding them would look
 * like they had gone. ⓘ Same pattern basic.pane.c uses for HDR and AV1. */
static void usbbridge_apply_enabled(usbbridge_pane_t *pane) {
    if (!pane) return;
    const bool on = app_configuration->bridge.enable;
    for (int i = 0; i < pane->dependent_count; ++i) {
        if (!pane->dependent[i]) continue;
        if (on) {
            lv_obj_clear_state(pane->dependent[i], LV_STATE_DISABLED);
        } else {
            lv_obj_add_state(pane->dependent[i], LV_STATE_DISABLED);
        }
    }
}

/* Add a switch that only means anything while bridging is on. */
/* ⓘ The space that separates one setting-plus-description from the next.
 * ⚠️ An object rather than padding -- see the note in create_obj. */
static void usbb_gap(lv_obj_t *view)
{
    lv_obj_t *sp = lv_obj_create(view);
    lv_obj_remove_style_all(sp);
    lv_obj_set_size(sp, LV_PCT(100), LV_DPX(14));
    lv_obj_clear_flag(sp, LV_OBJ_FLAG_SCROLLABLE);
}

/* ⭐ THE TOUCHPAD'S MARK IN THIS PANE (rhoquinn8217, 2026-11-13: "Use the symbol in the
 * settings but ... keep the text", then "parens around 2-finger touchpad", "press and
 * hold", and for the box "remove the [symbol] next to the checkbox. Place the symbol
 * next to left of the word "touchpad" and put parens around the word "touchpad" ...
 * use the touchpad without a dot"). The mark is ui/common/pad_marks.h's, as Desktop
 * Mode's list draws it. */

/* A line of words with the mark before them, laid out as pref_desc_label's lines are: its
 * margin, its gap below and its grey, the ones it has since upstream's v1.4.0 (rhoquinn8217,
 * 2026-12-16, of the two gesture lines: "change them"), so they start where the line above
 * them starts. */
static void touch_desc_row(lv_obj_t *view, pad_mark_t mark, const char *words)
{
    const lv_color_t grey = ml_color_hex(ML_COLOR_TEXT_MUTED);
    lv_obj_t *row = lv_obj_create(view);
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_left(row, LV_DPX(16), 0);
    lv_obj_set_style_pad_bottom(row, LV_DPX(4), 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, LV_DPX(6), 0);
    pad_mark_create(row, mark, PAD_FAMILY_PLAYSTATION, LV_DPX(18), grey);
    lv_obj_t *label = lv_label_create(row);
    lv_obj_set_style_text_font(label, lv_theme_get_font_small(view), 0);
    lv_obj_set_style_text_color(label, grey, 0);
    lv_obj_set_style_text_line_space(label, 0, 0);
    lv_label_set_text(label, words);
}

/* The touchpad-as-mouse box's words, written beside its box in its own type, the bare
 * mark inside the first line: "Enable [mark] (touchpad) as mouse", then "in dashboard
 * and streaming overlay". A checkbox's own text cannot hold a drawing, so the box is
 * made with none and these sit where its text would: past the box by the box's width
 * and its gap, as LVGL draws a checkbox's text. They take no input, so a click or the
 * focus is still the box's. */
static void touch_box_words(lv_obj_t *checkbox)
{
    const lv_font_t *font = lv_obj_get_style_text_font(checkbox, LV_PART_MAIN);
    const lv_coord_t line = lv_font_get_line_height(font);
    const lv_coord_t start = (lv_coord_t) (line + lv_obj_get_style_pad_left(checkbox, LV_PART_INDICATOR) +
                                           lv_obj_get_style_pad_right(checkbox, LV_PART_INDICATOR) +
                                           lv_obj_get_style_pad_column(checkbox, LV_PART_MAIN));
    const lv_color_t color = lv_obj_get_style_text_color(checkbox, LV_PART_MAIN);
    /* Upstream's rows went from LV_DPX(72) to PREF_ROW_HEIGHT in its v1.4.0, and a row of
     * that height holds one line of words: this box is one line higher, for the second. */
    lv_obj_set_height(checkbox, (lv_coord_t) (PREF_ROW_HEIGHT + line));

    lv_obj_t *words = lv_obj_create(checkbox);
    lv_obj_remove_style_all(words);
    lv_obj_clear_flag(words, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(words, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(words, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(words, LV_FLEX_FLOW_COLUMN);
    /* As high as the box's own text would be: half the box's own padding down. */
    lv_obj_align(words, LV_ALIGN_TOP_LEFT, start,
                 (lv_coord_t) ((lv_obj_get_style_pad_top(checkbox, LV_PART_INDICATOR) +
                                lv_obj_get_style_pad_bottom(checkbox, LV_PART_INDICATOR)) / 2));

    lv_obj_t *first = lv_obj_create(words);
    lv_obj_remove_style_all(first);
    lv_obj_clear_flag(first, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(first, LV_SIZE_CONTENT, line);
    lv_obj_set_flex_flow(first, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(first, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(first, LV_DPX(6), 0);
    lv_obj_t *enable = lv_label_create(first);
    lv_obj_set_style_text_font(enable, font, 0);
    lv_label_set_text(enable, locstr("Enable"));
    pad_mark_create(first, PAD_MARK_TOUCHPAD, PAD_FAMILY_PLAYSTATION, (lv_coord_t) (line * 3 / 4), color);
    lv_obj_t *rest = lv_label_create(first);
    lv_obj_set_style_text_font(rest, font, 0);
    lv_label_set_text(rest, locstr("(touchpad) as mouse"));

    lv_obj_t *second = lv_label_create(words);
    lv_obj_set_style_text_font(second, font, 0);
    lv_label_set_text(second, locstr("in dashboard and streaming overlay"));
}

static lv_obj_t *dependent_checkbox_ex(usbbridge_pane_t *pane, lv_obj_t *view,
                                       const char *title, bool *value, bool reverse)
{
    lv_obj_t *cb = pref_checkbox(view, title, value, reverse);
    if (pane->dependent_count < (int) (sizeof(pane->dependent) / sizeof(pane->dependent[0]))) {
        pane->dependent[pane->dependent_count++] = cb;
    }
    return cb;
}

static lv_obj_t *dependent_checkbox(usbbridge_pane_t *pane, lv_obj_t *view,
                                    const char *title, bool *value)
{
    return dependent_checkbox_ex(pane, view, title, value, false);
}

/* ⭐ A "Disable ..." line: ticked means the stored setting is FALSE.
 *
 * ⓘ pref_checkbox already understands this -- its `reverse` argument exists for
 * it -- so the setting itself stays positive everywhere in the code. ⛔ Storing
 * an inverted value would mean every check that reads it has to remember, and
 * one that forgot would fail silently. */
static lv_obj_t *dependent_checkbox_inverted(usbbridge_pane_t *pane, lv_obj_t *view,
                                             const char *title, bool *value)
{
    return dependent_checkbox_ex(pane, view, title, value, true);
}

static void enable_state_update_cb(lv_event_t *e) {
    usbbridge_apply_enabled((usbbridge_pane_t *) lv_event_get_user_data(e));
}

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container);

const lv_fragment_class_t settings_pane_usbbridge_cls = {
        .constructor_cb = pane_ctor,
        .create_obj_cb = create_obj,
        .instance_size = sizeof(usbbridge_pane_t),
};

#if defined(TARGET_WEBOS)

/* ⛔ THE DEVICE LIST IS NOT DRAWN HERE. It was, for one build, and it was the
 * wrong shape: a settings pane is a column of switches, and a list of hardware
 * that appears and disappears does not belong in one (rhoquinn8217,
 * 2026-09-08). ➡️ This row opens the Auto Bridge window instead -- the USB
 * Bridge panel cut down to device, address and a box -- so the devices are
 * read where a device list reads naturally. */
static void usbb_auto_open_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (!app_configuration->bridge.enable) {
        return;   /* the row is greyed with the rest, but never trust that alone */
    }
    auto_bridge_window_open();
}

#endif /* TARGET_WEBOS */

static void pane_ctor(lv_fragment_t *self, void *args) {
    (void) self;
    (void) args;
}

static lv_obj_t *create_obj(lv_fragment_t *self, lv_obj_t *container) {
    usbbridge_pane_t *pane = (usbbridge_pane_t *) self;
    lv_obj_t *view = pref_pane_container(container);
    lv_obj_set_layout(view, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(view, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    /* ⭐⭐ A SPACER BEFORE EACH SETTING, and descriptions back in their own
     * labels.
     *
     * ⛔ THREE WAYS WERE TRIED. A plain gap left every description floating
     * between two settings, nearer the one below than the one it described.
     * pad_top on the checkbox did not move it -- pad is INSIDE the object, so
     * the box just grew taller. Folding the text into the checkbox LABEL
     * grouped it correctly but broke on hardware: a checkbox label does not
     * wrap and the box has a fixed height, so long lines ran off the edge and a
     * fourth line was clipped away entirely.
     *
     * ⭐ A spacer object is the one that works: the pane's own gap is zero, so a
     * description sits tight under its setting, and an empty box of fixed
     * height opens the space before the NEXT one. ⓘ Descriptions keep their own
     * smaller, dimmer styling, and they wrap. */
    lv_obj_set_style_pad_gap(view, 0, 0);

    /* ⭐ What the section is, before any switch in it.
     *
     * ⓘ "as if it were plugged in there" is the plain-language version of
     * "natively" -- the same meaning without needing to be a programmer. And
     * "device" rather than "controller" on purpose: the bridge is not
     * controller-only, and naming controllers would describe our use of it
     * rather than the feature. */
    /* ⭐⭐ THE WORD IS TAUGHT HERE OR NOWHERE. "Bridging" appears in every switch
     * below, so if this paragraph does not define it the rest of the screen is
     * jargon.
     *
     * ⚠️ AND "BRIDGE" IS OVERLOADED -- a network bridge, bridge mode on a
     * router, an audio bridge. A reader who knows any of those arrives with the
     * wrong idea, which is worse than arriving with none. ⓘ rhoquinn8217, 2026-08-20.
     *
     * ⭐ The word leads, so the reader knows the paragraph is teaching a term
     * rather than describing a feature.
     *
     * ⓘ "Natively" is deliberate and was argued over. It looks technical, but
     * anyone who has set up Sunshine has met the phrase "emulated controller",
     * and native is exactly the word that says this is the other thing -- the
     * one they came here hoping to read. */
    /* ⛔ NOT "USB Bridge" -- the pane already carries that name at the top, and
     * two identical titles read as a nesting error. ⓘ rhoquinn8217, 2026-08-20.
     * ⭐ "Overview" rather than "Directions": this is a definition and a
     * requirement, not a set of steps. */
    pref_title_label(view, locstr("Overview"));
    pref_desc_label(view, locstr(
            "Bridging allows your PC to natively interface with USB or Bluetooth devices "
            "connected to your TV. Bridged devices appear as if they are directly connected "
            "to the host PC."), false);
    pref_desc_label(view, locstr(
            "Requires the DS5-USBIP relay running on your host PC."), false);

    /* ⭐⭐ THE ONLY WAYS TO BRIDGE ARE THE PANEL, THE GESTURE AND AUTO BRIDGE,
     * so switching this off switches all three and nothing can be handed over.
     * ⓘ Auto Bridge is checked where it runs, at stream start (bridge_session.c).
     *
     * ⛔ IT IS NOT THE OLD "use CTM Bridge" SWITCH, removed 2026-08-19. That one
     * stopped Moonlight announcing any gamepad for the whole session, so an
     * ordinary stream behaved differently and a second controller had no route
     * to the PC at all. This only decides whether a device can be handed over;
     * a stream is unchanged either way. */
    /* ⭐ THE DUALSHOCK 4 IS NAMED BESIDE THE DUALSENSE (rhoquinn8217, 2026-09-15:
     * "update the places where it says DS5 and DualSense to say DS5/DS4 and
     * DualSense/DualShock4"). A cabled DS4 bridges by the chord through SDL, as a
     * DualSense does, and releases by it through the core's own DS4 type.
     * ⚠️ The gesture is proven on a cable. A Bluetooth DS4 has bridged since
     * (2026-11-02, on the C1 and the rooted monitor), and its type reads the
     * release gesture too, but no record says the gesture was used there.
     * ⓘ No .po file carries this line, so locstr() hands it back as written and
     * there is no translation to keep in step. */
    usbb_gap(view);
    lv_obj_t *enable_checkbox =
            pref_checkbox(view, locstr("Enable Device Bridging"),
                          &app_configuration->bridge.enable, false);
    pref_desc_label(view, locstr(
            "Allows device bridging with the USB Bridge Overlay Panel, Auto Bridge, "
            "or gestures (gestures: DualSense/DualSense Edge/DualShock4 only)."), false);
    lv_obj_add_event_cb(enable_checkbox, enable_state_update_cb, LV_EVENT_VALUE_CHANGED, pane);

#if defined(TARGET_WEBOS)
    /* ⭐⭐ FIRST UNDER THE SWITCH, and that is the point (rhoquinn8217,
     * 2026-09-08): the first thing anyone meets under the switch is the way to
     * never think about it again.
     *
     * ⭐ The line teaches the idea before the preference. A mark does nothing
     * visible when it is made -- the effect arrives at the NEXT stream -- so
     * without a sentence saying when, a ticked box looks like it did nothing.
     * ⓘ That deferral is also why this lives in settings and not in the overlay
     * panel: here, "takes effect next time" is what every control means. */
    /* ⭐ THE HEADING IS THE DOOR (rhoquinn8217, 2026-09-08). ⛔ A full-width
     * "Choose devices..." row under a heading was two things saying one thing,
     * and the row stretched the width of the pane for a label three words long.
     * ➡️ One control: the section title opens the window. ⓘ Sized to its text
     * rather than the pane, so it reads as a button and not as a bar. */
    usbb_gap(view);
    lv_obj_t *auto_row = lv_btn_create(view);
    lv_obj_set_size(auto_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(auto_row, LV_DPX(14), 0);
    lv_obj_set_style_pad_ver(auto_row, LV_DPX(8), 0);
    lv_obj_set_style_radius(auto_row, LV_DPX(8), 0);
    {
        lv_obj_t *l = lv_label_create(auto_row);
        lv_label_set_text(l, locstr("Auto Bridge"));
        lv_obj_center(l);
    }
    lv_obj_add_event_cb(auto_row, usbb_auto_open_cb, LV_EVENT_CLICKED, pane);
    if (pane->dependent_count < (int) (sizeof(pane->dependent) / sizeof(pane->dependent[0]))) {
        pane->dependent[pane->dependent_count++] = auto_row;
    }
    pref_desc_label(view, locstr(
            "Allow devices to automatically bridge to the host machine when the "
            "stream starts."), false);
    /* ⓘ The pane's gap is zero so a description sits tight under its own
     * setting; without this the next heading sits tight under it too. */
    usbb_gap(view);

    /* ⭐ DESKTOP MODE (rhoquinn8217, 2026-11-11: "Desktop mode's toggle can be found in
     * the USB Settings"; ui/streaming/desktop_mode.h), in a section of its own above the
     * Windows State Rebind Overrides: it needs no DS5-USBIP, which their disclaimer says
     * those do. ⭐ Since 2026-11-12 the box says whether it starts by itself at a
     * stream's start without DS5-USBIP, not whether it is on ("The settings in the USB
     * Bridge settings should not be whether it is on or off rather whether Desktop Mode
     * starts or not on stream start"); it is turned on and off in the overlay. On by
     * default. A plain box: it runs with bridging off. Its warning went with the switch:
     * it starts only where DS5-USBIP is not on. */
    pref_title_label(view, locstr("Desktop Mode"));
    pref_checkbox(view, locstr("Start Desktop Mode at stream start"), &app_configuration->bridge.desktop_mode_start,
                  false);
    pref_desc_label(view, locstr("When DS5-USBIP is not on."), false);
    pref_desc_label(view, locstr(
            "Controllers work the Windows desktop with the rebinds in its legend, shown in the streaming "
            "overlay, until it is turned off. Works without DS5-USBIP. Turns off Virtual Mouse."), false);
    usbb_gap(view);

    /* ⭐ THE WINDOWS STATE REBIND OVERRIDES, in their words (rhoquinn8217,
     * 2026-11-10, heading, labels, descriptions and the warning as they wrote
     * them; "is configure" made "is configured", and the second line given its
     * full stop). Plain boxes, not dependent ones: both run with bridging off
     * (stream/input/lock_keys.h). ⓘ The warning is the first sign-in after a
     * restart: nobody is signed in, Vibepollo streams that screen and holds
     * DS5-USBIP's start until someone signs in, and only DS5-USBIP can tell the TV
     * that Windows is locked. */
    pref_title_label(view, locstr("Windows State Rebind Overrides"));
    /* ⭐ Their disclaimer, under the title (rhoquinn8217, 2026-11-10: "Need a
     * disclaimer after the Window State Rebind Overrides section title that these
     * only work when connected to DS5-USBIP"): only DS5-USBIP can see the lock and
     * the prompt (stream/input/lock_keys.h). */
    pref_desc_label(view, locstr("These only work when connected to DS5-USBIP."), false);
    pref_checkbox(view, locstr("Enable Windows Sign In rebinds"),
                  &app_configuration->bridge.lock_rebinds, false);
    pref_desc_label(view, locstr(
            "While Windows is locked, aurora-tv sets and displays legend for usable button rebinds "
            "for controllers including access to virtual keyboard and numpad."), false);
    pref_desc_label(view, locstr(
            "Warning: Does not work on first sign-in after the PC restarts when DS5-USBIP is "
            "configured to start on stream start with Vibepollo."), false);
    usbb_gap(view);
    pref_checkbox(view, locstr("Enable User Account Control rebinds"),
                  &app_configuration->bridge.uac_rebinds, false);
    pref_desc_label(view, locstr(
            "While a User Account Control prompt is up, aurora-tv sets and displays legend for usable "
            "button rebinds for controllers including access to virtual keyboard."), false);
    usbb_gap(view);
#endif

    /* ⭐ A heading, so the four below do not each need to say "DualSense only".
     * ⓘ They are controller features -- a keyboard has no touchpad, no lightbar
     * and no speaker.
     *
     * ⭐ WORDED BY rhoquinn8217, 2026-09-15: *"Change it to 'DS5/DS5E and DS4
     * Options'"*, once a cabled DS4 had the gesture and the lightbar and rumble
     * signals below. ⓘ A cabled second-model DS4 has the microphone and the
     * tone as well since 2026-11-04, through its own sound card; a first-model
     * DS4 has neither, as it has no sound card over USB. */
    pref_title_label(view, locstr("DS5/DS5E and DS4 Options"));

    /* ⭐⭐ CAPABILITIES FIRST, OPT-OUTS LAST, and the wording follows the same
     * split.
     *
     * ⭐ A CAPABILITY is something you learn: it says "Enable" and carries
     * instructions. ⭐ A SIGNAL already happens and needs no teaching, so it
     * says "Disable" and carries nothing.
     *
     * ⛔ EVERYTHING WAS "Enable" AT FIRST, for a consistent tick. rhoquinn8217 pushed
     * back and was right: the signals are advertised features, built over two
     * days, and "Enable lightbar signals" reads as an option nobody had thought
     * of rather than something already working. ➡️ "Disable" puts the burden on
     * the user to opt OUT, which is what these are.
     *
     * ⚠️ The gesture cannot follow: its description is INSTRUCTIONS -- the chord
     * and its timings, documented nowhere else in the interface -- and
     * instructions under "Disable gesture bridging" read as a manual for the
     * thing you are switching off.
     *
     * ⓘ So the two lines that say "Enable" are exactly the two that carry a
     * description, and the inconsistency has a visible reason rather than
     * looking accidental. */
    /* ⭐ THE HOLD, NOT THE TOTAL. The hold is what the user does; the total
     * includes the bridge itself, which they do not control and which varies by
     * transport. ⓘ End to end it is about 3 s and 5 s.
     *
     * ⚠️ THESE NUMBERS ARE THE CONSTANTS. `GESTURE_PLUG_HOLD_MS` is 1000 ms in
     * ctm_bridge_gesture.c; `DS5_CHORD_HOLD_MS` is 4000 ms in the core's
     * ctm_gesture_chord.inl. ➡️ If either changes, change this line -- it has
     * already gone stale once. */
    usbb_gap(view);
    dependent_checkbox(pane, view, locstr("Enable Gesture Bridging"),
                       &app_configuration->bridge.gesture);
    pref_desc_label(view, locstr("Allows the following:"), false);
    touch_desc_row(view, PAD_MARK_TOUCH_TWO, locstr("(2-finger touchpad) press and hold: 1 sec. -- Bridge"));
    touch_desc_row(view, PAD_MARK_TOUCH_TWO, locstr("(2-finger touchpad) press and hold: 4 sec. -- Release"));

    /* ⭐ THE TOUCHPAD AS THE TV'S MOUSE, in their words (rhoquinn8217,
     * 2026-10-20). A plain box, not a dependent one: it works with bridging
     * off, so it does not grey out with it (input/touchpad_pointer.h).
     *
     * ⭐ NO PAD IN THE LABEL (rhoquinn8217, 2026-11-05). The heading above and
     * the line below already name the DualSense, the Edge and the DualShock 4,
     * and the touchpad works on all three, so "DualSense" alone in the label
     * said less than the rest of the section.
     *
     * ⛔ TWO LINES ON PURPOSE (2026-10-30). A checkbox never wraps its text, and
     * one line this long runs past the pane's edge; touch_box_words() makes the
     * row one line higher for the second. ⓘ Still two with "DualSense" gone: as one line it is 59
     * characters, about all a row holds at 1920 wide. */
    usbb_gap(view);
    touch_box_words(pref_checkbox(view, "", &app_configuration->bridge.touchpad_pointer, false));
    pref_desc_label(view, locstr("One finger moves the pointer; press or tap the touchpad to click "
                                 "(DualSense/DualSense Edge/DualShock4)."), false);

    /* ⭐⭐ THE WARNING IS THE WHOLE DESCRIPTION. What the switch DOES is already
     * obvious from the section above -- bridging connects the device, so its
     * microphone comes with it -- and repeating that wastes the only line the
     * reader will actually read.
     *
     * ⭐ THE BATTERY CLAIM IS DOCUMENTED, not guessed. The DualSense microphone
     * is armed whenever the controller is on and draws power whether or not
     * anyone is speaking; Sony's own guidance and every battery-life guide say
     * to mute it when it is not needed. ⚠️ An earlier draft hedged this to "uses
     * battery while enabled" on the grounds that we had not measured it -- that
     * was the wrong rule applied. ⓘ Measure before claiming is for OUR
     * behaviour; this is a property of the hardware. */
    usbb_gap(view);
    dependent_checkbox(pane, view, locstr("Enable Wired Microphone"),
                       &app_configuration->bridge.mic_wired);
    pref_desc_label(view, locstr(
            "Warning: While the DualSense microphone is on, the controller drains its battery "
            "even when it is not in use."), false);

    /* ⭐⭐ PRESENT, AND PERMANENTLY OFF ON THIS BRANCH.
     *
     * ⛔ Showing it rather than hiding it is deliberate. ⓘ rhoquinn8217, 2026-08-21:
     * hiding it "begs the question we can just answer". ⭐ Somebody wondering why
     * their Bluetooth controller's microphone does nothing finds the answer
     * here, instead of concluding the feature is broken.
     *
     * ⭐ The wording says NOT READY rather than offering an excuse. It is true:
     * arming over Bluetooth makes the controller flood input through the TV's
     * own driver, and that has no fix from our side that could be shipped -- the
     * one we have lives in an SDL fork that cannot go upstream.
     *
     * ⚠️ IT IS ALSO WHAT KEEPS THE TWO BRANCHES ONE LINE APART. The experimental
     * branch shows the same control, selectable. ⛔ Deleting it here would put a
     * whole feature back between them. */
    usbb_gap(view);
    /* ⭐ "(Unavailable)" IN THE LABEL, not just a grey box. ⛔ Greying alone is
     * easy to miss on a television across a room, and it says nothing about
     * why. ⓘ "Unavailable" rather than "Disabled": nobody switched it off --
     * this build cannot offer it. ⭐ It also matches the first words of the
     * description below.
     *
     * ⚠️ Gated like everything else that changes with the arming, so the file
     * stays identical on both branches. */
    lv_obj_t *bt_mic = pref_checkbox(view,
#if CTM_BT_MIC_ARMING
                                     locstr("Enable BT Microphone"),
#else
                                     locstr("Enable BT Microphone (Unavailable)"),
#endif
                                     &app_configuration->bridge.mic_bt, false);
#if CTM_BT_MIC_ARMING
    /* ⓘ Selectable only where the arming code exists. */
    (void) bt_mic;
#else
    lv_obj_add_state(bt_mic, LV_STATE_DISABLED);
    /* ⛔ AND UNCHECKED. pref_checkbox draws the box from the stored value, so a
     * config carrying bridge_mic_bt = true from an armed build showed a ticked
     * box on a build that cannot offer the microphone -- a control claiming a
     * feature is on while being greyed out against switching it off. The value
     * is LEFT ALONE rather than forced false: it is the person's preference and
     * it should come back with them if they move to a build that arms it. */
    lv_obj_clear_state(bt_mic, LV_STATE_CHECKED);
#endif
    pref_desc_label(view, locstr(
            "A bug in webOS's input driver causes Bluetooth microphone audio to be read as "
            "controller inputs, resulting in a flood of random inputs that can reach the host "
            "during a stream. Because webOS's input driver is system-locked, a permanent fix "
            "can only be done with root level access."), false);
#if CTM_BT_MIC_ARMING
    /* ⭐⭐ THE EXPERIMENTAL BRANCH ONLY, and the distinction matters: this build
     * ships STOCK SDL. Saying a workaround "has been applied" here would tell a
     * reader they are protected when they are not.
     *
     * ⓘ Behind the same condition that makes the checkbox selectable, so the
     * FILE is identical on both branches and only the define differs -- which is
     * the whole point of keeping them one line apart. ⛔ Two strings that had to
     * be kept in step by memory is how the microphone setting came to be built
     * twice on 2026-08-20. */
    pref_desc_label(view, locstr(
            "An app-level fix has been applied that provides a workaround, but only in Aurora. "
            "Leaving the app while the controller's microphone is enabled will result in a "
            "flood of random inputs."), false);
#endif

    /* ⓘ Last, and together: three opt-outs in a row read consistently among
     * themselves even though the two above them read the other way. ⓘ rhoquinn8217,
     * 2026-08-20: gestures and the microphone are user actions; signals are
     * acknowledgements, and less important. */
    usbb_gap(view);
    dependent_checkbox_inverted(pane, view, locstr("Disable Lightbar Bridge/Release/Refusal Signals"),
                                &app_configuration->bridge.signal_light);
    dependent_checkbox_inverted(pane, view, locstr("Disable Rumble Bridge/Release/Refusal Signals"),
                                &app_configuration->bridge.signal_rumble);
    dependent_checkbox_inverted(pane, view, locstr("Disable Audio Tone Bridge/Release/Refusal Signals"),
                                &app_configuration->bridge.signal_tone);
    pref_desc_label(view, locstr(
            "Warning: With all three signals disabled, check the USB Bridge Overlay Panel or "
            "the Windows controller panel to confirm your device has bridged."), false);
    /* ⭐ A way to check, not a telling-off. ⛔ The first version said a refused
     * bridge would look like an unrecognised gesture -- true, but "refusal" is
     * jargon this screen never defines, and it left the reader with a problem
     * and no answer. ⓘ rhoquinn8217, 2026-08-20: "give them another way to check is
     * better than scolding them." */


    usbbridge_apply_enabled(pane);
    return view;
}
