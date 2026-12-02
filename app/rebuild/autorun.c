#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define INI "/data/GoldHEN/payloads.ini"
#define BACKUP INI ".anycontroller.bak"
#define STAGED INI ".anycontroller.tmp"
#define ACTIVE "/data/payloads/AnyController.elf"
enum { Limit = 16384 };
static char before[Limit + 1], after[Limit + 1], check[Limit + 1];

static int read_ini(const char *path, char *data)
{
    FILE *file = fopen(path, "rb");
    if (!file) return errno == ENOENT ? -1 : -2;
    size_t n = fread(data, 1, Limit + 1, file);
    bool valid = !ferror(file) && n <= Limit && !memchr(data, 0, n);
    fclose(file);
    return valid ? (int)n : -2;
}

static bool write_verified(const char *path, const char *data, size_t size)
{
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool written = fwrite(data, 1, size, file) == size;
    return fclose(file) == 0 && written &&
           read_ini(path, check) == (int)size && !memcmp(data, check, size);
}

static bool equal(const char *start, const char *end, const char *value)
{
    return (size_t)(end - start) == strlen(value) && !memcmp(start, value, end - start);
}

/* Inspect only whole keys inside AutoRun sections. Copy every other byte as-is. */
static int edit(const char *data, size_t size, bool enable, bool *registered)
{
    const char *newline = "\n";
    bool in_autorun = false, added = false;
    const char *end = data + size;
    size_t used = 0;
    *registered = false;
    if (size >= 3 && !memcmp(data, "\xef\xbb\xbf", 3)) {
        memcpy(after, data, 3);
        data += 3;
        used = 3;
    }
    while (data < end) {
        const char *lf = memchr(data, '\n', end - data);
        const char *next = lf ? lf + 1 : end;
        const char *left = data;
        const char *right = lf ? lf : end;
        if (lf && lf > data && lf[-1] == '\r') newline = "\r\n";
        while (left < right && (*left == ' ' || *left == '\t')) ++left;
        while (left < right && (right[-1] == ' ' || right[-1] == '\t' || right[-1] == '\r')) --right;
        bool target = false;
        if (left < right && *left == '[') {
            const char *close = memchr(left, ']', right - left);
            if (!close) return -1;
            in_autorun = close - left == 8 && strncasecmp(left, "[AutoRun]", 9) == 0;
        } else if (in_autorun && left < right && *left != '#' && *left != ';') {
            const char *equals = memchr(left, '=', right - left);
            if (equals) {
                const char *key_end = equals;
                while (left < key_end && (key_end[-1] == ' ' || key_end[-1] == '\t')) --key_end;
                target = equal(left, key_end, ACTIVE) ||
                         equal(left, key_end, "/user" ACTIVE);
                const char *value = equals + 1;
                while (value < right && (*value == ' ' || *value == '\t')) ++value;
                if (target && value < right && *value++ == '1') {
                    while (value < right && (*value == ' ' || *value == '\t')) ++value;
                    if (value == right || *value == '#' || *value == ';') *registered = true;
                }
            }
        }
        if (!target) {
            size_t len = (size_t)(next - data);
            if (len > Limit - used) return -1;
            memcpy(after + used, data, len);
            used += len;
            if (enable && !added && left < right && *left == '[' && in_autorun) {
                int n = snprintf(after + used, sizeof(after) - used, "%s" ACTIVE " = 1%s",
                                 lf ? "" : newline, newline);
                if (n < 0 || (size_t)n >= sizeof(after) - used) return -1;
                used += (size_t)n;
                added = true;
            }
        }
        data = next;
    }
    if (enable && !added) {
        /* No AutoRun section exists yet. */
        int n = snprintf(after + used, sizeof(after) - used, "%s[AutoRun]%s" ACTIVE " = 1%s",
                         used && after[used - 1] != '\n' ? newline : "", newline, newline);
        if (n < 0 || (size_t)n >= sizeof(after) - used) return -1;
        used += (size_t)n;
    }
    return (int)used;
}

int autorun_state(void)
{
    int size = read_ini(INI, before);
    bool registered;
    if (size == -1) return 0;
    if (size < 0 || edit(before, (size_t)size, false, &registered) < 0) return -1;
    return registered;
}

const char *autorun_change(bool enable)
{
    int size = read_ini(INI, before);
    bool registered;
    if (enable) {
        FILE *payload = fopen(ACTIVE, "rb");
        if (!payload) return "Install the controller payload before enabling AutoRun.";
        fclose(payload);
    }
    if (size < -1) return "Could not read the complete GoldHEN configuration.";
    int length = edit(before, size < 0 ? 0 : (size_t)size, enable, &registered);
    if (length < 0) return "Unsupported GoldHEN configuration format or size.";
    if ((length == size && !memcmp(before, after, length)) || (size == -1 && length == 0))
        return enable ? "AutoRun already enabled." : "AutoRun already disabled.";
    if (size >= 0 && !write_verified(BACKUP, before, (size_t)size))
        return "Could not verify the backup. Save cancelled.";
    if (!write_verified(STAGED, after, (size_t)length)) {
        remove(STAGED);
        return "Could not verify the staged configuration.";
    }
    if (read_ini(INI, check) != size || (size >= 0 && memcmp(before, check, size))) {
        remove(STAGED);
        return "Configuration changed on disk. Reopen Installation.";
    }
    if (rename(STAGED, INI)) {
        remove(STAGED);
        return "Could not replace the GoldHEN configuration.";
    }
    if (read_ini(INI, check) != length || memcmp(after, check, length)) {
        bool restored = size < 0
            ? remove(INI) == 0
            : write_verified(STAGED, before, (size_t)size) && rename(STAGED, INI) == 0 &&
              read_ini(INI, check) == size && !memcmp(check, before, size);
        if (restored) return "Verification failed. Previous AutoRun configuration restored.";
        return size < 0 ? "Verification failed. Could not remove the new AutoRun file."
                        : "Verification failed. The original is in payloads.ini.anycontroller.bak.";
    }
    return enable ? "AutoRun enabled. It takes effect at the next GoldHEN startup." : "AutoRun disabled.";
}
