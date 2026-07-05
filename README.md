# backup-vault

A command-line backup and recovery tool in C++. It takes **point-in-time snapshots** of any folder, stores them **deduplicated** in a content-addressed vault (an external SSD by default), and can **restore** any snapshot, byte-for-byte, to any location. A `verify` command re-hashes the vault to prove every snapshot is still intact and restorable.

Companion project to [file-integrity-monitor](https://github.com/NotDannyCrawford/file-integrity-monitor): that tool *detects* file changes, this one *protects* against them and *recovers* from them.

## Commands

```bash
vault backup <folder>          # snapshot a folder (recursive, deduplicated)
vault list                     # show all snapshots
vault list <id>                # show the files inside one snapshot
vault restore <id> <target>    # rebuild a snapshot into an empty folder
vault verify [id]              # re-hash one snapshot, or the whole vault
```

Every command accepts `--vault <path>` to override the default vault location.

## Example

```text
$ vault backup ~/Projects/myapp
Snapshot 4 of /Users/danny/Projects/myapp
  138 files scanned, 6 new blobs stored, 132 deduplicated
  2.1 MB written (14.8 MB deduplicated away)

$ vault list
ID  DATE (UTC)           FILES  NEW DATA  SOURCE
1   2026-07-01 13:12:40  131    14.2 MB   /Users/danny/Projects/myapp
4   2026-07-05 15:53:12  138    2.1 MB    /Users/danny/Projects/myapp

$ vault restore 4 ~/myapp-recovered
Restored snapshot 4: 138 of 138 files -> /Users/danny/myapp-recovered

$ vault verify 4
Snapshot 4: 138 files, all hashes match, restorable
```

## How it works

The vault has two halves, a catalog and an object store:

```
vault/
├── catalog.db     SQLite: what snapshots exist, and which files (with
│                  hashes and sizes) each one contains
└── objects/       the data itself: one blob per unique file content,
    ├── 782e1488cd5a68b7      named by its 64-bit FNV-1a hash
    └── 1df65f76c8e33513
```

- **Deduplication falls out of the design.** Blobs are named by a hash of their content (content-addressed storage, the same idea git uses). If two files, or two hundred snapshots, contain identical bytes, they all point at one blob. Backing up an unchanged folder writes zero new data.
- **Snapshots are append-only.** Blobs are write-once and there is no delete command. Old recovery points can't be overwritten, by construction.
- **Restore is a "cleanroom":** it refuses to write into a non-empty target, so a recovery can never clobber live data.
- **Verify proves restorability.** It re-hashes every blob a snapshot needs and compares against the catalog, catching corruption or missing data *before* you need the backup.

## Design

| File | Role |
|---|---|
| `main.cpp` | CLI: argument parsing, command routing, safety checks |
| `Hasher` | FNV-1a content hashing |
| `ObjectStore` | content-addressed, write-once blob storage |
| `Catalog` | SQLite catalog; owns the DB connection RAII-style (constructor opens, destructor closes, non-copyable) |
| `RestoreEngine` | rebuild and verify snapshots |

Other notes:

- **Each backup is one SQLite transaction.** If the process dies mid-backup (crash, power loss, unplugged drive), the partial snapshot rolls back, so the catalog can never list a half-finished backup as a valid recovery point.
- All SQL uses **prepared statements with bound parameters** (no injection, no string-built SQL), and every write is checked, a failed insert (e.g. disk full) aborts loudly instead of silently dropping records.
- The tool checks the vault is reachable before doing anything ("is the SSD connected?"), and refuses to back the vault up into itself.
- Unreadable files are reported and skipped, never silently mis-stored.
- **FNV-1a** keeps the tool dependency-free; a hardened version would use a cryptographic hash (SHA-256) so collisions can't be forged deliberately.
- **Known limitation:** there is a small window between hashing a file and copying it into the vault; a file modified in exactly that window would produce a blob that doesn't match its name. `vault verify` catches this class of problem after the fact; a hardened version would hash while copying.

## Build & run

Requires a C++17 compiler and SQLite (ships with macOS and most Linux distros).

```bash
g++ -std=c++17 *.cpp -o vault -lsqlite3
./vault backup <folder>
```

## Possible next steps

- **Cloud targets via a `StorageBackend` interface.** `ObjectStore` currently writes to one hardcoded destination (a local path). The refactor is to extract an abstract `StorageBackend` (pure virtual `has` / `put` / `get`) with `LocalBackend` as the first implementation and `S3Backend` as the second, so `--vault s3://bucket` picks a subclass and the backup engine never knows the difference. Content-addressed blobs make cloud sync cheap by design: write-once objects, nothing is ever re-uploaded. (In the meantime, `aws s3 sync vault/ s3://bucket` replicates a vault offsite with zero code.)
- Client-side encryption of blobs before they leave the machine
- Compression of blobs at rest
- Single-file restore (`vault restore <id> --file <path>`)
- A `status` command: vault size, blob count, dedup ratio
- Snapshot pruning with retention rules (currently append-only by design)
- SHA-256 in place of FNV-1a

---

Author: Daniel Crawford
