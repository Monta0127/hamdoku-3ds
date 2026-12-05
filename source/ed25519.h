#ifndef HAMDOKU_ED25519_H
#define HAMDOKU_ED25519_H

#include <stddef.h>
#include <stdint.h>

/* Verify an Ed25519 signature (RFC 8032, pure Ed25519).
 * Returns 1 if `sig` (64 bytes) is a valid signature of msg[0..len) under
 * `pubkey` (32 bytes), 0 otherwise.
 * Verification only touches public data, so it is not constant-time. */
int ed25519_verify(const uint8_t sig[64], const uint8_t *msg, size_t len,
                   const uint8_t pubkey[32]);

#endif
