#pragma once

#include <cstdint>

#include "telegram_drive/metadata/database.hpp"

namespace tgdrive::metadata {

inline constexpr int kLatestSchemaVersion = 5;
inline constexpr const char* kRootDirectoryId = "root";

void migrateSchema(Database& db, std::uint64_t nowEpochSec);
[[nodiscard]] int currentSchemaVersion(const Database& db);

}  // namespace tgdrive::metadata
