#include <stdio.h>
#include <string.h>
#include "../source/sha.h"
#include "../source/ed25519.h"
#include "vectors.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

int main(void)
{
    unsigned i;
    for (i = 0; i < sizeof(HASH_VECS) / sizeof(HASH_VECS[0]); i++) {
        const HashVec *v = &HASH_VECS[i];
        uint8_t d256[32], d512[64];
        Sha256 a; Sha512 b;
        unsigned off;
        /* one-shot */
        sha256_init(&a); sha256_update(&a, v->data, v->len); sha256_final(&a, d256);
        sha512_init(&b); sha512_update(&b, v->data, v->len); sha512_final(&b, d512);
        CHECK(!memcmp(d256, v->sha256, 32), "sha256 %s", v->name);
        CHECK(!memcmp(d512, v->sha512, 64), "sha512 %s", v->name);
        /* chunked (7-byte pieces) */
        sha256_init(&a); sha512_init(&b);
        for (off = 0; off < v->len; off += 7) {
            unsigned n = v->len - off < 7 ? v->len - off : 7;
            sha256_update(&a, v->data + off, n);
            sha512_update(&b, v->data + off, n);
        }
        sha256_final(&a, d256); sha512_final(&b, d512);
        CHECK(!memcmp(d256, v->sha256, 32), "sha256 chunked %s", v->name);
        CHECK(!memcmp(d512, v->sha512, 64), "sha512 chunked %s", v->name);
    }

    for (i = 0; i < sizeof(SIG_VECS) / sizeof(SIG_VECS[0]); i++) {
        const SigVec *v = &SIG_VECS[i];
        uint8_t sig[64], msg[512];
        int bit;
        CHECK(ed25519_verify(v->sig, v->msg, v->len, v->pk) == 1, "valid signature #%u rejected", i);
        /* tampered message */
        if (v->len > 0) {
            memcpy(msg, v->msg, v->len);
            msg[v->len / 2] ^= 1;
            CHECK(ed25519_verify(v->sig, msg, v->len, v->pk) == 0, "tampered msg #%u accepted", i);
        } else {
            msg[0] = 0;
            CHECK(ed25519_verify(v->sig, msg, 1, v->pk) == 0, "extended msg #%u accepted", i);
        }
        /* tampered signature bits */
        for (bit = 0; bit < 512; bit += 37) {
            memcpy(sig, v->sig, 64);
            sig[bit / 8] ^= (uint8_t)(1 << (bit % 8));
            CHECK(ed25519_verify(sig, v->msg, v->len, v->pk) == 0, "tampered sig #%u bit %d accepted", i, bit);
        }
        /* wrong key */
        {
            uint8_t pk[32];
            memcpy(pk, v->pk, 32); pk[5] ^= 0x40;
            CHECK(ed25519_verify(v->sig, v->msg, v->len, pk) == 0, "wrong key #%u accepted", i);
        }
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("crypto tests passed\n");
    return 0;
}
