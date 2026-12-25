#pragma once
#include "Transaction.hpp"
#include "Block.hpp"

class Wallet {
public:
    Wallet() = default;
    void genKeyPair();
    void fromKey(const char* file);
    crypto::Signature sign(const std::string& digest) const;
    Transaction createTransaction(const std::string& chainId, std::string receiver,
                                  protocol::Amount amount, std::uint64_t nonce,
                                  protocol::Amount fee = protocol::developmentFee) const;
    static std::string generateAddress(const std::string& publicKey);
    std::string toJson() const;
    std::string walletPublicKey, address;
private:
    std::string walletPrivateKey;
};
