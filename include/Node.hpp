#pragma once
#include "Blockchain.hpp"
#include "Wallet.hpp"
#include <mutex>

class SocketCommunication;

class Node {
public:
    explicit Node(char** argv);
    ~Node();
    static Node* createNode(char** argv);
    void startServers(int argc, char** argv);
    bool handleTransaction(const Transaction&, bool broadcast = true);
    bool handleBlock(const Block&, bool broadcast);
    void forge();
    void handleBlockchain(const std::string&) const;
    std::string getNodeID() const;
    static std::string getConsoleLog();
    void log(const std::string& msg);

    Wallet *nodeWallet{}, *exchangeWallet{}, *bobWallet{}, *aliceWallet{}, *node2Wallet{};
    Blockchain* blockchain{};
    SocketCommunication* p2p{};
private:
    static Node* node;
    std::mutex logMutex;
};
