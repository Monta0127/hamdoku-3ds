#ifndef HAMDOKU_CONFIG_H
#define HAMDOKU_CONFIG_H

/* Version comes from the VERSION file via the Makefile (-DAPP_VERSION=...). */
#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif

/* 24-bit unique id; must match UniqueId in resources/app.rsf. */
#define APP_UNIQUE_ID 0x5A7C1u
#define APP_TITLE_ID  (0x0004000000000000ULL | ((unsigned long long)APP_UNIQUE_ID << 8))

#ifndef DATA_DIR            /* the tests point it at a temporary folder */
#define DATA_DIR        "sdmc:/3ds/hamdoku"
#endif
#define SAVE_PATH       DATA_DIR "/save.dat"
#define SAVE_TMP_PATH   DATA_DIR "/save.tmp"
/* optional one-line file that overrides the compiled-in manifest URL */
#define URL_OVERRIDE_PATH DATA_DIR "/update_url.txt"

/* Where the app looks for updates. Point it at the signed update.json that
 * tools/make_update_json.py creates. A GitHub release asset works well:
 *   https://github.com/<user>/<repo>/releases/latest/download/update.json
 * Override at build time:  make UPDATE_URL=https://example.com/update.json  */
#ifndef UPDATE_MANIFEST_URL
#define UPDATE_MANIFEST_URL "https://github.com/Monta0127/hamdoku-3ds/releases/latest/download/update.json"
#endif
#define UPDATE_URL_PLACEHOLDER "YOUR_GITHUB_NAME"

#endif
