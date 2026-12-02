#include "update.h"
#include "update_http.h"
#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>
#include <string.h>

/* OpenOrbis declares several setters without their signatures. */
extern int xcp_http_redirect_mode(int,int) __asm__("sceHttpSetAutoRedirect");
extern int xcp_http_recv_timeout(int,unsigned) __asm__("sceHttpSetRecvTimeOut");
extern int xcp_http_resolve_retry(int,int) __asm__("sceHttpSetResolveRetry");
extern int xcp_http_header_limit(int,unsigned) __asm__("sceHttpSetResponseHeaderMaxSize");

enum {
    VerifyServer=0x01, VerifyHostname=0x04, VerifyExpiry=0x08,
    VerifyStartDate=0x10, VerifyTrustedCA=0x20,
    TransferTimeout=4000000, DownloadBudget=30000000,
    NetAlreadyInitialized=(int32_t)0x80410110u,
    CapsuleLimit=XCP_UPDATE_HEADER+XCP_UPDATE_ELF_MAX+XCP_UPDATE_SIGNATURE
};

static unsigned char download[CapsuleLimit];
static size_t download_size;
static unsigned done, canceled;
static bool started;
static OrbisPthread worker;
static const char *result;
static xcp_update_info verified;

static int check_certificate(int ssl, uint32_t errors, void *const chain[], int count, void *arg)
{
    (void)ssl; (void)arg;
    return errors == 0 && count > 0 && chain && chain[0] ? 0 : -1;
}

static bool stop_requested(uint64_t deadline)
{
    return __atomic_load_n(&canceled,__ATOMIC_RELAXED) || sceKernelGetProcessTime() >= deadline;
}

static const char *request_capsule(int template, uint64_t deadline)
{
    char url[XCP_UPDATE_URL_MAX] = XCP_UPDATE_URL;
    for (unsigned attempt=0; attempt<5; ++attempt) {
        if (stop_requested(deadline)) return "Update download was cancelled or timed out.";
        int connection = sceHttpCreateConnectionWithURL(template,url,false);
        if (connection < 0) return "Could not connect to the update server.";
        int request = sceHttpCreateRequestWithURL(connection,ORBIS_METHOD_GET,url,0);
        const char *error = "HTTPS request failed. Check network and console date.";
        bool follow = false;
        int status, auto_redirect = 1;
        if (request < 0 ||
            xcp_http_redirect_mode(request,0) < 0 ||
            sceHttpGetAutoRedirect(request,&auto_redirect) < 0 || auto_redirect ||
            sceHttpSendRequest(request,NULL,0) < 0 ||
            sceHttpGetStatusCode(request,&status) < 0) goto finish;

        if (status==301 || status==302 || status==303 || status==307 || status==308) {
            char *headers = NULL;
            size_t count = 0;
            bool from_github = !strncmp(url,"https://github.com/",sizeof("https://github.com/")-1);
            follow = sceHttpGetAllResponseHeaders(request,&headers,&count) >= 0 &&
                     xcp_update_redirect(headers,count,from_github,url);
            error = "Unexpected update server redirect.";
        } else if (status == 404) {
            error = "The latest release has no signed update asset.";
        } else if (status == 200) {
            size_t reported = 0;
            int kind;
            bool known_length = sceHttpGetResponseContentLength(request,&kind,&reported) >= 0 &&
                                kind == ORBIS_HTTP_CONTENTLEN_EXIST;
            if (known_length && reported > sizeof(download)) {
                error = "The update is too large.";
                goto finish;
            }
            download_size = 0;
            for (;;) {
                unsigned char extra;
                size_t left = sizeof(download)-download_size;
                if (stop_requested(deadline)) {
                    error = "Update download was cancelled or timed out.";
                    break;
                }
                int count = sceHttpReadData(request,left ? download+download_size : &extra,
                                            left > 32768 ? 32768u : left ? (unsigned)left : 1u);
                if (count < 0) break;
                if (count == 0) {
                    error = known_length && reported != download_size ?
                            "The update download was incomplete." : NULL;
                    break;
                }
                if ((size_t)count > left) { error = "The update is too large."; break; }
                download_size += (size_t)count;
            }
        } else error = "The update server returned an unexpected response.";

finish:
        if (request >= 0) sceHttpDeleteRequest(request);
        sceHttpDeleteConnection(connection);
        if (!follow) return error;
    }
    return "The update server sent too many redirects.";
}

static const char *download_capsule(void)
{
    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0 ||
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0 ||
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0)
        return "The network libraries are unavailable.";
    int net = sceNetInit();
    if (net < 0 && net != NetAlreadyInitialized) return "Could not start networking.";
    int pool = sceNetPoolCreate("anycontroller-update",256*1024,0);
    int ssl = pool < 0 ? -1 : sceSslInit(256*1024);
    int http = ssl < 0 ? -1 : sceHttpInit(pool,ssl,1024*1024);
    int template = http < 0 ? -1 :
                   sceHttpCreateTemplate(http,"AnyController-Companion/1.2",ORBIS_HTTP_VERSION_1_1,0);
    const char *error = "Could not configure authenticated HTTPS.";
    if (template >= 0 &&
        sceHttpsEnableOption(template,VerifyServer|VerifyHostname|VerifyExpiry|VerifyStartDate|VerifyTrustedCA) >= 0 &&
        sceHttpsSetSslCallback(template,check_certificate,NULL) >= 0 &&
        sceHttpSetResolveTimeOut(template,TransferTimeout) >= 0 &&
        xcp_http_resolve_retry(template,0) >= 0 &&
        sceHttpSetConnectTimeOut(template,TransferTimeout) >= 0 &&
        sceHttpSetSendTimeOut(template,TransferTimeout) >= 0 &&
        xcp_http_recv_timeout(template,TransferTimeout) >= 0 &&
        xcp_http_header_limit(template,16384) >= 0) {
        error = request_capsule(template,sceKernelGetProcessTime()+DownloadBudget);
    }
    if (template >= 0) sceHttpDeleteTemplate(template);
    if (http >= 0) sceHttpTerm(http);
    if (ssl >= 0) sceSslTerm(ssl);
    if (pool >= 0) sceNetPoolDestroy(pool);
    if (net == 0) sceNetTerm();
    return error;
}

static void *run_update(void *unused)
{
    (void)unused;
    result = download_capsule();
    if (__atomic_load_n(&canceled,__ATOMIC_RELAXED)) result = "Update download cancelled.";
    else if (!result) result = xcp_update_check(download,download_size,&verified);
    __atomic_store_n(&done,1,__ATOMIC_RELEASE);
    return NULL;
}

const char *xcp_update_online_start(void)
{
    if (!xcp_update_has_key()) return "This build has no update signing key.";
    if (started) return "An update check is already running.";
    __atomic_store_n(&done,0,__ATOMIC_RELAXED);
    __atomic_store_n(&canceled,0,__ATOMIC_RELAXED);
    download_size = 0;
    if (scePthreadCreate(&worker,NULL,run_update,NULL,"xcp-update") != 0)
        return "Could not start the update check.";
    started = true;
    return NULL;
}

void xcp_update_online_cancel(void)
{
    if (started) __atomic_store_n(&canceled,1,__ATOMIC_RELAXED);
}

bool xcp_update_online_poll(const char **error, xcp_update_info *info)
{
    if (!started || !__atomic_load_n(&done,__ATOMIC_ACQUIRE)) return false;
    scePthreadJoin(worker,NULL);
    started = false;
    *error = __atomic_load_n(&canceled,__ATOMIC_RELAXED) ? "Update download cancelled." : result;
    if (*error) download_size = 0;
    else *info = verified;
    return true;
}

const char *install_online_update(const xcp_update_info *reviewed)
{
    if (started || !download_size) return "There is no verified network download.";
    const char *error = xcp_update_apply_download(download,download_size,reviewed);
    download_size = 0;
    return error;
}
