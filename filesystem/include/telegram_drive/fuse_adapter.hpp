#pragma once

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wgnu-anonymous-struct"
#pragma clang diagnostic ignored "-Wnested-anon-types"
#endif
#include <fuse3/fuse.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <sys/stat.h>

#include <cstddef>
#include <string>

#include "telegram_drive/interfaces/i_filesystem.hpp"

namespace tgdrive {

class FuseAdapter {
public:
    explicit FuseAdapter(
        const IReadOnlyFilesystem& readFs,
        IMutableMetadataFilesystem* mutableFs = nullptr,
        IWritableFileContent* writableContent = nullptr,
        std::string statfsBackingPath = {}
    );

    [[nodiscard]] static int toErrno(FsError error) noexcept;
    static void fillStat(const NodeAttributes& attrs, struct stat& st) noexcept;

    [[nodiscard]] int getattr(const char* path, struct stat* st, struct fuse_file_info* fi) const;
    [[nodiscard]] int readdir(
        const char* path,
        void* buf,
        fuse_fill_dir_t filler,
        off_t offset,
        struct fuse_file_info* fi,
        enum fuse_readdir_flags flags
    ) const;
    [[nodiscard]] int open(const char* path, struct fuse_file_info* fi) const;
    [[nodiscard]] int read(
        const char* path,
        char* buf,
        size_t size,
        off_t offset,
        struct fuse_file_info* fi
    ) const;
    [[nodiscard]] int write(
        const char* path,
        const char* buf,
        size_t size,
        off_t offset,
        struct fuse_file_info* fi
    );
    [[nodiscard]] int truncate(const char* path, off_t size, struct fuse_file_info* fi);
    [[nodiscard]] int flush(const char* path, struct fuse_file_info* fi);
    [[nodiscard]] int release(const char* path, struct fuse_file_info* fi);
    [[nodiscard]] int fsync(const char* path, int datasync, struct fuse_file_info* fi);
    [[nodiscard]] int readlink(const char* path, char* buf, size_t size);
    [[nodiscard]] int symlink(const char* target, const char* linkPath);
    [[nodiscard]] int statfs(const char* path, struct statvfs* st) const;
    [[nodiscard]] int access(const char* path, int mask) const;
    [[nodiscard]] int getxattr(const char* path, const char* name, char* value, size_t size) const;
    [[nodiscard]] int listxattr(const char* path, char* list, size_t size) const;
    [[nodiscard]] int setxattr(const char* path, const char* name, const char* value, size_t size, int flags) const;
    [[nodiscard]] int removexattr(const char* path, const char* name) const;

    [[nodiscard]] int mkdir(const char* path, mode_t mode);
    [[nodiscard]] int create(const char* path, mode_t mode, struct fuse_file_info* fi);
    [[nodiscard]] int rename(const char* from, const char* to, unsigned int flags);
    [[nodiscard]] int unlink(const char* path);
    [[nodiscard]] int rmdir(const char* path);
    [[nodiscard]] int chmod(const char* path, mode_t mode, struct fuse_file_info* fi);
    [[nodiscard]] int chown(
        const char* path,
        uid_t uid,
        gid_t gid,
        struct fuse_file_info* fi
    );
    [[nodiscard]] int utimens(
        const char* path,
        const struct timespec tv[2],
        struct fuse_file_info* fi
    );

    [[nodiscard]] static fuse_operations makeOperations(
        bool enableMetadataMutations = false,
        bool enableContentWrites = false
    ) noexcept;

private:
    const IReadOnlyFilesystem& readFs_;
    IMutableMetadataFilesystem* mutableFs_;
    IWritableFileContent* writableContent_;
    std::string statfsBackingPath_;
};

}  // namespace tgdrive
