#pragma once
#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <set>
#include <vector>
#include <nlohmann/json.hpp>

namespace protocol {
using Amount = std::uint64_t;
inline constexpr Amount developmentFee = 1; // atomic units, not mainnet economics
inline constexpr Amount developmentSupply = 1'000'000;
inline constexpr std::size_t maxTransactions = 100;
inline constexpr std::size_t maxPublicKey = 1024;

// Length-prefixed UTF-8/ASCII bytes; all integers encoded as canonical decimal.
inline void field(std::string& out, std::string_view value) {
    out += std::to_string(value.size());
    out += ':';
    out += value;
}
inline void number(std::string& out, std::uint64_t value) {
    field(out, std::to_string(value));
}
inline bool hex(std::string_view s, std::size_t width) {
    if (s.size() != width) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}
inline bool address(std::string_view s) {
    return s.starts_with("pv1") && hex(s.substr(3), 64);
}
inline bool add(Amount a, Amount b, Amount& result) {
    if (b > std::numeric_limits<Amount>::max() - a) return false;
    result = a + b;
    return true;
}
inline std::uint64_t decimal(const nlohmann::json& value) {
    if (!value.is_string()) throw std::invalid_argument("Expected decimal string");
    const auto& s = value.get_ref<const std::string&>();
    if (s.empty() || s.size() > 20 || (s.size() > 1 && s.front() == '0'))
        throw std::invalid_argument("Noncanonical decimal");
    std::uint64_t result{};
    auto parsed = std::from_chars(s.data(), s.data() + s.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != s.data() + s.size())
        throw std::invalid_argument("Invalid uint64 decimal");
    return result;
}
// Reject ambiguous duplicate JSON keys and excessively nested transport
// before a transaction or block can reach the canonical binary/text encoder.
inline nlohmann::json parseJson(std::string_view input) {
    if (input.empty() || input.size() > 1024 * 1024)
        throw std::invalid_argument("Invalid protocol JSON length");
    std::vector<std::set<std::string>> objects;
    using Event = nlohmann::json::parse_event_t;
    auto callback = [&](int depth, Event event, nlohmann::json& parsed) {
        if (depth > 16) throw std::invalid_argument("Excessive protocol JSON nesting");
        if (event == Event::object_start) objects.emplace_back();
        if (event == Event::key &&
            (objects.empty() || !objects.back().insert(parsed.get<std::string>()).second))
            throw std::invalid_argument("Duplicate protocol JSON key");
        if (event == Event::object_end) objects.pop_back();
        return true;
    };
    return nlohmann::json::parse(input.begin(), input.end(), callback);
}
inline std::string string(const nlohmann::json& obj, const char* key, std::size_t max) {
    const auto& s = obj.at(key).get_ref<const std::string&>();
    if (s.size() > max) throw std::invalid_argument("Oversized protocol field");
    return s;
}
} // namespace protocol
