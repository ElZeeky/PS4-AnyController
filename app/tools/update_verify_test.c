#include "update.h"
#include "update_http.h"
#include "monocypher-ed25519.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    enum { ElfSize = 64, MessageSize = XCP_UPDATE_HEADER + ElfSize };
    uint8_t capsule[MessageSize + XCP_UPDATE_SIGNATURE] = "XCPUPD1\n";
    uint8_t seed[32] = {1}, public_key[32], secret_key[64];
    xcp_update_info info;

    capsule[8] = 42;
    capsule[12] = ElfSize;
    uint8_t *elf = capsule + XCP_UPDATE_HEADER;
    memcpy(elf,"\x7f" "ELF\x02\x01\x01",7);
    elf[16] = 3;
    elf[18] = 62;
    crypto_ed25519_key_pair(secret_key,public_key,seed);
    crypto_ed25519_sign(capsule + MessageSize,secret_key,capsule,MessageSize);
    if (xcp_update_verify(capsule,sizeof(capsule),public_key,&info) ||
        info.sequence != 42 || info.length != ElfSize || strlen(info.sha256) != 64) return 1;

    if (!xcp_update_verify(capsule,sizeof(capsule) - 1,public_key,&info)) return 2;
    capsule[8] ^= 1;
    if (!xcp_update_verify(capsule,sizeof(capsule),public_key,&info)) return 3;
    capsule[8] ^= 1;
    elf[ElfSize - 1] ^= 1;
    if (!xcp_update_verify(capsule,sizeof(capsule),public_key,&info)) return 4;
    elf[ElfSize - 1] ^= 1;
    public_key[0] ^= 1;
    if (!xcp_update_verify(capsule,sizeof(capsule),public_key,&info)) return 5;
    public_key[0] ^= 1;
    elf[18] = 3;
    crypto_ed25519_sign(capsule + MessageSize,secret_key,capsule,MessageSize);
    if (!xcp_update_verify(capsule,sizeof(capsule),public_key,&info)) return 6;
    printf("Signed update verifier passed all six cases.\n");
    static const char location[] =
        "HTTP/1.1 302 Found\r\nLoCaTiOn: "
        XCP_UPDATE_RELEASE_PATH "download/v1.2.0/" XCP_UPDATE_ASSET "\r\n\r\n";
    char next[XCP_UPDATE_URL_MAX];
    if (!xcp_update_url_allowed(XCP_UPDATE_URL) ||
        !xcp_update_redirect(location,sizeof(location),true,next) ||
        strcmp(next,"https://github.com" XCP_UPDATE_RELEASE_PATH "download/v1.2.0/" XCP_UPDATE_ASSET))
        return 7;
    if (xcp_update_redirect(location,sizeof(location),false,next)) return 8;
    static const char cdn[] = "Location: https://release-assets.githubusercontent.com/a/b?sig=a%2Bz\r\n";
    if (!xcp_update_redirect(cdn,sizeof(cdn),true,next)) return 9;
    static const char duplicate[] = "Location: " XCP_UPDATE_URL "\r\nLocation: " XCP_UPDATE_URL "\r\n";
    if (xcp_update_redirect(duplicate,sizeof(duplicate),true,next)) return 10;
    static const char multiline[] = "Location: " XCP_UPDATE_URL "\r\n folded\r\n";
    if (xcp_update_redirect(multiline,sizeof(multiline),true,next)) return 11;
    static const char invalid[] = "Location: " XCP_UPDATE_URL "\x00" "junk\r\n";
    if (xcp_update_redirect(invalid,sizeof(invalid),true,next)) return 12;
    const char *const denied[] = {
        "http://github.com" XCP_UPDATE_RELEASE_PATH "latest/download/" XCP_UPDATE_ASSET,
        "https://github.com.evil.example" XCP_UPDATE_RELEASE_PATH "latest/download/" XCP_UPDATE_ASSET,
        "https://github.com@evil.example/a",
        "https://github.com" XCP_UPDATE_RELEASE_PATH "download/../" XCP_UPDATE_ASSET,
        ("https://github.com/other/repo/releases/download/v1/" XCP_UPDATE_ASSET),
        "https://release-assets.githubusercontent.com\\@evil.example/path",
        "https://release-assets.githubusercontent.com:443/path",
        "https://objects.githubusercontent.com/a#fragment"
    };
    for (size_t i=0; i<sizeof(denied)/sizeof(denied[0]); ++i)
        if (xcp_update_url_allowed(denied[i])) return 13;
    printf("Update redirect policy passed all fourteen cases.\n");
    return 0;
}
