#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ui.h"
#include "sdk.h"
#include "player.h"

LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow)
{
    InitSDK();

    WNDCLASS wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"DahuaTool";

    RegisterClass(&wc);

    HWND hwnd = CreateWindow(wc.lpszClassName, L"大华测试工具",
        WS_OVERLAPPEDWINDOW, 100, 100, 1000, 650,
        NULL, NULL, hInstance, NULL);

    ShowWindow(hwnd, nCmdShow);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    CleanupPlayer();
    CleanupSDK();
    return 0;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        InitUI(hwnd);
        break;

    case WM_COMMAND:
        HandleCommand(hwnd, wParam);
        break;

    case WM_NOTIFY:
        HandleNotify(lParam);
        break;

    case WM_USER + 1:
        RefreshDeviceList();
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}