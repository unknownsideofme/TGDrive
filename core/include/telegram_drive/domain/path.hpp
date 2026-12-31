#pragma once

#include <string>
#include <string_view>
#include <utility>

#include "telegram_drive/domain/node.hpp"

namespace tgdrive {

[[nodiscard]] Result<std::string> normalizePath(std::string_view raw);
[[nodiscard]] std::pair<std::string_view, std::string_view> splitParentAndName(
    std::string_view normalizedPath
);

}  // namespace tgdrive
