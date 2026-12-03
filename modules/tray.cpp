#include "tray.h"
#include <shellapi.h>

static NOTIFYICONDATAW nid = {};






void InitTrayIcon(HWND hwnd) {
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy(nid.szTip, L"Live Web Wallpaper (Кликните для меню)");
    Shell_NotifyIconW(NIM_ADD, &nid);
}






void RemoveTrayIcon() {
    Shell_NotifyIconW(NIM_DELETE, &nid);
}






//орбработка кликов в менюшке из трея
bool HandleTrayMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, std::function<void()> onExit) {
    if (msg == WM_TRAYICON) {
        if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) {
            POINT pt;
            GetCursorPos(&pt);
            HMENU hMenu = CreatePopupMenu();
            AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, L"Выход из обоев");

            SetForegroundWindow(hwnd);
            TrackPopupMenu(hMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(hMenu);
        }
        return true;
    }

    if (msg == WM_COMMAND && LOWORD(wParam) == ID_TRAY_EXIT) {
        RemoveTrayIcon();
        if (onExit) {
            onExit();
        }
        return true;
    }

    return false;
}
