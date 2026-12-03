#include "tex_converter.h"
#include <fstream>
#include <vector>
#include <algorithm>
#include <cstdint>

using namespace std;
namespace fs = std::filesystem;

fs::path ConvertTexToImage(const fs::path& texPath, const fs::path& outputDir) {
    ifstream file(texPath, ios::binary);
    if (!file.is_open()) return "";

    vector<uint8_t> data((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
    if (data.size() < 32) return "";

    // Сигнатура JPEG: FF D8 FF
    const vector<uint8_t> jpgSig = { 0xFF, 0xD8, 0xFF };
    // Сигнатура PNG: 89 50 4E 47 0D 0A 1A 0A
    const vector<uint8_t> pngSig = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };

    fs::create_directories(outputDir);

    // 1. Ищем JPEG внутри .tex
    auto itJpg = search(data.begin(), data.end(), jpgSig.begin(), jpgSig.end());
    if (itJpg != data.end()) {
        fs::path outPath = outputDir / (texPath.stem().wstring() + L".jpg");
        ofstream out(outPath, ios::binary);
        out.write(reinterpret_cast<const char*>(&(*itJpg)), distance(itJpg, data.end()));
        return outPath;
    }

    // 2. Ищем PNG внутри .tex
    auto itPng = search(data.begin(), data.end(), pngSig.begin(), pngSig.end());
    if (itPng != data.end()) {
        fs::path outPath = outputDir / (texPath.stem().wstring() + L".png");
        ofstream out(outPath, ios::binary);
        out.write(reinterpret_cast<const char*>(&(*itPng)), distance(itPng, data.end()));
        return outPath;
    }

    return "";
}
