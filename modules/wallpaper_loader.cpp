#include "wallpaper_loader.h"
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <iomanip>
#include <windows.h>

namespace fs = std::filesystem;

static fs::path GetAppDirectory() {
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    return fs::path(exePath).parent_path();
}

static std::string ExtractJsonValue(const std::string& content, const std::string& key) {
    std::regex re("\"" + key + "\"\\s*:\\s*\"([^\"]+)\"");
    std::smatch match;
    if (std::regex_search(content, match, re) && match.size() > 1) {
        return match[1].str();
    }
    return "";
}

static std::string UrlEncodePath(const std::string& utf8Path) {
    std::ostringstream escaped;
    escaped.fill('0');
    escaped << std::hex << std::uppercase;

    for (unsigned char c : utf8Path) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~' || c == '/' || c == ':') {
            escaped << c;
        } else {
            escaped << '%' << std::setw(2) << static_cast<int>(c);
        }
    }
    return escaped.str();
}

static std::string WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string res(size - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &res[0], size, nullptr, nullptr);
    return res;
}

static std::wstring Utf8ToWide(const std::string& str) {
    if (str.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    std::wstring res(size - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, &res[0], size);
    return res; 
}

static std::wstring PathToFileUrl(const fs::path& filePath) { 
    fs::path absPath = fs::weakly_canonical(filePath);
    std::string raw = WideToUtf8(absPath.generic_wstring());
    std::string url = "file:///" + UrlEncodePath(raw);
    return Utf8ToWide(url);
}


static bool RunPythonSceneParser(const fs::path& appDir, const fs::path& wpDir, fs::path& outHtml) {
    fs::path scriptPath = appDir / "modules" / "we_parser.py";
    if (!fs::exists(scriptPath)) {
        return false;
    }

    std::wstring cmd = L"python \"" + scriptPath.wstring() + L"\" \"" + wpDir.wstring() + L"\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }

    WaitForSingleObject(pi.hProcess, 30000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    fs::path generatedHtml = wpDir / "_unpacked" / "index.html";
    if (exitCode == 0 && fs::exists(generatedHtml)) {
        outHtml = generatedHtml;
        return true;
    }
    return false;
}

std::wstring ResolveWallpaperUrl(bool& isVideo) {
    isVideo = false;
    fs::path appDir = GetAppDirectory();
    fs::path wallpaperDir = appDir / "wallpaper";

    if (!fs::exists(wallpaperDir) || !fs::is_directory(wallpaperDir)) {
        return L"";
    }

    fs::path projectJson = wallpaperDir / "project.json";
    std::string wpType;
    std::string mainFile;

    if (fs::exists(projectJson)) {
        std::ifstream f(projectJson);
        std::stringstream buf;
        buf << f.rdbuf();
        std::string content = buf.str();

        wpType = ExtractJsonValue(content, "type");
        mainFile = ExtractJsonValue(content, "file");
        for (auto& ch : wpType) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }

    // 1. Видеообои
    if (wpType == "video" && !mainFile.empty()) {
        fs::path videoPath = wallpaperDir / fs::path(Utf8ToWide(mainFile));
        if (fs::exists(videoPath)) {
            isVideo = true;
            return fs::weakly_canonical(videoPath).wstring();
        }
    }

    // 2. Веб-обои (HTML)
    if (wpType == "web" && !mainFile.empty()) {
        fs::path htmlPath = wallpaperDir / fs::path(Utf8ToWide(mainFile));
        if (fs::exists(htmlPath)) {
            return PathToFileUrl(htmlPath);
        }
    }

    // 3. 2D-сцена Wallpaper Engine (scene.pkg) -> передаем в Python
    fs::path pkgFile = wallpaperDir / "scene.pkg";
    if (wpType == "scene" || fs::exists(pkgFile)) {
        fs::path generatedHtml;
        if (RunPythonSceneParser(appDir, wallpaperDir, generatedHtml)) {
            return PathToFileUrl(generatedHtml);
        }
    }
    // 4. Резервный поиск одиночных файлов в папке
    for (const auto& entry : fs::directory_iterator(wallpaperDir)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

        if (ext == ".mp4" || ext == ".webm" || ext == ".mkv") {
            isVideo = true;
            return fs::weakly_canonical(entry.path()).wstring();
        }
        if (ext == ".html" || ext == ".htm") {
            return PathToFileUrl(entry.path());
        }
    }

    return L"";
}
