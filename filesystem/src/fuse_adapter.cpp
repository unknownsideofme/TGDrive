#include "telegram_drive/fuse_adapter.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <sys/xattr.h>
#include <unistd.h>

namespace tgdrive {

namespace {

FuseAdapter* activeAdapter() noexcept {
    const struct fuse_context* ctx = fuse_get_context();
    return ctx != nullptr ? static_cast<FuseAdapter*>(ctx->private_data) : nullptr;
}

void* cbInit(struct fuse_conn_info* /*conn*/, struct fuse_config* cfg) {
    if (cfg != nullptr) {
        cfg->use_ino = 1;
    }
    return activeAdapter();
}

int cbGetattr(const char* path, struct stat* st, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->getattr(path, st, fi) : -EIO;
}

int cbReaddir(
    const char* path,
    void* buf,
    fuse_fill_dir_t filler,
    off_t offset,
    struct fuse_file_info* fi,
    enum fuse_readdir_flags flags
) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->readdir(path, buf, filler, offset, fi, flags) : -EIO;
}

int cbOpen(const char* path, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->open(path, fi) : -EIO;
}

int cbRead(const char* path, char* buf, size_t size, off_t offset, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->read(path, buf, size, offset, fi) : -EIO;
}

int cbWrite(
    const char* path,
    const char* buf,
    size_t size,
    off_t offset,
    struct fuse_file_info* fi
) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->write(path, buf, size, offset, fi) : -EIO;
}

int cbTruncate(const char* path, off_t size, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->truncate(path, size, fi) : -EIO;
}

int cbFlush(const char* path, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->flush(path, fi) : -EIO;
}

int cbRelease(const char* path, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->release(path, fi) : -EIO;
}

int cbFsync(const char* path, int datasync, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->fsync(path, datasync, fi) : -EIO;
}

int cbReadlink(const char* path, char* buf, size_t size) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->readlink(path, buf, size) : -EIO;
}

int cbSymlink(const char* target, const char* linkPath) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->symlink(target, linkPath) : -EIO;
}

int cbAccess(const char* path, int mask) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->access(path, mask) : -EIO;
}

int cbGetxattr(const char* path, const char* name, char* value, size_t size) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->getxattr(path, name, value, size) : -EIO;
}

int cbListxattr(const char* path, char* list, size_t size) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->listxattr(path, list, size) : -EIO;
}

int cbSetxattr(const char* path, const char* name, const char* value, size_t size, int flags) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->setxattr(path, name, value, size, flags) : -EIO;
}

int cbRemovexattr(const char* path, const char* name) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->removexattr(path, name) : -EIO;
}

int cbStatfs(const char* path, struct statvfs* st) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->statfs(path, st) : -EIO;
}

int cbMkdir(const char* path, mode_t mode) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->mkdir(path, mode) : -EIO;
}

int cbCreate(const char* path, mode_t mode, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->create(path, mode, fi) : -EIO;
}

int cbRename(const char* from, const char* to, unsigned int flags) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->rename(from, to, flags) : -EIO;
}

int cbUnlink(const char* path) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->unlink(path) : -EIO;
}

int cbRmdir(const char* path) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->rmdir(path) : -EIO;
}

int cbChmod(const char* path, mode_t mode, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->chmod(path, mode, fi) : -EIO;
}

int cbChown(const char* path, uid_t uid, gid_t gid, struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->chown(path, uid, gid, fi) : -EIO;
}

int cbUtimens(const char* path, const struct timespec tv[2], struct fuse_file_info* fi) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->utimens(path, tv, fi) : -EIO;
}

}  // namespace

FuseAdapter::FuseAdapter(
    const IReadOnlyFilesystem& readFs,
    IMutableMetadataFilesystem* mutableFs,
    IWritableFileContent* writableContent,
    std::string statfsBackingPath
)
    : readFs_(readFs),
      mutableFs_(mutableFs),
      writableContent_(writableContent),
      statfsBackingPath_(std::move(statfsBackingPath)) {}

int FuseAdapter::toErrno(FsError error) noexcept {
    switch (error) {
        case FsError::NotFound:
            return -ENOENT;
        case FsError::NotADirectory:
            return -ENOTDIR;
        case FsError::IsADirectory:
            return -EISDIR;
        case FsError::AlreadyExists:
            return -EEXIST;
        case FsError::DirectoryNotEmpty:
            return -ENOTEMPTY;
        case FsError::InvalidPath:
            return -EINVAL;
        case FsError::PermissionDenied:
            return -EACCES;
        case FsError::IoError:
            return -EIO;
        case FsError::Busy:
            return -EAGAIN;
    }
    return -EIO;
}

void FuseAdapter::fillStat(const NodeAttributes& attrs, struct stat& st) noexcept {
    std::memset(&st, 0, sizeof(st));
    st.st_ino = static_cast<ino_t>(attrs.inode.value);
    st.st_uid = getuid();
    st.st_gid = getgid();

    mode_t typeBits = S_IFREG;
    if (attrs.type == NodeType::Directory) {
        typeBits = S_IFDIR;
    } else if (attrs.type == NodeType::Symlink) {
        typeBits = S_IFLNK;
    }
    st.st_mode = static_cast<mode_t>(typeBits | (attrs.permissions & 0777U));
    st.st_nlink = (attrs.type == NodeType::Directory) ? 2 : 1;
    st.st_size = static_cast<off_t>(attrs.sizeBytes);
    st.st_mtime = static_cast<time_t>(attrs.modifiedAtEpochSec);
    st.st_atime = st.st_mtime;
    st.st_ctime = st.st_mtime;
}

int FuseAdapter::getattr(const char* path, struct stat* st, struct fuse_file_info* /*fi*/) const {
    if (path == nullptr || st == nullptr) return -EINVAL;

    const auto result = readFs_.getAttributes(path);
    if (!result.hasValue()) return toErrno(result.error());

    fillStat(result.value(), *st);
    return 0;
}

int FuseAdapter::readdir(
    const char* path,
    void* buf,
    fuse_fill_dir_t filler,
    off_t /*offset*/,
    struct fuse_file_info* /*fi*/,
    enum fuse_readdir_flags /*flags*/
) const {
    if (path == nullptr || filler == nullptr) return -EINVAL;

    const auto entries = readFs_.readDirectory(path);
    if (!entries.hasValue()) return toErrno(entries.error());

    if (filler(buf, ".", nullptr, 0, FUSE_FILL_DIR_DEFAULTS) != 0) return -ENOMEM;
    if (filler(buf, "..", nullptr, 0, FUSE_FILL_DIR_DEFAULTS) != 0) return -ENOMEM;

    for (const DirEntry& entry : entries.value()) {
        struct stat st {};
        fillStat(entry.attributes, st);
        if (filler(buf, entry.name.c_str(), &st, 0, FUSE_FILL_DIR_DEFAULTS) != 0) return -ENOMEM;
    }
    return 0;
}

int FuseAdapter::open(const char* path, struct fuse_file_info* fi) const {
    if (path == nullptr || fi == nullptr) return -EINVAL;

    if (mutableFs_ == nullptr && (fi->flags & O_ACCMODE) != O_RDONLY) {
        return -EACCES;
    }

    const auto attrs = readFs_.getAttributes(path);
    if (!attrs.hasValue()) return toErrno(attrs.error());
    if (attrs.value().type == NodeType::Directory) return -EISDIR;
    if (attrs.value().type == NodeType::Symlink) return -ELOOP;
    return 0;
}

int FuseAdapter::read(
    const char* path,
    char* buf,
    size_t size,
    off_t offset,
    struct fuse_file_info* /*fi*/
) const {
    if (path == nullptr || buf == nullptr || offset < 0) return -EINVAL;

    const auto result = readFs_.readFile(path, static_cast<std::uint64_t>(offset), size);
    if (!result.hasValue()) return toErrno(result.error());

    const ByteBuffer& data = result.value();
    const std::size_t maxInt = static_cast<std::size_t>(std::numeric_limits<int>::max());
    const std::size_t copyBytes = std::min({data.size(), size, maxInt});
    if (copyBytes > 0) {
        std::memcpy(buf, data.data(), copyBytes);
    }
    return static_cast<int>(copyBytes);
}

int FuseAdapter::write(
    const char* path,
    const char* buf,
    size_t size,
    off_t offset,
    struct fuse_file_info* /*fi*/
) {
    if (writableContent_ == nullptr) return -EROFS;
    if (path == nullptr || (size > 0 && buf == nullptr) || offset < 0) return -EINVAL;

    const auto result = writableContent_->writeFile(
        path,
        static_cast<std::uint64_t>(offset),
        reinterpret_cast<const std::uint8_t*>(buf),
        size
    );
    if (!result.hasValue()) return toErrno(result.error());
    return static_cast<int>(std::min<std::size_t>(
        result.value(),
        static_cast<std::size_t>(std::numeric_limits<int>::max())
    ));
}

int FuseAdapter::truncate(const char* path, off_t size, struct fuse_file_info* /*fi*/) {
    if (writableContent_ == nullptr) return -EROFS;
    if (path == nullptr || size < 0) return -EINVAL;

    const auto status = writableContent_->truncateFile(path, static_cast<std::uint64_t>(size));
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::flush(const char* path, struct fuse_file_info* /*fi*/) {
    if (writableContent_ == nullptr || path == nullptr) return 0;

    const auto status = writableContent_->flushFile(path);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::release(const char* path, struct fuse_file_info* /*fi*/) {
    if (writableContent_ == nullptr || path == nullptr) return 0;

    const auto status = writableContent_->flushFile(path);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::fsync(const char* path, int /*datasync*/, struct fuse_file_info* /*fi*/) {
    if (writableContent_ == nullptr || path == nullptr) return 0;

    const auto status = writableContent_->flushFile(path);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::readlink(const char* path, char* buf, size_t size) {
    if (path == nullptr || buf == nullptr || size == 0) return -EINVAL;

    const auto target = readFs_.readLink(path);
    if (!target.hasValue()) return toErrno(target.error());

    const std::size_t copyLen = std::min(target.value().size(), size - 1);
    if (copyLen > 0) {
        std::memcpy(buf, target.value().data(), copyLen);
    }
    buf[copyLen] = '\0';
    return 0;
}

int FuseAdapter::symlink(const char* target, const char* linkPath) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (target == nullptr || linkPath == nullptr) return -EINVAL;

    const auto status = mutableFs_->createSymlink(target, linkPath);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::statfs(const char* /*path*/, struct statvfs* st) const {
    if (st == nullptr) return -EINVAL;

    std::memset(st, 0, sizeof(*st));
    if (mutableFs_ != nullptr) {
        const char* target = statfsBackingPath_.empty() ? "/" : statfsBackingPath_.c_str();
        struct statvfs host {};
        if (::statvfs(target, &host) == 0) {
            st->f_bsize = host.f_bsize != 0 ? host.f_bsize : 4096;
            st->f_frsize = host.f_frsize != 0 ? host.f_frsize : 4096;
            st->f_blocks = host.f_blocks;
            st->f_bfree = host.f_bfree;
            st->f_bavail = host.f_bavail;
            st->f_files = host.f_files;
            st->f_ffree = host.f_ffree;
            st->f_favail = host.f_favail;
            st->f_flag = 0;
            st->f_namemax = 255;
            return 0;
        }
        // Fallback when backing path cannot be queried
        constexpr unsigned long kBlockSize = 4096;
        constexpr fsblkcnt_t kOneTiBBlocks = (1ULL << 40) / kBlockSize;
        st->f_bsize = kBlockSize;
        st->f_frsize = kBlockSize;
        st->f_blocks = kOneTiBBlocks;
        st->f_bfree = kOneTiBBlocks;
        st->f_bavail = kOneTiBBlocks;
        st->f_files = 1000000;
        st->f_ffree = 1000000;
        st->f_favail = 1000000;
        st->f_flag = 0;
        st->f_namemax = 255;
        return 0;
    }
    st->f_bsize = 4096;
    st->f_frsize = 4096;
    st->f_flag = ST_RDONLY;
    st->f_namemax = 255;
    return 0;
}

int FuseAdapter::mkdir(const char* path, mode_t /*mode*/) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (path == nullptr) return -EINVAL;

    const auto status = mutableFs_->createDirectory(path);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::create(const char* path, mode_t /*mode*/, struct fuse_file_info* /*fi*/) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (path == nullptr) return -EINVAL;

    const auto status = mutableFs_->createFile(path);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::rename(const char* from, const char* to, unsigned int flags) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (from == nullptr || to == nullptr) return -EINVAL;
    if (flags != 0 && flags != static_cast<unsigned int>(RENAME_NOREPLACE)) return -EINVAL;

    const bool replaceExisting = (flags & static_cast<unsigned int>(RENAME_NOREPLACE)) == 0;
    const auto status = mutableFs_->rename(from, to, replaceExisting);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::unlink(const char* path) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (path == nullptr) return -EINVAL;

    const auto status = mutableFs_->removeFile(path);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::rmdir(const char* path) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (path == nullptr) return -EINVAL;

    const auto status = mutableFs_->removeDirectory(path);
    return status.hasValue() ? 0 : toErrno(status.error());
}

int FuseAdapter::access(const char* path, int /*mask*/) const {
    if (path == nullptr) return -EINVAL;
    const auto attrs = readFs_.getAttributes(path);
    return attrs.hasValue() ? 0 : toErrno(attrs.error());
}

int FuseAdapter::getxattr(const char* path, const char* /*name*/, char* /*value*/, size_t /*size*/) const {
    if (path == nullptr) return -EINVAL;
    const auto attrs = readFs_.getAttributes(path);
    if (!attrs.hasValue()) return toErrno(attrs.error());
    return -ENOATTR;
}

int FuseAdapter::listxattr(const char* path, char* /*list*/, size_t /*size*/) const {
    if (path == nullptr) return -EINVAL;
    const auto attrs = readFs_.getAttributes(path);
    return attrs.hasValue() ? 0 : toErrno(attrs.error());
}

int FuseAdapter::setxattr(const char* path, const char* /*name*/, const char* /*value*/, size_t /*size*/, int /*flags*/) const {
    if (path == nullptr) return -EINVAL;
    const auto attrs = readFs_.getAttributes(path);
    if (!attrs.hasValue()) return toErrno(attrs.error());
    return -ENOTSUP;
}

int FuseAdapter::removexattr(const char* path, const char* /*name*/) const {
    if (path == nullptr) return -EINVAL;
    const auto attrs = readFs_.getAttributes(path);
    if (!attrs.hasValue()) return toErrno(attrs.error());
    return -ENOATTR;
}

int FuseAdapter::chmod(const char* path, mode_t mode, struct fuse_file_info* /*fi*/) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (path == nullptr) return -EINVAL;

    const auto status = mutableFs_->setPermissions(path, static_cast<std::uint32_t>(mode) & 0777U);
    return status.hasValue() ? 0 : toErrno(status.error());
}

// shortcut: single-user local mount reports current uid/gid; chown only checks node existence.
int FuseAdapter::chown(
    const char* path,
    uid_t /*uid*/,
    gid_t /*gid*/,
    struct fuse_file_info* /*fi*/
) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (path == nullptr) return -EINVAL;

    const auto attrs = readFs_.getAttributes(path);
    return attrs.hasValue() ? 0 : toErrno(attrs.error());
}

int FuseAdapter::utimens(
    const char* path,
    const struct timespec tv[2],
    struct fuse_file_info* /*fi*/
) {
    if (mutableFs_ == nullptr) return -EROFS;
    if (path == nullptr) return -EINVAL;

    if (tv == nullptr || tv[1].tv_nsec == UTIME_OMIT) {
        const auto attrs = readFs_.getAttributes(path);
        return attrs.hasValue() ? 0 : toErrno(attrs.error());
    }
    const auto mtime = (tv[1].tv_nsec == UTIME_NOW)
        ? static_cast<std::uint64_t>(::time(nullptr))
        : static_cast<std::uint64_t>(std::max<time_t>(0, tv[1].tv_sec));
    const auto status = mutableFs_->setModifiedTime(path, mtime);
    return status.hasValue() ? 0 : toErrno(status.error());
}

fuse_operations FuseAdapter::makeOperations(
    bool enableMetadataMutations,
    bool enableContentWrites
) noexcept {
    fuse_operations ops{};
    ops.init = cbInit;
    ops.getattr = cbGetattr;
    ops.readdir = cbReaddir;
    ops.open = cbOpen;
    ops.read = cbRead;
    ops.readlink = cbReadlink;
    ops.statfs = cbStatfs;
    ops.access = cbAccess;
    ops.getxattr = cbGetxattr;
    ops.listxattr = cbListxattr;
    ops.setxattr = cbSetxattr;
    ops.removexattr = cbRemovexattr;

    if (enableMetadataMutations) {
        ops.mkdir = cbMkdir;
        ops.create = cbCreate;
        ops.symlink = cbSymlink;
        ops.rename = cbRename;
        ops.unlink = cbUnlink;
        ops.rmdir = cbRmdir;
        ops.chmod = cbChmod;
        ops.chown = cbChown;
        ops.utimens = cbUtimens;
    }
    if (enableContentWrites) {
        ops.write = cbWrite;
        ops.truncate = cbTruncate;
        ops.flush = cbFlush;
        ops.release = cbRelease;
        ops.fsync = cbFsync;
    }
    return ops;
}

}  // namespace tgdrive
