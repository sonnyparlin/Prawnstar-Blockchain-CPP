#include "Transaction.hpp"

std::string Transaction::payload() const {
    std::string out;
    protocol::field(out, "prawnstar-devnet-transaction-v2");
    protocol::field(out, chainId);
    protocol::field(out, type);
    protocol::field(out, senderAddress);
    protocol::field(out, senderPublicKey);
    protocol::field(out, receiverAddress);
    protocol::number(out, amount);
    protocol::number(out, fee);
    protocol::number(out, nonce);
    protocol::number(out, timestamp);
    return out;
}
std::string Transaction::intentId() const { return crypto::hash(payload()); }
void Transaction::sign(crypto::Signature sig) { signature = std::move(sig.hex); }
bool Transaction::authorized(const std::string& expectedChain) const {
    if (chainId != expectedChain || !protocol::hex(chainId, 64) || type != "TRANSFER" ||
        !protocol::address(senderAddress) || !protocol::address(receiverAddress) ||
        senderPublicKey.empty() || senderPublicKey.size() > protocol::maxPublicKey ||
        !protocol::hex(id, 64) || signature.empty() || signature.size() > 144 ||
        !protocol::hex(signature, signature.size()) || amount == 0 || fee != protocol::developmentFee ||
        nonce == 0) return false;
    try {
        return id == intentId() && senderAddress == "pv1" + crypto::publicKeyId(senderPublicKey) &&
               crypto::verifyDigest(id, signature, senderPublicKey);
    } catch (const std::exception&) { return false; }
}
nlohmann::json Transaction::toPureJson() const {
    return {{"chainId", chainId}, {"senderAddress", senderAddress}, {"senderPublicKey", senderPublicKey},
        {"receiverAddress", receiverAddress}, {"amount", std::to_string(amount)}, {"fee", std::to_string(fee)},
        {"nonce", std::to_string(nonce)}, {"timestamp", std::to_string(timestamp)}, {"type", type},
        {"id", id}, {"signature", signature}};
}
std::string Transaction::toJson() const { return toPureJson().dump(); }
Transaction Transaction::fromJson(const nlohmann::json& j) {
    if (!j.is_object() || j.size() != 11) throw std::invalid_argument("Unexpected transaction fields");
    Transaction t;
    t.chainId = protocol::string(j, "chainId", 64);
    t.senderAddress = protocol::string(j, "senderAddress", 67);
    t.senderPublicKey = protocol::string(j, "senderPublicKey", protocol::maxPublicKey);
    t.receiverAddress = protocol::string(j, "receiverAddress", 67);
    t.amount = protocol::decimal(j.at("amount"));
    t.fee = protocol::decimal(j.at("fee"));
    t.nonce = protocol::decimal(j.at("nonce"));
    t.timestamp = protocol::decimal(j.at("timestamp"));
    t.type = protocol::string(j, "type", 16);
    t.id = protocol::string(j, "id", 64);
    t.signature = protocol::string(j, "signature", 144);
    return t;
}
