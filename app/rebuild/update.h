#ifndef XCP_UPDATE_H
#define XCP_UPDATE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define XCP_UPDATE_ELF_MAX (1024u * 1024u)
#define XCP_UPDATE_HEADER 16u
#define XCP_UPDATE_SIGNATURE 64u

typedef struct {
    uint32_t sequence;
    size_t length;
    char sha256[65];
} xcp_update_info;

/* A successful result authenticates the header and ELF against the pinned key. */
int xcp_update_verify(const uint8_t *data, size_t len, const uint8_t key[32],
                      xcp_update_info *info);
const char *xcp_update_inspect(xcp_update_info *info);
const char *install_signed_update(const xcp_update_info *reviewed);
bool xcp_update_has_key(void);
const char *xcp_update_check(const unsigned char *data, size_t len, xcp_update_info *info);
const char *xcp_update_apply_download(const unsigned char *data, size_t len,
                                      const xcp_update_info *reviewed);
const char *xcp_update_online_start(void);
void xcp_update_online_cancel(void);
bool xcp_update_online_poll(const char **error, xcp_update_info *info);
const char *install_online_update(const xcp_update_info *reviewed);

#endif
