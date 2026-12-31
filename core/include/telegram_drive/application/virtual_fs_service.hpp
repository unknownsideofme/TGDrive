#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "telegram_drive/interfaces/i_filesystem.hpp"
#include "telegram_drive/interfaces/i_repositories.hpp"

namespace tgdrive {

class VirtualFsService final : public IReadOnlyFilesystem, public IMutableMetadataFilesystem {
public:
    using ClockFn = std::function<std::uint64_t()>;
    using IdGeneratorFn = std::function<std::string()>;
    using TransactionFn = std::function<void(const std::function<void()>&)>;

    VirtualFsService(
        IDirectoryRepository& directories,
        IFileRepository& files,
        IInodeAllocator& inodes,
        TransactionFn runInTransaction = defaultTransaction,
        ClockFn clock = defaultClock,
        IdGeneratorFn nextId = defaultIdGenerator
    );

    [[nodiscard]] Result<NodeAttributes> getAttributes(std::string_view path) const override;
    [[nodiscard]] Result<std::vector<DirEntry>> readDirectory(std::string_view path) const override;
    [[nodiscard]] Result<ByteBuffer> readFile(
        std::string_view path,
        std::uint64_t offset,
        std::size_t length
    ) const override;

    [[nodiscard]] Status createDirectory(std::string_view path) override;
    [[nodiscard]] Status createFile(std::string_view path) override;
    [[nodiscard]] Status rename(
        std::string_view fromPath,
        std::string_view toPath,
        bool replaceExisting = true
    ) override;
    [[nodiscard]] Status removeFile(std::string_view path) override;
    [[nodiscard]] Status removeDirectory(std::string_view path) override;

private:
    static void defaultTransaction(const std::function<void()>& fn);
    static std::uint64_t defaultClock();
    static std::string defaultIdGenerator();

    struct ResolvedNode {
        NodeType type;
        std::string id;
        std::string parentId;
        std::string name;
        NodeAttributes attributes;
    };

    [[nodiscard]] Result<std::string> resolveDirectoryId(std::string_view normalizedPath) const;
    [[nodiscard]] Result<ResolvedNode> resolveNode(std::string_view normalizedPath) const;
    [[nodiscard]] bool isDescendantOrSelf(
        std::string_view ancestorId,
        std::string_view candidateDirId
    ) const;

    IDirectoryRepository& directories_;
    IFileRepository& files_;
    IInodeAllocator& inodes_;
    TransactionFn runInTransaction_;
    ClockFn clock_;
    IdGeneratorFn nextId_;
    mutable std::mutex mutex_;
};

}  // namespace tgdrive
