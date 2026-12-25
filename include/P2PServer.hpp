#pragma once

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace P2P {
    // Until the consensus and signed state transition are complete, this development
    // transport is intentionally restricted to IPv4 loopback.
    constexpr std::size_t MESSAGELENGTH = 20;
    constexpr std::size_t MAX_MESSAGE_SIZE = 1024 * 1024;
    struct Server {
        sockaddr_in address{};
        int port{};
        socklen_t address_length{};
        std::string id{};
        int socket{-1};
    };

    bool isValidIpAddress(const std::string&);
    bool isDevEndpoint(const std::string&, int) noexcept;
    int createSocket();
    bool bindAndListen(int server, sockaddr_in address, int port);
    int setOutgoingNodeConnection(const std::string& ipaddress, int port);
    void handleError(const std::string&);
    bool Close(int);
    std::optional<std::string> Recv(int);
    bool Send(int, std::string_view);
    Server createP2PServer(const char*);
    int Accept(Server);
}
