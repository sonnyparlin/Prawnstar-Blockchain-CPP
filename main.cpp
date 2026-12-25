#include <iostream>
#include <memory>
#include "Node.hpp"
#include "utils.hpp"

int main(int argc, char *argv[]) {
    try {
        if (utils::processArgs(argc, argv) != 0) return 1;
        utils::startUtils();
        std::cerr << "Prawnstar development-only node. No real funds. Loopback interfaces only.\n";
        // Background threads belong to this process; graceful lifecycle is a later milestone.
        Node *node = Node::createNode(argv);
        node->startServers(argc, argv);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Development node failed: " << error.what() << '\n';
        return 1;
    }
}
