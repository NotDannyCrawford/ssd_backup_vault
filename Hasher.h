#pragma once
#include <filesystem>
#include <string>
#include <cstdint>

namespace fs = std::filesystem;

// FNV-1a constants, published in the algorithm's spec.
constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime       = 1099511628211ULL;
constexpr int      kHashHexWidth   = 16;   // 64 bits = 16 hex digits

// Compute a 64-bit FNV-1a hash of a file's bytes.
// Sets ok to false (and returns 0) if the file can't be opened.
uint64_t hashFile(const fs::path& path, bool& ok);

// Turn a 64-bit hash into a fixed-width hex string.
std::string toHex(uint64_t value);

// Convenience: hash a file straight to its hex string.
std::string hashFileHex(const fs::path& path, bool& ok);
