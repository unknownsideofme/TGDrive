#include "telegram_drive/application/read_only_fs.hpp"

#include <algorithm>
#include <stdexcept>

namespace tgdrive {

namespace {

constexpr std::uint32_t kReadOnlyDirMode = 0555U;
constexpr std::uint32_t kReadOnlyFileMode = 0444U;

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
        if (segment == "." || segment == "..") {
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

std::pair<std::string_view, std::string_view> splitParentAndName(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    if (slash == 0) {
        return {"/", path.substr(1)};
    }
    return {path.substr(0, slash), path.substr(slash + 1)};
}

std::string requireValidPath(std::string_view path) {
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        throw std::invalid_argument("Invalid virtual filesystem path");
    }
    return normalized.value();
}

}  // namespace

ReadOnlyFs::ReadOnlyFs() {
    nodes_.emplace(
        "/",
        Node{
            NodeAttributes{
                .inode = InodeId{nextInode_++},
                .type = NodeType::Directory,
                .sizeBytes = 0,
                .permissions = kReadOnlyDirMode,
                .modifiedAtEpochSec = 0,
            },
            {},
            {},
        }
    );
}

void ReadOnlyFs::attachChild(std::string_view parentPath, std::string_view childName) {
    auto it = nodes_.find(std::string(parentPath));
    if (it == nodes_.end()) {
        return;
    }
    auto& children = it->second.children;
    if (std::find(children.begin(), children.end(), childName) == children.end()) {
        children.emplace_back(childName);
    }
}

void ReadOnlyFs::ensureParentChain(std::string_view path, std::uint64_t modifiedAtEpochSec) {
    if (path == "/") {
        return;
    }
    const auto [parent, name] = splitParentAndName(path);
    if (parent != "/") {
        ensureParentChain(parent, modifiedAtEpochSec);
    }
    if (!nodes_.contains(std::string(path))) {
        nodes_.emplace(
            std::string(path),
            Node{
                NodeAttributes{
                    .inode = InodeId{nextInode_++},
                    .type = NodeType::Directory,
                    .sizeBytes = 0,
                    .permissions = kReadOnlyDirMode,
                    .modifiedAtEpochSec = modifiedAtEpochSec,
                },
                {},
                {},
            }
        );
        attachChild(parent, name);
    }
}

void ReadOnlyFs::addDirectory(std::string_view path, std::uint64_t modifiedAtEpochSec) {
    const std::string normalized = requireValidPath(path);
    ensureParentChain(normalized, modifiedAtEpochSec);
}

void ReadOnlyFs::addFile(
    std::string_view path,
    std::string_view content,
    std::uint64_t modifiedAtEpochSec
) {
    const std::string normalized = requireValidPath(path);
    if (normalized == "/") {
        throw std::invalid_argument("Cannot replace root directory with a file");
    }

    const auto [parent, name] = splitParentAndName(normalized);
    ensureParentChain(parent, modifiedAtEpochSec);

    ByteBuffer bytes(content.begin(), content.end());
    auto existing = nodes_.find(normalized);
    if (existing != nodes_.end()) {
        if (existing->second.attributes.type != NodeType::File) {
            throw std::invalid_argument("Cannot replace existing directory with a file");
        }
        existing->second.content = std::move(bytes);
        existing->second.attributes.sizeBytes = existing->second.content.size();
        existing->second.attributes.modifiedAtEpochSec = modifiedAtEpochSec;
        return;
    }

    const std::uint64_t size = bytes.size();
    nodes_.emplace(
        normalized,
        Node{
            NodeAttributes{
                .inode = InodeId{nextInode_++},
                .type = NodeType::File,
                .sizeBytes = size,
                .permissions = kReadOnlyFileMode,
                .modifiedAtEpochSec = modifiedAtEpochSec,
            },
            std::move(bytes),
            {},
        }
    );
    attachChild(parent, name);
}

Result<NodeAttributes> ReadOnlyFs::getAttributes(std::string_view path) const {
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Result<NodeAttributes>::fail(normalized.error());
    }

    const auto it = nodes_.find(normalized.value());
    if (it == nodes_.end()) {
        return Result<NodeAttributes>::fail(FsError::NotFound);
    }
    return Result<NodeAttributes>::ok(it->second.attributes);
}

Result<std::vector<DirEntry>> ReadOnlyFs::readDirectory(std::string_view path) const {
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Result<std::vector<DirEntry>>::fail(normalized.error());
    }

    const auto it = nodes_.find(normalized.value());
    if (it == nodes_.end()) {
        return Result<std::vector<DirEntry>>::fail(FsError::NotFound);
    }
    if (it->second.attributes.type != NodeType::Directory) {
        return Result<std::vector<DirEntry>>::fail(FsError::NotADirectory);
    }

    std::vector<DirEntry> entries;
    entries.reserve(it->second.children.size());
    const std::string& dirPath = normalized.value();

    for (const std::string& childName : it->second.children) {
        const std::string childPath = (dirPath == "/")
            ? "/" + childName
            : dirPath + "/" + childName;
        const auto childIt = nodes_.find(childPath);
        if (childIt != nodes_.end()) {
            entries.push_back(DirEntry{childName, childIt->second.attributes});
        }
    }
    return Result<std::vector<DirEntry>>::ok(std::move(entries));
}

Result<ByteBuffer> ReadOnlyFs::readFile(
    std::string_view path,
    std::uint64_t offset,
    std::size_t length
) const {
    const auto normalized = normalizePath(path);
    if (!normalized.hasValue()) {
        return Result<ByteBuffer>::fail(normalized.error());
    }

    const auto it = nodes_.find(normalized.value());
    if (it == nodes_.end()) {
        return Result<ByteBuffer>::fail(FsError::NotFound);
    }
    if (it->second.attributes.type != NodeType::File) {
        return Result<ByteBuffer>::fail(FsError::IsADirectory);
    }

    const ByteBuffer& content = it->second.content;
    if (offset >= content.size() || length == 0) {
        return Result<ByteBuffer>::ok({});
    }

    const std::size_t start = static_cast<std::size_t>(offset);
    const std::size_t count = std::min(length, content.size() - start);
    return Result<ByteBuffer>::ok(ByteBuffer(
        content.begin() + static_cast<std::ptrdiff_t>(start),
        content.begin() + static_cast<std::ptrdiff_t>(start + count)
    ));
}

}  // namespace tgdrive
