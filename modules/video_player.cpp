#include "video_player.h"
#include <cstdint>
#include <string>

using namespace std;

// Минимальные объявления API libmpv (чтобы не тащить внешние заголовки)
struct mpv_handle;
typedef mpv_handle* (*mpv_create_fn)();
typedef int (*mpv_initialize_fn)(mpv_handle* ctx);
typedef int (*mpv_set_option_string_fn)(mpv_handle* ctx, const char* name, const char* data);
typedef int (*mpv_set_option_fn)(mpv_handle* ctx, const char* name, int format, void* data);
typedef int (*mpv_command_fn)(mpv_handle* ctx, const char** args);
typedef void (*mpv_terminate_destroy_fn)(mpv_handle* ctx);

static HMODULE hMpvDll = nullptr;
static mpv_handle* mpvCtx = nullptr;
static mpv_set_option_string_fn p_mpv_set_option_string = nullptr;
static mpv_command_fn p_mpv_command = nullptr;
static mpv_terminate_destroy_fn p_mpv_terminate_destroy = nullptr;

static string WideToUtf8(const wstring& wstr) {
    if (wstr.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
    string res(size - 1, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &res[0], size, nullptr, nullptr);
    return res;
}

bool StartVideoWallpaper(HWND hwnd, const wstring& videoFilePath) {
    StopVideoWallpaper();

    hMpvDll = LoadLibraryW(L"libmpv-2.dll");
    if (!hMpvDll) {
        MessageBoxW(hwnd, L"Не найден файл libmpv-2.dll рядом с .exe!", L"Ошибка видеоплеера", MB_ICONERROR);
        return false;
    }

    auto p_mpv_create = (mpv_create_fn)GetProcAddress(hMpvDll, "mpv_create");
    auto p_mpv_initialize = (mpv_initialize_fn)GetProcAddress(hMpvDll, "mpv_initialize");
    auto p_mpv_set_option = (mpv_set_option_fn)GetProcAddress(hMpvDll, "mpv_set_option");
    p_mpv_set_option_string = (mpv_set_option_string_fn)GetProcAddress(hMpvDll, "mpv_set_option_string");
    p_mpv_command = (mpv_command_fn)GetProcAddress(hMpvDll, "mpv_command");
    p_mpv_terminate_destroy = (mpv_terminate_destroy_fn)GetProcAddress(hMpvDll, "mpv_terminate_destroy");

    if (!p_mpv_create || !p_mpv_initialize || !p_mpv_set_option || !p_mpv_set_option_string || !p_mpv_command) {
        return false;
    }

    mpvCtx = p_mpv_create();
    if (!mpvCtx) return false;

    // 1. Встраиваем вывод видео напрямую в наше окно WorkerW (формат MPV_FORMAT_INT64 = 4)
    int64_t wid = reinterpret_cast<int64_t>(hwnd);
    p_mpv_set_option(mpvCtx, "wid", 4, &wid);

    // 2. Настраиваем плеер для работы в режиме живых обоев
    p_mpv_set_option_string(mpvCtx, "loop-file", "inf");          // Бесконечный повтор
    p_mpv_set_option_string(mpvCtx, "hwdec", "auto-safe");        // Аппаратное декодирование (D3D11/NVDEC) для HEVC
    p_mpv_set_option_string(mpvCtx, "panscan", "1.0");            // Заполнение всего экрана без черных полос
    p_mpv_set_option_string(mpvCtx, "no-osc", "yes");             // Отключаем экранный интерфейс плеера
    p_mpv_set_option_string(mpvCtx, "no-osd-bar", "yes");         // Отключаем полосу перемотки
    p_mpv_set_option_string(mpvCtx, "input-default-bindings", "no");
    p_mpv_set_option_string(mpvCtx, "input-vo-keyboard", "no");
    p_mpv_set_option_string(mpvCtx, "mute", "yes");               // Без звука (уберите эту строку, если нужен звук)

    if (p_mpv_initialize(mpvCtx) < 0) {
        StopVideoWallpaper();
        return false;
    }

    // 3. Загружаем видеофайл
    string utf8Path = WideToUtf8(videoFilePath);
    const char* cmd[] = { "loadfile", utf8Path.c_str(), nullptr };
    p_mpv_command(mpvCtx, cmd);

    return true;
}

void SetVideoPaused(bool paused) {
    if (mpvCtx && p_mpv_set_option_string) {
        p_mpv_set_option_string(mpvCtx, "pause", paused ? "yes" : "no");
    }
}

void StopVideoWallpaper() {
    if (mpvCtx && p_mpv_terminate_destroy) {
        p_mpv_terminate_destroy(mpvCtx);
        mpvCtx = nullptr;
    }
    if (hMpvDll) {
        FreeLibrary(hMpvDll);
        hMpvDll = nullptr;
    }
}
