#include "RestoreEngine.h"
#include "Hasher.h"
#include <iostream>

RestoreEngine::RestoreEngine(Catalog& cat, ObjectStore& os)
    : catalog(cat), store(os) {}

bool RestoreEngine::restore(int snapshotId, const fs::path& target) {
    if (fs::exists(target)) {
        if (!fs::is_directory(target) || !fs::is_empty(target)) {
            std::cerr << "Error: refusing to restore into a non-empty target "
                      << "(cleanroom rule): " << target.string() << std::endl;
            return false;
        }
    }

    std::vector<FileRecord> files = catalog.listFiles(snapshotId);
    int restored = 0;
    for (const FileRecord& f : files) {
        fs::path blob = store.blobPath(f.hash);
        if (!fs::exists(blob)) {
            std::cerr << "  [MISSING]  " << f.relPath
                      << " (blob " << f.hash << " not in vault)" << std::endl;
            continue;
        }
        fs::path dest = target / f.relPath;
        fs::create_directories(dest.parent_path());
        std::error_code ec;
        fs::copy_file(blob, dest, ec);
        if (ec) {
            std::cerr << "  [FAILED]   " << f.relPath
                      << " (" << ec.message() << ")" << std::endl;
            continue;
        }
        restored++;
    }

    std::cout << "Restored snapshot " << snapshotId << ": " << restored
              << " of " << files.size() << " files -> "
              << target.string() << std::endl;
    return restored == static_cast<int>(files.size());
}

bool RestoreEngine::verify(int snapshotId) {
    std::vector<FileRecord> files = catalog.listFiles(snapshotId);
    int bad = 0;
    for (const FileRecord& f : files) {
        fs::path blob = store.blobPath(f.hash);
        if (!fs::exists(blob)) {
            std::cerr << "  [MISSING]  " << f.relPath
                      << " (blob " << f.hash << ")" << std::endl;
            bad++;
            continue;
        }
        bool ok = false;
        std::string actual = hashFileHex(blob, ok);
        if (!ok || actual != f.hash) {
            std::cerr << "  [CORRUPT]  " << f.relPath
                      << " (blob " << f.hash << ")" << std::endl;
            bad++;
        }
    }

    if (bad == 0) {
        std::cout << "Snapshot " << snapshotId << ": " << files.size()
                  << " files, all hashes match, restorable" << std::endl;
        return true;
    }
    std::cout << "Snapshot " << snapshotId << ": " << bad << " of "
              << files.size() << " files FAILED verification" << std::endl;
    return false;
}
