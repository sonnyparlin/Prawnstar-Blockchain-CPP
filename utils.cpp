#include "utils.hpp"
#include "P2PServer.hpp"
#include <openssl/rand.h>
#include <array>
#include <charconv>
#include <filesystem>
#include <stdexcept>
#include <cstdlib>

namespace { std::vector<std::string> ip_port_vec; }

using namespace utils;

/*!
 *
 * @param str
 * @return std::string
 *
 * Fixed-width hex representation of SHA-256.
 */
std::string utils::hash(const std::string &str) {
    return crypto::hash(str);
}

/*!
 *
 * @return std::string
 *
 * UUID generator, found on stack overflow.
 */
std::string utils::get_uuid() {
    std::array<unsigned char, 16> bytes{};
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1)
        throw std::runtime_error("Could not generate random ID");
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0f) | 0x40);
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3f) | 0x80);
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) result += '-';
        result += hex[bytes[i] >> 4];
        result += hex[bytes[i] & 0xf];
    }
    return result;
}

/*!
 *
 * @param message
 * @param signature
 * @param publicKeyString
 * @return int
 *
 * Verify a complete digest against the decoded signature and validated public key.
 * Function uses OpenSSL 3.
 */
bool utils::verifySignature(const std::string &digestHex, const std::string &signature,
                            const std::string &publicKey) noexcept {
    return crypto::verifyDigest(digestHex, signature, publicKey);
}

/*!
 *
 * @param str
 * @param seperator
 * @return std::vector<std::string>
 *
 * string split function, returns a vector of strings split by seperator
 */
std::vector<std::string> utils::split(std::string &str, const char *separator) {
    std::vector<std::string> result;
    const std::string delimiter(separator);
    if (delimiter.empty()) return {str};
    std::size_t start = 0;
    for (;;) {
        const auto end = str.find(delimiter, start);
        result.emplace_back(str.substr(start, end == std::string::npos ? end : end - start));
        if (end == std::string::npos) return result;
        start = end + delimiter.size();
    }
}

/*!
 *
 * @param portString
 * @return int
 *
 * getPort() takes a string and does some checking to see if it can be a valid port.
 * It converts the string to an int.
 */
int utils::getPort(char *portString) {
    if (!portString) return -1;
    const std::string_view digits(portString);
    int port{};
    const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), port);
    if (digits.empty() || result.ec != std::errc{} || result.ptr != digits.data() + digits.size() ||
        port < 1 || port > 65535) return -1;
    return port;
}

/*!
 *
 * @param str
 * @return std::string
 *
 * Fixed-width SHA-256 ID derived from the canonical secp256k1 public point.
 */
std::string utils::generateAddress(const std::string &publicKeyPem) {
    return crypto::publicKeyId(publicKeyPem);
}

std::string utils::devDirectory() {
    const char* path = std::getenv("PRAWNSTAR_DEVNET_DIR");
    if (!path || !*path || !std::filesystem::is_directory(path))
        throw std::runtime_error("Set PRAWNSTAR_DEVNET_DIR to a generated disposable devnet directory");
    auto directory = std::filesystem::absolute(path);
    std::ifstream marker(directory / ".prawnstar-disposable");
    std::string markerValue;
    if (!std::getline(marker, markerValue) || markerValue != "prawnstar-disposable-devnet-v1")
        throw std::runtime_error("Development directory must be created by scripts/init_devnet.py");
    return directory.string();
}

std::string utils::devKeyPath(const std::string &name) {
    if (name != "genesisNode.pem" && name != "node2Wallet.pem" &&
        name != "exchange.pem" && name != "alice.pem" && name != "bob.pem")
        throw std::invalid_argument("Unknown development key file");
    return (std::filesystem::path(devDirectory()) / name).string();
}

/*!
 *
 * @return vector
 *
 * Gets the IP and PORT of this node from config.json.
 */
std::vector<std::string> utils::get_ip_and_port_from_config() {
    std::ifstream config_file(std::filesystem::path(devDirectory()) / "config.json");
    if (!config_file) throw std::runtime_error("Missing development config.json");
    nlohmann::json j;
    config_file >> j;
    const auto ip = j.at("master_server_ip").get<std::string>();
    auto port = j.at("master_server_port").get<std::string>();
    if (ip != "127.0.0.1" || getPort(port.data()) < 1)
        throw std::runtime_error("Development network must use 127.0.0.1 and a valid port");
    return {ip, port};
}

/*!
 *
 * @param state
 * @return uint32_t
 *
 * A linear congruential generator (LCG) is an algorithm that
 * yields a sequence of pseudo-randomized numbers calculated
 * with a discontinuous piecewise linear equation. The method
 * represents one of the oldest and best-known pseudorandom
 * number generator algorithms.
 */
inline uint32_t utils::lcg_rand(uint32_t *state)
{
    return *state = (uint64_t)*state * 279470273u % 0xfffffffb;
}

/*!
 *
 * @param len
 * @return std::string
 *
 * Function used for testing purposes.
 */
std::string utils::gen_random_str(int len) {
    static const char alphanum[] =
            "0123456789"
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "abcdefghijklmnopqrstuvwxyz";
    std::string tmp_s;
    tmp_s.reserve(len);

    uint32_t seed = 937162211; // seed our random number generator
    for (int i = 0; i < len; ++i) {
        tmp_s += alphanum[lcg_rand(&seed) % (sizeof(alphanum) - 1)];
    }

    return tmp_s;
}

/*!
 * Grabs config info and puts it into ip_port_vec.
 */
void utils::startUtils()
{
    ip_port_vec = get_ip_and_port_from_config();
}

/*!
 *
 * @return string
 *
 * Getter for master node's ip
 */
std::string utils::get_master_node_ip() {
    std::string ip = ip_port_vec.at(0);
    return ip;
}

/*!
 *
 * @return int
 *
 * Getter for master node's port.
 */
int utils::get_master_node_port() {
    auto port = (int)stol(ip_port_vec.at(1));
    return port;
}

/*!
 *
 * @return time_t
 *
 * Return current time in unix format.
 */
time_t utils::timeSinceEpoch()
{
    auto now = std::chrono::system_clock::now();
    return std::chrono::system_clock::to_time_t( now );
}

/*!
 *
 * @param argc
 * @param argv
 * @return int
 *
 * Process command line arguments
 */
int utils::processArgs(int argc, char **argv) {
    if ((argc != 4 && argc != 5) || std::string(argv[1]) != "127.0.0.1" ||
        getPort(argv[2]) < 1 || getPort(argv[3]) < 1 || getPort(argv[2]) == getPort(argv[3]) ||
        (argc == 5 && std::string(argv[4]) != "node")) {
        std::cerr << "Usage (disposable loopback devnet only): Prawnstar 127.0.0.1 <p2p-port> <api-port> [node]\n";
        return 1;
    }
    return 0;
}
