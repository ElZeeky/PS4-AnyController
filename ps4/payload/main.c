/*
 * ps4/payload/main.c - the GoldHEN payload entry point.
 *
 * What this does, and why it is a payload rather than a game-process plugin
 * -------------------------------------------------------------------------
 * GoldHEN only loads .prx plugins into a GAME process, so a plugin can never
 * reach the home screen, the settings menus or the sign-in screen: those belong
 * to system processes that never load plugins. GoldHEN *does* run an ELF payload
 * inside an existing system process, and from there Sony's virtual-device API is
 * available, which is the API Remote Play itself goes through. The system then
 * sees a real DualShock 4 - in every menu and in games - instead of a game
 * process having its pad reads rewritten.
 *
 * The input source is unchanged: the same core/ decoder and the same sceUsbd
 * backend the plugin uses. The Xbox pad's receiver is enumerated on the console's
 * own USB bus, its reports are decoded to xcp_pad_state, and the result is
 * inserted into the virtual pad. No PC, no browser, no cable to anything.
 *
 * Requirements and honest limits
 * ------------------------------
 *  * GoldHEN v2.4b18.10 or later: older ones do not run ELF payloads reliably.
 *  * The kernel log is the only place the new device's handle is announced, so
 *    we read it around AddDevice and let it go immediately afterwards.
 *  * Everything about the real console is unverified until it is run there. The
 *    first thing this prints is the USB device list, so one run says what the
 *    receiver actually identifies as.
 */
#include "xcp_klog_watch.h"
#include "xcp_log.h"
#include "xcp_runtime.h"
#include "xcp_pad_patch.h"
#include "xcp_vda.h"

#include "orbis_glue.h"
#include "xcp/pad_state.h"
#include "xcp/translate.h"
#include "xcp/usb_backend.h"

#include <orbis/libkernel.h>

#include <stdio.h>
#include <string.h>

/* How many USB devices we are willing to list in the diagnostic dump. */
#define XCP_USB_MAX_DEVICES 32

/* Report once every 4 ms while there is input, i.e. a real pad's own rate. */
#define XCP_POLL_INTERVAL_US 4000

/* ...and every 16 ms when there is none, just to keep the pad alive. */
#define XCP_IDLE_INTERVAL_US 16000

/* Short on purpose: the poll runs in the system process, in a plain loop.
 * 16 ms, not 2: the pad streams a report every few milliseconds, and a timeout
 * shorter than the pad's own period makes ordinary gaps look like failures. */
#define XCP_READ_TIMEOUT_MS 16

/* A single failed transfer is NOT a removal. The source is only declared gone
 * once nothing has decoded for this long. */
#define XCP_INPUT_DEAD_US 1000000

/* How long a touchpad click outlives the last L3/R3 edge. The Manba's back
 * buttons are macros, so an "L3+R3" mapping arrives as a short burst rather
 * than a held chord; latching this long turns the burst into one usable click. */
#define XCP_TOUCHPAD_HOLD_US 250000

/* Look for the receiver on the USB bus this often while it is absent. */
#define XCP_RESCAN_INTERVAL_US 1000000

/* How long to wait for the kernel log to name the device we just created. */
#define XCP_KLOG_WAIT_MS 5000

#define XCP_PAYLOAD_VERSION "1.2.0-dev"

/* How often the config file is re-read. It is a few hundred bytes, so the
 * cost is a stat-free open+read, and it is what makes a saved setting take
 * effect without restarting the payload. */
#define XCP_CONFIG_POLL_US 2000000ULL

/* How often the status file the companion app reads is rewritten. Its FTP
 * modification time is how the companion decides the payload is alive. */
#define XCP_STATUS_INTERVAL_US 2000000ULL

extern uint32_t kernel_get_fw_version(void);

/* An AddDevice call can create a device even when the kernel log never names it,
 * and an unnamed device is never removed. Retrying forever therefore piles up
 * orphan virtual pads. Stop after this many attempts; replugging the controller
 * starts the count again. */
#define XCP_PAD_MAX_ATTEMPTS 2

/* After opening a source, give the console this long to finish its own events
 * (taking the interfaces from its drivers makes it emit some) before asking for
 * a virtual pad, so a stray device event is not taken for ours. */
#define XCP_SETTLE_AFTER_OPEN_US 1500000

/* How long to wait for our own marker to come back through the klog reader. */
#define XCP_KLOG_PROBE_MS 1000

/* A source that opens but never decodes anything is retried with a growing
 * pause instead of a tight reconnect loop that floods the log. */
#define XCP_DEAD_BACKOFF_STEP_US 1000000
#define XCP_DEAD_BACKOFF_MAX_US  15000000

/* While nothing usable is on the bus, list what IS there this often. */
#define XCP_NO_DEVICE_DUMP_US 10000000

/* Reports that arrive but never decode: log the shape of one after this many. */
#define XCP_UNDECODED_LOG_AFTER 20u

/* A source that fails within this long of opening, before delivering anything,
 * counts as "opens but sends no data". One that sat idle for longer and then
 * went away was simply unplugged. */
#define XCP_DEAD_OPEN_WINDOW_US 8000000

static int g_add_attempts;
static int g_gave_up_notified;

static uint64_t xcp_rescan_interval(int dead_opens)
{
    uint64_t us = XCP_RESCAN_INTERVAL_US +
                  (uint64_t)(dead_opens > 0 ? dead_opens : 0) *
                      XCP_DEAD_BACKOFF_STEP_US;
    return us > XCP_DEAD_BACKOFF_MAX_US ? XCP_DEAD_BACKOFF_MAX_US : us;
}

static void xcp_log_undecoded(xcp_controller_type type, const uint8_t *r,
                              size_t len)
{
    char   text[64];
    size_t i;
    size_t used = 0;

    text[0] = '\0';
    for (i = 0; i < len && i < 12 && used + 4 < sizeof(text); i++) {
        used += (size_t)snprintf(text + used, sizeof(text) - used, "%02X ",
                                 (unsigned)r[i]);
    }
    printf(XCP_TAG "reports arrive but none decode as %s (len=%u): %s\n",
           xcp_controller_type_name(type), (unsigned)len, text);
}

/* How long to wait before retrying virtual-pad creation after a failure. */
#define XCP_PAD_RETRY_INTERVAL_US 3000000

/*
 * Dump the first few raw reports in the exact format
 * `AnyController-Inspector --play` reads, so the pad's own bytes can be checked
 * against the same decoder the console runs. 0 disables it.
 */
#define XCP_CAPTURE_REPORTS 400

/* --------------------------------------------------------------------------- */

static void xcp_notify(const char *message)
{
    OrbisNotificationRequest req;
    const xcp_settings   *settings = xcp_runtime_settings();

    /*
     * The very first notice is sent before the config has been read, so it
     * always uses the built-in policy - which is on. After that the user's
     * choice in [general] notifications applies, so a console used for
     * capture or streaming can be kept quiet.
     */
    if (settings->notifications == 0) return;

    memset(&req, 0, sizeof(req));
    req.type     = NotificationRequest;
    req.targetId = -1;
    strncpy(req.message, message, sizeof(req.message) - 1);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
}

#if XCP_CAPTURE_REPORTS > 0
static int     g_captured;
static uint8_t g_prev[XCP_USB_MAX_REPORT];
static size_t  g_prev_len;
static int     g_have_prev;

static void xcp_capture_reset(void)
{
    g_captured  = 0;
    g_prev_len  = 0;
    g_have_prev = 0;
}

static void xcp_capture_report(const uint8_t *buf, size_t len)
{
    char   line[3 * XCP_USB_MAX_REPORT + 32];
    int    used;
    int    limit = (int)xcp_runtime_settings()->capture_reports;
    size_t i;

    /* 0 disables the capture, which is the default-off switch for
     * streaming setups where the log should stay small. */
    if (limit <= 0 || g_captured >= limit) return;

    /*
     * Only record a change. An idle pad streams the same report hundreds of
     * times a second, and logging those buries the one line a button press
     * produces - which is the whole point of the capture: press M1, press M2,
     * ... and read off which bit moved.
     */
    if (g_have_prev && len == g_prev_len && memcmp(buf, g_prev, len) == 0) return;
    memcpy(g_prev, buf, len);
    g_prev_len  = len;
    g_have_prev = 1;

    used = snprintf(line, sizeof(line), XCP_TAG "xcpcapture %04d", g_captured);
    for (i = 0; i < len && used > 0 && (size_t)used + 3 < sizeof(line); i++) {
        used += snprintf(line + used, sizeof(line) - (size_t)used, " %02X",
                         (unsigned)buf[i]);
    }
    if (used > 0) printf("%s\n", line);

    g_captured++;
    if (g_captured == limit) {
        printf(XCP_TAG "capture complete. Paste every line containing xcpcapture "
                       "into a file and run: "
                       "AnyController-Inspector --play capture.txt\n");
    }
}
#else
static void xcp_capture_reset(void)
{
}

static void xcp_capture_report(const uint8_t *buf, size_t len)
{
    (void)buf;
    (void)len;
}
#endif

/*
 * The single most useful diagnostic this payload has: what the console actually
 * sees on its USB bus. If the receiver is not the 045E:028E the PC reported, this
 * is where that shows up.
 */
static void xcp_dump_usb(xcp_usb_backend *usb)
{
    xcp_usb_device_info devs[XCP_USB_MAX_DEVICES];
    int                 count;
    int                 i;

    if (!usb || !usb->enumerate) {
        printf(XCP_TAG "no USB backend; the pad cannot be read\n");
        return;
    }

    count = usb->enumerate(NULL, devs, XCP_USB_MAX_DEVICES);
    printf(XCP_TAG "usb: %d device(s) visible\n", count);

    for (i = 0; i < count; i++) {
        printf(XCP_TAG "  usb[%d] %04X:%04X %s (%s)\n", i,
               (unsigned)devs[i].vid, (unsigned)devs[i].pid, devs[i].name,
               xcp_controller_type_name(devs[i].type));
    }

    if (count <= 0) {
        printf(XCP_TAG "usb: nothing at all. If the receiver is plugged in, "
                       "sceUsbd is not seeing it, and that is the problem.\n");
    }
}

/* --------------------------------------------------------------------------- */

static int xcp_fw_is_1100(uint32_t fw)
{
    return ((fw >> 16) & 0xFFFFu) == 0x1100u;
}

/*
 * Build the decoder config for a source: the family defaults first, then the
 * user's file on top. AUTO entries keep the family default, so a DualSense
 * is not given the Xbox Y inversion just because a global value exists.
 */
static void xcp_build_source_cfg(xcp_controller_type type,
                                 xcp_controller_type previous,
                                 xcp_config *cfg)
{
    xcp_config_for_source(type, previous, cfg);
    xcp_settings_apply(xcp_runtime_settings(), cfg);
}

static void xcp_apply_hid_mapping(xcp_hid_map *map, const xcp_config *cfg)
{
    memcpy(map->axis_map, cfg->hid_axis_map, sizeof(map->axis_map));
    for (unsigned i = 0; i < XCP_RAW_HID_BUTTONS; ++i) {
        unsigned target = cfg->hid_button_map[i];
        if (target) xcp_hid_set_button(map, i + 1, xcp_remap_bit(target));
    }
}

/*
 * One-time process bring-up: load libSceMbus, raise credentials, scePadInit.
 * None of this creates a device, so none of it can put anything on screen.
 */
static int xcp_pad_setup_once(void)
{
    static int done = 0;

    if (done) return 0;

    if (xcp_vda_mbus_load() != 0) {
        xcp_notify("XCP: libSceMbus failed to load");
        return -1;
    }

    if (xcp_vda_creds_raise() != 0) {
        printf(XCP_TAG "continuing without raised credentials; the FW 11.00 "
                       "patch fallback may still work\n");
    }

    if (xcp_vda_pad_init() != 0) {
        xcp_notify("XCP: scePadInit failed");
        return -1;
    }

    done = 1;
    return 0;
}

/*
 * Create the virtual pad and learn its handle.
 *
 * The order here is not cosmetic: bring-up first (see xcp_pad_setup_once),
 * then the kernel log, then AddDevice. Creating the device is what raises the
 * console's assignment prompt, so this is only ever called while a real
 * controller is present to feed - and thereby confirm - it.
 */
static int xcp_create_virtual_pad(xcp_vda_device *out)
{
    xcp_klog_watch watch;
    uint64_t       device_id;
    uint32_t       fw;

    if (g_add_attempts >= XCP_PAD_MAX_ATTEMPTS) {
        if (!g_gave_up_notified) {
            g_gave_up_notified = 1;
            printf(XCP_TAG "gave up after %d AddDevice attempts without the "
                           "kernel log naming a device; not creating more "
                           "(each one may have left an orphan). Replug the "
                           "controller to try again.\n", g_add_attempts);
            xcp_notify("XCP: could not create the virtual pad - see "
                       "AnyController.log");
        }
        return -1;
    }

    if (xcp_pad_setup_once() != 0) return -1;

    if (xcp_klog_watch_open(&watch) != 0) {
        xcp_notify("XCP: klog unavailable - no klog client, retry");
        printf(XCP_TAG "without klog the handle cannot be learned, and a device "
                       "we cannot address is worse than none. Not creating "
                       "one.\n");
        return -1;
    }

    fw = kernel_get_fw_version();

    xcp_klog_watch_drain(&watch);
    if (!xcp_klog_watch_probe(&watch, XCP_KLOG_PROBE_MS)) {
        printf(XCP_TAG "klog reader did not echo our marker within %d ms: the "
                       "device event may be missed. Close any other klog "
                       "client.\n", XCP_KLOG_PROBE_MS);
    }
    xcp_klog_watch_mark(XCP_TAG "marker add direct");
    printf(XCP_TAG "vda: direct AddDevice (type %d)\n",
           XCP_VDA_DEVICE_TYPE_DIRECT);
    g_add_attempts++;
    xcp_vda_add_device(XCP_VDA_USER_SELECT, XCP_VDA_DEVICE_TYPE_DIRECT, 1);
    device_id = xcp_klog_watch_wait_for_add(&watch, NULL, XCP_KLOG_WAIT_MS);

    if (!device_id && xcp_fw_is_1100(fw)) {
        printf(XCP_TAG "vda: direct AddDevice produced no klog event; trying "
                       "the FW 11.00 callsite patch fallback\n");
        if (xcp_pad_patch_vda() == 0) {
            xcp_klog_watch_drain(&watch);
            xcp_klog_watch_mark(XCP_TAG "marker add patched");
            printf(XCP_TAG "vda: patched AddDevice (type %d)\n",
                   XCP_VDA_DEVICE_TYPE_LEGACY);
            g_add_attempts++;
            xcp_vda_add_device(XCP_VDA_USER_SELECT,
                               XCP_VDA_DEVICE_TYPE_LEGACY, 0);
            device_id = xcp_klog_watch_wait_for_add(&watch, NULL,
                                                    XCP_KLOG_WAIT_MS);
        } else {
            printf(XCP_TAG "vda: callsite patch unavailable; no fallback for "
                           "this firmware\n");
        }
    } else if (!device_id) {
        printf(XCP_TAG "vda: no callsite patch for firmware %02X.%02X; direct "
                       "path did not produce a device\n",
               (unsigned)((fw >> 24) & 0xFFu),
               (unsigned)((fw >> 16) & 0xFFu));
    }

    xcp_klog_watch_close(&watch);

    if (!device_id) {
        printf(XCP_TAG "the kernel log never named our device; not creating one "
                       "this time.\n");
        return -1;
    }

    g_add_attempts = 0;
    xcp_vda_adopt(out, device_id);

    /*
     * AddDevice leaves the device ownerless, which is what puts the console's
     * "Who's using this controller?" prompt on screen. The login manager's own
     * way of answering that is
     *
     *     sceMbusBindDeviceWithUserId(virtualDeviceId, userId)
     *
     * but on this console a call to it issued right after AddDevice has not been
     * observed to return - the log stops at "device adopted" and the loop below
     * never runs. Until we know whether it blocks or faults (see the note in
     * PROGRESS.md), it stays off, and the prompt is answered by pressing a
     * button on the controller we are feeding: the system sees a button press on
     * the new device and assigns it, exactly as it would for a real pad.
     */
#define XCP_VDA_TRY_BIND 0
#if XCP_VDA_TRY_BIND
    printf(XCP_TAG "binding device 0x%llX to user 0x%08X...\n",
           (unsigned long long)out->device_id, (unsigned)XCP_VDA_USER_PRIMARY);
    if (xcp_vda_bind_device(out, XCP_VDA_USER_PRIMARY) != 0) {
        printf(XCP_TAG "mbus bind failed; the assignment prompt may stay up\n");
    }
#else
    printf(XCP_TAG "bind skipped: press a button on the controller to accept the "
                   "assignment prompt\n");
#endif

    return 0;
}

/* --------------------------------------------------------------------------- */

int main(int argc, char *argv[])
{
    xcp_vda_device      dev;
    xcp_usb_backend    *usb;
    void               *handle = NULL;
    xcp_controller_type type    = XCP_CTRL_NONE;
    xcp_controller_type previous_type = XCP_CTRL_NONE;
    uint64_t            last_scan = 0;
    uint64_t            last_try  = 0;
    uint64_t            last_alive_us = 0;
    int                 have_state = 0;
    int                 skip_first_report = 0;
    uint32_t            touchpad_prev = 0;
    int                 touchpad_latched = 0;
    int                 touchpad_passthrough = 0;
    uint64_t            touchpad_last_us = 0;
    int                 logged_insert = 0;
    int                 dead_opens = 0;
    int                 got_input = 0;
    uint64_t            open_us = 0;
    int                 guide_down = 0;
    unsigned            undecoded = 0;
    int                 undecoded_logged = 0;
    uint64_t            last_dump = 0;
    xcp_hid_map         hid_map, hid_defaults;
    xcp_hid_button_state hid_buttons = {0};
    int                 have_hid_map = 0;
    xcp_config          source_cfg;
    xcp_controller_type layout_previous_type = XCP_CTRL_NONE;
    xcp_pad_state       state;
    xcp_usb_device_info current_info;
    int                 have_info = 0;
    uint64_t            last_cfg_poll = 0;
    uint64_t            last_status = 0;
    uint32_t            reports_total = 0;
    uint32_t            connection_reports = 0;
    char                fw_text[16];
    char                ids_text[16];

    (void)argc;
    (void)argv;

    /*
     * The very first thing: a visible sign, on screen, that our code ran at all.
     * If this never appears, the ELF is not executing our main - a loader or
     * GoldHEN-version problem, not this payload's logic.
     */
    xcp_notify("XCP: payload running");

    /*
     * Open our own log first, before anything that can fail, so the file exists
     * even if the run stops early. Its absence afterwards is itself the finding:
     * it would mean this code never ran.
     */
    xcp_log_open();

    /*
     * Configuration before anything that depends on it, and never fatally:
     * a missing or corrupt file leaves the documented defaults in place and
     * the reason is visible in the status file and the log.
     */
    (void)xcp_runtime_init();

    {
        uint32_t fw = kernel_get_fw_version();

        printf("\n");
        printf(XCP_TAG "=============================================\n");
        printf(XCP_TAG "virtual-pad payload %s starting (built %s %s)\n",
               XCP_PAYLOAD_VERSION, __DATE__, __TIME__);
        printf(XCP_TAG "firmware %02X.%02X (raw 0x%08X)\n",
               (unsigned)((fw >> 24) & 0xFFu),
               (unsigned)((fw >> 16) & 0xFFu), (unsigned)fw);
        snprintf(fw_text, sizeof(fw_text), "%02X.%02X",
                 (unsigned)((fw >> 24) & 0xFFu),
                 (unsigned)((fw >> 16) & 0xFFu));
        printf(XCP_TAG "sizeof(OrbisPadData) = %u\n",
               (unsigned)sizeof(OrbisPadData));
        printf(XCP_TAG "log file: %s\n", XCP_PAYLOAD_LOG_PATH);
        printf(XCP_TAG "=============================================\n");
    }

    /* Bring USB up first: its listing is the diagnostic we want even if the
     * rest of the bring-up fails. */
    usb = xcp_usb_sceusbd_backend();
    if (usb && usb->init && usb->init(NULL) != XCP_USB_OK) {
        printf(XCP_TAG "sceUsbd init failed; the pad cannot be read\n");
        usb = NULL;
    }
    xcp_dump_usb(usb);

    /*
     * No virtual pad yet, and none until a real controller has opened *and*
     * sent its first valid report. An ownerless virtual device is exactly what
     * raises the assignment prompt, and a prompt with nothing attached to
     * answer it is a hung console. So the rule is: the virtual pad lives
     * exactly as long as the input source it stands in for, and only starts
     * once that source has proved it can speak.
     */
    memset(&dev, 0, sizeof(dev));
    dev.handle = -1;

    memset(&state, 0, sizeof(state));
    memset(&hid_map, 0, sizeof(hid_map));
    memset(&current_info, 0, sizeof(current_info));
    ids_text[0] = '\0';
    snprintf(fw_text, sizeof(fw_text), "unknown");
    xcp_build_source_cfg(XCP_CTRL_NONE, XCP_CTRL_NONE, &source_cfg);
    xcp_pad_state_centre_sticks(&state);

    for (;;) {
        uint64_t now = sceKernelGetProcessTime();

        /* --- configuration: re-read it when its bytes change ----------- */
        if (now - last_cfg_poll >= XCP_CONFIG_POLL_US) {
            last_cfg_poll = now;
            if (xcp_runtime_poll_config() == 1) {
                char rev[16];

                xcp_settings_format_revision(xcp_runtime_config_revision(),
                                             rev, sizeof(rev));
                /* Rebuild from the family defaults so AUTO keeps meaning
                 * "whatever this controller needs", then overlay the file. */
                printf(XCP_TAG "settings applied live (revision %s)\n", rev);
                xcp_notify("XCP: settings applied");
            }
            if (handle && have_info) {
                xcp_config previous_cfg = source_cfg;
                xcp_build_source_cfg(type, layout_previous_type, &source_cfg);
                xcp_runtime_apply_device_preset(current_info.vid, current_info.pid, &source_cfg);
                if (have_hid_map &&
                    (memcmp(previous_cfg.hid_button_map, source_cfg.hid_button_map,
                            sizeof(source_cfg.hid_button_map)) ||
                     memcmp(previous_cfg.hid_axis_map, source_cfg.hid_axis_map,
                            sizeof(source_cfg.hid_axis_map)))) {
                    hid_map = hid_defaults;
                    xcp_apply_hid_mapping(&hid_map, &source_cfg);
                    memset(&hid_buttons, 0, sizeof(hid_buttons));
                    xcp_pad_state_centre_sticks(&state);
                }
                if (!source_cfg.touchpad_chord && touchpad_latched) {
                    touchpad_latched = 0;
                    state.buttons &= ~XCP_BTN_TOUCHPAD;
                }
            }
        }

        /* --- status file for the companion app ------------------------- */
        if (now - last_status >= XCP_STATUS_INTERVAL_US) {
            xcp_runtime_status st;

            last_status = now;
            if (have_info) {
                snprintf(ids_text, sizeof(ids_text), "%04X:%04X",
                         (unsigned)current_info.vid,
                         (unsigned)current_info.pid);
            }
            memset(&st, 0, sizeof(st));
            st.version    = XCP_PAYLOAD_VERSION;
            st.build      = __DATE__ " " __TIME__;
            st.firmware   = fw_text;
            st.uptime_s   = (uint32_t)(now / 1000000ULL);
            st.controller = have_info ? xcp_controller_type_name(type) : "";
            st.ids        = have_info ? ids_text : "";
            st.pad        = dev.owned ? "ready" : (handle ? "pending" : "absent");
            st.reports    = reports_total;
            st.connection_reports = have_info ? connection_reports : 0;
            if (have_info && have_hid_map) {
                for (unsigned i = 0; i < hid_map.button_count; ++i)
                    if (hid_map.button[i].present) st.hid_buttons |= 1u << i;
                st.hid_pressed = hid_buttons.raw_pressed;
            }
            xcp_runtime_write_status(&st);
        }

        /* --- find the input source ------------------------------------- */
        if (!handle && usb &&
            now - last_scan >= xcp_rescan_interval(dead_opens)) {
            xcp_usb_device_info info;

            last_scan = now;
            if (xcp_usb_find(usb, NULL, XCP_CTRL_NONE, &info)) {
                xcp_controller_type opened_type = info.type;

                handle = usb->open(NULL, &info);
                if (!handle) {
                    printf(XCP_TAG "found %s but could not open it\n", info.name);
                } else {
                    have_hid_map = 0;
                    if (opened_type == XCP_CTRL_HID_GENERIC) {
                        if (!usb->get_hid_map ||
                            !usb->get_hid_map(NULL, handle, &hid_map)) {
                            printf(XCP_TAG "generic HID %s has no usable "
                                           "gamepad descriptor\n", info.name);
                            usb->close(NULL, handle);
                            handle = NULL;
                        } else {
                            have_hid_map = 1;
                        }
                    }
                }
                if (handle) {
                    /*
                     * The post-Switch face rotation is a Manba quirk, and the
                     * Manba reports itself as Microsoft's 045E:028E. Other
                     * pads that change mode (a GameSir T4 goes Switch -> its
                     * own 3537:1015 Xbox mode) are NOT rotated, and applying
                     * the workaround to them swaps their face buttons.
                     */
                    layout_previous_type = info.vid == XCP_VID_MICROSOFT
                                               ? previous_type : XCP_CTRL_NONE;
                    xcp_build_source_cfg(opened_type, layout_previous_type, &source_cfg);
                    xcp_runtime_apply_device_preset(info.vid, info.pid, &source_cfg);
                    if (have_hid_map) {
                        hid_defaults = hid_map;
                        xcp_apply_hid_mapping(&hid_map, &source_cfg);
                        memset(&hid_buttons, 0, sizeof(hid_buttons));
                    }
                    type = opened_type;
                    previous_type = opened_type;
                    current_info = info;
                    have_info = 1;
                    connection_reports = 0;
                    if (source_cfg.manba_post_switch_layout) {
                        printf(XCP_TAG "post-Switch Xbox face layout workaround "
                                       "active\n");
                    }
                    if (usb->start &&
                        usb->start(NULL, handle, type) != XCP_USB_OK) {
                        printf(XCP_TAG "start-up handshake for %s failed; the "
                                       "pad may stay silent\n", info.name);
                    }
                    last_alive_us = now;
                    have_state = 0;
                    got_input = 0;
                    open_us = now;
                    undecoded = 0;
                    undecoded_logged = 0;
                    guide_down = 0;
                    g_add_attempts = 0;
                    g_gave_up_notified = 0;
                    xcp_pad_state_centre_sticks(&state);
                    state.connected = 0;
                    /*
                     * An event-driven HID pad sends nothing until a button
                     * changes, so waiting for its first report means the
                     * console never shows the assignment prompt. Its report
                     * descriptor has already proved it is a gamepad: create
                     * the virtual pad now, centred, and let input follow.
                     */
                    if (type == XCP_CTRL_HID_GENERIC) {
                        state.connected = 1;
                        have_state = 1;
                    }
                    /*
                     * Only the Xbox drivers publish the synthetic all-neutral
                     * sample with 0x8000/0x7FFF sticks. A Switch first packet
                     * can already carry a held face button, so never drop that.
                     */
                    skip_first_report =
                        (type == XCP_CTRL_XBOX360 ||
                         type == XCP_CTRL_XBOXONE ||
                         type == XCP_CTRL_XBOX_SERIES);
                    xcp_capture_reset();
                    logged_insert = 0;
                    touchpad_latched = 0;
                    touchpad_prev = 0;
                    /*
                     * DualSense has a real touchpad button. Do not turn it into
                     * the Manba-style 250 ms macro latch: a held click must stay
                     * held until the pad releases it.
                     */
                    touchpad_passthrough =
                        (type == XCP_CTRL_DUALSENSE || type == XCP_CTRL_HID_GENERIC);
                    printf(XCP_TAG "input source ready: %s (%s)\n",
                           info.name, xcp_controller_type_name(type));
                }
            } else if (now - last_dump >= XCP_NO_DEVICE_DUMP_US) {
                /* The one-off dump at start-up often runs before the bus has
                 * settled and says "0 devices"; show what is there now. */
                last_dump = now;
                printf(XCP_TAG "no supported controller found; USB bus now:\n");
                xcp_dump_usb(usb);
            }
        }

        /* --- keep the virtual pad in step with the input source -------- */
        if (handle && have_state && !dev.owned &&
            now - open_us >= XCP_SETTLE_AFTER_OPEN_US &&
            now - last_try >= XCP_PAD_RETRY_INTERVAL_US) {
            last_try = now;
            if (xcp_create_virtual_pad(&dev) == 0) {
                xcp_notify("XCP: virtual pad ready");
            }
        }
        if (!handle && dev.owned) {
            printf(XCP_TAG "input source gone; removing the virtual pad so the "
                           "assignment prompt clears\n");
            xcp_vda_remove(&dev);
            have_state = 0;
            xcp_notify("XCP: controller lost, virtual pad removed");
        }

        /* --- read input ------------------------------------------------- */
        if (handle) {
            uint8_t report[XCP_USB_MAX_REPORT];
            size_t  len = 0;
            int     ret = usb->read(NULL, handle, report, sizeof(report), &len,
                                    XCP_READ_TIMEOUT_MS);

            if (ret == XCP_USB_OK) {
                int guide;

                last_alive_us = now;
                xcp_capture_report(report, len);
                /* The Xbox button has its own GIP message, not a bit in the
                 * 0x20 input report; without this the PS button never fires. */
                guide = (type == XCP_CTRL_XBOXONE ||
                         type == XCP_CTRL_XBOX_SERIES)
                            ? xcp_gip_guide_state(report, len) : -1;
                if (guide >= 0) {
                    guide_down = guide;
                    if (have_state) {
                        if (guide_down) state.buttons |= XCP_BTN_PS;
                        else            state.buttons &= ~XCP_BTN_PS;
                    }
                } else if (skip_first_report) {
                    /*
                     * The Xbox 360 driver publishes one synthetic report when
                     * the interface is opened: sticks at 0x8000/0x7FFF, which
                     * our signed decoder reads as full up-left. Feeding it made
                     * the assignment cursor jump once before the pad was even
                     * touched. Drop that first sample; the next real report is
                     * 16 ms away and is the one the user is actually sending.
                     */
                    skip_first_report = 0;
                    printf(XCP_TAG "ignoring the first report (driver init "
                                   "state)\n");
                } else {
                    int decoded = 0;

                    if (type == XCP_CTRL_HID_GENERIC) {
                        decoded = have_hid_map &&
                                  xcp_hid_decode_tracked(&hid_map, report, len, &state, &hid_buttons);
                    } else {
                        decoded = xcp_decode(type, report, len, &source_cfg,
                                             &state);
                    }
                    if (decoded) {
                        if (source_cfg.swap_shoulders) {
                            uint32_t pair = state.buttons & (XCP_BTN_L1 | XCP_BTN_R1);
                            state.buttons = (state.buttons & ~(XCP_BTN_L1 | XCP_BTN_R1)) |
                                            ((pair & XCP_BTN_L1) << 1) | ((pair & XCP_BTN_R1) >> 1);
                        }
                        if (source_cfg.swap_triggers) {
                            uint32_t pair = state.buttons & (XCP_BTN_L2 | XCP_BTN_R2);
                            state.buttons = (state.buttons & ~(XCP_BTN_L2 | XCP_BTN_R2)) |
                                            ((pair & XCP_BTN_L2) << 1) | ((pair & XCP_BTN_R2) >> 1);
                            uint8_t left = state.left_trigger;
                            state.left_trigger = state.right_trigger;
                            state.right_trigger = left;
                        }
                        if (guide_down) state.buttons |= XCP_BTN_PS;
                        /*
                         * The Manba's M-buttons are firmware macros: an
                         * "L3+R3" mapping arrives as a burst (L3, then
                         * L3+R3, then R3, then neither) instead of a held
                         * chord, so the raw chord is true for about one report
                         * and a game never sees the click. Latch it on the
                         * first chord and hold it while either stick click is
                         * still coming; the timeout is applied below, every
                         * iteration, so it releases on time even when the pad
                         * sends nothing at all.
                         */
                        if (!touchpad_passthrough &&
                            (state.buttons & XCP_BTN_TOUCHPAD)) {
                            touchpad_latched = 1;
                            touchpad_last_us = now;
                        } else if (!touchpad_passthrough &&
                                   (state.buttons & (XCP_BTN_L3 | XCP_BTN_R3))) {
                            touchpad_last_us = now;
                        }
                        have_state = 1;
                        got_input = 1;
                        reports_total++;
                        if (connection_reports < UINT32_MAX) ++connection_reports;
                        dead_opens = 0;
                    } else if (!got_input && !undecoded_logged &&
                               ++undecoded >= XCP_UNDECODED_LOG_AFTER) {
                        undecoded_logged = 1;
                        xcp_log_undecoded(type, report, len);
                    }
                }
                /* A report that does not decode is ignored on purpose: some pads
                 * interleave vendor messages with input reports. */
            } else if (ret == XCP_USB_NO_DATA) {
                /* A timed-out transfer means the endpoint is alive. An idle
                 * event-driven pad sends nothing until a button changes, and a
                 * single error after a long idle must not read as "gone". */
                last_alive_us = now;
            } else if (ret == XCP_USB_DISCONNECT || ret == XCP_USB_SOURCE_REMOVED) {
                /*
                 * One failed transfer is not a removal. This pad - and the
                 * system's own driver, which also wants it - hiccups, and
                 * tearing the virtual pad down and back up on every hiccup is
                 * what made the console thrash through device ids. Only believe
                 * the source is gone once nothing has decoded for a full second.
                 */
                if (ret == XCP_USB_SOURCE_REMOVED || now - last_alive_us > XCP_INPUT_DEAD_US) {
                    printf(XCP_TAG "input source really gone (no successful "
                                   "transfer for %u ms)\n",
                           (unsigned)((now - last_alive_us) / 1000));
                    if (!got_input && now - open_us < XCP_DEAD_OPEN_WINDOW_US) {
                        dead_opens++;
                        if (dead_opens == 3) {
                            xcp_notify("XCP: controller opens but sends no "
                                       "data - see AnyController.log");
                        }
                    } else {
                        dead_opens = 0;
                    }
                    usb->close(NULL, handle);
                    handle     = NULL;
                    have_state = 0;
                    have_info  = 0;
                    touchpad_latched = 0;
                    touchpad_prev = 0;
                }
            }
        }

        /*
         * Touchpad-click release, evaluated every iteration rather than only
         * when a report arrives, so it cannot stick if the pad goes quiet right
         * after a click. While latched, L3/R3 are masked out of the sample so a
         * macro that emits them alongside the chord does not also fire them.
         */
        if (touchpad_latched &&
            now - touchpad_last_us > XCP_TOUCHPAD_HOLD_US) {
            touchpad_latched = 0;
        }
        if (have_state) {
            if (touchpad_latched) {
                state.buttons &= ~(XCP_BTN_L3 | XCP_BTN_R3);
                state.buttons |= XCP_BTN_TOUCHPAD;
            } else if (!touchpad_passthrough) {
                state.buttons &= ~XCP_BTN_TOUCHPAD;
            }
            if (!touchpad_passthrough &&
                touchpad_latched != (int)touchpad_prev) {
                touchpad_prev = (uint32_t)touchpad_latched;
                printf(XCP_TAG "touchpad click %s\n",
                       touchpad_latched ? "down" : "up");
            }
        }

        if (dev.owned) {
            xcp_pad_state output;
            if (have_state) {
                output = state;
                output.buttons = xcp_remap_buttons(state.buttons, source_cfg.button_map);
            }
            int32_t ins = xcp_vda_insert_state(&dev, have_state ? &output : NULL);

            /* Report the first fed sample once, so the log proves whether the
             * virtual pad accepts data at all - the whole point of this run. */
            if (!logged_insert && have_state) {
                printf(XCP_TAG "first InsertData(handle=0x%08X) = 0x%08X\n",
                       (unsigned)dev.handle, (unsigned)ins);
                logged_insert = 1;
            }
        }

        /* The idle rate is a setting: on a console that is busy with a game the
         * 16 ms default is invisible, and a pad that opens but stays silent
         * costs less if this is raised. */
        sceKernelUsleep(have_state
                            ? XCP_POLL_INTERVAL_US
                            : (uint32_t)xcp_runtime_settings()->idle_poll_ms *
                                  1000u);
    }
}
