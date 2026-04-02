#pragma once
#include <windows.h>

void InitUI(HWND hwnd);
void HandleCommand(HWND hwnd, WPARAM wParam);
void HandleNotify(LPARAM lParam);
void RefreshDeviceList();