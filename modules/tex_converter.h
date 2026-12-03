#pragma once
#include <filesystem>

// Извлекает встроенное изображение (JPG или PNG) из .tex файла Wallpaper Engine.
// Сохраняет результат в outputDir с тем же именем и расширением .jpg или .png.
// Возвращает путь к сохраненной картинке (или пустой путь при ошибке).
std::filesystem::path ConvertTexToImage(const std::filesystem::path& texPath, const std::filesystem::path& outputDir);
