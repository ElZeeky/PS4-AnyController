/* app/host/host_fs.c - the sandbox behind host_redirect.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#endif

static const char *root(void)
{
    const char *r = getenv("XCP_HOST_ROOT");
    return r && *r ? r : "build/sim/sandbox";
}

static const char *map(const char *path, char *out, size_t cap)
{
    snprintf(out, cap, "%s%s", root(), path);
    return out;
}

FILE *host_fopen(const char *path, const char *mode)
{
    char full[1024];
    return fopen(map(path, full, sizeof(full)), mode);
}

int host_stat(const char *path, struct stat *st)
{
    char full[1024];
    return stat(map(path, full, sizeof(full)), st);
}

int host_mkdir(const char *path, int mode)
{
    char full[1024];
    map(path, full, sizeof(full));
#ifdef _WIN32
    (void)mode;
    return _mkdir(full);
#else
    return mkdir(full, (mode_t)mode);
#endif
}

int host_rename(const char *from, const char *to)
{
    char a[1024], b[1024];
    map(from, a, sizeof(a));
    map(to, b, sizeof(b));
#ifdef _WIN32
    /* PS4 rename() replaces the target; the Windows one refuses to. */
    return MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
#else
    return rename(a, b);
#endif
}

int host_remove(const char *path)
{
    char full[1024];
    return remove(map(path, full, sizeof(full)));
}
