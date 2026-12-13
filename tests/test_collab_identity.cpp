// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/core/collab_identity.h"

#include <string>
#ifdef BL_IDENTITY_PROBE
#  include <cstdio>
namespace {
int checks = 0, failures = 0;
template<class F> void test(const char *name, F fn) {
  std::printf("%s\n", name);
  fn();
}
void check(bool success, int line) {
  ++checks;
  if (!success) {
    ++failures;
    std::printf("Failed at line %d\n", line);
  }
}
}  // namespace
#  define CHECK(expr) check((expr), __LINE__)
#else
#  include "test_common.h"
#endif

namespace {
std::string unpack_hex(const char *text) {
  const auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
  std::string bytes;
  while (*text) {
    bytes.push_back(static_cast<char>((nibble(text[0]) << 4) | nibble(text[1])));
    text += 2;
  }
  return bytes;
}

struct IdentityVector {
  const char *seed, *key, *message, *signature;
};
// RFC 8032 section 7.1, Ed25519 tests 1, 2 and 3.
constexpr IdentityVector vectors[] = {
    {"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
     "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
     "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
     "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"},
    {"4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
     "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
     "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
     "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"},
    {"c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7",
     "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
     "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
     "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a"},
};
}  // namespace

void run_collab_identity_tests() {
  using namespace bl::collab;
  test("Imported collaboration identities match published Ed25519 keys and signatures", [] {
    for (const auto &v : vectors) {
      const std::string seed = unpack_hex(v.seed), message = unpack_hex(v.message);
      const std::string key = unpack_hex(v.key), signature = unpack_hex(v.signature);
      CHECK(identity_public_key(seed) == key);
      CHECK(identity_sign(seed, message) == signature);
      CHECK(identity_verify(key, message, signature));
      CHECK(seed == unpack_hex(v.seed));
    }
  });
  test("A collaboration signature binds every transcript byte to one device", [] {
    const std::string seed = unpack_hex(vectors[0].seed), key = unpack_hex(vectors[0].key);
    const std::string message("room\0role\r\n", 11);
    const std::string signature = identity_sign(seed, message);
    CHECK(signature.size() == 64);
    CHECK(identity_verify(key, message, signature));
    CHECK(!identity_verify(unpack_hex(vectors[1].key), message, signature));
    CHECK(!identity_verify(key, std::string("room\0Role\r\n", 11), signature));
    CHECK(!identity_verify(key, "room", signature));
    CHECK(!identity_verify(key, message + '\0', signature));
  });
  test("A collaboration transcript accepts exactly 64 KiB and refuses larger signed data", [] {
    const std::string seed = unpack_hex(vectors[0].seed), key = unpack_hex(vectors[0].key);
    std::string message(65536, 'Q');
    const std::string signature = identity_sign(seed, message);
    CHECK(signature.size() == 64);
    CHECK(identity_verify(key, message, signature));
    message += 'Q';
    CHECK(identity_sign(seed, message).empty());
    // Independent OpenSSL 3.5.7 Ed25519 signature for this 65,537-byte message and RFC test 1 seed.
    const auto oversize_signature = unpack_hex(
        "13ae410faa7dcf29e7f8559aed354c4c7439b869220a31ce7258c6b52cec4409"
        "1268f4c186cb01e93d644fb36199f469b0ef1543e080436b29f2fee35a0a4608");
    CHECK(!identity_verify(key, message, oversize_signature));
  });
  test("Malformed collaboration credentials and signatures are refused", [] {
    const std::string seed = unpack_hex(vectors[1].seed), key = unpack_hex(vectors[1].key);
    const std::string message = unpack_hex(vectors[1].message), signature = unpack_hex(vectors[1].signature);
    for (const auto &bad_seed : {std::string{}, seed.substr(0, 31), seed + '\0'}) {
      CHECK(identity_public_key(bad_seed).empty());
      CHECK(identity_sign(bad_seed, message).empty());
    }
    for (const auto &bad_key : {std::string{}, key.substr(0, 31), key + '\0', std::string(32, '\xff')}) {
      CHECK(!identity_verify(bad_key, message, signature));
    }
    for (const auto &bad_sig : {std::string{}, signature.substr(0, 63), signature + '\0',
                                std::string(64, '\xff'), std::string(64, '\0')}) {
      CHECK(!identity_verify(key, message, bad_sig));
    }
    for (int pos : {0, 31, 32, 63}) {
      std::string changed = signature;
      changed[pos] ^= 1;
      CHECK(!identity_verify(key, message, changed));
    }
  });
}
#ifdef BL_IDENTITY_PROBE
int main() {
  run_collab_identity_tests();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures != 0;
}
#endif
