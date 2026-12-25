#pragma once
#include "Transaction.hpp"
#include <vector>

class Block {
public:
    std::vector<Transaction> transactions;
    std::string chainId, lastHash, hash, forgerAddress, stateRoot, signature;
    std::uint64_t timestamp{}, blockCount{};
    std::string payload() const;
    std::string hashPayload() const { return payload(); }
    nlohmann::json toPureJson() const;
    std::string toJson() const;
    static Block fromJson(const nlohmann::json&);
    void sign(crypto::Signature sig) { signature = std::move(sig.hex); }
};
