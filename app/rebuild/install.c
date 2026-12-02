#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>
#include "update.h"
#include "update_key.h"

#define BUNDLED "/app0/assets/payload/AnyController.elf"
#define ACTIVE "/data/payloads/AnyController.elf"
#define BACKUP ACTIVE ".companion-backup"
#define STAGED ACTIVE ".companion-stage"
#define PREVIOUS ACTIVE ".companion-previous"
#define MANIFEST "/data/AnyController.installed"
#define MANIFEST_TEMP MANIFEST ".companion-stage"

extern void xcp_sha256_hex(const void *, int, char *);
static unsigned char bytes[1024 * 1024];
static unsigned char capsule[XCP_UPDATE_HEADER + XCP_UPDATE_ELF_MAX + XCP_UPDATE_SIGNATURE];

static bool installed_sequence(uint32_t *sequence)
{
    *sequence = 0;
    FILE *file = fopen(MANIFEST, "rb");
    if (!file) return errno == ENOENT;
    char line[256];
    bool seen = false, ok = true;
    while (fgets(line,sizeof(line),file)) {
        if (!strchr(line,'\n')) { ok = false; break; }
        if (strncmp(line,"signed_sequence=",16)) continue;
        if (seen) { ok = false; break; }
        seen = true;
        uint32_t value = 0;
        const char *digit = line + 16;
        if (*digit < '0' || *digit > '9') { ok = false; break; }
        for (; *digit >= '0' && *digit <= '9'; ++digit) {
            unsigned add = (unsigned)(*digit - '0');
            if (value > (UINT32_MAX - add) / 10u) { ok = false; break; }
            value = value * 10u + add;
        }
        if (!ok || strcmp(digit,"\n")) { ok = false; break; }
        *sequence = value;
    }
    if (ferror(file)) ok = false;
    fclose(file);
    return ok;
}

bool xcp_update_has_key(void)
{
    return XCP_UPDATE_KEY_PROVISIONED != 0;
}

const char *xcp_update_check(const unsigned char *data, size_t len, xcp_update_info *info)
{
    if (!xcp_update_has_key()) return "This build has no update signing key.";
    if (xcp_update_verify(data,len,xcp_update_public_key,info))
        return "Update signature or ELF is invalid.";
    uint32_t installed;
    if (!installed_sequence(&installed)) return "Installed release sequence could not be read.";
    if (info->sequence <= installed) return "This release is already installed or older.";
    return NULL;
}

const char *xcp_update_inspect(xcp_update_info *info)
{
    if (!XCP_UPDATE_KEY_PROVISIONED) return "This build has no update signing key.";
    struct stat statbuf;
    char path[64] = "";
    for (unsigned i = 0; i < 8; ++i) {
        char candidate[64];
        snprintf(candidate,sizeof(candidate),"/mnt/usb%u/AnyController.xcpupdate",i);
        if (stat(candidate,&statbuf) != 0 || !S_ISREG(statbuf.st_mode)) continue;
        if (path[0]) return "Multiple update files found. Leave one USB update connected.";
        strcpy(path,candidate);
    }
    if (!path[0]) return "Put AnyController.xcpupdate at the root of a USB drive.";
    FILE *file = fopen(path,"rb");
    if (!file) return "Could not read the USB update.";
    size_t len = fread(capsule,1,sizeof(capsule),file);
    int trailing = fgetc(file);
    bool complete = !ferror(file) && trailing == EOF;
    fclose(file);
    return complete ? xcp_update_check(capsule,len,info) : "Could not read the complete USB update.";
}

static size_t read_elf(const char *path, char hash[65])
{
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    size_t count = fread(bytes, 1, sizeof(bytes), file);
    int extra = fgetc(file);
    bool bad = ferror(file);
    fclose(file);
    if (bad || extra != EOF || count < 64 ||
        memcmp(bytes, "\x7f" "ELF\x02\x01\x01", 7) ||
        bytes[16] != 3 || bytes[17] != 0 || bytes[18] != 62 || bytes[19] != 0)
        return 0;
    xcp_sha256_hex(bytes, (int)count, hash);
    return count;
}

static bool write_bytes(const char *path, const void *data, size_t size)
{
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool complete = fwrite(data, 1, size, file) == size;
    return fclose(file) == 0 && complete;
}

static const char *apply_payload(bool restore, const xcp_update_info *update,
                                 const unsigned char *signed_data, const char *source)
{
    struct stat statbuf;
    char hash[65], staged_hash[65], manifest[220];
    if (mkdir("/data/payloads", 0755) && errno != EEXIST)
        return "Could not open the payload directory.";

    if (stat(PREVIOUS, &statbuf) == 0) {
        if (!restore || stat(ACTIVE, &statbuf) == 0 || errno != ENOENT)
            return "Recovery ELF exists. Archive it before replacing the installed file.";
        char recovery_hash[65];
        if (!read_elf(PREVIOUS, recovery_hash) || rename(PREVIOUS, ACTIVE))
            return "Could not recover the previous file. The recovery ELF was retained.";
        return "Previous ELF recovered. Open Diagnostics to check the manifest.";
    }
    if (errno != ENOENT) return "Could not check the recovery file.";

    uint32_t sequence;
    if (!installed_sequence(&sequence)) return "Installed release sequence could not be read.";
    size_t size;
    if (update) {
        if (update->sequence <= sequence) return "This release is already installed or older.";
        sequence = update->sequence;
        size = update->length;
        memcpy(bytes,signed_data + XCP_UPDATE_HEADER,size);
        strcpy(hash,update->sha256);
    } else size = read_elf(restore ? BACKUP : BUNDLED, hash);
    if (!size) return restore ? "No readable backup ELF." : "No valid bundled ELF in this build.";
    bool had_active = stat(ACTIVE, &statbuf) == 0;
    if (!had_active && errno != ENOENT) return "Could not check the installed file.";
    if (!write_bytes(STAGED, bytes, size) ||
        read_elf(STAGED, staged_hash) != size || strcmp(hash, staged_hash)) {
        remove(STAGED);
        return "Staged ELF verification failed. Installation cancelled.";
    }
    int written = snprintf(manifest, sizeof(manifest),
                           "size=%u\nsha256=%s\nsource=%s\nsigned_sequence=%u\n",
                           (unsigned)size, hash, update ? source :
                           restore ? "companion-backup" : "companion-package", (unsigned)sequence);
    if (written < 0 || (size_t)written >= sizeof(manifest) ||
        !write_bytes(MANIFEST_TEMP, manifest, (size_t)written)) {
        remove(STAGED);
        return "Could not stage the integrity manifest.";
    }
    if (had_active && !restore && !update && stat(BACKUP, &statbuf) == 0) {
        remove(STAGED);
        remove(MANIFEST_TEMP);
        return "A backup already exists. Archive it before installing another build.";
    }
    if (had_active && rename(ACTIVE, PREVIOUS)) {
        remove(STAGED);
        remove(MANIFEST_TEMP);
        return "Could not reserve the previous installed file.";
    }
    bool installed = rename(STAGED, ACTIVE) == 0;
    if (!installed || read_elf(ACTIVE, staged_hash) != size || strcmp(hash, staged_hash) ||
        rename(MANIFEST_TEMP, MANIFEST)) {
        if (installed && remove(ACTIVE))
            return "Could not remove failed installation. Previous file retained for recovery.";
        if (had_active && rename(PREVIOUS, ACTIVE))
            return "Automatic rollback failed. Previous file retained for recovery.";
        remove(STAGED);
        remove(MANIFEST_TEMP);
        return "Verification or manifest update failed. Previous installation restored.";
    }
    if (had_active && (restore ? remove(PREVIOUS) : rename(PREVIOUS, BACKUP)))
        return "File verified. Previous ELF retained at the recovery path below.";
    return update ? "Signed update installed. Restart AnyController." :
           restore ? "Backup restored and verified." : "Bundled ELF installed and verified.";
}

const char *install_payload(bool restore)
{
    return apply_payload(restore,NULL,NULL,NULL);
}

const char *install_signed_update(const xcp_update_info *reviewed)
{
    xcp_update_info update;
    const char *error = xcp_update_inspect(&update);
    if (error) return error;
    if (update.sequence != reviewed->sequence || update.length != reviewed->length ||
        strcmp(update.sha256,reviewed->sha256)) return "The USB update changed. Review it again.";
    return apply_payload(false,&update,capsule,"signed-usb");
}

const char *xcp_update_apply_download(const unsigned char *data, size_t len,
                                      const xcp_update_info *reviewed)
{
    xcp_update_info update;
    const char *error = xcp_update_check(data,len,&update);
    if (error) return error;
    if (update.sequence != reviewed->sequence || update.length != reviewed->length ||
        strcmp(update.sha256,reviewed->sha256)) return "The downloaded update changed. Check again.";
    return apply_payload(false,&update,data,"signed-https");
}
