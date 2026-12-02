/*
 * app/screens/about.c - what this is, what it is built on, and the terms.
 */
#include "../src/app.h"

#include <stdio.h>
#include <string.h>

#include "theme.h"
#include "version.h"

void screen_about(app *a)
{
    xcp_model *m = &a->m;
    gfx_target *t = a->ui.t;
    int y = 160;

    ui_header(t, "About", "AnyController Companion and the GoldHEN payload it manages.",
              "Open source", TONE_INFO);

    /* Mark + identity */
    ui_brand_logo(t, CONTENT_X, y, 104, 104);

    gfx_text(t, F_TITLE, CONTENT_X + 120, y + 8, C_TEXT, "AnyController");
    gfx_text(t, F_SMALL, CONTENT_X + 120, y + 52, C_TEXT_DIM,
             "A control center for the AnyController payload: install, configure, verify, update.");
    gfx_text(t, F_MICRO, CONTENT_X + 120, y + 76, C_TEXT_FAINT,
             "TITLE ID " XCP_TITLE_ID "    VERSION " XCP_APP_VERSION);

    y += 136;

    /* What it does */
    ui_card(t, CONTENT_X, y, CONTENT_W, 216);
    gfx_text(t, F_BODYB, CONTENT_X + 24, y + 20, C_TEXT, "What this application does");
    gfx_text_wrap(t, F_BODY, CONTENT_X + 24, y + 54, CONTENT_W - 48, 5, C_TEXT_DIM,
                  "It manages the AnyController payload on this console and nothing else. It can "
                  "copy the payload into /data/payloads, verify what landed, keep or restore a "
                  "previous copy, edit the single configuration file the payload reads, and check "
                  "the official release feed for a newer payload.");

    y += 240;

    /* Components */
    {
        int cw = (CONTENT_W - 40) / 3;
        ui_card(t, CONTENT_X, y, cw, 200);
        gfx_text(t, F_BODYB, CONTENT_X + 24, y + 20, C_TEXT, "Payload");
        gfx_text_wrap(t, F_SMALL, CONTENT_X + 24, y + 54, cw - 48, 5, C_TEXT_DIM,
                      "A GoldHEN payload in C that decodes a USB controller into a virtual "
                      "DualShock 4, using the console's own virtual pad API. It runs whether or "
                      "not this app is open.");

        ui_card(t, CONTENT_X + cw + 20, y, cw, 200);
        gfx_text(t, F_BODYB, CONTENT_X + cw + 44, y + 20, C_TEXT, "This app");
        gfx_text_wrap(t, F_SMALL, CONTENT_X + cw + 44, y + 54, cw - 48, 5, C_TEXT_DIM,
                      "A native PS4 application in C: its own software renderer, its own focus "
                      "model, no web view, no network service, nothing running in the background.");

        ui_card(t, CONTENT_X + (cw + 20) * 2, y, cw, 200);
        gfx_text(t, F_BODYB, CONTENT_X + (cw + 20) * 2 + 24, y + 20, C_TEXT, "Built with");
        gfx_text_wrap(t, F_SMALL, CONTENT_X + (cw + 20) * 2 + 24, y + 54, cw - 48, 6, C_TEXT_DIM,
                      "OpenOrbis PS4 toolchain and pkg tools. Typeface: Inter, SIL Open Font "
                      "License 1.1, rasterised into the binary at build time. No runtime fonts.");
    }

    y += 224;

    /* Terms */
    ui_card(t, CONTENT_X, y, CONTENT_W, 190);
    gfx_text(t, F_BODYB, CONTENT_X + 24, y + 20, C_TEXT, "Terms and honesty");
    gfx_text_wrap(t, F_SMALL, CONTENT_X + 24, y + 54, CONTENT_W - 48, 4, C_TEXT_DIM,
                  "Homebrew for a console you own, provided as-is with no warranty. It installs "
                  "nothing copyrighted and collects nothing: no telemetry, no accounts, no remote "
                  "connections except the release check you ask for.");
    gfx_text(t, F_SMALL, CONTENT_X + 24, y + 130, C_TEXT_FAINT,
             "Payload  " XCP_APP_PAYLOAD_VERSION "    Installed  " );
    gfx_text(t, F_SMALL,
             CONTENT_X + 24 + gfx_text_w(F_SMALL, "Payload  " XCP_APP_PAYLOAD_VERSION
                                                 "    Installed  "),
             y + 130, C_TEXT_FAINT, m->payload.version);
    gfx_text(t, F_MICRO, CONTENT_X + 24, y + 158, C_TEXT_FAINT,
             "github.com/ElZeeky/PS4-AnyController");

    ui_hints(t, "\u25cb BACK    L1/R1 SECTION", "Options: payload log");
}
