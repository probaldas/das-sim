// mbedTLS public keys, just enough to check a signature (DasSim). Real checks,
// done by macOS's Security framework. Only P-256 keys in DER form.
#pragma once
#include <cstddef>

typedef enum { MBEDTLS_MD_NONE = 0, MBEDTLS_MD_SHA256 = 9 } mbedtls_md_type_t;
typedef struct { const void* key; } mbedtls_pk_context;  // a SecKeyRef

void mbedtls_pk_init(mbedtls_pk_context* ctx);
void mbedtls_pk_free(mbedtls_pk_context* ctx);
int mbedtls_pk_parse_public_key(mbedtls_pk_context* ctx, const unsigned char* der, size_t len);
int mbedtls_pk_verify(mbedtls_pk_context* ctx, mbedtls_md_type_t md, const unsigned char* hash, size_t hashLen,
                      const unsigned char* sig, size_t sigLen);
