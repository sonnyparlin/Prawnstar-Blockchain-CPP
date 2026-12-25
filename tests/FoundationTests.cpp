#include "Crypto.hpp"
#include "Node.hpp"
#include "P2PServer.hpp"
#include "Message.hpp"
#include "utils.hpp"
#include <atomic>
#include <thread>
#include <limits>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
int checks = 0;

void require(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
    ++checks;
    std::cout << "PASS: " << message << '\n';
}

void cryptoTests() {
    require(crypto::hash("abc") ==
       "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
       "known full SHA-256 test vector");
    require(crypto::hash("prawnstar-audit-synthetic").size() == 64,
            "fixed width digest including leading zeroes");
    const auto first = crypto::generateKeyPair();
    const auto second = crypto::generateKeyPair();
    const auto digest = crypto::hash("foundation synthetic transfer");
    const auto signature = crypto::signDigest(digest, first.privatePem);
    require(crypto::verifyDigest(digest, signature.hex, first.publicPem), "valid signature");
    auto altered = digest;
    altered.back() = altered.back() == '0' ? '1' : '0';
    require(!crypto::verifyDigest(altered, signature.hex, first.publicPem), "last digest byte is authenticated");
    require(!crypto::verifyDigest(digest, signature.hex, second.publicPem), "wrong key rejected");
    require(!crypto::verifyDigest(digest, signature.hex, "invalid PEM"), "invalid key rejected");
    require(!crypto::verifyDigest(digest, "", first.publicPem), "empty signature rejected");
    require(!crypto::verifyDigest(digest, "0", first.publicPem), "odd-length signature rejected");
    require(!crypto::verifyDigest(digest, "not hex", first.publicPem), "nonhex signature rejected");
    require(!crypto::verifyDigest(digest, std::string(200, 'a'), first.publicPem), "oversized signature rejected");
    require(!crypto::verifyDigest("abcd", signature.hex, first.publicPem), "short digest rejected");
    require(crypto::publicKeyId(first.publicPem).size() == 64, "canonical public key identifier is fixed width");
    require(crypto::publicKeyId(first.publicPem) == crypto::publicKeyId(first.publicPem + "\n"),
            "public key identifier independent of trailing PEM newline");
    bool rejected = false;
    try { (void)crypto::keyPairFromPrivatePem("not a key"); }
    catch (const std::exception&) { rejected = true; }
    require(rejected, "invalid private key rejected without signing");
    const auto recovered = crypto::keyPairFromPrivatePem(first.privatePem);
    require(crypto::publicKeyId(recovered.publicPem) == crypto::publicKeyId(first.publicPem),
            "private key import preserves public identity");
}

void frameTests() {
    const auto receive = [](const std::string& bytes) {
        int sockets[2]{};
        if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) != 0)
            throw std::runtime_error("socketpair failed");
        // Small synthetic frames only; shutdown allows truncated reads to terminate.
        const auto written = send(sockets[0], bytes.data(), bytes.size(), 0);
        shutdown(sockets[0], SHUT_WR);
        auto message = written < 0 ? std::nullopt : P2P::Recv(sockets[1]);
        P2P::Close(sockets[0]);
        P2P::Close(sockets[1]);
        return message;
    };
    const std::string encoded = Message("TEST", "synthetic data").toJson();
    require(receive(encoded).value_or("") == encoded.substr(P2P::MESSAGELENGTH), "complete frame round trip");
    require(!receive("0000000000000000000x"), "nonnumeric frame length rejected");
    require(!receive("99999999999999999999"), "oversized frame rejected");
    require(!receive("00000000000000000000"), "empty frame rejected");
    require(!receive("00000000000000000010abc"), "truncated frame rejected");
    require(!receive("00000"), "truncated header rejected");
    require(!P2P::isDevEndpoint("192.0.2.1", 10001), "non-loopback peer refused before connection");
    require(!P2P::isDevEndpoint("127.0.0.1", 65536), "out of range endpoint refused");
}

template<class F> bool throws(F f) {
    try { f(); } catch (const std::exception&) { return true; }
    return false;
}

void resign(Transaction& t, const Wallet& wallet) {
    t.id = t.intentId();
    t.sign(wallet.sign(t.id));
}
void resign(Block& b, const Wallet& wallet) {
    b.hash = crypto::hash(b.payload());
    b.sign(wallet.sign(b.hash));
}

void ledgerTests() {
    Wallet validator, alice, bob, unknown;
    validator.genKeyPair(); alice.genKeyPair(); bob.genKeyPair(); unknown.genKeyPair();
    const Ledger::Allocations allocations{{alice.address, 100}, {bob.address, 20}};
    Ledger state(validator.address, allocations);
    const auto chain = state.chainId();
    const auto root = state.stateRoot();
    require(state.supply() == 120 && state.account(alice.address).balance == 100, "explicit genesis allocation");
    require(state.account(unknown.address) == LedgerAccount{} && state.stateRoot() == root, "unknown account read never mutates state");
    require(Ledger(validator.address, allocations).stateRoot() == root, "independent genesis state hash matches");
    require(Ledger(validator.address, {{alice.address, 101}, {bob.address, 20}}).chainId() != chain, "genesis allocations bind chain ID");
    require(Ledger(bob.address, allocations).chainId() != chain, "validator identity binds chain ID");
    require(throws([&]{ Ledger invalid(validator.address, {{alice.address, std::numeric_limits<protocol::Amount>::max()}, {bob.address, 1}}); }), "overflowing genesis rejected");
    require(throws([&]{ Ledger invalid(validator.address, {{alice.address, 0}}); }), "zero allocation rejected");

    auto t = alice.createTransaction(chain, unknown.address, 30, 1);
    auto next = state.transition({t});
    require(next.has_value(), "authenticated transfer to unseen address accepted");
    require(next->account(alice.address) == LedgerAccount{69,1}, "sender debited exact amount plus signed fee and nonce advanced");
    require(next->account(unknown.address) == LedgerAccount{30,0}, "new recipient receives exact amount");
    require(next->account(validator.address) == LedgerAccount{1,0}, "fee credited without issuance or synthetic reward transaction");
    require(next->supply() == state.supply() && state.stateRoot() == root, "supply conserved and original state immutable");
    require(state.transition({t})->stateRoot() == next->stateRoot(), "independent execution deterministic");
    require(!next->transition({t}), "committed replay rejected by nonce");
    auto self = alice.createTransaction(chain, alice.address, 10, 2);
    auto afterSelf = next->transition({self});
    require(afterSelf && afterSelf->account(alice.address) == LedgerAccount{68,2}, "self transfer debits fee once and advances nonce");
    auto toValidator = alice.createTransaction(chain, validator.address, 5, 2);
    auto received = next->transition({toValidator});
    require(received && received->account(validator.address).balance == 7, "receiver and fee recipient alias accounted correctly");
    auto fromValidator = validator.createTransaction(chain, bob.address, 1, 1);
    require(!next->transition({fromValidator}), "validator must cover amount plus its own fee before credit");
    auto fundedValidator = received->transition({fromValidator});
    require(fundedValidator && fundedValidator->account(validator.address) == LedgerAccount{6,1}, "validator sending receives its own fee without minting");

    auto conflict = alice.createTransaction(chain, bob.address, 40, 1);
    require(!state.transition({t, conflict}), "duplicate nonce within block rejected atomically");
    auto tooMuch = alice.createTransaction(chain, bob.address, 70, 2);
    require(!state.transition({t, tooMuch}) && state.stateRoot() == root, "cumulative overspend rolls back whole batch");
    auto gap = alice.createTransaction(chain, bob.address, 1, 3);
    require(!state.transition({gap}), "nonce gaps rejected");
    auto zero = alice.createTransaction(chain, bob.address, 0, 1);
    require(!state.transition({zero}), "zero amount rejected");
    auto overflow = alice.createTransaction(chain, bob.address, std::numeric_limits<protocol::Amount>::max(), 1);
    require(!state.transition({overflow}), "amount plus fee overflow rejected");
    auto excessiveFee = alice.createTransaction(chain, bob.address, 1, 1, 2);
    require(!state.transition({excessiveFee}), "unexpected signed fee rejected");
    auto tampered = t; tampered.fee = 0;
    require(!state.transition({tampered}), "fee mutation rejected");
    tampered = t; tampered.amount = 29;
    require(!state.transition({tampered}), "amount mutation rejected");
    tampered = t; tampered.receiverAddress = bob.address;
    require(!state.transition({tampered}), "receiver mutation rejected");
    tampered = t; tampered.nonce = 2;
    require(!state.transition({tampered}), "nonce mutation rejected");
    tampered = t; tampered.timestamp++;
    require(!state.transition({tampered}), "timestamp mutation rejected");
    tampered = t; tampered.id = std::string(64,'a');
    require(!state.transition({tampered}), "arbitrary transaction ID rejected");
    tampered = t; tampered.senderAddress = bob.address; resign(tampered, alice);
    require(!state.transition({tampered}), "valid signature with spoofed sender rejected");
    tampered = t; tampered.signature = bob.sign(t.id).hex;
    require(!state.transition({tampered}), "wrong signature rejected");
    tampered = t; tampered.receiverAddress = "not-an-address"; resign(tampered, alice);
    require(!state.transition({tampered}), "malformed signed recipient rejected");
    for (std::string type : {"EXCHANGE", "REWARD", "STAKE"}) {
        tampered = t; tampered.type = type; resign(tampered, alice);
        require(!state.transition({tampered}), "legacy " + type + " disabled");
    }
    auto other = Ledger(bob.address, allocations);
    require(!other.transition({t}), "signed transaction cannot replay on another genesis");
    require(!state.transition(std::vector<Transaction>(protocol::maxTransactions + 1, t)), "oversized transaction batch rejected");
    require(Transaction::fromJson(t.toPureJson()).id == t.id &&
            Transaction::fromJson(t.toPureJson()).payload() == t.payload(), "strict transaction wire round trip");
    for (const auto& invalid : std::vector<nlohmann::json>{-1, 1, 1.5, "01", "-1", "+1", "1e2",
            "18446744073709551616", "", " 1", nullptr, "1.0"}) {
        auto json = t.toPureJson(); json["amount"] = invalid;
        require(throws([&]{ Transaction::fromJson(json); }), "noncanonical wire amount rejected: " + invalid.dump());
    }
    auto maxJSON = t.toPureJson(); maxJSON["amount"] = "18446744073709551615";
    require(Transaction::fromJson(maxJSON).amount == std::numeric_limits<protocol::Amount>::max(), "maximum uint64 wire amount exact");
    auto extra = t.toPureJson(); extra["unused"] = "x";
    require(throws([&]{ Transaction::fromJson(extra); }), "unknown wire transaction field rejected");

    Blockchain producer(validator.walletPublicKey, allocations);
    Blockchain follower(validator.walletPublicKey, allocations);
    const auto genesis = producer.tip();
    require(genesis.hash == follower.tip().hash && genesis.timestamp == 0, "genesis block deterministic");
    require(producer.submit(t), "mempool admission uses ledger transition");
    require(!producer.submit(conflict) && !producer.submit(tooMuch), "mempool reserves nonce and cumulative spend");
    require(producer.stateRoot() == root && producer.account(alice.address).balance == 100, "mempool never mutates confirmed balances");
    require(!producer.forge(bob), "unauthorized block signer refused");
    auto block = producer.forge(validator);
    require(block && block->hash == crypto::hash(block->payload()), "authorized proposer produces authenticated block");
    require(producer.poolSize() == 0 && producer.stateRoot() == next->stateRoot(), "production commits ledger and clears confirmed transaction");
    require(Block::fromJson(block->toPureJson()).payload() == block->payload(), "strict block wire round trip");
    auto bad = *block; bad.lastHash = std::string(64,'b'); resign(bad,validator);
    require(!follower.addBlock(bad), "signed block with wrong parent rejected");
    bad = *block; bad.blockCount = 2; resign(bad,validator);
    require(!follower.addBlock(bad), "signed block with wrong height rejected");
    bad = *block; bad.stateRoot = root; resign(bad,validator);
    require(!follower.addBlock(bad), "signed block with false state commitment rejected");
    bad = *block; bad.signature = bob.sign(bad.hash).hex;
    require(!follower.addBlock(bad), "wrong block signer rejected");
    bad = *block; bad.transactions.push_back(conflict); resign(bad,validator);
    require(!follower.addBlock(bad), "signed block containing double spend rejected");
    bad = *block; bad.transactions[0].signature = "00"; resign(bad,validator);
    require(!follower.addBlock(bad), "valid proposer signature cannot authorize invalid transaction");
    require(follower.tip().hash == genesis.hash && follower.stateRoot() == root, "all invalid blocks leave tip and ledger unchanged");
    require(follower.submit(conflict), "follower can hold conflicting local mempool transaction");
    require(follower.addBlock(*block), "received block validates independently of local pool");
    require(follower.stateRoot() == producer.stateRoot() && follower.poolSize() == 0, "follower reproduces state and removes conflicting pending spend");
    require(!follower.addBlock(*block) && !follower.submit(t), "block and transaction replay rejected");
    require(follower.getTransaction(t.id) == t.toJson(), "committed transaction query returns signed intent unchanged");

    Blockchain concurrent(validator.walletPublicKey, allocations);
    std::atomic<int> accepted{};
    std::thread first([&]{ if(concurrent.submit(t)) ++accepted; });
    std::thread second([&]{ if(concurrent.submit(conflict)) ++accepted; });
    first.join(); second.join();
    require(accepted == 1 && concurrent.poolSize() == 1, "concurrent conflicting admission accepts exactly one");
    Blockchain competing(validator.walletPublicKey, allocations);
    accepted = 0;
    std::thread a([&]{ if(competing.addBlock(*block)) ++accepted; });
    std::thread b([&]{ if(competing.addBlock(*block)) ++accepted; });
    a.join(); b.join();
    require(accepted == 1 && competing.stateRoot() == producer.stateRoot(), "concurrent block submission commits exactly once");
}

void nodeTests() {
    char name[] = "foundation", ip[] = "127.0.0.1", p2p[] = "10001", api[] = "8001";
    char* arguments[] = {name, ip, p2p, api, nullptr};
    require(utils::processArgs(4, arguments) == 0, "valid local node options");
    require(utils::processArgs(1, arguments) != 0, "missing node flags rejected");
    char remote[] = "192.0.2.1";
    char* remoteArguments[] = {name, remote, p2p, api, nullptr};
    require(utils::processArgs(4, remoteArguments) != 0, "nonloopback node flags rejected");
    Node node(arguments);
    require(node.nodeWallet->address.size() == 67, "fresh generated fixture address");
    const auto walletJson = node.aliceWallet->toJson();
    require(walletJson.find("PRIVATE KEY") == std::string::npos &&
            walletJson.find("privatekey") == std::string::npos, "wallet JSON excludes private material");
    const auto chain = node.blockchain->chainId();
    require(node.blockchain->supply() == protocol::developmentSupply &&
            node.blockchain->account(node.exchangeWallet->address).balance == protocol::developmentSupply,
            "node starts with bounded disposable genesis supply");
    auto uncovered = node.aliceWallet->createTransaction(chain, node.bobWallet->address, 1, 1);
    require(!node.handleTransaction(uncovered, false), "unfunded node transfer rejected");
    auto credit = node.exchangeWallet->createTransaction(chain, node.aliceWallet->address, 10, 1);
    require(node.handleTransaction(credit, false), "funded faucet ordinary signed transfer admitted");
    require(!node.handleTransaction(credit, false), "duplicate node submission rejected");
    node.forge();
    require(node.blockchain->tip().blockCount == 1 &&
            node.blockchain->account(node.aliceWallet->address).balance == 10, "node commits transfer via shared ledger");
    require(node.blockchain->account(node.exchangeWallet->address).balance == protocol::developmentSupply - 11 &&
            node.blockchain->account(node.nodeWallet->address).balance == 1, "node factory supply and fee conservation");
    auto badBlock = node.blockchain->tip();
    badBlock.hash = "not the hash";
    require(!node.handleBlock(badBlock, false), "malformed block rejected");
    node.handleBlockchain("untrusted history");
    require(node.blockchain->tip().blockCount == 1 && node.blockchain->poolSize() == 0, "unverified import leaves chain and pool unchanged");
}
}

int main() {
    try {
        cryptoTests();
        frameTests();
        ledgerTests();
        nodeTests();
        std::cout << checks << " foundation and ledger regression checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
