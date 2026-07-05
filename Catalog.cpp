#include "Catalog.h"
#include <iostream>
#include <stdexcept>

Catalog::Catalog(const fs::path& vaultRoot) {
    fs::path dbPath = vaultRoot / "catalog.db";
    if (sqlite3_open(dbPath.string().c_str(), &db) != SQLITE_OK) {
        std::string msg = sqlite3_errmsg(db);
        sqlite3_close(db);
        db = nullptr;
        throw std::runtime_error("can't open catalog: " + msg);
    }
    exec(
        "CREATE TABLE IF NOT EXISTS snapshots ("
        "  id        INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  created   TEXT DEFAULT CURRENT_TIMESTAMP,"
        "  source    TEXT,"
        "  new_bytes INTEGER DEFAULT 0"
        ");");
    exec(
        "CREATE TABLE IF NOT EXISTS snapshot_files ("
        "  snapshot_id INTEGER,"
        "  rel_path    TEXT,"
        "  hash        TEXT,"
        "  size        INTEGER,"
        "  PRIMARY KEY (snapshot_id, rel_path)"
        ");");
}

Catalog::~Catalog() {
    sqlite3_close(db);
}

void Catalog::exec(const char* sql) {
    char* errMsg = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : "unknown error";
        sqlite3_free(errMsg);
        throw std::runtime_error("catalog SQL failed: " + msg);
    }
}

void Catalog::beginTransaction() {
    exec("BEGIN TRANSACTION;");
}

void Catalog::commitTransaction() {
    exec("COMMIT;");
}

int Catalog::beginSnapshot(const std::string& source) {
    const char* sql = "INSERT INTO snapshots (source) VALUES (?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }
    sqlite3_bind_text(stmt, 1, source.c_str(), -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("snapshot insert failed: ")
                                 + sqlite3_errmsg(db));
    }
    return static_cast<int>(sqlite3_last_insert_rowid(db));
}

void Catalog::addFile(int snapshotId, const FileRecord& f) {
    const char* sql =
        "INSERT OR REPLACE INTO snapshot_files (snapshot_id, rel_path, hash, size)"
        " VALUES (?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }
    sqlite3_bind_int  (stmt, 1, snapshotId);
    sqlite3_bind_text (stmt, 2, f.relPath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 3, f.hash.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, f.size);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("file insert failed: ")
                                 + sqlite3_errmsg(db));
    }
}

void Catalog::setNewBytes(int snapshotId, long long bytes) {
    const char* sql = "UPDATE snapshots SET new_bytes = ? WHERE id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }
    sqlite3_bind_int64(stmt, 1, bytes);
    sqlite3_bind_int  (stmt, 2, snapshotId);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("snapshot update failed: ")
                                 + sqlite3_errmsg(db));
    }
}

bool Catalog::snapshotExists(int id) {
    const char* sql = "SELECT id FROM snapshots WHERE id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }
    sqlite3_bind_int(stmt, 1, id);
    bool found = (sqlite3_step(stmt) == SQLITE_ROW);
    sqlite3_finalize(stmt);
    return found;
}

std::vector<SnapshotInfo> Catalog::listSnapshots() {
    const char* sql =
        "SELECT s.id, s.created, s.source, s.new_bytes,"
        "  (SELECT COUNT(*) FROM snapshot_files f WHERE f.snapshot_id = s.id)"
        " FROM snapshots s ORDER BY s.id;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }
    std::vector<SnapshotInfo> result;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        SnapshotInfo s;
        s.id = sqlite3_column_int(stmt, 0);
        const unsigned char* created = sqlite3_column_text(stmt, 1);
        const unsigned char* source  = sqlite3_column_text(stmt, 2);
        s.created   = created ? reinterpret_cast<const char*>(created) : "";
        s.source    = source  ? reinterpret_cast<const char*>(source)  : "";
        s.newBytes  = sqlite3_column_int64(stmt, 3);
        s.fileCount = sqlite3_column_int(stmt, 4);
        result.push_back(s);
    }
    sqlite3_finalize(stmt);
    return result;
}

std::vector<FileRecord> Catalog::listFiles(int snapshotId) {
    const char* sql =
        "SELECT rel_path, hash, size FROM snapshot_files"
        " WHERE snapshot_id = ? ORDER BY rel_path;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }
    sqlite3_bind_int(stmt, 1, snapshotId);
    std::vector<FileRecord> result;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        FileRecord f;
        const unsigned char* rel  = sqlite3_column_text(stmt, 0);
        const unsigned char* hash = sqlite3_column_text(stmt, 1);
        f.relPath = rel  ? reinterpret_cast<const char*>(rel)  : "";
        f.hash    = hash ? reinterpret_cast<const char*>(hash) : "";
        f.size    = sqlite3_column_int64(stmt, 2);
        result.push_back(f);
    }
    sqlite3_finalize(stmt);
    return result;
}
