#include <windows.h>
#include <initguid.h>
#include <string>
#include <filesystem>
#include <functional>
#include <algorithm>
#include "WebView2.h"
#include "modules/tray.h"
#include "modules/wallpaper_loader.h"
#include "modules/video_player.h"

using namespace std;
namespace fs = std::filesystem;

DEFINE_GUID(MY_IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
    0x4e8a3389, 0xc9d8, 0x4bd2, 0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d);

DEFINE_GUID(MY_IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
    0x6c4819f3, 0xc9b7, 0x4260, 0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c);

ICoreWebView2Controller* webviewController = nullptr;
ICoreWebView2* webview = nullptr;

typedef HRESULT(STDAPICALLTYPE* CreateEnvFunc)(
    PCWSTR browserExecutableFolder,
    PCWSTR userDataFolder,
    ICoreWebView2EnvironmentOptions* environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler
);

template <typename Interface, typename... Args>
class SimpleCallback : public Interface {
    ULONG refCount = 1;
    REFIID targetIid;
    function<HRESULT(Args...)> func;
public:
    SimpleCallback(REFIID iid, function<HRESULT(Args...)> f) : targetIid(iid), func(f) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == targetIid) {
            *ppv = static_cast<Interface*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refCount; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG res = --refCount;
        if (res == 0) delete this;
        return res;
    }
    HRESULT STDMETHODCALLTYPE Invoke(Args... args) override {
        return func(args...);
    }
};

// Полная очистка всех движков и возврат стандартных обоев Windows
void CleanupAndExit(HWND hwnd) {
    KillTimer(hwnd, 1);
    StopVideoWallpaper();

    if (webview) {
        webview->Release();
        webview = nullptr;
    }
    if (webviewController) {
        webviewController->Close();
        webviewController->Release();
        webviewController = nullptr;
    }

    SetParent(hwnd, nullptr);
    DestroyWindow(hwnd);
    SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, nullptr, SPIF_SENDCHANGE);
}


HWND GetWorkerW() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    SendMessageTimeoutW(progman, 0x052C, 0, 0, SMTO_NORMAL, 1000, nullptr);

    HWND workerw = nullptr;
    EnumWindows([](HWND tophandle, LPARAM topparamhandle) -> BOOL {
        HWND p = FindWindowExW(tophandle, nullptr, L"SHELLDLL_DefView", nullptr);
        if (p != nullptr) {
            HWND* ret = reinterpret_cast<HWND*>(topparamhandle);
            *ret = FindWindowExW(nullptr, tophandle, L"WorkerW", nullptr);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&workerw));

    return workerw;
}

void InitWebView(HWND hwnd, const wstring& fileUrl) {
    SetEnvironmentVariableW(
        L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
        L"--allow-file-access-from-files --disable-web-security --autoplay-policy=no-user-gesture-required"
    );

    HMODULE loaderDll = LoadLibraryW(L"WebView2Loader.dll");
    if (!loaderDll) {
        MessageBoxW(hwnd, L"Не найден файл WebView2Loader.dll!", L"Ошибка", MB_ICONERROR);
        return;
    }

    auto createEnv = (CreateEnvFunc)GetProcAddress(loaderDll, "CreateCoreWebView2EnvironmentWithOptions");
    if (!createEnv) return;

    auto envHandler = new SimpleCallback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment*>(
        MY_IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
        [hwnd, fileUrl](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
            if (FAILED(result) || !env) return result;

            auto ctrlHandler = new SimpleCallback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller*>(
                MY_IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                [hwnd, fileUrl](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                    if (controller) {
                        webviewController = controller;
                        webviewController->AddRef();
                        webviewController->get_CoreWebView2(&webview);
                    }

                    RECT bounds;
                    GetClientRect(hwnd, &bounds);
                    webviewController->put_Bounds(bounds);

                    webview->Navigate(fileUrl.c_str());
                    return S_OK;
                });

            env->CreateCoreWebView2Controller(hwnd, ctrlHandler);
            ctrlHandler->Release();
            return S_OK;
        });

    createEnv(nullptr, nullptr, nullptr, envHandler);
    envHandler->Release();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (HandleTrayMessage(hwnd, msg, wParam, lParam, [hwnd]() { CleanupAndExit(hwnd); })) {
        return 0;
    }
    
    switch (msg) {
    case WM_SIZE:
        if (webviewController) {
            RECT bounds;
            GetClientRect(hwnd, &bounds);
            webviewController->put_Bounds(bounds);
        }
        return 0;

    case WM_DESTROY:
        RemoveTrayIcon();
        PostQuitMessage(0);
        return 0;

    case WM_TIMER:
    if (wParam == 1 && webview != nullptr) {
        POINT pt;
        if (GetCursorPos(&pt)) {
            int sw = GetSystemMetrics(SM_CXSCREEN);
            int sh = GetSystemMetrics(SM_CYSCREEN);
            if (sw > 0 && sh > 0) {
                double nx = (static_cast<double>(pt.x) / sw - 0.5) * 2.0;
                double ny = (static_cast<double>(pt.y) / sh - 0.5) * 2.0;
                wchar_t js[128];
                swprintf_s(js, L"if(window.onDesktopMouse)window.onDesktopMouse(%.4f,%.4f);", nx, ny);
                webview->ExecuteScript(js, nullptr);
            }
        }
    }
    return 0;

    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
 
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const wchar_t CLASS_NAME[] = L"WebWallpaperWindowClass";
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(
        0, CLASS_NAME, L"LiveWebWallpaper",
        WS_POPUP | WS_VISIBLE,
        0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
        nullptr, nullptr, hInstance, nullptr
    );

    if (!hwnd) return 0;

    InitTrayIcon(hwnd);

    HWND workerW = GetWorkerW();
    if (workerW) {
        SetParent(hwnd, workerW);
    }

    bool isVideo = false;
    wstring target = ResolveWallpaperUrl(isVideo);

    if (isVideo) {
        StartVideoWallpaper(hwnd, target);
    } else if (!target.empty()) {
        InitWebView(hwnd, target);
        SetTimer(hwnd, 1, 33, nullptr);
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return 0;
}
