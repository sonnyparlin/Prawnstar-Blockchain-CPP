#include "Wallet.hpp"
#include "utils.hpp"
#include <array>
#include <fstream>
#include <stdexcept>

void Wallet::fromKey(const char *file) {
    if (!file || !*file) throw std::invalid_argument("Missing development key path");
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Could not open development wallet key");
    // Read a bounded buffer and use the actual byte count, never NUL assumptions.
    std::array<char, 16385> buffer{};
    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto size = input.gcount();
    if (input.bad() || size <= 0 || size >= static_cast<std::streamsize>(buffer.size()))
        throw std::runtime_error("Invalid development wallet key file");
    auto pair = crypto::keyPairFromPrivatePem(std::string_view(buffer.data(), static_cast<std::size_t>(size)));
    walletPrivateKey = std::move(pair.privatePem);
    walletPublicKey = std::move(pair.publicPem);
    address = "pv1" + generateAddress(walletPublicKey);
}

void Wallet::genKeyPair() {
    auto pair = crypto::generateKeyPair();
    walletPrivateKey = std::move(pair.privatePem);
    walletPublicKey = std::move(pair.publicPem);
    address = "pv1" + generateAddress(walletPublicKey);
}

std::string Wallet::generateAddress(const std::string &publicKeyPem) {
    return utils::generateAddress(publicKeyPem);
}

utils::Signature Wallet::sign(const std::string &digestHex) const {
    return crypto::signDigest(digestHex, walletPrivateKey);
}

Transaction Wallet::createTransaction(const std::string& chainId, std::string receiver,
                                      protocol::Amount amount, std::uint64_t nonce,
                                      protocol::Amount fee) const {
    Transaction t;
    t.chainId = chainId;
    t.senderAddress = address;
    t.senderPublicKey = walletPublicKey;
    t.receiverAddress = std::move(receiver);
    t.amount = amount;
    t.fee = fee;
    t.nonce = nonce;
    t.timestamp = static_cast<std::uint64_t>(utils::timeSinceEpoch());
    t.id = t.intentId();
    t.sign(sign(t.id));
    return t;
}

std::string Wallet::toJson() const {
    nlohmann::json j;
    j["wallet"]["address"] = address;
    j["wallet"]["publickey"] = walletPublicKey;
    return j.dump(); // Never serialize wallet private keys.
}
