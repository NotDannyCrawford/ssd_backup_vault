#pragma once
#include <sqlite3.h>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// One row of `vault list`.
struct SnapshotInfo {
    int         id;
    std::string created;    // UTC timestamp
    std::string source;     // folder that was backed up
    int         fileCount;
    long long   newBytes;   // bytes newly written by this snapshot
};

// One file inside a snapshot.
struct FileRecord {
    std::string relPath;    // path relative to the snapshot's source folder
    std::string hash;
    long long   size;
};

// Owns the SQLite connection to <vault>/catalog.db.
// RAII: the constructor opens the database (creating tables on first run),
// the destructor closes it. The connection is a live resource, so the
// class is non-copyable: there is exactly one owner.
class Catalog {
private:
    sqlite3* db = nullptr;

    void exec(const char* sql);   // run fixed SQL we wrote ourselves

public:
    explicit Catalog(const fs::path& vaultRoot);
    ~Catalog();
    Catalog(const Catalog&) = delete;
    Catalog& operator=(const Catalog&) = delete;

    // Group a whole backup into one atomic unit. If the process dies
    // before commit, SQLite rolls the partial snapshot back on close,
    // so a half-finished backup can never appear as a valid snapshot.
    void beginTransaction();
    void commitTransaction();

    // Create a snapshot row, return its id.
    int beginSnapshot(const std::string& source);

    // Record one file as part of a snapshot.
    void addFile(int snapshotId, const FileRecord& f);

    // Store how many bytes this snapshot newly wrote (for `vault list`).
    void setNewBytes(int snapshotId, long long bytes);

    bool snapshotExists(int id);
    std::vector<SnapshotInfo> listSnapshots();
    std::vector<FileRecord>   listFiles(int snapshotId);
};
