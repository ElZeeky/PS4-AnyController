/*
 * app/host/sim_stubs.c - the parts of the companion that need the real console.
 *
 * Online updates use SceHttp/SceSsl, which do not exist here. The simulator says
 * so on screen instead of pretending, so the "no network" path is what you see.
 */
#include <stdbool.h>
#include "update.h"

const char *xcp_update_online_start(void) { return "Online updates are disabled in the PC simulator."; }
void xcp_update_online_cancel(void) {}
bool xcp_update_online_poll(const char **error, xcp_update_info *info)
{
    (void)info;
    *error = "Online updates are disabled in the PC simulator.";
    return true;
}
const char *install_online_update(const xcp_update_info *reviewed)
{
    (void)reviewed;
    return "Online updates are disabled in the PC simulator.";
}
