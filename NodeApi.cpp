#include "NodeApi.hpp"
#include "utils.hpp"
#include <stdexcept>

/*!
 *
 * @param node
 *
 * Constructor for NodeApi
 */
NodeApi::NodeApi(Node *node) {
    this->node = node;
}

NodeApi::~NodeApi()=default;

/*!
 *
 * @param _port
 *
 * Starts the Node APU on port _port and contains all the routes for the APU.
 */
void NodeApi::start(std::string &_port) {
    int port = utils::getPort(_port.data());
    if (port < 1) throw std::invalid_argument("Invalid API port");

    crow::SimpleApp app;

    CROW_ROUTE(app, "/info")([](){
        return crow::response(200, "Prawnstar Blockchain");
    });

    CROW_ROUTE(app, "/node")([&](){
        nlohmann::json j;
        j["message"] = node->getNodeID();
        std::vector<std::string> ip_port = utils::get_ip_and_port_from_config();
        j["ip"] = ip_port.at(0);
        j["port"] = ip_port.at(1);
        j["master"] = utils::get_master_node_ip();
        return crow::response(200, j.dump());
    });

    CROW_ROUTE(app, "/console")([&](){
        nlohmann::json j;
        j["console"] = Node::getConsoleLog();
        return crow::response(200, j.dump());
    });

    CROW_ROUTE(app, "/blockchain")([&](){
        return node->blockchain->toJson();
    });

    CROW_ROUTE(app, "/ledger")([&](){
        const auto tip = node->blockchain->tip();
        const bool healthy = node->blockchain->storageHealthy();
        nlohmann::json j = {{"chainId", tip.chainId}, {"stateRoot", tip.stateRoot},
            {"height", std::to_string(tip.blockCount)}, {"supply", std::to_string(node->blockchain->supply())},
            {"fee", std::to_string(protocol::developmentFee)}, {"unit", "atomic"}, {"developmentOnly", true},
            {"persistent", node->blockchain->persistent()}, {"storageHealthy", healthy}};
        return crow::response(healthy ? 200 : 503, j.dump());
    });

    CROW_ROUTE(app, "/transaction-pool")([&](){
        std::string returnValue = node->blockchain->poolJson();
        return crow::response(200, returnValue);
    });

    CROW_ROUTE(app, "/tx/<string>")([&](const std::string &txid){
        std::string jsonValue = node->blockchain->getTransaction(txid);
        if (jsonValue.empty()) return crow::response(404, R"({"message":"Transaction not found"})");
        nlohmann::json j = nlohmann::json::parse(jsonValue);
        return crow::response(200, j.dump());
    });

    CROW_ROUTE(app, "/wallet/<string>")([&](const std::string &address){
        const auto account = node->blockchain->account(address);
        nlohmann::json j;
        j["amount"] = std::to_string(account.balance);
        j["nonce"] = std::to_string(account.nonce);
        j["unit"] = "atomic";
        return crow::response(200, j.dump());
    });

    CROW_ROUTE(app, "/nodewallet")([&](){
        const auto account = node->blockchain->account(node->nodeWallet->address);
        nlohmann::json j;
        j["amount"] = std::to_string(account.balance);
        j["nonce"] = std::to_string(account.nonce);
        j["unit"] = "atomic";
        j["address"] = node->nodeWallet->address;
        j["publickey"] = node->nodeWallet->walletPublicKey;
        j["nodestake"] = "0";
        j["stakingEnabled"] = false;
        return crow::response(200, j.dump());
    });

    CROW_ROUTE(app, "/nodetransactions")([&](){
        std::vector<nlohmann::json> txids = node->blockchain->txsByAddress(node->nodeWallet->address);
        std::reverse(txids.begin(), txids.end());
        
        nlohmann::json j;
        j = nlohmann::json::array({txids});
        return crow::response(200, j[0].dump());
    });

    // Never accept unsigned wallet instructions or sign for arbitrary accounts over HTTP.
    CROW_ROUTE(app, "/transact").methods("POST"_method)([]() {
        return crow::response(410, R"({"message":"Wallet signing disabled; signed transaction API is not available in this development release"})");
    });

    app.loglevel(crow::LogLevel::Warning);
    app.bindaddr("127.0.0.1").port(static_cast<std::uint16_t>(port)).concurrency(2).run();
}

