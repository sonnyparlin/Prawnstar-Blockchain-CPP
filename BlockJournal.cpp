#include "BlockJournal.hpp"
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <dirent.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <system_error>
#include <memory>

namespace {
constexpr std::size_t maxBlockBytes = 1024 * 1024;
constexpr std::size_t maxJournalBytes = 64 * 1024 * 1024;
constexpr std::size_t maxBlocks = 1000; // local development cap, not a protocol rule
constexpr const char* pending = ".pending";
constexpr const char* lockName = ".lock";
struct Fd {
    int value;
    explicit Fd(int fd) : value(fd) {}
    ~Fd() { if (value >= 0) close(value); }
    Fd(const Fd&) = delete;
};
[[noreturn]] void ioError(const char* message) {
    throw std::system_error(errno, std::generic_category(), message);
}
void checkPrivate(int fd, bool directory) {
    struct stat st{};
    if (fstat(fd, &st) != 0) ioError("Cannot inspect journal file");
    if ((directory ? !S_ISDIR(st.st_mode) : !S_ISREG(st.st_mode)) ||
        st.st_uid != geteuid() || (st.st_mode & 0077) != 0)
        throw std::runtime_error("Journal requires private owner-only regular files and directory");
}
void syncDir(int dir) {
    if (fsync(dir) != 0) ioError("Cannot sync journal directory");
}
std::string nameFor(std::uint64_t height) {
    auto digits = std::to_string(height);
    return "block-" + std::string(20 - digits.size(), '0') + digits + ".json";
}
std::string readFile(int dir, const std::string& name, std::size_t budget) {
    Fd fd(openat(dir, name.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
    if (fd.value < 0) ioError("Cannot open journal block");
    checkPrivate(fd.value, false);
    struct stat st{};
    if (fstat(fd.value, &st) != 0) ioError("Cannot stat journal block");
    if (st.st_size <= 0 || static_cast<std::uint64_t>(st.st_size) > std::min(maxBlockBytes, budget))
        throw std::runtime_error("Journal block exceeds replay bounds");
    std::string data(static_cast<std::size_t>(st.st_size), '\0');
    std::size_t offset = 0;
    while (offset < data.size()) {
        auto got = read(fd.value, data.data() + offset, data.size() - offset);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) throw std::runtime_error("Truncated journal block");
        offset += static_cast<std::size_t>(got);
    }
    char extra{};
    ssize_t got;
    do { got = read(fd.value, &extra, 1); } while (got < 0 && errno == EINTR);
    if (got != 0) throw std::runtime_error("Journal file changed during read");
    return data;
}
void writeAll(int fd, const std::string& data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
        auto written = write(fd, data.data() + offset, data.size() - offset);
        if (written < 0 && errno == EINTR) continue;
        if (written < 0) ioError("Journal block write failed");
        if (written == 0) throw std::runtime_error("Zero-length journal write");
        offset += static_cast<std::size_t>(written);
    }
}
} // namespace

BlockJournal::BlockJournal(const std::filesystem::path& directory) {
    // The operator creates a private directory. Never implicitly create/reset
    // a path or follow a final symlink. Use directory-relative system calls.
    Fd dir(open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC));
    if (dir.value < 0) ioError("Cannot open development journal directory");
    checkPrivate(dir.value, true);
    Fd lock(openat(dir.value, lockName, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600));
    if (lock.value < 0) ioError("Cannot open journal lock");
    checkPrivate(lock.value, false);
    if (flock(lock.value, LOCK_EX | LOCK_NB) != 0) ioError("Development journal already locked");
    // Crash before publication can leave a private staging file. It is never
    // considered a committed block. A published hard link survives this cleanup.
    struct stat st{};
    if (fstatat(dir.value, pending, &st, AT_SYMLINK_NOFOLLOW) == 0) {
        if (!S_ISREG(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 0077) != 0)
            throw std::runtime_error("Invalid pending journal entry");
        if (unlinkat(dir.value, pending, 0) != 0) ioError("Cannot remove incomplete staging file");
        syncDir(dir.value);
    } else if (errno != ENOENT) ioError("Cannot inspect pending journal entry");
    dir_ = dir.value; dir.value = -1;
    lock_ = lock.value; lock.value = -1;
}
BlockJournal::~BlockJournal() {
    if (lock_ >= 0) close(lock_);
    if (dir_ >= 0) close(dir_);
}
std::vector<Block> BlockJournal::readAll() {
    if (loaded_ || failed_) throw std::logic_error("Journal already loaded or failed");
    Fd copy(openat(dir_, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (copy.value < 0) ioError("Cannot open journal directory stream");
    DIR* raw = fdopendir(copy.value);
    if (!raw) ioError("Cannot enumerate journal");
    copy.value = -1; // closedir owns the descriptor
    std::unique_ptr<DIR, int(*)(DIR*)> stream(raw, closedir);
    std::vector<std::string> names;
    for (;;) {
        errno = 0;
        auto* entry = readdir(stream.get());
        if (!entry) {
            if (errno) ioError("Journal enumeration failed");
            break;
        }
        std::string name(entry->d_name);
        if (name == "." || name == ".." || name == lockName) continue;
        if (name.size() != 31 || !name.starts_with("block-") || !name.ends_with(".json") ||
            !std::all_of(name.begin() + 6, name.begin() + 26, [](char c){return c >= '0' && c <= '9';}))
            throw std::runtime_error("Unexpected file in development journal");
        names.push_back(std::move(name));
        if (names.size() > maxBlocks) throw std::runtime_error("Development journal block cap exceeded");
    }
    std::sort(names.begin(), names.end());
    std::vector<Block> blocks;
    for (const auto& name : names) {
        if (name != nameFor(blocks.size())) throw std::runtime_error("Missing or out-of-order journal block");
        auto data = readFile(dir_, name, maxJournalBytes - bytes_);
        auto block = Block::fromJson(protocol::parseJson(data));
        if (block.blockCount != blocks.size()) throw std::runtime_error("Journal filename/height mismatch");
        bytes_ += data.size();
        blocks.push_back(std::move(block));
    }
    nextHeight_ = blocks.size();
    loaded_ = true;
    return blocks;
}
void BlockJournal::append(const Block& block) {
    if (!loaded_ || failed_) throw std::runtime_error("Journal not ready for writes");
    try {
        auto data = block.toJson();
        if (block.blockCount != nextHeight_ || nextHeight_ >= maxBlocks ||
            data.empty() || data.size() > maxBlockBytes || data.size() > maxJournalBytes - bytes_)
            throw std::runtime_error("Journal write exceeds development bounds or height mismatch");
        Fd temp(openat(dir_, pending, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
        if (temp.value < 0) ioError("Cannot create journal staging file");
        writeAll(temp.value, data);
        if (fsync(temp.value) != 0) ioError("Cannot sync journal block");
        // Publish without overwriting any existing height. The file is complete
        // and synced before its final name becomes visible.
        const auto target = nameFor(nextHeight_);
        if (linkat(dir_, pending, dir_, target.c_str(), 0) != 0) ioError("Cannot publish journal block");
        if (unlinkat(dir_, pending, 0) != 0) ioError("Cannot remove staging link");
        syncDir(dir_);
        bytes_ += data.size();
        ++nextHeight_;
    } catch (...) {
        // A storage failure may leave publication durability uncertain. Freeze
        // the writer for this process; a restart must verify the entire journal.
        failed_ = true;
        throw;
    }
}
