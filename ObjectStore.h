#pragma once
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

// What happened when we tried to store a blob.
enum class StoreResult { Stored, Deduped, Failed };

// Content-addressed blob storage: each unique file body is stored exactly
// once under <vault>/objects/, named by its hash. Identical files across
// any number of snapshots share one blob (deduplication). Blobs are
// write-once: nothing here ever modifies or deletes an existing blob.
class ObjectStore {
private:
    fs::path objectsDir;

public:
    explicit ObjectStore(const fs::path& vaultRoot);

    // Is this content already in the store?
    bool has(const std::string& hash) const;

    // Copy source's bytes in as blob <hash>.
    StoreResult store(const std::string& hash, const fs::path& source);

    // Where a given blob lives (used by restore and verify).
    fs::path blobPath(const std::string& hash) const;
};
