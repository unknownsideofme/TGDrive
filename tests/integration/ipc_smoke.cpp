#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "telegram_drive/ipc/ipc_storage_backend.hpp"
#include "telegram_drive/ipc/unix_socket_client.hpp"

int main(int argc, char* argv[]) {
    if (argc != 4) {
        std::cerr << "Usage: ipc_smoke <socket_path> <upload_src> <download_dst>\n";
        return 2;
    }

    const std::string socketPath = argv[1];
    const std::string uploadSrc = argv[2];
    const std::string downloadDst = argv[3];

    tgdrive::ipc::UnixSocketClient client(socketPath, std::chrono::seconds(5));
    tgdrive::ipc::IpcStorageBackend backend(client);

    const auto up = backend.upload(tgdrive::UploadRequest{
        .localPath = uploadSrc,
        .filename = "sample.bin",
        .sizeBytes = 0,
    });
    if (!up.hasValue()) {
        std::cerr << "upload failed: " << up.message() << "\n";
        return 1;
    }

    const auto ex = backend.exists(up.value().id);
    if (!ex.hasValue() || !ex.value()) {
        std::cerr << "exists failed\n";
        return 1;
    }

    const auto meta = backend.getMetadata(up.value().id);
    if (!meta.hasValue() || meta.value().sizeBytes != up.value().sizeBytes) {
        std::cerr << "getMetadata failed\n";
        return 1;
    }

    const auto dl = backend.download(tgdrive::DownloadRequest{
        .id = up.value().id,
        .destinationPath = downloadDst,
    });
    if (!dl.hasValue() || dl.value().sizeBytes != up.value().sizeBytes) {
        std::cerr << "download failed: " << dl.message() << "\n";
        return 1;
    }

    const auto missing = backend.getMetadata(tgdrive::RemoteFileId{up.value().id.chatId, "99999"});
    if (missing.hasValue() || missing.error() != tgdrive::StorageError::NotFound) {
        std::cerr << "expected NOT_FOUND for missing message\n";
        return 1;
    }

    std::ifstream inSrc(uploadSrc, std::ios::binary);
    std::ifstream inDst(downloadDst, std::ios::binary);
    std::ostringstream sSrc, sDst;
    sSrc << inSrc.rdbuf();
    sDst << inDst.rdbuf();
    if (sSrc.str() != sDst.str()) {
        std::cerr << "downloaded content mismatch\n";
        return 1;
    }

    std::cout << "PASS: C++ IpcStorageBackend <-> Python IpcServer roundtrip verified\n";
    return 0;
}
