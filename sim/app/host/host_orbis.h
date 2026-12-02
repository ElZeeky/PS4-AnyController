/*
 * app/host/host_orbis.h - just enough of the OpenOrbis API for app/rebuild/main.c
 * to compile and run on a PC, unchanged. Only the calls the companion actually
 * makes are provided; this is a simulator, not a port.
 */
#ifndef XCP_HOST_ORBIS_H
#define XCP_HOST_ORBIS_H

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

#define ORBIS_USER_SERVICE_MAX_LOGIN_USERS 4
#define ORBIS_USER_SERVICE_USER_ID_INVALID (-1)
#define ORBIS_KERNEL_PRIO_FIFO_NORMAL 700
#define ORBIS_VIDEO_USER_MAIN 255
#define ORBIS_VIDEO_OUT_BUS_MAIN 0
#define ORBIS_VIDEO_OUT_FLIP_VSYNC 1

typedef struct { uint8_t x, y; } OrbisPadStick;
typedef struct { uint8_t l2, r2; } OrbisPadAnalog;
typedef struct {
    uint32_t buttons;
    OrbisPadStick leftStick, rightStick;
    OrbisPadAnalog analogButtons;
    int connected;
} OrbisPadData;
typedef struct { uint8_t largeMotor, smallMotor; } OrbisPadVibeParam;
typedef struct { uint8_t r, g, b, a; } OrbisPadColor;
typedef struct { int32_t userId[ORBIS_USER_SERVICE_MAX_LOGIN_USERS]; } OrbisUserServiceLoginUserIdList;
typedef struct { int32_t priority; } OrbisUserServiceInitializeParams;
typedef struct { int unused; } OrbisVideoOutBufferAttribute;

int scePadInit(void);
int scePadOpen(int userId, int type, int index, void *param);
int scePadGetHandle(int userId, int type, int index);
int scePadClose(int handle);
int scePadReadState(int handle, OrbisPadData *data);
int scePadSetVibration(int handle, const OrbisPadVibeParam *param);
int scePadSetLightBar(int handle, const OrbisPadColor *color);
int scePadResetLightBar(int handle);

int sceUserServiceInitialize(const OrbisUserServiceInitializeParams *params);
int sceUserServiceGetInitialUser(int *userId);
int sceUserServiceGetLoginUserIdList(OrbisUserServiceLoginUserIdList *list);

int sceSystemServiceLoadExec(const char *path, char *const argv[]);

int sceVideoOutOpen(int userId, int type, int index, const void *param);
int sceVideoOutClose(int handle);
void sceVideoOutSetBufferAttribute(OrbisVideoOutBufferAttribute *attr, unsigned pixelFormat,
                                   unsigned tilingMode, unsigned aspect,
                                   unsigned width, unsigned height, unsigned pitch);
int sceVideoOutRegisterBuffers(int handle, int startIndex, void *const *addresses,
                               int bufferNum, const OrbisVideoOutBufferAttribute *attr);
int sceVideoOutIsFlipPending(int handle);
int sceVideoOutSubmitFlip(int handle, int bufferIndex, unsigned flipMode, int64_t arg);

uint64_t sceKernelGetProcessTime(void);
int sceKernelUsleep(unsigned usec);
size_t sceKernelGetDirectMemorySize(void);
int sceKernelAllocateDirectMemory(off_t searchStart, off_t searchEnd, size_t length,
                                  size_t alignment, int type, off_t *physAddrOut);
int sceKernelMapDirectMemory(void **addr, size_t length, int prot, int flags,
                             off_t directMemoryStart, size_t alignment);
int sceKernelReleaseDirectMemory(off_t start, size_t length);
int sceKernelMunmap(void *addr, size_t length);

#endif
