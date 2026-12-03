#pragma once
#include <filesystem>
#include <string>

std::wstring BuildCustom2DScene(const std::filesystem::path& wallpaperDir, const std::filesystem::path& jsonPath);
std::wstring BuildUnpackedWeScene(const std::filesystem::path& wallpaperDir, const std::filesystem::path& unpackedDir);
