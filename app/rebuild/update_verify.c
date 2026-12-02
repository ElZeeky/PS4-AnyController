#include "update.h"
#include "monocypher-ed25519.h"
#include <string.h>

void xcp_sha256_hex(const void *, int, char *);

static uint32_t decode_u32(const uint8_t *v)
{
    return (uint32_t)v[0] | (uint32_t)v[1] << 8 |
           (uint32_t)v[2] << 16 | (uint32_t)v[3] << 24;
}

int xcp_update_verify(const uint8_t *data, size_t len, const uint8_t key[32],
                      xcp_update_info *info)
{
    if (len < XCP_UPDATE_HEADER + XCP_UPDATE_SIGNATURE ||
        memcmp(data,"XCPUPD1\n",8)) return -1;
    uint32_t sequence = decode_u32(data + 8);
    uint32_t elf_len = decode_u32(data + 12);
    if (!sequence || elf_len < 64 || elf_len > XCP_UPDATE_ELF_MAX ||
        len != XCP_UPDATE_HEADER + elf_len + XCP_UPDATE_SIGNATURE) return -1;
    size_t signed_len = XCP_UPDATE_HEADER + elf_len;
    if (crypto_ed25519_check(data + signed_len, key, data, signed_len)) return -1;

    const uint8_t *elf = data + XCP_UPDATE_HEADER;
    if (memcmp(elf,"\x7f" "ELF\x02\x01\x01",7) ||
        elf[16] != 3 || elf[17] || elf[18] != 62 || elf[19]) return -1;
    info->sequence = sequence;
    info->length = elf_len;
    xcp_sha256_hex(elf,(int)elf_len,info->sha256);
    return 0;
}
