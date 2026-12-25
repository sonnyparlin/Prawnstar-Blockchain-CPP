#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace crypto {

struct KeyPair {
    std::string privatePem;
    std::string publicPem;
};

struct Signature {
    std::size_t len{};
    std::string hex;
};

// Development protocol encodings. These are not a final mainnet specification.
std::string hash(std::string_view bytes);
KeyPair generateKeyPair();
KeyPair keyPairFromPrivatePem(std::string_view privatePem);
std::string publicKeyId(std::string_view publicPem);
Signature signDigest(std::string_view digestHex, std::string_view privatePem);
bool verifyDigest(std::string_view digestHex, std::string_view signatureHex,
                  std::string_view publicPem) noexcept;

} // namespace crypto
