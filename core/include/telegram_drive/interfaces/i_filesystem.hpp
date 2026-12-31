#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "telegram_drive/domain/node.hpp"

namespace tgdrive {

class IReadOnlyFilesystem {
public:
    virtual ~IReadOnlyFilesystem() = default;

    [[nodiscard]] virtual Result<NodeAttributes> getAttributes(
        std::string_view path
    ) const = 0;

    [[nodiscard]] virtual Result<std::vector<DirEntry>> readDirectory(
        std::string_view path
    ) const = 0;

    [[nodiscard]] virtual Result<ByteBuffer> readFile(
        std::string_view path,
        std::uint64_t offset,
        std::size_t length
    ) const = 0;
};

}  // namespace tgdrive
