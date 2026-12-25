#pragma once
#include "Block.hpp"
#include <filesystem>
#include <vector>

// Development-only durable block log. Single local writer, bounded replay;
// no state cache or snapshot is trusted. The caller validates all blocks.
class BlockJournal {
public:
    explicit BlockJournal(const std::filesystem::path& directory);
    ~BlockJournal();
    BlockJournal(const BlockJournal&) = delete;
    BlockJournal& operator=(const BlockJournal&) = delete;
    std::vector<Block> readAll();
    void append(const Block&);
private:
    int dir_ = -1, lock_ = -1;
    std::uint64_t nextHeight_{};
    std::size_t bytes_{};
    bool loaded_ = false, failed_ = false;
};
