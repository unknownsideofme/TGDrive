#include "telegram_drive/domain/path.hpp"

namespace tgdrive {

Result<std::string> normalizePath(std::string_view raw) {
    if (raw.empty() || raw.front() != '/') {
        return Result<std::string>::fail(FsError::InvalidPath);
    }
    if (raw.find('\0') != std::string_view::npos) {
        return Result<std::string>::fail(FsError::InvalidPath);
    }

    std::string normalized;
    normalized.reserve(raw.size());

    std::size_t pos = 0;
    while (pos < raw.size()) {
        while (pos < raw.size() && raw[pos] == '/') {
            ++pos;
        }
        if (pos == raw.size()) {
            break;
        }

        const std::size_t end = raw.find('/', pos);
        const std::string_view segment = raw.substr(pos, end - pos);
        if (segment == "." || segment == ".." || segment.size() > 255) {
            return Result<std::string>::fail(FsError::InvalidPath);
        }

        normalized.push_back('/');
        normalized.append(segment);
        pos = (end == std::string_view::npos) ? raw.size() : end;
    }

    if (normalized.empty()) {
        normalized.push_back('/');
    }
    return Result<std::string>::ok(std::move(normalized));
}

std::pair<std::string_view, std::string_view> splitParentAndName(std::string_view normalizedPath) {
    const std::size_t slash = normalizedPath.rfind('/');
    if (slash == 0) {
        return {"/", normalizedPath.substr(1)};
    }
    return {normalizedPath.substr(0, slash), normalizedPath.substr(slash + 1)};
}

}  // namespace tgdrive
