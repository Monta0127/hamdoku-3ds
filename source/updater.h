#ifndef HAMDOKU_UPDATER_H
#define HAMDOKU_UPDATER_H

#include <stdbool.h>
#include <stdint.h>

/* Self-update over HTTPS.
 *
 *   1. download update.json, verify its Ed25519 signature (key compiled in)
 *   2. if the version is newer, stream the .cia straight into the 3DS
 *      installer (AM) while hashing it
 *   3. only if size and SHA-256 match the signed manifest, commit the install
 *
 * Everything runs on a worker thread; the UI polls updater_get(). */

typedef enum {
    UPD_IDLE = 0,
    UPD_NOT_CONFIGURED,
    UPD_CHECKING,
    UPD_UP_TO_DATE,
    UPD_AVAILABLE,
    UPD_DOWNLOADING,
    UPD_VERIFYING,
    UPD_INSTALLING,
    UPD_DONE,
    UPD_ERROR
} UpdState;

typedef struct {
    UpdState state;
    char     latest[24];
    char     notes[240];
    uint32_t downloaded;
    uint32_t total;
    char     error[160];
    bool     can_install;    /* false when launched as .3dsx from the Homebrew Launcher */
} UpdInfo;

void updater_init(void);
void updater_exit(void);

/* URL + key are set up (not the placeholder / zero key). */
bool updater_configured(void);

void updater_check(void);     /* async; no-op while busy */
void updater_install(void);   /* async; only valid in UPD_AVAILABLE */
void updater_cancel(void);
void updater_get(UpdInfo *out);

#endif
