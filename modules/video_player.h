#pragma once
#include <windows.h>
#include <string>

// Запускает нативный видеоплеер libmpv внутри указанного окна hwnd.
// Возвращает true, если плеер успешно запущен.
bool StartVideoWallpaper(HWND hwnd, const std::wstring& videoFilePath);

// Ставит видео на паузу или снимает с паузы
void SetVideoPaused(bool paused);

// Останавливает плеер и выгружает библиотеку libmpv
void StopVideoWallpaper();
