#pragma once

#include <ContentSync.h>

#if __has_include(<mbedtls/sha256.h>)
#include <mbedtls/sha256.h>
#else
// mbedTLS 4 (ESP-IDF 6) moved the one-algorithm calls to a private header.
#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#include <mbedtls/private/sha256.h>
#endif

#include <cstddef>
#include <cstdint>

class Sha256 {
 public:
  Sha256() {
    mbedtls_sha256_init(&context);
    mbedtls_sha256_starts(&context, 0);
  }
  ~Sha256() { mbedtls_sha256_free(&context); }
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;

  void add(const uint8_t* data, const size_t bytes) { mbedtls_sha256_update(&context, data, bytes); }
  contentsync::Digest finish() {
    contentsync::Digest digest{};
    mbedtls_sha256_finish(&context, digest.data());
    return digest;
  }

 private:
  mbedtls_sha256_context context;
};
