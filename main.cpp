#include <iostream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include "Hasher.h"
#include "ObjectStore.h"
#include "Catalog.h"
#include "RestoreEngine.h"

// Default destination: the external SSD. Override with --vault <path>.
const char* kDefaultVault = "/Volumes/T9/vault";

void printUsage(const std::string& prog) {
    std::cout
        << "Usage: " << prog << " <command> [args] [--vault <path>]\n\n"
        << "Commands:\n"
        << "  backup <folder>          snapshot a folder (recursive, deduplicated)\n"
        << "  list                     show all snapshots\n"
        << "  list <id>                show the files inside one snapshot\n"
        << "  restore <id> <target>    rebuild a snapshot into an empty folder\n"
        << "  verify [id]              re-hash one snapshot, or the whole vault\n\n"
        << "Default vault: " << kDefaultVault << std::endl;
}

// 1234567 -> "1.2 MB"
std::string formatSize(long long bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        unit++;
    }
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(unit == 0 ? 0 : 1)
       << value << " " << units[unit];
    return ss.str();
}

// Is `child` the same as, or inside, `parent`?
bool isSubPath(const fs::path& parent, const fs::path& child) {
    fs::path p = fs::weakly_canonical(parent);
    fs::path c = fs::weakly_canonical(child);
    auto pIt = p.begin();
    for (auto cIt = c.begin(); pIt != p.end(); ++pIt, ++cIt) {
        if (cIt == c.end() || *pIt != *cIt) return false;
    }
    return true;
}

int cmdBackup(const fs::path& vault, const fs::path& source) {
    if (!fs::is_directory(source)) {
        std::cerr << "Error: not a folder: " << source.string() << std::endl;
        return 1;
    }
    if (isSubPath(source, vault) || isSubPath(vault, source)) {
        std::cerr << "Error: source and vault overlap, refusing to back up "
                  << "the vault into itself" << std::endl;
        return 1;
    }

    Catalog catalog(vault);
    ObjectStore store(vault);

    // The whole backup is one transaction: if we die before commit, the
    // partial snapshot rolls back and can never be listed as valid.
    catalog.beginTransaction();
    int snapId = catalog.beginSnapshot(fs::weakly_canonical(source).string());

    int scanned = 0, stored = 0, deduped = 0, skipped = 0;
    long long bytesWritten = 0, bytesDeduped = 0;

    // skip_permission_denied: one unreadable subfolder shouldn't abort
    // the entire backup.
    for (const auto& entry : fs::recursive_directory_iterator(
             source, fs::directory_options::skip_permission_denied)) {
        if (!entry.is_regular_file()) continue;
        scanned++;

        std::string relPath = fs::relative(entry.path(), source).string();
        bool readable = false;
        std::string hash = hashFileHex(entry.path(), readable);
        if (!readable) {
            std::cerr << "  [SKIPPED]  " << relPath << " (can't read)" << std::endl;
            skipped++;
            continue;
        }
        long long size = static_cast<long long>(entry.file_size());

        StoreResult result = store.store(hash, entry.path());
        if (result == StoreResult::Failed) {
            skipped++;
            continue;   // don't catalog a file whose bytes aren't in the vault
        }
        if (result == StoreResult::Stored) {
            stored++;
            bytesWritten += size;
        } else {
            deduped++;
            bytesDeduped += size;
        }
        catalog.addFile(snapId, {relPath, hash, size});
    }
    catalog.setNewBytes(snapId, bytesWritten);
    catalog.commitTransaction();

    std::cout << "Snapshot " << snapId << " of " << source.string() << "\n"
              << "  " << scanned << " files scanned, " << stored
              << " new blobs stored, " << deduped << " deduplicated";
    if (skipped > 0) std::cout << ", " << skipped << " skipped";
    std::cout << "\n  " << formatSize(bytesWritten) << " written ("
              << formatSize(bytesDeduped) << " deduplicated away)" << std::endl;
    return 0;
}

int cmdList(const fs::path& vault) {
    Catalog catalog(vault);
    std::vector<SnapshotInfo> snaps = catalog.listSnapshots();
    if (snaps.empty()) {
        std::cout << "No snapshots yet. Run: vault backup <folder>" << std::endl;
        return 0;
    }
    std::cout << std::left
              << std::setw(4)  << "ID"
              << std::setw(21) << "DATE (UTC)"
              << std::setw(7)  << "FILES"
              << std::setw(10) << "NEW DATA"
              << "SOURCE" << std::endl;
    for (const SnapshotInfo& s : snaps) {
        std::cout << std::left
                  << std::setw(4)  << s.id
                  << std::setw(21) << s.created
                  << std::setw(7)  << s.fileCount
                  << std::setw(10) << formatSize(s.newBytes)
                  << s.source << std::endl;
    }
    return 0;
}

int cmdListFiles(const fs::path& vault, int snapId) {
    Catalog catalog(vault);
    if (!catalog.snapshotExists(snapId)) {
        std::cerr << "Error: no snapshot with id " << snapId << std::endl;
        return 1;
    }
    std::vector<FileRecord> files = catalog.listFiles(snapId);
    std::cout << "Snapshot " << snapId << ": " << files.size()
              << " files" << std::endl;
    for (const FileRecord& f : files) {
        std::cout << "  " << f.hash << "  "
                  << std::setw(9) << std::right << formatSize(f.size)
                  << "  " << f.relPath << std::endl;
    }
    return 0;
}

int cmdRestore(const fs::path& vault, int snapId, const fs::path& target) {
    Catalog catalog(vault);
    if (!catalog.snapshotExists(snapId)) {
        std::cerr << "Error: no snapshot with id " << snapId << std::endl;
        return 1;
    }
    ObjectStore store(vault);
    RestoreEngine engine(catalog, store);
    return engine.restore(snapId, target) ? 0 : 1;
}

int cmdVerify(const fs::path& vault, int snapId) {
    Catalog catalog(vault);
    ObjectStore store(vault);
    RestoreEngine engine(catalog, store);

    if (snapId > 0) {   // verify one snapshot
        if (!catalog.snapshotExists(snapId)) {
            std::cerr << "Error: no snapshot with id " << snapId << std::endl;
            return 1;
        }
        return engine.verify(snapId) ? 0 : 1;
    }

    // no id given: verify every snapshot in the vault
    std::vector<SnapshotInfo> snaps = catalog.listSnapshots();
    if (snaps.empty()) {
        std::cout << "No snapshots to verify." << std::endl;
        return 0;
    }
    bool allGood = true;
    for (const SnapshotInfo& s : snaps) {
        if (!engine.verify(s.id)) allGood = false;
    }
    return allGood ? 0 : 1;
}

int main(int argc, char* argv[]) {
    // Split the arguments into positionals and the optional --vault override.
    fs::path vault = kDefaultVault;
    std::vector<std::string> args;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--vault") {
            if (i + 1 >= argc) {
                std::cerr << "Error: --vault needs a path" << std::endl;
                return 1;
            }
            vault = argv[++i];
        } else {
            args.push_back(arg);
        }
    }

    if (args.empty()) {
        printUsage(argv[0]);
        return 1;
    }
    std::string command = args[0];

    // The vault's parent must already exist (e.g. the SSD is mounted).
    // We create the vault folder itself, but never its parents.
    if (!fs::exists(vault.parent_path())) {
        std::cerr << "Error: vault not reachable at " << vault.string()
                  << " (is the SSD connected?)" << std::endl;
        return 1;
    }
    if (command != "backup" && !fs::exists(vault / "catalog.db")) {
        std::cerr << "Error: no vault at " << vault.string()
                  << " yet. Run: vault backup <folder>" << std::endl;
        return 1;
    }
    fs::create_directories(vault);

    try {
        if (command == "backup" && args.size() == 2) {
            return cmdBackup(vault, args[1]);
        }
        if (command == "list" && args.size() == 1) {
            return cmdList(vault);
        }
        if (command == "list" && args.size() == 2) {
            return cmdListFiles(vault, std::stoi(args[1]));
        }
        if (command == "restore" && args.size() == 3) {
            return cmdRestore(vault, std::stoi(args[1]), args[2]);
        }
        if (command == "verify" && args.size() == 1) {
            return cmdVerify(vault, 0);
        }
        if (command == "verify" && args.size() == 2) {
            return cmdVerify(vault, std::stoi(args[1]));
        }
    } catch (const std::invalid_argument&) {
        std::cerr << "Error: snapshot id must be a number" << std::endl;
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    printUsage(argv[0]);
    return 1;
}
