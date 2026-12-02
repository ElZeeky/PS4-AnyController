/*
 * app/src/version.h - identity of the application itself.
 *
 * APP_VERSION is the companion's own version, not the payload's. The payload
 * reports its own version at runtime (status file) and the app compares the two
 * separately, because they are released separately.
 */
#ifndef XCP_VERSION_H
#define XCP_VERSION_H

#ifndef XCP_APP_VERSION
#define XCP_APP_VERSION "1.0.0"
#endif

/* Payload version this package bundles. Keep in sync with the payload build. */
#ifndef XCP_APP_PAYLOAD_VERSION
#define XCP_APP_PAYLOAD_VERSION "1.2.0"
#endif

#define XCP_TITLE_ID "XCPP00001"
#define XCP_CONTENT_ID "UP9000-XCPP00001_00-ANYCONTROLLER000"

#define XCP_RELEASE_API \
    "https://api.github.com/repos/ElZeeky/PS4-AnyController/releases/latest"

#endif
