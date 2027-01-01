#pragma once

#include <filesystem>
#include <optional>
#include <string>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#else
#include <atomic>
#include <fcntl.h>
#include <io.h>
#include <random>
#endif

namespace tgdrive::platform {

inline void restrictiveChmod(const std::string& path, unsigned int mode) noexcept {
#ifndef _WIN32
    ::chmod(path.c_str(), static_cast<mode_t>(mode));
#else
    (void)path;
    (void)mode;
#endif
}

// Creates a uniquely named regular file inside dir with owner-only permissions on POSIX.
inline std::optional<std::string> createUniqueTempFile(
    const std::filesystem::path& dir,
    const std::string& prefix = ".tgdrive-tmp-"
) {
#ifndef _WIN32
    std::string tmpl = (dir / (prefix + "XXXXXX")).string();
    const int fd = ::mkstemp(tmpl.data());
    if (fd < 0) {
        return std::nullopt;
    }
    ::fchmod(fd, 0600);
    ::close(fd);
    return tmpl;
#else
    static std::atomic<unsigned long long> counter{0};
    thread_local std::mt19937_64 rng(std::random_device{}());
    for (int attempt = 0; attempt < 32; ++attempt) {
        const std::string name = prefix + std::to_string(rng()) + "-" + std::to_string(++counter);
        const std::string candidate = (dir / name).string();
        int fd = -1;
        if (_sopen_s(&fd, candidate.c_str(), _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE) == 0) {
            _close(fd);
            return candidate;
        }
    }
    return std::nullopt;
#endif
}

}  // namespace tgdrive::platform
