#pragma once
#include <windows.h>
#include <functional>

#define WM_TRAYICON (WM_USER + 1)
#define ID_TRAY_EXIT 1001

// Добавляет иконку в системный трей
void InitTrayIcon(HWND hwnd);

// Удаляет иконку из системного трея
void RemoveTrayIcon();

// Обрабатывает сообщения кликов по иконке и выбора пунктов меню.
// Возвращает true, если сообщение обработано модулем трея.
bool HandleTrayMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, std::function<void()> onExit);
