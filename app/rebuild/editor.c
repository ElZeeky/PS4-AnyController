#include <stdbool.h>
#include "ui_layout.h"
#include "platform.h"
#include "xcp/settings.h"
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define EDIT_MARKER "\n# AnyController Companion input overrides\n"
#define TEMP_PATH XCP_SETTINGS_PATH ".companion.tmp"
#define ROLLBACK_PATH XCP_SETTINGS_PATH ".companion.rollback"
static char original[XCP_SETTINGS_TEXT_MAX+1], note[180];
static int original_size, row;
static bool editable, dirty, confirming, remapping, hid_editing, axis_editing, hid_dirty;
static unsigned remap_row;
static unsigned hid_usage[XCP_RAW_HID_BUTTONS], hid_count;
static xcp_settings settings;
static unsigned rest_samples, rest_peak;
static bool measuring;
static char profile_path[96], active_path[96], device_id[10];
enum { ChordRow = 4, RemapRow = 7, HidRow, AxisRow, ApplyRow, AutoRow, LoadRow, VisibleRows = 8 };
static const char *const names[] = {"Stick deadzone", "Trigger threshold", "Swap A / B", "Swap X / Y", "L3 + R3 touchpad click",
                                   "Swap L1 / R1", "Swap L2 / R2", "Remap buttons", "HID button usages", "HID axis sources", "Apply to global settings", "Save & auto-apply device preset", "Load device preset"};

static int read_ini(const char *path, char *buf)
{
    FILE *f = fopen(path,"rb");
    if (!f) return errno == ENOENT ? -1 : -2;
    size_t n = fread(buf,1,XCP_SETTINGS_TEXT_MAX+1,f);
    int bad = ferror(f) || n > XCP_SETTINGS_TEXT_MAX || memchr(buf,0,n) != NULL;
    fclose(f);
    if (bad) return -2;
    buf[n]=0;
    return (int)n;
}

void editor_open(const char *ids, unsigned hid_mask)
{
    profile_path[0]=active_path[0]=device_id[0]=0;
    if (strlen(ids)==9 && ids[4]==':' && strspn(ids,"0123456789abcdefABCDEF")==4 &&
        strspn(ids+5,"0123456789abcdefABCDEF")==4) {
        memcpy(device_id,ids,10);
        snprintf(profile_path,sizeof(profile_path),"/data/AnyController/controllers/%.4s_%.4s.ini",ids,ids+5);
        snprintf(active_path,sizeof(active_path),"/data/AnyController/controllers/%.4s_%.4s.active.ini",ids,ids+5);
    }
    original_size = read_ini(XCP_SETTINGS_PATH,original);
    if (original_size == -1) {
        char recovery[XCP_SETTINGS_TEXT_MAX+1];
        int saved = read_ini(ROLLBACK_PATH,recovery);
        if (saved >= 0 && rename(ROLLBACK_PATH,XCP_SETTINGS_PATH)==0)
            original_size=read_ini(XCP_SETTINGS_PATH,original);
        else if(saved != -1) original_size=-2;
    }
    row=0; dirty=false; confirming=false; measuring=false; remapping=false; remap_row=0;
    hid_editing=false; hid_dirty=false; hid_count=0;
    note[0]=0;
    xcp_settings_defaults(&settings);
    editable = original_size == -1 || (original_size >= 0 &&
        xcp_settings_parse(&settings,original,original_size,note,sizeof(note)) == 0);
    if (original_size == -2) strcpy(note,"Could not read the complete settings file.");
    if (original_size == -1) strcpy(note,"Using defaults. Save to create a configuration.");
    if (profile_path[0]) {
        for (unsigned i = 0; i < XCP_RAW_HID_BUTTONS; ++i)
            if (hid_mask & (1u << i)) hid_usage[hid_count++] = i;
        char profile[XCP_SETTINGS_TEXT_MAX+1];
        xcp_settings existing;
        int size = read_ini(active_path, profile);
        if (size == -1) size = read_ini(profile_path, profile);
        xcp_settings_defaults(&existing);
        if (size >= 0 && !xcp_settings_parse(&existing, profile, (size_t)size, NULL, 0)) {
            memcpy(settings.hid_button_map, existing.hid_button_map, sizeof(settings.hid_button_map));
            memcpy(settings.hid_axis_map, existing.hid_axis_map, sizeof(settings.hid_axis_map));
        } else if (size != -1) {
            hid_count = 0;
            strcpy(note,"HID profile could not be read. Check the device preset.");
        }
    }
}

static int format_overrides(char *out, size_t capacity, const xcp_settings *values)
{
    return snprintf(out, capacity, EDIT_MARKER "[input]\nstick_deadzone = %u\ntrigger_threshold = %u\n"
                    "swap_ab = %s\nswap_xy = %s\ntouchpad_chord = %s\n"
                    "swap_shoulders = %s\nswap_triggers = %s\n",
                    values->stick_deadzone, values->trigger_threshold,
                    values->swap_ab ? "true" : "false", values->swap_xy ? "true" : "false",
                    values->touchpad_chord ? "true" : "false",
                    values->swap_shoulders ? "true" : "false", values->swap_triggers ? "true" : "false");
}

static bool save(void)
{
    char current[XCP_SETTINGS_TEXT_MAX+1], text[XCP_SETTINGS_TEXT_MAX+1];
    int n = read_ini(XCP_SETTINGS_PATH,current);
    if (n != original_size || (n>=0 && memcmp(current,original,n))) {
        strcpy(note,"Settings changed on disk. Reopen this screen."); return false;
    }
    if (n<0) text[0]=0; else memcpy(text,current,n+1);
    /* Replace our own last block only when everything after the marker is
       exactly the canonical block. Preserve later hand edits otherwise. */
    char block[768];
    const char *marker = NULL;
    for (const char *next = strstr(text, EDIT_MARKER); next; next = strstr(next + 1, EDIT_MARKER))
        marker = next;
    if (marker) {
        xcp_settings prior;
        xcp_settings_defaults(&prior);
        if (!xcp_settings_parse(&prior,text,strlen(text),NULL,0)) {
            int base = format_overrides(block, sizeof(block), &prior);
            if (base >= 0 && (size_t)base < sizeof(block)) {
                bool legacy = !strcmp(marker,block);
                size_t map_bytes = xcp_remap_serialize(prior.button_map, block + base, sizeof(block) - base);
                if (legacy || (map_bytes < sizeof(block) - base && !strcmp(marker,block)))
                    text[marker-text]=0;
            }
        }
    }
    size_t prefix = strlen(text);
    int written = format_overrides(text + prefix, sizeof(text) - prefix, &settings);
    if (written<0 || (size_t)written>=sizeof(text)-prefix) { strcpy(note,"Configuration exceeds the size limit."); return false; }
    prefix += (size_t)written;
    if (xcp_remap_serialize(settings.button_map, text + prefix, sizeof(text) - prefix) >= sizeof(text) - prefix) {
        strcpy(note,"Button map exceeds the configuration size limit."); return false;
    }
    xcp_settings parsed;
    xcp_settings_defaults(&parsed);
    if (xcp_settings_parse(&parsed,text,strlen(text),note,sizeof(note)) ||
        parsed.swap_ab!=settings.swap_ab || parsed.swap_xy!=settings.swap_xy || parsed.touchpad_chord!=settings.touchpad_chord ||
        parsed.swap_shoulders!=settings.swap_shoulders || parsed.swap_triggers!=settings.swap_triggers ||
        parsed.stick_deadzone!=settings.stick_deadzone || parsed.trigger_threshold!=settings.trigger_threshold ||
        memcmp(parsed.button_map, settings.button_map, sizeof(settings.button_map))) {
        strcpy(note,"Configuration could not be verified."); return false;
    }
    FILE *f=fopen(TEMP_PATH,"wb");
    if (!f) { strcpy(note,"Cannot create temporary configuration."); return false; }
    size_t len=strlen(text);
    bool ok=fwrite(text,1,len,f)==len;
    if (fclose(f)) ok=false;
    if (!ok || read_ini(TEMP_PATH,current)!=(int)len || memcmp(current,text,len)) {
        remove(TEMP_PATH); strcpy(note,"Temporary file verification failed."); return false;
    }
    if (original_size>=0) {
        if ((remove(ROLLBACK_PATH) && errno!=ENOENT) || rename(XCP_SETTINGS_PATH,ROLLBACK_PATH)) {
            remove(TEMP_PATH); strcpy(note,"Could not prepare rollback. Save cancelled."); return false;
        }
    }
    if (rename(TEMP_PATH,XCP_SETTINGS_PATH)) {
        remove(TEMP_PATH);
        bool restored=original_size<0 || rename(ROLLBACK_PATH,XCP_SETTINGS_PATH)==0;
        strcpy(note,restored?"Save failed. Previous configuration retained.":"Restore pending. Reopen Input settings.");
        editable=restored; return false;
    }
    if (read_ini(XCP_SETTINGS_PATH,current)!=(int)len || memcmp(current,text,len)) {
        strcpy(note,"Configuration replaced but read-back failed. Reopen to inspect."); editable=false; return false;
    }
    original_size=(int)len; memcpy(original,text,len+1); dirty=false;
    remove(ROLLBACK_PATH);
    char revision[12]; xcp_settings_format_revision(xcp_settings_revision(text,len),revision,sizeof(revision));
    snprintf(note,sizeof(note),"Saved to disk. Revision %s.",revision); return true;
}

static void preset(bool write, bool hid_only)
{
    if (!profile_path[0]) { strcpy(note,"No recent device ID. Start the payload and reopen Input settings."); return; }
    char text[XCP_SETTINGS_TEXT_MAX+1];
    if (!write) {
        xcp_settings loaded;
        xcp_settings_defaults(&loaded);
        int size=read_ini(active_path,text);
        if (size == -1) size=read_ini(profile_path,text);
        if (size<0) { strcpy(note,"Device preset unavailable."); return; }
        if (xcp_settings_parse(&loaded,text,size,note,sizeof(note))) return;
        settings.stick_deadzone=loaded.stick_deadzone;
        settings.trigger_threshold=loaded.trigger_threshold;
        settings.swap_ab=loaded.swap_ab;
        settings.swap_xy=loaded.swap_xy;
        settings.touchpad_chord=loaded.touchpad_chord;
        settings.swap_shoulders=loaded.swap_shoulders;
        settings.swap_triggers=loaded.swap_triggers;
        memcpy(settings.button_map,loaded.button_map,sizeof(settings.button_map));
        memcpy(settings.hid_button_map,loaded.hid_button_map,sizeof(settings.hid_button_map));
        memcpy(settings.hid_axis_map,loaded.hid_axis_map,sizeof(settings.hid_axis_map));
        hid_dirty=false;
        dirty=true; strcpy(note,"Preset loaded. Select Apply to use these values."); return;
    }
    strcpy(note,"Could not save the device preset.");
    if ((mkdir("/data/AnyController",0755) && errno!=EEXIST) ||
        (mkdir("/data/AnyController/controllers",0755) && errno!=EEXIST)) return;
    char temp[104], check[XCP_SETTINGS_TEXT_MAX+1];
    snprintf(temp,sizeof(temp),"%s.tmp",active_path);
    xcp_settings values = settings;
    if (hid_only) {
        int size = read_ini(active_path,text);
        if (size == -1) size = read_ini(profile_path,text);
        if (size != -1) {
            xcp_settings_defaults(&values);
            if (size < 0 || xcp_settings_parse(&values,text,(size_t)size,note,sizeof(note))) return;
            memcpy(values.hid_button_map,settings.hid_button_map,sizeof(values.hid_button_map));
            memcpy(values.hid_axis_map,settings.hid_axis_map,sizeof(values.hid_axis_map));
        }
    }
    size_t bytes=xcp_settings_serialize(&values,text,sizeof(text));
    if(bytes>=sizeof(text)) return;
    FILE *f=fopen(temp,"wb");
    if(!f) return;
    bool ok=fwrite(text,1,bytes,f)==bytes;
    if(fclose(f)) ok=false;
    if(!ok || read_ini(temp,check)!=(int)bytes || memcmp(text,check,bytes) || rename(temp,active_path)) {
        remove(temp); return;
    }
    snprintf(note,sizeof(note),"Auto preset saved for %s. The updated payload reads it on its next poll.",device_id);
    hid_dirty=false;
}

static void select_held_hid_button(void)
{
    struct stat status;
    time_t now = time(NULL);
    char text[XCP_SETTINGS_TEXT_MAX+1], *line;
    unsigned held = 0;
    bool same_device = false;
    if (now == (time_t)-1 || stat(XCP_STATUS_PATH,&status) ||
        now < status.st_mtime || now - status.st_mtime > 8 ||
        read_ini(XCP_STATUS_PATH,text) < 0) {
        strcpy(note,"No recent payload status.");
        return;
    }
    for (line=strtok(text,"\r\n"); line; line=strtok(NULL,"\r\n")) {
        if (!strncmp(line,"ids=",4)) same_device=!strcmp(line+4,device_id);
        if (!strncmp(line,"hid_pressed=",12) && strlen(line+12)==6 &&
            strspn(line+12,"0123456789abcdefABCDEF")==6)
            held=(unsigned)strtoul(line+12,NULL,16);
    }
    if (!same_device) { strcpy(note,"Device changed. Reopen Input settings."); return; }
    if (!held || (held & (held-1))) {
        strcpy(note,"Hold exactly one HID button, wait two seconds, then sample again.");
        return;
    }
    for (unsigned i=0; i<hid_count; ++i) {
        if (held != (1u << hid_usage[i])) continue;
        remap_row=i;
        snprintf(note,sizeof(note),"Detected HID button %u.",hid_usage[i] + 1);
        return;
    }
    strcpy(note,"Held button does not match this descriptor. Reopen Input settings.");
}

bool editor_input(int move, uint32_t pressed, const uint8_t *axes)
{
    if (remapping) {
        if (pressed & PAD_CIRCLE) { remapping=false; hid_editing=false; return false; }
        unsigned count = axis_editing ? XCP_HID_AXIS_OUTPUTS : hid_editing ? hid_count : XCP_REMAP_COUNT;
        int next = (int)remap_row + move;
        if (next >= 0 && next < (int)count) remap_row = (unsigned)next;
        if (hid_editing && (pressed & PAD_CROSS)) { preset(true,true); return false; }
        if (hid_editing && !axis_editing && (pressed & PAD_TRIANGLE)) { select_held_hid_button(); return false; }
        uint8_t *target = axis_editing ? &settings.hid_axis_map[remap_row] :
                          hid_editing ? &settings.hid_button_map[hid_usage[remap_row]] : &settings.button_map[remap_row];
        unsigned maximum = axis_editing ? XCP_HID_AXIS_OFF : XCP_REMAP_DISABLED;
        unsigned choice = *target;
        if (pressed & PAD_SQUARE) choice = XCP_REMAP_DEFAULT;
        else if (pressed & PAD_RIGHT) choice = (choice + 1) % (maximum + 1u);
        else if (pressed & PAD_LEFT) choice = (choice + maximum) % (maximum + 1u);
        if (choice != *target) {
            *target = (uint8_t)choice;
            if (hid_editing) hid_dirty = true;
            else dirty = true;
            note[0] = 0;
        }
        return false;
    }
    if (measuring) {
        if (!axes || (pressed & PAD_CIRCLE)) {
            measuring=false;
            strcpy(note,"Measurement cancelled."); return false;
        }
        for(int i=0;i<4;i++) {
            unsigned offset=axes[i]>=128 ? axes[i]-128 : 127-axes[i];
            if(offset>rest_peak) rest_peak=offset;
        }
        if (++rest_samples>=100) {
            measuring=false;
            if (rest_peak>32) strcpy(note,"Stick moved too far. Release both sticks and try again.");
            else {
                settings.stick_deadzone=(uint8_t)(rest_peak+1);
                dirty=true;
                snprintf(note,sizeof(note),"Measured peak %u. Review deadzone %u before applying.",rest_peak,settings.stick_deadzone);
            }
        }
        return false;
    }
    if (confirming) {
        if (pressed & PAD_CIRCLE) confirming=false;
        else if (pressed & PAD_TRIANGLE) return true;
        return false;
    }
    if (pressed & PAD_CIRCLE) { if (dirty || hid_dirty) confirming=true; else return true; return false; }
    if (!editable) return false;
    if (row==0 && axes && (pressed & PAD_SQUARE)) {
        rest_samples=rest_peak=0; measuring=true; return false;
    }
    if (row==AutoRow && active_path[0] && (pressed & PAD_SQUARE)) {
        /* Keep the values available for manual load after turning auto off. */
        if (rename(active_path,profile_path)==0)
            strcpy(note,"Auto preset disabled. You can still load it manually.");
        else
            strcpy(note,"Could not disable the auto preset. Check that it exists.");
        return false;
    }
    if ((pressed & PAD_TRIANGLE) && original_size>=0) {
        char status[XCP_SETTINGS_TEXT_MAX+1], revision[12], expected[32];
        xcp_settings_format_revision(xcp_settings_revision(original,original_size),revision,sizeof(revision));
        snprintf(expected,sizeof(expected),"config_rev=%s",revision);
        int bytes=read_ini(XCP_STATUS_PATH,status);
        bool match=false;
        if(bytes>=0) {
            char *line=strtok(status,"\r\n");
            while(line) { if(!strcmp(line,expected)) {match=true; break;} line=strtok(NULL,"\r\n"); }
        }
        snprintf(note,sizeof(note),"Saved revision %s. %s",revision,
                 bytes<0?"Payload status unavailable.":match?"Last payload status matches.":"Last payload status differs.");
        return false;
    }
    if (move) { row+=move; if(row<0)row=0; if(row>LoadRow)row=LoadRow; }
    int delta=(pressed & PAD_RIGHT)?1:(pressed & PAD_LEFT)?-1:0;
    if ((row==RemapRow || row==HidRow || row==AxisRow) && (pressed & PAD_CROSS)) {
        if ((row==HidRow && !hid_count) || (row==AxisRow && !profile_path[0]))
            strcpy(note,"Connect a Generic HID gamepad and reopen Input settings.");
        else {
            remapping=true; hid_editing=row!=RemapRow; axis_editing=row==AxisRow;
            remap_row=0; note[0]=0;
        }
        return false;
    }
    if (row==ApplyRow && (pressed & PAD_CROSS)) save();
    if (row>=AutoRow && (pressed & PAD_CROSS)) preset(row==AutoRow,false);
    if (delta && row<RemapRow) {
        uint8_t *fields[]={&settings.stick_deadzone,&settings.trigger_threshold,&settings.swap_ab,&settings.swap_xy,&settings.touchpad_chord,&settings.swap_shoulders,&settings.swap_triggers};
        int max[]={127,255,1,1,1,1,1};
        int value=*fields[row]+delta;
        if(value>=0 && value<=max[row]) { *fields[row]=(uint8_t)value; dirty=true; note[0]=0; }
    }
    return false;
}

void editor_draw(gfx_target *t)
{
    if (remapping) {
        unsigned count = axis_editing ? XCP_HID_AXIS_OUTPUTS : hid_editing ? hid_count : XCP_REMAP_COUNT;
        unsigned first = remap_row < VisibleRows ? 0 : remap_row - VisibleRows + 1;
        gfx_text(t,F_BODY,88,232,C_TEXT_DIM,axis_editing ? "Game output" : "Controller input");
        gfx_text(t,F_BODY,720,232,C_TEXT_DIM,axis_editing ? "HID source" : "Output sent to games");
        for (unsigned i = first; i < count && i < first + VisibleRows; ++i) {
            int y = 260 + (int)(i - first) * 37;
            gfx_rrect(t,64,y,1152,34,8,remap_row==i?C_SEL_2:C_SURFACE);
            if (remap_row==i) gfx_rrect_outline(t,64,y,1152,34,8,2,C_ACCENT_HI);
            if (axis_editing) {
                gfx_text(t,F_BODYB,88,y+7,C_TEXT,xcp_hid_axis_output_name(i));
                gfx_text(t,F_BODY,720,y+7,C_TEXT,xcp_hid_axis_source_name(settings.hid_axis_map[i]));
            } else if (hid_editing) {
                gfx_textf(t,F_BODYB,88,y+7,C_TEXT,"HID button %u",hid_usage[i] + 1);
                gfx_text(t,F_BODY,720,y+7,C_TEXT,xcp_remap_name(settings.hid_button_map[hid_usage[i]]));
            } else {
                gfx_text(t,F_BODYB,88,y+7,C_TEXT,xcp_remap_name(i + 1));
                gfx_text(t,F_BODY,720,y+7,C_TEXT,xcp_remap_name(settings.button_map[i]));
            }
        }
        gfx_textf(t,F_SMALL,88,561,C_TEXT_DIM,"%u / %u   %s",remap_row+1,count,hid_editing ? device_id : "Apply changes from Input settings.");
        if (hid_editing) gfx_text(t,F_SMALL,108,575,C_TEXT_DIM,note[0] ? note : axis_editing ?
                                  "Cross   Save device preset (Generic HID only)" :
                                  "Cross   Save device preset     Triangle   Sample held HID button");
        ui_help(t,64,"Circle","Back");
        ui_help(t,232,"Up / Down",axis_editing ? "Choose output" : "Choose input");
        ui_help(t,544,"Left / Right",axis_editing ? "Change source" : "Change output");
        ui_help(t,900,"Square","Reset");
        return;
    }
    if (measuring) {
        gfx_text(t,F_TITLE,108,250,C_TEXT,"Release both sticks");
        gfx_text(t,F_CARD,108,338,C_TEXT_DIM,"Measuring the controller navigating this menu.");
        gfx_rrect(t,108,430,800,16,8,C_SURFACE_2);
        gfx_rect(t,108,430,(int)rest_samples*8,16,C_ACCENT);
        ui_help(t,64,"Circle","Cancel"); return;
    }
    if (confirming) {
        gfx_text(t,F_TITLE,110,280,C_TEXT,"Discard unsaved changes?");
        gfx_text(t,F_CARD,110,390,C_TEXT_DIM,"Circle   Keep editing       Triangle   Discard"); return;
    }
    unsigned values[]={settings.stick_deadzone,settings.trigger_threshold,settings.swap_ab,settings.swap_xy,settings.touchpad_chord,settings.swap_shoulders,settings.swap_triggers};
    int first = row < VisibleRows ? 0 : row - VisibleRows + 1;
    for(int i=first;i<first+VisibleRows;i++) {
        int y=232+(i-first)*48;
        gfx_rrect(t,64,y,1152,44,8,row==i?C_SEL_2:C_SURFACE);
        if(row==i) gfx_rrect_outline(t,64,y,1152,44,8,2,C_ACCENT_HI);
        gfx_text(t,F_BODYB,84,y+12,C_TEXT,names[i]);
        if(i>=AutoRow) gfx_text(t,F_BODY,684,y+12,C_TEXT_DIM,device_id[0]?device_id:"Unknown device");
        if(i<2) gfx_textf(t,F_BODYB,984,y+12,C_TEXT,"%u",values[i]);
        else if(i<RemapRow) gfx_text(t,F_BODYB,984,y+12,C_TEXT,values[i]?"On":"Off");
        else if(i<=AxisRow) gfx_text(t,F_BODYB,984,y+12,C_TEXT,"Configure");
        if(i<RemapRow) gfx_text(t,F_BODY,1144,y+12,C_TEXT_DIM,"<     >");
        else gfx_text(t,F_BODY,1144,y+12,C_TEXT_DIM,">");
    }
    const char *detail = note[0] ? note : !editable ? "Settings are read-only." :
                         row==ChordRow ? "Xbox modes only. Off sends both stick clicks to the game." :
                         row==0 ? "Range: 0 to 127" : row==1 ? "Range: 0 to 255" : "";
    if (detail[0]) {
        gfx_rrect(t,676,188,540,40,8,C_SURFACE);
        gfx_text_wrap(t,F_SMALL,692,194,508,2,C_TEXT,detail);
    }
    if (dirty || hid_dirty)
        gfx_text_right(t,F_BODYB,1216,155,C_WARN,"Unsaved changes");
    if (row>=RemapRow && editable) ui_help(t,64,"Cross",row==ApplyRow ? "Apply" : "Select");
    ui_help(t,232,"Circle","Back");
    ui_help(t,400,"Left / Right","Adjust");
    ui_help(t,645,"Triangle","Check revision");
    if (row==0) ui_help(t,958,"Square","Measure rest");
    if (row==AutoRow) ui_help(t,958,"Square","Disable auto preset");
}
