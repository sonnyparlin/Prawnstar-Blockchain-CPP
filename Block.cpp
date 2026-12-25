#include "Block.hpp"

std::string Block::payload() const {
    std::string out;
    protocol::field(out, "prawnstar-devnet-block-v2");
    protocol::field(out, chainId);
    protocol::field(out, lastHash);
    protocol::field(out, forgerAddress);
    protocol::field(out, stateRoot);
    protocol::number(out, blockCount);
    protocol::number(out, timestamp);
    protocol::number(out, transactions.size());
    for (const auto& t : transactions) {
        protocol::field(out, t.payload());
        protocol::field(out, t.id);
        protocol::field(out, t.signature);
    }
    return out;
}
nlohmann::json Block::toPureJson() const {
    auto txs = nlohmann::json::array();
    for (const auto& t : transactions) txs.push_back(t.toPureJson());
    return {{"chainId",chainId}, {"lastHash",lastHash}, {"hash",hash}, {"forgerAddress",forgerAddress},
        {"stateRoot",stateRoot}, {"signature",signature}, {"timestamp",std::to_string(timestamp)},
        {"blockCount",std::to_string(blockCount)}, {"transactions",std::move(txs)}};
}
std::string Block::toJson() const { return toPureJson().dump(); }
Block Block::fromJson(const nlohmann::json& j) {
    if (!j.is_object() || j.size() != 9) throw std::invalid_argument("Unexpected block fields");
    Block b;
    b.chainId = protocol::string(j, "chainId", 64);
    b.lastHash = protocol::string(j, "lastHash", 64);
    b.hash = protocol::string(j, "hash", 64);
    b.forgerAddress = protocol::string(j, "forgerAddress", 67);
    b.stateRoot = protocol::string(j, "stateRoot", 64);
    b.signature = protocol::string(j, "signature", 144);
    b.timestamp = protocol::decimal(j.at("timestamp"));
    b.blockCount = protocol::decimal(j.at("blockCount"));
    const auto& txs = j.at("transactions");
    if (!txs.is_array() || txs.size() > protocol::maxTransactions)
        throw std::invalid_argument("Invalid block transactions");
    for (const auto& t : txs) b.transactions.push_back(Transaction::fromJson(t));
    return b;
}
