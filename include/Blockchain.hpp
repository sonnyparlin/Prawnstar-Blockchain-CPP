#pragma once
#include "Ledger.hpp"
#include "Block.hpp"
#include "BlockJournal.hpp"
#include <memory>
#include <mutex>
class Wallet;

// One lock covers the committed ledger, block list, and development mempool.
class Blockchain {
public:
    Blockchain(std::string validatorPublicKey, const Ledger::Allocations& allocations,
               std::optional<std::filesystem::path> journalDir = std::nullopt);
    bool submit(const Transaction&);
    bool addBlock(const Block&);
    std::optional<Block> forge(const Wallet&);
    LedgerAccount account(const std::string&) const;
    std::string chainId() const;
    std::string stateRoot() const;
    protocol::Amount supply() const;
    Block tip() const;
    bool storageHealthy() const;
    bool persistent() const;
    std::size_t poolSize() const;
    std::string poolJson() const;
    std::string toJson() const;
    std::string getTransaction(const std::string&) const;
    std::vector<nlohmann::json> txsByAddress(const std::string&) const;

private:
    bool acceptLocked(const Block&);
    mutable std::mutex mutex_;
    std::string validatorPublicKey_;
    Ledger ledger_;
    std::vector<Block> blocks_;
    std::vector<Transaction> pool_;
    std::unique_ptr<BlockJournal> journal_;
    bool storageFailed_ = false;
};
