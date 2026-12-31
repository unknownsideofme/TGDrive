#pragma once

#include "telegram_drive/interfaces/i_operations.hpp"
#include "telegram_drive/metadata/database.hpp"

namespace tgdrive::metadata {

class SqliteOperationRepository final : public IOperationRepository {
public:
    explicit SqliteOperationRepository(Database& db);

    void insert(const OperationRecord& record) override;
    void updateStatus(
        std::string_view id,
        std::string_view status,
        std::uint32_t retryCount,
        std::optional<std::string_view> errorMessage,
        std::uint64_t updatedAtEpochSec
    ) override;
    void markFileOperationsStatus(
        std::string_view fileId,
        std::string_view status,
        std::optional<std::string_view> errorMessage,
        std::uint64_t updatedAtEpochSec
    ) override;
    [[nodiscard]] std::vector<OperationRecord> listIncomplete() const override;
    [[nodiscard]] std::optional<OperationRecord> findLatestForFile(
        std::string_view fileId
    ) const override;

private:
    Database& db_;
};

}  // namespace tgdrive::metadata
