#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "telegram_drive/interfaces/i_filesystem.hpp"

namespace tgdrive {

class ReadOnlyFs final : public IReadOnlyFilesystem {
public:
    ReadOnlyFs();

    void addFile(
        std::string_view path,
        std::string_view content,
        std::uint64_t modifiedAtEpochSec = 0
    );
    void addDirectory(
        std::string_view path,
        std::uint64_t modifiedAtEpochSec = 0
    );

    [[nodiscard]] Result<NodeAttributes> getAttributes(
        std::string_view path
    ) const override;

    [[nodiscard]] Result<std::vector<DirEntry>> readDirectory(
        std::string_view path
    ) const override;

    [[nodiscard]] Result<ByteBuffer> readFile(
        std::string_view path,
        std::uint64_t offset,
        std::size_t length
    ) const override;

private:
    struct Node {
        NodeAttributes attributes;
        ByteBuffer content;
        std::vector<std::string> children;
    };

    void ensureParentChain(std::string_view path, std::uint64_t modifiedAtEpochSec);
    void attachChild(std::string_view parentPath, std::string_view childName);

    std::uint64_t nextInode_ = 1;
    std::unordered_map<std::string, Node> nodes_;
};

}  // namespace tgdrive
