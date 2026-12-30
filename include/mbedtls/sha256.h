// mbedTLS's one-shot SHA-256, done by CommonCrypto (DasSim).
#pragma once
#include <CommonCrypto/CommonDigest.h>
#include <cstddef>

inline int mbedtls_sha256(const unsigned char* in, size_t len, unsigned char* out, int is224) {
  if (is224) return -1;
  CC_SHA256(in, (CC_LONG)len, out);
  return 0;
}
