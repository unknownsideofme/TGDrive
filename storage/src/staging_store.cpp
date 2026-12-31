#include "telegram_drive/storage/staging_store.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "telegram_drive/storage/sha256.hpp"

namespace tgdrive::storage {

namespace {

class ScopedFd {
public:
    explicit ScopedFd(int fd) noexcept : fd_(fd) {}
    ~ScopedFd() {
        if (fd_ >= 0) ::close(fd_);
    }
    ScopedFd(const ScopedFd&) = delete;
    ScopedFd& operator=(const ScopedFd&) = delete;

    [[nodiscard]] int get() const noexcept { return fd_; }
    [[nodiscard]] bool valid() const noexcept { return fd_ >= 0; }

private:
    int fd_;
};

}  // namespace

LocalStagingStore::LocalStagingStore(std::filesystem::path stagingDir)
    : stagingDir_(std::move(stagingDir)) {
    std::filesystem::create_directories(stagingDir_);
    ::chmod(stagingDir_.c_str(), 0700);
}

bool LocalStagingStore::isValidFileId(std::string_view fileId) noexcept {
    if (fileId.empty() || fileId.size() > 128) {
        return false;
    }
    return std::all_of(fileId.begin(), fileId.end(), [](unsigned char ch) {
        return std::isalnum(ch) != 0 || ch == '-' || ch == '_';
    });
}

std::filesystem::path LocalStagingStore::resolvePath(std::string_view fileId) const {
    return stagingDir_ / std::string(fileId);
}

bool LocalStagingStore::exists(std::string_view fileId) const {
    if (!isValidFileId(fileId)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    std::error_code ec;
    return std::filesystem::is_regular_file(resolvePath(fileId), ec);
}

std::string LocalStagingStore::pathFor(std::string_view fileId) const {
    if (!isValidFileId(fileId)) return {};
    return resolvePath(fileId).string();
}

Result<std::size_t> LocalStagingStore::writeAt(
    std::string_view fileId,
    std::uint64_t offset,
    const std::uint8_t* data,
    std::size_t length
) {
    if (!isValidFileId(fileId) || (length > 0 && data == nullptr)) {
        return Result<std::size_t>::fail(FsError::InvalidPath);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const std::filesystem::path path = resolvePath(fileId);
    ScopedFd fd(::open(path.c_str(), O_WRONLY | O_CREAT | O_NOFOLLOW, 0600));
    if (!fd.valid()) {
        return Result<std::size_t>::fail(FsError::IoError);
    }
    ::fchmod(fd.get(), 0600);

    std::size_t total = 0;
    while (total < length) {
        const ssize_t n = ::pwrite(
            fd.get(),
            data + total,
            length - total,
            static_cast<off_t>(offset + total)
        );
        if (n < 0) {
            if (errno == EINTR) continue;
            return Result<std::size_t>::fail(FsError::IoError);
        }
        total += static_cast<std::size_t>(n);
    }
    return Result<std::size_t>::ok(total);
}

Result<ByteBuffer> LocalStagingStore::readAt(
    std::string_view fileId,
    std::uint64_t offset,
    std::size_t length
) const {
    if (!isValidFileId(fileId)) {
        return Result<ByteBuffer>::fail(FsError::InvalidPath);
    }
    if (length == 0) {
        return Result<ByteBuffer>::ok({});
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const std::filesystem::path path = resolvePath(fileId);
    ScopedFd fd(::open(path.c_str(), O_RDONLY | O_NOFOLLOW));
    if (!fd.valid()) {
        return Result<ByteBuffer>::fail(FsError::NotFound);
    }

    struct stat st {};
    if (::fstat(fd.get(), &st) != 0) {
        return Result<ByteBuffer>::fail(FsError::IoError);
    }
    const auto fileLen = static_cast<std::uint64_t>(st.st_size);
    if (offset >= fileLen) {
        return Result<ByteBuffer>::ok({});
    }

    const std::size_t toRead = static_cast<std::size_t>(std::min<std::uint64_t>(length, fileLen - offset));
    ByteBuffer buffer(toRead);
    std::size_t total = 0;
    while (total < toRead) {
        const ssize_t n = ::pread(
            fd.get(),
            buffer.data() + total,
            toRead - total,
            static_cast<off_t>(offset + total)
        );
        if (n < 0) {
            if (errno == EINTR) continue;
            return Result<ByteBuffer>::fail(FsError::IoError);
        }
        if (n == 0) break;
        total += static_cast<std::size_t>(n);
    }
    buffer.resize(total);
    return Result<ByteBuffer>::ok(std::move(buffer));
}

Status LocalStagingStore::truncate(std::string_view fileId, std::uint64_t newSize) {
    if (!isValidFileId(fileId)) {
        return Status::fail(FsError::InvalidPath);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const std::filesystem::path path = resolvePath(fileId);
    ScopedFd fd(::open(path.c_str(), O_WRONLY | O_CREAT | O_NOFOLLOW, 0600));
    if (!fd.valid()) {
        return Status::fail(FsError::IoError);
    }
    ::fchmod(fd.get(), 0600);
    if (::ftruncate(fd.get(), static_cast<off_t>(newSize)) != 0) {
        return Status::fail(FsError::IoError);
    }
    return okStatus();
}

Result<std::uint64_t> LocalStagingStore::fileSize(std::string_view fileId) const {
    if (!isValidFileId(fileId)) {
        return Result<std::uint64_t>::fail(FsError::InvalidPath);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    struct stat st {};
    if (::lstat(resolvePath(fileId).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        return Result<std::uint64_t>::fail(FsError::NotFound);
    }
    return Result<std::uint64_t>::ok(static_cast<std::uint64_t>(st.st_size));
}

Result<std::string> LocalStagingStore::computeSha256(std::string_view fileId) const {
    if (!isValidFileId(fileId)) {
        return Result<std::string>::fail(FsError::InvalidPath);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    return computeFileSha256(resolvePath(fileId).string());
}


Status LocalStagingStore::installFile(
    std::string_view fileId,
    const std::string& sourceTempPath,
    bool overwriteExisting
) {
    if (!isValidFileId(fileId) || sourceTempPath.empty()) {
        return Status::fail(FsError::InvalidPath);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const std::filesystem::path dest = resolvePath(fileId);
    if (!overwriteExisting) {
        std::error_code ec;
        if (std::filesystem::exists(dest, ec)) {
            return okStatus();
        }
    }

    struct stat srcSt {};
    if (::lstat(sourceTempPath.c_str(), &srcSt) != 0 || !S_ISREG(srcSt.st_mode)) {
        return Status::fail(FsError::InvalidPath);
    }
    ::chmod(sourceTempPath.c_str(), 0600);

    std::error_code ec;
    std::filesystem::rename(sourceTempPath, dest, ec);
    if (ec) {
        return Status::fail(FsError::IoError);
    }
    return okStatus();
}

std::size_t LocalStagingStore::cleanupStaleTempFiles() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t removed = 0;
    std::error_code ec;
    if (!std::filesystem::is_directory(stagingDir_, ec)) {
        return 0;
    }
    for (const auto& entry : std::filesystem::directory_iterator(stagingDir_, ec)) {
        if (entry.path().filename().string().rfind(".tgdrive-", 0) == 0) {
            std::error_code rmEc;
            if (std::filesystem::remove(entry.path(), rmEc) && !rmEc) {
                ++removed;
            }
        }
    }
    return removed;
}

void LocalStagingStore::remove(std::string_view fileId) {
    if (!isValidFileId(fileId)) return;
    std::lock_guard<std::mutex> lock(mutex_);
    std::error_code ec;
    std::filesystem::remove(resolvePath(fileId), ec);
}

}  // namespace tgdrive::storage
