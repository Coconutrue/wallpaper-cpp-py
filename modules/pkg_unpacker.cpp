#include "pkg_unpacker.h"
#include <fstream>
#include <vector>
#include <string>
#include <cstdint>

using namespace std;
namespace fs = std::filesystem;




struct PkgEntry {
    string filename;
    uint32_t offset;
    uint32_t size;
};






static string ReadPrefixedString(ifstream& file) {
    uint32_t length = 0;
    file.read(reinterpret_cast<char*>(&length), sizeof(length));
    if (!file || length == 0 || length > 1024) return "";

    string str(length, '\0');
    file.read(&str[0], length);
    return str;
}






bool UnpackPkgArchive(const fs::path& pkgPath, const fs::path& outputDir) {
    ifstream file(pkgPath, ios::binary);
    if (!file.is_open()) return false;

    string magic = ReadPrefixedString(file);
    if (magic.rfind("PKGV", 0) != 0) {
        return false;
    }

    uint32_t fileCount = 0;
    file.read(reinterpret_cast<char*>(&fileCount), sizeof(fileCount));
    if (!file || fileCount == 0 || fileCount > 100000) return false;

    vector<PkgEntry> entries;
    entries.reserve(fileCount);

    for (uint32_t i = 0; i < fileCount; ++i) {
        PkgEntry entry;
        entry.filename = ReadPrefixedString(file);
        file.read(reinterpret_cast<char*>(&entry.offset), sizeof(entry.offset));
        file.read(reinterpret_cast<char*>(&entry.size), sizeof(entry.size));
        entries.push_back(entry);
    }

    streampos dataStartPos = file.tellg();
    fs::create_directories(outputDir);

    for (const auto& entry : entries) {
        fs::path outFilePath = outputDir / fs::u8path(entry.filename);
        if (outFilePath.has_parent_path()) {
            fs::create_directories(outFilePath.parent_path());
        }

        file.seekg(dataStartPos + static_cast<streamoff>(entry.offset));

        vector<char> buffer(entry.size);
        file.read(buffer.data(), entry.size);

        ofstream outFile(outFilePath, ios::binary);
        if (outFile.is_open()) {
            outFile.write(buffer.data(), entry.size);
        }
    }

    return true;
}
