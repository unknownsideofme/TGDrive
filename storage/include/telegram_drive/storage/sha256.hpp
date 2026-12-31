#pragma once

#include <string>

#include "telegram_drive/domain/node.hpp"

namespace tgdrive::storage {

[[nodiscard]] Result<std::string> computeFileSha256(const std::string& filePath);

}  // namespace tgdrive::storage
