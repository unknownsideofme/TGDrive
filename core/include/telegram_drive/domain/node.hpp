#pragma once

#include <cstdint>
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
    InvalidPath,
    PermissionDenied,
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

using ByteBuffer = std::vector<std::uint8_t>;

}  // namespace tgdrive
