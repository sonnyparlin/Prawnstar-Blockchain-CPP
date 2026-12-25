#include "Crypto.hpp"
#include "Node.hpp"
#include "P2PServer.hpp"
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

void nodeTests() {
    char name[] = "foundation";
    char ip[] = "127.0.0.1";
    char p2p[] = "10001";
    char api[] = "8001";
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
    const auto credit = node.aliceWallet->createTransaction(node.bobWallet->address, 1, "TRANSFER");
    auto validCopy = credit;
    require(utils::verifySignature(utils::hash(validCopy.payload()), validCopy.signature,
                                   validCopy.senderPublicKey), "wallet signs complete transaction payload");
    validCopy.receiverAddress = node.nodeWallet->address;
    require(!utils::verifySignature(utils::hash(validCopy.payload()), validCopy.signature,
                                    validCopy.senderPublicKey), "receiver mutation fails verification");
    auto spoofed = credit;
    spoofed.senderAddress = node.bobWallet->address;
    spoofed.sign(node.aliceWallet->sign(utils::hash(spoofed.payload())));
    require(!node.handleTransaction(spoofed, false), "correct signature cannot authorize mismatched sender");
    auto invalidAmount = node.aliceWallet->createTransaction(node.bobWallet->address, -1, "TRANSFER");
    require(!node.handleTransaction(invalidAmount, false), "negative amount rejected at admission");
    auto unsignedReward = node.aliceWallet->createTransaction(node.bobWallet->address, 10, "REWARD");
    require(!node.handleTransaction(unsignedReward, false), "user-created reward not admitted");
    auto unauthorizedExchange = node.aliceWallet->createTransaction(node.bobWallet->address, 10, "EXCHANGE");
    require(!node.handleTransaction(unauthorizedExchange, false), "wrong development faucet sender rejected");
    auto uncovered = credit;
    require(!node.handleTransaction(uncovered, false), "unfunded transfer rejected at admission");
    Block block = node.nodeWallet->createBlock({credit}, node.blockchain->blocks.back().hash, 1);
    require(block.hash == utils::hash(block.hashPayload()), "block commits to proposer and transaction bytes");
    require(utils::verifySignature(utils::hash(block.payload()), block.signature,
                                    node.nodeWallet->walletPublicKey), "block signature valid");
    block.hash = "not the hash";
    node.handleBlock(block, false);
    require(node.blockchain->blocks.size() == 1, "incorrect block hash leaves chain unchanged");
    node.handleBlockchain("not trusted historical data");
    require(node.blockchain->blocks.size() == 1, "unverified historical import leaves chain unchanged");
    require(node.blockchain->transactionPool.transactions.empty(), "rejected admission does not populate mempool");
}
}

int main() {
    try {
        cryptoTests();
        frameTests();
        nodeTests();
        std::cout << checks << " foundation regression checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
