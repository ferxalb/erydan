#include "ed25519.h"
#ifdef ERYDAN_NATIVE_PARTS
#include "ed25519_part.h"
#include "part.h"
static bool erydan_verify(const uint8_t *signature, size_t signature_count,
                          const uint8_t *key, size_t key_count,
                          const uint8_t *message, size_t message_count) {
  uint32_t result = 0;
  ran(ery_verify(signature, signature_count, key, key_count, message,
                 message_count, &result));
  return result == 1;
}
#else
#include "ed25519_part.c"
#endif

bool ed25519_check(const uint8_t signature[64], const uint8_t key[32],
                   const uint8_t *message, size_t n) {
  if (n > SIGNED_MOST)
    return false;
  return erydan_verify(signature, 64, key, 32, message, n) == 1;
}
