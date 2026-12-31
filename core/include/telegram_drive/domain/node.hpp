#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace tgdrive {

enum class NodeType {
    File,
    Directory,
};

enum class FsError {
    NotFound,
    NotADirectory,
    IsADirectory,
    AlreadyExists,
    DirectoryNotEmpty,
    InvalidPath,
    PermissionDenied,
    IoError,
};

template <typename T>
class Result {
public:
    static Result ok(T value) { return Result(std::move(value)); }
    static Result fail(FsError error) { return Result(error); }

    [[nodiscard]] bool hasValue() const noexcept {
        return std::holds_alternative<T>(state_);
    }

    [[nodiscard]] const T& value() const { return std::get<T>(state_); }
    [[nodiscard]] FsError error() const { return std::get<FsError>(state_); }

private:
    explicit Result(T value) : state_(std::move(value)) {}
    explicit Result(FsError error) : state_(error) {}

    std::variant<T, FsError> state_;
};

using Status = Result<std::monostate>;

inline Status okStatus() {
    return Status::ok(std::monostate{});
}

struct InodeId {
    std::uint64_t value;

    auto operator<=>(const InodeId&) const = default;
};

struct NodeAttributes {
    InodeId inode;
    NodeType type;
    std::uint64_t sizeBytes;
    std::uint32_t permissions;
    std::uint64_t modifiedAtEpochSec;
};

struct DirEntry {
    std::string name;
    NodeAttributes attributes;
};

struct DirectoryRecord {
    std::string id;
    InodeId inode;
    std::optional<std::string> parentId;
    std::string name;
    std::uint64_t createdAtEpochSec;
    std::uint64_t modifiedAtEpochSec;
};

struct FileRecord {
    std::string id;
    InodeId inode;
    std::string parentId;
    std::string name;
    std::uint64_t sizeBytes;
    std::string remoteStatus;
    std::uint64_t createdAtEpochSec;
    std::uint64_t modifiedAtEpochSec;
};

using ByteBuffer = std::vector<std::uint8_t>;

}  // namespace tgdrive
