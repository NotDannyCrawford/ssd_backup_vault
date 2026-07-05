#include "Hasher.h"
#include <fstream>
#include <sstream>
#include <iomanip>

uint64_t hashFile(const fs::path& path, bool& ok) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        ok = false;
        return 0;
    }
    ok = true;
    uint64_t hash = kFnvOffsetBasis;
    char byte;
    while (file.get(byte)) {
        hash ^= static_cast<unsigned char>(byte);
        hash *= kFnvPrime;
    }
    return hash;
}

std::string toHex(uint64_t value) {
    std::stringstream ss;
    ss << std::hex << std::setw(kHashHexWidth) << std::setfill('0') << value;
    return ss.str();
}

std::string hashFileHex(const fs::path& path, bool& ok) {
    return toHex(hashFile(path, ok));
}
