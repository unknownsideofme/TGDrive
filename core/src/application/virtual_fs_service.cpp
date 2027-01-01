#include "telegram_drive/application/virtual_fs_service.hpp"

#include <atomic>
#include <chrono>
#include <iomanip>
#include <random>
#include <sstream>

#include "telegram_drive/domain/path.hpp"

namespace tgdrive {

namespace {

constexpr const char* kRootId = "root";

// shortcut: keep macOS AppleDouble sidecars local and out of cloud upload/cache budget until xattrs land in Milestone 8.
bool isAppleDouble(std::string_view filename) noexcept {
    return filename.rfind("._", 0) == 0;
}

NodeAttributes toAttributes(const DirectoryRecord& dir) {
    return NodeAttributes{
        .inode = dir.inode,
        .type = NodeType::Directory,
        .sizeBytes = 0,
        .permissions = dir.permissions & 0777U,
        .modifiedAtEpochSec = dir.modifiedAtEpochSec,
    };
}

NodeAttributes toAttributes(const FileRecord& file) {
    const bool isLink = file.symlinkTarget.has_value();
    return NodeAttributes{
        .inode = file.inode,
        .type = isLink ? NodeType::Symlink : NodeType::File,
        .sizeBytes = isLink ? file.symlinkTarget->size() : file.sizeBytes,
        .permissions = isLink ? 0777U : (file.permissions & 0777U),
        .modifiedAtEpochSec = file.modifiedAtEpochSec,
    };
}

}  // namespace

VirtualFsService::VirtualFsService(
    IDirectoryRepository& directories,
    IFileRepository& files,
    IInodeAllocator& inodes,
    TransactionFn runInTransaction,
    ClockFn clock,
    IdGeneratorFn nextId,
    IStagingStore* staging,
    IUploadScheduler* uploads,
    IFileDownloader* downloader,
    ICacheManager* cache,
    IOperationRepository* operations
)
    : directories_(directories),
      files_(files),
      inodes_(inodes),
      runInTransaction_(runInTransaction ? std::move(runInTransaction) : defaultTransaction),
      clock_(clock ? std::move(clock) : defaultClock),
      nextId_(nextId ? std::move(nextId) : defaultIdGenerator),
      staging_(staging),
      uploads_(uploads),
      downloader_(downloader),
      cache_(cache),
      operations_(operations) {}

void VirtualFsService::defaultTransaction(const std::function<void()>& fn) {
    fn();
}

std::uint64_t VirtualFsService::defaultClock() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(now).count()
    );
}

std::string VirtualFsService::defaultIdGenerator() {
    static std::atomic<std::uint64_t> counter{0};
    thread_local std::mt19937_64 rng(std::random_device{}());

    std::ostringstream out;
    out << std::hex << std::setfill('0') << std::setw(16) << rng() << '-'
        << std::setw(8) << ++counter;
    return out.str();
}

Result<std::string> VirtualFsService::resolveDirectoryId(std::string_view normalizedPath) const {
    if (normalizedPath == "/") {
        return Result<std::string>::ok(kRootId);
    }

    std::string currentId = kRootId;
    std::size_t pos = 1;
    while (pos < normalizedPath.size()) {
        const std::size_t slash = normalizedPath.find('/', pos);
        const std::string_view segment = normalizedPath.substr(pos, slash - pos);

        const auto childDir = directories_.findChild(currentId, segment);
        if (!childDir.has_value()) {
            if (files_.findChild(currentId, segment).has_value()) {
                return Result<std::string>::fail(FsError::NotADirectory);
            }
            return Result<std::string>::fail(FsError::NotFound);
        }

        currentId = childDir->id;
        pos = (slash == std::string_view::npos) ? normalizedPath.size() : slash + 1;
    }

    return Result<std::string>::ok(std::move(currentId));
}

Result<VirtualFsService::ResolvedNode> VirtualFsService::resolveNode(
    std::string_view normalizedPath
) const {
    if (normalizedPath == "/") {
        const auto root = directories_.findById(kRootId);
        if (!root.has_value()) {
            return Result<ResolvedNode>::fail(FsError::IoError);
        }
        return Result<ResolvedNode>::ok(ResolvedNode{
            .type = NodeType::Directory,
            .id = root->id,
            .parentId = "",
            .name = root->name,
            .attributes = toAttributes(*root),
        });
    }

    const auto [parentPath, name] = splitParentAndName(normalizedPath);
    const auto parentId = resolveDirectoryId(parentPath);
    if (!parentId.hasValue()) {
        return Result<ResolvedNode>::fail(parentId.error());
    }

    if (const auto dir = directories_.findChild(parentId.value(), name)) {
        return Result<ResolvedNode>::ok(ResolvedNode{
            .type = NodeType::Directory,
            .id = dir->id,
            .parentId = parentId.value(),
            .name = dir->name,
            .attributes = toAttributes(*dir),
        });
    }

    if (const auto file = files_.findChild(parentId.value(), name)) {
        const NodeType type = file->symlinkTarget.has_value() ? NodeType::Symlink : NodeType::File;
        return Result<ResolvedNode>::ok(ResolvedNode{
            .type = type,
            .id = file->id,
            .parentId = parentId.value(),
            .name = file->name,
            .attributes = toAttributes(*file),
            .remoteStatus = file->remoteStatus,
            .sha256 = file->sha256,
            .telegramChatId = file->telegramChatId,
            .telegramMessageId = file->telegramMessageId,
            .symlinkTarget = file->symlinkTarget,
        });
    }

    return Result<ResolvedNode>::fail(FsError::NotFound);
}

bool VirtualFsService::isDescendantOrSelf(
    std::string_view ancestorId,
    std::string_view candidateDirId
) const {
    std::unordered_set<std::string> visited;
    std::string current(candidateDirId);
    while (visited.insert(current).second) {
        if (current == ancestorId) {
            return true;
        }
        const auto dir = directories_.findById(current);
        if (!dir.has_value() || !dir->parentId.has_value()) {
            return false;
        }
        current = *dir->parentId;
    }
    return false;
}

Result<NodeAttributes> VirtualFsService::getAttributes(std::string_view path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Result<NodeAttributes>::fail(normalized.error());
    }

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) {
        return Result<NodeAttributes>::fail(node.error());
    }
    return Result<NodeAttributes>::ok(node.value().attributes);
}

Result<std::vector<DirEntry>> VirtualFsService::readDirectory(std::string_view path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Result<std::vector<DirEntry>>::fail(normalized.error());
    }

    const auto dirId = resolveDirectoryId(normalized.value());
    if (!dirId.hasValue()) {
        return Result<std::vector<DirEntry>>::fail(dirId.error());
    }

    const auto childDirs = directories_.listChildren(dirId.value());
    const auto childFiles = files_.listChildren(dirId.value());

    std::vector<DirEntry> entries;
    entries.reserve(childDirs.size() + childFiles.size());
    for (const auto& dir : childDirs) {
        entries.push_back(DirEntry{dir.name, toAttributes(dir)});
    }
    for (const auto& file : childFiles) {
        entries.push_back(DirEntry{file.name, toAttributes(file)});
    }
    return Result<std::vector<DirEntry>>::ok(std::move(entries));
}

Result<ByteBuffer> VirtualFsService::readFile(
    std::string_view path,
    std::uint64_t offset,
    std::size_t length
) const {
    DownloadTask pendingDownload;
    std::string fileId;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto normalized = normalizePath(path);
        if (!normalized.hasValue()) {
            return Result<ByteBuffer>::fail(normalized.error());
        }

        const auto node = resolveNode(normalized.value());
        if (!node.hasValue()) {
            return Result<ByteBuffer>::fail(node.error());
        }
        if (node.value().type == NodeType::Directory) {
            return Result<ByteBuffer>::fail(FsError::IsADirectory);
        }
        if (node.value().type == NodeType::Symlink) {
            return Result<ByteBuffer>::fail(FsError::InvalidPath);
        }

        fileId = node.value().id;
        if (staging_ != nullptr && staging_->exists(fileId)) {
            CachePinGuard pin(cache_, fileId);
            if (cache_ != nullptr) {
                cache_->recordHit(fileId);
            }
            return staging_->readAt(fileId, offset, length);
        }

        const bool hasRemote =
            downloader_ != nullptr &&
            staging_ != nullptr &&
            node.value().remoteStatus == kRemoteStatusUploaded &&
            node.value().telegramChatId.has_value() &&
            node.value().telegramMessageId.has_value();
        if (!hasRemote) {
            return Result<ByteBuffer>::ok({});
        }

        pendingDownload = DownloadTask{
            .fileId = fileId,
            .chatId = *node.value().telegramChatId,
            .messageId = *node.value().telegramMessageId,
            .expectedSizeBytes = node.value().attributes.sizeBytes,
            .expectedSha256 = node.value().sha256,
        };
    }

    if (cache_ != nullptr) {
        cache_->recordMiss();
    }

    // Never hold mutex_ during remote download network I/O.
    const auto dlStatus = downloader_->ensureAvailable(pendingDownload);
    if (!dlStatus.hasValue()) {
        return Result<ByteBuffer>::fail(dlStatus.error());
    }

    CachePinGuard readPin(cache_, fileId);
    if (cache_ != nullptr) {
        cache_->recordEntry(
            fileId,
            pendingDownload.expectedSizeBytes,
            pendingDownload.expectedSha256,
            kCacheStatusCached
        );
        (void)cache_->evictIfNeeded(0);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (!files_.findById(fileId).has_value()) {
        return Result<ByteBuffer>::fail(FsError::NotFound);
    }
    return staging_->readAt(fileId, offset, length);
}

Status VirtualFsService::createDirectory(std::string_view path) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Status::fail(normalized.error());
    }
    if (normalized.value() == "/") {
        return Status::fail(FsError::AlreadyExists);
    }

    const auto [parentPath, name] = splitParentAndName(normalized.value());
    const auto parentId = resolveDirectoryId(parentPath);
    if (!parentId.hasValue()) {
        return Status::fail(parentId.error());
    }

    if (directories_.findChild(parentId.value(), name).has_value() ||
        files_.findChild(parentId.value(), name).has_value()) {
        return Status::fail(FsError::AlreadyExists);
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        directories_.insert(DirectoryRecord{
            .id = nextId_(),
            .inode = inodes_.allocate(),
            .parentId = parentId.value(),
            .name = std::string(name),
            .createdAtEpochSec = now,
            .modifiedAtEpochSec = now,
        });
    });
    return okStatus();
}

Result<std::string> VirtualFsService::readLink(std::string_view path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Result<std::string>::fail(normalized.error());
    }
    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) {
        return Result<std::string>::fail(node.error());
    }
    if (node.value().type != NodeType::Symlink || !node.value().symlinkTarget.has_value()) {
        return Result<std::string>::fail(FsError::InvalidPath);
    }
    return Result<std::string>::ok(*node.value().symlinkTarget);
}

Status VirtualFsService::createSymlink(std::string_view target, std::string_view linkPath) {
    constexpr std::size_t kMaxSymlinkTargetBytes = 1024;
    if (target.empty() || target.size() > kMaxSymlinkTargetBytes || target.find('\0') != std::string_view::npos) {
        return Status::fail(FsError::InvalidPath);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(linkPath);
    if (!normalized.hasValue()) {
        return Status::fail(normalized.error());
    }
    if (normalized.value() == "/") {
        return Status::fail(FsError::AlreadyExists);
    }

    const auto [parentPath, name] = splitParentAndName(normalized.value());
    const auto parentId = resolveDirectoryId(parentPath);
    if (!parentId.hasValue()) {
        return Status::fail(parentId.error());
    }
    if (directories_.findChild(parentId.value(), name).has_value() ||
        files_.findChild(parentId.value(), name).has_value()) {
        return Status::fail(FsError::AlreadyExists);
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        files_.insert(FileRecord{
            .id = nextId_(),
            .inode = inodes_.allocate(),
            .parentId = parentId.value(),
            .name = std::string(name),
            .sizeBytes = target.size(),
            .remoteStatus = kRemoteStatusLocalSymlink,
            .createdAtEpochSec = now,
            .modifiedAtEpochSec = now,
            .permissions = 0777U,
            .symlinkTarget = std::string(target),
        });
    });
    return okStatus();
}

Status VirtualFsService::createFile(std::string_view path) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Status::fail(normalized.error());
    }
    if (normalized.value() == "/") {
        return Status::fail(FsError::AlreadyExists);
    }

    const auto [parentPath, name] = splitParentAndName(normalized.value());
    const auto parentId = resolveDirectoryId(parentPath);
    if (!parentId.hasValue()) {
        return Status::fail(parentId.error());
    }

    if (directories_.findChild(parentId.value(), name).has_value() ||
        files_.findChild(parentId.value(), name).has_value()) {
        return Status::fail(FsError::AlreadyExists);
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        files_.insert(FileRecord{
            .id = nextId_(),
            .inode = inodes_.allocate(),
            .parentId = parentId.value(),
            .name = std::string(name),
            .sizeBytes = 0,
            .remoteStatus = kRemoteStatusLocalOnly,
            .createdAtEpochSec = now,
            .modifiedAtEpochSec = now,
        });
    });
    return okStatus();
}

Status VirtualFsService::rename(
    std::string_view fromPath,
    std::string_view toPath,
    bool replaceExisting
) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normFrom = normalizePath(fromPath);
    const auto normTo = normalizePath(toPath);
    if (!normFrom.hasValue()) return Status::fail(normFrom.error());
    if (!normTo.hasValue()) return Status::fail(normTo.error());
    if (normFrom.value() == "/" || normTo.value() == "/") {
        return Status::fail(FsError::PermissionDenied);
    }
    if (normFrom.value() == normTo.value()) {
        return okStatus();
    }

    const auto source = resolveNode(normFrom.value());
    if (!source.hasValue()) {
        return Status::fail(source.error());
    }

    const auto [destParentPath, destName] = splitParentAndName(normTo.value());
    const auto destParentId = resolveDirectoryId(destParentPath);
    if (!destParentId.hasValue()) {
        return Status::fail(destParentId.error());
    }

    if (source.value().type == NodeType::Directory &&
        isDescendantOrSelf(source.value().id, destParentId.value())) {
        return Status::fail(FsError::InvalidPath);
    }

    const auto existingDir = directories_.findChild(destParentId.value(), destName);
    const auto existingFile = files_.findChild(destParentId.value(), destName);

    if (!replaceExisting && (existingDir.has_value() || existingFile.has_value())) {
        return Status::fail(FsError::AlreadyExists);
    }

    if (source.value().type != NodeType::Directory && existingDir.has_value()) {
        return Status::fail(FsError::IsADirectory);
    }
    if (source.value().type == NodeType::Directory && existingFile.has_value()) {
        return Status::fail(FsError::NotADirectory);
    }
    if (source.value().type == NodeType::Directory && existingDir.has_value()) {
        if (!directories_.listChildren(existingDir->id).empty() ||
            !files_.listChildren(existingDir->id).empty()) {
            return Status::fail(FsError::DirectoryNotEmpty);
        }
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        if (existingDir.has_value()) {
            directories_.softDelete(existingDir->id, now);
        }
        if (existingFile.has_value()) {
            files_.softDelete(existingFile->id, now);
        }
        if (source.value().type == NodeType::Directory) {
            directories_.move(source.value().id, destParentId.value(), destName, now);
        } else {
            files_.move(source.value().id, destParentId.value(), destName, now);
        }
    });
    if (existingFile.has_value()) {
        dirtyFiles_.erase(existingFile->id);
        if (cache_ != nullptr) {
            cache_->removeEntry(existingFile->id);
        }
        if (staging_ != nullptr) {
            staging_->remove(existingFile->id);
        }
    }
    return okStatus();
}

Status VirtualFsService::removeFile(std::string_view path) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Status::fail(normalized.error());
    }

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) {
        return Status::fail(node.error());
    }
    if (node.value().type == NodeType::Directory) {
        return Status::fail(FsError::IsADirectory);
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] { files_.softDelete(node.value().id, now); });
    dirtyFiles_.erase(node.value().id);
    if (cache_ != nullptr) {
        cache_->removeEntry(node.value().id);
    }
    if (staging_ != nullptr) {
        staging_->remove(node.value().id);
    }
    return okStatus();
}

Status VirtualFsService::removeDirectory(std::string_view path) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Status::fail(normalized.error());
    }
    if (normalized.value() == "/") {
        return Status::fail(FsError::PermissionDenied);
    }

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) {
        return Status::fail(node.error());
    }
    if (node.value().type != NodeType::Directory) {
        return Status::fail(FsError::NotADirectory);
    }
    if (!directories_.listChildren(node.value().id).empty() ||
        !files_.listChildren(node.value().id).empty()) {
        return Status::fail(FsError::DirectoryNotEmpty);
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] { directories_.softDelete(node.value().id, now); });
    return okStatus();
}

Status VirtualFsService::setPermissions(std::string_view path, std::uint32_t permissions) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) return Status::fail(normalized.error());

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) return Status::fail(node.error());

    if (node.value().type == NodeType::Symlink) {
        return okStatus();
    }
    const std::uint32_t safeMode = permissions & 0777U;
    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        if (node.value().type == NodeType::Directory) {
            directories_.updatePermissions(node.value().id, safeMode, now);
        } else {
            files_.updatePermissions(node.value().id, safeMode, now);
        }
    });
    return okStatus();
}

Status VirtualFsService::setModifiedTime(std::string_view path, std::uint64_t modifiedAtEpochSec) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) return Status::fail(normalized.error());

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) return Status::fail(node.error());

    runInTransaction_([&] {
        if (node.value().type == NodeType::Directory) {
            directories_.updateModifiedTime(node.value().id, modifiedAtEpochSec);
        } else {
            files_.updateModifiedTime(node.value().id, modifiedAtEpochSec);
        }
    });
    return okStatus();
}

Result<std::size_t> VirtualFsService::writeFile(
    std::string_view path,
    std::uint64_t offset,
    const std::uint8_t* data,
    std::size_t length
) {
    if (staging_ == nullptr) {
        return Result<std::size_t>::fail(FsError::IoError);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Result<std::size_t>::fail(normalized.error());
    }

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) {
        return Result<std::size_t>::fail(node.error());
    }
    if (node.value().type == NodeType::Directory) {
        return Result<std::size_t>::fail(FsError::IsADirectory);
    }
    if (node.value().type == NodeType::Symlink) {
        return Result<std::size_t>::fail(FsError::InvalidPath);
    }

    CachePinGuard pin(cache_, node.value().id);
    const auto written = staging_->writeAt(node.value().id, offset, data, length);
    if (!written.hasValue()) {
        return written;
    }

    const auto size = staging_->fileSize(node.value().id);
    if (!size.hasValue()) {
        return Result<std::size_t>::fail(size.error());
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        files_.updateLocalContent(
            node.value().id,
            size.value(),
            std::nullopt,
            kRemoteStatusLocalOnly,
            now
        );
    });
    if (cache_ != nullptr && !isAppleDouble(node.value().name)) {
        cache_->recordEntry(node.value().id, size.value(), std::nullopt, kCacheStatusDownloading);
    }
    dirtyFiles_.insert(node.value().id);
    return written;
}

Status VirtualFsService::truncateFile(std::string_view path, std::uint64_t newSize) {
    if (staging_ == nullptr) {
        return Status::fail(FsError::IoError);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Status::fail(normalized.error());
    }

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) {
        return Status::fail(node.error());
    }
    if (node.value().type == NodeType::Directory) {
        return Status::fail(FsError::IsADirectory);
    }
    if (node.value().type == NodeType::Symlink) {
        return Status::fail(FsError::InvalidPath);
    }

    CachePinGuard pin(cache_, node.value().id);
    const auto truncStatus = staging_->truncate(node.value().id, newSize);
    if (!truncStatus.hasValue()) {
        return truncStatus;
    }

    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        files_.updateLocalContent(
            node.value().id,
            newSize,
            std::nullopt,
            kRemoteStatusLocalOnly,
            now
        );
    });
    if (cache_ != nullptr && !isAppleDouble(node.value().name)) {
        cache_->recordEntry(node.value().id, newSize, std::nullopt, kCacheStatusDownloading);
    }
    dirtyFiles_.insert(node.value().id);
    return okStatus();
}

Status VirtualFsService::flushFile(std::string_view path) {
    if (staging_ == nullptr || uploads_ == nullptr) {
        return okStatus();
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Status::fail(normalized.error());
    }

    const auto node = resolveNode(normalized.value());
    if (!node.hasValue()) {
        return Status::fail(node.error());
    }
    if (node.value().type == NodeType::Directory) {
        return Status::fail(FsError::IsADirectory);
    }
    if (node.value().type == NodeType::Symlink) {
        return okStatus();
    }
    if (!dirtyFiles_.contains(node.value().id) || !staging_->exists(node.value().id)) {
        return okStatus();
    }
    if (isAppleDouble(node.value().name)) {
        dirtyFiles_.erase(node.value().id);
        return okStatus();
    }

    const auto size = staging_->fileSize(node.value().id);
    if (!size.hasValue()) {
        return Status::fail(size.error());
    }
    const auto sha = staging_->computeSha256(node.value().id);
    if (!sha.hasValue()) {
        return Status::fail(sha.error());
    }

    UploadTask task{
        .fileId = node.value().id,
        .localPath = staging_->pathFor(node.value().id),
        .filename = node.value().name,
        .sizeBytes = size.value(),
        .sha256 = sha.value(),
    };

    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        files_.updateLocalContent(
            node.value().id,
            size.value(),
            sha.value(),
            kRemoteStatusQueued,
            now
        );
        if (operations_ != nullptr) {
            operations_->insert(OperationRecord{
                .id = nextId_(),
                .operationType = kOpTypeUpload,
                .fileId = node.value().id,
                .status = kOpStatusPending,
                .retryCount = 0,
                .errorMessage = std::nullopt,
                .createdAtEpochSec = now,
                .updatedAtEpochSec = now,
            });
        }
    });
    dirtyFiles_.erase(node.value().id);

    // If the bounded in-memory queue is full, the DB row stays QUEUED for feedPendingUploads().
    (void)uploads_->enqueue(std::move(task));
    return okStatus();
}

void VirtualFsService::recordUploadConfirmed(
    std::string_view fileId,
    std::string_view chatId,
    std::string_view messageId,
    std::string_view sha256,
    std::uint64_t sizeBytes
) {
    bool updated = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!files_.findById(fileId).has_value()) {
            return;
        }
        const std::uint64_t now = clock_();
        runInTransaction_([&] {
            files_.markUploaded(fileId, chatId, messageId, sha256, sizeBytes, now);
            if (operations_ != nullptr) {
                operations_->markFileOperationsStatus(fileId, kOpStatusCompleted, std::nullopt, now);
            }
        });
        updated = true;
    }
    if (updated && cache_ != nullptr) {
        cache_->recordEntry(fileId, sizeBytes, sha256, kCacheStatusCached);
        (void)cache_->evictIfNeeded(0);
    }
}

void VirtualFsService::recordUploadFailed(
    std::string_view fileId,
    std::optional<std::string_view> errorMessage
) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!files_.findById(fileId).has_value()) {
        return;
    }
    const std::uint64_t now = clock_();
    runInTransaction_([&] {
        files_.updateRemoteStatus(fileId, kRemoteStatusFailed, now);
        if (operations_ != nullptr) {
            operations_->markFileOperationsStatus(fileId, kOpStatusFailed, errorMessage, now);
        }
    });
}

bool VirtualFsService::isFileDeleted(std::string_view fileId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !files_.findById(fileId).has_value();
}

bool VirtualFsService::isFileEvictable(std::string_view fileId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (dirtyFiles_.contains(std::string(fileId))) {
        return false;
    }
    const auto file = files_.findById(fileId);
    return file.has_value() && file->remoteStatus == kRemoteStatusUploaded;
}


std::size_t VirtualFsService::feedPendingUploads(std::size_t maxItems) {
    if (operations_ == nullptr || staging_ == nullptr || uploads_ == nullptr || maxItems == 0) {
        return 0;
    }

    std::vector<UploadTask> candidates;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::unordered_set<std::string> seen;
        for (const OperationRecord& op : operations_->listIncomplete()) {
            if (candidates.size() >= maxItems) break;
            if (op.operationType != kOpTypeUpload) continue;
            if (!seen.insert(op.fileId).second) continue;
            if (uploads_->isActive(op.fileId)) continue;

            const auto file = files_.findById(op.fileId);
            if (!file.has_value() || file->remoteStatus != kRemoteStatusQueued) continue;
            if (!staging_->exists(op.fileId)) continue;

            const auto size = file->sizeBytes > 0
                ? Result<std::uint64_t>::ok(file->sizeBytes)
                : staging_->fileSize(op.fileId);
            std::optional<std::string> sha = file->sha256;
            if (!sha.has_value()) {
                const auto computed = staging_->computeSha256(op.fileId);
                if (!computed.hasValue()) continue;
                sha = computed.value();
            }
            if (!size.hasValue()) continue;

            candidates.push_back(UploadTask{
                .fileId = op.fileId,
                .localPath = staging_->pathFor(op.fileId),
                .filename = file->name,
                .sizeBytes = size.value(),
                .sha256 = *sha,
            });
        }
    }

    std::size_t enqueued = 0;
    for (UploadTask& task : candidates) {
        if (!uploads_->enqueue(std::move(task))) {
            break;
        }
        ++enqueued;
    }
    return enqueued;
}

}  // namespace tgdrive
