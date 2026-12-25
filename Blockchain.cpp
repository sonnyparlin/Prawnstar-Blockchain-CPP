#include "Blockchain.hpp"
#include "Wallet.hpp"
#include "utils.hpp"
#include <algorithm>

Blockchain::Blockchain(std::string validatorPublicKey, const Ledger::Allocations& allocations,
                       std::optional<std::filesystem::path> journalDir)
    : validatorPublicKey_(std::move(validatorPublicKey)),
      ledger_("pv1" + crypto::publicKeyId(validatorPublicKey_), allocations) {
    Block genesis;
    genesis.chainId = ledger_.chainId();
    genesis.stateRoot = ledger_.stateRoot();
    genesis.forgerAddress = ledger_.validator();
    genesis.lastHash = std::string(64, '0');
    genesis.hash = crypto::hash(genesis.payload());
    blocks_.push_back(std::move(genesis));
    if (journalDir) {
        auto store = std::make_unique<BlockJournal>(*journalDir);
        const auto history = store->readAll();
        if (history.empty()) store->append(blocks_.front());
        else {
            if (history.front().toPureJson() != blocks_.front().toPureJson())
                throw std::runtime_error("Stored genesis does not match configured chain");
            for (std::size_t i = 1; i < history.size(); ++i)
                if (!acceptLocked(history[i]))
                    throw std::runtime_error("Stored block failed full ledger validation");
        }
        journal_ = std::move(store);
    }
}
bool Blockchain::submit(const Transaction& t) {
    std::lock_guard lock(mutex_);
    if (storageFailed_ || pool_.size() >= protocol::maxTransactions) return false;
    auto candidatePool = pool_;
    candidatePool.push_back(t);
    if (!ledger_.transition(candidatePool)) return false;
    pool_.swap(candidatePool);
    return true;
}
bool Blockchain::acceptLocked(const Block& b) {
    if (storageFailed_) return false;
    const auto& last = blocks_.back();
    if (b.chainId != ledger_.chainId() || b.lastHash != last.hash ||
        last.blockCount == std::numeric_limits<std::uint64_t>::max() ||
        b.blockCount != last.blockCount + 1 || b.forgerAddress != ledger_.validator() ||
        b.timestamp < last.timestamp || b.transactions.empty() ||
        b.transactions.size() > protocol::maxTransactions || !protocol::hex(b.hash, 64) ||
        !protocol::hex(b.stateRoot, 64) || b.signature.empty() || b.signature.size() > 144 ||
        !protocol::hex(b.signature, b.signature.size())) return false;

    auto candidate = ledger_.transition(b.transactions);
    if (!candidate || b.stateRoot != candidate->stateRoot() ||
        b.hash != crypto::hash(b.payload()) ||
        !crypto::verifyDigest(b.hash, b.signature, validatorPublicKey_)) return false;

    // Reconsider pending transactions against the proposed state, in local
    // admission order. The pool is never part of committed state or validity.
    std::vector<Transaction> remaining;
    auto projected = *candidate;
    for (const auto& t : pool_) {
        if (auto next = projected.transition({t})) {
            remaining.push_back(t);
            projected.swap(*next);
        }
    }
    // Potentially throwing allocation/copy happens before the no-throw swaps.
    blocks_.push_back(b);
    try {
        if (journal_) journal_->append(b);
    } catch (...) {
        blocks_.pop_back();
        storageFailed_ = true;
        throw;
    }
    ledger_.swap(*candidate);
    pool_.swap(remaining);
    return true;
}
bool Blockchain::addBlock(const Block& b) {
    std::lock_guard lock(mutex_);
    return acceptLocked(b);
}
std::optional<Block> Blockchain::forge(const Wallet& signer) {
    std::lock_guard lock(mutex_);
    if (storageFailed_ || signer.address != ledger_.validator() || pool_.empty() ||
        blocks_.back().blockCount == std::numeric_limits<std::uint64_t>::max()) return std::nullopt;
    auto candidate = ledger_.transition(pool_);
    if (!candidate) return std::nullopt;
    Block b;
    b.transactions = pool_;
    b.chainId = ledger_.chainId();
    b.lastHash = blocks_.back().hash;
    b.blockCount = blocks_.back().blockCount + 1;
    b.forgerAddress = signer.address;
    b.stateRoot = candidate->stateRoot();
    b.timestamp = std::max(blocks_.back().timestamp, static_cast<std::uint64_t>(utils::timeSinceEpoch()));
    b.hash = crypto::hash(b.payload());
    b.sign(signer.sign(b.hash));
    return acceptLocked(b) ? std::optional<Block>(std::move(b)) : std::nullopt;
}
LedgerAccount Blockchain::account(const std::string& a) const {
    std::lock_guard lock(mutex_);
    return ledger_.account(a);
}
std::string Blockchain::chainId() const { std::lock_guard lock(mutex_); return ledger_.chainId(); }
std::string Blockchain::stateRoot() const { std::lock_guard lock(mutex_); return ledger_.stateRoot(); }
protocol::Amount Blockchain::supply() const { std::lock_guard lock(mutex_); return ledger_.supply(); }
bool Blockchain::storageHealthy() const { std::lock_guard lock(mutex_); return !storageFailed_; }
bool Blockchain::persistent() const { std::lock_guard lock(mutex_); return journal_ != nullptr; }
Block Blockchain::tip() const { std::lock_guard lock(mutex_); return blocks_.back(); }
std::size_t Blockchain::poolSize() const { std::lock_guard lock(mutex_); return pool_.size(); }
std::string Blockchain::poolJson() const {
    std::lock_guard lock(mutex_);
    auto list = nlohmann::json::array();
    for (const auto& t : pool_) list.push_back(t.toPureJson());
    return list.dump();
}
std::string Blockchain::toJson() const {
    std::lock_guard lock(mutex_);
    auto list = nlohmann::json::array();
    for (const auto& b : blocks_) list.push_back(b.toPureJson());
    return nlohmann::json{{"blocks",std::move(list)}}.dump();
}
std::string Blockchain::getTransaction(const std::string& id) const {
    std::lock_guard lock(mutex_);
    for (const auto& b : blocks_)
        for (const auto& t : b.transactions)
            if (t.id == id) return t.toJson();
    return {};
}
std::vector<nlohmann::json> Blockchain::txsByAddress(const std::string& a) const {
    std::lock_guard lock(mutex_);
    std::vector<nlohmann::json> result;
    for (const auto& b : blocks_)
        for (const auto& t : b.transactions)
            if (t.senderAddress == a || t.receiverAddress == a) result.push_back({{"id",t.id}});
    return result;
}
