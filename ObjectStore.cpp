#include "ObjectStore.h"
#include <iostream>

ObjectStore::ObjectStore(const fs::path& vaultRoot)
    : objectsDir(vaultRoot / "objects") {
    fs::create_directories(objectsDir);
}

bool ObjectStore::has(const std::string& hash) const {
    return fs::exists(objectsDir / hash);
}

StoreResult ObjectStore::store(const std::string& hash, const fs::path& source) {
    fs::path dest = objectsDir / hash;
    if (fs::exists(dest)) {
        return StoreResult::Deduped;   // same content already stored, done
    }
    std::error_code ec;
    fs::copy_file(source, dest, ec);
    if (ec) {
        std::cerr << "  [FAILED]   " << source.filename().string()
                  << " (" << ec.message() << ")" << std::endl;
        return StoreResult::Failed;
    }
    return StoreResult::Stored;
}

fs::path ObjectStore::blobPath(const std::string& hash) const {
    return objectsDir / hash;
}
