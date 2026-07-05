#pragma once
#include "Catalog.h"
#include "ObjectStore.h"

// Rebuilds and validates snapshots. Borrows the catalog and object store
// by reference: it uses them, it doesn't own them.
class RestoreEngine {
private:
    Catalog&     catalog;
    ObjectStore& store;

public:
    RestoreEngine(Catalog& cat, ObjectStore& os);

    // Rebuild a snapshot, byte-for-byte, into target.
    // Target must not exist yet, or be an empty folder (cleanroom rule).
    bool restore(int snapshotId, const fs::path& target);

    // Re-hash every blob the snapshot needs and compare against the
    // catalog. Proves the snapshot is intact and restorable.
    bool verify(int snapshotId);
};
