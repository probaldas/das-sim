// The few mbedTLS calls firmware uses to check a signed update.
#include "mbedtls/base64.h"
#include "mbedtls/pk.h"

#include <Security/Security.h>
#include <cstring>

int mbedtls_base64_decode(unsigned char* dst, size_t dlen, size_t* olen, const unsigned char* src, size_t slen) {
  static const char kSet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t n = 0;
  unsigned bits = 0;
  int have = 0;
  *olen = 0;
  while (slen && (src[slen - 1] == '=' || src[slen - 1] == '\r' || src[slen - 1] == '\n')) slen--;
  for (size_t i = 0; i < slen; ++i) {
    const char* at = src[i] ? std::strchr(kSet, src[i]) : nullptr;
    if (!at) return -0x002C;  // MBEDTLS_ERR_BASE64_INVALID_CHARACTER
    bits = bits << 6 | unsigned(at - kSet);
    have += 6;
    if (have >= 8) {
      have -= 8;
      if (n == dlen) return -0x002A;  // MBEDTLS_ERR_BASE64_BUFFER_TOO_SMALL
      dst[n++] = (unsigned char)(bits >> have);
    }
  }
  *olen = n;
  return 0;
}

void mbedtls_pk_init(mbedtls_pk_context* ctx) { ctx->key = nullptr; }
void mbedtls_pk_free(mbedtls_pk_context* ctx) {
  if (ctx->key) CFRelease(ctx->key);
  ctx->key = nullptr;
}

int mbedtls_pk_parse_public_key(mbedtls_pk_context* ctx, const unsigned char* der, size_t len) {
  // A P-256 key in DER is a fixed 26-byte header, then the point: 04, x, y.
  if (len != 91 || der[26] != 0x04) return -0x3D00;  // MBEDTLS_ERR_PK_KEY_INVALID_FORMAT
  const void* names[] = {kSecAttrKeyType, kSecAttrKeyClass};
  const void* values[] = {kSecAttrKeyTypeECSECPrimeRandom, kSecAttrKeyClassPublic};
  CFDictionaryRef attrs = CFDictionaryCreate(nullptr, names, values, 2, &kCFTypeDictionaryKeyCallBacks,
                                             &kCFTypeDictionaryValueCallBacks);
  CFDataRef point = CFDataCreate(nullptr, der + 26, 65);
  ctx->key = SecKeyCreateWithData(point, attrs, nullptr);
  CFRelease(point);
  CFRelease(attrs);
  return ctx->key ? 0 : -0x3D00;
}

int mbedtls_pk_verify(mbedtls_pk_context* ctx, mbedtls_md_type_t md, const unsigned char* hash, size_t hashLen,
                      const unsigned char* sig, size_t sigLen) {
  if (!ctx->key || md != MBEDTLS_MD_SHA256 || hashLen != 32) return -0x3E80;  // MBEDTLS_ERR_PK_BAD_INPUT_DATA
  CFDataRef h = CFDataCreate(nullptr, hash, (CFIndex)hashLen), s = CFDataCreate(nullptr, sig, (CFIndex)sigLen);
  const bool ok = SecKeyVerifySignature((SecKeyRef)ctx->key, kSecKeyAlgorithmECDSASignatureDigestX962SHA256, h, s,
                                        nullptr);
  CFRelease(h);
  CFRelease(s);
  return ok ? 0 : -0x4E00;  // MBEDTLS_ERR_ECP_VERIFY_FAILED
}
