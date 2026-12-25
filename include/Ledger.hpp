#pragma once
#include "Transaction.hpp"
#include <map>
#include <optional>
#include <vector>

struct LedgerAccount {
    protocol::Amount balance{};
    std::uint64_t nonce{}; // last committed nonce; first transaction is 1
    bool operator==(const LedgerAccount&) const = default;
};

// Pure deterministic transition: no file, clock, mempool or network dependency.
// Genesis allocation is the only issuance path. No public balance mutators.
class Ledger {
public:
    using Allocations = std::map<std::string, protocol::Amount>;
    Ledger(std::string validator, const Allocations& allocations);
    LedgerAccount account(const std::string& address) const;
    const std::string& chainId() const { return chainId_; }
    const std::string& validator() const { return validator_; }
    protocol::Amount supply() const { return supply_; }
    std::string stateRoot() const;
    std::optional<Ledger> transition(const std::vector<Transaction>& transactions) const;
    void swap(Ledger& other) noexcept;
private:
    bool apply(const Transaction&);
    std::string chainId_, validator_;
    protocol::Amount supply_{};
    std::map<std::string, LedgerAccount> accounts_;
};
