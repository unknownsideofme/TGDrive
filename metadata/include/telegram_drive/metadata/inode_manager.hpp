#pragma once

#include "telegram_drive/interfaces/i_repositories.hpp"
#include "telegram_drive/metadata/database.hpp"

namespace tgdrive::metadata {

class SqliteInodeManager final : public IInodeAllocator {
public:
    explicit SqliteInodeManager(Database& db);

    [[nodiscard]] InodeId allocate() override;

private:
    Database& db_;
};

}  // namespace tgdrive::metadata
