#ifndef XCP_UPDATE_HTTP_H
#define XCP_UPDATE_HTTP_H

#include <stdbool.h>
#include <stddef.h>

#define XCP_UPDATE_URL_MAX 4096u
#define XCP_UPDATE_RELEASE_PATH "/ElZeeky/PS4-AnyController/releases/"
#define XCP_UPDATE_ASSET "AnyController.xcpupdate"
#define XCP_UPDATE_URL "https://github.com" XCP_UPDATE_RELEASE_PATH "latest/download/" XCP_UPDATE_ASSET

bool xcp_update_url_allowed(const char *url);
bool xcp_update_redirect(const char *headers, size_t size, bool from_github,
                         char next[XCP_UPDATE_URL_MAX]);

#endif
