#include "Wallet.hpp"
#include <array>
#include <fstream>
#include <stdexcept>

Wallet::Wallet(Node *node, const char *filename) {
    fromKey(filename);
    node->blockchain->accountModel.addAccount(address, walletPublicKey, walletPrivateKey);
}

Wallet::Wallet(const char *walletAddress, Node *node) : address(walletAddress) {
    auto keys = node->blockchain->accountModel.lookupWalletKeys(address);
    walletPublicKey = std::move(keys.first);
    walletPrivateKey = std::move(keys.second);
}

Wallet::Wallet(Node *node) {
    genKeyPair();
    node->blockchain->accountModel.addAccount(address, walletPublicKey, walletPrivateKey);
}

Wallet::Wallet() = default;
Wallet::~Wallet() = default;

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

Transaction Wallet::createTransaction(std::string receiverAddress, double amount, std::string type) const {
    Transaction transaction(address, std::move(receiverAddress), amount, std::move(type));
    transaction.senderPublicKey = walletPublicKey;
    transaction.sign(sign(utils::hash(transaction.payload())));
    return transaction;
}

Block Wallet::createBlock(std::vector<Transaction> transactions, std::string lastHash, long blockCount) const {
    Block block(std::move(transactions), std::move(lastHash), address, blockCount);
    block.hash = utils::hash(block.hashPayload());
    block.sign(sign(utils::hash(block.payload())));
    return block;
}

std::string Wallet::toJson() {
    nlohmann::json j;
    j["wallet"]["address"] = address;
    j["wallet"]["publickey"] = walletPublicKey;
    return j.dump(); // Never serialize wallet private keys.
}
