#include "wallpaper_loader.h"
#include "scene_composer.h"
#include "pkg_unpacker.h"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <regex>
#include <algorithm>

using namespace std;
namespace fs = std::filesystem;

static string ExtractJsonValue(const string& json, const string& key) {
    regex pattern("\"" + key + "\"\\s*:\\s*\"([^\"]+)\"", regex_constants::icase);
    smatch match;
    string result = "";
    string::const_iterator searchStart(json.cbegin());

    // Проходим по всем совпадениям, чтобы корневой "type" в конце файла перезаписал вложенный "type": "color"
    while (regex_search(searchStart, json.cend(), match, pattern)) {
        if (match.size() > 1) {
            result = match[1].str();
        }
        searchStart = match.suffix().first;
    }
    return result;
}

static wstring Utf8ToWide(const string& str) {
    if (str.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    wstring res(size - 1, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, &res[0], size);
    return res;
}

static wstring PathToFileUrl(const fs::path& filePath) {
    wstring pathStr = fs::canonical(filePath).wstring();
    replace(pathStr.begin(), pathStr.end(), L'\\', L'/');
    return L"file:///" + pathStr;
}

static bool IsVideoExtension(const fs::path& p) {
    wstring ext = p.extension().wstring();
    transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
    return (ext == L".mp4" || ext == L".webm" || ext == L".mkv" || ext == L".mov" || ext == L".avi");
}

wstring ResolveWallpaperUrl(bool& isVideo) {
    isVideo = false;

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    fs::path wallpaperDir = fs::path(exePath).parent_path() / L"wallpaper";

    if (!fs::exists(wallpaperDir)) {
        MessageBoxW(nullptr, L"Не найдена папка wallpaper!", L"Ошибка", MB_ICONERROR);
        return L"";
    }

    // 1. Сначала проверяем наличие кастомной 2.5D-сцены (custom_scene.json)
    fs::path customScenePath = wallpaperDir / L"custom_scene.json";
    if (fs::exists(customScenePath)) {
        return BuildCustom2DScene(wallpaperDir, customScenePath);
    }

    // 2. Читаем стандартный project.json
    fs::path jsonPath = wallpaperDir / L"project.json";
    string type = "";
    string targetFile = "index.html";

    if (fs::exists(jsonPath)) {
        ifstream file(jsonPath);
        stringstream buffer;
        buffer << file.rdbuf();
        string content = buffer.str();

        type = ExtractJsonValue(content, "type");
        string parsedFile = ExtractJsonValue(content, "file");

        transform(type.begin(), type.end(), type.begin(), ::tolower);
        if (!parsedFile.empty()) targetFile = parsedFile;
    }

    // 3. Проверяем нативную сцену Wallpaper Engine (scene.pkg)
    fs::path pkgFile = wallpaperDir / L"scene.pkg";
    if (type == "scene" || targetFile == "scene.json" || fs::exists(pkgFile)) {
        fs::path unpackedDir = wallpaperDir / L"_unpacked";
        if (fs::exists(pkgFile) && !fs::exists(unpackedDir)) {
            UnpackPkgArchive(pkgFile, unpackedDir);
        }

        wstring sceneUrl = BuildUnpackedWeScene(wallpaperDir, unpackedDir);
        if (!sceneUrl.empty()) {
            return sceneUrl;
        }

        fs::path preview = wallpaperDir / L"preview.jpg";
        if (fs::exists(preview)) {
            return PathToFileUrl(preview);
        }

        MessageBoxW(nullptr, L"Не удалось загрузить сцену и не найден preview.jpg", L"Ошибка", MB_ICONERROR);
        return L"";
    }

    // 4. Проверяем targetFile для web и video обоев
    fs::path fullTargetPath = wallpaperDir / Utf8ToWide(targetFile);
    if (!fs::exists(fullTargetPath)) {
        MessageBoxW(nullptr, (L"Файл обоев не найден:\n" + fullTargetPath.wstring()).c_str(), L"Ошибка", MB_ICONERROR);
        return L"";
    }

    // 5. Если это видеообои — передаем прямой путь для нативного плеера libmpv
    if (type == "video" || IsVideoExtension(fullTargetPath)) {
        isVideo = true;
        return fs::canonical(fullTargetPath).wstring();
    }

    // 6. Если это веб-обои (type == "web") — возвращаем file:/// URL для WebView2
    return PathToFileUrl(fullTargetPath);
}
