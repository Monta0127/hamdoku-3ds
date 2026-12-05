#!/bin/sh
# Builds mbedtls (TLS 1.2 client, see tools/mbedtls/user_config.h) for the 3DS and
# installs it into $DEVKITPRO/portlibs/3ds  (libmbedtls / libmbedx509 / libmbedcrypto).
# Not needed if you installed devkitPro's own 3ds-mbedtls package.
#
#   export DEVKITPRO=... DEVKITARM=...   # as for the normal build
#   sh tools/build_mbedtls.sh            # downloads the pinned release (SHA-256 checked)
#   MBEDTLS_TARBALL=/path/mbedtls-3.6.8.tar.bz2 sh tools/build_mbedtls.sh   # use a local copy
set -eu
VER=3.6.8
SHA256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
: "${DEVKITPRO:?set DEVKITPRO}"
DEVKITARM=${DEVKITARM:-$DEVKITPRO/devkitARM}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=${WORK:-$HERE/../build/mbedtls}
PORTLIBS=$DEVKITPRO/portlibs/3ds
CC=$DEVKITARM/bin/arm-none-eabi-gcc
AR=$DEVKITARM/bin/arm-none-eabi-ar

mkdir -p "$WORK"
TARBALL=${MBEDTLS_TARBALL:-$WORK/mbedtls-$VER.tar.bz2}
if [ ! -f "$TARBALL" ]; then
    curl -fsSL -o "$TARBALL" "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$VER/mbedtls-$VER.tar.bz2"
fi
echo "$SHA256  $TARBALL" | shasum -a 256 -c - >/dev/null || { echo "SHA-256 mismatch for $TARBALL" >&2; exit 1; }

SRC=$WORK/mbedtls-$VER
rm -rf "$SRC"; tar -xjf "$TARBALL" -C "$WORK"
CFG=$SRC/include/mbedtls/mbedtls_config.h
cat "$HERE/mbedtls/user_config.h" >> "$CFG"

OBJ=$WORK/obj; rm -rf "$OBJ"; mkdir -p "$OBJ"
ARCH="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
for f in "$SRC"/library/*.c; do
    "$CC" $ARCH -O2 -ffunction-sections -fdata-sections -mword-relocations -std=gnu11 -D__3DS__ \
        -I"$SRC/include" -I"$SRC/library" -c "$f" -o "$OBJ/$(basename "${f%.c}").o"
done

cd "$OBJ"
rm -f libmbedtls.a libmbedx509.a libmbedcrypto.a
"$AR" rcs libmbedtls.a ssl_*.o
"$AR" rcs libmbedx509.a x509*.o pkcs7.o
CRYPTO=$(ls *.o | grep -v -E '^(ssl_|x509|pkcs7)')
"$AR" rcs libmbedcrypto.a $CRYPTO

mkdir -p "$PORTLIBS/include" "$PORTLIBS/lib"
rm -rf "$PORTLIBS/include/mbedtls" "$PORTLIBS/include/psa"
cp -R "$SRC/include/mbedtls" "$SRC/include/psa" "$PORTLIBS/include/"
cp libmbedtls.a libmbedx509.a libmbedcrypto.a "$PORTLIBS/lib/"
echo "mbedtls $VER installed into $PORTLIBS"
