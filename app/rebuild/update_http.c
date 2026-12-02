#include "update_http.h"
#include <string.h>

bool xcp_update_url_allowed(const char *url)
{
    for (const unsigned char *p = (const unsigned char *)url; *p; ++p)
        if (*p <= 32 || *p >= 127 || *p == '\\' || *p == '#') return false;
    if (!strcmp(url,XCP_UPDATE_URL)) return true;
    static const char release[] = "https://github.com" XCP_UPDATE_RELEASE_PATH "download/";
    if (!strncmp(url,release,sizeof(release)-1)) {
        const char *tag = url + sizeof(release)-1;
        const char *end = strchr(tag,'/');
        if (!end || end == tag || (size_t)(end-tag) > 128 ||
            strcmp(end+1,XCP_UPDATE_ASSET)) return false;
        for (const char *p = tag; p < end; ++p)
            if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                  (*p >= '0' && *p <= '9') || strchr("._-",*p))) return false;
        return !((end-tag == 1 && tag[0] == '.') ||
                 (end-tag == 2 && tag[0] == '.' && tag[1] == '.'));
    }
    static const char cdn[] = "https://release-assets.githubusercontent.com/";
    static const char objects[] = "https://objects.githubusercontent.com/";
    return (!strncmp(url,cdn,sizeof(cdn)-1) && url[sizeof(cdn)-1]) ||
           (!strncmp(url,objects,sizeof(objects)-1) && url[sizeof(objects)-1]);
}

static bool location_name(const char *header)
{
    static const char name[] = "location:";
    for (size_t i = 0; i < sizeof(name)-1; ++i) {
        char ch = header[i];
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch + 'a'-'A');
        if (ch != name[i]) return false;
    }
    return true;
}

bool xcp_update_redirect(const char *headers, size_t size, bool from_github,
                         char next[XCP_UPDATE_URL_MAX])
{
    static const char origin[] = "https://github.com";
    bool found = false;
    if (!headers || size > 16384) return false;
    if (size && headers[size-1] == 0) --size;
    if (memchr(headers,0,size)) return false;
    for (size_t i = 0; i < size;) {
        const char *line = headers + i;
        const char *end = memchr(line,'\n',size-i);
        if (!end) end = headers + size;
        i = (size_t)(end-headers) + 1;
        if (end > line && end[-1] == '\r') --end;
        if (end == line) break;
        if (line[0] == ' ' || line[0] == '\t') return false;
        if (end-line < 9 || !location_name(line)) continue;
        if (found) return false;
        line += 9;
        while (line < end && (*line == ' ' || *line == '\t')) ++line;
        while (end > line && (end[-1]==' ' || end[-1]=='\t')) --end;
        size_t length = (size_t)(end-line), prefix = 0;
        if (length > 1 && line[0] == '/' && line[1] != '/' && from_github) {
            prefix = sizeof(origin)-1;
            memcpy(next,origin,prefix);
        }
        if (!length || length >= XCP_UPDATE_URL_MAX-prefix) return false;
        memcpy(next+prefix,line,length);
        next[prefix+length] = 0;
        found = true;
    }
    return found && xcp_update_url_allowed(next);
}
