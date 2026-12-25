#pragma once
#include "Protocol.hpp"
#include "Crypto.hpp"

class Transaction {
public:
    std::string chainId;
    std::string senderAddress;
    std::string senderPublicKey;
    std::string receiverAddress;
    protocol::Amount amount{};
    protocol::Amount fee{};
    std::uint64_t nonce{};
    std::uint64_t timestamp{};
    std::string type = "TRANSFER";
    std::string id;
    std::string signature;

    std::string payload() const;
    std::string intentId() const;
    void sign(crypto::Signature sig);
    nlohmann::json toPureJson() const;
    std::string toJson() const;
    static Transaction fromJson(const nlohmann::json&);
    bool authorized(const std::string& expectedChain) const;
    friend bool operator==(const Transaction& a, const Transaction& b) { return a.id == b.id; }
};
