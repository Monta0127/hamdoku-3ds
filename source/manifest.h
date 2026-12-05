#ifndef HAMDOKU_MANIFEST_H
#define HAMDOKU_MANIFEST_H

#include <stddef.h>
#include <stdint.h>

/* update.json (hosted next to the CIA):
 * {
 *   "version": "1.0.1",
 *   "cia_url": "https://.../hamdoku.cia",
 *   "sha256":  "<64 hex>",
 *   "size":    1234567,
 *   "notes":   "what is new",
 *   "notes_en": "what is new (English, optional)",
 *   "sig":     "<128 hex Ed25519 signature>"
 * }
 * The signature covers the string  "hamdoku|<version>|<sha256>|<size>".
 */
typedef struct {
    char     version[24];
    char     url[400];
    char     sha256[65];   /* lowercase hex, NUL terminated */
    uint32_t size;
    char     notes[240];
    char     notes_en[240];  /* optional, shown when the UI language is English */
    char     sig[129];     /* hex, NUL terminated */
} UpdateManifest;

/* Returns 0 on success; negative error otherwise (missing/invalid field). */
int manifest_parse(const char *json, size_t len, UpdateManifest *out);

/* Returns 1 when the signature is valid for the given public key. */
int manifest_verify(const UpdateManifest *m, const uint8_t pubkey[32]);

/* Compare dotted version strings ("1.2.3"). >0 if a is newer than b, 0 if equal. */
int version_compare(const char *a, const char *b);

/* Returns 1 if the public key is all zeros (i.e. not configured). */
int pubkey_is_unset(const uint8_t pubkey[32]);

#endif
