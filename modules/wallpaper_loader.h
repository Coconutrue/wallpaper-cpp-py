#pragma once
#include <string>

// Возвращает URL для WebView2, либо прямой путь к видеофайлу (устанавливая isVideo = true)
std::wstring ResolveWallpaperUrl(bool& isVideo);

