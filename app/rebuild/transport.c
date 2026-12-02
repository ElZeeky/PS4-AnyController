#include <stdio.h>
#include <string.h>
#include <stdbool.h>

/* Only emit known event names and numeric return codes. Device-supplied
   strings and unrelated messages stay on the console. */
void transport_summary(char *out, size_t cap)
{
    FILE *file = fopen("/data/AnyController.log", "rb");
    if (!file) { snprintf(out, cap, "Payload log unavailable.\n"); return; }
    if (fseek(file, 0, SEEK_END)) goto read_error;
    long end = ftell(file);
    if (end < 0) goto read_error;
    long start = end > 65536 ? end - 65536 : 0;
    if (fseek(file, start, SEEK_SET)) goto read_error;
    char line[512], events[12][96] = {{0}};
    unsigned count = 0, timeouts = 0, errors = 0, opens = 0;
    unsigned calibration = 0, interrupt_input = 0, control_input = 0, control_failed = 0;
    unsigned rejected = 0, undecoded = 0;
    long remaining = end - start;
    bool partial = start != 0;
    while (remaining > 0) {
        int limit = remaining < (long)sizeof(line)-1 ? (int)remaining+1 : (int)sizeof(line);
        if (!fgets(line, limit, file)) break;
        size_t length = strlen(line);
        if (!length) break;
        remaining -= (long)length;
        bool skip = partial;
        partial = line[length-1] != '\n';
        if (skip || partial) continue;
        const char *event = NULL;
        char detail[96];
        unsigned ep, code, bytes;
        char *read = strstr(line, "read: ep ");
        int fields = read ? sscanf(read,"read: ep 0x%2x ret=0x%8x transferred=%u",&ep,&code,&bytes) : 0;
        if (fields >= 2) {
            if (fields == 3)
                snprintf(detail,sizeof(detail),"USB read error, endpoint 0x%02X, return 0x%08X, bytes %u",ep,code,bytes);
            else
                snprintf(detail,sizeof(detail),"USB read error, endpoint 0x%02X, return 0x%08X",ep,code);
            event=detail;
            ++errors;
        } else if (read && strstr(read,"timeout")) { event="USB read timeout"; ++timeouts; }
        else if (strstr(line," opened ")) { event="USB interface opened"; ++opens; }
        else if (strstr(line,"usb: 0 device(s) visible")) event="USB bus empty";
        else if (strstr(line,"sceUsbdOpen failed")) event="USB open failed";
        else if (strstr(line,"DualSense interrupt: valid USB input report")) {
            event="DualSense input received over interrupt USB"; ++interrupt_input;
        } else if (strstr(line,"DualSense interrupt: invalid input frame")) {
            event="DualSense interrupt report rejected"; ++rejected;
        } else if (strstr(line,"control polling works")) {
            event="DualSense input received over the control pipe"; ++control_input;
        } else if (strstr(line,"control polling failed")) {
            event="Control polling failed"; ++control_failed;
        } else if (strstr(line,"reports arrive but none decode as")) {
            event="Input received but did not decode"; ++undecoded;
        }
        else if (strstr(line,"DualSense probe: GET_REPORT(feature 0x05)") &&
                 strstr(line," -> 41")) {
            event="DualSense calibration received (no input evidence)"; ++calibration;
        }
        else if (strstr(line,"as disconnect")) event="Read classified as disconnect";
        if (event) {
            snprintf(events[count % 12],sizeof(events[0]),"%s",event);
            ++count;
        }
    }
    if (ferror(file)) goto read_error;
    fclose(file);
    int n=snprintf(out,cap,"Recent payload log (%ld bytes scanned)\nOpens: %u   Read errors: %u   Timeouts: %u\n",
                   end-start,opens,errors,timeouts);
    if (n<0 || (size_t)n>=cap) return;
    size_t used=(size_t)n;
    for (unsigned i=count>12?count-12:0; i<count; ++i) {
        n=snprintf(out+used,cap-used,"%s\n",events[i%12]);
        if(n<0 || (size_t)n>=cap-used) return;
        used+=(size_t)n;
    }
    if (!count) {
        n = snprintf(out+used,cap-used,"No recognized USB events in this excerpt.\n");
        if (n<0 || (size_t)n>=cap-used) return;
        used += (size_t)n;
    }
    snprintf(out+used,cap-used,
             "Evidence in scanned log: calibration=%u interrupt_input=%u control_input=%u control_failed=%u rejected=%u undecoded=%u\n",
             calibration,interrupt_input,control_input,control_failed,rejected,undecoded);
    return;
read_error:
    fclose(file);
    snprintf(out,cap,"Payload log could not be read.\n");
}
