// mbedTLS's base64 decoder (DasSim).
#pragma once
#include <cstddef>

int mbedtls_base64_decode(unsigned char* dst, size_t dlen, size_t* olen, const unsigned char* src, size_t slen);
