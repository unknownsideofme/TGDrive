#include "telegram_drive/storage/sha256.hpp"

#include <CommonCrypto/CommonDigest.h>

#include <array>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace tgdrive::storage {

Result<std::string> computeFileSha256(const std::string& filePath) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in.is_open()) {
        return Result<std::string>::fail(FsError::NotFound);
    }

    CC_SHA256_CTX ctx{};
    CC_SHA256_Init(&ctx);

    std::array<char, 65536> buffer{};
    while (in.good()) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto count = in.gcount();
        if (count > 0) {
            CC_SHA256_Update(&ctx, buffer.data(), static_cast<CC_LONG>(count));
        }
    }
    if (in.bad()) {
        return Result<std::string>::fail(FsError::IoError);
    }

    std::array<unsigned char, CC_SHA256_DIGEST_LENGTH> digest{};
    CC_SHA256_Final(digest.data(), &ctx);

    std::ostringstream hex;
    hex << std::hex << std::setfill('0');
    for (const unsigned char byte : digest) {
        hex << std::setw(2) << static_cast<unsigned int>(byte);
    }
    return Result<std::string>::ok(hex.str());
}

}  // namespace tgdrive::storage
