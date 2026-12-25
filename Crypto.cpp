#include "Crypto.hpp"

#include <openssl/bio.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/sha.h>

#include <array>
#include <climits>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
using Bio = std::unique_ptr<BIO, decltype(&BIO_free)>;
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Context = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;

constexpr std::size_t maxPemSize = 16 * 1024;
constexpr std::size_t maxSignatureSize = 80; // DER-encoded secp256k1 ECDSA

std::string hex(const unsigned char* input, std::size_t size) {
    constexpr char digits[] = "0123456789abcdef";
    std::string output(size * 2, '0');
    for (std::size_t i = 0; i < size; ++i) {
        output[2 * i] = digits[input[i] >> 4];
        output[2 * i + 1] = digits[input[i] & 0xf];
    }
    return output;
}

int nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::vector<unsigned char> unhex(std::string_view input, std::size_t maxBytes) {
    if (input.empty() || input.size() % 2 != 0 || input.size() / 2 > maxBytes)
        throw std::invalid_argument("Invalid hexadecimal length");
    std::vector<unsigned char> result(input.size() / 2);
    for (std::size_t i = 0; i < result.size(); ++i) {
        const int hi = nibble(input[2 * i]);
        const int lo = nibble(input[2 * i + 1]);
        if (hi < 0 || lo < 0) throw std::invalid_argument("Invalid hexadecimal encoding");
        result[i] = static_cast<unsigned char>((hi << 4) | lo);
    }
    return result;
}

std::vector<unsigned char> digestBytes(std::string_view digestHex) {
    auto raw = unhex(digestHex, SHA256_DIGEST_LENGTH);
    if (raw.size() != SHA256_DIGEST_LENGTH)
        throw std::invalid_argument("Expected a full SHA-256 digest");
    return raw;
}

Bio inputBio(std::string_view pem) {
    if (pem.empty() || pem.size() > maxPemSize || pem.find('\0') != std::string_view::npos)
        throw std::invalid_argument("Invalid PEM data");
    Bio bio(BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size())), BIO_free);
    if (!bio) throw std::runtime_error("Unable to allocate key input");
    return bio;
}

void validateKey(EVP_PKEY* key, bool requirePrivate) {
    if (!key || EVP_PKEY_is_a(key, "EC") != 1)
        throw std::invalid_argument("Expected an EC key");
    std::array<char, 80> group{};
    std::size_t written{};
    if (EVP_PKEY_get_utf8_string_param(key, OSSL_PKEY_PARAM_GROUP_NAME, group.data(),
                                       group.size(), &written) != 1 ||
        std::string_view(group.data(), written) != "secp256k1")
        throw std::invalid_argument("Expected secp256k1");
    Context context(EVP_PKEY_CTX_new(key, nullptr), EVP_PKEY_CTX_free);
    if (!context || EVP_PKEY_public_check(context.get()) != 1 ||
        (requirePrivate && EVP_PKEY_private_check(context.get()) != 1))
        throw std::invalid_argument("Invalid EC key");
}

int rejectPassword(char*, int, int, void*) { return 0; }

Key readPublic(std::string_view pem) {
    auto bio = inputBio(pem);
    Key key(PEM_read_bio_PUBKEY(bio.get(), nullptr, rejectPassword, nullptr), EVP_PKEY_free);
    validateKey(key.get(), false);
    return key;
}

Key readPrivate(std::string_view pem) {
    auto bio = inputBio(pem);
    Key key(PEM_read_bio_PrivateKey(bio.get(), nullptr, rejectPassword, nullptr), EVP_PKEY_free);
    validateKey(key.get(), true);
    return key;
}

std::string bioContents(BIO* bio) {
    char* data = nullptr;
    const long count = BIO_get_mem_data(bio, &data);
    if (count <= 0 || !data || static_cast<unsigned long>(count) > maxPemSize)
        throw std::runtime_error("Unable to serialize key");
    return std::string(data, static_cast<std::size_t>(count));
}

crypto::KeyPair serializePair(EVP_PKEY* key) {
    Bio privateBio(BIO_new(BIO_s_mem()), BIO_free);
    Bio publicBio(BIO_new(BIO_s_mem()), BIO_free);
    if (!privateBio || !publicBio ||
        PEM_write_bio_PrivateKey(privateBio.get(), key, nullptr, nullptr, 0, nullptr, nullptr) != 1 ||
        PEM_write_bio_PUBKEY(publicBio.get(), key) != 1)
        throw std::runtime_error("Unable to serialize development key");
    return {bioContents(privateBio.get()), bioContents(publicBio.get())};
}
} // namespace

std::string crypto::hash(std::string_view bytes) {
    std::array<unsigned char, SHA256_DIGEST_LENGTH> digest{};
    if (!SHA256(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size(), digest.data()))
        throw std::runtime_error("SHA-256 failure");
    return hex(digest.data(), digest.size());
}

crypto::KeyPair crypto::generateKeyPair() {
    Key key(EVP_EC_gen("secp256k1"), EVP_PKEY_free);
    validateKey(key.get(), true);
    return serializePair(key.get());
}

crypto::KeyPair crypto::keyPairFromPrivatePem(std::string_view privatePem) {
    auto key = readPrivate(privatePem);
    return serializePair(key.get());
}

std::string crypto::publicKeyId(std::string_view publicPem) {
    auto key = readPublic(publicPem);
    // Canonical public point, independent of PEM wrapping or compressed input encoding.
    if (EVP_PKEY_set_utf8_string_param(key.get(), OSSL_PKEY_PARAM_EC_POINT_CONVERSION_FORMAT,
                                      "uncompressed") != 1)
        throw std::runtime_error("Unable to canonicalize public key");
    std::array<unsigned char, 65> point{};
    std::size_t size{};
    if (EVP_PKEY_get_octet_string_param(key.get(), OSSL_PKEY_PARAM_PUB_KEY,
                                        point.data(), point.size(), &size) != 1 ||
        size != point.size() || point[0] != 4)
        throw std::runtime_error("Unable to encode public key");
    return hash(std::string_view(reinterpret_cast<const char*>(point.data()), size));
}

crypto::Signature crypto::signDigest(std::string_view digestHex, std::string_view privatePem) {
    const auto digest = digestBytes(digestHex);
    const auto key = readPrivate(privatePem);
    Context context(EVP_PKEY_CTX_new(key.get(), nullptr), EVP_PKEY_CTX_free);
    if (!context || EVP_PKEY_sign_init(context.get()) != 1 ||
        EVP_PKEY_CTX_set_signature_md(context.get(), EVP_sha256()) != 1)
        throw std::runtime_error("Unable to initialize signing");
    std::size_t size{};
    if (EVP_PKEY_sign(context.get(), nullptr, &size, digest.data(), digest.size()) != 1 ||
        size == 0 || size > maxSignatureSize)
        throw std::runtime_error("Unable to determine signature size");
    std::vector<unsigned char> signature(size);
    if (EVP_PKEY_sign(context.get(), signature.data(), &size, digest.data(), digest.size()) != 1 ||
        size == 0 || size > signature.size())
        throw std::runtime_error("Unable to sign digest");
    return {size, hex(signature.data(), size)};
}

bool crypto::verifyDigest(std::string_view digestHex, std::string_view signatureHex,
                          std::string_view publicPem) noexcept {
    try {
        const auto digest = digestBytes(digestHex);
        const auto signature = unhex(signatureHex, maxSignatureSize);
        const auto key = readPublic(publicPem);
        Context context(EVP_PKEY_CTX_new(key.get(), nullptr), EVP_PKEY_CTX_free);
        if (!context || EVP_PKEY_verify_init(context.get()) != 1 ||
            EVP_PKEY_CTX_set_signature_md(context.get(), EVP_sha256()) != 1)
            return false;
        return EVP_PKEY_verify(context.get(), signature.data(), signature.size(),
                               digest.data(), digest.size()) == 1;
    } catch (...) {
        return false;
    }
}
