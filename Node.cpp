#include "Node.hpp"
#include "SocketCommunication.hpp"
#include "Message.hpp"
#include "utils.hpp"
#include <memory>
#include <fstream>
#include <iostream>
#include <cstdlib>

Node* Node::node = nullptr;
Node::Node(char** argv) {
    const int port = utils::getPort(argv[2]);
    if (port < 1) throw std::invalid_argument("Invalid development node port");
    auto fixture = [](const std::string& name) {
        auto wallet = std::make_unique<Wallet>();
        wallet->fromKey(utils::devKeyPath(name).c_str());
        return wallet;
    };
    auto genesis = fixture("genesisNode.pem");
    auto exchange = fixture("exchange.pem");
    auto alice = fixture("alice.pem");
    auto bob = fixture("bob.pem");
    auto node2 = fixture("node2Wallet.pem");
    std::optional<std::filesystem::path> journal;
    if (const char* directory = std::getenv("PRAWNSTAR_DEVNET_DATA_DIR"); directory && *directory)
        journal = directory;
    auto chain = std::make_unique<Blockchain>(genesis->walletPublicKey,
        Ledger::Allocations{{exchange->address, protocol::developmentSupply}}, journal);
    std::unique_ptr<Wallet> own;
    if (port == 10001) own = std::move(genesis);
    else if (port == 10002) own = fixture("node2Wallet.pem");
    else {
        own = std::make_unique<Wallet>();
        own->genKeyPair();
    }
    auto socket = std::make_unique<SocketCommunication>(this);
    nodeWallet = own.release();
    exchangeWallet = exchange.release();
    aliceWallet = alice.release();
    bobWallet = bob.release();
    node2Wallet = node2.release();
    blockchain = chain.release();
    p2p = socket.release();
}
Node::~Node() {
    delete p2p;
    delete blockchain;
    delete nodeWallet;
    delete exchangeWallet;
    delete node2Wallet;
    delete aliceWallet;
    delete bobWallet;
    if (node == this) node = nullptr;
}
Node* Node::createNode(char** argv) {
    if (!node) node = new Node(argv);
    return node;
}
std::string Node::getNodeID() const { return p2p->id; }
void Node::log(const std::string& msg) {
    std::lock_guard lock(logMutex);
    std::ofstream output("console.log", std::ios_base::app);
    output << msg << '\n';
}
std::string Node::getConsoleLog() {
    std::ifstream input("console.log", std::ios::binary);
    if (!input) return {};
    input.seekg(0, std::ios::end);
    const auto size = input.tellg();
    if (size < 0) return {};
    constexpr std::streamoff limit = 16384;
    const auto length = std::min(static_cast<std::streamoff>(size), limit);
    input.seekg(-length, std::ios::end);
    std::string result(static_cast<std::size_t>(length), '\0');
    input.read(result.data(), length);
    result.resize(static_cast<std::size_t>(input.gcount()));
    return result;
}
bool Node::handleTransaction(const Transaction& t, bool broadcast) {
    if (!blockchain->submit(t)) return false;
    if (broadcast) p2p->broadcast(Message("TRANSACTION", t.toJson()).toJson().c_str());
    if (blockchain->poolSize() >= 20) forge();
    return true;
}
bool Node::handleBlock(const Block& b, bool broadcast) {
    if (!blockchain->addBlock(b)) return false;
    if (broadcast) p2p->broadcast(Message("BLOCK", b.toJson()).toJson().c_str());
    return true;
}
void Node::handleBlockchain(const std::string&) const {
    std::cerr << "Development chain import disabled pending verified synchronization\n";
}
void Node::forge() {
    try {
        if (auto b = blockchain->forge(*nodeWallet))
            p2p->broadcast(Message("BLOCK", b->toJson()).toJson().c_str());
    } catch (const std::exception&) {
        std::cerr << "Development block production failed\n";
    }
}
