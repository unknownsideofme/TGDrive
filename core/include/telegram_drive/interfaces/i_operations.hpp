#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tgdrive {

inline constexpr const char* kOpTypeUpload = "UPLOAD";
inline constexpr const char* kOpStatusPending = "PENDING";
inline constexpr const char* kOpStatusInProgress = "IN_PROGRESS";
inline constexpr const char* kOpStatusCompleted = "COMPLETED";
inline constexpr const char* kOpStatusFailed = "FAILED";

struct OperationRecord {
    std::string id;
    std::string operationType;
    std::string fileId;
    std::string status;
    std::uint32_t retryCount = 0;
    std::optional<std::string> errorMessage = std::nullopt;
    std::uint64_t createdAtEpochSec = 0;
    std::uint64_t updatedAtEpochSec = 0;
};

struct RecoveryReport {
    std::size_t reEnqueued = 0;
    std::size_t reconciledAlreadyUploaded = 0;
    std::size_t skippedDeleted = 0;
    std::size_t failedMissingLocal = 0;
    std::size_t prunedStaleCacheEntries = 0;
    std::size_t brokenUploadedRefs = 0;
};

class IOperationRepository {
public:
    virtual ~IOperationRepository() = default;

    virtual void insert(const OperationRecord& record) = 0;
    virtual void updateStatus(
        std::string_view id,
        std::string_view status,
        std::uint32_t retryCount,
        std::optional<std::string_view> errorMessage,
        std::uint64_t updatedAtEpochSec
    ) = 0;
    virtual void markFileOperationsStatus(
        std::string_view fileId,
        std::string_view status,
        std::optional<std::string_view> errorMessage,
        std::uint64_t updatedAtEpochSec
    ) = 0;
    [[nodiscard]] virtual std::vector<OperationRecord> listIncomplete() const = 0;
    [[nodiscard]] virtual std::optional<OperationRecord> findLatestForFile(
        std::string_view fileId
    ) const = 0;
};

}  // namespace tgdrive
