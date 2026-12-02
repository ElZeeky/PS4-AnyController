/*
 * app/host/host_redirect.h - force-included into every companion source file.
 *
 * The companion reads and writes absolute console paths ("/data/...", "/app0/...").
 * On a PC those must land in a sandbox folder instead, so every file call below is
 * routed through host_fs.c, which prefixes XCP_HOST_ROOT (default app/host/sandbox).
 */
#ifndef XCP_HOST_REDIRECT_H
#define XCP_HOST_REDIRECT_H

#include <stdio.h>
#include <sys/stat.h>

FILE *host_fopen(const char *path, const char *mode);
int host_stat(const char *path, struct stat *st);
int host_mkdir(const char *path, int mode);
int host_rename(const char *from, const char *to);
int host_remove(const char *path);

#define fopen(p, m) host_fopen((p), (m))
#define stat(p, s) host_stat((p), (s))
#define mkdir(p, m) host_mkdir((p), (m))
#define rename(a, b) host_rename((a), (b))
#define remove(p) host_remove((p))

#endif
