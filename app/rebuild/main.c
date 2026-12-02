#include <stdbool.h>
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/SystemService.h>
#include <stdlib.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include "gfx.h"
#include "platform.h"
#include "ui_layout.h"
#include "brand_logo.h"
#include "button_glyphs.h"
#include "update.h"
#include <sys/stat.h>
#include <errno.h>

enum {
    Width = 1280,
    Height = 720,
    BufferStride = 0x400000,
    MemorySize = 2 * BufferStride
};

static unsigned session_id, sequence;
static bool disk_log_error;

enum { History = 96 };
static char history[History][200];
static int menu_row;
static bool support;
static bool editing;
static bool installer;
static bool quit_dialog;
static bool output_test, light_changed;
static uint64_t rumble_until;
static unsigned light_choice;
static unsigned output_slot;
static int output_handle = -1, output_user;
static bool output_owned, output_connected;
static unsigned output_buttons;
static uint64_t output_sample_after;
static char output_note[128];
static int install_action = -1;
static int install_focus;
static xcp_update_info reviewed_update;
static bool checking_update;
static int autorun;
static bool payload_present, heartbeat_recent;
static const char *install_note = "";
const char *install_payload(bool restore);
int autorun_state(void);
const char *autorun_change(bool enable);
void editor_open(const char *ids, unsigned hid_mask);
bool editor_input(int move, uint32_t pressed, const uint8_t *axes);
void editor_draw(gfx_target *target);
static char export_note[160];
/* A held direction repeats after 360 ms, then at 100 ms. Wall-clock
   timing avoids tying navigation speed to drawing or disk I/O. */
typedef struct { int dir; uint64_t next; } NavRepeat;
static int nav_step(NavRepeat *state, int dir, uint64_t now)
{
    if (dir != state->dir) {
        state->dir=dir; state->next=now+360000;
        return dir;
    }
    if (dir && now>=state->next) { state->next=now+100000; return dir; }
    return 0;
}
static const char *const actions[] = {"Payload diagnostics", "Controller tester", "Export support report", "Input settings", "Install and restore"};
enum { SectionCount = sizeof(ui_tabs) / sizeof(ui_tabs[0]) };

static void log_result(const char *step, int result)
{
    char *line = history[sequence % History];
    ++sequence;
    snprintf(line, 200, "{\"schema\":1,\"session\":%u,\"seq\":%u,\"mono_us\":%llu,\"event\":\"%s\",\"value\":%d}\n",
             session_id, sequence, (unsigned long long)sceKernelGetProcessTime(), step, result);
    FILE *log = fopen("/data/AnyController.rebuild.jsonl", "a");
    if (!log) { disk_log_error = true; return; }
    long end = fseek(log, 0, SEEK_END) == 0 ? ftell(log) : -1;
    if (end < 0) {
        fclose(log);
        disk_log_error = true;
        return;
    }
    if (end + (long)strlen(line) > 1024 * 1024) {
        fclose(log);
        if (rename("/data/AnyController.rebuild.jsonl", "/data/AnyController.rebuild.previous.jsonl") != 0) {
            disk_log_error = true;
            return;
        }
        log = fopen("/data/AnyController.rebuild.jsonl", "w");
        if (!log) { disk_log_error = true; return; }
    }
    if (fputs(line, log) < 0) disk_log_error = true;
    if (fclose(log)) disk_log_error = true;
}

static void stop_rumble(int handle)
{
    if (rumble_until) {
        const OrbisPadVibeParam off = {0,0};
        log_result("output.rumble.stop", scePadSetVibration(handle, &off));
        rumble_until = 0;
    }
}

static void release_output(void)
{
    if (output_handle >= 0) {
        stop_rumble(output_handle);
        if (light_changed)
            log_result("output.light.reset", scePadResetLightBar(output_handle));
        if (output_owned) scePadClose(output_handle);
    }
    output_handle = -1;
    light_changed = false;
    rumble_until = 0;
    output_owned = output_connected = false;
    output_buttons = 0;
    output_sample_after = 0;
}

static int user_at_slot(unsigned slot)
{
    OrbisUserServiceLoginUserIdList users;
    if (!slot || slot > ORBIS_USER_SERVICE_MAX_LOGIN_USERS ||
        sceUserServiceGetLoginUserIdList(&users) < 0) return -1;
    return users.userId[slot-1];
}

static void select_output(unsigned slot, int menu_handle)
{
    release_output();
    output_slot = slot;
    output_note[0] = 0;
    light_choice = 0;
    if (!slot) {
        output_handle = menu_handle;
        return;
    }
    output_user = user_at_slot(slot);
    if (output_user <= 0) {
        strcpy(output_note,"No signed-in user in this slot.");
        return;
    }
    output_handle = scePadGetHandle(output_user,0,0);
    if (output_handle < 0) {
        output_handle = scePadOpen(output_user,0,0,NULL);
        output_owned = output_handle >= 0;
    }
    if (output_handle < 0)
        snprintf(output_note,sizeof(output_note),"Pad unavailable (0x%08X).",(unsigned)output_handle);
}

static void sample_output(int menu_handle, uint64_t now, bool immediate)
{
    if (!immediate && now < output_sample_after) return;
    output_sample_after = now + 100000;
    if (output_slot && output_handle >= 0 && user_at_slot(output_slot) != output_user) {
        release_output();
        strcpy(output_note,"Login slot changed. Select it again.");
        return;
    }
    if (!output_slot && output_handle != menu_handle) select_output(0,menu_handle);
    OrbisPadData sample = {0};
    int rc = output_handle < 0 ? output_handle : scePadReadState(output_handle,&sample);
    output_connected = rc >= 0 && sample.connected;
    output_buttons = output_connected ? sample.buttons : 0;
    if (rc < 0 && output_handle >= 0) {
        release_output();
        snprintf(output_note,sizeof(output_note),"Pad read failed (0x%08X). Reselect the target.",(unsigned)rc);
        return;
    }
    if (!output_connected && output_handle >= 0) {
        stop_rumble(output_handle);
        if (light_changed)
            log_result("output.light.reset",scePadResetLightBar(output_handle));
        light_changed = false;
    }
}

static void output_input(int menu_handle, uint32_t pressed, uint64_t now)
{
    if (pressed & PAD_CIRCLE) {
        release_output();
        output_test = false;
        return;
    }
    if (pressed & (PAD_L1 | PAD_R1)) {
        unsigned total = ORBIS_USER_SERVICE_MAX_LOGIN_USERS + 1;
        unsigned step = pressed & PAD_R1 ? 1 : total - 1;
        select_output((output_slot + step) % total,menu_handle);
        return;
    }
    sample_output(menu_handle,now,(pressed & (PAD_CROSS | PAD_SQUARE | PAD_TRIANGLE)) != 0);
    if (rumble_until && now >= rumble_until) stop_rumble(output_handle);
    if (!output_connected) return;
    int handle = output_handle;
    int result;
    const char *action;
    if (pressed & PAD_CROSS) {
        const OrbisPadVibeParam pulse = {80,48};
        result = scePadSetVibration(handle, &pulse);
        if (result >= 0) rumble_until = now + 350000;
        action = "output.rumble.start";
    } else if (pressed & PAD_SQUARE) {
        static const OrbisPadColor colors[] = {{190,40,240,0},{32,140,255,0},{60,218,125,0}};
        OrbisPadColor next = colors[light_choice];
        result = scePadSetLightBar(handle, &next);
        if (result >= 0) {
            light_changed = true;
            light_choice = (light_choice + 1) % (sizeof(colors) / sizeof(colors[0]));
        }
        action = "output.light.set";
    } else if (pressed & PAD_TRIANGLE) {
        result = scePadResetLightBar(handle);
        if (result >= 0) light_changed = false;
        action = "output.light.reset";
    } else return;

    log_result(action, result);
    if (result < 0)
        snprintf(output_note,sizeof(output_note),"Console rejected the command (0x%08X).",(unsigned)result);
    else
        strcpy(output_note,"Command accepted. Check whether the controller responds.");
}

static int open_pad(void)
{
    OrbisUserServiceInitializeParams params = { ORBIS_KERNEL_PRIO_FIFO_NORMAL };
    int user;
    int rc = sceUserServiceInitialize(&params);
    log_result("user service init", rc);

    rc = sceUserServiceGetInitialUser(&user);
    log_result("initial user", rc);
    if (rc < 0) return rc;

    rc = scePadInit();
    log_result("pad init", rc);

    rc = scePadOpen(user, 0, 0, NULL);
    log_result("pad open", rc);
    return rc;
}

static bool diagnostics;
static char transport[1600];
void transport_summary(char *out, size_t cap);
enum { DiagnosticsGuide, DiagnosticsIntegrity, DiagnosticsTransport, DiagnosticsPlayers, DiagnosticsPageCount };
static unsigned diagnostics_page;
typedef struct {
    bool signed_in, connected;
    int result;
    unsigned buttons;
} LoginSlot;
static LoginSlot login_slots[ORBIS_USER_SERVICE_MAX_LOGIN_USERS];
static int player_list_result;

static void inspect_players(void)
{
    OrbisUserServiceLoginUserIdList users;
    memset(login_slots,0,sizeof(login_slots));
    player_list_result = sceUserServiceGetLoginUserIdList(&users);
    if (player_list_result < 0) return;
    for (unsigned i = 0; i < ORBIS_USER_SERVICE_MAX_LOGIN_USERS; ++i) {
        int user = users.userId[i];
        if (user == ORBIS_USER_SERVICE_USER_ID_INVALID || user <= 0) continue;
        LoginSlot *slot = &login_slots[i];
        slot->signed_in = true;
        int handle = scePadGetHandle(user,0,0);
        bool temporary = handle < 0;
        if (temporary) handle = scePadOpen(user,0,0,NULL);
        if (handle < 0) { slot->result = handle; continue; }
        OrbisPadData data = {0};
        slot->result = scePadReadState(handle,&data);
        slot->connected = slot->result >= 0 && data.connected;
        if (slot->connected) slot->buttons = data.buttons;
        if (temporary) scePadClose(handle);
    }
}
static char payload_heartbeat[160];
static bool guide_recent, guide_device, guide_report_count_known, guide_reports, guide_pad;
typedef struct {
    unsigned samples, buttons_seen, disconnects;
    bool connected;
    unsigned char low[6], high[6];
} InputSweep;
static InputSweep sweep;
static void observe_input(const OrbisPadData *pad)
{
    sweep.connected = true;
    unsigned char axes[] = {pad->leftStick.x, pad->leftStick.y, pad->rightStick.x,
                            pad->rightStick.y, pad->analogButtons.l2, pad->analogButtons.r2};
    for (unsigned i=0; i<6; ++i) {
        if (!sweep.samples || axes[i]<sweep.low[i]) sweep.low[i]=axes[i];
        if (!sweep.samples || axes[i]>sweep.high[i]) sweep.high[i]=axes[i];
    }
    if (sweep.samples<0xffffffffu) ++sweep.samples;
    sweep.buttons_seen |= pad->buttons;
}
static char actual[65], expected[65], recorded_size[40], observed_size[40];
static char installed_version[64], reported_version[64];
static const char *verdict;

extern void xcp_sha256_hex(const void *, int, char *);

static void read_field(const char *path, const char *key, char *out, size_t cap)
{
    FILE *file = fopen(path, "rb");
    char line[256];
    size_t length = strlen(key);
    out[0] = 0;
    if (!file) return;
    while (fgets(line, sizeof(line), file)) {
        if (strncmp(line, key, length) || line[length] != '=') continue;
        char *value = line + length + 1;
        value[strcspn(value, "\r\n")] = 0;
        if (strlen(value) < cap) strcpy(out, value);
        break;
    }
    fclose(file);
}

static bool payload_status_recent(void)
{
    struct stat status;
    time_t now = time(NULL);
    return now != (time_t)-1 && stat("/data/AnyController.status", &status) == 0 &&
           now >= status.st_mtime && now - status.st_mtime <= 8;
}

static void refresh_home(void)
{
    struct stat payload;
    payload_present = stat("/data/payloads/AnyController.elf", &payload) == 0 &&
                      S_ISREG(payload.st_mode);
    heartbeat_recent = payload_status_recent();
}


enum PayloadField {
    StatusSchema, StatusFirmware, StatusDevice, StatusReports, StatusUptime,
    StatusConnectionReports, StatusVersion, StatusBuild, StatusConfigRev,
    StatusConfigState, StatusPad, StatusFieldCount
};
static const char *const status_keys[] = {
    "schema", "firmware", "ids", "reports", "uptime_s", "connection_reports",
    "version", "build", "config_rev", "config_state", "pad"
};
static const char *const status_charsets[] = {
    "0123456789", "0123456789.", "0123456789ABCDEFabcdef:", "0123456789",
    "0123456789", "0123456789",
    "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ._+-",
    "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ :._+-",
    "0123456789ABCDEFabcdef", "abcdefghijklmnopqrstuvwxyz_", "abcdefghijklmnopqrstuvwxyz_"
};
static char status_values[StatusFieldCount][40];
static long status_age_seconds;
static bool status_readable;

static void inspect_status(void)
{
    const char *path = "/data/AnyController.status";
    struct stat status;
    time_t now = time(NULL);
    status_age_seconds = -1;
    status_readable = false;
    memset(status_values,0,sizeof(status_values));
    bool have_time = now != (time_t)-1 && stat(path,&status) == 0 && now >= status.st_mtime;
    FILE *file = fopen(path,"rb");
    if (!file) return;
    char line[256];
    bool complete = true;
    while (fgets(line,sizeof(line),file)) {
        bool previous_complete = complete;
        char *end = strchr(line,'\n');
        complete = end != NULL;
        if (!previous_complete || !complete) continue;
        *end = 0;
        if (end > line && end[-1] == '\r') end[-1] = 0;
        char *value = strchr(line,'=');
        if (!value) continue;
        *value++ = 0;
        size_t length = strlen(value);
        if (!length || length >= sizeof(status_values[0])) continue;
        for (size_t i = 0; i < StatusFieldCount; ++i) {
            if (!strcmp(line,status_keys[i]) && strspn(value,status_charsets[i]) == length)
                memcpy(status_values[i],value,length+1);
        }
    }
    status_readable = !ferror(file);
    fclose(file);
    if (!status_readable) memset(status_values,0,sizeof(status_values));
    else if (have_time) status_age_seconds = (long)(now - status.st_mtime);
}

static void inspect_payload(void)
{
    transport_summary(transport, sizeof(transport));
    inspect_status();
    const char *device = status_values[StatusDevice];
    const char *reports = status_values[StatusReports];
    const char *connection_reports = status_values[StatusConnectionReports];
    const char *pad_state = status_values[StatusPad];
    guide_recent = status_readable && status_age_seconds >= 0 && status_age_seconds <= 8;
    guide_device = guide_recent && strlen(device) == 9 && device[4] == ':' &&
                   strspn(device,"0123456789ABCDEFabcdef") == 4 &&
                   strspn(device + 5,"0123456789ABCDEFabcdef") == 4;
    guide_report_count_known = guide_device && connection_reports[0];
    guide_reports = guide_report_count_known &&
                    connection_reports[strspn(connection_reports,"0")] != 0;
    guide_pad = guide_recent && !strcmp(pad_state,"ready");
    snprintf(payload_heartbeat, sizeof(payload_heartbeat),
             "%s | Device %s | Reports %s | Virtual pad %s",
             guide_recent ? "Recent status" : "No recent status",
             device[0] ? device : "-", reports[0] ? reports : "-", pad_state[0] ? pad_state : "-");
    const char *manifest = "/data/AnyController.installed";
    read_field(manifest, "version", installed_version, sizeof(installed_version));
    read_field(manifest, "size", recorded_size, sizeof(recorded_size));
    read_field(manifest, "sha256", expected, sizeof(expected));
    snprintf(reported_version,sizeof(reported_version),"%s",status_values[StatusVersion]);
    actual[0] = observed_size[0] = 0;
    FILE *file = fopen("/data/payloads/AnyController.elf", "rb");
    verdict = "Payload file unavailable";
    if (!file) { log_result(verdict, -1); return; }
    static unsigned char bytes[1024 * 1024];
    size_t n = fread(bytes, 1, sizeof(bytes), file);
    int extra = fgetc(file);
    if (ferror(file)) verdict = "Payload read failed";
    else if (extra != EOF) verdict = "Payload exceeds 1 MiB";
    else {
        snprintf(observed_size, sizeof(observed_size), "%u", (unsigned)n);
        xcp_sha256_hex(bytes, (int)n, actual);
        if (strlen(expected) != 64 || !recorded_size[0]) verdict = "Manifest missing or incomplete";
        else if (strcmp(observed_size, recorded_size)) verdict = "File size mismatch";
        else if (strcmp(actual, expected)) verdict = "SHA-256 mismatch";
        else verdict = "Size and SHA-256 match";
    }
    fclose(file);
    log_result(verdict, (int)n);
}
static bool section(FILE *f, const char *name, const char *data)
{
    char digest[65];
    size_t size = strlen(data);
    xcp_sha256_hex(data, (int)size, digest);
    return fprintf(f, "SECTION %s %u %s\n", name, (unsigned)size, digest) >= 0 &&
           fwrite(data, 1, size, f) == size;
}

static void export_report(void)
{
    static char timeline[History * 200 + 1];
    char summary[768], path[128], temp[140];
    size_t used = 0;
    inspect_payload();
    unsigned first = sequence > History ? sequence - History : 0;
    for (unsigned i = first; i < sequence; ++i) {
        const char *line = history[i % History];
        size_t length = strlen(line);
        memcpy(timeline + used, line, length);
        used += length;
    }
    timeline[used] = 0;
    FILE *payload = fopen("/data/AnyController.log", "rb");
    long log_bytes = -1;
    if (payload) {
        if (!fseek(payload, 0, SEEK_END)) log_bytes = ftell(payload);
        fclose(payload);
    }
    snprintf(summary, sizeof(summary),
             "Session: %u\nBuild: %s %s\nIntegrity: %s\nObserved size: %s\nObserved SHA-256: %s\nPayload log bytes (-1 = unavailable): %ld\nFirst included event: %u\nRecent status: %s\nUSB device reported: %s\nDecoded reports: %s\nVirtual pad ready: %s\nGame input and player assignment: manual check\n",
             session_id, __DATE__, __TIME__, verdict, observed_size, actual, log_bytes, first + 1,
             guide_recent ? "yes" : "no", guide_recent ? (guide_device ? "yes" : "no") : "unknown",
             guide_report_count_known ? (guide_reports ? "yes" : "no") : "unknown",
             guide_recent ? (guide_pad ? "yes" : "no") : "unknown");
    strcpy(export_note, "Could not save report. Check free space and try again.");
    if (mkdir("/data/AnyController", 0755) && errno != EEXIST) return;
    if (mkdir("/data/AnyController/support", 0755) && errno != EEXIST) return;
    snprintf(path, sizeof(path), "/data/AnyController/support/%u-%u.xcpdiag", session_id, sequence);
    snprintf(temp, sizeof(temp), "%s.tmp", path);
    FILE *out = fopen(temp, "wb");
    if (!out) return;
    char snapshot[768];
    snprintf(snapshot,sizeof(snapshot),"Source: last saved payload status\nstatus_readable=%s\nstatus_age_seconds=%ld\n",
             status_readable ? "yes" : "no",status_age_seconds);
    for (size_t i = 0; i < StatusFieldCount; ++i) {
        size_t used_bytes = strlen(snapshot);
        const char *field = status_values[i];
        snprintf(snapshot+used_bytes,sizeof(snapshot)-used_bytes,"%s=%s\n",
                 status_keys[i],field[0] ? field : "unknown");
    }
    char sweep_text[512];
    snprintf(sweep_text,sizeof(sweep_text),"Source: Companion navigation controller\nSamples: %u\nButtons observed: %08X\nDisconnects during test: %u\n",sweep.samples,sweep.buttons_seen,sweep.disconnects);
    const char *axis_names[]={"LX","LY","RX","RY","L2","R2"};
    for(unsigned i=0;sweep.samples && i<6;++i) {
        size_t pos=strlen(sweep_text);
        snprintf(sweep_text+pos,sizeof(sweep_text)-pos,"%s: %u..%u\n",axis_names[i],sweep.low[i],sweep.high[i]);
    }
    bool ok = fputs("XCPDIAG 1\n", out) >= 0 && section(out, "summary.txt", summary) &&
              section(out, "tester.txt", sweep_text) &&
              section(out, "companion.jsonl", timeline) && section(out, "payload.txt", snapshot) &&
              section(out, "transport.txt", transport) &&
              fputs("END\n", out) >= 0;
    if (fclose(out)) ok = false;
    if (!ok || rename(temp, path)) { remove(temp); return; }
    snprintf(export_note, sizeof(export_note), "Saved: %s", path);
}

static void draw_stick(gfx_target *t, int cx, int cy, unsigned x, unsigned y)
{
    const int radius = 62;
    gfx_circle_outline(t,cx,cy,radius,2,C_LINE_3);
    gfx_hline(t,cx-radius+1,cy,2*radius-2,C_LINE);
    gfx_rect(t,cx,cy-radius+1,1,2*radius-2,C_LINE);
    int dx = (int)x-128, dy = (int)y-128;
    gfx_circle(t,cx+dx*40/128,cy+dy*40/128,7,C_ACCENT_HI);
}

static void draw_trigger(gfx_target *t, int x, int y, const char *label, unsigned value)
{
    const int width = 528;
    gfx_textf(t,F_BODYB,x,y,C_TEXT,"%s   %3u / 255",label,value);
    gfx_rrect(t,x,y+32,width,8,4,C_LINE);
    int filled = (int)(value*width/255);
    if (filled >= 8) gfx_rrect(t,x,y+32,filled,8,4,C_INFO);
    else if (filled) gfx_rect(t,x,y+32,filled,8,C_INFO);
}

static void draw_tester(gfx_target *t, const OrbisPadData *pad, int read_result)
{
    ui_title(t,"Live controller input","Move the sticks, squeeze the triggers and press each button.");
    gfx_rrect(t,64,232,552,224,16,C_SURFACE);
    gfx_rrect(t,640,232,576,224,16,C_SURFACE);
    gfx_text(t,F_CARD,88,254,C_TEXT,"Analog sticks");
    gfx_text(t,F_CARD,664,254,C_TEXT,"Analog triggers");
    if (read_result < 0 || !pad->connected) {
        if (read_result < 0)
            gfx_textf(t,F_BODYB,88,312,C_WARN,"Controller read error 0x%08X",(unsigned)read_result);
        else
            gfx_text(t,F_BODYB,88,312,C_WARN,"Waiting for controller.");
    } else {
        draw_stick(t,145,348,pad->leftStick.x,pad->leftStick.y);
        draw_stick(t,405,348,pad->rightStick.x,pad->rightStick.y);
        char coords[64];
        snprintf(coords,sizeof(coords),"Left   %3u / %3u",pad->leftStick.x,pad->leftStick.y);
        gfx_text(t,F_BODY,88,419,C_TEXT,coords);
        snprintf(coords,sizeof(coords),"Right   %3u / %3u",pad->rightStick.x,pad->rightStick.y);
        gfx_text(t,F_BODY,348,419,C_TEXT,coords);
        draw_trigger(t,664,312,"L2",pad->analogButtons.l2);
        draw_trigger(t,664,377,"R2",pad->analogButtons.r2);
    }

    static const char *const labels[] = {"L3","R3","Options","Up","Right","Down","Left","L2","R2","L1","R1","Triangle","Circle","Cross","Square"};
    static const uint32_t *const face_glyphs[] = {ui_glyph_triangle,ui_glyph_circle,ui_glyph_cross,ui_glyph_square};
    gfx_rrect(t,64,480,1152,124,16,C_SURFACE);
    unsigned mask = read_result >= 0 && pad->connected ? pad->buttons : 0;
    gfx_textf(t,F_BODYB,88,497,C_TEXT,"Digital inputs    |    Buttons %08X",mask);
    gfx_text_right(t,F_SMALL,1192,501,C_TEXT_DIM,"Underline indicates input seen in this test");
    for (unsigned i=0; i<15; ++i) {
        int x=88+74*(int)i;
        bool down=(mask & (2u<<i)) != 0;
        gfx_rrect(t,x,530,68,57,8,down ? C_SEL_2 : C_SURFACE_2);
        gfx_rrect_outline(t,x,530,68,57,8,down ? 2 : 1,down ? C_ACCENT_HI : C_LINE);
        const uint32_t *glyph = i >= 11 ? face_glyphs[i-11] : button_glyphs[i];
        gfx_blit_rgba(t,x+22,532,24,24,glyph,32,32);
        gfx_text_center(t,F_SMALL,x+34,559,down ? C_TEXT : C_TEXT_DIM,labels[i]);
        if (sweep.buttons_seen & (2u<<i)) gfx_hline(t,x+8,582,52,C_ACCENT_HI);
    }
    ui_help(t,64,"Circle","Hold to go back");
    ui_help(t,290,"Square","Hold to reset ranges");
    ui_help(t,650,"Options + Circle","Back");
}
static void dashboard(gfx_target *t, bool connected)
{
    static const char *const descriptions[] = {
        "Check the installed file, review connection status, and inspect recent USB events.",
        "Move each stick, squeeze the triggers and check every button.",
        "Collect recent events and input ranges for a local support report.",
        "Adjust deadzones, swap buttons and manage device presets.",
        "Install the bundled ELF, restore a backup or review a signed update."
    };
    static const char *const headings[] = {
        "A clear view of your payload.", "Check every input.",
        "Share a support report.", "Configure your inputs.", "Manage the payload."
    };
    static const char *const buttons[] = {
        "Open diagnostics", "Open tester", "Review report", "Open settings", "Open installation"
    };
    static const char *const categories[] = {
        "PAYLOAD HEALTH", "CONTROLLER TOOLS", "SUPPORT", "INPUT SETTINGS", "INSTALLATION"
    };
    ui_title(t,actions[menu_row],descriptions[menu_row]);
    gfx_rrect(t,64,232,744,372,16,C_SURFACE);
    gfx_rrect(t,832,232,384,372,16,C_SURFACE);
    gfx_text(t,F_MICRO,88,260,C_TEXT_DIM,categories[menu_row]);
    gfx_text(t,F_TITLE,88,300,C_TEXT,headings[menu_row]);
    gfx_text_wrap(t,F_BODY,88,355,640,2,C_TEXT_DIM,descriptions[menu_row]);
    if (menu_row == 1)
        gfx_text(t,F_BODY,88,450,C_TEXT_DIM,"Triangle opens the vibration and light test.");
    ui_button(t,88,524,256,buttons[menu_row],true,false);

    gfx_text(t,F_CARD,856,260,C_TEXT,menu_row == 2 ? "Report contents" : menu_row == 1 ? "Ready to test" : "Session");
    gfx_hline(t,856,310,336,C_LINE);
    if (menu_row == 2) {
        gfx_text(t,F_SMALL,856,339,C_TEXT_DIM,"System");
        gfx_text(t,F_CARD,856,365,C_TEXT,"Build and payload health");
        gfx_text(t,F_SMALL,856,414,C_TEXT_DIM,"Controller");
        gfx_text(t,F_CARD,856,440,C_TEXT,"Inputs & USB events");
        gfx_text(t,F_BODY,856,522,C_TEXT_DIM,"Saved locally to");
        gfx_text(t,F_BODY,856,550,C_TEXT_DIM,"/data/AnyController/support/");
    } else {
        gfx_text(t,F_SMALL,856,339,C_TEXT_DIM,"Menu controller");
        gfx_text(t,F_CARD,856,365,connected ? C_OK : C_WARN,connected ? "Connected" : "Waiting for controller");
        if (menu_row == 1) {
            gfx_text(t,F_SMALL,856,414,C_TEXT_DIM,"Input monitoring");
            gfx_text(t,F_CARD,856,440,C_TEXT,connected ? "Ready" : "Waiting for controller");
            gfx_text(t,F_BODY,856,522,C_TEXT_DIM,"Hold Circle to leave the live test.");
        } else {
            gfx_text(t,F_SMALL,856,414,C_TEXT_DIM,"Payload");
            gfx_text(t,F_CARD,856,440,heartbeat_recent ? C_OK : C_TEXT,
                     heartbeat_recent ? "Recent status received" : payload_present ? "Installed" : "Not installed");
            gfx_text(t,F_BODY,856,522,C_TEXT_DIM,payload_present ? "Check status in Diagnostics." : "Open Installation to get started.");
        }
    }
    ui_help(t,64,"Cross","Select");
    ui_help(t,232,"L1 / R1","Switch tab");
    if (menu_row == 1) ui_help(t,500,"Triangle","Vibration and light");
    else ui_help(t,500,"D-pad / Stick","Switch tab");
    ui_help(t,928,"Options","Quit");
}

static void draw_installation(gfx_target *t)
{
    const char *run = autorun < 0 ? "Configuration unavailable" : autorun ? "Enabled" : "Disabled";
    if (install_action >= 0) {
        const char *question = install_action == 0 ? "Install the bundled ELF?" :
                               install_action == 1 ? "Restore the backup ELF?" :
                               install_action == 3 ? "Install the verified USB update?" :
                               install_action == 4 ? "Install the verified network update?" :
                               autorun == 1 ? "Disable GoldHEN AutoRun?" : "Enable GoldHEN AutoRun?";
        ui_title(t,"Confirm installation","Review the change before applying it.");
        gfx_rrect(t,268,244,744,344,16,C_SURFACE_2);
        gfx_rrect_outline(t,268,244,744,344,16,2,C_LINE_2);
        gfx_text(t,F_MICRO,300,273,C_TEXT_DIM,"INSTALLATION");
        gfx_text(t,F_TITLE,300,309,C_TEXT,question);
        gfx_text(t,F_BODY,300,363,C_TEXT_DIM,"Changes take effect when the payload next starts.");
        if (install_action == 3 || install_action == 4) {
            gfx_textf(t,F_BODY,300,391,C_TEXT_DIM,"Signed release %u   Size %u bytes",
                      (unsigned)reviewed_update.sequence,(unsigned)reviewed_update.length);
            gfx_textf(t,F_SMALL,300,431,C_TEXT_DIM,"SHA-256: %s",reviewed_update.sha256);
        } else {
            gfx_text(t,F_BODY,300,391,C_TEXT_DIM,install_action == 2 ?
                     "This changes how GoldHEN starts AnyController." :
                     install_action == 1 ? "The recovery file will become active." :
                     "The current payload is kept as a recovery file.");
            gfx_textf(t,F_BODY,300,445,C_TEXT_DIM,"GoldHEN AutoRun: %s",run);
        }
        ui_button(t,300,500,256,install_action == 0 ? "Confirm install" : "Confirm",true,false);
        gfx_blit_rgba(t,594,512,32,32,ui_glyph_circle,32,32);
        gfx_text(t,F_BODY,640,518,C_TEXT_DIM,"Back");
        ui_help(t,64,"Cross","Confirm");
        ui_help(t,232,"Circle","Cancel");
        return;
    }

    static const char *const labels[] = {"Install bundled", "Restore backup", "Check online", "Review USB"};
    ui_title(t,"Installation","Install, restore or review a signed update.");
    gfx_rrect(t,64,232,1152,372,16,C_SURFACE);
    gfx_text(t,F_MICRO,88,260,C_TEXT_DIM,"PAYLOAD INSTALLATION");
    gfx_text(t,F_TITLE,88,297,C_TEXT,"Install or restore the controller payload");
    gfx_text(t,F_BODY,88,353,C_TEXT_DIM,"Changes take effect when the payload next starts.");
    gfx_text(t,F_BODY,88,388,C_TEXT_DIM,"Recovery file: /data/payloads/AnyController.elf.companion-previous");
    gfx_textf(t,F_BODY,88,425,C_TEXT_DIM,"GoldHEN AutoRun: %s",run);
    gfx_text_wrap(t,F_BODYB,88,468,1104,2,C_TEXT,install_note);
    for (int i = 0; i < 4; ++i)
        ui_button(t,88+i*272,548,256,labels[i],!checking_update && i==install_focus,i==1);
    if (checking_update) {
        ui_help(t,64,"Circle","Cancel download");
        return;
    }
    ui_help(t,64,"Cross","Select");
    ui_help(t,232,"Circle","Back");
    ui_help(t,400,"Left / Right","Choose action");
    ui_help(t,728,"Triangle","AutoRun");
    ui_help(t,968,"L1 / R1","Online / USB");
}

static void draw_usb_events(gfx_target *t)
{
    char lines[sizeof(transport)];
    memcpy(lines,transport,sizeof(lines));
    char *details = strchr(lines,'\n');
    unsigned opens, errors, timeouts;
    long scanned;
    if (!details || sscanf(lines,"Recent payload log (%ld bytes scanned)",&scanned) != 1 ||
        sscanf(details+1,"Opens: %u   Read errors: %u   Timeouts: %u",&opens,&errors,&timeouts) != 3) {
        if (details) *details = 0;
        ui_note(t,lines,"Refresh after starting the payload.");
        return;
    }

    static const char *const metrics[] = {"OPENS", "READ ERRORS", "TIMEOUTS"};
    const unsigned counts[] = {opens,errors,timeouts};
    for (int i = 0; i < 3; ++i) {
        int x = 64+i*392;
        gfx_rrect(t,x,232,368,136,16,C_SURFACE);
        gfx_text(t,F_MICRO,x+24,254,C_TEXT_DIM,metrics[i]);
        gfx_textf(t,F_TITLE,x+24,283,i && counts[i] ? C_WARN : C_TEXT,"%u",counts[i]);
    }

    gfx_rrect(t,64,392,1152,212,16,C_SURFACE);
    gfx_text(t,F_CARD,88,412,C_TEXT,"Recent payload log");
    char bytes[64];
    snprintf(bytes,sizeof(bytes),"%ld bytes scanned",scanned);
    gfx_text_right(t,F_SMALL,1192,418,C_TEXT_DIM,bytes);
    char *line = strchr(details+1,'\n');
    for (int i=0; i<12 && line && line[1]; ++i) {
        ++line;
        char *next = strchr(line,'\n');
        if (next) *next = 0;
        gfx_text_clip(t,F_SMALL,88+(i/6)*552,452+(i%6)*23,524,C_TEXT_DIM,line);
        line = next;
    }
}

static void draw(uint32_t *pixels, const OrbisPadData *pad, int read_result, bool testing)
{
    gfx_target target;
    gfx_init(&target, pixels, Width, Height);
    gfx_clear(&target, C_BG);
    bool landing = !(output_test || editing || support || diagnostics || testing || installer || quit_dialog);
    ui_shell(&target,menu_row,landing,read_result >= 0 && pad->connected);
    if (quit_dialog) {
        ui_title(&target,"Close Companion","Return to the PS4 home screen.");
        gfx_rrect(&target,268,244,744,275,16,C_SURFACE_2);
        gfx_rrect_outline(&target,268,244,744,275,16,2,C_LINE_2);
        gfx_text(&target,F_TITLE,300,292,C_TEXT,"Close AnyController Companion?");
        gfx_blit_rgba(&target,900,270,80,80,xcp_brand_logo,XCP_BRAND_LOGO_W,XCP_BRAND_LOGO_HEIGHT);
        ui_button(&target,300,415,256,"Close Companion",true,false);
        ui_help(&target,64,"Cross","Close");
        ui_help(&target,232,"Circle","Keep open");
        return;
    }
    if (output_test) {
        ui_title(&target,"Controller output test","Check vibration and light on a connected controller.");
        gfx_rrect(&target,80,216,1120,344,16,C_SURFACE_2);
        if (output_slot)
            gfx_textf(&target,F_CARD,110,245,C_TEXT,"Login slot %u",output_slot);
        else
            gfx_text(&target,F_CARD,110,245,C_TEXT,"Menu controller");
        if (output_connected)
            gfx_textf(&target,F_BODY,110,310,C_TEXT_DIM,"Connected   Buttons %08X",output_buttons);
        else
            gfx_text(&target,F_BODY,110,310,C_TEXT_DIM,"No controller available for this target.");
        gfx_text(&target,F_BODY,110,380,C_TEXT,output_note);
        gfx_text(&target,F_BODY,110,455,C_TEXT_DIM,"L1 / R1   Select controller");
        ui_help(&target,64,"Circle","Back");
        ui_help(&target,232,"Cross","Short pulse");
        ui_help(&target,470,"Square","Change light");
        ui_help(&target,730,"Triangle","Restore light");
        return;
    }
    if (installer) { draw_installation(&target); return; }
    if (editing) {
        ui_title(&target,"Input settings","Use Up / Down to choose a setting and Left / Right to adjust.");
        editor_draw(&target);
        return;
    }
    if (support) {
        ui_title(&target,"Support report","Review what is included before saving.");
        gfx_rrect(&target,64,232,1152,372,16,C_SURFACE);
        gfx_text(&target,F_CARD,88,260,C_TEXT,"Included in your report");
        gfx_text(&target,F_BODY,88,318,C_TEXT_DIM,"Build, integrity, device IDs, USB events, tester ranges");
        gfx_text(&target,F_BODY,88,346,C_TEXT_DIM,"and the last payload status.");
        gfx_text(&target,F_BODY,88,402,C_TEXT,"Saved locally. Copy the report from this folder to share it:");
        gfx_text(&target,F_BODY,88,442,C_TEXT_DIM,"/data/AnyController/support/");
        gfx_text(&target,F_BODY,88,478,C_TEXT,export_note);
        if (disk_log_error)
            gfx_text(&target,F_BODY,370,542,C_WARN,"Disk log write failed. The report still includes events held in memory.");
        ui_button(&target,88,524,256,"Save report",true,false);
        ui_help(&target,64,"Cross","Save report");
        ui_help(&target,300,"Circle","Back");
        return;
    }
    if (!testing && !diagnostics) {
        dashboard(&target,read_result >= 0 && pad->connected);
        return;
    }
    if (diagnostics) {
        static const char *const titles[] = {"Connection status", "Payload integrity", "USB events", "Login slots"};
        static const char *const descriptions[] = {
            "Follow the input path from the payload to the game.",
            "Compare the installed ELF against its recorded manifest.",
            "Inspect recent USB activity reported by the payload.",
            "Check pads attached to signed-in users."
        };
        static const char *const next_page[] = {"Integrity", "USB events", "Login slots", "Connection status"};
        ui_title(&target,titles[diagnostics_page],descriptions[diagnostics_page]);
        ui_help(&target,64,"Circle","Back");
        ui_help(&target,232,"L1 / R1","Change page");
        ui_help(&target,520,"Triangle",diagnostics_page == DiagnosticsPlayers ? "Sample inputs" : "Refresh");
        ui_help(&target,795,"Square",next_page[diagnostics_page]);
        if (diagnostics_page == DiagnosticsGuide) {
            static const char *const labels[] = {"Payload status","USB device selected","Decoded input reports","Virtual pad created","Player assignment / game input"};
            const char *const results[] = {
                guide_recent ? "Recent" : "No recent status",
                !guide_recent ? "Unknown" : guide_device ? "Reported" : "No device reported",
                !guide_report_count_known ? "Unknown" : guide_reports ? "Observed" : "No reports yet",
                !guide_recent ? "Unknown" : guide_pad ? "Ready" : "Not ready",
                "Check in the console menu or game"
            };
            for (unsigned i = 0; i < sizeof(labels)/sizeof(labels[0]); ++i) {
                int y = UI_TOP + (int)i * 56;
                gfx_rrect(&target,UI_LEFT,y,UI_WIDTH,48,8,C_SURFACE);
                gfx_text(&target,F_BODYB,88,y+13,C_TEXT,labels[i]);
                unsigned tone = C_TEXT_DIM;
                if (i == 0) tone = guide_recent ? C_OK : C_WARN;
                if (i == 1 && guide_recent) tone = guide_device ? C_OK : C_WARN;
                if (i == 2 && guide_report_count_known) tone = guide_reports ? C_OK : C_WARN;
                if (i == 3 && guide_recent) tone = guide_pad ? C_OK : C_WARN;
                gfx_text(&target,F_BODY,616,y+13,tone,results[i]);
            }
            const char *next = !guide_recent ? "Start AnyController and refresh this screen."
                               : !guide_device ? "Connect a USB controller with a data cable and open USB events."
                               : !guide_report_count_known ? "This payload did not report a connection count. Check USB events."
                               : !guide_reports ? "Move both sticks, then refresh. Try another data cable if needed."
                               : !guide_pad ? "Reconnect the controller and export a support report if this persists."
                               : "Check player assignment and use Controllers to verify the menu input.";
            ui_note(&target,next,"Support reports include this snapshot and recent USB events.");
            return;
        }
        if (diagnostics_page == DiagnosticsTransport) {
            draw_usb_events(&target);
            return;
        }
        if (diagnostics_page == DiagnosticsPlayers) {
            if (player_list_result < 0)
                gfx_textf(&target,F_BODY,108,240,C_TEXT,"Could not read login slots (0x%08X).",(unsigned)player_list_result);
            else for (unsigned i = 0; i < ORBIS_USER_SERVICE_MAX_LOGIN_USERS; ++i) {
                const LoginSlot *slot = &login_slots[i];
                int y = UI_TOP + (int)i * 72;
                gfx_rrect(&target,UI_LEFT,y,UI_WIDTH,64,8,C_SURFACE);
                gfx_textf(&target,F_BODYB,88,y+20,C_TEXT,"Login slot %u",i + 1);
                if (!slot->signed_in) gfx_text(&target,F_BODY,616,y+20,C_TEXT_DIM,"Empty");
                else if (slot->result < 0) gfx_textf(&target,F_BODY,616,y+20,C_TEXT_DIM,"Pad unavailable (0x%08X)",(unsigned)slot->result);
                else if (!slot->connected) gfx_text(&target,F_BODY,616,y+20,C_TEXT_DIM,"No pad connected");
                else gfx_textf(&target,F_BODY,616,y+20,C_TEXT,"Pad connected   Buttons %08X",slot->buttons);
            }
            ui_note(&target,"Hold a button on another pad, then press Triangle on the menu controller.",
                    "Games can use a different player order.");
            return;
        }
        gfx_rrect(&target,64,232,1152,372,16,C_SURFACE);
        gfx_text(&target,F_MICRO,88,260,C_TEXT_DIM,"INSTALLED PAYLOAD");
        gfx_text(&target,F_TITLE,88,287,C_TEXT,verdict);
        gfx_textf(&target, F_CARD, 88, 342, C_TEXT_DIM, "File size: %s bytes    Manifest: %s bytes", observed_size[0] ? observed_size : "-", recorded_size[0] ? recorded_size : "-");
        gfx_textf(&target, F_BODY, 88, 385, C_TEXT, "File SHA-256:  %s", actual[0] ? actual : "-");
        gfx_textf(&target, F_BODY, 88, 421, C_TEXT, "Manifest SHA-256:  %s", expected[0] ? expected : "-");
        gfx_textf(&target, F_CARD, 88, 472, C_TEXT_DIM, "Installed version (manifest): %s", installed_version[0] ? installed_version : "-");
        gfx_textf(&target, F_CARD, 88, 511, C_TEXT_DIM, "Last reported version: %s", reported_version[0] ? reported_version : "-");
        gfx_text(&target, F_BODY, 88, 551, C_TEXT_DIM, payload_heartbeat);
        return;
    }
    draw_tester(&target,pad,read_result);
}

int main(void)
{
    session_id = (unsigned)time(NULL);
    log_result("companion.start", 0);
    int video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    log_result("video open", video);
    if (video < 0) return 1;

    off_t offset;
    int rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), MemorySize,
                                            0x200000, 3, &offset);
    log_result("video memory allocate", rc);
    if (rc < 0) {
        sceVideoOutClose(video);
        return 1;
    }

    void *memory = NULL;
    rc = sceKernelMapDirectMemory(&memory, MemorySize, 0x33, 0, offset, 0x200000);
    log_result("video memory map", rc);
    if (rc < 0) {
        sceVideoOutClose(video);
        sceKernelReleaseDirectMemory(offset, MemorySize);
        return 1;
    }

    void *buffers[] = { memory, (char *)memory + BufferStride };
    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, Width, Height, Width);
    rc = sceVideoOutRegisterBuffers(video, 0, buffers, 2, &attr);
    log_result("video buffers register", rc);

    int exit_code = 1;
    if (rc >= 0) {
        int handle = open_pad();
        refresh_home();
        if (!payload_present) menu_row = SectionCount - 1;
        uint64_t next_status_refresh = 0;
        int frame = 0;
        bool testing = false;
        uint32_t previous_buttons = 0;
        NavRepeat vertical={0}, horizontal={0};
        int previous_read = 1;
        int previous_connected = -1;
        int previous_flip_error = 0;
        uint64_t next_pad_retry = 0;
        bool pad_was_ready = false;
        uint64_t tester_back_at = 0, tester_reset_at = 0;
        for (;;) {
            if (handle < 0 && sceKernelGetProcessTime() >= next_pad_retry) {
                next_pad_retry = sceKernelGetProcessTime() + 2000000;
                handle = open_pad();
            }
            OrbisPadData pad = {0};
            int read_result = handle < 0 ? handle : scePadReadState(handle, &pad);
            if (read_result != previous_read || pad.connected != previous_connected) {
                log_result("pad read", read_result);
                log_result("pad connected", pad.connected);
                previous_read = read_result;
                previous_connected = pad.connected;
            }
            if (handle >= 0 && read_result < 0) {
                if (output_handle == handle) release_output();
                scePadClose(handle);
                handle = -1;
                next_pad_retry = sceKernelGetProcessTime() + 2000000;
            }
            bool pad_ready = read_result >= 0 && pad.connected;
            uint32_t buttons = pad_ready ? pad.buttons : 0;
            uint32_t pressed = pad_was_ready ? buttons & ~previous_buttons : 0;
            pad_was_ready = pad_ready;
            const uint32_t chord = PAD_OPTIONS | PAD_CIRCLE;
            bool leave = (buttons & chord) == chord && (pressed & chord);
            int dir = 0;
            if (read_result >= 0 && pad.connected) {
                if ((buttons & PAD_UP) || pad.leftStick.y < 60) dir = -1;
                else if ((buttons & PAD_DOWN) || pad.leftStick.y > 196) dir = 1;
            }
            uint64_t now=sceKernelGetProcessTime();
            if (!pad_ready && output_handle >= 0) release_output();
            if (now >= next_status_refresh) {
                refresh_home();
                next_status_refresh = now + 1000000;
            }
            int move=nav_step(&vertical,dir,now);
            int sideways=0;
            if (!dir && pad_ready) {
                if ((buttons & PAD_LEFT) || pad.leftStick.x<60) sideways=-1;
                else if ((buttons & PAD_RIGHT) || pad.leftStick.x>196) sideways=1;
            }
            int adjust=nav_step(&horizontal,sideways,now);
            if (quit_dialog) {
                if (pressed & PAD_CIRCLE) quit_dialog = false;
                else if (pressed & PAD_CROSS) {
                    log_result("shell.exit.requested",0);
                    exit_code = 0;
                    break;
                }
            } else if (output_test) {
                if (pad_ready) output_input(handle,pressed,now);
            } else if (installer) {
                if (install_action < 0 && !checking_update && adjust) {
                    install_focus += adjust;
                    if (install_focus < 0) install_focus = 0;
                    if (install_focus > 3) install_focus = 3;
                }
                if (install_action < 0 && !checking_update && (pressed & PAD_CROSS) &&
                    !(pressed & PAD_CIRCLE)) {
                    static const uint32_t activate[] = {PAD_CROSS, PAD_SQUARE, PAD_L1, PAD_R1};
                    pressed = (pressed & ~PAD_CROSS) | activate[install_focus];
                }
                if (checking_update) {
                    if (pressed & PAD_CIRCLE) {
                        xcp_update_online_cancel();
                        install_note = "Cancelling download...";
                    }
                    const char *error;
                    if (xcp_update_online_poll(&error,&reviewed_update)) {
                        checking_update = false;
                        install_note = error ? error : "";
                        if (!error) install_action = 4;
                        log_result("update.online.verify",error ? -1 : 0);
                    }
                } else if (pressed & PAD_CIRCLE) {
                    if (install_action >= 0) install_action = -1;
                    else installer = false;
                } else if (pressed & PAD_CROSS) {
                    if (install_action < 0) install_action = 0;
                    else {
                        if (install_action == 2) {
                            install_note = autorun_change(autorun != 1);
                            autorun = autorun_state();
                            log_result("autorun.state", autorun);
                        } else if (install_action == 3) {
                            install_note = install_signed_update(&reviewed_update);
                        } else if (install_action == 4) {
                            install_note = install_online_update(&reviewed_update);
                        } else install_note = install_payload(install_action == 1);
                        refresh_home();
                        install_action = -1;
                    }
                } else if (install_action < 0 && (pressed & PAD_SQUARE)) {
                    install_action = 1;
                } else if (install_action < 0 && (pressed & PAD_TRIANGLE)) {
                    autorun = autorun_state();
                    if (autorun >= 0) install_action = 2;
                } else if (install_action < 0 && (pressed & PAD_R1)) {
                    const char *error = xcp_update_inspect(&reviewed_update);
                    log_result("update.verify.result", error ? -1 : 0);
                    install_note = error ? error : "";
                    if (!error) install_action = 3;
                } else if (install_action < 0 && (pressed & PAD_L1)) {
                    const char *error = xcp_update_online_start();
                    checking_update = !error;
                    install_note = error ? error : "Downloading and verifying signed update...";
                    log_result("update.online.start",error ? -1 : 0);
                }
            } else if (editing) {
                uint32_t edit_buttons=pressed & ~(PAD_LEFT | PAD_RIGHT);
                if (adjust) edit_buttons |= adjust<0 ? PAD_LEFT : PAD_RIGHT;
                uint8_t axes[]={pad.leftStick.x,pad.leftStick.y,pad.rightStick.x,pad.rightStick.y};
                if (editor_input(move, edit_buttons, pad.connected && read_result>=0 ? axes : NULL)) editing = false;
            } else if (support) {
                if (pressed & PAD_CIRCLE) support = false;
                else if (pressed & PAD_CROSS) export_report();
            } else if (testing) {
                if (!(buttons & PAD_CIRCLE)) tester_back_at = 0;
                else if (pressed & PAD_CIRCLE) tester_back_at = now + 650000;
                if (!(buttons & PAD_SQUARE)) tester_reset_at = 0;
                else if (pressed & PAD_SQUARE) tester_reset_at = now + 650000;
                if (leave || (tester_back_at && now >= tester_back_at)) {
                    testing = false;
                    log_result("tester.close", 0);
                } else if (pad_ready) {
                    if (tester_reset_at && now >= tester_reset_at) {
                        memset(&sweep,0,sizeof(sweep));
                        tester_reset_at = 0;
                        log_result("tester.reset_ranges", 0);
                    } else if (!(buttons & PAD_SQUARE) || tester_reset_at) {
                        observe_input(&pad);
                    } else {
                        OrbisPadData sample = pad;
                        sample.buttons &= ~PAD_SQUARE;
                        observe_input(&sample);
                    }
                } else if (sweep.connected) {
                    sweep.connected = false;
                    ++sweep.disconnects;
                    log_result("tester.controller_lost", read_result);
                }
            } else if (diagnostics) {
                if (pressed & PAD_CIRCLE) diagnostics = false;
                else if (pressed & (PAD_SQUARE | PAD_L1 | PAD_R1)) {
                    int delta = (pressed & PAD_L1) ? DiagnosticsPageCount-1 : 1;
                    diagnostics_page = (diagnostics_page + delta) % DiagnosticsPageCount;
                    if (diagnostics_page == DiagnosticsPlayers) inspect_players();
                } else if (pressed & PAD_TRIANGLE) {
                    if (diagnostics_page == DiagnosticsPlayers) inspect_players();
                    else inspect_payload();
                }
            } else if (leave) {
                log_result("shell.exit.requested",0);
                exit_code = 0;
                break;
            } else if (pressed & PAD_OPTIONS) {
                quit_dialog = true;
            } else if (pressed & (PAD_L1 | PAD_R1)) {
                menu_row=(menu_row + ((pressed & PAD_R1)?1:SectionCount-1))%SectionCount;
            } else if (adjust || move) {
                menu_row += adjust ? adjust : move;
                if (menu_row < 0) menu_row = 0;
                if (menu_row >= SectionCount) menu_row = SectionCount-1;
            } else if ((pressed & PAD_CROSS) && menu_row == 4) {
                installer = true;
                install_focus = 0;
                autorun = autorun_state();
                install_note = "";
            } else if ((pressed & PAD_CROSS) && menu_row == 3) {
                char ids[24], hid[24];
                unsigned hid_mask = 0;
                ids[0] = 0;
                if (payload_status_recent()) {
                    read_field("/data/AnyController.status","ids",ids,sizeof(ids));
                    read_field("/data/AnyController.status","hid_buttons",hid,sizeof(hid));
                    if (strlen(hid)==6 && strspn(hid,"0123456789ABCDEFabcdef")==6)
                        hid_mask = (unsigned)strtoul(hid,NULL,16);
                }
                editor_open(ids,hid_mask);
                editing = true;
            } else if ((pressed & PAD_CROSS) && menu_row == 2) {
                support = true;
                export_note[0] = 0;
            } else if ((pressed & PAD_CROSS) && menu_row == 0) {
                diagnostics = true;
                diagnostics_page = DiagnosticsGuide;
                log_result("diagnostics.open", 0);
                inspect_payload();
            } else if ((pressed & PAD_TRIANGLE) && menu_row == 1) {
                output_test = true;
                select_output(0,handle);
            } else if ((pressed & PAD_R3) || ((pressed & PAD_CROSS) && menu_row == 1)) {
                menu_row = 1;
                testing = true;
                tester_back_at = tester_reset_at = 0;
                memset(&sweep,0,sizeof(sweep));
                log_result("tester.open", 0);
            }
            previous_buttons = buttons;

            int pending = sceVideoOutIsFlipPending(video);
            if (pending < 0) {
                log_result("video flip status", pending);
                break;
            }
            if (pending == 0) {
                int index = frame % 2;
                draw(buffers[index], &pad, read_result, testing);
                rc = sceVideoOutSubmitFlip(video, index, ORBIS_VIDEO_OUT_FLIP_VSYNC, frame);
                if (rc < 0) {
                    if (rc != previous_flip_error) log_result("video submit flip", rc);
                    previous_flip_error = rc;
                } else {
                    if (frame == 0) log_result("first flip submitted", rc);
                    previous_flip_error = 0;
                    frame++;
                }
            }
            sceKernelUsleep(16000);
        }
        release_output();
        if (handle >= 0) scePadClose(handle);
    }
    sceVideoOutClose(video);
    sceKernelMunmap(memory, MemorySize);
    sceKernelReleaseDirectMemory(offset, MemorySize);
    log_result("rebuild exit", exit_code);
    /* Hand the foreground session back to the shell, as in OneFamily. */
    log_result("shell.exit.dispatch",exit_code);
    int shell_rc=sceSystemServiceLoadExec("exit",NULL);
    log_result("shell.exit.returned",shell_rc);
    exit(exit_code);
}

