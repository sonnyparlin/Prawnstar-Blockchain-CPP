#include "Node.hpp"
#include "SocketCommunication.hpp"
#include "NodeApi.hpp"

#include <stdexcept>

void Node::startServers(int argc, char **argv) {
    if (utils::processArgs(argc, argv) != 0)
        throw std::invalid_argument("Invalid development node options");
    p2p->startSocketCommunication(argc, argv);
    NodeApi api(this);
    std::string port = argv[3];
    api.start(port);
}
