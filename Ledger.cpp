#include "Ledger.hpp"

Ledger::Ledger(std::string validator, const Allocations& allocations) : validator_(std::move(validator)) {
    if (!protocol::address(validator_) || allocations.empty())
        throw std::invalid_argument("Invalid genesis configuration");
    std::string genesis;
    protocol::field(genesis, "prawnstar-devnet-genesis-v2");
    protocol::field(genesis, validator_);
    protocol::number(genesis, protocol::developmentFee);
    protocol::number(genesis, protocol::maxTransactions);
    protocol::number(genesis, allocations.size());
    for (const auto& [address, amount] : allocations) {
        if (!protocol::address(address) || amount == 0 || !protocol::add(supply_, amount, supply_))
            throw std::invalid_argument("Invalid or overflowing genesis allocation");
        accounts_.emplace(address, LedgerAccount{amount, 0});
        protocol::field(genesis, address);
        protocol::number(genesis, amount);
    }
    chainId_ = crypto::hash(genesis);
}
LedgerAccount Ledger::account(const std::string& address) const {
    const auto it = accounts_.find(address);
    return it == accounts_.end() ? LedgerAccount{} : it->second;
}
std::string Ledger::stateRoot() const {
    std::string out;
    protocol::field(out, "prawnstar-devnet-state-v2");
    protocol::field(out, chainId_);
    protocol::number(out, supply_);
    protocol::number(out, accounts_.size());
    for (const auto& [address, a] : accounts_) {
        protocol::field(out, address);
        protocol::number(out, a.balance);
        protocol::number(out, a.nonce);
    }
    return crypto::hash(out);
}
bool Ledger::apply(const Transaction& t) {
    if (!t.authorized(chainId_)) return false;
    const auto sender = account(t.senderAddress);
    protocol::Amount cost{};
    if (sender.nonce == std::numeric_limits<std::uint64_t>::max() ||
        t.nonce != sender.nonce + 1 || !protocol::add(t.amount, t.fee, cost) ||
        sender.balance < cost) return false;

    // Work on candidate state only. Map references remain valid even when
    // receiver, proposer and sender are the same account.
    auto& debit = accounts_.at(t.senderAddress);
    debit.balance -= cost;
    debit.nonce = t.nonce;
    auto& receiver = accounts_[t.receiverAddress];
    if (!protocol::add(receiver.balance, t.amount, receiver.balance)) return false;
    auto& proposer = accounts_[validator_];
    return protocol::add(proposer.balance, t.fee, proposer.balance);
}
std::optional<Ledger> Ledger::transition(const std::vector<Transaction>& transactions) const {
    if (transactions.size() > protocol::maxTransactions) return std::nullopt;
    Ledger candidate = *this;
    for (const auto& t : transactions)
        if (!candidate.apply(t)) return std::nullopt;
    // Explicit conservation check (also protects future transition changes).
    protocol::Amount total{};
    for (const auto& [address, a] : candidate.accounts_)
        if (!protocol::add(total, a.balance, total)) return std::nullopt;
    return total == supply_ ? std::optional<Ledger>(std::move(candidate)) : std::nullopt;
}
void Ledger::swap(Ledger& other) noexcept {
    chainId_.swap(other.chainId_);
    validator_.swap(other.validator_);
    std::swap(supply_, other.supply_);
    accounts_.swap(other.accounts_);
}
