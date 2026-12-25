#include "Message.hpp"
#include <utility>
#include <stdexcept>
#include "P2PServer.hpp"

/*!
 *
 * @param sc
 * @param messageType
 * @param peers
 *
 * Constructor for broadcast messages
 */
Message::Message(const SocketConnector &sc,
                 std::string messageType,
                 std::vector<std::string> peers)
                 :sc(sc), messageType(std::move(messageType)), peers(std::move(peers)){}

/*!
 *
 * @param messageType
 * @param data
 *
 * Constructor for messages
 */
Message::Message(std::string messageType,
                 std::string data)
                 :messageType(std::move(messageType)), data(std::move(data)){}

Message::~Message()=default;

/*!
 *
 * @return std::string
 *
 * Json represented string of message.
 */
std::string Message::toJson() { 
    nlohmann::json j;
    j["Message"]["SocketConnector"]["ip"] = sc.ip;
    j["Message"]["SocketConnector"]["port"] = sc.port;
    j["Message"]["Type"] = messageType;


    if (peers.empty()) {
        j["Message"]["Peers"]=nullptr;
        j["Message"]["data"]=data;
    } else {
        std::vector<std::string> peersToSerialize;
        for(auto const &peer : peers) {
            peersToSerialize.push_back(peer);
        }
        j["Message"]["Peers"] = peersToSerialize;
    }

    const std::string body = j.dump();
    if (body.empty() || body.size() > P2P::MAX_MESSAGE_SIZE)
        throw std::length_error("Development message exceeds frame limit");
    const auto size = std::to_string(body.size());
    return std::string(P2P::MESSAGELENGTH - size.size(), '0') + size + body;
}
