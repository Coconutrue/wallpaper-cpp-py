#pragma once
#include <filesystem>

bool UnpackPkgArchive(const std::filesystem::path& pkgPath, const std::filesystem::path& outputDir);
