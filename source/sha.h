#ifndef HAMDOKU_SHA_H
#define HAMDOKU_SHA_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[8];
    uint64_t length;      /* total bytes processed */
    uint8_t  buf[64];
    size_t   buflen;
} Sha256;

typedef struct {
    uint64_t state[8];
    uint64_t length;
    uint8_t  buf[128];
    size_t   buflen;
} Sha512;

void sha256_init(Sha256 *c);
void sha256_update(Sha256 *c, const void *data, size_t len);
void sha256_final(Sha256 *c, uint8_t out[32]);

void sha512_init(Sha512 *c);
void sha512_update(Sha512 *c, const void *data, size_t len);
void sha512_final(Sha512 *c, uint8_t out[64]);

/* out must hold 65 bytes */
void sha256_to_hex(const uint8_t digest[32], char out[65]);

#endif
