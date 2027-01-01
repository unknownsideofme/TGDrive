#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>

#include "telegram_drive/interfaces/i_cache.hpp"
#include "telegram_drive/interfaces/i_filesystem.hpp"
#include "telegram_drive/interfaces/i_operations.hpp"
#include "telegram_drive/interfaces/i_repositories.hpp"
#include "telegram_drive/interfaces/i_storage_services.hpp"

namespace tgdrive {

class VirtualFsService final
    : public IReadOnlyFilesystem,
      public IMutableMetadataFilesystem,
      public IWritableFileContent {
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
        IdGeneratorFn nextId = defaultIdGenerator,
        IStagingStore* staging = nullptr,
        IUploadScheduler* uploads = nullptr,
        IFileDownloader* downloader = nullptr,
        ICacheManager* cache = nullptr,
        IOperationRepository* operations = nullptr
    );

    [[nodiscard]] Result<NodeAttributes> getAttributes(std::string_view path) const override;
    [[nodiscard]] Result<std::vector<DirEntry>> readDirectory(std::string_view path) const override;
    [[nodiscard]] Result<ByteBuffer> readFile(
        std::string_view path,
        std::uint64_t offset,
        std::size_t length
    ) const override;
    [[nodiscard]] Result<std::string> readLink(std::string_view path) const override;

    [[nodiscard]] Status createDirectory(std::string_view path) override;
    [[nodiscard]] Status createFile(std::string_view path) override;
    [[nodiscard]] Status rename(
        std::string_view fromPath,
        std::string_view toPath,
        bool replaceExisting = true
    ) override;
    [[nodiscard]] Status removeFile(std::string_view path) override;
    [[nodiscard]] Status removeDirectory(std::string_view path) override;
    [[nodiscard]] Status setPermissions(std::string_view path, std::uint32_t permissions) override;
    [[nodiscard]] Status setModifiedTime(std::string_view path, std::uint64_t modifiedAtEpochSec) override;
    [[nodiscard]] Status createSymlink(std::string_view target, std::string_view linkPath) override;

    [[nodiscard]] Result<std::size_t> writeFile(
        std::string_view path,
        std::uint64_t offset,
        const std::uint8_t* data,
        std::size_t length
    ) override;
    [[nodiscard]] Status truncateFile(std::string_view path, std::uint64_t newSize) override;
    [[nodiscard]] Status flushFile(std::string_view path) override;

    // Called by upload worker threads; acquires mutex_ independently.
    void recordUploadConfirmed(
        std::string_view fileId,
        std::string_view chatId,
        std::string_view messageId,
        std::string_view sha256,
        std::uint64_t sizeBytes
    );
    void recordUploadFailed(
        std::string_view fileId,
        std::optional<std::string_view> errorMessage = std::nullopt
    );
    [[nodiscard]] bool isFileDeleted(std::string_view fileId) const;
    [[nodiscard]] bool isFileEvictable(std::string_view fileId) const;
    std::size_t feedPendingUploads(std::size_t maxItems = 64);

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
        std::string remoteStatus;
        std::optional<std::string> sha256;
        std::optional<std::string> telegramChatId;
        std::optional<std::string> telegramMessageId;
        std::optional<std::string> symlinkTarget;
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
    IStagingStore* staging_;
    IUploadScheduler* uploads_;
    IFileDownloader* downloader_;
    ICacheManager* cache_;
    IOperationRepository* operations_;
    std::unordered_set<std::string> dirtyFiles_;
    mutable std::mutex mutex_;
};

}  // namespace tgdrive
