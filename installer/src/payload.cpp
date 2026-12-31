#include "payload.h"

#include "failure.h"

#include <bcrypt.h>
#include <compressapi.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>

namespace {

constexpr char kMagic[8] = {'B', 'L', 'D', 'S', 'H', 'D', '0', '1'};
constexpr size_t kHashSize = 32;

std::span<const uint8_t> resource()
{
    const HRSRC found = FindResourceW(nullptr, L"PAYLOAD", MAKEINTRESOURCEW(10)); // RT_RCDATA
    if (!found)
        return {};
    return {static_cast<const uint8_t *>(LockResource(LoadResource(nullptr, found))), SizeofResource(nullptr, found)};
}

[[noreturn]] void damaged() { throw Failure{L"This setup file is damaged. Please get it again."}; }

class Reader {
public:
    explicit Reader(std::span<const uint8_t> data) : left_(data) {}
    std::span<const uint8_t> bytes(size_t count)
    {
        if (count > left_.size())
            damaged();
        const auto part = left_.first(count);
        left_ = left_.subspan(count);
        return part;
    }
    template <typename T> T number()
    {
        T value;
        std::memcpy(&value, bytes(sizeof value).data(), sizeof value);
        return value;
    }

private:
    std::span<const uint8_t> left_;
};

class Decompressor {
public:
    Decompressor()
    {
        if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &handle_))
            fail(L"Windows can't unpack the files.");
    }
    ~Decompressor() { CloseDecompressor(handle_); }
    void unpack(std::span<const uint8_t> packed, std::vector<uint8_t> &out, const uint8_t *sha256)
    {
        SIZE_T size = 0;
        uint8_t hash[kHashSize];
        const bool good = Decompress(handle_, packed.data(), packed.size(), out.data(), out.size(), &size) && size == out.size()
                          && BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, out.data(), ULONG(size), hash, kHashSize) >= 0;
        if (!good || std::memcmp(hash, sha256, kHashSize) != 0)
            damaged();
    }

private:
    DECOMPRESSOR_HANDLE handle_ = nullptr;
};

} // namespace

bool Payload::exists() { return !resource().empty(); }

Payload::Payload()
{
    Reader reader(resource());
    if (std::memcmp(reader.bytes(sizeof kMagic).data(), kMagic, sizeof kMagic) != 0)
        damaged();
    files_.resize(reader.number<uint32_t>());
    blocks_.resize(reader.number<uint32_t>());
    for (File &file : files_) {
        file.size = reader.number<uint64_t>();
        const size_t length = reader.number<uint32_t>();
        const auto name = reader.bytes(length);
        file.path = std::u8string(reinterpret_cast<const char8_t *>(name.data()), length);
        size_ += file.size;
    }
    std::vector<uint32_t> packed;
    for (Block &block : blocks_) {
        packed.push_back(reader.number<uint32_t>());
        block.size = reader.number<uint32_t>();
        block.sha256 = reader.bytes(kHashSize).data();
    }
    for (size_t i = 0; i < blocks_.size(); ++i)
        blocks_[i].packed = reader.bytes(packed[i]);
}

// Every thread unpacks a block, waits for its turn to write it, and then closes the files that are complete: that's
// when a virus scanner looks at them, which takes longer than writing.
class Unpacker {
public:
    Unpacker(const Payload &payload, const std::filesystem::path &folder, const std::function<void(uint64_t)> &progress)
        : payload_(payload), folder_(folder), progress_(progress)
    {
    }
    ~Unpacker()
    {
        if (open_ != INVALID_HANDLE_VALUE)
            CloseHandle(open_);
    }

    void run()
    {
        {
            std::vector<std::jthread> threads;
            const size_t count = std::min<size_t>(payload_.blocks_.size(), std::max(2u, std::thread::hardware_concurrency()));
            for (size_t i = 0; i < count; ++i)
                threads.emplace_back([this] { work(); });
        }
        if (failure_)
            throw *failure_;
        std::vector<HANDLE> none;
        finishFiles(none); // empty ones at the end
        for (HANDLE file : none)
            CloseHandle(file);
        if (file_ != payload_.files_.size())
            damaged();
    }

private:
    void work()
    try {
        Decompressor decompressor;
        std::vector<uint8_t> data;
        for (;;) {
            const size_t index = next_++;
            if (index >= payload_.blocks_.size())
                return;
            const auto &block = payload_.blocks_[index];
            data.resize(block.size);
            decompressor.unpack(block.packed, data, block.sha256);
            std::vector<HANDLE> complete;
            {
                std::unique_lock lock(mutex_);
                turn_.wait(lock, [&] { return failure_ || written_ == index; });
                if (failure_)
                    return;
                write(data, complete);
                ++written_;
            }
            turn_.notify_all();
            for (HANDLE file : complete)
                CloseHandle(file);
        }
    } catch (const Failure &failure) {
        const std::lock_guard lock(mutex_);
        failure_ = failure_ ? failure_ : std::optional(failure);
        turn_.notify_all();
    }

    void write(std::span<const uint8_t> data, std::vector<HANDLE> &complete)
    {
        while (!data.empty()) {
            finishFiles(complete);
            if (file_ == payload_.files_.size())
                damaged();
            const auto part = data.first(size_t(std::min<uint64_t>(data.size(), left_)));
            DWORD done = 0;
            if (!WriteFile(open_, part.data(), DWORD(part.size()), &done, nullptr) || done != part.size())
                fail(L"A file can't be written. Is there enough space?");
            left_ -= part.size();
            data = data.subspan(part.size());
            progress_(total_ += part.size());
        }
        finishFiles(complete);
    }

    // Goes on to the next file that still needs data
    void finishFiles(std::vector<HANDLE> &complete)
    {
        while (left_ == 0) {
            if (open_ != INVALID_HANDLE_VALUE) {
                complete.push_back(open_);
                open_ = INVALID_HANDLE_VALUE;
                ++file_;
            }
            if (file_ == payload_.files_.size())
                return;
            openFile();
        }
    }

    void openFile()
    {
        const auto &file = payload_.files_[file_];
        const std::filesystem::path path = folder_ / file.path;
        std::error_code ignored; // the file then can't be created either
        std::filesystem::create_directories(path.parent_path(), ignored);
        open_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (open_ == INVALID_HANDLE_VALUE)
            fail(L"A file can't be written: " + path.wstring());
        FILE_ALLOCATION_INFO space{};
        space.AllocationSize.QuadPart = LONGLONG(file.size);
        if (!SetFileInformationByHandle(open_, FileAllocationInfo, &space, sizeof space))
            fail(L"There isn't enough space.");
        left_ = file.size;
    }

    const Payload &payload_;
    const std::filesystem::path &folder_;
    const std::function<void(uint64_t)> &progress_;
    std::atomic<size_t> next_ = 0;
    std::mutex mutex_; // guards the rest
    std::condition_variable turn_;
    std::optional<Failure> failure_;
    size_t written_ = 0, file_ = 0; // blocks, files
    HANDLE open_ = INVALID_HANDLE_VALUE;
    uint64_t left_ = 0, total_ = 0; // of the open file; written so far
};

void Payload::unpackTo(const std::filesystem::path &folder, const std::function<void(uint64_t)> &progress) const
{
    Unpacker(*this, folder, progress).run();
}
