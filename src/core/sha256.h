/* c3code core: SHA-256 (FIPS 180-4), for checking downloads. Portable C. */
#ifndef C3_SHA256_H
#define C3_SHA256_H
#include <stddef.h>
void sha256(const void *data, size_t len, unsigned char out[32]);
void sha256_hex(const void *data, size_t len, char out[65]);   /* lowercase hex */
#endif
