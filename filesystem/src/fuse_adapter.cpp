#include "telegram_drive/fuse_adapter.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <unistd.h>

namespace tgdrive {

namespace {

FuseAdapter* activeAdapter() noexcept {
    const struct fuse_context* ctx = fuse_get_context();
    return ctx != nullptr ? static_cast<FuseAdapter*>(ctx->private_data) : nullptr;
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

int cbStatfs(const char* path, struct statvfs* st) {
    auto* adapter = activeAdapter();
    return adapter != nullptr ? adapter->statfs(path, st) : -EIO;
}

}  // namespace

FuseAdapter::FuseAdapter(const IReadOnlyFilesystem& filesystem) : filesystem_(filesystem) {}

int FuseAdapter::toErrno(FsError error) noexcept {
    switch (error) {
        case FsError::NotFound:
            return -ENOENT;
        case FsError::NotADirectory:
            return -ENOTDIR;
        case FsError::IsADirectory:
            return -EISDIR;
        case FsError::InvalidPath:
            return -EINVAL;
        case FsError::PermissionDenied:
            return -EACCES;
    }
    return -EIO;
}

void FuseAdapter::fillStat(const NodeAttributes& attrs, struct stat& st) noexcept {
    std::memset(&st, 0, sizeof(st));
    st.st_ino = static_cast<ino_t>(attrs.inode.value);
    st.st_uid = getuid();
    st.st_gid = getgid();

    const mode_t typeBits = (attrs.type == NodeType::Directory) ? S_IFDIR : S_IFREG;
    st.st_mode = static_cast<mode_t>(typeBits | (attrs.permissions & 0777U));
    st.st_nlink = (attrs.type == NodeType::Directory) ? 2 : 1;
    st.st_size = static_cast<off_t>(attrs.sizeBytes);
    st.st_mtime = static_cast<time_t>(attrs.modifiedAtEpochSec);
    st.st_atime = st.st_mtime;
    st.st_ctime = st.st_mtime;
}

int FuseAdapter::getattr(const char* path, struct stat* st, struct fuse_file_info* /*fi*/) const {
    if (path == nullptr || st == nullptr) {
        return -EINVAL;
    }

    const auto result = filesystem_.getAttributes(path);
    if (!result.hasValue()) {
        return toErrno(result.error());
    }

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
    if (path == nullptr || filler == nullptr) {
        return -EINVAL;
    }

    const auto entries = filesystem_.readDirectory(path);
    if (!entries.hasValue()) {
        return toErrno(entries.error());
    }

    if (filler(buf, ".", nullptr, 0, FUSE_FILL_DIR_DEFAULTS) != 0) {
        return -ENOMEM;
    }
    if (filler(buf, "..", nullptr, 0, FUSE_FILL_DIR_DEFAULTS) != 0) {
        return -ENOMEM;
    }

    for (const DirEntry& entry : entries.value()) {
        struct stat st {};
        fillStat(entry.attributes, st);
        if (filler(buf, entry.name.c_str(), &st, 0, FUSE_FILL_DIR_DEFAULTS) != 0) {
            return -ENOMEM;
        }
    }
    return 0;
}

int FuseAdapter::open(const char* path, struct fuse_file_info* fi) const {
    if (path == nullptr || fi == nullptr) {
        return -EINVAL;
    }

    if ((fi->flags & O_ACCMODE) != O_RDONLY) {
        return -EACCES;
    }

    const auto attrs = filesystem_.getAttributes(path);
    if (!attrs.hasValue()) {
        return toErrno(attrs.error());
    }
    if (attrs.value().type == NodeType::Directory) {
        return -EISDIR;
    }
    return 0;
}

int FuseAdapter::read(
    const char* path,
    char* buf,
    size_t size,
    off_t offset,
    struct fuse_file_info* /*fi*/
) const {
    if (path == nullptr || buf == nullptr || offset < 0) {
        return -EINVAL;
    }

    const auto result = filesystem_.readFile(path, static_cast<std::uint64_t>(offset), size);
    if (!result.hasValue()) {
        return toErrno(result.error());
    }

    const ByteBuffer& data = result.value();
    const std::size_t maxInt = static_cast<std::size_t>(std::numeric_limits<int>::max());
    const std::size_t copyBytes = std::min({data.size(), size, maxInt});
    if (copyBytes > 0) {
        std::memcpy(buf, data.data(), copyBytes);
    }
    return static_cast<int>(copyBytes);
}

int FuseAdapter::statfs(const char* /*path*/, struct statvfs* st) const {
    if (st == nullptr) {
        return -EINVAL;
    }

    std::memset(st, 0, sizeof(*st));
    st->f_bsize = 4096;
    st->f_frsize = 4096;
    st->f_flag = ST_RDONLY;
    st->f_namemax = 255;
    return 0;
}

fuse_operations FuseAdapter::makeOperations() noexcept {
    fuse_operations ops{};
    ops.getattr = cbGetattr;
    ops.readdir = cbReaddir;
    ops.open = cbOpen;
    ops.read = cbRead;
    ops.statfs = cbStatfs;
    return ops;
}

}  // namespace tgdrive
