#include "P2PServer.hpp"
#include "utils.hpp"

#include <array>
#include <cerrno>
#include <iostream>
#include <stdexcept>

namespace {
bool validPort(int port) { return port >= 1 && port <= 65535; }

bool configureSocket(int sock) {
    timeval timeout{5, 0};
    if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) != 0)
        return false;
#ifdef SO_NOSIGPIPE
    int enabled = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled)) != 0)
        return false;
#endif
    return true;
}

bool readExact(int sock, char* buffer, std::size_t size) {
    std::size_t offset = 0;
    while (offset < size) {
        const auto received = recv(sock, buffer + offset, size - offset, 0);
        if (received < 0 && errno == EINTR) continue;
        if (received <= 0) return false;
        offset += static_cast<std::size_t>(received);
    }
    return true;
}
} // namespace

bool P2P::isValidIpAddress(const std::string &ipAddress) {
    in_addr address{};
    return inet_pton(AF_INET, ipAddress.c_str(), &address) == 1;
}

bool P2P::isDevEndpoint(const std::string& ip, int port) noexcept {
    return ip == "127.0.0.1" && validPort(port);
}

int P2P::createSocket() {
    const int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return -1;
    int enabled = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled)) != 0 ||
        !configureSocket(sock)) {
        Close(sock);
        return -1;
    }
    return sock;
}

bool P2P::bindAndListen(int sock, sockaddr_in address, int port) {
    if (sock < 0 || !validPort(port)) return false;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    return bind(sock, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0 &&
           listen(sock, 16) == 0;
}

int P2P::setOutgoingNodeConnection(const std::string& ip, int port) {
    if (!isDevEndpoint(ip, port)) return -1;
    const int sock = createSocket();
    if (sock < 0) return -1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    if (connect(sock, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        Close(sock);
        return -1;
    }
    return sock;
}

std::optional<std::string> P2P::Recv(int sock) {
    if (sock < 0) return std::nullopt;
    std::array<char, MESSAGELENGTH> header{};
    if (!readExact(sock, header.data(), header.size())) return std::nullopt;
    std::size_t size = 0;
    for (char c : header) {
        if (c < '0' || c > '9') return std::nullopt;
        const auto digit = static_cast<std::size_t>(c - '0');
        if (size > (MAX_MESSAGE_SIZE - digit) / 10) return std::nullopt;
        size = size * 10 + digit;
    }
    if (size == 0) return std::nullopt;
    std::string message(size, '\0');
    if (!readExact(sock, message.data(), size) || message.find('\0') != std::string::npos)
        return std::nullopt;
    return message;
}

bool P2P::Send(int sock, std::string_view message) {
    if (sock < 0 || message.size() < MESSAGELENGTH ||
        message.size() > MAX_MESSAGE_SIZE + MESSAGELENGTH) return false;
    std::size_t offset{};
    while (offset < message.size()) {
#ifdef MSG_NOSIGNAL
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif
        const auto sent = send(sock, message.data() + offset, message.size() - offset, flags);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) return false;
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

void P2P::handleError(const std::string& message) {
    std::cerr << message << ": " << errno << '\n';
}

bool P2P::Close(int sock) {
    return sock >= 0 && close(sock) == 0;
}

int P2P::Accept(Server server) {
    sockaddr_in address{};
    socklen_t length = sizeof(address);
    const int sock = accept(server.socket, reinterpret_cast<sockaddr*>(&address), &length);
    if (sock < 0) return -1;
    if (address.sin_addr.s_addr != htonl(INADDR_LOOPBACK) || !configureSocket(sock)) {
        Close(sock);
        return -1;
    }
    return sock;
}

P2P::Server P2P::createP2PServer(const char* portStr) {
    std::string digits(portStr);
    const int port = utils::getPort(digits.data());
    if (!validPort(port)) throw std::invalid_argument("Invalid P2P port");
    Server server{};
    server.id = utils::get_uuid();
    server.port = port;
    server.address_length = sizeof(server.address);
    server.socket = createSocket();
    if (server.socket < 0 || !bindAndListen(server.socket, server.address, server.port)) {
        Close(server.socket);
        throw std::runtime_error("Unable to start loopback P2P server");
    }
    return server;
}
