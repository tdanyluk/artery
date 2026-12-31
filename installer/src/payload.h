#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <vector>

// The app inside the setup file, put there by package.py: all files one after the other, cut into blocks that
// Windows' own LZMS packed one by one. So every core can unpack its own block, and nothing is written twice.
class Payload {
public:
    static bool exists();
    Payload(); // throws Failure if it's damaged

    uint64_t size() const { return size_; }
    // Reports how many bytes are written so far, from several threads
    void unpackTo(const std::filesystem::path &folder, const std::function<void(uint64_t)> &progress) const;

private:
    struct File {
        std::filesystem::path path;
        uint64_t size = 0;
    };
    struct Block {
        std::span<const uint8_t> packed;
        uint32_t size = 0;
        const uint8_t *sha256 = nullptr;
    };
    friend class Unpacker;

    std::vector<File> files_;
    std::vector<Block> blocks_;
    uint64_t size_ = 0;
};
